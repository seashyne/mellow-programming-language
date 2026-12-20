pub mod fast_math;
pub mod lists;
pub mod ops;
pub mod runtime;
pub mod syscalls;
pub mod tco;

use crate::codegen::fast_math::emit_i64_mod_const;
use crate::codegen::lists::{emit_build_list, emit_getitem};
use crate::codegen::ops::{emit_arith, emit_bitwise_op, emit_bool_op, emit_call, emit_compare, emit_fast_loop, pack_stack_args};
use crate::codegen::tco::{emit_additive_self_rec, match_additive_self_rec};
use crate::codegen::runtime::{cl_ty, declare_runtime_helpers, fast_mem, to_bool_i8, RtFuncs, SVal};
use crate::codegen::syscalls::emit_syscall;
use crate::ffi::*;
use crate::types::{ConstVal, FuncIr, ProgramIr, Ty};
use cranelift_codegen::ir::condcodes::IntCC;
use cranelift_codegen::ir::{types, AbiParam, Block, FuncRef, InstBuilder, Signature, TrapCode, Value};
use cranelift_codegen::Context;
use cranelift_frontend::{FunctionBuilder, FunctionBuilderContext, Variable};
use cranelift_module::{DataDescription, DataId, FuncId, Linkage, Module};
use std::collections::HashMap;

pub fn compile_program<M: Module>(
    module: &mut M,
    ir: &ProgramIr,
    emit_c_main: bool,
) -> Result<FuncId, String> {
    let ptr_ty = module.target_config().pointer_type();
    let rt = declare_runtime_helpers(module)?;

    let mut str_data: HashMap<usize, (DataId, usize)> = HashMap::new();
    for (ci, c) in ir.consts.iter().enumerate() {
        if let ConstVal::Str(s) = c {
            let name = format!("mellow_str_{}", ci);
            let data_id = module
                .declare_data(&name, Linkage::Local, false, false)
                .map_err(|e| format!("declare str: {}", e))?;
            let mut desc = DataDescription::new();
            let mut bytes = s.as_bytes().to_vec();
            bytes.push(0);
            desc.define(bytes.into_boxed_slice());
            module.define_data(data_id, &desc).map_err(|e| format!("define str: {}", e))?;
            str_data.insert(ci, (data_id, s.len()));
        }
    }

    let mut func_ids = Vec::with_capacity(ir.funcs.len());
    for f in &ir.funcs {
        let sig = make_func_sig(module, f, ptr_ty);
        let linkage = if f.is_main { Linkage::Export } else { Linkage::Local };
        let id = module
            .declare_function(&f.name, linkage, &sig)
            .map_err(|e| format!("declare {}: {}", f.name, e))?;
        func_ids.push(id);
    }

    let mut ctx = module.make_context();
    let mut fb_ctx = FunctionBuilderContext::new();
    for (fid, f) in ir.funcs.iter().enumerate() {
        if !f.is_main && f.stack_in.first().and_then(|s| s.as_ref()).is_none() {
            continue;
        }
        ctx.clear();
        ctx.func.signature = make_func_sig(module, f, ptr_ty);
        if let Some(pat) = match_additive_self_rec(ir, fid, f) {
            let builder = FunctionBuilder::new(&mut ctx.func, &mut fb_ctx);
            let mut rt_refs = HashMap::new();
            emit_additive_self_rec(module, builder, func_ids[fid], &mut rt_refs, &pat);
        } else {
            compile_function(module, ir, f, &func_ids, &rt, &str_data, &mut ctx, &mut fb_ctx)?;
        }
        module
            .define_function(func_ids[fid], &mut ctx)
            .map_err(|e| format!("define {}: {:?}", f.name, e))?;
    }

    let main_fid = func_ids[ir.main_id];
    if emit_c_main {
        emit_c_main_wrapper(module, main_fid, ptr_ty, &mut ctx, &mut fb_ctx)?;
    }
    Ok(main_fid)
}

