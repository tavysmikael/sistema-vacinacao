<!-- Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. -->
# Sistema municipalizado de vacinação e consultas

Trabalho final de **Sistemas Distribuídos CMP1896, PUC Goiás**, implementado em C para Linux e macOS. A simulação usa a organização do SUS como analogia: o federal envia lotes ao estado de Minas Gerais, que coordena dez municípios independentes. Cada município mantém estoque, cache e histórico próprios; atende também pessoas de outras localidades e sincroniza seus registros com o estado.

O federal real é responsabilidade do professor. Este repositório fornece simuladores para testar o estado, sem integração com sistemas reais de saúde. Grafos, rotas, distâncias e interface gráfica não fazem parte da implementação.

O [artigo técnico em Word](docs/artigo_tecnico.docx) contém revisão, arquitetura, análise, premissas, resultados e referências verificadas. Autores, matrículas e nome do professor estão destacados para preenchimento.

## Comece por aqui — um único terminal

No macOS, abra o Terminal e execute:

```sh
cd /Users/tavysmikael/Projects/sd_saude_mg
./iniciar
```

Em outro computador, entre na pasta onde clonou o projeto. O comando compila o necessário e abre um painel em C com ncurses. Ele inicia o federal, a origem externa, o estado, os dez municípios e um usuário de demonstração, cada um em seu próprio processo. Ao receber a identificação do estado, solicita automaticamente o primeiro lote. Aguarde cerca de cinco segundos para os municípios sincronizarem.

| Tecla | Aba ou ação |
|---|---|
| F1 | Início: resumo e escolha do município com as setas |
| F2 | Usuário: vacina, consulta, cadastro, viagem e emergência |
| F3 | Município selecionado: estoque, atendimento e pendências |
| F4 | Estado: cadastro, estoques, balanço e notificações |
| F5 | Federal: lotes, fechamento de período e pendências |
| F6 | Ajuda com roteiro de demonstração |
| F7 | Solicitar o lote do período atual |
| F8 | Alternar conexão simulada do município selecionado |
| F9 | Sincronizar o município selecionado |
| Tab | Percorrer todas as abas, incluindo origem externa e testes |
| PgUp / PgDn | Percorrer o histórico da aba |
| F10 / Ctrl+Q / Ctrl+C | Encerrar o painel e seus serviços, preservando os bancos |

No Mac, pode ser necessário segurar **Fn** para usar F1–F10. No início também é possível escolher as abas digitando `1` a `6`, sem Enter. Dentro de uma aba, digite **uma resposta por vez e Enter**, conforme o menu exibido. A opção `0` do menu de um serviço encerra aquele processo; F10 encerra toda a demonstração.

**Demonstração rápida:** pressione F2, digite `7` e Enter para ver estoque; depois `2` e Enter e `0` e Enter para aplicar influenza. Para consulta, digite `3` e Enter. Para encaminhamento, peça vacina `2`, tipo `1`, e depois escolha `4` para apresentar a autorização em Frutal. O usuário inicial é `13.1.1`, em Uberaba.

**Offline:** no usuário, consulte o cadastro com `5`; pressione F8, volte ao usuário com F2 e solicite um serviço com saldo. Pressione F8 novamente e depois F9 para sincronizar. F8/F9 atuam sobre o município selecionado no início; essa seleção é independente do município para o qual o usuário viajou.

**Testes:** pressione F1 e depois `6` para executar unidades e cenários em uma aba do próprio painel. Os cenários usam bancos temporários e portas de teste; não apagam os dados da demonstração. É necessário o comando `sqlite3` instalado. Não execute duas suítes de cenários simultaneamente nas mesmas portas.

O terminal precisa ter pelo menos 76 colunas e 22 linhas. O painel mostra saída recente de cada serviço, com até 400 linhas de histórico por aba. As portas podem ser alteradas:

```sh
./iniciar --rpc 17100 --fed 19000 --origem 19200
```

