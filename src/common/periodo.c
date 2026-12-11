/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "periodo.h"
#include "config.h"
#include <errno.h>
#include <limits.h>
#include <time.h>
static long long parametro(const char *nome,long long padrao)
{
    const char *s=getenv(nome);if(!s || !*s) return padrao;
    char *fim;errno=0;long long v=strtoll(s,&fim,10);
    return errno || *fim || v<1 ? padrao:v;
}
long long saude_agora(void) { return parametro("SAUDE_AGORA",(long long)time(NULL)); }
int periodo_duracao(void)
{
    long long v=parametro("SAUDE_PERIODO_SEG",PERIODO_SEG);
    return v>INT_MAX?PERIODO_SEG:(int)v;
}
