/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "cliente_estado.h"

#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/util.h"
#include "../common/tcp_linhas.h"
#include "../rpc/rpc_liberar.h"

static CLIENT *g_clnt = NULL;
static int g_socket = -1;
static char g_host[128] = ESTADO_HOST_PADRAO;
static int g_porta = RPC_PORTA_ESTADO;
static int g_municipio = 0;
static int g_online = 0;
static int g_queda_simulada = 0;

void ce_configurar(const char *host, int porta, int municipio)
{
    snprintf(g_host, sizeof g_host, "%s", host);
    g_porta = porta;
    g_municipio = municipio;
}

int ce_online(void)         { return g_online && !g_queda_simulada; }
int ce_queda_simulada(void) { return g_queda_simulada; }

static void marcar(int online)
{
    if (online != g_online)
        log_msg(online ? "Estado: ONLINE (RPC %s:%d)" : "Estado: OFFLINE — operando com dados locais (RPC %s:%d)",
                g_host, g_porta);
    g_online = online;
}

static void desconectar(void)
{
    if (g_clnt != NULL) clnt_destroy(g_clnt);
    /* Socket fornecido pelo chamador continua sob nossa responsabilidade. */
    if(g_socket>=0) close(g_socket);
    g_socket=-1;
    g_clnt = NULL;
    marcar(0);
}

void ce_finalizar(void) { desconectar(); }

void ce_simular_queda(int ligado)
{
    g_queda_simulada = ligado;
    if (ligado) { desconectar(); log_msg("Queda SIMULADA: o município não vai falar com o Estado"); }
    else log_msg("Queda simulada desligada: tentando falar com o Estado");
}

/* Cria o cliente RPC apontando DIRETO para a porta fixa (não consulta o rpcbind). */
static CLIENT *conexao(void)
{
    if (g_queda_simulada) return NULL;
    if (g_clnt != NULL) return g_clnt;

    struct addrinfo dicas, *res = NULL;
    memset(&dicas, 0, sizeof dicas);
    dicas.ai_family = AF_INET;
    dicas.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(g_host, NULL, &dicas, &res) != 0) { marcar(0); return NULL; }
    struct sockaddr_in end;
    memcpy(&end, res->ai_addr, sizeof end);
    freeaddrinfo(res);
    end.sin_port = htons((uint16_t)g_porta);    /* porta != 0 => sem portmapper */

    /* Limita também o connect, antes de o runtime RPC assumir o socket. */
    int sock = tcp_conectar(g_host,g_porta,RPC_TIMEOUT_SEG);
    if(sock<0) { marcar(0);return NULL; }
    g_clnt = clnttcp_create(&end, SAUDE_PROG, SAUDE_V1, &sock, 0, 0);
    if (g_clnt == NULL) { close(sock);marcar(0); return NULL; }
    g_socket=sock;

    struct timeval tv = { RPC_TIMEOUT_SEG, 0 };
    clnt_control(g_clnt, CLSET_TIMEOUT, (char *)&tv);
    return g_clnt;
}

/* Toda chamada passa por aqui: resultado NULL = falha de comunicação. */
#define CHAMAR(resultado, chamada)                                       \
    do {                                                                 \
        CLIENT *c_ = conexao();                                          \
        if (c_ == NULL) return CE_OFFLINE;                               \
        resultado = chamada;                                             \
        if (resultado == NULL) { desconectar(); return CE_OFFLINE; }     \
        marcar(1);                                                       \
    } while (0)

int ce_consultar_usuario(uint64_t id, UsuarioCache *out)
{
    uid64 arg = id;
    resp_usuario *r;
    CHAMAR(r, consultar_usuario_1(&arg, c_));
    int st = r->status;
    if (st == ST_OK || st == ST_EXTERNO) {
        out->id = r->usuario.id;
        snprintf(out->nome, sizeof out->nome, "%s", r->usuario.nome ? r->usuario.nome : "");
        out->uf = r->usuario.uf;
        out->municipio = r->usuario.municipio;
    }
    liberar_resp_usuario(r);   /* libera strings alocadas pelo XDR */
    return st;
}