O teste `make test-painel` passou no macOS e no Linux (Debian 12 em Docker): nove verificações da interface, incluindo atendimento real, operação offline, sincronização idempotente, execução dos cenários pelo menu e reabertura com o lote preservado. Os testes acionados pelo painel mantêm as 82 verificações unitárias e 34 de integração existentes.

Encerre execuções manuais anteriores antes de abrir o painel. Uma trava impede dois painéis nos mesmos bancos, e portas ocupadas são recusadas. Os bancos existentes são preservados; uma reabertura não concede novamente um lote já registrado. O painel é local e controla os executáveis existentes por pseudoterminais: a comunicação entre serviços continua usando TCP, RPC e FIFOs. Os comandos individuais abaixo continuam disponíveis para depuração e execução em máquinas distintas.

## 1 Arquitetura

```text
        FEDERAL REAL DO PROFESSOR (externo ao projeto)
                         |
               substituído nos testes por
                         v
               +--------------------+
               | federacao_mock     |--- TCP TOKEN/ACK --->+------------------+
               | lotes e ciência    |                     | origem_mock      |
               | persistente SQLite |                     | estado de origem |
               +--------------------+                     | caixa municipal  |
                         | TCP                            | débito futuro    |
                         v                                +------------------+
               +--------------------+                              ^
               | estado_mg          |---- TCP direto opcional -----|
               | cadastro, estoque  |     com ciência do federal
               | e compensações     |
               +--------------------+
                         | ONC/Sun RPC sobre TCP e XDR
            +------------+--------------+----------------+
            v            v              v                v
       municipio 1  municipio 2        ...         municipio 10
          SQLite       SQLite                         SQLite
            ^
            | FIFO local, somente entre usuário e seu município
          usuario
```

Municípios não se comunicam entre si. Cada um é um processo independente. O receptor externo representa um estado e a caixa persistente de seu município de origem; não é uma implementação completa de outro grupo. A porta RPC é fixa e configurável: mantém ONC RPC e `rpcgen`, dispensando portmapper/rpcbind em execução.

## 2 Dependências e compilação

### Linux Debian e Ubuntu

```sh
sudo apt update
sudo apt install build-essential rpcsvc-proto libtirpc-dev sqlite3 libsqlite3-dev libncurses-dev
make -j2
```

O [Makefile](Makefile) detecta Linux com `uname`, inclui `/usr/include/tirpc` e liga `-ltirpc`. `rpcbind` pode ser instalado, mas não é necessário ao modo de porta fixa. Exige SQLite 3.24 ou superior.

### macOS

```sh
xcode-select --install
make -j2
```

As Command Line Tools fornecem compilador, Make, `rpcgen`, RPC nativo e SDK SQLite. Se precisar do cliente SQLite via Homebrew, use `brew install sqlite`. No macOS não são adicionados os flags da libtirpc.

O painel usa a biblioteca ncurses nativa no macOS. No Linux, ela é fornecida por `libncurses-dev`. Para o teste automatizado da interface, instale também `expect` (`sudo apt install expect` no Debian/Ubuntu ou `brew install expect` se não estiver disponível no Mac).

```sh
make               # executáveis em bin/; código rpcgen em build/
make test          # unidades e regressões
make cenarios      # processos reais e os cenários a–h
make clean         # remove apenas bin/ e build/
make test-painel   # teste da interface em pseudoterminal; requer expect e sqlite3
```

Código próprio usa `-std=c11 -Wall -Wextra -Wpedantic`. Somente os fontes gerados por `rpcgen` usam `-w`. SIGPIPE é ignorado; não há `MSG_NOSIGNAL` nem `epoll`. Arquivos C e cabeçalhos começam com o comentário obrigatório de plataforma.

## 3 Execução passo a passo

Use a raiz do projeto como diretório de trabalho. Execute os comandos em terminais separados. As portas devem estar entre 1025 e 65535.

