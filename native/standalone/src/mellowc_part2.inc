static int compile_statement(Compiler *c, int *position, int end, int indent) {
    SourceLine *line=&c->lines[*position];
    char *text=(char*)trim(line->text);
    int assign;
    c->current_line=line->number;
    c->current_col=0;
    strip_inline_comment(text);
    text=(char*)trim(text);
    if (!*text || starts(text,"//") || *text=='#') { (*position)++; return 1; }
    {
        int import_result = parse_import_statement(c, text);
        if (import_result < 0) return 0;
        if (import_result > 0) { (*position)++; return 1; }
    }
    if (strcmp(text,"try:")==0) {
        int try_idx, try_end, catch_label=0, finally_label=0, end_label;
        int err_slot=-1, has_catch=0, has_finally=0;
        try_idx=emit(c,MOP_TRY_BEGIN,0,0,-1);
        if(try_idx<0)return 0;
        (*position)++;
        c->try_body_depth++;
        if(!compile_block(c,position,end,indent+4))return 0;
        c->try_body_depth--;
        try_end=emit(c,MOP_TRY_END,0,0,0);
        if(try_end<0)return 0;
        while(*position<end && c->lines[*position].indent==indent){
            char *nx=(char*)trim(c->lines[*position].text);
            strip_inline_comment(nx);
            nx=(char*)trim(nx);
            if(starts(nx,"catch")){
                char *colon=strrchr(nx,':');
                const char *ns;
                size_t nlen;
                char name[128];
                int slot;
                if(!colon||colon[1]!='\0'){set_error(c,"catch must end with ':'");return 0;}
                if(has_catch){set_error(c,"duplicate catch block");return 0;}
                has_catch=1;
                catch_label=(int)c->code_len;
                ns=nx+5;
                while(*ns==' ')ns++;
                nlen=(size_t)(colon-ns);
                while(nlen&&isspace((unsigned char)ns[nlen-1]))nlen--;
                if(nlen>=sizeof(name)){set_error(c,"catch variable name too long");return 0;}
                memcpy(name,ns,nlen);name[nlen]='\0';
                if(nlen){
                    slot=scope_slot(c->scope,name,nlen,1);
                    if(slot<0){set_error(c,"too many variables in scope");return 0;}
                    err_slot=slot;
                    emit(c,MOP_STORE_LOCAL,slot,0,0);
                }else{
                    emit(c,MOP_POP,0,0,0);
                }
                c->current_line=c->lines[*position].number;
                (*position)++;
                if(!compile_block(c,position,end,indent+4))return 0;
                continue;
            }
            if(starts(nx,"finally")){
                if(strcmp(nx,"finally:")!=0){set_error(c,"finally must end with ':'");return 0;}
                if(has_finally){set_error(c,"duplicate finally block");return 0;}
                has_finally=1;
                finally_label=(int)c->code_len;
                c->current_line=c->lines[*position].number;
                (*position)++;
                if(!compile_block(c,position,end,indent+4))return 0;
                continue;
            }
            break;
        }
        if(!has_catch&&!has_finally){set_error(c,"try requires catch or finally");return 0;}
        if(has_finally){emit(c,MOP_RETHROW,0,0,0);}
        end_label=(int)c->code_len;
        c->code[try_idx].a=catch_label;
        c->code[try_idx].b=finally_label;
        c->code[try_idx].c=err_slot;
        c->code[try_end].a=end_label;
        return 1;
    }
    if (starts(text,"struct ")) {
        for(int i=0;i<c->struct_count;++i)if(c->structs[i].line_start==*position){*position=c->structs[i].line_end;return 1;}
        (*position)++;return 1;
    }
    if (starts(text,"enum ")) {
        for(int i=0;i<c->enum_count;++i)if(c->enums[i].line_start==*position){*position=c->enums[i].line_end;return 1;}
        (*position)++;return 1;
    }
    if (starts(text,"match ")) {
        return compile_match_statement(c, position, end, indent, text);
    }
    if (starts(text,"def ") || starts(text,"export def ") || starts(text,"export fn ") ||
        starts(text,"skill ") || starts(text,"fn ") || starts(text,"function ")) {
        Function *fn=NULL; int i;
        for(i=0;i<c->func_count;++i)if(c->funcs[i].line_start==*position){fn=&c->funcs[i];break;}
        *position=fn?fn->line_end:*position+1;
        return 1;
    }
    if ((starts(text,"if ")||starts(text,"check ")) && text[strlen(text)-1]==':') {
        int jump_false;
        int end_jumps[32];
        int end_count=0;
        int check_form=starts(text,"check ");
        text[strlen(text)-1]='\0';
        if(!compile_expr(c,text+(check_form?6:3)))return 0;
        jump_false=emit(c,MOP_JUMP_IF_FALSE,0,0,0);
        (*position)++;
        if(!compile_block(c,position,end,indent+4))return 0;
        while(*position<end && c->lines[*position].indent==indent){
            char *next=(char*)trim(c->lines[*position].text);
            strip_inline_comment(next);
            next=(char*)trim(next);
            if((starts(next,"elif ")||starts(next,"also ")||starts(next,"elseif ")) && next[strlen(next)-1]==':'){
                size_t kwl = starts(next,"elseif ") ? 7 : 5;
                if(end_count<32)end_jumps[end_count++]=emit(c,MOP_JUMP,0,0,0);
                c->code[jump_false].a=(int32_t)c->code_len;
                next[strlen(next)-1]='\0';
                c->current_line=c->lines[*position].number;
                if(!compile_expr(c,next+kwl))return 0;
                jump_false=emit(c,MOP_JUMP_IF_FALSE,0,0,0);
                (*position)++;
                if(!compile_block(c,position,end,indent+4))return 0;
                continue;
            }
            if(starts(next,"else:")){
                if(end_count<32)end_jumps[end_count++]=emit(c,MOP_JUMP,0,0,0);
                c->code[jump_false].a=(int32_t)c->code_len;
                c->current_line=c->lines[*position].number;
                (*position)++;
                if(!compile_block(c,position,end,indent+4))return 0;
                jump_false=-1;
            }
            break;
        }
        if(jump_false>=0)c->code[jump_false].a=(int32_t)c->code_len;
        for(int j=0;j<end_count;++j)c->code[end_jumps[j]].a=(int32_t)c->code_len;
        return 1;
    }
    if (is_word_cmd(text,"stop")) {
        emit(c,MOP_STOP,0,0,0);(*position)++;return 1;
    }
    if (starts(text,"raise ") || strcmp(text,"raise")==0 || starts(text,"throw ")) {
        const char *msg = starts(text,"raise ") ? trim(text+6) : starts(text,"throw ") ? trim(text+6) : "\"error\"";
        if(!compile_expr(c, *msg ? msg : "\"error\""))return 0;
        emit(c,MOP_SYSCALL,334,1,0);(*position)++;return 1;
    }
    if (starts(text,"show ")) {
        if(!compile_expr(c,trim(text+5)))return 0;
        emit(c,MOP_SYSCALL,1,1,0);
        (*position)++;return 1;
    }
    if (starts(text,"put ")) {
        const char *p=text+4;
        const char *into=NULL;
        int quote=0, depth=0;
        for(;*p;++p){
            if(quote){
                if(*p=='\\'&&p[1]){p++;continue;}
                if(*p==quote)quote=0;
                continue;
            }
            if(*p=='"'||*p=='\''){quote=*p;continue;}
            if(*p=='('||*p=='['||*p=='{'){depth++;continue;}
            if(*p==')'||*p==']'||*p=='}'){if(depth>0)depth--;continue;}
            if(depth==0&&strncmp(p," into ",6)==0){into=p;break;}
        }
        if(into){
            char expr[512];
            char name[128];
            const char *ns=into+6;
            size_t elen=(size_t)(into-(text+4)), nlen=strlen(ns);
            int slot;
            while(elen&&isspace((unsigned char)text[4+elen-1]))elen--;
            while(nlen&&isspace((unsigned char)ns[nlen-1]))nlen--;
            if(!elen||elen>=sizeof(expr)){set_error(c,"put requires a value before 'into'");return 0;}
            if(!nlen||nlen>=sizeof(name)){set_error(c,"put requires a list name after 'into'");return 0;}
            memcpy(expr,text+4,elen);expr[elen]='\0';
            memcpy(name,ns,nlen);name[nlen]='\0';
            slot=scope_find(c->scope,name,nlen);
            if(slot<0)slot=scope_find(&c->globals,name,nlen);
            if(slot<0){set_error(c,"unknown list in put");return 0;}
            emit(c,MOP_LOAD_LOCAL,slot,0,0);
            if(!compile_expr(c,expr))return 0;
            emit(c,MOP_SYSCALL,220,2,1);
            emit(c,MOP_STORE_LOCAL,slot,0,0);
            (*position)++;return 1;
        }
    }
    if (starts(text,"while ") && text[strlen(text)-1]==':') {
        int loop, jf, depth, fast_loop;
        text[strlen(text)-1]='\0';
        fast_loop = emit_fast_i64_branch_mod2_loop(c, position, end, indent, trim(text+6));
        if (fast_loop < 0) return 0;
        if (fast_loop) return 1;
        fast_loop = emit_fast_i64_list_mod_loop(c, position, end, indent, trim(text+6));
        if (fast_loop < 0) return 0;
        if (fast_loop) return 1;
        fast_loop = emit_fast_i64_add_func_loop(c, position, end, indent, trim(text+6));
        if (fast_loop < 0) return 0;
        if (fast_loop) return 1;
        fast_loop = emit_fast_string_append_loop(c, position, end, indent, trim(text+6));
        if (fast_loop < 0) return 0;
        if (fast_loop) return 1;
        fast_loop = emit_fast_i64_sum_loop(c, position, end, indent, trim(text+6));
        if (fast_loop < 0) return 0;
        if (fast_loop) return 1;
        loop=(int)c->code_len;
        depth=c->loop_depth++;
        c->loop_try_depth[depth]=c->try_body_depth;
        c->loop_break_count[depth]=0;
        c->loop_continue_count[depth]=0;
        {
            int fast_condition = emit_fast_i64_lt_jump(c, trim(text+6), &jf);
            if (fast_condition < 0) return 0;
            if (!fast_condition) {
                if(!compile_expr(c,text+6))return 0;
                jf=emit(c,MOP_JUMP_IF_FALSE,0,0,0);
            }
        }
        (*position)++;
        if(!compile_block(c,position,end,indent+4))return 0;
        for(int j=0;j<c->loop_continue_count[depth];++j)c->code[c->loop_continues[depth][j]].a=loop;
        emit(c,MOP_JUMP,loop,0,0);
        if (c->code[jf].opcode == MOP_JUMP_IF_LOCAL_I64_LT_FALSE) c->code[jf].c=(int32_t)c->code_len;
        else c->code[jf].a=(int32_t)c->code_len;
        for(int j=0;j<c->loop_break_count[depth];++j)c->code[c->loop_breaks[depth][j]].a=(int32_t)c->code_len;
        c->loop_depth--;
        return 1;
    }
    if (strcmp(text,"repeat:")==0) {
        int loop, depth;
        char *uline;
        depth=c->loop_depth++;
        c->loop_try_depth[depth]=c->try_body_depth;
        c->loop_break_count[depth]=0;
        c->loop_continue_count[depth]=0;
        loop=(int)c->code_len;
        (*position)++;
        if(!compile_block(c,position,end,indent+4))return 0;
        for(int j=0;j<c->loop_continue_count[depth];++j)
            c->code[c->loop_continues[depth][j]].a=(int32_t)c->code_len;
        if(*position>=end){set_error(c,"expected 'until <condition>' after repeat body");return 0;}
        uline=(char*)trim(c->lines[*position].text);
        strip_inline_comment(uline);
        uline=(char*)trim(uline);
        if(c->lines[*position].indent!=indent||!starts(uline,"until ")){
            set_error(c,"expected 'until <condition>' after repeat body");return 0;
        }
        c->current_line=c->lines[*position].number;
        if(!compile_expr(c,trim(uline+6)))return 0;
        emit(c,MOP_JUMP_IF_FALSE,loop,0,0);
        (*position)++;
        for(int j=0;j<c->loop_break_count[depth];++j)
            c->code[c->loop_breaks[depth][j]].a=(int32_t)c->code_len;
        c->loop_depth--;
        return 1;
    }
    if (starts(text,"loop ") && text[strlen(text)-1]==':') {
        char *rest, *limit=NULL;
        int slot, loop, jf, depth;
        rest=(char*)trim(text+5);
        rest[strlen(rest)-1]='\0';
        rest=(char*)trim(rest);
        {
            size_t n=strlen(rest);
            if(n>6&&strcmp(rest+n-6," times")==0){
                rest[n-6]='\0';
                limit=(char*)trim(rest);
            } else if(starts(rest,"count <")){
                limit=(char*)trim(rest+7);
            } else if(starts(rest,"count<")){
                limit=(char*)trim(rest+6);
            }
        }
        if(!limit||!*limit){
            set_error(c,"unsupported loop form: use 'loop N times:', 'loop count < N:', while or for");
            return 0;
        }
        slot=scope_slot(c->scope,"count",5,1);
        if(slot<0){set_error(c,"too many variables in scope");return 0;}
        {int zero=add_const(c,mval_i64(0));emit(c,MOP_PUSH_CONST,zero,0,0);}
        emit(c,MOP_STORE_LOCAL,slot,0,0);
        depth=c->loop_depth++;
        c->loop_try_depth[depth]=c->try_body_depth;
        c->loop_break_count[depth]=0;
        c->loop_continue_count[depth]=0;
        loop=(int)c->code_len;
        emit(c,MOP_LOAD_LOCAL,slot,0,0);
        if(!compile_expr(c,limit))return 0;
        emit(c,MOP_COMPARE,MCMP_LT,0,0);
        jf=emit(c,MOP_JUMP_IF_FALSE,0,0,0);
        (*position)++;
        if(!compile_block(c,position,end,indent+4))return 0;
        for(int j=0;j<c->loop_continue_count[depth];++j)
            c->code[c->loop_continues[depth][j]].a=(int32_t)c->code_len;
        emit(c,MOP_LOAD_LOCAL,slot,0,0);
        {int one=add_const(c,mval_i64(1));emit(c,MOP_PUSH_CONST,one,0,0);}
        emit(c,MOP_ADD,0,0,0);emit(c,MOP_STORE_LOCAL,slot,0,0);
        emit(c,MOP_JUMP,loop,0,0);
        c->code[jf].a=(int32_t)c->code_len;
        for(int j=0;j<c->loop_break_count[depth];++j)
            c->code[c->loop_breaks[depth][j]].a=(int32_t)c->code_len;
        c->loop_depth--;
        return 1;
    }
    if (starts(text,"for ") && text[strlen(text)-1]==':')
        return compile_for_statement(c, position, end, indent, text);
    if (is_word_cmd(text,"break")) {
        int depth=c->loop_depth-1;
        int jump;
        if(depth<0){set_error(c,"break outside loop");return 0;}
        if(c->try_body_depth>c->loop_try_depth[depth]){
            set_error(c,"break inside try is not supported by the native runtime yet");return 0;
        }
        jump=emit(c,MOP_JUMP,0,0,0);
        if(c->loop_break_count[depth]<64)c->loop_breaks[depth][c->loop_break_count[depth]++]=jump;
        (*position)++;return 1;
    }
    if (is_word_cmd(text,"continue")) {
        int depth=c->loop_depth-1;
        int jump;
        if(depth<0){set_error(c,"continue outside loop");return 0;}
        if(c->try_body_depth>c->loop_try_depth[depth]){
            set_error(c,"continue inside try is not supported by the native runtime yet");return 0;
        }
        jump=emit(c,MOP_JUMP,0,0,0);
        if(c->loop_continue_count[depth]<64)c->loop_continues[depth][c->loop_continue_count[depth]++]=jump;
        (*position)++;return 1;
    }
    if (starts(text,"wait ")) {
        char *expr=(char*)trim(text+5);
        char *endp=NULL;
        double seconds=strtod(expr,&endp);
        if(endp&&*trim(endp)=='\0'){
            int ci=add_const(c,mval_i64((int64_t)(seconds*1000.0)));
            if(ci<0||emit(c,MOP_PUSH_CONST,ci,0,0)<0)return 0;
        } else {
            if(!compile_expr(c,expr))return 0;
        }
        emit(c,MOP_SYSCALL,18,1,0);
        (*position)++;return 1;
    }
    if (is_word_cmd(text,"return")) {
        const char *expr=trim(text+6);
        if(*expr){
            if(!typecheck_return(c,expr))return 0;
            if(!compile_expr(c,expr))return 0;
        } else {int ci=add_const(c,mval_none());emit(c,MOP_PUSH_CONST,ci,0,0);}
        emit(c,MOP_RETURN,0,0,0);(*position)++;return 1;
    }
    if (starts(text,"print(") && text[strlen(text)-1]==')') {
        if(!compile_expr(c,text))return 0;
        (*position)++;return 1;
    }
    int decl_is_const = 0;
    int decl_is_var = 0;
    if(starts(text,"let ")){text=(char*)trim(text+4);decl_is_var=1;}
    else if(starts(text,"var ")){text=(char*)trim(text+4);decl_is_var=1;}
    else if(starts(text,"keep ")){text=(char*)trim(text+5);decl_is_var=1;}
    else if(starts(text,"local ")){text=(char*)trim(text+6);decl_is_var=1;}
    else if(starts(text,"const ")){text=(char*)trim(text+6);decl_is_const=1;decl_is_var=1;}
    assign=find_assignment(text);
    if(assign>=0){
        char name[128];const char *expr;
        char desugared[512];
        char op_str[4] = {0, 0, 0, 0};
        size_t n=(size_t)assign;
        while(n&&isspace((unsigned char)text[n-1]))n--;
        if(n>=2 && ((text[n-2]=='<'&&text[n-1]=='<')||(text[n-2]=='>'&&text[n-1]=='>'))){
            op_str[0]=text[n-2]; op_str[1]=text[n-1]; n-=2;
            while(n&&isspace((unsigned char)text[n-1]))n--;
        } else if(n && (text[n-1]=='+' || text[n-1]=='-' || text[n-1]=='*' || text[n-1]=='/' ||
                        text[n-1]=='%' || text[n-1]=='&' || text[n-1]=='|' || text[n-1]=='^')) {
            op_str[0]=text[n-1]; n--;
            while(n&&isspace((unsigned char)text[n-1]))n--;
        }
        if(n==0||n>=sizeof(name)){set_error(c,"invalid assignment target");return 0;}
        snprintf(name,sizeof(name),"%.*s",(int)n,text);
        if(!op_str[0]){
            int parallel=0;
            if(!try_compile_parallel_assign(c,name,trim(text+assign+1),&parallel))return 0;
            if(parallel){(*position)++;return 1;}
        }
        {
            int indexed=0;
            if(!try_compile_indexed_assign(c,name,op_str,trim(text+assign+1),&indexed))return 0;
            if(indexed){(*position)++;return 1;}
        }
        {
            int field_done=0;
            if(!try_compile_field_assign(c,name,op_str,trim(text+assign+1),&field_done))return 0;
            if(field_done){(*position)++;return 1;}
        }
        int hint_sid=-1;
        char hint_type[32], checked_type[32];
        if(!strip_var_type_hint(c,name,&hint_sid,hint_type))return 0;
        {
            int existing = scope_find(c->scope, name, strlen(name));
            if (c->scope == &c->globals && find_top_const(c, name, strlen(name), NULL, NULL) >= 0 && !decl_is_const) {
                set_error(c,"cannot reassign const variable");return 0;
            }
            if (existing >= 0 && c->scope->is_const[existing] && !decl_is_const) {
                set_error(c,"cannot reassign const variable");return 0;
            }
            if (existing >= 0 && c->scope->is_const[existing] && decl_is_const) {
                set_error(c,"const variable is already defined");return 0;
            }
            if (decl_is_const && existing >= 0) {
                set_error(c,"cannot redeclare existing variable as const");return 0;
            }
            if (!decl_is_var && existing < 0 && c->scope != &c->globals) {
                int gslot = scope_find(&c->globals, name, strlen(name));
                if (gslot >= 0) {
                    if (c->globals.is_const[gslot] || find_top_const(c, name, strlen(name), NULL, NULL) >= 0) {
                        set_error(c,"cannot reassign const variable");return 0;
                    }
                    expr = trim(text + assign + 1);
                    if (op_str[0]) {
                        snprintf(desugared, sizeof(desugared), "%s %s (%s)", name, op_str, expr);
                        expr = desugared;
                    }
                    if (!compile_expr(c, expr)) return 0;
                    c->uses_globals = 1;
                    if (emit(c, MOP_STORE_GLOBAL, gslot, 0, 0) < 0) return 0;
                    (*position)++;
                    return 1;
                }
            }
        }
        expr=trim(text+assign+1);
        if(op_str[0]){
            snprintf(desugared,sizeof(desugared),"%s %s (%s)",name,op_str,expr);
            expr=desugared;
        }
        if(!typecheck_assign(c, hint_type, expr, checked_type)) return 0;
        (void)decl_is_var;
        {
            int fast_assign = emit_fast_i64_add_assignment(c, name, expr);
            if (fast_assign < 0) return 0;
            if (fast_assign) {
                int slot = scope_find(c->scope, name, strlen(name));
                if (slot >= 0) c->scope->is_i64[slot] = 1;
            } else {
                int slot;
                if(!compile_expr(c,expr))return 0;
                slot=scope_slot(c->scope,name,strlen(name),1);
                if(slot<0||emit(c,MOP_STORE_LOCAL,slot,0,0)<0)return 0;
                c->scope->is_i64[slot] = (unsigned char)expr_is_i64_literal(expr);
                if (decl_is_const) c->scope->is_const[slot] = 1;
                if (checked_type[0]) snprintf(c->scope->var_type[slot], 32, "%s", checked_type);
                c->scope->i64_list_len[slot] = expr_i64_list_literal_len(expr);
                int esid = hint_sid >= 0 ? hint_sid : infer_expr_struct_id(c, expr);
                if (esid >= 0) c->scope->struct_id[slot] = (int16_t)esid;
            }
        }
        (*position)++;return 1;
    }
    {
        int mut_handled = 0;
        if (!try_compile_mutating_method_stmt(c, text, &mut_handled)) return 0;
        if (mut_handled) { (*position)++; return 1; }
    }
    if(!compile_expr(c,text))return 0;
    emit(c,MOP_POP,0,0,0);(*position)++;return 1;
}

