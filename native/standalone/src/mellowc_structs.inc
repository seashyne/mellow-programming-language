/* Struct and Enum declarations, method registration, and field/variant lookup. */

int find_struct(Compiler *c, const char *name, size_t len) {
    for (int i = 0; i < c->struct_count; ++i) {
        if (strlen(c->structs[i].name) == len && memcmp(c->structs[i].name, name, len) == 0)
            return i;
    }
    return -1;
}

int struct_field_index(const StructDef *sd, const char *field, size_t len) {
    for (int i = 0; i < sd->field_count; ++i) {
        if (strlen(sd->fields[i]) == len && memcmp(sd->fields[i], field, len) == 0)
            return i;
    }
    return -1;
}

int find_enum_value(Compiler *c, const char *full, size_t len, int64_t *out) {
    const char *dot = memchr(full, '.', len);
    if (!dot) return 0;
    size_t elen = (size_t)(dot - full);
    const char *vname = dot + 1;
    size_t vlen = len - elen - 1;
    for (int i = 0; i < c->enum_count; ++i) {
        if (strlen(c->enums[i].name) == elen && memcmp(c->enums[i].name, full, elen) == 0) {
            for (int v = 0; v < c->enums[i].variant_count; ++v) {
                if (strlen(c->enums[i].variants[v]) == vlen &&
                    memcmp(c->enums[i].variants[v], vname, vlen) == 0) {
                    *out = c->enums[i].values[v];
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int parse_func_header(Compiler *c, Function *fn, char *def_start, int is_exp,
                             const char *owner_struct, int line_num) {
    char *lp = strchr(def_start, '('), *rp = strrchr(def_start, ')'), *cursor;
    if (!lp || !rp || rp < lp) {
        c->current_line = line_num;
        set_error(c, "invalid function declaration");
        return 0;
    }
    memset(fn, 0, sizeof(*fn));
    fn->is_exported = is_exp;
    if (owner_struct) {
        char mname[64];
        snprintf(mname, sizeof(mname), "%.*s", (int)(lp - def_start), def_start);
        char *me = mname + strlen(mname);
        while (me > mname && isspace((unsigned char)me[-1])) *--me = '\0';
        snprintf(fn->name, sizeof(fn->name), "%s__%s", owner_struct, mname);
    } else {
        snprintf(fn->name, sizeof(fn->name), "%.*s", (int)(lp - def_start), def_start);
        char *ne = fn->name + strlen(fn->name);
        while (ne > fn->name && isspace((unsigned char)ne[-1])) *--ne = '\0';
    }
    cursor = lp + 1;
    while (cursor < rp) {
        char *comma = strchr(cursor, ',');
        char *stop = comma && comma < rp ? comma : rp;
        while (cursor < stop && isspace((unsigned char)*cursor)) cursor++;
        while (stop > cursor && isspace((unsigned char)stop[-1])) stop--;
        if (stop > cursor) {
            if (fn->arity >= 16) {
                c->current_line = line_num;
                set_error(c, "function has more than 16 parameters");
                return 0;
            }
            char *colon = memchr(cursor, ':', (size_t)(stop - cursor));
            if (colon) {
                char *pstop = colon;
                while (pstop > cursor && isspace((unsigned char)pstop[-1])) pstop--;
                snprintf(fn->params[fn->arity], 64, "%.*s", (int)(pstop - cursor), cursor);
                char *tstart = colon + 1;
                while (tstart < stop && isspace((unsigned char)*tstart)) tstart++;
                snprintf(fn->param_types[fn->arity], 32, "%.*s", (int)(stop - tstart), tstart);
            } else {
                snprintf(fn->params[fn->arity], 64, "%.*s", (int)(stop - cursor), cursor);
                if (owner_struct && fn->arity == 0 && strcmp(fn->params[0], "self") == 0)
                    snprintf(fn->param_types[0], 32, "%s", owner_struct);
                else
                    strcpy(fn->param_types[fn->arity], "i64");
            }
            fn->arity++;
        }
        cursor = comma && comma < rp ? comma + 1 : rp;
    }
    char *arrow = strstr(rp, "->");
    char *ret_colon = strchr(rp, ':');
    if (arrow && (!ret_colon || arrow < ret_colon)) {
        char *rs = arrow + 2;
        while (*rs && isspace((unsigned char)*rs)) rs++;
        char *re = ret_colon ? ret_colon : rs + strlen(rs);
        while (re > rs && isspace((unsigned char)re[-1])) re--;
        if (re > rs) snprintf(fn->ret_type, sizeof(fn->ret_type), "%.*s", (int)(re - rs), rs);
        else strcpy(fn->ret_type, "void");
    } else if (ret_colon) {
        char *rs = ret_colon + 1;
        while (*rs && isspace((unsigned char)*rs)) rs++;
        char *re = strchr(rs, ':');
        if (!re) re = rs + strlen(rs);
        while (re > rs && (isspace((unsigned char)re[-1]) || re[-1] == ':')) re--;
        if (re > rs) snprintf(fn->ret_type, sizeof(fn->ret_type), "%.*s", (int)(re - rs), rs);
        else strcpy(fn->ret_type, "void");
    } else {
        strcpy(fn->ret_type, "void");
    }
    return 1;
}

static int parse_enum_variant(EnumDef *ed, const char *raw, int64_t *next_val) {
    char buf[128];
    snprintf(buf, sizeof(buf), "%s", raw);
    char *t = (char *)trim(buf);
    if (!*t || *t == '#' || starts(t, "//")) return 1;
    if (ed->variant_count >= 32) return 0;
    char *eq = strchr(t, '=');
    if (eq) {
        *eq = '\0';
        char *ve = eq;
        while (ve > t && isspace((unsigned char)ve[-1])) *--ve = '\0';
        *next_val = strtoll(trim(eq + 1), NULL, 10);
    } else {
        char *ve = t + strlen(t);
        while (ve > t && (isspace((unsigned char)ve[-1]) || ve[-1] == ',')) *--ve = '\0';
    }
    if (!*t) return 1;
    snprintf(ed->variants[ed->variant_count], 64, "%s", t);
    ed->values[ed->variant_count] = (*next_val)++;
    ed->variant_count++;
    return 1;
}

static int scan_structs_and_enums(Compiler *c) {
    for (int i = 0; i < c->line_count; ++i) {
        if (c->lines[i].indent != 0) continue;
        char copy[512];
        snprintf(copy, sizeof(copy), "%s", c->lines[i].text);
        strip_inline_comment(copy);
        char *text = (char *)trim(copy);

        if (starts(text, "enum ")) {
            char *colon = strchr(text + 5, ':');
            if (!colon || c->enum_count >= 32) {
                c->current_line = c->lines[i].number;
                set_error(c, "invalid enum declaration");
                return 0;
            }
            EnumDef *ed = &c->enums[c->enum_count++];
            memset(ed, 0, sizeof(*ed));
            ed->line_start = i;
            char *ne = colon;
            while (ne > text + 5 && isspace((unsigned char)ne[-1])) ne--;
            snprintf(ed->name, sizeof(ed->name), "%.*s", (int)(ne - (text + 5)), text + 5);
            int64_t next_val = 0;
            char *inline_rest = (char *)trim(colon + 1);
            if (*inline_rest) {
                char *p = inline_rest;
                while (*p) {
                    char *cm = strchr(p, ',');
                    if (cm) *cm = '\0';
                    if (!parse_enum_variant(ed, p, &next_val)) {
                        c->current_line = c->lines[i].number;
                        set_error(c, "too many enum variants");
                        return 0;
                    }
                    if (!cm) break;
                    p = cm + 1;
                }
                ed->line_end = i + 1;
            } else {
                int j = i + 1;
                while (j < c->line_count && (c->lines[j].indent > 0 || !*trim(c->lines[j].text))) {
                    char vbuf[256];
                    snprintf(vbuf, sizeof(vbuf), "%s", c->lines[j].text);
                    strip_inline_comment(vbuf);
                    if (!parse_enum_variant(ed, vbuf, &next_val)) {
                        c->current_line = c->lines[j].number;
                        set_error(c, "too many enum variants");
                        return 0;
                    }
                    j++;
                }
                ed->line_end = j;
            }
        } else if (starts(text, "struct ")) {
            char *colon = strchr(text + 7, ':');
            if (!colon || c->struct_count >= 32) {
                c->current_line = c->lines[i].number;
                set_error(c, "invalid struct declaration");
                return 0;
            }
            StructDef *sd = &c->structs[c->struct_count++];
            memset(sd, 0, sizeof(*sd));
            sd->line_start = i;
            char *ne = colon;
            while (ne > text + 7 && isspace((unsigned char)ne[-1])) ne--;
            snprintf(sd->name, sizeof(sd->name), "%.*s", (int)(ne - (text + 7)), text + 7);
            int j = i + 1;
            while (j < c->line_count && (c->lines[j].indent > 0 || !*trim(c->lines[j].text))) {
                char lbuf[512];
                snprintf(lbuf, sizeof(lbuf), "%s", c->lines[j].text);
                strip_inline_comment(lbuf);
                char *lt = (char *)trim(lbuf);
                if (!*lt) { j++; continue; }
                int kwlen = 0;
                if (starts(lt, "def ")) kwlen = 4;
                else if (starts(lt, "function ")) kwlen = 9;
                else if (starts(lt, "skill ")) kwlen = 6;
                else if (starts(lt, "fn ")) kwlen = 3;
                if (c->lines[j].indent == 4 && kwlen) {
                    if (c->func_count >= 128) {
                        c->current_line = c->lines[j].number;
                        set_error(c, "too many functions");
                        return 0;
                    }
                    Function *fn = &c->funcs[c->func_count++];
                    if (!parse_func_header(c, fn, lt + kwlen, 0, sd->name, c->lines[j].number)) return 0;
                    int k = j + 1;
                    while (k < c->line_count && (c->lines[k].indent > 4 || !*trim(c->lines[k].text))) k++;
                    fn->line_start = j;
                    fn->line_end = k;
                    fn->body_indent = 8;
                    fn->const_slot = add_const(c, mval_func(0, (uint16_t)fn->arity, 0, 0));
                    j = k;
                    continue;
                }
                if (c->lines[j].indent == 4) {
                    if (sd->field_count >= 16) {
                        c->current_line = c->lines[j].number;
                        set_error(c, "struct has more than 16 fields");
                        return 0;
                    }
                    char *fc = strchr(lt, ':');
                    size_t flen = fc ? (size_t)(fc - lt) : strlen(lt);
                    while (flen && isspace((unsigned char)lt[flen - 1])) flen--;
                    int fi = sd->field_count++;
                    snprintf(sd->fields[fi], 64, "%.*s", (int)flen, lt);
                    sd->field_types[fi][0] = '\0';
                    if (fc) {
                        const char *ft = trim(fc + 1);
                        size_t ftl = strlen(ft);
                        while (ftl && isspace((unsigned char)ft[ftl - 1])) ftl--;
                        if (ftl >= 32) ftl = 31;
                        memcpy(sd->field_types[fi], ft, ftl);
                        sd->field_types[fi][ftl] = '\0';
                    }
                }
                j++;
            }
            sd->line_end = j;
        }
    }
    return 1;
}

int infer_expr_struct_id(Compiler *c, const char *expr) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", expr);
    char *t = (char *)trim(buf);
    char *lp = strchr(t, '(');
    if (lp) {
        size_t n = (size_t)(lp - t);
        while (n && isspace((unsigned char)t[n - 1])) n--;
        int sid = find_struct(c, t, n);
        if (sid >= 0) return sid;
        Function *fn = find_function(c, t, n);
        if (fn && fn->ret_type[0]) return find_struct(c, fn->ret_type, strlen(fn->ret_type));
        /* obj.method(...) -> check StructName__method return type */
        char *dot = memchr(t, '.', n);
        if (dot) {
            int slot = scope_find(c->scope, t, (size_t)(dot - t));
            if (slot >= 0 && c->scope->struct_id[slot] >= 0) {
                char mname[128];
                snprintf(mname, sizeof(mname), "%s__%.*s",
                         c->structs[c->scope->struct_id[slot]].name,
                         (int)(n - (size_t)(dot - t) - 1), dot + 1);
                Function *mfn = find_function(c, mname, strlen(mname));
                if (mfn && mfn->ret_type[0])
                    return find_struct(c, mfn->ret_type, strlen(mfn->ret_type));
            }
        }
        return -1;
    }
    int slot = scope_find(c->scope, t, strlen(t));
    if (slot >= 0) return c->scope->struct_id[slot];
    return -1;
}
