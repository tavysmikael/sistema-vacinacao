/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
#include "../src/common/sha256.h"
#include "teste.h"
#include <string.h>
int main(void)
{
    char h[65];
    sha256_hex("",0,h);
    CHECAR(!strcmp(h,"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),"SHA-256 vazio");
    sha256_hex("abc",3,h);
    CHECAR(!strcmp(h,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),"SHA-256 abc");
    const char *longo="abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256_hex(longo,strlen(longo),h);
    CHECAR(!strcmp(h,"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),"SHA-256 padding em dois blocos");
    char milhao[1000000];memset(milhao,'a',sizeof milhao);sha256_hex(milhao,sizeof milhao,h);
    CHECAR(!strcmp(h,"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"),"SHA-256 um milhão de a");
    return RESUMO_TESTES("test_sha256");
}
