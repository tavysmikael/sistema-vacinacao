/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "log_doses.h"
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv)
{
    if(argc!=3 && argc!=4) { fprintf(stderr,"uso: %s banco_municipal codigo_municipio_0_a_9 [hash_final_esperado]\n",argv[0]);return 2; }
    int mun=-1;char extra;
    if(sscanf(argv[2],"%d%c",&mun,&extra)!=1 || mun<0 || mun>9) return 2;
    sqlite3 *db=NULL;sqlite3_stmt *st=NULL;
    if(sqlite3_open_v2(argv[1],&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) { sqlite3_close(db);return 2; }
    const char *sql="SELECT uid,seq,usuario_id,uf_usuario,mun_origem,item,chave,quando,anterior,hash,periodo,emergencia FROM eventos ORDER BY seq";
    if(sqlite3_prepare_v2(db,sql,-1,&st,NULL)!=SQLITE_OK) { sqlite3_close(db);return 2; }
    char anterior[65]="",hash[65];int n=0,rc,ok=1,ultima=0;
    while((rc=sqlite3_step(st))==SQLITE_ROW) {
        const char *uid=(const char *)sqlite3_column_text(st,0), *chave=(const char *)sqlite3_column_text(st,6);
        const char *prev=(const char *)sqlite3_column_text(st,8), *gravado=(const char *)sqlite3_column_text(st,9);
        int seq=sqlite3_column_int(st,1);
        if(!uid||!chave||!prev||!gravado||seq!=ultima+1||strcmp(prev,anterior)||
            dose_hash(anterior,uid,mun,seq,(uint64_t)sqlite3_column_int64(st,2),sqlite3_column_int(st,3),
                      sqlite3_column_int(st,4),sqlite3_column_int(st,5),chave,sqlite3_column_int64(st,7),sqlite3_column_int(st,10),sqlite3_column_int(st,11),hash)||strcmp(hash,gravado)) {
            fprintf(stderr,"INTEGRIDADE FALHOU no evento #%d\n",seq);ok=0;break;
        }
        snprintf(anterior,sizeof anterior,"%s",hash);ultima=seq;n++;
    }
    if(rc!=SQLITE_DONE) ok=0;
    if(argc==4 && strcmp(anterior,argv[3])) { fprintf(stderr,"INTEGRIDADE FALHOU: âncora externa divergente\n");ok=0; }
    sqlite3_finalize(st);sqlite3_close(db);
    if(ok) printf("INTEGRIDADE OK: %d eventos; âncora %s\n",n,anterior);
    return ok?0:1;
}
