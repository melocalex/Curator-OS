# 04 · Voltar para a cadeira certa

[Índice](README.md) · [Autoria →](05-autoria.md)

Revisão estática de trechos da árvore `4ad9dab`. As referências da primeira seção apontam para código existente. Do contrato de fronteira em diante, os nomes do World e seus formatos são propostas de projeto. Não há medição do World nem execução em aparelho neste caderno.

## O que está de pé

| Evidência observada | Reuso possível e limite |
|---|---|
| [curator_os.c](../../curator-os/curator_os.c) · `retro_run`, `handle_input`, `nav_push`, `nav_pop`, `btn_confirm_pressed`, `btn_back_pressed` | O núcleo Libretro recebe controle, mantém uma pilha em RAM e despacha telas. Usar as funções que respeitam inversão A/B. A pilha desaparece com o processo. Rever o modo de espera, teclas globais e redesenho sob demanda em movimento. |
| [curator_draw.h](../../curator-os/curator_draw.h), [curator_model.h](../../curator-os/curator_model.h), [curator_res.h](../../curator-os/curator_res.h) | Recorte vertical, preenchimento, mistura RGB565 e imagens em cache. Reusar glifos, paleta, moldura e fotos da ficha. Falta um compositor de camadas, câmera e ordenação dos atores. |
| [curator_cdb3.h](../../curator-os/curator_cdb3.h) · `cdb3_find_id`, [curator_model.h](../../curator-os/curator_model.h) · `gm_id`, `gm_avail`, `gm_playtime` | IDs exatos, incluindo maiúsculas como `SMS_phantasy_star`. Há busca de migrações. O índice numérico é temporário. Disponibilidade do cadastro não garante ROM acessível. |
| [add_game.py](../../pipeline/add_game.py), [curator_store_v3.py](../../pipeline/curator_store_v3.py) | A ingestão trabalha com identificação de ROM e CRC. O compilador escreve catálogo, mapa de migração e exposições. A geração do binário e a identidade permanente de um jogo têm funções diferentes. |
| [ui_locadora.h](../../curator-os/ui_locadora.h) · `locadora_open`, `locadora_rebuild_shelf`, `locadora_ensure_assets` | Já carrega fundo editorial e dados de recomendação, cria prateleiras e empilha a tela. Precisa de adaptador para a seleção de um encontro. O aluguel narrativo tem estado próprio. |
| [ui_museum.h](../../curator-os/ui_museum.h) · `article_jump_chapter`, `article_draw_photos`, [ui_cultures.h](../../curator-os/ui_cultures.h) · `act_open_cultures_world` | Abrir artigo por ID resolvido e restaurar o ponto da rua. O Atlas já cobre Brasil, Japão, EUA e circulação de cópias. Nenhuma exigência de ler uma matéria para andar. |
| [ui_session.h](../../curator-os/ui_session.h) · `fm_find_exhibit_for_game`, [ui_discovery.h](../../curator-os/ui_discovery.h) · `v6_disc_radar_find_game` | Há vínculos entre jogo, Baú e texto. A primeira exposição encontrada pode não combinar com a cena. Priorizar ID editorial, usar sugestão separada como opção. |
| [progression.h](../../curator-os/progression.h) · `prog_save`, `prog_load`, [curator_emu.h](../../curator-os/curator_emu.h) · `emu_scan_savestates` | O Passaporte já guarda alvos entre processos. A presença de um save indica um arquivo. Não informa qual fase ou final foi alcançado. |
| [ra.h](../../curator-os/ra.h) · `ra_has_verified_set`, `ra_prepare_proxy_launch`, [proxy](../../tools/curator_ra_proxy.c) · `retro_load_game`, `journal_record_unlock` | Verificação por edição e núcleo, caminhos condicionais do proxy, disparo de conquista e leitura de Rich Presence. Um conjunto conhecido não implica desbloqueio. O ID de aviso sintético é ignorado pelo proxy. Preservar esse filtro. |
| [ai_studio.h](../../curator-os/ai_studio.h) · `v8_oracle_llm_worker`, `v8_get_home_ai_rec` | Há trabalho assíncrono e recomendações locais. Consultar sob demanda. Não criar uma instância do modelo para cada morador. Manter “Copiloto” e “Co-Pilot” nos textos públicos. |
| [bake_r565.c](../../tools/bake_r565.c), [build_curator.sh](../../build_curator.sh), [AGENTS.md](../../AGENTS.md) | Imagem com cabeçalho R565 de 16 bytes e pixels little-endian. Compilação macOS e MIPS32r2. O caminho documentado de instalação do núcleo é `cubegm/cores/frogui_libretro.so`. Nenhuma instalação nesta revisão. |

### A fronteira crítica

