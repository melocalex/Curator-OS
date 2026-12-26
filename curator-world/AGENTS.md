# Prompt de continuidade · Curator World CW05

Continue o RPG no Parque Piauí em 1996. Antes de editar, leia README.md e o estado do Git. Preserve o trabalho local. Cada nova rua deve oferecer uma memória, um encontro ou uma dica que leve a um jogo real do catálogo. Use linguagem brasileira natural e mantenha a versão em inglês. Distinga referências documentadas de improvisações narrativas.

## Engenharia do jogo

Consulte ENGINE-200.md com os comandos abaixo. Cada tarefa tem um número estável. Ao pedir uma tarefa a outro agente indique o ID, o teste esperado e quais arquivos ele pode editar.

~~~sh
python3 atelier.py backlog --status open --group Missões
python3 atelier.py graph dupla
python3 atelier.py batch example-batch.json
python3 atelier.py batch example-batch.json --apply
python3 atelier.py undo ID_DA_REVISAO
python3 atelier.py undo ID_DA_REVISAO --apply
~~~

Em [dupla](world/missions/dupla.json), after vazio permite começar por qualquer uma das duas pistas. Uma lista de IDs exige todas as etapas indicadas. O último passo entrega o jogo. O compilador rejeita ciclos e atalhos até a recompensa. Para missões paralelas use pistas que façam sentido até o final. O grafo calcula a quantidade de ordens válidas e estados de progresso, independentemente de deslocamento e horários.

O lote recebe mudanças em tuning, weather, residents/nome, missions/nome e operações em rooms/nome. Use routine para mudar hours, route, motion, pace ou facing de um ator local. Use lane para alterar uma faixa por índice e copy para duplicar um grupo sem portas nem interações pela origem dos objetos. Veja example-batch.json. Um lote valida o jogo antes de publicar, trava outros lotes e registra a revisão em build/world-review/batches. Se uma gravação falha, tenta restaurar os arquivos já trocados. O desfazer exige que a versão aplicada permaneça intacta. Lotes e importadores compartilham uma trava. O próximo comando de escrita recupera o lote interrompido e recusa sobrescrever edições externas. Passe --expected com a revisão mostrada na prévia para fixar a versão aprovada.

## Caminho rápido

Rode os exemplos em curator-world com Pillow instalado. O modo padrão dos comandos de importação e de edição do mapa compila uma cópia temporária e informa o hash. Acrescente `--apply` para gravar. Faça a revisão visual separadamente. Depois de criar identificadores rode `python3 agent.py ids`. Uma substituição de sala inteira traz tudo do arquivo exportado. Confira o diff antes de misturar edições de agentes diferentes.

```sh
python3 atelier.py inspect padaria
python3 atelier.py quest fzero padaria.gol eletronica.veloz > /tmp/corrida.json
python3 atelier.py npc escola mauro 5 8 > /tmp/visitante.json
# Preencha os textos vazios e ajuste os horários antes de importar.
python3 atelier.py import-quest /tmp/corrida.json
python3 atelier.py import-npc /tmp/visitante.json
python3 atelier.py brief prop jarra "Jarra de barro com flores" --width 1 --height 44 > /tmp/jarra.json
# Gere o PNG com o prompt do arquivo e confira a transparência.
python3 atelier.py import-art /tmp/jarra.json /tmp/jarra.png
python3 atelier.py import-room /tmp/padaria.json
```

- **Missões** ficam em world/missions. Use [chiado](world/missions/chiado.json) como exemplo. Cada encontro ocupa uma interação de fala única na sala indicada. O campo at identifica a fala original. O compilador preserva essa conversa, gera uma pista até o próximo passo e libera a opção de jogar no último. Sem after, os passos são lineares. Cada passo consome um dos 15 marcos. Para bifurcações use sabado.json. Não renomeie etapas publicadas.
- **Moradores** ficam em world/residents. Copie [Mauro](world/residents/mauro.json) e dê ao arquivo um nome único em minúsculas. Use game para oferecer um título e motion, route, pace para caminhar com um ator de seis quadros. A fala recebe o ID npc_ seguido do nome do arquivo. O campo actor reutiliza um visual de cast.json. Para criar visual novo, escolha brief npc. Para uma sala vazia, escolha brief room. O gerador de imagens é externo. O importador registra a arte e a configuração inicial. Para exibir uma peça, posicione-a no mapa.
- **Mapa** aceita uma lista de operações em JSON. Salve o exemplo em /tmp/ajuste.json e rode `python3 atelier.py map padaria /tmp/ajuste.json`. Para objetos repetidos use from com o par de coordenadas original. Use actor para mover um ponto de personagem da sala. Para moradores de arquivo próprio, edite x e y na ficha dele. O editor visual mostra os objetos estáticos.
- **Clima** usa [predefinições](world/weather.json) e sobrescritas effects por sala. As horas de chuva aceitam virada da meia-noite e força de 1 a 3. Use rain nulo para parar. O vento vai de 0 a 3. Os interruptores leaves, fireflies e dust controlam as partículas. Redução de movimento desativa animações ambientais.

