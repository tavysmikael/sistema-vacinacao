/* Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows. */
/* O painel supervisiona executáveis reais em pseudoterminais. Não substitui
 * TCP, RPC nem IPC: reúne teclado e saída sem alterar a lógica distribuída. */
#define _XOPEN_SOURCE 600
#include <curses.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define N 15
#define HIST 400
#define WIDTH 512
typedef struct {
    const char *nome;
    pid_t pid;
    int fd, vivo, linha, coluna, saida;
    char texto[HIST][WIDTH];
} Processo;
static Processo processos[N];
static const char *municipios[] = {"uberaba", "uberlandia", "araxa", "sacramento",
    "conceicao_das_alagoas", "frutal", "iturama", "patrocinio", "monte_carmelo", "patos_de_minas"};
static volatile sig_atomic_t sair;
static int tela = -1, municipio, rolagem, ajuda, lote_enviado;
static int encerrando;
static char entrada[256], aviso[160] = "Iniciando serviços; o primeiro lote será enviado após a conexão federal.";
static char rpc[8] = "7100", fed[8] = "9000", origem[8] = "9200";
static char endpoint_rpc[40], endpoint_origem[40], endpoint_fed[40];

static void sinal(int numero) { (void)numero; sair = 1; }

/* Copia saída limitada por linha: logs antigos cedem espaço aos mais recentes. */
static void guardar(Processo *p, const char *dados, ssize_t tamanho)
{
    for (ssize_t i = 0; i < tamanho; i++) {
        unsigned char c = (unsigned char)dados[i];
        if (c == '\r') continue;
        if (c == '\n' || p->coluna == WIDTH - 1) {
            p->linha++; p->coluna = 0;
            p->texto[p->linha % HIST][0] = '\0';
        }
        if (c == '\n') continue;
        if (c == '\t') c = ' ';
        if (c < 32 || c == 127) continue;
        p->texto[p->linha % HIST][p->coluna++] = (char)c;
        p->texto[p->linha % HIST][p->coluna] = '\0';
    }
}

/* Cada filho ganha terminal próprio e stdin independente, inclusive para scanf. */
static int iniciar(int indice, const char *nome, char *const argumentos[])
{
    Processo *p = &processos[indice];
    p->nome = nome;
    p->fd = posix_openpt(O_RDWR | O_NOCTTY);
    if (p->fd < 0 || grantpt(p->fd) || unlockpt(p->fd)) return -1;
    char *escravo = ptsname(p->fd);
    if (!escravo) return -1;
    /* CLOEXEC evita que outros executáveis mantenham os PTYs abertos. */
    fcntl(p->fd, F_SETFD, FD_CLOEXEC);
    p->pid = fork();
    if (p->pid < 0) return -1;
    if (!p->pid) {
        setsid();
        int fd = open(escravo, O_RDWR);
        if (fd < 0) _exit(126);
        ioctl(fd, TIOCSCTTY, 0);
        dup2(fd, STDIN_FILENO); dup2(fd, STDOUT_FILENO); dup2(fd, STDERR_FILENO);
        if (fd > STDERR_FILENO) close(fd);
        execv(argumentos[0], argumentos);
        perror("execv"); _exit(127);
    }
    p->vivo = 1;
    fcntl(p->fd, F_SETFL, O_NONBLOCK);
    return 0;
}

/* Retorna erro em vez de perder silenciosamente um comando em PTY cheio. */
static int enviar(int indice, const char *comando)
{
    Processo *p = &processos[indice];
    size_t tamanho = strlen(comando);
    if (!p->vivo || write(p->fd, comando, tamanho) != (ssize_t)tamanho) {
        snprintf(aviso, sizeof aviso, "Não foi possível enviar para %s; consulte a aba do processo.", p->nome);
        return -1;
    }
    return 0;
}

static void selecionar(int indice)
{
    tela = indice; ajuda = 0; rolagem = 0; entrada[0] = '\0';
}

/* Drena todos os filhos mesmo quando sua aba está oculta, evitando bloqueio. */
static void coletar(void)
{
    char dados[2048];
    for (int i = 0; i < N; i++) {
        Processo *p = &processos[i];
        if (p->fd >= 0) {
            ssize_t n;
            while ((n = read(p->fd, dados, sizeof dados)) > 0) guardar(p, dados, n);
        }
        if (p->vivo && waitpid(p->pid, &p->saida, WNOHANG) == p->pid) p->vivo = 0;
    }
    /* OLA já foi processado pelo federal antes de imprimirmos este menu.
     * Repetir o lote em uma reabertura é seguro por idempotência do período. */
    if (!lote_enviado && !encerrando) {
        Processo *p = &processos[1];
        for (int j = 0; j < HIST; j++) {
            if (strstr(p->texto[j], "Estado conectado: MG")) {
                if (!enviar(1, "5\n")) {
                    lote_enviado = 1;
                    snprintf(aviso, sizeof aviso, "Lote inicial solicitado. Aguarde os municípios sincronizarem (até 5 s).");
                }
                break;
            }
        }
    }
}

