/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "armazenamento_municipio.h"

#include <stdio.h>
#include <string.h>

#include "../common/db_sqlite.h"
#include "../common/log_doses.h"
#include "../common/config.h"
#include "../common/periodo.h"

static sqlite3 *g_db = NULL;
static int g_municipio;

static const char *ESQUEMA =
    "CREATE TABLE IF NOT EXISTS estoque (item INTEGER PRIMARY KEY, quantidade INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS dividas(item INTEGER PRIMARY KEY,qtd INTEGER NOT NULL DEFAULT 0);"
    "CREATE TABLE IF NOT EXISTS recebidos(item INTEGER PRIMARY KEY,total INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS meta(chave TEXT PRIMARY KEY,valor INTEGER NOT NULL);"
    "INSERT OR IGNORE INTO meta VALUES('periodo',1);"
    "CREATE TABLE IF NOT EXISTS usuarios_cache ("
    "  id INTEGER PRIMARY KEY, nome TEXT, uf INTEGER, municipio INTEGER);"
    "CREATE TABLE IF NOT EXISTS eventos ("
    "  seq INTEGER PRIMARY KEY, usuario_id INTEGER, uf_usuario INTEGER, mun_origem INTEGER,"
    "  item INTEGER, chave TEXT, quando INTEGER, status TEXT, uid TEXT UNIQUE NOT NULL,"
    "  anterior TEXT NOT NULL, hash TEXT NOT NULL, periodo INTEGER NOT NULL, emergencia INTEGER NOT NULL);"
    "CREATE UNIQUE INDEX IF NOT EXISTS evento_autorizacao ON eventos(chave) WHERE chave<>'';"
    "CREATE TRIGGER IF NOT EXISTS eventos_sem_delete BEFORE DELETE ON eventos BEGIN SELECT RAISE(ABORT,'evento imutavel'); END;"
    "CREATE TRIGGER IF NOT EXISTS eventos_sem_edicao BEFORE UPDATE OF seq,usuario_id,uf_usuario,mun_origem,item,chave,quando,uid,anterior,hash,periodo,emergencia ON eventos BEGIN SELECT RAISE(ABORT,'evento imutavel'); END;";

int armm_abrir(const char *caminho, int municipio)
{
    g_municipio = municipio;
    g_db = db_abrir(caminho);
    if (g_db == NULL || db_validar_versao(g_db) || db_exec(g_db, ESQUEMA) || db_exec(g_db,"PRAGMA user_version=2")) return -1;

    /* Banco novo? cria o estoque inicial (servicos.c / config.h) */
    int e[NUM_ITENS];
    estoque_inicial(municipio, e);
    memset(e,0,sizeof e); /* estoque nasce do repasse, nunca de uma criação local de doses */
    for (int i = 0; i < NUM_ITENS; i++) {
        sqlite3_stmt *st = db_preparar(g_db, "INSERT OR IGNORE INTO estoque (item, quantidade) VALUES (?,?)");
        if (st == NULL) return -1;
        sqlite3_bind_int(st, 1, i);
        sqlite3_bind_int(st, 2, e[i]);
        if (db_passo_fim(g_db, st) != 0) return -1;
    }
    char sql[180];snprintf(sql,sizeof sql,"INSERT OR IGNORE INTO meta VALUES('inicio',%lld)",saude_agora());
    return db_exec(g_db,sql);
}

void armm_fechar(void)
{
    if (g_db) sqlite3_close(g_db);
    g_db = NULL;
}

int armm_estoque_ler(int estoque[NUM_ITENS])
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT item, quantidade FROM estoque");
    if (st == NULL) return -1;
    for (int i = 0; i < NUM_ITENS; i++) estoque[i] = 0;
    int rc;
    while ((rc=sqlite3_step(st)) == SQLITE_ROW) {
        int item = sqlite3_column_int(st, 0);
        if (item_valido(item)) estoque[item] = sqlite3_column_int(st, 1);
    }
    sqlite3_finalize(st);
    return rc==SQLITE_DONE?0:-1;
}

