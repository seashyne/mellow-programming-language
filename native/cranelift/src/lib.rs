mod codegen;
mod decode;
mod ffi;
mod infer;
mod types;

use crate::codegen::compile_program;
use crate::decode::decode_program;
use crate::ffi::MNativeProgram;
use crate::infer::infer_program_types;
use crate::types::ProgramIr;
use cranelift_codegen::settings::{self, Configurable};
use cranelift_jit::{JITBuilder, JITModule};
use cranelift_object::{ObjectBuilder, ObjectModule};
use std::ffi::CStr;
use std::fs::File;
use std::io::Write;
use std::os::raw::{c_char, c_int, c_void};

extern "C" {
    fn mellow_cl_print_i64(v: i64);
    fn mellow_cl_print_f64(v: f64);
    fn mellow_cl_print_bool(v: i8);
    fn mellow_cl_print_none();
    fn mellow_cl_print_str(ptr: *const c_char, len: i64);
    fn mellow_cl_print_space();
    fn mellow_cl_print_nl();
    fn mellow_cl_clock_ms() -> i64;
    fn mellow_cl_pow_i64(base: i64, exp: i64) -> i64;
    fn mellow_cl_pow_f64(base: f64, exp: f64) -> f64;
    fn mellow_cl_sin(x: f64) -> f64;
    fn mellow_cl_cos(x: f64) -> f64;
    fn mellow_cl_tan(x: f64) -> f64;
    fn mellow_cl_round(x: f64) -> f64;
    fn mellow_cl_exit(code: i64);
    fn mellow_cl_i64list_new(cap: i64) -> *mut c_void;
    fn mellow_cl_i64list_push(list: *mut c_void, val: i64);
    fn mellow_cl_i64list_get(list: *mut c_void, idx: i64) -> i64;
    fn mellow_cl_i64list_set(list: *mut c_void, idx: i64, val: i64);
    fn mellow_cl_f64list_new(cap: i64) -> *mut c_void;
    fn mellow_cl_f64list_push(list: *mut c_void, val: f64);
    fn mellow_cl_f64list_get(list: *mut c_void, idx: i64) -> f64;
    fn mellow_cl_f64list_set(list: *mut c_void, idx: i64, val: f64);
}

unsafe fn write_err(err: *mut c_char, err_cap: usize, msg: &str) {
    if err.is_null() || err_cap == 0 {
        return;
    }
    let bytes = msg.as_bytes();
    let n = bytes.len().min(err_cap - 1);
    std::ptr::copy_nonoverlapping(bytes.as_ptr(), err as *mut u8, n);
    *err.add(n) = 0;
}

fn lower_to_ir(prog: &MNativeProgram) -> Result<ProgramIr, String> {
    let mut ir = decode_program(prog)?;
    infer_program_types(&mut ir)?;
    Ok(ir)
}

fn build_native_isa(is_pic: bool) -> Result<std::sync::Arc<dyn cranelift_codegen::isa::TargetIsa>, String> {
    let mut flags = settings::builder();
    flags.set("opt_level", "speed").map_err(|e| format!("opt_level: {}", e))?;
    flags.set("preserve_frame_pointers", "false").map_err(|e| format!("fp: {}", e))?;
    if is_pic {
        flags.set("is_pic", "true").map_err(|e| format!("is_pic: {}", e))?;
    } else {
        flags.set("use_colocated_libcalls", "false").map_err(|e| format!("colocated: {}", e))?;
        flags.set("is_pic", "false").map_err(|e| format!("is_pic: {}", e))?;
    }
    let isa = cranelift_native::builder().map_err(|e| format!("native isa: {}", e))?;
    isa.finish(settings::Flags::new(flags)).map_err(|e| format!("isa finish: {}", e))
}

