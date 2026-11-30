/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "tcp_linhas.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

void tcp_iniciar(ConexaoTcp *c, int fd)
{
    c->fd = fd;
    c->len = 0;
}

int tcp_conectar(const char *host, int porta, int timeout_seg)
{
    struct addrinfo dicas, *res = NULL;
    char porta_txt[16];
    memset(&dicas, 0, sizeof dicas);
    dicas.ai_family = AF_INET;
    dicas.ai_socktype = SOCK_STREAM;
    snprintf(porta_txt, sizeof porta_txt, "%d", porta);
    int rc = getaddrinfo(host, porta_txt, &dicas, &res);
    if (rc != 0) { fprintf(stderr, "getaddrinfo(%s): %s\n", host, gai_strerror(rc)); return -1; }

    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) { perror("socket"); freeaddrinfo(res); return -1; }

    /* connect não bloqueante + select: não trava o Estado se a Federação não responder */
    int flags = fcntl(fd, F_GETFL, 0);
    if(flags<0 || fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) { close(fd);freeaddrinfo(res);return -1; }
    rc = connect(fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if (rc < 0 && errno != EINPROGRESS) { close(fd); return -1; }
    if (rc < 0) {
        fd_set escrita;
        FD_ZERO(&escrita);
        FD_SET(fd, &escrita);
        struct timeval tv = { timeout_seg, 0 };
        if (select(fd + 1, NULL, &escrita, NULL, &tv) <= 0) { close(fd); return -1; }
        int erro = 0;
        socklen_t n = sizeof erro;
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &erro, &n) < 0 || erro != 0) { close(fd); return -1; }
    }
    if(fcntl(fd,F_SETFL,flags)<0) { close(fd);return -1; }
    struct timeval limite={timeout_seg,0};
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limite,sizeof limite);
    return fd;
}

int tcp_escutar(int porta)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); return -1; }
    int sim = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &sim, sizeof sim);
    struct timeval limite={3,0};
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limite,sizeof limite);
    struct sockaddr_in end;
    memset(&end, 0, sizeof end);
    end.sin_family = AF_INET;
    end.sin_addr.s_addr = htonl(INADDR_ANY);
    end.sin_port = htons((uint16_t)porta);
    if (bind(fd, (struct sockaddr *)&end, sizeof end) < 0) { perror("bind"); close(fd); return -1; }
    if (listen(fd, 4) < 0) { perror("listen"); close(fd); return -1; }
    return fd;
}

int tcp_enviar_linha(ConexaoTcp *c, const char *linha)
{
    char msg[TCP_MAX_BUFFER];
    int n = snprintf(msg, sizeof msg, "%s\n", linha);
    if (n < 0 || (size_t)n >= sizeof msg || c->fd < 0) return -1;
    size_t enviado = 0;
    while (enviado < (size_t)n) {                 /* send pode enviar só parte */
        ssize_t k = send(c->fd, msg + enviado, (size_t)n - enviado, 0);
        if (k < 0) { if (errno == EINTR) continue; return -1; }
        if (k == 0) return -1;
        enviado += (size_t)k;
    }
    return 0;
}

int tcp_receber(ConexaoTcp *c)
{
    /* Rejeita o quadro inteiro: interpretar seu sufixo como comando seria perigoso. */
    if (c->len >= sizeof c->buf - 1) return -1;
    ssize_t k = recv(c->fd, c->buf + c->len, sizeof c->buf - 1 - c->len, 0);
    if (k < 0) return errno == EINTR ? 1 : -1;
    c->len += (size_t)k;
    return (int)k;
}

int tcp_proxima_linha(ConexaoTcp *c, char *linha, size_t tam)
{
    char *fim = memchr(c->buf, '\n', c->len);
    if (fim == NULL) return 0;
    size_t n = (size_t)(fim - c->buf);
    if (tam == 0 || n >= tam || memchr(c->buf,'\0',n)) { tcp_fechar(c); return 0; }
    size_t copiar = n < tam - 1 ? n : tam - 1;
    memcpy(linha, c->buf, copiar);
    linha[copiar] = '\0';
    if (copiar > 0 && linha[copiar - 1] == '\r') linha[copiar - 1] = '\0';
    memmove(c->buf, fim + 1, c->len - n - 1);
    c->len -= n + 1;
    return 1;
}

void tcp_fechar(ConexaoTcp *c)
{
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
    c->len = 0;
}
