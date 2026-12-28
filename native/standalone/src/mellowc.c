#include "mellowc_internal.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "mellowc_part1.inc"
#include "mellowc_lua_blocks.inc"
#include "mellowc_structs.inc"
#include "mellowc_globals.inc"
#include "mellowc_typecheck.inc"
#include "mellowc_assign.inc"
#include "mellowc_destructure.inc"
#include "mellowc_loops.inc"
#include "mellowc_comp.inc"
#include "mellowc_lambda.inc"
#include "mellowc_match.inc"
#include "mellowc_part2.inc"
#include "mellowc_part3.inc"
#include "mellowc_canonical.inc"
#include "mellow_fmt.inc"
#include "mellow_ai_encode.inc"
#include "mellow_ai_decode.inc"
