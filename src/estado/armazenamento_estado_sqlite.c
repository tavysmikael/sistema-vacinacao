/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * armazenamento_estado_sqlite.c — implementação SQLite de armazenamento_estado.h.
 * ÚNICO arquivo do Estado que conhece SQL.
 */
#include "armazenamento_estado.h"

#include <stdio.h>
#include <string.h>

#include "../common/db_sqlite.h"
#include "../common/id64.h"
#include "../common/municipios.h"

static sqlite3 *g_db = NULL;

int arm_estado_transacao_iniciar(void) { return db_exec(g_db, "BEGIN IMMEDIATE"); }
int arm_estado_transacao_confirmar(void)
{
    if (db_exec(g_db, "COMMIT") == 0) return 0;
    db_exec(g_db, "ROLLBACK");
    return -1;
}
void arm_estado_transacao_desfazer(void) { db_exec(g_db, "ROLLBACK"); }

static const char *ESQUEMA =
    "CREATE TABLE IF NOT EXISTS usuarios ("
    "  id INTEGER PRIMARY KEY, nome TEXT NOT NULL, uf INTEGER NOT NULL, municipio INTEGER NOT NULL,cpf_base INTEGER UNIQUE NOT NULL CHECK(cpf_base BETWEEN 0 AND 999999999));"
    "CREATE TABLE IF NOT EXISTS municipios ("
    "  codigo INTEGER PRIMARY KEY, influenza INTEGER, febre_amarela INTEGER, covid INTEGER,"
    "  consultas INTEGER, ultima_sync INTEGER);"
    "CREATE TABLE IF NOT EXISTS atendimentos ("
    "  municipio INTEGER, seq INTEGER, usuario_id INTEGER, uf_usuario INTEGER, mun_origem INTEGER,"
    "  item INTEGER, chave TEXT, quando INTEGER, uid TEXT PRIMARY KEY NOT NULL,periodo INTEGER NOT NULL,emergencia INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS pendencias ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT, tipo INTEGER, usuario_id INTEGER, uf_usuario INTEGER,"
    "  mun_origem INTEGER, mun_atendimento INTEGER, item INTEGER, qtd INTEGER,"
    "  status TEXT, periodo INTEGER,token TEXT UNIQUE NOT NULL);"
    "CREATE TABLE IF NOT EXISTS autorizacoes ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT, chave TEXT UNIQUE, usuario_id INTEGER, mun_origem INTEGER,"
    "  mun_destino INTEGER, item INTEGER, status TEXT, criada_em INTEGER);"
    "CREATE TABLE IF NOT EXISTS meta (chave TEXT PRIMARY KEY, valor INTEGER);"
    "CREATE TABLE IF NOT EXISTS lotes (periodo INTEGER PRIMARY KEY, doses INTEGER NOT NULL,consultas INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS compensacoes(id INTEGER PRIMARY KEY,origem INTEGER,destino INTEGER,debito INTEGER,credito INTEGER,restante INTEGER);"
    "CREATE TABLE IF NOT EXISTS creditos_externos(token TEXT PRIMARY KEY,municipio INTEGER,item INTEGER,qtd INTEGER,aplicado INTEGER);"
    "CREATE TABLE IF NOT EXISTS repasses (municipio INTEGER, item INTEGER, total INTEGER NOT NULL DEFAULT 0, ajuste INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(municipio,item));";

int arm_estado_abrir(const char *caminho)
{
    g_db = db_abrir(caminho);
    if (g_db == NULL || db_validar_versao(g_db)) return -1;
    return db_exec(g_db, ESQUEMA) || db_exec(g_db,"PRAGMA user_version=2")?-1:0;
}

void arm_estado_fechar(void)
{
    if (g_db != NULL) sqlite3_close(g_db);
    g_db = NULL;
}

/* ----------------------------- usuários ----------------------------- */

