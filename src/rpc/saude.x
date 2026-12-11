/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * saude.x — interface RPC entre MUNICÍPIO (cliente) e ESTADO (servidor).
 *
 * O rpcgen lê este arquivo e gera:
 *   saude.h       structs em C + protótipos
 *   saude_xdr.c   funções XDR (convertem as structs para bytes neutros na rede)
 *   saude_clnt.c  stubs do cliente (o município chama como função local)
 *   saude_svc.c   despachante do servidor (chama nossas funções *_svc no Estado)
 *
 * Apenas 5 procedimentos.
 * "Registrar atendimento" e "registrar pendência" viajam como eventos dentro de SINCRONIZAR.
 */

const RPC_MAX_NOME    = 64;
const RPC_MAX_CHAVE   = 24;
const RPC_MAX_EVENTOS = 32;   /* eventos por lote de sincronização */
const RPC_MAX_MSG     = 128;
const RPC_NUM_ITENS   = 4;    /* = NUM_ITENS em servicos.h */

/* Códigos de status usados nas respostas */
const ST_OK             = 0;
const ST_NAO_ENCONTRADO = 1;
const ST_EXTERNO        = 2;  /* usuário de outra UF: Estado não tem o cadastro */
const ST_SEM_DESTINO    = 3;  /* nenhum município com o serviço */
const ST_INVALIDO       = 4;  /* autorização/pedido inválido */
const ST_ERRO           = 9;

typedef unsigned hyper uid64;   /* ID de 64 bits (mesmo nome em macOS e Linux) */

struct usuario_rpc {
    uid64 id;
    string nome<RPC_MAX_NOME>;
    int uf;
    int municipio;            /* índice 0..9 (para outra UF: código bruto do ID) */
};

struct resp_usuario {
    int status;
    usuario_rpc usuario;
};

struct pedido_cadastro {
    string nome<RPC_MAX_NOME>;
    unsigned int cpf_base;    /* nove dígitos-base; não inclui os verificadores */
    int municipio;            /* índice 0..9 */
};

struct resp_cadastro {
    int status;
    uid64 id;
};

struct pedido_busca {
    int origem;               /* município que não tem o serviço */
    int item;                 /* ver servicos.h */
    uid64 usuario_id;
};

struct resp_busca {
    int status;
    int destino;
    string chave<RPC_MAX_CHAVE>;
};

struct pedido_validacao {
    string chave<RPC_MAX_CHAVE>;
    uid64 usuario_id;
    int municipio;            /* quem vai atender */
    int item;
};

struct resp_validacao {
    int status;
    int mun_origem;
    string mensagem<RPC_MAX_MSG>;
};

struct evento_rpc {
    string uid<32>;           /* identidade estável; sequência serve apenas para ACK local */
    int seq;                  /* número local do evento no município */
    uid64 usuario_id;
    int uf_usuario;
    int mun_origem;           /* município de cadastro do usuário */
    int item;
    string chave<RPC_MAX_CHAVE>;  /* "" se atendimento local */
    int periodo;
    int emergencia;
    hyper quando;             /* time_t */
};

struct lote_sync {
    int municipio;
    int pendentes;
    int estoque[RPC_NUM_ITENS];
    evento_rpc eventos<RPC_MAX_EVENTOS>;
};

struct resp_sync {
    int status;
    int periodo;
    hyper inicio_periodo;
    int repasses[RPC_NUM_ITENS]; /* direitos acumulados; reenvio não repõe duas vezes */
    int confirmados<RPC_MAX_EVENTOS>;   /* seq dos eventos gravados no Estado */
};

program SAUDE_PROG {
    version SAUDE_V1 {
        resp_usuario   CONSULTAR_USUARIO(uid64)   = 1;
        resp_cadastro  CADASTRAR_USUARIO(pedido_cadastro)  = 2;
        resp_busca     BUSCAR_ATENDIMENTO(pedido_busca)    = 3;
        resp_validacao VALIDAR_AUTORIZACAO(pedido_validacao) = 4;
        resp_sync      SINCRONIZAR(lote_sync)              = 5;
    } = 1;
} = 0x31230001;
