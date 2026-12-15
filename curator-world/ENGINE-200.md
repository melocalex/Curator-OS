# Curator World · 200 tarefas de programação

Cada linha descreve um comportamento verificável. A marca indica suporte no código atual, inclusive funções anteriores a esta rodada. Os arquivos nos títulos indicam o ponto de entrada sugerido. Alguns módulos futuros ainda precisam ser criados. P0 cobre a jogabilidade e a autoria diária, P1 amplia os sistemas e P2 cobre desempenho e distribuição.

Use `python3 atelier.py backlog --status open --priority P0` para obter tarefas em JSON. Consulte [o manual](AGENTS.md) para executar os exemplos. Ao concluir uma tarefa, adicione a prova automatizada e marque a linha sem mudar o número.

## P0 · Lotes · `batches.py`

- [x] 001 Simular alterações de vários arquivos sem escrever nas fontes
- [x] 002 Gerar diferenças por arquivo antes de aplicar
- [x] 003 Calcular revisão com os bytes anteriores e novos
- [x] 004 Serializar lotes concorrentes por trava
- [x] 005 Rejeitar mudanças posteriores durante a compilação
- [x] 006 Reverter escritas anteriores quando uma gravação falhar
- [x] 007 Desfazer por revisão sem apagar trabalho posterior
- [ ] 008 Recuperar transações interrompidas por queda de energia
- [ ] 009 Fixar a revisão esperada no comando de aplicação
- [ ] 010 Aplicar o mesmo bloqueio aos importadores individuais

## P0 · Missões · `missions.py`

- [x] 011 Aceitar pré-requisitos nomeados por etapa
- [x] 012 Coletar pistas em qualquer ordem
- [x] 013 Exigir todas as pistas para liberar a fita
- [x] 014 Detectar ciclos antes de publicar
- [x] 015 Rejeitar recompensas que pulam objetivos
- [x] 016 Contar ordens válidas sem listar permutações
- [x] 017 Calcular estados alcançáveis do progresso
- [ ] 018 Aceitar caminhos alternativos com condição OU
- [ ] 019 Conceder recompensas diferentes por final
- [ ] 020 Cancelar missão devolvendo itens reservados

## P0 · Diálogos · `build.py`

- [x] 021 Manter conversa anterior como alternativa
- [x] 022 Resolver identificadores de fala na compilação
- [x] 023 Validar ciclos em conversas condicionais
- [ ] 024 Detectar opções que levam a becos sem saída
- [ ] 025 Sinalizar falas órfãs a partir das interações
- [ ] 026 Garantir paridade de variáveis PT e EN
- [ ] 027 Inserir nome do amigo por parâmetro
- [ ] 028 Separar condição de entrada do efeito de saída
- [ ] 029 Controlar repetição com intervalo por interlocutor
- [ ] 030 Simular escolhas e imprimir trilha de eventos

## P0 · Moradores · `composer.py`

- [x] 031 Criar morador por arquivo independente
- [x] 032 Associar horário com virada de dia
- [x] 033 Editar rotina de ator local por operação
- [x] 034 Rejeitar duas posições iniciais iguais no mesmo horário
- [ ] 035 Impedir duplicação de uma identidade em salas simultâneas
- [ ] 036 Alternar comportamento por dia da semana
- [ ] 037 Adiar saída durante uma conversa
- [ ] 038 Reservar uma cadeira com expiração
- [ ] 039 Propagar memória de encontro entre salas
- [ ] 040 Sincronizar chegada de grupo por barreira

## P0 · Navegação · `../curator-os/ui_world.h`

- [x] 041 Impedir avanço sobre morador em trânsito
- [x] 042 Evitar que patrulhas atravessem fora da faixa
- [x] 043 Conferir retorno de cada ligação no compilador
- [ ] 044 Calcular caminho até interação pelo custo da calçada
- [ ] 045 Priorizar rotas seguras em caso de empate
- [ ] 046 Recalcular desvio só após bloqueio persistente
- [ ] 047 Detectar ciclos de dois passos na patrulha
- [ ] 048 Limitar buscas de caminho por quadro
- [ ] 049 Reservar passagem em corredor estreito
- [ ] 050 Escolher posição livre após mudar um mapa salvo

## P0 · Movimento · `../curator-os/ui_world.h`

- [x] 051 Regular caminhada em quadros por bloco
- [x] 052 Separar corrida da duração da caminhada
- [x] 053 Configurar cadência sem alterar deslocamento
- [x] 054 Montar e desmontar na rua
- [x] 055 Desmontar ao entrar em interior
- [ ] 056 Desativar bicicleta por zona específica
- [ ] 057 Acelerar progressivamente por trecho livre
- [ ] 058 Reduzir velocidade na chuva por tipo de piso
- [ ] 059 Definir prioridade entre dois direcionais simultâneos
- [ ] 060 Preservar intenção de curva no final do passo