fn register_jit_symbols(jit: &mut JITBuilder) {
    jit.symbol("mellow_cl_print_i64", mellow_cl_print_i64 as *const u8);
    jit.symbol("mellow_cl_print_f64", mellow_cl_print_f64 as *const u8);
    jit.symbol("mellow_cl_print_bool", mellow_cl_print_bool as *const u8);
    jit.symbol("mellow_cl_print_none", mellow_cl_print_none as *const u8);
    jit.symbol("mellow_cl_print_str", mellow_cl_print_str as *const u8);
    jit.symbol("mellow_cl_print_space", mellow_cl_print_space as *const u8);
    jit.symbol("mellow_cl_print_nl", mellow_cl_print_nl as *const u8);
    jit.symbol("mellow_cl_clock_ms", mellow_cl_clock_ms as *const u8);
    jit.symbol("mellow_cl_pow_i64", mellow_cl_pow_i64 as *const u8);
    jit.symbol("mellow_cl_pow_f64", mellow_cl_pow_f64 as *const u8);
    jit.symbol("mellow_cl_sin", mellow_cl_sin as *const u8);
    jit.symbol("mellow_cl_cos", mellow_cl_cos as *const u8);
    jit.symbol("mellow_cl_tan", mellow_cl_tan as *const u8);
    jit.symbol("mellow_cl_round", mellow_cl_round as *const u8);
    jit.symbol("mellow_cl_exit", mellow_cl_exit as *const u8);
    jit.symbol("mellow_cl_i64list_new", mellow_cl_i64list_new as *const u8);
    jit.symbol("mellow_cl_i64list_push", mellow_cl_i64list_push as *const u8);
    jit.symbol("mellow_cl_i64list_get", mellow_cl_i64list_get as *const u8);
    jit.symbol("mellow_cl_i64list_set", mellow_cl_i64list_set as *const u8);
    jit.symbol("mellow_cl_f64list_new", mellow_cl_f64list_new as *const u8);
    jit.symbol("mellow_cl_f64list_push", mellow_cl_f64list_push as *const u8);
    jit.symbol("mellow_cl_f64list_get", mellow_cl_f64list_get as *const u8);
    jit.symbol("mellow_cl_f64list_set", mellow_cl_f64list_set as *const u8);
}

#[no_mangle]
pub extern "C" fn mellow_cranelift_jit_run(
    prog: *const MNativeProgram,
    err: *mut c_char,
    err_cap: usize,
) -> c_int {
    if prog.is_null() {
        unsafe { write_err(err, err_cap, "null program") };
        return -1;
    }
    let ir = match lower_to_ir(unsafe { &*prog }) {
        Ok(ir) => ir,
        Err(reason) => {
            unsafe { write_err(err, err_cap, &reason) };
            return 0;
        }
    };
    let isa = match build_native_isa(false) {
        Ok(i) => i,
        Err(e) => {
            unsafe { write_err(err, err_cap, &e) };
            return -1;
        }
    };
    let mut jit = JITBuilder::with_isa(isa, cranelift_module::default_libcall_names());
    register_jit_symbols(&mut jit);
    let mut module = JITModule::new(jit);
    let main_fid = match compile_program(&mut module, &ir, false) {
        Ok(id) => id,
        Err(e) => {
            unsafe { write_err(err, err_cap, &e) };
            return 0;
        }
    };
    if let Err(e) = module.finalize_definitions() {
        unsafe { write_err(err, err_cap, &format!("jit finalize: {}", e)) };
        return -1;
    }
    let main_fn: extern "C" fn() = unsafe { std::mem::transmute(module.get_finalized_function(main_fid)) };
    main_fn();
    1
}

#[no_mangle]
pub extern "C" fn mellow_cranelift_compile_object(
    prog: *const MNativeProgram,
    obj_path: *const c_char,
    err: *mut c_char,
    err_cap: usize,
) -> c_int {
    if prog.is_null() || obj_path.is_null() {
        unsafe { write_err(err, err_cap, "null argument") };
        return -1;
    }
    let out_path = match unsafe { CStr::from_ptr(obj_path) }.to_str() {
        Ok(s) => s,
        Err(_) => {
            unsafe { write_err(err, err_cap, "invalid output path") };
            return -1;
        }
    };
    let ir = match lower_to_ir(unsafe { &*prog }) {
        Ok(ir) => ir,
        Err(reason) => {
            unsafe { write_err(err, err_cap, &reason) };
            return 0;
        }
    };
    let isa = match build_native_isa(false) {
        Ok(i) => i,
        Err(e) => {
            unsafe { write_err(err, err_cap, &e) };
            return -1;
        }
    };
    let obj_builder = match ObjectBuilder::new(isa, "mellow_aot", cranelift_module::default_libcall_names()) {
        Ok(b) => b,
        Err(e) => {
            unsafe { write_err(err, err_cap, &format!("object builder: {}", e)) };
            return -1;
        }
    };
    let mut module = ObjectModule::new(obj_builder);
    if let Err(e) = compile_program(&mut module, &ir, true) {
        unsafe { write_err(err, err_cap, &e) };
        return 0;
    }
    let bytes = match module.finish().emit() {
        Ok(b) => b,
        Err(e) => {
            unsafe { write_err(err, err_cap, &format!("object emit: {}", e)) };
            return -1;
        }
    };
    let mut file = match File::create(out_path) {
        Ok(f) => f,
        Err(e) => {
            unsafe { write_err(err, err_cap, &format!("create {}: {}", out_path, e)) };
            return -1;
        }
    };
    if let Err(e) = file.write_all(&bytes) {
        unsafe { write_err(err, err_cap, &format!("write {}: {}", out_path, e)) };
        return -1;
    }
    1
}