```json
[
  {"op":"move","id":"quadro","to":[13,11]},
  {"op":"weather","id":"inside","effects":{"dust":false}}
]
```

Outras operações incluem `{"op":"place","id":"fern","at":[1,8]}`, `{"op":"remove","id":"fern","from":[1,8]}` e `{"op":"paint","id":"cement","area":[1,8,3,1]}`.

### Gente de passagem

Quem passa pela rua não tem nome em cast.json. O motor monta cada pessoa com as camadas de assets/gente_camadas.png e colore pele, cabelo, roupa e calçado quando ela aparece. A aparência muda todo dia e não ocupa save. As cores, os nomes por região e os jeitos de andar ficam em [folk.json](world/folk.json). Cada jeito tem quadros por bloco, pixels entre um pé e outro, subida do corpo e pausa.

Quem aparece, onde e quando fica em [crowds.json](world/crowds.json). Em kinds, cada linha diz do (stand, talk, watch, queue, walk ou loop), who, n, hours, days, chance, dress, gait e, se preciso, near com o objeto ou area com x, y, largura e altura. Em asphalt ficam as linhas de asfalto dos pisos pintados de uma peça só. Em rooms, cada sala recebe uma lista de kinds ou linhas próprias. O compilador escolhe os blocos livres, longe de portas, saídas e faixas, e avisa no fim o que não coube. Rode `python3 crowds.py` para ver o movimento de cada sala no horário de pico. A sala tem 40 pontos ao todo, e a multidão usa os que sobram.

O dia da Vó Lia e o do Fubá também ficam ali, em cast e pets. A cada hora existe uma Vó Lia e o cachorro ao lado dela. Bichos entram em animals e nunca recebem conversa de gente. Rode `python3 art/folk.py` ou `python3 art/vo_lia.py` só se mudar o recorte das folhas.

### Ritmo e escala

Edite [tuning.json](world/tuning.json) e recompile só o pacote. Um passo percorre 32 pixels. Menos quadros por passo significam mais velocidade. Ajuste walk_frames, run_frames e bike_frames entre 2 e 24, gait_px, os pixels de um ciclo de passada, e npc_frames na ordem normal, infantil e passeio. bike_enabled controla o uso da bicicleta e bike_height a escala. shadows habilita sombras de contato. traffic_percent multiplica as velocidades por faixa de lanes, limitadas a 1–12 pixels por quadro. Defina a altura do herói em direction.json, hero.height, de 24 a 76. Alturas do elenco ficam em cast.json. A bicicleta usa seis quadros e os demais atores dividem o espaço restante do atlas com o herói.


## Direção de arte

Crie arte original em PNG com ferramenta de imagem ou editor de pixel art. Use o compilador para recortar, redimensionar, compor e empacotar. Evite desenhar arte em código. A luz vem de cima à esquerda, com contornos escuros e cores quentes. Não inclua sombras artificiais no chão. Gere paredes e pisos vazios em 4:3, com parede até aproximadamente 28% da altura. Móveis, balcões, fachadas, árvores e pessoas ficam em arquivos separados com alfa verdadeiro. Inspecione os espaços internos de rodas, cadeiras, copas e braços sobre fundos claros e escuros.

Preserve o menino pardo de camiseta amarela e alça verde. Mantenha livre o centro da praça e garanta uma faixa de pedestres entre as calçadas. A casa da Vó Lia fica à direita da locadora, rosa, com janelas verdes, cadeira de balanço, vasos e a casinha do cachorro na frente. Dentro, o piso é de ladrilho hidráulico. Não mova o Corsa para a rota da vassoura. O mercado tem comércio baixo, cobertura metálica, cobogó, boxes brancos e corredor central. Use as referências do README.

## Como editar sem alterar o motor

