/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * atendimento.h — regras do MUNICÍPIO: atender local, encaminhar, offline.
 * Recebe um PedidoIpc (vindo da FIFO ou do menu) e preenche a RespostaIpc.
 */
#ifndef ATENDIMENTO_H
#define ATENDIMENTO_H

#include "../common/ipc_msgs.h"

/* Seleciona o município deste processo; sem valor de retorno. */
void atendimento_iniciar(int municipio);
/* Executa pedido p, preenchendo resposta r; efeitos persistidos antes do sucesso. */
void atendimento_processar(const PedidoIpc *p, RespostaIpc *r);

/* Força a pergunta "quem tem este serviço mais perto?" ao Estado (menu 4). */
void atendimento_solicitar_outro(uint64_t usuario_id, int item, RespostaIpc *r);

#endif
