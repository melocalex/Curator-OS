#!/usr/bin/env python3
"""
build_deep_exhibitions_v54.py — Expands Curator OS Museu › Exposições into 30 deep,
multi-chapter historical essays (5–6 chapters each, ~600–800 words per essay in vivid
PT-BR + full EN) plus original curated dossiers (non-Wikipedia!) for beloved classics.
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "curator-data"

# Part 1: Exhibitions 1..15
EXHIBITIONS_PART1 = [
    {
        "id": "ex_locadoras_brasil",
        "cat_en": "Brazil & Culture", "cat_pt": "Brasil e Cultura", "era": "1991–2002",
        "brazil_track": True,
        "title_en": "Friday Night at the Rental Shop: Cartridge Culture in Brazil",
        "title_pt": "Sexta-Feira na Locadora: A Cultura dos Cartuchos no Brasil",
        "hook_en": "How neighborhood locadoras turned expensive 16-bit imports into Brazil's shared weekend ritual, forged notebook economies, and shaped an entire generation's taste.",
        "hook_pt": "Como as locadoras de bairro transformaram cartuchos importados em um ritual coletivo de fim de semana, criaram a economia dos caderninhos de password e moldaram o gosto de toda uma geração.",
        "body_pt": (
            "O RITUAL DAS SEIS DA TARDE DE SEXTA||"
            "No Brasil dos anos 1990, um cartucho original de Super Nintendo ou Mega Drive podia custar uma fração pesada de um salário mínimo. Comprar jogos era evento de aniversário ou Natal; jogar de verdade acontecia na locadora do bairro. "
            "Na sexta-feira, logo depois da escola, a corrida até o balcão era estratégica: quem chegava cedo pegava os lançamentos antes que só sobrassem as caixas vazias presas na parede com elástico. "
            "Alugar na sexta para devolver na segunda-feira até o meio-dia significava um pacto tácito com o relógio — sessenta horas corridas para destrinchar um jogo inteiro antes de devolvê-lo ao plástico transparente da prateleira.||"
            "A CURADORIA PELA CAPA E PELO BOCA A BOCA||"
            "Sem internet em casa nem trailers em alta definição, a arte da caixa era a única promessa. Uma capa bem desenhada na parede de madeira decidia o destino do fim de semana inteiro — e muitas vezes gerava surpresas inesquecíveis ou decepções memoráveis. "
            "Os atendentes da locadora funcionavam como verdadeiros curadores culturais: sabiam qual jogo tinha modo para dois jogadores simultâneos, qual cartucho japonês exigia adaptador de plástico para encaixar no console americano e qual RPG tinha uma bateria interna quase morrendo. "
            "Era na fila do balcão que circulavam os boatos sobre chefes secretos, finais verdadeiros e o próximo cartucho que chegaria do Paraguai ou dos Estados Unidos na semana seguinte.||"
            "A ECONOMIA DOS CADERNINHOS E DAS REVISTAS||"
            "Como cada cartucho passava por dezenas de casas todo mês, o save por bateria era frágil: alugar Chrono Trigger ou Donkey Kong Country na semana seguinte significava rezar para ninguém ter apagado o Slot 1. "
            "Nos jogos sem bateria, nasceu a cultura do caderninho escolar quadriculado, onde passwords gigantescos de Mega Man X, Goof Troop, Top Gear e Aladdin eram anotados à mão com letra caprichada — e conferidos três vezes antes de desligar a TV de tubo. "
            "Ao lado do caderninho ficavam as revistas Ação Games, SuperGamePower, Videogame e Gamers, dobradas na página de detonados, mapas desenhados à mão e códigos de vidas infinitas que passavam de mão em mão no recreio.||"
            "SOFÁ CHEIO, TELA DIVIDIDA E O MITO DE ALLEJO||"
            "A locadora moldou diretamente quais gêneros reinaram no Brasil. Um cartucho que divertia quatro amigos ao redor de uma TV de 20 polegadas valia o dobro do aluguel. "
            "Foi assim que Top Gear virou hino nacional não oficial com sua tela dividida obrigatória e a trilha eletrônica de Barry Leitch; que Goof Troop ensinou cooperação de verdade resolvendo enigmas de blocos; e que International Superstar Soccer Deluxe eternizou Allejo, o camisa 7 brasileiro que não existia na vida real, mas jogava melhor do que qualquer craque da Copa de 1994. "
            "Streets of Rage 2, Sunset Riders, Super Bomberman e Mortal Kombat II transformavam salas comuns em campeonatos de sábado à noite com regra rígida de 'quem perde passa o controle'.||"
            "A HERANÇA QUE SOBREVIVEU AO FIM DAS FITAS||"
            "Quando os CDs graváveis e as lan houses mudaram o cenário no início dos anos 2000, as locadoras de cartucho foram fechando uma a uma. "
            "Mas o jeito brasileiro de viver o videogame nasceu ali: comunitário, inventivo, apaixonado por multiplayer local e capaz de transformar limitações econômicas em memória afetiva duradoura. "
            "Cada vez que você abre um clássico de 16 bits hoje, ainda ecoa um pouco daquela sexta-feira chuvosa voltando para casa com duas fitas na sacola."
        ),
        "body_en": (
            "THE FRIDAY 6 PM RITUAL||"
            "In 1990s Brazil, buying a brand-new imported SNES or Mega Drive cartridge could consume a steep share of a monthly paycheck. Owning a game was a birthday or Christmas milestone; actually experiencing the library happened at the neighborhood rental shop, the locadora. "
            "Friday afternoon after school was a race to the wooden wall of display boxes: arriving early meant claiming the newest arrivals before only empty display sleeves remained. "
            "Renting on Friday and returning by Monday noon created an exhilarating sixty-hour sprint to beat a game before handing the plastic shell back across the counter.||"
            "CURATION BY BOX ART AND WORD OF MOUTH||"
            "Without home internet or streaming trailers, cover illustration carried all the magic. A striking painting on the shelf could make or break an entire weekend. "
            "Shop clerks doubled as cultural curators: they knew which cartridges supported simultaneous two-player co-op, which Japanese Super Famicom carts required plastic pin adapters, and whose save battery was beginning to fail. "
            "Rumors about hidden bosses, secret stages, and next week's imported shipment circulated faster in the rental queue than anywhere else.||"
            "THE NOTEBOOK AND MAGAZINE ECONOMY||"
            "Because cartridges rotated through dozens of living rooms every month, battery saves lived dangerously—returning for Chrono Trigger or Donkey Kong Country meant praying Slot 1 had survived. "
            "For password-based games, Brazilian kids maintained prized school notebooks filled with handwritten codes for Mega Man X, Goof Troop, Top Gear, and Aladdin, double-checked before turning off the CRT. "
            "Beside those notebooks sat dog-eared issues of Ação Games, SuperGamePower, and Gamers, packed with hand-drawn maps, boss tips, and cheat codes traded during school recess.||"
            "CROWDED COUCHES, SPLIT-SCREEN AND THE MYTH OF ALLEJO||"
            "Rental economics shaped Brazil's canon. A single cartridge that entertained an entire living room delivered unmatched value. "
            "That is how Top Gear's mandatory split-screen and Barry Leitch soundtrack became an unofficial national anthem, how Goof Troop turned cooperative puzzle-solving into weekend theater, and how International Superstar Soccer Deluxe forged Allejo—a fictional Brazilian striker celebrated as fiercely as any World Cup hero. "
            "Streets of Rage 2, Sunset Riders, Super Bomberman, and Mortal Kombat II turned ordinary living rooms into roaring Saturday tournaments governed by 'loser passes the controller.'||"
            "A LEGACY BEYOND CARTRIDGES||"
            "When writable CDs and internet cafes reshaped gaming in the early 2000s, neighborhood cartridge shops slowly disappeared. "
            "Yet the Brazilian way of loving games—social, resourceful, fiercely loyal to couch multiplayer—was forged inside those small storefronts and still echoes every time a 16-bit title screen lights up today."
        ),
        "sources": "Memória editorial · Ação Games & SuperGamePower (1991–2002) · Arquivo Histórico de Jogos no Brasil",
        "games": ["snes:Top Gear", "snes:Goof Troop", "snes:International Superstar Soccer Deluxe", "sega:Streets of Rage 2", "snes:Sunset Riders", "snes:Super Bomberman"],
        "related": ["ex_tectoy_master", "ex_couch_coop", "ex_romhacking_br"]
    },
    {
        "id": "ex_tectoy_master",
        "cat_en": "Brazil & Hardware", "cat_pt": "Brasil e Hardware", "era": "1989–1998",
        "brazil_track": True,
        "title_en": "Tec Toy and the Master System Empire in Brazil",
        "title_pt": "Tec Toy e o Império do Master System no Brasil",
        "hook_en": "While Sega moved on in Japan and North America, Tec Toy translated RPGs into Portuguese, localized Wonder Boy into Turma da Mônica, and kept 8-bit alive for over a decade.",
        "hook_pt": "Enquanto a Sega seguia adiante lá fora, a Tec Toy traduziu RPGs para o português, transformou Wonder Boy em Turma da Mônica e manteve os 8 bits vivos por mais de uma década.",
        "body_pt": (
            "UM IMPÉRIO IMPROBÁVEL NO HEMISFÉRIO SUL||"
            "Enquanto nos Estados Unidos e no Japão o Master System enfrentava o domínio quase absoluto do Nintendinho da Nintendo, no Brasil aconteceu o fenômeno inverso. "
            "Em setembro de 1989, a jovem fabricante brasileira Tec Toy — que havia começado poucos anos antes produzindo brinquedos eletrônicos como a pistola Zillion — lançou oficialmente o Master System no país com licença plena da Sega. "
            "A combinação de marketing criativo na TV aberta, assistência técnica nacional, distribuição em grandes lojas de departamento e preço competitivo transformou o console de 8 bits da Sega em um gigante cultural brasileiro.||"
            "PHANTASY STAR EM PORTUGUÊS: UM MARCO DE 1991||"
            "Em uma época em que quase ninguém traduzia videogames para o português, a Tec Toy tomou uma decisão ousada: localizar por completo Phantasy Star, o ambicioso RPG espacial de 4 megabits da Sega. "
            "A equipe brasileira precisou lidar com limitações severas de memória ROM, reescrever diálogos inteiros para caber nas caixas de texto originais e adaptar termos de ficção científica sem perder o charme épico da jornada de Alis Landale. "
            "Lançado em 1991, Phantasy Star em português foi a porta de entrada de milhares de brasileiros no gênero RPG — uma façanha técnica e editorial que pouquíssimas distribuidoras no mundo ousaram fazer na era 8 bits.||"
            "MÔNICA, CHAVES, SAPO XULÉ E A REENGENHARIA CRIATIVA||"
            "A Tec Toy não se limitou a traduzir manuais e caixas: ela montou uma equipe própria de engenharia reversa e pixel art para adaptar jogos inteiros à cultura brasileira com autorização oficial da Sega. "
            "Wonder Boy in Monster Land virou Mônica no Castelo do Dragão, com a protagonista de Maurício de Sousa brandindo seu inseparável Sansão no lugar da espada medieval. "
            "Wonder Boy III: The Dragon's Trap tornou-se Turma da Mônica em O Resgate; Psycho Fox ganhou vida como Sapo Xulé vs. Os Invasores do Brejo; e Teddy Boy transformou-se em Geraldinho. "
            "Mais tarde, a equipe brasileira chegaria ao ponto de desenvolver do zero conversões quase milagrosas para o Master System, incluindo Street Fighter II' e adaptações de sucessos dos anos 90 como Sítio do Picapau Amarelo e Castelo Rá-Tim-Bum.||"
            "ALEX KIDD NA MEMÓRIA E A LONGEVIDADE RECORDE||"
            "A partir do Master System II e do icônico Master System III Compact, a Tec Toy passou a incluir Alex Kidd in Miracle World — e depois Sonic the Hedgehog — gravados diretamente na memória interna do aparelho. "
            "Bastava ligar o console sem nenhum cartucho encaixado para mergulhar nas fases coloridas de Alex Kidd e nos duelos tensos de Jankenpon (pedra, papel e tesoura). "
            "Esse detalhe aparentemente simples garantiu que toda criança com o aparelho já começasse jogando um clássico imediato, além de estender a vida comercial do Master System no Brasil por décadas, superando qualquer outro mercado do planeta.||"
            "HOTLINE, CLUBE SEGA E PROXIMIDADE COM O JOGADOR||"
            "Outro segredo do império Tec Toy foi tratar o jogador como parte de uma comunidade. A empresa criou o Clube Sega, enviava boletins impressos com dicas e mantinha uma linha telefônica — o famoso Hotline Tec Toy — onde especialistas atendiam ligações de crianças desesperadas tentando passar de uma masmorra em Phantasy Star ou descobrir um segredo em Sonic. "
            "Ao olhar para o acervo de Master System hoje, não vemos apenas um console japonês de 1985: vemos a prova de como localização corajosa e carinho editorial criam uma história única no mundo."
        ),
        "body_en": (
            "AN UNLIKELY SOUTHERN HEMISPHERE EMPIRE||"
            "While Sega's Master System struggled against Nintendo's overwhelming dominance in North America and Japan, Brazil experienced the exact opposite. "
            "In September 1989, young Brazilian manufacturer Tec Toy—which had launched with electronic toys like the Zillion laser tag pistol—officially released the Master System under full Sega license. "
            "Smart television advertising, nationwide warranty service, retail reach, and local assembly turned Sega's 8-bit machine into a Brazilian cultural juggernaut.||"
            "PHANTASY STAR IN PORTUGUESE: A 1991 LANDMARK||"
            "At a time when virtually no console game received official Portuguese localization, Tec Toy took an extraordinary gamble: translating Sega's sprawling 4-megabit sci-fi RPG Phantasy Star in full. "
            "Brazilian engineers had to work inside tight ROM constraints, fitting Portuguese phrasing into rigid dialogue windows without losing the wonder of Alis Landale's quest across the Algo Star System. "
            "Released in 1991, Portuguese Phantasy Star introduced thousands of Brazilian players to console RPGs—an editorial triumph rarely matched anywhere in the 8-bit era.||"
            "TURMA DA MÔNICA AND CREATIVE RE-ENGINEERING||"
            "Tec Toy went far beyond translating boxes and manuals: it built an internal team of programmers and pixel artists who officially adapted Japanese games into Brazilian icons. "
            "Wonder Boy in Monster Land became Mônica no Castelo do Dragão, replacing the sword with Mônica's stuffed rabbit Sansão; Wonder Boy III became Turma da Mônica em O Resgate; Psycho Fox became Sapo Xulé. "
            "Eventually, the Brazilian studio even engineered remarkable late-era Master System releases from scratch, including an official 8-bit Street Fighter II' and licensed Brazilian TV tie-ins like Castelo Rá-Tim-Bum.||"
            "ALEX KIDD BUILT IN AND RECORD LONGEVITY||"
            "With the Master System II and III Compact, Tec Toy embedded Alex Kidd in Miracle World—and later Sonic the Hedgehog—straight into internal ROM. "
            "Powering on the console without a cartridge launched an instant adventure filled with punchable blocks and nerve-wracking rock-paper-scissors boss battles. "
            "That generous touch helped the Master System remain in production and living rooms in Brazil far longer than anywhere else on Earth.||"
            "HOTLINE, CLUBE SEGA, AND PLAYER COMMUNITY||"
            "Tec Toy also pioneered player community support through Clube Sega newsletters and the famous Tec Toy Hotline—a real telephone service staffed by experts who helped stuck kids navigate Phantasy Star dungeons or find hidden rings in Sonic. "
            "Exploring the Master System library today is not merely visiting 1985 Japan; it is revisiting one of gaming's most imaginative localization stories."
        ),
        "sources": "Arquivo Editorial Tec Toy (1989–1998) · Entrevistas históricas de Stefano Arnhold · Sega Retro",
        "games": ["SMS:Phantasy Star", "SMS:Alex Kidd in Miracle World", "SMS:Sonic the Hedgehog", "SMS:Wonder Boy in Monster Land", "SMS:Wonder Boy III", "SMS:Castle of Illusion"],
        "related": ["ex_locadoras_brasil", "ex_16bit_wars", "ex_romhacking_br"]
    },
    {
        "id": "ex_nes_rebirth",
        "cat_en": "Hardware & History", "cat_pt": "Hardware e História", "era": "1983–1991",
        "brazil_track": False,
        "title_en": "8-Bit Rebirth: How the NES Rebuilt Video Games",
        "title_pt": "Renascimento 8-Bit: Como o Nintendinho Reconstruiu os Videogames",
        "hook_en": "After the 1983 crash nearly ended home consoles in North America, Nintendo's 8-bit pioneer invented modern level design, battery saves, and franchises that still define gaming.",
        "hook_pt": "Após a crise de 1983 quase extinguir os consoles domésticos no Ocidente, o 8 bits da Nintendo inventou o design moderno de fases, o save por bateria e franquias eternas.",
        "body_pt": (
            "DAS CINZAS DA CRISE DE 1983||"
            "No final de 1983, a indústria norte-americana de videogames parecia à beira da extinção. Prateleiras lotadas de clones mal acabados e cartuchos apressados derrubaram a confiança das lojas e das famílias, a ponto de executivos declararem que os consoles domésticos haviam sido uma moda passageira. "
            "Enquanto isso, no Japão, o engenheiro Masayuki Uemura havia projetado para a Nintendo o Family Computer (Famicom), lançado em julho de 1983 com uma missão clara: entregar gráficos suaves de fliperama por menos de 15 mil ienes. "
            "Quando a Nintendo decidiu cruzar o Pacífico em 1985, redesenhou o aparelho para parecer um videocassete futurista — o Nintendo Entertainment System (NES) — e criou o Selo Oficial de Qualidade para reconquistar a confiança dos varejistas.||"
            "WORLD 1-1: A AULA SILENCIOSA DE DESIGN||"
            "Mais do que hardware, o renascimento veio do design de software. Super Mario Bros. (1985), dirigido por Shigeru Miyamoto e Takashi Tezuka, substituiu telas estáticas de pontuação por mundos contínuos com rolagem suave, física de aceleração e segredos escondidos em blocos invisíveis. "
            "A primeira fase, World 1-1, é estudada até hoje em universidades como obra-prima de ensino sem palavras: em menos de dez segundos, sem nenhum tutorial escrito, o jogador descobre o pulo, o inimigo Goomba, o bloco de interrogação e o cogumelo que faz Mario crescer.||"
            "BATERIA NO CARTUCHO E MUNDOS ABERTOS||"
            "Em 1986, The Legend of Zelda trouxe outra revolução silenciosa: uma pequena bateria de lítio soldada dentro do cartucho dourado. "
            "Pela primeira vez nos consoles ocidentais, um jogo não precisava acabar quando a TV era desligada — o jogador podia explorar Hyrule por semanas, desenhar mapas no papel e retomar exatamente de onde parou. "
            "Logo depois, Metroid introduziu exploração não linear e suspense de ficção científica, enquanto Castlevania, Mega Man, Contra e Final Fantasy fundaram as gramáticas de ação, plataforma e RPG que continuam vivas quarenta anos depois.||"
            "ENGENHARIA DENTRO DO CARTUCHO: OS CHIPS MAPPERS||"
            "O NES original tinha apenas 2 KB de RAM principal e memória de vídeo minúscula. Como foi possível passar dos cenários simples de 1985 para o espetáculo visual de Super Mario Bros. 3 (1988) e Kirby's Adventure (1993) no mesmo aparelho? "
            "A resposta estava dentro dos próprios cartuchos: chips controladores chamados Mappers (como o MMC1, MMC3 e o lendário VRC6 da Konami). "
            "Esses circuitos expandiam a memória endereçável, permitiam troca instantânea de bancos de sprites durante a varredura da TV, criavam divisões de tela sem piscar e até adicionavam canais extras de som no Famicom japonês.||"
            "O CLONE BRASILEIRO: PHANTOM SYSTEM, TOP GAME E TURBO GAME||"
            "No Brasil, antes da chegada oficial da Playtronic em 1993, o Nintendinho conquistou o país por meio de consoles compatíveis marcantes — como o Phantom System da Gradiente (com visual inspirado no Atari 7800 e controle estilo Mega Drive), o Top Game da CCE (com entrada dupla para cartuchos de 60 e 72 pinos) e o Dynavision. "
            "Independentemente do nome impresso na carcaça, foi essa geração de 8 bits que estabeleceu o vocabulário universal dos videogames modernos."
        ),
        "body_en": (
            "FROM THE ASHES OF THE 1983 CRASH||"
            "By late 1983, North American console gaming looked finished. A flood of rushed cartridges shattered retail confidence until many analysts dismissed video games as a passing fad. "
            "Meanwhile in Japan, engineer Masayuki Uemura had built Nintendo's Family Computer (Famicom), launched in July 1983 to bring smooth arcade action into living rooms affordably. "
            "To win back skeptical American retailers in 1985, Nintendo redesigned the machine like a sleek VCR—the Nintendo Entertainment System—paired with its Official Seal of Quality.||"
            "WORLD 1-1: THE SILENT DESIGN MASTERCLASS||"
            "Software sealed the triumph. Super Mario Bros. (1985), led by Shigeru Miyamoto and Takashi Tezuka, replaced single-screen score chasers with scrolling worlds, nuanced momentum physics, and hidden secrets. "
            "World 1-1 remains studied in design schools today: within ten seconds and without a single word of tutorial text, players intuitively learn jumping, enemy stomping, question blocks, and the power-up mushroom.||"
            "BATTERY SAVES AND PERSISTENT WORLDS||"
            "The Legend of Zelda (1986) introduced another quiet breakthrough: a tiny lithium battery inside its gold cartridge. "
            "Console games no longer had to end when the television powered off; players could explore Hyrule for weeks, sketch dungeon maps on paper, and resume their quest anytime. "
            "Soon Metroid, Castlevania, Mega Man, Contra, and Final Fantasy established genres and creative templates still thriving four decades later.||"
            "CARTRIDGE MAPPERS: EXTENDING 8-BIT MAGIC||"
            "The base NES carried just 2 KB of main RAM. How did it evolve from 1985's clean tiles to the lush spectacle of Super Mario Bros. 3 and Kirby's Adventure on the exact same console? "
            "Memory Management Controllers—Mappers like MMC1 and MMC3—lived inside the cartridges themselves, dynamically bank-switching graphics mid-frame, enabling crisp split-screen status bars, and unlocking worlds far larger than the console's original designers ever imagined.||"
            "THE GLOBAL AND BRAZILIAN 8-BIT WAVE||"
            "Before official Nintendo distribution reached Brazil in 1993, clever compatible systems like Gradiente's Phantom System and CCE's dual-slot Top Game brought the 8-bit canon into millions of homes—cementing the NES era as the foundational grammar of modern play."
        ),
        "sources": "Nintendo Hardware History · Entrevistas Iwata Asks · Arquivo NES/Famicom",
        "games": ["nes:Super Mario Bros.", "nes:Super Mario Bros. 3", "nes:The Legend of Zelda", "nes:Mega Man 2", "nes:Castlevania", "nes:Contra", "nes:Metroid"],
        "related": ["ex_mario_evolution", "ex_zelda_evolution", "ex_platformer_craft"]
    },
    {
        "id": "ex_fighting_evolution",
        "cat_en": "Genre History", "cat_pt": "História de Gêneros", "era": "1987–2001",
        "brazil_track": False,
        "title_en": "Quarter-Circle Forward: The Evolution of 2D Fighting Games",
        "title_pt": "Meia-Lua para Frente: A Evolução dos Jogos de Luta 2D",
        "hook_en": "How an accidental animation cancel in Street Fighter II invented combos, sparked arcade rivalries worldwide, and evolved into SNK, Midway, and Capcom's golden decade.",
        "hook_pt": "Como um bug de cancelamento em Street Fighter II inventou o combo, acendeu rivalidades mundiais nos fliperamas e gerou a década de ouro de Capcom, SNK e Midway.",
        "body_pt": (
            "O BUG QUE INVENTOU O COMBO||"
            "Antes de 1991, jogos de luta como Karate Champ, Yie Ar Kung-Fu e o primeiro Street Fighter (1987) eram duelos rígidos, com comandos temperamentais e pouca fluidez. "
            "Tudo mudou quando Akira Nishitani e Akira Yasuda construíram Street Fighter II: The World Warrior na placa CPS-1 da Capcom. "
            "Durante os testes de balanceamento, o produtor Noritaka Funamizu percebeu algo inesperado: se o jogador executasse um golpe especial durante os quadros exatos de impacto de um soco normal, a animação anterior era cancelada e o segundo golpe conectava sem defesa possível. "
            "A equipe achou difícil demais para jogadores comuns e decidiu deixar no código. Nasceu assim o combo — a mecânica que transformaria lutas digitais em uma arte marcial de precisão e ritmo.||"
            "SEIS BOTÕES, LEITURA MENTAL E A GRAMÁTICA DO DUELO||"
            "Street Fighter II não venceu apenas pela beleza dos sprites gigantes; ele definiu um vocabulário completo: ataques fracos, médios e fortes; arremessos para punir quem só defende; projéteis para controlar espaço; golpes antiaéreos como o Shoryuken; e personagens de nacionalidades e estilos radicalmente distintos. "
            "No Brasil, a presença de Blanka — o lutador verde da Amazônia que gerou infinitas conversas nos botecos e fliperamas — aproximou o jogo ainda mais do público local, onde filas de fichas na borda do monitor decidiam quem desafiaria o campeão da máquina.||"
            "A CONVERSÃO DE 1992 E A GUERRA DOS CONTROLES||"
            "Trazer Street Fighter II dos fliperamas para casa virou o evento mais aguardado de 1992. O cartucho de 16 megabits no Super Nintendo foi um triunfo técnico que vendeu mais de seis milhões de cópias e consolidou os seis botões do controle da Nintendo como padrão natural para luta. "
            "A Sega respondeu no ano seguinte com Street Fighter II': Special Champion Edition acompanhado do lendário controle de 6 botões do Mega Drive — até hoje considerado por muitos veteranos o melhor direcional em cruz circular já feito para soltar meias-luas e pilões giratórios.||"
            "MORTAL KOMBAT, SNK E A EXPLOSÃO CRIATIVA||"
            "O sucesso estrondoso abriu espaço para filosofias rivais brilhantes. Em Chicago, Ed Boon e John Tobias digitalizaram atores reais e criaram Mortal Kombat (1992), trazendo mitologia sombria, botões dedicados de defesa e os controversos Fatalities que levaram à criação da classificação etária ESRB. "
            "No Japão, a SNK respondeu no poderoso hardware Neo Geo com Fatal Fury, Samurai Shodown e The King of Fighters, apostando em equipes de três lutadores, esquivas, barras de especial e uma estética estilosa que dominou os fliperamas brasileiros nos anos 90.||"
            "PARRIES, CORRENTES E O LEGADO PORTÁTIL||"
            "No fim da década, a evolução atingiu níveis quase musicais: Darkstalkers acelerou os combos em cadeia, Killer Instinct transformou sequências em espetáculo rítmico e o Neo Geo Pocket Color provou em 1999 — com SNK vs. Capcom: The Match of the Millennium — que profundidade competitiva de fliperama cabia inteira no bolso graças ao seu direcional com micro-switches clicáveis."
        ),
        "body_en": (
            "THE ACCIDENT THAT INVENTED THE COMBO||"
            "Before 1991, fighting games like Karate Champ and the original Street Fighter (1987) felt stiff and unpredictable. "
            "Everything changed when Akira Nishitani and Akira Yasuda crafted Street Fighter II: The World Warrior on Capcom's CPS-1 arcade board. "
            "During testing, producer Noritaka Funamizu noticed a quirk: inputting a special move during the exact hit-stop frames of a normal strike canceled recovery and linked both hits unavoidably. "
            "Assuming few players would ever master the timing, the team left it in—accidentally inventing the combo and turning 2D fighters into an expressive martial art of rhythm and execution.||"
            "SIX BUTTONS AND THE GRAMMAR OF MIND GAMES||"
            "Street Fighter II established the entire language of modern fighting games: light, medium, and heavy normals; throws that beat turtles; fireballs controlling space; anti-air Shoryukens; and wildly distinct international archetypes. "
            "Around the world—and fiercely in Brazil, where Amazonian wildman Blanka became a neighborhood celebrity—quarters lined up along arcade bezels as challengers waited to dethrone the reigning local master.||"
            "HOME PORTS AND THE SIX-BUTTON REVOLUTION||"
            "Bringing Street Fighter II home in 1992 became a cultural earthquake. Capcom's 16-megabit SNES cartridge sold over six million copies and proved Nintendo's six-button layout was arcade-ready. "
            "Sega fired back with Special Champion Edition and the Mega Drive 6-button pad—whose floating circular D-pad remains revered by competitive players decades later.||"
            "MORTAL KOMBAT, SNK, AND RIVAL PHILOSOPHIES||"
            "Competitors pushed the genre in bold directions. Midway's Ed Boon and John Tobias digitized live actors for Mortal Kombat (1992), unleashing dark martial mysticism and Fatalities that prompted the creation of the ESRB ratings board. "
            "Meanwhile, SNK's Neo Geo delivered Fatal Fury, Samurai Shodown, and The King of Fighters—introducing 3-on-3 team battles, dramatic supers, and razor-sharp character design beloved across Latin American arcades.||"
            "POCKET PERFECTION AND TIMELESS DEPTH||"
            "By decade's end, chains, air dashes, and even handheld masterpieces like SNK vs. Capcom: The Match of the Millennium on Neo Geo Pocket Color proved that pure 2D fighting depth never ages."
        ),
        "sources": "Capcom Arcade Archives · Entrevistas Noritaka Funamizu & Akira Nishitani · História SNK/Midway",
        "games": ["snes:Street Fighter II", "sega:Mortal Kombat II", "snes:Killer Instinct", "sega:Fatal Fury", "ngpc:SNK vs. Capcom", "snes:Super Street Fighter II"],
        "related": ["ex_arcade_to_home", "ex_16bit_wars", "ex_beatemups"]
    },
    {
        "id": "ex_metroidvania",
        "cat_en": "Design & Craft", "cat_pt": "Design e Arte", "era": "1986–2003",
        "brazil_track": False,
        "title_en": "The Birth of Metroidvania: Worlds That Grow With You",
        "title_pt": "O Nascimento do Metroidvania: Mundos que Crescem com Você",
        "hook_en": "From the lonely tunnels of Zebes in 1986 to Super Metroid's silent mastery and Aria of Sorrow's castle of souls: how interconnected maps changed adventure design forever.",
        "hook_pt": "Dos túneis solitários de Zebes em 1986 à maestria silenciosa de Super Metroid e ao castelo de almas de Aria of Sorrow: como mapas interligados mudaram a exploração para sempre.",
        "body_pt": (
            "QUEBRANDO A LINHA RETA DA ESQUERDA PARA A DIREITA||"
            "Em 1986, a regra quase universal dos jogos de ação era simples: correr da esquerda para a direita até encontrar a bandeira ou o chefe da fase. "
            "Metroid, criado pela equipe R&D1 da Nintendo liderada por Gunpei Yokoi e dirigido por Yoshio Sakamoto, quebrou essa convenção já na primeira tela. "
            "O jogador nascia em uma caverna silenciosa e, se seguisse para a esquerda em vez da direita, encontrava o primeiro segredo — a Morph Ball, que permitia se enrolar em esfera e entrar em túneis impossíveis. "
            "A mensagem era revolucionária: neste mundo, sua curiosidade é a verdadeira chave.||"
            "SUPER METROID: A OBRA-PRIMA SEM PALAVRAS||"
            "Oito anos depois, em 1994, Super Metroid no Super Nintendo refinou essa fórmula até quase a perfeição absoluta. "
            "Sem longas caixas de diálogo, o jogo conta toda a sua história por meio de cenários, som ambiente e comportamento das criaturas — desde o laboratório silencioso em Ceres até as pequenas criaturas Etecoons e Dachoras que ensinam, apenas demonstrando na tela, técnicas avançadas como o Wall Jump e o Shinespark. "
            "O mapa automático acessível a qualquer instante eliminou a frustração de se perder no labirinto, mantendo intacta a sensação de descoberta solitária em um planeta alienígena vivo.||"
            "DRÁCULA ENCONTRA O RPG: A REVOLUÇÃO DE CASTLEVANIA||"
            "Enquanto Metroid representava a pureza da exploração por habilidades, a série Castlevania da Konami seguia um caminho clássico de fases lineares — com a exceção visionária de Castlevania II: Simon's Quest (1987). "
            "Em 1997, Symphony of the Night uniu o mapa interconectado ao estilo Metroid com níveis de experiência, equipamentos, armas secretas e magias de RPG. "
            "Nascia o termo 'Metroidvania', unindo duas escolas japonesas em um dos subgêneros mais duradouros e amados de toda a história dos videogames.||"
            "A ERA DE OURO PORTÁTIL NO GAME BOY ADVANCE||"
            "Foi no Game Boy Advance, entre 2001 e 2004, que o gênero atingiu uma densidade criativa impressionante. "
            "A Nintendo lançou Metroid Fusion (2002), transformando o espaço em tensão claustrofóbica com a perseguição implacável do parasita SA-X, e Metroid: Zero Mission (2004), reimaginando o clássico de 1986 com fluidez relâmpago. "
            "Do outro lado, Koji Igarashi entregou uma trilogia inesquecível de Castlevania no GBA, culminando em Aria of Sorrow (2003), cujo sistema Tactical Soul permitia absorver a alma de praticamente qualquer inimigo do castelo para ganhar novas habilidades.||"
            "POR QUE ESSA FÓRMULA NUNCA ENVELHECE||"
            "O segredo psicológico do Metroidvania é o ciclo de promessa e recompensa: você vê uma porta selada ou uma plataforma alta demais na primeira hora de jogo, grava aquilo na memória e, horas depois, volta com o salto duplo ou o raio congelante para destrancar um caminho totalmente novo. "
            "O mapa não muda de tamanho — mas muda de significado conforme você evolui."
        ),
        "body_en": (
            "BREAKING THE LEFT-TO-RIGHT RULE||"
            "In 1986, side-scrolling action followed one sacred law: run right until the flag or boss appears. "
            "Metroid, developed by Nintendo R&D1 under Gunpei Yokoi and directed by Yoshio Sakamoto, subverted that instinct on screen one: walking left instead of right led straight to the Morph Ball, letting Samus curl into impossible tunnels. "
            "Its lesson was radical: curiosity itself is the key.||"
            "SUPER METROID: SILENT STORYTELLING PERFECTED||"
            "Eight years later, Super Metroid (1994) refined that vision into a timeless masterpiece. "
            "Without walls of text, it communicates mood and mechanics purely through atmosphere, sound design, and creature behavior—even letting friendly aliens demonstrate advanced Wall Jumps and Shinesparks silently on screen. "
            "Adding an instant auto-map eliminated tedium while preserving the haunting thrill of charting an alien world alone.||"
            "DRACULA MEETS RPG PROGRESSION||"
            "Castlevania had mostly excelled at strict stage-by-stage action until 1997's Symphony of the Night fused Metroid's interconnected castle architecture with RPG leveling, loot, and spells—giving birth to the 'Metroidvania' name.||"
            "THE GAME BOY ADVANCE GOLDEN ERA||"
            "Between 2001 and 2004, the Game Boy Advance became Metroidvania paradise. "
            "Nintendo delivered Metroid Fusion's nerve-wracking SA-X horror and Zero Mission's blistering fluidity, while Koji Igarashi's team crowned a GBA Castlevania trilogy with Aria of Sorrow (2003), where nearly every monster in Dracula's castle could grant its soul as a usable power.||"
            "WHY THE LOOP NEVER AGES||"
            "Metroidvania design thrives on memory and empowerment: spotting an unreachable ledge in hour one and returning hours later with a new movement tool turns every familiar corridor into a brand-new revelation."
        ),
        "sources": "Entrevistas Yoshio Sakamoto & Koji Igarashi · Análise de Design Metroid / Castlevania",
        "games": ["snes:Super Metroid", "gba:Metroid Fusion", "gba:Metroid - Zero Mission", "gba:Castlevania - Aria of Sorrow", "nes:Metroid", "gba:Castlevania - Harmony of Dissonance"],
        "related": ["ex_portable_adventures", "ex_horror_atmosphere", "ex_nes_rebirth"]
    },
    {
        "id": "ex_spc700_audio",
        "cat_en": "Audio & Engineering", "cat_pt": "Áudio e Engenharia", "era": "1990–1996",
        "brazil_track": False,
        "title_en": "The Sony SPC700: Symphonies Built Inside Just 64 KB",
        "title_pt": "O Chip SPC700: Sinfonias Construídas em Apenas 64 KB",
        "hook_en": "Designed in secret by Ken Kutaragi at Sony before the PlayStation existed, the SNES audio chip squeezed choirs, strings, and full orchestras into less memory than a tiny icon.",
        "hook_pt": "Projetado em segredo por Ken Kutaragi na Sony antes mesmo do PlayStation existir, o chip de som do SNES espremeu corais, cordas e orquestras em menos memória que um ícone atual.",
        "body_pt": (
            "O PROJETO SECRETO DE KEN KUTARAGI||"
            "Pouca gente sabia, ao ouvir o piano cristalino de Final Fantasy VI ou os corais etéreos de Chrono Trigger, que o coração musical do Super Nintendo havia sido criado quase em segredo pelo futuro 'pai do PlayStation'. "
            "No fim dos anos 1980, o engenheiro Ken Kutaragi ficou fascinado pelo potencial dos consoles domésticos e, sem aprovação inicial da alta cúpula da Sony, fechou parceria com a Nintendo para projetar um subsistema de áudio completamente independente: o processador Sony SPC700 aliado ao DSP de 8 canais. "
            "Quando a diretoria da Sony descobriu o acordo, quase demitiu Kutaragi — até o presidente Norio Ohga apoiar a aposta que acabaria mudando a história das duas empresas.||"
            "O MILAGRE DOS 64 KILOBYTES||"
            "Ao contrário de chips sintetizadores puros que geravam ondas quadradas ou FM, o SPC700 reproduzia amostras reais de instrumentos (samples), comprimidas em um formato inteligente chamado BRR (Bit Rate Reduction), que reduzia o áudio em quase 3,5 vezes. "
            "O detalhe assombroso era o limite total de memória: toda a música, todos os instrumentos, os efeitos sonoros da tela e o eco de reverberação precisavam caber juntos dentro de míseros 64 KB de RAM de áudio. "
            "Para comparação, uma única foto simples de celular hoje ocupa cinquenta vezes mais espaço do que a orquestra inteira de uma fase de Donkey Kong Country.||"
            "ECOS, INTERPOLAÇÃO E A MAGIA DO SOM QUENTE||"
            "Para esconder o tamanho minúsculo dos samples, o DSP da Sony aplicava interpolação gaussiana e possuía um filtro FIR programável de eco em hardware. "
            "Isso explicava aquele som inconfundível, aveludado e reverberante do Super Nintendo: uma única nota de flauta ou harpa de poucos milissegundos ganhava profundidade de catedral nas mãos certas. "
            "David Wise, na Rare, levou o chip ao limite em Aquatic Ambiance de Donkey Kong Country (1994), passando semanas desenhando ondas sintéticas à mão em hexadecimal para criar texturas aquáticas que soavam impossíveis em um cartucho de 16 bits.||"
            "ÓPERAS, CORAIS E COMPOSITORES NO LIMITE||"
            "Em Final Fantasy VI (1994), Nobuo Uematsu encenou uma cena inteira de ópera — Aria di Mezzo Carattere — usando amostras vocais sintetizadas que emocionaram milhões de jogadores mesmo sem voz gravada em CD. "
            "Em Chrono Trigger (1995), o estreante Yasunori Mitsuda trabalhou noites viradas no escritório da Square até cair doente para esculpir temas como Corridors of Time e Frog's Theme, aproveitando cada byte restante dos 64 KB com percussão étnica, baixos quentes e harmonias cristalinas.||"
            "POR QUE AINDA EMOCIONA TRINTA ANOS DEPOIS||"
            "Limitações extremas forçam decisões artísticas memoráveis. Como não podiam despejar gravações prontas de estúdio, os compositores do SNES precisavam escrever melodias fortes, arranjos enxutos e timbres cheios de personalidade. "
            "Cada vez que o SPC700 ecoa no fone de ouvido, ouvimos o ponto exato em que a engenharia de silício virou emoção pura."
        ),
        "body_en": (
            "KEN KUTARAGI'S SECRET PROJECT||"
            "Few players hearing Final Fantasy VI's shimmering strings or Chrono Trigger's soaring melodies realized the SNES audio brain was designed in secret by the future father of the PlayStation. "
            "In the late 1980s, Sony engineer Ken Kutaragi quietly partnered with Nintendo to create a self-contained audio co-processor: the Sony SPC700 paired with an 8-channel DSP. "
            "Sony executives initially threatened to fire him upon finding out—until president Norio Ohga backed the deal that reshaped both companies forever.||"
            "THE 64-KILOBYTE MIRACLE||"
            "Rather than generating pure square waves or FM tones, the SPC700 played back real sampled instruments compressed through Bit Rate Reduction (BRR). "
            "The astonishing catch: every instrument sample, music sequence, gameplay sound effect, and echo buffer had to fit simultaneously inside just 64 KB of audio RAM—smaller than a single modern web thumbnail.||"
            "WARM ECHOES AND HARDWARE ALCHEMY||"
            "Sony's DSP smoothed tiny looped samples with Gaussian interpolation and a programmable hardware echo filter, giving SNES music its unmistakable warm, reverberant signature. "
            "At Rare, composer David Wise spent weeks crafting Donkey Kong Country's Aquatic Ambiance by hand-coding waveforms so watery pads could breathe inside a tiny memory footprint.||"
            "OPERAS AND SLEEPLESS NIGHTS||"
            "Nobuo Uematsu staged a full opera sequence in Final Fantasy VI using synthesized choral voices that moved millions, while young composer Yasunori Mitsuda famously worked himself to exhaustion crafting Chrono Trigger's unforgettable Corridors of Time and Zeal themes.||"
            "TIMELESS CRAFT BORN FROM CONSTRAINTS||"
            "Tight hardware budgets demanded razor-sharp melodies and inventive orchestration—explaining why 64 KB of 1990 silicon still sends chills down players' spines thirty years later."
        ),
        "sources": "Documentação Técnica Sony SPC700 · Entrevistas David Wise, Nobuo Uematsu & Yasunori Mitsuda",
        "games": ["snes:Chrono Trigger", "snes:Final Fantasy III", "snes:Donkey Kong Country", "snes:Donkey Kong Country 2", "snes:Super Castlevania IV", "snes:Super Metroid"],
        "related": ["ex_ym2612_synth", "ex_maestros_chiptune", "ex_jrpg_golden"]
    },
    {
        "id": "ex_jrpg_golden",
        "cat_en": "Genre History", "cat_pt": "História de Gêneros", "era": "1990–1996",
        "brazil_track": False,
        "title_en": "The Golden Age of 16-Bit JRPGs",
        "title_pt": "A Era de Ouro dos JRPGs de 16 Bits",
        "hook_en": "How Square, Enix, Sega, and Nintendo turned tiny pixel sprites into grand dramas of time travel, shattered worlds, and unforgettable companions.",
        "hook_pt": "Como Square, Enix, Sega e Nintendo transformaram pequenos sprites de pixel em dramas grandiosos de viagem no tempo, mundos partidos e companheiros inesquecíveis.",
        "body_pt": (
            "QUANDO O PIXEL APRENDEU A INTERPRETAR||"
            "Nos anos 8 bits, RPGs como Dragon Quest e o primeiro Final Fantasy eram aventuras épicas, mas seus personagens mal tinham expressões faciais ou falas individuais. "
            "Com a chegada dos 16 bits, a combinação de cores mais ricas, trilhas orquestradas e cartuchos de 24 a 32 megabits permitiu uma virada histórica: o RPG japonês deixou de ser apenas matemática de masmorras para se tornar cinema interativo. "
            "Um sprite de apenas 16 por 24 pixels agora ria, corava, balançava a cabeça em choque, cruzava os braços e transmitia saudade — provando que emoção não depende de fotorrealismo, mas de direção de cena e imaginação.||"
            "FINAL FANTASY VI E A CORAGEM DE DESTRUIR O MUNDO||"
            "Em 1994, Final Fantasy VI (lançado no Ocidente como Final Fantasy III) fez algo que parecia impensável nos videogames: dividiu a história em um elenco coral sem único protagonista absoluto e, na metade da campanha, deixou o vilão Kefka realmente vencer e destruir o mundo. "
            "A segunda metade do jogo abandonou o roteiro linear tradicional para colocar o jogador em um planeta arruinado, reunindo amigos perdidos e decidindo se ainda valia a pena lutar. "
            "Cenas como a ópera de Celes, a marcha dos Magitek na neve e o drama de Terra elevaram a narrativa dos videogames a um novo patamar adulto.||"
            "O 'DREAM TEAM' DE CHRONO TRIGGER||"
            "Um ano depois, em 1995, aconteceu uma colaboração histórica irrepetível: Hironobu Sakaguchi (criador de Final Fantasy), Yuji Horii (criador de Dragon Quest) e o lendário mangaká Akira Toriyama (criador de Dragon Ball) uniram forças na Square para dirigir Chrono Trigger. "
            "O jogo eliminou encontros aleatórios invisíveis, colocou os inimigos diretamente nos cenários, inventou ataques combinados em dupla e trio (Techs) e ofereceu mais de uma dúzia de finais diferentes ligados às escolhas do jogador através das eras — da Pré-História ao Reino flutuante de Zeal e ao futuro pós-apocalíptico de 2300 d.C.||"
            "ALÉM DA SQUARE: SEGA, QUINTET E EARTHBOUND||"
            "O brilho dos anos 90 não pertencia a um único estúdio. No Mega Drive, Phantasy Star IV (1993) encerrou a saga sci-fi da Sega com painéis de quadrinhos estilo mangá durante as cenas e um sistema veloz de macros de batalha. "
            "No Super Nintendo, Secret of Mana misturou ação em tempo real com modo cooperativo para até três jogadores; Terranigma e Illusion of Gaia trouxeram filosofia melancólica; EarthBound (Mother 2) subverteu tudo ao trocar espadas medievais por tacos de beisebol, humor afiado e subúrbios modernos; e Super Mario RPG provou que até o mascote da Nintendo brilhava em batalhas por turnos com timing interativo.||"
            "POR QUE ESSES MUNDOS RESISTEM AO TEMPO||"
            "Ao contrário de jogos 3D iniciais que envelheceram rápido, os JRPGs de 16 bits atingiram o ápice de uma linguagem artística madura. "
            "Seus ritmos ágeis — campanhas de 20 a 35 horas sem enchimento artificial — fazem deles uma delícia absoluta para jogar em um portátil como o R36HD, capítulo por capítulo, como um grande romance de bolso."
        ),
        "body_en": (
            "WHEN PIXELS LEARNED TO ACT||"
            "Eight-bit RPGs pioneered grand quests, yet characters remained mostly silent archetypes. "
            "Sixteen-bit hardware unlocked lush palettes, expressive animation, and soaring audio—allowing 16×24 pixel sprites to laugh, sigh, glare, and break hearts through staging and music alone.||"
            "FINAL FANTASY VI: THE COURAGE TO SHATTER THE WORLD||"
            "In 1994, Final Fantasy VI (released as Final Fantasy III in North America) dispensed with a single hero in favor of an ensemble cast—and dared to let its villain Kefka actually win halfway through. "
            "Its ruined second half opened into a freeform search for scattered companions, pairing unforgettable moments like the Opera House with a poignant meditation on hope.||"
            "CHRONO TRIGGER'S ONCE-IN-A-LIFETIME DREAM TEAM||"
            "In 1995, Final Fantasy creator Hironobu Sakaguchi, Dragon Quest creator Yuji Horii, and Dragon Ball artist Akira Toriyama joined forces on Chrono Trigger. "
            "Ditching invisible random battles for on-map encounters, dynamic dual and triple Techs, and over a dozen endings tied to time-traveling choices, it remains a masterclass in pacing with zero wasted filler.||"
            "BEYOND SQUARE: SEGA, EARTHBOUND, AND ACTION-RPGS||"
            "Greatness spanned every studio: Sega's Phantasy Star IV delivered comic-panel storytelling and crisp sci-fi finality on Mega Drive; Secret of Mana introduced lush three-player co-op action-RPG adventure; EarthBound traded medieval swords for baseball bats, satire, and heart; and Super Mario RPG married Nintendo charm with timed-hit combat.||"
            "BUILT FOR PORTABLE PLAY TODAY||"
            "Tightly paced at 20 to 35 hours and crafted at the summit of 2D pixel art, 16-bit JRPGs feel timeless—like carrying a shelf of beloved fantasy novels in your pocket."
        ),
        "sources": "Arquivo Editorial JRPG (1990–1996) · Entrevistas Sakaguchi, Horii, Kitase & Kodama",
        "games": ["snes:Chrono Trigger", "snes:Final Fantasy III", "sega:Phantasy Star IV", "snes:Secret of Mana", "snes:EarthBound", "snes:Super Mario RPG"],
        "related": ["ex_spc700_audio", "ex_romhacking_br", "ex_tactics_turn"]
    },
    {
        "id": "ex_portable_adventures",
        "cat_en": "Handheld History", "cat_pt": "História dos Portáteis", "era": "1989–2005",
        "brazil_track": False,
        "title_en": "Adventures in Your Pocket: From Monochrome Game Boy to GBA",
        "title_pt": "Aventuras no Bolso: Do Game Boy Monocromático ao GBA",
        "hook_en": "How four shades of olive green defeated flashier color rivals—and evolved into the Game Boy Advance, a 32-bit portable temple of sprite artistry.",
        "hook_pt": "Como quatro tons de verde-oliva venceram rivais coloridos mais potentes — e evoluíram até o Game Boy Advance, um templo portátil de 32 bits da pixel art.",
        "body_pt": (
            "QUATRO TONS DE VERDE CONTRA O MUNDO||"
            "Quando o Game Boy chegou em 1989 com sua tela monocromática esverdeada sem iluminação própria, críticos técnicos apostaram que ele seria atropelado pelos rivais coloridos e retroiluminados que vieram logo depois — o Atari Lynx (1989) e o Sega Game Gear (1990). "
            "Mas Gunpei Yokoi havia entendido uma verdade fundamental sobre portáteis: de nada adianta uma tela brilhante se seis pilhas AA morrem em três horas e o aparelho não cabe no bolso da jaqueta. "
            "O Game Boy custava menos, resistia a quedas brutais, rodava até trinta horas com quatro pilhas e vinha acompanhado do vício universal chamado Tetris.||"
            "DESENHANDO GRANDES MUNDOS EM TELAS PEQUENAS||"
            "A tela minúscula de 160×144 pixels forçou os estúdios a criar jogos sob medida para o ritmo portátil. "
            "Em vez de simples versões capadas de console de mesa, surgiram obras-primas pensadas para sessões curtas e telas nítidas: The Legend of Zelda: Link's Awakening (1993) começou como experimento de fim de semana e virou uma das histórias mais poéticas da série; Super Mario Land 2 e Wario Land reinventaram a plataforma com sprites enormes; e Kirby's Dream Land nasceu especificamente para ser legível e convidativo mesmo sem cores.||"
            "A COR NO BOLSO: GAME GEAR, GBC E NEO GEO POCKET COLOR||"
            "No lado da Sega, o Game Gear ofereceu um vislumbre colorido irresistível — praticamente um Master System portátil com paleta expandida para 4.096 cores, casa de joias exclusivas como Sonic Triple Trouble, Shinobi GG e Tails Adventure. "
            "Em 1998, o Game Boy Color deu vida colorida a clássicos como Zelda: Oracle of Ages/Seasons, Shantae e Pokémon Gold/Silver, enquanto a SNK surpreendeu colecionadores em 1999 com o Neo Geo Pocket Color, famoso por sua bateria de 40 horas e pelo melhor direcional portátil já fabricado.||"
            "GAME BOY ADVANCE: O SUPER NINTENDO DE 32 BITS NO BOLSO||"
            "Em 2001, o Game Boy Advance inaugurou uma era de ouro sem precedentes para a arte 2D. "
            "Equipado com um processador ARM7 de 32 bits, o GBA nasceu justamente quando os consoles de mesa abandonavam os sprites para abraçar o 3D — tornando o portátil o último grande refúgio de artistas veteranos da pixel art mundial. "
            "Golden Sun deslumbrou com invocações cinematográficas; Metroid Fusion, Zero Mission e Castlevania: Aria of Sorrow elevaram a ação; Fire Emblem e Advance Wars consagraram a tática; e The Legend of Zelda: The Minish Cap (feito em parceria com a Capcom) entregou algumas das animações 2D mais encantadoras já criadas.||"
            "O ESPÍRITO PORTÁTIL NO R36HD||"
            "Jogar hoje essa linhagem inteira em uma tela IPS nítida e iluminada resgata o sonho impossível de qualquer criança dos anos 90 — sem precisar procurar a luz do poste no banco de trás do carro para enxergar a tela."
        ),
        "body_en": (
            "FOUR SHADES OF OLIVE AGAINST THE WORLD||"
            "When the Game Boy launched in 1989 with a non-backlit monochrome screen, spec-sheet critics predicted defeat against vibrant color rivals like the Atari Lynx and Sega Game Gear. "
            "Gunpei Yokoi understood portable reality better: six AA batteries dying in three hours broke the magic of travel gaming. Affordable, nearly indestructible, running up to thirty hours on four AAs, and bundled with Tetris, the Game Boy conquered the globe.||"
            "GRAND WORLDS BUILT FOR TINY SCREENS||"
            "A 160×144 screen inspired ingenious bespoke design. The Legend of Zelda: Link's Awakening (1993) grew from an after-hours project into one of Nintendo's most poetic adventures, while Wario Land and Kirby's Dream Land thrived on bold, ultra-readable silhouettes.||"
            "COLOR RIVALS: GAME GEAR, GBC, AND NGPC||"
            "Sega's Game Gear offered a portable Master System packed with 4,096 colors and gems like GG Shinobi and Sonic Triple Trouble. "
            "Game Boy Color brought Zelda's Oracle duo and Pokémon Gold/Silver to life, while SNK's 1999 Neo Geo Pocket Color stunned purists with 40-hour battery life and a sublime clicky thumbstick.||"
            "GAME BOY ADVANCE: A 32-BIT SANCTUARY FOR 2D ART||"
            "Arriving in 2001 just as home consoles went fully 3D, the 32-bit ARM-powered GBA became the ultimate sanctuary for master sprite artists—birthing Golden Sun, Metroid Fusion, Castlevania: Aria of Sorrow, Advance Wars, Fire Emblem, and The Minish Cap.||"
            "THE PORTABLE DREAM FULFILLED||"
            "Experiencing this entire pocket lineage on a crisp backlit screen today fulfills every 1990s road-trip daydream—no passing streetlights required."
        ),
        "sources": "História Nintendo R&D1 · Arquivo Game Boy / Game Gear / GBA / NGPC",
        "games": ["gb:Link's Awakening", "gba:The Minish Cap", "gba:Golden Sun", "gba:Metroid Fusion", "gg:Sonic", "gb:Tetris"],
        "related": ["ex_gunpei_yokoi", "ex_pokemon_phenomenon", "ex_metroidvania"]
    },
    {
        "id": "ex_couch_coop",
        "cat_en": "Multiplayer & Culture", "cat_pt": "Multiplayer e Cultura", "era": "1987–1996",
        "brazil_track": True,
        "title_en": "Two Controllers, One TV: The Art of Couch Co-op",
        "title_pt": "Dois Controles, Uma TV: A Arte dos Jogos Cooperativos",
        "hook_en": "Before online voice chat existed, cooperative classics built real friendships shoulder to shoulder—through shared lives, friendly fire, and synchronized boss fights.",
        "hook_pt": "Antes de existir internet e headset, jogos cooperativos forjaram amizades ombro a ombro — entre vidas emprestadas, fogo amigo acidental e chefes derrotados em sincronia.",
        "body_pt": (
            "OMBRO A OMBRO NA FRENTE DA TV DE TUBO||"
            "Muito antes de servidores online e microfones, jogar acompanhado exigia dividir o mesmo sofá, o mesmo fio de controle e o mesmo espaço de tela. "
            "Essa proximidade física criava uma eletricidade impossível de replicar à distância: comemorar um chefe derrotado no último fio de energia, discutir quem pegou o frango assado do chão sem precisar e rir quando o amigo pulava no abismo levando a câmera junto.||"
            "A ESCOLA DA KONAMI: CONTRA, TARTARUGAS NINJA E SUNSET RIDERS||"
            "Nenhum estúdio entendeu melhor o caos cooperativo de sofá do que a Konami. "
            "Em Contra (1987) e Contra III: The Alien Wars (1992), dois jogadores avançavam por telões cheios de explosões sincronizando tiros cruzados e dividindo power-ups como o lendário Spread Gun. "
            "Em Teenage Mutant Ninja Turtles IV: Turtles in Time e Sunset Riders, a ação de fliperama virava festa imediata em casa — rápida de aprender em dez segundos, impossível de largar até ver os créditos subirem.||"
            "COOPERAÇÃO DE VERDADE: GOOF TROOP E KIRBY SUPER STAR||"
            "Alguns clássicos foram além de apenas colocar dois heróis batendo nos mesmos inimigos e construíram o design inteiro ao redor da interdependência. "
            "Goof Troop (1993), projetado por Shinji Mikami na Capcom anos antes de dirigir Resident Evil, transformou Pateta e Max em uma dupla que precisava passar chaves, empurrar blocos em conjunto e coordenar ganchos para abrir portas. "
            "Já Kirby Super Star trouxe a genialidade do 'Helper': o segundo jogador podia entrar a qualquer segundo controlando um aliado nascido do poder copiado por Kirby, sem pressão de telas de Game Over.||"
            "VIDAS EMPRESTADAS E A ETIQUETA DO CONTROLE 2||"
            "Todo irmão mais novo ou amigo visitante conhece o peso simbólico do Controle 2: jogar como Tails em Sonic the Hedgehog 2 (imortal e capaz de ajudar nos chefes sem estragar a fase), ser Luigi esperando a vez ou dividir o estoque de vidas em Streets of Rage 2 e Gunstar Heroes. "
            "Em Donkey Kong Country, a troca instantânea entre Donkey e Diddy permitia revezar estratégias mesmo com um único controle na mão, mantendo os dois jogadores ligados em cada pulo de barril.||"
            "NOITE A DOIS HOJE NO MINI-HDMI||"
            "Essa magia continua intacta décadas depois: basta ligar o portátil em uma TV com dois controles ou passar o aparelho adiante para redescobrir por que o multiplayer local continua sendo a forma mais calorosa de celebrar videogames."
        ),
        "body_en": (
            "SHOULDER TO SHOULDER AROUND THE CRT||"
            "Long before online lobbies and headsets, playing together meant sharing one couch, tangled cords, and one television screen—cheering last-pixel boss victories, debating who stole the floor chicken, and laughing when a mistimed jump dragged the camera off-screen.||"
            "THE KONAMI CO-OP SCHOOL||"
            "Few studios mastered couch chaos like Konami. Contra and Contra III turned living rooms into synchronized Spread-Gun fireworks, while Turtles in Time and Sunset Riders brought instant arcade party energy home—easy to grasp in ten seconds, thrilling all the way to the credits.||"
            "TRUE INTERDEPENDENCE: GOOF TROOP AND KIRBY||"
            "Some classics built their puzzles around teamwork itself. Capcom's Goof Troop (1993)—designed by a young Shinji Mikami years before Resident Evil—required Goofy and Max to trade keys and push blocks in sync. Kirby Super Star invented drop-in 'Helper' co-op, letting a friend join anytime stress-free.||"
            "THE SACRED ETIQUETTE OF PLAYER TWO||"
            "Every younger sibling remembers Player Two magic: flying alongside Sonic as invincible Tails in Sonic 2, combining weapon elements in Gunstar Heroes, or sharing continues across Streets of Rage 2's neon streets.||"
            "COUCH NIGHT LIVES ON||"
            "Decades later, plugging into a television with two pads instantly revives gaming's warmest tradition."
        ),
        "sources": "Arquivo Editorial Multiplayer Local · Entrevistas Shinji Mikami & Konami 90s",
        "games": ["snes:Goof Troop", "sega:Streets of Rage 2", "snes:Turtles in Time", "nes:Contra", "sega:Gunstar Heroes", "snes:Kirby Super Star"],
        "related": ["ex_locadoras_brasil", "ex_beatemups", "ex_arcade_racers"]
    },
    {
        "id": "ex_special_chips",
        "cat_en": "Hardware & Engineering", "cat_pt": "Hardware e Engenharia", "era": "1993–1996",
        "brazil_track": False,
        "title_en": "Magic Inside the Cartridge: Super FX, SA-1 & Enhancement Chips",
        "title_pt": "Magia no Cartucho: Super FX, SA-1 e Chips Especiais",
        "hook_en": "Because cartridge pins exposed the console's bus directly, engineers tucked extra CPUs, 3D accelerators, and decompression silicon straight inside the plastic shell.",
        "hook_pt": "Como os pinos do cartucho expunham o barramento do console, engenheiros colocaram CPUs extras, aceleradores 3D e descompressores diretamente dentro da fita plástica.",
        "body_pt": (
            "UM CONSOLE QUE EVOLUÍA A CADA CARTUCHO||"
            "Uma das vantagens mais fascinantes da era dos cartuchos sobre os CDs era a possibilidade de colocar hardware novo dentro de cada jogo. "
            "Enquanto um CD só armazena dados passivos, um cartucho se conecta eletricamente ao coração do console. "
            "No Super Nintendo — cujo processador principal Ricoh 5A22 rodava a modestos 3,58 MHz — a Nintendo e parceiras transformaram os pinos extras do cartucho em uma porta de expansão para coprocessadores que desafiaram os limites da geração 16 bits.||"
            "SUPER FX: POLÍGONOS EM 1993 COM STAR FOX||"
            "A jovem empresa britânica Argonaut Software, liderada por Jez San, impressionou a Nintendo ao mostrar gráficos 3D rodando no pequeno Game Boy. "
            "A Nintendo os contratou para projetar um chip RISC dedicado em silício: o Super FX (GSU-1), lançado em 1993 dentro do cartucho de Star Fox. "
            "Rodando a 10,5 MHz (e mais tarde 21 MHz na revisão Super FX 2), o chip calculava polígonos 3D sombreados em tempo real e enviava o resultado como quadros prontos para o SNES exibir. "
            "Em 1995, Super Mario World 2: Yoshi's Island usou o Super FX 2 de forma ainda mais criativa: em vez de polígonos frios, escalonava, girava e distorcia sprites artesanais de giz de cera com chefes gigantescos sem queda de quadros.||"
            "DSP-1, CX4 E O SEGREDO DE MEGA MAN X2/X3||"
            "Antes mesmo do Super FX, o chip matemático DSP-1 já havia potencializado o Mode 7 em Pilotwings e Super Mario Kart (1992), acelerando cálculos trigonométricos de perspectiva e divisão de tela para dois jogadores. "
            "A Capcom desenvolveu seu próprio chip de arame 3D e transparência, o CX4, presente em Mega Man X2 e X3 — responsável pelas explosões vetoriais em wireframe e chefes rotacionáveis que faziam o SNES parecer um fliperama avançado.||"
            "SA-1 E S-DD1: TURBINANDO O FIM DA GERAÇÃO||"
            "Em 1995 e 1996, quando o PlayStation e o Saturn já estavam nas lojas, o chip SA-1 colocou dentro do cartucho um segundo processador compatível com o SNES rodando a quase o triplo da velocidade (10,74 MHz), com memória rápida e descompressão integrada. "
            "Super Mario RPG e Kirby Super Star usaram o SA-1 para animações ricas e inteligência artificial veloz. "
            "Enquanto isso, o chip S-DD1 descomprimia gráficos em tempo real em Star Ocean e Street Fighter Alpha 2, espremendo 48 megabits de arte em um cartucho de 16 bits.||"
            "SVP NO MEGA DRIVE: VIRTUA RACING EM CASA||"
            "A Sega também fez mágica semelhante no Mega Drive com o chip SVP (Sega Virtua Processor) de 23 MHz dentro de Virtua Racing (1994), entregando corridas 3D poligonais suaves sem nenhum acessório acoplado — uma façanha cara demais para repetir, mas que entrou para a história como o cartucho mais ambicioso da Sega."
        ),
        "body_en": (
            "CONSOLES THAT EVOLVED INSIDE EVERY GAME||"
            "Unlike optical discs that hold only passive data, cartridges plugged directly into a console's electrical bus—allowing engineers to embed extra processors right inside the plastic shell. "
            "On the 3.58 MHz SNES, extra cartridge pins unlocked a golden era of custom enhancement silicon.||"
            "SUPER FX: 3D POLYGONS IN 1993||"
            "Britain's Argonaut Software partnered with Nintendo to build the RISC-based Super FX chip for Star Fox (1993), rendering shaded 3D polygons on 16-bit hardware. "
            "Two years later, Super FX 2 powered Yoshi's Island—using raw math not for cold 3D, but to rotate, squish, and scale hand-drawn storybook sprites and colossal bosses effortlessly.||"
            "DSP-1 AND CAPCOM'S CX4||"
            "Nintendo's DSP-1 math chip boosted Mode 7 perspective math in Pilotwings and Super Mario Kart, while Capcom built the custom CX4 for Mega Man X2 and X3 to drive wireframe bosses and crisp geometric effects.||"
            "SA-1 AND S-DD1: LATE-GEN TURBOCHARGERS||"
            "By 1995–96, the SA-1 tucked a 10.74 MHz co-CPU straight inside Super Mario RPG and Kirby Super Star, while the S-DD1 decompressed sprawling sprite art on the fly in Street Fighter Alpha 2 and Star Ocean.||"
            "SEGA'S SVP: VIRTUA RACING ON GENESIS||"
            "Sega answered with its 23 MHz Sega Virtua Processor inside Virtua Racing (1994), delivering blistering polygonal racing on an unexpanded Mega Drive—one of cartridge engineering's wildest triumphs."
        ),
        "sources": "Documentação Hardware SNES/MD · Entrevistas Jez San (Argonaut) & Engenharia Nintendo/Capcom",
        "games": ["snes:Star Fox", "snes:Yoshi's Island", "snes:Super Mario Kart", "snes:Super Mario RPG", "snes:Mega Man X2", "sega:Virtua Racing"],
        "related": ["ex_2d_to_3d", "ex_16bit_wars", "ex_spc700_audio"]
    },
    {
        "id": "ex_2d_to_3d",
        "cat_en": "Visual Evolution", "cat_pt": "Evolução Visual", "era": "1990–1996",
        "brazil_track": False,
        "title_en": "Crossing the Dimension: From Mode 7 and Scaling to 3D Polygons",
        "title_pt": "A Transição do 2D para o 3D: Do Mode 7 aos Polígonos",
        "hook_en": "Before true 3D consoles took over, 16-bit wizards faked depth with parallax hills, Mode 7 horizons, pre-rendered Silicon Graphics sprites, and pioneering polygons.",
        "hook_pt": "Antes de os consoles 3D dominarem, magos dos 16 bits criaram profundidade com paralaxe, horizontes em Mode 7, sprites pré-renderizados em Silicon Graphics e polígonos pioneiros.",
        "body_pt": (
            "A ILUSÃO DA PROFUNDIDADE ANTES DOS POLÍGONOS||"
            "Muito antes de existir uma placa 3D dedicada nas casas, programadores de 8 e 16 bits perseguiram o sonho da terceira dimensão usando matemática criativa e ilusão de ótica. "
            "No Mega Drive e no Master System, camadas múltiplas de paralaxe (deslocando montanhas distantes mais devagar do que o chão próximo) e escalonamento de sprites estilo Super Scaler criavam sensação vertiginosa de velocidade em jogos como Space Harrier, OutRun e Sonic the Hedgehog 2, cujo estágio bônus simulava um meio-tubo 3D inteiramente desenhado em 2D.||"
            "MODE 7: O HORIZONTE QUE GIROU A INDÚSTRIA||"
            "Em 1990, o Super Nintendo apresentou o famoso Mode 7 — um modo de vídeo capaz de rotacionar e escalonar uma camada inteira de fundo linha por linha a cada varredura da tela. "
            "Aplicando matemática de perspectiva a cada linha horizontal, um simples mapa plano virava uma pista futurista a 1.000 km/h em F-Zero, um circuito de corrida vibrante em Super Mario Kart ou o mapa-múndi voador da nave Blackjack em Final Fantasy VI e da Epoch em Chrono Trigger.||"
            "SILICON GRAPHICS E O CHOQUE DE DONKEY KONG COUNTRY||"
            "Em 1994, quando os primeiros anúncios do Sega Saturn e do PlayStation prometiam deixar os 16 bits obsoletos, a Rareware surpreendeu a feira CES com uma jogada de gênio. "
            "Usando estações de trabalho caríssimas da Silicon Graphics — as mesmas usadas em efeitos de Hollywood como Jurassic Park — os irmãos Stamper modelaram cenários e personagens em 3D de altíssima definição e depois os converteram em sprites 2D ultracomprimidos para o cartucho de 32 megabits de Donkey Kong Country. "
            "O resultado pareceu mágica pura: um console de 1990 exibindo pelos, sombras volumétricas e iluminação cinematográfica sem precisar de nenhum chip especial.||"
            "O EXPERIMENTO DO SEGA 32X E OS PRIMEIROS POLÍGONOS||"
            "No mesmo ano de 1994, a Sega lançou o 32X como ponte de transição entre o Mega Drive de 16 bits e o mundo 3D de 32 bits, equipado com dois processadores Hitachi SH-2. "
            "Títulos como Virtua Racing Deluxe, Star Wars Arcade e Shadow Squadron mostraram polígonos limpos e fluidos em casa, enquanto Kolibri e Knuckles' Chaotix levaram a colorização 2D em escala de hardware a patamares psicodélicos.||"
            "UM PONTO DE EQUILÍBRIO IRREPETÍVEL||"
            "Essa fase de transição entre 1990 e 1996 produziu uma estética única que nunca mais se repetiu: a precisão imediata e legível do 2D combinada ao encantamento experimental de um futuro 3D que ainda estava nascendo."
        ),
        "body_en": (
            "THE ILLUSION OF DEPTH BEFORE POLYGONS||"
            "Before home 3D accelerators existed, 16-bit programmers conjured depth through multi-layer parallax, line scrolling, and sprite scaling—turning flat pixels into Sonic 2's iconic pseudo-3D halfpipe and OutRun's sun-drenched highways.||"
            "MODE 7: TILTING THE HORIZON||"
            "In 1990, the SNES introduced Mode 7, rotating and scaling a background plane per scanline. With clever perspective math, flat tilemaps became blistering F-Zero speedways, Super Mario Kart circuits, and sweeping airship flights across Final Fantasy VI and Chrono Trigger.||"
            "SILICON GRAPHICS AND DONKEY KONG COUNTRY||"
            "As 32-bit consoles loomed in 1994, Britain's Rare rendered lush 3D models on Hollywood-grade Silicon Graphics workstations and compressed them into crisp 16-bit sprites for Donkey Kong Country—extending the SNES's life with astonishing visual impact and zero cartridge co-processors.||"
            "SEGA 32X AND EARLY HOME POLYGONS||"
            "Sega's dual-SH2 32X bridged 16- and 32-bit worlds in 1994 with clean home polygons in Virtua Racing Deluxe and Star Wars Arcade alongside surreal hardware-scaled 2D in Knuckles' Chaotix.||"
            "AN UNREPEATABLE AESTHETIC BRIDGE||"
            "Between 1990 and 1996, developers captured lightning in a bottle—blending 2D's crisp readability with the fearless thrill of a 3D future just taking shape."
        ),
        "sources": "História Gráfica 16-Bit · Documentação Mode 7, Rare SGI & Sega 32X",
        "games": ["snes:F-Zero", "snes:Donkey Kong Country", "snes:Star Fox", "32x:Virtua Racing Deluxe", "32x:Knuckles' Chaotix", "sega:Sonic the Hedgehog 2"],
        "related": ["ex_special_chips", "ex_16bit_wars", "ex_studios"]
    },
    {
        "id": "ex_16bit_wars",
        "cat_en": "Console Rivalry", "cat_pt": "Rivalidade Histórica", "era": "1989–1996",
        "brazil_track": True,
        "title_en": "The 16-Bit Wars: Super Nintendo vs. Mega Drive",
        "title_pt": "A Guerra dos 16 Bits: Super Nintendo vs. Mega Drive",
        "hook_en": "Color palettes vs. raw CPU clock speed, orchestral SPC700 vs. metallic FM synth, Mario vs. Sonic: the fiercest rivalry in console history made both machines immortal.",
        "hook_pt": "Paleta de cores vs. velocidade de CPU, orquestra SPC700 vs. síntese FM metálica, Mario vs. Sonic: a maior rivalidade dos videogames tornou os dois consoles imortais.",
        "body_pt": (
            "DOIS FILOSOFIAS DE SILÍCIO FRENTE A FRENTE||"
            "Poucas rivalidades tecnológicas elevaram tanto a qualidade da arte quanto o duelo entre Mega Drive (1988 no Japão / 1989 nos EUA) e Super Nintendo (1990/1991). "
            "Os dois consoles tinham arquiteturas quase opostas: o Mega Drive apostava em um processador Motorola 68000 veloz de 7,67 MHz, capaz de mover dezenas de inimigos e projéteis em alta velocidade com o lendário 'Blast Processing', além de um chip de som FM YM2612 agressivo e percussivo. "
            "O Super Nintendo respondia com uma paleta de 32.768 cores (até 256 simultâneas na tela contra 61 do rival), transparências em hardware, rotação Mode 7 e o som amostrado do chip SPC700 da Sony.||"
            "ATITUDE REBELDE CONTRA A MAGIA FAMILIAR||"
            "Para desafiar o império de 90% de mercado que a Nintendo havia construído no NES, a Sega sob comando de Tom Kalinske nos EUA mudou o tom do marketing dos videogames para sempre. "
            "Em 1991, Sonic the Hedgehog chegou com tênis vermelhos, olhar confiante e fases em alta velocidade, posicionando o Mega Drive como o console mais descolado, esportivo e próximo dos fliperamas — reforçado por campanhas ousadas como 'Genesis Does What Nintendon't'. "
            "No Brasil, a disputa também ganhou sotaque próprio: a Tec Toy já dominava as prateleiras com o Mega Drive nacional quando a Playtronic trouxe oficialmente o Super Nintendo em 1993.||"
            "O MESMO JOGO, DOIS UNIVERSOS DIFERENTES||"
            "Nada ilustra melhor a riqueza da guerra 16 bits do que comparar jogos com o mesmo nome nos dois aparelhos. "
            "Aladdin (1993) teve duas versões completamente diferentes: no Mega Drive, a Virgin Games trabalhou junto aos animadores da Disney entregando espada e animação fluida de desenho animado; no SNES, a Capcom criou uma joia acrobática com capa planadora e precisão de plataforma. "
            "Mortal Kombat no Mega Drive mantinha o sangue via código ABACABB, enquanto o SNES apostava em gráficos superiores; e até esportes, filmes da Marvel e clássicos da Konami ganhavam versões sob medida para cada chip.||"
            "EXCLUSIVOS QUE DEFINIRAM IDENTIDADES||"
            "A pressão mútua obrigou ambos os lados a criar obras-primas sem parar. "
            "O Mega Drive brilhou com Sonic 2 e 3 & Knuckles, Streets of Rage 2, Gunstar Heroes, Shinobi III, Phantasy Star IV, Comix Zone e Vectorman. "
            "O Super Nintendo contra-atacou com Super Mario World, A Link to the Past, Super Metroid, Donkey Kong Country, Chrono Trigger, Final Fantasy VI e Yoshi's Island.||"
            "O VERDADEIRO VENCEDOR DA GUERRA||"
            "Na época, cada recreio de escola tinha debates acalorados entre defensores da Nintendo e da Sega. "
            "Trinta anos depois, a resposta ficou clara: o grande vencedor foi quem joga hoje, podendo alternar em segundos entre o ritmo pulsante do Mega Drive e o brilho caloroso do Super Nintendo dentro do mesmo portátil."
        ),
        "body_en": (
            "TWO OPPOSING SILICON PHILOSOPHIES||"
            "Few rivalries pushed artistry higher than Mega Drive (1988/89) versus Super Nintendo (1990/91). "
            "Sega's Motorola 68000 ran at a blistering 7.67 MHz—excelling at arcade speed, swarming action, and punchy YM2612 FM music. Nintendo countered with 32,768 colors, hardware transparencies, Mode 7 scaling, and Sony's warm SPC700 audio.||"
            "ATTITUDE VERSUS MAGIC||"
            "To topple Nintendo's 90% 8-bit share, Sega unleashed Sonic the Hedgehog (1991) and bold marketing ('Genesis Does What Nintendon't'), positioning the Mega Drive as the sleek, arcade-authentic rebel. "
            "In Brazil, Tec Toy's local Mega Drive clashed head-to-head with Playtronic's official SNES arrival in 1993.||"
            "SAME TITLE, TWO DIFFERENT WORLDS||"
            "Even shared licenses birthed completely distinct classics: Disney's Aladdin on Mega Drive starred Virgin's sword-wielding hand-drawn animation, while Capcom's SNES Aladdin excelled at silky acrobatic platforming.||"
            "EXCLUSIVES THAT FORGED LEGENDS||"
            "Fierce competition forced nonstop brilliance: Sonic 2, Streets of Rage 2, Gunstar Heroes, and Shinobi III on Sega; Super Mario World, A Link to the Past, Super Metroid, Donkey Kong Country, and Chrono Trigger on Nintendo.||"
            "WHO REALLY WON?||"
            "Schoolyard arguments raged for years, yet thirty years later the answer is obvious: players won—and today you can leap effortlessly between both legendary libraries in one handheld."
        ),
        "sources": "Console Wars (Blake J. Harris) · Especificações Técnicas Sega MD / Nintendo SNES · Arquivo Tec Toy & Playtronic",
        "games": ["snes:Super Mario World", "sega:Sonic the Hedgehog 2", "snes:Aladdin", "sega:Aladdin", "sega:Streets of Rage 2", "snes:Donkey Kong Country"],
        "related": ["ex_tectoy_master", "ex_spc700_audio", "ex_ym2612_synth"]
    },
    {
        "id": "ex_romhacking_br",
        "cat_en": "Brazil & Community", "cat_pt": "Brasil e Comunidade", "era": "1998–2026",
        "brazil_track": True,
        "title_en": "Fans Who Translated a Generation: Brazilian Romhacking",
        "title_pt": "Fãs que Traduziram uma Geração: Romhacking no Brasil",
        "hook_en": "Driven purely by love for classic games, Brazilian hobbyists decoded assembly, drew accented pixel fonts, and brought Chrono Trigger, Zelda, and Final Fantasy into Portuguese.",
        "hook_pt": "Movidos apenas por paixão, entusiastas brasileiros decifraram código assembly, desenharam fontes acentuadas pixel por pixel e trouxeram Chrono Trigger, Zelda e Final Fantasy para o português.",
        "body_pt": (
            "QUANDO A BARREIRA ERA O IDIOMA||"
            "Durante toda a década de 1990, com raras exceções heroicas como Phantasy Star da Tec Toy, quase todos os grandes RPGs e aventuras chegavam ao Brasil apenas em inglês — ou pior, em japonês. "
            "Milhares de jovens terminaram Chrono Trigger, A Link to the Past e Final Fantasy VI com um dicionário escolar aberto no colo, tentando decifrar pistas cruciais na base da tentativa e erro. "
            "Quando os primeiros emuladores de PC se popularizaram no Brasil no fim dos anos 1990, surgiu uma pergunta que acendeu uma revolução silenciosa: e se nós mesmos traduzíssemos esses jogos?||"
            "ENGENHARIA REVERSA NA RAÇA||"
            "Traduzir um cartucho de 16 bits nunca foi simplesmente abrir um arquivo de texto. "
            "Os diálogos estavam escondidos em binário, muitas vezes usando tabelas de caracteres próprias (sem nada parecido com ASCII), compressões artesanais como DTE/MTE e ponteiros de memória rígidos que travavam o jogo inteiro se uma única frase ficasse um byte maior do que o original. "
            "Além disso, as fontes originais em inglês não tinham 'ç', 'ã', 'õ', 'é' nem 'ê'. "
            "Os romhackers brasileiros aprenderam assembly de 65816, 68000 e ARM por conta própria, desenharam glifos acentuados pixel por pixel em editores hexadecimais e escreveram rotinas de Variable Width Font (VWF) para que o texto em português ficasse mais elegante do que o próprio original.||"
            "AS COMUNIDADES LENDÁRIAS DO BRASIL||"
            "Na virada dos anos 2000, grupos e fóruns históricos — como CBT (Central Brasileira de Traduções), BR Games, PO.B.R.E. (Portal Brasileiro de Romhacking e Emulação), Trans-Center, Hexa-Trad e FUT (Fórum Unificado de Traduções) — formaram uma das cenas de tradução amadora mais respeitadas e produtivas do planeta. "
            "Projetos ambiciosos como Chrono Trigger, Final Fantasy VI, The Legend of Zelda: A Link to the Past, Pokémon FireRed/Emerald, Super Mario RPG e Castlevania: Aria of Sorrow ganharam revisões cuidadosas que respeitavam trocadilhos, sotaques de personagens e a poesia das histórias originais.||"
            "PRESERVAÇÃO CULTURAL E ACESSIBILIDADE||"
            "O trabalho voluntário dessas comunidades fez algo extraordinário: democratizou clássicos históricos para toda uma nova geração de jogadores brasileiros — crianças, pais e fãs que finalmente puderam viver cada reviravolta dramática em sua língua materna, sem pagar nada e sem patrocínio corporativo.||"
            "SELO PT-BR NO CURATOR OS||"
            "No Curator OS, cada jogo com o selo verde PT-BR carrega esse legado vivo: sempre que disponível, você pode jogar diretamente a versão traduzida pela comunidade brasileira — e ainda alternar para a edição original em inglês na aba 'Mais' sempre que quiser comparar."
        ),
        "body_en": (
            "BREAKING THE LANGUAGE BARRIER||"
            "Throughout the 1990s—save rare milestones like Tec Toy's Phantasy Star—classic RPGs reached Brazil exclusively in English or Japanese. Kids played Chrono Trigger and Zelda with paperback dictionaries balanced on their knees. "
            "When early emulators arrived in the late 1990s, passionate Brazilian fans asked a bold question: what if we translated these masterpieces ourselves?||"
            "SELF-TAUGHT REVERSE ENGINEERING||"
            "Translating a 16-bit ROM is far harder than editing a text file. Scripts lived behind custom character encodings, bespoke compression schemes, and fragile pointer tables, while English pixel fonts lacked Portuguese accents like 'ç', 'ã', and 'ê'. "
            "Brazilian hobbyists taught themselves 65816, 68000, and ARM assembly, drew accented pixel glyphs by hand, and coded Variable Width Font routines that often looked sharper than official releases.||"
            "LEGENDARY BRAZILIAN COMMUNITIES||"
            "Communities such as CBT, BR Games, PO.B.R.E., and FUT built one of the world's most prolific fan-translation scenes—producing lovingly edited Portuguese editions of Chrono Trigger, Final Fantasy VI, A Link to the Past, Super Mario RPG, Pokémon, and Castlevania.||"
            "CULTURAL PRESERVATION BY FANS||"
            "Without corporate funding, volunteers preserved and opened gaming's greatest stories to millions of Portuguese-speaking players across generations.||"
            "HONORING THAT LEGACY||"
            "Every green PT-BR badge inside Curator OS celebrates that community craft—letting you play in Portuguese by default or switch back to the original release anytime in the More tab."
        ),
        "sources": "Memória PO.B.R.E. / FUT / CBT · Comunidade Brasileira de Romhacking (1998–2026)",
        "games": ["snes:Chrono Trigger", "snes:Link to the Past", "snes:Final Fantasy III", "snes:Super Mario RPG", "gba:Castlevania - Aria of Sorrow", "gba:Pokemon"],
        "related": ["ex_locadoras_brasil", "ex_tectoy_master", "ex_localization_secrets"]
    },
    {
        "id": "ex_platformer_craft",
        "cat_en": "Design & Craft", "cat_pt": "Design e Arte", "era": "1985–1996",
        "brazil_track": False,
        "title_en": "Rhythm and Precision: The Craft of 2D Platformers",
        "title_pt": "Ritmo e Precisão: A Arte dos Jogos de Plataforma 2D",
        "hook_en": "Acceleration curves, jump arcs, coyote time, and level sightlines: why 8- and 16-bit platformers still feel astonishingly responsive under your thumb.",
        "hook_pt": "Curvas de aceleração, arcos de salto, tempo de resposta e leitura visual de fase: por que os jogos de plataforma de 8 e 16 bits continuam tão prazerosos sob o polegar.",
        "body_pt": (
            "O PRAZER PURO DE APENAS PULAR||"
            "Um grande jogo de plataforma se revela nos primeiros cinco segundos, antes mesmo de aparecer o primeiro inimigo. "
            "Se correr, frear e saltar já parecem satisfatórios em uma tela vazia, o jogo venceu metade da batalha. "
            "Os mestres dos anos 80 e 90 descobriram que física realista demais deixa o controle pesado; a verdadeira magia está em curvas cuidadosamente ajustadas de aceleração, gravidade um pouco mais forte na descida do que na subida e controle no ar que responde instantaneamente à intenção do jogador.||"
            "AS QUATRO GRANDES ESCOLAS DO SALTO||"
            "Cada grande franquia definiu sua própria assinatura cinestésica. "
            "A Nintendo em Super Mario World (1990) aperfeiçoou o ritmo elástico: você controla a altura do salto pelo tempo em que segura o botão, ganha impulso na corrida e transforma a capa amarela em dança aérea. "
            "A Sega em Sonic the Hedgehog (1991) inventou o plataforma de momento e inclinação, onde o terreno em si vira rampa de lançamento. "
            "A Capcom em Mega Man 2 e Mega Man X optou pela precisão cirúrgica — parada instantânea sem derrapagem, salto previsível ao pixel e o Dash que acelera o combate. "
            "Já a Rare em Donkey Kong Country 2 construiu um fluxo acrobático de rolagens em beirada de penhasco e disparos de barris quase musicais.||"
            "ARQUITETURA INVISÍVEL: A REGRA DOS QUATRO PASSOS||"
            "Os designers de Super Mario World e Yoshi's Island consolidaram uma técnica brilhante conhecida hoje como 'kishōtenketsu' — uma estrutura narrativa japonesa de quatro atos aplicada a fases: "
            "primeiro o jogo apresenta uma mecânica nova em ambiente seguro; depois a desenvolve com um desafio real; no terceiro ato, vira a ideia de ponta-cabeça combinando-a com outro perigo; e no final entrega um último teste emocionante antes da linha de chegada. "
            "Por isso, cada fase parece fresca e memorável mesmo décadas depois.||"
            "SEGREDO, VELOCIDADE E REJOGABILIDADE||"
            "O auge dos 16 bits também entendeu que jogadores diferentes buscam ritmos diferentes na mesma fase. "
            "Um iniciante atravessa Super Mario World pela rota segura; um veterano corre sem soltar o botão Y buscando saídas secretas e o caminho da Star Road. "
            "Em Sonic 2, há sempre caminhos altos mais velozes para quem domina a fase e rotas baixas mais lentas que perdoam erros — permitindo que todos cheguem ao fim sem bater em muros frustrantes.||"
            "RESPOSTA A 60 QUADROS POR SEGUNDO||"
            "Rodando a 60 quadros por segundo constantes em TVs sem atraso de imagem, esses clássicos estabeleceram um padrão de resposta tátil tão alto que muitos estúdios modernos ainda os estudam quadro a quadro antes de programar um único pulo."
        ),
        "body_en": (
            "THE PURE JOY OF JUMPING||"
            "A great platformer reveals its soul in the first five seconds, before a single enemy appears. "
            "Golden-era masters learned that realistic physics feel sluggish; magic lives in tuned acceleration curves, snappier falling gravity, and crisp mid-air steering that honors player intent instantly.||"
            "FOUR DISTINCT SCHOOLS OF MOVEMENT||"
            "Nintendo's Super Mario World mastered elastic momentum and variable jump height; Sega's Sonic pioneered rolling slope physics; Capcom's Mega Man perfected zero-skid pixel precision and dashes; and Rare's Donkey Kong Country 2 turned ledge rolls and barrel blasts into rhythmic acrobatics.||"
            "INVISIBLE ARCHITECTURE: FOUR-ACT LEVEL DESIGN||"
            "Designers on Mario and Yoshi's Island championed four-step stage teaching: introduce a mechanic safely, escalate it, twist it unexpectedly, and celebrate mastery at the climax—keeping every stage memorable without tutorials.||"
            "HIGH ROADS, SECRETS, AND FLOW||"
            "The finest 16-bit stages accommodated every skill level at once: safe routes for newcomers, high-speed paths and Star Road exits for veterans.||"
            "THE 60 FPS BENCHMARK||"
            "Locked at a crisp 60 frames per second with instant input response, 8- and 16-bit platformers set a tactile bar indie and AAA studios still study frame by frame today."
        ),
        "sources": "Análise de Design Nintendo EAD / Capcom / Sega / Rare · Game Feel (Steve Swink)",
        "games": ["snes:Super Mario World", "snes:Donkey Kong Country 2", "snes:Mega Man X", "snes:Yoshi's Island", "sega:Sonic the Hedgehog 2", "nes:Super Mario Bros. 3"],
        "related": ["ex_mario_evolution", "ex_sonic_evolution", "ex_disney_marvel"]
    },
    {
        "id": "ex_disney_marvel",
        "cat_en": "Licensed Classics", "cat_pt": "Clássicos Licenciados", "era": "1990–1996",
        "brazil_track": False,
        "title_en": "Tie-Ins That Rivaled Cinema: 16-Bit Disney and Marvel",
        "title_pt": "Adaptações que Superaram o Cinema: Disney e Marvel 16-Bit",
        "hook_en": "Long before licensed games earned a bad reputation, Capcom, Sega, and Virgin turned Disney films and Marvel comics into genuine 16-bit masterpieces.",
        "hook_pt": "Muito antes de jogos licenciados ganharem má fama, Capcom, Sega e Virgin transformaram filmes da Disney e quadrinhos da Marvel em obras-primas genuínas dos 16 bits.",
        "body_pt": (
            "QUANDO JOGO DE FILME ERA SINÔNIMO DE OBRA-PRIMA||"
            "Quem cresceu nas eras posteriores muitas vezes associou jogos baseados em filmes a produções apressadas. "
            "Mas entre 1989 e 1995 aconteceu exatamente o oposto: a Disney e a Marvel entregaram suas maiores propriedades intelectuais nas mãos dos melhores estúdios de pixel art do planeta — Capcom, Sega, Virgin Games e Konami — gerando alguns dos jogos mais refinados da história dos videogames.||"
            "A PARCERIA DE OURO ENTRE CAPCOM E DISNEY||"
            "Tudo começou no Nintendinho com DuckTales (1989) e Chip 'n Dale: Rescue Rangers (1990), liderados por Tokuro Fujiwara e equipe veterana de Mega Man. "
            "A bengala pula-pula do Tio Patinhas em DuckTales criou uma das mecânicas mais divertidas dos 8 bits, acompanhada do lendário tema da Lua (The Moon), composto por Hiroshige Tonomura. "
            "Nos 16 bits, a Capcom elevou o nível ainda mais com The Magical Quest Starring Mickey Mouse (com fantasias que mudavam totalmente os poderes do camundongo), Goof Troop e Aladdin no Super Nintendo — cada um esbanjando animações charmosas e design de fases impecável.||"
            "SEGA, VIRGIN E A ANIMAÇÃO FEITA À MÃO||"
            "No lado da Sega, a equipe interna da empresa brilhou cedo com Castle of Illusion Starring Mickey Mouse (1990) e World of Illusion (1992), onde Mickey e Donald cooperavam em telas mágicas dignas de longa-metragem. "
            "Em 1993, David Perry e a Virgin Games deram um passo inédito em Aladdin de Mega Drive: animadores oficiais dos estúdios Disney desenharam os quadros do personagem à mão no papel, que foram digitalizados pelo processo 'Digicel' diretamente em sprites. "
            "O resultado — repetido logo depois em The Lion King (1994) — parecia literalmente controlar um desenho animado vivo na TV da sala.||"
            "QUADRINHOS EM PIXEL: MARVEL E X-MEN NOS ANOS 90||"
            "Enquanto a animação dos X-Men e do Homem-Aranha bombava nas manhãs de sábado, os consoles de 16 bits capturaram o auge visual dos quadrinhos dos anos 90. "
            "Spider-Man & Venom: Maximum Carnage (1994) chegou em um icônico cartucho vermelho-sangue com páginas de HQ como cenas entre fases e trilha pesada da banda Green Jellÿ. "
            "X-Men: Mutant Apocalypse (Capcom, SNES) trouxe golpes estilo Street Fighter para Wolverine, Ciclope e Psylocke, enquanto X-Men 2: Clone Wars (Mega Drive) já começava sem tela de título, jogando o jogador direto no meio de uma tempestade de neve.||"
            "RESPEITO AO MATERIAL ORIGINAL||"
            "Esses clássicos envelheceram tão bem por um motivo simples: nunca trataram o público infantil como menos exigente. "
            "Cada pulo, cada trilha e cada quadro de animação foi feito com o mesmo orgulho artesanal dos maiores exclusivos da época."
        ),
        "body_en": (
            "WHEN LICENSED GAMES MEANT EXCELLENCE||"
            "Before movie tie-ins earned a cynical reputation, the early 1990s saw Disney and Marvel entrust their biggest worlds to master craftspeople at Capcom, Sega, and Virgin—creating genuine 16-bit classics.||"
            "CAPCOM'S DISNEY GOLDEN RUN||"
            "Starting with DuckTales' unforgettable pogo cane and iconic Moon theme on NES, Capcom's Disney partnership soared on SNES through Magical Quest Starring Mickey Mouse, Goof Troop, and its acrobatic take on Aladdin.||"
            "SEGA, VIRGIN, AND HAND-DRAWN DIGICEL MAGIC||"
            "Sega crafted enchanting adventures like Castle of Illusion and cooperative marvel World of Illusion, while Virgin's David Perry collaborated with actual Disney animators via the Digicel process to make Mega Drive Aladdin and The Lion King move like living animated films.||"
            "90S MARVEL COMICS IN PIXELS||"
            "Saturday-morning superhero fever exploded in 16-bit: Maximum Carnage shipped in a vivid red cartridge with comic-panel cutscenes, Capcom's X-Men: Mutant Apocalypse infused fighting-game moves into side-scrolling action, and X-Men 2: Clone Wars dropped players cold into a blizzard before even showing its title screen.||"
            "TIMELESS RESPECT FOR PLAYERS||"
            "These tie-ins endure because their creators never talked down to younger audiences—delivering tight controls, gorgeous animation, and lasting challenge."
        ),
        "sources": "Arquivo Capcom / Sega / Virgin Games · Entrevistas David Perry & Tokuro Fujiwara",
        "games": ["snes:Aladdin", "sega:Aladdin", "snes:The Lion King", "sega:Castle of Illusion", "snes:X-Men", "snes:Maximum Carnage"],
        "related": ["ex_platformer_craft", "ex_16bit_wars", "ex_studios"]
    },
    {
        "id": "ex_pokemon_phenomenon",
        "cat_en": "Cultural Phenomenon", "cat_pt": "Fenômeno Cultural", "era": "1996–2005",
        "brazil_track": True,
        "title_en": "Link Cables and Tall Grass: How Pokémon Transformed Handhelds",
        "title_pt": "Cabos Link e Grama Alta: Como Pokémon Transformou os Portáteis",
        "hook_en": "Born from Satoshi Tajiri's childhood bug-collecting memories, Pokémon turned a seven-year-old monochrome handheld into the biggest social gaming phenomenon on Earth.",
        "hook_pt": "Nascido das memórias de infância de Satoshi Tajiri colecionando insetos, Pokémon transformou um portátil monocromático de sete anos no maior fenômeno social dos games.",
        "body_pt": (
            "INSETOS NO CABO LINK: A VISÃO DE SATOSHI TAJIRI||"
            "No início dos anos 1990, o Game Boy já parecia perto da aposentadoria. "
            "Foi quando o criador japonês Satoshi Tajiri, da pequena desenvolvedora Game Freak, teve uma ideia inspirada em sua infância caçando besouros e girinos nos subúrbios de Tóquio antes da urbanização: ao ver duas crianças conectando seus Game Boys com o Cabo Link, ele imaginou pequenos insetos viajando fisicamente pelo fio de um portátil para o outro. "
            "Foram quase seis anos turbulentos de desenvolvimento — com a Game Freak à beira da falência, apoiada diretamente por Shigeru Miyamoto e salva na reta final pela genialidade de programação de Satoru Iwata — até Pocket Monsters Red e Green chegarem ao Japão em fevereiro de 1996.||"
            "DUAS VERSÕES E A GENIALIDADE SOCIAL||"
            "A decisão mais brilhante do projeto foi dividir o mesmo mundo em duas versões ligeiramente diferentes — Red e Blue no Ocidente — onde certas criaturas só apareciam em um dos cartuchos, e outras só evoluíam quando trocadas pelo Cabo Link. "
            "De repente, zerar um RPG deixou de ser uma tarefa solitária no quarto: era obrigatório conversar com colegas no pátio da escola, negociar um Haunter ou um Kadabra e torcer para ninguém puxar o fio no meio da transferência.||"
            "O MILAGRE DE OURO E PRATA: DUAS REGIÕES NUM CARTUCHO||"
            "Quando Pokémon Gold e Silver chegaram ao Game Boy Color em 1999/2000, o estúdio enfrentou um desafio quase impossível de espaço em cartucho. "
            "Satoru Iwata — futuro presidente global da Nintendo — escreveu pessoalmente um algoritmo de compressão tão eficiente que não apenas fez Johto caber com folga, como liberou espaço suficiente para incluir o mapa inteiro de Kanto do primeiro jogo como surpresa pós-créditos, além de relógio interno de dia e noite em tempo real.||"
            "RUBY, SAPPHIRE, FIRERED E EMERALD NO GBA||"
            "No Game Boy Advance, Pokémon ganhou cores vibrantes, batalhas em dupla, habilidades passivas, climas dinâmicos e a aclamada Battle Frontier de Pokémon Emerald (2004). "
            "No mesmo console, FireRed e LeafGreen recontaram a jornada original de Kanto com visual moderno de 32 bits, criando a porta de entrada definitiva para revisitar a primeira geração.||"
            "FEBRE NO BRASIL E LEGADO ETERNO||"
            "No Brasil, a chegada simultânea do anime na TV aberta, dos tazos, dos cards e dos cartuchos de Game Boy transformou 1999 e 2000 em uma febre geracional inesquecível. "
            "Mais do que números de vendas bilionários, Pokémon provou que jogos portáteis podiam ser mundos pessoais profundos que você carrega no bolso — e compartilha com amigos."
        ),
        "body_en": (
            "BUGS CRAWLING DOWN A LINK CABLE||"
            "In the early 1990s, the aging Game Boy seemed near retirement—until Game Freak's Satoshi Tajiri saw kids connecting Game Boys with a Link Cable and imagined childhood beetles crawling down the wire from screen to screen. "
            "Six grueling years of development—mentored by Shigeru Miyamoto—culminated in Pocket Monsters Red and Green in February 1996.||"
            "TWO VERSIONS, ONE SOCIAL ENGINE||"
            "Splitting the Pokédex across paired versions—Red and Blue in the West—turned a solo RPG into a playground economy. Completing all 151 creatures demanded trading face-to-face over a physical cable.||"
            "IWATA'S COMPRESSION MIRACLE IN GOLD & SILVER||"
            "When Gold and Silver ran out of cartridge room, future Nintendo president Satoru Iwata personally engineered a compression routine so effective it unlocked space to pack the entire original Kanto region inside as a breathtaking post-game surprise.||"
            "GBA'S COLORFUL PEAK||"
            "On Game Boy Advance, Ruby, Sapphire, FireRed, LeafGreen, and Emerald added double battles, abilities, dynamic weather, and the beloved Battle Frontier.||"
            "A GENERATION'S POCKET COMPANION||"
            "Sweeping Brazil and the globe alongside its anime and trading cards, Pokémon proved handhelds could hold deeply personal worlds built to be shared."
        ),
        "sources": "Iwata Asks (Pokémon HeartGold/SoulSilver) · História Game Freak & Satoshi Tajiri",
        "games": ["gb:Pokemon Red", "gb:Pokemon Crystal", "gba:Pokemon Emerald", "gba:Pokemon FireRed", "gba:Pokemon Ruby", "gb:Pokemon Gold"],
        "related": ["ex_portable_adventures", "ex_jrpg_golden", "ex_gunpei_yokoi"]
    },
    {
        "id": "ex_beatemups",
        "cat_en": "Arcade & Action", "cat_pt": "Arcade e Ação", "era": "1987–1995",
        "brazil_track": True,
        "title_en": "Neon Streets: The Golden Age of Beat 'em Ups",
        "title_pt": "Ruas de Neon: O Auge dos Beat 'em Ups",
        "hook_en": "From Double Dragon's alleyways to Final Fight's colossal sprites and Streets of Rage 2's club-beat perfection: the golden decade of belt-scrolling brawlers.",
        "hook_pt": "Dos becos de Double Dragon aos sprites colossais de Final Fight e à perfeição eletrônica de Streets of Rage 2: a década de ouro da pancadaria de rua.",
        "body_pt": (
            "O NASCIMENTO DA RUA EM PERSPECTIVA||"
            "Em 1984, Kung-Fu Master apresentou o combate lateral, mas foi Renegade (1986) e, no ano seguinte, Double Dragon (1987), ambos da Technōs Japan, que inventaram a fórmula imortal do beat 'em up: profundidade de movimento para cima e para baixo na rua, armas derrubadas por inimigos, agarrões e modo cooperativo simultâneo para dois jogadores. "
            "Inspirados diretamente nos filmes de ação urbana dos anos 1980, os 'jogos de briga de rua' viraram a alma dos fliperamas de bairro.||"
            "FINAL FIGHT E OS SPRITES GIGANTES DA CAPCOM||"
            "Em 1989, a Capcom elevou o gênero a espetáculo cinematográfico com Final Fight na placa CPS-1. "
            "Originalmente planejado como uma continuação chamada 'Street Fighter 89', o jogo trouxe personagens enormes e expressivos — o prefeito lutador Mike Haggar, Cody e Guy — atravessando o metrô e as docas de Metro City com impactos sonoros secos que faziam cada soco parecer pesado de verdade. "
            "A Capcom seguiria reinando nos fliperamas com Captain Commando, Knights of the Round, Cadillacs and Dinosaurs e The Punisher.||"
            "STREETS OF RAGE 2: A OBRA-PRIMA DOS CONSOLES||"
            "Se a Capcom dominava os fliperamas, a Sega criou em 1992 o padrão definitivo de beat 'em up feito sob medida para console doméstico: Streets of Rage 2 no Mega Drive. "
            "Com quatro personagens radicalmente diferentes (Axel, Blaze, Skate e o colosso Max), golpes especiais direcionais, sprites maiores, chefes carismáticos e uma das maiores trilhas sonoras de todos os tempos — composta por Yuzo Koshiro e Motohiro Kawashima misturando house, techno e electro direto no chip FM — o jogo atingiu um ritmo viciante quase perfeito.||"
            "ESPADAS, TARTARUGAS E O FRANGO NA LATA DE LIXO||"
            "O gênero também criou códigos culturais eternos: quebrar barris e latas de lixo para encontrar um frango assado inteiro que restaura a vida, lutar dentro de um elevador subindo entre andares e encarar ondas de inimigos com nomes repetidos em paletas de cor diferentes. "
            "Golden Axe levou a fórmula para a fantasia medieval com dragões montáveis; Turtles in Time trouxe viagens no tempo e arremessos de inimigos contra a tela da TV; e Battletoads testou a paciência de toda uma geração com sua lendária fase das motos Turbo Tunnel.||"
            "O RITMO PERFEITO PARA SESSÕES DE 30 MINUTOS||"
            "Sem longos menus nem tutoriais, um bom beat 'em up entrega satisfação imediata desde o primeiro soco — sendo até hoje o gênero ideal tanto para descarregar o dia sozinho quanto para dividir com um amigo na sala."
        ),
        "body_en": (
            "THE BIRTH OF BELT-SCROLLING STREETS||"
            "Technōs Japan's Renegade (1986) and Double Dragon (1987) forged the timeless brawler blueprint: 2.5D street depth, dropped weapons, grapples, and simultaneous two-player mayhem straight out of 1980s action cinema.||"
            "FINAL FIGHT AND CAPCOM'S HEAVYWEIGHT IMPACT||"
            "Originally conceived as 'Street Fighter 89,' Capcom's Final Fight (1989) stunned arcades with massive expressive sprites—Mayor Mike Haggar, Cody, and Guy—and crunchy hit-stop that made every punch feel thunderous.||"
            "STREETS OF RAGE 2: CONSOLE BRAWLING PERFECTION||"
            "In 1992, Sega delivered the ultimate home-console brawler: Streets of Rage 2 on Mega Drive. Four distinct fighters, crisp directional specials, and Yuzo Koshiro & Motohiro Kawashima's club-ready FM soundtrack created pure 16-bit ecstasy.||"
            "TURKEY IN THE TRASH CAN AND ELEVATOR BATTLES||"
            "The genre gifted gaming immortal tropes: full roast chickens hidden inside oil drums, elevator ambushes, Golden Axe's ridable dragons, Turtles in Time's screen-flinging throws, and Battletoads' infamous Turbo Tunnel.||"
            "INSTANT 30-MINUTE SATISFACTION||"
            "Zero menus, pure kinetic rhythm—classic beat 'em ups remain the finest pick-up-and-play comfort food in retro gaming."
        ),
        "sources": "Arquivo Arcade Technōs / Capcom / Sega · Entrevistas Yuzo Koshiro",
        "games": ["sega:Streets of Rage 2", "snes:Final Fight", "snes:Turtles in Time", "sega:Golden Axe", "nes:Double Dragon", "snes:Battletoads"],
        "related": ["ex_couch_coop", "ex_ym2612_synth", "ex_arcade_to_home"]
    },
    {
        "id": "ex_arcade_racers",
        "cat_en": "Speed & Sound", "cat_pt": "Velocidade e Som", "era": "1986–2001",
        "brazil_track": True,
        "title_en": "Nitro and Split-Screen: 16-Bit Arcade Racers",
        "title_pt": "Nitro e Tela Dividida: Corridas Arcade nos 16 Bits",
        "hook_en": "From OutRun's sun-drenched convertibles to Top Gear's Las Vegas night, F-Zero's Mute City, and Super Mario Kart's chaotic shells: pure arcade speed at 60 FPS.",
        "hook_pt": "Dos conversíveis ensolarados de OutRun à noite de Las Vegas em Top Gear, de F-Zero a Super Mario Kart: pura sensação de velocidade arcade a 60 quadros por segundo.",
        "body_pt": (
            "VELOCIDADE COMO SENTIMENTO, NÃO SIMULAÇÃO||"
            "Antes dos simuladores realistas com telemetria de suspensão, os jogos de corrida dos anos 80 e 90 perseguiam outra coisa: a euforia pura do vento no rosto, curvas feitas no limite do derrape e trilhas sonoras que aceleravam o coração. "
            "Em 1986, Yu Suzuki inaugurou esse espírito na Sega com OutRun — onde você nem sequer competia por pódio contra rivais, mas corria contra o relógio por estradas costeiras ensolaradas escolhendo sua própria rádio musical e bifurcações de rota.||"
            "TOP GEAR: O FENÔMENO BRASILEIRO DA GREMLIN||"
            "Desenvolvido pela britânica Gremlin Graphics e publicado pela Kemco em 1992, Top Gear teve sucesso modesto nos EUA — mas no Brasil virou religião. "
            "Com tela dividida o tempo todo (mesmo jogando sozinho, permitindo ver o rival ou chamar um amigo instantaneamente), gestão tensa de combustível nos pit stops, três nitros preciosos por corrida e a trilha imortal de Barry Leitch — cujo tema de Las Vegas faz qualquer brasileiro cantarolar no primeiro segundo — Top Gear provou que design enxuto e música marcante atravessam gerações.||"
            "F-ZERO E SUPER MARIO KART: A REVOLUÇÃO MODE 7||"
            "A Nintendo respondeu reinventando o gênero duas vezes em menos de dois anos. "
            "F-Zero (1990) estreou o Super Nintendo rasgando pistas futuristas suspensas a mais de 1.000 km/h, criando uma estética sci-fi elétrica com Captain Falcon e a faixa icônica de Mute City. "
            "Em 1992, Super Mario Kart nasceu de um protótipo de F-Zero para dois jogadores — e ao colocar Mario e sua turma em karts com cascos vermelhos, bananas e derrapagens turbo, inventou sozinho o subgênero de 'kart racer' que continua lotando salas de estar até hoje.||"
            "ROCK N' ROLL RACING, ROAD RASH E MICRO MACHINES||"
            "A criatividade dos 16 bits foi muito além do asfalto tradicional. "
            "A Silicon & Synapse (que logo mudaria de nome para Blizzard Entertainment) entregou Rock n' Roll Racing (1993), misturando corridas isométricas armadas, narração vibrante e versões 16 bits de clássicos do rock como Born to Be Wild e Paranoid. "
            "No Mega Drive, Road Rash levou corridas ilegais de moto para estradas cheias de trânsito e porradas em alta velocidade, enquanto Micro Machines transformou mesas de café da manhã e mesas de sinuca em pistas geniais para festas multiplayer.||"
            "A ADRENALINA INSTANTÂNEA DA ÚLTIMA VOLTA||"
            "Seja economizando o último nitro antes da linha de chegada em Top Gear ou desviando de um casco vermelho na Rainbow Road, as corridas arcade de 16 bits continuam imbatíveis em emoção por minuto."
        ),
        "body_en": (
            "SPEED AS PURE EUPHORIA||"
            "Before hyper-realistic simulators arrived, 1980s and 1990s racers chased pure thrill: sun-soaked horizons, razor-edge drifts, and heart-pounding music. Yu Suzuki's OutRun (1986) turned driving itself into joyous escapism with selectable radio tracks and branching scenic highways.||"
            "TOP GEAR: BRAZIL'S SPLIT-SCREEN ANTHEM||"
            "Created by Britain's Gremlin Graphics in 1992, Top Gear became an outright cultural obsession in Brazil. Permanent split-screen, tense pit-stop fuel strategy, precious nitro bursts, and Barry Leitch's legendary Las Vegas theme forged an immortal weekend staple.||"
            "F-ZERO AND SUPER MARIO KART||"
            "Nintendo reinvented racing twice in two years: F-Zero (1990) showcased Mode 7 at 1,000 km/h across Mute City, while Super Mario Kart (1992) grew out of a two-player F-Zero experiment—inventing the entire kart-racing genre with power-slides and red shells.||"
            "METAL, MOTORCYCLES, AND KITCHEN TABLES||"
            "Blizzard's early hit Rock n' Roll Racing fused isometric combat racing with 16-bit rock anthems; Electronic Arts' Road Rash unleashed high-speed motorcycle brawls on Mega Drive; and Micro Machines turned breakfast tables into multiplayer playgrounds.||"
            "LAST-LAP ADRENALINE FOREVER||"
            "Saving one last nitro boost for the final straightaway still delivers unmatched arcade magic."
        ),
        "sources": "Arquivo Corridas Arcade · Entrevistas Barry Leitch, Yu Suzuki & Tadashi Sugiyama",
        "games": ["snes:Top Gear", "snes:Super Mario Kart", "snes:F-Zero", "snes:Rock n' Roll Racing", "sega:OutRun", "sega:Road Rash"],
        "related": ["ex_locadoras_brasil", "ex_2d_to_3d", "ex_couch_coop"]
    },
    {
        "id": "ex_horror_atmosphere",
        "cat_en": "Mood & Craft", "cat_pt": "Atmosfera e Arte", "era": "1986–2003",
        "brazil_track": False,
        "title_en": "Shadows in Pixels: Horror and Atmosphere in Classic Games",
        "title_pt": "Sombras em Pixels: Terror e Atmosfera nos Clássicos",
        "hook_en": "Before jump-scares and realistic lighting, retro developers conjured genuine dread with blood moons, haunting organs, silent corridors, and vulnerability.",
        "hook_pt": "Antes de sustos cinematográficos e iluminação realista, criadores retrô construíram tensão genuína com luas vermelhas, órgãos fúnebres, corredores silenciosos e vulnerabilidade.",
        "body_pt": (
            "O MEDO QUE NASCE DA IMAGINAÇÃO||"
            "Pode parecer curioso que jogos construídos com paletas reduzidas e sprites em pixel conseguissem provocar calafrios reais, mas o terror clássico nos videogames funcionava exatamente como o cinema expressionista: o que você não consegue ver por completo assusta muito mais do que o que está iluminado. "
            "Quando o quarto estava escuro e a TV de tubo era a única luz acesa, uma silhueta gótica, um relâmpago súbito ou o silêncio antes de uma porta abrir eram suficientes para acelerar o pulso.||"
            "TERROR GÓTICO: CASTLEVANIA E GHOST HOUSE||"
            "Em 1986, dois clássicos de 8 bits mostraram o apelo irresistível dos monstros clássicos do cinema. "
            "No Master System, Ghost House (lançado originalmente em Sega Card no Japão!) colocava Mick dentro de uma mansão labiríntica cheia de caixões, morcegos e Dráculas que emergiam da escuridão. "
            "No NES, Castlevania da Konami transformou o terror clássico da Universal — vampiros, Medusa, Múmia e Frankenstein — em uma jornada sombria de ação precisa, coroando a atmosfera nos 16 bits com os vitrais, neblina e órgão dramático de Super Castlevania IV (1991) e Castlevania: Bloodlines (1994).||"
            "ZOMBIES, PALHAÇOS E TERROR DE SÁBADO À NOITE||"
            "A geração 16 bits também soube misturar horror com humor e estilo cinematográfico. "
            "Splatterhouse 2 e 3 no Mega Drive abraçaram o terror visceral dos filmes slasher com cenas sombrias e múltiplos finais baseados no tempo. "
            "Na outra ponta, Zombies Ate My Neighbors (LucasArts, 1993) homenageou com carinho irônico cada filme B de terror dos anos 50 aos 80 — de bonecos assassinos a bebês gigantes e lobisomens — mantendo uma tensão real quando os vizinhos começavam a desaparecer no radar.||"
            "O ISOLAMENTO ALIENÍGENA DE METROID E CLOCK TOWER||"
            "O horror psicológico mais refinado dos 16 bits não veio de monstros saltando na cara, mas do desamparo. "
            "Em Super Metroid (1994), a estação espacial Ceres silenciosa — com cientistas caídos e alarmes pulsando no fundo — e o navio fantasma Wrecked Ship criam um suspense sci-fi digno de Alien. "
            "Já o cultuado Clock Tower (1995, Super Famicom) praticamente inaugurou o terror de sobrevivência sem armas: a protagonista Jennifer só podia correr, se esconder em armários e ouvir o clique metálico da tesoura gigante do Scissorman se aproximando no corredor.||"
            "TENSÃO NO BOLSO: METROID FUSION||"
            "Anos depois no GBA, Metroid Fusion provou que terror atmosférico cabia em um portátil: ouvir os passos pesados da cópia parasita SA-X patrulhando o andar acima enquanto Samus está fraca demais para lutar continua sendo um dos momentos mais tensos já criados pela Nintendo."
        ),
        "body_en": (
            "DREAD BORN FROM IMAGINATION||"
            "Classic pixel horror worked like expressionist cinema: shadows, sudden lightning, and eerie silence invited the player's own imagination to fill in the dread on a darkened bedroom CRT.||"
            "GOTHIC MONSTERS: GHOST HOUSE AND CASTLEVANIA||"
            "In 1986, Sega's Ghost House turned Master System corridors into a frantic vampire mansion, while Konami's Castlevania fused classic monster cinema with baroque organ melodies—reaching moody 16-bit heights in Super Castlevania IV and Bloodlines.||"
            "MIDNIGHT HORROR AND B-MOVIE TRIBUTES||"
            "Mega Drive's Splatterhouse 2 and 3 embraced gritty slasher intensity, while LucasArts' Zombies Ate My Neighbors playfully honored decades of horror cinema while keeping genuine radar-watching urgency alive.||"
            "SCI-FI ISOLATION AND HELPLESS SUSPENSE||"
            "Super Metroid's derelict Wrecked Ship mastered lonely Alien-style dread, while Super Famicom cult landmark Clock Tower (1995) pioneered defenseless survival horror—turning the distant snip of giant scissors into pure panic.||"
            "POCKET TENSION IN METROID FUSION||"
            "On GBA, hiding silently while the unstoppable SA-X stalked overhead proved true suspense never needed photorealistic graphics."
        ),
        "sources": "Arquivo Atmosfera & Terror Retrô · Konami, Nintendo R&D1, LucasArts & Human Entertainment",
        "games": ["snes:Super Castlevania IV", "snes:Super Metroid", "gba:Metroid Fusion", "snes:Zombies Ate My Neighbors", "SMS:Ghost House", "sega:Castlevania - Bloodlines"],
        "related": ["ex_metroidvania", "ex_spc700_audio", "ex_hidden_gems"]
    },
    {
        "id": "ex_studios",
        "cat_en": "Creators & Studios", "cat_pt": "Estúdios e Criadores", "era": "1983–2004",
        "brazil_track": False,
        "title_en": "The Studios Behind the Magic: EAD, Square, Capcom, Sega & Rare",
        "title_pt": "Os Estúdios por Trás da Magia: EAD, Square, Capcom, Sega e Rare",
        "hook_en": "Behind every beloved logo on a title screen stood small, fiercely distinctive teams of 15 to 40 craftspeople who invented modern gaming grammar.",
        "hook_pt": "Por trás de cada logotipo inesquecível na tela de título trabalhavam equipes pequenas de 15 a 40 artesãos com assinaturas criativas inconfundíveis.",
        "body_pt": (
            "EQUIPES PEQUENAS, IMPACTO GIGANTESCO||"
            "Hoje grandes jogos reúnem centenas ou milhares de profissionais espalhados pelo mundo. "
            "Na era dos 8 e 16 bits, algumas das maiores obras da história eram feitas por equipes de dez a trinta pessoas trabalhando lado a lado em pequenos escritórios, onde o programador conhecia cada pixel desenhado pelo artista e o compositor testava melodias diretamente no kit de desenvolvimento do lado. "
            "Essa intimidade criativa deu a cada grande estúdio uma assinatura reconhecível em segundos.||"
            "NINTENDO EAD & R&D1: O BRINQUEDO PERFEITO||"
            "Em Kyoto, a divisão Nintendo EAD (liderada por Shigeru Miyamoto e Takashi Tezuka) tratava cada jogo primeiro como um brinquedo físico: antes de escrever história ou desenhar castelos, meses eram gastos aperfeiçoando a sensação de movimento em uma sala de testes vazia. "
            "Foi dessa filosofia que nasceram Super Mario World, A Link to the Past, F-Zero e Mario Kart — enquanto a divisão irmã R&D1, de Gunpei Yokoi, entregava ousadia e experimentação em Metroid, Kid Icarus e no próprio Game Boy.||"
            "SQUARE: DRAMA, MÚSICA E AMBIÇÃO CINEMATOGRÁFICA||"
            "Salva da falência em 1987 pelo sucesso inesperado de Final Fantasy, a Square se transformou nos anos 1990 na casa da narrativa épica e da direção de arte exuberante. "
            "Entre 1991 e 1996, o estúdio viveu uma das sequências criativas mais absurdas já registradas na indústria: Final Fantasy IV, V e VI, Secret of Mana, Chrono Trigger e Super Mario RPG saíram praticamente em fila, redefinindo o que histórias interativas podiam provocar emocionalmente.||"
            "CAPCOM E KONAMI: A DISCIPLINA DOS FLIPERAMAS||"
            "Capcom e Konami trouxeram para os consoles o rigor cinético dos fliperamas: controles instantâneos, leitura clara de inimigos, trilhas enérgicas e chefes memoráveis. "
            "A Capcom entregou Mega Man, Street Fighter II, Final Fight, Ghosts 'n Goblins e clássicos da Disney; a Konami respondeu com Castlevania, Contra, Gradius, Sunset Riders, Turtles in Time e International Superstar Soccer.||"
            "SEGA AM2, SONIC TEAM, TREASURE E RARE||"
            "A Sega cultivou uma cultura vibrante de inovação arcade (AM2 de Yu Suzuki) e velocidade estilosa (Sonic Team de Yuji Naka e Naoto Ohshima). "
            "E dois estúdios menores provaram que ousadia técnica não exigia tamanho: no Japão, ex-funcionários da Konami fundaram a Treasure (Gunstar Heroes, Alien Soldier), especialistas em chefes de múltiplas articulações impossíveis; na zona rural da Inglaterra, os irmãos Stamper transformaram uma fazenda na lendária Rare (Donkey Kong Country 1, 2 e 3), desafiando os limites visuais do Super Nintendo."
        ),
        "body_en": (
            "SMALL TEAMS, MONUMENTAL IMPACT||"
            "Before thousand-person blockbusters, classic masterpieces were forged by tight-knit teams of ten to thirty craftspeople sharing a single room—giving every iconic logo an unmistakable creative fingerprint.||"
            "NINTENDO EAD & R&D1: PLAY FIRST||"
            "Shigeru Miyamoto and Takashi Tezuka's EAD perfected raw toy-like movement feel before building worlds around it (Super Mario World, A Link to the Past), while Gunpei Yokoi's R&D1 championed daring innovation in Metroid and the Game Boy.||"
            "SQUARE'S UNRIVALED 1990S RUN||"
            "Rescued from bankruptcy by Final Fantasy in 1987, Square unleashed an astonishing streak between 1991 and 1996—Final Fantasy IV, V, and VI, Secret of Mana, Chrono Trigger, and Super Mario RPG—turning pixels into grand opera.||"
            "CAPCOM AND KONAMI: ARCADE DISCIPLINE||"
            "Both Japanese powerhouses infused home consoles with crisp arcade feel—Mega Man, Street Fighter II, and Final Fight from Capcom; Castlevania, Contra, Gradius, and ISS Deluxe from Konami.||"
            "SEGA, TREASURE, AND RARE||"
            "Sega blended Yu Suzuki's arcade showmanship with Sonic Team's velocity, ex-Konami rebels founded Treasure to stun Mega Drive owners with Gunstar Heroes, and England's Rare turned a rural farmhouse into the Silicon Graphics powerhouse behind Donkey Kong Country."
        ),
        "sources": "História dos Estúdios Japoneses e Britânicos (1983–2004)",
        "games": ["snes:Super Mario World", "snes:Chrono Trigger", "snes:Mega Man X", "sega:Gunstar Heroes", "snes:Donkey Kong Country", "snes:Super Castlevania IV"],
        "related": ["ex_16bit_wars", "ex_jrpg_golden", "ex_maestros_chiptune"]
    },
    {
        "id": "ex_zelda_evolution",
        "cat_en": "Franchise Chronicle", "cat_pt": "Crônica de Franquia", "era": "1986–2004",
        "brazil_track": False,
        "title_en": "The Evolution of The Legend of Zelda: From Hyrule to Handhelds",
        "title_pt": "A Evolução de The Legend of Zelda: De Hyrule aos Portáteis",
        "hook_en": "Inspired by Shigeru Miyamoto exploring caves and woods around Kyoto as a boy, Zelda transformed curiosity into gaming's most enduring adventure structure.",
        "hook_pt": "Inspirada nas explorações de infância de Shigeru Miyamoto por cavernas e bosques perto de Kyoto, Zelda transformou a curiosidade na estrutura mais duradoura de aventura dos games.",
        "body_pt": (
            "UMA LANTERNA E UMA CAVERNA EM KYOTO||"
            "Quando criança, Shigeru Miyamoto costumava caminhar sozinho pelas colinas e campos ao redor de Sonobe, nos arredores de Kyoto. "
            "Um dia encontrou uma caverna escura na floresta; sem coragem de entrar no primeiro dia, voltou mais tarde com uma lanterna improvisada e descobriu um mundo escondido que nunca mais esqueceu. "
            "The Legend of Zelda (1986) nasceu do desejo de engarrafar exatamente essa sensação de maravilha silenciosa: entregar ao jogador uma espada simples na primeira caverna ('It's dangerous to go alone! Take this.') e soltá-lo sem setas na tela para descobrir segredos por conta própria.||"
            "A CORAGEM EXPERIMENTAL DE ZELDA II||"
            "Em vez de repetir a fórmula segura, Zelda II: The Adventure of Link (1987) ousou trocar a câmera superior por combates laterais técnicos com espada, escudo alto/baixo, pontos de experiência e cidades vivas. "
            "Apesar de dividir opiniões pela dificuldade implacável, trouxe elementos duradouros como vilarejos cheios de habitantes, magias e a icônica sombra Dark Link.||"
            "A LINK TO THE PAST: O MOLDE ETERNO DE 1991||"
            "No Super Nintendo, The Legend of Zelda: A Link to the Past (1991) estabeleceu o arquétipo que moldaria a série — e dezenas de outros jogos — pelas três décadas seguintes. "
            "A chuva dramática na noite de abertura, o som metálico da Master Sword sendo erguida na floresta de Lost Woods e a revelação brilhante dos dois mundos paralelos (Light World e Dark World), onde alterar algo em uma realidade transformava a outra, criaram uma das arquiteturas de aventura mais perfeitas já feitas.||"
            "SONHOS E ESTAÇÕES NO BOLSO: GAME BOY E GBC||"
            "No Game Boy monocromático, Link's Awakening (1993) trocou Hyrule pela ilha misteriosa de Koholint, combinando humor surreal, minigames encantadores e um final melancólico inesquecível sobre o Peixe dos Ventos. "
            "Em 2001, a equipe da Flagship (ligada à Capcom, liderada por Hidemaro Fujibayashi) criou a dupla ambiciosa Oracle of Seasons e Oracle of Ages no Game Boy Color — dois jogos completos que se conectavam por senhas para revelar o verdadeiro final secreto.||"
            "THE MINISH CAP: O ENCANTAMENTO DE 32 BITS||"
            "Coroando a era 2D no Game Boy Advance em 2004, The Legend of Zelda: The Minish Cap uniu a arte radiante da Capcom com a mecânica criativa de encolher Link ao tamanho de um inseto, revelando vilas inteiras dentro de troncos de árvores e poças d'água — provando que Hyrule sempre cabe no tamanho da imaginação."
        ),
        "body_en": (
            "A LANTERN AND A CAVE OUTSIDE KYOTO||"
            "As a boy in rural Kyoto, Shigeru Miyamoto stumbled upon a hidden cave, returning days later with a homemade lantern to step inside. "
            "The Legend of Zelda (1986) bottled that exact thrill—handing players a wooden sword ('It's dangerous to go alone!') and trusting their curiosity across an open Hyrule.||"
            "ZELDA II'S BOLD EXPERIMENT||"
            "Rather than playing safe, Zelda II: The Adventure of Link (1987) leaped into side-scrolling swordsmanship, bustling towns, magic spells, and Dark Link—introducing tropes still echoed decades later.||"
            "A LINK TO THE PAST: THE 1991 BLUEPRINT||"
            "Opening in a dramatic rainstorm, SNES masterpiece A Link to the Past (1991) defined Zelda's grand structure: multi-floor puzzle dungeons, the Master Sword in the Lost Woods, and the ingenious interplay of Light and Dark Worlds.||"
            "POCKET DREAMS ON GAME BOY AND COLOR||"
            "Link's Awakening (1993) traded Hyrule for surreal, heartbreaking Koholint Island, while Capcom's Flagship crafted twin linked quests in 2001's Oracle of Seasons and Oracle of Ages.||"
            "THE MINISH CAP'S 2D CROWN||"
            "Crowning 2D Zelda on GBA in 2004, The Minish Cap let Link shrink to insect size—turning tree stumps and puddles into vibrant miniature worlds bursting with Capcom sprite artistry."
        ),
        "sources": "Hyrule Historia · Entrevistas Shigeru Miyamoto, Takashi Tezuka & Hidemaro Fujibayashi",
        "games": ["snes:Link to the Past", "gb:Link's Awakening", "gba:The Minish Cap", "nes:The Legend of Zelda", "gb:Oracle of Seasons", "gb:Oracle of Ages"],
        "related": ["ex_nes_rebirth", "ex_portable_adventures", "ex_mario_evolution"]
    },
    {
        "id": "ex_mario_evolution",
        "cat_en": "Franchise Chronicle", "cat_pt": "Crônica de Franquia", "era": "1985–2003",
        "brazil_track": False,
        "title_en": "The Evolution of Mario: From Platforming to Kart and RPG",
        "title_pt": "A Evolução de Mario: Da Plataforma ao Kart e ao RPG",
        "hook_en": "How a 16-pixel carpenter turned plumber became gaming's ultimate creative playground—constantly reinventing platforming, racing, puzzle, and RPG design.",
        "hook_pt": "Como um pequeno herói de macacão se tornou o maior laboratório criativo dos videogames — reinventando sem parar a plataforma, a corrida, o quebra-cabeça e o RPG.",
        "body_pt": (
            "DO FLIPERAMA AO REINO DOS COGUMELOS||"
            "Mario nasceu em 1981 em Donkey Kong como 'Jumpman' — bigode para destacar o rosto sem boca desenhada, boné porque cabelo animado era difícil demais nos 8 bits e macacão colorido para deixar claro o movimento dos braços. "
            "Quatro anos depois, Super Mario Bros. (1985) transformou esse herói simples no rosto mundial dos videogames. "
            "Curiosamente, no Ocidente a sequência de 1988 (Super Mario Bros. 2) foi uma adaptação criativa de Doki Doki Panic que nos apresentou o hábito de arrancar nabos do chão, quatro personagens jogáveis distintos (incluindo Peach flutuando) e vilões eternos como Shy Guy e Birdo.||"
            "SUPER MARIO BROS. 3 E SUPER MARIO WORLD: O ÁPICE 2D||"
            "Super Mario Bros. 3 (1988 no Japão / 1990 nos EUA) foi um terremoto cultural: mapa de mundos temáticos, inventário de poderes, a cauda de guaxinim para voar, as fases nos navios voadores dos Koopalings e o visual teatral de cortina aberta. "
            "No Super Nintendo, Super Mario World (1990) levou essa maestria ao extremo com a estreia de Yoshi, o mundo conectado de Dinosaur Land e 96 saídas secretas escondidas atrás de chaves e blocos coloridos — um jogo tão polido que muitos ainda o consideram o melhor título de lançamento da história dos consoles.||"
            "YOSHI'S ISLAND: A CORAGEM DE MUDAR A ARTE||"
            "Quando o público esperava um estilo pré-renderizado parecido com Donkey Kong Country, Shigeru Miyamoto e equipe tomaram o caminho oposto em Super Mario World 2: Yoshi's Island (1995): criaram um livro ilustrado vivo com traços de giz de cera, aquarela e animações artesanais que parecem recém-saídas de um estúdio de animação tradicional até hoje.||"
            "MAIS QUE PLATAFORMA: KART, PUZZLE E RPG||"
            "A genialidade da Nintendo foi usar Mario como passaporte amigável para apresentar novos gêneros ao grande público. "
            "Dr. Mario (1990) conquistou fãs de puzzle; Super Mario Kart (1992) criou o fenômeno das corridas com itens; Super Mario RPG: Legend of the Seven Stars (1996, com a Square) trouxe humor brilhante e golpes temporizados aos RPGs — semente direta de Mario & Luigi: Superstar Saga no Game Boy Advance (2003), onde os dois irmãos atacam em dueto hilário.||"
            "UM VOCABULÁRIO QUE TODO MUNDO ENTENDE||"
            "Do primeiro pulo no Goomba ao som cristalino da moeda coletada, a linhagem de Mario é o fio condutor mais alegre da história dos videogames — sempre familiar, mas nunca acomodado."
        ),
        "body_en": (
            "FROM ARCADE JUMPMAN TO GLOBAL ICON||"
            "Mario's mustache, cap, and overalls were born from 1981 hardware constraints—yet by Super Mario Bros. (1985), he became gaming's universal ambassador. Even the West's quirky Super Mario Bros. 2 (adapted from Doki Doki Panic) enriched the series forever with playable Peach, Toad, and Shy Guys.||"
            "THE 2D SUMMIT: MARIO 3 AND SUPER MARIO WORLD||"
            "Super Mario Bros. 3 (1988/90) wowed players with overworld maps, Koopalings' airships, and raccoon flight, before Super Mario World (1990) launched the SNES with Yoshi, Cape flight, and 96 interconnected exits.||"
            "YOSHI'S ISLAND: HAND-DRAWN DEFIANCE||"
            "Rather than chasing CGI trends in 1995, Yoshi's Island doubled down on hand-drawn crayon and watercolor artistry that still looks breathtaking thirty years on.||"
            "THE GATEWAY TO EVERY GENRE||"
            "Mario became Nintendo's joyful passport into new worlds: Dr. Mario in puzzles, Super Mario Kart inventing party racing, Square's Super Mario RPG introducing timed-hit comedy, and GBA's Mario & Luigi: Superstar Saga perfecting brotherly RPG teamwork.||"
            "JOY IN MOTION||"
            "From a single coin chime to a soaring cape dive, Mario remains gaming's purest celebration of playful discovery."
        ),
        "sources": "Nintendo EAD Archives · Entrevistas Shigeru Miyamoto & Takashi Tezuka",
        "games": ["snes:Super Mario World", "nes:Super Mario Bros. 3", "snes:Yoshi's Island", "snes:Super Mario Kart", "snes:Super Mario RPG", "gba:Mario & Luigi"],
        "related": ["ex_nes_rebirth", "ex_platformer_craft", "ex_arcade_racers"]
    },
    {
        "id": "ex_sonic_evolution",
        "cat_en": "Franchise Chronicle", "cat_pt": "Crônica de Franquia", "era": "1991–2004",
        "brazil_track": True,
        "title_en": "The Evolution of Sonic: Speed, Physics, and Identity",
        "title_pt": "A Evolução de Sonic: Velocidade, Física e Identidade",
        "hook_en": "How Yuji Naka, Naoto Ohshima, and Hirokazu Yasuhara turned rolling physics, loops, and a single gold ring into Sega's electric global icon.",
        "hook_pt": "Como Yuji Naka, Naoto Ohshima e Hirokazu Yasuhara transformaram física de rampas, loops e um único anel dourado no ícone elétrico mundial da Sega.",
        "body_pt": (
            "A MISSÃO DE CRIAR UM RIVAL PARA MARIO||"
            "Em 1990, a Sega sabia que o Mega Drive precisava de um rosto inesquecível para enfrentar o domínio da Nintendo. "
            "Um concurso interno gerou dezenas de rascunhos — coelhos, cães, até um senhor de bigode de pijama que mais tarde viraria o vilão Dr. Robotnik. "
            "O artista Naoto Ohshima desenhou um ouriço azul pontiagudo inspirado no ritmo de desenhos clássicos como Felix the Cat e tênis vermelhos inspirados na capa de Bad de Michael Jackson. "
            "Enquanto isso, o programador prodígio Yuji Naka criou um motor revolucionário onde o terreno tinha ângulos reais de inclinação e gravidade centrípeta — permitindo que um personagem rolasse em bola por loops de 360 graus a 60 quadros por segundo.||"
            "UM BOTÃO, UM ANEL E PURA ELEGÂNCIA||"
            "O brilhantismo de Sonic the Hedgehog (1991) ia muito além da velocidade: qualquer botão do controle fazia a mesma ação (pular), tornando o jogo acessível em um segundo. "
            "Mais genial ainda era o sistema de anéis: enquanto Sonic carregasse um único anel dourado, um erro não significava morte instantânea — os anéis se espalhavam brilhando pela tela e podiam ser recuperados em pânico. "
            "Essa rede de segurança incentivava o jogador a arriscar velocidade sem medo, enquanto o level designer Hirokazu Yasuhara construía fases em vários andares onde habilidade era premiada com rotas aéreas vertiginosas.||"
            "SONIC 2, SONIC 3 & KNUCKLES: A TRILOGIA IMPARÁVEL||"
            "Em 1992, Sonic the Hedgehog 2 explodiu em escala global (lançado no famoso 'Sonic 2sday'), apresentando Miles 'Tails' Prower, o golpe instantâneo Spin Dash, modo competitivo em tela dividida e zonas icônicas como Chemical Plant e Casino Night. "
            "Em 1994, a Sega realizou uma proeza de hardware única com a tecnologia 'Lock-On' de Sonic & Knuckles: encaixar o cartucho de Sonic 3 no topo do cartucho de Sonic & Knuckles fundia os dois jogos em uma única epopeia gigantesca com três personagens jogáveis, narrativa sem palavras, saves por bateria e o confronto final no espaço em Doomsday Zone.||"
            "SONIC NOS 8 BITS E NO GAME BOY ADVANCE||"
            "Muita gente esquece que o Master System e o Game Gear receberam versões completamente próprias de Sonic desenvolvidas pela Ancient (de Yuzo Koshiro) e pela Aspect — com fases originais como Bridge Zone e Jungle Zone, amadíssimas no Brasil pela Tec Toy. "
            "Uma década depois, quando a Sega passou a publicar jogos em consoles da antiga rival Nintendo, a Dimps entregou a energética trilogia Sonic Advance (2001–2004) no GBA, mantendo viva a chama da velocidade 2D em pixels nítidos.||"
            "VELOCIDADE COM ALMA E MÚSICA||"
            "Do sintetizador inesquecível de Masato Nakamura em Green Hill Zone ao groove de IceCap Zone, Sonic provou que atitude, cor e física bem programada nunca saem de moda."
        ),
        "body_en": (
            "THE QUEST TO RIVAL MARIO||"
            "Seeking a breakout mascot in 1990, Sega's Naoto Ohshima designed a sleek blue hedgehog with red sneakers while programmer Yuji Naka engineered true slope-angle physics capable of hurling a curled-up hero through 360-degree loops at 60 FPS.||"
            "ONE BUTTON, ONE RING, PURE GENIUS||"
            "Sonic the Hedgehog (1991) was deceptively brilliant: every face button jumped, and carrying even a single gold ring prevented instant death—scattering rings across the screen to encourage fearless speed through Hirokazu Yasuhara's multi-tiered stages.||"
            "SONIC 2 AND LOCK-ON PERFECTION||"
            "Sonic 2 (1992) debuted Tails, the Spin Dash, and Chemical Plant Zone, before 1994's ingenious Lock-On cartridge physically stacked Sonic 3 atop Sonic & Knuckles—uniting both carts into one monumental 16-bit epic.||"
            "8-BIT CLASSICS AND GBA REVIVAL||"
            "Master System and Game Gear received bespoke 8-bit Sonic adventures beloved across Brazil, and a decade later Dimps revived pure 2D speed in the crisp Sonic Advance trilogy on Game Boy Advance.||"
            "TIMELESS VELOCITY||"
            "Paired with Masato Nakamura's unforgettable melodies, Sonic proved crisp physics and bold personality stay electric forever."
        ),
        "sources": "História Sonic Team · Entrevistas Yuji Naka, Naoto Ohshima & Hirokazu Yasuhara",
        "games": ["sega:Sonic the Hedgehog", "sega:Sonic the Hedgehog 2", "sega:Sonic 3", "sega:Sonic & Knuckles", "SMS:Sonic the Hedgehog", "gba:Sonic Advance"],
        "related": ["ex_16bit_wars", "ex_tectoy_master", "ex_ym2612_synth"]
    },
    {
        "id": "ex_hidden_gems",
        "cat_en": "Curator Picks", "cat_pt": "Curadoria Especial", "era": "1988–2005",
        "brazil_track": False,
        "title_en": "Hidden Gems: Extraordinary Classics That Slipped Under the Radar",
        "title_pt": "Joias Esquecidas: Grandes Jogos que Passaram Despercebidos",
        "hook_en": "Beyond the household franchises wait daring experiments—from Treasure's explosive run-and-gun to comic-book pages come alive and late-gen miracles.",
        "hook_pt": "Além das franquias famosas existem tesouros ousados — da ação explosiva da Treasure às páginas de HQ vivas e milagres técnicos do fim da geração.",
        "body_pt": (
            "ALÉM DOS NOMES ÓBVIOS DA PRATELEIRA||"
            "Todo mundo conhece Mario, Sonic, Zelda e Street Fighter. Mas a verdadeira recompensa de explorar um acervo de mais de seis mil jogos está em abrir um título de capa curiosa que passou batido nas revistas da época — e descobrir uma obra de arte que rivaliza com os maiores campeões de venda. "
            "Muitas dessas joias sofreram com tiragens pequenas, lançamento tardio no fim da vida do console ou falta de marketing no Ocidente, mas envelheceram com frescor impressionante.||"
            "GUNSTAR HEROES E RISTAR: O BRILHO TÉCNICO DO MEGA DRIVE||"
            "Em 1993, um pequeno estúdio novato formado por ex-desenvolvedores da Konami — a Treasure — lançou Gunstar Heroes no Mega Drive. "
            "Misturando quatro tipos de tiro combináveis em quatorze armas diferentes, arremessos corpo a corpo e chefes gigantes articulados como o memorável Seven Force, o jogo parecia rodar em um hardware de geração seguinte. "
            "Dois anos depois, em 1995, a própria Sonic Team lançou Ristar, um plataforma radiante de uma estrela que escala e golpeia inimigos com braços elásticos — injustamente ofuscado pela chegada do Saturn.||"
            "COMIX ZONE E DEMON'S CREST: ESTÉTICA SEM IGUAL||"
            "No mesmo ano de 1995, Comix Zone (Sega Technical Institute) realizou uma das ideias visuais mais criativas dos 16 bits: o quadrinista Sketch Turner fica preso dentro da própria história em quadrinhos, saltando literalmente de um quadro para o outro enquanto uma mão gigante desenha inimigos na página ao vivo. "
            "No Super Nintendo, Demon's Crest (Capcom, 1994) deu protagonismo à gárgula Firebrand em uma aventura gótica sombria, com transformações elementais, exploração não linear e múltiplos finais — um clássico cult reverenciado até hoje.||"
            "TERRANIGMA, HAGANE E TREASURES DO SNES||"
            "No Super Nintendo, Terranigma (1995, Quintet) jamais foi lançado oficialmente nos Estados Unidos, saindo apenas no Japão e na Europa — privando metade do mundo de um dos RPGs de ação mais emocionantes e filosóficos já escritos, sobre um jovem que literalmente ressuscita continentes, animais e a civilização humana. "
            "Ao lado dele brilham joias como Cybernator (ação pesada com mechas), Hagane (ninjas cibernéticos de precisão implacável) e Space Megaforce (Aleste), um dos melhores jogos de nave dos 16 bits.||"
            "PÉROLAS PORTÁTEIS: DRILL DOZER, TAILS ADVENTURE E BIONIC COMMANDO||"
            "Nos portáteis, o garimpo é ainda mais rico: Drill Dozer (2005, da própria Game Freak no GBA) brilha com uma furadeira de marchas viciante; Tails Adventure no Game Gear transforma o amigo de Sonic em uma aventura estilo Metroid cheia de engenhocas; e Astro Boy: Omega Factor (Treasure, GBA) mistura ação furiosa com respeito emocionante à obra de Osamu Tezuka."
        ),
        "body_en": (
            "BEYOND THE HOUSEHOLD NAMES||"
            "Everyone knows Mario, Sonic, and Zelda—yet the purest joy of browsing a deep archive is stumbling upon overlooked late-gen masterpieces that suffered from small print runs or quiet marketing.||"
            "GUNSTAR HEROES AND RISTAR ON MEGA DRIVE||"
            "In 1993, ex-Konami studio Treasure stunned Mega Drive owners with Gunstar Heroes—combinable weapons, frantic co-op, and articulated multi-part bosses like Seven Force. Two years later, Sonic Team's elastic-armed Ristar dazzled as a 16-bit swan song.||"
            "COMIX ZONE AND DEMON'S CREST||"
            "Sega's Comix Zone (1995) trapped artist Sketch Turner inside live comic-book panels as enemies were inked onto the page in real time, while Capcom's Demon's Crest (1994) delivered dark gothic exploration and multiple endings on SNES.||"
            "TERRANIGMA AND LOST 16-BIT TREASURES||"
            "Never officially released in North America, Quintet's Terranigma (1995) stands among the most poignant action-RPGs ever made, joined by cult gems like Cybernator, Hagane, and Space Megaforce.||"
            "PORTABLE GEMS WORTH UNEARTHING||"
            "Game Freak's Drill Dozer (GBA), Treasure's Astro Boy: Omega Factor (GBA), and Game Gear's inventive Tails Adventure prove greatness hides far beyond the front shelf."
        ),
        "sources": "Curadoria Editorial Curator OS · Arquivo Treasure, Quintet, Capcom & Sega Technical Institute",
        "games": ["sega:Gunstar Heroes", "sega:Ristar", "sega:Comix Zone", "snes:Demon's Crest", "snes:Terranigma", "gba:Drill Dozer", "gba:Astro Boy"],
        "related": ["ex_studios", "ex_portable_adventures", "ex_tactics_turn"]
    },
    {
        "id": "ex_tactics_turn",
        "cat_en": "Strategy & Tactics", "cat_pt": "Estratégia e Tática", "era": "1990–2005",
        "brazil_track": False,
        "title_en": "Turn-Based Mastery: From Shining Force to Fire Emblem & Advance Wars",
        "title_pt": "Tática em Turnos: De Shining Force a Fire Emblem e Advance Wars",
        "hook_en": "Grid positioning, weapon triangles, and dramatic battle close-ups: how strategy-RPGs invented the addictive art of 'just one more turn' on consoles and handhelds.",
        "hook_pt": "Posicionamento em grade, triângulo de armas e cenas dramáticas de combate: como os RPGs táticos inventaram o vício delicioso de 'só mais um turno' nos consoles e portáteis.",
        "body_pt": (
            "XADREZ COM ALMA DE AVENTURA||"
            "No início dos anos 1990, jogos de estratégia eram vistos como um território árido de planilhas e mapas militares restrito aos computadores. "
            "Estúdios japoneses mudaram essa percepção para sempre ao fundir a tensão cerebral do tabuleiro em grade com personagens carismáticos, evolução de classes e animações espetaculares de ataque quando duas unidades se encontravam frente a frente.||"
            "SHINING FORCE: A PORTA DE ENTRADA DA SEGA||"
            "Em 1992, a Climax e a Sonic! Software Planning (futura Camelot) trouxeram Shining Force ao Mega Drive — seguido em 1993 pelo ainda maior Shining Force II. "
            "O segredo do seu encanto era o equilíbrio perfeito: entre batalhas táticas vibrantes, você caminhava livremente por cidades, conversava com moradores, recrutava aliados inesperados (de centauros cavaleiros a um polvo lutador e um pássaro samurai!) e promovia seus heróis sem a punição brutal de perder personagens para sempre.||"
            "FIRE EMBLEM E O PESO DE CADA ESCOLHA||"
            "Nascida no Famicom em 1990 pelas mãos da Intelligent Systems, a série Fire Emblem seguiu o caminho oposto e mais dramático: cada unidade do seu exército tinha nome, história e morte permanente. "
            "Perder um cavaleiro ou arqueiro por um movimento descuidado significava encarar o resto da guerra sem ele — ou reiniciar o capítulo inteiro. "
            "Após brilhar exclusivamente no Japão nos anos 90 com joias como Genealogy of the Holy War e Thracia 776, a série finalmente chegou ao Ocidente no Game Boy Advance em 2003 (Fire Emblem e The Sacred Stones), conquistando uma legião apaixonada com animações de combate em pixel art que estão entre as mais bonitas já feitas.||"
            "ADVANCE WARS E FINAL FANTASY TACTICS ADVANCE||"
            "Em 2001, a mesma Intelligent Systems transformou o GBA em máquina viciante de estratégia pura com Advance Wars — cores solares, comandantes carismáticos com poderes especiais, fog of war e partidas rápidas que criaram o lema 'só mais um turno antes de dormir'. "
            "Logo depois, a Square trouxe Final Fantasy Tactics Advance (2003), somando dezenas de profissões combináveis e centenas de horas de estratégia portátil — enquanto no SNES, Tactics Ogre e Ogre Battle já haviam mostrado a profundidade política que o gênero podia alcançar.||"
            "FEITO SOB MEDIDA PARA PORTÁTEIS||"
            "Sem depender de reflexos de milissegundos, jogos táticos em turnos brilham como poucos em um portátil: você pode pausar no meio de um turno, pensar na próxima jogada com calma e saborear cada vitória conquistada com inteligência."
        ),
        "body_en": (
            "CHESS WITH ADVENTURE'S HEART||"
            "Japanese developers transformed dry PC wargaming into one of console gaming's most beloved genres by pairing grid tactics with charismatic heroes, class promotions, and dramatic close-up battle animations.||"
            "SHINING FORCE: SEGA'S WELCOMING CLASSIC||"
            "Shining Force (1992) and Shining Force II (1993) on Mega Drive blended vibrant grid warfare with traditional town exploration and unforgettable allies—from centaur knights to samurai birds—making tactics joyful and approachable.||"
            "FIRE EMBLEM: EVERY MOVE MATTERS||"
            "Created by Intelligent Systems in 1990, Fire Emblem raised emotional stakes with named heroes and permanent death. After a legendary Japan-only 90s run, its 2003 GBA Western debut stunned players with dazzling pixel battle animations and razor-sharp weapon-triangle strategy.||"
            "ADVANCE WARS AND FINAL FANTASY TACTICS ADVANCE||"
            "Intelligent Systems' Advance Wars (2001) perfected pure, sunlit 'one-more-turn' tactics on GBA, while Square's Final Fantasy Tactics Advance offered hundreds of hours of job-system depth alongside SNES trailblazer Ogre Battle.||"
            "MADE FOR HANDHELD PLAY||"
            "Thoughtful, pausable anytime, and deeply rewarding, turn-based tactics remain a natural fit for pocket consoles."
        ),
        "sources": "Arquivo Intelligent Systems / Camelot / Quest / Square",
        "games": ["sega:Shining Force II", "gba:Fire Emblem", "gba:Advance Wars", "gba:Final Fantasy Tactics Advance", "sega:Shining Force", "snes:Ogre Battle"],
        "related": ["ex_jrpg_golden", "ex_portable_adventures", "ex_hidden_gems"]
    },
]
print("Part 1 module loaded:", len(EXHIBITIONS_PART1))
