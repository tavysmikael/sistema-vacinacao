/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * estado_rpc.c — lado SERVIDOR do RPC (Município -> Estado).
 *
 * O despachante gerado pelo rpcgen (saude_svc.c) recebe a chamada pela rede,
 * decodifica o argumento com XDR e chama a função *_1_svc correspondente aqui.
 * Estas funções só convertem tipos RPC <-> tipos da lógica e chamam estado_logica.c.
 *
 * Os resultados são "static": o despachante codifica o resultado DEPOIS que a
 * função retorna, então ele precisa continuar existindo.
 */
#include "estado_rpc.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../common/id64.h"
#include "../common/util.h"
#include "estado_logica.h"

/* Variáveis que o saude_svc.c gerado com "rpcgen -m" espera que existam. */
int _rpcpmstart = 0;
int _rpcfdtype = 0;
int _rpcsvcdirty = 0;

/* ------------------------- 1. CONSULTAR_USUARIO ------------------------- */

/* Consulta ID em argp; req é contexto RPC não utilizado; devolve resultado estático. */
resp_usuario *consultar_usuario_1_svc(uid64 *argp, struct svc_req *req)
{
    static resp_usuario res;
    static char nome[RPC_MAX_NOME + 1];
    UsuarioReg u;
    (void)req;

    memset(&u, 0, sizeof u);
    res.status = estado_consultar_usuario(*argp, &u);
    snprintf(nome, sizeof nome, "%s", u.nome);
    res.usuario.id = u.id;
    res.usuario.nome = nome;
    res.usuario.uf = u.uf;
    res.usuario.municipio = u.municipio;

    char curto[32];
    id_formatar_curto(*argp, curto, sizeof curto);
    log_msg("RPC CONSULTAR_USUARIO %s -> %s", curto,
            res.status == ST_OK ? nome : res.status == ST_EXTERNO ? "EXTERNO (outra UF)" : "não encontrado");
    return &res;
}

/* ------------------------- 2. CADASTRAR_USUARIO ------------------------- */

/* Cadastra dados em argp; req não utilizado; devolve status/ID em memória estática. */
resp_cadastro *cadastrar_usuario_1_svc(pedido_cadastro *argp, struct svc_req *req)
{
    static resp_cadastro res;
    (void)req;
    res.id = 0;
    res.status = estado_cadastrar_usuario(argp->nome, argp->municipio, argp->cpf_base, &res.id);
    return &res;
}

/* ------------------------ 3. BUSCAR_ATENDIMENTO ------------------------- */

/* Busca destino para argp; req não utilizado; retorna destino/autorização estáticos. */
resp_busca *buscar_atendimento_1_svc(pedido_busca *argp, struct svc_req *req)
{
    static resp_busca res;
    static char chave[RPC_MAX_CHAVE + 1];
    ResultadoEncaminhamento r;
    (void)req;

    log_msg("RPC BUSCAR_ATENDIMENTO de %s", municipio_nome(argp->origem));
    memset(&r, 0, sizeof r);
    chave[0] = '\0';
    res.status = estado_buscar_atendimento(argp->origem, argp->item, argp->usuario_id, &r, chave, sizeof chave);
    res.destino = r.destino;
    res.chave = chave;
    return &res;
}

/* ------------------------ 4. VALIDAR_AUTORIZACAO ------------------------ */

/* Confere autorização em argp; req não utilizado; retorna status/mensagem estáticos. */
resp_validacao *validar_autorizacao_1_svc(pedido_validacao *argp, struct svc_req *req)
{
    static resp_validacao res;
    static char msg[RPC_MAX_MSG + 1];
    (void)req;

    log_msg("RPC VALIDAR_AUTORIZACAO %s em %s", argp->chave, municipio_nome(argp->municipio));
    res.mun_origem = -1;
    res.status = estado_validar_autorizacao(argp->chave, argp->usuario_id, argp->municipio, argp->item,
                                            &res.mun_origem, msg, sizeof msg);
    res.mensagem = msg;
    return &res;
}

/* ---------------------------- 5. SINCRONIZAR ---------------------------- */

