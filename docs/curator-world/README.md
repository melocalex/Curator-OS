# Curator World · Férias de Verão

**Caderno de criação 01 · O segundo nome**
Proposta para revisão · R36HD · Base estudada [4ad9dab](https://github.com/melocalex/Curator-OS/commit/4ad9dab)

![Estudo da Praça da Mangueira. Nanda guarda uma fita no degrau da locadora.](praca.png)

*Estudo visual original gerado para o projeto. A imagem ilustra uma direção de arte. O mapa, as peças gráficas e o modo jogável ainda dependem de produção.*

## A primeira decisão

Na Locadora Rebobina, a ficha de cada fita tem uma linha para o nome de quem levou. No sábado em que as férias começam, a avó do protagonista tenta alugar de novo o jogo de carro que jogava com a neta Nanda. Ninguém acha o nome dela no caderno. A conta estava no nome do tio. **E se a ficha tivesse uma segunda linha para quem jogou junto?** Você atravessa o bairro atrás das pessoas que ficaram fora do registro. Cada encontro pode terminar num jogo real da sua biblioteca. No domingo a vitrine conta a história de quem dividiu aquela televisão.

A melhor recompensa acontece na volta. Ontem o banco da praça estava vazio. Hoje há duas pessoas ali discutindo qual metade da tela de Top Gear é mais difícil de enxergar. Elas se conheceram porque você entregou uma fita.

## Diagnóstico do produto

Na revisão estudada contei 6.120 registros em [catalog.tsv](../../curator-data/catalog.tsv) e 94 textos de Museu nas quatro coleções que o [compilador](../../pipeline/curator_store_v3.py) reúne. O projeto já tem uma [locadora com caixas que giram](../../curator-os/ui_locadora.h), um [Atlas Cultural](../../curator-os/ui_cultures.h), revistas, recomendações e um caminho real para abrir jogos. A maior oportunidade é dar continuidade a uma visita. Alguém precisa lembrar que você passou por ali.

A maior incerteza é a volta do emulador. O frontend publica um pedido e pode encerrar o processo. O lançador acompanha a duração de outro processo. Entre esses dois momentos não encontrei um recibo de primeira imagem ligado a um encontro. O primeiro protótipo precisa provar esse retorno antes de multiplicar ruas.

## Como ler o caderno

| Caderno | Decisão de revisão |
|---|---|
| [01 · Mundo, tempo e sistemas](01-mundo.md) | Por que voltar ao bairro e como levar a história a outros países |
| [02 · O segundo nome](02-bairro.md) | Mapa, 12 moradores, 15 histórias laterais, 20 jogos e três cenas completas |
| [03 · Arte e direção no portátil](03-arte.md) | Escala, cor, movimento, legibilidade, som e autoria |
| [04 · Arquitetura e volta para casa](04-arquitetura.md) | O que existe, o que falta e como provar uma sessão sem inventar vitórias |
| [05 · Autoria e expansão](05-autoria.md) | Contratos de conteúdo, [exemplo bilíngue](feira.exemplo.json), publicação e migrações |
| [06 · Primeiro teste e crítica](06-prova.md) | O que construir primeiro, critérios para continuar e riscos |

## Três compromissos

1. **O caminho curto continua curto.** A Biblioteca abre os jogos diretamente. O bairro aparece como destino opcional no Início. Sem cadastro, introdução obrigatória ou bloqueio.
2. **Cada história oferece uma partida.** A pessoa escolhe jogar, ouvir ou voltar depois. O mundo lembra da escolha exata. Se o cartucho estiver ausente, o encontro ainda tem desfecho.
3. **Uma casa guarda versões diferentes da mesma tarde.** Um bilhete pode ir para a parede do quarto ou para a vitrine. O jogador decide o que torna público dentro da ficção. O aparelho continua offline.

O nome de produto adotado é **Curator World**, como no documento de criação. “Criadores” permanece uma ala do Museu. O plano começa com um sábado, uma avó e uma corrida. O restante do bairro descreve o primeiro capítulo completo, depois de validada essa experiência.
