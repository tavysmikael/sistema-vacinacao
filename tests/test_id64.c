/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/* test_id64.c — cenário L: ID de 64 bits. */
#include <string.h>

#include "../src/common/id64.h"
#include "../src/common/municipios.h"
#include "teste.h"

int main(void)
{
    printf("== test_id64 (ESTADO=%d MUNICIPIO=%d PESSOA=%d bits) ==\n", ESTADO_BITS, MUNICIPIO_BITS, PESSOA_BITS);

    unsigned mun = (unsigned)municipio_para_codigo(MUN_UBERABA);
    uint64_t id = id_gerar(UF_MG, mun, 12345);
    CHECAR(id != 0, "gera ID MG/Uberaba/12345");
    CHECAR(id_estado(id) == UF_MG, "L extrai estado = %u", id_estado(id));
    CHECAR(id_municipio(id) == mun, "L extrai município = %u", id_municipio(id));
    CHECAR(id_pessoa(id) == 12345, "L extrai pessoa = 12345");
    CHECAR(municipio_de_codigo((int)id_municipio(id)) == MUN_UBERABA, "código volta para Uberaba");
    CHECAR(strcmp(uf_sigla(id_estado(id)), "MG") == 0, "UF 13 = MG");
    CHECAR(strcmp(uf_sigla(UF_SP), "SP") == 0, "UF 25 = SP");

    /* limites */
    uint64_t maximo = id_gerar((unsigned)ID_MAX_ESTADO, (unsigned)ID_MAX_MUNICIPIO, ID_MAX_PESSOA);
    CHECAR(maximo == UINT64_MAX, "todos os campos no máximo = 2^64-1");
    CHECAR(id_pessoa(maximo) == ID_MAX_PESSOA && id_estado(maximo) == ID_MAX_ESTADO, "limites recuperados");
    CHECAR(id_gerar(UF_MG, mun, ID_MAX_PESSOA + 1) == 0, "pessoa grande demais -> 0 (inválido)");
    CHECAR(id_gerar((unsigned)ID_MAX_ESTADO + 1, mun, 1) == 0, "estado grande demais -> 0");
    CHECAR(id_gerar(0, mun, 1) == 0, "estado 0 -> inválido");
    CHECAR(id_gerar(UF_MG,0,1)==0 && id_gerar(UF_MG,1,0)==0,"campos zero rejeitados");
    CHECAR(id_gerar(UF_MG,(unsigned)ID_MAX_MUNICIPIO+1,1)==0,"município acima do máximo rejeitado");
    CHECAR(make_id(UF_MG,mun,12345)==id && id_mun(id)==mun,"interfaces make_id e id_mun");
    CHECAR(id_ler("18446744073709551616")==0 && id_ler("-1")==0,"overflow decimal e sinal rejeitados");
    CHECAR(id_ler("13.1.18446744073709551616")==0 && id_ler("13.-1.1")==0,"overflow e sinal nos campos rejeitados");

    /* campos não se misturam */
    uint64_t a = id_gerar(UF_MG, 1, 1), b = id_gerar(UF_MG, 2, 1), c = id_gerar(UF_SP, 1, 1);
    CHECAR(a != b && a != c && b != c, "IDs diferentes para campos diferentes");
    CHECAR(id_municipio(b) == 2 && id_estado(c) == UF_SP && id_pessoa(c) == 1, "campos independentes");

    /* leitura em texto */
    CHECAR(id_ler("13.1.12345") == id, "lê formato curto 13.1.12345");
    char dec[32];
    snprintf(dec, sizeof dec, "%llu", (unsigned long long)id);
    CHECAR(id_ler(dec) == id, "lê formato decimal");
    CHECAR(id_ler("abc") == 0 && id_ler("13.1") == 0 && id_ler("") == 0, "rejeita texto inválido");
    char curto[32];
    id_formatar_curto(id, curto, sizeof curto);
    CHECAR(strcmp(curto, "13.1.12345") == 0, "formata curto: %s", curto);

    id_imprimir(id, stdout);
    return RESUMO_TESTES("test_id64");
}
