/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * util.h — pequenas funções usadas por todos os processos:
 * log com horário, leitura de linha do teclado e arquivo de configuração.
 */
#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* tag aparece em toda linha, ex.: "UBERABA". arquivo_log pode ser NULL.
 * O arquivo de log é só acrescentado (append-only): histórico, NÃO blockchain. */
void log_iniciar(const char *tag, const char *arquivo_log);
/* Registra fmt e argumentos no stdout/log configurado; sem retorno. */
void log_msg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* Fecha arquivo de log configurado; sem parâmetros/retorno. */
void log_fechar(void);

/* Lê uma linha do teclado sem o '\n'. Retorna 0 em EOF. */
int ler_linha(char *buf, size_t tam);

/* Mostra prompt e lê um inteiro. Retorna 1 se leu, 0 se a linha não era número. */
int ler_int(const char *prompt, int *valor);

/* Lê "CHAVE=valor" de um arquivo texto. Retorna 1 se achou. */
int conf_ler(const char *arquivo, const char *chave, char *valor, size_t tam);

/* Separa "host:porta". Retorna 1 se ok. */
int separar_host_porta(const char *texto, char *host, size_t tam_host, int *porta);
/* Valida texto decimal de porta alta (1025..65535); preenche porta; 1 válido/0 inválido. */
int porta_ler(const char *texto,int *porta);

#endif
