# Curator World · Sábado no Parque Piauí

## Em que pé está

O jogo roda na prévia do Mac. Ele não faz parte da versão 7.5.0 do Curator OS e ainda não foi testado no portátil.

O próximo passo fica só em Teresina: a praça, a rua que vai dela até o mercado e o mercado, redesenhados casa por casa a partir do lugar real. O resto do Parque Piauí vem depois, a partir dessa rua. As áreas novas do Japão e dos Estados Unidos esperam.

## Como jogar

Abra Mundo no Início ou execute `build/world-preview`. No Mac, mova com as setas, converse com Z ou Enter e volte com X ou Esc. L no controle ou Q no preview SDL alterna a bicicleta na rua. Ao entrar em qualquer interior, o herói desce. Y abre o caderno. Dentro dele, esquerda e direita mudam a hora, X alterna a música e confirmar salva e sai. A faixa dourada na soleira indica uma entrada. As setas nas calçadas levam às ruas vizinhas.

## As duas finais

Procure Téo na Praça do CSU. Após a conversa, volte ao mapa e abra o caderno com Y. No Diário, suba uma aba até Cartas. O cabeçalho mostra o próximo destino. Interaja com a pessoa ou o objeto no destino e abra a carta. X mostra o jogo associado em primeira pessoa. A avança a história. Na quarta carta, L protege o endereço da remetente. A escolha muda a última cena no Museu do Piauí.

Os dez capítulos têm duas cartas cada. A história passa pela Rebobina e pela casa de Vó Lia, pelo mercado, pelo Japão e pelos Estados Unidos. Volte ao Albertão entre 16h e 22h para encontrar Tiago. O enredo é ficcional. Os três países são ilhas separadas: só o avião liga um ao outro, e é você quem pilota, com vista da cabine. Embarque pelos portões do aeroporto de cada país. As distâncias são menores que as reais.

### Onde encontrar os 48 casos

| Região | Entradas dos novos locais |
|---|---|
| Parque Piauí | Salão do CSU e Museu do Piauí |
| Japão | Loja e fliperama de Akihabara, estúdio de Kyoto e Tower em Shibuya |
| EUA | Laboratório de Chicago, pavilhão da E3, estúdio de Seattle e píer da Califórnia |

Em cada caso fale com a pessoa, examine o móvel indicado e volte para contar o que encontrou. A primeira solução paga R$ 1 até o limite da carteira. A conversa final permite abrir o jogo relacionado. Os casos são opcionais e independentes das cartas. Os cenários e atores reutilizam a biblioteca de arte. Veja o [manifesto de personagens provisórios](DECOY_NPCS.md).

O jogo registra o pedido aceito pelo emulador local ou a entrega do arquivo ao lançador do console. O registro não comprova que uma partida acabou. A sincronização de RetroAchievements depende de conquistas reais na conta. O pacote de dados e o motor precisam ser atualizados juntos. O save V8 lê as versões anteriores. Guarde uma cópia antes de voltar a um motor antigo.

**A fita perdida** começa na Rebobina. Fale com Dito, escolha Locações e pedidos e depois A fita perdida. Passe na lanchonete do Mercado Público, apresente o recibo no box à direita e volte à locadora. O jogo em dupla fica disponível após a devolução. O caderno acompanha o pedido em paralelo à história de Top Gear com Vó Lia. A estante da esquerda permite escolher um jogo sem iniciar a missão. A ficha funciona sem ROM. O lançamento usa os arquivos locais do jogador.

O bairro é uma interpretação de 1996. As distâncias foram comprimidas e o lado das casas foi girado para mostrar as fachadas. O [registro da avenida](https://sigaa.ufpi.br/sigaa/verProducao?idProducao=3273028&key=2b64d3b34e45d5d42aef310bc97367c1#page=173), a [foto da área comercial](https://folhapiaui.com.br/wp-content/uploads/2019/05/mercado-do-parque-piaui-339244.jpg), as [fotos do pavilhão](https://portalodia.com/noticias/teresina/mercado-do-parque-piaui-permissionarios-reclamam-da-falta-de-estrutura-e-acumulo-de-lixo-389192.html) e o [vídeo da feira](https://www.instagram.com/reel/Dguvp5Ypnzc/) inspiraram as composições. As lojas, personagens e histórias são ficcionais.

**Chiado no rádio** começa com Seu Chico na padaria. Visite Beto na eletrônica para ouvir a resposta e jogar F-Zero. Na escola, procure o professor Mauro entre 8h e 17h. Na rua, a chuva vai das 15h às 17h.

Veja o [manual de criação](AGENTS.md), os [ajustes gerais](world/tuning.json) e as [200 tarefas de referência](ENGINE-200.md). Após os testes nativos, abra build/world-review/galeria.html para comparar as salas.

## Preparação local

Na raiz, use Python 3.10+, Pillow e as dependências de compilação do Curator. O teste de esquema também usa jsonschema. O preview requer SDL2. Mantenha a raiz em build/world-sd com a cópia de teste do catálogo, fontes e recursos do Curator. Nunca aponte esse diretório para o cartão do jogador. O build atual usa o runner e cores de Studio no diretório pai da origem física de frogui-src. As ROMs locais são opcionais e ficam em build/world3/games com o ID do catálogo e extensão .sfc ou .md.

```sh
export PYTHONPATH="$PWD/build/world-deps"
python3 curator-world/test_episode.py
python3 curator-world/agent.py check
python3 curator-world/agent.py editor
./build_curator.sh mac
build/world-preview --test
build/world-preview --test-game snes_top_gear
python3 curator-world/qa.py
./build_curator.sh mips
```

O núcleo e o pacote CW05 devem ser instalados juntos. O arquivo build/curator_world.cwp vai em frogui/curator no cartão. O CW05 grava em world-saturday-cw05.sav e começa uma jornada nova. O arquivo CW04 permanece separado. O teste nativo restaura o save da pasta de testes ao terminar. Não execute simultaneamente com o preview na mesma pasta.

## Edição

Abra build/world-review/editor.html localmente. Selecione uma sala, arraste os objetos ou use as setas. Clique em Posicionar para inserir uma peça. Use atelier.py import-room com o arquivo exportado. Confira também a porta de retorno do outro mapa ao mover uma entrada. A prévia do editor mostra a composição estática. Confira horários, personagens, vento e iluminação nas capturas nativas.

Use `python3 curator-world/build.py` para gerar apenas o pacote. Para rever conteúdo no preview, feche o aplicativo, copie build/curator_world.cwp para build/world-sd/frogui/curator e abra novamente. Os agentes podem seguir [o guia de autoria](AGENTS.md).
