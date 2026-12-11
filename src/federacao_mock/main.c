/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * federacao_mock — imitação da Federação (a real é do professor), para testes.
 *
 *   ./bin/federacao_mock [porta]        (padrão 9000)
 *
 * Servidor TCP: aceita a conexão do Estado, responde OLA com OK, confirma
 * (ACK) cada PENDENCIA recebida e permite mandar comandos pelo menu.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/tcp_linhas.h"
#include "../common/util.h"
#include "../common/notificacao.h"
#include "../common/token.h"
#include "../common/municipios.h"
#include "../common/db_sqlite.h"
#include <sys/stat.h>

#define MAX_REGISTRADAS 128

static volatile sig_atomic_t g_sair = 0;
static void ao_sinal(int s) { (void)s; g_sair = 1; }

static ConexaoTcp g_estado = { -1, {0}, 0 };
static char g_nome_estado[32] = "";
static char g_recebidas[MAX_REGISTRADAS][256];
static int  g_n_recebidas = 0;
static int  g_periodo = 1;
static char g_origem_host[128]="127.0.0.1";
static int g_origem_porta=9200;
static sqlite3 *g_db=NULL;

static void enviar(const char *linha)
{
    if (g_estado.fd < 0) { printf("Nenhum Estado conectado.\n"); return; }
    if (tcp_enviar_linha(&g_estado, linha) == 0) log_msg("SOCKET -> Estado: %s", linha);
    else { log_msg("Estado desconectou"); tcp_fechar(&g_estado); }
}

static void mostrar_menu(int porta)
{
    printf("\n[FEDERAÇÃO (MOCK)] porta %d | Estado conectado: %s\n", porta,
           g_estado.fd >= 0 ? (g_nome_estado[0] ? g_nome_estado : "(aguardando OLA)") : "nenhum");
    printf("1 - Pedir pendências ao Estado (PENDENCIAS?)\n"
           "2 - Enviar INFO ao Estado\n"
           "3 - Pedir fechamento do período (FECHAMENTO)\n"
           "4 - Ver pendências interestaduais recebidas\n"
           "5 - Distribuir lote de 500 doses no período atual\n"
           "0 - Sair\n> ");
    fflush(stdout);
}

static void tratar_linha(const char *linha)
{
    char resp[128];
    long long id;
    log_msg("SOCKET <- Estado: %s", linha);
    int periodo;
    if(sscanf(linha,"PERIODO %d",&periodo)==1 && periodo>0) { g_periodo=periodo; }
    else if (strncmp(linha, "OLA ", 4) == 0) {
        char sigla[3];int uf,p;
        if(sscanf(linha,"OLA %2s %d %d",sigla,&uf,&p)==3 && p>0) g_periodo=p;
        snprintf(g_nome_estado, sizeof g_nome_estado, "%s", linha + 4);
        enviar("OK");
    } else if (strncmp(linha,"TOKEN ",6)==0) {
        Token token;if(token_ler(linha,&token)) { log_msg("TOKEN inválido");return; }id=token.id;
        char chave[80];
        if(*token.uid) snprintf(chave,sizeof chave,"%s",token.uid);
        else snprintf(chave,sizeof chave,"%d:%lld",token.uf_atendimento,token.id);
        sqlite3_stmt *st=db_preparar(g_db,"INSERT OR IGNORE INTO tokens(token,payload) VALUES(?,?)");
        if(!st) return;
        sqlite3_bind_text(st,1,chave,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,linha,-1,SQLITE_TRANSIENT);
        if(db_passo_fim(g_db,st)) return;
        st=db_preparar(g_db,"SELECT payload FROM tokens WHERE token=?");if(!st) return;
        sqlite3_bind_text(st,1,chave,-1,SQLITE_TRANSIENT);
        int igual=sqlite3_step(st)==SQLITE_ROW && !strcmp((const char *)sqlite3_column_text(st,0),linha);sqlite3_finalize(st);
        if(!igual) { log_msg("TOKEN conflitante");return; }
        if(notificacao_entregar(g_origem_host,g_origem_porta,linha,id)) {
            log_msg("Origem indisponível: pendência #%lld continua ABERTA no estado",id);return;
        }
        if (g_n_recebidas < MAX_REGISTRADAS) snprintf(g_recebidas[g_n_recebidas++], 256, "%s", linha);
        snprintf(resp, sizeof resp, "ACK %lld", id);
        enviar(resp);
    } else if (strncmp(linha, "FIM", 3) == 0) {
        log_msg("Estado terminou de enviar pendências (%s)", linha);
    } else if (strncmp(linha, "FECHADO", 7) == 0) {
        log_msg("Estado confirmou fechamento (%s)", linha);
    }
}