Esta é a alternativa manual. Para apresentação e uso cotidiano, prefira `./iniciar`, descrito no início deste documento.

1. Receptor externo simulado:

   ```sh
   mkdir -p data
   ./bin/origem_mock 9200 data/origem.db
   ```

2. Federal simulado, informando porta própria e endpoint externo:

   ```sh
   ./bin/federacao_mock 9000 127.0.0.1:9200
   ```

3. Estado:

   ```sh
   ./bin/estado_mg --rpc 7100 --fed 127.0.0.1:9000 --db data/estado_mg.db
   ```

   Sem argumentos, usa esses padrões e [config/estado.conf](config/estado.conf). Argumentos prevalecem sobre o arquivo.

4. No menu do **federal**, selecione `5`: envia o lote do período, com **500 vacinas e 500 consultas**. Sem lote confirmado, os estoques começam zerados. Repetir a distribuição do mesmo período não duplica recursos.

5. Inicie cada município em seu próprio terminal:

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

6. Abra um cliente de usuário:

   ```sh
   ./bin/usuario uberaba 13.1.1
   ```

   O cadastro estadual de demonstração contém duas pessoas fictícias por município: `13.<código>.1` e `.2`. Menu do usuário: `2` vacina, `3` consulta, `4` apresentar autorização no destino, `5` consultar dados, `6` cadastrar com CPF base, `7` consultar estoque, `8` mudar de município e `9` atendimento emergencial. Tipos: `0` influenza, `1` febre amarela, `2` COVID-19, `3` consulta.

7. Peça febre amarela em Uberaba com `13.1.2`: o estado indica Frutal. No cliente, selecione `4` para apresentar a autorização no destino. O usuário muda de município; não ocorre conexão entre os dois municípios.

8. Para testar offline, consulte um usuário primeiro para criar cache. Desligue o estado ou selecione `7` no município; solicite um serviço com estoque. O registro fica pendente. Reinicie o estado ou desative a queda e selecione `6` no município para sincronizar. A tentativa periódica ocorre a cada cinco segundos.

9. Para emergência sem saldo, esgote um recurso e selecione `9` no usuário. O município registra o atendimento simulado e uma dívida. Ela é quitada antes da entrega de saldo pelo próximo repasse. Emergência admite identificação provisória com ID válido, sem inventar cadastro oficial; atendimento comum offline exige cache.

10. No federal, `1` pergunta por pendências e inicia o envio dos tokens externos; `3` fecha manualmente o período para demonstração; `5` entrega o próximo lote. O período também avança automaticamente após 30 dias. O simulador acompanha o período informado pelo estado, inclusive após reconexão. A opção estadual `7` inicia o envio de notificações.

O usuário e seu município devem compartilhar a máquina. Municípios e estado podem usar hosts distintos. Para execuções locais isoladas, configure o mesmo `SAUDE_FIFO_DIR` nos clientes e municípios; o caminho completo da FIFO deve caber no campo de 96 bytes. O lock municipal vale dentro desse espaço de FIFOs.

## 4 Recursos e renovação mensal

Cada município possui uma parcela regular padrão de 50 vacinas, somando os tipos, e 50 consultas. As parcelas são constantes configuráveis em [config.h](src/common/config.h). O lote deve conter a soma das parcelas de todos os municípios. Consultas são recursos virtuais recebidos no lote, não doses criadas localmente pelo estado.

O padrão de 50 é o modo fixo acadêmico solicitado. Não se usam critérios políticos ou discriminatórios. Não foram inventados dados populacionais reais; distribuição per capita, com dados demográficos validados, permanece extensão opcional. A divisão entre tipos de vacina é uma tabela de demonstração: febre amarela está disponível inicialmente em Frutal, Patrocínio e Patos de Minas.

