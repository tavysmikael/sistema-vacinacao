/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * tcp_linhas.h — transporte TCP que troca TEXTO, uma mensagem por linha.
 *
 * Não sabe o que as mensagens significam (isso é do protocolo).
 * Usado pelo Estado (cliente) e pelo federacao_mock (servidor).
 */
#ifndef TCP_LINHAS_H
#define TCP_LINHAS_H

#include <stddef.h>

#define TCP_MAX_BUFFER 4096

typedef struct {
    int fd;                      /* -1 = desconectado */
    char buf[TCP_MAX_BUFFER];    /* bytes recebidos que ainda não formaram linha */
    size_t len;
} ConexaoTcp;

/* Inicializa c assumindo fd e buffer vazio; sem retorno. */
void tcp_iniciar(ConexaoTcp *c, int fd);

/* Conecta em host:porta com limite de tempo. Retorna fd ou -1. */
int tcp_conectar(const char *host, int porta, int timeout_seg);

/* Abre socket de escuta (servidor). Retorna fd ou -1. */
int tcp_escutar(int porta);

/* Envia a linha + '\n'. 0 = ok, -1 = erro (conexão caiu). */
int tcp_enviar_linha(ConexaoTcp *c, const char *linha);

/* Lê o que chegou. >0 = bytes lidos, 0 = outro lado fechou, -1 = erro. */
int tcp_receber(ConexaoTcp *c);

/* Tira a próxima linha completa do buffer (sem '\n'). 1 = havia linha, 0 = não. */
int tcp_proxima_linha(ConexaoTcp *c, char *linha, size_t tam);

/* Fecha fd de c e esvazia buffer; pode ser repetido, sem retorno. */
void tcp_fechar(ConexaoTcp *c);

#endif
