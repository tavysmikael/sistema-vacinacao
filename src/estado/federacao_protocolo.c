/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "federacao_protocolo.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/municipios.h"
#include "../common/servicos.h"
#include "../common/token.h"

void fedp_montar_ola(char *buf, size_t tam)
{
    snprintf(buf, tam, "OLA %s %d %d", UF_SIGLA_LOCAL, UF_MG,arm_meta_ler_int("periodo",1));
}

void fedp_montar_pendencia(char *buf, size_t tam, const PendenciaReg *p)
{
    Token t;memset(&t,0,sizeof t);t.id=p->id;t.usuario=p->usuario_id;t.item=p->item;t.qtd=p->qtd;
    t.uf_atendimento=UF_MG;t.municipio_atendimento=p->mun_atendimento;t.periodo=p->periodo;
    snprintf(t.uid,sizeof t.uid,"%s",p->token);
    if(token_formatar(&t,buf,tam)) snprintf(buf,tam,"ERRO TOKEN_GRANDE");
}

void fedp_montar_fim(char *buf, size_t tam, int qtd)                 { snprintf(buf, tam, "FIM %d", qtd); }
void fedp_montar_fechado(char *buf, size_t tam, int periodo, int qtd) { snprintf(buf, tam, "FECHADO %d %d", periodo, qtd); }

static int campos(const char *linha,const char *prefixo,long long *v,int n)
{
    size_t tam=strlen(prefixo);if(strncmp(linha,prefixo,tam)) return 0;
    const char *p=linha+tam;
    for(int i=0;i<n;i++) {
        if(*p<'0'||*p>'9') return 0;
        char *fim;errno=0;v[i]=strtoll(p,&fim,10);if(errno || v[i]<1) return 0;
        p=fim;if(i<n-1) { if(*p!=' ') return 0;p++; }
    }
    return *p=='\0';
}
FedMensagem fedp_interpretar(const char *linha)
{
    FedMensagem m;
    memset(&m, 0, sizeof m);
    m.tipo = FED_MSG_DESCONHECIDA;
    snprintf(m.texto, sizeof m.texto, "%s", linha);
    long long v[3];

    if (strcmp(linha, "OK") == 0 || strncmp(linha, "OK ", 3) == 0) m.tipo = FED_MSG_OK;
    else if (campos(linha,"LOTE ",v,3) && v[0]<=INT_MAX && v[1]<=INT_MAX && v[2]<=INT_MAX) {
        m.tipo=FED_MSG_LOTE;m.periodo=(int)v[0];m.doses=(int)v[1];m.consultas=(int)v[2];
    }
    else if (strcmp(linha, "PENDENCIAS?") == 0)                     m.tipo = FED_MSG_PEDIR_PENDENCIAS;
    else if (campos(linha,"ACK ",v,1)) { m.id=v[0];m.tipo=FED_MSG_ACK; }
    else if (campos(linha,"FECHAMENTO ",v,1) && v[0]<=INT_MAX) { m.periodo=(int)v[0];m.tipo=FED_MSG_FECHAMENTO; }
    else if (strncmp(linha, "INFO ", 5) == 0) {
        m.tipo = FED_MSG_INFO;
        snprintf(m.texto, sizeof m.texto, "%s", linha + 5);
    }
    return m;
}
