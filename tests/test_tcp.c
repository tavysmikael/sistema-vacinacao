/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "../src/common/tcp_linhas.h"
#include "teste.h"
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
int main(void)
{
    int fd[2];if(socketpair(AF_UNIX,SOCK_STREAM,0,fd)) return 2;
    ConexaoTcp c;tcp_iniciar(&c,fd[0]);char linha[32];
    CHECAR(write(fd[1],"PEND",4)==4 && tcp_receber(&c)>0,"recebe fragmento TCP");
    CHECAR(tcp_proxima_linha(&c,linha,sizeof linha)==0,"não interpreta mensagem incompleta");
    const char *resto="ENCIAS?\nOK\n";
    CHECAR(write(fd[1],resto,strlen(resto))==(ssize_t)strlen(resto) && tcp_receber(&c)>0,"recebe fim e próxima mensagem no mesmo pacote");
    CHECAR(tcp_proxima_linha(&c,linha,sizeof linha)==1 && !strcmp(linha,"PENDENCIAS?"),"reconstitui a primeira linha");
    CHECAR(tcp_proxima_linha(&c,linha,sizeof linha)==1 && !strcmp(linha,"OK"),"preserva a segunda linha");
    char grande[80];memset(grande,'x',sizeof grande);grande[79]='\n';
    CHECAR(write(fd[1],grande,sizeof grande)==(ssize_t)sizeof grande && tcp_receber(&c)>0,"recebe linha acima do limite do protocolo");
    CHECAR(!tcp_proxima_linha(&c,linha,sizeof linha) && c.fd==-1,"rejeita linha longa e fecha conexão");
    close(fd[1]);return RESUMO_TESTES("test_tcp");
}
