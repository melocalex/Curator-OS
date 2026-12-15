# Curator World · 200 tarefas de programação

Cada linha descreve um comportamento verificável. A marca indica suporte no código atual, inclusive funções anteriores a esta rodada. Os arquivos nos títulos indicam o ponto de entrada sugerido. Os itens novos distinguem o motor nativo, as ferramentas de autoria e teste e a simulação em Python. A simulação não é executada no console. P0 cobre a jogabilidade e a autoria diária, P1 amplia os sistemas e P2 cobre desempenho e distribuição.

Use `python3 atelier.py backlog --status open --priority P0` para obter tarefas em JSON. Consulte [o manual](AGENTS.md) para executar os exemplos. Ao concluir uma tarefa, adicione a prova automatizada e marque a linha sem mudar o número.

## P0 · Lotes · `batches.py`

- [x] 001 Simular alterações de vários arquivos sem escrever nas fontes
- [x] 002 Gerar diferenças por arquivo antes de aplicar
- [x] 003 Calcular revisão com os bytes anteriores e novos
- [x] 004 Serializar lotes concorrentes por trava
- [x] 005 Rejeitar mudanças posteriores durante a compilação
- [x] 006 Reverter escritas anteriores quando uma gravação falhar
- [x] 007 Desfazer por revisão sem apagar trabalho posterior
- [x] 008 Recuperar transações interrompidas por queda de energia (ferramentas)
- [x] 009 Fixar a revisão esperada no comando de aplicação (ferramentas)
- [x] 010 Aplicar o mesmo bloqueio aos importadores individuais (ferramentas)

## P0 · Missões · `missions.py`

- [x] 011 Aceitar pré-requisitos nomeados por etapa
- [x] 012 Coletar pistas em qualquer ordem
- [x] 013 Exigir todas as pistas para liberar a fita
- [x] 014 Detectar ciclos antes de publicar
- [x] 015 Rejeitar recompensas que pulam objetivos
- [x] 016 Contar ordens válidas sem listar permutações
- [x] 017 Calcular estados alcançáveis do progresso
- [x] 018 Aceitar caminhos alternativos com condição OU (jogo)
- [x] 019 Conceder recompensas diferentes por final (jogo)
- [x] 020 Cancelar missão devolvendo itens reservados (simulação)

## P0 · Diálogos · `build.py`

- [x] 021 Manter conversa anterior como alternativa
- [x] 022 Resolver identificadores de fala na compilação
- [x] 023 Validar ciclos em conversas condicionais
- [x] 024 Detectar opções que levam a becos sem saída (ferramentas)
- [x] 025 Sinalizar falas órfãs a partir das interações (ferramentas)
- [x] 026 Garantir paridade de variáveis PT e EN (ferramentas)
- [x] 027 Inserir nome do amigo por parâmetro (jogo)
- [x] 028 Separar condição de entrada do efeito de saída (jogo)
- [x] 029 Controlar repetição com intervalo por interlocutor (jogo)
- [x] 030 Simular escolhas e imprimir trilha de eventos (ferramentas)

## P0 · Moradores · `composer.py`

- [x] 031 Criar morador por arquivo independente
- [x] 032 Associar horário com virada de dia
- [x] 033 Editar rotina de ator local por operação
- [x] 034 Rejeitar duas posições iniciais iguais no mesmo horário
- [x] 035 Impedir duplicação de uma identidade em salas simultâneas (ferramentas)
- [x] 036 Alternar comportamento por dia da semana (jogo)
- [x] 037 Adiar saída durante uma conversa (jogo)
- [x] 038 Reservar uma cadeira com expiração (simulação)
- [x] 039 Propagar memória de encontro entre salas (jogo)
- [x] 040 Sincronizar chegada de grupo por barreira (simulação)

## P0 · Navegação · `../curator-os/ui_world.h`

