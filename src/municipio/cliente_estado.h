/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/*
 * cliente_estado.h — lado CLIENTE do RPC (Município -> Estado).
 *
 * Esconde o ONC RPC do resto do município. Se uma chamada falha
 * (Estado desligado, timeout), o município passa a OFFLINE e as funções
 * retornam CE_OFFLINE; nenhuma delas trava o processo.
 */
#ifndef CLIENTE_ESTADO_H
#define CLIENTE_ESTADO_H

#include <stddef.h>
#include <stdint.h>

#include "../common/municipios.h"
#include "armazenamento_municipio.h"

#define CE_OFFLINE (-1)   /* demais retornos = códigos ST_* de saude.x */

typedef struct {
    int destino;
    char chave[24];
} ResultadoBusca;

/* Define endpoint host/porta e identidade municipal; não conecta, sem retorno. */
void ce_configurar(const char *host, int porta, int municipio);
/* Libera cliente RPC e socket próprios ao encerrar; sem parâmetros/retorno. */
void ce_finalizar(void);
/* Retorna 1 se a última comunicação teve sucesso e não há queda simulada. */
int  ce_online(void);
/* Habilita/desabilita queda conforme ligado; desconecta ao habilitar, sem retorno. */
void ce_simular_queda(int ligado);     /* 1 = finge que a rede caiu */
/* Retorna a opção local de simulação de falha (0/1), sem acesso à rede. */
int  ce_queda_simulada(void);

/* Consulta id no estado e preenche out; retorna ST_* ou CE_OFFLINE. */
int ce_consultar_usuario(uint64_t id, UsuarioCache *out);
/* Envia nome/CPF base e preenche id_out; retorna status ST_* ou CE_OFFLINE. */
int ce_cadastrar(const char *nome, uint32_t cpf_base, uint64_t *id_out);
/* Busca destino de item para usuário; preenche out; retorna ST_* ou CE_OFFLINE. */
int ce_buscar(int item, uint64_t usuario_id, ResultadoBusca *out);
/* Valida chave/usuário/item; preenche origem e msg limitada a tam; ST_* ou CE_OFFLINE. */
int ce_validar(const char *chave, uint64_t usuario_id, int item, int *mun_origem, char *msg, size_t tam);

/* Envia eventos pendentes + estoque atual. Retorna quantos foram confirmados, ou CE_OFFLINE. */
int ce_sincronizar(void);

#endif
