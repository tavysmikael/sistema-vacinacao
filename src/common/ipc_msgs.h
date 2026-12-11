/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * ipc_msgs.h — mensagens trocadas pela FIFO entre USUÁRIO e MUNICÍPIO.
 *
 * Tamanho fixo e menor que PIPE_BUF (512 bytes no macOS, 4096 no Linux):
 * o POSIX garante que write() desse tamanho numa FIFO é ATÔMICO, então
 * pedidos de dois usuários ao mesmo tempo nunca se misturam.
 *
 * Caminhos:
 *   DIR_FIFOS/<municipio>.req      pedidos (criada pelo município)
 *   DIR_FIFOS/resp_<pid>.fifo      respostas (criada por cada usuário)
 */
#ifndef IPC_MSGS_H
#define IPC_MSGS_H

#include <limits.h>
#include <stdint.h>

#define IPC_MAX_CAMINHO 96
#define IPC_MAX_CHAVE   24
#define IPC_MAX_NOME    48
#define IPC_MAX_TEXTO   320

typedef enum {
    OP_ATENDER = 1,              /* pedir vacina/consulta no município */
    OP_ATENDER_AUTORIZACAO = 2,  /* chegar com chave de encaminhamento */
    OP_MEUS_DADOS = 3,           /* consultar cadastro */
    OP_CADASTRAR = 4,            /* pedir cadastro (Estado gera o ID) */
    OP_ESTOQUE = 5,              /* ver estoque do município */
    OP_EMERGENCIA = 6            /* registra atendimento e dívida se saldo insuficiente */
} OperacaoIpc;

typedef enum {
    IPC_OK = 0,
    IPC_ENCAMINHADO = 1,         /* sem estoque local: veja destino em texto */
    IPC_ERRO = 2
} StatusIpc;

typedef struct {
    int32_t  operacao;
    int32_t  item;
    uint64_t usuario_id;
    uint32_t cpf_base;
    char     chave[IPC_MAX_CHAVE];
    char     nome[IPC_MAX_NOME];
    char     fifo_resposta[IPC_MAX_CAMINHO];
} PedidoIpc;

typedef struct {
    int32_t  status;
    int32_t  destino;            /* município de destino (encaminhamento) */
    uint64_t usuario_id;         /* útil no cadastro */
    char     chave[IPC_MAX_CHAVE];
    char     texto[IPC_MAX_TEXTO];  /* mensagem pronta para mostrar */
} RespostaIpc;

/* PIPE_BUF mínimo do POSIX é 512. */
_Static_assert(sizeof(PedidoIpc) <= 512, "PedidoIpc precisa caber em PIPE_BUF");
_Static_assert(sizeof(RespostaIpc) <= 512, "RespostaIpc precisa caber em PIPE_BUF");

#endif