int armm_registrar_atendimento(EventoLocal *ev)
{
    if(armm_atualizar_periodo()) return -1;
    if (db_exec(g_db, "BEGIN IMMEDIATE") != 0) return -1;
    if(ev->emergencia && !EMERGENCIA_HABILITADA) goto erro;

    sqlite3_stmt *limite=db_preparar(g_db,
        "SELECT COUNT(*) FROM eventos WHERE periodo=(SELECT valor FROM meta WHERE chave='periodo') AND ((?=3 AND item=3) OR (?<>3 AND item<>3))");
    if(!limite) goto erro;
    sqlite3_bind_int(limite,1,ev->item);sqlite3_bind_int(limite,2,ev->item);
    if(sqlite3_step(limite)!=SQLITE_ROW) { sqlite3_finalize(limite);goto erro; }
    int usados=sqlite3_column_int(limite,0);sqlite3_finalize(limite);
    int cota=item_eh_vacina(ev->item)?VACINAS_POR_MUNICIPIO:CONSULTAS_POR_PERIODO;
    if(!ev->emergencia && usados>=cota) { db_exec(g_db,"ROLLBACK");return 1; }

    sqlite3_stmt *identidade = db_preparar(g_db,
        "SELECT lower(hex(randomblob(16))), COALESCE((SELECT MAX(seq) FROM eventos),0)+1,"
        " COALESCE((SELECT hash FROM eventos ORDER BY seq DESC LIMIT 1),''),(SELECT valor FROM meta WHERE chave='periodo')");
    if (!identidade) goto erro;
    if (sqlite3_step(identidade) != SQLITE_ROW) { sqlite3_finalize(identidade); goto erro; }
    db_copiar_texto(identidade,0,ev->uid,sizeof ev->uid);
    ev->seq=sqlite3_column_int(identidade,1);
    db_copiar_texto(identidade,2,ev->anterior,sizeof ev->anterior);
    ev->periodo=sqlite3_column_int(identidade,3);
    sqlite3_finalize(identidade);
    if (dose_hash(ev->anterior,ev->uid,g_municipio,ev->seq,ev->usuario_id,ev->uf_usuario,
                  ev->mun_origem,ev->item,ev->chave,ev->quando,ev->periodo,ev->emergencia,ev->hash)) goto erro;

    /* só diminui se ainda houver estoque */
    sqlite3_stmt *st = db_preparar(g_db,
        "UPDATE estoque SET quantidade = quantidade - 1 WHERE item = ? AND quantidade > 0");
    if (st == NULL) goto erro;
    sqlite3_bind_int(st, 1, ev->item);
    if (db_passo_fim(g_db, st) != 0) goto erro;
    if (sqlite3_changes(g_db) == 0) {
        if(!ev->emergencia) { db_exec(g_db,"ROLLBACK");return 1; }
        st=db_preparar(g_db,"INSERT INTO dividas VALUES(?,1) ON CONFLICT(item) DO UPDATE SET qtd=qtd+1");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,ev->item);if(db_passo_fim(g_db,st)) goto erro;
    }

    st = db_preparar(g_db,
        "INSERT INTO eventos (seq, usuario_id, uf_usuario, mun_origem, item, chave, quando, status,uid,anterior,hash,periodo,emergencia)"
        " VALUES ((SELECT COALESCE(MAX(seq), 0) + 1 FROM eventos), ?,?,?,?,?,?,?,?,?,?,(SELECT valor FROM meta WHERE chave='periodo'),?)");
    if (st == NULL) goto erro;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)ev->usuario_id);
    sqlite3_bind_int(st, 2, ev->uf_usuario);
    sqlite3_bind_int(st, 3, ev->mun_origem);
    sqlite3_bind_int(st, 4, ev->item);
    sqlite3_bind_text(st, 5, ev->chave, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 6, ev->quando);
    sqlite3_bind_text(st, 7, ST_EVT_PENDENTE, -1, SQLITE_STATIC);
    sqlite3_bind_text(st,8,ev->uid,-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,9,ev->anterior,-1,SQLITE_TRANSIENT);
    sqlite3_bind_text(st,10,ev->hash,-1,SQLITE_TRANSIENT);
    sqlite3_bind_int(st,11,ev->emergencia);
    if (db_passo_fim(g_db, st) != 0) goto erro;
    ev->seq = (int)sqlite3_last_insert_rowid(g_db);
    snprintf(ev->status, sizeof ev->status, "%s", ST_EVT_PENDENTE);

    if (db_exec(g_db, "COMMIT") == 0) return 0;
    /* COMMIT pode falhar deixando a transação aberta (por exemplo, disco cheio). */
    goto erro;

erro:
    db_exec(g_db, "ROLLBACK");
    return -1;
}