/* Encerra só os filhos deste painel; os bancos são preservados. */
static void encerrar(void)
{
    encerrando = 1;
    /* O grupo também contém os subprocessos do teste iniciado pelo painel. */
    for (int i = N - 1; i >= 0; i--) if (processos[i].vivo) kill(-processos[i].pid, SIGTERM);
    struct timespec pausa = {0, 50000000};
    for (int tentativa = 0; tentativa < 20; tentativa++) {
        coletar();
        nanosleep(&pausa, NULL);
    }
    for (int i = 0; i < N; i++) {
        if (processos[i].vivo) { kill(-processos[i].pid, SIGKILL); waitpid(processos[i].pid, NULL, 0); }
        if (processos[i].fd >= 0) close(processos[i].fd);
    }
}

static void linha(int y, const char *texto)
{
    if (y >= 0 && y < LINES) mvaddnstr(y, 1, texto, COLS > 2 ? COLS - 2 : 0);
}

static void desenhar(void)
{
    erase();
    if (LINES < 22 || COLS < 76) {
        linha(0, "Amplie o terminal para pelo menos 76 colunas e 22 linhas. F10 encerra."); refresh(); return;
    }
    attron(A_BOLD); linha(0, "SUS SIMULADO | CMP1896 | Painel de demonstração"); attroff(A_BOLD);
    linha(1, "F1 Início | F2 Usuário | F3 Município | F4 Estado | F5 Federal | F6 Ajuda");
    linha(2, "F7 Lote | F8 Offline/online municipal | F9 Sincronizar | F10 Encerrar");
    mvhline(3, 0, ACS_HLINE, COLS);
    char titulo[200];
    if (ajuda) {
        linha(5, "COMO DEMONSTRAR");
        linha(7, "1. Todos os serviços iniciam juntos; o lote inicial é solicitado automaticamente.");
        linha(8, "2. F2: usuário de demonstração 13.1.1 em Uberaba. Digite a opção e Enter.");
        linha(9, "3. Vacina: 2, Enter; depois 0, Enter. Consulta: 3, Enter.");
        linha(10, "4. Encaminhamento: peça vacina 2, tipo 1; depois opção 4 (Frutal).");
        linha(11, "5. Offline: consulte cadastro (5 no usuário); F8; atenda; F8; F9.");
        linha(12, "6. F5: 1 consulta pendências; 3 fecha período; 5 envia o próximo lote.");
        linha(13, "7. No início, setas escolhem município; F3 abre o menu desse município.");
        linha(14, "8. F2: opção 8 muda o município do usuário. Selecione o mesmo no painel");
        linha(15, "   para usar F8/F9 sobre esse destino. A seleção do painel é independente.");
        linha(16, "Tab percorre serviços e testes. PgUp/PgDn percorrem a saída da aba.");
        linha(17, "Digite uma resposta por vez. Os menus exibem todas as ações disponíveis.");
        linha(18, "F10 encerra os serviços deste painel e preserva os bancos de dados.");
    } else if (tela < 0) {
        attron(A_BOLD); linha(5, "INÍCIO — os serviços continuam ativos ao trocar de aba"); attroff(A_BOLD);
        int vivos = 0;
        for (int i = 0; i < 14; i++) vivos += processos[i].vivo;
        snprintf(titulo, sizeof titulo, "Processos ativos: %d/14 | Portas: RPC %s, federal %s, origem %s", vivos, rpc, fed, origem);
        linha(7, titulo);
        snprintf(titulo, sizeof titulo, "Município selecionado: %s  [setas para trocar]", municipios[municipio]); linha(9, titulo);
        linha(11, "1  Usuário       — vacina, consulta, cadastro, viagem e emergência");
        linha(12, "2  Município     — estoque, pendências, sincronização e queda de conexão");
        linha(13, "3  Estado        — cadastro estadual, balanço, estoques e notificações");
        linha(14, "4  Federal       — lotes, períodos e consulta de pendências");
        linha(15, "5  Origem externa— notificações recebidas pelo outro estado simulado");
        linha(16, "6  Testes        — executar unidades e cenários automaticamente");
        linha(17, "F7 distribui o lote do período atual (reenvio não duplica recursos).");
        linha(18, "Para começar: aguarde a sincronização, pressione F2 e escolha 7 (estoque).");
        int y = 20;
        for (int i = 0; i < 14 && y < LINES - 4; i++) if (!processos[i].vivo) {
            snprintf(titulo, sizeof titulo, "ATENÇÃO: %s encerrou. Tab abre os logs; F10 e ./iniciar para reiniciar.", processos[i].nome); linha(y++, titulo);
        }
    } else {
        Processo *p = &processos[tela];
        snprintf(titulo, sizeof titulo, "%s | %s | Tab: próxima aba | PgUp/PgDn: histórico", p->nome, p->vivo ? "ATIVO" : "ENCERRADO / NÃO INICIADO");
        attron(A_BOLD); linha(4, titulo); attroff(A_BOLD);
        int disponiveis = LINES - 10, ultimo = p->linha - rolagem;
        int primeiro = ultimo - disponiveis + 1;
        if (primeiro < 0) primeiro = 0;
        if (primeiro < p->linha - HIST + 1) primeiro = p->linha - HIST + 1;
        for (int j = primeiro, y = 5; j <= ultimo && y < LINES - 5; j++, y++) linha(y, p->texto[j % HIST]);
        snprintf(titulo, sizeof titulo, "Resposta > %.180s", entrada); linha(LINES - 4, titulo);
    }
    mvhline(LINES - 3, 0, ACS_HLINE, COLS);
    linha(LINES - 2, aviso);
    linha(LINES - 1, "F1 volta ao início | Ctrl+Q ou F10 encerra tudo | dados preservados");
    refresh();
}

