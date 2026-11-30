<!-- Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. -->
# Sistema distribuído de vacinação e consultas — CMP1896

Simulação acadêmica em C inspirada no SUS: a União entrega doses ao estado de Minas Gerais, que distribui direitos de repasse a dez municípios. Cada município é um processo independente, mantém seu estoque, consulta o cadastro estadual e registra vacinas e consultas em SQLite. Quando perde contato com o estado, atende usuários previamente conhecidos e guarda eventos para sincronização posterior.

O federal real pertence ao professor. Os programas `federacao_mock` e `origem_mock` são simuladores para testar nosso estado. Não há grafos, distâncias nem comunicação entre municípios.

## Arquitetura

```text
                    FEDERAL DO PROFESSOR
                    (fora deste projeto)
                              |
             substituído nos testes por TCP textual
                              |
                    +------------------+
                    | federacao_mock   |
                    +------------------+
                       |            |
             TCP       |            | TCP: notificação e ACK
                       v            v
               +--------------+  +----------------------------+
               | estado_mg    |  | origem_mock                |
               | cadastro    |  | estado de origem simulado  |
               | repasses    |  | + caixa municipal SQLite   |
               | pendências  |  +----------------------------+
               +--------------+
                 | | ... |                 10 conexões independentes
                 | ONC/Sun RPC sobre TCP, XDR e porta fixa
                 v v     v
              +-----+ +-----+       +-----+
              | UBA | | UDI |  ...  | PAT |  processos municipio
              +-----+ +-----+       +-----+
                 |       |             |
              SQLite próprio: estoque, cache, eventos e cadeia SHA-256
                 ^
                 | FIFO local (IPC, mesma máquina)
              usuario
```

`origem_mock` representa outro estado e a entrega à caixa persistente de seu município. A caixa não é um décimo primeiro processo municipal completo; é um receptor de teste. Os dez municípios de MG são processos reais e usam exclusivamente RPC para falar com o estado.

## Dependências e compilação

Plataformas suportadas: Linux e Unix/macOS, com C11, APIs POSIX, SQLite 3.24 ou superior e `rpcgen`. Não funciona em Windows nativo.

### Linux, Debian/Ubuntu

```sh
sudo apt update
sudo apt install build-essential rpcsvc-proto libtirpc-dev sqlite3 libsqlite3-dev
make
```

O Makefile detecta `uname=Linux`, usa `/usr/include/tirpc` e liga `-ltirpc`. `rpcbind` pode ser instalado com `sudo apt install rpcbind`, mas **não precisa estar executando**: cliente e servidor usam uma porta fixa explicitamente configurada.

### macOS

```sh
xcode-select --install
make
```

As Command Line Tools fornecem compilador, Make, `rpcgen`, RPC nativo e SDK SQLite. Não se usa libtirpc no macOS. Se precisar do cliente SQLite pelo Homebrew:

```sh
brew install sqlite
```

A compilação padrão habilita `-std=c11 -Wall -Wextra -Wpedantic`. Apenas arquivos realmente gerados pelo `rpcgen` são compilados com `-w`; o auxiliar RPC escrito à mão recebe todos os avisos.

```sh
make -j2          # executáveis em bin/, arquivos gerados em build/
make clean       # remove apenas bin/ e build/
```

## Execução passo a passo

Execute os comandos a partir da raiz do projeto, em terminais separados. Bancos e logs são criados em `data/`; bancos de demonstração são preenchidos com duas pessoas por município, com IDs `13.<código>.1` e `13.<código>.2`.

1. Receptor do estado de origem simulado, necessário para confirmar notificações interestaduais:

   ```sh
   mkdir -p data
   ./bin/origem_mock 9200 data/origem.db
   ```

2. Federal simulado, com porta de escuta e endpoint do receptor de origem:

   ```sh
   ./bin/federacao_mock 9000 127.0.0.1:9200
   ```

3. Estado de MG, servidor RPC municipal e cliente TCP federal:

   ```sh
   ./bin/estado_mg --rpc 7100 --fed 127.0.0.1:9000 --db data/estado_mg.db
   ```

   Os argumentos prevalecem sobre [config/estado.conf](config/estado.conf). Sem argumentos, são usadas essas portas e esse banco.

4. No menu do **federal**, selecione `5` para entregar o lote do período: 500 vacinas, repartidas entre os dez municípios. O estado concede também 50 consultas por município. Repetir `5` no mesmo período não duplica o lote. Sem esse passo os estoques permanecem zerados.