- [x] 041 Impedir avanço sobre morador em trânsito
- [x] 042 Evitar que patrulhas atravessem fora da faixa
- [x] 043 Conferir retorno de cada ligação no compilador
- [x] 044 Calcular caminho até interação pelo custo da calçada (jogo)
- [x] 045 Priorizar rotas seguras em caso de empate (jogo)
- [x] 046 Recalcular desvio só após bloqueio persistente (jogo)
- [x] 047 Detectar ciclos de dois passos na patrulha (jogo)
- [x] 048 Limitar buscas de caminho por quadro (jogo)
- [x] 049 Reservar passagem em corredor estreito (jogo)
- [x] 050 Escolher posição livre após mudar um mapa salvo (jogo)

## P0 · Movimento · `../curator-os/ui_world.h`

- [x] 051 Regular caminhada em quadros por bloco
- [x] 052 Separar corrida da duração da caminhada
- [x] 053 Configurar cadência sem alterar deslocamento
- [x] 054 Montar e desmontar na rua
- [x] 055 Desmontar ao entrar em interior
- [x] 056 Desativar bicicleta por zona específica (jogo)
- [x] 057 Acelerar progressivamente por trecho livre (jogo)
- [x] 058 Reduzir velocidade na chuva por tipo de piso (jogo)
- [x] 059 Definir prioridade entre dois direcionais simultâneos (jogo)
- [x] 060 Preservar intenção de curva no final do passo (jogo)

## P0 · Trânsito · `../curator-os/ui_world.h`

- [x] 061 Mudar velocidade de uma faixa por índice
- [x] 062 Aplicar multiplicador global limitado
- [x] 063 Filtrar veículos por máscara da faixa
- [x] 064 Reduzir frequência de madrugada
- [x] 065 Ceder passagem ao pedestre
- [x] 066 Impedir renascimento de carros sobre o jogador (jogo)
- [x] 067 Frear com distância proporcional à velocidade (jogo)
- [x] 068 Reservar cruzamento enquanto ocupado (jogo)
- [x] 069 Suspender uma pista durante evento de rua (jogo)
- [x] 070 Medir tempo máximo de espera de um ciclista (jogo)

## P0 · Catálogo · `../curator-os/world_cartridge.h`

- [x] 071 Verificar IDs de jogo na compilação
- [x] 072 Resolver indicação pelo ID do catálogo local
- [x] 073 Oferecer ficha e partida a partir de um NPC
- [x] 074 Cancelar confirmação sem perder a sala
- [x] 075 Filtrar jogos pela presença da ROM antes do sorteio (ferramentas)
- [x] 076 Evitar revisões duplicadas do mesmo título (ferramentas)
- [x] 077 Preferir versão em português quando disponível (ferramentas)
- [x] 078 Escolher título alternativo se o núcleo faltar (ferramentas)
- [x] 079 Distinguir falha de leitura de jogo não instalado (ferramentas)
- [x] 080 Retomar conversa após retorno do emulador (jogo)

## P0 · Recomendações · `discovery.py`

- [x] 081 Sortear sem reposição até esgotar um grupo (jogo)
- [x] 082 Evitar repetir a última fita entre ciclos (jogo)
- [x] 083 Persistir semente e índice da sequência (jogo)
- [x] 084 Separar histórico por perfil local (ferramentas)
- [x] 085 Misturar plataformas com cotas ajustáveis (ferramentas)
- [x] 086 Limitar títulos consecutivos da mesma franquia (ferramentas)
- [x] 087 Aumentar peso de gêneros pouco explorados (ferramentas)
- [x] 088 Remover candidatos já recusados na visita (ferramentas)
- [x] 089 Registrar motivo reproduzível de cada sugestão (ferramentas)
- [x] 090 Recalcular candidatos apenas se o catálogo mudar (ferramentas)

## P0 · Saves · `../curator-os/ui_world.h`

