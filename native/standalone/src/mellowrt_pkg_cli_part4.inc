/* ── update: plan against the registry, then install the newer versions ─── */

static int pk_cmd_update(int argc, char **argv, int start) {
    PkgArgs args;
    PkgCtx ctx;
    PkgUpdateItem items[PKG_MAX_UPDATES];
    PkgList installed = {0};
    char err[PKG_ERR_CAP] = {0};
    char base[PKG_PATH_MAX];
    char lock_path[PKG_PATH_MAX];
    int project_mode;
    int count;
    int updates = 0;
    int i;
    pk_args_parse(argc, argv, start, &args);
    pk_ctx_init(&ctx);
    pk_ctx_registry(&ctx, &args);
    project_mode = args.project_dir != NULL;
    if (project_mode) {
        pk_project_base(&ctx, args.project_dir, base, sizeof base);
        snprintf(ctx.project, sizeof ctx.project, "%s", base);
        ctx.has_project = 1;
    }
    count = pk_update_plan(&ctx, project_mode, args.first, args.all, items, PKG_MAX_UPDATES,
                           err, sizeof err);
    if (count < 0) {
        fprintf(stderr, "%s\n", err[0] ? err : "update failed");
        return 2;
    }
    for (i = 0; i < count; ++i) {
        if (items[i].needs_update) updates++;
    }
    if (args.check) {
        printf("[OK] update check: %d update(s) available\n", updates);
        for (i = 0; i < count; ++i)
            printf("- [%s] %s %s -> %s\n", items[i].needs_update ? "UPDATE" : "OK",
                   items[i].name, items[i].current[0] ? items[i].current : "-",
                   items[i].latest[0] ? items[i].latest : "-");
        return 0;
    }
    for (i = 0; i < count; ++i) {
        if (items[i].needs_update)
            printf("- planned: %s %s -> %s\n", items[i].name,
                   items[i].current[0] ? items[i].current : "-", items[i].latest);
    }
    if (!pk_update_apply(&ctx, project_mode, items, count, !args.no_deps, &installed,
                         err, sizeof err)) {
        pk_list_free(&installed);
        fprintf(stderr, "%s\n", err[0] ? err : "update failed");
        return 2;
    }
    printf("[OK] dependencies updated: %d\n", (int)installed.count);
    for (i = 0; i < (int)installed.count; ++i)
        printf("- %s\n", installed.items[i]);
    pk_list_free(&installed);
    pk_update_base(&ctx, project_mode, base, sizeof base);
    pk_join(lock_path, sizeof lock_path, base, "mellow.lock");
    printf("lockfile: %s\n", lock_path);
    return 0;
}