- Acrescente identificadores ao final de world/index.json, world/cast.json, sabado.json e suas tabelas de progresso. Rode `python3 curator-world/agent.py ids` para registrar novos IDs após a validação. Nunca reordene IDs salvos. Edite os objetos em world/rooms, seguindo schemas/room.schema.json. Copie q30.json para uma rua ou padaria.json para uma loja.
- Um bloco mede 32 px. O herói mede 56 px, crianças 53, adultos 55–60 e carros até 192×124. A grade começa em zero no canto superior esquerdo. A posição de um objeto é o bloco na base esquerda. O pivô em pixels se alinha a (32x,32(y+1)). O recorte rect usa x,y,largura,altura. solid_rects e door_trigger usam deslocamentos relativos em blocos. y_sort_offset desloca o plano dos pés em pixels. lamp_light contém dx,dy,raio. sway anima a copa. ground_decal reserva tapetes para a camada inferior. Veja schemas/assets.schema.json.
- Registre o acabamento em world/tiles.json. Em ground, pinte camadas por nome e retângulo em blocos. road permite passagem livre ao jogador. Moradores atravessam por cross. garden inclui borda e colisão. Uma rua precisa de uma calçada acessível em cada saída. Os limites bounds delimitam a área útil. Um objeto com link usa o gatilho definido no catálogo. O destino contém ID, coluna, linha e direção de chegada. Use 0 para baixo, 1 para cima, 2 para direita e 3 para esquerda. A porta do outro lado deve apontar de volta para um bloco livre.
- Interações de objetos usam interaction.label e interaction.nodes. Os pontos de personagem usam actor, x, y, label, nodes, hours, route, pace e motion. Horas são intervalos com início incluído e fim excluído e admitem virada da meia-noite. Rotas aceitam 2 a 6 pontos. Use walk para brincadeiras e commute para ida e volta. Velocidade 1 é infantil, 2 é passeio e 0 é normal.
- Para outro morador, use world/cast.json e world/portraits.json. A referência para uma folha de caminhada é assets/walk.png. Reserve uma linha por identidade, seis colunas, dois passos de frente, dois de costas e dois de perfil para a direita. O motor espelha o perfil. Garanta margens transparentes e pés alinhados. grid é a divisão quadrada da folha, cells segue a ordem de leitura e rects opcionais usam esquerda,topo,direita,base. portrait começa em 1 e zero omite o retrato. Faça uma foto de conversa, um teste em movimento e outro junto a um obstáculo.
- Para uma missão, use sabado.json. Registre o ID exato em games. Cada nó oferece até duas escolhas. Um destino simples abre outro nó, ?alias abre a ficha, !alias mostra a confirmação de cartucho e +1:nome muda a etapa da história principal. Use milestones para missões paralelas. grant grava a conquista ao entrar no nó. requires testa o progresso e otherwise indica a alternativa. A pista do caderno dura até until. Veja encomenda, pedido, socorro_recibo, box_recibo e entrega. Teste a ordem errada, retorno à sala, save, recompensa e cancelamento.
- O ciclo e o diário ficam em direction.json, a partitura em music.json. O núcleo aceita 24 salas, 80 quadros de atores compartilhados, 12 retratos, 191 falas, 15 marcos e 40 jogos. Só os 24 primeiros jogos podem ser alugados ou reservados, porque estão no save. Os outros são jogados no lugar. Cada console tem a própria cena de cartucho em insert.reels, na ordem de cw_reel_of, preparada por art/inserts.py. Por sala há 16 portas, 40 interações, 64 camadas móveis, 12 luzes e 4 faixas de trânsito. O mapa e as peças precisam caber juntos, compactados, no 1.100.000 de bytes compartilhado com a abertura do cartucho.

## Planta da cidade

Cada rua é uma sala. Só estas regras fazem das ruas uma cidade. `python3 curator-world/town.py` confere todas e o pacote não compila com erro.

1. Uma saída leva a uma rua, e essa rua devolve ao mesmo lugar.
2. O piso continua ao atravessar: asfalto com asfalto, calçada com calçada. Quem sai mantém a posição.
3. Asfalto que toca a borda segue na sala vizinha.
4. Nada fica parado no asfalto e nenhuma casa cobre uma rua, nem ao fundo.
5. Nenhuma rua acaba do nada. Ela passa da borda, encontra outra rua ou chega ao portão de um parque.
6. Toda casa da fileira da frente abre. Nada fica em cima da soleira.
7. Dois lados de uma rua nunca levam à mesma vizinha. Quem segue reto não volta ao ponto de partida.
8. As ruas de uma região cabem em uma só planta. Por qualquer caminho, a vizinha fica no mesmo lugar, e duas ruas não ocupam o mesmo chão.

