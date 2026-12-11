/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "estado_logica.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../common/config.h"
#include "../common/id64.h"
#include "../common/municipios.h"
#include "../common/util.h"
#include "../common/periodo.h"


/* Usuários de demonstração: 2 por município, IDs 13.<mun>.1 e 13.<mun>.2 */
static const char *NOMES_DEMO[NUM_MUNICIPIOS][2] = {
    { "Ana Souza",       "Bruno Lima" },        /* Uberaba */
    { "Carla Dias",      "Diego Rocha" },       /* Uberlândia */
    { "Elisa Prado",     "Fábio Nunes" },       /* Araxá */
    { "Gabriela Melo",   "Hugo Alves" },        /* Sacramento */
    { "Isabela Reis",    "João Batista" },      /* Conceição das Alagoas */
    { "Karina Lopes",    "Lucas Pereira" },     /* Frutal */
    { "Marina Costa",    "Nelson Faria" },      /* Iturama */
    { "Olívia Ramos",    "Paulo Teixeira" },    /* Patrocínio */
    { "Queila Martins",  "Rafael Gomes" },      /* Monte Carmelo */
    { "Sofia Andrade",   "Tiago Moreira" },     /* Patos de Minas */
};

static int semear_se_vazio(void)
{
    for (int m = 0; m < NUM_MUNICIPIOS; m++) {
        int e[NUM_ITENS];
        if (arm_mun_estoque_ler(m, e, NULL) == 0) {        /* ainda não conhecido */
            estoque_inicial(m, e);
            memset(e, 0, sizeof e); /* sem repasse federal confirmado não há doses locais */
            if (arm_mun_estoque_salvar(m, e, 0) != 0) return -1;
        }
    }
    if (arm_usuario_contar() == 0) {
        for (int m = 0; m < NUM_MUNICIPIOS; m++)
            for (int k = 0; k < 2; k++) {
                UsuarioReg u;
                u.cpf_base = (uint32_t)(100000000+m*2+k);
                u.id = id_gerar(UF_MG, (unsigned)municipio_para_codigo(m), (uint64_t)(k + 1));
                snprintf(u.nome, sizeof u.nome, "%s", NOMES_DEMO[m][k]);
                u.uf = UF_MG;
                u.municipio = m;
                if (arm_usuario_inserir(&u) != 0) return -1;
            }
        log_msg("Banco novo: %d usuários de demonstração cadastrados (IDs 13.<município>.1 e .2)",
                2 * NUM_MUNICIPIOS);
    }
    return 0;
}

int estado_iniciar(const char *caminho_db)
{
    if (arm_estado_abrir(caminho_db) != 0) return -1;
    if(!arm_meta_ler_int("inicio_periodo",0) && arm_meta_gravar_int("inicio_periodo",(int)saude_agora())) return -1;
    return semear_se_vazio();
}

void estado_finalizar(void) { arm_estado_fechar(); }

/* ----------------------------- usuários ----------------------------- */

int estado_consultar_usuario(uint64_t id, UsuarioReg *out)
{
    unsigned uf = id_estado(id);
    if (uf == 0 || uf>NUM_UFS || id_municipio(id) == 0 || id_pessoa(id) == 0) return EST_INVALIDO;

    if (uf != UF_MG) {
        /* Outra UF: o cadastro oficial não está aqui. Decodificamos o ID. */
        out->id = id;
        out->uf = (int)uf;
        out->municipio = (int)id_municipio(id);       /* código bruto do outro estado */
        snprintf(out->nome, sizeof out->nome, "Visitante de %s", uf_sigla(uf));
        return EST_EXTERNO;
    }
    int r = arm_usuario_buscar(id, out);
    if (r < 0) return EST_ERRO;
    return r == 1 ? EST_OK : EST_NAO_ENCONTRADO;
}

int estado_cadastrar_usuario(const char *nome, int municipio, uint32_t cpf_base, uint64_t *id_out)
{
    if (!municipio_valido(municipio) || nome == NULL || nome[0] == '\0' || cpf_base>999999999) return EST_INVALIDO;
    uint64_t maior;
    if (arm_usuario_maior_pessoa(municipio, &maior) != 0) return EST_ERRO;

    UsuarioReg u;
    u.cpf_base = cpf_base;
    u.id = id_gerar(UF_MG, (unsigned)municipio_para_codigo(municipio), maior + 1);
    if (u.id == 0) return EST_ERRO;
    snprintf(u.nome, sizeof u.nome, "%s", nome);
    u.uf = UF_MG;
    u.municipio = municipio;
    if (arm_usuario_inserir(&u) != 0) return EST_ERRO;
    *id_out = u.id;

    char curto[32];
    id_formatar_curto(u.id, curto, sizeof curto);
    log_msg("Cadastro: %s (%s) em %s", u.nome, curto, municipio_nome(municipio));
    return EST_OK;
}

