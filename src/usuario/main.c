/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * usuario — cliente de terminal da pessoa. Fala com o município por IPC (FIFO).
 *
 *   ./bin/usuario uberaba [ID]          ex.: ./bin/usuario uberaba 13.1.1
 *
 * Para cada pedido:
 *   1. escreve um PedidoIpc na FIFO do município (DIR_FIFOS/<municipio>.req)
 *   2. espera a RespostaIpc na sua FIFO particular (DIR_FIFOS/resp_<pid>.fifo)
 */
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/ipc_msgs.h"
#include "../common/municipios.h"
#include "../common/servicos.h"
#include "../common/util.h"

#define ESPERA_RESPOSTA_SEG 20

static char g_fifo_resp[IPC_MAX_CAMINHO];
static int  g_fd_resp = -1;
static int  g_mun;                  /* município onde o usuário está agora */
static uint64_t g_id = 0;
static char g_chave[IPC_MAX_CHAVE] = "";   /* última autorização recebida */
static int  g_destino = -1;
static int  g_item_autorizado = -1;

static void limpar(void)
{
    if (g_fd_resp >= 0) close(g_fd_resp);
    unlink(g_fifo_resp);
}

static void ao_sinal(int s) { (void)s; limpar(); _exit(0); }

static int criar_fifo_resposta(void)
{
    mkdir(DIR_FIFOS, 0777);
    snprintf(g_fifo_resp, sizeof g_fifo_resp, "%s/resp_%d.fifo", DIR_FIFOS, (int)getpid());
    unlink(g_fifo_resp);
    if (mkfifo(g_fifo_resp, 0666) < 0) { perror("mkfifo resposta"); return -1; }
    /* O_RDWR: a FIFO fica aberta durante toda a execução; o município pode
     * escrever a qualquer momento e read() não recebe EOF falso. */
    g_fd_resp = open(g_fifo_resp, O_RDWR);
    if (g_fd_resp < 0) { perror("open FIFO resposta"); return -1; }
    return 0;
}

/* Envia o pedido e espera a resposta. 0 = ok. */
static int enviar(PedidoIpc *p, RespostaIpc *r)
{
    char fifo_mun[IPC_MAX_CAMINHO];
    snprintf(fifo_mun, sizeof fifo_mun, "%s/%s.req", DIR_FIFOS, municipio_chave(g_mun));
    snprintf(p->fifo_resposta, sizeof p->fifo_resposta, "%s", g_fifo_resp);

    int fd = open(fifo_mun, O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        printf("Município %s não está rodando (FIFO %s não existe).\n", municipio_nome(g_mun), fifo_mun);
        return -1;
    }
    ssize_t n = write(fd, p, sizeof *p);         /* < PIPE_BUF: escrita atômica */
    close(fd);
    if (n != (ssize_t)sizeof *p) { perror("write"); return -1; }
    printf("[IPC -> %s] pedido enviado, aguardando...\n", municipio_nome(g_mun));
    fflush(stdout);

    fd_set f;
    FD_ZERO(&f);
    FD_SET(g_fd_resp, &f);
    struct timeval tv = { ESPERA_RESPOSTA_SEG, 0 };
    if (select(g_fd_resp + 1, &f, NULL, NULL, &tv) <= 0) { printf("Sem resposta do município.\n"); return -1; }
    if (read(g_fd_resp, r, sizeof *r) != (ssize_t)sizeof *r) { printf("Resposta incompleta.\n"); return -1; }
    r->texto[IPC_MAX_TEXTO - 1] = '\0';
    printf("[IPC <- %s]\n%s\n", municipio_nome(g_mun), r->texto);
    return 0;
}

static int escolher_municipio(void)
{
    char linha[64];
    printf("Município (");
    for (int m = 0; m < NUM_MUNICIPIOS; m++) printf("%s%s", m ? ", " : "", municipio_chave(m));
    printf("): ");
    fflush(stdout);
    if (!ler_linha(linha, sizeof linha)) return MUN_INVALIDO;
    return municipio_por_chave(linha);
}

static void mostrar_menu(void)
{
    char curto[32] = "(não informado)";
    if (g_id) id_formatar_curto(g_id, curto, sizeof curto);
    printf("\n[USUÁRIO] em %s | ID: %s\n", municipio_nome(g_mun), curto);
    printf("1 - Informar meu ID\n"
           "2 - Pedir vacina\n"
           "3 - Pedir consulta\n");
    if (g_chave[0])
        printf("4 - Ir para %s com autorização %s\n", municipio_nome(g_destino), g_chave);
    else
        printf("4 - Ir a outro município com autorização\n");
    printf("5 - Meus dados\n"
           "6 - Cadastrar-me\n"
           "7 - Ver estoque do município\n"
           "8 - Mudar de município (viajar)\n"
           "9 - Atendimento emergencial\n"
           "0 - Sair\n> ");
    fflush(stdout);
}