static int compile_block(Compiler *c, int *position, int end, int indent) {
    while(*position<end){
        SourceLine *line=&c->lines[*position];
        char *text=(char*)trim(line->text);
        strip_inline_comment(text);
        text=(char*)trim(text);
        if(!*text||starts(text,"//")||*text=='#'){(*position)++;continue;}
        if(line->indent<indent)return 1;
        if(line->indent>indent){set_error(c,"unexpected indentation");return 0;}
        if(!compile_statement(c,position,end,indent))return 0;
    }
    return 1;
}

static int split_lines(Compiler *c, const char *source) {
    const char *p = source, *start = source;
    int number = 1, depth = 0;
    char quote = 0;
    while (1) {
        if (!quote && (*p == '\'' || *p == '"')) quote = *p;
        else if (quote && *p == quote && (p == source || *(p - 1) != '\\')) quote = 0;
        else if (!quote) {
            if (*p == '(' || *p == '[' || *p == '{') depth++;
            else if ((*p == ')' || *p == ']' || *p == '}') && depth > 0) depth--;
        }
        if ((*p == '\n' && depth == 0) || !*p) {
            size_t n = (size_t)(p - start);
            int indent = 0, in_c = 0;
            char q = 0, *line;
            if (n && start[n - 1] == '\r') n--;
            line = copy_text(start, n);
            if (!line) return 0;
            for (size_t k = 0; k < n; ++k) {
                if (!in_c && !q && (line[k] == '\'' || line[k] == '"')) q = line[k];
                else if (!q && in_c && (line[k] == '\n' || line[k] == '\r')) in_c = 0;
                else if (!in_c && q && line[k] == q && (k == 0 || line[k - 1] != '\\')) q = 0;
                else if (!q && line[k] == '#') in_c = 1;
                if (in_c || line[k] == '\n' || line[k] == '\r') line[k] = ' ';
            }
            while (line[indent] == ' ') indent++;
            if (line[indent] == '\t') {
                size_t off = (size_t)indent, tabs = 0, k, w = 0;
                int level = indent;
                char *fixed;
                while (line[off] == ' ' || line[off] == '\t') {
                    if (line[off] == '\t') { level += 4; tabs++; }
                    else level++;
                    off++;
                }
                fixed = (char *)malloc(n + 3u * tabs + 1u);
                if (!fixed) { free(line); return 0; }
                for (k = 0; k < off; ++k) {
                    if (line[k] == '\t') { memset(fixed + w, ' ', 4); w += 4; }
                    else fixed[w++] = ' ';
                }
                memcpy(fixed + w, line + off, n - off + 1u);
                w += n - off;
                free(line);
                line = fixed;
                n = w;
                indent = level;
            }
            if (!split_lines_add(c, line, indent, number)) return 0;
            for (const char *s = start; s < p; ++s) if (*s == '\n') number++;
            if (*p == '\n') number++;
            if (!*p) break;
            start = ++p;
            continue;
        }
        p++;
    }
    return 1;
}

