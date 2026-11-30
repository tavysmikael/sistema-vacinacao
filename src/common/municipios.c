/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "municipios.h"

#include <ctype.h>
#include <stddef.h>

typedef struct {
    const char *nome;
    const char *sigla;
    const char *chave;
} InfoMunicipio;

/* Mesma ordem do enum Municipio. */
static const InfoMunicipio TABELA[NUM_MUNICIPIOS] = {
    { "Uberaba",               "UBA", "uberaba" },
    { "Uberlândia",            "UDI", "uberlandia" },
    { "Araxá",                 "ARX", "araxa" },
    { "Sacramento",            "SAC", "sacramento" },
    { "Conceição das Alagoas", "CAL", "conceicao_das_alagoas" },
    { "Frutal",                "FRU", "frutal" },
    { "Iturama",               "ITU", "iturama" },
    { "Patrocínio",            "PTC", "patrocinio" },
    { "Monte Carmelo",         "MCA", "monte_carmelo" },
    { "Patos de Minas",        "PAT", "patos_de_minas" },
};

int municipio_valido(int m) { return m >= 0 && m < NUM_MUNICIPIOS; }

const char *municipio_nome(int m)  { return municipio_valido(m) ? TABELA[m].nome  : "?"; }
const char *municipio_sigla(int m) { return municipio_valido(m) ? TABELA[m].sigla : "?"; }
const char *municipio_chave(int m) { return municipio_valido(m) ? TABELA[m].chave : "?"; }

static int iguais_sem_caixa(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

int municipio_por_chave(const char *texto)
{
    if (texto == NULL) return MUN_INVALIDO;
    for (int m = 0; m < NUM_MUNICIPIOS; m++) {
        if (iguais_sem_caixa(texto, TABELA[m].chave) || iguais_sem_caixa(texto, TABELA[m].sigla))
            return m;
    }
    return MUN_INVALIDO;
}

int municipio_para_codigo(int m) { return municipio_valido(m) ? m + 1 : 0; }

int municipio_de_codigo(int codigo)
{
    int m = codigo - 1;
    return municipio_valido(m) ? m : MUN_INVALIDO;
}
