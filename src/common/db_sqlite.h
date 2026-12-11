/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * db_sqlite.h — ajudantes mínimos para SQLite (usados só pelos *_sqlite.c).
 * Todos imprimem o erro do SQLite em stderr quando algo falha.
 */
#ifndef DB_SQLITE_H
#define DB_SQLITE_H

#include <stddef.h>
#include <sqlite3.h>

/* Abre/cria o banco em caminho, com espera por lock; retorna conexão ou NULL. */
sqlite3 *db_abrir(const char *caminho);
/* Aceita banco vazio ou esquema v2; recusa versões antigas sem apagar dados; 0/-1. */
int db_validar_versao(sqlite3 *db);
/* Executa SQL sem parâmetros no banco informado; 0 sucesso/-1 erro. */
int db_exec(sqlite3 *db, const char *sql);                 /* 0 ok, -1 erro */
/* Prepara SQL na conexão db; devolve statement que o chamador deve finalizar. */
sqlite3_stmt *db_preparar(sqlite3 *db, const char *sql);   /* NULL se erro */
/* Executa e finaliza st em db; retorna 0 se SQLITE_DONE, -1 se falhou. */
int db_passo_fim(sqlite3 *db, sqlite3_stmt *st);           /* step esperando DONE + finalize; 0/-1 */
/* Copia coluna textual col de st para dest com tamanho tam, sempre com NUL. */
void db_copiar_texto(sqlite3_stmt *st, int col, char *dest, size_t tam);

#endif