static int line_module_is_builtin(const char *module) {
    return strcmp(module, "io") == 0 || strcmp(module, "sys") == 0 ||
           strcmp(module, "math") == 0 || strcmp(module, "time") == 0 ||
           strcmp(module, "gc") == 0 || strcmp(module, "thread") == 0 ||
           strcmp(module, "chan") == 0 || strcmp(module, "canvas") == 0 ||
           strcmp(module, "money") == 0 || strcmp(module, "server") == 0 ||
           strcmp(module, "ai") == 0 || strcmp(module, "std.ai") == 0 ||
           strcmp(module, "random") == 0 || strcmp(module, "std.random") == 0 ||
           strcmp(module, "string") == 0 || strcmp(module, "std.string") == 0 ||
           strcmp(module, "list") == 0 || strcmp(module, "std.list") == 0 ||
           strcmp(module, "map") == 0 || strcmp(module, "std.map") == 0 ||
           strcmp(module, "type") == 0 || strcmp(module, "std.type") == 0 ||
           strcmp(module, "json") == 0 || strcmp(module, "std.json") == 0 ||
           strcmp(module, "assert") == 0 || strcmp(module, "std.assert") == 0 ||
           strcmp(module, "event") == 0 || strcmp(module, "std.event") == 0 ||
           strcmp(module, "game") == 0 || strcmp(module, "std.game") == 0 ||
           strcmp(module, "data") == 0 || strcmp(module, "std.data") == 0;
}
