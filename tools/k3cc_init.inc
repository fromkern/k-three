/* SPDX-License-Identifier: EUPL-1.2 */
/* Typed object initialization. The cursor retains the whole subobject path so
 * .field[index] = value continues at the following subobject, including when
 * the source elides inner braces. All offsets are native logical word units. */
#define MAX_INIT_DEPTH 64
typedef struct { FILE *out; int local,tail_words; size_t start; bool static_storage,sparse; bool written[K3_MAX_WORDS]; } initializer_target;
/* Large designated tables consume the same bounded pool as dense data,
 * but only for explicitly initialized cells. Keep the order index sorted
 * without moving references or invalidating override diagnostics. */
static size_t initializer_slot(initializer_target *target,int offset)
{
    if(!target->sparse) return target->start+(size_t)offset;
    size_t lo=target->start,hi=g_init_pool_used;
    while(lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if(g_sparse_offset[g_sparse_order[mid]]<offset) lo=mid+1;
        else hi=mid;
    }
    if(lo<g_init_pool_used && g_sparse_offset[g_sparse_order[lo]]==offset)
        return g_sparse_order[lo];
    if(g_init_pool_used==K3_MAX_WORDS) type_error("too many explicit static initializer words");
    memmove(g_sparse_order+lo+1,g_sparse_order+lo,(g_init_pool_used-lo)*sizeof(*g_sparse_order));
    size_t slot=g_init_pool_used++;
    g_sparse_order[lo]=slot;
    g_sparse_offset[slot]=offset;
    return slot;
}
static void diagnose_initializer_write(initializer_target *target,int offset)
{
    if(target->sparse) offset=(int)initializer_slot(target,offset);
    if(target->written[offset]) native_diagnostic("override-init",cur_tok()->line,"explicit initializer replaces an earlier native cell value");
    target->written[offset]=true;
}
static bool aggregate_type(int type)
{
    return g_types[type].kind==TY_ARRAY || g_types[type].kind==TY_STRUCT;
}
static int initializer_children(int type)
{
    if(g_types[type].kind==TY_ARRAY) return g_types[type].count;
    if(g_types[type].kind==TY_STRUCT) {
        struct_def *record=&g_structs[g_types[type].base];
        /* A nested union occupies one initializer position. Only the
         * first alternative is supported, including .startup.single.
         * The next positional value must advance to the enclosing field. */
        if(record->is_union && record->field_count)
            return record->first_arm_fields ? record->first_arm_fields : 1;
        return record->field_count;
    }
    type_error("initializer designator requires an aggregate");return 0;
}
static int initializer_child(int type,int index,int *offset)
{
    if(index<0 || index>=initializer_children(type)) type_error("initializer designator outside object");
    if(g_types[type].kind==TY_ARRAY) {
        int child=g_types[type].base;
        *offset=index*type_words(child);return child;
    }
    struct_def *record=&g_structs[g_types[type].base];
    field_def *field=&record->fields[index];
    if(!field->initializer_span)
        type_error("unsupported union initializer alternative");
    *offset=field->offset;return field->type;
}
static int initializer_path_type(int root,const int *path,int depth,int *offset)
{
    int type=root;*offset=0;
    for(int i=0;i<depth;i++) {
        int part;type=initializer_child(type,path[i],&part);*offset+=part;
    }
    return type;
}
static void advance_initializer_path(int root,int *path,int *depth)
{
    while(*depth) {
        int unused,parent=initializer_path_type(root,path,*depth-1,&unused);
        int step=1;
        if(g_types[parent].kind==TY_STRUCT)
            step=g_structs[g_types[parent].base].fields[path[*depth-1]].initializer_span;
        path[*depth-1]+=step;
        if(path[*depth-1]<initializer_children(parent)) return;
        --*depth;
    }
}
static void store_initializer_constant(initializer_target *target,int offset,int64_t value)
{
    if(target->static_storage) {
        size_t slot=initializer_slot(target,offset);
        g_init_pool[slot]=value;g_init_references[slot][0]='\0';
    } else {
        emit_integer_load(target->out,0,value);
        emit_local_store(target->out,target->local,offset);
    }
}
/* Keep the original increasing store order, including for volatile cells.
 * The loop walks only the checked local slot, never an arbitrary pointer. */
