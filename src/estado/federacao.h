/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * federacao.h — o que o Estado faz com a Federação (via socket TCP).
 * Junta transporte (tcp_linhas) + formato (federacao_protocolo) + lógica do Estado.
 */
#ifndef FEDERACAO_H
#define FEDERACAO_H

void fed_configurar(const char *host, int porta);
/* Informa o período vigente ao simulador após renovação/reconexão; sem retorno. */
void fed_informar_periodo(void);
int  fed_conectar(void);            /* 0 = conectado */
void fed_desconectar(void);
int  fed_conectada(void);
int  fed_fd(void);                  /* para o select(); -1 se desconectado */
void fed_tratar_entrada(void);      /* chamar quando fed_fd() tiver dados */
int  fed_enviar_pendencias(void);   /* envia interestaduais ABERTAS; retorna quantas */
const char *fed_descricao(void);    /* "127.0.0.1:9000" */

#endif
