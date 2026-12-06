/* Pattern matching statement compiler: match <expr>: / case <p1> | <p2>: / case _: */

static int compile_match_statement(Compiler *c, int *position, int end, int indent, char *text) {
    char subj_name[48];
    int end_jumps[64];
    int end_count = 0;
    int seq = (int)c->code_len;
    size_t tlen = strlen(text);
    if (tlen < 7 || text[tlen - 1] != ':') {
        set_error(c, "match statement must end with ':'");
        return 0;
    }
    text[tlen - 1] = '\0';
    if (!compile_expr(c, trim(text + 6))) return 0;
    snprintf(subj_name, sizeof(subj_name), "__match_%d", seq);
    int subj_slot = scope_slot(c->scope, subj_name, strlen(subj_name), 1);
    if (subj_slot < 0 || emit(c, MOP_STORE_LOCAL, subj_slot, 0, 0) < 0) return 0;
    (*position)++;

    int case_indent = -1;
    while (*position < end) {
        char lbuf[512];
        snprintf(lbuf, sizeof(lbuf), "%s", c->lines[*position].text);
        strip_inline_comment(lbuf);
        char *ct = (char *)trim(lbuf);
        if (!*ct) { (*position)++; continue; }
        int ind = c->lines[*position].indent;
        if (case_indent < 0) {
            if (ind <= indent) break;
            case_indent = ind;
        } else if (ind != case_indent) {
            break;
        }
        c->current_line = c->lines[*position].number;
        size_t clen = strlen(ct);
        if (clen < 2 || ct[clen - 1] != ':') {
            set_error(c, "match arm must end with ':'");
            return 0;
        }
        ct[clen - 1] = '\0';

        int is_wildcard = 0;
        char *pats = NULL;
        if (strcmp(ct, "else") == 0) {
            is_wildcard = 1;
        } else if (starts(ct, "case ")) {
            pats = (char *)trim(ct + 5);
            if (strcmp(pats, "_") == 0) is_wildcard = 1;
        } else {
            set_error(c, "expected 'case <pattern>:' inside match");
            return 0;
        }

        int jump_false = -1;
        if (!is_wildcard) {
            /* Split patterns by top-level '|' */
            int pat_count = 0;
            char *p = pats;
            while (*p) {
                char *bar = p;
                int depth = 0;
                char quote = 0;
                while (*bar) {
                    if (quote) {
                        if (*bar == '\\' && bar[1]) { bar += 2; continue; }
                        if (*bar == quote) quote = 0;
                    } else if (*bar == '"' || *bar == '\'') {
                        quote = *bar;
                    } else if (*bar == '(' || *bar == '[' || *bar == '{') {
                        depth++;
                    } else if ((*bar == ')' || *bar == ']' || *bar == '}') && depth > 0) {
                        depth--;
                    } else if (*bar == '|' && depth == 0) {
                        break;
                    }
                    bar++;
                }
                int has_more = (*bar == '|');
                *bar = '\0';
                char *one = (char *)trim(p);
                if (!*one) { set_error(c, "empty match pattern"); return 0; }
                if (emit(c, MOP_LOAD_LOCAL, subj_slot, 0, 0) < 0 ||
                    !compile_expr(c, one) ||
                    emit(c, MOP_COMPARE, MCMP_EQ, 0, 0) < 0) return 0;
                if (pat_count > 0 && emit(c, MOP_BOOL_OR, 0, 0, 0) < 0) return 0;
                pat_count++;
                if (!has_more) break;
                p = bar + 1;
            }
            jump_false = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
            if (jump_false < 0) return 0;
        }

        (*position)++;
        if (!compile_block(c, position, end, case_indent + 4)) return 0;
        if (!is_wildcard) {
            if (end_count < 64) end_jumps[end_count++] = emit(c, MOP_JUMP, 0, 0, 0);
            c->code[jump_false].a = (int32_t)c->code_len;
        } else {
            break;
        }
    }

    for (int j = 0; j < end_count; ++j) {
        c->code[end_jumps[j]].a = (int32_t)c->code_len;
    }
    return 1;
}