fn emit_c_main_wrapper<M: Module>(
    module: &mut M,
    main_fid: FuncId,
    ptr_ty: types::Type,
    ctx: &mut Context,
    fb_ctx: &mut FunctionBuilderContext,
) -> Result<(), String> {
    let mut sig = module.make_signature();
    sig.params.push(AbiParam::new(types::I32));
    sig.params.push(AbiParam::new(ptr_ty));
    sig.returns.push(AbiParam::new(types::I32));
    let c_main_id = module
        .declare_function("main", Linkage::Export, &sig)
        .map_err(|e| format!("declare main: {}", e))?;

    ctx.clear();
    ctx.func.signature = sig;
    {
        let mut builder = FunctionBuilder::new(&mut ctx.func, fb_ctx);
        let entry = builder.create_block();
        builder.append_block_params_for_function_params(entry);
        builder.switch_to_block(entry);
        builder.seal_block(entry);
        let callee = module.declare_func_in_func(main_fid, builder.func);
        builder.ins().call(callee, &[]);
        let zero = builder.ins().iconst(types::I32, 0);
        builder.ins().return_(&[zero]);
        builder.finalize(module.target_config());
    }
    module
        .define_function(c_main_id, ctx)
        .map_err(|e| format!("define main: {:?}", e))
}

fn make_func_sig<M: Module>(module: &M, f: &FuncIr, ptr_ty: types::Type) -> Signature {
    let mut sig = module.make_signature();
    if !f.is_main {
        sig.call_conv = cranelift_codegen::isa::CallConv::Fast;
    }
    for &pt in &f.param_types {
        sig.params.push(AbiParam::new(cl_ty(pt, ptr_ty)));
        if pt == Ty::Str {
            sig.params.push(AbiParam::new(types::I64));
        }
    }
    if !f.is_main && f.ret_type != Ty::None {
        sig.returns.push(AbiParam::new(cl_ty(f.ret_type, ptr_ty)));
        if f.ret_type == Ty::Str {
            sig.returns.push(AbiParam::new(types::I64));
        }
    }
    sig
}

fn emit_default_return(builder: &mut FunctionBuilder, f: &FuncIr) {
    if f.is_main || f.ret_type == Ty::None {
        builder.ins().return_(&[]);
    } else {
        let z = match f.ret_type {
            Ty::F64 => builder.ins().f64const(0.0),
            Ty::Bool => builder.ins().iconst(types::I8, 0),
            _ => builder.ins().iconst(types::I64, 0),
        };
        builder.ins().return_(&[z]);
    }
}

