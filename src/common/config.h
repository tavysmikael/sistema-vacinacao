/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * config.h — TODAS as decisões que podem mudar ficam aqui.
 *
 * Itens marcados [A CONFIRMAR] ainda dependem de confirmação do professor.
 * Mudou a regra? Mude só este arquivo e recompile (make clean && make).
 */
#ifndef CONFIG_H
#define CONFIG_H
#include <stdlib.h>

/* ------------------------------------------------------------------ */
/* Identificador de 64 bits  [A CONFIRMAR: município 13 ou 16 bits]   */
/* ------------------------------------------------------------------ */
#ifndef ESTADO_BITS
#define ESTADO_BITS     5
#endif
#ifndef MUNICIPIO_BITS              /* pode testar outro valor: make ... CFLAGS+=-DMUNICIPIO_BITS=13 */
#define MUNICIPIO_BITS  13
#endif
#define PESSOA_BITS     (64 - ESTADO_BITS - MUNICIPIO_BITS)   /* padrão: 46 */

/* 0 = estado/município/pessoa; 1 = pessoa/município/estado, do bit alto ao baixo. */
#ifndef ID_ORDEM
#define ID_ORDEM 0
#endif

/* ------------------------------------------------------------------ */
/* Códigos de UF  [A CONFIRMAR: IBGE ou tabela da Federação]          */
/* Índice da UF em ordem alfabética do nome (1..27). 0 = inválido.    */
/* (Códigos IBGE de UF vão até 53 e não cabem em 5 bits.)             */
/* ------------------------------------------------------------------ */
#define UF_MG           13
#define UF_SP           25
#define UF_SIGLA_LOCAL  "MG"
#define NUM_UFS         27

/* ------------------------------------------------------------------ */
/* Estoque  [A CONFIRMAR: 50 doses totais ou 50 de cada tipo]         */
/* ------------------------------------------------------------------ */
#define MODO_TOTAL      1   /* 50 doses no total, divididas entre os tipos */
#define MODO_ESTOQUE_VACINA  MODO_TOTAL

#ifndef VACINAS_POR_MUNICIPIO
#define VACINAS_POR_MUNICIPIO    50
#endif
#ifndef CONSULTAS_POR_PERIODO
#define CONSULTAS_POR_PERIODO    50
#endif
#ifndef PERIODO_SEG
#define PERIODO_SEG (30*24*60*60)
#endif
#ifndef CONSULTAS_ACUMULAM
#define CONSULTAS_ACUMULAM 0
#endif
#ifndef EMERGENCIA_HABILITADA
#define EMERGENCIA_HABILITADA 1
#endif

/* ------------------------------------------------------------------ */
/* Rede                                                               */
/* ------------------------------------------------------------------ */
#define ESTADO_HOST_PADRAO      "127.0.0.1"
#define RPC_PORTA_ESTADO        7100      /* porta fixa: dispensa o rpcbind (7000 é do AirPlay no macOS) */
#define RPC_TIMEOUT_SEG         2         /* acima disso o município se considera OFFLINE */

#define FEDERACAO_HOST_PADRAO   "127.0.0.1"
#define FEDERACAO_PORTA_PADRAO  9000
#define FEDERACAO_CONNECT_SEG   3
#ifndef NOTIFICACAO_VIA_FEDERAL
#define NOTIFICACAO_VIA_FEDERAL 1
#endif
#define NOTIFICACAO_ORIGEM_HOST "127.0.0.1"
#define NOTIFICACAO_ORIGEM_PORTA 9200
#define ARQUIVO_CONF_ESTADO     "config/estado.conf"

/* ------------------------------------------------------------------ */
/* IPC (FIFO) e arquivos                                              */
/* ------------------------------------------------------------------ */
#define DIR_FIFOS               (getenv("SAUDE_FIFO_DIR") ? getenv("SAUDE_FIFO_DIR") : "/tmp/sd_saude")
#define DIR_DADOS               "data"

/* Intervalo do laço select(): tentativa de sincronizar / reconectar */
#define INTERVALO_SYNC_SEG      5
#define INTERVALO_RECONEXAO_FED_SEG 10

#endif