static int precisa_id(void)
{
    if (g_id == 0) printf("Informe seu ID primeiro (opção 1).\n");
    return g_id != 0;
}

int main(int argc, char **argv)
{
    if (argc < 2 || (g_mun = municipio_por_chave(argv[1])) == MUN_INVALIDO) {
        fprintf(stderr, "uso: %s <municipio> [ID]   ex.: %s uberaba 13.1.1\n", argv[0], argv[0]);
        return 1;
    }
    if (argc >= 3) g_id = id_ler(argv[2]);
    signal(SIGINT, ao_sinal);
    signal(SIGTERM, ao_sinal);
    signal(SIGPIPE, SIG_IGN);
    if (criar_fifo_resposta() != 0) return 1;

    char linha[128];
    PedidoIpc p;
    RespostaIpc r;
    for (;;) {
        mostrar_menu();
        if (!ler_linha(linha, sizeof linha)) break;
        int op = atoi(linha);
        if (linha[0] == '\0') continue;
        if (op == 0) break;
        memset(&p, 0, sizeof p);
        p.usuario_id = g_id;

        switch (op) {
        case 9: {
            int item;
            if(!precisa_id()) break;
            if(!ler_int("Emergência: 0=Influenza 1=Febre Amarela 2=COVID19 3=Consulta\n> ",&item) || !item_valido(item)) break;
            p.operacao=OP_EMERGENCIA;p.item=item;enviar(&p,&r);break;
        }
        case 1:
            printf("ID (decimal ou UF.MUN.PESSOA, ex.: 13.1.1): ");
            fflush(stdout);
            if (ler_linha(linha, sizeof linha) && (g_id = id_ler(linha)) != 0) id_imprimir(g_id, stdout);
            else printf("ID inválido.\n");
            break;
        case 2: {
            int t;
            if (!precisa_id()) break;
            printf("Vacina contra: 0=Influenza 1=Febre Amarela 2=COVID-19\n");
            if (!ler_int("> ", &t) || t < 0 || t > 2) { printf("Opção inválida.\n"); break; }
            p.operacao = OP_ATENDER;
            p.item = t;
            if (enviar(&p, &r) == 0 && r.status == IPC_ENCAMINHADO) {
                snprintf(g_chave, sizeof g_chave, "%s", r.chave);
                g_destino = r.destino;
                g_item_autorizado = t;
            }
            break;
        }
        case 3:
            if (!precisa_id()) break;
            p.operacao = OP_ATENDER;
            p.item = ITEM_CONSULTA;
            if (enviar(&p, &r) == 0 && r.status == IPC_ENCAMINHADO) {
                snprintf(g_chave, sizeof g_chave, "%s", r.chave);
                g_destino = r.destino;
                g_item_autorizado = ITEM_CONSULTA;
            }
            break;
        case 4: {
            if (!precisa_id()) break;
            p.operacao = OP_ATENDER_AUTORIZACAO;
            if (g_chave[0]) {
                g_mun = g_destino;                 /* o usuário "viaja" até o destino */
                snprintf(p.chave, sizeof p.chave, "%s", g_chave);
                p.item = g_item_autorizado;
            } else {
                int m = escolher_municipio();
                int t;
                if (m == MUN_INVALIDO) { printf("Município inválido.\n"); break; }
                printf("Chave da autorização: ");
                fflush(stdout);
                if (!ler_linha(p.chave, sizeof p.chave) || !p.chave[0]) break;
                printf("Serviço: 0=Influenza 1=Febre Amarela 2=COVID-19 3=Consulta\n");
                if (!ler_int("> ", &t) || !item_valido(t)) break;
                p.item = t;
                g_mun = m;
            }
            printf("Viajando para %s...\n", municipio_nome(g_mun));
            if (enviar(&p, &r) == 0 && r.status == IPC_OK) g_chave[0] = '\0';
            break;
        }
        case 5:
            if (!precisa_id()) break;
            p.operacao = OP_MEUS_DADOS;
            enviar(&p, &r);
            break;
        case 6:
            printf("Seu nome: ");
            fflush(stdout);
            if (!ler_linha(p.nome, sizeof p.nome) || !p.nome[0]) break;
            {
                int base;
                if(!ler_int("CPF base (9 dígitos, sem verificadores): ",&base) || base<0 || base>999999999) {
                    printf("CPF base inválido.\n");break;
                }
                p.cpf_base=(uint32_t)base;
            }
            p.operacao = OP_CADASTRAR;
            if (enviar(&p, &r) == 0 && r.status == IPC_OK) g_id = r.usuario_id;
            break;
        case 7:
            p.operacao = OP_ESTOQUE;
            enviar(&p, &r);
            break;
        case 8: {
            int m = escolher_municipio();
            if (m == MUN_INVALIDO) printf("Município inválido.\n"); else g_mun = m;
            break;
        }
        default:
            printf("Opção inválida.\n");
        }
    }
    limpar();
    return 0;
}
