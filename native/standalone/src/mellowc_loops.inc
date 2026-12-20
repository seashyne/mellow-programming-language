/* For-loop statement compiler and the range-argument helpers it needs.
 * Included by mellowc.c so that file stays the only translation unit. */

static const char *find_top_level_in(const char *text) {
    int depth = 0, quote = 0, i;
    for (i = 0; text[i]; ++i) {
        char ch = text[i];
        if (quote) {
            if (ch == '\\' && text[i + 1]) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') depth++;
        else if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) depth--;
        else if (depth == 0 && ch == 'i' && text[i + 1] == 'n' &&
                 i > 0 && isspace((unsigned char)text[i - 1]) &&
                 isspace((unsigned char)text[i + 2]))
            return text + i;
    }
    return NULL;
}

static void free_parts(char *parts[3], int count) {
    int i;
    for (i = 0; i < count; ++i) free(parts[i]);
}

static int split_range_args(Compiler *c, const char *start, const char *stop, char *parts[3], int *count) {
    int depth = 0, quote = 0;
    const char *p, *seg = start;
    *count = 0;
    for (p = start; ; ++p) {
        char ch = *p;
        int at_end = (p == stop || ch == '\0');
        if (!at_end) {
            if (quote) {
                if (ch == '\\' && p + 1 < stop) { ++p; continue; }
                if (ch == quote) quote = 0;
                continue;
            }
            if (ch == '"' || ch == '\'') { quote = ch; continue; }
            if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
            if (ch == ')' || ch == ']' || ch == '}') { if (depth > 0) depth--; continue; }
            if (!(ch == ',' && depth == 0)) continue;
        }
        {
            const char *a = seg, *b = p;
            while (a < b && isspace((unsigned char)*a)) a++;
            while (b > a && isspace((unsigned char)b[-1])) b--;
            if (a == b) { set_error(c, "empty range argument"); return 0; }
            if (*count >= 3) { set_error(c, "range accepts at most 3 arguments"); return 0; }
            parts[*count] = copy_text(a, (size_t)(b - a));
            if (!parts[*count]) { set_error(c, "out of memory"); return 0; }
            (*count)++;
        }
        if (at_end) break;
        seg = p + 1;
    }
    return *count > 0;
}

static const char *find_top_level_dotdot(const char *text, int *inclusive) {
    int depth = 0, quote = 0;
    *inclusive = 0;
    for (int i = 0; text[i]; ++i) {
        char ch = text[i];
        if (quote) {
            if (ch == '\\' && text[i + 1]) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') depth++;
        else if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) depth--;
        else if (depth == 0 && ch == '.' && text[i + 1] == '.') {
            if (text[i + 2] == '=') *inclusive = 1;
            return text + i;
        }
    }
    return NULL;
}