static void tecla(int c)
{
    if (c == KEY_F(10) || c == 17 || c == 3) { sair = 1; return; }
    if (c == KEY_F(1)) { selecionar(-1); return; }
    if (c == KEY_F(2)) { selecionar(13); return; }
    if (c == KEY_F(3)) { selecionar(3 + municipio); return; }
    if (c == KEY_F(4)) { selecionar(2); return; }
    if (c == KEY_F(5)) { selecionar(1); return; }
    if (c == KEY_F(6)) { ajuda = !ajuda; return; }
    if (c == KEY_F(7)) { enviar(1, "5\n"); selecionar(1); return; }
    if (c == KEY_F(8)) { enviar(3 + municipio, "7\n"); selecionar(3 + municipio); return; }
    if (c == KEY_F(9)) { enviar(3 + municipio, "6\n"); selecionar(3 + municipio); return; }
    if (c == '\t') { selecionar((tela + 1) % N); return; }
    if (ajuda) return;
    if (tela < 0) {
        if (c == KEY_RIGHT || c == KEY_DOWN) municipio = (municipio + 1) % 10;
        if (c == KEY_LEFT || c == KEY_UP) municipio = (municipio + 9) % 10;
        if (c == '1') selecionar(13);
        if (c == '2') selecionar(3 + municipio);
        if (c == '3') selecionar(2);
        if (c == '4') selecionar(1);
        if (c == '5') selecionar(0);
        if (c == '6') {
            if (!processos[14].vivo) {
                if (processos[14].fd >= 0) close(processos[14].fd);
                memset(&processos[14], 0, sizeof processos[14]); processos[14].fd = -1;
                char *args[] = {"/bin/sh", "-c", "make test && make cenarios", NULL};
                if (iniciar(14, "Testes automatizados", args)) snprintf(aviso, sizeof aviso, "Falha ao iniciar testes.");
            }
            selecionar(14);
        }
        return;
    }
    if (c == KEY_PPAGE) { if (rolagem < HIST - 30 && rolagem < processos[tela].linha) rolagem += 10; return; }
    if (c == KEY_NPAGE) { rolagem = rolagem > 10 ? rolagem - 10 : 0; return; }
    size_t n = strlen(entrada);
    if (c == '\n' || c == KEY_ENTER || c == '\r') {
        char comando[258]; snprintf(comando, sizeof comando, "%s\n", entrada);
        enviar(tela, comando); entrada[0] = '\0'; rolagem = 0;
    } else if (c == KEY_BACKSPACE || c == 127 || c == 8) { if (n) entrada[n - 1] = '\0'; }
    else if (c >= 32 && c <= 255 && n < sizeof entrada - 1) { entrada[n] = (char)c; entrada[n + 1] = '\0'; }
}

static int porta_valida(const char *s)
{
    char *fim; errno = 0; long n = strtol(s, &fim, 10);
    return !errno && *s && !*fim && n > 1024 && n <= 65535;
}

/* Falha antes de criar processos quando uma porta da demonstração já está em uso. */
static int porta_livre(const char *s)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0), sim = 1;
    if (fd < 0) return 0;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &sim, sizeof sim);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr); addr.sin_family = AF_INET; addr.sin_port = htons((unsigned short)atoi(s));
    int ok = bind(fd, (struct sockaddr *)&addr, sizeof addr) == 0;
    close(fd); return ok;
}

