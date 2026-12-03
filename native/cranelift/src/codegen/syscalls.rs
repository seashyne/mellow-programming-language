use crate::codegen::lists::emit_setitem;
use crate::codegen::runtime::{coerce_to_f64, fast_mem, get_fref, RtFuncs, SVal};
use crate::ffi::*;
use crate::types::Ty;
use cranelift_codegen::ir::{types, FuncRef, InstBuilder};
use cranelift_frontend::FunctionBuilder;
use cranelift_module::{FuncId, Module};
use std::collections::HashMap;

pub fn emit_syscall<M: Module>(
    module: &mut M,
    builder: &mut FunctionBuilder,
    rt: &RtFuncs,
    rt_refs: &mut HashMap<FuncId, FuncRef>,
    sys_id: i32,
    args: &[SVal],
) -> Result<SVal, String> {
    let none_val = |b: &mut FunctionBuilder| SVal {
        ty: Ty::None,
        val: b.ins().iconst(types::I64, 0),
        len: None,
    };

    match sys_id {
        SYS_PRINT => {
            let sp = get_fref(module, builder, rt_refs, rt.print_space);
            let nl = get_fref(module, builder, rt_refs, rt.print_nl);
            for (i, a) in args.iter().enumerate() {
                if i > 0 {
                    builder.ins().call(sp, &[]);
                }
                match a.ty {
                    Ty::I64 => {
                        let r = get_fref(module, builder, rt_refs, rt.print_i64);
                        builder.ins().call(r, &[a.val]);
                    }
                    Ty::F64 => {
                        let r = get_fref(module, builder, rt_refs, rt.print_f64);
                        builder.ins().call(r, &[a.val]);
                    }
                    Ty::Bool => {
                        let r = get_fref(module, builder, rt_refs, rt.print_bool);
                        builder.ins().call(r, &[a.val]);
                    }
                    Ty::Str => {
                        let r = get_fref(module, builder, rt_refs, rt.print_str);
                        let lv = a.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0));
                        builder.ins().call(r, &[a.val, lv]);
                    }
                    _ => {
                        let r = get_fref(module, builder, rt_refs, rt.print_none);
                        builder.ins().call(r, &[]);
                    }
                }
            }
            builder.ins().call(nl, &[]);
            Ok(none_val(builder))
        }
        SYS_LEN | SYS_LIST_LEN => {
            let a = args[0];
            let v = match a.ty {
                Ty::I64List | Ty::F64List => {
                    builder.ins().load(types::I64, fast_mem(), a.val, 8)
                }
                Ty::Str => a.len.unwrap_or_else(|| builder.ins().iconst(types::I64, 0)),
                _ => builder.ins().iconst(types::I64, 0),
            };
            Ok(SVal { ty: Ty::I64, val: v, len: None })
        }
        SYS_LIST_PUSH => {
            let (list, item) = (args[0], args[1]);
            match list.ty {
                Ty::I64List => {
                    let r = get_fref(module, builder, rt_refs, rt.i64list_push);
                    builder.ins().call(r, &[list.val, item.val]);
                }
                Ty::F64List => {
                    let fv = coerce_to_f64(builder, item);
                    let r = get_fref(module, builder, rt_refs, rt.f64list_push);
                    builder.ins().call(r, &[list.val, fv]);
                }
                _ => return Err("unsupported list.push".into()),
            }
            Ok(list)
        }
        SYS_LIST_SET => {
            emit_setitem(module, builder, rt, rt_refs, args[0], args[1], args[2])?;
            Ok(args[0])
        }
        SYS_CLOCK_MS => {
            let r = get_fref(module, builder, rt_refs, rt.clock_ms);
            let call = builder.ins().call(r, &[]);
            Ok(SVal { ty: Ty::I64, val: builder.inst_results(call)[0], len: None })
        }
        SYS_ABS => {
            let a = args[0];
            if a.ty == Ty::I64 {
                Ok(SVal { ty: Ty::I64, val: builder.ins().iabs(a.val), len: None })
            } else {
                let fa = coerce_to_f64(builder, a);
                Ok(SVal { ty: Ty::F64, val: builder.ins().fabs(fa), len: None })
            }
        }
        SYS_FLOOR => {
            let fa = coerce_to_f64(builder, args[0]);
            let fl = builder.ins().floor(fa);
            Ok(SVal { ty: Ty::I64, val: builder.ins().fcvt_to_sint(types::I64, fl), len: None })
        }
        SYS_CEIL => {
            let fa = coerce_to_f64(builder, args[0]);
            let ce = builder.ins().ceil(fa);
            Ok(SVal { ty: Ty::I64, val: builder.ins().fcvt_to_sint(types::I64, ce), len: None })
        }
        SYS_SQRT => {
            let fa = coerce_to_f64(builder, args[0]);
            Ok(SVal { ty: Ty::F64, val: builder.ins().sqrt(fa), len: None })
        }
        SYS_MIN | SYS_MAX => {
            let (a, b) = (args[0], args[1]);
            let common = a.ty.numeric_common(b.ty).unwrap_or(Ty::F64);
            if common == Ty::I64 {
                let v = if sys_id == SYS_MIN {
                    builder.ins().smin(a.val, b.val)
                } else {
                    builder.ins().smax(a.val, b.val)
                };
                Ok(SVal { ty: Ty::I64, val: v, len: None })
            } else {
                let (fa, fb) = (coerce_to_f64(builder, a), coerce_to_f64(builder, b));
                let v = if sys_id == SYS_MIN {
                    builder.ins().fmin(fa, fb)
                } else {
                    builder.ins().fmax(fa, fb)
                };
                Ok(SVal { ty: Ty::F64, val: v, len: None })
            }
        }
        SYS_CLAMP => {
            let x = coerce_to_f64(builder, args[0]);
            let lo = coerce_to_f64(builder, args[1]);
            let hi = coerce_to_f64(builder, args[2]);
            let t = builder.ins().fmax(x, lo);
            Ok(SVal { ty: Ty::F64, val: builder.ins().fmin(t, hi), len: None })
        }
        SYS_LERP => {
            let a = coerce_to_f64(builder, args[0]);
            let b = coerce_to_f64(builder, args[1]);
            let t = coerce_to_f64(builder, args[2]);
            let d = builder.ins().fsub(b, a);
            let p = builder.ins().fmul(d, t);
            Ok(SVal { ty: Ty::F64, val: builder.ins().fadd(a, p), len: None })
        }
        SYS_TO_INT => {
            let a = args[0];
            let v = match a.ty {
                Ty::F64 => builder.ins().fcvt_to_sint(types::I64, a.val),
                Ty::Bool => builder.ins().uextend(types::I64, a.val),
                _ => a.val,
            };
            Ok(SVal { ty: Ty::I64, val: v, len: None })
        }
        SYS_TO_FLOAT => Ok(SVal { ty: Ty::F64, val: coerce_to_f64(builder, args[0]), len: None }),
        SYS_ROUND => {
            let fa = coerce_to_f64(builder, args[0]);
            let r = get_fref(module, builder, rt_refs, rt.round);
            let call = builder.ins().call(r, &[fa]);
            Ok(SVal { ty: Ty::F64, val: builder.inst_results(call)[0], len: None })
        }
        SYS_POW => {
            let (fa, fb) = (coerce_to_f64(builder, args[0]), coerce_to_f64(builder, args[1]));
            let r = get_fref(module, builder, rt_refs, rt.pow_f64);
            let call = builder.ins().call(r, &[fa, fb]);
            Ok(SVal { ty: Ty::F64, val: builder.inst_results(call)[0], len: None })
        }
        SYS_SIN | SYS_COS | SYS_TAN => {
            let fa = coerce_to_f64(builder, args[0]);
            let fid = match sys_id {
                SYS_SIN => rt.sin,
                SYS_COS => rt.cos,
                _ => rt.tan,
            };
            let r = get_fref(module, builder, rt_refs, fid);
            let call = builder.ins().call(r, &[fa]);
            Ok(SVal { ty: Ty::F64, val: builder.inst_results(call)[0], len: None })
        }
        SYS_EXIT => {
            let code = args
                .first()
                .map(|a| a.val)
                .unwrap_or_else(|| builder.ins().iconst(types::I64, 0));
            let r = get_fref(module, builder, rt_refs, rt.exit);
            builder.ins().call(r, &[code]);
            Ok(none_val(builder))
        }
        _ => Err(format!("unsupported syscall {}", sys_id)),
    }
}