As regras 7 e 8 só param o pacote nas regiões listadas em JOINED, no começo de town.py. Para as outras, `town.py` mostra o que falta.

A rua principal ocupa cinco linhas de blocos. Uma faixa de carros usa y = linha*32+42 para oeste e linha*32+118 para leste. Tire as faixas de uma rua que termina em praça. Os carros estacionados ganham a própria vaga na calçada. Deixe a vaga longe de bancos, barracas e portas. O desenho das ruas fica em [street.py](street.py) e as regras de arte em [STYLE.md](art/STYLE.md).

### Casas abertas

Uma casa sem link próprio abre para um lar emprestado. São poucos interiores para quase duzentas portas. O motor guarda a soleira por onde o jogador entrou, devolve o jogador a ela na saída e no save, e dá a cada endereço uma família que não muda de um dia para o outro. Os vizinhos nunca abrem para a mesma sala.

- Um lar é uma sala com `"shared": "home"`, uma lojinha usa `"shared": "shop"`. A única porta do arquivo só indica por onde se entra e sai. Nada de missão, pista, carta ou morador com nome dentro dela, porque a sala não é um lugar do mapa.
- As listas HOMES e SHOPS em [street.py](street.py) dizem quais interiores cada país usa e quais fachadas são lojas. Uma casa só abre depois que o interior entra em world/index.json, sempre no fim.
- Quem está em casa vem dos tipos lar e balcao de crowds.json. As boas-vindas ficam em cw_welcome, em world_ai.h. As casas fecham das 23h às 6h.
- `qa.py` bate em todas as portas com a função homes.

### Países

`region` na sala vale br, jp ou us e decide música, nomes, roupas, cumprimentos e calor. `land` escolhe em LANDS, de street.py, as casas, as árvores, o piso, os carros e a mão da rua. Tóquio, Osaka, Kyoto, Chicago, Los Angeles, a praia e Seattle usam a mesma câmera de Teresina. Uma casa nova entra em LANDS pela largura em blocos, com a altura do beiral em EAVES e a faixa de cor da parede em MIXED. As vidraças dela, que acendem à noite, entram em world/janelas.json, com as regras de [windows.py](windows.py). Sem isso a casa fica escura.

## Revisão obrigatória para conteúdo novo

Use `agent.py plan --asset walk` para obter a especificação da folha. Para uma substituição, rode `agent.py review --asset bike --png /caminho/bike.png --source "origem"`. Confira o pacote e os mapas de depuração. Para adotar, repita os mesmos argumentos com a ação adopt e --reviewed seguido do SHA informado. Deixe as ROMs e os saves fora do Git.

Rode os comandos de teste do README. Confira em 640×480 o dia, a noite e o horário da rotina nova. Os testes automatizados não garantem qualidade visual. Relate o que foi verificado, o que é interpretação e o que ainda precisa de hardware.

## Comportamento e testes de agentes

Em world/friends.json a identidade segue o índice de cast.json. Não reordene o elenco. Use aliases para poses alternativas de uma pessoa. Cada horário inclui o início e exclui o fim. Confira as 24 horas com test_systems e valide o horário em cada sala com qa.py.

- repeat aceita até três nós sem repetição por ciclo. cooldown usa minutos virtuais. reunion e rain são falas contextuais. Um nó com condição ou concessão de missão tem prioridade. days aceita 0 para segunda até 6 para domingo.
- rain_stop leva o vendedor ao primeiro ponto da rota durante a chuva. Marque a área com shelter. Teste a interseção do horário de trabalho e da chuva. No mercado, Socorro espera às 9h no bloco 16,16. O efeito no deslocamento usa o terreno de chegada.
- Para missões use any em lugar de after para aceitar uma das pistas. reward_if contém flag e game. Em diálogos com transições comuns, on_exit concede uma marca somente quando uma opção é escolhida.
- Use atelier.py rename loja rebobina para validar um nome público. Acrescente --apply para publicar a equivalência. O editor resolve as duas direções das portas. Os nomes físicos e os índices de save continuam estáveis. Em lotes use as chaves físicas.
- A locadora usa a configuração rental de sabado.json. Teste Aluguel na prateleira à direita em loja, posição 14,12, e abra as fitas em casa, posição 15,6. A devolução no prazo restitui a ficha. Se a gravação falhar o saldo e o empréstimo voltam juntos.

