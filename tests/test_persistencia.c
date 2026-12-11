/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "../src/estado/estado_logica.h"
#include "../src/municipio/armazenamento_municipio.h"
#include "../src/common/id64.h"
#include "../src/common/periodo.h"
#include "teste.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char pasta[]="/tmp/saude_unit.XXXXXX";
    if(!mkdtemp(pasta)) return 2;
    char estado[256],mun[256];snprintf(estado,sizeof estado,"%s/estado.db",pasta);snprintf(mun,sizeof mun,"%s/mun.db",pasta);
    CHECAR(estado_iniciar(estado)==0,"abre estado e cadastro");
    CHECAR(arm_repasse_distribuir(1,500,500)==1 && arm_repasse_distribuir(1,500,500)==0,"lote federal idempotente");
    CHECAR(armm_abrir(mun,0)==0,"abre município sem criar doses");
    int e[NUM_ITENS],total[NUM_ITENS];armm_estoque_ler(e);
    CHECAR(estoque_total_vacinas(e)==0,"estoque nasce zerado");
    arm_repasse_ler(0,total);
    CHECAR(!armm_receber_repasses(1,saude_agora(),total) && !armm_receber_repasses(1,saude_agora(),total),"recebe e repete repasse");
    armm_estoque_ler(e);CHECAR(estoque_total_vacinas(e)==50 && e[3]==50,"repasse não duplica estoque");
    EventoLocal ev;memset(&ev,0,sizeof ev);ev.usuario_id=make_id(UF_MG,1,1);ev.uf_usuario=UF_MG;ev.mun_origem=0;ev.quando=1;
    int feitos=0;
    for(int item=0;item<NUM_ITENS;item++) {
        ev.item=item;
        for(int i=0;i<e[item];i++) if(!armm_registrar_atendimento(&ev)) feitos++;
        CHECAR(armm_registrar_atendimento(&ev)==1,"rejeita esgotamento do item %d",item);
    }
    CHECAR(feitos==100,"50 vacinas e 50 consultas atendidas");
    arm_repasse_ler(0,total);armm_receber_repasses(1,saude_agora(),total);armm_estoque_ler(e);
    CHECAR(estoque_total_vacinas(e)==0 && e[3]==0,"reenvio não permite ultrapassar cota");

    AtendimentoReg a;memset(&a,0,sizeof a);a.municipio=5;a.seq=1;a.periodo=1;a.usuario_id=make_id(UF_MG,1,1);a.uf_usuario=UF_MG;a.mun_origem=0;a.item=0;a.quando=1;
    strcpy(a.uid,"00000000000000000000000000000001");
    a.usuario_id=make_id(UF_MG,1,9999);
    CHECAR(estado_registrar_atendimento(&a)==-1,"evento de usuário local sem cadastro recusado");
    a.usuario_id=make_id(UF_MG,1,1);
    sqlite3 *db=NULL;sqlite3_open(estado,&db);
    sqlite3_exec(db,"CREATE TRIGGER falha BEFORE INSERT ON pendencias BEGIN SELECT RAISE(ABORT,'falha injetada'); END",NULL,NULL,NULL);
    CHECAR(estado_registrar_atendimento(&a)==-1 && arm_atendimento_contar()==0,"falha de pendência reverte atendimento");
    sqlite3_exec(db,"DROP TRIGGER falha",NULL,NULL,NULL);
    CHECAR(estado_registrar_atendimento(&a)==1 && estado_registrar_atendimento(&a)==0,"reenvio recupera falha e deduplica");
    a.item=2;CHECAR(estado_registrar_atendimento(&a)==-1,"UID com conteúdo diferente recusado");a.item=0;
    CHECAR(estado_fechar_periodo(NULL)==1 && arm_repasse_distribuir(2,500,500)==1,"fecha período e recebe lote seguinte");
    arm_repasse_ler(0,total);CHECAR(total[0]==49,"origem: 25 + 24 após compensação");
    arm_repasse_ler(5,total);CHECAR(total[0]==41,"prestador: 20 + 21 após compensação");
    uint64_t id=0;CHECAR(estado_cadastrar_usuario("CPF limite",0,999999999,&id)==EST_OK,"CPF base máximo cabe em uint32");
    CHECAR(estado_cadastrar_usuario("Duplicado",0,999999999,&id)==EST_ERRO,"CPF base duplicado rejeitado");
    CHECAR(estado_cadastrar_usuario("Fora da faixa",0,1000000000,&id)==EST_INVALIDO,"CPF acima de nove dígitos rejeitado");
    sqlite3_close(db);armm_fechar();estado_finalizar();
    unlink(estado);unlink(mun);rmdir(pasta);
    return RESUMO_TESTES("test_persistencia");
}
