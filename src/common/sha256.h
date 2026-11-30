/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef SAUDE_SHA256_H
#define SAUDE_SHA256_H
#include <stddef.h>
/* Calcula SHA-256 dos n bytes de dados; escreve 64 caracteres hexadecimais e NUL. */
void sha256_hex(const void *dados, size_t n, char saida[65]);
#endif
