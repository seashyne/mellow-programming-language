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

/* Native WebSocket client. Handles start at 1; a zero return means the
   connection could not be created. */
int mellowrt_ws_connect(const char *url, const char *token, int timeout_s,
                        char *err, size_t cap);
int mellowrt_ws_send(int handle, const unsigned char *data, size_t len,
                     char *err, size_t cap);
int mellowrt_ws_recv(int handle, double timeout_s, unsigned char **out,
                     size_t *out_len, int *closed, char *err, size_t cap);
int mellowrt_ws_close(int handle, char *err, size_t cap);
int mellowrt_ws_state(int handle, int *connected, char *url, size_t url_cap,
                      char *last_error, size_t err_cap);
void mellowrt_ws_release_all(void);

#endif