5. Abra um processo para cada município, em dez terminais:

   ```sh
   ./bin/municipio uberaba --estado 127.0.0.1:7100
   ./bin/municipio uberlandia --estado 127.0.0.1:7100
   ./bin/municipio araxa --estado 127.0.0.1:7100
   ./bin/municipio sacramento --estado 127.0.0.1:7100
   ./bin/municipio conceicao_das_alagoas --estado 127.0.0.1:7100
   ./bin/municipio frutal --estado 127.0.0.1:7100
   ./bin/municipio iturama --estado 127.0.0.1:7100
   ./bin/municipio patrocinio --estado 127.0.0.1:7100
   ./bin/municipio monte_carmelo --estado 127.0.0.1:7100
   ./bin/municipio patos_de_minas --estado 127.0.0.1:7100
   ```

   O programa sincroniza periodicamente, a cada cinco segundos. Opção `6` força sincronização; `7` simula queda/volta da conexão. Um lock impede dois processos com a mesma identidade municipal no mesmo diretório de FIFOs.

6. Use o cliente de uma pessoa:

   ```sh
   ./bin/usuario uberaba 13.1.1
   ```

   Menu: `2` vacina, `3` consulta, `4` viajar com autorização, `5` consultar cadastro, `6` cadastrar informando nome e CPF base, `7` estoque. Vacinas: `0` influenza, `1` febre amarela, `2` COVID-19.

7. Para demonstrar encaminhamento, peça febre amarela em Uberaba com `13.1.2`. Sua parcela inicial não contém essa vacina: o estado indica Frutal. No cliente, selecione `4` para apresentar a autorização no destino. A pessoa viaja; os municípios não se conectam entre si.

8. Para demonstrar offline, consulte primeiro um usuário (`5`) para criar cache, desligue o estado ou use a opção municipal `7`, e peça uma vacina disponível. O evento fica pendente. Reinicie o estado ou desative a queda e selecione `6` no município. Não é possível cadastrar pessoa nova ou validar encaminhamento sem contato com o estado.

9. No federal, `1` consulta sincronizações e envia pendências interestaduais à origem; `3` fecha o período. Depois de fechar, `5` entrega o lote seguinte com compensações. A opção estadual `7` também inicia o envio das notificações. Se a origem estiver indisponível, a pendência permanece aberta e pode ser reenviada.

Todas as portas aceitas são de 1025 a 65535. Os padrões são RPC `7100`, federal `9000` e origem simulada `9200`. Os argumentos do receptor são `[porta] [banco]`. O federal recebe `[porta] [host_origem:porta]`.

O usuário e seu município devem compartilhar a máquina e o diretório de FIFOs; os municípios e o estado podem usar hosts distintos. Para isolar execuções locais, defina o mesmo `SAUDE_FIFO_DIR` em todos os clientes e municípios envolvidos, com caminho curto o bastante para o limite de 96 bytes das mensagens IPC.

## Exemplo com saída real

Trecho de uma execução dos cenários no macOS, com dez processos municipais e portas de teste:

```text
Subindo federal, estado, origem simulada e 10 municípios...
OK: 10 processos municipais vivos, cada um recebeu 50 vacinas e 50 consultas
OK: lote repetido não duplica distribuição = 500
OK: a) atendimento na origem
OK: a) estoque 25 -> 24 = 24
OK: b) indicação estadual sem grafos
OK: b) atendimento no destino
OK: b) pendência municipal = 1
OK: c) pessoa de outro estado
OK: c) estado e município de origem notificados
OK: d) atende com estado desligado
OK: d) evento retido localmente = 1
OK: d) só um evento acrescentado = 4
OK: d) reenvio não duplica doses = 4
OK: e) exatamente 50 vacinas = 50
OK: e) exatamente 50 consultas = 50
OK: e) estoque zerado, nunca negativo = 0
OK: e) repasse repetido não libera cota adicional = 100
OK: f) compensação aparece no balanço
OK: f) origem recebe 24 doses influenza, acumulando 49 = 49
OK: f) prestador recebe 11, acumulando 21 = 21
INTEGRIDADE OK: 3 eventos; âncora f030dc1d9c153fe2571716ed79dda7608c5f9184ff3986fac854a5f643d81b00
OK: cadeia SHA-256 válida
OK: trigger impede alteração
OK: verificador detecta adulteração
RESULTADO: 23 verificações, 0 falhas
```

Os UIDs, horários, caminhos temporários e hashes finais mudam a cada execução. O teste preserva seus bancos e saídas e informa o diretório ao terminar. Mensagens `falha injetada` e `UNIQUE constraint failed` nos testes unitários são erros provocados intencionalmente, cuja recuperação é verificada.

## ID de 64 bits e CPF base

