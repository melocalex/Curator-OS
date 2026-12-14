# 05 · Como acrescentar um domingo

[Índice](README.md) · [Prova e crítica →](06-prova.md)

Este é um contrato editorial e técnico para revisão. O [exemplo da feira](feira.exemplo.json) representa uma alteração de conteúdo. Seus imports são propostas do bairro-base. Não há compilador World ou pacote executável nesta entrega.

## Onde vive cada coisa

A árvore futura reserva `curator-world/schemas/` para JSON Schema versionado, `curator-world/world/{br,jp,us}/` para bairros e `curator-world/assets/` para originais e licenças. O conteúdo editável fica em JSON UTF-8 e mapas Tiled exportados como JSON ortogonal de dimensão finita, sem scripts incorporados. Uma camada por função. O compilador futuro no Mac resolve referências e grava CWP1. O código C99 conhece tipos de evento e desenho. Nenhum nome de morador ou condição de episódio deve ir para um cabeçalho C.

### Registro mínimo proposto

| Objeto | Campos obrigatórios | Contrato |
|---|---|---|
| Região e cidade | id, nomes, janela histórica, versão, dependências, mapa inicial, âncora de retorno | A viagem tem ida, saída segura e texto para pacote ausente. |
| Mapa | id, largura, altura, grade, terreno, objetos, oclusão, colisão, portas, spawns | Coordenadas inteiras, origem superior esquerda. Cada entrada alcança uma saída. |
| Arte | id, arquivo, autor, licença, hash, paleta, dimensões, pivô, animação, máscara | Rejeitar imagem sem procedência, com pé fora da célula ou com cores além do limite. |
| NPC | id, aparência, voz, lugar de origem, horários, rotas, diálogo inicial, jogos preferidos | Um ator só pode ocupar um lugar por janela. Prioridade de evento sobre rotina. |
| Conversa | id, falante, texto bilíngue, escolhas com IDs locais, condições | Cada caminho tem saída. Opção de adiar conserva a relação. |
| Quest | id, entrada, jogo real, nós, ações, evidências, terminais, retomadas | Escolhas do jogador são eventos. Nenhuma recompensa é repetível por recarga. |
| Loja, objeto e decoração | id, origem, estoque, prazo por turno, lugares permitidos, imagem e texto | Separar catálogo, posse ficcional e memória. Nunca armazenar ROM no pacote. |
| Evento de rua | id, calendário, área, substituições, rotas e prioridade | Recalcular acessibilidade com as barracas montadas e desmontadas. |
| Referência histórica | assunto, fonte, URL ou registro interno, região, intervalo, licença e revisão | Diferenciar lembrança do personagem, interpretação editorial e dado histórico. |

IDs seguem letras minúsculas ASCII, números, ponto e sublinhado nas entidades novas. IDs de catálogo mantêm **exatamente** a grafia original. Referências a nós usam o par quest e nó. Mudar o nome que aparece na tela não muda o ID. Remoções deixam um registro de migração ou aposentadoria. Alterações de mapa incluem tabela para posições salvas afetadas.

### Exemplos adicionais de documentos de autoria

```json
{
  "id": "br.vila.lia",
  "name": {"pt-BR": "Vó Lia", "en": "Grandma Lia"},
  "sprite": "br.vila.lia.walk",
  "home": "br.vila.lia.sala",
  "voice": "br.vila.voz.lia",
  "dialogue": "br.vila.lia.cadeira",
  "favorites": ["snes_top_gear"],
  "schedule": [
    {"period": "morning", "map": "br.vila.lia.sala", "tile": [5, 6]},
    {"period": "afternoon", "map": "br.vila.rua", "tile": [20, 17]},
    {"period": "night", "map": "br.vila.lia.sala", "tile": [5, 6]}
  ]
}
```

Durante a visita combinada, uma substituição de evento leva Lia à sala. Domingo de manhã a feira a recebe. Agendar essas duas substituições na mesma janela e na mesma prioridade bloqueia a publicação.

```json
{
  "id": "br.vila.lia.sala",
  "size": [14, 10],
  "tile_px": 16,
  "map_source": "br/vila/lia.tmj",
  "spawns": {"door": [6, 8], "tv": [6, 7]},
  "portals": [
    {"id": "rua", "at": [6, 9], "target": "br.vila.rua", "spawn": "lia_saida"}
  ],
  "interactions": [
    {"at": [6, 4], "kind": "game", "game_id": "snes_top_gear", "fallback": "br.vila.lia.cadeira"}
  ]
}
```

O mapa externo precisa declarar `lia_saida` no lado livre da calçada e o portal de volta para `door`. O arquivo Tiled citado é uma referência de projeto, ainda sem desenho final.

## Linguagem das histórias

Eventos de entrada incluem falar, visitar, entrar, ler, decidir, devolver, receber evidência, decorar e mudar turno. Condições consultam fatos nomeados, local, idioma, disponibilidade, turno e evidência. Ações permitidas incluem abrir fala, dar objeto, sugerir fita, reservar, alugar, emprestar, abrir ficha, pedir partida, registrar preferência, alterar cenário, viajar e encerrar objetivo. “Guardar na estante” só altera o álbum. Nunca permitir instruções livres, acesso a arquivos por uma fala ou geração de pontuação.

