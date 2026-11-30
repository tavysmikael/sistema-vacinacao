/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "id64.h"

#include <inttypes.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* Garante em tempo de compilação que a soma dos campos é 64. */
_Static_assert(ESTADO_BITS + MUNICIPIO_BITS + PESSOA_BITS == 64, "campos do ID devem somar 64 bits");
_Static_assert(ESTADO_BITS > 0 && MUNICIPIO_BITS > 0 && PESSOA_BITS > 0, "campos do ID devem ser positivos");

uint64_t id_gerar(unsigned estado, unsigned municipio, uint64_t pessoa)
{
    if (estado == 0 || estado > ID_MAX_ESTADO) return 0;
    if (municipio == 0 || municipio > ID_MAX_MUNICIPIO) return 0;
    if (pessoa == 0 || pessoa > ID_MAX_PESSOA) return 0;
    return ((uint64_t)estado << ID_DESLOC_ESTADO)
         | ((uint64_t)municipio << ID_DESLOC_MUNICIPIO)
         | (pessoa << ID_DESLOC_PESSOA);
}

unsigned id_estado(uint64_t id)    { return (unsigned)((id >> ID_DESLOC_ESTADO) & ID_MAX_ESTADO); }
unsigned id_municipio(uint64_t id) { return (unsigned)((id >> ID_DESLOC_MUNICIPIO) & ID_MAX_MUNICIPIO); }
uint64_t id_pessoa(uint64_t id)    { return (id >> ID_DESLOC_PESSOA) & ID_MAX_PESSOA; }

uint64_t make_id(unsigned estado, unsigned municipio, uint64_t pessoa)
{ return id_gerar(estado, municipio, pessoa); }
unsigned id_mun(uint64_t id) { return id_municipio(id); }

uint64_t id_ler(const char *texto)
{
    if (texto == NULL || *texto < '0' || *texto > '9') return 0;
    if (strchr(texto, '.') != NULL) {
        char *fim;
        errno = 0;
        unsigned long long e = strtoull(texto, &fim, 10);
        if (errno || *fim != '.' || fim[1] < '0' || fim[1] > '9') return 0;
        unsigned long long m = strtoull(fim + 1, &fim, 10);
        if (errno || *fim != '.' || fim[1] < '0' || fim[1] > '9') return 0;
        unsigned long long p = strtoull(fim + 1, &fim, 10);
        if (errno || *fim) return 0;
        if (e > ID_MAX_ESTADO || m > ID_MAX_MUNICIPIO) return 0;
        return id_gerar((unsigned)e, (unsigned)m, (uint64_t)p);
    }
    char *fim = NULL;
    errno = 0;
    unsigned long long v = strtoull(texto, &fim, 10);
    if (errno || fim == texto || *fim != '\0') return 0;
    uint64_t id = (uint64_t)v;
    /* só aceita se os três campos forem válidos */
    if (id_estado(id) == 0 || id_municipio(id) == 0 || id_pessoa(id) == 0) return 0;
    return id;
}

void id_formatar_curto(uint64_t id, char *buf, size_t tam)
{
    snprintf(buf, tam, "%u.%u.%" PRIu64, id_estado(id), id_municipio(id), id_pessoa(id));
}

static void imprimir_bits(uint64_t valor, int nbits, FILE *saida)
{
    for (int i = nbits - 1; i >= 0; i--) fputc(((valor >> i) & 1) ? '1' : '0', saida);
}

void id_imprimir(uint64_t id, FILE *saida)
{
    fprintf(saida, "ID %" PRIu64 "  (0x%016" PRIX64 ")\n", id, id);
    fprintf(saida, "  Estado    (%2d bits): %-6u ", ESTADO_BITS, id_estado(id));
    imprimir_bits(id_estado(id), ESTADO_BITS, saida);
    fprintf(saida, "  [%s]\n", uf_sigla(id_estado(id)));
    fprintf(saida, "  Município (%2d bits): %-6u ", MUNICIPIO_BITS, id_municipio(id));
    imprimir_bits(id_municipio(id), MUNICIPIO_BITS, saida);
    fprintf(saida, "\n  Pessoa    (%2d bits): %" PRIu64 "\n", PESSOA_BITS, id_pessoa(id));
}

const char *uf_sigla(unsigned codigo)
{
    /* Ordem alfabética do NOME da UF (Acre=1 ... Minas Gerais=13 ... São Paulo=25 ... Tocantins=27).
     * ASSUNÇÃO, ver config.h. Índice 0 = inválido. */
    static const char *SIGLAS[NUM_UFS + 1] = {
        "??", "AC", "AL", "AP", "AM", "BA", "CE", "DF", "ES", "GO", "MA", "MT", "MS", "MG",
        "PA", "PB", "PR", "PE", "PI", "RJ", "RN", "RS", "RO", "RR", "SC", "SP", "SE", "TO",
    };
    return codigo <= NUM_UFS ? SIGLAS[codigo] : "??";
}
