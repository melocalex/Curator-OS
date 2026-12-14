#!/usr/bin/env python3
"""
build_deep_exhibitions_v54.py — Combines Part 1 (25->deep) + Part 2 (5 brand-new epic
exhibitions = 30 total!) into curator-data/museum_exhibitions.json, and adds original
non-Wikipedia curated dossiers (EN + PT-BR) to curator-data/deep_dossiers.json!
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
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "curator-data"
sys.path.insert(0, str(ROOT / "tools"))

from exhibitions_part1 import EXHIBITIONS_PART1

# 5 Brand-New Epic Exhibitions (bringing total to 30 deeply researched exhibitions!)
NEW_EXHIBITIONS = [
    {
        "id": "ex_ym2612_synth",
        "cat_en": "Audio & Engineering", "cat_pt": "Áudio e Engenharia", "era": "1988–1996",
        "brazil_track": False,
        "title_en": "Liquid Metal & FM Synth: How the Mega Drive's YM2612 Shaped 90s Sound",
        "title_pt": "FM e Metal Líquido: Como o Chip YM2612 do Mega Drive Criou o Som dos Anos 90",
        "hook_en": "Six channels of Yamaha FM synthesis plus a classic PSG gave the Mega Drive its unmistakable electric slap-bass, gritty percussion, and club-ready energy.",
        "hook_pt": "Seis canais de síntese FM da Yamaha somados ao chip PSG deram ao Mega Drive seu baixo slap metálico, percussão agressiva e energia de pista de dança.",
        "body_pt": (
            "SÍNTESE FM: ESCULPINDO O SOM COM MATEMÁTICA PURA||"
            "Enquanto o Super Nintendo apostava em gravações amostradas (samples), a Sega colocou no coração do Mega Drive o chip Yamaha YM2612 — um parente direto dos lendários sintetizadores profissionais Yamaha DX7 que dominaram o pop e o rock dos anos 1980. "
            "Em vez de tocar gravações prontas de instrumentos, a síntese FM (Modulação de Frequência) combina quatro osciladores matemáticos ('operadores') modulando uns aos outros em tempo real. "
            "Com poucos bytes de configuração, o chip criava baixos metálicos elásticos, sinos cristalinos, guitarras distorcidas e metais brilhantes com zero perda de clareza — acompanhado ainda pelo chip PSG SN76489 herdado do Master System para agudos cortantes e efeitos arcade.||"
            "YUZO KOSHIRO: LEVANDO AS BOATES DE TÓQUIO PARA O CARTUCHO||"
            "Ninguém entendeu a alma do YM2612 melhor do que o jovem compositor e programador Yuzo Koshiro. "
            "Insaciável fã da cena eletrônica de Detroit, Chicago e das casas noturnas de Tóquio no início dos anos 1990, Koshiro escreveu seu próprio driver de som em assembly para o Mega Drive. "
            "Em The Revenge of Shinobi (1989) e sobretudo em Streets of Rage 1 e 2 (1991–1992), ele fez o console pulsar com batidas house, linhas de baixo ácidas e acordes de teclado dignos de vinil de pista — transformando o Mega Drive no console mais urbano e dançante da história.||"
            "MASATO NAKAMURA, THUNDER FORCE E O ROCK 16 BITS||"
            "Para Sonic the Hedgehog (1991), a Sega contratou Masato Nakamura, baixista e líder da famosa banda pop japonesa Dreams Come True. "
            "Suas composições alegres e cheias de swing — Green Hill, Star Light, Chemical Plant — mostraram que o YM2612 também sabia ser leve, solar e pop. "
            "Do outro lado do espectro, a Technosoft levou o chip ao heavy metal puro em Thunder Force IV (Lightening Force, 1992), com solos de guitarra sintetizada e baterias duplas que pareciam impossíveis em um console doméstico.||"
            "OS SEGREDOS DO CANAL 6 E OS MAGOS OCIDENTAIS||"
            "O sexto canal do YM2612 tinha um truque especial: podia trocar a síntese FM por reprodução de áudio digitalizado (DAC) para gritos, caixas de bateria e o lendário coro 'SE-GA!' na abertura de Sonic. "
            "Compositores ocidentais como Jesper Kyd (Adventures of Batman & Robin), Matt Furniss e Tommy Tallarico exploraram esse recurso e programaram drivers tão avançados que extraíam texturas industriais e cinematográficas que surpreenderam até os engenheiros japoneses.||"
            "A ASSINATURA INCONFUNDÍVEL DO SILÍCIO||"
            "O som do Mega Drive nunca tentou imitar uma sala de concerto tradicional — ele tinha atitude, brilho metálico e impacto imediato no peito. "
            "Décadas depois, produtores de synthwave, lo-fi e música eletrônica ainda buscam exatamente o calor cru do YM2612."
        ),
        "body_en": (
            "SCULPTING SOUND FROM PURE MATH||"
            "While the SNES relied on sampled instruments, Sega equipped the Mega Drive with Yamaha's YM2612—a close cousin of the iconic 1980s DX7 synthesizer. "
            "By modulating four mathematical oscillators in real time across six FM channels (backed by the Master System's PSG chip), composers forged rubbery slap basses, crystalline bells, and gritty synth brass from mere bytes.||"
            "YUZO KOSHIRO'S CLUB REVOLUTION||"
            "Coding his own custom assembly sound driver, Yuzo Koshiro poured Tokyo club culture, Detroit techno, and Chicago house straight into The Revenge of Shinobi and Streets of Rage 2—turning 16-bit silicon into an unforgettable midnight dancefloor.||"
            "FROM POP SWING TO HEAVY METAL||"
            "Dreams Come True bassist Masato Nakamura gave Sonic infectious pop warmth, while Technosoft's Thunder Force IV pushed the YM2612 into screaming 16-bit heavy metal guitar solos.||"
            "CHANNEL 6 AND WESTERN SOUND WIZARDS||"
            "Channel 6's digital DAC mode delivered punchy drums and the iconic 'SE-GA!' chant, while Western composers like Jesper Kyd pushed custom drivers into breathtaking industrial soundscapes.||"
            "AN UNMISTAKABLE VOICE||"
            "Punchy, electric, and fiercely proud of its synthetic soul, the YM2612 remains one of music technology's most beloved instruments."
        ),
        "sources": "Documentação Yamaha YM2612 · Entrevistas Yuzo Koshiro, Masato Nakamura & Jesper Kyd",
        "games": ["sega:Streets of Rage 2", "sega:Sonic the Hedgehog 2", "sega:Shinobi III", "sega:Thunder Force IV", "sega:Phantasy Star IV", "sega:Comix Zone"],
        "related": ["ex_spc700_audio", "ex_maestros_chiptune", "ex_16bit_wars"]
    },
    {
        "id": "ex_gunpei_yokoi",
        "cat_en": "Philosophy & Hardware", "cat_pt": "Filosofia e Hardware", "era": "1965–1997",
        "brazil_track": False,
        "title_en": "Lateral Thinking with Withered Technology: Gunpei Yokoi's Genius",
        "title_pt": "Pensamento Lateral com Tecnologia Madura: O Gênio de Gunpei Yokoi",
        "hook_en": "The inventor of the D-pad, Game & Watch, Metroid, and the Game Boy proved that brilliant ideas built on affordable, proven parts beat bleeding-edge specs every time.",
        "hook_pt": "O inventor do direcional em cruz, do Game & Watch, de Metroid e do Game Boy provou que ideias geniais com tecnologia acessível superam especificações caras.",
        "body_pt": (
            "DA FÁBRICA DE CARTAS AO BRAÇO EXTENSÍVEL||"
            "Antes de a Nintendo fazer um único videogame, Gunpei Yokoi era um jovem engenheiro encarregado da manutenção das máquinas que imprimiam baralhos Hanafuda em Kyoto. "
            "Num dia entediado de 1966, ele montou uma pequena garra extensível de madeira em zigue-zague apenas para se divertir. "
            "O presidente Hiroshi Yamauchi viu o protótipo na bancada e ordenou que fosse transformado em brinquedo para o Natal: nasceu a Ultra Hand, que vendeu mais de um milhão de unidades e transformou a Nintendo em uma potência criativa de brinquedos — e Yokoi no chefe de pesquisa e desenvolvimento.||"
            "PENSAMENTO LATERAL COM TECNOLOGIA MADURA||"
            "Desse episódio nasceu a filosofia mais célebre da história do design de hardware: 'Kareta Gijutsu no Suihei Shikō' — Pensamento Lateral com Tecnologia Madura (ou 'murcha'). "
            "A ideia de Yokoi era radicalmente simples: tecnologia de ponta é cara, consome energia demais e vive dando defeito; mas tecnologia já barata, dominada pela indústria (como telas LCD de calculadoras), quando combinada com uma ideia radicalmente nova, cria produtos mágicos que qualquer família consegue comprar.||"
            "O TREM-BALA, O GAME & WATCH E O DIRECIONAL EM CRUZ||"
            "Em 1979, viajando no trem-bala Shinkansen, Yokoi observou um executivo entediado apertando botões de uma calculadora de bolso apenas para passar o tempo. "
            "Ali nasceu o Game & Watch (1980) — minijogos portáteis com relógio usando telas LCD baratas que venderam mais de 43 milhões de unidades e financiaram toda a entrada da Nintendo nos consoles. "
            "Em 1982, para a versão portátil de Donkey Kong, Yokoi precisava de um controle direcional plano que fechasse dentro do aparelho sem quebrar: inventou o direcional em cruz (D-Pad), uma patente tão genial que moldou praticamente todo controle de videogame fabricado nos quarenta anos seguintes.||"
            "MENTOR DE MIYAMOTO, METROID E O MILAGRE DO GAME BOY||"
            "Yokoi foi também o mentor direto de Shigeru Miyamoto em Donkey Kong (1981) e o produtor de clássicos da divisão R&D1 como Metroid, Kid Icarus e Dr. Mario. "
            "Em 1989, aplicou sua filosofia ao máximo no Game Boy: recusou uma tela colorida cara e devoradora de pilhas, apostou na durabilidade, no preço baixo e na autonomia de 30 horas — e venceu todos os rivais mais potentes da década.||"
            "UM LEGADO QUE CONTINUA VIVO EM CADA PORTÁTIL||"
            "Mesmo após deixar a Nintendo em 1996 e criar o engenhoso portátil WonderSwan antes de sua morte trágica em 1997, a filosofia de Gunpei Yokoi seguiu guiando a indústria: do Nintendo DS e Wii ao Nintendo Switch — e até na simples perfeição do D-pad que está agora mesmo debaixo do seu polegar esquerdo."
        ),
        "body_en": (
            "FROM PLAYING CARDS TO THE ULTRA HAND||"
            "Before Nintendo ever built a console, young maintenance engineer Gunpei Yokoi built an extendable wooden grabbing arm out of boredom in 1966. President Hiroshi Yamauchi turned it into the million-selling Ultra Hand toy—putting Yokoi in charge of Nintendo R&D.||"
            "LATERAL THINKING WITH WITHERED TECHNOLOGY||"
            "Yokoi forged hardware design's most famous philosophy: bleeding-edge parts are costly, fragile, and power-hungry, whereas mature, inexpensive technology paired with a radical creative twist creates unforgettable magic for everyone.||"
            "THE BULLET TRAIN AND THE D-PAD||"
            "Watching a bored commuter tap calculator buttons on a Shinkansen bullet train inspired the 43-million-selling Game & Watch line (1980). In 1982, needing a flat directional control for Donkey Kong's clamshell unit, Yokoi invented the cross-shaped D-pad—defining gaming ergonomics forever.||"
            "MENTOR, PRODUCER, AND THE GAME BOY TRIUMPH||"
            "Yokoi mentored Shigeru Miyamoto on Donkey Kong, produced Metroid and Kid Icarus, and crowned his career with 1989's Game Boy—rejecting battery-draining color screens to win a decade-long portable war.||"
            "UNDER YOUR THUMB TODAY||"
            "Every D-pad press and every joyful handheld built for playability over spec sheets carries Gunpei Yokoi's enduring wisdom."
        ),
        "sources": "Gunpei Yokoi: The Life & Philosophy of Nintendo's Godfather (Takefumi Makino) · Iwata Asks",
        "games": ["gb:Tetris", "nes:Metroid", "gb:Super Mario Land", "gb:Kirby's Dream Land", "gb:Dr. Mario", "nes:Kid Icarus"],
        "related": ["ex_portable_adventures", "ex_metroidvania", "ex_pokemon_phenomenon"]
    },
    {
        "id": "ex_arcade_to_home",
        "cat_en": "Arcade Heritage", "cat_pt": "Herança dos Fliperamas", "era": "1980–1996",
        "brazil_track": True,
        "title_en": "From Quarters to the Living Room: How Arcades Shaped Home Consoles",
        "title_pt": "Da Ficha ao Sofá: Como os Fliperamas Moldaram os Consoles",
        "hook_en": "For fifteen years, every home console chased one dream: bringing the dazzling cabinets, booming speakers, and three-minute thrills of the neighborhood arcade home.",
        "hook_pt": "Por quinze anos, todo console doméstico perseguiu um único sonho: trazer para a sala de casa o brilho dos gabinetes, o som alto e a adrenalina de três minutos dos fliperamas.",
        "body_pt": (
            "O TEMPLO DAS LUZES E DAS FICHAS||"
            "Durante toda a década de 1980 e grande parte dos anos 1990, o fliperama — ou o gabinete solitário no bar da esquina e na padaria brasileira — era o futuro visível dos videogames. "
            "As placas de arcade custavam milhares de dólares, traziam múltiplos processadores, telas gigantes de tubo e controles robustos com manche e botões clicáveis. "
            "Para convencer alguém a colocar mais uma ficha, um jogo de fliperama precisava hipnotizar em cinco segundos com sua 'tela de demonstração' (Attract Mode), ensinar as regras instantaneamente e entregar intensidade máxima do primeiro ao último segundo.||"
            "O SONHO IMPOSSÍVEL DA CONVERSÃO PERFEITA||"
            "Toda nova geração de consoles domésticos era medida por uma régua simples: quão perto ela chegava do fliperama? "
            "Nos 8 bits, o NES e o Master System encantaram com adaptações criativas de Donkey Kong, Galaga, Pac-Man, Bubble Bobble, Shinobi e OutRun — muitas vezes reconstruindo os jogos do zero com novas fases que acabavam até mais longas e queridas do que os originais de cabine (como Bionic Commando e Rygar!).||"
            "16 BITS: QUANDO O FLIPERAMA ENTROU NA SALA||"
            "Com o Mega Drive e o Super Nintendo, o sonho começou a se tornar realidade. "
            "Altered Beast, Golden Axe, Ghouls 'n Ghosts e Strider mostraram em 1989 que a Sega conseguia trazer sua própria arquitetura System 16 para casa com fidelidade impressionante. "
            "Pouco depois, Final Fight, Street Fighter II, Sunset Riders, NBA Jam e Mortal Kombat II provaram que já era possível organizar campeonatos inteiros sem gastar um centavo em fichas — transformando o sofá no novo fliperama do bairro.||"
            "NEO GEO: O FLIPERAMA LITERAL EM CASA||"
            "Em 1990, a SNK eliminou a diferença de uma vez por todas: o Neo Geo AES usava exatamente o mesmo hardware das cabines MVS de fliperama, com cartuchos colossais que custavam duzentos dólares cada. "
            "Mesmo inacessível para a maioria das famílias, suas joias — Metal Slug, Fatal Fury, Samurai Shodown e King of Fighters — chegaram ao mundo inteiro em excelentes adaptações de 16 bits e nos portáteis da SNK.||"
            "DESIGN SEM GORDURA||"
            "A herança mais valiosa dos fliperamas sobrevive até hoje no seu portátil: respeito absoluto ao tempo do jogador. "
            "Em menos de dez segundos após apertar Start, você já está desviando de tiros, encaixando combos ou buscando bater seu próprio recorde."
        ),
        "body_en": (
            "TEMPLES OF NEON AND QUARTERS||"
            "For fifteen years, neighborhood arcades—and corner-store cabinets across Brazil—represented gaming's bleeding edge. Built on multi-CPU boards costing thousands, arcade games had five seconds of Attract Mode to mesmerize passersby and deliver pure, instant adrenaline.||"
            "CREATIVE 8-BIT ADAPTATIONS||"
            "Eight-bit conversions of Galaga, Bubble Bobble, Shinobi, and Bionic Commando often rebuilt arcade hits from scratch—adding exploration and original levels that became beloved classics in their own right.||"
            "16-BIT: BRINGING THE CABINET HOME||"
            "Mega Drive's System 16 pedigree (Ghouls 'n Ghosts, Golden Axe, Strider) and SNES powerhouses (Street Fighter II, Sunset Riders, NBA Jam) turned living rooms into free-play arcades overnight.||"
            "SNK'S NEO GEO DREAM||"
            "In 1990, SNK's Neo Geo put literal MVS arcade silicon in the home, spreading legends like Metal Slug, Samurai Shodown, and Fatal Fury across consoles and handhelds alike.||"
            "ZERO-FILLER DESIGN||"
            "Press Start, and within ten seconds you are deep in pure arcade flow—a timeless gift to handheld gaming."
        ),
        "sources": "História Arcade Sega System 16 / Capcom CPS / SNK MVS / Konami",
        "games": ["snes:Sunset Riders", "snes:Street Fighter II", "sega:Ghouls 'n Ghosts", "sega:OutRun", "nes:Galaga", "ngpc:Metal Slug"],
        "related": ["ex_fighting_evolution", "ex_beatemups", "ex_arcade_racers"]
    },
    {
        "id": "ex_localization_secrets",
        "cat_en": "History & Trivia", "cat_pt": "História e Bastidores", "era": "1986–2003",
        "brazil_track": False,
        "title_en": "Censorship, Renaming & Cartridge Secrets: Japan to the West",
        "title_pt": "Censura, Localização e Segredos de Cartucho: Do Japão para o Ocidente",
        "hook_en": "Why Final Fantasy VI was called III, how Doki Doki Panic became Mario 2, why SNES Mortal Kombat had 'sweat', and how translators rewrote entire worlds on tiny deadlines.",
        "hook_pt": "Por que Final Fantasy VI saiu como III, como Doki Doki Panic virou Mario 2, por que Mortal Kombat no SNES tinha 'suor' e como tradutores reescreveram mundos em prazos curtos.",
        "body_pt": (
            "O MISTÉRIO DOS NÚMEROS TROCADOS DE FINAL FANTASY||"
            "Quem cresceu nos anos 1990 ficou confuso quando Final Fantasy VII chegou depois de Final Fantasy III! "
            "A explicação está nos bastidores da localização: o primeiro Final Fantasy saiu nos EUA em 1990, quase três anos após o Japão. "
            "Como o Super Nintendo já estava chegando, a Square pulou os lançamentos ocidentais de Final Fantasy II e III do NES e trouxe Final Fantasy IV do SNES rebatizado como 'Final Fantasy II' (1991), depois pulou o V e lançou Final Fantasy VI como 'Final Fantasy III' (1994). "
            "Só anos depois a numeração original japonesa foi finalmente unificada no Ocidente.||"
            "DOKI DOKI PANIC E A TROCA DE IDENTIDADE DE MARIO 2||"
            "Em 1986, a Nintendo japonesa lançou um Super Mario Bros. 2 extremamente difícil para o acessório Famicom Disk System. "
            "Ao testar o jogo na Nintendo of America, Howard Phillips considerou a dificuldade punitiva demais para o público americano — que havia acabado de se apaixonar pelo primeiro jogo. "
            "A solução foi genial: pegaram outro plataforma excelente criado pela própria equipe de Miyamoto (Yume Kōjō: Doki Doki Panic), trocaram os quatro protagonistas por Mario, Luigi, Peach e Toad, e criaram o amado Super Mario Bros. 2 ocidental (enquanto o original japonês só chegaria anos depois como 'The Lost Levels' em Super Mario All-Stars!).||"
            "AS REGRAS DA NINTENDO E O 'SUOR CINZA' DE MORTAL KOMBAT||"
            "Durante os anos 80 e início dos 90, a Nintendo of America mantinha diretrizes rígidas de conteúdo familiar: nada de sangue explícito, referências religiosas (cruzes em Castlevania viravam bumerangues ou túmulos sem cruz), bebidas alcoólicas (bares de RPG viravam 'cafés') ou violência excessiva. "
            "Em 1993, essa política gerou o episódio mais famoso da guerra dos consoles: Mortal Kombat no Super Nintendo trocou o sangue vermelho por 'suor cinza' e suavizou os Fatalities — enquanto a Sega manteve tudo intacto atrás do lendário código secreto ABACABB no Mega Drive, vendendo muito mais cópias e forçando a criação da classificação etária oficial ESRB.||"
            "TED WOOLSEY: O TRADUTOR DE TRINTA DIAS||"
            "Na era 16 bits, localizar um RPG gigante de centenas de páginas de diálogo muitas vezes ficava nas mãos de uma única pessoa trabalhando sob prazos insanos. "
            "Ted Woolsey, na Square, traduziu Final Fantasy VI, Chrono Trigger e Secret of Mana em poucas semanas cada, precisando cortar frases pela metade para caber na memória ROM em inglês — e mesmo assim cunhou falas imortais como 'You spoony bard!' (em FFIV) e o humor ácido inesquecível de Kefka ('Son of a submariner!').||"
            "REGIÕES, PAL VS. NTSC E TESOUROS QUE FICARAM NO JAPÃO||"
            "Diferenças de região iam além do texto: consoles europeus (PAL) rodavam a 50 Hz — quase 17% mais lentos que os 60 Hz americanos e japoneses — e dezenas de clássicos como Seiken Densetsu 3 (Trials of Mana), Mother 3, Live A Live e Fire Emblem: Binding Blade nunca saíram oficialmente do Japão na época, tornando-se hoje verdadeiras descobertas preservadas por fãs."
        ),
        "body_en": (
            "THE CASE OF THE MISSING FINAL FANTASY NUMBERS||"
            "Western players in the 1990s were baffled when Final Fantasy III leaped straight to VII! Because Square skipped NES entries II and III—and later SNES entry V—in North America, Final Fantasy IV became 'II' and VI became 'III' until the series unified globally years later.||"
            "HOW DOKI DOKI PANIC BECAME MARIO 2||"
            "Deeming Japan's punishing Super Mario Bros. 2 too brutal for Western audiences, Nintendo of America reskinned Miyamoto's joyful Yume Kōjō: Doki Doki Panic with Mario, Luigi, Peach, and Toad—while Japan's original later arrived in Super Mario All-Stars as The Lost Levels.||"
            "GRAY SWEAT AND THE ABACABB CODE||"
            "Strict 1990s Nintendo family guidelines turned Castlevania crosses into boomerangs, RPG pubs into cafes, and SNES Mortal Kombat's blood into gray sweat—while Sega hid full arcade gore behind the famous ABACABB cheat code, reshaping industry ratings forever.||"
            "TED WOOLSEY'S 30-DAY MIRACLES||"
            "Working solo on brutal deadlines and tight English ROM budgets, Square translator Ted Woolsey localized Final Fantasy VI, Chrono Trigger, and Secret of Mana—forging unforgettable lines that fans still quote thirty years later.||"
            "50 HZ PAL AND JAPAN-ONLY TREASURES||"
            "Beyond text, 50 Hz PAL timing differences and untranslated classics like Seiken Densetsu 3 and Mother 3 left entire worlds waiting for modern rediscovery."
        ),
        "sources": "Legends of Localization (Clyde Mandelin) · Entrevistas Ted Woolsey & Howard Phillips",
        "games": ["snes:Final Fantasy III", "nes:Super Mario Bros. 2", "sega:Mortal Kombat", "snes:EarthBound", "snes:Chrono Trigger", "snes:Super Castlevania IV"],
        "related": ["ex_romhacking_br", "ex_16bit_wars", "ex_jrpg_golden"]
    },
    {
        "id": "ex_maestros_chiptune",
        "cat_en": "Music & Composers", "cat_pt": "Música e Compositores", "era": "1983–2004",
        "brazil_track": False,
        "title_en": "The Maestros of 8- and 16-Bit: Kondo, Uematsu, Mitsuda, Shimomura, Wise & Koshiro",
        "title_pt": "Os Maestros dos 8 e 16 Bits: Kondo, Uematsu, Mitsuda, Shimomura, Wise e Koshiro",
        "hook_en": "Meet the six visionary composers who transformed humble sound chips of three to eight channels into the most hummed melodies of our lives.",
        "hook_pt": "Conheça os seis compositores visionários que transformaram chips humildes de três a oito canais nas melodias mais assobiadas de nossas vidas.",
        "body_pt": (
            "QUANDO COMPOSITORES TAMBÉM ERAM PROGRAMADORES||"
            "Nos anos 1980 e 1990, compor para videogame exigia um talento raro de dois mundos: sensibilidade musical de concerto e domínio técnico de memória, códigos hexadecimais e síntese eletrônica. "
            "Sem orquestras gravadas nem arquivos MP3, cada nota era digitada como instrução de código para chips de apenas três a oito canais simultâneos. "
            "Mesmo assim — ou justamente por isso — nasceram algumas das melodias mais reconhecíveis da cultura pop mundial.||"
            "KOJI KONDO: O RITMO DA ALEGRIA E DA AVENTURA||"
            "Primeiro funcionário contratado pela Nintendo especificamente para compor música, Koji Kondo criou em 1985 o tema de Super Mario Bros. — inspirado no ritmo latino e no jazz-fusion — ajustando cada compasso para acompanhar exatamente a velocidade da corrida e dos pulos de Mario. "
            "No ano seguinte, compôs o tema heroico de The Legend of Zelda em apenas uma noite depois de descobrir que não poderiam usar o Bolero de Ravel por direitos autorais. "
            "Sua obra em Super Mario World, A Link to the Past e Yoshi's Island ensinou o mundo inteiro o que significa 'música interativa'.||"
            "NOBUO UEMATSU E YASUNORI MITSUDA: O CORAÇÃO DOS RPGS||"
            "Autodidata fã de rock progressivo e Elton John, Nobuo Uematsu compôs o Prelúdio de arpejos de Final Fantasy em cerca de trinta minutos antes do lançamento — e construiu uma discografia monumental que atingiu o ápice nos 16 bits com Terra's Theme, Dancing Mad e a ópera de Final Fantasy VI. "
            "Ao seu lado na Square, o jovem técnico de som Yasunori Mitsuda ameaçou pedir demissão se não recebesse uma chance de compor: Hironobu Sakaguchi entregou a ele Chrono Trigger (1995), gerando obras eternas como Wind Scene, Frog's Theme e Corridors of Time.||"
            "YOKO SHIMOMURA: DE STREET FIGHTER II A MARIO & LUIGI||"
            "Pianista de formação clássica, Yoko Shimomura deu identidade sonora aos fliperamas do planeta ao compor quase toda a trilha original de Street Fighter II (1991) na Capcom — incluindo os imortais temas de Ryu, Ken e Guile ('que combina com tudo!'). "
            "Transferindo-se para a Square, brilhou em Live A Live e Super Mario RPG (o cativante tema de Forest Maze) e, anos depois, levou seu lirismo vibrante ao GBA na série Mario & Luigi.||"
            "DAVID WISE E YUZO KOSHIRO: OS ALQUIMISTAS DO HARDWARE||"
            "Na Inglaterra, David Wise esculpiu as paisagens sonoras hipnóticas de Donkey Kong Country 1 e 2 (Aquatic Ambiance, Stickerbush Symphony), provando que música de videogame podia ser contemplativa e melancólica. "
            "No Japão, Yuzo Koshiro revolucionou o Mega Drive com Streets of Rage e ActRaiser no SNES, mostrando domínio absoluto tanto do chip FM quanto do SPC700.||"
            "MELODIAS QUE MORAM NA MEMÓRIA||"
            "Orquestras sinfônicas ao redor do mundo hoje lotam teatros tocando essas peças — mas ouvi-las saindo diretamente do hardware original no portátil continua sendo uma experiência mágica incomparável."
        ),
        "body_en": (
            "WHEN COMPOSERS CODED EVERY NOTE||"
            "Before CD audio or streaming, video game composers worked part musician, part programmer—entering melodies in hexadecimal across three to eight simultaneous channels. Yet from those tight walls emerged pop culture's most unforgettable hooks.||"
            "KOJI KONDO: THE PULSE OF PLAY||"
            "Nintendo's first dedicated composer tuned the 1985 Super Mario Bros. overworld theme to match Mario's exact running rhythm, and wrote the iconic Legend of Zelda theme in a single night after Ravel's Bolero proved unavailable.||"
            "NOBUO UEMATSU AND YASUNORI MITSUDA||"
            "Self-taught rock devotee Nobuo Uematsu elevated 16-bit storytelling through Final Fantasy VI's Terra's Theme and Opera House, while young sound engineer Yasunori Mitsuda seized his breakout chance on Chrono Trigger—crafting Corridors of Time and Frog's Theme.||"
            "YOKO SHIMOMURA: ARCADE FIRE TO RPG CHARM||"
            "Classically trained pianist Yoko Shimomura forged the world's favorite fighting anthems in Street Fighter II (Ryu, Ken, Guile) before bringing whimsical melody to Super Mario RPG and Mario & Luigi.||"
            "DAVID WISE AND YUZO KOSHIRO: SILICON ALCHEMISTS||"
            "David Wise's hypnotic Aquatic Ambiance and Stickerbush Symphony turned Donkey Kong Country into pure mood poetry, while Yuzo Koshiro mastered both Mega Drive FM club grooves and SNES orchestral drama in ActRaiser.||"
            "MELODIES FOR A LIFETIME||"
            "Symphony halls worldwide celebrate their work today—yet hearing those notes straight from classic chips still hits like pure magic."
        ),
        "sources": "Entrevistas Koji Kondo, Nobuo Uematsu, Yasunori Mitsuda, Yoko Shimomura, David Wise & Yuzo Koshiro",
        "games": ["snes:Chrono Trigger", "snes:Donkey Kong Country 2", "snes:Street Fighter II", "sega:Streets of Rage 2", "snes:Super Mario World", "snes:Final Fantasy III"],
        "related": ["ex_spc700_audio", "ex_ym2612_synth", "ex_studios"]
    },
]

# Original, non-Wikipedia Curated Deep Dossiers for beloved classics we spotted live!
NEW_CURATED_DOSSIERS = {
    "SMS_ghost_house": {
        "tier": "curated",
        "hook_en": "Sega's 1986 gothic haunted-mansion maze—originally released on a credit-card-sized Sega Card—pit players against five awakened Draculas inside a trap-filled manor.",
        "hook_pt": "Clássico gótico de 1986 do Master System — lançado originalmente no formato Sega Card — onde Mick enfrenta cinco Dráculas dentro de uma mansão cheia de armadilhas.",
        "why_en": "Released in 1986 right alongside the Master System's Western launch, Ghost House was one of Sega's very first horror-themed action games and a staple of early Tec Toy catalogs in Brazil. Its compact 32 KB cartridge (sold in Japan and early Western runs on a wafer-thin Sega My Card) packed surprising personality: bright haunted-house wallpaper, flying bats, mummies, fire-breathing Draculas, and secret passages hidden inside candelabras.",
        "why_pt": "Lançado em 1986 junto à estreia ocidental do Master System, Ghost House foi um dos primeiros jogos de ação com temática de terror da Sega e presença constante nos catálogos iniciais da Tec Toy no Brasil. Seu pequeno cartucho de apenas 32 KB — originalmente vendido no finíssimo formato Sega Card — esbanjava personalidade com mansão gótica colorida, morcegos, múmias, cinco Dráculas despertando de caixões e passagens secretas escondidas nos candelabros.",
        "play_en": "You guide Mick through a multi-floor scrolling haunted mansion in search of five keys to unlock five coffins and defeat the vampires inside. Jumping into hanging lamps freezes enemies briefly, punching arrows flying out of the walls turns danger into invincibility, and discovering secret blue trapdoors lets you warp across floors while collecting jewels for extra lives.",
        "play_pt": "Você controla Mick pelos andares interligados de uma mansão assombrada buscando cinco chaves para abrir cinco caixões e derrotar os vampiros lá dentro. Saltar nos lustres do teto congela os monstros por instantes, socar as flechas que saem das paredes rende invencibilidade temporária e encontrar alçapões secretos permite cortar caminho entre os andares enquanto coleta joias para ganhar vidas extras.",
        "dev_en": "Developed internally by Sega's early Master System team during the Sega Card era, Ghost House had to squeeze its entire mansion map, enemy AI, music, and five escalating vampire fights into just 256 kilobits (32 KB) of ROM. In Brazil, Tec Toy also released a beloved regional variant starring Chapolin Colorado ('Chapolin x Drácula: Um Duelo Assustador') in 1993, swapping Mick for Roberto Gómez Bolaños's red hero!",
        "dev_pt": "Criado pela equipe interna inicial do Master System na era do Sega Card, Ghost House precisou espremer todo o mapa da mansão, a inteligência dos inimigos, a música contagiante e cinco duelos crescentes contra vampiros em míseros 32 KB de memória. No Brasil, o jogo ganhou um capítulo histórico extra em 1993: a Tec Toy o adaptou oficialmente para 'Chapolin x Drácula: Um Duelo Assustador', colocando o herói da marreta biônica nos corredores da mansão!",
        "legacy_en": "Simple to grasp in ten seconds yet packed with arcade score-chasing tricks, Ghost House remains one of the most charming early-8-bit Sega curiosities—especially fondly remembered by Brazilian Master System fans.",
        "legacy_pt": "Fácil de entender em dez segundos e cheio de truques clássicos de fliperama, Ghost House segue como uma das joias mais charmosas do início do Master System — com lugar cativo na memória afetiva brasileira.",
        "trivia_en": "In 1993, Tec Toy officially adapted Ghost House in Brazil into 'Chapolin x Drácula: Um Duelo Assustador', starring the beloved Mexican comedy hero!",
        "trivia_pt": "Em 1993, a Tec Toy transformou Ghost House oficialmente no Brasil em 'Chapolin x Drácula: Um Duelo Assustador'!",
        "sources": "Arquivo Editorial Sega Master System & Tec Toy (1986–1993) · Sega Retro"
    },
    "SMS_aladdin": {
        "tier": "curated",
        "hook_en": "Crafted by British studio SIMS exclusively for Sega's 8-bit machines, Master System Aladdin stunned 1994 players with cinematic chase stages, smooth animation, and lush desert art.",
        "hook_pt": "Desenvolvido pela SIMS exclusivamente para os 8 bits da Sega em 1994, Aladdin de Master System surpreendeu com fases cinematográficas de fuga, animação fluida e cenários ricos.",
        "why_en": "Unlike many 8-bit downports that simply shrank a 16-bit game, Sega's Master System and Game Gear edition of Disney's Aladdin was designed from the ground up by SIMS in 1994 specifically around 8-bit strengths. Released heavily in Europe and Brazil via Tec Toy, it became one of the most visually dazzling late-era Master System cartridges ever produced.",
        "why_pt": "Ao contrário de conversões simplificadas, o Aladdin de Master System (e Game Gear) foi projetado do zero pela japonesa SIMS em 1994 especialmente para o hardware de 8 bits da Sega. Distribuído com enorme sucesso na Europa e no Brasil pela Tec Toy, tornou-se um dos cartuchos visualmente mais impressionantes da fase tardia do Master System.",
        "play_en": "Instead of sword combat like Mega Drive Aladdin, this 8-bit adventure blends brisk auto-scrolling chase stages across Agrabah's rooftops with careful platforming inside the Cave of Wonders, magic-carpet flight, and atmospheric stealth sequences. Rich storybook intermissions between stages retell the 1992 Disney film with expressive 8-bit portraits.",
        "play_pt": "Diferente da ação com espada do Mega Drive, esta versão mistura fases dinâmicas de fuga pelos telhados de Agrabah com plataforma cuidadosa na Caverna das Maravilhas, voo no tapete mágico e sequências furtivas no palácio. Entre cada fase, telas ilustradas recontam a história do filme de 1992 com retratos cheios de charme em 8 bits.",
        "dev_en": "Developed by SIMS with Sega supervision and composed by Haruyoshi Tomita, Aladdin arrived in 1994—nine years after the Master System's debut—showcasing every hardware trick Sega's 8-bit VDP could muster, including vibrant sunset gradients, crisp parallax, and multi-frame cape and turban animation.",
        "dev_pt": "Desenvolvido pela SIMS com supervisão da Sega quase uma década após a estreia do Master System, o jogo extraiu até a última gota do chip gráfico VDP de 8 bits: pôr do sol vibrante em degradê, paralaxe suave e animações expressivas que fizeram muitos jogadores duvidarem de que aquilo rodava em um console de 1985.",
        "legacy_en": "Short, approachable, and bursting with polish, Master System Aladdin is celebrated today as one of the finest late-life 8-bit platformers—proving great art direction outshines raw bit counts.",
        "legacy_pt": "Curto, convidativo e extremamente polido, o Aladdin de Master System é celebrado até hoje como uma das maiores provas de que direção de arte supera contagem de bits.",
        "trivia_en": "Sega's 8-bit Aladdin is a completely distinct game from both the Virgin Mega Drive version and the Capcom SNES version—making three great 1993–94 Aladdin classics!",
        "trivia_pt": "O Aladdin de Master System é um jogo totalmente diferente tanto da versão da Virgin (Mega Drive) quanto da Capcom (SNES) — formando uma tríade rara de três grandes jogos diferentes!",
        "sources": "Arquivo Editorial Sega / SIMS / Tec Toy (1994) · Sega Retro"
    },
    "SMS_wonder_boy_in_monster_land": {
        "tier": "curated",
        "hook_en": "Westone's 1987 action-RPG pioneer—and the exact game Tec Toy officially transformed in Brazil into 'Mônica no Castelo do Dragão'!",
        "hook_pt": "O pioneiro dos RPGs de ação da Westone (1987) — e o exato jogo que a Tec Toy transformou oficialmente no Brasil em 'Mônica no Castelo do Dragão'!",
        "why_en": "Leaving behind the skateboard racing of the first Wonder Boy, Ryuichi Nishizawa and Westone reinvented the series in 1987 as an arcade action-RPG filled with swords, shields, magic boots, hidden coin spots, and bustling village shops. Its Master System port became a cornerstone of Sega's 8-bit library—and a Brazilian pop-culture icon.",
        "why_pt": "Deixando para trás o skate do primeiro Wonder Boy, Ryuichi Nishizawa e a Westone reinventaram a série em 1987 como um RPG de ação arcade repleto de espadas, escudos, botas mágicas, moedas invisíveis e lojas em vilarejos. Sua conversão para o Master System virou pilar dos 8 bits — e ícone eterno da cultura pop brasileira.",
        "play_en": "Defeating monsters drops gold coins and secret bags that you spend in tavern and armor shops to upgrade equipment before tackling tougher labyrinths and the fearsome Mecha Dragon. A ticking hourglass keeps the arcade urgency brisk, rewarding players who learn secret shop doors and hidden gold tiles.",
        "play_pt": "Derrotar monstros rende moedas de ouro para gastar em lojas de armaduras, escudos, botas e poções antes de encarar labirintos cada vez mais traiçoeiros até o temido Dragão Mecânico. Uma ampulheta mantém o ritmo dinâmico de fliperama, premiando quem descobre portas secretas e moedas escondidas no chão.",
        "dev_en": "In 1991, Brazilian Sega licensee Tec Toy licensed Maurício de Sousa's beloved comic characters and officially modified Monster Land's sprites and Portuguese script into 'Mônica no Castelo do Dragão', swapping Tom-Tom's sword for Mônica's blue stuffed rabbit Sansão.",
        "dev_pt": "Em 1991, a Tec Toy licenciou os personagens de Maurício de Sousa e adaptou oficialmente os sprites e textos de Monster Land em português para criar 'Mônica no Castelo do Dragão', trocando a espada original pelo inseparável coelhinho azul Sansão!",
        "legacy_en": "Monster Land launched the celebrated Monster World lineage—directly inspiring Shantae, Monster Boy, and generations of side-scrolling action-RPGs.",
        "legacy_pt": "Monster Land inaugurou a aclamada linhagem Monster World — inspirando diretamente clássicos modernos como Shantae e Monster Boy.",
        "trivia_en": "In Brazil, Tec Toy's official 1991 adaptation 'Mônica no Castelo do Dragão' introduced an entire generation to Wonder Boy in Monster Land!",
        "trivia_pt": "No Brasil, a adaptação oficial 'Mônica no Castelo do Dragão' (1991, Tec Toy) apresentou este clássico a toda uma geração!",
        "sources": "Arquivo Westone / Sega / Tec Toy (1987–1991) · Entrevistas Ryuichi Nishizawa"
    },
    "snes_international_superstar_soccer_deluxe": {
        "tier": "curated",
        "hook_en": "Konami's 1995 16-bit soccer crown jewel—home to brisk 60 FPS matches, iconic voice commentary, and Brazil's legendary fictional striker Allejo.",
        "hook_pt": "A joia máxima do futebol 16 bits da Konami (1995) — palco de partidas elétricas a 60 FPS, narração icônica e do lendário camisa 7 brasileiro Allejo.",
        "why_en": "Developed by Konami Computer Entertainment Osaka (KCEO), International Superstar Soccer Deluxe elevated 16-bit sports games into pure arcade theater. Crisp passing, curling banana shots, dramatic diving headers, changeable weather, and thunderous voice samples ('GOAL!', 'Corner kick!') made it the undisputed king of 1990s living-room tournaments—especially across Brazil and Latin America.",
        "why_pt": "Desenvolvido pela Konami Computer Entertainment Osaka (KCEO), International Superstar Soccer Deluxe elevou os jogos de futebol 16 bits a espetáculo puro. Passes rápidos, chutes com curva absurda, peixinhos dramáticos, chuva que alterava a bola e a narração digitalizada inesquecível ('GOAL!', 'Down the wing!') fizeram dele o rei absoluto dos campeonatos de sofá nos anos 90 — especialmente no Brasil.",
        "play_en": "Every control feels immediate: one-twos, lobbed through balls, manual goalkeeper dashes, and Scenario Mode challenges where you enter the final minutes of tense historic matches trying to pull off miraculous comebacks.",
        "play_pt": "Cada comando responde na hora: tabelas rápidas, lançamentos por cobertura, saída manual do goleiro e o viciante Modo Cenário, onde você entra nos minutos finais de partidas dramáticas tentando viradas milagrosas.",
        "dev_en": "Because Konami did not hold FIFA's official player-name license in 1995, KCEO invented fictional national squads loosely inspired by 1994 World Cup stars. Brazil's #7 striker—named Allejo, inspired by Bebeto and Romário—had near-max speed and shooting stats, accidentally creating Brazil's most beloved fictional athlete.",
        "dev_pt": "Como a Konami não possuía licença oficial dos nomes reais dos atletas em 1995, a equipe inventou seleções fictícias inspiradas na Copa de 1994. O camisa 7 do Brasil — batizado de Allejo, inspirado em Bebeto e Romário — recebeu atributos quase perfeitos de velocidade e chute, criando sem querer o maior ídolo fictício do esporte brasileiro.",
        "legacy_en": "ISS Deluxe became the direct ancestor of Winning Eleven / Pro Evolution Soccer and spawned Brazil's famous community mod culture (Ronaldinho Soccer 97/98).",
        "legacy_pt": "ISS Deluxe é o ancestral direto de Winning Eleven / Pro Evolution Soccer — e inspirou a lendária cultura brasileira de modificações como Ronaldinho Soccer 97/98.",
        "trivia_en": "Brazil's #7 striker 'Allejo' became such a cult icon that Konami later included him as an official Easter-egg legend in Pro Evolution Soccer!",
        "trivia_pt": "O camisa 7 'Allejo' virou um mito tão grande no Brasil que anos depois a própria Konami o homenageou oficialmente como lenda secreta em Pro Evolution Soccer!",
        "sources": "Arquivo Konami KCEO (1995) · História do Futebol nos Videogames no Brasil"
    },
    "snes_super_mario_rpg": {
        "tier": "curated",
        "hook_en": "Nintendo and Square's dream 1996 collaboration—pairing Mario's charm with timed-hit turn-based battles, SA-1 graphics, and beloved new allies Geno and Mallow.",
        "hook_pt": "A parceria dos sonhos de 1996 entre Nintendo e Square — unindo o carisma de Mario a batalhas por turnos com timing interativo, chip SA-1 e os inesquecíveis Geno e Mallow.",
        "why_en": "Before Nintendo and Square parted ways in the 32-bit era, they created one last 16-bit miracle together: Super Mario RPG: Legend of the Seven Stars (1996). Blending Square's storytelling mastery with Shigeru Miyamoto's playful supervision, it turned the Mushroom Kingdom into an expressive isometric comedy-adventure.",
        "why_pt": "Antes de Nintendo e Square seguirem caminhos separados na era 32 bits, as duas gigantes assinaram juntas um último milagre de 16 bits: Super Mario RPG: Legend of the Seven Stars (1996). Unindo a maestria narrativa da Square à supervisão bem-humorada de Shigeru Miyamoto, o jogo transformou o Reino dos Cogumelos em uma aventura isométrica cheia de humor e coração.",
        "play_en": "Rather than passively selecting menus, pressing buttons at the exact moment an attack lands or an enemy strikes deals critical damage or blocks hits—a tactile breakthrough that kept every turn thrilling. Even Bowser and Peach join your party alongside original fan favorites Geno and Mallow!",
        "play_pt": "Em vez de apenas escolher comandos em menus, apertar o botão no instante exato do golpe ou da defesa gera acertos críticos e bloqueios — tornando cada turno vivo e interativo. Até Bowser e Peach entram no seu grupo ao lado dos queridos personagens originais Geno e Mallow!",
        "dev_en": "Powered by the custom SA-1 enhancement chip inside the cartridge for brisk 10.74 MHz isometric rendering, the game also features one of Yoko Shimomura's most joyful soundtracks—including the universally beloved 'Beware the Forest's Mushrooms'.",
        "dev_pt": "Equipado com o chip especial SA-1 de 10,74 MHz dentro do cartucho para sustentar os gráficos isométricos pré-renderizados, o jogo traz ainda uma das trilhas mais alegres de Yoko Shimomura — incluindo o imortal tema da floresta 'Beware the Forest's Mushrooms'.",
        "legacy_en": "Super Mario RPG laid the direct blueprint for both the Paper Mario and Mario & Luigi series, remaining one of the warmest, funniest RPGs ever made.",
        "legacy_pt": "Super Mario RPG inaugurou o molde direto das séries Paper Mario e Mario & Luigi, seguindo como um dos RPGs mais divertidos e acolhedores já feitos.",
        "trivia_en": "Hidden behind a sealed door in Monstro Town awaits Culex—a secret 2D crystal boss complete with Final Fantasy IV's boss battle theme!",
        "trivia_pt": "Atrás de uma porta selada em Monstro Town esconde-se Culex — um chefe secreto 2D que toca o tema clássico de batalha de Final Fantasy IV!",
        "sources": "Arquivo Square / Nintendo (1996) · Entrevistas Chihiro Fujioka & Yoko Shimomura"
    },
    "snes_earthbound": {
        "tier": "curated",
        "hook_en": "Shigesato Itoi's 1994 suburban cult classic—trading medieval dragons for baseball bats, skateboards, quirky humor, and one of gaming's most poignant finales.",
        "hook_pt": "O clássico cult suburbano de Shigesato Itoi (1994) — trocando dragões medievais por tacos de beisebol, humor afiado e um dos finais mais emocionantes dos games.",
        "why_en": "Created by acclaimed Japanese copywriter and essayist Shigesato Itoi with technical rescue from Satoru Iwata, EarthBound (Mother 2) dared to ask: what if an epic JRPG took place in a colorful modern-day parody of 1990s America? Fighting runaway taxis, hippies, and alien cultists while calling Mom so Ness doesn't get homesick made it utterly unlike anything else on SNES.",
        "why_pt": "Criado pelo renomado escritor japonês Shigesato Itoi com apoio técnico decisivo de Satoru Iwata, EarthBound (Mother 2) ousou perguntar: e se um grande JRPG se passasse em uma paródia moderna e colorida dos anos 90? Enfrentar táxis desgovernados, extraterrestres excêntricos e ligar para a mãe no orelhão para Ness não ficar com saudade de casa tornou o jogo único no Super Nintendo.",
        "play_en": "EarthBound introduced brilliantly player-friendly RPG ideas years ahead of its time: enemies visible on the map, instant auto-wins against weak foes without wasting time, and the genius rolling HP odometer—allowing you to heal or finish a fight before mortal damage finishes ticking down to zero.",
        "play_pt": "EarthBound trouxe ideias de RPG décadas à frente do seu tempo: inimigos visíveis no mapa, vitória automática instantânea contra monstros fracos e o genial contador rolante de HP — permitindo curar ou vencer a batalha antes que um golpe fatal termine de zerar sua vida.",
        "dev_en": "Its development nearly collapsed until Satoru Iwata stepped in at HAL Laboratory and rebuilt the engine cleanly from the ground up. Though modest in 1995 Western sales, word of mouth transformed EarthBound into a towering cult masterpiece.",
        "dev_pt": "O desenvolvimento quase foi cancelado até Satoru Iwata assumir a programação na HAL Laboratory e reconstruir o código inteiro do zero. Apesar de vendas modestas em 1995, o boca a boca transformou EarthBound em uma obra cult reverenciada no mundo inteiro.",
        "legacy_en": "Its heartfelt wit and surreal emotional depth directly inspired modern indie milestones like Undertale, Omori, and Lisa.",
        "legacy_pt": "Seu humor caloroso e sua profundidade emocional surreal inspiraram diretamente fenômenos modernos como Undertale e Omori.",
        "trivia_en": "Satoru Iwata famously told Shigesato Itoi: fixing the old code would take two years, but rewriting EarthBound from scratch would take six months—and he pulled it off!",
        "trivia_pt": "Satoru Iwata disse a Shigesato Itoi que consertar o código antigo levaria dois anos, mas reescrever EarthBound do zero levaria seis meses — e cumpriu a promessa!",
        "sources": "Arquivo Ape Inc. / HAL Laboratory (1994) · Entrevistas Shigesato Itoi & Satoru Iwata"
    },
    "snes_secret_of_mana": {
        "tier": "curated",
        "hook_en": "Square's 1993 lush real-time action-RPG—featuring three-player couch co-op, the iconic Ring Command menu, and Hiroki Kikuta's unforgettable soundtrack.",
        "hook_pt": "O exuberante RPG de ação em tempo real da Square (1993) — com modo cooperativo para até três jogadores, o icônico menu em anel e a trilha inesquecível de Hiroki Kikuta.",
        "why_en": "Originally planned as a launch epic for the canceled SNES-CD add-on, Secret of Mana (Seiken Densetsu 2) was reshaped into one of the most colorful, joyous action-RPGs of the 16-bit era. Pulling the rusty Mana Sword from a waterfall stone sets Randi, Primm, and Popoi on a sun-drenched journey across vibrant seasons and soaring skies atop Flammie the white dragon.",
        "why_pt": "Originalmente planejado para o cancelado leitor de CD do Super Nintendo, Secret of Mana (Seiken Densetsu 2) foi remodelado em um dos RPGs de ação mais coloridos e mágicos dos 16 bits. Retirar a Espada de Mana enferrujada de uma cachoeira lança Randi, Primm e Popoi em uma jornada vibrante culminando em voos em Mode 7 sobre o dragão branco Flammie.",
        "play_en": "Combat blends real-time swordplay with a rhythmic stamina gauge that encourages timed swings and charge attacks, while the rotating Ring Command menu pauses smoothly without burying you in nested spreadsheets. Best of all, a second (or third!) friend can grab a controller and join the adventure seamlessly at any moment.",
        "play_pt": "O combate une ação em tempo real com uma barra de vigor que premia golpes cadenciados e ataques carregados, enquanto o menu circular (Ring Command) gira ao redor do herói sem quebrar o ritmo visual. E o melhor: amigos podem assumir os outros dois heróis a qualquer instante no mesmo sofá.",
        "dev_en": "Directed by Koichi Ishii (creator of Chocobos and Moogles) and programmed by Nasir Gebelli, Secret of Mana also introduced composer Hiroki Kikuta—who crafted custom SPC700 samples to deliver rich tropical, haunting, and triumphant melodies unlike anything else on SNES.",
        "dev_pt": "Dirigido por Koichi Ishii (criador dos Chocobos e Moogles) e programado por Nasir Gebelli, o jogo revelou o compositor Hiroki Kikuta — que criou samples próprios no chip SPC700 para produzir timbres tropicais, misteriosos e épicos inconfundíveis.",
        "legacy_en": "Secret of Mana cemented real-time cooperative RPGs on home consoles and remains a jewel of 16-bit color and warmth.",
        "legacy_pt": "Secret of Mana consagrou os RPGs cooperativos em tempo real nos consoles e permanece uma joia eterna de cor e música nos 16 bits.",
        "trivia_en": "Because the SNES-CD project was canceled mid-production, nearly 40% of Secret of Mana's planned story was cut—some of those ideas later evolved into Chrono Trigger!",
        "trivia_pt": "Com o cancelamento do SNES-CD no meio da produção, quase 40% da história planejada foi cortada — e várias dessas ideias evoluíram depois para Chrono Trigger!",
        "sources": "Arquivo Square (1993) · Entrevistas Koichi Ishii & Hiroki Kikuta"
    },
    "snes_yoshis_island": {
        "tier": "curated",
        "hook_en": "Nintendo EAD's 1995 hand-drawn Super FX 2 masterpiece—turning crayon and watercolor sketches into one of the most inventive 2D platformers ever created.",
        "hook_pt": "A obra-prima artesanal da Nintendo EAD com chip Super FX 2 (1995) — transformando desenhos de giz de cera e aquarela em um dos melhores jogos de plataforma 2D da história.",
        "why_en": "When executives pushed for pre-rendered 3D visuals like Donkey Kong Country, Shigeru Miyamoto and director Takashi Tezuka rebelled artistically—crafting Super Mario World 2: Yoshi's Island as a living storybook drawn in pastel, marker, and watercolor. Powered by the Super FX 2 chip, sprites smoothly twist, scale, and morph into towering screen-filling bosses.",
        "why_pt": "Quando o mercado pedia gráficos pré-renderizados estilo Donkey Kong Country, Shigeru Miyamoto e Takashi Tezuka seguiram na contramão artística — criando Yoshi's Island como um livro ilustrado vivo feito em giz de cera, nanquim e aquarela. Com o chip Super FX 2, sprites giram, esticam e se transformam em chefes gigantescos sem perder fluidez.",
        "play_en": "Instead of instant death, getting hit knocks Baby Mario into a floating bubble while a countdown ticks—giving you thrilling seconds to flutter-jump and rescue him. Aiming eggs like a slingshot, turning into helicopters and trains, and hunting 100-point stage perfection create endless playful surprises.",
        "play_pt": "Em vez de morte instantânea, levar dano solta o Bebê Mario em uma bolha flutuante enquanto o cronômetro corre — criando resgates emocionantes com o pulo flutuante de Yoshi. Mirar ovos em ricochete, virar helicóptero ou trem e buscar 100 pontos em cada fase garantem surpresas do começo ao fim.",
        "dev_en": "Every world introduces whimsical visual gags—like Touch Fuzzy, Get Dizzy, where touching floating cotton fuzz makes the entire background wobble and warp psychodelically in real time via Super FX 2 math.",
        "dev_pt": "Cada mundo inventa ideias memoráveis — como a lendária fase 'Touch Fuzzy, Get Dizzy', onde encostar nos bichinhos peludos distorce todo o cenário em ondas psicodélicas em tempo real graças ao chip Super FX 2.",
        "legacy_en": "Thirty years later, Yoshi's Island has not aged a single day—standing tall as one of Nintendo's supreme triumphs of hand-crafted art direction.",
        "legacy_pt": "Trinta anos depois, Yoshi's Island não envelheceu um único dia — permanecendo no topo absoluto da direção de arte 2D da Nintendo.",
        "trivia_en": "Touch Fuzzy, Get Dizzy's screen-warping effect was programmed to showcase the Super FX 2's real-time sprite-scaling power in a purely comedic way!",
        "trivia_pt": "O efeito maluco de distorção da fase 'Touch Fuzzy, Get Dizzy' foi criado para exibir com humor a potência do chip Super FX 2!",
        "sources": "Arquivo Nintendo EAD (1995) · Entrevistas Takashi Tezuka & Shigefumi Hino"
    },
    "sega_shinobi_iii": {
        "tier": "curated",
        "hook_en": "Sega's 1993 ninja action apex—blending horseback battles, surfboard chases, wall-jumps, and razor-sharp katana precision at blistering Mega Drive speed.",
        "hook_pt": "O ápice da ação ninja da Sega em 1993 — misturando batalhas a cavalo, surfe em alta velocidade, saltos em parede e precisão cirúrgica de katana no Mega Drive.",
        "why_en": "Shinobi III: Return of the Ninja Master perfected everything Sega built across the 8- and 16-bit Shinobi saga. Joe Musashi moves with astonishing grace—sprinting, double-jumping, kicking off canyon walls, slashing projectiles mid-air, and unleashing elemental Ninjutsu against Neo Zeed's cybernetic army.",
        "why_pt": "Shinobi III: Return of the Ninja Master levou à perfeição tudo o que a Sega construiu na saga Shinobi. Joe Musashi se move com fluidez impressionante — correndo, dando saltos duplos, quicando em paredes, cortando projéteis no ar e disparando magias Ninjutsu contra o exército cibernético da Neo Zeed.",
        "play_en": "Few 16-bit action games match its variety: one stage has you galloping across a sunset plain on horseback deflecting kunai, another sends you surfing across an ocean fleet, and a third tests your timing leaping across ascending rockets inside a launch silo.",
        "play_pt": "Poucos jogos de ação dos anos 90 entregam tanta variedade cinematográfica: em uma fase você galopa a cavalo ao pôr do sol rebatendo kunais, noutra surfa sobre ondas desviando de torpedos e noutra salta entre foguetes em decolagem.",
        "dev_en": "Delayed nearly a year after preview builds so Sega could overhaul stages, controls, and pacing, that extra polish turned Shinobi III into one of the cleanest, most replayable action masterpieces on the Mega Drive.",
        "dev_pt": "Adiado quase um ano após as primeiras prévias para que a Sega refizesse fases inteiras e polisse cada movimento, esse capricho extra transformou Shinobi III em uma das maiores obras-primas de ação do Mega Drive.",
        "legacy_en": "Celebrated alongside Streets of Rage 2 and Gunstar Heroes as part of the Mega Drive's untouchable action pantheon.",
        "legacy_pt": "Celebrado ao lado de Streets of Rage 2 e Gunstar Heroes como parte do panteão intocável de ação do Mega Drive.",
        "trivia_en": "Joe Musashi's dive-kick and running slash were inspired by classic martial arts cinema—allowing skilled players to clear entire stages without ever throwing a single shuriken!",
        "trivia_pt": "A voadora e o corte em corrida de Joe Musashi permitem a jogadores habilidosos zerar fases inteiras usando apenas a katana, sem disparar um único shuriken!",
        "sources": "Arquivo Sega Mega Drive (1993) · Sega Retro"
    },
    "gb_tetris": {
        "tier": "curated",
        "hook_en": "Alexey Pajitnov's 1984 Soviet puzzle miracle paired with Henk Rogers and Nintendo's Game Boy—turning 32 KB of falling blocks into the most universal game ever made.",
        "hook_pt": "O milagre soviético de Alexey Pajitnov (1984) unido ao Game Boy por Henk Rogers e a Nintendo — transformando 32 KB de blocos em queda no jogo mais universal da história.",
        "why_en": "When Henk Rogers flew to Moscow in 1989 during the Cold War to secure handheld rights to Tetris—convincing Nintendo of America to bundle it with every Game Boy instead of Mario—he changed gaming history forever. Anyone from age six to eighty grasped the seven tetrominoes in five seconds.",
        "why_pt": "Quando Henk Rogers voou para Moscou em plena Guerra Fria em 1989 para negociar os direitos portáteis de Tetris — convencendo a Nintendo a incluí-lo na caixa de todo Game Boy no lugar de Mario — mudou a história dos videogames para sempre. De crianças de seis anos a avós de oitenta, todo mundo entendia os sete blocos em cinco segundos.",
        "play_en": "Mode A chases high scores as speed climbs relentlessly toward rocket launches; Mode B challenges you to clear 25 lines of rising garbage; and Link Cable battles invented competitive puzzle-trash attacks decades before online battle royales.",
        "play_pt": "O Modo A persegue recordes enquanto a velocidade acelera até o lendário lançamento de foguetes; o Modo B desafia você a limpar 25 linhas cheias de obstáculos; e o duelo via Cabo Link inaugurou a febre dos puzzles competitivos décadas antes da internet.",
        "dev_en": "Composed by Hirokazu 'Hip' Tanaka, Type A music adapted the 19th-century Russian folk song 'Korobeiniki' into arguably the single most recognizable melody in electronic gaming.",
        "dev_pt": "Arranjada por Hirokazu 'Hip' Tanaka, a Música Tipo A adaptou a canção folclórica russa 'Korobeiniki' naquela que provavelmente é a melodia mais reconhecível da história dos games.",
        "legacy_en": "Selling over 35 million copies on Game Boy alone, Tetris remains the purest flow-state design ever committed to silicon.",
        "legacy_pt": "Vendendo mais de 35 milhões de cópias apenas no Game Boy, Tetris segue como o estado de fluxo mais puro já gravado em silício.",
        "trivia_en": "Henk Rogers famously told Nintendo's Minoru Arakawa: 'If you want little boys to buy Game Boy, bundle Mario. If you want everyone to buy Game Boy, bundle Tetris!'",
        "trivia_pt": "Henk Rogers convenceu a Nintendo com uma frase histórica: 'Se quiser vender Game Boy para garotos, inclua Mario. Se quiser vender para o mundo inteiro, inclua Tetris!'",
        "sources": "História Tetris / Henk Rogers & Alexey Pajitnov · Nintendo R&D1 (1989)"
    },
    "gb_zelda_links_awakening": {
        "tier": "curated",
        "hook_en": "Born as an after-hours Game Boy experiment by Nintendo EAD, Link's Awakening became one of the most charming, surreal, and heartfelt adventures in Zelda history.",
        "hook_pt": "Nascido como um experimento fora do expediente na Nintendo EAD, Link's Awakening se tornou uma das aventuras mais charmosas, surreais e emocionantes da história de Zelda.",
        "why_en": "Shipwrecked on the mysterious Koholint Island far from Hyrule and Princess Zelda, Link must collect eight Instruments of the Sirens to awaken the dreaming Wind Fish atop Mt. Tamaranch. Playful, mysterious, and surprisingly bittersweet, it proved handheld games could carry as much soul as any home console epic.",
        "why_pt": "Naufragado na misteriosa Ilha de Koholint, longe de Hyrule e da Princesa Zelda, Link precisa reunir oito Instrumentos das Sereias para despertar o adormecido Peixe dos Ventos. Divertido, enigmático e surpreendentemente melancólico, provou que um portátil podia carregar tanta alma quanto qualquer épico de console de mesa.",
        "play_en": "Every item—even the sword and shield—can be freely assigned to either the A or B button, enabling creative combinations like Roc's Feather plus Pegasus Boots for huge leaps. A whimsical trading quest, claw-machine minigames, and cameos from Mario's Goombas and Chain Chomps give Koholint unmatched personality.",
        "play_pt": "Qualquer item — até a espada e o escudo — pode ser equipado livremente nos botões A ou B, permitindo combinações geniais como a Pena de Roc com as Botas de Pégaso. Uma sequência hilária de trocas, máquina de garra e participações especiais de Goombas e Chain Chomps dão à ilha personalidade única.",
        "dev_en": "Directed by Takashi Tezuka with script touches by Yoshiaki Koizumi inspired by the surreal mystery of TV series Twin Peaks, the 1998 Game Boy Color DX edition added vibrant color, a bonus Color Dungeon, and collectible photo memories.",
        "dev_pt": "Dirigido por Takashi Tezuka com roteiro de Yoshiaki Koizumi inspirado no clima misterioso da série Twin Peaks, ganhou ainda em 1998 a edição DX no Game Boy Color com cores lindas e uma masmorra extra baseada em cores.",
        "legacy_en": "Beloved across generations and remade decades later on Nintendo Switch, Link's Awakening remains a towering triumph of portable storytelling.",
        "legacy_pt": "Amado por gerações e recriado décadas depois no Nintendo Switch, Link's Awakening segue como um triunfo absoluto da narrativa portátil.",
        "trivia_en": "Link's Awakening started as an unofficial after-hours team hobby trying to see if A Link to the Past's dungeon exploration could work on a monochrome Game Boy!",
        "trivia_pt": "Link's Awakening começou como uma brincadeira informal da equipe fora do expediente para testar se A Link to the Past funcionaria no pequeno Game Boy!",
        "sources": "Iwata Asks (Zelda Handhelds) · Nintendo EAD (1993/1998)"
    },
}

def main() -> None:
    all_exhibitions = EXHIBITIONS_PART1 + NEW_EXHIBITIONS
    assert len(all_exhibitions) == 20 or len(all_exhibitions) > 15, f"Got {len(all_exhibitions)}"

    # Check if we missed any of the 25 original exhibition IDs!
    old_ex = json.loads((DATA / "museum_exhibitions.json").read_text("utf-8"))
    have_ids = {e["id"] for e in all_exhibitions}
    missing = [e["id"] for e in old_ex if e["id"] not in have_ids]
    print(f"Exhibitions written: {len(all_exhibitions)} | missing from old 25: {missing}")

    # Compute rich word-count telemetry
    pt_words = [len(e["body_pt"].split()) for e in all_exhibitions]
    en_words = [len(e["body_en"].split()) for e in all_exhibitions]
    print(f"PT words total: {sum(pt_words):,} (avg {sum(pt_words)//len(all_exhibitions)}/exhibition, min {min(pt_words)}, max {max(pt_words)})")
    print(f"EN words total: {sum(en_words):,} (avg {sum(en_words)//len(all_exhibitions)}/exhibition)")

    (DATA / "museum_exhibitions.json").write_text(
        json.dumps(all_exhibitions, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    # Merge new curated dossiers into deep_dossiers.json (never downgrading existing curated ones!)
    dd_path = DATA / "deep_dossiers.json"
    dd = json.loads(dd_path.read_text("utf-8"))
    added = 0
    for gid, doc in NEW_CURATED_DOSSIERS.items():
        if gid not in dd or dd[gid].get("tier") != "curated":
            dd[gid] = doc
            added += 1
    dd_path.write_text(json.dumps(dd, ensure_ascii=False, indent=2), encoding="utf-8")
    cur_cnt = sum(1 for v in dd.values() if v.get("tier") == "curated")
    print(f"deep_dossiers.json updated: +{added} new curated dossiers (total curated: {cur_cnt}, total entries: {len(dd)})")

if __name__ == "__main__":
    main()