O ciclo padrão dura **30 dias**. O município expira a sobra de consultas mesmo offline; novas consultas dependem do lote seguinte. O estado avança o contador de período pelo relógio, e o federal simulado entrega o lote quando o operador seleciona `5`. O fechamento manual permite a demonstração sem aguardar um mês. As verificações do relógio ocorrem nos ciclos dos laços de eventos, não por agendamento de tempo real estrito.

Políticas configuráveis:

| Configuração | Padrão | Significado |
|---|---:|---|
| `VACINAS_POR_MUNICIPIO` | 50 | Parcela e limite regular de vacinas por período |
| `CONSULTAS_POR_PERIODO` | 50 | Parcela e limite regular de consultas; pode mudar para 100 |
| `PERIODO_SEG` | 2592000 | Duração do ciclo de 30 dias |
| `CONSULTAS_ACUMULAM` | 0 | Zero expira sobra; um mantém saldo virtual e direitos |
| `EMERGENCIA_HABILITADA` | 1 | Permite registrar emergência, inclusive sem saldo |
| `NOTIFICACAO_VIA_FEDERAL` | 1 | Retransmissão federal; zero entrega direta com ciência federal |

Exemplo para adotar 100 consultas:

```sh
make clean
make CFLAGS='-g -O0 -DCONSULTAS_POR_PERIODO=100'
```

O federal passa a enviar 1000 consultas para dez municípios. Os cenários de integração fornecidos verificam a configuração padrão 50/50. Para testar rapidamente relógio, pode-se definir `SAUDE_PERIODO_SEG`; `SAUDE_AGORA` fixa a época POSIX exclusivamente para testes determinísticos. As unidades usam essas opções para simular passagem de tempo; não foi necessário aguardar 30 dias reais. Todos os processos devem compartilhar duração e políticas compatíveis.

O limite de 50 aplica-se ao atendimento **regular**. Emergências podem excedê-lo; ficam explicitamente marcadas e não tornam o estoque negativo. A dívida é contábil, não criação física de uma dose. O estoque comum de vacinas continua limitado; créditos que não cabem permanecem como direitos de repasse ainda não retirados.

## 5 Identificador e CPF

```text
bits 63..59         bits 58..46           bits 45..0
+-----------------+---------------------+---------------------------+
| estado 5 bits   | município 13 bits   | pessoa 46 bits            |
+-----------------+---------------------+---------------------------+
```

[make_id, id_estado, id_mun e id_pessoa](src/common/id64.h) montam e extraem os campos. Mantêm-se também os nomes anteriores `id_gerar` e `id_municipio`. `ID_ORDEM=0` usa estado/município/pessoa; `ID_ORDEM=1` usa pessoa/município/estado. Larguras e ordem são constantes. São testadas bordas, inclusive estado 31, município 8191, pessoa máxima e ausência de sobreposição. A interpretação de código de UF usa 1..27, por ordem alfabética do nome: MG=13 e SP=25; não se trata da codificação IBGE. Campos zero são inválidos.

Os clientes aceitam o inteiro decimal ou `UF.MUN.PESSOA`. O CPF base é `uint32_t` entre 0 e 999999999, único no cadastro estadual e separado da sequência pessoal. São os nove dígitos anteriores aos verificadores; não é um CPF completo validado. Zeros iniciais são recuperados por formatação de nove posições. Os dados de demonstração são fictícios.

## 6 Compensação sem criar recursos

Atendimento local reduz o estoque e gera um evento. Atendimento externo reduz o estoque de quem atende e cria pendência no estado. Municípios da mesma UF são compensados internamente, sem alterar o lote federal.

Cada compensação interna é uma **transferência pareada**: a origem cede até o saldo disponível na parcela seguinte, e o prestador recebe exatamente o valor cedido. A parte não liquidada permanece pendente. No teste de estresse, 70 transferências contra parcela de 25 mantiveram o total de três lotes em 1500 vacinas e deixaram 45 transferências para o futuro.

