/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "log_doses.h"
#include "sha256.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
int dose_hash(const char *anterior, const char *uid, int municipio, int seq,
              uint64_t usuario, int uf, int origem, int item, const char *chave,
              long long quando, int periodo, int emergencia, char hash[65])
{
    char texto[512];
    /* Tamanho do campo chave faz a codificação não ambígua mesmo com separadores. */
    int n=snprintf(texto,sizeof texto,"v2|%s|%s|%d|%d|%" PRIu64 "|%d|%d|%d|%zu:%s|%lld|%d|%d",
        anterior,uid,municipio,seq,usuario,uf,origem,item,strlen(chave),chave,quando,periodo,emergencia);
    if(n<0 || (size_t)n>=sizeof texto) return -1;
    sha256_hex(texto,(size_t)n,hash);
    return 0;
}
