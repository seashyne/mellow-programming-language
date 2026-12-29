/* Module alias resolution and `import ... as ...` statement parser.
 * Included by mellowc_modules.c to keep every translation fragment < 300 lines. */

int resolve_builtin_id(Compiler *c, const char *name, size_t len) {
    char rewritten[128];
    const char *dot = memchr(name, '.', len);
    int direct = builtin_id(name, len);
    int i;
    if (direct) return direct;
    if (dot) {
        for (i = 0; i < c->module_alias_count; ++i) {
            size_t alias_len = strlen(c->module_aliases[i].alias);
            if ((size_t)(dot - name) == alias_len && memcmp(name, c->module_aliases[i].alias, alias_len) == 0) {
                snprintf(rewritten, sizeof(rewritten), "%s.%.*s",
                         c->module_aliases[i].module, (int)(len - alias_len - 1), dot + 1);
                return builtin_id(rewritten, strlen(rewritten));
            }
        }
        return 0;
    }
    if (find_function(c, name, len)) return 0;
    if (c && c->scope) {
        int slot = scope_find(c->scope, name, len);
        if (slot < 0 && c->scope != &c->globals) slot = scope_find(&c->globals, name, len);
        if (slot >= 0) return 10000 + slot;
    }
    return 0;
}

Function *resolve_package_function(Compiler *c, const char *name, size_t len) {
    const char *dot = memchr(name, '.', len);
    int i;
    if (!dot) return NULL;
    for (i = 0; i < c->module_alias_count; ++i) {
        size_t alias_len = strlen(c->module_aliases[i].alias);
        if (strcmp(c->module_aliases[i].module, "pkg") != 0) continue;
        if ((size_t)(dot - name) == alias_len && memcmp(name, c->module_aliases[i].alias, alias_len) == 0) {
            return find_function(c, dot + 1, len - alias_len - 1);
        }
    }
    return NULL;
}

int parse_import_statement(Compiler *c, const char *text) {
    char module[64] = {0};
    char alias[64] = {0};
    const char *rest = NULL;
    const char *as_pos = NULL;
    size_t module_len;
    if (starts(text, "import ")) rest = trim((char *)text + 7);
    else if (starts(text, "use ")) rest = trim((char *)text + 4);
    else if (starts(text, "need ")) rest = trim((char *)text + 5);
    else return 0;

    as_pos = strstr(rest, " as ");
    if (!as_pos) {
        set_error(c, "module import requires 'as'");
        return -1;
    }
    module_len = (size_t)(as_pos - rest);
    while (module_len && isspace((unsigned char)rest[module_len - 1])) module_len--;
    if (module_len >= sizeof(module)) module_len = sizeof(module) - 1;
    snprintf(module, sizeof(module), "%.*s", (int)module_len, rest);
    snprintf(alias, sizeof(alias), "%s", trim((char *)as_pos + 4));

    if ((module[0] == '"' || module[0] == '\'') && module[strlen(module) - 1] == module[0]) {
        size_t n = strlen(module);
        memmove(module, module + 1, n - 2);
        module[n - 2] = '\0';
    }
    if (strncmp(module, "pkg:", 4) == 0) memmove(module, module + 4, strlen(module + 4) + 1);
    if (module_is_builtin(module)) return add_module_alias(c, module, alias) ? 1 : -1;
    {
        char resolved[1024];
        if (mellowrt_resolve_package_entry(c->source_name, module, resolved, sizeof(resolved))) {
            (void)resolved;
            return add_package_alias(c, module, alias) ? 1 : -1;
        }
    }
    set_error(c, "package import not installed");
    return -1;
}
