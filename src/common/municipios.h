/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * municipios.h — os 10 municípios de Minas Gerais do trabalho.
 *
 * O valor do enum é o índice usado em TODO o sistema: linha/coluna da matriz
 * do grafo, posição nos vetores do Dijkstra, etc.
 * O código do município dentro do ID de 64 bits é (índice + 1), para que
 * 0 signifique "inválido".
 */
#ifndef MUNICIPIOS_H
#define MUNICIPIOS_H

typedef enum {
    MUN_UBERABA = 0,
    MUN_UBERLANDIA,
    MUN_ARAXA,
    MUN_SACRAMENTO,
    MUN_CONCEICAO_ALAGOAS,
    MUN_FRUTAL,
    MUN_ITURAMA,
    MUN_PATROCINIO,
    MUN_MONTE_CARMELO,
    MUN_PATOS_DE_MINAS,
    NUM_MUNICIPIOS          /* = 10; sempre o último */
} Municipio;

#define MUN_INVALIDO (-1)

/* 1 se 0 <= m < NUM_MUNICIPIOS */
int municipio_valido(int m);

/* Nome para exibição, ex.: "Conceição das Alagoas". "?" se inválido. */
const char *municipio_nome(int m);

/* Sigla de 3 letras, ex.: "CAL". "?" se inválido. */
const char *municipio_sigla(int m);

/* Chave para linha de comando, ex.: "conceicao_das_alagoas". "?" se inválido. */
const char *municipio_chave(int m);

/* Procura por chave ou sigla (sem diferenciar maiúsculas). MUN_INVALIDO se não achar. */
int municipio_por_chave(const char *texto);

/* Código usado no ID de 64 bits (índice + 1) e conversão de volta. */
int municipio_para_codigo(int m);
int municipio_de_codigo(int codigo);   /* MUN_INVALIDO se fora da faixa */

#endif