static long long meta_local(const char *chave,long long padrao)
{
    sqlite3_stmt *st=db_preparar(g_db,"SELECT valor FROM meta WHERE chave=?");
    if(!st) return -1;
    sqlite3_bind_text(st,1,chave,-1,SQLITE_STATIC);int rc=sqlite3_step(st);
    long long n=rc==SQLITE_ROW?sqlite3_column_int64(st,0):rc==SQLITE_DONE?padrao:-1;
    sqlite3_finalize(st);return n;
}
static int meta_salvar(const char *chave,long long n)
{
    sqlite3_stmt *st=db_preparar(g_db,"INSERT OR REPLACE INTO meta VALUES(?,?)");
    if(!st) return -1;
    sqlite3_bind_text(st,1,chave,-1,SQLITE_STATIC);sqlite3_bind_int64(st,2,n);return db_passo_fim(g_db,st);
}
static int avancar_local(int periodo,long long inicio)
{
    long long atual=meta_local("periodo",1);
    if(atual<0) return -1;
    if(periodo>atual && !CONSULTAS_ACUMULAM) {
        /* Vence tanto a sobra entregue quanto o direito virtual não retirado. */
        if(db_exec(g_db,"UPDATE estoque SET quantidade=0 WHERE item=3; INSERT OR REPLACE INTO recebidos SELECT 3,COALESCE((SELECT valor FROM meta WHERE chave='direito_consultas'),0)")) return -1;
    }
    return meta_salvar("periodo",periodo) || meta_salvar("inicio",inicio)?-1:0;
}
int armm_atualizar_periodo(void)
{
    long long inicio=meta_local("inicio",saude_agora()),p=meta_local("periodo",1);
    if(inicio<0 || p<1) return -1;
    long long ciclos=(saude_agora()-inicio)/periodo_duracao();
    if(ciclos<=0) return 0;
    if(ciclos>1000000 || p+ciclos>2147483647LL || db_exec(g_db,"BEGIN IMMEDIATE")) return -1;
    if(avancar_local((int)(p+ciclos),inicio+ciclos*periodo_duracao()) || db_exec(g_db,"COMMIT")) {
        db_exec(g_db,"ROLLBACK");return -1;
    }
    return 0;
}
int armm_receber_repasses(int periodo,long long inicio,const int total[NUM_ITENS])
{
    if(periodo<1 || armm_atualizar_periodo() || db_exec(g_db,"BEGIN IMMEDIATE")) return -1;
    long long atual=meta_local("periodo",1);
    if(atual<0) goto erro;
    if(periodo>=atual && avancar_local(periodo,inicio)) goto erro;
    int e[NUM_ITENS];if(armm_estoque_ler(e)) goto erro;
    for(int item=0;item<NUM_ITENS;item++) {
        sqlite3_stmt *st=db_preparar(g_db,"SELECT COALESCE((SELECT total FROM recebidos WHERE item=?),0),"
            " (SELECT COUNT(*) FROM eventos WHERE periodo=? AND ((?=3 AND item=3) OR (?<>3 AND item<>3))),"
            " COALESCE((SELECT qtd FROM dividas WHERE item=?),0)");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,item);sqlite3_bind_int(st,2,(int)meta_local("periodo",1));
        sqlite3_bind_int(st,3,item);sqlite3_bind_int(st,4,item);sqlite3_bind_int(st,5,item);
        if(sqlite3_step(st)!=SQLITE_ROW) { sqlite3_finalize(st);goto erro; }
        int recebido=sqlite3_column_int(st,0),usados=sqlite3_column_int(st,1),divida=sqlite3_column_int(st,2);sqlite3_finalize(st);
        if(total[item]<recebido) goto erro;
        int disponivel=item_eh_vacina(item)?estoque_total_vacinas(e):e[ITEM_CONSULTA];
        int cota=item_eh_vacina(item)?VACINAS_POR_MUNICIPIO:CONSULTAS_POR_PERIODO;
        int espaco=cota-usados-disponivel;if(espaco<0) espaco=0;
        if(item==ITEM_CONSULTA && CONSULTAS_ACUMULAM) espaco=2147483647-e[item];
        int qtd=total[item]-recebido,pagar=qtd<divida?qtd:divida;
        qtd-=pagar;
        if(qtd>espaco) qtd=espaco;
        if(item==ITEM_CONSULTA && periodo<atual && !CONSULTAS_ACUMULAM) { qtd=0;pagar=0;recebido=total[item]; }
        e[item]+=qtd;
        st=db_preparar(g_db,"UPDATE estoque SET quantidade=? WHERE item=?");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,e[item]);sqlite3_bind_int(st,2,item);
        if(db_passo_fim(g_db,st)) goto erro;
        st=db_preparar(g_db,"INSERT OR REPLACE INTO recebidos(item,total) VALUES(?,?)");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,item);sqlite3_bind_int(st,2,recebido+qtd+pagar);
        if(db_passo_fim(g_db,st)) goto erro;
        st=db_preparar(g_db,"UPDATE dividas SET qtd=qtd-? WHERE item=?");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,pagar);sqlite3_bind_int(st,2,item);
        if(db_passo_fim(g_db,st)) goto erro;
    }
    if(meta_salvar("direito_consultas",total[ITEM_CONSULTA])) goto erro;
    if(!db_exec(g_db,"COMMIT")) return 0;
