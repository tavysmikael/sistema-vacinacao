/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "atendimento.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/municipios.h"
#include "../common/servicos.h"
#include "../common/util.h"
#include "armazenamento_municipio.h"
#include "cliente_estado.h"
#include "saude.h"   /* códigos ST_* */

static int g_municipio = 0;

void atendimento_iniciar(int municipio) { g_municipio = municipio; }

static void responder(RespostaIpc *r, int status, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

static void responder(RespostaIpc *r, int status, const char *fmt, ...)
{
    va_list ap;
    r->status = status;
    va_start(ap, fmt);
    vsnprintf(r->texto, sizeof r->texto, fmt, ap);
    va_end(ap);
}

/*
 * Descobre quem é o usuário.
 *   1. cache local (funciona offline)
 *   2. Estado, por RPC (cadastro oficial) -> guarda no cache
 *   3. OFFLINE: recusa usuário sem cache; formato do ID não comprova cadastro.
 * Retorna 1 se identificou.
 */
static int identificar(uint64_t id, UsuarioCache *u, RespostaIpc *r)
{
    char curto[32];
    id_formatar_curto(id, curto, sizeof curto);
    if (id_estado(id) == 0 || id_municipio(id) == 0 || id_pessoa(id) == 0) {
        responder(r, IPC_ERRO, "ID %s inválido.", curto);
        return 0;
    }
    if (armm_cache_buscar(id, u) == 1) return 1;

    int st = ce_consultar_usuario(id, u);
    if (st == ST_OK || st == ST_EXTERNO) { armm_cache_salvar(u); return 1; }
    if (st == ST_NAO_ENCONTRADO) {
        responder(r, IPC_ERRO, "Usuário %s não está cadastrado no Estado.", curto);
        return 0;
    }
    /* Offline exige cadastro previamente consultado: bits do ID não provam cadastro. */
    responder(r, IPC_ERRO, "Estado OFFLINE e o usuário %s não é conhecido localmente.", curto);
    return 0;
}

static int origem_do_usuario(const UsuarioCache *u)
{
    if (u->uf == UF_MG) return u->municipio;
    return (int)id_municipio(u->id);      /* código bruto do município no outro estado */
}

/* Consome estoque + grava evento + tenta sincronizar na hora. */
static int registrar(const UsuarioCache *u, int item, const char *chave, int mun_origem, int emergencia, RespostaIpc *r)
{
    EventoLocal ev;
    memset(&ev, 0, sizeof ev);
    ev.usuario_id = u->id;
    ev.uf_usuario = u->uf;
    ev.mun_origem = mun_origem;
    ev.item = item;
    ev.emergencia = emergencia;
    snprintf(ev.chave, sizeof ev.chave, "%s", chave);
    ev.quando = (long long)time(NULL);

    int rc = armm_registrar_atendimento(&ev);
    if (rc != 0) return rc;                    /* 1 = sem estoque, -1 = erro */

    int estoque[NUM_ITENS];
    armm_estoque_ler(estoque);
    ce_sincronizar(); /* um lote pode confirmar eventos anteriores, sem alcançar este */
    int sincronizou = armm_evento_esta_sincronizado(ev.seq)==1;
    char curto[32];
    id_formatar_curto(u->id, curto, sizeof curto);

    log_msg("ATENDIMENTO #%d: %s (%s) %s%s%s -> restam %d | %s", ev.seq, u->nome, curto, item_nome(item),
            chave[0] ? " com autorização " : "", chave, estoque[item],
            sincronizou ? ST_EVT_SINCRONIZADO : ST_EVT_PENDENTE);
    responder(r, IPC_OK, "ATENDIDO em %s: %s para %s.\nEstoque de %s agora: %d.\nEvento #%d: %s.",
              municipio_nome(g_municipio), item_nome(item), u->nome, item_nome(item), estoque[item],
              ev.seq, sincronizou ? "SINCRONIZADO com o Estado" : "PENDENTE_SINCRONIZACAO (aguardando confirmação)");
    return 0;
}

static void encaminhar(const UsuarioCache *u, int item, RespostaIpc *r)
{
    ResultadoBusca b;
    int st = ce_buscar(item, u->id, &b);
    if (st == CE_OFFLINE) {
        responder(r, IPC_ERRO, "%s sem %s e o Estado está OFFLINE: não é possível encaminhar agora.",
                  municipio_nome(g_municipio), item_nome(item));
        return;
    }
    if (st != ST_OK) {
        responder(r, IPC_ERRO, "Nenhum município de MG tem %s disponível no momento.", item_nome(item));
        return;
    }
    r->destino = b.destino;
    snprintf(r->chave, sizeof r->chave, "%s", b.chave);
    log_msg("ENCAMINHAMENTO: destino %s, autorização %s", municipio_nome(b.destino), b.chave);
    responder(r, IPC_ENCAMINHADO, "Destino com estoque: %s.\nAutorização: %s",
              municipio_nome(b.destino), b.chave);
}

static void atender(const PedidoIpc *p, RespostaIpc *r)
{
    UsuarioCache u;
    if (!item_valido(p->item)) { responder(r, IPC_ERRO, "Serviço inválido."); return; }
    if (!identificar(p->usuario_id, &u, r)) return;

    int rc = registrar(&u, p->item, "", origem_do_usuario(&u), 0, r);
    if (rc == 1) encaminhar(&u, p->item, r);              /* sem estoque local */
    else if (rc < 0) responder(r, IPC_ERRO, "Erro no banco local.");
}

static void atender_com_autorizacao(const PedidoIpc *p, RespostaIpc *r)
{
    UsuarioCache u;
    char msg[160];
    int mun_origem = -1;

    if (!item_valido(p->item)) { responder(r, IPC_ERRO, "Serviço inválido."); return; }
    int st = ce_validar(p->chave, p->usuario_id, p->item, &mun_origem, msg, sizeof msg);
    if (st == CE_OFFLINE) {
        responder(r, IPC_ERRO, "Estado OFFLINE: não é possível validar a autorização %s agora.", p->chave);
        return;
    }
    if (st != ST_OK) { responder(r, IPC_ERRO, "Autorização recusada: %s", msg); return; }
    if (!identificar(p->usuario_id, &u, r)) return;

    int rc = registrar(&u, p->item, p->chave, origem_do_usuario(&u), 0, r);
    if (rc == 1)
        responder(r, IPC_ERRO, "O estoque de %s acabou aqui depois da autorização. Peça novo encaminhamento.",
                  item_nome(p->item));
    else if (rc < 0) responder(r, IPC_ERRO, "Erro no banco local.");
    else {
        size_t n = strlen(r->texto);
        snprintf(r->texto + n, sizeof r->texto - n, "\nUsuário de %s: o Estado registra PENDÊNCIA para a origem.",
                 u.uf == UF_MG ? municipio_nome(mun_origem) : uf_sigla((unsigned)u.uf));
    }
}

static void meus_dados(const PedidoIpc *p, RespostaIpc *r)
{
    UsuarioCache u;
    if (!identificar(p->usuario_id, &u, r)) return;
    char curto[32];
    id_formatar_curto(u.id, curto, sizeof curto);
    r->usuario_id = u.id;
    responder(r, IPC_OK, "Nome: %s\nID: %s = %" PRIu64 "\nEstado: %u (%s) | Município: %u (%s) | Pessoa: %" PRIu64,
              u.nome, curto, u.id, id_estado(u.id), uf_sigla(id_estado(u.id)), id_municipio(u.id),
              u.uf == UF_MG ? municipio_nome(municipio_de_codigo((int)id_municipio(u.id))) : "outra UF",
              id_pessoa(u.id));
}

static void cadastrar(const PedidoIpc *p, RespostaIpc *r)
{
    uint64_t id = 0;
    int st = ce_cadastrar(p->nome, p->cpf_base, &id);
    if (st == CE_OFFLINE) { responder(r, IPC_ERRO, "Estado OFFLINE: cadastro só com o Estado online."); return; }
    if (st != ST_OK) { responder(r, IPC_ERRO, "O Estado recusou o cadastro."); return; }
    UsuarioCache u = { id, "", UF_MG, g_municipio };
    snprintf(u.nome, sizeof u.nome, "%s", p->nome);
    armm_cache_salvar(&u);
    char curto[32];
    id_formatar_curto(id, curto, sizeof curto);
    r->usuario_id = id;
    responder(r, IPC_OK, "Cadastrado! Seu ID: %s (%" PRIu64 ")", curto, id);
}

static void estoque(RespostaIpc *r)
{
    int e[NUM_ITENS];
    armm_estoque_ler(e);
    responder(r, IPC_OK, "Estoque de %s:\n  %s: %d\n  %s: %d\n  %s: %d\n  %s: %d",
              municipio_nome(g_municipio), item_nome(0), e[0], item_nome(1), e[1], item_nome(2), e[2],
              item_nome(3), e[3]);
}

void atendimento_processar(const PedidoIpc *p, RespostaIpc *r)
{
    memset(r, 0, sizeof *r);
    r->destino = -1;
    switch (p->operacao) {
    case OP_EMERGENCIA: {
        if(!EMERGENCIA_HABILITADA || !item_valido(p->item) || id_estado(p->usuario_id)<1 || id_estado(p->usuario_id)>NUM_UFS || !id_mun(p->usuario_id) || !id_pessoa(p->usuario_id)) {
            responder(r,IPC_ERRO,"Emergência desabilitada ou identificação inválida.");break;
        }
        UsuarioCache u;memset(&u,0,sizeof u);
        /* Uma emergência não depende de prova de cadastro disponível na rede.
         * O registro provisório não cria cadastro oficial no estado. */
        u.id=p->usuario_id;u.uf=(int)id_estado(u.id);
        u.municipio=u.uf==UF_MG?municipio_de_codigo((int)id_mun(u.id)):(int)id_mun(u.id);
        if(u.uf==UF_MG && !municipio_valido(u.municipio)) { responder(r,IPC_ERRO,"Município de origem inválido.");break; }
        snprintf(u.nome,sizeof u.nome,"Emergência identificação provisória");
        if(registrar(&u,p->item,"",origem_do_usuario(&u),1,r)) responder(r,IPC_ERRO,"Falha ao registrar emergência.");
        else { size_t n=strlen(r->texto);snprintf(r->texto+n,sizeof r->texto-n,"\nEMERGENCIAL: eventual falta gera dívida persistente."); }
        break;
    }
    case OP_ATENDER:             atender(p, r); break;
    case OP_ATENDER_AUTORIZACAO: atender_com_autorizacao(p, r); break;
    case OP_MEUS_DADOS:          meus_dados(p, r); break;
    case OP_CADASTRAR:           cadastrar(p, r); break;
    case OP_ESTOQUE:             estoque(r); break;
    default:                     responder(r, IPC_ERRO, "Operação desconhecida.");
    }
}

void atendimento_solicitar_outro(uint64_t usuario_id, int item, RespostaIpc *r)
{
    UsuarioCache u;
    memset(r, 0, sizeof *r);
    r->destino = -1;
    if (!item_valido(item)) { responder(r, IPC_ERRO, "Serviço inválido."); return; }
    if (!identificar(usuario_id, &u, r)) return;
    encaminhar(&u, item, r);
}
