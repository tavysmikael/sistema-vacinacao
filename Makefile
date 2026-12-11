# Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows.
# Makefile — Sistema Distribuído de Saúde (MG)
#
#   make            compila tudo em bin/
#   make test       testes de ID, SHA-256, TCP e persistência
#   make cenarios   testes de integração com 10 municípios
#   make debug      compila com AddressSanitizer/UBSan
#   make limpar-dados   apaga bancos, logs e FIFOs (recomeça a demo do zero)
#   make clean      apaga bin/ e build/

UNAME := $(shell uname)
CC    ?= cc

# Nosso código: C11 estrito.
CFLAGS  ?= -g -O0
override CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic
# Código GERADO pelo rpcgen usa sintaxe C antiga: compilado sem avisos.
GENFLAGS = -std=gnu11 -w -g -include string.h \
           -Wno-incompatible-pointer-types -Wno-incompatible-function-pointer-types \
           -Wno-implicit-function-declaration
# saude.h (gerado) entra como -isystem para não poluir os avisos do nosso código.
INC     = -isystem build
LDSQL   = -lsqlite3
LDRPC   =

ifeq ($(UNAME),Linux)
  # glibc: expõe POSIX com -std=c11; ONC RPC vem da libtirpc
  override CFLAGS   += -D_DEFAULT_SOURCE
  GENFLAGS += -D_DEFAULT_SOURCE
  INC      += -isystem /usr/include/tirpc
  LDRPC     = -ltirpc
endif

