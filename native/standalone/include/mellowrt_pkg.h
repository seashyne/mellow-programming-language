#ifndef MELLOWRT_PKG_H
#define MELLOWRT_PKG_H

#include <stddef.h>

int mellowrt_pkg_cli(int argc, char **argv);

/* Shared HTTP(S) transport used by the package client and the net_* host
   bindings. Returns an owned, NUL-terminated body on success; the caller frees
   it with free(). */
int mellowrt_http_fetch(const char *method, const char *url, const char *token,
                        const char *payload, int timeout_s, char **body,
                        size_t *body_len, int *status, char *err, size_t err_cap);

#endif