A premissa de ressarcimento é +1 por evento externo. Se a origem não recebe aquele tipo de vacina, desconta-se do primeiro tipo de sua parcela que possui recursos. Exemplo real do teste: uma febre amarela aplicada em Frutal para morador de Uberaba levou a parcela de influenza de Uberaba de 25 para 24 e a de febre amarela de Frutal de 10 para 11. Essa troca de tipo é uma interpretação a confirmar.

Para outra UF, a origem simulada persiste o token e o débito por categoria na caixa do município identificado pelo ID. O federal persiste sua ciência. Somente depois do ACK o estado agenda o ressarcimento externo único. O crédito externo é separado dos 500 recursos do lote base e tem como contrapartida a redução de cota da origem. O receptor é um simulador desse débito futuro, não um segundo sistema estadual completo de distribuição.

O teste externo registrou cota seguinte 49 na origem. Reenviar o token não duplica o débito nem o crédito. Após dois lotes de 500, o estado apresentou direitos acumulados de 1001 vacinas: 1000 dos lotes mais um ressarcimento externo já autorizado. A compensação **interna** não modifica essa soma.

## 7 Protocolo federal e tokens

O protocolo é provisório e está isolado em [federacao_protocolo.c](src/estado/federacao_protocolo.c). TCP utiliza linhas, com tratamento de fragmentação, envio parcial, limites e rejeição de quadros inválidos. Inteiros do contrato municipal usam XDR; portas e endereços dos sockets usam ordem de bytes de rede.

```text
Estado -> federal: OLA MG 13 <periodo>
Estado -> federal: PERIODO <periodo>
Federal -> estado: OK
Federal -> estado: LOTE <periodo> <vacinas> <consultas>
Estado -> federal: LOTE_ACK <periodo> <1_novo|0_reenvio|-1_erro>
Federal -> estado: PENDENCIAS?
Estado -> federal: SYNC <municipio_0_a_9> <RECENTE|DESCONHECIDO> <ultima_contagem>
Estado -> federal: TOKEN 1 <id_pendencia> <id_usuario> <item> <qtd> <uf_atendimento> |<extensoes>
Federal -> origem: o mesmo TOKEN
Origem -> federal: ACK <id_pendencia>
Federal -> estado: ACK <id_pendencia>
Estado -> federal: FIM <quantidade>
Federal -> estado: FECHAMENTO <periodo>
Estado -> federal: FECHADO <periodo> <pendencias_fechadas>
```

O cabeçalho do token é fixo e versionado. ID do usuário e serviço/quantidade são o conteúdo básico; ID da pendência e UF remetente permitem correlação. Os add-ons usam `chave=valor`, separados por `;`: `municipio_origem`, `municipio_atendimento`, `periodo`, `uid`. A origem também pode ser derivada do ID. Extensões desconhecidas são ignoradas; campos conhecidos e versão são validados. O UID de 128 bits é a chave de deduplicação dos tokens gerados por este projeto. O ID numérico do ACK é correlacionado no único estado remetente da conexão simulada.

No modo direto, o estado entrega à origem configurada por `NOTIFICACAO_ORIGEM_HOST/PORTA` e envia o token ao federal. O federal pode retransmiti-lo; a deduplicação torna isso seguro. A pendência só é confirmada após ciência federal. O modo direto também foi executado nos cenários, com origem na porta 9200.

O estado informa contagem conhecida e sua atualidade. `DESCONHECIDO` não significa zero: é impossível saber exatamente quantos eventos surgiram em um município durante uma partição. Mesmo uma observação recente pode ter ficado desatualizada após a resposta. `-1` significa ausência de contagem conhecida.

## 8 Persistência offline e log

SQLite guarda cadastro estadual, estoque e cache municipal, doses, dívidas, pendências, lotes e transferências. O evento recebe UID aleatório antes do envio. No estado, atendimento, pendência e compensação pertencem à mesma transação. Um reenvio com mesmo UID e conteúdo diferente é recusado. ACKs são individuais: um evento inválido não bloqueia a confirmação de outros eventos válidos no mesmo lote.

