#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef __APPLE__
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#endif
#endif

#include "mellowrt_syscalls.h"
#include "mellowrt_scheduler.h"
#include "mellowrt_money.h"
#include "mellowrt_ledger.h"
#include "mellowrt_storage.h"
#include "mellowrt_ffi.h"
#include "mellowrt_pkg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

#define MELLOW_NATIVE_CHANNEL_MAGIC 0x4d43484eu
#define MELLOW_NATIVE_CANVAS_MAGIC 0x4d434156u

typedef struct MellowNativeHeader {
    uint32_t magic;
    int marked;
    struct MellowNativeHeader *next;
} MellowNativeHeader;

typedef struct MellowChannel {
    uint32_t magic;
    int marked;
    MellowNativeHeader *next;
    MValue *items;
    size_t len;
    size_t cap;
} MellowChannel;

typedef struct MellowCanvas {
    uint32_t magic;
    int marked;
    MellowNativeHeader *next;
    int width;
    int height;
    unsigned char *pixels;
} MellowCanvas;

static void mark_value(MellowRuntimeContext *ctx, const MValue *value);
static void mark_channel_queue_values(void *user, MVM *vm);

#include "mellowrt_syscalls_part1.inc"
#include "mellowrt_random.inc"
#include "mellowrt_ai.inc"
#include "mellowrt_std.inc"
#include "mellowrt_net.inc"

#define mellowrt_default_syscall mellowrt_default_syscall_orig
#include "mellowrt_syscalls_part2.inc"
#include "mellowrt_syscalls_part3.inc"
#include "mellowrt_syscalls_part4.inc"
#undef mellowrt_default_syscall

#include "mellowrt_ffi.c"

int mellowrt_default_syscall(
    void *user,
    int32_t id,
    const MValue *args,
    size_t argc,
    MValue *out_result
) {
    if (id >= 10000) {
        MellowRuntimeContext *ctx = (MellowRuntimeContext*)user;
        if (!ctx || !ctx->vm) return 0;
        size_t slot = (size_t)(id - 10000);
        MFrame *frame = ctx->vm->frame_len ? &ctx->vm->frames[ctx->vm->frame_len - 1] : NULL;
        size_t idx = frame ? (size_t)frame->local_base + slot : slot;
        if (idx >= ctx->vm->locals_len) return 0;
        MValue callee = ctx->vm->locals[idx];
        if (callee.tag == MVAL_NATIVE && callee.as.ptr) {
            MFfiFunc *fn = (MFfiFunc*)callee.as.ptr;
            if (fn->magic == MELLOW_NATIVE_FFI_FUNC_MAGIC) {
                char err_buf[256] = {0};
                if (!mffi_call(fn, args, argc, out_result, err_buf, sizeof(err_buf))) {
                    if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "%s", err_buf);
                    return 0;
                }
                return 1;
            }
        }
        if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "cannot call non-function value");
        return 0;
    }
    if (id >= 380 && id <= 385) {
        return mellowrt_ffi_syscall(user, id, args, argc, out_result);
    }
    if (id >= 390 && id <= 397) {
        MellowRuntimeContext *ctx = (MellowRuntimeContext*)user;
        if (!ctx) return 0;
        ctx->syscall_error[0] = '\0';
        return mellowrt_save_syscall(&ctx->save, id, args, argc, out_result,
                                     ctx->syscall_error, sizeof(ctx->syscall_error));
    }
    if (id >= 400 && id <= 406) {
        MellowRuntimeContext *ctx = (MellowRuntimeContext*)user;
        if (!ctx) return 0;
        ctx->syscall_error[0] = '\0';
        return mellowrt_net_syscall(ctx, id, args, argc, out_result);
    }
    return mellowrt_default_syscall_orig(user, id, args, argc, out_result);
}

void mellowrt_save_context_release(MellowRuntimeContext *ctx) {
    if (ctx) mellowrt_save_release(&ctx->save);
}
