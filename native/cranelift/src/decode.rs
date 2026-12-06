use crate::ffi::*;
use crate::types::{ConstVal, FuncIr, ProgramIr, Ty};
use std::collections::{BTreeMap, BTreeSet, HashMap};

fn scan_max_local(code: &[MInstruction], start: usize, end: usize, init: usize) -> usize {
    let mut max_l = init;
    let bump = |m: &mut usize, s: i32| {
        if s >= 0 {
            *m = (*m).max(s as usize + 1);
        }
    };
    for insn in &code[start..end] {
        match insn.opcode {
            MOP_LOAD_LOCAL | MOP_STORE_LOCAL | MOP_I64_ADD_LOCAL_CONST => bump(&mut max_l, insn.a),
            MOP_I64_ADD_LOCAL_LOCAL | MOP_JUMP_IF_LOCAL_I64_LT_FALSE => {
                bump(&mut max_l, insn.a);
                bump(&mut max_l, insn.b);
            }
            MOP_I64_SUM_RANGE_STEP1
            | MOP_I64_BRANCH_MOD2_ACCUM_STEP1
            | MOP_I64_ADD_FUNC_ACCUM_STEP1 => {
                bump(&mut max_l, insn.a);
                bump(&mut max_l, insn.b);
                bump(&mut max_l, insn.c);
            }
            MOP_I64_LIST_MOD_ACCUM_STEP1 => {
                bump(&mut max_l, insn.a);
                bump(&mut max_l, insn.b);
                bump(&mut max_l, insn.c & 0xffff);
                bump(&mut max_l, (insn.c >> 16) & 0xffff);
            }
            _ => {}
        }
    }
    max_l
}

fn compute_block_starts(code: &[MInstruction], f: &mut FuncIr) -> Result<(), String> {
    let len = f.end_pc - f.start_pc;
    let mut starts = BTreeSet::new();
    starts.insert(0usize);
    for rel in 0..len {
        let insn = code[f.start_pc + rel];
        match insn.opcode {
            MOP_JUMP | MOP_JUMP_IF_FALSE => {
                let t = insn.a as isize - f.start_pc as isize;
                if t < 0 || (t as usize) > len {
                    return Err("jump target outside function".into());
                }
                if (t as usize) < len {
                    starts.insert(t as usize);
                }
                if rel + 1 < len {
                    starts.insert(rel + 1);
                }
            }
            MOP_JUMP_IF_LOCAL_I64_LT_FALSE => {
                let t = insn.c as isize - f.start_pc as isize;
                if t < 0 || (t as usize) > len {
                    return Err("fast jump target outside function".into());
                }
                if (t as usize) < len {
                    starts.insert(t as usize);
                }
                if rel + 1 < len {
                    starts.insert(rel + 1);
                }
            }
            MOP_RETURN | MOP_HALT | MOP_STOP => {
                if rel + 1 < len {
                    starts.insert(rel + 1);
                }
            }
            _ => {}
        }
    }
    f.block_starts = starts.into_iter().collect();
    Ok(())
}

pub fn decode_program(prog: &MNativeProgram) -> Result<ProgramIr, String> {
    if prog.code.is_null() || prog.code_len == 0 {
        return Err("empty bytecode".into());
    }
    let code = unsafe { std::slice::from_raw_parts(prog.code, prog.code_len) }.to_vec();
    let raw_consts = if prog.consts.is_null() || prog.const_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(prog.consts, prog.const_len) }
    };

    let main_pc = if code[0].opcode == MOP_JUMP && code[0].a >= 0 {
        code[0].a as usize
    } else {
        0usize
    };
    if main_pc >= code.len() {
        return Err("invalid main entry jump".into());
    }

    let mut func_by_addr: BTreeMap<usize, (u16, u16)> = BTreeMap::new();
    for c in raw_consts {
        if c.tag == MValueTag::Func as u32 {
            let f = c.as_func();
            let addr = f.address as usize;
            if addr < code.len() && addr != main_pc {
                func_by_addr.insert(addr, (f.arity, f.local_count));
            }
        }
    }

    let addrs: Vec<usize> = func_by_addr.keys().copied().collect();
    let mut addr_to_fid: HashMap<usize, usize> = HashMap::new();
    let mut funcs = Vec::with_capacity(addrs.len() + 1);

    for (idx, &addr) in addrs.iter().enumerate() {
        let end_pc = if addr < main_pc {
            if idx + 1 < addrs.len() && addrs[idx + 1] < main_pc {
                addrs[idx + 1]
            } else {
                main_pc
            }
        } else {
            // Inline lambda emitted inside main/function after a jump-over: ends at its MOP_RETURN
            let mut ep = addr;
            while ep < code.len() {
                let op = code[ep].opcode;
                ep += 1;
                if op == MOP_RETURN {
                    break;
                }
            }
            ep
        };
        let (arity, local_count) = func_by_addr[&addr];
        let fid = funcs.len();
        addr_to_fid.insert(addr, fid);
        let max_l = scan_max_local(&code, addr, end_pc, (local_count as usize).max(arity as usize));
        funcs.push(FuncIr {
            name: format!("mellow_fn_{}", fid),
            start_pc: addr,
            end_pc,
            arity: arity as usize,
            local_count: max_l,
            is_main: false,
            param_types: vec![Ty::Unknown; arity as usize],
            ret_type: Ty::Unknown,
            local_types: vec![Ty::Unknown; max_l],
            stack_in: vec![None; end_pc - addr],
            block_starts: Vec::new(),
        });
    }

    let main_id = funcs.len();
    let main_locals = scan_max_local(&code, main_pc, code.len(), 0);
    funcs.push(FuncIr {
        name: "mellow_main".into(),
        start_pc: main_pc,
        end_pc: code.len(),
        arity: 0,
        local_count: main_locals,
        is_main: true,
        param_types: Vec::new(),
        ret_type: Ty::None,
        local_types: vec![Ty::Unknown; main_locals],
        stack_in: vec![None; code.len() - main_pc],
        block_starts: Vec::new(),
    });

    for f in &mut funcs {
        compute_block_starts(&code, f)?;
    }

    let consts = raw_consts
        .iter()
        .map(|c| match c.tag {
            0 => ConstVal::None,
            1 => ConstVal::Bool(c.as_bool()),
            2 => ConstVal::I64(c.as_i64()),
            3 => ConstVal::F64(c.as_f64()),
            4 => ConstVal::Str(unsafe { c.as_str() }.unwrap_or_default()),
            8 => {
                let f = c.as_func();
                addr_to_fid
                    .get(&(f.address as usize))
                    .map(|&func_id| ConstVal::Func { func_id })
                    .unwrap_or(ConstVal::Unsupported)
            }
            _ => ConstVal::Unsupported,
        })
        .collect();

    Ok(ProgramIr {
        code,
        consts,
        funcs,
        main_id,
    })
}
