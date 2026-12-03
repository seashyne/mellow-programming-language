/* Syscall 227: list.set(list, idx, value) — value-semantics element update. */

static int std_list_set_syscall(const MValue *args, size_t argc, MValue *out) {
    int64_t idx = 0;
    if (argc != 3 || args[0].tag != MVAL_LIST || !ai_integer(&args[1], &idx)) return 0;
    if (idx < 0) idx += (int64_t)args[0].as.list.len;
    if (idx < 0 || (size_t)idx >= args[0].as.list.len) return 0;
    *out = std_clone(&args[0]);
    if (out->tag != MVAL_LIST) return 0;
    mvalue_free(&out->as.list.items[(size_t)idx]);
    out->as.list.items[(size_t)idx] = std_clone(&args[2]);
    return 1;
}
