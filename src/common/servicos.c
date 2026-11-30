/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "servicos.h"

#include "config.h"
#include "municipios.h"

int item_valido(int item)    { return item >= 0 && item < NUM_ITENS; }
int item_eh_vacina(int item) { return item >= ITEM_INFLUENZA && item <= ITEM_COVID19; }

const char *item_nome(int item)
{
    switch (item) {
    case ITEM_INFLUENZA:     return "Vacina Influenza";
    case ITEM_FEBRE_AMARELA: return "Vacina Febre Amarela";
    case ITEM_COVID19:       return "Vacina COVID-19";
    case ITEM_CONSULTA:      return "Consulta";
    default:                 return "?";
    }
}

const char *item_codigo(int item)
{
    switch (item) {
    case ITEM_INFLUENZA:     return "VAC_INFLUENZA";
    case ITEM_FEBRE_AMARELA: return "VAC_FEBRE_AMARELA";
    case ITEM_COVID19:       return "VAC_COVID19";
    case ITEM_CONSULTA:      return "CONSULTA";
    default:                 return "?";
    }
}

/*
 * DADOS DA DEMONSTRAÇÃO (ASSUNÇÃO — não é regra do professor):
 * no modo TOTAL cada município tem 50 doses divididas entre os tipos.
 * Febre Amarela existe só em Frutal, Patrocínio e Patos de Minas, para
 * forçar o encaminhamento a partir de Uberaba (cenários C/D do plano).
 */
void estoque_inicial(int municipio, int estoque[NUM_ITENS])
{
    estoque[ITEM_CONSULTA] = CONSULTAS_POR_PERIODO;

#if defined(MODO_POR_TIPO) && MODO_ESTOQUE_VACINA == MODO_POR_TIPO
    (void)municipio;
    estoque[ITEM_INFLUENZA]     = VACINAS_POR_MUNICIPIO;
    estoque[ITEM_FEBRE_AMARELA] = VACINAS_POR_MUNICIPIO;
    estoque[ITEM_COVID19]       = VACINAS_POR_MUNICIPIO;
#else
    int tem_febre_amarela = municipio == MUN_FRUTAL || municipio == MUN_PATROCINIO
                         || municipio == MUN_PATOS_DE_MINAS;
    if (tem_febre_amarela) {
        estoque[ITEM_FEBRE_AMARELA] = VACINAS_POR_MUNICIPIO / 5;                    /* 10 */
        estoque[ITEM_INFLUENZA]     = (VACINAS_POR_MUNICIPIO - estoque[ITEM_FEBRE_AMARELA]) / 2; /* 20 */
    } else {
        estoque[ITEM_FEBRE_AMARELA] = 0;
        estoque[ITEM_INFLUENZA]     = VACINAS_POR_MUNICIPIO / 2;                    /* 25 */
    }
    estoque[ITEM_COVID19] = VACINAS_POR_MUNICIPIO - estoque[ITEM_INFLUENZA] - estoque[ITEM_FEBRE_AMARELA];
#endif
}

int estoque_total_vacinas(const int estoque[NUM_ITENS])
{
    return estoque[ITEM_INFLUENZA] + estoque[ITEM_FEBRE_AMARELA] + estoque[ITEM_COVID19];
}