int ce_cadastrar(const char *nome, uint32_t cpf_base, uint64_t *id_out)
{
    pedido_cadastro p;
    char buf[RPC_MAX_NOME + 1];
    snprintf(buf, sizeof buf, "%s", nome);
    p.nome = buf;
    p.cpf_base = cpf_base;
    p.municipio = g_municipio;
    resp_cadastro *r;
    CHAMAR(r, cadastrar_usuario_1(&p, c_));
    *id_out = r->id;
    return r->status;
}

int ce_buscar(int item, uint64_t usuario_id, ResultadoBusca *out)
{
    pedido_busca p = { g_municipio, item, usuario_id };
    resp_busca *r;
    CHAMAR(r, buscar_atendimento_1(&p, c_));
    int st = r->status;
    memset(out, 0, sizeof *out);
    if (st == ST_OK) {
        out->destino = r->destino;
        snprintf(out->chave, sizeof out->chave, "%s", r->chave ? r->chave : "");
    }
    liberar_resp_busca(r);
    return st;
}

int ce_validar(const char *chave, uint64_t usuario_id, int item, int *mun_origem, char *msg, size_t tam)
{
    pedido_validacao p;
    char buf[RPC_MAX_CHAVE + 1];
    snprintf(buf, sizeof buf, "%s", chave);
    p.chave = buf;
    p.usuario_id = usuario_id;
    p.municipio = g_municipio;
    p.item = item;
    resp_validacao *r;
    CHAMAR(r, validar_autorizacao_1(&p, c_));
    int st = r->status;
    *mun_origem = r->mun_origem;
    snprintf(msg, tam, "%s", r->mensagem ? r->mensagem : "");
    liberar_resp_validacao(r);
    return st;
}

int ce_sincronizar(void)
{
    /* 1. localizar eventos pendentes no banco local */
    EventoLocal pend[RPC_MAX_EVENTOS];
    evento_rpc evs[RPC_MAX_EVENTOS];
    int n = armm_eventos_pendentes(pend, RPC_MAX_EVENTOS);
    if (n < 0) return CE_OFFLINE;

    lote_sync lote;
    lote.municipio = g_municipio;
    lote.pendentes = armm_eventos_contar_pendentes();
    if(armm_estoque_ler(lote.estoque) || lote.pendentes<0) return CE_OFFLINE;
    for (int i = 0; i < n; i++) {
        evs[i].uid = pend[i].uid;
        evs[i].seq = pend[i].seq;
        evs[i].usuario_id = pend[i].usuario_id;
        evs[i].uf_usuario = pend[i].uf_usuario;
        evs[i].mun_origem = pend[i].mun_origem;
        evs[i].item = pend[i].item;
        evs[i].periodo=pend[i].periodo;evs[i].emergencia=pend[i].emergencia;
        evs[i].chave = pend[i].chave;
        evs[i].quando = pend[i].quando;
    }
    lote.eventos.eventos_len = (u_int)n;
    lote.eventos.eventos_val = evs;

    /* 2. enviar e 3. o Estado confirma */
    resp_sync *r;
    CHAMAR(r, sincronizar_1(&lote, c_));

    if(r->status==ST_INVALIDO) { liberar_resp_sync(r);return CE_OFFLINE; }

    /* 4. marcar como sincronizados só os confirmados */
    int confirmados = (int)r->confirmados.confirmados_len;
    int falha=0;
    for (int i = 0; i < confirmados; i++) if(armm_evento_marcar_sincronizado(r->confirmados.confirmados_val[i])) falha=1;
    if(armm_receber_repasses(r->periodo,r->inicio_periodo,r->repasses)) falha=1;
    liberar_resp_sync(r);
    if (confirmados > 0) log_msg("SINCRONIZAÇÃO: %d evento(s) enviados e confirmados pelo Estado", confirmados);
    return falha?CE_OFFLINE:confirmados;
}