Padrão, do bit mais alto para o mais baixo:

```text
63        59 58                  46 45                           0
+-----------+----------------------+-----------------------------+
| estado: 5 | município: 13         | pessoa: 46                  |
+-----------+----------------------+-----------------------------+
```

[config.h](src/common/config.h) define `ESTADO_BITS`, `MUNICIPIO_BITS` e `ID_ORDEM`; os bits restantes pertencem à pessoa. `ID_ORDEM=0` usa estado/município/pessoa, enquanto `ID_ORDEM=1` usa pessoa/município/estado. Todos os processos precisam usar a mesma configuração; alterar o formato exige reiniciar a demonstração com bancos compatíveis.

[make_id, id_estado e id_mun](src/common/id64.h) montam e extraem os campos; `id_gerar` e `id_municipio` preservam os nomes do código original. Zero em qualquer campo é inválido. A representação decimal e `UF.MUN.PESSOA` são aceitas; sinais, overflow e texto excedente são rejeitados. A tabela acadêmica de UFs usa 1..27, por ordem alfabética do nome: MG=13, SP=25. **Não são códigos IBGE**, que não cabem todos em cinco bits.

A pessoa recebe sequência estadual por município, independente do CPF. O CPF base é `uint32_t`, com faixa de 0 a 999999999 e unicidade no cadastro estadual. Não armazena os dois verificadores e não pretende validar um CPF completo. Se for exibido em outro cliente, use nove posições com zeros à esquerda. IDs com o bit de sinal ativo são armazenados no INTEGER SQLite por conversão de 64 bits e recuperados como `uint64_t` nas plataformas testadas.

```sh
make test-id-variantes   # 13 e 16 bits municipais, nas duas ordens
```

## Persistência, offline e idempotência

O município grava baixa de estoque, UID e evento com seu hash na mesma transação `BEGIN IMMEDIATE`. Cada evento recebe 128 bits aleatórios do SQLite, representados por 32 caracteres hexadecimais. Sua identidade não depende de a sequência local reiniciar; colisões aleatórias são extremamente improváveis, sem garantia matemática de impossibilidade.

O estado deduplica pelo UID e compara os campos de um reenvio. Conteúdo diferente com o mesmo UID é recusado. Atendimento, consumo de autorização, pendência e ajuste de repasse são confirmados juntos; uma falha reverte tudo. O ACK municipal só é enviado depois do commit. Perder um ACK gera reenvio seguro. O status de sincronização é mutável; os dados do atendimento são protegidos por triggers.

O lote RPC contém até 32 eventos. Uma fila maior é drenada em ciclos sucessivos. O estado conhece a última contagem informada e o instante de sincronização: `PENDENCIAS?` responde `SYNC <município> RECENTE|DESCONHECIDO <última_contagem>`. Uma partição de rede impede saber a quantidade exata criada offline; observação recente também não garante que nada foi criado logo depois. `-1` significa nenhuma contagem conhecida.

O repasse usa totais acumulados por município/item, e o município persiste quanto recebeu. Repetir uma resposta não cria doses. A entrega respeita tanto capacidade de estoque quanto o teto de 50 atendimentos de cada categoria no período. Créditos que não cabem ficam no estado para ciclos posteriores. Consultas usam cota separada.

## Compensação e protocolo federal provisório

O período é um mês lógico, fechado explicitamente pelo menu, sem dependência de calendário real. O padrão é um lote federal de 500 vacinas por período, distribuído por uma tabela de demonstração. Cada município tem limite de 50 vacinas somando os tipos e 50 consultas por período. Frutal, Patrocínio e Patos de Minas recebem febre amarela para permitir demonstrar encaminhamento.

Atendimento fora da origem cria ajuste de -1 para a origem e +1 para quem prestou, aplicado ao próximo lote. Se a parcela da origem não contém aquela vacina, o desconto sai do primeiro tipo que ela recebe; o prestador recebe crédito no tipo aplicado. Assim, uma febre amarela de morador de Uberaba atendido em Frutal resulta em 24, em vez de 25, influenzas no próximo repasse de Uberaba e 11, em vez de 10, febres amarelas para Frutal. Créditos acima da capacidade municipal permanecem como direitos ainda não entregues. Débitos maiores que uma parcela são carregados.

O lote é idempotente pelo período. Fechar repetidamente o último período pelo protocolo não avança novamente o mês. Autorizações não expiram no fechamento, para não rejeitar um evento aplicado antes de uma partição e recebido depois. O banco municipal impede usar a mesma autorização duas vezes.

O protocolo está isolado em [federacao_protocolo.c](src/estado/federacao_protocolo.c):