int main(int argc, char **argv)
{
    int porta = FEDERACAO_PORTA_PADRAO;
    if(argc>3 || (argc>1 && !porta_ler(argv[1],&porta))) return 2;
    if(argc>2 && !separar_host_porta(argv[2],g_origem_host,sizeof g_origem_host,&g_origem_porta)) return 2;
    signal(SIGPIPE, SIG_IGN);
    mkdir(DIR_DADOS,0755);g_db=db_abrir(DIR_DADOS "/federal_mock.db");
    if(!g_db || db_validar_versao(g_db) || db_exec(g_db,"CREATE TABLE IF NOT EXISTS tokens(token TEXT PRIMARY KEY,payload TEXT);PRAGMA user_version=2;")) return 1;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = ao_sinal;
    sigaction(SIGINT, &sa, NULL);

    log_iniciar("FEDERAÇÃO", NULL);
    int escuta = tcp_escutar(porta);
    if (escuta < 0) return 1;
    log_msg("Federação MOCK ouvindo na porta TCP %d", porta);
    mostrar_menu(porta);

    while (!g_sair) {
        fd_set f;
        FD_ZERO(&f);
        FD_SET(STDIN_FILENO, &f);
        FD_SET(escuta, &f);
        int maior = escuta;
        if (g_estado.fd >= 0) { FD_SET(g_estado.fd, &f); if (g_estado.fd > maior) maior = g_estado.fd; }

        if (select(maior + 1, &f, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }
        if (FD_ISSET(escuta, &f)) {
            int novo = accept(escuta, NULL, NULL);
            if (novo >= 0) {
                if (g_estado.fd >= 0) tcp_fechar(&g_estado);   /* mock: um Estado por vez */
                tcp_iniciar(&g_estado, novo);
                g_nome_estado[0] = '\0';
                log_msg("Estado conectou (socket TCP)");
            }
        }
        if (g_estado.fd >= 0 && FD_ISSET(g_estado.fd, &f)) {
            if (tcp_receber(&g_estado) <= 0) {
                log_msg("Estado desconectou");
                tcp_fechar(&g_estado);
            } else {
                char linha[512];
                while (g_estado.fd >= 0 && tcp_proxima_linha(&g_estado, linha, sizeof linha)) tratar_linha(linha);
            }
            mostrar_menu(porta);
        }
        if (FD_ISSET(STDIN_FILENO, &f)) {
            char linha[200], msg[256];
            if (!ler_linha(linha, sizeof linha)) break;
            switch (atoi(linha)) {
            case 1: enviar("PENDENCIAS?"); break;
            case 2:
                printf("Texto: ");
                fflush(stdout);
                if (ler_linha(linha, sizeof linha)) {
                    snprintf(msg, sizeof msg, "INFO %s", linha);
                    enviar(msg);
                }
                break;
            case 3:
                snprintf(msg, sizeof msg, "FECHAMENTO %d", g_periodo++);
                enviar(msg);
                break;
            case 4:
                printf("\nPendências interestaduais recebidas (%d):\n", g_n_recebidas);
                for (int i = 0; i < g_n_recebidas; i++) printf("  %s\n", g_recebidas[i]);
                break;
            case 5:
                snprintf(msg,sizeof msg,"LOTE %d %d %d",g_periodo,NUM_MUNICIPIOS*VACINAS_POR_MUNICIPIO,NUM_MUNICIPIOS*CONSULTAS_POR_PERIODO);
                enviar(msg);break;
            case 0: g_sair = 1; break;
            default: if (linha[0]) printf("Opção inválida.\n");
            }
            if (!g_sair) mostrar_menu(porta);
        }
    }
    tcp_fechar(&g_estado);
    close(escuta);
    sqlite3_close(g_db);
    return 0;
}
