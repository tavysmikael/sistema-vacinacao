/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * estado_logica.h — regras de negócio do ESTADO.
 *
 * Não sabe nada de RPC nem de socket: recebe e devolve tipos simples.
 * estado_rpc.c (rede) e federacao.c (socket) chamam estas funções.
 */
#ifndef ESTADO_LOGICA_H
#define ESTADO_LOGICA_H

#include <stddef.h>
#include <stdint.h>

#include "../common/municipios.h"

typedef struct { int destino; } ResultadoEncaminhamento;
#include "armazenamento_estado.h"

/* Mesmos valores das constantes ST_* de saude.x */
enum {
    EST_OK = 0,
    EST_NAO_ENCONTRADO = 1,
    EST_EXTERNO = 2,
    EST_SEM_DESTINO = 3,
    EST_INVALIDO = 4,
    EST_ERRO = 9
};

/* Abre caminho_db e semeia cadastro de demonstração se vazio; retorna 0/-1. */
int  estado_iniciar(const char *caminho_db);
/* Fecha a persistência do estado; não recebe parâmetros nem devolve valor. */
void estado_finalizar(void);

/* Usuários */
/* Consulta id e preenche out; retorna EST_OK, EST_EXTERNO ou código de erro. */
int estado_consultar_usuario(uint64_t id, UsuarioReg *out);
/* Cadastra nome/município/CPF base e preenche id_out; retorna código EST_*. */
int estado_cadastrar_usuario(const char *nome, int municipio, uint32_t cpf_base, uint64_t *id_out);

/* Encaminhamento por código municipal + autorização */
/* Escolhe destino para origem/item/usuário; preenche rota e chave limitada a tam_chave;
 * retorna EST_OK, EST_SEM_DESTINO ou erro de validação/persistência. */
int estado_buscar_atendimento(int origem, int item, uint64_t usuario_id,
                              ResultadoEncaminhamento *rota, char *chave, size_t tam_chave);
/* Confere vínculo da chave com usuário/destino/item; preenche origem e mensagem;
 * tam_msg limita a saída; retorna EST_OK ou código de recusa. */
int estado_validar_autorizacao(const char *chave, uint64_t usuario_id, int municipio, int item,
                               int *mun_origem, char *msg, size_t tam_msg);

/* Sincronização (chamado para cada evento recebido). 1 = novo, 0 = repetido, -1 = erro */
int  estado_registrar_atendimento(const AtendimentoReg *ev);
/* Salva fotografia de estoque do município, com horário; sem valor de retorno. */
void estado_atualizar_estoque(int municipio, const int estoque[NUM_ITENS]);

/* Fechamento do período: imprime relatório de ajustes e fecha pendências.
 * Retorna o período fechado; *fechadas recebe quantas pendências foram fechadas (pode ser NULL). */
int estado_fechar_periodo(int *fechadas);
/* Fecha ciclos de 30 dias decorridos pelo relógio configurável; retorna 0/-1. */
int estado_atualizar_periodo(void);

/* Telas do terminal */
/* Exibe estoques conhecidos no stdout; sem parâmetros/retorno. */
void estado_imprimir_estoques(void);
/* Exibe pendências persistidas no stdout; sem parâmetros/retorno. */
void estado_imprimir_pendencias(void);
/* Exibe cadastro estadual no stdout; sem parâmetros/retorno. */
void estado_listar_usuarios(void);

#endif
