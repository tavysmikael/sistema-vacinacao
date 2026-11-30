/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef NOTIFICACAO_H
#define NOTIFICACAO_H
/* Entrega uma PENDENCIA ao simulador de origem e espera ACK persistente.
 * Retorna 0 com confirmação do mesmo ID; -1 em falha/timeout. */
int notificacao_entregar(const char *host,int porta,const char *linha,long long id);
#endif
