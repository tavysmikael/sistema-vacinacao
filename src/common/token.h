/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef TOKEN_H
#define TOKEN_H
#include <stdint.h>
#include <stddef.h>
typedef struct {
    long long id;
    uint64_t usuario;
    int item,qtd,uf_atendimento,municipio_atendimento,periodo;
    char uid[33];
} Token;
/* Serializa cabeçalho fixo e add-ons em linha de tam bytes; 0/-1. */
int token_formatar(const Token *t,char *linha,size_t tam);
/* Valida versão/campos e ignora add-ons desconhecidos; preenche t; 0/-1. */
int token_ler(const char *linha,Token *t);
#endif
