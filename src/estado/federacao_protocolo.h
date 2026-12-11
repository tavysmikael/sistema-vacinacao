/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * federacao_protocolo.h — FORMATO das mensagens Estado <-> Federação.
 *
 * PROVISÓRIO: quando o professor publicar o protocolo oficial, SÓ este
 * módulo (e o .c) precisa mudar. A lógica usa structs, não strings.
 *
 *   Estado -> Fed: OLA MG 13
 *   Fed -> Estado: OK
 *   Fed -> Estado: PENDENCIAS?
 *   Estado -> Fed: PENDENCIA <id> <uf_usuario> <usuario_id> <municipio_atend> <item> <qtd>
 *   Estado -> Fed: FIM <qtd>
 *   Fed -> Estado: ACK <id>
 *   Fed -> Estado: INFO <texto livre>
 *   Fed -> Estado: FECHAMENTO <periodo>
 *   Estado -> Fed: FECHADO <periodo> <qtd>
 */
#ifndef FEDERACAO_PROTOCOLO_H
#define FEDERACAO_PROTOCOLO_H

#include <stddef.h>

#include "armazenamento_estado.h"

typedef enum {
    FED_MSG_OK,
    FED_MSG_PEDIR_PENDENCIAS,
    FED_MSG_ACK,
    FED_MSG_INFO,
    FED_MSG_FECHAMENTO,
    FED_MSG_LOTE,
    FED_MSG_DESCONHECIDA
} FedTipoMsg;

typedef struct {
    FedTipoMsg tipo;
    long long id;          /* ACK */
    int periodo;           /* FECHAMENTO */
    int doses;
    int consultas;
    char texto[256];       /* INFO, ou a linha original se DESCONHECIDA */
} FedMensagem;

/* Escreve identificação do estado em buf limitado a tam; sem retorno. */
void fedp_montar_ola(char *buf, size_t tam);
/* Serializa pendência p em buf limitado a tam; sem retorno. */
void fedp_montar_pendencia(char *buf, size_t tam, const PendenciaReg *p);
/* Serializa final de lote com qtd em buf limitado a tam; sem retorno. */
void fedp_montar_fim(char *buf, size_t tam, int qtd);
/* Serializa fechamento periodo/qtd em buf limitado a tam; sem retorno. */
void fedp_montar_fechado(char *buf, size_t tam, int periodo, int qtd);

/* Interpreta linha, devolvendo estrutura com tipo e campos reconhecidos. */
FedMensagem fedp_interpretar(const char *linha);

#endif
