# 03 · A luz na televisão

[Índice](README.md) · [Arquitetura →](04-arquitetura.md)

![Estudo de ambiente da casa de Lia com janela, máquina de costura e dois assentos diferentes.](sala.png)

*Estudo de composição gerado para discussão. A tela do televisor é uma ilustração fictícia. Assim como a [praça](praca.png), esta imagem exigiria redesenho em grade para virar material de jogo.*

## O que precisa sobreviver em uma tela pequena

A imagem da sala precisa explicar a história antes da fala. A janela está de frente para uma metade da televisão. A palhinha da cadeira e o azul do banco identificam os dois lugares. Uma máquina de costura e o retalho na cesta contam de quem é a casa. Num teste sem texto, pedir à pessoa que aponte onde entrar, com quem falar e o que veio buscar. Se ela não reconhecer o televisor, retirar detalhe do tapete antes de acrescentar uma seta.

### Grade de produção proposta

| Elemento | Regra |
|---|---|
| Mundo | 320 × 240 lógicos, saída inteira 2× sem filtragem. Câmera ortogonal, paredes frontais e topo dos móveis visíveis. Texto e glifos no framebuffer nativo 640 × 480. |
| Peças | Células de 16 × 16, combinações de 2 × 2 ou 3 × 2. Separar solo, adereço baixo, atores e oclusão alta. Partes repetidas têm uma única origem no atlas. |
| Pessoas | Caixa 16 × 24, silhueta infantil 14 × 20, adulta até 16 × 24. Base dos pés em (8,23), cabeça entre 8 e 10 px. Bolsa, penteado e gesto precisam distinguir a figura sem cor. |
| Retratos | 40 × 40 opcionais, três expressões por personagem principal, boca sem animação contínua. Em letra grande o texto tem prioridade. |
| Animação | Quatro quadros por direção, repouso, apoio esquerdo, repouso, apoio direito. 8 quadros/s caminhando. Troco respira com dois quadros. Movimento reduzido conserva deslocamento e elimina balanço, folhas, clarões e transições longas. |
| Movimento | Um passo de 16 px em 8 atualizações de 30 Hz, cerca de 3,75 células/s. O primeiro comando orienta imediatamente. Fila de uma mudança de direção. |
| Colisão | Uma célula de apoio por ator, passagem testada antes de começar o passo. Ordenar pelo pé, com ID como desempate. Copa e toldo podem ocultar cabeça, nunca porta ou objeto obrigatório. |
| Luz | Sol do alto à esquerda, sombra curta para baixo à direita. Três valores por material, sombra pintada. Variação por tabela de paleta no carregamento. A chuva usa poucos traços e som opcional. |

A [documentação dos fundos em peças do GBA](https://gbadev.net/tonc/regbg.html) é uma referência para separar desenho repetido, mapa e paleta. A grade de colisão de 16 px é uma decisão proposta para o R36HD. Uma célula pode reunir quatro motivos artísticos de 8 × 8.

### Cor e leitura

Até 32 cores por ambiente, incluindo o contorno, e 16 por personagem incluindo transparência. Paleta-mãe com até 64 entradas. Contorno externo em ameixa escura, interior na sombra local. Nada de preto puro em volta de cada ladrilho. Três famílias de pele com ao menos três valores cada, verificadas também sob a luz da noite. O protagonista mantém a faixa diagonal quando troca de camiseta.

| Função de arte | Dia | Entardecer | Aplicação |
|---|---|---|---|
| Fundo escuro | #332A42 | #2A2641 | portas e silhuetas |
| Cal da parede | #FFE3AE | #FFBE87 | áreas tranquilas |
| Verde de portão | #248B82 | #326665 | comércio e saída principal |
| Telha | #C65D40 | #984359 | planos altos |
| Luz de objeto | #F8BF4D | #FFD372 | etiqueta ou puxador |
| Sombra | #796385 | #534774 | ancorar pés e volumes |

São amostras para quantização de arte, fora dos tokens da interface. O compilador futuro verifica pares que colapsam após conversão RGB565. A interface usa os papéis de [CuratorPalette](../../curator-os/curator_tokens.h), contraste mínimo pretendido de 4,5 para 1 e os modos Dia, Noite e Alto Contraste. No último, reforçar contorno de portas e o marcador de interação pela forma.

**Variação regional.** Na Vila, o recorte dos portões muda de casa para casa. A mesma lajota liga parentes. Em Mizunose, o trilho divide faixas de luz e a loja avança pela calçada em caixas de devolução. Em Bellwater, a distância entre a parada de ônibus e a galeria é contada por reflexos de vitrines. Cada região terá objetos domésticos particulares e revisão local. Bandeiras ficam no Atlas.

### Direção dos controles

| Contexto | Direcional | Confirmar, padrão A | Voltar, padrão B | Y |
|---|---|---|---|---|
| Rua | Andar e olhar | Conversar ou examinar | Abrir pausa com saída para o Curator | Caderno |
| Conversa | Escolher | Revelar o restante da frase, depois avançar | Recuar ou guardar para depois | Rever as últimas falas |
| Fita em foco | Mudar caixa | Jogar quando o rótulo for Jogar | Devolver o foco a quem ofereceu | Ficha do jogo |
| Caderno | Mudar página | Abrir a anotação | Voltar ao mesmo ponto | Ver mapa |

Usar a preferência de troca A/B e os glifos existentes. Uma nova pressão é necessária para passar de diálogo para partida. Ao segurar uma direção durante uma transição, exigir soltura antes de abrir outra porta. Em pausa, “Voltar ao sistema” salva e recupera a origem no Início. Não sobrepor rótulo de jogo ao botão de conversar. A conversa ocupa até três linhas confortáveis, com paginação por medida real da fonte, duas em texto grande. Sem elipse em escolhas. O foco pode subir quando a janela cobrir o personagem.

**Som.** Três notas originais no sininho da locadora. A segunda desafina na sexta. A cadeira de palha estala antes da fala de Lia. Na feira, a vinheta desaparece por um instante quando o rádio é desligado. Ouvir é opcional. Cada pista sonora tem equivalente visual ou textual. Reduzir o ambiente ao abrir diálogos e silenciá-lo antes de entregar o áudio ao emulador.

**Entrega visual futura.** Exemplo de nome `br.vila.lia.walk.s.02.png`. Preservar o original, origem, licença, autor, restrições, paleta, âncora e revisão em manifesto. Validar grade, margens, cores, contorno, colisão, duplicação e leitura em 1×. O arquivo final deve ser uma peça desenhada para a grade. As duas ilustrações deste caderno ficam fora do pacote do aparelho.
