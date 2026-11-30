/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef ESTADO_RPC_H
#define ESTADO_RPC_H

#include "saude.h"   /* gerado pelo rpcgen em build/ */

/* Despachante gerado por "rpcgen -m" (em saude_svc.c). */
void saude_prog_1(struct svc_req *rqstp, SVCXPRT *transp);

/* Cria o servidor RPC na porta fixa (sem rpcbind). 0 = ok. */
int estado_rpc_iniciar(int porta);

#endif
