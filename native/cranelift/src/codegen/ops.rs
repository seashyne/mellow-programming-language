use crate::codegen::runtime::{coerce_to_f64, fast_mem, get_fref, to_bool_i8, RtFuncs, SVal};
use crate::ffi::*;
use crate::types::{FuncIr, ProgramIr, Ty};
use cranelift_codegen::ir::condcodes::{FloatCC, IntCC};
use cranelift_codegen::ir::{types, BlockArg, FuncRef, InstBuilder};
use cranelift_frontend::{FunctionBuilder, Variable};
use cranelift_module::{FuncId, Module};
use std::collections::HashMap;

pub fn emit_arith<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    rt: &RtFuncs,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    op: u8,
    a: SVal,
    b: SVal,
) -> Result<SVal, String> {
    if op == MOP_DIV {
        let (fa, fb) = (coerce_to_f64(builder, a), coerce_to_f64(builder, b));
        return Ok(SVal { ty: Ty::F64, val: builder.ins().fdiv(fa, fb), len: None });
    }
    let common = a.ty.numeric_common(b.ty).ok_or("non-numeric arithmetic")?;
    if common == Ty::I64 {
        let val = match op {
            MOP_ADD => builder.ins().iadd(a.val, b.val),
            MOP_SUB => builder.ins().isub(a.val, b.val),
            MOP_MUL => builder.ins().imul(a.val, b.val),
            MOP_MOD => {
                // Python/Mellow floored modulo
                let r = builder.ins().srem(a.val, b.val);
                let r_nz = builder.ins().icmp_imm_s(IntCC::NotEqual, r, 0);
                let xor = builder.ins().bxor(r, b.val);
                let diff = builder.ins().icmp_imm_s(IntCC::SignedLessThan, xor, 0);
                let need = builder.ins().band(r_nz, diff);
                let adj = builder.ins().iadd(r, b.val);
                builder.ins().select(need, adj, r)
            }
            MOP_POW => {
                let r = get_fref(module, builder, rt_refs, rt.pow_i64);
                let c = builder.ins().call(r, &[a.val, b.val]);
                builder.inst_results(c)[0]
            }
            _ => unreachable!(),
        };
        Ok(SVal { ty: Ty::I64, val, len: None })
    } else {
        let (fa, fb) = (coerce_to_f64(builder, a), coerce_to_f64(builder, b));
        let val = match op {
            MOP_ADD => builder.ins().fadd(fa, fb),
            MOP_SUB => builder.ins().fsub(fa, fb),
            MOP_MUL => builder.ins().fmul(fa, fb),
            MOP_MOD => {
                let q = builder.ins().fdiv(fa, fb);
                let tr = builder.ins().trunc(q);
                let p = builder.ins().fmul(tr, fb);
                builder.ins().fsub(fa, p)
            }
            MOP_POW => {
                let r = get_fref(module, builder, rt_refs, rt.pow_f64);
                let c = builder.ins().call(r, &[fa, fb]);
                builder.inst_results(c)[0]
            }
            _ => unreachable!(),
        };
        Ok(SVal { ty: Ty::F64, val, len: None })
    }
}

pub fn emit_compare(builder: &mut FunctionBuilder, cmp_op: i32, a: SVal, b: SVal) -> SVal {
    let val = if a.ty == Ty::I64 && b.ty == Ty::I64 {
        let cc = match cmp_op {
            MCMP_EQ => IntCC::Equal,
            MCMP_NE => IntCC::NotEqual,
            MCMP_LT => IntCC::SignedLessThan,
            MCMP_LE => IntCC::SignedLessThanOrEqual,
            MCMP_GT => IntCC::SignedGreaterThan,
            MCMP_GE => IntCC::SignedGreaterThanOrEqual,
            _ => IntCC::Equal,
        };
        builder.ins().icmp(cc, a.val, b.val)
    } else if a.ty == Ty::Bool && b.ty == Ty::Bool {
        let cc = if cmp_op == MCMP_NE { IntCC::NotEqual } else { IntCC::Equal };
        builder.ins().icmp(cc, a.val, b.val)
    } else {
        let (fa, fb) = (coerce_to_f64(builder, a), coerce_to_f64(builder, b));
        let cc = match cmp_op {
            MCMP_EQ => FloatCC::Equal,
            MCMP_NE => FloatCC::NotEqual,
            MCMP_LT => FloatCC::LessThan,
            MCMP_LE => FloatCC::LessThanOrEqual,
            MCMP_GT => FloatCC::GreaterThan,
            MCMP_GE => FloatCC::GreaterThanOrEqual,
            _ => FloatCC::Equal,
        };
        builder.ins().fcmp(cc, fa, fb)
    };
    SVal { ty: Ty::Bool, val, len: None }
}