/* Persiste lote argp e responde ACKs/repasses; req não utilizado; resultado estático. */
resp_sync *sincronizar_1_svc(lote_sync *argp, struct svc_req *req)
{
    static resp_sync res;
    static int confirmados[RPC_MAX_EVENTOS];
    u_int n = 0;
    (void)req;

    res.status = ST_OK;
    res.periodo = arm_meta_ler_int("periodo",1);
    res.inicio_periodo=arm_meta_ler_int("inicio_periodo",0);
    for(int j=0;j<RPC_NUM_ITENS;j++) res.repasses[j]=0;
    if(!municipio_valido(argp->municipio)) {
        res.status=ST_INVALIDO;res.confirmados.confirmados_len=0;res.confirmados.confirmados_val=confirmados;
        return &res;
    }
    long long soma=0; /* evita overflow mesmo ao receber inteiros de estoque inválidos */
    for(int j=0;j<RPC_NUM_ITENS;j++) {
        int cota=item_eh_vacina(j)?VACINAS_POR_MUNICIPIO:CONSULTAS_POR_PERIODO;
        if(argp->estoque[j]<0 || (!(j==ITEM_CONSULTA && CONSULTAS_ACUMULAM) && argp->estoque[j]>cota)) res.status=ST_INVALIDO;
        if(item_eh_vacina(j)) soma+=argp->estoque[j];
    }
    if(soma>VACINAS_POR_MUNICIPIO || res.status!=ST_OK) {
        res.status=ST_INVALIDO;res.confirmados.confirmados_len=0;res.confirmados.confirmados_val=confirmados;
        return &res;
    }
    if(arm_repasse_ler(argp->municipio,res.repasses)) res.status=ST_ERRO;
    for (u_int i = 0; i < argp->eventos.eventos_len && i < RPC_MAX_EVENTOS; i++) {
        const evento_rpc *e = &argp->eventos.eventos_val[i];
        AtendimentoReg a;
        memset(&a, 0, sizeof a);
        snprintf(a.uid, sizeof a.uid, "%s", e->uid);
        a.municipio = argp->municipio;
        a.seq = e->seq;
        a.usuario_id = e->usuario_id;
        a.uf_usuario = e->uf_usuario;
        a.mun_origem = e->mun_origem;
        a.item = e->item;
        a.periodo=e->periodo;a.emergencia=e->emergencia;
        snprintf(a.chave, sizeof a.chave, "%s", e->chave ? e->chave : "");
        a.quando = (long long)e->quando;

        /* novo (1) ou repetido (0) são ambos "recebidos": confirmamos os dois */
        if (estado_registrar_atendimento(&a) >= 0) confirmados[n++] = e->seq;
        else res.status = ST_ERRO;
    }
    estado_atualizar_estoque(argp->municipio, argp->estoque);
    char meta[48];snprintf(meta,sizeof meta,"pendentes_%d",argp->municipio);
    if(argp->pendentes<0 || argp->pendentes<(int)n ||
       arm_meta_gravar_int(meta,argp->pendentes-(int)n)) res.status=ST_ERRO;

    if (argp->eventos.eventos_len > 0)
        log_msg("RPC SINCRONIZAR %s: %u evento(s) recebido(s), %u confirmado(s)",
                municipio_nome(argp->municipio), argp->eventos.eventos_len, n);
    res.confirmados.confirmados_len = n;
    res.confirmados.confirmados_val = confirmados;
    return &res;
}

/* ------------------------- inicialização do servidor -------------------- */

int estado_rpc_iniciar(int porta)
{
    /* Socket TCP comum, em porta FIXA. */
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket RPC"); return -1; }
    int sim = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &sim, sizeof sim);

    struct sockaddr_in end;
    memset(&end, 0, sizeof end);
    end.sin_family = AF_INET;
    end.sin_addr.s_addr = htonl(INADDR_ANY);
    end.sin_port = htons((uint16_t)porta);
    if (bind(sock, (struct sockaddr *)&end, sizeof end) < 0) {
        perror("bind RPC (a porta já está em uso? outro estado_mg aberto?)");
        close(sock);
        return -1;
    }

    /* libtirpc espera um socket já em escuta quando ele é fornecido pelo
     * chamador; o RPC nativo do macOS fazia isso implicitamente. */
    if(listen(sock,SOMAXCONN)<0) { perror("listen RPC");close(sock);return -1; }

    /* Transforma o socket num "transporte" ONC RPC sobre TCP. */
    SVCXPRT *transp = svctcp_create(sock, 0, 0);
    if (transp == NULL) { fprintf(stderr, "svctcp_create falhou\n"); close(sock); return -1; }

    /* Último argumento 0 = NÃO anunciar no portmapper/rpcbind (porta fixa). */
    if (!svc_register(transp, SAUDE_PROG, SAUDE_V1, saude_prog_1, 0)) {
        fprintf(stderr, "svc_register falhou\n");
        /* Cabeçalho RPC do macOS declara callback sem protótipo; explicita-o. */
        ((void (*)(SVCXPRT *))transp->xp_ops->xp_destroy)(transp);
        return -1;
    }
    log_msg("Servidor RPC (ONC RPC/XDR) ouvindo na porta TCP %d — programa 0x%x versão %d",
            porta, (unsigned)SAUDE_PROG, (int)SAUDE_V1);
    return 0;
}
