use crate::codegen::runtime::{coerce_to_f64, fast_mem, get_fref, RtFuncs, SVal};
use crate::types::Ty;
use cranelift_codegen::ir::condcodes::IntCC;
use cranelift_codegen::ir::{types, FuncRef, InstBuilder, TrapCode, Value};
use cranelift_frontend::FunctionBuilder;
use cranelift_module::{FuncId, Module};
use std::collections::HashMap;

pub fn emit_build_list<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    rt: &RtFuncs,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    elems: Vec<SVal>,
) -> SVal {
    let is_f64 = elems.iter().any(|e| e.ty == Ty::F64);
    let cap_v = builder.ins().iconst(types::I64, elems.len().max(4) as i64);
    if is_f64 {
        let new_ref = get_fref(module, builder, rt_refs, rt.f64list_new);
        let push_ref = get_fref(module, builder, rt_refs, rt.f64list_push);
        let call = builder.ins().call(new_ref, &[cap_v]);
        let lptr = builder.inst_results(call)[0];
        for e in elems {
            let fv = coerce_to_f64(builder, e);
            builder.ins().call(push_ref, &[lptr, fv]);
        }
        SVal { ty: Ty::F64List, val: lptr, len: None }
    } else {
        let new_ref = get_fref(module, builder, rt_refs, rt.i64list_new);
        let push_ref = get_fref(module, builder, rt_refs, rt.i64list_push);
        let call = builder.ins().call(new_ref, &[cap_v]);
        let lptr = builder.inst_results(call)[0];
        for e in elems {
            builder.ins().call(push_ref, &[lptr, e.val]);
        }
        SVal { ty: Ty::I64List, val: lptr, len: None }
    }
}

fn emit_checked_elem_addr<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    ptr_ty: types::Type,
    list_ptr: Value,
    idx_i64: Value,
    oob_fn: FuncId,
    oob_args: &[Value],
    rt_refs: &mut HashMap<FuncId, FuncRef>,
) -> Value {
    let data_ptr = builder.ins().load(ptr_ty, fast_mem(), list_ptr, 0);
    let len_v = builder.ins().load(types::I64, fast_mem(), list_ptr, 8);
    let is_neg = builder.ins().icmp_imm_s(IntCC::SignedLessThan, idx_i64, 0);
    let adj = builder.ins().iadd(idx_i64, len_v);
    let norm = builder.ins().select(is_neg, adj, idx_i64);
    let in_bounds = builder.ins().icmp(IntCC::UnsignedLessThan, norm, len_v);
    let ok_blk = builder.create_block();
    let oob_blk = builder.create_block();
    builder.ins().brif(in_bounds, ok_blk, &[], oob_blk, &[]);
    builder.switch_to_block(oob_blk);
    let fref = get_fref(module, builder, rt_refs, oob_fn);
    builder.ins().call(fref, oob_args);
    builder.ins().trap(TrapCode::unwrap_user(2));
    builder.switch_to_block(ok_blk);
    let off = builder.ins().ishl_imm_s(norm, 3);
    builder.ins().iadd(data_ptr, off)
}

pub fn emit_getitem<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    rt: &RtFuncs,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    cont: SVal,
    idx_v: SVal,
) -> Result<SVal, String> {
    let ptr_ty = module.target_config().pointer_type();
    let idx_i64 = if idx_v.ty == Ty::F64 {
        builder.ins().fcvt_to_sint(types::I64, idx_v.val)
    } else {
        idx_v.val
    };
    match cont.ty {
        Ty::I64List => {
            let addr = emit_checked_elem_addr(
                module,
                builder,
                ptr_ty,
                cont.val,
                idx_i64,
                rt.i64list_get,
                &[cont.val, idx_i64],
                rt_refs,
            );
            let val = builder.ins().load(types::I64, fast_mem(), addr, 0);
            Ok(SVal { ty: Ty::I64, val, len: None })
        }
        Ty::F64List => {
            let addr = emit_checked_elem_addr(
                module,
                builder,
                ptr_ty,
                cont.val,
                idx_i64,
                rt.f64list_get,
                &[cont.val, idx_i64],
                rt_refs,
            );
            let val = builder.ins().load(types::F64, fast_mem(), addr, 0);
            Ok(SVal { ty: Ty::F64, val, len: None })
        }
        _ => Err("unsupported GETITEM container".into()),
    }
}

pub fn emit_setitem<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    rt: &RtFuncs,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    list: SVal,
    idx: SVal,
    item: SVal,
) -> Result<(), String> {
    let ptr_ty = module.target_config().pointer_type();
    let idx_i64 = if idx.ty == Ty::F64 {
        builder.ins().fcvt_to_sint(types::I64, idx.val)
    } else {
        idx.val
    };
    match list.ty {
        Ty::I64List => {
            let addr = emit_checked_elem_addr(
                module,
                builder,
                ptr_ty,
                list.val,
                idx_i64,
                rt.i64list_set,
                &[list.val, idx_i64, item.val],
                rt_refs,
            );
            builder.ins().store(fast_mem(), item.val, addr, 0);
            Ok(())
        }
        Ty::F64List => {
            let fv = coerce_to_f64(builder, item);
            let addr = emit_checked_elem_addr(
                module,
                builder,
                ptr_ty,
                list.val,
                idx_i64,
                rt.f64list_set,
                &[list.val, idx_i64, fv],
                rt_refs,
            );
            builder.ins().store(fast_mem(), fv, addr, 0);
            Ok(())
        }
        _ => Err("unsupported list.set".into()),
    }
}