Cada evento guarda o **período original** e o sinalizador de emergência. Sincronizar depois de um fechamento não reclassifica o atendimento no mês de recebimento. O lote contém até 32 eventos; filas maiores são drenadas em ciclos posteriores. O status exibido ao usuário consulta o ACK do próprio evento.

O log encadeado SHA-256 está na tabela `eventos`, não no log textual do terminal. O hash v2 inclui UID, município, sequência, pessoa, UF, origem, serviço, autorização, instante, período, emergência e hash anterior. O status de sincronização é mutável e fica fora do hash. Triggers protegem os campos imutáveis e impedem remoção.

```sh
./bin/verificar_log data/uberaba.db 0
./bin/verificar_log data/uberaba.db 0 HASH_FINAL_GUARDADO_FORA_DO_BANCO
```

O índice municipal é 0 para Uberaba e 5 para Frutal. O verificador retorna 0 para integridade, 1 para adulteração e 2 para uso/abertura inválidos. Uma âncora externa é necessária para detectar reescrita completa coerente ou truncamento do final. Não há consenso ou blockchain distribuída.

**Bancos da versão anterior não são migrados automaticamente.** O esquema v2 inclui novos campos imutáveis. A abertura recusa bancos antigos sem apagá-los: preserve backup e use arquivos novos para a demonstração. Não apague bancos com eventos pendentes de que ainda precise. `make limpar-dados` só deve ser usado para reiniciar uma demonstração já encerrada.

## 9 Estrutura

```text
src/common/          ID, configuração, relógio, token, SQLite, TCP e SHA-256
src/estado/          cadastro, RPC, compensação, lotes e conexão federal
src/municipio/       atendimento, estoque, dívida, cache, FIFO e sincronização
src/usuario/         cliente de terminal
src/rpc/saude.x      contrato ONC RPC
src/federacao_mock/  federal e origem externa simulados
config/             endpoints padrão
tests/              unidades e cenários com processos reais
docs/               artigo Word, gerador e evidências de teste
bin/ e build/       executáveis e código gerado, ignorados pelo Git
data/               bancos e logs, ignorados pelo Git
```

## 10 Testes e saída real

```sh
make test
make test-id-variantes
make cenarios
```

Resultado desta adaptação em macOS ARM64/Apple Clang 21 e Debian 12 ARM64/GCC 12: **82 verificações unitárias e 34 de integração**, sem warnings no código próprio. As quatro configurações de ID também passaram: 23 verificações por configuração. As alternativas de acumular consultas, desabilitar emergência e entregar token diretamente foram exercitadas no macOS. Não se certificam outras arquiteturas ou todas as distribuições Linux.

Trecho real da integração, com dez municípios:

```text
OK: c) Uberlândia atendida em Frutal no mesmo estado
OK: c) compensação interna não altera lote federal = 500
OK: d) origem externa tem cota seguinte 49 = 49
OK: d) token reenviado não duplica débito = 1
OK: h) federal mantém ciência persistente do token = 1
OK: h) federal recebe fotografia das pendências
OK: d) reenvio não duplica doses = 5
OK: e) exatamente 50 vacinas = 50
OK: e) exatamente 50 consultas = 50
OK: g) emergência atendida sem estoque
OK: g) dívida emergencial persistente = 1
OK: f) renovação mensal concede 50 menos compensação e dívida
OK: f) dívida quitada pelo lote seguinte = 0
OK: d) ressarcimento externo autorizado por token, separado do lote base = 1001
RESULTADO: 34 verificações, 0 falhas
```

A [saída completa registrada](docs/resultados-testes.txt) contém o resumo unitário e as integrações. Nos testes, erros SQLite `falha injetada`, CPF duplicado e recusa de banco antigo são provocados intencionalmente e têm sua recuperação verificada. O exemplo de sala Uberlândia em Araguari foi exercitado com Uberlândia em Frutal, preservando os dez municípios originais e a mesma regra.

