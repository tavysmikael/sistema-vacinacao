/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * armazenamento_municipio.h — banco LOCAL de cada município (ex.: data/uberaba.db).
 *
 * É o que permite funcionar OFFLINE: estoque, cache de usuários e a fila
 * persistente de eventos (status PENDENTE_SINCRONIZACAO / SINCRONIZADO).
 * Só armazenamento_municipio_sqlite.c conhece SQL.
 */
#ifndef ARMAZENAMENTO_MUNICIPIO_H
#define ARMAZENAMENTO_MUNICIPIO_H

#include <stdint.h>

#include "../common/servicos.h"

#define ST_EVT_PENDENTE     "PENDENTE_SINCRONIZACAO"
#define ST_EVT_SINCRONIZADO "SINCRONIZADO"

typedef struct {
    uint64_t id;
    char nome[64];
    int uf;
    int municipio;        /* índice (MG) ou código bruto (outra UF) */
} UsuarioCache;

typedef struct {
    int seq;              /* número local, único neste município */
    char uid[33];         /* 128 bits aleatórios persistidos antes do primeiro envio */
    char anterior[65];
    char hash[65];
    uint64_t usuario_id;
    int uf_usuario;
    int mun_origem;
    int item;
    int periodo;
    int emergencia;
    char chave[24];       /* autorização de encaminhamento ("" se local) */
    long long quando;
    char status[24];
} EventoLocal;

/* Abre banco caminho do município, cria tabelas com estoque zerado; retorna 0/-1. */
int  armm_abrir(const char *caminho, int municipio);
/* Fecha banco local; sem parâmetros/retorno. */
void armm_fechar(void);

/* Preenche vetor estoque com quantidades locais; retorna 0/-1. */
int armm_estoque_ler(int estoque[NUM_ITENS]);
/* Aplica direitos acumulados recebidos do estado, limitado à cota do período.
 * Persiste quanto já foi recebido, tornando o reenvio idempotente; 0/-1. */
int armm_receber_repasses(int periodo, long long inicio, const int total[NUM_ITENS]);
/* Avança ciclo local inclusive offline; expira consultas conforme política; 0/-1. */
int armm_atualizar_periodo(void);

/* Consome 1 unidade do item E grava o evento, numa transação.
 * 0 = atendido (ev->seq preenchido), 1 = sem estoque, -1 = erro. */
int armm_registrar_atendimento(EventoLocal *ev);

/* Persiste cadastro u consultado no estado; retorna 0/-1. */
int armm_cache_salvar(const UsuarioCache *u);
/* Busca id e preenche u; retorna 1 encontrado, 0 ausente, -1 erro. */
int armm_cache_buscar(uint64_t id, UsuarioCache *u);   /* 1 achou, 0 não */

/* Preenche v com até max pendentes; retorna quantidade ou -1 em erro. */
int armm_eventos_pendentes(EventoLocal *v, int max);    /* retorna quantos */
/* Conta eventos sem ACK local; retorna quantidade ou -1, sem parâmetros. */
int armm_eventos_contar_pendentes(void);
/* Marca sequência seq após ACK do estado; retorna 0/-1. */
int armm_evento_marcar_sincronizado(int seq);
/* Consulta ACK da sequência seq; retorna 1 sincronizado, 0 pendente/ausente, -1 erro. */
int armm_evento_esta_sincronizado(int seq);
/* Percorre eventos chamando cb com ctx; retorna 0/-1. */
int armm_eventos_listar(void (*cb)(const EventoLocal *, void *), void *ctx);

#endif