```text
Estado -> federal: OLA MG 13
Federal -> estado: OK
Federal -> estado: LOTE <periodo> 500
Estado -> federal: LOTE_ACK <periodo> <1_novo|0_reenvio|-1_erro>
Federal -> estado: PENDENCIAS?
Estado -> federal: SYNC <municipio_0_a_9> <RECENTE|DESCONHECIDO> <ultima_contagem>
Estado -> federal: PENDENCIA <id> <uf_sigla> <usuario_id> <mun_atendimento> <item> 1
Federal -> origem_mock: a mesma PENDENCIA
origem_mock -> federal: ACK <id>   (após persistir estado e caixa municipal)
Federal -> estado: ACK <id>
Estado -> federal: FIM <quantidade>
Federal -> estado: FECHAMENTO <periodo>
Estado -> federal: FECHADO <periodo> <pendencias_fechadas>
```

A saída `LOTE_ACK` indica aceitação pelo estado, não entrega instantânea a todos os municípios. A foto estadual do estoque é atualizada na próxima sincronização. O simulador de origem deduplica notificações pelo ID da pendência, considerando o único estado remetente deste projeto.

Para testar notificação direta, sem retransmissão federal, recompile todos os fontes com `-DNOTIFICACAO_VIA_FEDERAL=0` e acione a opção estadual `7`; o receptor vem das constantes `NOTIFICACAO_ORIGEM_HOST` e `NOTIFICACAO_ORIGEM_PORTA`. A integração exercita o modo padrão, via federal; a entrega direta não foi exercitada nos cenários. O contrato oficial do professor pode exigir alterações neste protocolo.

## Log encadeado SHA-256

Os registros imutáveis ficam na tabela `eventos`, com `anterior` e `hash`; não são os arquivos de log de terminal. A serialização canônica versionada inclui hash anterior, UID, município, sequência, usuário, UF, origem, serviço, tamanho/conteúdo da autorização e instante. O status de sincronização fica fora do hash para permitir ACK. Cada registro depende do anterior.

```sh
./bin/verificar_log data/uberaba.db 0
# O segundo argumento é índice interno, 0 para Uberaba e 5 para Frutal.
./bin/verificar_log data/uberaba.db 0 HASH_FINAL_GUARDADO_FORA_DO_BANCO
```

O verificador abre o banco somente para leitura e retorna 0 se íntegro, 1 se adulterado ou 2 para uso/abertura inválida. Uma âncora externa detecta também remoção do final da cadeia. Sem âncora externa, uma reescrita completa coerente ou truncamento do sufixo não pode ser distinguido de um histórico legítimo. É um log encadeado auditável, **não uma blockchain com consenso distribuído**. Um administrador do banco pode remover triggers; o verificador detecta alterações incompatíveis com os hashes preservados.

## Estrutura de pastas

```text
Makefile              detecção Linux/macOS, compilação e testes
Dockerfile.test       ambiente Debian para verificar portabilidade
config/               endpoints padrão do estado
src/common/           ID, serviços, SQLite, TCP, notificação e SHA-256
src/estado/           cadastro, lógica, RPC, repasses e conexão federal
src/municipio/        estoque local, atendimento, FIFO e cliente RPC
src/usuario/          cliente de terminal da pessoa
src/rpc/saude.x        contrato ONC RPC; fontes gerados ficam em build/
src/federacao_mock/   federal simulado e receptor de origem
tests/                unidades e cenários com processos reais
bin/                  executáveis (não versionados)
build/                fontes/objetos gerados (não versionados)
data/                 bancos e logs de execução (não versionados)
```

## Testes

```sh
make test               # ID, SHA-256, transações, cotas, CPF e TCP fragmentado
make test-id-variantes  # 4 configurações de ID, 23 verificações em cada
make cenarios           # federal + estado + origem simulada + 10 municípios
make debug              # recompila com AddressSanitizer e UndefinedBehaviorSanitizer
make test
make cenarios
```

Os testes de integração usam portas `17200`, `19100`, `19200`, diretório temporário e FIFOs próprios; podem ser alteradas por `SAUDE_TEST_RPC`, `SAUDE_TEST_FED`, `SAUDE_TEST_ORIG`. O teste mata apenas processos que iniciou e preserva evidências. Requer Bash e o executável `sqlite3`.

Para reproduzir Linux em Docker:

```sh
docker build -f Dockerfile.test -t saude-mg-test .
docker run --rm saude-mg-test
```

A imagem compila e executa as unidades durante o build; a execução roda os cenários. Binários, bancos e credenciais locais não entram na imagem. Para preservar os bancos do contêiner, execute sem `--rm` e use `docker cp` antes de removê-lo.

