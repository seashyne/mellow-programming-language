#ifndef MELLOW_AOT_H
#define MELLOW_AOT_H

#include "mellowrt.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int mellow_serialize_mlvi(const MNativeProgram *prog, uint8_t **out_buf, size_t *out_len);
int mellow_build_cli(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* MELLOW_AOT_H */