int arm_usuario_inserir(const UsuarioReg *u)
{
    sqlite3_stmt *st = db_preparar(g_db, "INSERT INTO usuarios (id, nome, uf, municipio,cpf_base) VALUES (?,?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)u->id);
    sqlite3_bind_text(st, 2, u->nome, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 3, u->uf);
    sqlite3_bind_int(st, 4, u->municipio);
    sqlite3_bind_int64(st,5,u->cpf_base);
    return db_passo_fim(g_db, st);
}

static void ler_usuario(sqlite3_stmt *st, UsuarioReg *u)
{
    u->id = (uint64_t)sqlite3_column_int64(st, 0);
    db_copiar_texto(st, 1, u->nome, sizeof u->nome);
    u->uf = sqlite3_column_int(st, 2);
    u->municipio = sqlite3_column_int(st, 3);
    u->cpf_base = (uint32_t)sqlite3_column_int64(st,4);
}

int arm_usuario_buscar(uint64_t id, UsuarioReg *u)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT id, nome, uf, municipio,cpf_base FROM usuarios WHERE id = ?");
    if (st == NULL) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)id);
    int achou = 0;
    int rc=sqlite3_step(st);
    if (rc == SQLITE_ROW) { ler_usuario(st, u); achou = 1; }
    else if(rc!=SQLITE_DONE) achou=-1;
    sqlite3_finalize(st);
    return achou;
}

int arm_usuario_contar(void)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT COUNT(*) FROM usuarios");
    if (st == NULL) return -1;
    int n = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int(st, 0) : -1;
    sqlite3_finalize(st);
    return n;
}

int arm_usuario_maior_pessoa(int municipio, uint64_t *maior)
{
    /* a "pessoa" são os bits baixos do ID; lemos os IDs do município e pegamos a maior pessoa */
    sqlite3_stmt *st = db_preparar(g_db, "SELECT id FROM usuarios WHERE municipio = ?");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, municipio);
    *maior = 0;
    int rc;
    while ((rc=sqlite3_step(st)) == SQLITE_ROW) {
        uint64_t pessoa = id_pessoa((uint64_t)sqlite3_column_int64(st, 0));
        if (pessoa > *maior) *maior = pessoa;
    }
    sqlite3_finalize(st);
    return rc==SQLITE_DONE?0:-1;
}

int arm_usuarios_listar(void (*cb)(const UsuarioReg *, void *), void *ctx)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT id, nome, uf, municipio,cpf_base FROM usuarios ORDER BY municipio, id");
    if (st == NULL) return -1;
    UsuarioReg u;
    int rc;
    while ((rc=sqlite3_step(st)) == SQLITE_ROW) { ler_usuario(st, &u); cb(&u, ctx); }
    sqlite3_finalize(st);
    return rc==SQLITE_DONE?0:-1;
}

/* ----------------------------- estoque ------------------------------ */

int arm_mun_estoque_salvar(int municipio, const int e[NUM_ITENS], long long quando)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "INSERT OR REPLACE INTO municipios (codigo, influenza, febre_amarela, covid, consultas, ultima_sync)"
        " VALUES (?,?,?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, municipio);
    sqlite3_bind_int(st, 2, e[ITEM_INFLUENZA]);
    sqlite3_bind_int(st, 3, e[ITEM_FEBRE_AMARELA]);
    sqlite3_bind_int(st, 4, e[ITEM_COVID19]);
    sqlite3_bind_int(st, 5, e[ITEM_CONSULTA]);
    sqlite3_bind_int64(st, 6, quando);
    return db_passo_fim(g_db, st);
}

int arm_mun_estoque_ler(int municipio, int e[NUM_ITENS], long long *ultima_sync)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "SELECT influenza, febre_amarela, covid, consultas, ultima_sync FROM municipios WHERE codigo = ?");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, municipio);
    int achou = 0;
    int rc=sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        e[ITEM_INFLUENZA]     = sqlite3_column_int(st, 0);
        e[ITEM_FEBRE_AMARELA] = sqlite3_column_int(st, 1);
        e[ITEM_COVID19]       = sqlite3_column_int(st, 2);
        e[ITEM_CONSULTA]      = sqlite3_column_int(st, 3);
        if (ultima_sync) *ultima_sync = sqlite3_column_int64(st, 4);
        achou = 1;
    }
    sqlite3_finalize(st);
    return rc==SQLITE_ROW || rc==SQLITE_DONE?achou:-1;
}

