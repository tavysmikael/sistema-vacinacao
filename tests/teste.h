/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/* teste.h — mini "framework" de testes: só uma macro e um contador. */
#ifndef TESTE_H
#define TESTE_H

#include <stdio.h>

static int g_testes = 0, g_falhas = 0;

#define CHECAR(cond, ...) do {                                         \
        g_testes++;                                                    \
        if (cond) { printf("  ok   "); }                               \
        else      { printf("  FALHA "); g_falhas++; }                  \
        printf(__VA_ARGS__);                                           \
        printf("\n");                                                  \
    } while (0)

#define RESUMO_TESTES(nome) (printf("%s: %d testes, %d falhas\n\n", nome, g_testes, g_falhas), g_falhas ? 1 : 0)

#endif
