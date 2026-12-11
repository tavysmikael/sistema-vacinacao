/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef LOG_DOSES_H
#define LOG_DOSES_H
#include <stdint.h>
/* Serialização canônica versionada: parâmetros descrevem o evento imutável.
 * Retorna 0 e hash SHA-256, ou -1 para campos que excedem o formato. */
int dose_hash(const char *anterior, const char *uid, int municipio, int seq,
              uint64_t usuario, int uf, int origem, int item, const char *chave,
              long long quando, int periodo, int emergencia, char hash[65]);
#endif