pub fn emit_bool_op(builder: &mut FunctionBuilder, op: u8, stack: &mut Vec<SVal>) -> Result<(), String> {
    match op {
        MOP_BOOL_NOT => {
            let a = stack.pop().ok_or("not underflow")?;
            let ba = to_bool_i8(builder, a);
            let res = builder.ins().icmp_imm_s(IntCC::Equal, ba, 0);
            stack.push(SVal { ty: Ty::Bool, val: res, len: None });
        }
        MOP_BOOL_AND | MOP_BOOL_OR => {
            let b = stack.pop().ok_or("bool underflow")?;
            let a = stack.pop().ok_or("bool underflow")?;
            let (ba, bb) = (to_bool_i8(builder, a), to_bool_i8(builder, b));
            let res = if op == MOP_BOOL_AND {
                builder.ins().band(ba, bb)
            } else {
                builder.ins().bor(ba, bb)
            };
            stack.push(SVal { ty: Ty::Bool, val: res, len: None });
        }
        _ => unreachable!(),
    }
    Ok(())
}

pub fn emit_bitwise_op(builder: &mut FunctionBuilder, op: u8, stack: &mut Vec<SVal>) -> Result<(), String> {
    if op == MOP_BIT_NOT {
        let a = stack.pop().ok_or("bnot underflow")?;
        let res = builder.ins().bnot(a.val);
        stack.push(SVal { ty: Ty::I64, val: res, len: None });
        return Ok(());
    }
    let b = stack.pop().ok_or("bitop underflow")?;
    let a = stack.pop().ok_or("bitop underflow")?;
    let val = match op {
        MOP_BIT_AND => builder.ins().band(a.val, b.val),
        MOP_BIT_OR => builder.ins().bor(a.val, b.val),
        MOP_BIT_XOR => builder.ins().bxor(a.val, b.val),
        MOP_SHL => {
            let ok = builder.ins().icmp_imm_u(IntCC::UnsignedLessThan, b.val, 64);
            let shifted = builder.ins().ishl(a.val, b.val);
            let zero = builder.ins().iconst(types::I64, 0);
            builder.ins().select(ok, shifted, zero)
        }
        MOP_SHR => {
            let ok = builder.ins().icmp_imm_u(IntCC::UnsignedLessThan, b.val, 64);
            let shifted = builder.ins().sshr(a.val, b.val);
            let fill = builder.ins().sshr_imm_s(a.val, 63);
            builder.ins().select(ok, shifted, fill)
        }
        _ => unreachable!(),
    };
    stack.push(SVal { ty: Ty::I64, val, len: None });
    Ok(())
}

pub fn emit_fast_loop(
    builder: &mut FunctionBuilder,
    ptr_ty: types::Type,
    local_vars: &[Variable],
    insn: MInstruction,
) {
    let hdr = builder.create_block();
    let body = builder.create_block();
    let done = builder.create_block();

    match insn.opcode {
        MOP_I64_SUM_RANGE_STEP1 | MOP_I64_ADD_FUNC_ACCUM_STEP1 => {
            let (acc, idx, lim) = (insn.a as usize, insn.b as usize, insn.c as usize);
            builder.ins().jump(hdr, &[]);
            builder.switch_to_block(hdr);
            let iv = builder.use_var(local_vars[idx]);
            let nv = builder.use_var(local_vars[lim]);
            let cmp = builder.ins().icmp(IntCC::SignedLessThan, iv, nv);
            builder.ins().brif(cmp, body, &[], done, &[]);
            builder.switch_to_block(body);
            let av = builder.use_var(local_vars[acc]);
            let iv2 = builder.use_var(local_vars[idx]);
            let nav = builder.ins().iadd(av, iv2);
            let niv = builder.ins().iadd_imm_s(iv2, 1);
            builder.def_var(local_vars[acc], nav);
            builder.def_var(local_vars[idx], niv);
            builder.ins().jump(hdr, &[]);
        }
        MOP_I64_BRANCH_MOD2_ACCUM_STEP1 => {
            let (acc, idx, lim) = (insn.a as usize, insn.b as usize, insn.c as usize);
            builder.ins().jump(hdr, &[]);
            builder.switch_to_block(hdr);
            let iv = builder.use_var(local_vars[idx]);
            let nv = builder.use_var(local_vars[lim]);
            let cmp = builder.ins().icmp(IntCC::SignedLessThan, iv, nv);
            builder.ins().brif(cmp, body, &[], done, &[]);
            builder.switch_to_block(body);
            let av = builder.use_var(local_vars[acc]);
            let iv2 = builder.use_var(local_vars[idx]);
            let bit = builder.ins().band_imm_s(iv2, 1);
            let is_even = builder.ins().icmp_imm_s(IntCC::Equal, bit, 0);
            let three = builder.ins().iconst(types::I64, 3);
            let one = builder.ins().iconst(types::I64, 1);
            let delta = builder.ins().select(is_even, three, one);
            let nav = builder.ins().iadd(av, delta);
            let niv = builder.ins().iadd_imm_s(iv2, 1);
            builder.def_var(local_vars[acc], nav);
            builder.def_var(local_vars[idx], niv);
            builder.ins().jump(hdr, &[]);
        }
        MOP_I64_LIST_MOD_ACCUM_STEP1 => {
            let (acc, idx) = (insn.a as usize, insn.b as usize);
            let list_slot = (insn.c & 0xffff) as usize;
            let lim = ((insn.c >> 16) & 0xffff) as usize;
            let mem = fast_mem();
            let list_ptr = builder.use_var(local_vars[list_slot]);
            let data_ptr = builder.ins().load(ptr_ty, mem, list_ptr, 0);
            let list_len = builder.ins().load(types::I64, mem, list_ptr, 8);
            builder.ins().jump(hdr, &[]);
            builder.switch_to_block(hdr);
            let iv = builder.use_var(local_vars[idx]);
            let nv = builder.use_var(local_vars[lim]);
            let cmp = builder.ins().icmp(IntCC::SignedLessThan, iv, nv);
            builder.ins().brif(cmp, body, &[], done, &[]);
            builder.switch_to_block(body);
            let av = builder.use_var(local_vars[acc]);
            let iv2 = builder.use_var(local_vars[idx]);
            let rem = builder.ins().srem(iv2, list_len);
            let is_neg = builder.ins().icmp_imm_s(IntCC::SignedLessThan, rem, 0);
            let adj = builder.ins().iadd(rem, list_len);
            let pos = builder.ins().select(is_neg, adj, rem);
            let off = builder.ins().ishl_imm_s(pos, 3);
            let addr = builder.ins().iadd(data_ptr, off);
            let elem = builder.ins().load(types::I64, mem, addr, 0);
            let nav = builder.ins().iadd(av, elem);
            let niv = builder.ins().iadd_imm_s(iv2, 1);
            builder.def_var(local_vars[acc], nav);
            builder.def_var(local_vars[idx], niv);
            builder.ins().jump(hdr, &[]);
        }
        _ => unreachable!(),
    }
    builder.switch_to_block(done);
}