## P0 · Trânsito · `../curator-os/ui_world.h`

- [x] 061 Mudar velocidade de uma faixa por índice
- [x] 062 Aplicar multiplicador global limitado
- [x] 063 Filtrar veículos por máscara da faixa
- [x] 064 Reduzir frequência de madrugada
- [x] 065 Ceder passagem ao pedestre
- [ ] 066 Impedir renascimento de carros sobre o jogador
- [ ] 067 Frear com distância proporcional à velocidade
- [ ] 068 Reservar cruzamento enquanto ocupado
- [ ] 069 Suspender uma pista durante evento de rua
- [ ] 070 Medir tempo máximo de espera de um ciclista

## P0 · Catálogo · `../curator-os/world_cartridge.h`

- [x] 071 Verificar IDs de jogo na compilação
- [x] 072 Resolver indicação pelo ID do catálogo local
- [x] 073 Oferecer ficha e partida a partir de um NPC
- [x] 074 Cancelar confirmação sem perder a sala
- [ ] 075 Filtrar jogos pela presença da ROM antes do sorteio
- [ ] 076 Evitar revisões duplicadas do mesmo título
- [ ] 077 Preferir versão em português quando disponível
- [ ] 078 Escolher título alternativo se o núcleo faltar
- [ ] 079 Distinguir falha de leitura de jogo não instalado
- [ ] 080 Retomar conversa após retorno do emulador

## P0 · Recomendações · `discovery.py`

- [ ] 081 Sortear sem reposição até esgotar um grupo
- [ ] 082 Evitar repetir a última fita entre ciclos
- [ ] 083 Persistir semente e índice da sequência
- [ ] 084 Separar histórico por perfil local
- [ ] 085 Misturar plataformas com cotas ajustáveis
- [ ] 086 Limitar títulos consecutivos da mesma franquia
- [ ] 087 Aumentar peso de gêneros pouco explorados
- [ ] 088 Remover candidatos já recusados na visita
- [ ] 089 Registrar motivo reproduzível de cada sugestão
- [ ] 090 Recalcular candidatos apenas se o catálogo mudar

## P0 · Saves · `../curator-os/ui_world.h`

- [x] 091 Separar arquivos de versões incompatíveis
- [x] 092 Publicar por arquivo temporário e troca de nome
- [x] 093 Preservar posições dos IDs de progresso publicados
- [x] 094 Retomar marcos de missão após recarregar
- [ ] 095 Migrar ID antigo via tabela de equivalência
- [ ] 096 Manter última gravação verificada para recuperação
- [ ] 097 Validar tamanho antes de restaurar estrutura
- [ ] 098 Rejeitar bits de missão inexistentes na edição
- [ ] 099 Detectar divergência entre dois escritores
- [ ] 100 Simular falha de energia a cada etapa da gravação

## P1 · Tempo · `../curator-os/world_atmosphere.h`

- [x] 101 Controlar duração de um minuto virtual
- [x] 102 Pausar relógio no caderno
- [ ] 103 Programar evento para a próxima manhã
- [ ] 104 Consolidar eventos pulados ao adiantar relógio
- [ ] 105 Distinguir intervalo recorrente e disparo único
- [ ] 106 Reagendar tarefas após mudança de hora
- [ ] 107 Definir calendário de férias e dias úteis
- [ ] 108 Calcular vencimento de aluguel em dias virtuais
- [ ] 109 Suspender prazo durante partida externa
- [ ] 110 Registrar quanto tempo cada atividade consumiu

## P1 · Clima · `weather.py`

- [x] 111 Herdar configuração comum por rua
- [x] 112 Sobrescrever efeitos por mapa
- [x] 113 Validar chuva em intervalo noturno
- [x] 114 Recusar chuva em área interna
- [ ] 115 Sortear previsão determinística por dia
- [ ] 116 Emitir evento único ao começar a chover
- [ ] 117 Aplicar efeito de abrigo a regiões do mapa
- [ ] 118 Alterar rotina de vendedores na chuva
- [ ] 119 Propagar vento entre ruas conectadas
- [ ] 120 Salvar previsão sem gravar partículas

## P1 · Mapa · `atelier.py`

- [x] 121 Mover objeto distinguindo duplicatas pela origem
- [x] 122 Copiar grupo de peças por deslocamento
- [x] 123 Bloquear cópia de gatilhos interativos
- [x] 124 Aplicar terreno por retângulo
- [x] 125 Restringir remoção de portas por operação simples
- [ ] 126 Renomear sala atualizando ligações de ida e volta
- [ ] 127 Criar par de portas em uma transação
- [ ] 128 Recalcular limites após ampliar quarteirão
- [ ] 129 Encontrar componentes sem saída transitável
- [ ] 130 Consultar salas afetadas ao alterar um objeto compartilhado

