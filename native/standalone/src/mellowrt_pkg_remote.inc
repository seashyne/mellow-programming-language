/* ── remote registry client, plus the config file it reads and writes ───── */

#define PKG_DEFAULT_REGISTRY "https://mellow-public-registry.jirayut-wh.workers.dev"

/* Defined in part2 but requested by part3, which is compiled after it. */
static int pk_remote_info(const char *registry, const char *ref, PkgRow *row, char *err, size_t cap);

#include "mellowrt_pkg_remote_part1.inc"
#include "mellowrt_pkg_remote_part2.inc"
#include "mellowrt_pkg_remote_part3.inc"
#include "mellowrt_pkg_remote_part4.inc"
#include "mellowrt_pkg_remote_part5.inc"
