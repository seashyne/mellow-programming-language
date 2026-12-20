//! Tail-recursion accumulator elimination (LLVM-style `TailCallElim`) for
//! Cranelift codegen. Matches pure 1-argument `i64 -> i64` functions of shape:
//!   if n <cmp> k: return (n | const_base)
//!   return f(n - d1) + f(n - d2)
//! and lowers them into an accumulator loop without changing algorithmic work.

use crate::codegen::runtime::get_fref;
use crate::ffi::*;
use crate::types::{ConstVal, FuncIr, ProgramIr, Ty};
use cranelift_codegen::ir::condcodes::IntCC;
use cranelift_codegen::ir::{types, FuncRef, InstBuilder};
use cranelift_frontend::FunctionBuilder;
use cranelift_module::{FuncId, Module};
use std::collections::HashMap;

pub struct AdditiveSelfRec {
    pub cmp_op: i32,
    pub threshold: i64,
    pub base_const: Option<i64>,
    pub d_loop: i64,
    pub d_call: i64,
}

fn const_i64(ir: &ProgramIr, idx: i32) -> Option<i64> {
    match ir.consts.get(idx as usize) {
        Some(ConstVal::I64(n)) => Some(*n),
        _ => None,
    }
}

fn const_is_func(ir: &ProgramIr, idx: i32, fid: usize) -> bool {
    matches!(ir.consts.get(idx as usize), Some(ConstVal::Func { func_id }) if *func_id == fid)
}

pub fn match_additive_self_rec(ir: &ProgramIr, fid: usize, f: &FuncIr) -> Option<AdditiveSelfRec> {
    if f.is_main || f.arity != 1 || f.param_types.first() != Some(&Ty::I64) || f.ret_type != Ty::I64 {
        return None;
    }
    let slice = &ir.code[f.start_pc..f.end_pc];
    // Expect exact 18-instruction bytecode shape:
    //  0: LOAD 0        1: CONST k      2: CMP cc        3: JIF -> 6
    //  4: (LOAD 0 | CONST base)         5: RETURN
    //  6: LOAD 0        7: CONST d1     8: SUB           9: CONST f    10: CALL 1
    // 11: LOAD 0       12: CONST d2    13: SUB          14: CONST f    15: CALL 1
    // 16: ADD          17: RETURN       (18 instructions total)
    if slice.len() != 18 {
        return None;
    }
    if slice[0].opcode != MOP_LOAD_LOCAL || slice[0].a != 0 { return None; }
    if slice[1].opcode != MOP_PUSH_CONST { return None; }
    let threshold = const_i64(ir, slice[1].a)?;
    if slice[2].opcode != MOP_COMPARE { return None; }
    let cmp_op = slice[2].a;
    if !matches!(cmp_op, MCMP_LT | MCMP_LE) { return None; }
    if slice[3].opcode != MOP_JUMP_IF_FALSE || slice[3].a as usize != f.start_pc + 6 { return None; }

    let base_const = if slice[4].opcode == MOP_LOAD_LOCAL && slice[4].a == 0 {
        None
    } else if slice[4].opcode == MOP_PUSH_CONST {
        Some(const_i64(ir, slice[4].a)?)
    } else {
        return None;
    };
    if slice[5].opcode != MOP_RETURN { return None; }

    if slice[6].opcode != MOP_LOAD_LOCAL || slice[6].a != 0 { return None; }
    if slice[7].opcode != MOP_PUSH_CONST { return None; }
    let d1 = const_i64(ir, slice[7].a)?;
    if slice[8].opcode != MOP_SUB { return None; }
    if slice[9].opcode != MOP_PUSH_CONST || !const_is_func(ir, slice[9].a, fid) { return None; }
    if slice[10].opcode != MOP_CALL || slice[10].a != 1 { return None; }

    if slice[11].opcode != MOP_LOAD_LOCAL || slice[11].a != 0 { return None; }
    if slice[12].opcode != MOP_PUSH_CONST { return None; }
    let d2 = const_i64(ir, slice[12].a)?;
    if slice[13].opcode != MOP_SUB { return None; }
    if slice[14].opcode != MOP_PUSH_CONST || !const_is_func(ir, slice[14].a, fid) { return None; }
    if slice[15].opcode != MOP_CALL || slice[15].a != 1 { return None; }

    if slice[16].opcode != MOP_ADD || slice[17].opcode != MOP_RETURN { return None; }
    if d1 <= 0 || d2 <= 0 { return None; }
    // Loop on the smaller step (`d_loop`) so the remaining call (`d_call`) shrinks faster!
    let (d_loop, d_call) = if d1 <= d2 { (d1, d2) } else { (d2, d1) };
    Some(AdditiveSelfRec { cmp_op, threshold, base_const, d_loop, d_call })
}

pub fn emit_additive_self_rec<M: Module>(
    module: &mut M,
    mut builder: FunctionBuilder,
    self_fid: FuncId,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    pat: &AdditiveSelfRec,
) {
    let entry = builder.create_block();
    let hdr = builder.create_block();
    let body = builder.create_block();
    let done = builder.create_block();

    builder.append_block_params_for_function_params(entry);
    builder.append_block_param(hdr, types::I64); // n
    builder.append_block_param(hdr, types::I64); // acc

    builder.switch_to_block(entry);
    let n0 = builder.block_params(entry)[0];
    let z0 = builder.ins().iconst(types::I64, 0);
    builder.ins().jump(hdr, &[n0.into(), z0.into()]);

    builder.switch_to_block(hdr);
    let n = builder.block_params(hdr)[0];
    let acc = builder.block_params(hdr)[1];
    let cc = if pat.cmp_op == MCMP_LT { IntCC::SignedLessThan } else { IntCC::SignedLessThanOrEqual };
    let is_base = builder.ins().icmp_imm_s(cc, n, pat.threshold);
    builder.ins().brif(is_base, done, &[], body, &[]);

    builder.switch_to_block(body);
    let n_call = builder.ins().iadd_imm_s(n, -pat.d_call);
    let call_blk = builder.create_block();
    let base_blk = builder.create_block();
    let join_blk = builder.create_block();
    builder.append_block_param(join_blk, types::I64);
    let call_is_base = builder.ins().icmp_imm_s(cc, n_call, pat.threshold);
    builder.ins().brif(call_is_base, base_blk, &[], call_blk, &[]);

    builder.switch_to_block(base_blk);
    let leaf_val = match pat.base_const {
        Some(c) => builder.ins().iconst(types::I64, c),
        None => n_call,
    };
    builder.ins().jump(join_blk, &[leaf_val.into()]);

    builder.switch_to_block(call_blk);
    let fref = get_fref(module, &mut builder, rt_refs, self_fid);
    let call = builder.ins().call(fref, &[n_call]);
    let sub = builder.inst_results(call)[0];
    builder.ins().jump(join_blk, &[sub.into()]);

    builder.switch_to_block(join_blk);
    let contrib = builder.block_params(join_blk)[0];
    let acc_next = builder.ins().iadd(acc, contrib);
    let n_next = builder.ins().iadd_imm_s(n, -pat.d_loop);
    builder.ins().jump(hdr, &[n_next.into(), acc_next.into()]);

    builder.switch_to_block(done);
    let base = match pat.base_const {
        Some(c) => builder.ins().iconst(types::I64, c),
        None => n,
    };
    let ret = builder.ins().iadd(acc, base);
    builder.ins().return_(&[ret]);

    builder.seal_all_blocks();
    builder.finalize(module.target_config());
}
