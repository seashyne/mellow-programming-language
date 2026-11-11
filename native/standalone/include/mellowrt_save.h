#ifndef MELLOWRT_SAVE_H
#define MELLOWRT_SAVE_H

#include <stddef.h>
#include <stdint.h>

#include "mellowrt.h"

/* Encrypted save state, one instance per runtime context. The buffer is the
   pending key/value map that save_commit encrypts; the on-disk envelope is
   MSAV + version + salt + nonce [+ signature] + ChaCha20-Poly1305 ciphertext,
   byte-compatible with the reference save system. */
typedef struct {
    char app_id[128];
    char dir[512];
    unsigned char device_secret[32];
    int secret_ready;
    int buffer_ready;
    MValue buffer;
    long long slots_max;
    long long bytes_max;
} MellowSaveState;

int mellowrt_save_syscall(
    MellowSaveState *state,
    int32_t id,
    const MValue *args,
    size_t argc,
    MValue *out_result,
    char *error,
    size_t error_cap
);

void mellowrt_save_release(MellowSaveState *state);

#endif