A integração usa portas 17200, 19100 e 19200, diretório temporário e FIFOs próprios. Altere com `SAUDE_TEST_RPC`, `SAUDE_TEST_FED`, `SAUDE_TEST_ORIG`. O teste encerra apenas os processos que iniciou e preserva seus bancos e saídas no diretório informado. Requer Bash e o executável SQLite.

Linux reproduzível:

```sh
docker build -f Dockerfile.test -t saude-mg-test .
docker run --rm saude-mg-test
```

O build compila e executa unidades; o contêiner executa os cenários. Para preservar os bancos Linux, execute sem `--rm` e use `docker cp` antes de remover o contêiner. `make debug` habilita sanitizadores para investigações adicionais; os resultados acima são da configuração padrão desta adaptação.

## 11 Artigo técnico

[docs/artigo_tecnico.docx](docs/artigo_tecnico.docx) contém capa, resumo, abstract, seções numeradas, diagrama, tabela dos oito cenários, discussão de custos e limitações e referências verificadas. Capa e metadados têm campos a preencher para autores, matrículas e professor. O gerador está em [docs/gerar_artigo.py](docs/gerar_artigo.py).

Para regenerar após testes:

```sh
mkdir -p build
make test > build/unidades-v2.out 2>&1
make cenarios > build/integracao-v2.out 2>&1
docker build -f Dockerfile.test -t saude-mg-test .
docker run --rm saude-mg-test > build/linux-v2-cenarios.out 2>&1
docker build -f Dockerfile.docs -t saude-mg-docs .
docker run --rm -v "$PWD:/work" saude-mg-docs /opt/artifact-venv/bin/python /work/docs/gerar_artigo.py
```

O gerador recusa evidências incompletas ou com falhas. A entrega foi renderizada com LibreOffice e suas páginas foram inspecionadas visualmente. Imagens e PDF de conferência são intermediários de revisão e não fazem parte da entrega solicitada.

## 12 Premissas e limitações

- ONC/Sun RPC foi adotado para o trecho municipal ainda marcado como interpretação; o contrato federal permanece provisório e precisa ser comparado com o professor.
- O ID padrão é 5/13/46; alternativas e códigos acadêmicos de UF devem ser iguais em todos os processos.
- Adotam-se 50 consultas como padrão apesar da anotação alternativa de 100; duração de 30 dias e expiração da sobra são políticas configuráveis.
- A cota fixa igual é o modo didático solicitado. Não há distribuição per capita nem uso de população real; essa opção permanece trabalho futuro.
- Emergência habilitada registra dívida, inclusive com identificação provisória. A política clínica e o tratamento real de falta física de insumos não são modelados.
- Atendimento comum offline usa cache local, inclusive para visitantes. Não há cadastro nacional acessível; o visitante online é identificado pelos campos do ID, sem validar seu cadastro em outro estado.
- Ressarcimento +1, troca de tipo no débito de vacina e liquidação de excedentes em períodos futuros são premissas contábeis ainda não confirmadas.
- O estado local é MG fixo. A origem externa simula caixa e débito futuro; não executa todo o cadastro e a distribuição de outro grupo.
- Relógios devem estar razoavelmente alinhados; não há sincronização de relógios. Os instantes estaduais usam inteiros limitados e exigem adaptação antes de 2038.
- O destino é escolhido pela última fotografia de saldo, sem reserva. Pode faltar recurso quando a pessoa chegar.
- Não há TLS, autenticação, consenso, alta disponibilidade ou recuperação automática após perda completa de um banco. UID evita colisão de sequências após recriação, mas não recupera cache, fila ou contadores apagados.
- Não há migração automática do banco v1 para v2. Sem âncora externa, uma cadeia de hashes completamente reescrita não é prova de imutabilidade absoluta.
- Os laços são serializados; DNS e entrada incompleta no menu podem atrasar atendimento. Latência e vazão não foram medidas.