## Ferramentas locais

Execute na pasta curator-world com PYTHONPATH apontando para build/world-deps da raiz.

~~~sh
python3 -m unittest test_episode test_systems
python3 agent.py check
python3 atelier.py audit
python3 atelier.py backlog --status open
python3 qa.py
~~~

Cada comando a seguir recebe um arquivo JSON. Os dados abaixo são exemplos independentes.

- atelier.py simulate arquivo.json executa eventos no simulador Python. Não instala a fila no aparelho.
~~~json
{"minutes":10,"events":[{"key":"sala","at":2,"kind":"seat","args":["palha","lia",12]},{"key":"visita","at":5,"kind":"meet","args":["lia","vila"]}]}
~~~
- atelier.py trace arquivo.json mostra as transições de diálogo.
~~~json
{"start":"juninho","choices":[]}
~~~
- atelier.py recommend arquivo.json usa o catálogo do Studio. Passe cores como mapa de plataforma para caminho do núcleo para excluir arquivos ausentes. Use refresh após instalar novas ROMs e save para persistir o histórico por perfil. O baralho de sugestões da ferramenta é separado das respostas de NPC.
~~~json
{"root":"/tmp/r36hd_sd","platforms":["snes","sega"],"profile":"teste","count":6,"seed":12,"refresh":true}
~~~

O preview lê CW_CONTROL_PROFILE como caminho de um arquivo de 12 inteiros com uma permutação de 0 a 11 na ordem libretro. --check-input compara o decodificador de teclado com o de controle virtual em cada máscara gravada. Não simula desconexão física. Os tempos em profile.json medem o passo completo da sessão no Mac. A proibição de alocações é uma verificação de compilação de chamadas diretas na rotina dos NPCs.

## Distribuição

Este cabeçalho CW05 requer o motor correspondente. O leitor de saves aceita o formato anterior de 24 bytes. Compile Mac e MIPS, rode os testes e use PYTHONPATH absoluto ao executar release.py --ref HEAD --stage na pasta curator-world. A opção --delta recebe o pacote anterior. Confira o manifesto e os links current e previous em build/world-releases. A troca atômica se aplica a esses diretórios. studio_install.py verifica o serviço local, recusa sessões conectadas, guarda o pacote antigo, troca os dados e reinicia o Studio. A biblioteca do Studio já deve coincidir com a compilação validada. O backup do pacote por si só não reverte uma mudança de motor.

Para encerrar 180, abra cada ID de sabado.json com world-preview --test-game ID e valide saída com retorno à tela do mundo. O callback simulado de qa.py cobre todos os IDs, inclusive quando a ROM está indisponível. Para 190 registre o pico no R36HD durante o mesmo percurso. Diferencie memória própria rastreada, memória do processo e memória do emulador.

## Cartas, bairros e saves

A ordem das 20 cartas em `curator-os/world_letters.h` é persistente. Cada entrada contém o índice da sala, a insígnia associada, o ponto de encontro e os dois textos. A posição, a decisão e a coleta usam o antigo byte de preenchimento de CwHistory. Preserve os índices dos contatos citados em cw_collect_letter. Ao alterar o roteiro, atualize o teste letters em qa.py.

Os índices 122 a 169 correspondem aos 48 casos de bairro. A primeira interação é o morador. Seus dois nós são a pergunta e o encerramento. A segunda interação vem do móvel com a pista. O encerramento aceita `@badge0` até `@badge19`. A recompensa só ocorre na transição de 2 para 3. A troca de arte é feita em world/cast.json mantendo a chave decoy e a posição. Os metadados da nova sala ocupam 16 bytes. O motor reserva 640 entradas: `CW_ROOMS` em `curator-os/ui_world.h` e em `build.py`, sempre iguais. Desde o save V8 as visitas são um bit por sala em `CwProgress.visited`, e portas e memórias guardam a sala em 16 bits. Os campos de visitas separados existem só em `CwSave7`, para ler saves antigos. As tabelas fixas das relíquias (`world_history.h`), das cartas (`world_letters.h`) e do mapa (`world_hud.h`) ainda guardam a sala em um byte e só alcançam os índices até 255.

O save V5 acrescenta 52 bytes antes do checksum. Preserve o comprimento de cada formato anterior. Aumentar CW_CASES muda esse comprimento. Para expandir, use uma nova versão com migração explícita. Verifique os dados antigos e o arquivo de recuperação antes de publicar.