/* A criação do processo não garante que seu socket já esteja ouvindo.
 * Esperar prontidão evita corridas de inicialização, sobretudo na reabertura. */
static int aguardar_porta(const char *porta)
{
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr); addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)atoi(porta)); inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    struct timespec pausa = {0, 20000000};
    for (int i = 0; i < 250 && !sair; i++) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return -1;
        int ok = connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0;
        close(fd);
        if (ok) return 0;
        coletar(); nanosleep(&pausa, NULL);
    }
    errno = ETIMEDOUT; return -1;
}

/* Entrada pública: argumentos opcionais alteram apenas as três portas locais.
 * Retorna zero ao encerrar normalmente; erro de configuração retorna não zero. */
int main(int argc, char **argv)
{
    for (int i = 0; i < N; i++) processos[i].fd = -1;
    processos[14].nome = "Testes automatizados";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help")) {
            puts("Uso: ./iniciar [--rpc 7100] [--fed 9000] [--origem 9200]\nF1 início; F2 usuário; F3 município; F4 estado; F5 federal; F6 ajuda; F10 sair."); return 0;
        }
        char *destino = !strcmp(argv[i], "--rpc") ? rpc : !strcmp(argv[i], "--fed") ? fed : !strcmp(argv[i], "--origem") ? origem : NULL;
        if (!destino || i + 1 == argc || !porta_valida(argv[i + 1])) { fprintf(stderr, "Argumento inválido; use ./iniciar --help\n"); return 2; }
        snprintf(destino, 8, "%s", argv[++i]);
    }
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) { fprintf(stderr, "Abra ./iniciar em um terminal interativo.\n"); return 2; }
    if (atoi(rpc) == atoi(fed) || atoi(rpc) == atoi(origem) || atoi(fed) == atoi(origem) || !porta_livre(rpc) || !porta_livre(fed) || !porta_livre(origem)) {
        fprintf(stderr, "Porta ocupada ou repetida. Encerre a execução anterior ou use --rpc/--fed/--origem.\n"); return 2;
    }
    mkdir("data", 0755);
    /* Lock POSIX impede duas interfaces escrevendo nos mesmos bancos. */
    int lock = open("data/painel.lock", O_CREAT | O_RDWR, 0600);
    struct flock trava; memset(&trava, 0, sizeof trava); trava.l_type = F_WRLCK; trava.l_whence = SEEK_SET;
    if (lock < 0 || fcntl(lock, F_SETLK, &trava) < 0) { fprintf(stderr, "Já existe um painel usando estes dados.\n"); return 2; }
    fcntl(lock, F_SETFD, FD_CLOEXEC);
    snprintf(endpoint_rpc, sizeof endpoint_rpc, "127.0.0.1:%s", rpc);
    snprintf(endpoint_fed, sizeof endpoint_fed, "127.0.0.1:%s", fed);
    snprintf(endpoint_origem, sizeof endpoint_origem, "127.0.0.1:%s", origem);
    signal(SIGPIPE, SIG_IGN); signal(SIGINT, sinal); signal(SIGTERM, sinal); signal(SIGHUP, sinal);
    /* Inicializar a tela antes dos filhos evita órfãos se TERM for inválido. */
    setlocale(LC_ALL, "");
    initscr(); raw(); noecho(); keypad(stdscr, TRUE); curs_set(0); timeout(100);
    char *a[] = {"./bin/origem_mock", origem, "data/origem.db", NULL};
    char *b[] = {"./bin/federacao_mock", fed, endpoint_origem, NULL};
    char *c[] = {"./bin/estado_mg", "--rpc", rpc, "--fed", endpoint_fed, NULL};
    if (iniciar(0, "Origem externa", a) || aguardar_porta(origem) ||
        iniciar(1, "Federal", b) || aguardar_porta(fed) ||
        iniciar(2, "Estado MG", c) || aguardar_porta(rpc)) goto erro;
    for (int i = 0; i < 10; i++) {
        char *m[] = {"./bin/municipio", (char *)municipios[i], "--estado", endpoint_rpc, NULL};
        if (iniciar(3 + i, municipios[i], m)) goto erro;
    }
    char *u[] = {"./bin/usuario", "uberaba", "13.1.1", NULL};
    if (iniciar(13, "Usuário", u)) goto erro;
    /* raw desativa XON/XOFF: Ctrl+Q chega ao painel, não ao driver. */
    while (!sair) { coletar(); desenhar(); int ch = getch(); if (ch != ERR) tecla(ch); }
    endwin(); lote_enviado = 1; encerrar(); close(lock);
    puts("Demonstração encerrada. Dados preservados em data/."); return 0;
erro:
    endwin(); perror("Falha ao iniciar painel"); lote_enviado = 1; encerrar(); close(lock); return 1;
}
