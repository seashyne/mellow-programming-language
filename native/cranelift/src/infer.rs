use crate::ffi::*;
use crate::types::{ConstVal, ProgramIr, Ty};

fn infer_syscall(sys_id: i32, arg_tys: &[Ty]) -> Result<Ty, String> {
    let argc = arg_tys.len();
    match sys_id {
        SYS_PRINT => {
            for t in arg_tys {
                if matches!(t, Ty::I64List | Ty::F64List | Ty::Func(_)) {
                    return Err("print of container falls back to VM".into());
                }
            }
            Ok(Ty::None)
        }
        SYS_LEN | SYS_LIST_LEN => {
            if argc != 1 || !matches!(arg_tys[0], Ty::Unknown | Ty::I64List | Ty::F64List | Ty::Str) {
                return Err("unsupported len arg".into());
            }
            Ok(Ty::I64)
        }
        SYS_LIST_PUSH => {
            if argc != 2 {
                return Err("list.push expects 2 args".into());
            }
            match arg_tys[0] {
                Ty::I64List if matches!(arg_tys[1], Ty::I64 | Ty::Unknown) => Ok(Ty::I64List),
                Ty::F64List if arg_tys[1].is_numeric() || arg_tys[1] == Ty::Unknown => Ok(Ty::F64List),
                Ty::Unknown => Ok(Ty::Unknown),
                _ => Err("unsupported list.push types".into()),
            }
        }
        SYS_LIST_SET => {
            if argc != 3 {
                return Err("list.set expects 3 args".into());
            }
            let idx_ok = matches!(arg_tys[1], Ty::I64 | Ty::Unknown);
            match arg_tys[0] {
                Ty::I64List if idx_ok && matches!(arg_tys[2], Ty::I64 | Ty::Unknown) => Ok(Ty::I64List),
                Ty::F64List if idx_ok && (arg_tys[2].is_numeric() || arg_tys[2] == Ty::Unknown) => Ok(Ty::F64List),
                Ty::Unknown => Ok(Ty::Unknown),
                _ => Err("unsupported list.set types".into()),
            }
        }
        SYS_CLOCK_MS => Ok(Ty::I64),
        SYS_ABS => {
            if argc != 1 {
                return Err("abs expects 1 arg".into());
            }
            if arg_tys[0] == Ty::Unknown || arg_tys[0].is_numeric() {
                Ok(arg_tys[0])
            } else {
                Err("abs requires numeric".into())
            }
        }
        SYS_FLOOR | SYS_CEIL => {
            if argc != 1 {
                return Err("floor/ceil expects 1 arg".into());
            }
            Ok(Ty::I64)
        }
        SYS_SQRT | SYS_SIN | SYS_COS | SYS_TAN | SYS_ROUND => {
            if argc != 1 {
                return Err("math unary expects 1 arg".into());
            }
            Ok(Ty::F64)
        }
        SYS_POW => {
            if argc != 2 {
                return Err("math.pow expects 2 args".into());
            }
            Ok(Ty::F64)
        }
        SYS_MIN | SYS_MAX => {
            if argc != 2 {
                return Err("min/max expects 2 args".into());
            }
            if arg_tys[0] == Ty::Unknown || arg_tys[1] == Ty::Unknown {
                Ok(Ty::Unknown)
            } else {
                arg_tys[0]
                    .numeric_common(arg_tys[1])
                    .ok_or_else(|| "min/max requires numeric".into())
            }
        }
        SYS_CLAMP | SYS_LERP => {
            if argc != 3 {
                return Err("clamp/lerp expects 3 args".into());
            }
            Ok(Ty::F64)
        }
        SYS_TO_INT => Ok(Ty::I64),
        SYS_TO_FLOAT => Ok(Ty::F64),
        SYS_EXIT => Ok(Ty::None),
        _ => Err(format!("unsupported syscall {}", sys_id)),
    }
}

fn join_local(ir: &mut ProgramIr, fid: usize, slot: usize, ty: Ty, changed: &mut bool) -> Result<(), String> {
    let joined = ir.funcs[fid].local_types[slot]
        .join(ty)
        .ok_or("polymorphic local variable")?;
    if joined != ir.funcs[fid].local_types[slot] {
        ir.funcs[fid].local_types[slot] = joined;
        *changed = true;
    }
    Ok(())
}

