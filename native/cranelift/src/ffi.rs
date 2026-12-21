use std::os::raw::c_char;

#[repr(u32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[allow(dead_code)]
pub enum MValueTag {
    None = 0,
    Bool = 1,
    I64 = 2,
    F64 = 3,
    Str = 4,
    Bytes = 5,
    List = 6,
    Map = 7,
    Func = 8,
    Native = 9,
    Error = 10,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct MFunctionRef {
    pub address: u32,
    pub arity: u16,
    pub local_count: u16,
    pub flags: u16,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct MStringView {
    pub ptr: *const c_char,
    pub len: usize,
}

/// Exact 40-byte layout matching C `MValue` on 64-bit platforms.
#[repr(C, align(8))]
#[derive(Clone, Copy)]
pub struct MValue {
    pub tag: u32,
    pub flags: u32,
    pub payload: [u8; 32],
}

impl MValue {
    pub fn as_i64(&self) -> i64 {
        let mut bytes = [0u8; 8];
        bytes.copy_from_slice(&self.payload[0..8]);
        i64::from_ne_bytes(bytes)
    }

    pub fn as_f64(&self) -> f64 {
        let mut bytes = [0u8; 8];
        bytes.copy_from_slice(&self.payload[0..8]);
        f64::from_ne_bytes(bytes)
    }

    pub fn as_bool(&self) -> bool {
        let mut bytes = [0u8; 4];
        bytes.copy_from_slice(&self.payload[0..4]);
        i32::from_ne_bytes(bytes) != 0
    }

    pub fn as_func(&self) -> MFunctionRef {
        unsafe { std::ptr::read_unaligned(self.payload.as_ptr() as *const MFunctionRef) }
    }

    pub unsafe fn as_str(&self) -> Option<String> {
        let sv = std::ptr::read_unaligned(self.payload.as_ptr() as *const MStringView);
        if sv.ptr.is_null() {
            return Some(String::new());
        }
        let slice = std::slice::from_raw_parts(sv.ptr as *const u8, sv.len);
        Some(String::from_utf8_lossy(slice).into_owned())
    }
}

/// Exact 16-byte layout matching C `MInstruction`.
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct MInstruction {
    pub opcode: u8,
    pub _pad: [u8; 3],
    pub a: i32,
    pub b: i32,
    pub c: i32,
}

/// Exact 72-byte layout matching C `MNativeProgram`.
#[repr(C)]
pub struct MNativeProgram {
    pub code: *const MInstruction,
    pub code_len: usize,
    pub consts: *const MValue,
    pub const_len: usize,
    pub spans: *const u8,
    pub span_len: usize,
    pub source_name: *const c_char,
    pub exports: *const u8,
    pub export_count: usize,
}

// Opcode constants matching `MOpcode` in mellowrt.h
pub const MOP_HALT: u8 = 0;
pub const MOP_PUSH_CONST: u8 = 1;
pub const MOP_LOAD_LOCAL: u8 = 2;
pub const MOP_STORE_LOCAL: u8 = 3;
pub const MOP_ADD: u8 = 4;
pub const MOP_SUB: u8 = 5;
pub const MOP_MUL: u8 = 6;
pub const MOP_DIV: u8 = 7;
pub const MOP_JUMP: u8 = 8;
pub const MOP_JUMP_IF_FALSE: u8 = 9;
pub const MOP_CALL: u8 = 10;
pub const MOP_RETURN: u8 = 11;
pub const MOP_POP: u8 = 12;
pub const MOP_COMPARE: u8 = 13;
pub const MOP_BUILD_LIST: u8 = 14;
pub const MOP_SYSCALL: u8 = 17;
pub const MOP_DUP: u8 = 19;
pub const MOP_MOD: u8 = 20;
pub const MOP_POW: u8 = 21;
pub const MOP_BOOL_AND: u8 = 22;
pub const MOP_BOOL_OR: u8 = 23;
pub const MOP_BOOL_NOT: u8 = 24;
pub const MOP_GETITEM: u8 = 25;
pub const MOP_LEN: u8 = 26;
pub const MOP_CALL_VAL: u8 = 28;
pub const MOP_STOP: u8 = 29;
pub const MOP_I64_ADD_LOCAL_CONST: u8 = 30;
pub const MOP_I64_ADD_LOCAL_LOCAL: u8 = 31;
pub const MOP_JUMP_IF_LOCAL_I64_LT_FALSE: u8 = 32;
pub const MOP_I64_SUM_RANGE_STEP1: u8 = 33;
pub const MOP_I64_BRANCH_MOD2_ACCUM_STEP1: u8 = 34;
pub const MOP_I64_LIST_MOD_ACCUM_STEP1: u8 = 35;
pub const MOP_I64_ADD_FUNC_ACCUM_STEP1: u8 = 36;
pub const MOP_BIT_AND: u8 = 41;
pub const MOP_BIT_OR: u8 = 42;
pub const MOP_BIT_XOR: u8 = 43;
pub const MOP_BIT_NOT: u8 = 44;
pub const MOP_SHL: u8 = 45;
pub const MOP_SHR: u8 = 46;
#[allow(dead_code)]
pub const MOP_LOAD_GLOBAL: u8 = 47;
#[allow(dead_code)]
pub const MOP_STORE_GLOBAL: u8 = 48;
#[allow(dead_code)]
pub const MOP_BUILD_CLOSURE: u8 = 49;

// Compare ops
pub const MCMP_EQ: i32 = 0;
pub const MCMP_NE: i32 = 1;
pub const MCMP_LT: i32 = 2;
pub const MCMP_LE: i32 = 3;
pub const MCMP_GT: i32 = 4;
pub const MCMP_GE: i32 = 5;

// Syscall IDs matching mellowc_modules.c
pub const SYS_PRINT: i32 = 1;
pub const SYS_LEN: i32 = 2;
pub const SYS_CLOCK_MS: i32 = 3;
pub const SYS_ABS: i32 = 7;
pub const SYS_FLOOR: i32 = 8;
pub const SYS_CEIL: i32 = 9;
pub const SYS_SQRT: i32 = 10;
pub const SYS_MIN: i32 = 11;
pub const SYS_MAX: i32 = 12;
pub const SYS_EXIT: i32 = 19;
pub const SYS_CLAMP: i32 = 50;
pub const SYS_LERP: i32 = 51;
pub const SYS_LIST_PUSH: i32 = 220;
pub const SYS_LIST_LEN: i32 = 222;
pub const SYS_LIST_SET: i32 = 227;
pub const SYS_TO_INT: i32 = 259;
pub const SYS_TO_FLOAT: i32 = 260;
pub const SYS_ROUND: i32 = 270;
pub const SYS_POW: i32 = 271;
pub const SYS_SIN: i32 = 272;
pub const SYS_COS: i32 = 273;
pub const SYS_TAN: i32 = 274;
