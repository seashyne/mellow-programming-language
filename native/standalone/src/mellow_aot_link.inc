/* Cranelift native ELF linker helper (included by mellow_aot.c). */

#ifdef MELLOW_HAVE_CRANELIFT
#include "mellow_cranelift.h"

#ifndef _WIN32
#include <sys/wait.h>
#endif

static int file_exists_readable(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int find_aot_rt_obj(char *out, size_t cap) {
    const char *env_rt = getenv("MELLOW_CL_RT_OBJ");
    if (env_rt && env_rt[0] && file_exists_readable(env_rt)) {
        snprintf(out, cap, "%s", env_rt);
        return 1;
    }
    char exe_dir[1024] = {0};
    aot_exe_dir(exe_dir, sizeof(exe_dir));
    if (exe_dir[0]) {
        const char *rels[] = {
            "../share/mellow/mellow_cl_rt.o",
            "share/mellow/mellow_cl_rt.o",
            "mellow_cl_rt.o",
            NULL
        };
        for (int i = 0; rels[i]; ++i) {
            snprintf(out, cap, "%s/%s", exe_dir, rels[i]);
            if (file_exists_readable(out)) return 1;
        }
    }
    const char *local[] = {
        "share/mellow/mellow_cl_rt.o",
        "build/mellow_cl_rt.o",
        NULL
    };
    for (int i = 0; local[i]; ++i) {
        if (file_exists_readable(local[i])) {
            snprintf(out, cap, "%s", local[i]);
            return 1;
        }
    }
    return 0;
}

#ifdef __linux__
static int find_crt_dir(char *out, size_t cap) {
    const char *dirs[] = {
        "/usr/lib/x86_64-linux-gnu",
        "/usr/lib/aarch64-linux-gnu",
        "/usr/lib64",
        "/usr/lib",
        NULL
    };
    for (int i = 0; dirs[i]; ++i) {
        char probe[512];
        snprintf(probe, sizeof(probe), "%s/crt1.o", dirs[i]);
        if (file_exists_readable(probe)) {
            snprintf(out, cap, "%s", dirs[i]);
            return 1;
        }
    }
    return 0;
}

static const char *find_dyn_linker(void) {
    const char *candidates[] = {
        "/lib64/ld-linux-x86-64.so.2",
        "/lib/ld-linux-aarch64.so.1",
        "/lib64/ld-linux-aarch64.so.1",
        NULL
    };
    for (int i = 0; candidates[i]; ++i) {
        if (file_exists_readable(candidates[i])) return candidates[i];
    }
    return "/lib64/ld-linux-x86-64.so.2";
}
#endif

static int try_cranelift_aot_build(
    const MNativeProgram *prog,
    const char *out_path,
    int strict,
    char *reason,
    size_t reason_cap
) {
    char rt_obj[1024] = {0};
    if (!find_aot_rt_obj(rt_obj, sizeof(rt_obj))) {
        snprintf(reason, reason_cap, "mellow_cl_rt.o not found");
        return strict ? -1 : 0;
    }

    char tmp_obj[1024];
#ifdef _WIN32
    snprintf(tmp_obj, sizeof(tmp_obj), "%s.cranelift.obj", out_path);
#else
    snprintf(tmp_obj, sizeof(tmp_obj), "/tmp/mellow_aot_%ld.o", (long)getpid());
#endif

    char cl_err[512] = {0};
    int rc = mellow_cranelift_compile_object(prog, tmp_obj, cl_err, sizeof(cl_err));
    if (rc <= 0) {
        remove(tmp_obj);
        snprintf(reason, reason_cap, "%s", cl_err[0] ? cl_err : "cranelift fallback");
        return (rc < 0 || strict) ? -1 : 0;
    }

    /* Link directly with /usr/bin/ld (no C compiler required!) */
    char cmd[4096];
#ifdef __linux__
    char crt_dir[256] = {0};
    if (find_crt_dir(crt_dir, sizeof(crt_dir))) {
        const char *dyn = find_dyn_linker();
        snprintf(cmd, sizeof(cmd),
            "ld --eh-frame-hdr -dynamic-linker \"%s\" -o \"%s\" "
            "\"%s/crt1.o\" \"%s/crti.o\" \"%s\" \"%s\" -L\"%s\" -lc -lm \"%s/crtn.o\"",
            dyn, out_path, crt_dir, crt_dir, tmp_obj, rt_obj, crt_dir, crt_dir);
    } else {
        snprintf(cmd, sizeof(cmd), "cc -o \"%s\" \"%s\" \"%s\" -lm", out_path, tmp_obj, rt_obj);
    }
#else
    snprintf(cmd, sizeof(cmd), "cc -o \"%s\" \"%s\" \"%s\" -lm", out_path, tmp_obj, rt_obj);
#endif

    int link_rc = system(cmd);
    remove(tmp_obj);
    if (link_rc != 0) {
        snprintf(reason, reason_cap, "native link failed (exit %d)", link_rc);
        return -1;
    }
#ifndef _WIN32
    chmod(out_path, 0755);
#endif
    return 1;
}
#endif
