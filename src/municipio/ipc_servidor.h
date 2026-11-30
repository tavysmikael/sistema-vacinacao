/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * ipc_servidor.h — lado MUNICÍPIO do IPC por FIFO (named pipe).
 */
#ifndef IPC_SERVIDOR_H
#define IPC_SERVIDOR_H

#include "../common/ipc_msgs.h"

/* Cria DIR_FIFOS/<chave>.req e abre para leitura. Retorna o fd ou -1. */
int  ipc_criar(const char *chave_municipio);

/* Lê exatamente um PedidoIpc. 1 = ok, 0 = nada/incompleto. */
int  ipc_ler_pedido(int fd, PedidoIpc *p);

/* Escreve a resposta na FIFO particular do usuário. 0 = ok. */
int  ipc_responder(const PedidoIpc *p, const RespostaIpc *r);

/* Fecha FIFO, remove caminho e libera lock municipal; sem parâmetros/retorno. */
void ipc_remover(void);

#endif
