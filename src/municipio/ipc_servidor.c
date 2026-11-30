/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "ipc_servidor.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/config.h"

static char g_caminho[IPC_MAX_CAMINHO] = "";
static int g_fd = -1;
static int g_lock = -1;

int ipc_criar(const char *chave_municipio)
{
    mkdir(DIR_FIFOS, 0700);
    char lock[160];snprintf(lock,sizeof lock,"%s/%s.lock",DIR_FIFOS,chave_municipio);
    g_lock=open(lock,O_RDWR|O_CREAT|O_NOFOLLOW,0600);
    if(g_lock<0) return -1;
    struct flock trava;memset(&trava,0,sizeof trava);trava.l_type=F_WRLCK;trava.l_whence=SEEK_SET;
    if(fcntl(g_lock,F_SETLK,&trava)<0) { fprintf(stderr,"Município já está em execução.\n");close(g_lock);g_lock=-1;return -1; }
    snprintf(g_caminho, sizeof g_caminho, "%s/%s.req", DIR_FIFOS, chave_municipio);
    unlink(g_caminho);                                  /* remove FIFO velha de execução anterior */
    if (mkfifo(g_caminho, 0666) < 0) { perror("mkfifo"); return -1; }

    /* O_RDWR: o próprio município também é "escritor", então read() nunca
     * devolve EOF quando o último usuário fecha a FIFO. */
    g_fd = open(g_caminho, O_RDWR);
    if (g_fd < 0) { perror("open FIFO de pedidos"); return -1; }
    return g_fd;
}

int ipc_ler_pedido(int fd, PedidoIpc *p)
{
    static unsigned char bytes[sizeof(PedidoIpc)];static size_t usados=0;
    /* PIPE_BUF protege a escrita de interleaving, não garante tamanho da leitura. */
    ssize_t n = read(fd, bytes+usados, sizeof bytes-usados);
    if(n>0) usados+=(size_t)n;
    if (usados != sizeof bytes) {
        if (n < 0 && errno != EINTR) perror("read FIFO");
        return 0;
    }
    memcpy(p,bytes,sizeof *p);usados=0;
    p->fifo_resposta[IPC_MAX_CAMINHO - 1] = '\0';
    p->chave[IPC_MAX_CHAVE - 1] = '\0';
    p->nome[IPC_MAX_NOME - 1] = '\0';
    return 1;
}

int ipc_responder(const PedidoIpc *p, const RespostaIpc *r)
{
    /* O usuário já mantém a FIFO de resposta aberta; O_NONBLOCK evita travar
     * o município se o usuário tiver ido embora (aí open falha com ENXIO). */
    char prefixo[IPC_MAX_CAMINHO];snprintf(prefixo,sizeof prefixo,"%s/resp_",DIR_FIFOS);
    struct stat antes,depois;
    if(strncmp(p->fifo_resposta,prefixo,strlen(prefixo)) || strstr(p->fifo_resposta,"..") ||
        lstat(p->fifo_resposta,&antes) || !S_ISFIFO(antes.st_mode) || antes.st_uid!=geteuid()) return -1;
    int fd = open(p->fifo_resposta, O_WRONLY | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) { perror("open FIFO de resposta"); return -1; }
    if(fstat(fd,&depois) || !S_ISFIFO(depois.st_mode) || antes.st_ino!=depois.st_ino || antes.st_dev!=depois.st_dev) { close(fd);return -1; }
    ssize_t n = write(fd, r, sizeof *r);
    close(fd);
    return n == (ssize_t)sizeof *r ? 0 : -1;
}

void ipc_remover(void)
{
    if (g_fd >= 0) close(g_fd);
    if (g_caminho[0]) unlink(g_caminho);
    g_fd = -1;
    if(g_lock>=0) close(g_lock);
    g_lock=-1;
}
