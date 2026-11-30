/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef RPC_LIBERAR_H
#define RPC_LIBERAR_H

#include "saude.h"

/* Libera campos XDR alocados em r sem liberar o resultado estático; sem retorno. */
void liberar_resp_usuario(resp_usuario *r);
/* Libera campos variáveis da busca r; sem retorno. */
void liberar_resp_busca(resp_busca *r);
/* Libera mensagem alocada na validação r; sem retorno. */
void liberar_resp_validacao(resp_validacao *r);
/* Libera vetor de ACKs da sincronização r; sem retorno. */
void liberar_resp_sync(resp_sync *r);

#endif
