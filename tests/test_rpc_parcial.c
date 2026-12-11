/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "../src/estado/estado_rpc.h"
#include "../src/estado/estado_logica.h"
#include "../src/common/id64.h"
#include "../src/estado/federacao_protocolo.h"
#include "teste.h"
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
int main(void)
{
    char pasta[]="/tmp/saude_rpc.XXXXXX";if(!mkdtemp(pasta)) return 2;
    char caminho[256];snprintf(caminho,sizeof caminho,"%s/e.db",pasta);
    if(estado_iniciar(caminho)) return 2;
    evento_rpc e[2];memset(e,0,sizeof e);
    for(int i=0;i<2;i++) {
        e[i].seq=i+1;e[i].usuario_id=make_id(UF_MG,1,1);e[i].uf_usuario=UF_MG;
        e[i].mun_origem=0;e[i].item=0;e[i].periodo=1;e[i].chave="";e[i].quando=1;
    }
    e[0].uid="00000000000000000000000000000001";e[1].uid="UID_INVALIDO";
    lote_sync lote;memset(&lote,0,sizeof lote);lote.municipio=0;lote.pendentes=2;
    lote.eventos.eventos_val=e;lote.eventos.eventos_len=2;
    resp_sync *r=sincronizar_1_svc(&lote,NULL);
    CHECAR(r->status==ST_ERRO && r->confirmados.confirmados_len==1 && r->confirmados.confirmados_val[0]==1,"ACK individual do evento válido mesmo quando outro é recusado");
    r=sincronizar_1_svc(&lote,NULL);
    CHECAR(r->confirmados.confirmados_len==1 && arm_atendimento_contar()==1,"reenvio do lote parcialmente inválido não duplica o evento válido");
    CHECAR(fedp_interpretar("LOTE 1 500 500 lixo").tipo==FED_MSG_DESCONHECIDA && fedp_interpretar("ACK 1 lixo").tipo==FED_MSG_DESCONHECIDA,"comandos com campos excedentes são recusados");
    CHECAR(fedp_interpretar("FECHAMENTO 9999999999999999999999999").tipo==FED_MSG_DESCONHECIDA,"overflow no protocolo federal é recusado");
    estado_finalizar();unlink(caminho);rmdir(pasta);return RESUMO_TESTES("test_rpc_parcial");
}
