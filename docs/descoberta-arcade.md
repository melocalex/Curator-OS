# Descoberta no portátil

O sistema usa o acervo, as imagens e o histórico locais. Funciona sem internet. As listas só incluem jogos disponíveis e visíveis. O Baú mostra até 600 jogos por fileira e pula fileiras vazias.

## Controles

Por padrão, A joga ou confirma, B volta, Y abre a ficha de um jogo selecionado e X abre a busca nas telas de navegação. A opção de inverter A e B também troca os símbolos na tela. Menus de edição, seletores e janelas têm comandos próprios.

| Tela | Controle | Ação |
| --- | --- | --- |
| Início | Esquerda ou direita | Escolher e fixar o destaque |
| Início | START | Renovar o trio e reativar a rotação |
| Início | SELECT | Escolher por estilo e duração aproximada |
| Início | Baixo | Acessar os seis destinos |
| Baú | L1 ou R1 | Percorrer as fileiras em ciclo |
| Baú | Esquerda ou direita | Navegar em círculo. Segure para acelerar |
| Baú | L2 | Alternar o filtro, com posição própria por fileira |
| Baú | SELECT | Sortear sem repetir até esgotar a fileira atual |
| Baú | START ou R2 | Abrir a Obra-prima esquecida ou o Museu |
| Franquia | START | Fixar o jogo da esquerda e comparar com outro da série |
| Franquia | SELECT | Abrir a evolução da série na linha do tempo |
| Linha do tempo | START, L2 ou SELECT | Escolher ano, console ou série |
| Percursos | START | Trocar de modo |
| Copiloto | L1 ou R1 | Alternar as abas |
| Passaporte | R1 | Abrir missões, com renovação semanal quando o relógio é válido |

## Dados e limites

- Os destaques usam preferências de gênero, favoritos e histórico. Com pouco histórico, a curadoria e a variedade de plataformas ganham mais espaço. Os estilos rápidos e longos são estimativas por gênero ou características editoriais.
- A fileira de primeiros jogos de estúdios considera o primeiro ano documentado **no acervo**. A seleção do colecionador aparece a partir do nível 2 quando há obras-primas ainda não jogadas.
- A galeria muda a imagem após uma pausa. Movimento reduzido, planos de fundo estáticos e alto contraste desativam essa troca.
- O primeiro trio pode incluir o jogo recente com salvamento automático ativo no PicoArch e arquivo .st9 não vazio. A prévia usa .st9.png se existir. O emulador continua responsável por carregar o estado.
- Logos locais opcionais em `frogui/curator/r565/logo/<id_seguro>.r565` usam o mesmo identificador das capas. A área de exibição mede 144 × 46 pixels. O título em texto permanece visível.
- O arquivo `frogui/curator/discovery_history.tsv` guarda até 18 IDs por origem. O registro é atualizado ao sair normalmente ou iniciar um jogo. As posições de navegação e o ciclo de sorteio são temporários. Trocar o filtro reinicia o ciclo.
- O arquivo `user_progression.tsv` também guarda a semana e os alvos das missões. Na próxima abertura, o sistema verifica o progresso antes de oferecer novas missões. Sem um relógio válido, a renovação manual continua disponível.
