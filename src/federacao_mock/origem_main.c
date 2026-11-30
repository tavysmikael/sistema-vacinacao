/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/* Simula o receptor de OUTRO estado e a caixa persistente de seu município.
 * Não representa cadastro federal real, nem comunicação entre municípios. */
#include "../common/tcp_linhas.h"
#include "../common/id64.h"
#include "../common/db_sqlite.h"
#include "../common/util.h"
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t sair=0;
static void sinal(int n) { (void)n;sair=1; }
int main(int argc,char **argv)
{
    int porta=9200;
    if(argc>3 || (argc>1 && !porta_ler(argv[1],&porta))) return 2;
    const char *caminho=argc>2?argv[2]:"origem_mock.db";
    if(porta<=1024 || porta>65535) return 2;
    signal(SIGPIPE,SIG_IGN);signal(SIGINT,sinal);signal(SIGTERM,sinal);
    sqlite3 *db=db_abrir(caminho);if(!db) return 1;
    if(db_exec(db,"CREATE TABLE IF NOT EXISTS notificacoes(id INTEGER PRIMARY KEY,uf INTEGER,municipio INTEGER,usuario TEXT,payload TEXT);"
        "CREATE TABLE IF NOT EXISTS caixa_municipal(id INTEGER PRIMARY KEY,uf INTEGER,municipio INTEGER,usuario TEXT);")) return 1;
    int escuta=tcp_escutar(porta);if(escuta<0) return 1;
    log_iniciar("ORIGEM SIMULADA",NULL);
    while(!sair) {
        fd_set f;FD_ZERO(&f);FD_SET(escuta,&f);struct timeval tv={1,0};
        int rc=select(escuta+1,&f,NULL,NULL,&tv);
        if(rc<0) { if(errno==EINTR) continue;break; }
        if(!rc) continue;
        int fd=accept(escuta,NULL,NULL);if(fd<0) continue;
        ConexaoTcp c;tcp_iniciar(&c,fd);
        /* Limite também para cliente que conecta sem terminar uma linha. */
        for(int tent=0;tent<3 && !sair;tent++) {
            FD_ZERO(&f);FD_SET(fd,&f);tv.tv_sec=1;tv.tv_usec=0;
            if(select(fd+1,&f,NULL,NULL,&tv)<=0) continue;
            if(tcp_receber(&c)<=0) break;
            char linha[512],uf[3],mun_at[64],item[64],extra;long long id;uint64_t usuario;int qtd;
            if(!tcp_proxima_linha(&c,linha,sizeof linha)) continue;
            if(sscanf(linha,"PENDENCIA %lld %2s %" SCNu64 " %63s %63s %d%c",&id,uf,&usuario,mun_at,item,&qtd,&extra)!=6 ||
                strcmp(uf,uf_sigla(id_estado(usuario))) || !id_municipio(usuario) || qtd!=1) break;
            if(db_exec(db,"BEGIN IMMEDIATE")) break;
            sqlite3_stmt *st=db_preparar(db,"INSERT OR IGNORE INTO notificacoes VALUES(?,?,?,?,?)");
            if(!st) { db_exec(db,"ROLLBACK");break; }
            char uid[32];snprintf(uid,sizeof uid,"%" PRIu64,usuario);
            sqlite3_bind_int64(st,1,id);sqlite3_bind_int(st,2,(int)id_estado(usuario));
            sqlite3_bind_int(st,3,(int)id_municipio(usuario));sqlite3_bind_text(st,4,uid,-1,SQLITE_TRANSIENT);
            sqlite3_bind_text(st,5,linha,-1,SQLITE_TRANSIENT);
            if(db_passo_fim(db,st)) { db_exec(db,"ROLLBACK");break; }
            st=db_preparar(db,"SELECT payload FROM notificacoes WHERE id=?");
            if(!st) { db_exec(db,"ROLLBACK");break; }
            sqlite3_bind_int64(st,1,id);
            int igual=sqlite3_step(st)==SQLITE_ROW && !strcmp((const char *)sqlite3_column_text(st,0),linha);
            sqlite3_finalize(st);
            if(!igual || db_exec(db,"INSERT OR IGNORE INTO caixa_municipal SELECT id,uf,municipio,usuario FROM notificacoes")) { db_exec(db,"ROLLBACK");break; }
            if(db_exec(db,"COMMIT")) { db_exec(db,"ROLLBACK");break; }
            log_msg("ESTADO %s recebeu #%lld; MUNICÍPIO DE ORIGEM %u notificado (caixa SQLite)",uf,id,id_municipio(usuario));
            char resposta[64];snprintf(resposta,sizeof resposta,"ACK %lld",id);tcp_enviar_linha(&c,resposta);break;
        }
        tcp_fechar(&c);
    }
    close(escuta);sqlite3_close(db);log_fechar();return 0;
}