erro:
    db_exec(g_db,"ROLLBACK");return -1;
}

int armm_cache_salvar(const UsuarioCache *u)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "INSERT OR REPLACE INTO usuarios_cache (id, nome, uf, municipio) VALUES (?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)u->id);
    sqlite3_bind_text(st, 2, u->nome, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 3, u->uf);
    sqlite3_bind_int(st, 4, u->municipio);
    return db_passo_fim(g_db, st);
}

int armm_cache_buscar(uint64_t id, UsuarioCache *u)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT id, nome, uf, municipio FROM usuarios_cache WHERE id = ?");
    if (st == NULL) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)id);
    int achou = 0;
    int rc=sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        u->id = (uint64_t)sqlite3_column_int64(st, 0);
        db_copiar_texto(st, 1, u->nome, sizeof u->nome);
        u->uf = sqlite3_column_int(st, 2);
        u->municipio = sqlite3_column_int(st, 3);
        achou = 1;
    }
    sqlite3_finalize(st);
    return rc==SQLITE_ROW || rc==SQLITE_DONE?achou:-1;
}

static void ler_evento(sqlite3_stmt *st, EventoLocal *e)
{
    e->seq = sqlite3_column_int(st, 0);
    e->usuario_id = (uint64_t)sqlite3_column_int64(st, 1);
    e->uf_usuario = sqlite3_column_int(st, 2);
    e->mun_origem = sqlite3_column_int(st, 3);
    e->item = sqlite3_column_int(st, 4);
    db_copiar_texto(st, 5, e->chave, sizeof e->chave);
    e->quando = sqlite3_column_int64(st, 6);
    db_copiar_texto(st, 7, e->status, sizeof e->status);
    db_copiar_texto(st, 8, e->uid, sizeof e->uid);
    db_copiar_texto(st, 9, e->anterior, sizeof e->anterior);
    db_copiar_texto(st, 10, e->hash, sizeof e->hash);
    e->periodo=sqlite3_column_int(st,11);e->emergencia=sqlite3_column_int(st,12);
}

#define COLUNAS_EVENTO "seq, usuario_id, uf_usuario, mun_origem, item, chave, quando, status,uid,anterior,hash,periodo,emergencia"

int armm_eventos_pendentes(EventoLocal *v, int max)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "SELECT " COLUNAS_EVENTO " FROM eventos WHERE status = ? ORDER BY seq LIMIT ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, ST_EVT_PENDENTE, -1, SQLITE_STATIC);
    sqlite3_bind_int(st, 2, max);
    int n = 0,rc=SQLITE_DONE;
    while (n < max && (rc=sqlite3_step(st)) == SQLITE_ROW) ler_evento(st, &v[n++]);
    sqlite3_finalize(st);
    return rc==SQLITE_DONE || n==max?n:-1;
}

int armm_eventos_contar_pendentes(void)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT COUNT(*) FROM eventos WHERE status = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, ST_EVT_PENDENTE, -1, SQLITE_STATIC);
    int n = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int(st, 0) : -1;
    sqlite3_finalize(st);
    return n;
}

int armm_evento_marcar_sincronizado(int seq)
{
    sqlite3_stmt *st = db_preparar(g_db, "UPDATE eventos SET status = ? WHERE seq = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, ST_EVT_SINCRONIZADO, -1, SQLITE_STATIC);
    sqlite3_bind_int(st, 2, seq);
    return db_passo_fim(g_db, st);
}

int armm_evento_esta_sincronizado(int seq)
{
    sqlite3_stmt *st=db_preparar(g_db,"SELECT status=? FROM eventos WHERE seq=?");
    if(!st) return -1;
    sqlite3_bind_text(st,1,ST_EVT_SINCRONIZADO,-1,SQLITE_STATIC);sqlite3_bind_int(st,2,seq);
    int rc=sqlite3_step(st),res=0;
    if(rc==SQLITE_ROW) res=sqlite3_column_int(st,0);
    else if(rc!=SQLITE_DONE) res=-1;
    sqlite3_finalize(st);return res;
}

int armm_eventos_listar(void (*cb)(const EventoLocal *, void *), void *ctx)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT " COLUNAS_EVENTO " FROM eventos ORDER BY seq");
    if (st == NULL) return -1;
    EventoLocal e;
    int rc;
    while ((rc=sqlite3_step(st)) == SQLITE_ROW) { ler_evento(st, &e); cb(&e, ctx); }
    sqlite3_finalize(st);
    return rc==SQLITE_DONE?0:-1;
}
