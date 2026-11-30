/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef RPC_LIBERAR_H
#define RPC_LIBERAR_H

#include "saude.h"

void liberar_resp_usuario(resp_usuario *r);
void liberar_resp_busca(resp_busca *r);
void liberar_resp_validacao(resp_validacao *r);
void liberar_resp_sync(resp_sync *r);

#endif
