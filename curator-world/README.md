# Curator World · Um sábado na Vila da Linha

Primeiro episódio jogável do [projeto](../docs/curator-world/README.md). O atalho **Mundo** aparece no fim da linha de destinos do Início quando existe o pacote local. Sem o arquivo, a linha original continua com sete destinos.

O direcional movimenta o personagem. Entre pela porta ou confirme olhando para ela. A conversa ou examina, cima e baixo escolhem uma resposta, B fecha a conversa. Y ou Start abre o caderno com a pista atual. No caderno, B volta à caminhada e A salva e sai. As dicas seguem a inversão A/B. No Mac, use setas, Z ou Enter, X ou Esc e Y. Para guardar a posição antes de fechar, use o caderno.

Comece pela Nanda ou entre na locadora. Converse com Dito, leve a fita à casa à esquerda e peça à vó Lia que conte a história. A escolha final muda a vitrine ou o mural do quarto. O caminho de escuta funciona offline mesmo sem ROM. A segunda fita fica na estante à esquerda da loja. O jogo usa as fichas e o lançador do Curator para os IDs de catálogo de Top Gear e Streets of Rage 2. Os arquivos de jogo não fazem parte do pacote.

## Compilação

Na raiz do repositório, com Python 3, Pillow 9.1+ e as dependências de compilação do Curator OS instaladas, execute

```sh
python3 curator-world/test_episode.py
python3 curator-world/build.py
./build_curator.sh both
```

O artefato opcional `build/curator_world.cwp` acompanha o núcleo compilado e fica em `frogui/curator/curator_world.cwp` no cartão. O arquivo `world-saturday.sav` pertence ao jogador. Guarde uma cópia do núcleo anterior antes de testar uma versão nova.

O executável local de teste `preview.c` é um host SDL2 para a biblioteca real compilada com uma raiz de cartão de teste isolada. Não direcione uma sessão de teste para o cartão do jogador. Com `frogui-src` disponível na raiz, o comando de exemplo é

```sh
cc -O2 curator-world/preview.c -Ifrogui-src $(sdl2-config --cflags --libs) build/frogui_real.dylib -o build/world-preview
build/world-preview --test
build/world-preview
```

## Conteúdo e limites

- As quatro folhas PNG são arte original gerada para este episódio. O compilador extrai os passos, retratos e interiores, testa a conectividade e grava RGB565 little-endian. A primeira versão usa cinco mapas, até quatro portas e seis pontos de interesse por mapa.
- O renderizador carrega apenas uma sala por vez. São 202.920 bytes de tabelas e sprites e 240.000 bytes reservados para o cenário. O carregamento e a verificação de integridade acontecem na entrada e nas trocas de sala.
- O arquivo de progresso guarda mapa, coordenadas, direção, fase da história, retrato, fala e opção selecionada. A gravação ocorre em mudanças de fase, portas, ao sair pelo caderno e antes de abrir uma ficha ou partida. Uma alteração na tabela binária de diálogos pode invalidar o progresso deste protótipo.
- Volte pelo atalho Mundo depois de uma partida. O sistema restaura a conversa e não atribui vitórias. A confirmação de execução no aparelho e a volta automática do emulador permanecem pendentes.
- Ainda faltam o domingo, o restante do bairro e rotinas autônomas para os moradores. Os pontos e as falas do sábado estão em `sabado.json`. Os testes de compilação verificam os IDs no catálogo, as ramificações, a geometria e os CRCs das salas.
