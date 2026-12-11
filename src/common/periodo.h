/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#ifndef PERIODO_H
#define PERIODO_H
/* Retorna época POSIX atual, ou SAUDE_AGORA para testes determinísticos. */
long long saude_agora(void);
/* Retorna duração configurada por SAUDE_PERIODO_SEG, padrão 30 dias. */
int periodo_duracao(void);
#endif
