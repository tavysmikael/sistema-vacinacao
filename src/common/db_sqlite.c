/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "db_sqlite.h"

#include <stdio.h>
#include <string.h>

sqlite3 *db_abrir(const char *caminho)
{
    sqlite3 *db = NULL;
    if (sqlite3_open(caminho, &db) != SQLITE_OK) {
        fprintf(stderr, "SQLite: não abriu %s: %s\n", caminho, db ? sqlite3_errmsg(db) : "sem memória");
        sqlite3_close(db);
        return NULL;
    }
    sqlite3_busy_timeout(db, 2000);
    return db;
}

int db_exec(sqlite3 *db, const char *sql)
{
    char *erro = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &erro) != SQLITE_OK) {
        fprintf(stderr, "SQLite erro: %s\n  em: %.80s\n", erro ? erro : "?", sql);
        sqlite3_free(erro);
        return -1;
    }
    return 0;
}

sqlite3_stmt *db_preparar(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQLite prepare: %s\n  em: %.80s\n", sqlite3_errmsg(db), sql);
        return NULL;
    }
    return st;
}

int db_passo_fim(sqlite3 *db, sqlite3_stmt *st)
{
    int rc = sqlite3_step(st);
    if (rc != SQLITE_DONE) fprintf(stderr, "SQLite step: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? 0 : -1;
}

void db_copiar_texto(sqlite3_stmt *st, int col, char *dest, size_t tam)
{
    const unsigned char *t = sqlite3_column_text(st, col);
    snprintf(dest, tam, "%s", t ? (const char *)t : "");
}

int db_validar_versao(sqlite3 *db)
{
    sqlite3_stmt *st=db_preparar(db,"PRAGMA user_version");if(!st) return -1;
    int rc=sqlite3_step(st),versao=rc==SQLITE_ROW?sqlite3_column_int(st,0):-1;sqlite3_finalize(st);
    if(versao==2) return 0;
    st=db_preparar(db,"SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'");
    if(!st) return -1;
    rc=sqlite3_step(st);int vazio=rc==SQLITE_ROW && sqlite3_column_int(st,0)==0;sqlite3_finalize(st);
    if(versao==0 && vazio) return 0;
    fprintf(stderr,"Banco anterior/incompatível: preserve um backup e use um banco novo para o esquema v2. Nenhum dado foi migrado ou apagado.\n");
    return -1;
}
