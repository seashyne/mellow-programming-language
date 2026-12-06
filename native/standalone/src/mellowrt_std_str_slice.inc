/* String slicing support for syscall 230: s[start:end], s[:n], s[-2:]. */

static int std_str_slice_syscall(const MValue *args, size_t argc, MValue *out) {
    int64_t start = 0, end = 0, len;
    if (argc < 2 || argc > 3 || args[0].tag != MVAL_STR) return 0;
    len = (int64_t)args[0].as.str.len;
    if (!ai_integer(&args[1], &start)) return 0;
    end = len;
    if (argc == 3 && !ai_integer(&args[2], &end)) return 0;
    if (start < 0) start += len;
    if (end < 0) end += len;
    if (start < 0) start = 0;
    if (start > len) start = len;
    if (end < start) end = start;
    if (end > len) end = len;
    *out = mval_owned_copy(args[0].as.str.ptr ? args[0].as.str.ptr + start : "", (size_t)(end - start));
    return 1;
}