## P1 · Eventos · `events.py`

- [ ] 131 Definir tipos de evento e validar argumentos
- [ ] 132 Despachar eventos na ordem de criação
- [ ] 133 Bloquear recursão de gatilhos idênticos
- [ ] 134 Separar fila de efeitos do estado da simulação
- [ ] 135 Cancelar evento ao sair da sala
- [ ] 136 Limitar fila por orçamento de memória
- [ ] 137 Registrar origem de cada mudança de estado
- [ ] 138 Reproduzir trilha com a mesma semente
- [ ] 139 Agendar evento após série de visitas
- [ ] 140 Eliminar duplicatas depois de restaurar um save

## P1 · Inventário · `inventory.py`

- [ ] 141 Identificar cartucho individual por exemplar
- [ ] 142 Reservar item antes de iniciar troca
- [ ] 143 Impedir saldo negativo no aluguel
- [ ] 144 Deduplicar entrega após repetir diálogo
- [ ] 145 Devolver item à origem ao cancelar
- [ ] 146 Fixar capacidade de mochila por configuração
- [ ] 147 Separar posse de empréstimo
- [ ] 148 Validar devolução por identificador do dono
- [ ] 149 Expirar reserva após prazo da locadora
- [ ] 150 Reconciliar empréstimos com catálogo atualizado

## P1 · Controles · `../curator-os/ui_world.h`

- [x] 151 Guardar ação pressionada no meio do passo
- [x] 152 Bloquear repetição do direcional ao cruzar porta
- [ ] 153 Configurar janela de tolerância do botão
- [ ] 154 Resolver conflito entre confirmar e correr
- [ ] 155 Distinguir toque de pressão longa
- [ ] 156 Restabelecer foco após desconectar controle
- [ ] 157 Aceitar remapeamento por perfil
- [ ] 158 Descartar botões residuais após fechar emulador
- [ ] 159 Gravar sequência de botões com relógio lógico
- [ ] 160 Executar a mesma sequência em teclado e controle virtual

## P1 · Compilador · `build.py`

- [x] 161 Limitar número de salas antes de empacotar
- [x] 162 Conferir orçamento compartilhado da sala
- [x] 163 Verificar integridade dos metadados com CRC
- [x] 164 Impedir estouro da tabela de textos
- [ ] 165 Separar custo de armazenamento por capítulo
- [ ] 166 Invalidar cache só para dependências alteradas
- [ ] 167 Gerar manifesto com hash de todas as entradas
- [ ] 168 Bloquear campos desconhecidos em toda configuração
- [ ] 169 Apontar arquivo e linha de erro semântico
- [ ] 170 Validar compatibilidade de recursos entre pacote e motor

## P1 · Testes · `qa.py`

- [x] 171 Percorrer portas com comandos de controle
- [x] 172 Testar as duas ordens da missão dupla
- [x] 173 Repetir pista e conferir progresso idempotente
- [x] 174 Testar bloqueio após restaurar apenas uma pista
- [x] 175 Medir pico de memória entre salas
- [ ] 176 Comparar estados entre execuções com a mesma semente
- [ ] 177 Reduzir sequência de entradas que produz falha
- [ ] 178 Cobrir horários de fronteira de toda rotina
- [ ] 179 Simular cartão cheio pelo adaptador de gravação
- [ ] 180 Testar retorno de cada jogo suportado

## P2 · Desempenho · `../curator-os/ui_world.h`

- [ ] 181 Medir tempo de carregamento por porta
- [ ] 182 Registrar percentis de duração de quadro
- [ ] 183 Detectar alocação durante atualização de rotina
- [ ] 184 Contar leituras do cartão durante exploração
- [ ] 185 Limitar trabalho de NPC fora da área ativa
- [ ] 186 Compartilhar rotas calculadas para destinos iguais
- [ ] 187 Estimar custo de acrescentar um residente
- [ ] 188 Medir pior caso de conversas condicionais
- [ ] 189 Controlar orçamento de operações por sistema
- [ ] 190 Comparar memória prevista com pico no aparelho

## P2 · Distribuição · `../build_curator.sh`

- [x] 191 Gerar pacotes para Mac e MIPS
- [ ] 192 Checar dependências externas antes do build
- [ ] 193 Comparar pacote da árvore Git com pacote local
- [ ] 194 Recusar inclusão de ROM e save na distribuição
- [ ] 195 Gerar atualização incremental por sala
- [ ] 196 Validar espaço disponível antes de instalar
- [ ] 197 Trocar motor e dados como uma única versão
- [ ] 198 Guardar versão anterior para desfazer instalação
- [ ] 199 Recusar atualização durante sessão ativa
- [ ] 200 Confirmar versão efetiva no Studio após reinício