/* -------------------------- encaminhamento -------------------------- */

int estado_buscar_atendimento(int origem, int item, uint64_t usuario_id,
                              ResultadoEncaminhamento *rota, char *chave, size_t tam_chave)
{
    if (!municipio_valido(origem) || !item_valido(item)) return EST_INVALIDO;
    UsuarioReg usuario;
    int status=estado_consultar_usuario(usuario_id,&usuario);
    if(status!=EST_OK && status!=EST_EXTERNO) return status;

    /* 1. Quem tem o serviço? (estoque conhecido pela última sincronização) */
    int disponivel[NUM_MUNICIPIOS];
    for (int m = 0; m < NUM_MUNICIPIOS; m++) {
        int e[NUM_ITENS];
        disponivel[m] = arm_mun_estoque_ler(m, e, NULL) == 1 && e[item] > 0;
    }

    /* Critério determinístico, sem geografia: primeiro código com estoque.
     * Estoque conhecido não representa reserva nem garante que o destino esteja online. */
    int destino = -1;
    for (int m = 0; m < NUM_MUNICIPIOS; m++)
        if (m != origem && disponivel[m]) { destino = m; break; }
    if (destino < 0) return EST_SEM_DESTINO;
    rota->destino = destino;

    /* Autorização vincula pessoa, destino e serviço. */
    AutorizacaoReg a;
    memset(&a, 0, sizeof a);
    a.usuario_id = usuario_id;
    a.mun_origem = origem;
    a.mun_destino = rota->destino;
    a.item = item;
    snprintf(a.status, sizeof a.status, "EMITIDA");
    a.criada_em = (long long)time(NULL);
    if (arm_autorizacao_criar(&a) != 0) return EST_ERRO;
    snprintf(chave, tam_chave, "%s", a.chave);

    log_msg("Destino com estoque: %s, autorização %s", municipio_nome(rota->destino), a.chave);
    return EST_OK;
}

int estado_validar_autorizacao(const char *chave, uint64_t usuario_id, int municipio, int item,
                               int *mun_origem, char *msg, size_t tam_msg)
{
    AutorizacaoReg a;
    int r = arm_autorizacao_buscar(chave, &a);
    if (r < 0) { snprintf(msg, tam_msg, "erro no banco do Estado"); return EST_ERRO; }
    if (r == 0) { snprintf(msg, tam_msg, "autorização %s não existe", chave); return EST_NAO_ENCONTRADO; }

    if (strcmp(a.status, "EMITIDA") != 0)
        snprintf(msg, tam_msg, "autorização %s está %s", chave, a.status);
    else if (a.usuario_id != usuario_id)
        snprintf(msg, tam_msg, "autorização %s é de outro usuário", chave);
    else if (a.mun_destino != municipio)
        snprintf(msg, tam_msg, "autorização %s é para %s", chave, municipio_nome(a.mun_destino));
    else if (a.item != item)
        snprintf(msg, tam_msg, "autorização %s é para %s", chave, item_nome(a.item));
    else {
        *mun_origem = a.mun_origem;
        snprintf(msg, tam_msg, "autorização %s válida (origem %s)", chave, municipio_nome(a.mun_origem));
        log_msg("Validação: %s", msg);
        return EST_OK;
    }
    log_msg("Validação RECUSADA: %s", msg);
    return EST_INVALIDO;
}

/* --------------------------- sincronização -------------------------- */

