# Roadmap

Ideias e mods futuros pro MTG Counter. Nada aqui está agendado ou em
implementação — é uma lista de possibilidades pra priorizar quando alguém
tiver tempo/vontade de encarar.

## Prioridade atual

Ordem definida em conversa de planejamento (2026-08-02). Os itens 1 e 3 são
pré-requisito prático do item 5 (case 3D depende de saber o que precisa
caber fisicamente), por isso ficam antes na lista. A lista de compras de
cada mod fica junto do próprio mod, não separada no fim.

### 1. Mod de bateria (módulo carrega+boost + LiPo + chave liga/desliga)

**O quê:** módulo de bateria + bateria LiPo + chave liga/desliga física,
pra usar o contador sem depender de cabo USB na mesa.

**Considerações técnicas (pesquisado em 2026-08-02):**
- Confirmado em duas fontes técnicas independentes: a CYD **não tem
  conector nem circuito de bateria de fábrica** — alimentação é só via
  micro-USB 5V, com dois reguladores AMS1117@3.3V internos. Ou seja, um
  TP4056 puro **não é suficiente sozinho**: ele carrega a bateria mas só
  entrega 3.7–4.2V, e a placa precisa de 5V — falta um conversor step-up
  no meio.
- Consumo medido pela comunidade: **~115mA com o backlight no brilho
  máximo** (cai ~40% escurecendo via PWM no pino do backlight).
- Decisão tomada: usar um módulo **tudo-em-um** (carrega + boost 5V, tipo
  "UPS" com power-path de verdade) em vez de TP4056 + step-up separados —
  menos fiação e mais seguro pra um primeiro mod. A alternativa com
  módulos separados (TP4056 + MT3608) é mais barata mas exige cuidado na
  fiação porque um TP4056 puro não faz power-path (carregar e usar ao
  mesmo tempo com segurança).
- A maioria dos módulos desse tipo é vendida pra bateria **18650**
  (cilíndrica, com suporte metálico), mas o circuito interno é o mesmo de
  uma LiPo de bolso — quase todos trazem também um pad JST-PH pra soldar
  a bateria direto, sem usar o suporte cilíndrico. **Conferir isso na
  descrição do produto antes de comprar**, já que o suporte cilíndrico não
  cabe bem num case fino.
- A chave liga/desliga deve ficar na **saída de 5V** do módulo (entre o
  módulo e a CYD), não na linha da bateria — assim o carregamento
  continua funcionando com o aparelho desligado (comportamento de UPS de
  verdade: pluga o USB, carrega, independente da chave).
- A carcaça original da CYD não tem espaço interno pra bateria — esse mod
  depende do case customizado do item 5.

**Em aberto:** capacidade final da bateria — estimativa grosseira de
1500–2000mAh dá ~6–9h de uso contínuo (considerando perda do boost), mas
relatos da comunidade com setups parecidos variam bastante (1h30 a 5h) —
vale medir na prática depois de montado.

