/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "token.h"
#include "id64.h"
#include "servicos.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
int token_formatar(const Token *t,char *linha,size_t tam)
{
    int n=snprintf(linha,tam,"TOKEN 1 %lld %" PRIu64 " %d %d %d |municipio_origem=%u;municipio_atendimento=%d;periodo=%d;uid=%s",
        t->id,t->usuario,t->item,t->qtd,t->uf_atendimento,id_mun(t->usuario),t->municipio_atendimento,t->periodo,t->uid);
    return n<0 || (size_t)n>=tam?-1:0;
}
int token_ler(const char *linha,Token *t)
{
    memset(t,0,sizeof *t);t->municipio_atendimento=-1;
    if(strlen(linha)>511 || strncmp(linha,"TOKEN ",6)) return -1;
    const char *p=linha+6;unsigned long long v[6];
    for(int i=0;i<6;i++) {
        if(*p<'0'||*p>'9') return -1;
        char *fim;errno=0;v[i]=strtoull(p,&fim,10);if(errno) return -1;
        p=fim;if(i<5) { if(*p!=' ') return -1;p++; }
    }
    if(v[0]!=1 || v[1]>LLONG_MAX || v[3]>INT_MAX || v[4]>INT_MAX || v[5]>INT_MAX) return -1;
    t->id=(long long)v[1];t->usuario=(uint64_t)v[2];t->item=(int)v[3];t->qtd=(int)v[4];t->uf_atendimento=(int)v[5];
    if(t->id<=0 || !item_valido(t->item) || t->qtd!=1 || t->uf_atendimento<1 || t->uf_atendimento>NUM_UFS ||
        !id_estado(t->usuario) || id_estado(t->usuario)>NUM_UFS || !id_mun(t->usuario) || !id_pessoa(t->usuario)) return -1;
    if(!*p) return 0;
    if(strncmp(p," |",2)) return -1;
    char extensoes[512];snprintf(extensoes,sizeof extensoes,"%s",p+2);
    char *salvo=NULL;
    for(char *e=strtok_r(extensoes,";",&salvo);e;e=strtok_r(NULL,";",&salvo)) {
        char *igual=strchr(e,'=');if(!igual || igual==e || !igual[1]) return -1;
        *igual++='\0';
        if(!strcmp(e,"uid")) {
            if(strlen(igual)!=32 || strspn(igual,"0123456789abcdef")!=32 || *t->uid) return -1;
            snprintf(t->uid,sizeof t->uid,"%s",igual);
        } else if(!strcmp(e,"municipio_origem") || !strcmp(e,"municipio_atendimento") || !strcmp(e,"periodo")) {
            char *fim;errno=0;long v=strtol(igual,&fim,10);if(errno || *fim || v<0 || v>2147483647) return -1;
            if(!strcmp(e,"municipio_origem") && (unsigned)v!=id_mun(t->usuario)) return -1;
            if(!strcmp(e,"municipio_atendimento")) t->municipio_atendimento=(int)v;
            if(!strcmp(e,"periodo")) t->periodo=(int)v;
        }
    }
    return 0;
}
