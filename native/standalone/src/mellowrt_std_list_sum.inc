/* Syscall 242: list.sum(list[, start]) — numeric reduction preserving i64 when
 * all terms are integers and promoting cleanly to f64 when any term is float. */

static int std_list_sum_syscall(const MValue *args, size_t argc, MValue *out) {
    if ((argc != 1 && argc != 2) || args[0].tag != MVAL_LIST) return 0;
    int is_float = 0;
    int64_t isum = 0;
    double fsum = 0.0;
    if (argc == 2) {
        if (args[1].tag == MVAL_I64) {
            isum = args[1].as.i64;
            fsum = (double)isum;
        } else if (args[1].tag == MVAL_F64) {
            is_float = 1;
            fsum = args[1].as.f64;
        } else {
            return 0;
        }
    }
    const MValue *list = &args[0];
    for (size_t i = 0; i < list->as.list.len; ++i) {
        const MValue *el = &list->as.list.items[i];
        if (el->tag == MVAL_I64) {
            if (is_float) fsum += (double)el->as.i64;
            else isum += el->as.i64;
        } else if (el->tag == MVAL_F64) {
            if (!is_float) { fsum = (double)isum; is_float = 1; }
            fsum += el->as.f64;
        } else {
            return 0;
        }
    }
    *out = is_float ? mval_f64(fsum) : mval_i64(isum);
    return 1;
}