static int compile_for_bounds(Compiler *c, int *position, int end, int indent,
                              const char *name_start, size_t name_len,
                              const char *start_expr, const char *stop_expr,
                              const char *step_expr, int inclusive, int depth) {
    char iname[40], ename[40], sname[40];
    int seq = (int)c->code_len;
    int slot = scope_slot(c->scope, name_start, name_len, 1);
    snprintf(iname, sizeof(iname), "__range_i_%d", seq);
    snprintf(ename, sizeof(ename), "__range_end_%d", seq);
    snprintf(sname, sizeof(sname), "__range_step_%d", seq);
    int islot = scope_slot(c->scope, iname, strlen(iname), 1);
    int eslot = scope_slot(c->scope, ename, strlen(ename), 1);
    int sslot = scope_slot(c->scope, sname, strlen(sname), 1);
    if (slot < 0 || islot < 0 || eslot < 0 || sslot < 0) {
        set_error(c, "too many variables in scope"); return 0;
    }
    if (!compile_expr(c, start_expr) || emit(c, MOP_STORE_LOCAL, islot, 0, 0) < 0 ||
        !compile_expr(c, stop_expr) || emit(c, MOP_STORE_LOCAL, eslot, 0, 0) < 0 ||
        !compile_expr(c, step_expr) || emit(c, MOP_STORE_LOCAL, sslot, 0, 0) < 0) return 0;

    int cmp_pos = inclusive ? MCMP_LE : MCMP_LT;
    int cmp_neg = inclusive ? MCMP_GE : MCMP_GT;
    int is_step_one = (strcmp(step_expr, "1") == 0);
    int loop = (int)c->code_len;
    if (is_step_one) {
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, eslot, 0, 0);
        emit(c, MOP_COMPARE, cmp_pos, 0, 0);
    } else {
        emit(c, MOP_LOAD_LOCAL, sslot, 0, 0);
        int z1 = add_const(c, mval_i64(0)); emit(c, MOP_PUSH_CONST, z1, 0, 0);
        emit(c, MOP_COMPARE, MCMP_GT, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0); emit(c, MOP_LOAD_LOCAL, eslot, 0, 0);
        emit(c, MOP_COMPARE, cmp_pos, 0, 0);
        emit(c, MOP_BOOL_AND, 0, 0, 0);
        emit(c, MOP_LOAD_LOCAL, sslot, 0, 0);
        int z2 = add_const(c, mval_i64(0)); emit(c, MOP_PUSH_CONST, z2, 0, 0);
        emit(c, MOP_COMPARE, MCMP_LT, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0); emit(c, MOP_LOAD_LOCAL, eslot, 0, 0);
        emit(c, MOP_COMPARE, cmp_neg, 0, 0);
        emit(c, MOP_BOOL_AND, 0, 0, 0);
        emit(c, MOP_BOOL_OR, 0, 0, 0);
    }
    int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
    emit(c, MOP_LOAD_LOCAL, islot, 0, 0); emit(c, MOP_STORE_LOCAL, slot, 0, 0);
    (*position)++;
    if (!compile_block(c, position, end, indent + 4)) return 0;
    for (int j = 0; j < c->loop_continue_count[depth]; ++j)
        c->code[c->loop_continues[depth][j]].a = (int32_t)c->code_len;
    emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
    if (is_step_one) {
        int one = add_const(c, mval_i64(1)); emit(c, MOP_PUSH_CONST, one, 0, 0);
    } else {
        emit(c, MOP_LOAD_LOCAL, sslot, 0, 0);
    }
    emit(c, MOP_ADD, 0, 0, 0);
    emit(c, MOP_STORE_LOCAL, islot, 0, 0);
    emit(c, MOP_JUMP, loop, 0, 0);
    c->code[jf].a = (int32_t)c->code_len;
    for (int j = 0; j < c->loop_break_count[depth]; ++j)
        c->code[c->loop_breaks[depth][j]].a = (int32_t)c->code_len;
    c->loop_depth--;
    return 1;
}

