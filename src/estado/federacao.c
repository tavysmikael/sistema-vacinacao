/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "federacao.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../common/municipios.h"
#include "../common/notificacao.h"

#include "../common/config.h"
#include "../common/tcp_linhas.h"
#include "../common/util.h"
#include "estado_logica.h"
#include "federacao_protocolo.h"

static ConexaoTcp g_con = { -1, {0}, 0 };
static char g_host[128] = FEDERACAO_HOST_PADRAO;
static int  g_porta = FEDERACAO_PORTA_PADRAO;
static char g_desc[160];

void fed_configurar(const char *host, int porta)
{
    snprintf(g_host, sizeof g_host, "%s", host);
    g_porta = porta;
}

const char *fed_descricao(void)
{
    snprintf(g_desc, sizeof g_desc, "%s:%d", g_host, g_porta);
    return g_desc;
}

int fed_conectada(void) { return g_con.fd >= 0; }
int fed_fd(void)        { return g_con.fd; }

static void enviar(const char *linha)
{
    if (tcp_enviar_linha(&g_con, linha) != 0) {
        log_msg("FEDERAÇÃO: erro ao enviar, conexão perdida");
        fed_desconectar();
        return;
    }
    log_msg("SOCKET -> Federação: %s", linha);
}

void fed_informar_periodo(void)
{
    static int ultimo=0;int atual=arm_meta_ler_int("periodo",1);
    if(fed_conectada() && atual!=ultimo) {
        char linha[64];snprintf(linha,sizeof linha,"PERIODO %d",atual);enviar(linha);ultimo=atual;
    }
}

int fed_conectar(void)
{
    if (fed_conectada()) return 0;
    int fd = tcp_conectar(g_host, g_porta, FEDERACAO_CONNECT_SEG);
    if (fd < 0) return -1;
    tcp_iniciar(&g_con, fd);
    log_msg("FEDERAÇÃO: conectado a %s (socket TCP)", fed_descricao());
    char linha[128];
    fedp_montar_ola(linha, sizeof linha);   /* identifica o Estado */
    enviar(linha);
    return fed_conectada() ? 0 : -1;
}

void fed_desconectar(void)
{
    if (fed_conectada()) log_msg("FEDERAÇÃO: desconectado");
    tcp_fechar(&g_con);
}

/* ---- envio de pendências interestaduais ---- */

typedef struct { int qtd; } CtxEnvio;

static void enviar_uma(const PendenciaReg *p, void *ctx)
{
    char linha[256];
    fedp_montar_pendencia(linha, sizeof linha, p);
#if NOTIFICACAO_VIA_FEDERAL
    if (!fed_conectada()) return;
    enviar(linha);
#else
    if(notificacao_entregar(NOTIFICACAO_ORIGEM_HOST,NOTIFICACAO_ORIGEM_PORTA,linha,p->id)) return;
    /* Mesmo em entrega direta, o federal recebe o token e confirma a ciência.
     * Sua retransmissão é segura porque a origem deduplica pelo UID. */
    if(!fed_conectada()) return;
    enviar(linha);
#endif
    ((CtxEnvio *)ctx)->qtd++;
}

int fed_enviar_pendencias(void)
{
    if (NOTIFICACAO_VIA_FEDERAL && !fed_conectada()) return -1;
    CtxEnvio ctx = { 0 };
    arm_pendencias_listar(PEND_INTERESTADUAL, "ABERTA", enviar_uma, &ctx);
    char linha[64];
    fedp_montar_fim(linha, sizeof linha, ctx.qtd);
    if(fed_conectada()) enviar(linha);
    return ctx.qtd;
}

/* ---- mensagens recebidas ---- */

static void tratar(const char *linha)
{
    log_msg("SOCKET <- Federação: %s", linha);
    FedMensagem m = fedp_interpretar(linha);
    char resp[128];

    switch (m.tipo) {
    case FED_MSG_OK:
        break;
    case FED_MSG_LOTE: {
        int rc=arm_repasse_distribuir(m.periodo,m.doses,m.consultas);
        log_msg("REPASSE federal: período %d, %d doses, resultado %d (1 novo, 0 reenvio)",m.periodo,m.doses,rc);
        snprintf(resp,sizeof resp,"LOTE_ACK %d %d",m.periodo,rc);
        enviar(resp);break;
    }
    case FED_MSG_PEDIR_PENDENCIAS:
        /* Uma partição de rede impede conhecer eventos recém-criados no município.
         * A resposta distingue observações recentes de contagem desconhecida. */
        for(int mun=0;mun<NUM_MUNICIPIOS;mun++) {
            int e[NUM_ITENS];long long ultima=0;char meta[48],linha_sync[160];
            arm_mun_estoque_ler(mun,e,&ultima);
            snprintf(meta,sizeof meta,"pendentes_%d",mun);
            int pend=arm_meta_ler_int(meta,-1);
            snprintf(linha_sync,sizeof linha_sync,"SYNC %d %s %d",mun,
                ultima>0 && (long long)time(NULL)-ultima<=3*INTERVALO_SYNC_SEG?"RECENTE":"DESCONHECIDO",pend);
            enviar(linha_sync);
        }
        fed_enviar_pendencias();
        break;
    case FED_MSG_ACK:
        if (arm_pendencia_confirmar(m.id) == 0)
            log_msg("FEDERAÇÃO confirmou pendência #%lld -> ENVIADA", m.id);
        break;
    case FED_MSG_INFO:
        log_msg("FEDERAÇÃO informa: %s", m.texto);
        break;
    case FED_MSG_FECHAMENTO: {
        int fechadas = 0;
        int periodo;
        if(m.periodo==arm_meta_ler_int("ultimo_fechado",0)) {
            periodo=m.periodo;fechadas=arm_meta_ler_int("ultima_qtd_fechada",0);
        } else if(m.periodo==arm_meta_ler_int("periodo",1)) periodo = estado_fechar_periodo(&fechadas);
        else { enviar("ERRO PERIODO_INVALIDO");break; }
        if(periodo<0) { enviar("ERRO FECHAMENTO");break; }
        fedp_montar_fechado(resp, sizeof resp, periodo, fechadas);
        enviar(resp);
        break;
    }
    case FED_MSG_DESCONHECIDA:
        log_msg("FEDERAÇÃO: mensagem não reconhecida (protocolo diferente?)");
        break;
    }
}

void fed_tratar_entrada(void)
{
    int k = tcp_receber(&g_con);
    if (k <= 0) { fed_desconectar(); return; }
    char linha[512];
    while (fed_conectada() && tcp_proxima_linha(&g_con, linha, sizeof linha)) tratar(linha);
}