- [x] 091 Separar arquivos de versões incompatíveis
- [x] 092 Publicar por arquivo temporário e troca de nome
- [x] 093 Preservar posições dos IDs de progresso publicados
- [x] 094 Retomar marcos de missão após recarregar
- [x] 095 Migrar ID antigo via tabela de equivalência (ferramentas)
- [x] 096 Manter última gravação verificada para recuperação (jogo)
- [x] 097 Validar tamanho antes de restaurar estrutura (jogo)
- [x] 098 Rejeitar bits de missão inexistentes na edição (jogo)
- [x] 099 Detectar divergência entre dois escritores (jogo)
- [x] 100 Simular falha de energia a cada etapa da gravação (ferramentas)

## P1 · Tempo · `../curator-os/world_atmosphere.h`

- [x] 101 Controlar duração de um minuto virtual
- [x] 102 Pausar relógio no caderno
- [x] 103 Programar evento para a próxima manhã (simulação)
- [x] 104 Consolidar eventos pulados ao adiantar relógio (simulação)
- [x] 105 Distinguir intervalo recorrente e disparo único (simulação)
- [x] 106 Reagendar tarefas após mudança de hora (simulação)
- [x] 107 Definir calendário de férias e dias úteis (simulação)
- [x] 108 Calcular vencimento de aluguel em dias virtuais (jogo)
- [x] 109 Suspender prazo durante partida externa (jogo)
- [x] 110 Registrar quanto tempo cada atividade consumiu (simulação)

## P1 · Clima · `weather.py`

- [x] 111 Herdar configuração comum por rua
- [x] 112 Sobrescrever efeitos por mapa
- [x] 113 Validar chuva em intervalo noturno
- [x] 114 Recusar chuva em área interna
- [x] 115 Sortear previsão determinística por dia (jogo)
- [x] 116 Emitir evento único ao começar a chover (jogo)
- [x] 117 Aplicar efeito de abrigo a regiões do mapa (jogo)
- [x] 118 Alterar rotina de vendedores na chuva (jogo)
- [x] 119 Propagar vento entre ruas conectadas (jogo)
- [x] 120 Salvar previsão sem gravar partículas (jogo)

## P1 · Mapa · `atelier.py`

- [x] 121 Mover objeto distinguindo duplicatas pela origem
- [x] 122 Copiar grupo de peças por deslocamento
- [x] 123 Bloquear cópia de gatilhos interativos
- [x] 124 Aplicar terreno por retângulo
- [x] 125 Restringir remoção de portas por operação simples
- [x] 126 Renomear sala atualizando ligações de ida e volta (ferramentas)
- [x] 127 Criar par de portas em uma transação (ferramentas)
- [x] 128 Recalcular limites após ampliar quarteirão (ferramentas)
- [x] 129 Encontrar componentes sem saída transitável (ferramentas)
- [x] 130 Consultar salas afetadas ao alterar um objeto compartilhado (ferramentas)

## P1 · Eventos · `events.py`

- [x] 131 Definir tipos de evento e validar argumentos (simulação)
- [x] 132 Despachar eventos na ordem de criação (simulação)
- [x] 133 Bloquear recursão de gatilhos idênticos (simulação)
- [x] 134 Separar fila de efeitos do estado da simulação (simulação)
- [x] 135 Cancelar evento ao sair da sala (simulação)
- [x] 136 Limitar fila por orçamento de memória (simulação)
- [x] 137 Registrar origem de cada mudança de estado (simulação)
- [x] 138 Reproduzir trilha com a mesma semente (simulação)
- [x] 139 Agendar evento após série de visitas (simulação)
- [x] 140 Eliminar duplicatas depois de restaurar um save (simulação)

## P1 · Inventário · `inventory.py`

- [x] 141 Identificar cartucho individual por exemplar (simulação)
- [x] 142 Reservar item antes de iniciar troca (simulação)
- [x] 143 Impedir saldo negativo no aluguel (jogo)
- [x] 144 Deduplicar entrega após repetir diálogo (simulação)
- [x] 145 Devolver item à origem ao cancelar (simulação)
- [x] 146 Fixar capacidade de mochila por configuração (jogo)
- [x] 147 Separar posse de empréstimo (simulação)
- [x] 148 Validar devolução por identificador do dono (simulação)
- [x] 149 Expirar reserva após prazo da locadora (simulação)
- [x] 150 Reconciliar empréstimos com catálogo atualizado (simulação)