static int compile_for_statement(Compiler *c, int *position, int end, int indent, char *text) {
    const char *in_pos, *name_start, *iter;
    size_t name_len, iter_len, k;
    int slot, loop, jf;
    int depth=c->loop_depth++;
    c->loop_try_depth[depth]=c->try_body_depth;
    c->loop_break_count[depth]=0;
    c->loop_continue_count[depth]=0;
    text[strlen(text)-1]='\0';
    in_pos=find_top_level_in(text);
    name_start=trim((char*)text+4);
    if(!in_pos){
        /* Lua numeric for: `for i = start, stop[, step] do ... end` (inclusive) */
        int eq = find_assignment(name_start);
        if (eq > 0) {
            char *parts[3]={NULL,NULL,NULL};
            int nargs=0;
            size_t vlen=(size_t)eq;
            while(vlen && isspace((unsigned char)name_start[vlen-1])) vlen--;
            if(!vlen || !(isalpha((unsigned char)name_start[0])||name_start[0]=='_') || vlen>=128){
                set_error(c,"invalid loop variable name"); return 0;
            }
            const char *bounds = trim((char*)name_start + eq + 1);
            if(!split_range_args(c, bounds, bounds + strlen(bounds), parts, &nargs) || nargs < 2){
                free_parts(parts, nargs); set_error(c,"Lua for loop expects 'for i = start, stop[, step] do'"); return 0;
            }
            int ok = compile_for_bounds(c, position, end, indent, name_start, vlen,
                                        parts[0], parts[1], nargs == 3 ? parts[2] : "1", 1, depth);
            free_parts(parts, nargs);
            return ok;
        }
        set_error(c,"expected 'for name in ...:'");return 0;
    }
    name_len=(size_t)(in_pos-name_start);
    while(name_len&&isspace((unsigned char)name_start[name_len-1]))name_len--;
    iter=trim((char*)in_pos+2);
    if(memchr(name_start,',',name_len)){
        char lhs_buf[256];
        snprintf(lhs_buf,sizeof(lhs_buf),"%.*s",(int)name_len,name_start);
        return compile_destructured_for(c,position,end,indent,lhs_buf,iter,depth);
    }
    if(!name_len||!(isalpha((unsigned char)name_start[0])||name_start[0]=='_')||name_len>=128){
        set_error(c,"invalid loop variable name");return 0;
    }
    for(k=1;k<name_len;++k)
        if(!(isalnum((unsigned char)name_start[k])||name_start[k]=='_')){
            set_error(c,"invalid loop variable name");return 0;
        }
    iter_len=strlen(iter);
    {
        int inclusive = 0;
        const char *dd = find_top_level_dotdot(iter, &inclusive);
        if (dd && dd > iter) {
            char *a = copy_text(iter, (size_t)(dd - iter));
            const char *b_raw = trim((char *)(dd + (inclusive ? 3 : 2)));
            char *b = copy_text(b_raw, strlen(b_raw));
            if (!a || !b) { free(a); free(b); set_error(c, "out of memory"); return 0; }
            size_t al = strlen(a);
            while (al && isspace((unsigned char)a[al - 1])) a[--al] = '\0';
            int ok = compile_for_bounds(c, position, end, indent, name_start, name_len,
                                        trim(a), b, "1", inclusive, depth);
            free(a); free(b);
            return ok;
        }
    }
    if (starts(iter,"range(")) {
        char *parts[3]={NULL,NULL,NULL};
        const char *start_expr, *stop_expr, *step_expr;
        int nargs;
        if(iter_len<8||iter[iter_len-1]!=')'){
            set_error(c,"invalid range(...) in for loop");return 0;
        }
        if(!split_range_args(c,iter+6,iter+iter_len-1,parts,&nargs)){free_parts(parts,nargs);return 0;}
        start_expr=nargs>=2?parts[0]:"0";
        stop_expr=nargs>=2?parts[1]:parts[0];
        step_expr=nargs==3?parts[2]:"1";
        if(nargs==3){
            char *endp=NULL;
            long v=strtol(step_expr,&endp,10);
            if(endp&&endp!=step_expr&&*trim(endp)=='\0'&&v==0){
                free_parts(parts,nargs);set_error(c,"range: step cannot be 0");return 0;
            }
        }
        int ok = compile_for_bounds(c, position, end, indent, name_start, name_len,
                                    start_expr, stop_expr, step_expr, 0, depth);
        free_parts(parts, nargs);
        return ok;
    } else {
        char ivar[40], cvar[40];
        int islot, cslot, seq=(int)c->code_len;
        snprintf(ivar,sizeof(ivar),"__idx_%d",seq);
        snprintf(cvar,sizeof(cvar),"__cnt_%d",seq);
        islot=scope_slot(c->scope,ivar,strlen(ivar),1);
        cslot=scope_slot(c->scope,cvar,strlen(cvar),1);
        slot=scope_slot(c->scope,name_start,name_len,1);
        if(islot<0||cslot<0||slot<0){set_error(c,"too many variables in scope");return 0;}
        if(!compile_expr(c,iter)||emit(c,MOP_STORE_LOCAL,cslot,0,0)<0)return 0;
        {int zero=add_const(c,mval_i64(0));emit(c,MOP_PUSH_CONST,zero,0,0);emit(c,MOP_STORE_LOCAL,islot,0,0);}
        loop=(int)c->code_len;
        emit(c,MOP_LOAD_LOCAL,islot,0,0);emit(c,MOP_LOAD_LOCAL,cslot,0,0);emit(c,MOP_LEN,0,0,0);emit(c,MOP_COMPARE,MCMP_LT,0,0);
        jf=emit(c,MOP_JUMP_IF_FALSE,0,0,0);
        emit(c,MOP_LOAD_LOCAL,cslot,0,0);emit(c,MOP_LOAD_LOCAL,islot,0,0);emit(c,MOP_GETITEM,0,0,0);emit(c,MOP_STORE_LOCAL,slot,0,0);
        (*position)++;
        if(!compile_block(c,position,end,indent+4))return 0;
        for(int j=0;j<c->loop_continue_count[depth];++j)c->code[c->loop_continues[depth][j]].a=(int32_t)c->code_len;
        emit(c,MOP_LOAD_LOCAL,islot,0,0);
        {int one=add_const(c,mval_i64(1));emit(c,MOP_PUSH_CONST,one,0,0);}
        emit(c,MOP_ADD,0,0,0);emit(c,MOP_STORE_LOCAL,islot,0,0);emit(c,MOP_JUMP,loop,0,0);
        c->code[jf].a=(int32_t)c->code_len;
        for(int j=0;j<c->loop_break_count[depth];++j)c->code[c->loop_breaks[depth][j]].a=(int32_t)c->code_len;
        c->loop_depth--;
        return 1;
    }
}