/* --------------------------- atendimentos --------------------------- */

int arm_atendimento_inserir(const AtendimentoReg *a)
{
    /* A identidade é aleatória e persistente, não reinicia com uma sequência local.
     * Um mesmo UID com conteúdo diferente é conflito, nunca um ACK de sucesso. */
    sqlite3_stmt *existe = db_preparar(g_db,
        "SELECT municipio,seq,usuario_id,uf_usuario,mun_origem,item,chave,quando,periodo,emergencia FROM atendimentos WHERE uid=?");
    if (!existe) return -1;
    sqlite3_bind_text(existe,1,a->uid,-1,SQLITE_TRANSIENT);
    int rc = sqlite3_step(existe);
    if (rc == SQLITE_ROW) {
        const char *chave=(const char *)sqlite3_column_text(existe,6);
        int igual=sqlite3_column_int(existe,0)==a->municipio && sqlite3_column_int(existe,1)==a->seq &&
            (uint64_t)sqlite3_column_int64(existe,2)==a->usuario_id && sqlite3_column_int(existe,3)==a->uf_usuario &&
            sqlite3_column_int(existe,4)==a->mun_origem && sqlite3_column_int(existe,5)==a->item &&
            chave && !strcmp(chave,a->chave) && sqlite3_column_int64(existe,7)==a->quando && sqlite3_column_int(existe,8)==a->periodo && sqlite3_column_int(existe,9)==a->emergencia;
        sqlite3_finalize(existe);return igual?0:-1;
    }
    sqlite3_finalize(existe);
    if (rc != SQLITE_DONE) return -1;
    sqlite3_stmt *st = db_preparar(g_db,
        "INSERT INTO atendimentos (municipio, seq, usuario_id, uf_usuario, mun_origem, item, chave, quando,uid,periodo,emergencia)"
        " VALUES (?,?,?,?,?,?,?,?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, a->municipio);
    sqlite3_bind_int(st, 2, a->seq);
    sqlite3_bind_int64(st, 3, (sqlite3_int64)a->usuario_id);
    sqlite3_bind_int(st, 4, a->uf_usuario);
    sqlite3_bind_int(st, 5, a->mun_origem);
    sqlite3_bind_int(st, 6, a->item);
    sqlite3_bind_text(st, 7, a->chave, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 8, a->quando);
    sqlite3_bind_text(st,9,a->uid,-1,SQLITE_TRANSIENT);
    sqlite3_bind_int(st,10,a->periodo);sqlite3_bind_int(st,11,a->emergencia);
    if (db_passo_fim(g_db, st) != 0) return -1;
    return sqlite3_changes(g_db) == 1 ? 1 : 0;
}

int arm_atendimento_contar(void)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT COUNT(*) FROM atendimentos");
    if (st == NULL) return -1;
    int n = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int(st, 0) : -1;
    sqlite3_finalize(st);
    return n;
}

/* ---------------------------- pendências ---------------------------- */

int arm_pendencia_inserir(PendenciaReg *p)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "INSERT INTO pendencias (tipo, usuario_id, uf_usuario, mun_origem, mun_atendimento, item, qtd, status, periodo,token)"
        " VALUES (?,?,?,?,?,?,?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, p->tipo);
    sqlite3_bind_int64(st, 2, (sqlite3_int64)p->usuario_id);
    sqlite3_bind_int(st, 3, p->uf_usuario);
    sqlite3_bind_int(st, 4, p->mun_origem);
    sqlite3_bind_int(st, 5, p->mun_atendimento);
    sqlite3_bind_int(st, 6, p->item);
    sqlite3_bind_int(st, 7, p->qtd);
    sqlite3_bind_text(st, 8, p->status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 9, p->periodo);
    sqlite3_bind_text(st,10,p->token,-1,SQLITE_TRANSIENT);
    if (db_passo_fim(g_db, st) != 0) return -1;
    p->id = sqlite3_last_insert_rowid(g_db);
    return 0;
}

