/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "../src/estado/estado_logica.h"
#include "../src/municipio/armazenamento_municipio.h"
#include "../src/common/id64.h"
#include "../src/common/periodo.h"
#include "../src/common/token.h"
#include "../src/common/db_sqlite.h"
#include "teste.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int numero(sqlite3 *db,const char *sql)
{
    sqlite3_stmt *s=NULL;if(sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return -1;
    int n=sqlite3_step(s)==SQLITE_ROW?sqlite3_column_int(s,0):-1;sqlite3_finalize(s);return n;
}
int main(void)
{
    setenv("SAUDE_AGORA","1000",1);setenv("SAUDE_PERIODO_SEG","10",1);
    char pasta[]="/tmp/saude_v2.XXXXXX";if(!mkdtemp(pasta)) return 2;
    char epath[256],mpath[256];snprintf(epath,sizeof epath,"%s/e.db",pasta);snprintf(mpath,sizeof mpath,"%s/m.db",pasta);
    CHECAR(!estado_iniciar(epath) && !armm_abrir(mpath,0),"abre bancos do ciclo controlado");
    CHECAR(arm_repasse_distribuir(1,500,499)==-1,"lote com consultas insuficientes recusado");
    CHECAR(arm_repasse_distribuir(1,500,500)==1,"federal entrega vacinas e consultas");
    int total[NUM_ITENS],e[NUM_ITENS];arm_repasse_ler(0,total);
    CHECAR(!armm_receber_repasses(1,1000,total),"retira recursos do primeiro período");
    EventoLocal ev;memset(&ev,0,sizeof ev);ev.usuario_id=make_id(UF_MG,1,1);ev.uf_usuario=UF_MG;ev.mun_origem=0;ev.item=3;ev.quando=1000;
    CHECAR(!armm_registrar_atendimento(&ev),"consulta deixa 49 unidades de sobra");
    setenv("SAUDE_AGORA","1011",1);
    CHECAR(!armm_atualizar_periodo(),"município renova período offline pelo relógio");
    armm_estoque_ler(e);
    CHECAR(e[3]==(CONSULTAS_ACUMULAM?49:0),"política configurada de sobra de consultas");
    ev.emergencia=1;ev.quando=1011;
    CHECAR(armm_registrar_atendimento(&ev)==(EMERGENCIA_HABILITADA?0:-1),"política configurada de emergência");
    CHECAR(!estado_atualizar_periodo() && arm_meta_ler_int("periodo",0)==2,"estado renova após duração configurada");
    CHECAR(arm_repasse_distribuir(2,500,500)==1,"novo lote mensal distinto");
    arm_repasse_ler(0,total);CHECAR(!armm_receber_repasses(2,1010,total),"novo crédito não reaproveita sobra vencida");
    armm_estoque_ler(e);
    CHECAR(e[3]==(CONSULTAS_ACUMULAM?(EMERGENCIA_HABILITADA?98:99):(EMERGENCIA_HABILITADA?49:50)),"saldo após quitação de dívida ou acumulação");
    sqlite3 *db=NULL;sqlite3_open(epath,&db);
    arm_estado_transacao_iniciar();int sucesso=1;
    for(int i=0;i<70;i++) if(arm_repasse_compensar(0,5,0)) sucesso=0;
    arm_estado_transacao_confirmar();
    CHECAR(sucesso,"registra 70 transferências pareadas");
    estado_fechar_periodo(NULL);CHECAR(arm_repasse_distribuir(3,500,500)==1,"distribui parcela com débito superior à cota");
    CHECAR(numero(db,"SELECT SUM(total) FROM repasses WHERE item<>3")==1500,"compensação interna conserva exatamente os três lotes federais");
    CHECAR(numero(db,"SELECT SUM(restante) FROM compensacoes")==45,"excesso de débito aguarda recursos da origem");
    if(EMERGENCIA_HABILITADA) {
        AtendimentoReg a;memset(&a,0,sizeof a);a.municipio=0;a.seq=ev.seq;a.usuario_id=ev.usuario_id;a.uf_usuario=ev.uf_usuario;a.mun_origem=0;a.item=3;a.periodo=ev.periodo;a.emergencia=1;a.quando=1011;
        snprintf(a.uid,sizeof a.uid,"%s",ev.uid);
        CHECAR(estado_registrar_atendimento(&a)==1 && estado_registrar_atendimento(&a)==0,"emergência atrasada permanece idempotente");
        CHECAR(numero(db,"SELECT periodo FROM atendimentos LIMIT 1")==2,"sincronização conserva período original após fechamento");
    }
    Token t;memset(&t,0,sizeof t);t.id=1;t.usuario=make_id(UF_SP,8191,1);t.item=0;t.qtd=1;t.uf_atendimento=UF_MG;t.periodo=3;
    strcpy(t.uid,"0123456789abcdef0123456789abcdef");char linha[512];Token lido;
    CHECAR(!token_formatar(&t,linha,sizeof linha) && !token_ler(linha,&lido) && id_mun(lido.usuario)==8191,"token com cabeçalho fixo e município limite");
    strcat(linha,";campo_futuro=valor");CHECAR(!token_ler(linha,&lido),"extensões desconhecidas são ignoradas");
    CHECAR(token_ler("TOKEN 99 1 1 0 1 13",&lido)==-1,"versão desconhecida rejeitada");
    sqlite3 *antigo=NULL;sqlite3_open(":memory:",&antigo);sqlite3_exec(antigo,"CREATE TABLE legado(valor INTEGER)",NULL,NULL,NULL);
    CHECAR(db_validar_versao(antigo)==-1 && numero(antigo,"SELECT COUNT(*) FROM sqlite_master WHERE name='legado'")==1,"banco legado recusado sem apagar tabela");
    sqlite3_close(antigo);
    sqlite3_close(db);armm_fechar();estado_finalizar();unlink(epath);unlink(mpath);rmdir(pasta);
    return RESUMO_TESTES("test_regras_v2");
}