fn compile_function<M: Module>(
    module: &mut M,
    ir: &ProgramIr,
    f: &FuncIr,
    func_ids: &[FuncId],
    rt: &RtFuncs,
    str_data: &HashMap<usize, (DataId, usize)>,
    ctx: &mut Context,
    fb_ctx: &mut FunctionBuilderContext,
) -> Result<(), String> {
    let ptr_ty = module.target_config().pointer_type();
    let mut builder = FunctionBuilder::new(&mut ctx.func, fb_ctx);
    let mut rt_refs: HashMap<FuncId, FuncRef> = HashMap::new();

    let mut pc_to_block: HashMap<usize, Block> = HashMap::new();
    for &bstart in &f.block_starts {
        pc_to_block.insert(bstart, builder.create_block());
    }

    let entry = pc_to_block[&0];
    builder.append_block_params_for_function_params(entry);
    builder.switch_to_block(entry);

    let mut local_vars: Vec<Variable> = Vec::with_capacity(f.local_count);
    let mut local_len_vars: Vec<Option<Variable>> = Vec::with_capacity(f.local_count);
    for slot in 0..f.local_count {
        let ty = f.local_types[slot];
        local_vars.push(builder.declare_var(cl_ty(ty, ptr_ty)));
        local_len_vars.push((ty == Ty::Str).then(|| builder.declare_var(types::I64)));
    }

    let entry_params: Vec<Value> = builder.block_params(entry).to_vec();
    let mut pi = 0usize;
    for slot in 0..f.arity {
        let (pt, lt) = (f.param_types[slot], f.local_types[slot]);
        let pval = entry_params[pi];
        pi += 1;
        let bound = if pt == Ty::I64 && lt == Ty::F64 {
            builder.ins().fcvt_from_sint(types::F64, pval)
        } else {
            pval
        };
        builder.def_var(local_vars[slot], bound);
        if pt == Ty::Str {
            let plen = entry_params[pi];
            pi += 1;
            if let Some(lv) = local_len_vars[slot] {
                builder.def_var(lv, plen);
            }
        }
    }
    for slot in f.arity..f.local_count {
        let z = match f.local_types[slot] {
            Ty::F64 => builder.ins().f64const(0.0),
            Ty::Bool => builder.ins().iconst(types::I8, 0),
            Ty::Str | Ty::I64List | Ty::F64List | Ty::Func(_) => builder.ins().iconst(ptr_ty, 0),
            _ => builder.ins().iconst(types::I64, 0),
        };
        builder.def_var(local_vars[slot], z);
        if let Some(lv) = local_len_vars[slot] {
            let zv = builder.ins().iconst(types::I64, 0);
            builder.def_var(lv, zv);
        }
    }

    for &bstart in &f.block_starts {
        if bstart == 0 {
            continue;
        }
        if let Some(st) = &f.stack_in[bstart] {
            let blk = pc_to_block[&bstart];
            for &t in st {
                builder.append_block_param(blk, cl_ty(t, ptr_ty));
                if t == Ty::Str {
                    builder.append_block_param(blk, types::I64);
                }
            }
        }
    }

    let len = f.end_pc - f.start_pc;
    for (b_idx, &bstart) in f.block_starts.iter().enumerate() {
        let bend = f.block_starts.get(b_idx + 1).copied().unwrap_or(len);
        let blk = pc_to_block[&bstart];
        if bstart != 0 {
            builder.switch_to_block(blk);
        }

        let Some(entry_tys) = &f.stack_in[bstart] else {
            builder.ins().trap(TrapCode::unwrap_user(1));
            continue;
        };

        let mut stack: Vec<SVal> = Vec::with_capacity(entry_tys.len());
        if bstart != 0 {
            let bparams: Vec<Value> = builder.block_params(blk).to_vec();
            let mut bi = 0usize;
            for &t in entry_tys {
                let v = bparams[bi];
                bi += 1;
                let l = (t == Ty::Str).then(|| {
                    let lv = bparams[bi];
                    bi += 1;
                    lv
                });
                stack.push(SVal { ty: t, val: v, len: l });
            }
        }

        let mut terminated = false;
        for rel in bstart..bend {
            let insn = ir.code[f.start_pc + rel];
            match insn.opcode {
                MOP_HALT | MOP_STOP => {
                    emit_default_return(&mut builder, f);
                    terminated = true;
                    break;
                }
                MOP_PUSH_CONST => {
                    let ci = insn.a as usize;
                    let sv = match &ir.consts[ci] {
                        ConstVal::None => SVal { ty: Ty::None, val: builder.ins().iconst(types::I64, 0), len: None },
                        ConstVal::Bool(b) => SVal { ty: Ty::Bool, val: builder.ins().iconst(types::I8, *b as i64), len: None },
                        ConstVal::I64(n) => SVal { ty: Ty::I64, val: builder.ins().iconst(types::I64, *n), len: None },
                        ConstVal::F64(x) => SVal { ty: Ty::F64, val: builder.ins().f64const(*x), len: None },
                        ConstVal::Str(_) => {
                            let (did, slen) = str_data[&ci];
                            let gv = module.declare_data_in_func(did, builder.func);
                            let ptr = builder.ins().symbol_value(ptr_ty, gv);
                            let lv = builder.ins().iconst(types::I64, slen as i64);
                            SVal { ty: Ty::Str, val: ptr, len: Some(lv) }
                        }
                        ConstVal::Func { func_id } => {
                            SVal { ty: Ty::Func(*func_id), val: builder.ins().iconst(ptr_ty, *func_id as i64), len: None }
                        }
                        ConstVal::Unsupported => return Err("unsupported constant".into()),
                    };
                    stack.push(sv);
                }
                MOP_POP => { stack.pop(); }
                MOP_DUP => {
                    let top = *stack.last().ok_or("dup underflow")?;
                    stack.push(top);
                }
                MOP_LOAD_LOCAL => {
                    let s = insn.a as usize;
                    let v = builder.use_var(local_vars[s]);
                    let l = local_len_vars[s].map(|lv| builder.use_var(lv));
                    stack.push(SVal { ty: f.local_types[s], val: v, len: l });
                }
                MOP_STORE_LOCAL => {
                    let s = insn.a as usize;
                    let sv = stack.pop().ok_or("store underflow")?;
                    let v = if sv.ty == Ty::I64 && f.local_types[s] == Ty::F64 {
                        builder.ins().fcvt_from_sint(types::F64, sv.val)
                    } else {
                        sv.val
                    };
                    builder.def_var(local_vars[s], v);
                    if let (Some(lv), Some(sl)) = (local_len_vars[s], sv.len) {
                        builder.def_var(lv, sl);
                    }
                }
                MOP_I64_ADD_LOCAL_CONST => {
                    let s = insn.a as usize;
                    let cur = builder.use_var(local_vars[s]);
                    let next = builder.ins().iadd_imm_s(cur, insn.b as i64);
                    builder.def_var(local_vars[s], next);
                }
                MOP_I64_ADD_LOCAL_LOCAL => {
                    let (d, r) = (insn.a as usize, insn.b as usize);
                    let a = builder.use_var(local_vars[d]);
                    let b = builder.use_var(local_vars[r]);
                    let next = builder.ins().iadd(a, b);
                    builder.def_var(local_vars[d], next);
                }
                MOP_I64_SUM_RANGE_STEP1
                | MOP_I64_BRANCH_MOD2_ACCUM_STEP1
                | MOP_I64_LIST_MOD_ACCUM_STEP1
                | MOP_I64_ADD_FUNC_ACCUM_STEP1 => {
                    emit_fast_loop(&mut builder, ptr_ty, &local_vars, insn);
                }
                MOP_ADD | MOP_SUB | MOP_MUL | MOP_DIV | MOP_MOD | MOP_POW => {
                    let b = stack.pop().ok_or("binop underflow")?;
                    let a = stack.pop().ok_or("binop underflow")?;
                    let fast_mod_d = if insn.opcode == MOP_MOD && a.ty == Ty::I64 && b.ty == Ty::I64 && rel > bstart {
                        let prev = ir.code[f.start_pc + rel - 1];
                        if prev.opcode == MOP_PUSH_CONST {
                            match ir.consts.get(prev.a as usize) {
                                Some(ConstVal::I64(d)) if *d > 0 => Some(*d),
                                _ => None,
                            }
                        } else {
                            None
                        }
                    } else {
                        None
                    };
                    let res = if let Some(d) = fast_mod_d {
                        emit_i64_mod_const(&mut builder, a.val, d)
                    } else {
                        emit_arith(module, &mut builder, rt, &mut rt_refs, insn.opcode, a, b)?
                    };
                    stack.push(res);
                }
                MOP_BIT_AND | MOP_BIT_OR | MOP_BIT_XOR | MOP_BIT_NOT | MOP_SHL | MOP_SHR => {
                    emit_bitwise_op(&mut builder, insn.opcode, &mut stack)?;
                }
                MOP_COMPARE => {
                    let b = stack.pop().ok_or("cmp underflow")?;
                    let a = stack.pop().ok_or("cmp underflow")?;
                    stack.push(emit_compare(&mut builder, insn.a, a, b));
                }
                MOP_BOOL_AND | MOP_BOOL_OR | MOP_BOOL_NOT => {
                    emit_bool_op(&mut builder, insn.opcode, &mut stack)?;
                }
                MOP_JUMP => {
                    let t = (insn.a as usize) - f.start_pc;
                    let args = pack_stack_args(&mut builder, &stack, f.stack_in[t].as_deref());
                    builder.ins().jump(pc_to_block[&t], &args);
                    terminated = true;
                    break;
                }
                MOP_JUMP_IF_FALSE => {
                    let cond = stack.pop().ok_or("jif underflow")?;
                    let cb = to_bool_i8(&mut builder, cond);
                    let (fr, tr) = ((insn.a as usize) - f.start_pc, rel + 1);
                    let fargs = pack_stack_args(&mut builder, &stack, f.stack_in[fr].as_deref());
                    let targs = pack_stack_args(&mut builder, &stack, f.stack_in[tr].as_deref());
                    builder.ins().brif(cb, pc_to_block[&tr], &targs, pc_to_block[&fr], &fargs);
                    terminated = true;
                    break;
                }
                MOP_JUMP_IF_LOCAL_I64_LT_FALSE => {
                    let lhs = builder.use_var(local_vars[insn.a as usize]);
                    let rhs = builder.use_var(local_vars[insn.b as usize]);
                    let cb = builder.ins().icmp(IntCC::SignedLessThan, lhs, rhs);
                    let (fr, tr) = ((insn.c as usize) - f.start_pc, rel + 1);
                    let fargs = pack_stack_args(&mut builder, &stack, f.stack_in[fr].as_deref());
                    let targs = pack_stack_args(&mut builder, &stack, f.stack_in[tr].as_deref());
                    builder.ins().brif(cb, pc_to_block[&tr], &targs, pc_to_block[&fr], &fargs);
                    terminated = true;
                    break;
                }
                MOP_BUILD_LIST => {
                    let mut elems = Vec::with_capacity(insn.a as usize);
                    for _ in 0..(insn.a as usize) {
                        elems.push(stack.pop().ok_or("build_list underflow")?);
                    }
                    elems.reverse();
                    let list = emit_build_list(module, &mut builder, rt, &mut rt_refs, elems);
                    stack.push(list);
                }
                MOP_GETITEM => {
                    let idx = stack.pop().ok_or("getitem underflow")?;
                    let cont = stack.pop().ok_or("getitem underflow")?;
                    let val = emit_getitem(module, &mut builder, rt, &mut rt_refs, cont, idx)?;
                    stack.push(val);
                }
                MOP_LEN => {
                    let cont = stack.pop().ok_or("len underflow")?;
                    let val = match cont.ty {
                        Ty::I64List | Ty::F64List => {
                            builder.ins().load(types::I64, fast_mem(), cont.val, 8)
                        }
                        Ty::Str => cont.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0)),
                        _ => return Err("unsupported LEN container".into()),
                    };
                    stack.push(SVal { ty: Ty::I64, val, len: None });
                }
                MOP_CALL | MOP_CALL_VAL => {
                    emit_call(
                        module,
                        &mut builder,
                        ir,
                        func_ids,
                        &mut rt_refs,
                        insn.a as usize,
                        insn.opcode == MOP_CALL_VAL,
                        &mut stack,
                    )?;
                }
                MOP_RETURN => {
                    let ret_sv = stack.pop();
                    if f.is_main || f.ret_type == Ty::None {
                        builder.ins().return_(&[]);
                    } else if let Some(sv) = ret_sv {
                        if f.ret_type == Ty::Str {
                            let lv = sv.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0));
                            builder.ins().return_(&[sv.val, lv]);
                        } else if sv.ty == Ty::I64 && f.ret_type == Ty::F64 {
                            let fv = builder.ins().fcvt_from_sint(types::F64, sv.val);
                            builder.ins().return_(&[fv]);
                        } else {
                            builder.ins().return_(&[sv.val]);
                        }
                    } else {
                        emit_default_return(&mut builder, f);
                    }
                    terminated = true;
                    break;
                }
                MOP_SYSCALL => {
                    let argc = insn.b as usize;
                    if insn.a >= 10000 {
                        let slot = (insn.a - 10000) as usize;
                        let fty = f.local_types[slot];
                        let fval = builder.use_var(local_vars[slot]);
                        stack.push(SVal { ty: fty, val: fval, len: None });
                        emit_call(module, &mut builder, ir, func_ids, &mut rt_refs, argc, false, &mut stack)?;
                        if insn.c == 0 {
                            stack.pop();
                        }
                    } else {
                        let mut args = Vec::with_capacity(argc);
                        for _ in 0..argc {
                            args.push(stack.pop().ok_or("syscall arg underflow")?);
                        }
                        args.reverse();
                        let res = emit_syscall(module, &mut builder, rt, &mut rt_refs, insn.a, &args)?;
                        if insn.c != 0 {
                            stack.push(res);
                        }
                    }
                }
                op => return Err(format!("unsupported opcode {}", op)),
            }
        }

        if !terminated {
            if bend < len {
                let args = pack_stack_args(&mut builder, &stack, f.stack_in[bend].as_deref());
                builder.ins().jump(pc_to_block[&bend], &args);
            } else {
                emit_default_return(&mut builder, f);
            }
        }
    }

    builder.seal_all_blocks();
    builder.finalize(module.target_config());
    Ok(())
}
