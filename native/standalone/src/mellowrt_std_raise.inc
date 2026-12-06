/* Syscall 334: raise <message> — throws a catchable runtime error. */

static int std_raise_syscall(MellowRuntimeContext *ctx, const MValue *args, size_t argc) {
    if (argc == 0) return std_error(ctx, "error");
    size_t len = 0;
    char *msg = std_text(&args[0], &len);
    if (!msg) return std_error(ctx, "error");
    int rc = std_error(ctx, msg);
    free(msg);
    return rc;
}
