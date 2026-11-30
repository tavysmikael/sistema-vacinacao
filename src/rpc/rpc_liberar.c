/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * rpc_liberar.c — libera a memória que o XDR alocou ao decodificar respostas.
 *
 * Fica separado porque a API antiga do ONC RPC exige converter cada função
 * xdr_* para o tipo genérico xdrproc_t (o compilador moderno reclama desses casts).
 * Compilado com as mesmas flags do código gerado pelo rpcgen.
 */
#include "rpc_liberar.h"
#include <string.h>

/* XDR_FREE só percorre os campos para liberar alocações; não usa transporte.
 * Chamadas tipadas evitam casts incompatíveis entre APIs RPC de Linux e macOS. */
#define LIBERAR(tipo,funcao) \
    void liberar_##tipo(tipo *r) { XDR x;memset(&x,0,sizeof x);x.x_op=XDR_FREE;(void)funcao(&x,r); }
LIBERAR(resp_usuario,xdr_resp_usuario)
LIBERAR(resp_busca,xdr_resp_busca)
LIBERAR(resp_validacao,xdr_resp_validacao)
LIBERAR(resp_sync,xdr_resp_sync)
