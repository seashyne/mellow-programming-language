use crate::ffi::MInstruction;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Ty {
    Unknown,
    None,
    Bool,
    I64,
    F64,
    Str,
    I64List,
    F64List,
    Func(usize),
}

impl Ty {
    pub fn join(self, other: Ty) -> Option<Ty> {
        use Ty::*;
        if self == Unknown {
            return Some(other);
        }
        if other == Unknown {
            return Some(self);
        }
        if self == other {
            return Some(self);
        }
        match (self, other) {
            (I64, F64) | (F64, I64) => Some(F64),
            _ => Option::None,
        }
    }

    pub fn is_numeric(self) -> bool {
        matches!(self, Ty::I64 | Ty::F64)
    }

    pub fn numeric_common(self, other: Ty) -> Option<Ty> {
        match (self, other) {
            (Ty::I64, Ty::I64) => Some(Ty::I64),
            (Ty::I64, Ty::F64) | (Ty::F64, Ty::I64) | (Ty::F64, Ty::F64) => Some(Ty::F64),
            _ => None,
        }
    }
}

#[derive(Debug, Clone)]
pub enum ConstVal {
    None,
    Bool(bool),
    I64(i64),
    F64(f64),
    Str(String),
    Func { func_id: usize },
    Unsupported,
}

#[derive(Debug, Clone)]
pub struct FuncIr {
    pub name: String,
    pub start_pc: usize,
    pub end_pc: usize,
    pub arity: usize,
    pub local_count: usize,
    pub is_main: bool,
    pub param_types: Vec<Ty>,
    pub ret_type: Ty,
    pub local_types: Vec<Ty>,
    pub stack_in: Vec<Option<Vec<Ty>>>,
    pub block_starts: Vec<usize>,
}

#[derive(Debug)]
pub struct ProgramIr {
    pub code: Vec<MInstruction>,
    pub consts: Vec<ConstVal>,
    pub funcs: Vec<FuncIr>,
    pub main_id: usize,
}
