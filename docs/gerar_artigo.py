# Plataforma: Linux ou Unix (macOS). Usa APIs POSIX; NAO roda em Windows.
"""Gera o artigo a partir dos registros de testes; executar no Dockerfile.docs."""
from pathlib import Path
import re
from datetime import date
from docx import Document
from docx.shared import Inches, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_CELL_VERTICAL_ALIGNMENT
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'
DOCS = ROOT / 'docs'

def resultados():
    """Lê evidências locais; retorna contagens e rejeita execução sem sucesso nas duas plataformas."""
    textos = {}
    for nome in ['unidades-v2.out', 'integracao-v2.out', 'linux-v2-cenarios.out']:
        textos[nome] = (BUILD / nome).read_text()
    contagens = re.findall(r'test_\w+: (\d+) testes, (\d+) falhas', textos['unidades-v2.out'])
    if len(contagens) != 6 or any(int(f) for _, f in contagens):
        raise RuntimeError('Unidades incompletas ou com falhas')
    mac = re.search(r'RESULTADO: (\d+) verificações, 0 falhas', textos['integracao-v2.out'])
    linux = re.search(r'RESULTADO: (\d+) verificações, 0 falhas', textos['linux-v2-cenarios.out'])
    if not mac or not linux:
        raise RuntimeError('Integração não foi confirmada nas duas plataformas')
    return sum(int(n) for n, _ in contagens), int(mac[1]), int(linux[1])

def diagrama():
    """Desenha arquitetura usada nos testes em PNG e devolve seu caminho."""
    im = Image.new('RGB', (1600, 900), 'white')
    d = ImageDraw.Draw(im)
    fonte = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 27)
    menor = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 23)
    def caixa(xy, titulo, detalhe):
        d.rounded_rectangle(xy, radius=12, outline='#333333', fill='#F3F3F3', width=3)
        x, y, x2, y2 = xy
        d.text(((x+x2)/2, y+24), titulo, font=fonte, fill='black', anchor='mt')
        d.text(((x+x2)/2, y+70), detalhe, font=menor, fill='black', anchor='mt')
    def seta(a, b):
        d.line([a, b], fill='#333333', width=4)
        x, y = b
        if b[1] > a[1]:
            d.polygon([(x,y),(x-10,y-18),(x+10,y-18)], fill='#333333')
        else:
            d.polygon([(x,y),(x-18,y-10),(x-18,y+10)], fill='#333333')
    caixa((100,35,720,165), 'Federal simulado', 'Lotes e ciência dos tokens')
    caixa((1000,35,1510,165), 'Origem simulada', 'Estado e caixa municipal')
    seta((720,100),(1000,100))
    d.text((855,45), 'TCP token e ACK', font=menor, fill='black', anchor='mt')
    caixa((100,285,720,435), 'Estado de Minas Gerais', 'Cadastro e compensação em SQLite')
    seta((410,165),(410,285))
    d.text((435,220), 'TCP', font=menor, fill='black')
    for x,t in [(55,'Município 1'),(585,'Município 2'),(1115,'Município 10')]:
        caixa((x,615,x+430,755),t,'Processo e banco próprios')
    d.line([(410,435),(410,510),(1330,510)], fill='#333333', width=4)
    d.line([(270,510),(410,510)], fill='#333333', width=4)
    for x in [270,800,1330]:
        seta((x,510),(x,615))
    d.text((1020,455),'ONC RPC sobre TCP e XDR',font=fonte,fill='black',anchor='mt')
    d.text((800,805),'Sem comunicação entre municípios   •   Clientes de usuário locais por FIFO',font=menor,fill='black',anchor='mt')
    path = BUILD / 'arquitetura_artigo.png'
    im.save(path)
    return path

def par(doc, texto, estilo=None):
    """Acrescenta parágrafo de texto no estilo solicitado e retorna o parágrafo."""
    return doc.add_paragraph(texto, estilo)

