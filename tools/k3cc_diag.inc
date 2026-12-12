/* SPDX-License-Identifier: EUPL-1.2 */
/* Native diagnostics, independent of the host preprocessor's C type model. */
typedef struct { const char *name; bool all,extra,enabled; int error; } native_warning;
static native_warning g_warnings[]={
    {"unused-result",true,false,true,-1},
    {"unused-value",true,false,false,-1},
    {"format-security",false,false,false,-1},
    {"nonnull",true,false,false,-1},
    {"alloc-size",true,false,false,-1},
    {"format",true,false,false,-1},
    {"missing-field-initializers",false,true,false,-1},
    {"sign-compare",false,true,false,-1},
    {"type-limits",false,true,false,-1},
    {"shift-negative-value",false,true,false,-1},
    {"main",true,false,false,-1},
    {"pointer-sign",false,false,false,-1},
    {"override-init",false,false,false,-1},
    {"unused-variable",true,false,false,-1},
    {"unused-parameter",false,true,false,-1},
    {"return-type",true,false,false,-1},
    {"implicit-function-declaration",true,false,false,-1},
    {"strict-prototypes",true,false,false,-1},
    {"missing-prototypes",false,false,false,-1},
    {"missing-declarations",false,false,false,-1},
    {"implicit-int",false,false,false,-1},
    {"frame-larger-than",false,false,false,-1}
};
static bool g_warnings_error;
static int g_diagnostic_errors;
static uint64_t g_frame_warning=UINT64_MAX;
static bool warning_option(const char *option)
{
    if(strcmp(option,"-Werror")==0 || strcmp(option,"-Wno-error")==0) {
        g_warnings_error=strcmp(option,"-Werror")==0;return true;
    }
    if(strncmp(option,"-W",2)!=0) return false;
    const char *name=option+2;bool enable=true;int error=-1;
    if(strncmp(name,"no-error=",9)==0) { error=0;name+=9; }
    else if(strncmp(name,"error=",6)==0) { error=1;name+=6; }
    else if(strncmp(name,"no-",3)==0) { enable=false;name+=3; }
    bool group=strcmp(name,"all")==0 || strcmp(name,"extra")==0 || strcmp(name,"unused")==0;
    bool found=false;
    if(strncmp(name,"frame-larger-than=",18)==0) {
        char *end;errno=0;unsigned long long value=strtoull(name+18,&end,10);
        if(errno || end==name+18 || *end || name[18]=='-' || value>UINT64_C(7625597484986)) return false;
        g_frame_warning=value;name="frame-larger-than";
    }
    for(size_t i=0;i<sizeof(g_warnings)/sizeof(g_warnings[0]);i++) {
        native_warning *w=&g_warnings[i];
        bool match=group ? (strcmp(name,"all")==0 ? w->all : strcmp(name,"extra")==0 ? w->extra : strncmp(w->name,"unused-",7)==0) : strcmp(name,w->name)==0;
        if(!match) continue;
        found=true;
        if(error==0) w->error=0;
        else { w->enabled=enable; if(error==1) w->error=1; }
    }
    return found;
}
static void native_diagnostic(const char *name,int line,const char *detail)
{
    if(g_parsing_unsigned_runtime) return;
    for(size_t i=0;i<sizeof(g_warnings)/sizeof(g_warnings[0]);i++) {
        native_warning *w=&g_warnings[i];
        if(strcmp(name,w->name)!=0 || !w->enabled) continue;
        bool error=w->error<0 ? g_warnings_error : w->error!=0;
        fprintf(stderr,"k3cc:%d: %s: %s [-W%s%s]\n",line,error ? "error" : "warning",detail,error ? "error=" : "",name);
        if(error) g_diagnostic_errors++;
    }
}