static void clear_local_cells(FILE *out,int local,int offset,int words)
{
    const var_symbol *slot=&g_locals[local];
    if(offset<0 || words<0 || words>slot->size || offset>slot->size-words)
        type_error("clear outside local frame slot");
    if(!words) return;
    fprintf(out,"    ldi r0, #0\n");
    if(words<=2) {
        for(int i=0;i<words;i++) emit_local_store(out,local,offset+i);
        return;
    }
    int loop=++g_label_counter;
    emit_integer_load(out,1,offset-slot->index-slot->size);
    fprintf(out,"    add r1, r3, r1\n");
    emit_integer_load(out,2,words);
    fprintf(out,".L%d:\n    store r0, [r1]\n    addi r1, #1\n"
                "    addi r2, #-1\n    brnz r2, .L%d\n",loop,loop);
}
static void clear_initializer_object(initializer_target *target,int type,int offset)
{
    int words=type_words(type);
    if(target->sparse) {
        for(size_t i=target->start;i<g_init_pool_used;i++)
            if(g_sparse_offset[i]>=offset && g_sparse_offset[i]<offset+words) {
                g_init_pool[i]=0;
                g_init_references[i][0]='\0';
            }
        return;
    }
    if(!target->static_storage) clear_local_cells(target->out,target->local,offset,words);
    else for(int i=0;i<words;i++) store_initializer_constant(target,offset+i,0);
}
static bool character_array(int type)
{
    if(g_types[type].kind!=TY_ARRAY || cur_tok()->type!=TOK_STR) return false;
    int base=g_types[type].base;
    if(g_string_wide[(int)cur_tok()->val]) return unqualified_type(base)==1;
    enum type_kind element=g_types[base].kind;
    return element==TY_CHAR || element==TY_UCHAR;
}
static void parse_string_initializer(initializer_target *target,int type,int offset)
{
    reset_expression_arena();
    int node=parse_postfix_node(-1);
    if(g_nodes[node].kind!=EX_STRING) type_error("character array requires a string literal");
    int string=(int)g_nodes[node].value,length=g_string_lengths[string],count=g_types[type].count;
    if(length>count) type_error("string initializer exceeds character array");
    clear_initializer_object(target,type,offset);
    for(int i=0;i<length;i++)
        store_initializer_constant(target,offset+i,convert_constant(g_string_values[string][i],g_types[type].base));
}
/* The record source can itself be an effectful compound literal. Evaluate
 * it even for an empty UP lock, then copy only its actual native cells. */
static void initialize_local_record(initializer_target *target,int type,int offset,int node)
{
    record_source(target->out,type,node);
    if(!type_words(type)) return;
    fprintf(target->out,"    push r1\n");
    gen_local_addr(target->out,target->local);
    if(offset) {
        fprintf(target->out,"    li r0, #%d\n",offset);
        gen_index_addr(target->out);
    }
    fprintf(target->out,"    mov r2, r1\n    pop r1\n");
    emit_record_copy(target->out,type);
}
/* A file-scope record literal used by value initializes the destination
 * directly. Look ahead before parsing a type so ordinary scalar casts can
 * still initialize the first field through brace elision. */