def tabela(doc, linhas):
    """Cria matriz de cenários com cabeçalho repetido e bordas visíveis; sem retorno."""
    tab = doc.add_table(rows=1, cols=4)
    tab.alignment = WD_TABLE_ALIGNMENT.CENTER
    tab.autofit = False
    larguras = [0.5, 2.6, 2.4, 1.0]
    for col, width in zip(tab.columns, larguras):
        col.width = Inches(width)
    for i, txt in enumerate(['Caso','Verificação','Evidência observada','Resultado']):
        tab.rows[0].cells[i].text = txt
    for linha in linhas:
        for cell, txt in zip(tab.add_row().cells, linha):
            cell.text = txt
    for ri, row in enumerate(tab.rows):
        trpr = row._tr.get_or_add_trPr()
        trpr.append(OxmlElement('w:cantSplit'))
        if ri == 0:
            trpr.append(OxmlElement('w:tblHeader'))
        for ci, cell in enumerate(row.cells):
            cell.width = Inches(larguras[ci])
            cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
            tcpr = cell._tc.get_or_add_tcPr()
            shd = OxmlElement('w:shd'); shd.set(qn('w:fill'), '444444' if ri == 0 else ('F4F4F4' if ri%2 else 'FFFFFF')); tcpr.append(shd)
            borders = OxmlElement('w:tcBorders')
            for edge in ['top','left','bottom','right']:
                el = OxmlElement('w:'+edge); el.set(qn('w:val'),'single'); el.set(qn('w:sz'),'4'); el.set(qn('w:color'),'D9D9D9'); borders.append(el)
            tcpr.append(borders)
            margins = OxmlElement('w:tcMar')
            for edge in ['top','left','bottom','right']:
                el = OxmlElement('w:'+edge); el.set(qn('w:w'),'100'); el.set(qn('w:type'),'dxa'); margins.append(el)
            tcpr.append(margins)
            for p in cell.paragraphs:
                p.paragraph_format.first_line_indent = Inches(0)
                p.paragraph_format.space_after = Pt(3)
                p.paragraph_format.line_spacing = 1.05
                p.alignment = WD_ALIGN_PARAGRAPH.CENTER if ci in [0,3] else WD_ALIGN_PARAGRAPH.LEFT
                for r in p.runs:
                    r.font.size = Pt(10.5); r.font.color.rgb = RGBColor.from_string('FFFFFF' if ri==0 else '000000'); r.bold = ri==0
    par(doc,'Fonte Elaboração própria a partir dos testes automatizados.', 'Caption')

