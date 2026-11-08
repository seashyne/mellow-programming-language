/* ── update planner: installed versions against the registry's latest ───── */

#define PKG_MAX_UPDATES 256

typedef struct {
    char name[128];
    char current[64];
    char latest[64];
    int needs_update;
} PkgUpdateItem;

typedef char PkgUpdateTarget[128];

static void pk_update_base(const PkgCtx *ctx, int project_mode, char *out, size_t cap) {
    snprintf(out, cap, "%s", (project_mode && ctx->has_project) ? ctx->project : ctx->cwd);
}

/* _installed_version(): the project's copy first, then the lockfile entry. */
static void pk_update_current(const PkgCtx *ctx, int project_mode, const char *name,
                              char *out, size_t cap) {
    char installed_root[PKG_PATH_MAX];
    char manifest_path[PKG_PATH_MAX];
    char base[PKG_PATH_MAX];
    char lock_path[PKG_PATH_MAX];
    char normalized[128];
    char read_err[PKG_ERR_CAP];
    PkgManifest manifest;
    PjValue *lock;
    PjValue *packages;
    PjValue *entry;
    const char *version;
    out[0] = '\0';
    pk_installed_root(ctx, project_mode, installed_root, sizeof installed_root);
    pk_join(manifest_path, sizeof manifest_path, installed_root, name);
    pk_join2(manifest_path, sizeof manifest_path, "current/manifest.json");
    if (pk_manifest_read_file(manifest_path, &manifest, read_err, sizeof read_err)) {
        snprintf(out, cap, "%s", manifest.version);
        return;
    }
    pk_update_base(ctx, project_mode, base, sizeof base);
    pk_join(lock_path, sizeof lock_path, base, "mellow.lock");
    lock = pk_json_load(lock_path);
    if (!lock) return;
    pk_normalize_name(name, normalized, sizeof normalized);
    packages = pj_obj_get(lock, "packages");
    entry = packages ? pj_obj_get(packages, normalized) : NULL;
    version = entry ? pj_str(entry, "version", NULL) : NULL;
    if (version) snprintf(out, cap, "%s", version);
    pj_free(lock);
}

static void pk_update_add(PkgUpdateTarget *targets, int *count, int max, const char *name) {
    int i;
    for (i = 0; i < *count; ++i) {
        if (!strcmp(targets[i], name)) return;
    }
    if (*count >= max || !name[0]) return;
    snprintf(targets[*count], sizeof targets[0], "%s", name);
    (*count)++;
}

/* package_update_plan() targets: a name, --all, the lock's root deps, or
   whatever is installed under the project. */
static int pk_update_targets(const PkgCtx *ctx, int project_mode, const char *name, int all,
                             PkgUpdateTarget *targets, int max, char *err, size_t err_cap) {
    PkgRow rows[PKG_MAX_ROWS];
    char base[PKG_PATH_MAX];
    char lock_path[PKG_PATH_MAX];
    char normalized[128];
    PjValue *lock;
    PjValue *root_deps = NULL;
    int count = 0;
    int installed;
    int i;
    if (name) {
        char ref_version[64];
        char ref_name[128];
        pk_split_ref(name, ref_name, sizeof ref_name, ref_version, sizeof ref_version);
        if (!ref_name[0]) {
            snprintf(err, err_cap, "invalid package name: %s", name);
            return -1;
        }
        pk_update_add(targets, &count, max, ref_name);
        return count;
    }
    pk_update_base(ctx, project_mode, base, sizeof base);
    pk_join(lock_path, sizeof lock_path, base, "mellow.lock");
    lock = pk_json_load(lock_path);
    if (lock) root_deps = pj_obj_get(pj_obj_get(lock, "root"), "dependencies");
    if (root_deps && root_deps->type != PJ_OBJECT) root_deps = NULL;
    if (all || !root_deps || !root_deps->count) {
        installed = pk_list_installed(ctx, project_mode, rows, PKG_MAX_ROWS);
        for (i = 0; i < installed; ++i) pk_update_add(targets, &count, max, rows[i].name);
        if (all) {
            for (i = 0; root_deps && i < (int)root_deps->count; ++i) {
                pk_normalize_name(root_deps->keys[i], normalized, sizeof normalized);
                pk_update_add(targets, &count, max, normalized);
            }
        }
    } else {
        for (i = 0; i < (int)root_deps->count; ++i) {
            pk_normalize_name(root_deps->keys[i], normalized, sizeof normalized);
            pk_update_add(targets, &count, max, normalized);
        }
    }
    pj_free(lock);
    return count;
}

/* One row per target. A registry miss stays in the plan as an empty row,
   the way package_update_plan() records it; the CLI prints those as OK. */
static int pk_update_plan(const PkgCtx *ctx, int project_mode, const char *name, int all,
                          PkgUpdateItem *items, int max, char *err, size_t err_cap) {
    PkgUpdateTarget targets[PKG_MAX_UPDATES];
    PkgVersionKey latest_key;
    PkgVersionKey current_key;
    int ntargets;
    int count = 0;
    int i;
    ntargets = pk_update_targets(ctx, project_mode, name, all, targets, PKG_MAX_UPDATES, err, err_cap);
    if (ntargets < 0) return -1;
    for (i = 0; i < ntargets && count < max; ++i) {
        PkgUpdateItem *item = &items[count++];
        PkgRow row;
        char info_err[PKG_ERR_CAP];
        memset(item, 0, sizeof *item);
        memset(&row, 0, sizeof row);
        info_err[0] = '\0';
        if (!pk_remote_info(ctx->registry, targets[i], &row, info_err, sizeof info_err)) {
            pk_normalize_name(targets[i], item->name, sizeof item->name);
            continue;
        }
        pk_normalize_name(row.name[0] ? row.name : targets[i], item->name, sizeof item->name);
        snprintf(item->latest, sizeof item->latest, "%s", row.version);
        pk_update_current(ctx, project_mode, targets[i], item->current, sizeof item->current);
        if (!item->latest[0]) continue;
        if (!item->current[0]) {
            item->needs_update = 1;
            continue;
        }
        pk_version_key(item->latest, &latest_key);
        pk_version_key(item->current, &current_key);
        item->needs_update = pk_key_cmp(&latest_key, &current_key) > 0;
    }
    return count;
}

/* update_packages(): install every planned version from the registry, deps
   included, and report each package that landed. */
static int pk_update_apply(PkgCtx *ctx, int project_mode, const PkgUpdateItem *items, int count,
                           int with_deps, PkgList *installed, char *err, size_t err_cap) {
    int i;
    for (i = 0; i < count; ++i) {
        PkgResult result;
        if (!items[i].needs_update) continue;
        if (!pk_install_package(ctx, project_mode, items[i].name, items[i].latest, with_deps, 1,
                                &result, installed, err, err_cap))
            return 0;
    }
    return 1;
}
