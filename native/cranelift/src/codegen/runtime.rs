use crate::types::Ty;
use cranelift_codegen::ir::condcodes::{FloatCC, IntCC};
use cranelift_codegen::ir::{types, AbiParam, FuncRef, InstBuilder, MachMemFlags, Value};
use cranelift_frontend::FunctionBuilder;
use cranelift_module::{FuncId, Linkage, Module};
use std::collections::HashMap;

pub fn fast_mem() -> MachMemFlags {
    MachMemFlags::trusted()
}

#[derive(Clone, Copy)]
pub struct SVal {
    pub ty: Ty,
    pub val: Value,
    pub len: Option<Value>,
}

pub struct RtFuncs {
    pub print_i64: FuncId,
    pub print_f64: FuncId,
    pub print_bool: FuncId,
    pub print_none: FuncId,
    pub print_str: FuncId,
    pub print_space: FuncId,
    pub print_nl: FuncId,
    pub clock_ms: FuncId,
    pub pow_i64: FuncId,
    pub pow_f64: FuncId,
    pub sin: FuncId,
    pub cos: FuncId,
    pub tan: FuncId,
    pub round: FuncId,
    pub exit: FuncId,
    pub i64list_new: FuncId,
    pub i64list_push: FuncId,
    pub i64list_get: FuncId,
    pub i64list_set: FuncId,
    pub f64list_new: FuncId,
    pub f64list_push: FuncId,
    pub f64list_get: FuncId,
    pub f64list_set: FuncId,
}

pub fn cl_ty(ty: Ty, ptr_ty: types::Type) -> types::Type {
    match ty {
        Ty::I64 | Ty::None | Ty::Unknown => types::I64,
        Ty::F64 => types::F64,
        Ty::Bool => types::I8,
        Ty::Str | Ty::I64List | Ty::F64List | Ty::Func(_) => ptr_ty,
    }
}

pub fn coerce_to_f64(builder: &mut FunctionBuilder, v: SVal) -> Value {
    match v.ty {
        Ty::F64 => v.val,
        Ty::I64 => builder.ins().fcvt_from_sint(types::F64, v.val),
        _ => builder.ins().f64const(0.0),
    }
}

pub fn to_bool_i8(builder: &mut FunctionBuilder, v: SVal) -> Value {
    match v.ty {
        Ty::Bool => v.val,
        Ty::I64 => builder.ins().icmp_imm_s(IntCC::NotEqual, v.val, 0),
        Ty::F64 => {
            let z = builder.ins().f64const(0.0);
            builder.ins().fcmp(FloatCC::NotEqual, v.val, z)
        }
        Ty::None => builder.ins().iconst(types::I8, 0),
        _ => builder.ins().iconst(types::I8, 1),
    }
}

pub fn get_fref<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    cache: &mut HashMap<FuncId, FuncRef>,
    fid: FuncId,
) -> FuncRef {
    *cache
        .entry(fid)
        .or_insert_with(|| module.declare_func_in_func(fid, builder.func))
}

fn declare_rt<M: Module>(
    module: &mut M,
    name: &str,
    params: &[types::Type],
    rets: &[types::Type],
) -> Result<FuncId, String> {
    let mut sig = module.make_signature();
    for &p in params {
        sig.params.push(AbiParam::new(p));
    }
    for &r in rets {
        sig.returns.push(AbiParam::new(r));
    }
    module
        .declare_function(name, Linkage::Import, &sig)
        .map_err(|e| format!("declare rt {}: {}", name, e))
}

pub fn declare_runtime_helpers<M: Module>(module: &mut M) -> Result<RtFuncs, String> {
    let ptr = module.target_config().pointer_type();
    Ok(RtFuncs {
        print_i64: declare_rt(module, "mellow_cl_print_i64", &[types::I64], &[])?,
        print_f64: declare_rt(module, "mellow_cl_print_f64", &[types::F64], &[])?,
        print_bool: declare_rt(module, "mellow_cl_print_bool", &[types::I8], &[])?,
        print_none: declare_rt(module, "mellow_cl_print_none", &[], &[])?,
        print_str: declare_rt(module, "mellow_cl_print_str", &[ptr, types::I64], &[])?,
        print_space: declare_rt(module, "mellow_cl_print_space", &[], &[])?,
        print_nl: declare_rt(module, "mellow_cl_print_nl", &[], &[])?,
        clock_ms: declare_rt(module, "mellow_cl_clock_ms", &[], &[types::I64])?,
        pow_i64: declare_rt(module, "mellow_cl_pow_i64", &[types::I64, types::I64], &[types::I64])?,
        pow_f64: declare_rt(module, "mellow_cl_pow_f64", &[types::F64, types::F64], &[types::F64])?,
        sin: declare_rt(module, "mellow_cl_sin", &[types::F64], &[types::F64])?,
        cos: declare_rt(module, "mellow_cl_cos", &[types::F64], &[types::F64])?,
        tan: declare_rt(module, "mellow_cl_tan", &[types::F64], &[types::F64])?,
        round: declare_rt(module, "mellow_cl_round", &[types::F64], &[types::F64])?,
        exit: declare_rt(module, "mellow_cl_exit", &[types::I64], &[])?,
        i64list_new: declare_rt(module, "mellow_cl_i64list_new", &[types::I64], &[ptr])?,
        i64list_push: declare_rt(module, "mellow_cl_i64list_push", &[ptr, types::I64], &[])?,
        i64list_get: declare_rt(module, "mellow_cl_i64list_get", &[ptr, types::I64], &[types::I64])?,
        i64list_set: declare_rt(module, "mellow_cl_i64list_set", &[ptr, types::I64, types::I64], &[])?,
        f64list_new: declare_rt(module, "mellow_cl_f64list_new", &[types::I64], &[ptr])?,
        f64list_push: declare_rt(module, "mellow_cl_f64list_push", &[ptr, types::F64], &[])?,
        f64list_get: declare_rt(module, "mellow_cl_f64list_get", &[ptr, types::I64], &[types::F64])?,
        f64list_set: declare_rt(module, "mellow_cl_f64list_set", &[ptr, types::I64, types::F64], &[])?,
    })
}