int arm_pendencias_listar(int tipo, const char *status, void (*cb)(const PendenciaReg *, void *), void *ctx)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "SELECT id, tipo, usuario_id, uf_usuario, mun_origem, mun_atendimento, item, qtd, status, periodo,token"
        " FROM pendencias WHERE (?1 = 0 OR tipo = ?1) AND (?2 IS NULL OR status = ?2) ORDER BY id");
    if (st == NULL) return -1;
    sqlite3_bind_int(st, 1, tipo);
    if (status) sqlite3_bind_text(st, 2, status, -1, SQLITE_TRANSIENT);
    else        sqlite3_bind_null(st, 2);
    PendenciaReg p;
    int rc;
    while ((rc=sqlite3_step(st)) == SQLITE_ROW) {
        p.id = sqlite3_column_int64(st, 0);
        p.tipo = sqlite3_column_int(st, 1);
        p.usuario_id = (uint64_t)sqlite3_column_int64(st, 2);
        p.uf_usuario = sqlite3_column_int(st, 3);
        p.mun_origem = sqlite3_column_int(st, 4);
        p.mun_atendimento = sqlite3_column_int(st, 5);
        p.item = sqlite3_column_int(st, 6);
        p.qtd = sqlite3_column_int(st, 7);
        db_copiar_texto(st, 8, p.status, sizeof p.status);
        p.periodo = sqlite3_column_int(st, 9);
        db_copiar_texto(st,10,p.token,sizeof p.token);
        cb(&p, ctx);
    }
    sqlite3_finalize(st);
    return rc==SQLITE_DONE?0:-1;
}

int arm_pendencia_mudar_status(long long id, const char *status)
{
    sqlite3_stmt *st = db_preparar(g_db, "UPDATE pendencias SET status = ? WHERE id = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, id);
    if (db_passo_fim(g_db, st) != 0) return -1;
    return sqlite3_changes(g_db) == 1 ? 0 : -1;
}

int arm_pendencias_mudar_em_lote(int tipo, const char *de, const char *para, int periodo)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "UPDATE pendencias SET status = ?, periodo = ? WHERE tipo = ? AND status = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, para, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, periodo);
    sqlite3_bind_int(st, 3, tipo);
    sqlite3_bind_text(st, 4, de, -1, SQLITE_TRANSIENT);
    if (db_passo_fim(g_db, st) != 0) return -1;
    return sqlite3_changes(g_db);
}

/* --------------------------- autorizações --------------------------- */

int arm_autorizacao_criar(AutorizacaoReg *a)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "INSERT INTO autorizacoes (usuario_id, mun_origem, mun_destino, item, status, criada_em)"
        " VALUES (?,?,?,?,?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)a->usuario_id);
    sqlite3_bind_int(st, 2, a->mun_origem);
    sqlite3_bind_int(st, 3, a->mun_destino);
    sqlite3_bind_int(st, 4, a->item);
    sqlite3_bind_text(st, 5, a->status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 6, a->criada_em);
    if (db_passo_fim(g_db, st) != 0) return -1;

    /* chave legível a partir do número sequencial: MG-AUT-000017 */
    a->id = sqlite3_last_insert_rowid(g_db);
    snprintf(a->chave, sizeof a->chave, "MG-AUT-%06lld", a->id);
    st = db_preparar(g_db, "UPDATE autorizacoes SET chave = ? WHERE id = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, a->chave, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, a->id);
    return db_passo_fim(g_db, st);
}