static int registrar_atendimento_na_transacao(const AtendimentoReg *ev)
{
    int novo = arm_atendimento_inserir(ev);
    if (novo <= 0) return novo;       /* 0 = reenvio (ignorado), -1 = erro */

    char curto[32];
    id_formatar_curto(ev->usuario_id, curto, sizeof curto);
    log_msg("Atendimento recebido de %s: #%d usuário %s, %s%s%s",
            municipio_nome(ev->municipio), ev->seq, curto, item_nome(ev->item),
            ev->chave[0] ? ", autorização " : "", ev->chave);

    if (ev->chave[0] != '\0') {
        AutorizacaoReg a;
        if(arm_autorizacao_buscar(ev->chave,&a)!=1 || strcmp(a.status,"EMITIDA") ||
           a.usuario_id!=ev->usuario_id || a.mun_destino!=ev->municipio || a.item!=ev->item ||
           arm_autorizacao_mudar_status(ev->chave,"USADA")) return -1;
    }

    PendenciaReg p;
    memset(&p, 0, sizeof p);
    p.usuario_id = ev->usuario_id;
    p.uf_usuario = ev->uf_usuario;
    p.mun_atendimento = ev->municipio;
    p.item = ev->item;
    p.qtd = 1;
    p.periodo = ev->periodo;
    snprintf(p.token,sizeof p.token,"%s",ev->uid);
    snprintf(p.status, sizeof p.status, "ABERTA");

    if (ev->uf_usuario != UF_MG) {
        p.tipo = PEND_INTERESTADUAL;
        p.mun_origem = (int)id_municipio(ev->usuario_id);
        if (arm_pendencia_inserir(&p) != 0) return -1;
        log_msg("   PENDÊNCIA INTERESTADUAL #%lld: usuário de %s atendido em %s (vai para a Federação)",
                p.id, uf_sigla((unsigned)ev->uf_usuario), municipio_nome(ev->municipio));
        return 1;
    }

    /* Origem oficial = cadastro do Estado (se existir), senão o que o município informou. */
    UsuarioReg u;
    p.mun_origem = arm_usuario_buscar(ev->usuario_id, &u) == 1 ? u.municipio : ev->mun_origem;
    if (p.mun_origem != ev->municipio) {
        p.tipo = PEND_MUNICIPAL;
        if (arm_pendencia_inserir(&p) != 0) return -1;
        if (arm_repasse_compensar(p.mun_origem,ev->municipio,ev->item)) return -1;
        log_msg("   PENDÊNCIA MUNICIPAL #%lld: ORIGEM=%s ATENDIMENTO=%s TIPO=%s QTD=1",
                p.id, municipio_nome(p.mun_origem), municipio_nome(ev->municipio), item_nome(ev->item));
    }
    return 1;
}

int estado_registrar_atendimento(const AtendimentoReg *ev)
{
    /* Uma confirmação só pode sair depois de persistir TODOS os efeitos.
     * Assim uma falha na pendência não transforma um reenvio em perda silenciosa. */
    if (!ev || ev->periodo<1 || ev->emergencia<0 || ev->emergencia>1 ||
        (ev->emergencia && !EMERGENCIA_HABILITADA) || strlen(ev->uid)!=32 || strspn(ev->uid,"0123456789abcdef")!=32 ||
        !municipio_valido(ev->municipio) || ev->seq <= 0 ||
        !item_valido(ev->item) || ev->uf_usuario != (int)id_estado(ev->usuario_id) ||
        ev->uf_usuario < 1 || ev->uf_usuario > NUM_UFS ||
        id_municipio(ev->usuario_id) == 0 || id_pessoa(ev->usuario_id) == 0 ||
        (ev->uf_usuario == UF_MG &&
         ev->mun_origem != municipio_de_codigo((int)id_municipio(ev->usuario_id)))) return -1;
    UsuarioReg usuario;
    if(!ev->emergencia && ev->uf_usuario==UF_MG && arm_usuario_buscar(ev->usuario_id,&usuario)!=1) return -1;
    if (arm_estado_transacao_iniciar() != 0) return -1;
    int rc = registrar_atendimento_na_transacao(ev);
    if (rc < 0) { arm_estado_transacao_desfazer(); return -1; }
    return arm_estado_transacao_confirmar() == 0 ? rc : -1;
}

void estado_atualizar_estoque(int municipio, const int estoque[NUM_ITENS])
{
    if (!municipio_valido(municipio)) return;
    arm_mun_estoque_salvar(municipio, estoque, (long long)time(NULL));
}

/* ---------------------------- fechamento ---------------------------- */

typedef struct { int deve[NUM_MUNICIPIOS]; int prestou[NUM_MUNICIPIOS]; } Balanco;

static void somar_pendencia(const PendenciaReg *p, void *ctx)
{
    Balanco *b = ctx;
    if (municipio_valido(p->mun_origem)) b->deve[p->mun_origem] += p->qtd;
    if (municipio_valido(p->mun_atendimento)) b->prestou[p->mun_atendimento] += p->qtd;
}

