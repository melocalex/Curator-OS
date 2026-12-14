# 06 · Uma tarde que merece uma segunda visita

[Índice](README.md) · [Cena de abertura](02-bairro.md)

## O menor capítulo para testar

**Proposta pós-revisão.** Uma rua com a porta de casa, a praça, o balcão da Rebobina e a sala de Lia. Um único sábado com dois turnos. Três moradores em cena, Nanda, Dito e Lia. Um jogo central, Top Gear. Uma segunda opção, Streets of Rage 2. Uma ficha em branco. Uma escolha que deixa uma marca dentro do quarto ou fora da loja. Duração pretendida de 10 a 15 minutos, descontando a partida.

A visita começa na calçada. A pessoa deve conseguir entrar numa loja sem abrir um mapa, reconhecer uma fita, ouvir uma história, caminhar até outra casa, jogar se quiser e voltar à voz certa. Ao sair para a praça vê uma mudança pequena, decidida por ela. O primeiro teste termina aí. A festa de domingo pertence ao capítulo completo.

| Prova | Critério proposto |
|---|---|
| Lugar | Em cinco primeiras visitas sem instrução, quatro pessoas localizam a loja e a saída da sala em até 90 s. Registrar cada hesitação. |
| Pessoa | No dia seguinte, pelo menos três lembram um detalhe de Lia sem ver o texto. Perguntar o que fariam ao voltar sem oferecer prêmio. |
| Controle | Caminhar, conversar, jogar e sair em PT-BR e EN, com A/B invertido, fonte grande, redução de movimento e alto contraste. Nenhum foco perdido ou comando duplicado. |
| Retorno | Repetir 20 saídas em cartão de teste. Conferir mapa, célula, câmera, turno, personagem, fala e fita. Nenhuma marca duplicada. Registrar separadamente a execução confirmada e a desconhecida. |
| Falhas | Remover a ROM de um espelho descartável, interromper uma gravação de teste, iniciar outro jogo e reapresentar recibo. Nenhuma vitória falsa, bloqueio de Biblioteca ou corrupção de save. |
| Compatibilidade | Abrir Museu, Atlas, Locadora, Baú e Studio antes e depois. O leitor deve voltar à mesma posição. O mesmo título deve continuar abrindo pela Biblioteca sem depender de World. |
| Desempenho | No R36HD, meta de simulação a 30 Hz, desenho em movimento com p95 ≤ 33,3 ms, resposta visual ao comando em até 100 ms e porta em até 400 ms a quente. Medir também p99 e SD frio. |
| Memória | Até 4.500.000 bytes monitorados no percurso completo, zero PNG durante a caminhada e sem crescimento após 20 entradas. Reportar também pico real do processo e uso do binário. |

Os números são critérios de projeto. Nenhuma dessas provas do World foi executada. O conjunto de teste futuro deve incluir o cenário jogável sem internet, sem modelo neural, sem RetroAchievements, sem relógio válido e com a preferência de idioma trocada entre partidas.

### Sequência de trabalho recomendada

1. **Teste de mesa.** Usar as ilustrações e ler as três cenas com alguém que não conhece o projeto. Remover falas que só explicam controles. Decidir se “quem jogou junto” desperta curiosidade sem prêmio.
2. **Prova técnica de retorno.** Em espelho descartável separar pedido, execução observada e volta sem recibo. Provar essa transação em um caminho de núcleo real antes de produzir o restante dos mapas.
3. **Rua cinza.** Um ambiente sem arte final e duas portas. Validar mapa, colisão, memória e saída segura. Instrumentar a arena e a latência.
4. **Sábado ilustrado.** Trocar blocos cinza por peças desenhadas à mão, inserir o texto revisado e comparar snapshots. Provar que uma segunda missão pode entrar só por dados.
5. **Só então fechar o domingo.** Completar as oito áreas e os 12 moradores. Deixar países adicionais, simulação climática, viagens físicas, geração livre de falas, decoração livre e competição com detecção de placar para experiências posteriores.

Para código futuro, as verificações existentes incluem `./build_curator.sh both`, `python3 -m pytest -q tests`, `python3 tools/test_ra_integration.py` e `python3 tools/test_v72_final_polish.py`. Registrar testes ignorados por ausência de dependências. Produzir imagens novas do World sem substituir as referências existentes. Comparar tempo no Mac apenas com Mac e aparelho com aparelho.

## Crítica

| Cinco forças | Cinco riscos | Redução de risco |
|---|---|---|
| Uma lembrança incompleta conduz a uma partida específica. | A caminhada vira pedágio para quem só quer jogar. | Entrada opcional e acesso direto preservado. |
| O segundo nome dá motivo para voltar a pessoas. | Diálogos se tornam dispensadores de tarefas. | Uma escolha importante por cena. Rotinas sem solicitação. |
| A casa mostra consequências sem contadores. | Decoração livre exige editor, colisões e manutenção. | Seis pontos de exposição no início. |
| As cartas permitem novas vozes sem perder o bairro. | Países viram cenários turísticos genéricos. | Elenco local, pesquisa por objeto e leitura por pessoas da região. |
| O acervo real dá continuidade ao mundo. | Uma partida encerrada pode se transformar numa falsa vitória ou num retorno quebrado. | Sessão correlacionada, registros idempotentes e desfecho de escuta. |

**O que tende a custar mais.** Desenhar e revisar centenas de peças congruentes, escrever reações que sobrevivam à ordem livre das visitas e testar combinações de núcleo, edição e retorno. A parte mais frágil é atribuir o que ocorreu em outro processo. O maior risco criativo é ter uma rua bonita em que tanto faz conversar com alguém.

**Decisão de produção.** A primeira encomenda deve ser o sábado de Lia. Se a pessoa só se interessar por chegar ao botão Jogar, encurtar o caminho e reescrever a visita antes de investir no Japão ou nos Estados Unidos. Se ela perguntar onde Nanda vai sentar da próxima vez, há motivo para produzir o domingo.
