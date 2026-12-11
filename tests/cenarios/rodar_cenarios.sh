#!/usr/bin/env bash
# Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows.
# Processos reais e diretórios isolados, compatível com Bash 3.2.
set -eu
RAIZ="$(cd "$(dirname "$0")/../.." && pwd)"
BIN="$RAIZ/bin"
TMP="$(mktemp -d /tmp/saude_it.XXXXXX)"
RPC="${SAUDE_TEST_RPC:-17200}"; FED="${SAUDE_TEST_FED:-19100}"; ORIG="${SAUDE_TEST_ORIG:-19200}"
export SAUDE_FIFO_DIR="$TMP/fifos"
PIDS=""; PASSOU=0
mkdir -p "$SAUDE_FIFO_DIR" "$TMP/data" "$TMP/logs"
cd "$TMP"
encerrar() { for p in $PIDS; do kill "$p" 2>/dev/null || true; done; wait 2>/dev/null || true; echo "Evidências preservadas: $TMP"; }
trap encerrar EXIT
falha() { echo "FALHA: $*"; exit 1; }
ok() { PASSOU=$((PASSOU+1)); echo "OK: $*"; }
sql() { sqlite3 -cmd '.timeout 2000' "$1" "$2"; }
igual() { [ "$2" = "$3" ] || falha "$1: obtido '$2', esperado '$3'"; ok "$1 = $2"; }
contem() { grep -q -- "$3" "$2" || falha "$1 ($2)"; ok "$1"; }
esperar_sql() {
    local i=0
    while [ "$i" -lt 100 ]; do
        if [ -f "$1" ] && [ "$(sql "$1" "$2" 2>/dev/null || true)" = "$3" ]; then return; fi
        sleep 0.1; i=$((i+1))
    done
    falha "timeout SQL: $2, esperado $3"
}
subir() {
    local nome="$1"; shift
    [ -p "ctl_$nome" ] || mkfifo "ctl_$nome"
    "$@" <"ctl_$nome" >>"logs/$nome.log" 2>&1 &
    local pid=$!; PIDS="$PIDS $pid"; eval "PID_$nome=$pid"
    sleep 3600 >"ctl_$nome" & PIDS="$PIDS $!"
}
comando() { printf '%s\n' "$2" >"ctl_$1"; }
usuario() { printf '%b' "$3" | "$BIN/usuario" "$1" "$2" >"$4" 2>&1; }
echo 'Subindo federal, estado, origem simulada e 10 municípios...'
"$BIN/origem_mock" "$ORIG" data/origem.db >logs/origem.log 2>&1 & PIDS="$PIDS $!"
subir fed "$BIN/federacao_mock" "$FED" "127.0.0.1:$ORIG"
subir estado "$BIN/estado_mg" --rpc "$RPC" --fed "127.0.0.1:$FED"
esperar_sql data/estado_mg.db 'select count(*) from usuarios' 20
sleep 0.3
comando fed 5
esperar_sql data/estado_mg.db 'select count(*) from lotes' 1
comando fed 5
MUNICIPIOS='uberaba uberlandia araxa sacramento conceicao_das_alagoas frutal iturama patrocinio monte_carmelo patos_de_minas'
for m in $MUNICIPIOS; do subir "$m" "$BIN/municipio" "$m" --estado "127.0.0.1:$RPC"; done
for m in $MUNICIPIOS; do
    esperar_sql "data/$m.db" 'select sum(quantidade) from estoque' 100
    eval "pid=\$PID_$m"; kill -0 "$pid" || falha "$m saiu"
    comando "$m" 6