## P1 · Controles · `../curator-os/ui_world.h`

- [x] 151 Guardar ação pressionada no meio do passo
- [x] 152 Bloquear repetição do direcional ao cruzar porta
- [x] 153 Configurar janela de tolerância do botão (jogo)
- [x] 154 Resolver conflito entre confirmar e correr (jogo)
- [x] 155 Distinguir toque de pressão longa (jogo)
- [x] 156 Restabelecer foco após desconectar controle (ferramentas)
- [x] 157 Aceitar remapeamento por perfil (ferramentas)
- [x] 158 Descartar botões residuais após fechar emulador (ferramentas)
- [x] 159 Gravar sequência de botões com relógio lógico (ferramentas)
- [x] 160 Executar a mesma sequência em teclado e controle virtual (ferramentas)

## P1 · Compilador · `build.py`

- [x] 161 Limitar número de salas antes de empacotar
- [x] 162 Conferir orçamento compartilhado da sala
- [x] 163 Verificar integridade dos metadados com CRC
- [x] 164 Impedir estouro da tabela de textos
- [x] 165 Separar custo de armazenamento por capítulo (ferramentas)
- [x] 166 Invalidar cache só para dependências alteradas (ferramentas)
- [x] 167 Gerar manifesto com hash de todas as entradas (ferramentas)
- [x] 168 Bloquear campos desconhecidos em toda configuração (ferramentas)
- [x] 169 Apontar arquivo e linha de erro semântico (ferramentas)
- [x] 170 Validar compatibilidade de recursos entre pacote e motor (jogo)

## P1 · Testes · `qa.py`

- [x] 171 Percorrer portas com comandos de controle
- [x] 172 Testar as duas ordens da missão dupla
- [x] 173 Repetir pista e conferir progresso idempotente
- [x] 174 Testar bloqueio após restaurar apenas uma pista
- [x] 175 Medir pico de memória entre salas
- [x] 176 Comparar estados entre execuções com a mesma semente (ferramentas)
- [x] 177 Reduzir sequência de entradas que produz falha (ferramentas)
- [x] 178 Cobrir horários de fronteira de toda rotina (ferramentas)
- [x] 179 Simular cartão cheio pelo adaptador de gravação (ferramentas)
- [ ] 180 Testar retorno de cada jogo suportado

## P2 · Desempenho · `../curator-os/ui_world.h`

- [x] 181 Medir tempo de carregamento por porta (ferramentas)
- [x] 182 Registrar percentis de duração de quadro (ferramentas)
- [x] 183 Detectar alocação durante atualização de rotina (ferramentas)
- [x] 184 Contar leituras do cartão durante exploração (ferramentas)
- [x] 185 Limitar trabalho de NPC fora da área ativa (jogo)
- [x] 186 Compartilhar rotas calculadas para destinos iguais (jogo)
- [x] 187 Estimar custo de acrescentar um residente (ferramentas)
- [x] 188 Medir pior caso de conversas condicionais (ferramentas)
- [x] 189 Controlar orçamento de operações por sistema (jogo)
- [ ] 190 Comparar memória prevista com pico no aparelho

## P2 · Distribuição · `../build_curator.sh`

- [x] 191 Gerar pacotes para Mac e MIPS
- [x] 192 Checar dependências externas antes do build (ferramentas)
- [x] 193 Comparar pacote da árvore Git com pacote local (ferramentas)
- [x] 194 Recusar inclusão de ROM e save na distribuição (ferramentas)
- [x] 195 Gerar atualização incremental por sala (ferramentas)
- [x] 196 Validar espaço disponível antes de instalar (ferramentas)
- [x] 197 Trocar motor e dados como uma única versão (ferramentas)
- [x] 198 Guardar versão anterior para desfazer instalação (ferramentas)
- [x] 199 Recusar atualização durante sessão ativa (ferramentas)
- [x] 200 Confirmar versão efetiva no Studio após reinício (ferramentas)