int arm_autorizacao_buscar(const char *chave, AutorizacaoReg *a)
{
    sqlite3_stmt *st = db_preparar(g_db,
        "SELECT id, chave, usuario_id, mun_origem, mun_destino, item, status, criada_em"
        " FROM autorizacoes WHERE chave = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, chave, -1, SQLITE_TRANSIENT);
    int achou = 0;
    if (sqlite3_step(st) == SQLITE_ROW) {
        a->id = sqlite3_column_int64(st, 0);
        db_copiar_texto(st, 1, a->chave, sizeof a->chave);
        a->usuario_id = (uint64_t)sqlite3_column_int64(st, 2);
        a->mun_origem = sqlite3_column_int(st, 3);
        a->mun_destino = sqlite3_column_int(st, 4);
        a->item = sqlite3_column_int(st, 5);
        db_copiar_texto(st, 6, a->status, sizeof a->status);
        a->criada_em = sqlite3_column_int64(st, 7);
        achou = 1;
    }
    sqlite3_finalize(st);
    return achou;
}

int arm_autorizacao_mudar_status(const char *chave, const char *status)
{
    sqlite3_stmt *st = db_preparar(g_db, "UPDATE autorizacoes SET status = ? WHERE chave = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, chave, -1, SQLITE_TRANSIENT);
    return db_passo_fim(g_db, st);
}

int arm_autorizacoes_mudar_em_lote(const char *de, const char *para)
{
    sqlite3_stmt *st = db_preparar(g_db, "UPDATE autorizacoes SET status = ? WHERE status = ?");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, para, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, de, -1, SQLITE_TRANSIENT);
    if (db_passo_fim(g_db, st) != 0) return -1;
    return sqlite3_changes(g_db);
}

/* ------------------------------ meta -------------------------------- */

int arm_meta_ler_int(const char *chave, int padrao)
{
    sqlite3_stmt *st = db_preparar(g_db, "SELECT valor FROM meta WHERE chave = ?");
    if (st == NULL) return padrao;
    sqlite3_bind_text(st, 1, chave, -1, SQLITE_TRANSIENT);
    int v = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int(st, 0) : padrao;
    sqlite3_finalize(st);
    return v;
}

int arm_meta_gravar_int(const char *chave, int valor)
{
    sqlite3_stmt *st = db_preparar(g_db, "INSERT OR REPLACE INTO meta (chave, valor) VALUES (?,?)");
    if (st == NULL) return -1;
    sqlite3_bind_text(st, 1, chave, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, valor);
    return db_passo_fim(g_db, st);
}

int arm_repasse_ler(int municipio, int total[NUM_ITENS])
{
    for(int i=0;i<NUM_ITENS;i++) total[i]=0;
    sqlite3_stmt *st=db_preparar(g_db,"SELECT item,total FROM repasses WHERE municipio=?");
    if(!st) return -1;
    sqlite3_bind_int(st,1,municipio);int rc;
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        int item=sqlite3_column_int(st,0);
        if(item_valido(item)) total[item]=sqlite3_column_int(st,1);
    }
    sqlite3_finalize(st);return rc==SQLITE_DONE?0:-1;
}