done
esperar_sql data/estado_mg.db 'select count(*) from municipios where ultima_sync>0' 10
ok '10 processos municipais vivos, cada um recebeu 50 vacinas e 50 consultas'
igual 'lote repetido não duplica distribuição' "$(sql data/estado_mg.db 'select sum(total) from repasses where item<>3')" 500
usuario uberaba 13.1.1 '2\n0\n0\n' a.out
contem 'a) atendimento na origem' a.out 'ATENDIDO em Uberaba'
igual 'a) estoque 25 -> 24' "$(sql data/uberaba.db 'select quantidade from estoque where item=0')" 24
usuario uberaba 13.1.2 '2\n1\n4\n0\n' b.out
contem 'b) indicação estadual sem grafos' b.out 'Destino com estoque: Frutal'
contem 'b) atendimento no destino' b.out 'ATENDIDO em Frutal'
igual 'b) pendência municipal' "$(sql data/estado_mg.db 'select count(*) from pendencias where tipo=1')" 1
usuario frutal 13.2.1 '3\n0\n' c_interno.out
contem 'c) Uberlândia atendida em Frutal no mesmo estado' c_interno.out 'ATENDIDO em Frutal'
igual 'c) compensação interna não altera lote federal' "$(sql data/estado_mg.db 'select sum(doses) from lotes')" 500
usuario uberaba 25.1.7 '2\n2\n0\n' c.out
contem 'c) pessoa de outro estado' c.out 'ATENDIDO em Uberaba'
comando fed 1
esperar_sql data/origem.db 'select count(*) from caixa_municipal' 1
esperar_sql data/estado_mg.db "select count(*) from pendencias where tipo=2 and status='ENVIADA'" 1
contem 'c) estado e município de origem notificados' logs/origem.log 'MUNICÍPIO DE ORIGEM 1 notificado'
igual 'd) origem externa tem cota seguinte 49' "$(sql data/origem.db 'select cota_seguinte from debitos')" 49
comando fed 1
sleep 0.3
igual 'd) token reenviado não duplica débito' "$(sql data/origem.db 'select sum(qtd) from debitos')" 1
igual 'h) federal mantém ciência persistente do token' "$(sql data/federal_mock.db 'select count(*) from tokens')" 1
contem 'h) federal recebe fotografia das pendências' logs/fed.log 'SYNC 0'
kill "$PID_estado"; wait "$PID_estado" || true
usuario uberaba 13.1.1 '2\n2\n0\n' d.out
contem 'd) atende com estado desligado' d.out PENDENTE_SINCRONIZACAO
igual 'd) evento retido localmente' "$(sql data/uberaba.db "select count(*) from eventos where status='PENDENTE_SINCRONIZACAO'")" 1
ANTES="$(sql data/estado_mg.db 'select count(*) from atendimentos')"
subir estado "$BIN/estado_mg" --rpc "$RPC" --fed "127.0.0.1:$FED"
esperar_sql data/uberaba.db "select count(*) from eventos where status='PENDENTE_SINCRONIZACAO'" 0
igual 'd) só um evento acrescentado' "$(sql data/estado_mg.db 'select count(*) from atendimentos')" "$((ANTES+1))"
sql data/uberaba.db "update eventos set status='PENDENTE_SINCRONIZACAO'"
comando uberaba 6
esperar_sql data/uberaba.db "select count(*) from eventos where status='PENDENTE_SINCRONIZACAO'" 0
igual 'd) reenvio não duplica doses' "$(sql data/estado_mg.db 'select count(*) from atendimentos')" "$((ANTES+1))"
ENTRADAS=''
for tipo in 0 2; do
    i=0; while [ "$i" -lt 25 ]; do ENTRADAS="${ENTRADAS}2\n${tipo}\n"; i=$((i+1)); done
done
i=0; while [ "$i" -lt 50 ]; do ENTRADAS="${ENTRADAS}3\n"; i=$((i+1)); done
ENTRADAS="${ENTRADAS}2\n0\n3\n0\n"
usuario uberlandia 13.2.1 "$ENTRADAS" e.out
igual 'e) exatamente 50 vacinas' "$(sql data/uberlandia.db 'select count(*) from eventos where item<>3')" 50
igual 'e) exatamente 50 consultas' "$(sql data/uberlandia.db 'select count(*) from eventos where item=3')" 50
igual 'e) estoque zerado, nunca negativo' "$(sql data/uberlandia.db 'select sum(quantidade) from estoque')" 0
comando uberlandia 6
igual 'e) repasse repetido não libera cota adicional' "$(sql data/uberlandia.db 'select count(*) from eventos')" 100
usuario uberlandia 13.2.1 '9\n3\n0\n' g.out
contem 'g) emergência atendida sem estoque' g.out EMERGENCIAL
igual 'g) dívida emergencial persistente' "$(sql data/uberlandia.db 'select qtd from dividas where item=3')" 1
comando fed 3
esperar_sql data/estado_mg.db "select valor from meta where chave='periodo'" 2
contem 'f) compensação aparece no balanço' logs/estado.log ajuste
comando fed 5
esperar_sql data/estado_mg.db 'select count(*) from lotes' 2
igual 'f) origem recebe 24 doses influenza, acumulando 49' "$(sql data/estado_mg.db 'select total from repasses where municipio=0 and item=0')" 49
igual 'f) prestador recebe 11, acumulando 21' "$(sql data/estado_mg.db 'select total from repasses where municipio=5 and item=1')" 21
comando uberlandia 6
esperar_sql data/uberlandia.db 'select quantidade from estoque where item=3' 48
ok 'f) renovação mensal concede 50 menos compensação e dívida'
igual 'f) dívida quitada pelo lote seguinte' "$(sql data/uberlandia.db 'select qtd from dividas where item=3')" 0
igual 'd) ressarcimento externo autorizado por token, separado do lote base' "$(sql data/estado_mg.db 'select sum(total) from repasses where item<>3')" 1001
"$BIN/verificar_log" data/uberaba.db 0
ok 'cadeia SHA-256 válida'
cp data/uberaba.db data/adulterado.db
if sql data/adulterado.db 'update eventos set item=3 where seq=1' >imutavel.out 2>&1; then falha 'trigger permitiu alteração'; fi
ok 'trigger impede alteração'
sql data/adulterado.db 'drop trigger eventos_sem_edicao; update eventos set item=3 where seq=1'
if "$BIN/verificar_log" data/adulterado.db 0 >integridade.out 2>&1; then falha 'verificador aceitou adulteração'; fi
contem 'verificador detecta adulteração' integridade.out 'INTEGRIDADE FALHOU'
echo "RESULTADO: $PASSOU verificações, 0 falhas"
