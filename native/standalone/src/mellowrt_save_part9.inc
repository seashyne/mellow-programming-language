/* Save fragment 9: the save_* syscall surface. */

#define SV_SAVE_INIT 390
#define SV_SAVE_SET 391
#define SV_SAVE_GET 392
#define SV_SAVE_COMMIT 393
#define SV_SAVE_LOAD 394
#define SV_SAVE_LIST 395
#define SV_SAVE_DELETE 396
#define SV_SAVE_CLEAR 397

static void sv_defaults(MellowSaveState *st) {
    const char *env;
    if (st->slots_max || st->bytes_max) return;
    st->slots_max = 10;
    st->bytes_max = 1048576;
    env = getenv("MELLOW_SAVE_SLOTS_MAX");
    if (env && *env) {
        long long v = strtoll(env, NULL, 10);
        if (v > 0) st->slots_max = v;
    }
    env = getenv("MELLOW_SAVE_BYTES_MAX");
    if (env && *env) {
        long long v = strtoll(env, NULL, 10);
        if (v > 0) st->bytes_max = v;
    }
}

/* str() of a scalar, the way the reference coerces keys and slot names. */
static int sv_arg_text(const MValue *v, char *out, size_t cap) {
    int n;
    switch (v->tag) {
    case MVAL_STR:
        if (v->as.str.len + 1 > cap) return 0;
        if (v->as.str.len) memcpy(out, v->as.str.ptr, v->as.str.len);
        out[v->as.str.len] = '\0';
        return 1;
    case MVAL_I64:
        n = snprintf(out, cap, "%lld", (long long)v->as.i64);
        return n > 0 && (size_t)n < cap;
    case MVAL_F64:
        sv_fmt_double(v->as.f64, out, cap);
        return 1;
    case MVAL_BOOL:
        snprintf(out, cap, "%s", v->as.boolean ? "True" : "False");
        return 1;
    case MVAL_NONE:
        snprintf(out, cap, "None");
        return 1;
    default:
        return 0;
    }
}

static int sv_buffer_reset(MellowSaveState *st) {
    if (st->buffer_ready) mvalue_free(&st->buffer);
    st->buffer_ready = sv_map_new(&st->buffer);
    return st->buffer_ready;
}

void mellowrt_save_release(MellowSaveState *st) {
    if (!st) return;
    if (st->buffer_ready) mvalue_free(&st->buffer);
    memset(st, 0, sizeof *st);
}

int mellowrt_save_syscall(MellowSaveState *st, int32_t id, const MValue *args,
                          size_t argc, MValue *out_result, char *err, size_t err_cap) {
    char key[256], slot[256];
    const char *env;
    *out_result = mval_none();
    if (!st) return 0;
    sv_defaults(st);
    env = getenv("MELLOW_ALLOW_SAVE");
    if (env && strcmp(env, "0") == 0) {
        sv_error(err, err_cap, "SANDBOX: save is disabled");
        return 0;
    }
    if (id == SV_SAVE_INIT) {
        if (argc != 1 || !sv_arg_text(&args[0], key, sizeof key)) {
            sv_error(err, err_cap, "save_init expects 1 arg: app_id");
            return 0;
        }
        snprintf(st->app_id, sizeof st->app_id, "%s", key);
        st->dir[0] = '\0';
        st->secret_ready = 0;
        if (!sv_buffer_reset(st) || !sv_prepare(st, err, err_cap)) return 0;
        *out_result = mval_bool(1);
        return 1;
    }
    if (!st->app_id[0]) {
        sv_error(err, err_cap, "SAVE_NOT_INITIALIZED: call save_init(app_id=\"...\") first");
        return 0;
    }
    if (!st->buffer_ready && !sv_buffer_reset(st)) {
        sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
        return 0;
    }
    switch (id) {
    case SV_SAVE_SET:
        if (argc != 2 || !sv_arg_text(&args[0], key, sizeof key)) {
            sv_error(err, err_cap, "save_set expects 2 args: key, value");
            return 0;
        }
        if (!sv_map_set(&st->buffer, key, strlen(key), sv_clone(&args[1]))) {
            sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
            return 0;
        }
        *out_result = mval_bool(1);
        return 1;
    case SV_SAVE_GET: {
        MValue *found;
        if (argc < 1 || !sv_arg_text(&args[0], key, sizeof key)) {
            sv_error(err, err_cap, "save_get expects 1 arg: key");
            return 0;
        }
        found = sv_map_find(&st->buffer, key, strlen(key));
        *out_result = found ? sv_clone(found) : (argc > 1 ? sv_clone(&args[1]) : mval_none());
        return 1;
    }
    case SV_SAVE_CLEAR:
        if (!sv_buffer_reset(st)) {
            sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
            return 0;
        }
        *out_result = mval_bool(1);
        return 1;
    case SV_SAVE_COMMIT:
        if (argc != 1 || !sv_arg_text(&args[0], slot, sizeof slot)) {
            sv_error(err, err_cap, "save_commit expects 1 arg: slot");
            return 0;
        }
        if (!sv_commit(st, slot, &st->buffer, err, err_cap)) return 0;
        *out_result = mval_bool(1);
        return 1;
    case SV_SAVE_LOAD: {
        MValue loaded = mval_none();
        int found = 0;
        if (argc != 1 || !sv_arg_text(&args[0], slot, sizeof slot)) {
            sv_error(err, err_cap, "save_load expects 1 arg: slot");
            return 0;
        }
        if (!sv_load(st, slot, &loaded, &found, err, err_cap)) return 0;
        if (!found) { *out_result = mval_bool(0); return 1; }
        mvalue_free(&st->buffer);
        st->buffer = loaded;
        st->buffer_ready = 1;
        *out_result = mval_bool(1);
        return 1;
    }
    case SV_SAVE_LIST: {
        SvNames names;
        size_t i;
        MValue list = mval_none();
        list.tag = MVAL_LIST;
        if (!sv_prepare(st, err, err_cap)) return 0;
        if (!sv_list_slots(st, &names)) {
            sv_error(err, err_cap, "SAVE_CORRUPT: cannot list save slots");
            return 0;
        }
        for (i = 0; i < names.len; ++i) {
            if (!sv_list_push(&list, sv_str(names.items[i], strlen(names.items[i])))) {
                sv_names_free(&names);
                mvalue_free(&list);
                sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
                return 0;
            }
        }
        sv_names_free(&names);
        *out_result = list;
        return 1;
    }
    case SV_SAVE_DELETE: {
        char name[300], path[SV_PATH_MAX];
        if (argc != 1 || !sv_arg_text(&args[0], slot, sizeof slot)) {
            sv_error(err, err_cap, "save_delete expects 1 arg: slot");
            return 0;
        }
        if (!sv_prepare(st, err, err_cap)) return 0;
        sv_slot_name(slot, name, sizeof name);
        if (!sv_join(path, sizeof path, st->dir, name)) {
            sv_error(err, err_cap, "SAVE_CORRUPT: save path is too long");
            return 0;
        }
        *out_result = mval_bool(remove(path) == 0);
        return 1;
    }
    default:
        sv_error(err, err_cap, "unknown save syscall");
        return 0;
    }
}