pub fn infer_program_types(ir: &mut ProgramIr) -> Result<(), String> {
    let mut called = vec![false; ir.funcs.len()];
    called[ir.main_id] = true;

    for _ in 0..32 {
        let mut changed = false;

        for fid in 0..ir.funcs.len() {
            if !called[fid] {
                continue;
            }
            let start_pc = ir.funcs[fid].start_pc;
            let len = ir.funcs[fid].end_pc - start_pc;

            for p in 0..ir.funcs[fid].arity {
                let pt = ir.funcs[fid].param_types[p];
                join_local(ir, fid, p, pt, &mut changed)?;
            }
            if ir.funcs[fid].stack_in[0].is_none() {
                ir.funcs[fid].stack_in[0] = Some(Vec::new());
                changed = true;
            }

            let mut wl: Vec<usize> = (0..len)
                .filter(|&r| ir.funcs[fid].stack_in[r].is_some())
                .collect();
            let mut in_wl = vec![false; len];
            for &r in &wl {
                in_wl[r] = true;
            }

            while let Some(rel) = wl.pop() {
                in_wl[rel] = false;
                let mut stack = match ir.funcs[fid].stack_in[rel].clone() {
                    Some(s) => s,
                    None => continue,
                };
                let insn = ir.code[start_pc + rel];
                let mut next: Vec<usize> = Vec::new();
                let mut fallthrough = true;

                match insn.opcode {
                    MOP_HALT | MOP_STOP => fallthrough = false,
                    MOP_PUSH_CONST => {
                        let ty = match ir.consts.get(insn.a as usize) {
                            Some(ConstVal::None) => Ty::None,
                            Some(ConstVal::Bool(_)) => Ty::Bool,
                            Some(ConstVal::I64(_)) => Ty::I64,
                            Some(ConstVal::F64(_)) => Ty::F64,
                            Some(ConstVal::Str(_)) => Ty::Str,
                            Some(ConstVal::Func { func_id }) => Ty::Func(*func_id),
                            _ => return Err("unsupported constant".into()),
                        };
                        stack.push(ty);
                    }
                    MOP_POP => {
                        stack.pop().ok_or("POP underflow")?;
                    }
                    MOP_DUP => {
                        let top = *stack.last().ok_or("DUP underflow")?;
                        stack.push(top);
                    }
                    MOP_LOAD_LOCAL => stack.push(ir.funcs[fid].local_types[insn.a as usize]),
                    MOP_STORE_LOCAL => {
                        let v = stack.pop().ok_or("STORE underflow")?;
                        join_local(ir, fid, insn.a as usize, v, &mut changed)?;
                    }
                    MOP_I64_ADD_LOCAL_CONST => join_local(ir, fid, insn.a as usize, Ty::I64, &mut changed)?,
                    MOP_I64_ADD_LOCAL_LOCAL => {
                        join_local(ir, fid, insn.a as usize, Ty::I64, &mut changed)?;
                        join_local(ir, fid, insn.b as usize, Ty::I64, &mut changed)?;
                    }
                    MOP_I64_SUM_RANGE_STEP1
                    | MOP_I64_BRANCH_MOD2_ACCUM_STEP1
                    | MOP_I64_ADD_FUNC_ACCUM_STEP1 => {
                        for s in [insn.a, insn.b, insn.c] {
                            join_local(ir, fid, s as usize, Ty::I64, &mut changed)?;
                        }
                    }
                    MOP_I64_LIST_MOD_ACCUM_STEP1 => {
                        let list_slot = (insn.c & 0xffff) as usize;
                        let lim_slot = ((insn.c >> 16) & 0xffff) as usize;
                        for s in [insn.a as usize, insn.b as usize, lim_slot] {
                            join_local(ir, fid, s, Ty::I64, &mut changed)?;
                        }
                        join_local(ir, fid, list_slot, Ty::I64List, &mut changed)?;
                    }
                    MOP_ADD | MOP_SUB | MOP_MUL | MOP_MOD | MOP_POW => {
                        let b = stack.pop().ok_or("binop underflow")?;
                        let a = stack.pop().ok_or("binop underflow")?;
                        let res = if a == Ty::Unknown || b == Ty::Unknown {
                            Ty::Unknown
                        } else {
                            a.numeric_common(b).ok_or("non-numeric binop")?
                        };
                        stack.push(res);
                    }
                    MOP_DIV => {
                        let b = stack.pop().ok_or("div underflow")?;
                        let a = stack.pop().ok_or("div underflow")?;
                        if (a != Ty::Unknown && !a.is_numeric()) || (b != Ty::Unknown && !b.is_numeric()) {
                            return Err("non-numeric div".into());
                        }
                        stack.push(Ty::F64);
                    }
                    MOP_BIT_AND | MOP_BIT_OR | MOP_BIT_XOR | MOP_SHL | MOP_SHR => {
                        let b = stack.pop().ok_or("bitop underflow")?;
                        let a = stack.pop().ok_or("bitop underflow")?;
                        if (a != Ty::Unknown && a != Ty::I64) || (b != Ty::Unknown && b != Ty::I64) {
                            return Err("bitwise op requires i64".into());
                        }
                        stack.push(Ty::I64);
                    }
                    MOP_BIT_NOT => {
                        let a = stack.pop().ok_or("bnot underflow")?;
                        if a != Ty::Unknown && a != Ty::I64 {
                            return Err("bitwise not requires i64".into());
                        }
                        stack.push(Ty::I64);
                    }
                    MOP_COMPARE => {
                        let b = stack.pop().ok_or("cmp underflow")?;
                        let a = stack.pop().ok_or("cmp underflow")?;
                        if a != Ty::Unknown && b != Ty::Unknown
                            && a.numeric_common(b).is_none()
                            && !(a == Ty::Bool && b == Ty::Bool)
                        {
                            return Err("unsupported comparison types".into());
                        }
                        stack.push(Ty::Bool);
                    }
                    MOP_BOOL_AND | MOP_BOOL_OR => {
                        stack.pop().ok_or("bool underflow")?;
                        stack.pop().ok_or("bool underflow")?;
                        stack.push(Ty::Bool);
                    }
                    MOP_BOOL_NOT => {
                        stack.pop().ok_or("not underflow")?;
                        stack.push(Ty::Bool);
                    }
                    MOP_JUMP => {
                        fallthrough = false;
                        let t = (insn.a as usize) - start_pc;
                        if t < len {
                            next.push(t);
                        }
                    }
                    MOP_JUMP_IF_FALSE => {
                        stack.pop().ok_or("jif underflow")?;
                        let t = (insn.a as usize) - start_pc;
                        if t < len {
                            next.push(t);
                        }
                    }
                    MOP_JUMP_IF_LOCAL_I64_LT_FALSE => {
                        join_local(ir, fid, insn.a as usize, Ty::I64, &mut changed)?;
                        join_local(ir, fid, insn.b as usize, Ty::I64, &mut changed)?;
                        let t = (insn.c as usize) - start_pc;
                        if t < len {
                            next.push(t);
                        }
                    }
                    MOP_BUILD_LIST => {
                        let mut elem = Ty::Unknown;
                        for _ in 0..(insn.a as usize) {
                            let t = stack.pop().ok_or("build_list underflow")?;
                            elem = elem.join(t).ok_or("heterogeneous list")?;
                        }
                        let lt = match elem {
                            Ty::Unknown | Ty::I64 => Ty::I64List,
                            Ty::F64 => Ty::F64List,
                            _ => return Err("unsupported list element type".into()),
                        };
                        stack.push(lt);
                    }
                    MOP_GETITEM => {
                        let idx = stack.pop().ok_or("getitem underflow")?;
                        let cont = stack.pop().ok_or("getitem underflow")?;
                        if idx != Ty::Unknown && !idx.is_numeric() {
                            return Err("non-numeric index".into());
                        }
                        let res = match cont {
                            Ty::Unknown => Ty::Unknown,
                            Ty::I64List => Ty::I64,
                            Ty::F64List => Ty::F64,
                            _ => return Err("unsupported GETITEM container".into()),
                        };
                        stack.push(res);
                    }
                    MOP_LEN => {
                        let cont = stack.pop().ok_or("len underflow")?;
                        if !matches!(cont, Ty::Unknown | Ty::I64List | Ty::F64List | Ty::Str) {
                            return Err("unsupported LEN container".into());
                        }
                        stack.push(Ty::I64);
                    }
                    MOP_CALL | MOP_CALL_VAL => {
                        let argc = insn.a as usize;
                        let (callee, args) = if insn.opcode == MOP_CALL {
                            let callee = stack.pop().ok_or("call underflow")?;
                            let mut args = vec![Ty::Unknown; argc];
                            for i in (0..argc).rev() {
                                args[i] = stack.pop().ok_or("call arg underflow")?;
                            }
                            (callee, args)
                        } else {
                            let mut args = vec![Ty::Unknown; argc];
                            for i in (0..argc).rev() {
                                args[i] = stack.pop().ok_or("call_val arg underflow")?;
                            }
                            let callee = stack.pop().ok_or("call_val callee underflow")?;
                            (callee, args)
                        };
                        let cfid = match callee {
                            Ty::Func(f) => f,
                            _ => return Err("indirect call unsupported".into()),
                        };
                        if ir.funcs[cfid].arity != argc {
                            return Err("arity mismatch".into());
                        }
                        if !called[cfid] {
                            called[cfid] = true;
                            changed = true;
                        }
                        for i in 0..argc {
                            let j = ir.funcs[cfid].param_types[i]
                                .join(args[i])
                                .ok_or("polymorphic param")?;
                            if j != ir.funcs[cfid].param_types[i] {
                                ir.funcs[cfid].param_types[i] = j;
                                changed = true;
                            }
                        }
                        stack.push(ir.funcs[cfid].ret_type);
                    }
                    MOP_RETURN => {
                        fallthrough = false;
                        let v = stack.pop().unwrap_or(Ty::None);
                        if !ir.funcs[fid].is_main {
                            let j = ir.funcs[fid].ret_type.join(v).ok_or("polymorphic return")?;
                            if j != ir.funcs[fid].ret_type {
                                ir.funcs[fid].ret_type = j;
                                changed = true;
                            }
                        }
                    }
                    MOP_SYSCALL => {
                        let argc = insn.b as usize;
                        let mut args = vec![Ty::Unknown; argc];
                        for i in (0..argc).rev() {
                            args[i] = stack.pop().ok_or("syscall arg underflow")?;
                        }
                        if insn.a >= 10000 {
                            let slot = (insn.a - 10000) as usize;
                            let callee = ir.funcs[fid].local_types.get(slot).copied().unwrap_or(Ty::Unknown);
                            let cfid = match callee {
                                Ty::Func(f) => f,
                                Ty::Unknown => {
                                    // Wait for caller/assignment to propagate callee function type
                                    if insn.c != 0 {
                                        stack.push(Ty::Unknown);
                                    }
                                    if fallthrough && rel + 1 < len {
                                        next.push(rel + 1);
                                    }
                                    for t in next {
                                        if ir.funcs[fid].stack_in[t].is_none() {
                                            ir.funcs[fid].stack_in[t] = Some(stack.clone());
                                            changed = true;
                                            if !in_wl[t] {
                                                wl.push(t);
                                                in_wl[t] = true;
                                            }
                                        }
                                    }
                                    continue;
                                }
                                _ => return Err("dynamic FFI call falls back to VM".into()),
                            };
                            if ir.funcs[cfid].arity != argc {
                                return Err("first-class arity mismatch".into());
                            }
                            if !called[cfid] {
                                called[cfid] = true;
                                changed = true;
                            }
                            for i in 0..argc {
                                let j = ir.funcs[cfid].param_types[i]
                                    .join(args[i])
                                    .ok_or("polymorphic first-class param")?;
                                if j != ir.funcs[cfid].param_types[i] {
                                    ir.funcs[cfid].param_types[i] = j;
                                    changed = true;
                                }
                            }
                            if insn.c != 0 {
                                stack.push(ir.funcs[cfid].ret_type);
                            }
                        } else {
                            let ret = infer_syscall(insn.a, &args)?;
                            if insn.c != 0 {
                                stack.push(ret);
                            }
                        }
                    }
                    op => return Err(format!("unsupported opcode {}", op)),
                }

                if fallthrough && rel + 1 < len {
                    next.push(rel + 1);
                }

                for t in next {
                    match &mut ir.funcs[fid].stack_in[t] {
                        None => {
                            ir.funcs[fid].stack_in[t] = Some(stack.clone());
                            changed = true;
                            if !in_wl[t] {
                                wl.push(t);
                                in_wl[t] = true;
                            }
                        }
                        Some(ex) => {
                            if ex.len() != stack.len() {
                                return Err("stack depth mismatch at merge".into());
                            }
                            let mut mc = false;
                            for i in 0..ex.len() {
                                let j = ex[i].join(stack[i]).ok_or("stack type conflict")?;
                                if j != ex[i] {
                                    ex[i] = j;
                                    mc = true;
                                }
                            }
                            if mc {
                                changed = true;
                                if !in_wl[t] {
                                    wl.push(t);
                                    in_wl[t] = true;
                                }
                            }
                        }
                    }
                }
            }
        }

        if !changed {
            break;
        }
    }

    for (fid, f) in ir.funcs.iter_mut().enumerate() {
        if !called[fid] {
            continue;
        }
        for t in &mut f.param_types {
            if *t == Ty::Unknown {
                *t = Ty::I64;
            }
        }
        if f.ret_type == Ty::Unknown {
            f.ret_type = Ty::None;
        }
        for t in &mut f.local_types {
            if *t == Ty::Unknown {
                *t = Ty::I64;
            }
        }
        for st in f.stack_in.iter().flatten() {
            if st.contains(&Ty::Unknown) {
                return Err("unresolved stack type".into());
            }
        }
    }

    Ok(())
}
