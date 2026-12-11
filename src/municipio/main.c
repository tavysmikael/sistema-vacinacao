/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * municipio — processo de UM município.
 *
 *   ./bin/municipio uberaba [--estado host:porta]
 *
 * Papéis:
 *   - servidor IPC (FIFO) dos usuários locais
 *   - cliente RPC do Estado
 *   - banco local próprio (data/<municipio>.db) => funciona OFFLINE
 *
 * Um único select() observa: teclado + FIFO de pedidos + relógio (sincroniza a cada 5 s).
 */
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/util.h"
#include "armazenamento_municipio.h"
#include "atendimento.h"
#include "cliente_estado.h"
#include "ipc_servidor.h"

static volatile sig_atomic_t g_sair = 0;
static void ao_receber_sinal(int s) { (void)s; g_sair = 1; }

static int g_mun;

static void mostrar_menu(void)
{
    int e[NUM_ITENS], ini[NUM_ITENS];
    armm_estoque_ler(e);
    estoque_inicial(g_mun, ini);
    char titulo[64];
    snprintf(titulo, sizeof titulo, "%s", municipio_nome(g_mun));
    for (char *c = titulo; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');

    printf("\n[MUNICÍPIO DE %s]\n", titulo);
    printf("Estado: %s\n", ce_queda_simulada() ? "OFFLINE (queda simulada)" : ce_online() ? "ONLINE" : "OFFLINE");
    printf("Vacinas disponíveis: %d / %d  (Influenza %d, Febre Amarela %d, COVID-19 %d)\n",
           estoque_total_vacinas(e), estoque_total_vacinas(ini), e[ITEM_INFLUENZA], e[ITEM_FEBRE_AMARELA], e[ITEM_COVID19]);
    printf("Consultas disponíveis: %d / %d\n", e[ITEM_CONSULTA], ini[ITEM_CONSULTA]);
    printf("Pendências de sincronização: %d\n", armm_eventos_contar_pendentes());
    printf("1 - Atender usuário\n"
           "2 - Consultar usuário\n"
           "3 - Consultar estoque\n"
           "4 - Solicitar outro município\n"
           "5 - Ver pendências (eventos)\n"
           "6 - Sincronizar\n"
           "7 - Simular queda / volta da conexão com o Estado\n"
           "0 - Sair\n> ");
    fflush(stdout);
}

static uint64_t perguntar_id(void)
{
    char linha[64];
    printf("ID do usuário (ex.: 13.%d.1): ", municipio_para_codigo(g_mun));
    fflush(stdout);
    if (!ler_linha(linha, sizeof linha)) return 0;
    return id_ler(linha);
}

static int perguntar_item(void)
{
    int item;
    printf("Serviço: ");
    for (int i = 0; i < NUM_ITENS; i++) printf("%d=%s  ", i, item_nome(i));
    if (!ler_int("\n> ", &item) || !item_valido(item)) return -1;
    return item;
}

static void imprimir_evento(const EventoLocal *e, void *ctx)
{
    (void)ctx;
    char curto[32];
    id_formatar_curto(e->usuario_id, curto, sizeof curto);
    printf("  #%-3d usuário %-10s %-22s %-15s %s\n", e->seq, curto, item_nome(e->item),
           e->chave[0] ? e->chave : "(local)", e->status);
}

static void mostrar_resposta(const RespostaIpc *r)
{
    printf("\n%s\n", r->texto);
}

static void tratar_menu(void)
{
    char linha[64];
    RespostaIpc r;
    PedidoIpc p;
    if (!ler_linha(linha, sizeof linha)) { g_sair = 1; return; }
    if (linha[0] == '\0') { mostrar_menu(); return; }
    memset(&p, 0, sizeof p);

    switch (atoi(linha)) {
    case 1:
        p.operacao = OP_ATENDER;
        if ((p.usuario_id = perguntar_id()) == 0) { printf("ID inválido.\n"); break; }
        if ((p.item = perguntar_item()) < 0) { printf("Serviço inválido.\n"); break; }
        printf("Autorização de encaminhamento (Enter se não tiver): ");
        fflush(stdout);
        if (ler_linha(p.chave, sizeof p.chave) && p.chave[0]) p.operacao = OP_ATENDER_AUTORIZACAO;
        atendimento_processar(&p, &r);
        mostrar_resposta(&r);
        break;
    case 2:
        p.operacao = OP_MEUS_DADOS;
        if ((p.usuario_id = perguntar_id()) == 0) { printf("ID inválido.\n"); break; }
        atendimento_processar(&p, &r);
        mostrar_resposta(&r);
        break;
    case 3:
        p.operacao = OP_ESTOQUE;
        atendimento_processar(&p, &r);
        mostrar_resposta(&r);
        break;
    case 4: {
        uint64_t id = perguntar_id();
        int item = perguntar_item();
        if (id == 0 || item < 0) { printf("Dados inválidos.\n"); break; }
        atendimento_solicitar_outro(id, item, &r);
        mostrar_resposta(&r);
        break;
    }
    case 5:
        printf("\nEventos de atendimento deste município:\n");
        armm_eventos_listar(imprimir_evento, NULL);
        break;
    case 6: {
        int n = ce_sincronizar();
        if (n == CE_OFFLINE) printf("Estado OFFLINE: %d evento(s) continuam pendentes.\n", armm_eventos_contar_pendentes());
        else printf("Sincronizado: %d evento(s) confirmados.\n", n);
        break;
    }
    case 7:
        ce_simular_queda(!ce_queda_simulada());
        break;
    case 0: g_sair = 1; return;
    default: printf("Opção inválida.\n");
    }
    mostrar_menu();
}

static void tratar_fifo(int fd)
{
    PedidoIpc p;
    RespostaIpc r;
    if (!ipc_ler_pedido(fd, &p)) return;

    char curto[32];
    id_formatar_curto(p.usuario_id, curto, sizeof curto);
    static const char *OPS[] = { "?", "ATENDER", "ATENDER_COM_AUTORIZACAO", "MEUS_DADOS", "CADASTRAR", "ESTOQUE" };
    const char *op = (p.operacao >= 1 && p.operacao <= 5) ? OPS[p.operacao] : "?";
    log_msg("IPC <- usuário %s: %s %s", p.operacao == OP_CADASTRAR ? p.nome : curto, op,
            (p.operacao == OP_ATENDER || p.operacao == OP_ATENDER_AUTORIZACAO) ? item_nome(p.item) : "");

    atendimento_processar(&p, &r);
    if (ipc_responder(&p, &r) == 0)
        log_msg("IPC -> resposta enviada (%s)", r.status == IPC_OK ? "OK" : r.status == IPC_ENCAMINHADO ? "ENCAMINHADO" : "ERRO");
    mostrar_menu();
}

int main(int argc, char **argv)
{
    if (argc < 2 || (g_mun = municipio_por_chave(argv[1])) == MUN_INVALIDO) {
        fprintf(stderr, "uso: %s <municipio> [--estado host:porta]\nmunicípios:", argv[0]);
        for (int m = 0; m < NUM_MUNICIPIOS; m++) fprintf(stderr, " %s", municipio_chave(m));
        fprintf(stderr, "\n");
        return 1;
    }
    char host[128] = ESTADO_HOST_PADRAO;
    int porta = RPC_PORTA_ESTADO;
    if ((argc!=2 && argc!=4) || (argc==4 && (strcmp(argv[2],"--estado") || !separar_host_porta(argv[3], host, sizeof host, &porta)))) {
        fprintf(stderr, "--estado espera host:porta\n");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = ao_receber_sinal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    char db[160], log[160], tag[48];
    mkdir(DIR_DADOS, 0755);
    snprintf(db, sizeof db, "%s/%s.db", DIR_DADOS, municipio_chave(g_mun));
    snprintf(log, sizeof log, "%s/%s.log", DIR_DADOS, municipio_chave(g_mun));
    snprintf(tag, sizeof tag, "%s", municipio_sigla(g_mun));
    log_iniciar(tag, log);

    if (armm_abrir(db, g_mun) != 0) { fprintf(stderr, "Falha ao abrir %s\n", db); return 1; }
    atendimento_iniciar(g_mun);
    ce_configurar(host, porta, g_mun);
    int fd_fifo = ipc_criar(municipio_chave(g_mun));
    if (fd_fifo < 0) return 1;

    log_msg("Município %s iniciado | banco %s | FIFO %s/%s.req", municipio_nome(g_mun), db, DIR_FIFOS,
            municipio_chave(g_mun));
    ce_sincronizar();             /* primeira conversa com o Estado: informa estoque, envia pendentes */
    if (!ce_online()) log_msg("Estado indisponível: operando OFFLINE");
    mostrar_menu();

    time_t proxima_sync=time(NULL)+INTERVALO_SYNC_SEG;
    while (!g_sair) {
        if(armm_atualizar_periodo()) { fprintf(stderr,"Erro ao renovar recursos locais\n");break; }
        if(time(NULL)>=proxima_sync) {
            int antes=ce_online();
            if(!ce_queda_simulada()) ce_sincronizar();
            if(antes!=ce_online()) mostrar_menu();
            proxima_sync=time(NULL)+INTERVALO_SYNC_SEG;
        }
        fd_set leitura;
        FD_ZERO(&leitura);
        FD_SET(STDIN_FILENO, &leitura);
        FD_SET(fd_fifo, &leitura);
        struct timeval tv = { INTERVALO_SYNC_SEG, 0 };

        int n = select(fd_fifo + 1, &leitura, NULL, NULL, &tv);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }
        if (n == 0) {
            /* relógio: tenta sincronizar (também detecta a volta do Estado) */
            continue;
        }
        if (FD_ISSET(fd_fifo, &leitura)) tratar_fifo(fd_fifo);
        if (FD_ISSET(STDIN_FILENO, &leitura)) tratar_menu();
    }

    log_msg("Encerrando município.");
    ipc_remover();
    ce_finalizar();
    armm_fechar();
    log_fechar();
    return 0;
}