Uma entrada externa gera uma transição determinística. Aplicar condições sobre o estado anterior, ordenar regras por prioridade e rejeitar empates. Executar efeitos como uma transação, com chave formada por perfil, quest, versão do efeito e ID da ação. Limitar a 16 mudanças automáticas até nova interação. Um ciclo de dependências obrigatórias é inválido. Uma retomada explícita que espera nova escolha é válida. Testar também a saída de todas as escolhas com ROM e RA ausentes.

### O mesmo processo para cinco escalas

1. **Novo morador.** Conferir nomes, família e horários existentes. Dar um desejo independente do jogador, uma contradição, duas falas de rotina e uma reação posterior. Escolher silhueta licenciada, posições e jogo pelo catálogo. Verificar alcance nos turnos e bloquear duas pessoas sobre a mesma célula.
2. **Nova história.** Escrever o encontro final primeiro. Descrever como chegar por duas decisões. Selecionar jogo e alternativa sem evidência. Revisar PT-BR e inglês em voz alta. Simular recusa, retomada, repetição de recibo, falha de partida e ausência de pacote. Comparar o estado salvo final de cada rota.
3. **Novo prédio.** Reservar a porta na rua e o destino de volta. Criar interior em camadas, uma referência visual da família e ponto seguro. Conferir caminho de ida e volta de cada entrada, pé de cada ator e enquadramento da caixa de texto em letra grande.
4. **Novo bairro.** Criar manifesto, âncora, ligação com o bairro anterior, rotas, elenco, orçamento de atlas e um evento que reúna duas histórias. Simular o calendário inteiro em ambos os sentidos. Importar uma partida gravada na versão anterior. Remover o bairro e verificar que a casa continua acessível.
5. **Nova região.** Registrar espaço de nomes, cronologia, vozes locais, autoria cultural, paleta e conexão por carta. Checar edições e datas regionais. Revisores locais aprovam o ambiente, as falas e as licenças. Compilar separadamente e testar instalação, retirada, atualização e retorno com um perfil antigo.

### Revisão da feira

Ler [o arquivo de exemplo](feira.exemplo.json) da área para o diálogo. Os vendedores são Gil, Sueli e Vera. Joca chega com o carrinho. Lia visita a banca de frutas. A pista da mostarda tem graça mesmo quando o jogador já sabe o dono. O campo `remember_choice` distingue devolução discreta de recado público. Só o segundo caminho expõe o recado. O prêmio reconhece o cuidado com a fita. Não existe prêmio de vitória.

| Entrada na cena | Resultado esperado |
|---|---|
| Adiar na barraca | Guardar pista, reencontro no próximo horário da feira |
| Jogar e receber token correspondente | Joca convida para a próxima dupla |
| Escolher ouvir ou detectar ausência | Joca conta como conheceu Gil |
| Pedido falhou ou o retorno é inconclusivo | Retomar no convite, sem repetir a entrega |
| Recibo duplicado ou de outra sessão | Efeito repetido zero vezes |
| Evento desmontado | Barracas e substituições saem, o bilhete permanece |

### Fluxo proposto de publicação

**Inventário → validação estrutural → grafo → simulação → prévia → revisão humana → compilação → leitura de volta → instalação opcional.** Em cada mudança, listar IDs adicionados e retirados, fontes, hashes, diferenças de mapa, rotas testadas, resultados PT/EN, migrações e pico de memória estimado. Gerar prévias a 640 × 480 nas duas fontes e com alto contraste. A mesma entrada normalizada deve gerar os mesmos bytes. Evitar data de parede na identidade do pacote.

| Falha | Decisão |
|---|---|
| ID mal escrito, tradução ou licença faltando | Bloquear com arquivo, entidade e caminho do campo. |
| Cartucho válido ausente no SD | Avisar e testar a alternativa. Uma referência inexistente no catálogo-base bloqueia. |
| Saída impossível, horário incompatível, missão sem final | Anexar mapa e menor sequência que produz o erro. |
| Texto duplicado, clichê, afirmação cultural sem suporte | Encaminhar à revisão editorial. Um modelo pode sugerir correção, não aprovar a própria fonte. |
| Quadro fora da grade, paleta ou orçamento | Mostrar a diferença no tamanho real. Corrigir na origem. |
| Migração quebra um save ou o CRC falha | Conservar a versão ativa e a cópia íntegra. |

A IA pode preparar variações de horários, gerar propostas de falas, localizar, comparar semelhanças e montar relatórios. Uma pessoa valida a voz e a intenção. Para testar genericidade, esconder o nome de quem fala. Se a frase servir igualmente para Lia, Dito e Iara, reescrevê-la. Nova capacidade do motor só entra em discussão quando duas histórias diferentes precisarem do mesmo verbo ausente.
