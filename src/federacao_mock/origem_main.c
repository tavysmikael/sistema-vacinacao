/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/* Receptor de outro estado: persiste token, caixa municipal e débito futuro
 * numa transação. Não pretende substituir o estado real de outro grupo. */
#include "../common/tcp_linhas.h"
#include "../common/id64.h"
#include "../common/db_sqlite.h"
#include "../common/util.h"
#include "../common/token.h"
#include "../common/servicos.h"
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
static volatile sig_atomic_t sair=0;
static void sinal(int n) { (void)n;sair=1; }
static int receber(sqlite3 *db,const Token *t,const char *linha)
{
    char identidade[80];
    if(*t->uid) snprintf(identidade,sizeof identidade,"%s",t->uid);
    else snprintf(identidade,sizeof identidade,"%d:%lld",t->uf_atendimento,t->id);
    if(db_exec(db,"BEGIN IMMEDIATE")) return -1;
    sqlite3_stmt *st=db_preparar(db,"INSERT OR IGNORE INTO notificacoes(token,id,uf,municipio,usuario,item,payload) VALUES(?,?,?,?,?,?,?)");
    if(!st) goto erro;
    char usuario[32];snprintf(usuario,sizeof usuario,"%" PRIu64,t->usuario);
    sqlite3_bind_text(st,1,identidade,-1,SQLITE_TRANSIENT);sqlite3_bind_int64(st,2,t->id);
    sqlite3_bind_int(st,3,(int)id_estado(t->usuario));sqlite3_bind_int(st,4,(int)id_mun(t->usuario));
    sqlite3_bind_text(st,5,usuario,-1,SQLITE_TRANSIENT);sqlite3_bind_int(st,6,t->item);sqlite3_bind_text(st,7,linha,-1,SQLITE_TRANSIENT);
    if(db_passo_fim(db,st)) goto erro;
    int novo=sqlite3_changes(db);
    if(novo) {
        st=db_preparar(db,"INSERT INTO caixa_municipal(token,uf,municipio,item) VALUES(?,?,?,?)");
        if(!st) goto erro;
        sqlite3_bind_text(st,1,identidade,-1,SQLITE_TRANSIENT);sqlite3_bind_int(st,2,(int)id_estado(t->usuario));
        sqlite3_bind_int(st,3,(int)id_mun(t->usuario));sqlite3_bind_int(st,4,t->item);
        if(db_passo_fim(db,st)) goto erro;
        st=db_preparar(db,"INSERT INTO debitos(uf,municipio,item,qtd,cota_seguinte) VALUES(?,?,?,1,?-1) ON CONFLICT(uf,municipio,item) DO UPDATE SET qtd=qtd+1,cota_seguinte=MAX(0,cota_seguinte-1)");
        if(!st) goto erro;
        sqlite3_bind_int(st,1,(int)id_estado(t->usuario));sqlite3_bind_int(st,2,(int)id_mun(t->usuario));sqlite3_bind_int(st,3,item_eh_vacina(t->item)?0:ITEM_CONSULTA);
        sqlite3_bind_int(st,4,item_eh_vacina(t->item)?VACINAS_POR_MUNICIPIO:CONSULTAS_POR_PERIODO);
        if(db_passo_fim(db,st)) goto erro;
    } else {
        st=db_preparar(db,"SELECT payload FROM notificacoes WHERE token=?");if(!st) goto erro;
        sqlite3_bind_text(st,1,identidade,-1,SQLITE_TRANSIENT);
        int igual=sqlite3_step(st)==SQLITE_ROW && !strcmp((const char *)sqlite3_column_text(st,0),linha);sqlite3_finalize(st);
        if(!igual) goto erro;
    }
    if(db_exec(db,"COMMIT")) goto erro;
    log_msg("ESTADO %s recebeu #%lld; MUNICÍPIO DE ORIGEM %u notificado; débito futuro %d (token %s, novo=%d)",uf_sigla(id_estado(t->usuario)),t->id,id_mun(t->usuario),t->qtd,identidade,novo);
    return 0;
erro:
    db_exec(db,"ROLLBACK");return -1;
}
int main(int argc,char **argv)
{
    int porta=9200;if(argc>3 || (argc>1 && !porta_ler(argv[1],&porta))) return 2;
    sqlite3 *db=db_abrir(argc>2?argv[2]:"origem_mock.db");if(!db) return 1;
    if(db_validar_versao(db)) return 1;
    if(db_exec(db,"CREATE TABLE IF NOT EXISTS notificacoes(token TEXT PRIMARY KEY,id INTEGER,uf INTEGER,municipio INTEGER,usuario TEXT,item INTEGER,payload TEXT);"
        "CREATE TABLE IF NOT EXISTS caixa_municipal(token TEXT PRIMARY KEY,uf INTEGER,municipio INTEGER,item INTEGER);"
        "CREATE TABLE IF NOT EXISTS debitos(uf INTEGER,municipio INTEGER,item INTEGER,qtd INTEGER,cota_seguinte INTEGER,PRIMARY KEY(uf,municipio,item)); PRAGMA user_version=2;")) return 1;
    signal(SIGPIPE,SIG_IGN);signal(SIGINT,sinal);signal(SIGTERM,sinal);log_iniciar("ORIGEM SIMULADA",NULL);
    int escuta=tcp_escutar(porta);if(escuta<0) return 1;
    while(!sair) {
        fd_set f;FD_ZERO(&f);FD_SET(escuta,&f);struct timeval tv={1,0};
        int rc=select(escuta+1,&f,NULL,NULL,&tv);if(rc<0) { if(errno==EINTR) continue;break; }if(!rc) continue;
        int fd=accept(escuta,NULL,NULL);if(fd<0) continue;
        ConexaoTcp c;tcp_iniciar(&c,fd);
        for(int tent=0;tent<3 && !sair;tent++) {
            FD_ZERO(&f);FD_SET(fd,&f);tv.tv_sec=1;tv.tv_usec=0;
            if(select(fd+1,&f,NULL,NULL,&tv)<=0) continue;
            if(tcp_receber(&c)<=0) break;
            char linha[512];if(!tcp_proxima_linha(&c,linha,sizeof linha)) continue;
            Token t;if(token_ler(linha,&t) || receber(db,&t,linha)) break;
            char resposta[64];snprintf(resposta,sizeof resposta,"ACK %lld",t.id);tcp_enviar_linha(&c,resposta);break;
        }
        tcp_fechar(&c);
    }
    close(escuta);sqlite3_close(db);log_fechar();return 0;
}