**Pra revisar na próxima sessão:** thread com discussão específica sobre
alimentar a CYD por bateria —
[issue #47](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/issues/47),
em especial [este comentário](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/issues/47#issuecomment-2311551210)
(ainda não lido/avaliado).

**Lista de compras:**
- Módulo carregador + boost 5V (tudo-em-um): [DD05CVSA — Usinainfo](https://www.usinainfo.com.br/carregador-de-bateria/modulo-carregador-e-boost-para-bateria-litio-18650-com-saida-5v-12a-dd05cvsa-9137.html)
  ou alternativa no Mercado Livre: [Módulo Step Up UPS Carregador, entra 5V sai 5V](https://www.mercadolivre.com.br/modulo-step-up-ups-carregador-1s-18650-entra-5v-e-sai-5v-nfe/up/MLBU603703887)
- Bateria LiPo, conector JST-PH 2.0mm 2 pinos, 1500–2000mAh: [listagem no Mercado Livre](https://lista.mercadolivre.com.br/bateria-3.7v-conector-jst)
- Chave liga/desliga (slide switch): [pack de 5un, 0.3A/50V DC — Mercado Livre](https://produto.mercadolivre.com.br/MLB-3170465443-mini-chave-liga-desliga-pacote-com-5-unidades-_JM)
  (bem acima do consumo da placa, ~115–180mA)

### 2. Múltiplos layouts de tela

**O quê:** hoje só existe o layout do deck Cycling Storm (vida + swamp/storm
+ manas). Adicionar um modo "Deck Genérico" — só vida do Opponent e do
FernandoRF — pra partidas que não usam as mecânicas do Cycling Storm.

**Decisões tomadas (conversa de 2026-08-09):**
- **Troca de modo:** tela de escolha no boot (duas áreas de toque, uma por
  modo). Sem gesto de troca durante o jogo e sem persistência em
  NVS/Preferences — cada boot volta pra tela de escolha, e trocar de modo
  significa desligar/religar a placa. Revisitar persistência só se, na
  prática, o vai-e-vem entre modos incomodar.
- **Botão de Reset:** continua fazendo só soft-reset dos valores do modo
  atual (comportamento igual ao Cycling Storm) — não volta pra tela de
  escolha.
- **Layout do Deck Genérico:** tela 240×320 dividida em duas metades
  horizontais de 160px. Metade de cima = Opponent (fundo vermelho/laranja),
  metade de baixo = FernandoRF (fundo azul, gradiente). Cada metade tem
  número grande centralizado (vida inicial 20), botão circular "−" à
  esquerda e "+" à direita. Barra fina dividindo as metades, com um ícone
  circular pequeno (placeholder genérico por enquanto) centralizado nela.
  Rodapé com botão de reset (long-press), igual ao Cycling Storm.
- **Toque ±5:** em vez de botões dedicados extras (apertaria o espaço numa
  faixa de 160px), os mesmos botões "+"/"−" fazem toque rápido = ±1 e
  toque-e-segure = ±5.
- **Fundo do modo (decisão explícita, ver alternativa abaixo):** desenhado
  por código (`fillRect`/`drawFastHLine`/`fillCircle` no TFT_eSPI) — cores
  sólidas e gradiente simples, sem arquivo de imagem novo. Escolhido por
  ser mais rápido de implementar e não exigir criar/converter arte.
  **Alternativa anotada pra retomar se o resultado visual não agradar:**
  gerar um PNG com o design desejado (gradiente suave, ícone customizado)
  e converter pra `bg.bin`, no mesmo caminho já usado pelo Cycling Storm —
  mais fiel visualmente, mas dá mais trabalho e usa mais espaço de flash.

**Considerações técnicas (arquitetura):**
- Os arrays `Counter[]`/`TouchRegion[]` já são declarativos no código
  atual, então dá pra ter mais de um conjunto e trocar qual está ativo por
  um ponteiro selecionado na tela de escolha, sem duplicar a lógica de
  desenho/dispatch de toque.
- Toque rápido = ±1 / toque-e-segurar = ±5 no **mesmo** botão exige um
  pequeno acréscimo no modelo de dados de `TouchRegion` (hoje só suporta
  tap OU hold numa mesma área, não os dois combinados — o +10 do Swamp
  funciona porque ocupa uma área separada dos botões de ±1, não a mesma).

### 3. Botões físicos

**O quê:** botões dedicados pra funções rápidas, com reset de partida como
exemplo principal. O liga/desliga físico já fica coberto pelo mod de
bateria (item 1) — esse item é sobre botões *de função*, não de energia.

**Considerações técnicas:**
- GPIOs livres na CYD são escassos (a maioria já está em uso por
  TFT/touch/backlight) — precisa mapear quais pinos sobram antes de
  decidir quantos botões cabem.
- Debounce por software — o projeto já tem um padrão de debounce de toque
  no `.ino` (`TAP_DEBOUNCE_MS`), dá pra reaproveitar a mesma ideia.
- Funções além do reset ficam em aberto pra sugerir/detalhar na hora
  (candidata natural: troca de layout do item 2).

**Em aberto:** quantidade de botões, quais GPIOs disponíveis, lista final
de funções.

**Lista de compras (rascunho, quantidade em aberto):**
- Botões táteis (momentâneos) — quantidade a definir junto com a lista de
  funções e os GPIOs disponíveis

### 4. Histórico de modificações de vida

**O quê:** alguma forma de ver as últimas mudanças de vida na tela, sem
depender de anotar no papel (que é o padrão hoje).

**Considerações técnicas:** ainda não definidas — esse é o item com o
requisito menos claro da lista. Formatos possíveis a avaliar quando for
detalhar de verdade:
- Lista simples dos últimos deltas (ex.: "-3, +1, -2...") numa área
  pequena da tela.
- Botão/gesto de "desfazer última ação" — resolve o caso de uso mais
  comum (toque errado) sem precisar de UI de histórico.
- Log completo com timestamp — mais completo, porém mais complexo e
  consome mais RAM/espaço de tela.

**Em aberto:** praticamente tudo — formato de exibição, quanto histórico
guardar, se cabe na tela sem atrapalhar o resto do layout.

### 5. Case 3D + atualizar README de hardware

**O quê:** dois entregáveis relacionados, que só fazem sentido depois do
hardware (bateria + botões) estar fechado:
- Modelagem de um case 3D que comporte os mods de bateria e botões
  físicos.
- Seção de hardware completa no README (ou um `docs/HARDWARE.md`
  dedicado), pra quem quiser replicar o projeto do zero.

**Referências:**
- [ESP32 Cheap Yellow Display — USB-C version enclosure (Printables)](https://www.printables.com/model/744864-esp32-cheap-yellow-display-usb-c-version-enclosure)
  — ponto de partida pra avaliar depois; conferir se é compatível com a
  revisão da placa usada aqui (o link é da variante USB-C, nossa placa é
  micro-USB) antes de adotar como base.

**Dependência:** faz mais sentido detalhar esse item **depois** dos itens
1 e 3, já que o design do case e a documentação final dependem de saber
que componentes/tamanhos precisam caber fisicamente.

## Outras ideias (sem prioridade definida)

* **Atualização de firmware via WiFi (OTA)**, em vez de precisar plugar USB
  toda vez. Traz de volta a necessidade de WiFi (hoje desligado por
  economia de energia — reavaliar o trade-off) e exige guardar credencial
  de rede em algo tipo `secrets.h`, que **precisa** entrar no `.gitignore`
  desde o commit inicial da feature (senha commitada uma vez fica no
  histórico do git para sempre, mesmo se o arquivo for apagado depois)
* Calibração de touch dedicada (rotina de setup guiada, em vez dos valores
  fixos hardcoded)
* Novo tema de `bg.bin` (relacionado ao item 2 — múltiplos layouts também
  podem significar múltiplos temas visuais, não só telas de conteúdo
  diferente)