Em [attempt_launch_game](../../curator-os/curator_os.c#L681), o frontend verifica armazenamento, disponibilidade, arquivo e núcleo, atualiza recentes, grava log e pode escolher o proxy. Ao final escreve duas linhas em temporário, renomeia para `cubegm/frogui_launch.txt` e solicita encerramento. A função retorna `void`. No trecho final, falha ao abrir o temporário é registrada e a solicitação de encerramento continua possível. O retorno de `rename` também precisa ser tratado antes de assumir entrega.

No [laço do lançador](../../tools/zhijack_r36hd.sh#L540), um processo pode terminar, falhar ou pedir outro jogo. [record_playtime](../../tools/zhijack_r36hd.sh#L94) usa o nome-base do arquivo e ignora sessões abaixo de cinco segundos. Dois arquivos com o mesmo nome podem produzir uma associação ambígua. O tempo do processo inclui pausa. A existência de um log PLAY, de um recente ou do pedido não demonstra sequer que a primeira imagem foi exibida.

## Contrato de fronteira proposto

**Um modo opcional no frontend.** A Home oferece “Curator World · Continuar na Vila” como destino próprio. O controlador abre `SCR_WORLD` pela navegação habitual. Antes de entrar, liberar imagens grandes dispensáveis. Ao sair para a ficha, guardar mapa e interlocutor, suspender simulação e devolver memória de arte. No retorno, recarregar o mapa necessário e recuperar o foco. Se o pacote estiver indisponível, manter Início, Busca, Biblioteca, Museu, Locadora, Studio e jogos normais funcionando.

**Módulos novos, depois da revisão.** Em `curator-os/world/`, um leitor de pacote, simulação discreta, câmera, desenho, conversa, avaliador finito e diário de eventos. Um adaptador do frontend é o único módulo que conhece a pilha, CDB3, preferências e lançamento. Em `curator-world/`, conteúdo e contratos. Em `pipeline/`, futuramente validação e empacotamento. Recursos gerados no SD em `frogui/curator/world/packs/`. Dados pessoais separados em `frogui/curator/world/save/`.

**Ordem por atualização.** Capturar comando uma vez, mover em passo fixo, resolver colisão e interação, aplicar transição, enfileirar persistência ou troca de mapa e desenhar só o estado pronto. Reservar passagem do jogador antes da de um NPC. Se duas rotas disputam a mesma célula, desempatar por ID e esperar o próximo passo. Sem busca de caminho pelo bairro inteiro. Validar rotas de morador na compilação. Pausar em diálogo, leitura, suspensão e transição. Desativar a vitrine automática durante cenas. Respeitar os fluxos de energia do sistema.

### Uma corrida, com e sem comprovante

| Momento | Alteração proposta | Caso adverso |
|---|---|---|
| 1 · Lia oferece Top Gear | Resolver `snes_top_gear` para a edição ativa, mostrar título e escolhas Jogar, Ouvir ou Depois. | Se ausente, permitir ouvir ou consultar a ficha. Não substituir silenciosamente por outro jogo. |
| 2 · Confirmar | Salvar ponto antes do pedido. Incluir ID de sessão monotônico por perfil, jogo, edição, caminho validado, mapa, posição, orientação, câmera, turno, quest, passo, NPC, nó, escolha e estado da locação. | Falha de escrita mantém a cena e oferece tentar de novo. |
| 3 · Entregar | O adaptador deve separar falha de validação, pedido publicado e encerramento. Guardar intenção em arquivo auxiliar. Publicar o arquivo de duas linhas por último. Verificar os retornos de escrita, flush e rename. | Se o pedido não for entregue, cancelar a intenção sem recompensa. Não alterar o formato legível pelo launcher existente. |
| 4 · Rodar | Um futuro recibo só pode ser emitido por integração que observou carga bem-sucedida e execução da edição correspondente. Idealmente primeira imagem válida. Associar token, edição e identidade do conteúdo. | Núcleo direto, standalone e configurações sem recibo continuam jogáveis. Estado “sem confirmação”. |
| 5 · Sair | O lançador registra separadamente a saída do processo, código, troca encadeada e duração disponível. Correlacionar o arquivo auxiliar só ao pedido exato, consumindo o token uma vez. | Se outro jogo abrir antes, isolar os registros. Não atribuir o tempo ou a conquista seguinte a Lia. |
| 6 · Voltar | No próximo início, reler estado válido, conciliar recibo, aplicar efeitos uma única vez e apresentar “Voltar à sala de Lia” com opção de continuar no sistema. | Queda ou registro incompleto reabre a conversa de tentativa. Se o pacote sumiu, conservar a intenção e oferecer a Home. |

Exemplo de ponto da cena, em notação legível para revisão.

```json
{
  "save_version": 1, "sequence": 54, "session": "local.54",
  "map": "br.vila.lia.sala", "tile": [6, 7], "facing": "north",
  "camera_px": [0, 0], "day": 0, "period": "afternoon",
  "quest": "br.vila.segundo_nome", "step": "visita",
  "npc": "br.vila.lia", "node": "cadeira.escolha", "choice": "jogar",
  "game": "snes_top_gear", "edition": "original", "loan": "br.vila.reserva.lia",
  "pending": "requested"
}
```

### O que uma missão pode afirmar

| Capacidade | Evidência mínima proposta | O que mostrar sem ela |
|---|---|---|
| Pedido | Publicação confirmada do pedido daquela sessão | “Tentar de novo” |
| `launch_game` | Recibo confiável de execução com sessão e edição, emitido após carga, ligado a imagem válida ou sinal equivalente documentado | “Quer falar sobre a fita?” |
| `playtime` | Intervalo medido e correlacionado sem ambiguidade. Rotular duração de sessão, nunca tempo ativo inferido. | Sem minutos exigidos |
| `achievement` | Evento permitido, ID exato, jogo, hash de edição e perfil compatíveis. Se a missão exige novidade, comparar com estado anterior e token. | Conversa ou objetivo ficcional |
| `game_completed` | Regra editorial testada para final específico naquela edição ou declaração explícita guardada como “contado por você” | Não exibir selo de conclusão |
| Domínio | Conjunto publicado e comprovado de objetivos, com versão e origem | Deixar sem classificação |

Rich Presence é contexto opcional. Uma frase sobre uma fase pode ser localizada ou não existir. Não interpretar texto livre como prova. Nunca editar saves de emulador, `ra_pending_awards.tsv` ou pontuação do Passaporte para simular resultados.

### Pacote e memória

Proposta `CWP1`, little-endian. Cabeçalho de 64 bytes com magic de 4 bytes, versões maior e menor de 16 bits, tamanho total, quantidade e posição das seções, CRC32 do corpo, revisão de catálogo, ID de pacote e espaço reservado. Especificar as larguras finais antes do primeiro binário. Diretório de entradas de 24 bytes, com tipo, offset, tamanho, contagem, tamanho de registro e CRC32, todos u32. Índices locais para uso em RAM, chaves textuais para gravações. Strings UTF-8 com limites e tabelas de idioma. Validar aritmética de limites, sobreposição, versão, tamanho de recursos e CRC antes de publicar. CRC detecta dano acidental, não autentica autores.

Seções para nomes e migrações, regiões, mapas, portais, rotas, atores, diálogos, transições, catálogo, objetos e arte. Carregar apenas a sala ou porção externa ativa e seus textos. Descompactar blocos na mudança de ambiente. Um pacote extra declara dependências, versão mínima e área de nomes própria. Remover um pacote suspende suas histórias sem apagar referências.

| Reserva de trabalho sugerida | KiB |
|---|---:|
| Até 192 peças ativas de 16 × 16 em RGB565 | 96 |
| Figuras e máscaras em atlas indexado | 64 |
| Mapa, colisão e rotas | 32 |
| Texto do ambiente e regras | 48 |
| Atores, itens e estado da cena | 24 |
| Leitura temporária e linha de desenho | 56 |
| **Teto incremental pretendido** | **320** |

O framebuffer atual é 640 × 480 × 2, ou 600 KiB. Um segundo quadro de 320 × 240 custaria mais 150 KiB. Preferir uma linha lógica repetida 2× e uma passada nativa para texto. Reutilizar espaço liberado de arte, sem somar todas as reservas a um Museu já aquecido. Contabilizar a nova arena em [curator_qa_mem_report](../../curator-os/curator_os.c#L5048), e observar RSS e HWM separadamente. Evitar alocações, acesso ao SD e inferência no desenho. Sem alocação por quadro na rua.

[O teste de acabamento](../../tools/test_v72_final_polish.py#L481) usa 4.500.000 bytes monitorados e zero retornos a PNG. O [relatório histórico](../history/V7_BEFORE_AFTER_EVALUATION.md) cita picos de 4,03 MiB sob estresse. Isso deixaria cerca de 263 KiB até o limite, menos que a arena desejada. Os dados são históricos, portanto medir a base atual antes de reservar memória. [Os testes de referência](../../tests/test_golden_snapshots.py) também impõem limites de 2.350.492 bytes ao binário MIPS e 3.347.312 à BSS. Não embutir textos ou atlas em arrays estáticos nem elevar esses limites para passar.

### Persistência e compatibilidade

Dois arquivos de estado alternados, cada um com geração monotônica, versão, tamanho e CRC. Gravar o inativo via temporário, sincronizar, renomear, conferir leitura e manter o anterior. Ao iniciar, selecionar o de maior geração íntegra. Manter os tokens consumidos e efeitos no mesmo commit. Após uma falha no meio da gravação, reprocessar apenas eventos sem registro de aplicação. Salvar em transições significativas, saída, sono e antes do jogo. Caminhar sem interrupção não grava a cada passo.

Migrações explícitas para IDs aposentados. Uma cena removida retorna à última porta válida de seu bairro, depois à praça. Um mapa sem pacote preserva sua posição em espera. Um ID de jogo que desapareceu mantém a lembrança, com nova tentativa só após resolução inequívoca. Versão de save mais recente abre em modo seguro, sem sobrescrever. As rotinas usam dia ficcional e sequência, independentes do relógio do aparelho.

**Ainda em aberto.** Qual caminho de núcleo permite recibo confiável sem custo para RA ou Copiloto? Qual o pico de memória com a Locadora recém-aberta? A troca de mapa cabe no orçamento do SD mais lento? A pilha de retorno sobrevive a janelas do Studio e trocas encadeadas? Estas perguntas exigem protótipo e aparelho.