Validação realizada em macOS ARM64 com Apple Clang 21 e Debian 12 ARM64/GCC 12 (Docker): compilação, testes unitários e 23 verificações de integração, incluindo os seis cenários solicitados. O teste das quatro configurações de ID também passou no macOS: 23 verificações por configuração.

As unidades e a integração também passaram no macOS com AddressSanitizer/UndefinedBehaviorSanitizer, sem avisos do compilador nem erros desses sanitizadores nos registros inspecionados. Isso cobre os cenários executados, não constitui prova de ausência de todos os defeitos.

## Premissas a confirmar com o professor

1. RPC municipal é tratado como requisito: ONC/Sun RPC, TCP, XDR e `.x`; porta fixa sem rpcbind foi mantida do projeto original.
2. ID padrão 5/13/46; alternativa 5/16/43 e duas ordens são configuráveis. Código estadual usa tabela acadêmica, não IBGE.
3. CPF base são nove dígitos, sem verificadores, separado da sequência pessoal do ID; nenhum cadastro contém CPF real.
4. O teto é 50 vacinas **no total** e 50 consultas por município por mês lógico; também limita o estoque disponível de cada categoria. Não há política clínica de intervalo entre doses: um mesmo usuário pode pedir eventos repetidos até a cota esgotar.
5. Mês é um contador controlado pelo fechamento. Offline mantém o último período conhecido; não recebe nova cota até reconectar.
6. A parcela inicial de cada tipo é dado de demonstração, não regra do SUS nem do professor. Há 20 usuários fictícios pré-cadastrados.
7. O lote de demonstração tem 500 vacinas por período. Consultas são cotas locais concedidas pelo estado no mesmo ciclo, sem consumir o lote de vacinas.
8. Compensação municipal é -1/+1 no próximo repasse; troca de tipo no débito é permitida quando a origem não recebe o tipo usado fora. Débitos/créditos pendentes são carregados.
9. Para outro estado, notificamos via federal por padrão; o receptor de origem é simulado e persiste a entrega à caixa municipal. Não foi inventado um protocolo oficial nem um cadastro nacional acessível.
10. Visitantes de outra UF são identificados pelos campos do ID e apresentados como visitantes; a existência do seu cadastro externo não é validada. Offline exige cache prévio, inclusive para visitantes.
11. Escolha de destino é o menor código municipal com saldo positivo na última foto conhecida; não há distância, rota ou comunicação municipal direta.
12. Encaminhamento não reserva estoque. O destino verifica novamente e pode recusar se o saldo tiver acabado. Autorizações são de uso único local e não expiram no fechamento.
13. Município desconectado implica contagem de pendências desconhecida. Não é possível afirmar ausência de eventos criados durante uma partição.
14. SQLite com log SHA-256 foi adotado para cobrir as duas interpretações de armazenamento. Hashes precisam de âncora externa para provar que um histórico inteiro não foi refeito.
15. SQLite é propriedade de cada processo; os clientes FIFO são locais. O projeto assume uma instância de cada identidade e uma única instalação do estado.

## Limitações conhecidas

- Protocolo federal provisório; precisa ser comparado com o contrato real do professor antes da integração entre grupos.
- O estado é MG fixo; a origem externa é um simulador de entrega, sem todo o fluxo de cadastro/estoque de outro grupo. Compensação financeira ou de estoque entre estados não foi especificada e não é calculada; há notificação persistente.
- Não há autenticação, TLS, controle de acesso por papel, alta disponibilidade ou consenso. Use ambiente acadêmico controlado e dados fictícios.
- Operações são serializadas pelo laço de eventos. Conexões/envios possuem limites de espera, mas consultas DNS e interação incompleta com menus podem atrasar o processamento. Não é um servidor de produção para clientes hostis.
- Uma dose física não pode ser tornada atômica com uma transação em disco: o operador deve confirmar o atendimento no programa e reconciliar situações de queda no momento da aplicação.
- O banco local é essencial para continuidade. UID aleatório evita confundir eventos após recriação, mas apagar apenas o banco municipal perde cache, fila e contadores de repasse. Não há recuperação automática de desastre nem migração de bancos da versão anterior.
- Para reiniciar a demonstração, encerre todos os processos e use `make limpar-dados`; isso apaga bancos e logs do projeto. Não faça isso com pendências que precisem ser preservadas.
- Direitos acumulados de repasse e sequências usam inteiros finitos; não se pretende modelar operação indefinida com bilhões de períodos.
- Testes Linux foram executados em contêiner ARM64; isso não certifica todas as distribuições ou arquiteturas.