def main():
    """Escreve artigo com capa, revisão, análise, tabela e referências verificadas."""
    unit, mac, linux = resultados()
    doc = Document(); sec = doc.sections[0]
    sec.page_width=Inches(8.5); sec.page_height=Inches(11)
    sec.top_margin=sec.bottom_margin=Inches(0.85)
    sec.left_margin=sec.right_margin=Inches(1)
    sec.different_first_page_header_footer=True
    for nome in ['Normal','Title','Subtitle','Heading 1','Heading 2','Caption','Header','Footer']:
        s=doc.styles[nome]; s.font.name='Times New Roman'; s.font.color.rgb=RGBColor(0,0,0)
    norm=doc.styles['Normal']; norm.font.size=Pt(12)
    norm.paragraph_format.line_spacing=1.15; norm.paragraph_format.space_after=Pt(7)
    norm.paragraph_format.first_line_indent=Inches(0.2)
    norm.paragraph_format.widow_control=True
    for nome, size in [('Heading 1',15),('Heading 2',12)]:
        s=doc.styles[nome]; s.font.size=Pt(size); s.font.bold=True
        s.paragraph_format.first_line_indent=Inches(0)
        s.paragraph_format.space_before=Pt(14); s.paragraph_format.space_after=Pt(7)
        s.paragraph_format.keep_with_next=True
    doc.styles['Caption'].font.size=Pt(10)
    doc.styles['Caption'].font.bold=False
    doc.styles['Caption'].paragraph_format.first_line_indent=Inches(0)
    doc.styles['Title'].font.size=Pt(22); doc.styles['Title'].font.bold=True
    for texto, estilo in [('PONTIFÍCIA UNIVERSIDADE CATÓLICA DE GOIÁS',None),('Sistemas Distribuídos CMP1896',None)]:
        p=par(doc,texto,estilo);p.alignment=WD_ALIGN_PARAGRAPH.CENTER
    par(doc,'')
    p=par(doc,'Sistema distribuído municipalizado de vacinação e consultas','Title');p.alignment=WD_ALIGN_PARAGRAPH.CENTER
    p=par(doc,'Persistência local renovação de recursos e compensação idempotente','Subtitle');p.alignment=WD_ALIGN_PARAGRAPH.CENTER
    par(doc,'')
    for txt in ['Autores [NOME(S) E MATRÍCULA(S)]','Professor [NOME]','Trabalho final da disciplina Sistemas Distribuídos','Goiânia','11 de dezembro de 2026']:
        p=par(doc,txt);p.alignment=WD_ALIGN_PARAGRAPH.CENTER;p.paragraph_format.space_after=Pt(16)
    doc.add_page_break()
    header=sec.header.paragraphs[0];header.text='Sistemas Distribuídos CMP1896';header.style=doc.styles['Header']
    footer=sec.footer.paragraphs[0];footer.alignment=WD_ALIGN_PARAGRAPH.RIGHT
    footer.add_run('Página ');field=OxmlElement('w:fldSimple');field.set(qn('w:instr'),'PAGE');footer._p.append(field)
    doc.add_heading('Resumo',1)
    par(doc,f'Este artigo apresenta uma simulação acadêmica em C de vacinação e consultas organizada em três níveis: federal, estadual e municipal. Um estado mantém cadastro e compensações, enquanto dez processos municipais preservam estoque e histórico em SQLite. A comunicação utiliza sockets TCP e ONC RPC. Eventos com identificadores únicos são sincronizados após interrupções de rede, sem repetir efeitos contábeis. A solução inclui renovação de consultas em ciclos de 30 dias, registro configurável de emergência e tokens com extensões opcionais. A avaliação executou {unit} verificações unitárias e {mac} verificações de integração no macOS, além de {linux} verificações de integração em Debian Linux. Os cenários confirmaram atendimento local e externo, ressarcimento, continuidade offline, limites regulares e consulta de pendências. As regras não confirmadas pelo professor são tratadas como premissas de projeto. Os resultados representam uma demonstração controlada, sem integração com o SUS real ou com o federal definitivo.')
    par(doc,'Palavras chave Sistemas distribuídos. RPC. Consistência eventual. Idempotência. SQLite.')
    doc.add_heading('Abstract',1)
    par(doc,f'This paper presents an academic C simulation of vaccination and medical appointments organized into federal, state, and municipal levels. A state maintains registration and compensation records, while ten independent municipal processes store resources and events in SQLite. Communication uses TCP sockets and ONC RPC. Stable event identifiers support retry-safe synchronization after network interruptions. The implementation includes 30-day appointment renewal, configurable emergency records, and versioned tokens with optional extensions. Evaluation comprised {unit} unit checks and {mac} integration checks on macOS, and {linux} integration checks on Debian Linux. The scenarios exercised local and external service, resource compensation, offline operation, regular quotas, and pending-event queries. Unconfirmed classroom requirements are explicitly documented as assumptions. Results apply to the controlled simulation and do not establish production readiness or interoperability with the actual federal service.')
    par(doc,'Keywords Distributed systems. RPC. Eventual consistency. Idempotence. SQLite.')
    doc.add_heading('1 Introdução',1)
    par(doc,'A descentralização do atendimento cria um problema de coordenação: o município que presta um serviço nem sempre é o município de origem da pessoa. O uso de recursos deve ser registrado localmente, mas a redistribuição futura depende de informações que podem chegar com atraso. O trabalho utiliza a organização federativa como analogia didática e não reproduz normas operacionais do SUS.')
    par(doc,'O objetivo é implementar um estado e pelo menos dez municípios, preservando o atendimento com dados locais durante falhas de comunicação e reconciliando os efeitos quando a conexão retorna. O federal definitivo é externo ao grupo; dois programas auxiliares simulam a distribuição federal e o recebimento de notificações em outro estado. A apresentação distingue requisitos expressos, interpretações parametrizadas e limitações observadas. Não foram implementados grafos nem interface gráfica.')
    doc.add_heading('2 Revisão',1)
    doc.add_heading('2 1 Organização distribuída e centralização',2)
    par(doc,'Coulouris et al. (2012) oferecem uma base para analisar processos que cooperam por comunicação em rede. Neste projeto, o cadastro central no estado não transforma toda a aplicação em um único banco centralizado: cada município continua responsável por seu próprio banco, por atendimentos e por registros ainda não compartilhados. Uma alternativa exclusivamente central simplificaria consultas globais, mas tornaria o atendimento dependente da disponibilidade do enlace estadual. A opção municipalizada reduz essa dependência e exige reconciliação posterior.')
    doc.add_heading('2 2 Sockets e chamadas remotas',2)
    par(doc,'Stevens, Fenner e Rudoff (2004) são a referência de programação de rede Unix adotada. O transporte TCP é um fluxo de bytes; o código não presume correspondência entre uma escrita e uma leitura. Mensagens federais são delimitadas por nova linha, com acumulação de fragmentos e repetição de envios parciais. O ONC RPC, descrito por Thurlow (2009), utiliza XDR para representar dados de maneira independente da ordem de bytes da máquina. O arquivo saude.x gera os stubs, e o programa fornece uma porta TCP fixa, sem depender do rpcbind.')
    doc.add_heading('2 3 Operação local e consistência eventual',2)
    par(doc,'Van Steen e Tanenbaum (2023) fornecem a fundamentação para discutir falhas parciais e coordenação distribuída. A aplicação assume que mensagens e confirmações podem se perder. A persistência local permite continuar parte do trabalho, e a consistência eventual decorre da entrega posterior dos eventos pendentes. Idempotência significa que reapresentar o mesmo evento não repete seus efeitos. Uma transação local não torna atômica uma operação em todos os processos; por isso a sincronização combina persistência, reenvio e deduplicação. Não há replicação síncrona, eleição de líder ou balanceamento de carga implementados.')
    doc.add_heading('3 Apresentação do problema',1)
    par(doc,'A configuração padrão modela dez municípios de Minas Gerais. Cada município recebe 50 vacinas, somando três tipos, e 50 consultas por ciclo. A cota fixa é a simplificação expressamente solicitada para o exercício. O programa não usa dados demográficos reais nem critérios políticos; uma distribuição per capita com população validada permanece como extensão opcional. A escolha de um destino com estoque usa ordem determinística dos códigos municipais, sem distâncias.')
    par(doc,'O atendimento externo consome o estoque de quem atende. O estado registra a origem e cria uma obrigação de compensação para a próxima distribuição. Entre municípios do mesmo estado, a transferência deve conservar o lote federal. Entre estados, o token identifica a pessoa, o recurso e a origem que terá débito. O federal precisa tomar ciência mesmo quando a notificação é entregue diretamente ao receptor externo.')
    par(doc,'Os requisitos não funcionais incluem portabilidade Linux e macOS, tratamento de interrupções, persistência e ausência de duplicação por reenvio. As consultas são recursos virtuais com validade de 30 dias; por padrão a sobra vence. Emergência é uma exceção configurável: quando falta saldo, registra-se uma obrigação contábil a quitar, sem representar a criação física de uma vacina. Atendimento comum offline exige cache prévio; emergência aceita identificação provisória válida, sem criar cadastro oficial.')
    doc.add_heading('4 Análise',1)
    doc.add_heading('4 1 Arquitetura e responsabilidades',2)
    par(doc,'O estado mantém cadastro, fotografias de estoque, lista de pendências e razão de transferências. O município executa atendimento, controla saldo e dívida e guarda a fila de eventos. O usuário utiliza um cliente de terminal conectado ao município por FIFO local. Cada identidade municipal possui um lock para impedir duas instâncias concorrentes no mesmo espaço de FIFOs. A Figura 1 resume os processos dos testes.')
    p=par(doc,'Figura 1 Arquitetura da simulação','Caption');p.paragraph_format.keep_with_next=True
    p=doc.add_paragraph();p.alignment=WD_ALIGN_PARAGRAPH.CENTER;p.add_run().add_picture(str(diagrama()),width=Inches(6.4))
    par(doc,'Fonte Elaboração própria. A origem externa representa um estado e uma caixa municipal persistente de teste.','Caption')
    doc.add_heading('4 2 Identificadores e cadastro',2)
    par(doc,'O ID usa 64 bits, com 5 para estado, 13 para município e 46 para pessoa. As funções make_id, id_estado, id_mun e id_pessoa montam e extraem campos. A configuração permite inverter a ordem dos campos e testar 16 bits municipais, preservando o padrão solicitado. Campo zero é inválido. A tabela estadual acadêmica usa MG 13 e SP 25, pois os códigos oficiais de UF não cabem todos em cinco bits. O cadastro contém nome, localidade e CPF base de nove dígitos em uint32_t; os verificadores de um CPF completo não são armazenados.')
    par(doc,'Cada atendimento recebe um UID aleatório de 128 bits persistido antes do primeiro envio. A sequência local permanece útil para ACK, mas não é a identidade global do evento. Um reenvio com o mesmo UID e conteúdo diferente é recusado. A hipótese de colisão aleatória não é matematicamente impossível, porém a unicidade no banco e a comparação do conteúdo impedem confirmação silenciosa de um conflito.')
    doc.add_heading('4 3 Mensagens e notificações',2)
    par(doc,'O cabeçalho de token tem formato TOKEN 1 id_pendencia id_usuario item quantidade uf_atendimento. O número 1 é a versão; pessoa e recurso constituem o conteúdo básico. Após o separador vertical podem existir extensões chave=valor, separadas por ponto e vírgula. As extensões correntes incluem municipio_origem, municipio_atendimento, periodo e uid. Campos conhecidos são validados e campos desconhecidos são ignorados, permitindo evolução sem alterar o cabeçalho.')
    par(doc,'O receptor externo persiste o token, a caixa municipal e o débito por categoria antes de devolver ACK. O teste de um visitante de SP confirmou cota seguinte de 49 na origem. O federal simulado persiste a ciência do token. O estado que prestou o serviço agenda um crédito externo único, separado do lote base; sua contrapartida é o débito já registrado no receptor. Esse receptor é um simulador, não uma implementação completa do estado de outro grupo.')
    doc.add_heading('4 4 Renovação e compensação',2)
    par(doc,'O lote federal informa separadamente vacinas e consultas. Para dez municípios, o padrão é 500 de cada recurso. Reenviar o lote do mesmo período não concede direitos novamente. O estado avança períodos pelo relógio, e o município também verifica a validade local quando está offline. A duração pode ser reduzida para testes; o padrão de 30 dias não foi substituído por uma duração fictícia na operação normal. O relógio controlado dos testes permite verificar a virada sem aguardar um mês.')
    par(doc,'A compensação interna é uma transferência pareada. O crédito só é concedido até o valor que a origem consegue ceder na parcela corrente; o excedente permanece pendente. O teste com 70 transferências de influenza, contra uma parcela de 25 da origem, preservou o total de 1500 vacinas de três lotes e manteve 45 transferências para ciclos posteriores. Isso evita criar direitos por limitar um débito a zero e conceder todo o crédito correspondente.')
    par(doc,'A política adotada permite descontar de outro tipo de vacina quando a origem não recebe o tipo consumido fora; essa interpretação não foi confirmada pelo professor. Consultas vencidas não são reintroduzidas por créditos antigos. Emergências sem saldo criam dívida persistente, e o lote seguinte primeiro quita a dívida. No cenário integrado, a renovação de Uberlândia resultou em 48 consultas: cota 50, menos uma compensação externa ao município e uma dívida emergencial. Recursos ressarcidos acima da capacidade de estoque permanecem como direitos ainda não retirados.')
    doc.add_heading('4 5 Sincronização e integridade',2)
    par(doc,'A transação municipal grava consumo ou dívida, evento, período e hash. A transação estadual grava atendimento, pendência e compensação juntos. Os ACKs são individuais: um erro em outro evento do mesmo lote não impede confirmar os registros válidos. O lote RPC transporta até 32 eventos e preserva o período original, inclusive quando o estado já fechou esse ciclo. O banco relacional oferece atomicidade local conforme a documentação do SQLite (s.d.), mas não constitui uma transação distribuída entre bancos distintos.')
    par(doc,'O log encadeado SHA-256 cobre os campos imutáveis, incluindo período e emergência. O status de sincronização fica fora do hash. Triggers impedem atualização e remoção pelos comandos usuais; o verificador recompõe a cadeia. Um administrador ainda pode reescrever todo o banco. A comparação com uma âncora guardada fora do banco é necessária para detectar reescrita coerente ou truncamento do final. Não há consenso distribuído nem blockchain operacional.')
    doc.add_heading('4 6 Avaliação experimental',2)
    par(doc,f'Foram executadas {unit} verificações unitárias e {mac} verificações de integração no macOS ARM64, com Apple Clang, além de {linux} verificações de integração em Debian 12 ARM64, com GCC e libtirpc. A integração inicia dez municípios independentes, estado, federal e origem simulada. As unidades exercitam também um relógio controlado para expiração offline. Os resultados são funcionais; não foram medidos latência, vazão ou disponibilidade probabilística.')
    p=par(doc,'Tabela 1 Cenários executados e resultados','Caption');p.paragraph_format.keep_with_next=True
    tabela(doc,[
        ('a','Atendimento no próprio município','Influenza 25 para 24','Passou'),
        ('b','Falta local e encaminhamento estadual','Febre amarela em Frutal','Passou'),
        ('c','Outro município do mesmo estado','Uberlândia em Frutal e lote federal 500','Passou'),
        ('d','Outro estado e token com débito','Origem com cota 49 e reenvio sem duplicação','Passou'),
        ('e','Atendimento offline e retorno','Um registro adicional e reenvio idempotente','Passou'),
        ('f','Limites e renovação de recursos','50 vacinas e 50 consultas regulares; renovação com 48','Passou'),
        ('g','Emergência sem saldo','Dívida 1 e quitação no lote seguinte','Passou'),
        ('h','Pergunta federal sobre pendências','Resposta SYNC e ciência persistida do token','Passou'),
    ])
    par(doc,'O exemplo de sala Uberlândia em Araguari foi exercitado com a mesma relação de origem e destino, utilizando Uberlândia em Frutal, que pertence ao conjunto original de dez municípios. Não foi atribuída a Frutal uma identidade de Araguari. A consulta federal retorna observações recentes ou contagem desconhecida; não afirma conhecer atendimentos produzidos durante uma partição.')
    doc.add_heading('4 7 Premissas limitações e custos',2)
    par(doc,'São premissas ainda negociáveis: cota fixa de 50 por categoria; ciclo de 30 dias; sobra de consultas zerada; emergência habilitada com dívida; crédito de uma unidade por atendimento externo; troca de tipo no débito de vacinas; tabela acadêmica de UFs; e uso de ONC RPC. Configurações alternativas de acumulação e emergência existem como constantes. O modelo pressupõe relógios razoavelmente alinhados e não possui protocolo de sincronização de relógios. O federal real ainda exige um contrato de interoperabilidade.')
    par(doc,'O custo de comunicação cresce com o número de eventos sincronizados; cada lote contém no máximo 32 eventos. A identificação por chave primária utiliza o índice do SQLite, enquanto a montagem da parcela percorre as transferências pendentes e o conjunto fixo de municípios. O verificador percorre linearmente o histórico. As cotas consultam eventos do período e podem exigir novos índices em históricos grandes. O armazenamento cresce com o histórico, pois não há compactação ou exclusão automática de doses.')
    par(doc,'As vantagens são continuidade local, recuperação por reenvio e auditabilidade dos efeitos contábeis. As limitações incluem ausência de TLS e autenticação, laços de eventos serializados, atendimento comum dependente de cache quando offline, esquema de banco v2 sem migração automática e uso de inteiros de tempo estaduais sujeitos ao limite de 2038. O programa recusa bancos antigos sem apagá-los. Não se certificou compatibilidade com todas as distribuições, arquiteturas ou falhas de hardware. A prova experimental cobre apenas os cenários descritos.')
    doc.add_heading('5 Conclusão',1)
    par(doc,'A implementação demonstrou atendimento municipal independente, persistência local e reconciliação idempotente com o estado. Os testes confirmaram os oito grupos de cenários solicitados nas duas plataformas avaliadas. A transferência pareada corrigiu o risco de criar recursos na compensação interna, e a distinção entre lote base, crédito externo e dívida emergencial tornou explícita a origem de cada ajuste. A renovação de consultas também passou a funcionar sem conexão contínua.')
    par(doc,'Não foram implementados o federal definitivo, distribuição per capita com dados populacionais reais, consenso, tolerância à perda completa do banco local ou integração com sistemas de saúde reais. Trabalhos futuros incluem validar o protocolo entre grupos, definir a política clínica e contábil de emergência, substituir tempos estaduais por inteiros de 64 bits, acrescentar segurança de transporte e avaliar desempenho sob carga. A entrega mantém campos de autoria e professor para preenchimento com os dados oficiais do grupo.')
    doc.add_heading('Referências',1)
    refs=[
        'COULOURIS, George; DOLLIMORE, Jean; KINDBERG, Tim; BLAIR, Gordon. Distributed systems: concepts and design. 5. ed. [S. l.]: Pearson, 2012. Disponível em: https://www.pearson.com/en-us/subject-catalog/p/distributed-systems-concepts-and-design/P200000003160/9780132143011. Acesso em: 11 dez. 2026.',
        'STEVENS, W. Richard; FENNER, Bill; RUDOFF, Andrew M. UNIX network programming: the sockets networking API. 3. ed. [S. l.]: Addison-Wesley Professional, 2004. v. 1. Disponível em: https://www.informit.com/store/unix-network-programming-volume-1-the-sockets-networking-9780131411555. Acesso em: 11 dez. 2026.',
        'VAN STEEN, Maarten; TANENBAUM, Andrew S. Distributed systems. 4. ed. [S. l.]: distributed-systems.net, 2023. Disponível em: https://www.distributed-systems.net/index.php/books/ds4/. Acesso em: 11 dez. 2026.',
        'THURLOW, Robert. RPC: remote procedure call protocol specification version 2. [S. l.]: RFC Editor, 2009. RFC 5531. DOI: 10.17487/RFC5531. Disponível em: https://www.rfc-editor.org/info/rfc5531/. Acesso em: 11 dez. 2026.',
        'SQLITE. Atomic commit in SQLite. [S. l.]: SQLite, [s. d.]. Disponível em: https://www.sqlite.org/atomiccommit.html. Acesso em: 11 dez. 2026.'
    ]
    for ref in refs:
        p=par(doc,ref);p.alignment=WD_ALIGN_PARAGRAPH.LEFT;p.paragraph_format.first_line_indent=Inches(0);p.paragraph_format.space_after=Pt(10)
        p.paragraph_format.keep_together=True
    doc.core_properties.title='Sistema distribuído municipalizado de vacinação e consultas'
    doc.core_properties.subject='Trabalho final CMP1896 PUC Goiás'
    doc.core_properties.author='[NOME(S) E MATRÍCULA(S)]'
    doc.core_properties.comments='Dados de autoria e professor aguardam preenchimento pelo grupo.'
    # Remove resíduos de tema e bordas do modelo interno, inclusive a linha
    # azul do estilo Title que não pertence a um artigo acadêmico.
    for estilo in doc.styles:
        for borda in list(estilo.element.iter(qn('w:pBdr'))):
            borda.getparent().remove(borda)
        for fontes in estilo.element.iter(qn('w:rFonts')):
            for atributo in list(fontes.attrib):
                if 'theme' in atributo.lower():
                    del fontes.attrib[atributo]
    for p in doc.paragraphs:
        for borda in list(p._p.iter(qn('w:pBdr'))):
            borda.getparent().remove(borda)
    out=DOCS/'artigo_tecnico.docx';doc.save(out);print(out)

if __name__=='__main__':
    main()