static size_t static_record_prefix(int type)
{
    if(g_types[type].kind!=TY_STRUCT || cur_tok()->type!=TOK_LPAREN) return 0;
    size_t start=g_token_pos+1;
    while(start<g_token_count && g_tokens[start].type==TOK_LPAREN) start++;
    int depth=1;
    for(size_t i=start;i+1<g_token_count;i++) {
        if(g_tokens[i].type==TOK_LPAREN) depth++;
        if(g_tokens[i].type!=TOK_RPAREN || --depth) continue;
        return g_tokens[i+1].type==TOK_LBRACE ? start-g_token_pos : 0;
    }
    return 0;
}
static void parse_object_initializer(initializer_target *target,int type,int offset,int nesting)
{
    if(g_types[type].kind==TY_STRUCT &&
       g_structs[g_types[type].base].is_union)
        type_error("union aggregate initialization is not implemented");
    if(nesting>=MAX_INIT_DEPTH) type_error("object initializer is too deeply nested");
    if(!aggregate_type(type)) {
        if(match_tok(TOK_LBRACE)) {
            if(cur_tok()->type==TOK_RBRACE) store_initializer_constant(target,offset,0);
            else { parse_object_initializer(target,type,offset,nesting+1);(void)match_tok(TOK_COMMA); }
            expect_tok(TOK_RBRACE,"'}' after scalar initializer");return;
        }
        diagnose_initializer_write(target,offset);
        if(target->static_storage) {
            size_t slot=initializer_slot(target,offset);
            g_init_pool[slot]=0;g_init_references[slot][0]='\0';
            if(type_is_pointer(type)) parse_pointer_initializer(type,&g_init_pool[slot],g_init_references[slot]);
            else g_init_pool[slot]=convert_constant(parse_const_int("static initializer element"),type);
        } else {
            parse_initializer_value(target->out,type);emit_local_store(target->out,target->local,offset);
        }
        return;
    }
    if(character_array(type) && cur_tok()->type==TOK_STR) {
        parse_string_initializer(target,type,offset);return;
    }
    if(g_types[type].kind==TY_STRUCT && !nesting && !target->static_storage &&
       cur_tok()->type!=TOK_LBRACE) {
        reset_expression_arena();
        int node=parse_assignment_node();
        initialize_local_record(target,type,offset,node);
        return;
    }
    /* Count grouping parentheses separately from the cast. A macro such
     * as ((cap_t){{lo, hi}}) still has static storage and relocations. */
    size_t prefix=target->static_storage ? static_record_prefix(type) : 0;
    if(prefix) {
        for(size_t i=0;i<prefix;i++) advance_tok();
        token *name=NULL;
        int literal=parse_declarator_head(parse_type_specifier(),&name,true);
        if(name || unqualified_type(literal)!=unqualified_type(type))
            type_error("incompatible static record literal");
        expect_tok(TOK_RPAREN,"')' after static record type");
    }
    expect_tok(TOK_LBRACE,"brace-enclosed aggregate initializer");
    clear_initializer_object(target,type,offset);
    if(character_array(type) && cur_tok()->type==TOK_STR) {
        parse_string_initializer(target,type,offset);(void)match_tok(TOK_COMMA);
        expect_tok(TOK_RBRACE,"'}' after character array initializer");return;
    }
    bool had_elements=cur_tok()->type!=TOK_RBRACE,used_designator=false;
    bool zero_initializer=cur_tok()->type==TOK_NUM && cur_tok()->val==0 && g_tokens[g_token_pos+1].type==TOK_RBRACE;
    int path[MAX_INIT_DEPTH]={0},depth=1;
    while(cur_tok()->type!=TOK_RBRACE) {
        int range_end=-1;
        bool designated=cur_tok()->type==TOK_DOT || cur_tok()->type==TOK_LBRACKET;
        if(designated) {
            used_designator=true;depth=0;int current=type;
            do {
                if(depth==MAX_INIT_DEPTH) type_error("initializer designator is too deeply nested");
                int index;
                if(match_tok(TOK_DOT)) {
                    if(g_types[current].kind!=TY_STRUCT) type_error("field designator requires a struct");
                    token *name=cur_tok();expect_tok(TOK_IDENT,"initializer field name");
                    index=find_field(g_types[current].base,name->text);
                    if(index<0) type_error("unknown initializer field");
                } else {
                    expect_tok(TOK_LBRACKET,"'[' in array designator");
                    if(g_types[current].kind!=TY_ARRAY) type_error("index designator requires an array");
                    int index_type;int64_t number=parse_integer_constant_expression("array designator",&index_type);
                    if(number<0 || number>=g_types[current].count) type_error("array designator outside object");
                    if(match_tok(TOK_ELLIPSIS)) {
                        if(!target->static_storage || depth || target->sparse)
                            type_error("range requires a dense static array initializer");
                        int64_t end=parse_integer_constant_expression("array range end",&index_type);
                        if(end<number || end>=g_types[current].count)
                            type_error("invalid array initializer range");
                        range_end=(int)end;
                    }
                    index=(int)number;expect_tok(TOK_RBRACKET,"']' after array designator");
                }
                path[depth++]=index;int unused;current=initializer_child(current,index,&unused);
            } while(cur_tok()->type==TOK_DOT || cur_tok()->type==TOK_LBRACKET);
            expect_tok(TOK_ASSIGN,"'=' after initializer designator");
        }
        if(!depth) type_error("too many aggregate initializers");
        int part,child=initializer_path_type(type,path,depth,&part);
        /* GNU static flexible-array initialization extends only this
         * definition. Keep the shared record type and sizeof unchanged. */
        if(g_types[child].kind==TY_ARRAY && !g_types[child].count) {
            if(!target->static_storage || nesting || depth!=1 ||
               g_types[type].kind!=TY_STRUCT || part!=type_words(type) ||
               path[0]+1!=initializer_children(type) || target->tail_words)
                type_error("flexible initializer requires a final top-level static member");
            child=complete_static_array(child,g_token_pos);
            int extra=type_words(child);
            if((size_t)extra>K3_MAX_WORDS-g_init_pool_used)
                type_error("flexible initializer exceeds static storage");
            target->tail_words=extra;
            g_init_pool_used+=(size_t)extra;
        }
        /* Brace elision descends through array/record children until
         * the initializer matches. A record expression consumes the whole
         * matching child, not the first scalar field of that child. */
        int expr=-1;
        while(aggregate_type(child) && cur_tok()->type!=TOK_LBRACE &&
              (expr>=0 || !(character_array(child) && cur_tok()->type==TOK_STR))) {
            if(target->static_storage && static_record_prefix(child)) break;
            if(!target->static_storage && g_types[child].kind==TY_STRUCT) {
                if(expr<0) { reset_expression_arena();expr=parse_assignment_node(); }
                if(unqualified_type(child)==unqualified_type(g_nodes[expr].type)) break;
            }
            if(depth==MAX_INIT_DEPTH) type_error("initializer path is too deeply nested");
            path[depth++]=0;child=initializer_path_type(type,path,depth,&part);
        }
        if(expr<0) parse_object_initializer(target,child,offset+part,nesting+1);
        else if(g_types[child].kind==TY_STRUCT) {
            for(int i=0;i<type_words(child);i++) diagnose_initializer_write(target,offset+part+i);
            initialize_local_record(target,child,offset+part,expr);
        } else {
            if(!type_assignable(child,value_type(expr))) type_error("incompatible initializer");
            diagnose_initializer_write(target,offset+part);
            emit_value(target->out,expr);emit_conversion(target->out,child);
            emit_local_store(target->out,target->local,offset+part);
        }
        if(range_end>=0) {
            /* Replicate the completed element including relocations, not
             * the source expression. Reject ambiguous brace elision. */
            if(depth!=1) type_error("range must initialize complete array elements");
            int width=type_words(child);
            for(int i=path[0]+1;i<=range_end;i++) {
                for(int j=0;j<width;j++) {
                    int from=offset+part+j,to=offset+i*width+j;
                    diagnose_initializer_write(target,to);
                    size_t a=initializer_slot(target,from),b=initializer_slot(target,to);
                    g_init_pool[b]=g_init_pool[a];
                    memcpy(g_init_references[b],g_init_references[a],sizeof(g_init_references[b]));
                }
            }
            path[0]=range_end;
        }
        advance_initializer_path(type,path,&depth);
        if(!match_tok(TOK_COMMA)) break;
    }
    expect_tok(TOK_RBRACE,"'}' after aggregate initializer");
    for(size_t i=1;i<prefix;i++) expect_tok(TOK_RPAREN,"')' after static record literal");
    if(g_types[type].kind==TY_STRUCT && had_elements && !used_designator && !zero_initializer && depth>0) {
        int next=path[0]+(depth>1 ? 1 : 0);
        if(next<initializer_children(type)) native_diagnostic("missing-field-initializers",cur_tok()->line,"trailing native struct fields are implicitly zero-initialized");
    }
}
#undef MAX_INIT_DEPTH
