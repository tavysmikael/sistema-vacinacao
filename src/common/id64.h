/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * id64.h — identificador acadêmico de 64 bits.
 *
 *  63          ...           0
 *  [ ESTADO | MUNICÍPIO | PESSOA ]
 *
 * Os tamanhos vêm de config.h; deslocamentos e máscaras são calculados.
 */
#ifndef ID64_H
#define ID64_H

#include <stdint.h>
#include <stdio.h>

#include "config.h"

#define ID_MAX_ESTADO     ((1ULL << ESTADO_BITS) - 1)
#define ID_MAX_MUNICIPIO  ((1ULL << MUNICIPIO_BITS) - 1)
#define ID_MAX_PESSOA     ((1ULL << PESSOA_BITS) - 1)

#if ID_ORDEM == 0
#define ID_DESLOC_PESSOA     0
#define ID_DESLOC_MUNICIPIO  (PESSOA_BITS)
#define ID_DESLOC_ESTADO     (PESSOA_BITS + MUNICIPIO_BITS)
#elif ID_ORDEM == 1
#define ID_DESLOC_ESTADO     0
#define ID_DESLOC_MUNICIPIO  ESTADO_BITS
#define ID_DESLOC_PESSOA     (ESTADO_BITS + MUNICIPIO_BITS)
#else
#error "ID_ORDEM deve ser 0 ou 1"
#endif

/* Monta o ID. Retorna 0 se algum campo não couber nos bits (0 = ID inválido). */
uint64_t id_gerar(unsigned estado, unsigned municipio, uint64_t pessoa);

/* Interface do enunciado: monta campos, retornando zero quando inválidos. */
uint64_t make_id(unsigned estado, unsigned municipio, uint64_t pessoa);
/* Extrai o código municipal do identificador recebido. */
unsigned id_mun(uint64_t id);

/* Extrai de id o código estadual; retorna o valor bruto do campo. */
unsigned id_estado(uint64_t id);
/* Extrai de id o código municipal; retorna o valor bruto do campo. */
unsigned id_municipio(uint64_t id);   /* código do município (índice + 1 para MG) */
/* Extrai de id o identificador pessoal; retorna o valor bruto do campo. */
uint64_t id_pessoa(uint64_t id);

/* Aceita "123456789" (decimal) ou "UF.MUN.PESSOA" (ex.: "13.1.5"). 0 se inválido. */
uint64_t id_ler(const char *texto);

/* Escreve "13.1.5" em buf. */
void id_formatar_curto(uint64_t id, char *buf, size_t tam);

/* Imprime decimal, hexadecimal e os três campos. */
void id_imprimir(uint64_t id, FILE *saida);

/* Sigla da UF a partir do código (1..27); "??" se inválido. */
const char *uf_sigla(unsigned codigo);

#endif
