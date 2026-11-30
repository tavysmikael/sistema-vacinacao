/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * servicos.h — o que um município oferece.
 *
 * Cada "item" é uma linha do estoque:
 *   3 tipos de vacina (estoque de doses) + consulta (cota por período).
 * Pedir um serviço = pedir um item.
 */
#ifndef SERVICOS_H
#define SERVICOS_H

typedef enum {
    ITEM_INFLUENZA = 0,
    ITEM_FEBRE_AMARELA,
    ITEM_COVID19,
    ITEM_CONSULTA,
    NUM_ITENS
} Item;

int item_valido(int item);
int item_eh_vacina(int item);
const char *item_nome(int item);        /* "Vacina Influenza", "Consulta" ... */
const char *item_codigo(int item);      /* "VAC_INFLUENZA", "CONSULTA" (usado no socket) */

/* Estoque inicial de um município (depende de MODO_ESTOQUE_VACINA em config.h). */
void estoque_inicial(int municipio, int estoque[NUM_ITENS]);

/* Total de doses de vacina somando os tipos. */
int estoque_total_vacinas(const int estoque[NUM_ITENS]);

#endif
