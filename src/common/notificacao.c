/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "notificacao.h"
#include "tcp_linhas.h"
#include <sys/select.h>
#include <stdio.h>
#include <time.h>
int notificacao_entregar(const char *host,int porta,const char *linha,long long id)
{
    int fd=tcp_conectar(host,porta,2);if(fd<0) return -1;
    ConexaoTcp c;tcp_iniciar(&c,fd);int ok=-1;
    if(tcp_enviar_linha(&c,linha)) { tcp_fechar(&c);return -1; }
    time_t fim=time(NULL)+3;
    while(time(NULL)<fim) {
        fd_set f;FD_ZERO(&f);FD_SET(fd,&f);struct timeval tv={1,0};
        int rc=select(fd+1,&f,NULL,NULL,&tv);
        if(rc<0) break;
        if(!rc) continue;
        if(tcp_receber(&c)<=0) break;
        char resposta[128];long long recebido;char extra;
        if(tcp_proxima_linha(&c,resposta,sizeof resposta)) {
            if(sscanf(resposta,"ACK %lld%c",&recebido,&extra)==1 && recebido==id) ok=0;
            break;
        }
    }
    tcp_fechar(&c);return ok;
}