static int fechar_em(int *fechadas,int inicio)
{
    if(arm_estado_transacao_iniciar()) return -1;
    int periodo = arm_meta_ler_int("periodo", 1);
    Balanco b;
    memset(&b, 0, sizeof b);
    if(arm_pendencias_listar(PEND_MUNICIPAL, "ABERTA", somar_pendencia, &b)) goto erro_fechamento;

    printf("\n===== FECHAMENTO DO PERÍODO %d =====\n", periodo);
    printf("(ajuste ASSUMIDO: +1 para quem atendeu usuário de fora, -1 para a origem; A CONFIRMAR)\n");
    printf("%-22s %8s %8s %8s\n", "Município", "atendeu", "deve", "ajuste");
    for (int m = 0; m < NUM_MUNICIPIOS; m++) {
        if (b.deve[m] == 0 && b.prestou[m] == 0) continue;
        printf("%-22s %8d %8d %+8d\n", municipio_nome(m), b.prestou[m], b.deve[m], b.prestou[m] - b.deve[m]);
    }

    int n1 = arm_pendencias_mudar_em_lote(PEND_MUNICIPAL, "ABERTA", "FECHADA", periodo);
    int n2 = arm_pendencias_mudar_em_lote(PEND_INTERESTADUAL, "ENVIADA", "FECHADA", periodo);
    /* Autorizações não expiram no fechamento: atendimento confirmado localmente
     * pode chegar atrasado após uma partição de rede. */
    int n3 = 0;
    if(n1<0 || n2<0 || n3<0 || arm_meta_gravar_int("inicio_periodo",inicio) || arm_meta_gravar_int("periodo", periodo + 1) ||
       arm_meta_gravar_int("ultimo_fechado",periodo) || arm_meta_gravar_int("ultima_qtd_fechada",n1+n2)) goto erro_fechamento;
    if(arm_estado_transacao_confirmar()) return -1;
    if (fechadas) *fechadas = (n1 < 0 ? 0 : n1) + (n2 < 0 ? 0 : n2);
    printf("Pendências municipais fechadas: %d | interestaduais fechadas: %d | autorizações não usadas canceladas: %d\n",
           n1 < 0 ? 0 : n1, n2 < 0 ? 0 : n2, n3 < 0 ? 0 : n3);
    printf("Interestaduais ainda ABERTAS (Federação não confirmou) continuam abertas.\n");
    printf("===================================\n\n");
    log_msg("Período %d fechado", periodo);
    return periodo;
erro_fechamento:
    arm_estado_transacao_desfazer();return -1;
}

int estado_fechar_periodo(int *fechadas) { return fechar_em(fechadas,(int)saude_agora()); }
int estado_atualizar_periodo(void)
{
    int inicio=arm_meta_ler_int("inicio_periodo",(int)saude_agora());
    int n=0;
    while(saude_agora()-(long long)inicio>=periodo_duracao()) {
        inicio+=periodo_duracao();
        if(++n>1000000 || fechar_em(NULL,inicio)<0) return -1;
    }
    return 0;
}

/* ------------------------------ telas ------------------------------- */

void estado_imprimir_estoques(void)
{
    printf("\n%-22s %6s %6s %6s %6s  %s\n", "Município", "Influ", "FebreA", "Covid", "Cons", "última sync");
    for (int m = 0; m < NUM_MUNICIPIOS; m++) {
        int e[NUM_ITENS];
        long long quando = 0;
        if (arm_mun_estoque_ler(m, e, &quando) != 1) continue;
        char hora[32] = "nunca (valor inicial)";
        if (quando > 0) {
            time_t t = (time_t)quando;
            struct tm tm_local;
            localtime_r(&t, &tm_local);
            strftime(hora, sizeof hora, "%H:%M:%S", &tm_local);
        }
        printf("%-22s %6d %6d %6d %6d  %s\n", municipio_nome(m), e[ITEM_INFLUENZA],
               e[ITEM_FEBRE_AMARELA], e[ITEM_COVID19], e[ITEM_CONSULTA], hora);
    }
    printf("\n");
}

static void imprimir_pendencia(const PendenciaReg *p, void *ctx)
{
    (void)ctx;
    char curto[32];
    id_formatar_curto(p->usuario_id, curto, sizeof curto);
    if (p->tipo == PEND_MUNICIPAL)
        printf("  #%-3lld MUNICIPAL     origem=%-22s atendimento=%-22s %-22s usuário %-10s %s (período %d)\n",
               p->id, municipio_nome(p->mun_origem), municipio_nome(p->mun_atendimento),
               item_nome(p->item), curto, p->status, p->periodo);
    else
        printf("  #%-3lld INTERESTADUAL origem=UF %-19s atendimento=%-22s %-22s usuário %-10s %s (período %d)\n",
               p->id, uf_sigla((unsigned)p->uf_usuario), municipio_nome(p->mun_atendimento),
               item_nome(p->item), curto, p->status, p->periodo);
}

void estado_imprimir_pendencias(void)
{
    printf("\nPendências (período atual %d):\n", arm_meta_ler_int("periodo", 1));
    arm_pendencias_listar(0, NULL, imprimir_pendencia, NULL);
    printf("\n");
}

static void imprimir_usuario(const UsuarioReg *u, void *ctx)
{
    (void)ctx;
    char curto[32];
    id_formatar_curto(u->id, curto, sizeof curto);
    printf("  %-10s %-20" PRIu64 " %-18s %s\n", curto, u->id, u->nome, municipio_nome(u->municipio));
}

void estado_listar_usuarios(void)
{
    printf("\n  %-10s %-20s %-18s %s\n", "ID curto", "ID 64 bits", "Nome", "Município");
    arm_usuarios_listar(imprimir_usuario, NULL);
    printf("\n");
}
