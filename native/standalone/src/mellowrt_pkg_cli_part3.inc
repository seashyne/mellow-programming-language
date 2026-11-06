/* ── login / whoami / registry / logout ─────────────────────────────────── */

/* The Python client prints these failures on stdout, so this does too. */
static int pk_auth_failure(const char *error, const char *hint) {
    printf("error: %s\n", error && *error ? error : "login failed");
    if (hint && *hint) printf("hint: %s\n", hint);
    return 2;
}

static void pk_auth_scopes(const PjValue *root) {
    char scopes[256];
    scopes[0] = '\0';
    pk_join_string_array(pj_obj_get(root, "scopes"), scopes, sizeof scopes, ", ");
    printf("scopes  : %s\n", scopes);
}

static const char *pk_auth_error(const PjValue *root, const char *fallback) {
    const char *error = root ? pj_str(root, "error", NULL) : NULL;
    return error ? error : fallback;
}

static int pk_cmd_login(int argc, char **argv, int start) {
    PkgArgs args;
    PjValue *root = NULL;
    char registry[PKG_PATH_MAX];
    char err[PKG_ERR_CAP] = {0};
    const char *username;
    const char *token;
    int rc;
    pk_args_parse(argc, argv, start, &args);
    snprintf(registry, sizeof registry, "%s", pk_registry_url(args.registry));
    if (args.token && *args.token) {
        if (!pk_remote_whoami(registry, args.token, &root, err, sizeof err))
            return pk_auth_failure(err[0] ? err : "login failed", NULL);
        if (!pk_auth_ok(root)) {
            rc = pk_auth_failure(pk_auth_error(root, "login failed"),
                                 "Verify the token exists in the registry and that "
                                 "TOKEN_HASH_SALT matches the deployed Worker.");
            pj_free(root);
            return rc;
        }
        token = args.token;
    } else if (args.username && *args.username && args.password && *args.password) {
        if (!pk_remote_login(registry, args.username, args.password, &root, err, sizeof err))
            return pk_auth_failure(err[0] ? err : "login failed", NULL);
        if (!pk_auth_ok(root)) {
            rc = pk_auth_failure(pk_auth_error(root, "login failed"), NULL);
            pj_free(root);
            return rc;
        }
        token = pj_str(root, "token", NULL);
        if (!token) {
            pj_free(root);
            return pk_auth_failure("the registry returned no token", NULL);
        }
    } else {
        puts("usage: mellow pkg login --token <token> | --username <u> --password <p>");
        return 2;
    }
    if (!pk_config_set_token(registry, token, err, sizeof err)) {
        pj_free(root);
        return pk_auth_failure(err[0] ? err : "could not save the token", NULL);
    }
    username = pj_str(root, "username", "");
    printf("[OK] logged in as %s -> %s\n", username, registry);
    pj_free(root);
    return 0;
}

static int pk_cmd_whoami(int argc, char **argv, int start) {
    PkgArgs args;
    PjValue *root = NULL;
    char registry[PKG_PATH_MAX];
    char err[PKG_ERR_CAP] = {0};
    const char *token;
    int rc = 0;
    pk_args_parse(argc, argv, start, &args);
    snprintf(registry, sizeof registry, "%s", pk_registry_url(args.registry));
    token = pk_registry_token(registry);
    if (!token) {
        printf("error: not logged in for registry %s\n", registry);
        return 2;
    }
    if (!pk_remote_whoami(registry, token, &root, err, sizeof err)) {
        printf("error: %s\n", err[0] ? err : "not logged in");
        return 2;
    }
    if (!pk_auth_ok(root)) {
        printf("error: %s\n", pk_auth_error(root, "not logged in"));
        rc = 2;
    } else {
        printf("username: %s\n", pj_str(root, "username", ""));
        pk_auth_scopes(root);
    }
    pj_free(root);
    return rc;
}

static int pk_cmd_registry(int argc, char **argv, int start) {
    PkgArgs args;
    char url[PKG_PATH_MAX];
    char err[PKG_ERR_CAP] = {0};
    pk_args_parse(argc, argv, start, &args);
    if (!args.first) {
        fprintf(stderr, "usage: mellow pkg registry <url>\n");
        return 2;
    }
    if (!pk_config_set_registry(args.first, url, sizeof url, err, sizeof err)) {
        printf("error: %s\n", err[0] ? err : "could not write the registry config");
        return 2;
    }
    printf("[OK] default registry: %s\n", url);
    return 0;
}

static int pk_cmd_logout(int argc, char **argv, int start) {
    PkgArgs args;
    char registry[PKG_PATH_MAX];
    char err[PKG_ERR_CAP] = {0};
    pk_args_parse(argc, argv, start, &args);
    snprintf(registry, sizeof registry, "%s", pk_registry_url(args.registry));
    if (!pk_config_clear_token(registry, err, sizeof err)) {
        printf("error: %s\n", err[0] ? err : "could not write the registry config");
        return 2;
    }
    printf("[OK] logged out from %s\n", registry);
    return 0;
}