COMMON = src/common/municipios.c src/common/id64.c src/common/servicos.c src/common/util.c src/common/periodo.c src/common/token.c
HASH = src/common/sha256.c src/common/log_doses.c
DB     = src/common/db_sqlite.c
TCP    = src/common/tcp_linhas.c src/common/notificacao.c
# qualquer .h alterado (ex.: config.h) recompila tudo
HEADERS = $(wildcard src/*/*.h)

RPC_GEN_H = build/saude.h
RPC_XDR   = build/saude_xdr.c
RPC_CLNT  = build/saude_clnt.c
RPC_SVC   = build/saude_svc.c

ESTADO_SRC = src/estado/main.c src/estado/estado_logica.c src/estado/estado_rpc.c \
             src/estado/armazenamento_estado_sqlite.c src/estado/federacao.c src/estado/federacao_protocolo.c
MUN_SRC    = src/municipio/main.c src/municipio/atendimento.c src/municipio/cliente_estado.c \
             src/municipio/ipc_servidor.c src/municipio/armazenamento_municipio_sqlite.c

BINS  = bin/estado_mg bin/municipio bin/usuario bin/federacao_mock bin/origem_mock bin/verificar_log bin/painel
TESTS = bin/test_id64 bin/test_sha256 bin/test_persistencia bin/test_tcp bin/test_regras_v2 bin/test_rpc_parcial

.PHONY: all test test-id-variantes test-painel cenarios debug clean limpar-dados

all: $(BINS) $(TESTS)

# ncurses é apenas a apresentação; cada serviço continua em seu próprio processo.
bin/painel: src/painel/main.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $< -lncurses

# ---------- RPC: rpcgen lê saude.x e gera stubs + XDR ----------
$(RPC_GEN_H): src/rpc/saude.x
	@mkdir -p build
	rm -f build/saude.h build/saude_xdr.c build/saude_clnt.c build/saude_svc.c
	cp src/rpc/saude.x build/saude.x
	cd build && rpcgen -h -o saude.h saude.x
	cd build && rpcgen -c -o saude_xdr.c saude.x
	cd build && rpcgen -l -o saude_clnt.c saude.x
	cd build && rpcgen -m -o saude_svc.c saude.x

$(RPC_XDR) $(RPC_CLNT) $(RPC_SVC): $(RPC_GEN_H)

build/%.o: build/%.c $(RPC_GEN_H)
	$(CC) $(GENFLAGS) $(INC) -c $< -o $@

build/rpc_liberar.o: src/rpc/rpc_liberar.c src/rpc/rpc_liberar.h $(RPC_GEN_H)
	$(CC) $(CFLAGS) $(INC) -c $< -o $@

# ---------- executáveis ----------
bin/estado_mg: $(ESTADO_SRC) $(COMMON) $(DB) $(TCP) build/saude_xdr.o build/saude_svc.o $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(INC) -o $@ $(ESTADO_SRC) $(COMMON) $(DB) $(TCP) build/saude_xdr.o build/saude_svc.o $(LDSQL) $(LDRPC)

MUN_RPC = build/saude_xdr.o build/saude_clnt.o build/rpc_liberar.o
bin/municipio: $(MUN_SRC) $(COMMON) $(DB) $(HASH) $(TCP) $(MUN_RPC) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(INC) -o $@ $(MUN_SRC) $(COMMON) $(DB) $(HASH) $(TCP) $(MUN_RPC) $(LDSQL) $(LDRPC)

bin/verificar_log: src/common/verificar_log.c $(HASH) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ src/common/verificar_log.c $(HASH) $(LDSQL)

bin/usuario: src/usuario/main.c $(COMMON) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

bin/federacao_mock: src/federacao_mock/main.c $(COMMON) $(TCP) $(DB) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDSQL)

bin/origem_mock: src/federacao_mock/origem_main.c $(COMMON) $(TCP) $(DB) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDSQL)

bin/test_%: tests/test_%.c $(COMMON) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

bin/test_sha256: tests/test_sha256.c $(HASH) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ tests/test_sha256.c $(HASH)

bin/test_tcp: tests/test_tcp.c src/common/tcp_linhas.c $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ tests/test_tcp.c src/common/tcp_linhas.c

bin/test_persistencia: tests/test_persistencia.c src/estado/estado_logica.c src/estado/armazenamento_estado_sqlite.c src/municipio/armazenamento_municipio_sqlite.c $(COMMON) $(DB) $(HASH) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDSQL)

bin/test_regras_v2: tests/test_regras_v2.c src/estado/estado_logica.c src/estado/armazenamento_estado_sqlite.c src/municipio/armazenamento_municipio_sqlite.c $(COMMON) $(DB) $(HASH) $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^) $(LDSQL)

bin/test_rpc_parcial: tests/test_rpc_parcial.c src/estado/estado_rpc.c src/estado/estado_logica.c src/estado/armazenamento_estado_sqlite.c src/estado/federacao_protocolo.c $(COMMON) $(DB) build/saude_xdr.o build/saude_svc.o $(HEADERS)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(INC) -o $@ $(filter %.c %.o,$^) $(LDSQL) $(LDRPC)

# ---------- testes ----------
test: $(TESTS)
	./bin/test_id64
	./bin/test_sha256
	./bin/test_persistencia
	./bin/test_tcp
	./bin/test_regras_v2
	./bin/test_rpc_parcial

test-id-variantes:
	@mkdir -p bin build
	@set -e; for bits in 13 16; do for ordem in 0 1; do \
	  $(CC) $(CFLAGS) -DMUNICIPIO_BITS=$$bits -DID_ORDEM=$$ordem -o bin/test_id64_$$bits\_$$ordem tests/test_id64.c $(COMMON); \
	  ./bin/test_id64_$$bits\_$$ordem > build/id_$$bits\_$$ordem.out; \
	  printf 'Município %s bits, ordem %s: ' $$bits $$ordem; tail -n 2 build/id_$$bits\_$$ordem.out; \
	done; done

cenarios: all
	./tests/cenarios/rodar_cenarios.sh

test-painel: all
	expect tests/test_painel.exp

debug: clean
	$(MAKE) CFLAGS="-g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer" \
	        GENFLAGS="$(GENFLAGS) -fsanitize=address,undefined"

limpar-dados:
	rm -f data/*.db data/*.log
	rm -f /tmp/sd_saude/*.req /tmp/sd_saude/*.fifo

clean:
	rm -rf bin build
