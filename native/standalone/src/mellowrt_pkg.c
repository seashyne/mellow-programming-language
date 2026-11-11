/* mellowrt_pkg.c — native package manager (local registry, no Python).
   Mirrors the Python package layer's on-disk layout:
     mellow_packages/registry/<name>/<version>/      published sources
     mellow_packages/installed/<name>/current/       installed copy + manifest.json
     mellow.lock                                     resolved project packages
     .mellow_aliases.json                            import aliases
*/
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "mellowrt_pkg.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#define PKG_MKDIR(path) _mkdir(path)
#define PKG_RMDIR(path) _rmdir(path)
#define PKG_GETCWD(buf, cap) (_getcwd((buf), (int)(cap)) != NULL)
#define PKG_SEP '\\'
#else
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define PKG_MKDIR(path) mkdir((path), 0777)
#define PKG_RMDIR(path) rmdir(path)
#define PKG_GETCWD(buf, cap) (getcwd((buf), (cap)) != NULL)
#define PKG_SEP '/'
#endif

#define PKG_PATH_MAX 1024
#define PKG_MAX_DEPTH 8
#define PKG_ERR_CAP 512

#include "mellowrt_pkg_util.inc"
#include "mellowrt_pkg_json.inc"
#include "mellowrt_pkg_manifest.inc"
#include "mellowrt_pkg_store.inc"
#include "mellowrt_pkg_net.inc"
#include "mellowrt_ws.inc"
#include "mellowrt_pkg_sha.inc"
#include "mellowrt_pkg_zip.inc"
#include "mellowrt_pkg_remote.inc"
#include "mellowrt_pkg_update.inc"
#include "mellowrt_pkg_cli.inc"

int mellowrt_http_fetch(const char *method, const char *url, const char *token,
                        const char *payload, int timeout_s, char **body,
                        size_t *body_len, int *status, char *err, size_t err_cap) {
    PkgBuf out = {0};
    int ok;
    if (body) *body = NULL;
    if (body_len) *body_len = 0;
    pk_net_timeout_override = timeout_s > 0 ? timeout_s : 0;
    ok = pk_net_request(method, url, token, payload, &out, status, err, err_cap);
    pk_net_timeout_override = 0;
    if (!ok) {
        pk_buf_free(&out);
        return 0;
    }
    if (body && body_len) {
        char *copy = (char *)malloc(out.len + 1);
        if (!copy) {
            pk_buf_free(&out);
            snprintf(err, err_cap, "out of memory while reading the response");
            return 0;
        }
        if (out.len) memcpy(copy, out.ptr, out.len);
        copy[out.len] = '\0';
        *body = copy;
        *body_len = out.len;
    }
    pk_buf_free(&out);
    return 1;
}
