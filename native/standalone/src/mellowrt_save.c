#ifndef _WIN32
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#else
#define _CRT_RAND_S
#endif

#include "mellowrt_save.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define SV_MKDIR(path) _mkdir(path)
#else
#include <dirent.h>
#include <unistd.h>
#define SV_MKDIR(path) mkdir((path), 0777)
#endif

#define SV_PATH_MAX 512
#define SV_MAGIC "MSAV"

#include "mellowrt_save_part1.inc"
#include "mellowrt_save_part2.inc"
#include "mellowrt_save_part3.inc"
#include "mellowrt_save_part4.inc"
#include "mellowrt_save_part5.inc"
#include "mellowrt_save_part6.inc"
#include "mellowrt_save_part7.inc"
#include "mellowrt_save_part8.inc"
#include "mellowrt_save_part9.inc"
