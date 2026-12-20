//! Fast native integer math helpers for Cranelift codegen:
//! - Hacker's Delight (Granlund-Montgomery) magic-multiplier signed division
//!   for constant divisors, eliminating slow `idiv` in floored `% const` loops.
//! - Exact power-of-two floored modulo lowering to a single `band`.

use crate::codegen::runtime::SVal;
use crate::types::Ty;
use cranelift_codegen::ir::condcodes::IntCC;
use cranelift_codegen::ir::{types, InstBuilder, Value};
use cranelift_frontend::FunctionBuilder;

/// Signed 64-bit magic multiplier `(m, shift)` such that for every `n: i64`,
/// `trunc(n / d) == (smulhi(n, m) + (m < 0 ? n : 0)) >> shift + signbit`.
/// Derived from Henry S. Warren, *Hacker's Delight* (2nd ed., Fig. 10-1).
pub fn magic_s64(d: i64) -> (i64, u32) {
    debug_assert!(d > 1);
    let two63: u128 = 1u128 << 63;
    let ad: u128 = d as u128;
    let t: u128 = two63;
    let anc: u128 = t - 1 - (t % ad);
    let mut p: u32 = 63;
    let mut q1: u128 = two63 / anc;
    let mut r1: u128 = two63 - q1 * anc;
    let mut q2: u128 = two63 / ad;
    let mut r2: u128 = two63 - q2 * ad;
    loop {
        p += 1;
        q1 = 2 * q1;
        r1 = 2 * r1;
        if r1 >= anc {
            q1 += 1;
            r1 -= anc;
        }
        q2 = 2 * q2;
        r2 = 2 * r2;
        if r2 >= ad {
            q2 += 1;
            r2 -= ad;
        }
        let delta: u128 = ad - r2;
        if q1 < delta || (q1 == delta && r1 == 0) {
            continue;
        }
        break;
    }
    let m = (q2 + 1) as i64;
    let s = p - 64;
    (m, s)
}

/// Emit Python/Mellow floored modulo `a % d` for constant `d > 0` without `idiv`.
pub fn emit_i64_mod_const(builder: &mut FunctionBuilder, a: Value, d: i64) -> SVal {
    if d == 1 {
        let z = builder.ins().iconst(types::I64, 0);
        return SVal { ty: Ty::I64, val: z, len: None };
    }
    if (d as u64).is_power_of_two() {
        // Two's-complement bitmask matches floored modulo for all signed dividends.
        let r = builder.ins().band_imm_s(a, d - 1);
        return SVal { ty: Ty::I64, val: r, len: None };
    }
    let (m, s) = magic_s64(d);
    let mc = builder.ins().iconst(types::I64, m);
    let mut q = builder.ins().smulhi(a, mc);
    if m < 0 {
        q = builder.ins().iadd(q, a);
    }
    if s > 0 {
        q = builder.ins().sshr_imm_s(q, s as i64);
    }
    let sign = builder.ins().ushr_imm_s(a, 63);
    q = builder.ins().iadd(q, sign);
    let dc = builder.ins().iconst(types::I64, d);
    let prod = builder.ins().imul(q, dc);
    let rem = builder.ins().isub(a, prod);
    let is_neg = builder.ins().icmp_imm_s(IntCC::SignedLessThan, rem, 0);
    let adj = builder.ins().iadd(rem, dc);
    let res = builder.ins().select(is_neg, adj, rem);
    SVal { ty: Ty::I64, val: res, len: None }
}

#[cfg(test)]
mod tests {
    use super::magic_s64;

    fn eval_div(n: i64, d: i64) -> i64 {
        let (m, s) = magic_s64(d);
        let mut q = ((n as i128 * m as i128) >> 64) as i64;
        if m < 0 {
            q = q.wrapping_add(n);
        }
        if s > 0 {
            q >>= s;
        }
        q.wrapping_add(((n as u64) >> 63) as i64)
    }

    #[test]
    fn magic_s64_matches_signed_div() {
        let divs = [3i64, 5, 7, 10, 13, 97, 1_000_000_007, 1_000_000_009, i64::MAX];
        let vals = [
            i64::MIN,
            i64::MIN + 1,
            -1_000_000_008,
            -1_000_000_007,
            -1_000_000_006,
            -100,
            -7,
            -1,
            0,
            1,
            7,
            100,
            1_000_000_006,
            1_000_000_007,
            1_000_000_008,
            i64::MAX - 1,
            i64::MAX,
        ];
        for &d in &divs {
            for &n in &vals {
                assert_eq!(eval_div(n, d), n / d, "n={n}, d={d}");
            }
        }
    }
}
