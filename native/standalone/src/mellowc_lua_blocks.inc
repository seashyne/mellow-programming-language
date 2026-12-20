#include "mellowc_lua_helpers.inc"

static int lb_cur_indent(LuaBlkFrame *stack, int sp, int raw_indent) {
    if (sp == 0) return raw_indent;
    LuaBlkFrame *top = &stack[sp - 1];
    if (top->body_raw < 0) top->body_raw = raw_indent;
    int delta = raw_indent > top->body_raw ? raw_indent - top->body_raw : 0;
    return top->emit_indent + 4 + delta;
}

int normalize_lua_blocks(Compiler *c) {
    LineBuf out = {0};
    LuaBlkFrame stack[64];
    int sp = 0;

    for (int i = 0; i < c->line_count; ++i) {
        SourceLine *sl = &c->lines[i];
        char *buf = copy_text(sl->text, strlen(sl->text));
        if (!buf) { lb_free(&out); set_error(c, "out of memory"); return 0; }
        strip_inline_comment(buf);
        char *t = (char *)trim(buf);
        int num = sl->number;
        if (!*t) { free(buf); continue; }
        c->current_line = num;

        if (is_word_cmd(t, "end")) {
            if (sp == 0) { free(buf); lb_free(&out); set_error(c, "unexpected 'end' without matching block"); return 0; }
            if (stack[sp - 1].kind == LBLK_CASE && sp >= 2 && stack[sp - 2].kind == LBLK_MATCH) sp--;
            sp--;
            free(buf);
            continue;
        }
        int handled = 0;
        int sl_indent = lb_cur_indent(stack, sp, sl->indent);
        if (!lb_try_single_line_lua(&out, t, sl_indent, num, &handled)) { free(buf); lb_free(&out); return 0; }
        if (handled) { free(buf); continue; }

        if (sp > 0 && stack[sp - 1].kind == LBLK_REPEAT && starts(t, "until ")) {
            int ei = stack[--sp].emit_indent;
            if (!lb_push(&out, t, ei, num)) { free(buf); lb_free(&out); return 0; }
            free(buf); continue;
        }
        if (sp > 0 && (stack[sp - 1].kind == LBLK_IF) && (starts(t, "elseif ") || starts(t, "elif "))) {
            int ei = stack[sp - 1].emit_indent;
            stack[sp - 1].body_raw = -1;
            const char *cond = starts(t, "elseif ") ? t + 7 : t + 5;
            size_t clen = strlen(cond);
            if (lb_word_end(cond, "then")) clen -= 4;
            else if (clen && cond[clen - 1] == ':') clen--;
            char *hdr = (char *)malloc(clen + 8u);
            if (!hdr) { free(buf); lb_free(&out); return 0; }
            memcpy(hdr, "elif ", 5); memcpy(hdr + 5, cond, clen); hdr[5 + clen] = '\0';
            int ok = lb_emit_with_colon(&out, hdr, strlen(hdr), ei, num);
            free(hdr); free(buf);
            if (!ok) { lb_free(&out); return 0; }
            continue;
        }
        if (sp > 0 && (stack[sp - 1].kind == LBLK_TRY) && (is_word_cmd(t, "catch") || is_word_cmd(t, "finally"))) {
            int ei = stack[sp - 1].emit_indent;
            stack[sp - 1].body_raw = -1;
            size_t tl = strlen(t);
            int ok = (t[tl - 1] == ':') ? lb_push(&out, t, ei, num) : lb_emit_with_colon(&out, t, tl, ei, num);
            free(buf);
            if (!ok) { lb_free(&out); return 0; }
            continue;
        }
        if (sp > 0 && (stack[sp - 1].kind == LBLK_IF || stack[sp - 1].kind == LBLK_MATCH || stack[sp - 1].kind == LBLK_CASE) &&
            (strcmp(t, "else") == 0 || strcmp(t, "else:") == 0)) {
            if (stack[sp - 1].kind == LBLK_CASE) sp--;
            int ei = stack[sp - 1].kind == LBLK_MATCH ? stack[sp - 1].emit_indent + 4 : stack[sp - 1].emit_indent;
            stack[sp - 1].body_raw = -1;
            int ok = lb_push(&out, "else:", ei, num);
            if (ok && stack[sp - 1].kind == LBLK_MATCH && sp < 64)
                stack[sp++] = (LuaBlkFrame){LBLK_CASE, ei, sl->indent, -1};
            free(buf);
            if (!ok) { lb_free(&out); return 0; }
            continue;
        }
        if (sp > 0 && (stack[sp - 1].kind == LBLK_MATCH || stack[sp - 1].kind == LBLK_CASE) && starts(t, "case ")) {
            if (stack[sp - 1].kind == LBLK_CASE) sp--;
            int ei = stack[sp - 1].emit_indent + 4;
            size_t tl = strlen(t);
            int ok = (t[tl - 1] == ':') ? lb_push(&out, t, ei, num) : lb_emit_with_colon(&out, t, tl, ei, num);
            if (ok && sp < 64) stack[sp++] = (LuaBlkFrame){LBLK_CASE, ei, sl->indent, -1};
            free(buf);
            if (!ok) { lb_free(&out); return 0; }
            continue;
        }

        size_t tlen = strlen(t);
        int has_colon = (tlen > 0 && t[tlen - 1] == ':');
        if (!has_colon && !lb_has_top_colon(t) && (starts(t, "if ") || starts(t, "check "))) {
            if (sp >= 64) { free(buf); lb_free(&out); set_error(c, "block nesting too deep"); return 0; }
            int ei = lb_cur_indent(stack, sp, sl->indent);
            size_t hlen = lb_word_end(t, "then") ? tlen - 4 : tlen;
            int ok = lb_emit_with_colon(&out, t, hlen, ei, num);
            stack[sp++] = (LuaBlkFrame){LBLK_IF, ei, sl->indent, -1};
            free(buf); if (!ok) { lb_free(&out); return 0; } continue;
        }
        if (!has_colon && !lb_has_top_colon(t) && (starts(t, "while ") || starts(t, "for "))) {
            if (sp >= 64) { free(buf); lb_free(&out); set_error(c, "block nesting too deep"); return 0; }
            int ei = lb_cur_indent(stack, sp, sl->indent);
            size_t hlen = lb_word_end(t, "do") ? tlen - 2 : tlen;
            int ok = lb_emit_with_colon(&out, t, hlen, ei, num);
            stack[sp++] = (LuaBlkFrame){LBLK_LOOP, ei, sl->indent, -1};
            free(buf); if (!ok) { lb_free(&out); return 0; } continue;
        }
        if (has_colon && starts(t, "elseif ")) {
            int ei = lb_cur_indent(stack, sp, sl->indent);
            char *rew = (char *)malloc(tlen);
            if (!rew) { free(buf); lb_free(&out); return 0; }
            memcpy(rew, "elif ", 5); memcpy(rew + 5, t + 7, tlen - 7); rew[tlen - 2] = '\0';
            int ok = lb_push(&out, rew, ei, num);
            free(rew); free(buf); if (!ok) { lb_free(&out); return 0; } continue;
        }
        LuaBlkKind dk = LBLK_FN;
        if (!has_colon && lb_is_bare_decl(t, &dk)) {
            if (sp >= 64) { free(buf); lb_free(&out); set_error(c, "block nesting too deep"); return 0; }
            int ei = lb_cur_indent(stack, sp, sl->indent);
            int ok = lb_emit_with_colon(&out, t, tlen, ei, num);
            stack[sp++] = (LuaBlkFrame){dk, ei, sl->indent, -1};
            free(buf); if (!ok) { lb_free(&out); return 0; } continue;
        }

        int emit_ind = lb_cur_indent(stack, sp, sl->indent);
        int ok = lb_push(&out, t, emit_ind, num);
        free(buf);
        if (!ok) { lb_free(&out); return 0; }
    }
    if (sp > 0) {
        c->current_line = stack[sp - 1].raw_indent >= 0 && c->line_count > 0 ? c->lines[c->line_count - 1].number : c->current_line;
        lb_free(&out);
        set_error(c, stack[sp - 1].kind == LBLK_REPEAT ? "unclosed 'repeat' block: expected 'until'" : "unclosed block: expected 'end'");
        return 0;
    }
    for (int i = 0; i < c->line_count; ++i) free(c->lines[i].text);
    free(c->lines);
    c->lines = out.lines;
    c->line_count = out.count;
    return 1;
}
