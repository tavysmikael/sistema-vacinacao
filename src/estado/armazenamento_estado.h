/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * armazenamento_estado.h — persistência do ESTADO.
 *
 * A lógica do Estado só conhece ESTAS funções. Só armazenamento_estado_sqlite.c
 * sabe que existe SQLite. Para trocar por arquivo texto, reescreva só aquele arquivo.
 *
 * Retornos: 0 = ok, -1 = erro (mensagem já impressa). Buscas: 1 = achou, 0 = não achou.
 */
#ifndef ARMAZENAMENTO_ESTADO_H
#define ARMAZENAMENTO_ESTADO_H

#include <stdint.h>

#include "../common/servicos.h"

#define ARM_MAX_NOME   64
#define ARM_MAX_CHAVE  24
#define ARM_MAX_STATUS 16

typedef struct {
    uint64_t id;
    uint32_t cpf_base;
    char nome[ARM_MAX_NOME];
    int uf;
    int municipio;            /* índice 0..9 */
} UsuarioReg;

typedef struct {
    int municipio;            /* onde foi atendido */
    char uid[33];
    int seq;                  /* número do evento no município */
    uint64_t usuario_id;
    int uf_usuario;
    int mun_origem;           /* município de cadastro do usuário */
    int item;
    int periodo;
    int emergencia;
    char chave[ARM_MAX_CHAVE];
    long long quando;
} AtendimentoReg;

typedef enum { PEND_MUNICIPAL = 1, PEND_INTERESTADUAL = 2 } TipoPendencia;

/* status de pendência: "ABERTA", "ENVIADA" (Federação confirmou), "FECHADA" */
typedef struct {
    long long id;
    int tipo;
    char token[33];
    uint64_t usuario_id;
    int uf_usuario;
    int mun_origem;           /* MUNICIPAL: índice; INTERESTADUAL: código do município no ID */
    int mun_atendimento;      /* índice */
    int item;
    int qtd;
    char status[ARM_MAX_STATUS];
    int periodo;
} PendenciaReg;

/* status de autorização: "EMITIDA", "USADA", "CANCELADA" */
typedef struct {
    long long id;
    char chave[ARM_MAX_CHAVE];
    uint64_t usuario_id;
    int mun_origem;
    int mun_destino;
    int item;
    char status[ARM_MAX_STATUS];
    long long criada_em;
} AutorizacaoReg;

/* Abre/cria banco em caminho e esquema; retorna 0/-1. */
int  arm_estado_abrir(const char *caminho);
/* Fecha banco estadual aberto; sem parâmetros/retorno. */
void arm_estado_fechar(void);

/* Delimita alterações relacionadas: 0 em sucesso, -1 em falha. */
int arm_estado_transacao_iniciar(void);
int arm_estado_transacao_confirmar(void);
void arm_estado_transacao_desfazer(void);

/* usuários */
/* Persiste u; ID e CPF base devem ser únicos; retorna 0/-1. */
int arm_usuario_inserir(const UsuarioReg *u);
/* Procura id e preenche u; retorna 1 encontrado, 0 ausente, -1 erro. */
int arm_usuario_buscar(uint64_t id, UsuarioReg *u);
/* Retorna número de usuários, ou -1 em erro; sem parâmetros. */
int arm_usuario_contar(void);
/* Preenche maior com maior campo pessoal no município; retorna 0/-1. */
int arm_usuario_maior_pessoa(int municipio, uint64_t *maior);  /* 0 se não há usuários */
/* Chama cb por usuário, passando ctx opaco; retorna 0/-1. */
int arm_usuarios_listar(void (*cb)(const UsuarioReg *, void *), void *ctx);

/* estoque conhecido de cada município */
/* Salva estoque e instante quando para município; retorna 0/-1. */
int arm_mun_estoque_salvar(int municipio, const int estoque[NUM_ITENS], long long quando);
/* Preenche estoque e ultima_sync opcional; retorna 1 encontrado, 0 ausente, -1 erro. */
int arm_mun_estoque_ler(int municipio, int estoque[NUM_ITENS], long long *ultima_sync);

/* atendimentos: 1 = novo, 0 = já existia (reenvio), -1 = erro */
int arm_atendimento_inserir(const AtendimentoReg *a);
/* Retorna total de atendimentos estaduais, ou -1 em erro; sem parâmetros. */
int arm_atendimento_contar(void);

/* pendências (tipo 0 = todos; status NULL = todos) */
/* Persiste p e preenche seu id; retorna 0/-1. */
int arm_pendencia_inserir(PendenciaReg *p);
/* Filtra por tipo/status e chama cb com ctx por registro; retorna 0/-1. */
int arm_pendencias_listar(int tipo, const char *status, void (*cb)(const PendenciaReg *, void *), void *ctx);
/* Altera pendência id para status; retorna 0 ou -1 se falha/ausente. */
int arm_pendencia_mudar_status(long long id, const char *status);
/* Muda tipo/de para para no período informado; retorna quantidade alterada/-1. */
int arm_pendencias_mudar_em_lote(int tipo, const char *de, const char *para, int periodo);

/* autorizações */
/* Persiste autorização a, preenchendo id e chave; retorna 0/-1. */
int arm_autorizacao_criar(AutorizacaoReg *a);          /* preenche id e chave */
/* Busca chave, preenche a; retorna 1 encontrado, 0 ausente, -1 erro. */
int arm_autorizacao_buscar(const char *chave, AutorizacaoReg *a);
/* Define status da autorização chave; retorna 0/-1. */
int arm_autorizacao_mudar_status(const char *chave, const char *status);
/* Troca status de por para em lote; retorna quantidade alterada/-1. */
int arm_autorizacoes_mudar_em_lote(const char *de, const char *para);

/* metadados (ex.: período atual) */
/* Lê inteiro de chave; devolve padrao quando ausente/erro. */
int arm_meta_ler_int(const char *chave, int padrao);
/* Persiste valor inteiro em chave; retorna 0/-1. */
int arm_meta_gravar_int(const char *chave, int valor);

/* Distribui lote federal por período, deduplicado pelo período; 1 novo, 0 reenvio, -1 erro.
 * Ajustes assinados são aplicados ao próximo lote, por município e item. */
int arm_repasse_distribuir(int periodo, int doses, int consultas);
/* Aplica ACK de token externo uma vez e agenda ressarcimento; 0/-1. */
int arm_pendencia_confirmar(long long id);
/* Acumula compensação: origem perde uma unidade futura, prestador recebe uma. */
int arm_repasse_compensar(int origem, int destino, int item);
/* Obtém direitos acumulados de repasse; 0 sucesso, -1 erro. */
int arm_repasse_ler(int municipio, int total[NUM_ITENS]);

#endif
