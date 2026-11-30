/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "util.h"

#include <stdarg.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static char  g_tag[32] = "?";
static FILE *g_log = NULL;

void log_iniciar(const char *tag, const char *arquivo_log)
{
    snprintf(g_tag, sizeof g_tag, "%s", tag);
    if (arquivo_log != NULL) {
        g_log = fopen(arquivo_log, "a");
        if (g_log == NULL) perror("aviso: não abriu arquivo de log");
    }
}

void log_msg(const char *fmt, ...)
{
    char hora[16];
    time_t agora = time(NULL);
    struct tm tm_local;
    localtime_r(&agora, &tm_local);
    strftime(hora, sizeof hora, "%H:%M:%S", &tm_local);

    va_list ap;
    va_start(ap, fmt);
    printf("[%s %s] ", hora, g_tag);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
    fflush(stdout);

    if (g_log != NULL) {
        char data[32];
        strftime(data, sizeof data, "%Y-%m-%d %H:%M:%S", &tm_local);
        va_start(ap, fmt);
        fprintf(g_log, "%s %s ", data, g_tag);
        vfprintf(g_log, fmt, ap);
        fprintf(g_log, "\n");
        va_end(ap);
        fflush(g_log);
    }
}

void log_fechar(void)
{
    if (g_log != NULL) fclose(g_log);
    g_log = NULL;
}

int ler_linha(char *buf, size_t tam)
{
    if (fgets(buf, (int)tam, stdin) == NULL) return 0;
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    return 1;
}

int ler_int(const char *prompt, int *valor)
{
    char linha[64];
    char *fim;
    printf("%s", prompt);
    fflush(stdout);
    if (!ler_linha(linha, sizeof linha)) return 0;
    errno = 0;
    long v = strtol(linha, &fim, 10);
    if (errno || fim == linha || *fim != '\0' || v < INT_MIN || v > INT_MAX) return 0;
    *valor = (int)v;
    return 1;
}

int conf_ler(const char *arquivo, const char *chave, char *valor, size_t tam)
{
    FILE *f = fopen(arquivo, "r");
    if (f == NULL) return 0;
    char linha[256];
    size_t n = strlen(chave);
    int achou = 0;
    while (fgets(linha, sizeof linha, f) != NULL) {
        if (linha[0] == '#') continue;
        if (strncmp(linha, chave, n) == 0 && linha[n] == '=') {
            char *v = linha + n + 1;
            v[strcspn(v, "\r\n")] = '\0';
            snprintf(valor, tam, "%s", v);
            achou = 1;
            break;
        }
    }
    fclose(f);
    return achou;
}

int separar_host_porta(const char *texto, char *host, size_t tam_host, int *porta)
{
    const char *dois_pontos = strrchr(texto, ':');
    if (dois_pontos == NULL) return 0;
    size_t n = (size_t)(dois_pontos - texto);
    if (n == 0 || n >= tam_host) return 0;
    memcpy(host, texto, n);
    host[n] = '\0';
    return porta_ler(dois_pontos+1,porta);
}

int porta_ler(const char *texto,int *porta)
{
    if(!texto || *texto<'0' || *texto>'9') return 0;
    char *fim;errno=0;long p=strtol(texto,&fim,10);
    if(errno || *fim || p<=1024 || p>65535) return 0;
    *porta=(int)p;return 1;
}
