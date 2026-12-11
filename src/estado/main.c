/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * estado_mg — processo do ESTADO DE MINAS GERAIS.
 *
 *   ./bin/estado_mg [--fed host:porta] [--rpc porta] [--db arquivo]
 *
 * Papéis:
 *   - servidor RPC dos municípios (porta fixa, sem rpcbind)
 *   - cliente TCP da Federação (host/porta configuráveis)
 *   - dono do cadastro de usuários e das pendências
 *
 * Um único select() observa: teclado + sockets do RPC + socket da Federação.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/util.h"
#include "estado_logica.h"
#include "estado_rpc.h"
#include "federacao.h"

static volatile sig_atomic_t g_sair = 0;
static void ao_receber_sinal(int s) { (void)s; g_sair = 1; }

static int g_porta_rpc = RPC_PORTA_ESTADO;

static void mostrar_menu(void)
{
    printf("\n[ESTADO DE MINAS GERAIS]\n");
    printf("RPC: porta %d | Federação: %s (%s) | Período: %d\n", g_porta_rpc,
           fed_conectada() ? "CONECTADA" : "desconectada", fed_descricao(), arm_meta_ler_int("periodo", 1));
    printf("1 - Ver estoque dos municípios\n"
           "2 - Ver pendências\n"
           "3 - Listar usuários\n"
           "6 - Conectar/reconectar à Federação\n"
           "7 - Enviar pendências interestaduais à Federação\n"
           "8 - Fechar período\n"
           "9 - Decodificar ID de 64 bits\n"
           "0 - Sair\n> ");
    fflush(stdout);
}

static void tratar_menu(void)
{
    char linha[64];
    if (!ler_linha(linha, sizeof linha)) { g_sair = 1; return; }
    if (linha[0] == '\0') { mostrar_menu(); return; }

    switch (atoi(linha)) {
    case 1: estado_imprimir_estoques(); break;
    case 2: estado_imprimir_pendencias(); break;
    case 3: estado_listar_usuarios(); break;
    case 6:
        fed_desconectar();
        if (fed_conectar() != 0) printf("Não conectou em %s (federacao_mock está rodando?)\n", fed_descricao());
        break;
    case 7: {
        int n = fed_enviar_pendencias();
        if (n < 0) printf("Federação desconectada.\n");
        else printf("%d pendência(s) interestadual(is) enviada(s).\n", n);
        break;
    }
    case 8: estado_fechar_periodo(NULL); break;
    case 9: {
        printf("ID (decimal ou UF.MUN.PESSOA, ex.: 13.1.1): ");
        fflush(stdout);
        if (ler_linha(linha, sizeof linha)) {
            uint64_t id = id_ler(linha);
            if (id) id_imprimir(id, stdout); else printf("ID inválido.\n");
        }
        break;
    }
    case 0: g_sair = 1; return;
    default: printf("Opção inválida.\n");
    }
    mostrar_menu();
}

static void ler_configuracao(int argc, char **argv, char *db, size_t tam_db)
{
    char valor[128], host[128] = FEDERACAO_HOST_PADRAO;
    int porta_fed = FEDERACAO_PORTA_PADRAO;

    /* 1º arquivo de configuração (opcional), 2º argumentos (têm prioridade) */
    if (conf_ler(ARQUIVO_CONF_ESTADO, "FEDERACAO_HOST", valor, sizeof valor)) snprintf(host, sizeof host, "%s", valor);
    if (conf_ler(ARQUIVO_CONF_ESTADO, "FEDERACAO_PORTA", valor, sizeof valor) && !porta_ler(valor,&porta_fed)) { fprintf(stderr,"Porta federal inválida\n");exit(2); }
    if (conf_ler(ARQUIVO_CONF_ESTADO, "RPC_PORTA", valor, sizeof valor) && !porta_ler(valor,&g_porta_rpc)) { fprintf(stderr,"Porta RPC inválida\n");exit(2); }

    if(argc%2==0) { fprintf(stderr,"Opção sem valor\n");exit(2); }

    for (int i = 1; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--fed") == 0) {
            if (!separar_host_porta(argv[i + 1], host, sizeof host, &porta_fed))
                { fprintf(stderr, "--fed espera host:porta\n");exit(2); }
        } else if (strcmp(argv[i], "--rpc") == 0) {
            if(!porta_ler(argv[i+1],&g_porta_rpc)) { fprintf(stderr,"--rpc exige porta alta válida\n");exit(2); }
        }
        else if (strcmp(argv[i], "--db") == 0) snprintf(db, tam_db, "%s", argv[i + 1]);
        else { fprintf(stderr,"Opção desconhecida: %s\n",argv[i]);exit(2); }
    }
    fed_configurar(host, porta_fed);
}

int main(int argc, char **argv)
{
    char db[256];
    snprintf(db, sizeof db, "%s/estado_mg.db", DIR_DADOS);
    mkdir(DIR_DADOS, 0755);
    ler_configuracao(argc, argv, db, sizeof db);

    signal(SIGPIPE, SIG_IGN);                 /* conexão caída não mata o processo */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = ao_receber_sinal;         /* sem SA_RESTART: select() é interrompido */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    log_iniciar("ESTADO MG", DIR_DADOS "/estado_mg.log");
    if (estado_iniciar(db) != 0) { fprintf(stderr, "Falha ao abrir %s\n", db); return 1; }
    log_msg("Banco: %s | %d municípios", db, NUM_MUNICIPIOS);
    if (estado_rpc_iniciar(g_porta_rpc) != 0) return 1;

    if (fed_conectar() != 0)
        log_msg("Federação %s indisponível; nova tentativa a cada %d s (ou opção 6)",
                fed_descricao(), INTERVALO_RECONEXAO_FED_SEG);
    mostrar_menu();

    while (!g_sair) {
        if(estado_atualizar_periodo()) { fprintf(stderr,"Erro ao renovar período\n");break; }
        fed_informar_periodo();
        fd_set leitura = svc_fdset;           /* sockets que o RPC está usando */
        FD_SET(STDIN_FILENO, &leitura);
        if (fed_conectada()) FD_SET(fed_fd(), &leitura);

        struct timeval tv = { INTERVALO_RECONEXAO_FED_SEG, 0 };
        int n = select(FD_SETSIZE, &leitura, NULL, NULL, &tv);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }
        if (n == 0) {                          /* nada aconteceu: tenta reconectar a Federação */
            if (!fed_conectada()) fed_conectar();
            continue;
        }
        if (FD_ISSET(STDIN_FILENO, &leitura)) {
            FD_CLR(STDIN_FILENO, &leitura);
            tratar_menu();
        }
        if (fed_conectada() && FD_ISSET(fed_fd(), &leitura)) {
            FD_CLR(fed_fd(), &leitura);
            fed_tratar_entrada();
        }
        for (int fd = 0; fd < FD_SETSIZE; fd++)            /* deixa só descritores do RPC */
            if (FD_ISSET(fd, &leitura) && !FD_ISSET(fd, &svc_fdset)) FD_CLR(fd, &leitura);
        svc_getreqset(&leitura);              /* o que sobrou é RPC: despacha as chamadas */
    }

    log_msg("Encerrando Estado.");
    fed_desconectar();
    estado_finalizar();
    log_fechar();
    return 0;
}