int arm_repasse_compensar(int origem,int destino,int item)
{
    int base[NUM_ITENS],debito=item;estoque_inicial(origem,base);
    if(item_eh_vacina(item) && !base[item])
        for(int j=0;j<NUM_ITENS;j++) if(item_eh_vacina(j) && base[j]) { debito=j;break; }
    sqlite3_stmt *st=db_preparar(g_db,"INSERT INTO compensacoes(origem,destino,debito,credito,restante) VALUES(?,?,?,?,1)");
    if(!st) return -1;
    sqlite3_bind_int(st,1,origem);sqlite3_bind_int(st,2,destino);sqlite3_bind_int(st,3,debito);sqlite3_bind_int(st,4,item);
    return db_passo_fim(g_db,st);
}
int arm_pendencia_confirmar(long long id)
{
    if(arm_estado_transacao_iniciar()) return -1;
    sqlite3_stmt *st=db_preparar(g_db,"INSERT OR IGNORE INTO creditos_externos(token,municipio,item,qtd,aplicado) SELECT token,mun_atendimento,item,qtd,0 FROM pendencias WHERE id=? AND tipo=2");
    if(!st) goto erro;
    sqlite3_bind_int64(st,1,id);if(db_passo_fim(g_db,st)) goto erro;
    st=db_preparar(g_db,"UPDATE pendencias SET status='ENVIADA' WHERE id=? AND tipo=2 AND status='ABERTA'");
    if(!st) goto erro;
    sqlite3_bind_int64(st,1,id);if(db_passo_fim(g_db,st)) goto erro;
    return arm_estado_transacao_confirmar();
erro:
    arm_estado_transacao_desfazer();return -1;
}
int arm_repasse_distribuir(int periodo,int doses,int consultas)
{
    if(periodo<1 || doses!=NUM_MUNICIPIOS*VACINAS_POR_MUNICIPIO || consultas!=NUM_MUNICIPIOS*CONSULTAS_POR_PERIODO) return -1;
    if(arm_estado_transacao_iniciar()) return -1;
    sqlite3_stmt *st=db_preparar(g_db,"INSERT OR IGNORE INTO lotes(periodo,doses,consultas) VALUES(?,?,?)");
    if(!st) goto erro;
    sqlite3_bind_int(st,1,periodo);sqlite3_bind_int(st,2,doses);sqlite3_bind_int(st,3,consultas);
    if(db_passo_fim(g_db,st)) goto erro;
    if(!sqlite3_changes(g_db)) { arm_estado_transacao_desfazer();return 0; }
    if(periodo!=arm_meta_ler_int("periodo",1)) goto erro;
    int parcelas[NUM_MUNICIPIOS][NUM_ITENS];
    for(int m=0;m<NUM_MUNICIPIOS;m++) estoque_inicial(m,parcelas[m]);
    /* Transferências pareadas só concedem o que a origem efetivamente cede.
     * Débito excedente permanece na fila; não se cria recurso por truncar saldo. */
    st=db_preparar(g_db,"SELECT id,origem,destino,debito,credito,restante FROM compensacoes WHERE restante>0 ORDER BY id");
    if(!st) goto erro;
    int rc;
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        int o=sqlite3_column_int(st,1),d=sqlite3_column_int(st,2),de=sqlite3_column_int(st,3),cr=sqlite3_column_int(st,4),q=sqlite3_column_int(st,5);
        if(!municipio_valido(o)||!municipio_valido(d)||!item_valido(de)||!item_valido(cr)) { sqlite3_finalize(st);goto erro; }
        if(q>parcelas[o][de]) q=parcelas[o][de];
        parcelas[o][de]-=q;parcelas[d][cr]+=q;
        sqlite3_stmt *up=db_preparar(g_db,"UPDATE compensacoes SET restante=restante-? WHERE id=?");
        if(!up) { sqlite3_finalize(st);goto erro; }
        sqlite3_bind_int(up,1,q);sqlite3_bind_int64(up,2,sqlite3_column_int64(st,0));
        if(db_passo_fim(g_db,up)) { sqlite3_finalize(st);goto erro; }
    }
    sqlite3_finalize(st);if(rc!=SQLITE_DONE) goto erro;
    /* Ressarcimento externo já foi debitado na caixa da origem antes do ACK.
     * Contabiliza-se separado do lote base federal, com token único auditável. */
    st=db_preparar(g_db,"SELECT municipio,item,SUM(qtd) FROM creditos_externos WHERE aplicado=0 GROUP BY municipio,item");
    if(!st) goto erro;
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        int m=sqlite3_column_int(st,0),i=sqlite3_column_int(st,1);
        if(!municipio_valido(m)||!item_valido(i)) { sqlite3_finalize(st);goto erro; }
        parcelas[m][i]+=sqlite3_column_int(st,2);
    }
    sqlite3_finalize(st);if(rc!=SQLITE_DONE) goto erro;
    for(int m=0;m<NUM_MUNICIPIOS;m++) for(int i=0;i<NUM_ITENS;i++) {
        st=db_preparar(g_db,"INSERT INTO repasses(municipio,item,total) VALUES(?,?,?) ON CONFLICT(municipio,item) DO UPDATE SET total=total+excluded.total");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,m);sqlite3_bind_int(st,2,i);sqlite3_bind_int(st,3,parcelas[m][i]);
        if(db_passo_fim(g_db,st)) goto erro;
    }
    if(db_exec(g_db,"UPDATE creditos_externos SET aplicado=1 WHERE aplicado=0")) goto erro;
    return arm_estado_transacao_confirmar()? -1:1;
erro:
    arm_estado_transacao_desfazer();return -1;
}
