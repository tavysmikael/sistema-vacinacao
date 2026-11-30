/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "federacao_protocolo.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/municipios.h"
#include "../common/servicos.h"

void fedp_montar_ola(char *buf, size_t tam)
{
    snprintf(buf, tam, "OLA %s %d", UF_SIGLA_LOCAL, UF_MG);
}

void fedp_montar_pendencia(char *buf, size_t tam, const PendenciaReg *p)
{
    snprintf(buf, tam, "PENDENCIA %lld %s %" PRIu64 " %s %s %d",
             p->id, uf_sigla((unsigned)p->uf_usuario), p->usuario_id,
             municipio_chave(p->mun_atendimento), item_codigo(p->item), p->qtd);
}

void fedp_montar_fim(char *buf, size_t tam, int qtd)                 { snprintf(buf, tam, "FIM %d", qtd); }
void fedp_montar_fechado(char *buf, size_t tam, int periodo, int qtd) { snprintf(buf, tam, "FECHADO %d %d", periodo, qtd); }

FedMensagem fedp_interpretar(const char *linha)
{
    FedMensagem m;
    memset(&m, 0, sizeof m);
    m.tipo = FED_MSG_DESCONHECIDA;
    snprintf(m.texto, sizeof m.texto, "%s", linha);

    if (strcmp(linha, "OK") == 0 || strncmp(linha, "OK ", 3) == 0) m.tipo = FED_MSG_OK;
    else if (sscanf(linha,"LOTE %d %d",&m.periodo,&m.doses)==2) m.tipo=FED_MSG_LOTE;
    else if (strcmp(linha, "PENDENCIAS?") == 0)                     m.tipo = FED_MSG_PEDIR_PENDENCIAS;
    else if (sscanf(linha, "ACK %lld", &m.id) == 1)                 m.tipo = FED_MSG_ACK;
    else if (sscanf(linha, "FECHAMENTO %d", &m.periodo) == 1)       m.tipo = FED_MSG_FECHAMENTO;
    else if (strncmp(linha, "INFO ", 5) == 0) {
        m.tipo = FED_MSG_INFO;
        snprintf(m.texto, sizeof m.texto, "%s", linha + 5);
    }
    return m;
}