pub fn emit_call<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    ir: &ProgramIr,
    func_ids: &[FuncId],
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    argc: usize,
    callee_below_args: bool,
    stack: &mut Vec<SVal>,
) -> Result<(), String> {
    let (callee, raw_args) = if callee_below_args {
        let mut raw = Vec::with_capacity(argc);
        for _ in 0..argc {
            raw.push(stack.pop().ok_or("call_val arg underflow")?);
        }
        raw.reverse();
        let c = stack.pop().ok_or("call_val callee underflow")?;
        (c, raw)
    } else {
        let c = stack.pop().ok_or("call underflow")?;
        let mut raw = Vec::with_capacity(argc);
        for _ in 0..argc {
            raw.push(stack.pop().ok_or("call arg underflow")?);
        }
        raw.reverse();
        (c, raw)
    };
    let cfid = match callee.ty {
        Ty::Func(id) => id,
        _ => return Err("indirect call unsupported".into()),
    };

    let callee_ir: &FuncIr = &ir.funcs[cfid];
    let mut cl_args = Vec::with_capacity(argc);
    for (i, arg) in raw_args.into_iter().enumerate() {
        let exp = callee_ir.param_types[i];
        if arg.ty == Ty::I64 && exp == Ty::F64 {
            cl_args.push(builder.ins().fcvt_from_sint(types::F64, arg.val));
        } else {
            cl_args.push(arg.val);
            if exp == Ty::Str {
                cl_args.push(arg.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0)));
            }
        }
    }
    let fref = get_fref(module, builder, rt_refs, func_ids[cfid]);
    let call = builder.ins().call(fref, &cl_args);
    let ret_ty = callee_ir.ret_type;
    if ret_ty == Ty::None {
        let z = builder.ins().iconst(types::I64, 0);
        stack.push(SVal { ty: Ty::None, val: z, len: None });
    } else if ret_ty == Ty::Str {
        let res = builder.inst_results(call);
        stack.push(SVal { ty: Ty::Str, val: res[0], len: Some(res[1]) });
    } else {
        stack.push(SVal { ty: ret_ty, val: builder.inst_results(call)[0], len: None });
    }
    Ok(())
}

pub fn pack_stack_args(
    builder: &mut FunctionBuilder,
    stack: &[SVal],
    target_tys: Option<&[Ty]>,
) -> Vec<BlockArg> {
    let mut out = Vec::with_capacity(stack.len());
    for (i, sv) in stack.iter().enumerate() {
        let target_ty = target_tys.and_then(|ts| ts.get(i).copied()).unwrap_or(sv.ty);
        let v = if sv.ty == Ty::I64 && target_ty == Ty::F64 {
            builder.ins().fcvt_from_sint(types::F64, sv.val)
        } else {
            sv.val
        };
        out.push(v.into());
        if target_ty == Ty::Str {
            let lv = sv.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0));
            out.push(lv.into());
        }
    }
    out
}
