#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "mellow_update.h"
#include "mellowrt.h"
#include "mellowrt_pkg.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include "mellow_update_sha.inc"
#include "mellow_update_net.inc"
#include "mellow_update_install.inc"
#include "mellow_update_cli.inc"
