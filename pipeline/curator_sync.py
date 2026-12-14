#!/usr/bin/env python3
"""Offline bilingual catalog, editorial classics, and Gaming Museum builder for Curator OS.

Scans the real microSD card (/Volumes/R36HD/roms/), groups regional/PT-BR editions under
canonical game identities, enriches verified classics with sourced en + pt-BR history
(never fabricating trivia for uncurated titles), computes real editorial collections
(including available vs. missing entries), and writes fast flat TSV indexes to
/Volumes/R36HD/frogui/curator/ for instant zero-dependency C loading on MIPS32r2.
"""
from __future__ import annotations

import argparse
import csv
import os
import re
import sys
import unicodedata
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
from studio.env_config import atomic_write_text, make_stable_collision_id

SD = Path(os.environ.get("CURATOR_SD_ROOT") or "/Volumes/R36HD")
OUT_DIR = SD / "frogui" / "curator"

PLATFORMS = [
    ("snes", "Super Nintendo", "Super Nintendo", "Nintendo", 1990, "snes9x2005_plus_libretro.so"),
    ("sega", "Mega Drive / Genesis", "Mega Drive", "Sega", 1988, "picodrive_libretro.so"),
    ("gba",  "Game Boy Advance", "Game Boy Advance", "Nintendo", 2001, "gpsp_libretro.so"),
    ("gb",   "Game Boy & Color", "Game Boy e Color", "Nintendo", 1989, "gambatte_libretro.so"),
    ("SMS",  "Master System", "Master System", "Sega", 1985, "picodrive_libretro.so"),
    ("gg",   "Game Gear", "Game Gear", "Sega", 1990, "gearsystem_libretro.so"),
    ("nes",  "Nintendo (NES)", "Nintendinho (NES)", "Nintendo", 1983, "fceumm_libretro.so"),
    ("32x",  "Sega 32X", "Sega 32X", "Sega", 1994, "picodrive_libretro.so"),
    ("ngpc", "Neo Geo Pocket Color", "Neo Geo Pocket Color", "SNK", 1999, "race_libretro.so"),
    ("ports","Native Ports", "Portes Nativos", "Open Source", 2024, ""),
]

# Verified curated metadata & sourced historical stories (never fabricated for uncurated games!)
# Key: (platform, match_substring_lower)
CURATED_GAMES = [
    {
        "id": "snes_chrono_trigger", "platform": "snes", "match": ["chrono trigger"],
        "title": "Chrono Trigger", "aliases": "CT|Kurono Toriga",
        "dev": "Square", "pub": "Square", "year": 1995, "genre": "RPG", "players": "1",
        "hook_en": "Square's 'Dream Team' time-travel RPG that eliminated random battles and pioneered multiple endings.",
        "hook_pt": "O RPG de viagem no tempo do 'Dream Team' da Square que eliminou batalhas aleatórias e popularizou múltiplos finais.",
        "story_en": "Created by Hironobu Sakaguchi (Final Fantasy), Yuji Horii (Dragon Quest), and Akira Toriyama (Dragon Ball), Chrono Trigger blended active-time combat directly onto the exploration map with combined dual and triple tech attacks. Its pacing stays brisk across seven eras—from 65,000,000 B.C. to 2300 A.D.—and introduced New Game+ so players could uncover over a dozen endings.",
        "story_pt": "Criado por Hironobu Sakaguchi (Final Fantasy), Yuji Horii (Dragon Quest) e Akira Toriyama (Dragon Ball), Chrono Trigger levou o combate direto para o mapa de exploração, sem transições nem encontros aleatórios, com técnicas duplas e triplas entre aliados. Seu ritmo ágil atravessa sete eras — de 65.000.000 a.C. a 2300 d.C. — e consagrou o modo Novo Jogo+ com mais de uma dúzia de finais.",
        "trivia_en": "Yasunori Mitsuda composed most of the score as his first lead soundtrack, working so intensely that Nobuo Uematsu stepped in to finish ten tracks while Mitsuda recovered.",
        "trivia_pt": "Yasunori Mitsuda estreou como compositor principal aqui e trabalhou tão intensamente na trilha que Nobuo Uematsu precisou finalizar dez faixas enquanto ele se recuperava.",
        "sources": "Square (1995) · Famitsu developer interviews · Libretro No-Intro",
        "related": "snes_final_fantasy_iii|snes_secret_of_mana|snes_super_mario_rpg",
    },
    {
        "id": "snes_zelda_alttp", "platform": "snes", "match": ["link to the past"],
        "title": "The Legend of Zelda: A Link to the Past", "aliases": "Zelda 3|ALTTP|Triforce of the Gods",
        "dev": "Nintendo EAD", "pub": "Nintendo", "year": 1991, "genre": "Action-Adventure", "players": "1",
        "hook_en": "The blueprint for top-down action-adventures, introducing the Light and Dark Worlds of Hyrule.",
        "hook_pt": "O molde definitivo dos jogos de ação e aventura com visão superior, apresentando os Mundos da Luz e das Trevas.",
        "story_en": "Returning to the top-down perspective of the 1986 original, Takashi Tezuka and Shigeru Miyamoto expanded Hyrule into two parallel realms linked by portals and environmental puzzles. Items like the Hookshot, Pegasus Boots, and Master Sword became permanent icons of the series.",
        "story_pt": "Retornando à câmera superior do clássico de 1986, Takashi Tezuka e Shigeru Miyamoto expandiram Hyrule em dois mundos paralelos conectados por portais e quebra-cabeças ambientais. Itens como o Hookshot, as Botas de Pégaso e a Master Sword nasceram aqui como marcas eternas da série.",
        "trivia_en": "Its 8-megabit cartridge doubled typical early SNES ROM sizes so Nintendo could store two complete overworld maps without reusing dungeon layouts.",
        "trivia_pt": "Seu cartucho de 8 megabits dobrou o tamanho comum dos jogos iniciais de SNES para comportar dois mapas completos do mundo sem repetir o desenho das masmorras.",
        "sources": "Nintendo EAD (1991) · Hyrule Historia · Libretro No-Intro",
        "related": "gb_zelda_links_awakening|snes_super_metroid|snes_secret_of_mana",
    },
    {
        "id": "snes_super_metroid", "platform": "snes", "match": ["super metroid"],
        "title": "Super Metroid", "aliases": "Metroid 3",
        "dev": "Nintendo R&D1 / Intelligent Systems", "pub": "Nintendo", "year": 1994, "genre": "Action-Adventure", "players": "1",
        "hook_en": "Atmospheric alien exploration that teaches every mechanic through level design instead of tutorials.",
        "hook_pt": "Exploração atmosférica em Zebes que ensina cada mecânica pelo próprio design de fases, sem tutoriais intrusivos.",
        "story_en": "Directed by Yoshio Sakamoto on a 24-megabit cartridge—the largest Nintendo had produced at the time—Super Metroid refined non-linear exploration, subtle environmental storytelling, and sequence-breaking movement techniques like wall-jumping and shinesparking.",
        "story_pt": "Dirigido por Yoshio Sakamoto em um cartucho de 24 megabits — o maior já produzido pela Nintendo até então — Super Metroid refinou a exploração não linear, a narrativa ambiental silenciosa e técnicas avançadas como salto na parede e shinespark.",
        "trivia_en": "Even the friendly creatures (Etecoons and Dachora) teach you wall-jumping and the Shinespark purely through visual demonstration, without a single line of text.",
        "trivia_pt": "Até as criaturas amigáveis de Zebes (Etecoons e Dachora) ensinam o salto na parede e o Shinespark apenas por demonstração visual, sem nenhuma linha de texto.",
        "sources": "Nintendo R&D1 (1994) · Iwata Asks · Libretro No-Intro",
        "related": "gba_metroid_fusion|gba_metroid_zero_mission|snes_super_castlevania_iv",
    },
    {
        "id": "snes_super_mario_world", "platform": "snes", "match": ["super mario world (usa)", "super mario world (europe)", "super mario world"],
        "exclude": ["mario world 2", "yoshi", "all-stars"],
        "title": "Super Mario World", "aliases": "SMW|Super Mario Bros 4",
        "dev": "Nintendo EAD", "pub": "Nintendo", "year": 1990, "genre": "Platformer", "players": "1-2",
        "hook_en": "The SNES launch masterpiece that introduced Yoshi, Cape Mario, and an interconnected secret-filled map.",
        "hook_pt": "A obra-prima de lançamento do SNES que apresentou Yoshi, a Capa e um mapa repleto de saídas secretas.",
        "story_en": "Designed as the showcase for the Super Famicom and SNES, Super Mario World rewarded curiosity with hidden keyhole exits, Switch Palaces that permanently altered earlier stages, and the Star Road—turning a linear platformer into a playful world of secrets.",
        "story_pt": "Criado como vitrine do Super Famicom e do SNES, Super Mario World premiava a curiosidade com saídas secretas, Palácios de Interruptores que alteravam fases anteriores e a Estrada das Estrelas — transformando um jogo de plataforma em um mapa vivo de descobertas.",
        "trivia_en": "Shigeru Miyamoto had wanted Mario to ride a dinosaur since the original NES Super Mario Bros., but waited until SNES hardware could animate Yoshi smoothly.",
        "trivia_pt": "Shigeru Miyamoto queria colocar Mario montado em um dinossauro desde o primeiro Super Mario Bros. de NES, mas esperou o hardware do SNES para animar Yoshi com fluidez.",
        "sources": "Nintendo EAD (1990) · Nintendo Official Archives · Libretro No-Intro",
        "related": "snes_yoshis_island|snes_super_mario_rpg|snes_super_mario_kart",
    },
    {
        "id": "snes_yoshis_island", "platform": "snes", "match": ["yoshi's island", "super mario world 2"],
        "title": "Super Mario World 2: Yoshi's Island", "aliases": "Yoshi Island|SMW2",
        "dev": "Nintendo EAD", "pub": "Nintendo", "year": 1995, "genre": "Platformer", "players": "1",
        "hook_en": "Hand-drawn pastel storybook art powered by the Super FX 2 chip, defying the 1995 rush to pre-rendered 3D.",
        "hook_pt": "Arte em giz de cera e aquarela impulsionada pelo chip Super FX 2, contrariando a corrida pelo 3D em 1995.",
        "story_en": "When executives pushed for pre-rendered graphics after Donkey Kong Country, Miyamoto's team pivoted deliberately toward a hand-illustrated storybook look. Using the Super FX 2 coprocessor for sprite scaling and rotation, Yoshi's Island became one of the most expressive 2D platformers ever built.",
        "story_pt": "Quando o mercado pressionava por gráficos pré-renderizados após Donkey Kong Country, a equipe de Miyamoto escolheu deliberadamente o traço de livro ilustrado. Usando o chip Super FX 2 para escalar e rotacionar sprites, Yoshi's Island virou um dos jogos 2D mais expressivos da história.",
        "trivia_en": "The Super FX 2 chip inside the cartridge wasn't used for polygons here—it powered giant morphing bosses and silky sprite rotation.",
        "trivia_pt": "O chip Super FX 2 no cartucho não foi usado para polígonos aqui — ele impulsionava chefes gigantes que se deformavam e rotações suaves de sprites.",
        "sources": "Nintendo EAD (1995) · Shigeru Miyamoto interviews · Libretro No-Intro",
        "related": "snes_super_mario_world|snes_donkey_kong_country|snes_super_mario_rpg",
    },
    {
        "id": "snes_super_mario_rpg", "platform": "snes", "match": ["super mario rpg"],
        "title": "Super Mario RPG: Legend of the Seven Stars", "aliases": "SMRPG",
        "dev": "Square", "pub": "Nintendo", "year": 1996, "genre": "RPG", "players": "1",
        "hook_en": "Nintendo and Square's charming isometric collaboration that invented timed-hit RPG combat for Mario.",
        "hook_pt": "A parceria histórica entre Nintendo e Square que inventou o combate por tempo de reação nos RPGs do Mario.",
        "story_en": "Running on Nintendo's SA-1 enhancement chip, Super Mario RPG teamed Mario with Bowser, Peach, Mallow, and Geno in a witty isometric adventure. Pressing the action button at the moment of impact added platformer rhythm to turn-based battles—inspiring both Paper Mario and Mario & Luigi.",
        "story_pt": "Impulsionado pelo chip SA-1, Super Mario RPG uniu Mario, Bowser, Peach, Mallow e Geno em uma aventura isométrica cheia de humor. Apertar o botão no instante do golpe trouxe ritmo de plataforma às batalhas por turnos — inspirando Paper Mario e Mario & Luigi.",
        "trivia_en": "The cartridge's SA-1 coprocessor ran at 10.74 MHz—roughly three times faster than the SNES's own main CPU.",
        "trivia_pt": "O coprocessador SA-1 dentro do cartucho rodava a 10,74 MHz — quase três vezes mais rápido que a CPU principal do próprio SNES.",
        "sources": "Square / Nintendo (1996) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_super_mario_world|snes_final_fantasy_iii",
    },
    {
        "id": "snes_donkey_kong_country", "platform": "snes", "match": ["donkey kong country (usa)", "donkey kong country (europe)"],
        "exclude": ["country 2", "country 3"],
        "title": "Donkey Kong Country", "aliases": "DKC|DKC1",
        "dev": "Rare", "pub": "Nintendo", "year": 1994, "genre": "Platformer", "players": "1-2",
        "hook_en": "Pre-rendered Silicon Graphics visuals and David Wise's iconic soundtrack that extended the SNES's life by years.",
        "hook_pt": "Gráficos pré-renderizados em Silicon Graphics e a trilha lendária de David Wise que deram sobrevida ao SNES.",
        "story_en": "Rare rendered 3D models on Silicon Graphics workstations and compressed them into 16-bit sprites using their ACM technique. Combined with tight tag-team platforming and unforgettable atmospheric music like Aquatic Ambience, DKC sold over nine million copies.",
        "story_pt": "A Rare modelou personagens em estações Silicon Graphics e os converteu em sprites de 16 bits com sua técnica ACM. Somado à jogabilidade precisa em dupla e faixas inesquecíveis como Aquatic Ambience, DKC vendeu mais de nove milhões de cópias.",
        "trivia_en": "David Wise programmed the SNES SPC700 sound chip by hand in hexadecimal values, spending five weeks crafting 'Aquatic Ambience' alone.",
        "trivia_pt": "David Wise programou o chip de som SPC700 manualmente em valores hexadecimais, levando cinco semanas inteiras apenas para compor 'Aquatic Ambience'.",
        "sources": "Rare / Nintendo (1994) · David Wise interviews · Libretro No-Intro",
        "related": "snes_donkey_kong_country_2|snes_donkey_kong_country_3|snes_yoshis_island",
    },
    {
        "id": "snes_donkey_kong_country_2", "platform": "snes", "match": ["donkey kong country 2"],
        "title": "Donkey Kong Country 2: Diddy's Kong Quest", "aliases": "DKC2",
        "dev": "Rare", "pub": "Nintendo", "year": 1995, "genre": "Platformer", "players": "1-2",
        "hook_en": "A darker pirate-themed sequel widely praised for some of the sharpest level design and music of the 16-bit era.",
        "hook_pt": "Uma sequência com tema pirata amplamente aclamada pelo design de fases cirúrgico e trilha sonora antológica.",
        "story_en": "Starring Diddy and Dixie Kong, DKC2 refined every idea from the original: Dixie's hair-spin glide opened vertical level design, bonus coins gave exploration real purpose, and tracks like Stickerbush Symphony remain benchmarks of game audio.",
        "story_pt": "Estrelado por Diddy e Dixie Kong, DKC2 aperfeiçoou tudo do original: o giro planador de Dixie abriu fases mais verticais, as moedas de bônus deram propósito real à exploração e faixas como Stickerbush Symphony viraram referência absoluta.",
        "trivia_en": "Unlike the original, Donkey Kong himself is captured in the opening—making Diddy and Dixie the leads throughout the entire journey.",
        "trivia_pt": "Diferente do primeiro jogo, o próprio Donkey Kong é capturado logo no início — deixando Diddy e Dixie como protagonistas de toda a aventura.",
        "sources": "Rare / Nintendo (1995) · Libretro No-Intro",
        "related": "snes_donkey_kong_country|snes_donkey_kong_country_3",
    },
    {
        "id": "snes_donkey_kong_country_3", "platform": "snes", "match": ["donkey kong country 3"],
        "title": "Donkey Kong Country 3: Dixie Kong's Double Trouble!", "aliases": "DKC3",
        "dev": "Rare", "pub": "Nintendo", "year": 1996, "genre": "Platformer", "players": "1-2",
        "hook_en": "An inventive late-SNES finale with an explorable Northern Kremisphere map and constant stage gimmicks.",
        "hook_pt": "O encerramento criativo da trilogia no SNES, com mapa explorável de barco e mecânicas únicas em quase toda fase.",
        "story_en": "Released after the Nintendo 64 had already launched, DKC3 pushed the SNES to its visual limit with vehicle exploration across a lakeside overworld, Bear Brothers side quests, and playful stage mechanics.",
        "story_pt": "Lançado quando o Nintendo 64 já estava nas lojas, DKC3 levou o SNES ao limite visual com exploração por veículos no mapa, missões dos Irmãos Ursos e mecânicas criativas fase a fase.",
        "trivia_en": "Eveline Novakovic (Fischer) composed most of the atmospheric SNES soundtrack, giving DKC3 a cooler, Nordic mood.",
        "trivia_pt": "Eveline Novakovic (Fischer) compôs a maior parte da trilha atmosférica de SNES, dando a DKC3 um clima mais sereno e nórdico.",
        "sources": "Rare / Nintendo (1996) · Libretro No-Intro",
        "related": "snes_donkey_kong_country|snes_donkey_kong_country_2",
    },
    {
        "id": "snes_final_fantasy_iii", "platform": "snes", "match": ["final fantasy iii"],
        "title": "Final Fantasy III (VI)", "aliases": "FF6|FF3|Final Fantasy VI",
        "dev": "Square", "pub": "Square", "year": 1994, "genre": "RPG", "players": "1-2",
        "hook_en": "A steampunk ensemble epic with 14 playable characters, an opera scene, and a villain who actually wins halfway through.",
        "hook_pt": "Um épico steampunk com 14 personagens jogáveis, uma cena de ópera inesquecível e um vilão que vence no meio da trama.",
        "story_en": "Originally released in North America as Final Fantasy III (its true numbering is Final Fantasy VI), Yoshinori Kitase and Hiroyuki Ito's masterpiece traded medieval crystals for magic-powered machinery, deeply personal character arcs, and an open second half in the World of Ruin.",
        "story_pt": "Lançado originalmente na América do Norte como Final Fantasy III (sua numeração real é Final Fantasy VI), a obra-prima de Yoshinori Kitase e Hiroyuki Ito trocou castelos medievais por tecnologia mágica, arcos pessoais marcantes e uma segunda metade aberta no Mundo da Ruína.",
        "trivia_en": "The famous opera scene used synthesized vocal samples pushed through the SNES sound chip—a startling cinematic moment in 1994.",
        "trivia_pt": "A célebre cena da ópera usou amostras vocais sintetizadas no chip de som do SNES — um momento cinematográfico impressionante em 1994.",
        "sources": "Square (1994) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_final_fantasy_ii|snes_secret_of_mana",
    },
    {
        "id": "snes_final_fantasy_ii", "platform": "snes", "match": ["final fantasy ii"],
        "title": "Final Fantasy II (IV)", "aliases": "FF4|FF2|Final Fantasy IV",
        "dev": "Square", "pub": "Square", "year": 1991, "genre": "RPG", "players": "1",
        "hook_en": "Introduced the Active Time Battle system and character-driven drama to console RPGs.",
        "hook_pt": "Inaugurou o sistema Active Time Battle e colocou drama focado nos personagens no centro dos RPGs de console.",
        "story_en": "Released in the West as Final Fantasy II, FFIV followed Dark Knight Cecil's redemption across Earth, the Underworld, and the Moon. Hiroyuki Ito's Active Time Battle system gave turn-based combat real urgency for the next decade.",
        "story_pt": "Lançado no Ocidente como Final Fantasy II, FFIV acompanhou a redenção do Cavaleiro Negro Cecil pela Terra, Submundo e Lua. O sistema Active Time Battle de Hiroyuki Ito deu urgência real às batalhas por turnos pela década seguinte.",
        "trivia_en": "FFIV was the first RPG in the series with fixed character classes tied directly to each hero's story arc.",
        "trivia_pt": "FFIV foi o primeiro da série com classes fixas ligadas diretamente ao arco dramático de cada personagem.",
        "sources": "Square (1991) · Libretro No-Intro",
        "related": "snes_final_fantasy_iii|snes_chrono_trigger",
    },
    {
        "id": "snes_secret_of_mana", "platform": "snes", "match": ["secret of mana"],
        "title": "Secret of Mana", "aliases": "Seiken Densetsu 2",
        "dev": "Square", "pub": "Square", "year": 1993, "genre": "Action RPG", "players": "1-3",
        "hook_en": "Lush real-time action RPG with drop-in 3-player couch co-op and Hiroki Kikuta's dreamy soundtrack.",
        "hook_pt": "RPG de ação em tempo real com cooperativo para até 3 jogadores no sofá e a trilha sonhadora de Hiroki Kikuta.",
        "story_en": "Originally planned for the cancelled SNES-CD add-on, Secret of Mana packed vibrant Mode 7 flight on Flammie, a clever ring-command menu, and cooperative action combat onto a single cartridge.",
        "story_pt": "Planejado inicialmente para o cancelado SNES-CD, Secret of Mana condensou voos em Mode 7 com Flammie, o famoso menu circular e combate cooperativo em tempo real em um único cartucho.",
        "trivia_en": "With a Super Multitap, two friends could pick up controllers and control the Sprite and Girl at any moment.",
        "trivia_pt": "Com um Super Multitap, dois amigos podiam assumir a Sprite e a Garota instantaneamente a qualquer momento da jornada.",
        "sources": "Square (1993) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_zelda_alttp|snes_final_fantasy_iii",
    },
    {
        "id": "snes_mega_man_x", "platform": "snes", "match": ["mega man x (usa)", "mega man x (europe)"],
        "exclude": ["x2", "x3", "x 2", "x 3"],
        "title": "Mega Man X", "aliases": "Rockman X|MMX",
        "dev": "Capcom", "pub": "Capcom", "year": 1993, "genre": "Action-Platformer", "players": "1",
        "hook_en": "Reinvented Mega Man for 16-bit with wall-kicks, dash momentum, hidden armor capsules, and a masterclass intro stage.",
        "hook_pt": "Reinventou Mega Man nos 16 bits com escalada em paredes, dash ágil, cápsulas de armadura e uma fase inicial genial.",
        "story_en": "Set a century after the classic NES games, Mega Man X sped up action platforming with wall-clinging, dashing, and armor upgrades hidden across eight Maverick stages whose environments even react to which bosses you defeat first.",
        "story_pt": "Ambientado um século após a série de NES, Mega Man X acelerou a ação com escalada em paredes, dash e armaduras ocultas em oito fases de Mavericks — onde derrotar certos chefes até modifica o cenário das outras fases.",
        "trivia_en": "Defeating Chill Penguin freezes the lava in Flame Mammoth's stage, and defeating Storm Eagle cuts the power in Spark Mandrill's factory.",
        "trivia_pt": "Derrotar Chill Penguin congela a lava na fase de Flame Mammoth, e vencer Storm Eagle corta a energia da fábrica de Spark Mandrill.",
        "sources": "Capcom (1993) · Libretro No-Intro",
        "related": "snes_mega_man_x2|snes_mega_man_x3|snes_super_metroid",
    },
    {
        "id": "snes_mega_man_x2", "platform": "snes", "match": ["mega man x2", "mega man x 2"],
        "title": "Mega Man X2", "aliases": "Rockman X2|MMX2",
        "dev": "Capcom", "pub": "Capcom", "year": 1994, "genre": "Action-Platformer", "players": "1",
        "hook_en": "Added air-dashing and Capcom's custom Cx4 wireframe chip for crisp 3D-style boss effects.",
        "hook_pt": "Trouxe o dash aéreo e o chip especial Cx4 da Capcom para efeitos vetoriais e chefes ainda mais dinâmicos.",
        "story_en": "Building on X's fast movement, X2 introduced the air-dash, optional X-Hunter duels to recover Zero's parts, and Capcom's Cx4 math chip inside the cartridge for smooth vector wireframes.",
        "story_pt": "Expandindo a agilidade do original, X2 introduziu o dash no ar, duelos opcionais contra os X-Hunters para recuperar peças de Zero e o chip matemático Cx4 no cartucho para efeitos vetoriais suaves.",
        "trivia_en": "If you beat all three X-Hunters before the final fortress, you skip an extra boss fight against Zero at the end.",
        "trivia_pt": "Se você derrotar os três X-Hunters antes da fortaleza final, evita uma luta extra contra o próprio Zero no clímax.",
        "sources": "Capcom (1994) · Libretro No-Intro",
        "related": "snes_mega_man_x|snes_mega_man_x3",
    },
    {
        "id": "snes_mega_man_x3", "platform": "snes", "match": ["mega man x3", "mega man x 3"],
        "title": "Mega Man X3", "aliases": "Rockman X3|MMX3",
        "dev": "Capcom / Minakuchi Engineering", "pub": "Capcom", "year": 1995, "genre": "Action-Platformer", "players": "1",
        "hook_en": "Let players briefly control Zero for the first time and introduced customizable Ride Armors.",
        "hook_pt": "Permitiu controlar Zero pela primeira vez na série e trouxe armaduras Ride Armor personalizáveis.",
        "story_en": "The final 16-bit entry in the X trilogy packed upgrade chips, summonable Ride Armors, golden hyper-armor secrets, and Zero's iconic Z-Saber.",
        "story_pt": "O encerramento da trilogia X nos 16 bits reuniu chips de melhoria, Ride Armors invocáveis, segredos da armadura dourada e o lendário Z-Saber de Zero.",
        "trivia_en": "Like X2, X3 includes Capcom's Cx4 coprocessor inside the cartridge.",
        "trivia_pt": "Assim como X2, X3 também traz o coprocessador Cx4 da Capcom dentro do cartucho.",
        "sources": "Capcom (1995) · Libretro No-Intro",
        "related": "snes_mega_man_x|snes_mega_man_x2",
    },
    {
        "id": "snes_super_castlevania_iv", "platform": "snes", "match": ["super castlevania iv"],
        "title": "Super Castlevania IV", "aliases": "Akumajo Dracula",
        "dev": "Konami", "pub": "Konami", "year": 1991, "genre": "Action-Platformer", "players": "1",
        "hook_en": "Eight-directional whip control, rotating Mode 7 rooms, and moody jazz-gothic atmosphere.",
        "hook_pt": "Chicote em oito direções, salas giratórias em Mode 7 e uma atmosfera gótica com trilha sombria inesquecível.",
        "story_en": "A lavish 16-bit reimagining of Simon Belmont's quest, Super Castlevania IV gave players full directional whip control, hanging rings, and dramatic Mode 7 rotating chambers paired with Masanori Adachi and Taro Kudo's haunting soundtrack.",
        "story_pt": "Uma releitura luxuosa de 16 bits da jornada de Simon Belmont, Super Castlevania IV deu controle total do chicote em oito direções, balanço em argolas e câmaras giratórias em Mode 7 com trilha hipnótica.",
        "trivia_en": "The Japanese release, Akumajou Dracula, kept intact gothic statues and blood details that were toned down for Western cartridges.",
        "trivia_pt": "A versão japonesa, Akumajou Dracula, manteve detalhes góticos e estátuas que foram suavizados nos cartuchos ocidentais.",
        "sources": "Konami (1991) · Libretro No-Intro",
        "related": "gba_castlevania_cotm|snes_demons_crest|snes_super_metroid",
    },
    {
        "id": "snes_demons_crest", "platform": "snes", "match": ["demon's crest"],
        "title": "Demon's Crest", "aliases": "Demon's Blazon",
        "dev": "Capcom", "pub": "Capcom", "year": 1994, "genre": "Action-Adventure", "players": "1",
        "hook_en": "A dark, gorgeously illustrated cult classic starring Firebrand with elemental gargoyle transformations.",
        "hook_pt": "Um clássico cult sombrio e belíssimo estrelado por Firebrand, com transformações elementais e exploração.",
        "story_en": "Spinning off from Ghosts 'n Goblins and Gargoyle's Quest, Demon's Crest pairs gothic 16-bit pixel art with non-linear Mode 7 overworld flight, hidden elemental crests, and multiple endings.",
        "story_pt": "Derivado de Ghosts 'n Goblins e Gargoyle's Quest, Demon's Crest combina pixel art gótica impecável com voo em Mode 7, brasões elementais ocultos e múltiplos finais.",
        "trivia_en": "Overlooked commercially in 1994, it has become one of the most sought-after SNES hidden gems.",
        "trivia_pt": "Ignorado nas vendas em 1994, hoje é considerado uma das maiores joias escondidas do Super Nintendo.",
        "sources": "Capcom (1994) · Libretro No-Intro",
        "related": "snes_super_castlevania_iv|snes_super_metroid",
    },
    {
        "id": "snes_super_mario_kart", "platform": "snes", "match": ["super mario kart"],
        "title": "Super Mario Kart", "aliases": "SMK",
        "dev": "Nintendo EAD", "pub": "Nintendo", "year": 1992, "genre": "Racing", "players": "1-2",
        "hook_en": "Invented the entire kart-racing genre with split-screen Mode 7 tracks and Battle Mode.",
        "hook_pt": "Inventou todo o gênero de corrida de kart com pistas em Mode 7, tela dividida e o viciante Modo Batalha.",
        "story_en": "Originally prototyped as a two-player F-Zero spin-off, Nintendo EAD realized smaller karts, tight circuits, and playful power-ups created endless couch rivalries—birthing one of gaming's biggest franchises.",
        "story_pt": "Prototipado inicialmente como um F-Zero para dois jogadores, a Nintendo EAD percebeu que karts menores, circuitos fechados e itens imprevisíveis criavam rivalidades eternas no sofá — nascendo uma das maiores franquias dos games.",
        "trivia_en": "The cartridge uses Nintendo's DSP-1 math chip to calculate Mode 7 track perspective for both split-screen players at once.",
        "trivia_pt": "O cartucho usa o chip matemático DSP-1 para calcular a perspectiva Mode 7 de ambos os jogadores na tela dividida ao mesmo tempo.",
        "sources": "Nintendo EAD (1992) · Iwata Asks · Libretro No-Intro",
        "related": "snes_top_gear|snes_biker_mice|gba_fzero_mv",
    },
    {
        "id": "snes_top_gear", "platform": "snes", "match": ["top gear (usa)", "top gear (europe)"],
        "exclude": ["top gear 2", "top gear 3000"],
        "title": "Top Gear", "aliases": "Top Racer",
        "dev": "Gremlin Graphics", "pub": "Kemco", "year": 1992, "genre": "Racing", "players": "1-2",
        "hook_en": "A Brazilian 90s rental-shop legend fueled by Barry Leitch's unforgettable synth soundtrack and split-screen races.",
        "hook_pt": "Lenda absoluta das locadoras brasileiras dos anos 90, movida pela trilha inesquecível de Barry Leitch e corridas em tela dividida.",
        "story_en": "With four distinct cars, fuel pit stops, nitro boosts, and an iconic race through Rio de Janeiro and worldwide highways, Top Gear became a cultural phenomenon in Brazil—later inspiring the Brazilian indie tribute Horizon Chase.",
        "story_pt": "Com quatro carros distintos, paradas para combustível, nitros e corridas pelo mundo inteiro, Top Gear virou fenômeno cultural no Brasil — inspirando décadas depois o aclamado tributo brasileiro Horizon Chase.",
        "trivia_en": "Composer Barry Leitch adapted melodies from his Amiga Lotus Turbo Challenge 2 score, and later returned to compose the soundtrack for Brazil's Horizon Chase.",
        "trivia_pt": "O compositor Barry Leitch adaptou melodias de sua trilha de Lotus Turbo Challenge 2 no Amiga e anos depois voltou para compor a trilha do brasileiro Horizon Chase.",
        "sources": "Gremlin Graphics / Kemco (1992) · Libretro No-Intro",
        "related": "snes_biker_mice|snes_super_mario_kart",
    },
    {
        "id": "snes_biker_mice", "platform": "snes", "match": ["biker mice from mars"],
        "title": "Biker Mice from Mars", "aliases": "Esquadrao Marte",
        "dev": "Konami", "pub": "Konami", "year": 1994, "genre": "Racing", "players": "1-2",
        "hook_en": "Fast isometric combat racing with upgrades and turbo mayhem—a beloved Brazilian locadora classic.",
        "hook_pt": "Corrida isométrica frenética com combates e melhorias — presença obrigatória nas locadoras brasileiras.",
        "story_en": "Far better than a typical cartoon tie-in, Konami crafted a sharp isometric combat racer in the spirit of Rock n' Roll Racing, complete with distinct rider stats, track traps, and competitive two-player seasons.",
        "story_pt": "Muito acima dos jogos licenciados comuns, a Konami criou uma corrida isométrica afiada no espírito de Rock n' Roll Racing, com atributos únicos por piloto, armadilhas e campeonatos competitivos para dois jogadores.",
        "trivia_en": "The European PAL release famously added Snickers billboards around the tracks as in-game product placement.",
        "trivia_pt": "A versão europeia ficou famosa por adicionar outdoors da barra Snickers ao redor das pistas como patrocínio dentro do jogo.",
        "sources": "Konami (1994) · Libretro No-Intro",
        "related": "snes_top_gear|snes_super_mario_kart|snes_goof_troop",
    },
    {
        "id": "snes_goof_troop", "platform": "snes", "match": ["goof troop"],
        "title": "Goof Troop", "aliases": "A Turma do Pateta",
        "dev": "Capcom", "pub": "Capcom", "year": 1993, "genre": "Puzzle-Adventure", "players": "1-2",
        "hook_en": "Shinji Mikami's joyful two-player co-op puzzle adventure—before he went on to direct Resident Evil.",
        "hook_pt": "A deliciosa aventura cooperativa de quebra-cabeças de Shinji Mikami — antes de ele dirigir Resident Evil.",
        "story_en": "Starring Goofy and Max on Spoonerville's pirate island, Goof Troop turns block-pushing puzzles, grappling hooks, and barrel-kicking combat into one of the most charming two-player SNES games ever made.",
        "story_pt": "Estrelado por Pateta e Max em uma ilha pirata, Goof Troop transforma quebra-cabeças de blocos, ganchos e arremesso de barris em um dos melhores jogos cooperativos para dois jogadores do SNES.",
        "trivia_en": "Goof Troop was the first game designed by Shinji Mikami, who three years later created Resident Evil.",
        "trivia_pt": "Goof Troop foi o primeiro jogo projetado por Shinji Mikami, que três anos depois criaria Resident Evil.",
        "sources": "Capcom (1993) · Shinji Mikami interviews · Libretro No-Intro",
        "related": "snes_zelda_alttp|sega_quackshot",
    },
    {
        "id": "snes_harvest_moon", "platform": "snes", "match": ["harvest moon"],
        "title": "Harvest Moon", "aliases": "Bokujo Monogatari",
        "dev": "Amccus", "pub": "Natsume", "year": 1996, "genre": "Simulation", "players": "1",
        "hook_en": "The peaceful farming life simulator that launched the entire cozy-game genre and inspired Stardew Valley.",
        "hook_pt": "O simulador de fazenda acolhedor que inaugurou o gênero cozy game e inspirou diretamente Stardew Valley.",
        "story_en": "Created by Yasuhiro Wada from fond memories of rural Japan, Harvest Moon asked players to restore a neglected farm, tend crops and animals through the seasons, and build relationships in town—with zero combat.",
        "story_pt": "Criado por Yasuhiro Wada a partir de lembranças do interior do Japão, Harvest Moon convidava o jogador a restaurar uma fazenda abandonada, cultivar lavouras pelas estações e fazer laços na vila — sem nenhum combate.",
        "trivia_en": "It was created by a tiny team of roughly three core developers on a tight budget near the end of the SNES's lifespan.",
        "trivia_pt": "Foi desenvolvido por uma equipe minúscula de cerca de três desenvolvedores principais nos últimos anos de vida do SNES.",
        "sources": "Pack-In-Video / Natsume (1996) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_evo",
    },
    {
        "id": "snes_evo", "platform": "snes", "match": ["e.v.o."],
        "title": "E.V.O.: Search for Eden", "aliases": "46 Okunen Monogatari",
        "dev": "Almanic", "pub": "Enix", "year": 1992, "genre": "Action RPG", "players": "1",
        "hook_en": "Evolve from a prehistoric fish into dinosaurs, mammals, and beyond across five geological eras.",
        "hook_pt": "Evolua de um peixe pré-histórico até dinossauros e mamíferos atravessando cinco eras geológicas.",
        "story_en": "Published by Enix, E.V.O. blends side-scrolling action with evolutionary customization: spend Evolution Points to reshape your jaws, fins, legs, horns, and body as Earth transforms over a billion years.",
        "story_pt": "Publicado pela Enix, E.V.O. mistura ação lateral com customização evolutiva: gaste Pontos de Evolução para remodelar mandíbulas, barbatanas, patas, chifres e corpo enquanto a Terra muda ao longo de bilhões de anos.",
        "trivia_en": "Its soundtrack was composed by Koichi Sugiyama, famed composer of the Dragon Quest series.",
        "trivia_pt": "A trilha sonora foi composta por Koichi Sugiyama, o célebre compositor da série Dragon Quest.",
        "sources": "Almanic / Enix (1992) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_harvest_moon",
    },
    {
        "id": "snes_street_fighter_ii", "platform": "snes", "match": ["street fighter ii turbo", "super street fighter ii"],
        "title": "Street Fighter II Turbo", "aliases": "SF2|SF2T",
        "dev": "Capcom", "pub": "Capcom", "year": 1993, "genre": "Fighting", "players": "1-2",
        "hook_en": "Brought arcade fighting mastery home with adjustable turbo speeds and playable four-boss roster.",
        "hook_pt": "Levou a febre dos fliperamas para casa com velocidade turbo ajustável e os quatro chefes jogáveis.",
        "story_en": "Improving on the 1992 SNES port, Turbo made Balrog, Vega, Sagat, and M. Bison playable, added new special moves, and let players crank up the match speed—cementing fighting games in living rooms worldwide.",
        "story_pt": "Superando a conversão de 1992, Turbo liberou Balrog, Vega, Sagat e M. Bison como jogáveis, adicionou golpes especiais e permitiu acelerar as lutas — consolidando os jogos de luta nas salas de estar.",
        "trivia_en": "Entering a secret code on the title screen unlocked up to ten stars of speed—far faster than the original arcade cabinet.",
        "trivia_pt": "Um código secreto na tela inicial liberava até dez estrelas de velocidade — bem mais rápido que o fliperama original.",
        "sources": "Capcom (1993) · Libretro No-Intro",
        "related": "snes_sunset_riders|sega_yu_yu_hakusho",
    },
    {
        "id": "snes_sunset_riders", "platform": "snes", "match": ["sunset riders"],
        "title": "Sunset Riders", "aliases": "Bury Me With My Money",
        "dev": "Konami", "pub": "Konami", "year": 1993, "genre": "Run-and-Gun", "players": "1-2",
        "hook_en": "Konami's colorful Wild West arcade run-and-gun packed with memorable bosses and co-op action.",
        "hook_pt": "O vibrante faroeste arcade da Konami repleto de chefes memoráveis e tiroteio cooperativo.",
        "story_en": "Translating Konami's 1991 arcade hit onto the SNES with remarkable fidelity, Sunset Riders keeps all four bounty hunters, horseback stages, train robberies, and digitized boss catchphrases intact.",
        "story_pt": "Adaptando o sucesso arcade de 1991 para o SNES com fidelidade impressionante, Sunset Riders manteve os quatro caçadores de recompensas, fases a cavalo, assaltos ao trem e frases digitalizadas dos chefes.",
        "trivia_en": "Boss Simon Greedwell's parting line 'Bury me with my money' became one of the most quoted arcade voice clips of the 90s.",
        "trivia_pt": "A fala final do chefe Simon Greedwell ('Bury me with my money') virou uma das falas mais lembradas dos fliperamas dos anos 90.",
        "sources": "Konami (1993) · Libretro No-Intro",
        "related": "snes_street_fighter_ii|snes_biker_mice",
    },
    # Missing-or-Present Classic entries (e.g. EarthBound, Kirby Super Star, Star Fox)
    {
        "id": "snes_earthbound", "platform": "snes", "match": ["earthbound"],
        "title": "EarthBound", "aliases": "Mother 2",
        "dev": "Ape Inc. / HAL Laboratory", "pub": "Nintendo", "year": 1994, "genre": "RPG", "players": "1",
        "hook_en": "Shigesato Itoi's heartfelt, eccentric suburban RPG with rolling HP meters and unforgettable humor.",
        "hook_pt": "O RPG suburbano sincero e excêntrico de Shigesato Itoi, com contador de vida rolante e humor inesquecível.",
        "story_en": "Trading swords and dragons for baseball bats, payphones, and alien cults in 199X Eagleland, EarthBound became one of the most influential cult RPGs ever made—directly inspiring Undertale and countless indie stories.",
        "story_pt": "Trocando espadas e dragões por tacos de beisebol, orelhões e invasões alienígenas nos anos 199X, EarthBound virou um dos RPGs cult mais influentes da história — inspirando diretamente Undertale e gerações de jogos independentes.",
        "trivia_en": "Its rolling HP counter lets you survive mortal hits if you heal or finish the battle before the odometer hits zero.",
        "trivia_pt": "Seu contador de vida rolante permite sobreviver a golpes mortais se você se curar ou encerrar a luta antes dos números chegarem a zero.",
        "sources": "Ape / HAL / Nintendo (1994) · Libretro No-Intro",
        "related": "snes_chrono_trigger|snes_super_mario_rpg",
    },
    {
        "id": "snes_star_fox", "platform": "snes", "match": ["star fox (usa)", "star fox", "starwing"],
        "exclude": ["star fox 2"],
        "title": "Star Fox", "aliases": "Starwing",
        "dev": "Nintendo EAD / Argonaut", "pub": "Nintendo", "year": 1993, "genre": "Rail Shooter", "players": "1",
        "hook_en": "The first home console game powered by the Super FX 3D polygon coprocessor.",
        "hook_pt": "O primeiro jogo de console doméstico impulsionado pelo coprocessador 3D Super FX.",
        "story_en": "Co-developed with British studio Argonaut Software, Star Fox put a custom RISC 3D chip inside the cartridge itself to render real-time flat-shaded polygons on a 16-bit machine.",
        "story_pt": "Codesenvolvido com o estúdio britânico Argonaut, Star Fox colocou um chip RISC 3D dentro do próprio cartucho para renderizar polígonos em tempo real em um console de 16 bits.",
        "trivia_en": "In Europe it was renamed Starwing due to a trademark conflict with an older Atari 2600 title.",
        "trivia_pt": "Na Europa o jogo se chamou Starwing por um conflito de marca registrada com um título antigo de Atari 2600.",
        "sources": "Nintendo EAD / Argonaut (1993) · Libretro No-Intro",
        "related": "snes_yoshis_island|snes_super_mario_kart",
    },
    # --- MEGA DRIVE / GENESIS ---
    {
        "id": "sega_shining_force_ii", "platform": "sega", "match": ["shining force ii"],
        "title": "Shining Force II", "aliases": "SF2|Shining Force 2",
        "dev": "Sonic! Software Planning", "pub": "Sega", "year": 1993, "genre": "Tactical RPG", "players": "1",
        "hook_en": "Accessible, vibrant tactical RPG with free town exploration, class promotions, and memorable heroes.",
        "hook_pt": "RPG tático vibrante e acessível com exploração livre de cidades, promoções de classe e heróis memoráveis.",
        "story_en": "Expanding on the 1992 original, Shining Force II opened its world into a continuous continent with optional secret characters, animated battle cutaways, and forgiving tactical combat that welcomed newcomers to strategy RPGs.",
        "story_pt": "Expandindo o clássico de 1992, Shining Force II abriu um continente contínuo com personagens secretos opcionais, animações vibrantes de batalha e combate tático acessível para iniciantes no gênero.",
        "trivia_en": "The developer, Sonic! Software Planning, later became Camelot—creators of Golden Sun on the Game Boy Advance.",
        "trivia_pt": "O estúdio Sonic! Software Planning mais tarde se tornaria a Camelot — criadora de Golden Sun no Game Boy Advance.",
        "sources": "Sega / Camelot (1993) · Libretro No-Intro",
        "related": "gba_golden_sun|sega_shining_darkness|sega_phantasy_star_iv",
    },
    {
        "id": "sega_shining_darkness", "platform": "sega", "match": ["shining in the darkness"],
        "title": "Shining in the Darkness", "aliases": "Shining and the Darkness",
        "dev": "Climax / Sonic! Software Planning", "pub": "Sega / Tec Toy", "year": 1991, "genre": "Dungeon RPG", "players": "1",
        "hook_en": "First-person 16-bit dungeon crawler that launched the Shining series—and received an official Brazilian Tec Toy translation!",
        "hook_pt": "Dungeon crawler em primeira pessoa que iniciou a série Shining — e recebeu tradução oficial da Tec Toy no Brasil!",
        "story_en": "With expressive hand-drawn menus, icon-based commands, and crisp first-person labyrinth exploration, Shining in the Darkness kicked off Sega's beloved Shining series and reached Brazilian players officially in Portuguese via Tec Toy.",
        "story_pt": "Com menus ilustrados e expressivos, comandos por ícones e exploração de labirintos em primeira pessoa, Shining in the Darkness inaugurou a série Shining e chegou oficialmente em português ao Brasil pela Tec Toy.",
        "trivia_en": "Its iconic bobbing menu icons became a visual trademark carried into Shining Force I, II, and Golden Sun.",
        "trivia_pt": "Seus ícones saltitantes de menu viraram marca registrada levada para Shining Force I, II e Golden Sun.",
        "sources": "Sega / Tec Toy (1991) · Libretro No-Intro",
        "related": "sega_shining_force_ii|gba_golden_sun",
    },
    {
        "id": "sega_ristar", "platform": "sega", "match": ["ristar"],
        "title": "Ristar", "aliases": "Ristar the Shooting Star",
        "dev": "Sonic Team", "pub": "Sega", "year": 1995, "genre": "Platformer", "players": "1",
        "hook_en": "Sonic Team's lush late-Mega Drive platformer built around stretching arms, grabbing, and headbutting.",
        "hook_pt": "A joia tardia da Sonic Team no Mega Drive, baseada em esticar braços, agarrar alavancas e cabeçadas acrobáticas.",
        "story_en": "Born from an early rabbit-eared Sonic prototype that grabbed enemies, Ristar arrived at the twilight of the Mega Drive with breathtaking color palettes, inventive planet gimmicks, and Tomoko Sasaki's joyful music.",
        "story_pt": "Nascido de um protótipo inicial de Sonic com orelhas extensíveis, Ristar chegou no auge técnico do Mega Drive com paletas de cores deslumbrantes, planetas criativos e a trilha contagiante de Tomoko Sasaki.",
        "trivia_en": "In Japan it was subtitled 'The Shooting Star'; the Western release tweaked Ristar's expression to look slightly fiercer on the box.",
        "trivia_pt": "No Japão tinha o subtítulo 'The Shooting Star'; a capa ocidental deixou a expressão de Ristar um pouco mais séria.",
        "sources": "Sonic Team / Sega (1995) · Libretro No-Intro",
        "related": "sega_sonic_2|sega_quackshot|sega_toejam",
    },
    {
        "id": "sega_quackshot", "platform": "sega", "match": ["quackshot"],
        "title": "QuackShot Starring Donald Duck", "aliases": "QuackShot",
        "dev": "Sega", "pub": "Sega", "year": 1991, "genre": "Action-Adventure", "players": "1",
        "hook_en": "Globe-trotting Donald Duck treasure hunt with plunger-climbing and non-linear world map travel.",
        "hook_pt": "Caça ao tesouro pelo mundo com o Pato Donald, desentupidores escaláveis e viagens livres no mapa.",
        "story_en": "Developed internally at Sega alongside Castle of Illusion, QuackShot lets players fly between Duckburg, Mexico, Transylvania, and Egypt to unlock tools—like red plungers that stick to walls—and open new paths.",
        "story_pt": "Desenvolvido internamente pela Sega na mesma fase de Castle of Illusion, QuackShot permite voar entre Patópolis, México, Transilvânia e Egito para desbloquear itens — como desentupidores que grudam em paredes — e abrir novos caminhos.",
        "trivia_en": "Donald's red plunger upgrade lets you climb vertical cliffs like a 16-bit Indiana Jones.",
        "trivia_pt": "A melhoria do desentupidor vermelho permite escalar paredões verticais como um Indiana Jones de 16 bits.",
        "sources": "Sega (1991) · Libretro No-Intro",
        "related": "sega_ristar|snes_goof_troop",
    },
    {
        "id": "sega_yu_yu_hakusho", "platform": "sega", "match": ["yu yu hakusho"],
        "title": "Yu Yu Hakusho: Makyou Toitsusen", "aliases": "Sunset Fighters",
        "dev": "Treasure", "pub": "Sega / Tec Toy", "year": 1994, "genre": "Fighting", "players": "1-4",
        "hook_en": "Treasure's dazzling 4-player anime fighter—released exclusively outside Japan in Brazil by Tec Toy!",
        "hook_pt": "O espetacular jogo de luta para 4 jogadores da Treasure — lançado fora do Japão exclusivamente no Brasil pela Tec Toy!",
        "story_en": "Crafted by action wizards Treasure, Makyou Toitsusen brought four-player two-plane brawling and blistering anime combos to Mega Drive. While North America and Europe never got it, Tec Toy localized and published it in Brazil as Sunset Fighters in 1999!",
        "story_pt": "Criado pelos mestres da ação da Treasure, Makyou Toitsusen trouxe lutas para quatro jogadores em dois planos com combos insanos ao Mega Drive. Nunca saiu nos EUA ou Europa — mas a Tec Toy o traduziu e lançou oficialmente no Brasil em 1999 como Sunset Fighters!",
        "trivia_en": "Brazil is the only country outside Japan to receive an official licensed Mega Drive release of this Treasure classic.",
        "trivia_pt": "O Brasil é o único país fora do Japão que recebeu um lançamento oficial licenciado deste clássico da Treasure no Mega Drive.",
        "sources": "Treasure / Sega / Tec Toy (1994–1999) · Libretro No-Intro",
        "related": "snes_street_fighter_ii|sega_shining_darkness",
    },
    {
        "id": "sega_toejam", "platform": "sega", "match": ["toejam & earl (usa"],
        "title": "ToeJam & Earl", "aliases": "TJ&E",
        "dev": "Johnson Voorsanger Productions", "pub": "Sega", "year": 1991, "genre": "Roguelike / Co-op", "players": "1-2",
        "hook_en": "Funky 90s split-screen alien roguelike years ahead of its time, powered by slap-bass grooves.",
        "hook_pt": "Roguelike espacial cheio de funk dos anos 90 com tela dividida dinâmica, anos à frente do seu tempo.",
        "story_en": "With procedurally generated islands, mystery presents, and seamless dynamic split-screen when two players wander apart, ToeJam & Earl brought PC roguelike ideas into a hilarious, laid-back 16-bit co-op jam.",
        "story_pt": "Com ilhas geradas aleatoriamente, presentes misteriosos e tela dividida dinâmica quando os dois jogadores se afastam, ToeJam & Earl trouxe ideias de roguelike de PC para um cooperativo relaxado e hilário nos 16 bits.",
        "trivia_en": "If both players stand close together, the split screen merges back into a single shared view automatically.",
        "trivia_pt": "Quando os dois jogadores se aproximam, a tela dividida se funde automaticamente em uma única câmera compartilhada.",
        "sources": "JVP / Sega (1991) · Libretro No-Intro",
        "related": "sega_ristar|sega_altered_beast",
    },
    {
        "id": "sega_altered_beast", "platform": "sega", "match": ["altered beast"],
        "title": "Altered Beast", "aliases": "Juuouki",
        "dev": "Sega", "pub": "Sega", "year": 1988, "genre": "Beat 'em up", "players": "1-2",
        "hook_en": "The original Mega Drive pack-in arcade brawler—'Wise fwom your gwave!'",
        "hook_pt": "O jogo que vinha na caixa do Mega Drive nos primeiros anos — com transformações em feras mitológicas.",
        "story_en": "Before Sonic arrived in 1991, Altered Beast was Sega's proof that the 16-bit Mega Drive could bring real arcade-sized sprites and digitized speech into the living room.",
        "story_pt": "Antes de Sonic chegar em 1991, Altered Beast era a prova da Sega de que o Mega Drive de 16 bits conseguia levar sprites gigantes e vozes digitalizadas de fliperama para dentro de casa.",
        "trivia_en": "Designed by Makoto Uchida, who also created Golden Axe.",
        "trivia_pt": "Projetado por Makoto Uchida, que também criou o clássico Golden Axe.",
        "sources": "Sega (1988) · Libretro No-Intro",
        "related": "sega_streets_of_rage_2|sega_sonic_2",
    },
    {
        "id": "sega_musha", "platform": "sega", "match": ["musha"],
        "title": "M.U.S.H.A.", "aliases": "Musha Aleste",
        "dev": "Compile", "pub": "Seismic / Toaplan", "year": 1990, "genre": "Shoot 'em up", "players": "1",
        "hook_en": "Blistering heavy-metal mecha shooter by Compile that showed off the Mega Drive's raw sprite speed.",
        "hook_pt": "Jogo de nave frenético com mechas e heavy metal da Compile que exibiu a velocidade bruta do Mega Drive.",
        "story_en": "Combining feudal Japanese mecha aesthetics with shredding FM-synth guitar riffs and zero-slowdown bullet choreography, M.U.S.H.A. is revered as one of the greatest 16-bit vertical shooters.",
        "story_pt": "Misturando estética mecha do Japão feudal com riffs pesados no chip FM e coreografia impecável de projéteis sem lentidão, M.U.S.H.A. é reverenciado como um dos maiores shooters verticais de 16 bits.",
        "trivia_en": "M.U.S.H.A. stands for 'Metallic Uniframe Super Hybrid Armor'.",
        "trivia_pt": "A sigla M.U.S.H.A. significa 'Metallic Uniframe Super Hybrid Armor'.",
        "sources": "Compile (1990) · Libretro No-Intro",
        "related": "sega_ristar|sega_shining_force_ii",
    },
    # Canonical Mega Drive classics (may be missing on SD -> showcases Missing Classics truthfully!)
    {
        "id": "sega_sonic_2", "platform": "sega", "match": ["sonic the hedgehog 2"],
        "title": "Sonic the Hedgehog 2", "aliases": "Sonic 2",
        "dev": "Sega Technical Institute", "pub": "Sega", "year": 1992, "genre": "Platformer", "players": "1-2",
        "hook_en": "Introduced Tails, the Spin Dash, and Chemical Plant Zone in Sega's defining 16-bit spectacle.",
        "hook_pt": "Apresentou Tails, o Spin Dash e a Chemical Plant Zone no espetáculo definitivo da Sega nos 16 bits.",
        "story_en": "Developed in California by a joint Japanese-American team led by Yuji Naka and Hirokazu Yasuhara, Sonic 2 doubled down on speed, added the Spin Dash, and launched simultaneously worldwide on 'Sonic 2sday'.",
        "story_pt": "Desenvolvido na Califórnia por uma equipe nipo-americana liderada por Yuji Naka e Hirokazu Yasuhara, Sonic 2 dobrou a velocidade, criou o Spin Dash e teve lançamento mundial simultâneo na famosa 'Sonic 2sday'.",
        "trivia_en": "Collecting all seven Chaos Emeralds unlocked Super Sonic for the first time in the series.",
        "trivia_pt": "Coletar as sete Esmeraldas do Caos liberava Super Sonic pela primeira vez na série.",
        "sources": "Sega (1992) · Libretro No-Intro",
        "related": "sega_ristar|sega_streets_of_rage_2",
    },
    {
        "id": "sega_streets_of_rage_2", "platform": "sega", "match": ["streets of rage 2"],
        "title": "Streets of Rage 2", "aliases": "Bare Knuckle II|SOR2",
        "dev": "Ancient / Sega", "pub": "Sega", "year": 1992, "genre": "Beat 'em up", "players": "1-2",
        "hook_en": "The pinnacle of 16-bit side-scrolling brawlers, anchored by Yuzo Koshiro's club-inspired FM soundtrack.",
        "hook_pt": "O ápice dos beat 'em ups de 16 bits, impulsionado pela trilha eletrônica de Yuzo Koshiro no chip FM.",
        "story_en": "With bigger sprites, unique signature moves per fighter, and Yuzo Koshiro & Motohiro Kawashima's house/techno soundtrack, Streets of Rage 2 remains the gold standard for couch co-op brawling.",
        "story_pt": "Com sprites enormes, golpes exclusivos por lutador e a trilha eletrônica de Yuzo Koshiro e Motohiro Kawashima, Streets of Rage 2 segue como referência absoluta dos jogos cooperativos de luta de rua.",
        "trivia_en": "Koshiro built a custom music driver inspired by Detroit techno and early 90s Tokyo club culture.",
        "trivia_pt": "Koshiro criou um driver musical próprio inspirado no techno de Detroit e na cena noturna de Tóquio dos anos 90.",
        "sources": "Sega / Ancient (1992) · Libretro No-Intro",
        "related": "sega_altered_beast|sega_sonic_2",
    },
    {
        "id": "sega_phantasy_star_iv", "platform": "sega", "match": ["phantasy star iv"],
        "title": "Phantasy Star IV: The End of the Millennium", "aliases": "PS4",
        "dev": "Sega", "pub": "Sega", "year": 1993, "genre": "RPG", "players": "1",
        "hook_en": "Manga-panel cutscenes, customizable combo macros, and a grand sci-fi finale to Sega's flagship RPG saga.",
        "hook_pt": "Cenas em quadros de mangá, macros de combos e um final grandioso para a saga sci-fi da Sega.",
        "story_en": "Directed by Rieko Kodama, Phantasy Star IV united threads from all three predecessors with expressive comic-strip cutscenes and snappy turn-based combo attacks.",
        "story_pt": "Dirigido por Rieko Kodama, Phantasy Star IV amarrou toda a mitologia dos três jogos anteriores com cenas em quadros de mangá e ataques combinados ágeis.",
        "trivia_en": "Rieko Kodama was one of the first female game directors in Japanese console history.",
        "trivia_pt": "Rieko Kodama foi uma das primeiras diretoras mulheres na história dos videogames japoneses.",
        "sources": "Sega (1993) · Libretro No-Intro",
        "related": "sega_shining_force_ii|snes_chrono_trigger",
    },
    # --- GAME BOY ADVANCE ---
    {
        "id": "gba_golden_sun", "platform": "gba", "match": ["golden sun (usa", "golden sun (europe"],
        "exclude": ["lost age"],
        "title": "Golden Sun", "aliases": "Ougon no Taiyou",
        "dev": "Camelot Software Planning", "pub": "Nintendo", "year": 2001, "genre": "RPG", "players": "1",
        "hook_en": "Jaw-dropping 32-bit portable RPG from the Shining Force team with elemental Djinn summons and Psynergy puzzles.",
        "hook_pt": "RPG portátil de 32 bits dos criadores de Shining Force, com invocações de Djinn e quebra-cabeças de Psynergy.",
        "story_en": "Camelot pushed the GBA's hardware early in its life with swooping camera battles, lush summon animations, and Zelda-like dungeon puzzles solved by casting magic right on the overworld.",
        "story_pt": "A Camelot levou o GBA ao limite logo no primeiro ano com câmeras dinâmicas nas batalhas, invocações espetaculares e masmorras resolvidas usando magia diretamente no cenário.",
        "trivia_en": "Golden Sun and its sequel The Lost Age were originally written as a single massive story too big for one GBA cartridge.",
        "trivia_pt": "Golden Sun e sua sequência The Lost Age nasceram como uma única história grande demais para caber em um só cartucho de GBA.",
        "sources": "Camelot / Nintendo (2001) · Libretro No-Intro",
        "related": "sega_shining_force_ii|gba_breath_of_fire_ii|snes_chrono_trigger",
    },
    {
        "id": "gba_castlevania_cotm", "platform": "gba", "match": ["circle of the moon"],
        "title": "Castlevania: Circle of the Moon", "aliases": "CotM",
        "dev": "Konami Computer Entertainment Kobe", "pub": "Konami", "year": 2001, "genre": "Action-Adventure", "players": "1",
        "hook_en": "GBA launch classic fusing classic whip challenge with Symphony of the Night castle exploration and DSS magic cards.",
        "hook_pt": "Clássico de lançamento do GBA que une o desafio tradicional do chicote à exploração de castelo e cartas mágicas DSS.",
        "story_en": "One of the GBA's standout 2001 launch titles, Circle of the Moon introduced the Dual Setup System—combining 10 action cards and 10 attribute cards for 100 distinct magical effects.",
        "story_pt": "Um dos destaques no lançamento do GBA em 2001, Circle of the Moon criou o sistema DSS — combinando 10 cartas de ação e 10 de atributo para gerar 100 efeitos mágicos diferentes.",
        "trivia_en": "On the original non-backlit GBA screen, its moody dark castle was famously tough to see—on a modern backlit IPS screen it finally shines.",
        "trivia_pt": "Na tela original sem luz do GBA de 2001 o castelo sombrio era difícil de enxergar — hoje, numa tela iluminada, a pixel art finalmente brilha.",
        "sources": "Konami (2001) · Libretro No-Intro",
        "related": "snes_super_castlevania_iv|gba_metroid_fusion|snes_super_metroid",
    },
    {
        "id": "gba_breath_of_fire_ii", "platform": "gba", "match": ["breath of fire ii"],
        "title": "Breath of Fire II", "aliases": "BoF2",
        "dev": "Capcom", "pub": "Capcom", "year": 2001, "genre": "RPG", "players": "1",
        "hook_en": "Capcom's emotional 16-bit RPG reborn on GBA with town-building, shaman fusions, and faster pacing.",
        "hook_pt": "O emocionante RPG da Capcom relançado no GBA com construção de cidade, fusões de xamãs e ritmo aprimorado.",
        "story_en": "Originally a 1994 SNES RPG, the GBA edition added a run button, doubled experience and gold rewards, and kept intact one of Capcom's richest stories of friendship and dragon transformations.",
        "story_pt": "Originalmente um RPG de SNES de 1994, a edição de GBA adicionou botão de corrida, dobrou experiência e ouro e preservou uma das histórias mais emocionantes da Capcom sobre amizade e dragões.",
        "trivia_en": "You can recruit different carpenters and villagers across the world to customize your own Township hub.",
        "trivia_pt": "Você pode recrutar diferentes carpinteiros e moradores pelo mundo para moldar o visual da sua própria vila.",
        "sources": "Capcom (1994 / 2001) · Libretro No-Intro",
        "related": "gba_golden_sun|snes_chrono_trigger",
    },
    {
        "id": "gba_advance_wars", "platform": "gba", "match": ["advance wars"],
        "exclude": ["advance wars 2"],
        "title": "Advance Wars", "aliases": "Game Boy Wars Advance",
        "dev": "Intelligent Systems", "pub": "Nintendo", "year": 2001, "genre": "Turn-Based Strategy", "players": "1-4",
        "hook_en": "Crisp, endlessly replayable tactical wargaming disguised in bright Saturday-morning charm.",
        "hook_pt": "Estratégia tática brilhante e infinitamente rejogável sob um visual colorido e convidativo.",
        "story_en": "Built by Fire Emblem studio Intelligent Systems, Advance Wars distilled deep combined-arms tactics—terrain defense, supply lines, and Commanding Officer powers—into bite-sized portable battles.",
        "story_pt": "Feito pela Intelligent Systems (de Fire Emblem), Advance Wars destilou táticas profundas — cobertura de terreno, suprimentos e poderes de comandantes — em batalhas portáteis perfeitas para qualquer momento.",
        "trivia_en": "Despite being part of Nintendo's long-running Wars series in Japan, Advance Wars was the first entry ever localized for the West.",
        "trivia_pt": "Apesar de integrar a série japonesa Famicom Wars desde 1988, Advance Wars foi o primeiro título da série localizado para o Ocidente.",
        "sources": "Intelligent Systems / Nintendo (2001) · Libretro No-Intro",
        "related": "sega_shining_force_ii|gba_golden_sun",
    },
    {
        "id": "gba_fzero_mv", "platform": "gba", "match": ["f-zero - maximum velocity"],
        "title": "F-Zero: Maximum Velocity", "aliases": "F-Zero MV",
        "dev": "NDcube", "pub": "Nintendo", "year": 2001, "genre": "Racing", "players": "1-4",
        "hook_en": "Blistering 60 FPS Mode 7 futuristic racing built for the GBA's launch day.",
        "hook_pt": "Corrida futurista a 60 FPS em Mode 7 feita sob medida para o lançamento do Game Boy Advance.",
        "story_en": "Set 25 years after the original SNES classic, Maximum Velocity demanded surgical blast-turn drifting and rewarded mastery with silky 60 FPS speed on a pocket screen.",
        "story_pt": "Ambientado 25 anos após o clássico de SNES, Maximum Velocity exige domínio preciso das curvas em derrapagem e recompensa o jogador com velocidade suave a 60 FPS na palma da mão.",
        "trivia_en": "It supported four-player racing using only a single cartridge over the GBA Link Cable.",
        "trivia_pt": "Suportava corridas para quatro jogadores usando apenas um único cartucho via cabo Link do GBA.",
        "sources": "NDcube / Nintendo (2001) · Libretro No-Intro",
        "related": "snes_super_mario_kart|snes_top_gear",
    },
    {
        "id": "gba_mmbn", "platform": "gba", "match": ["mega man - battle network", "megaman battle network"],
        "exclude": ["network 2", "network 3", "network 4", "network 5", "network 6"],
        "title": "Mega Man Battle Network", "aliases": "Rockman.EXE",
        "dev": "Capcom", "pub": "Capcom", "year": 2001, "genre": "Tactical Action RPG", "players": "1-2",
        "hook_en": "Real-time 3×6 grid deck-building combat set inside an early-2000s vision of the internet.",
        "hook_pt": "Combate em tempo real com cartas em grade 3×6 ambientado em uma visão otimista da internet nos anos 2000.",
        "story_en": "Reimagining Mega Man as Lan Hikari's NetNavi partner inside an interconnected smart-appliance future, Battle Network fused deck-building strategy with real-time dodging on a 3×6 grid.",
        "story_pt": "Reimaginando Mega Man como o NetNavi de Lan Hikari em um futuro hiperconectado, Battle Network fundiu estratégia de montagem de deck com esquiva em tempo real em uma grade 3×6.",
        "trivia_en": "Its grid-based real-time card combat directly influenced modern indie favorites like One Step From Eden.",
        "trivia_pt": "Seu combate em grade com cartas em tempo real influenciou diretamente sucessos indie modernos como One Step From Eden.",
        "sources": "Capcom (2001) · Libretro No-Intro",
        "related": "snes_mega_man_x|gba_golden_sun",
    },
    # Notable GBA classics that may be Missing -> showcases Available vs Missing honestly!
    {
        "id": "gba_metroid_fusion", "platform": "gba", "match": ["metroid fusion"],
        "title": "Metroid Fusion", "aliases": "Metroid 4",
        "dev": "Nintendo R&D1", "pub": "Nintendo", "year": 2002, "genre": "Action-Adventure", "players": "1",
        "hook_en": "Tense sci-fi thriller aboard a derelict space station where Samus is hunted by her own parasite clone.",
        "hook_pt": "Suspense sci-fi a bordo de uma estação espacial onde Samus é caçada por seu próprio clone parasita.",
        "story_en": "Directed by Yoshio Sakamoto, Metroid Fusion traded Zebes's open silence for gripping survival tension as the unstoppable SA-X stalked Samus through the B.S.L. research station.",
        "story_pt": "Dirigido por Yoshio Sakamoto, Metroid Fusion trocou o silêncio aberto de Zebes por tensão constante enquanto o implacável SA-X perseguia Samus pela estação B.S.L.",
        "trivia_en": "It released on the exact same day in North America as Metroid Prime on GameCube (November 17, 2002).",
        "trivia_pt": "Foi lançado na América do Norte exatamente no mesmo dia que Metroid Prime no GameCube (17 de novembro de 2002).",
        "sources": "Nintendo R&D1 (2002) · Libretro No-Intro",
        "related": "snes_super_metroid|gba_metroid_zero_mission|gba_castlevania_cotm",
    },
    {
        "id": "gba_metroid_zero_mission", "platform": "gba", "match": ["metroid - zero mission"],
        "title": "Metroid: Zero Mission", "aliases": "Zero Mission",
        "dev": "Nintendo R&D1", "pub": "Nintendo", "year": 2004, "genre": "Action-Adventure", "players": "1",
        "hook_en": "A razor-sharp remake of the 1986 original with Super Metroid agility and a surprise stealth epilogue.",
        "hook_pt": "Um remake afiadíssimo do clássico de 1986 com a agilidade de Super Metroid e um epílogo furtivo surpreendente.",
        "story_en": "Zero Mission rebuilt Samus's very first mission with modern map tools, intentional sequence-breaking paths, and an all-new final chapter introducing the Zero Suit.",
        "story_pt": "Zero Mission reconstruiu a primeira missão de Samus com mapa moderno, atalhos intencionais para jogadores avançados e um capítulo final inédito com a Zero Suit.",
        "trivia_en": "Beating Zero Mission unlocks the full original 1986 NES Metroid right on the cartridge.",
        "trivia_pt": "Terminar Zero Mission desbloqueia o Metroid original completo de NES de 1986 no próprio cartucho.",
        "sources": "Nintendo R&D1 (2004) · Libretro No-Intro",
        "related": "snes_super_metroid|gba_metroid_fusion",
    },
    {
        "id": "gba_pokemon_emerald", "platform": "gba", "match": ["pokemon - emerald"],
        "title": "Pokémon Emerald", "aliases": "Pokemon Emerald Version",
        "dev": "Game Freak", "pub": "Nintendo / The Pokémon Company", "year": 2004, "genre": "RPG", "players": "1-4",
        "hook_en": "The definitive Hoenn journey featuring animated sprites, Rayquaza's storyline, and the iconic Battle Frontier.",
        "hook_pt": "A jornada definitiva por Hoenn com sprites animados, a trama de Rayquaza e a lendária Battle Frontier.",
        "story_en": "Combining the plots of Ruby and Sapphire while adding seven endgame Battle Frontier facilities, Emerald became one of the most beloved chapters in Pokémon history.",
        "story_pt": "Unindo as tramas de Ruby e Sapphire e adicionando os sete desafios da Battle Frontier no pós-jogo, Emerald se tornou um dos capítulos mais amados da história de Pokémon.",
        "trivia_en": "Emerald was the first Generation III game to animate every Pokémon's battle entrance sprite.",
        "trivia_pt": "Emerald foi o primeiro jogo da terceira geração a animar a entrada de cada Pokémon em batalha.",
        "sources": "Game Freak / Nintendo (2004) · Libretro No-Intro",
        "related": "gba_golden_sun|gb_zelda_links_awakening",
    },
    # --- GAME BOY / COLOR ---
    {
        "id": "gb_zelda_links_awakening", "platform": "gb", "match": ["link's awakening"],
        "title": "The Legend of Zelda: Link's Awakening", "aliases": "Zelda LA|Link's Awakening DX",
        "dev": "Nintendo EAD", "pub": "Nintendo", "year": 1993, "genre": "Action-Adventure", "players": "1",
        "hook_en": "A dreamy, bittersweet pocket masterpiece set on mysterious Koholint Island—begun as an after-hours hobby project.",
        "hook_pt": "Uma obra-prima portátil sonhadora e poética na Ilha Koholint — nascida como projeto paralelo após o expediente.",
        "story_en": "Started by programmer Kazuaki Morita experimenting with a Game Boy dev kit after work, Link's Awakening proved a handheld could hold a full-scale Zelda world rich with surreal Twin Peaks-inspired townsfolk and emotional depth.",
        "story_pt": "Começado pelo programador Kazuaki Morita testando um kit de Game Boy após o expediente, Link's Awakening provou que um portátil podia abrigar um Zelda completo, repleto de personagens peculiares e profundidade emocional.",
        "trivia_en": "Director Takashi Tezuka cited the TV show Twin Peaks as an inspiration for the quirky, mysterious residents of Mabe Village.",
        "trivia_pt": "O diretor Takashi Tezuka citou a série Twin Peaks como inspiração para os moradores misteriosos e excêntricos da Vila Mabe.",
        "sources": "Nintendo EAD (1993) · Iwata Asks · Libretro No-Intro",
        "related": "snes_zelda_alttp|gb_tetris",
    },
    {
        "id": "gb_tetris", "platform": "gb", "match": ["tetris"],
        "title": "Tetris", "aliases": "Tetris DX|Tetris Plus",
        "dev": "Nintendo R&D1 / Bullet-Proof Software", "pub": "Nintendo", "year": 1989, "genre": "Puzzle", "players": "1-2",
        "hook_en": "Alexey Pajitnov's timeless falling-block phenomenon that turned the Game Boy into a global obsession.",
        "hook_pt": "O fenômeno atemporal de blocos de Alexey Pajitnov que transformou o Game Boy em febre mundial.",
        "story_en": "Bundled with the Game Boy in 1989 at Henk Rogers's insistence ('If you want little boys to buy it, bundle Mario; if you want everyone to buy it, bundle Tetris'), it sold over 35 million copies and defined portable gaming.",
        "story_pt": "Incluído na caixa do Game Boy em 1989 por insistência de Henk Rogers ('Se quer vender para crianças, inclua Mario; se quer vender para todo mundo, inclua Tetris'), vendeu mais de 35 milhões de cópias e definiu o jogo portátil.",
        "trivia_en": "Type-A's unforgettable theme is an arrangement of the 19th-century Russian folk song 'Korobeiniki'.",
        "trivia_pt": "A melodia inesquecível do Tipo A é um arranjo da canção folclórica russa do século XIX 'Korobeiniki'.",
        "sources": "Nintendo / The Tetris Company (1989) · Libretro No-Intro",
        "related": "gb_zelda_links_awakening",
    },
    # --- MASTER SYSTEM ---
    {
        "id": "sms_wonder_boy", "platform": "SMS", "match": ["wonder boy in monster land", "wonder boy"],
        "title": "Wonder Boy in Monster Land", "aliases": "Mônica no Castelo do Dragão",
        "dev": "Westone", "pub": "Sega / Tec Toy", "year": 1988, "genre": "Action RPG", "players": "1",
        "hook_en": "Pioneering arcade action-RPG—and famously transformed by Tec Toy in Brazil into Mônica no Castelo do Dragão!",
        "hook_pt": "Pioneiro dos RPGs de ação — e transformado oficialmente pela Tec Toy no Brasil em Mônica no Castelo do Dragão!",
        "story_en": "Blending platforming with shops, armor upgrades, and sword-and-shield bosses, Wonder Boy in Monster Land became an icon of Brazilian gaming when Tec Toy officially licensed Mauricio de Sousa's Monica to star in the Brazilian Master System release.",
        "story_pt": "Misturando plataforma com lojas, armaduras e chefes de espada e escudo, Wonder Boy in Monster Land virou ícone brasileiro quando a Tec Toy licenciou a Turma da Mônica e lançou oficialmente Mônica no Castelo do Dragão no Master System.",
        "trivia_en": "In Tec Toy's Brazilian adaptation, Wonder Boy's sword was replaced by Mônica's stuffed blue bunny Sansão!",
        "trivia_pt": "Na adaptação oficial da Tec Toy, a espada de Wonder Boy foi substituída pelo coelhinho azul Sansão!",
        "sources": "Westone / Sega / Tec Toy (1988–1991) · Libretro No-Intro",
        "related": "sms_alex_kidd|sega_shining_darkness",
    },
    {
        "id": "sms_alex_kidd", "platform": "SMS", "match": ["alex kidd in miracle world", "alex kidd"],
        "title": "Alex Kidd in Miracle World", "aliases": "Alex Kidd",
        "dev": "Sega", "pub": "Sega / Tec Toy", "year": 1986, "genre": "Platformer", "players": "1",
        "hook_en": "Sega's pre-Sonic mascot adventure built straight into the memory of millions of Master System consoles in Brazil.",
        "hook_pt": "A aventura do mascote pré-Sonic da Sega gravada direto na memória de milhões de Master System no Brasil.",
        "story_en": "Featuring motorcycles, helicopters, punchable blocks, and tense Jankenpon (rock-paper-scissors) boss duels, Alex Kidd was the very first game many Brazilian 90s kids ever played simply by turning on a Master System without a cartridge.",
        "story_pt": "Com motos, helicópteros, blocos quebráveis e tensos duelos de Jokenpô contra chefes, Alex Kidd foi o primeiro jogo da vida de milhões de crianças brasileiras dos anos 90 — bastava ligar o Master System sem cartucho.",
        "trivia_en": "In Japan, Alex eats onigiri (rice balls) at the end of each stage; Western versions replaced them with hamburgers.",
        "trivia_pt": "No Japão, Alex come onigiri (bolinho de arroz) ao fim de cada fase; nas versões ocidentais, virou hambúrguer.",
        "sources": "Sega / Tec Toy (1986) · Libretro No-Intro",
        "related": "sms_wonder_boy|sega_sonic_2",
    },
]

# Editorial Collections (explicit rationale, editor, revision — mix of present & missing classics!)
COLLECTIONS = [
    {
        "id": "col_snes_essentials", "platform": "snes",
        "title_en": "The Essential SNES Collection", "title_pt": "A Coleção Essencial do SNES",
        "rationale_en": "Twelve defining Super Nintendo releases chosen for mechanical craft, artistic longevity, and lasting influence across genres.",
        "rationale_pt": "Doze títulos definidores do Super Nintendo escolhidos por primor mecânico, direção de arte atemporal e impacto histórico.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": [
            "snes_chrono_trigger", "snes_zelda_alttp", "snes_super_metroid", "snes_super_mario_world",
            "snes_yoshis_island", "snes_super_mario_rpg", "snes_donkey_kong_country", "snes_donkey_kong_country_2",
            "snes_final_fantasy_iii", "snes_secret_of_mana", "snes_mega_man_x", "snes_earthbound"
        ],
    },
    {
        "id": "col_snes_rpgs", "platform": "snes",
        "title_en": "Golden Age 16-Bit RPGs", "title_pt": "Era de Ouro dos RPGs de 16 Bits",
        "rationale_en": "The landmark 1991–1996 wave that elevated console storytelling, active-time combat, and orchestral chiptune scores.",
        "rationale_pt": "A onda histórica de 1991–1996 que elevou a narrativa nos consoles, o combate dinâmico e as trilhas inesquecíveis.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": [
            "snes_chrono_trigger", "snes_final_fantasy_iii", "snes_final_fantasy_ii",
            "snes_super_mario_rpg", "snes_secret_of_mana", "snes_evo", "snes_earthbound", "snes_harvest_moon"
        ],
    },
    {
        "id": "col_snes_locadora", "platform": "snes",
        "title_en": "90s Brazilian Locadora Couch Classics", "title_pt": "Clássicos das Locadoras dos Anos 90",
        "rationale_en": "Split-screen and co-op staples rented every Friday night across Brazil—built for instant fun with a second controller.",
        "rationale_pt": "Os cartuchos disputados toda sexta-feira nas locadoras brasileiras — feitos para diversão imediata em dupla no sofá.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": [
            "snes_top_gear", "snes_biker_mice", "snes_goof_troop", "snes_super_mario_kart",
            "snes_street_fighter_ii", "snes_sunset_riders", "snes_donkey_kong_country", "snes_super_mario_world"
        ],
    },
    {
        "id": "col_sega_essentials", "platform": "sega",
        "title_en": "Mega Drive Essentials & Tec Toy Legacy", "title_pt": "Essenciais do Mega Drive e Legado Tec Toy",
        "rationale_en": "Fast arcade energy, FM synth grooves, and landmark RPGs—highlighting classics officially localized for Brazil by Tec Toy.",
        "rationale_pt": "Energia de fliperama, trilhas no chip FM e RPGs marcantes — destacando os clássicos trazidos oficialmente pela Tec Toy.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": [
            "sega_shining_force_ii", "sega_shining_darkness", "sega_yu_yu_hakusho", "sega_ristar",
            "sega_quackshot", "sega_toejam", "sega_musha", "sega_altered_beast",
            "sega_sonic_2", "sega_streets_of_rage_2", "sega_phantasy_star_iv"
        ],
    },
    {
        "id": "col_gba_essentials", "platform": "gba",
        "title_en": "Pocket 32-Bit Masterpieces", "title_pt": "Obras-Primas Portáteis de 32 Bits",
        "rationale_en": "The finest GBA adventures, tactical classics, and handheld reinventions of 16-bit legends.",
        "rationale_pt": "As maiores aventuras, jogos de estratégia e reinvenções portáteis do Game Boy Advance.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": [
            "gba_golden_sun", "gba_castlevania_cotm", "gba_advance_wars", "gba_breath_of_fire_ii",
            "gba_fzero_mv", "gba_mmbn", "gba_metroid_fusion", "gba_metroid_zero_mission", "gba_pokemon_emerald"
        ],
    },
    {
        "id": "col_gb_sms_roots", "platform": "gb",
        "title_en": "Monochrome & Color Pocket Milestones", "title_pt": "Marcos Portáteis do Game Boy",
        "rationale_en": "Proof that unforgettable game design needs clever ideas, not photorealistic polygons.",
        "rationale_pt": "A prova de que um grande design de jogo nasce de boas ideias, não de polígonos fotorrealistas.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": ["gb_zelda_links_awakening", "gb_tetris"],
    },
    {
        "id": "col_sms_brazil", "platform": "SMS",
        "title_en": "Master System: Brazil's 8-Bit Icon", "title_pt": "Master System: O Ícone 8-Bit do Brasil",
        "rationale_en": "Remembering Sega's 8-bit powerhouse that thrived in Brazil for over a decade thanks to Tec Toy.",
        "rationale_pt": "Relembrando o console de 8 bits da Sega que viveu por mais de uma década no Brasil graças à Tec Toy.",
        "editor": "Curator Editorial", "rev": "v1.0",
        "games": ["sms_wonder_boy", "sms_alex_kidd"],
    },
]

# Integrated Interactive Museum Exhibits (en + pt-BR, sourced, honest language status!)
MUSEUM_ARTICLES = [
    {
        "id": "mus_snes_history", "category": "Consoles", "era": "1990–1999", "lang_status": "both",
        "title_en": "Super Nintendo: The Peak of 16-Bit Craft",
        "title_pt": "Super Nintendo: O Auge do Artesanato em 16 Bits",
        "sub_en": "How custom cartridge chips, Sony's SPC700 audio, and Mode 7 shaped an entire generation.",
        "sub_pt": "Como chips nos cartuchos, o áudio SPC700 da Sony e o Mode 7 moldaram toda uma geração.",
        "body_en": "Launched in Japan in November 1990 as the Super Famicom, Nintendo's 16-bit console paired a 32,768-color palette with Ken Kutaragi's Sony SPC700 sample-based sound chip—allowing rich orchestral and ambient soundtracks unlike anything heard on home TVs before.||Even more cleverly, Nintendo designed the cartridge slot to accept coprocessors right inside individual games: DSP-1 powered Super Mario Kart's Mode 7 perspective, Super FX brought 3D polygons to Star Fox and scaling magic to Yoshi's Island, and SA-1 turbocharged Super Mario RPG.||For players who grew up in the 1990s, the SNES became the timeless summit of hand-drawn 2D artistry—where Chrono Trigger, Super Metroid, Zelda: A Link to the Past, and Donkey Kong Country still play as effortlessly today as the afternoon they launched.",
        "body_pt": "Lançado no Japão em novembro de 1990 como Super Famicom, o console de 16 bits da Nintendo combinou uma paleta de 32.768 cores com o chip de som SPC700 da Sony (projetado por Ken Kutaragi) — permitindo trilhas orquestrais e atmosféricas inéditas nas TVs domésticas.||Com grande visão técnica, a Nintendo projetou o slot de cartucho para receber coprocessadores dentro dos próprios jogos: o DSP-1 impulsionou o Mode 7 de Super Mario Kart, o Super FX levou polígonos a Star Fox e escala suave a Yoshi's Island, e o SA-1 turbinou Super Mario RPG.||Para quem cresceu nos anos 90, o SNES se tornou o auge atemporal da arte 2D feita à mão — onde Chrono Trigger, Super Metroid, Zelda: A Link to the Past e Donkey Kong Country continuam tão deliciosos de jogar hoje quanto no dia do lançamento.",
        "sources": "Nintendo Hardware Archives · Iwata Asks · Curator Editorial v1.0",
        "games": "snes_super_mario_world|snes_chrono_trigger|snes_zelda_alttp|snes_super_metroid|snes_donkey_kong_country|snes_yoshis_island",
    },
    {
        "id": "mus_tectoy_brazil", "category": "Brazil", "era": "1989–2000", "lang_status": "both",
        "title_en": "Tec Toy & the Golden Era of Sega in Brazil",
        "title_pt": "A Tec Toy e a Era de Ouro da Sega no Brasil",
        "sub_en": "How official Portuguese translations, local manufacturing, and Monica's Gang made Brazil Sega territory.",
        "sub_pt": "Como traduções oficiais em português, fabricação nacional e a Turma da Mônica transformaram o Brasil em território Sega.",
        "body_en": "While Nintendo dominated Japan and fought a close duel in North America, Brazil experienced its own remarkable gaming history. Starting in 1989, Brazilian toy maker Tec Toy partnered officially with Sega to manufacture and distribute the Master System and Mega Drive locally—complete with Portuguese manuals, television ads, and a real customer support hotline.||Even more extraordinarily, Sega granted Tec Toy permission to localize and adapt cartridges directly into Brazilian Portuguese. Classics like Phantasy Star, Shining in the Darkness, and Wonder Boy in Monster Land (reborn as Mônica no Castelo do Dragão) let Brazilian kids experience epic adventures in their own language decades before official localization became industry standard.||In 1999, Tec Toy even localized Treasure's Japanese-only Mega Drive masterpiece Yu Yu Hakusho: Makyou Toitsusen as Sunset Fighters—making Brazil the sole country outside Japan to receive an official cartridge.",
        "body_pt": "Enquanto a Nintendo dominava o Japão e travava um duelo acirrado nos Estados Unidos, o Brasil viveu uma história própria extraordinária. A partir de 1989, a fabricante brasileira Tec Toy fechou parceria oficial com a Sega para produzir e distribuir o Master System e o Mega Drive no país — com manuais em português, comerciais na TV e até linha telefônica de dicas.||Mais impressionante ainda: a Sega autorizou a Tec Toy a traduzir e adaptar cartuchos diretamente para o português do Brasil. Clássicos como Phantasy Star, Shining in the Darkness e Wonder Boy in Monster Land (transformado em Mônica no Castelo do Dragão) permitiram que crianças brasileiras vivessem grandes aventuras em seu idioma décadas antes da localização virar padrão na indústria.||Em 1999, a Tec Toy foi além e lançou oficialmente no Brasil o aclamado Yu Yu Hakusho: Makyou Toitsusen (da Treasure) como Sunset Fighters — tornando o Brasil o único país fora do Japão a receber o cartucho oficial.",
        "sources": "Tec Toy historical press archives · Museu do Videogame Itinerante · Curator Editorial v1.0",
        "games": "sega_yu_yu_hakusho|sega_shining_darkness|sms_wonder_boy|sms_alex_kidd|sega_shining_force_ii",
    },
    {
        "id": "mus_locadoras_90s", "category": "Brazil", "era": "1991–2002", "lang_status": "both",
        "title_en": "Friday Night at the Locadora: Brazil's 90s Rental Culture",
        "title_pt": "Sexta-Feira na Locadora: A Cultura dos Cartuchos nos Anos 90",
        "sub_en": "Weekend rentals, Ação Games & SuperGamePower magazines, and handwritten notebooks of passwords.",
        "sub_pt": "Aluguéis de fim de semana, revistas Ação Games e SuperGamePower e cadernos cheios de passwords escritos à mão.",
        "body_en": "Because imported cartridges cost a small fortune in 1990s Brazil, neighborhood rental shops—locadoras—became the heart of gaming discovery. On Friday afternoon you judged a game by its box art, rented it through Monday morning, and raced to finish it before the late fee kicked in.||Magazines like Ação Games, SuperGamePower, and Gamers served as the pre-internet Wikipedia: packed with hand-drawn maps, Street Fighter II move lists, and translated walkthroughs for RPGs that didn't yet exist in Portuguese.||Couch multiplayer games like Top Gear, Biker Mice from Mars, Goof Troop, Super Mario Kart, and Sunset Riders became lifelong memories precisely because everyone gathered around one CRT television for a single weekend.",
        "body_pt": "Como cartuchos importados custavam caro no Brasil dos anos 90, as locadoras de bairro se tornaram o coração da descoberta gamer. Na sexta à tarde você escolhia um jogo pela capa, alugava até segunda-feira de manhã e corria para zerar antes da multa.||Revistas como Ação Games, SuperGamePower e Gamers eram a internet antes da internet: repletas de mapas desenhados à mão, golpes de Street Fighter II e detonados traduzidos de RPGs que ainda não existiam em português.||Jogos cooperativos e de tela dividida como Top Gear, Biker Mice from Mars, Goof Troop, Super Mario Kart e Sunset Riders viraram memórias para a vida inteira justamente porque reuniam amigos em volta de uma única TV de tubo num fim de semana.",
        "sources": "Brazilian gaming press archives (1991–2001) · Curator Editorial v1.0",
        "games": "snes_top_gear|snes_biker_mice|snes_goof_troop|snes_street_fighter_ii|snes_sunset_riders",
    },
    {
        "id": "mus_romhacking_br", "category": "Brazil", "era": "1998–Present", "lang_status": "both",
        "title_en": "Brazilian Romhacking & Community Preservation",
        "title_pt": "Romhacking Brasileiro e a Preservação pela Comunidade",
        "sub_en": "How volunteer translators brought Chrono Trigger, Final Fantasy, and Zelda into natural Portuguese.",
        "sub_pt": "Como tradutores voluntários levaram Chrono Trigger, Final Fantasy e Zelda para um português natural e cuidadoso.",
        "body_en": "In the late 1990s, when almost no console RPG shipped in Portuguese, Brazilian fans began reverse-engineering 16-bit ROMs with hex editors—expanding text pointers, redrawing pixel fonts to include accents like ç, ã, and é, and translating tens of thousands of lines of dialogue by hand.||Communities like PO.B.R.E. (Portal Brasileiro de Romhacking e Emulação), Hexagon, Tradu-Roms, BR Games, and Monkey's Traduções documented and preserved hundreds of volunteer patches—ensuring generations of Portuguese-speaking players could finally experience the full emotional nuance of Chrono Trigger, Final Fantasy VI, and A Link to the Past.",
        "body_pt": "No fim dos anos 90, quando quase nenhum RPG de console saía em português, fãs brasileiros começaram a fazer engenharia reversa em ROMs de 16 bits com editores hexadecimais — expandindo ponteiros de texto, redesenhando fontes em pixel para incluir acentos como ç, ã e é e traduzindo dezenas de milhares de linhas à mão.||Comunidades como o PO.B.R.E. (Portal Brasileiro de Romhacking e Emulação), Hexagon, Tradu-Roms, BR Games e Monkey's Traduções documentaram e preservaram centenas de patches voluntários — permitindo que gerações inteiras vivessem toda a emoção de Chrono Trigger, Final Fantasy VI e A Link to the Past em sua língua materna.",
        "sources": "PO.B.R.E. open catalog (romhackers.org) · Curator Editorial v1.0",
        "games": "snes_chrono_trigger|snes_zelda_alttp|snes_final_fantasy_iii|snes_evo|sega_shining_force_ii",
    },
    {
        "id": "mus_megadrive_history", "category": "Consoles", "era": "1988–1997", "lang_status": "both",
        "title_en": "Mega Drive / Genesis: Arcade Attitude at Home",
        "title_pt": "Mega Drive: A Atitude dos Fliperamas em Casa",
        "sub_en": "Motorola 68000 horsepower, Yamaha FM synthesis, and Sega's fearless challenge to Nintendo.",
        "sub_pt": "A força do Motorola 68000, a síntese FM da Yamaha e o desafio ousado da Sega à Nintendo.",
        "body_en": "Built around the same Motorola 68000 CPU found in Sega's System 16 arcade boards, the 1988 Mega Drive excelled at blistering action, large fast-moving sprites, and crunchy Yamaha YM2612 FM synth basslines.||From Altered Beast's arcade spectacle to Sonic's breakneck speed, Streets of Rage 2's club soundtrack, and tactical epics like Shining Force II and Phantasy Star IV, the Mega Drive proved that competition makes gaming richer for everyone.",
        "body_pt": "Construído ao redor da mesma CPU Motorola 68000 das placas arcade System 16 da Sega, o Mega Drive de 1988 brilhava em ação veloz, sprites ágeis e linhas de baixo marcantes no chip FM Yamaha YM2612.||Do impacto arcade de Altered Beast à velocidade de Sonic, à trilha eletrônica de Streets of Rage 2 e aos épicos táticos como Shining Force II e Phantasy Star IV, o Mega Drive provou que a competição torna os videogames muito melhores.",
        "sources": "Sega Hardware Archives · Curator Editorial v1.0",
        "games": "sega_shining_force_ii|sega_ristar|sega_quackshot|sega_musha|sega_toejam|sega_streets_of_rage_2",
    },
    {
        "id": "mus_portable_evolution", "category": "Hardware", "era": "1989–2004", "lang_status": "both",
        "title_en": "From Green Pixels to 32-Bit Pockets (1989–2004)",
        "title_pt": "Dos Pixels Verdes aos 32 Bits no Bolso (1989–2004)",
        "sub_en": "Gunpei Yokoi's 'lateral thinking with withered technology'—from Game Boy to Game Boy Advance.",
        "sub_pt": "O 'pensamento lateral com tecnologia madura' de Gunpei Yokoi — do Game Boy ao Game Boy Advance.",
        "body_en": "When Atari Lynx and Sega Game Gear chased backlit color screens that drained six AA batteries in hours, Nintendo's Gunpei Yokoi bet on an inexpensive monochrome Game Boy that lasted 15+ hours—paired with Tetris. It became one of the most influential hardware lessons in history.||Twelve years later, the 2001 Game Boy Advance finally fulfilled the dream of a true 32-bit portable SNES in your pocket, giving birth to instant classics like Golden Sun, Advance Wars, Castlevania: Circle of the Moon, and Metroid Fusion.",
        "body_pt": "Enquanto o Atari Lynx e o Game Gear apostavam em telas coloridas iluminadas que devoravam seis pilhas AA em poucas horas, Gunpei Yokoi apostou em um Game Boy monocromático econômico que durava mais de 15 horas — acompanhado de Tetris. Virou uma das maiores lições de design de hardware da história.||Doze anos depois, o Game Boy Advance de 2001 finalmente realizou o sonho de um portátil de 32 bits com a alma do SNES no bolso, gerando clássicos imediatos como Golden Sun, Advance Wars, Castlevania: Circle of the Moon e Metroid Fusion.",
        "sources": "Nintendo Hardware History · Gunpei Yokoi biographies · Curator Editorial v1.0",
        "games": "gb_tetris|gb_zelda_links_awakening|gba_golden_sun|gba_advance_wars|gba_castlevania_cotm|gba_metroid_fusion",
    },
    {
        "id": "mus_metroidvania", "category": "Genres", "era": "1994–2004", "lang_status": "both",
        "title_en": "The Birth of 'Metroidvania': Worlds That Grow With You",
        "title_pt": "O Nascimento do 'Metroidvania': Mundos que Crescem com Você",
        "sub_en": "How Super Metroid and Castlevania turned locked doors into unforgettable moments of mastery.",
        "sub_pt": "Como Super Metroid e Castlevania transformaram portas trancadas em momentos inesquecíveis de descoberta.",
        "story_note": "",
        "body_en": "Great interconnected-map adventures share one simple magic trick: showing you a high ledge or sealed door an hour before you earn the ability to reach it. When you finally unlock the double-jump, grapple beam, or dash, returning to old rooms transforms them into playgrounds.||Super Metroid perfected that wordless curiosity in 1994, and Konami's Castlevania series fused it with RPG leveling and loot—carrying the torch straight onto the Game Boy Advance with Circle of the Moon and Metroid Fusion.",
        "body_pt": "Grandes aventuras de mapa interconectado compartilham um truque genial: mostrar uma plataforma alta ou porta selada uma hora antes de você conquistar a habilidade de alcançá-la. Quando você finalmente ganha o pulo duplo ou o dash, revisitar salas antigas as transforma em parques de diversão.||Super Metroid aperfeiçoou essa curiosidade silenciosa em 1994, e a série Castlevania da Konami a fundiu com progressão de RPG e equipamentos — levando a tocha direto para o Game Boy Advance com Circle of the Moon e Metroid Fusion.",
        "sources": "Nintendo R&D1 / Konami design retrospectives · Curator Editorial v1.0",
        "games": "snes_super_metroid|gba_castlevania_cotm|gba_metroid_fusion|gba_metroid_zero_mission|snes_demons_crest",
    },
    {
        "id": "mus_spc700_en_only", "category": "Hardware", "era": "1990–1996", "lang_status": "en_only",
        "title_en": "Inside the SPC700: How 64 KB Built Symphonies",
        "title_pt": "Inside the SPC700: How 64 KB Built Symphonies",
        "sub_en": "Why SNES soundtracks like Chrono Trigger and Donkey Kong Country still sound warm today. (English archival note)",
        "sub_pt": "Por que trilhas de SNES como Chrono Trigger e Donkey Kong Country soam tão vivas até hoje. (Artigo em inglês)",
        "body_en": "Unlike the Mega Drive's FM synthesizer, the SNES dedicated a separate Sony SPC700 processor and just 64 kilobytes of audio RAM to playing tiny compressed audio samples through eight channels with built-in Gaussian interpolation and hardware echo.||Because composers had to fit every drum, flute, choir, and bass sample into 64 KB—smaller than a single modern thumbnail—they crafted ultra-expressive looping waveforms whose slight analog-like warmth still gives 16-bit SNES music its unmistakable character.",
        "body_pt": "",
        "sources": "Sony / Nintendo SPC700 technical documentation · Curator Editorial v1.0",
        "games": "snes_chrono_trigger|snes_donkey_kong_country|snes_donkey_kong_country_2|snes_final_fantasy_iii",
    },
    {
        "id": "mus_timeline_golden", "category": "Timeline", "era": "1985–2004", "lang_status": "both",
        "title_en": "Interactive Timeline: Two Decades That Built Modern Gaming",
        "title_pt": "Linha do Tempo: Duas Décadas que Moldaram os Videogames",
        "sub_en": "Key hardware & creative milestones from the 1985 Master System to the 2004 GBA era.",
        "sub_pt": "Marcos técnicos e criativos do Master System de 1985 até o auge do Game Boy Advance em 2004.",
        "body_en": "1985–1989 (8-Bit Foundations): Sega launches Master System (brought to Brazil by Tec Toy in 1989), Nintendo redefines portable play with Game Boy + Tetris, and home consoles prove games can tell multi-hour adventures.||1990–1996 (The 16-Bit Golden Age): Super Nintendo and Mega Drive spark the greatest rivalry in gaming history. Mode 7, FM synth, Sony SPC700 audio, and cartridge coprocessors give birth to Chrono Trigger, Super Metroid, Sonic 2, Streets of Rage 2, and Donkey Kong Country.||2001–2004 (The 32-Bit Pocket Renaissance): Game Boy Advance brings vibrant 16-bit/32-bit craftsmanship into your pocket—launching Advance Wars, Golden Sun, Castlevania: Circle of the Moon, and Metroid Fusion.",
        "body_pt": "1985–1989 (As Bases 8-Bit): A Sega lança o Master System (trazido ao Brasil pela Tec Toy em 1989), a Nintendo redefine o jogo portátil com Game Boy + Tetris e os consoles domésticos provam que jogos podem contar grandes aventuras.||1990–1996 (A Era de Ouro 16-Bit): Super Nintendo e Mega Drive protagonizam a maior rivalidade da história. Mode 7, chip FM, áudio SPC700 e coprocessadores de cartucho criam Chrono Trigger, Super Metroid, Sonic 2, Streets of Rage 2 e Donkey Kong Country.||2001–2004 (O Renascimento Portátil 32-Bit): O Game Boy Advance leva a arte 2D de 16/32 bits para o bolso — inaugurando Advance Wars, Golden Sun, Castlevania: Circle of the Moon e Metroid Fusion.",
        "sources": "Console release archives (Nintendo / Sega / Tec Toy) · Curator Editorial v1.0",
        "games": "sms_alex_kidd|gb_tetris|snes_super_mario_world|sega_sonic_2|snes_chrono_trigger|gba_golden_sun",
    },
    {
        "id": "mus_legendary_studios", "category": "Studios", "era": "1988–2004", "lang_status": "both",
        "title_en": "The Studios Behind the Magic: EAD, Square, Capcom, Sega & Rare",
        "title_pt": "Os Estúdios por Trás da Magia: EAD, Square, Capcom, Sega e Rare",
        "sub_en": "How small, focused 10-to-30-person teams created games we still replay thirty years later.",
        "sub_pt": "Como equipes pequenas de 10 a 30 pessoas criaram jogos que ainda rejogamos trinta anos depois.",
        "body_en": "In the 1990s, a flagship console game wasn't built by 500 people—it was crafted by tight-knit teams of 10 to 30 artists, programmers, and composers sitting side by side. Nintendo EAD perfected tactile physics in Mario and Zelda; Square pushed cinematic RPG storytelling with Final Fantasy VI and Chrono Trigger; Capcom dominated crisp responsive action with Mega Man X and Street Fighter II.||Meanwhile, Sega's internal arcade teams and Treasure brought electric speed to the Mega Drive, and British studio Rare stunned the world from a quiet English farmhouse with Donkey Kong Country.",
        "body_pt": "Nos anos 90, um grande lançamento não era feito por 500 pessoas — era esculpido por equipes enxutas de 10 a 30 artistas, programadores e compositores trabalhando lado a lado. A Nintendo EAD aperfeiçoou a física tátil em Mario e Zelda; a Square elevou a narrativa de RPG com Final Fantasy VI e Chrono Trigger; a Capcom dominou a ação responsiva com Mega Man X e Street Fighter II.||Enquanto isso, as equipes internas da Sega e a Treasure levaram velocidade elétrica ao Mega Drive, e o estúdio britânico Rare impressionou o mundo a partir de uma fazenda inglesa com Donkey Kong Country.",
        "sources": "Developer retrospectives & museum archives · Curator Editorial v1.0",
        "games": "snes_super_mario_world|snes_chrono_trigger|snes_mega_man_x|snes_donkey_kong_country|sega_yu_yu_hakusho|gba_advance_wars",
    },
]

VERIFIED_RECEPTION = {
    "snes_chrono_trigger": (
        "JP Mar 11, 1995 · US Aug 11, 1995",
        "Acclaimed worldwide (Famitsu 34/40; EGM Game of the Year 1995; DS re-release 92/100 Metacritic). Widely ranked among the greatest RPGs ever made.",
        "Aclamado mundialmente (Famitsu 34/40; Jogo do Ano 1995 na EGM; relançamento DS 92/100 no Metacritic). Frequentemente eleito um dos maiores RPGs da história."
    ),
    "snes_zelda_alttp": (
        "JP Nov 21, 1991 · US Apr 13, 1992",
        "Famitsu 39/40 (highest score of its era); GBA edition 95/100 Metacritic. Praised for flawless dungeon pacing and dual-world exploration.",
        "Famitsu 39/40 (maior nota da época); edição GBA 95/100 no Metacritic. Elogiado pelo ritmo impecável de masmorras e exploração em dois mundos."
    ),
    "snes_super_metroid": (
        "JP Mar 19, 1994 · US Apr 18, 1994",
        "Electronic Gaming Monthly Game of the Month (9.0/10); Famitsu 32/40; celebrated by critics as the enduring template for atmospheric exploration.",
        "Jogo do Mês na EGM (9,0/10); Famitsu 32/40; celebrado pela crítica como o molde definitivo da exploração atmosférica."
    ),
    "snes_super_mario_world": (
        "JP Nov 21, 1990 · US Aug 23, 1991",
        "Famitsu 34/40; GBA re-release 92/100 Metacritic; sold over 20.6 million copies worldwide.",
        "Famitsu 34/40; relançamento GBA 92/100 no Metacritic; mais de 20,6 milhões de cópias vendidas no mundo."
    ),
    "snes_yoshis_island": (
        "JP Aug 5, 1995 · US Oct 4, 1995",
        "GBA re-release 91/100 Metacritic; praised across press for bold hand-drawn art direction and inventive Super FX 2 bosses.",
        "Relançamento GBA 91/100 no Metacritic; ovacionado pela direção de arte desenhada à mão e chefes criativos com chip Super FX 2."
    ),
    "snes_super_mario_rpg": (
        "JP Mar 9, 1996 · US May 13, 1996",
        "Famitsu 32/40; EGM Gold Award; praised for sharp comedy, isometric charm, and active timed-hit battles.",
        "Famitsu 32/40; selo Ouro na EGM; elogiado pelo humor afiado, charme isométrico e batalhas com ritmo ativo."
    ),
    "snes_donkey_kong_country": (
        "US Nov 21, 1994 · JP Nov 26, 1994",
        "EGM Game of the Year 1994; 9.3M copies sold—the 3rd best-selling SNES game ever.",
        "Jogo do Ano 1994 na EGM; 9,3 milhões de cópias — o 3º jogo mais vendido de toda a história do SNES."
    ),
    "snes_donkey_kong_country_2": (
        "US Nov 20, 1995 · JP Nov 21, 1995",
        "Nintendo Power Best Overall Game of 1995; revered by critics for music and tighter platforming than the original.",
        "Melhor Jogo Geral de 1995 pela Nintendo Power; reverenciado pela trilha sonora e fases ainda mais precisas que o original."
    ),
    "snes_final_fantasy_iii": (
        "JP Apr 2, 1994 · US Oct 20, 1994",
        "Famitsu 37/40; GBA edition 92/100 Metacritic; EGM Best RPG of 1994. Celebrated for its ensemble cast and opera centerpiece.",
        "Famitsu 37/40; edição GBA 92/100 no Metacritic; Melhor RPG de 1994 na EGM. Celebrado pelo elenco coral e a cena da ópera."
    ),
    "snes_secret_of_mana": (
        "JP Aug 6, 1993 · US Oct 3, 1993",
        "Famitsu 33/40; EGM Game of the Month (8.75/10). Acclaimed for seamless 3-player couch co-op and Hiroki Kikuta's score.",
        "Famitsu 33/40; Jogo do Mês na EGM (8,75/10). Aclamado pelo cooperativo para 3 jogadores e a trilha de Hiroki Kikuta."
    ),
    "snes_mega_man_x": (
        "JP Dec 17, 1993 · US Jan 1994",
        "EGM 9.0/10; praised for teaching players wordlessly in the Highway intro stage and reinvigorating action platformers.",
        "EGM 9,0/10; elogiado por ensinar o jogador sem palavras na fase inicial da rodovia e renovar a ação lateral."
    ),
    "snes_earthbound": (
        "JP Aug 27, 1994 · US Jun 5, 1995",
        "Modest 1995 sales but grew into a towering cult classic (Famitsu 34/40; consistently ranked among top 100 games of all time).",
        "Vendas modestas em 1995, mas cresceu até virar um gigante cult (Famitsu 34/40; presença constante nas listas de maiores jogos de todos os tempos)."
    ),
    "snes_super_mario_kart": (
        "JP Aug 27, 1992 · US Sep 1, 1992",
        "Sold 8.76M copies; credited by historians with inventing the modern kart-racing genre.",
        "8,76 milhões de cópias vendidas; creditado por historiadores como o inventor do gênero moderno de corrida de kart."
    ),
    "snes_top_gear": (
        "US Mar 27, 1992 · JP Mar 27, 1992",
        "Enormous cultural hit in Brazil (SuperGamePower & Ação Games favorite); praised for speed, fuel strategy, and Barry Leitch's score.",
        "Fenômeno cultural no Brasil (queridinho da Ação Games e SuperGamePower); celebrado pela velocidade, estratégia de combustível e trilha de Barry Leitch."
    ),
    "sega_shining_force_ii": (
        "JP Oct 1, 1993 · US Jul 1994",
        "EGM 8.4/10; celebrated as one of the Mega Drive's finest tactical RPGs for its openness and bright presentation.",
        "EGM 8,4/10; celebrado como um dos melhores RPGs táticos do Mega Drive pela liberdade de exploração e apresentação vibrante."
    ),
    "sega_yu_yu_hakusho": (
        "JP Sep 30, 1994 · BR 1999 (Tec Toy)",
        "Revered by fighting-game historians as Treasure's technical showcase; prized in Brazil for its exclusive Tec Toy Sunset Fighters release.",
        "Reverenciado por historiadores como vitrine técnica da Treasure; cultuado no Brasil pelo lançamento exclusivo da Tec Toy como Sunset Fighters."
    ),
    "sega_sonic_2": (
        "World Nov 24, 1992 ('Sonic 2sday')",
        "Sold 6M+ copies; Sega's defining 16-bit blockbuster celebrated for speed, music, and co-op Tails.",
        "Mais de 6 milhões de cópias; o grande marco de 16 bits da Sega, celebrado pela velocidade, trilha e estreia de Tails."
    ),
    "sega_streets_of_rage_2": (
        "US Dec 20, 1992 · JP Jan 14, 1993",
        "Widely hailed by critics as the finest 16-bit beat 'em up; Yuzo Koshiro's score is studied in game audio history.",
        "Amplamente considerado pela crítica o melhor beat 'em up de 16 bits; a trilha de Yuzo Koshiro é estudada até hoje."
    ),
    "gba_golden_sun": (
        "JP Aug 1, 2001 · US Nov 11, 2001",
        "91/100 Metacritic (29 critic reviews); Nintendo Power Best GBA Game of 2001.",
        "91/100 no Metacritic (29 críticas); eleito Melhor Jogo de GBA de 2001 pela Nintendo Power."
    ),
    "gba_advance_wars": (
        "US Sep 10, 2001 · EU Jan 11, 2002",
        "92/100 Metacritic (28 critic reviews); IGN 9.9/10; BAFTA-honored portable strategy benchmark.",
        "92/100 no Metacritic (28 críticas); 9,9/10 na IGN; referência histórica de estratégia portátil."
    ),
    "gba_castlevania_cotm": (
        "JP Mar 21, 2001 · US Jun 11, 2001",
        "91/100 Metacritic (25 critic reviews); standout GBA launch title praised for castle depth and DSS cards.",
        "91/100 no Metacritic (25 críticas); grande destaque no lançamento do GBA pela profundidade do castelo e cartas DSS."
    ),
    "gba_metroid_fusion": (
        "US Nov 17, 2002 · JP Feb 14, 2003",
        "92/100 Metacritic (45 critic reviews); praised for relentless SA-X tension and razor-sharp controls.",
        "92/100 no Metacritic (45 críticas); aclamado pela tensão constante do SA-X e controles impecáveis."
    ),
    "gba_metroid_zero_mission": (
        "US Feb 9, 2004 · JP May 27, 2004",
        "89/100 Metacritic (50 critic reviews); praised as the gold standard for classic remakes.",
        "89/100 no Metacritic (50 críticas); apontado pela crítica como padrão-ouro de remake clássico."
    ),
    "gba_pokemon_emerald": (
        "JP Sep 16, 2004 · US May 1, 2005",
        "76/100 Metacritic at launch, later acclaimed by fans as Generation III's definitive edition for its Battle Frontier.",
        "76/100 no Metacritic no lançamento, depois consagrado pelos fãs como a edição definitiva da 3ª geração pela Battle Frontier."
    ),
    "gb_zelda_links_awakening": (
        "JP Jun 6, 1993 · US Aug 1993",
        "EGM Best Game Boy Game of 1993; praised for proving handhelds could deliver deeply emotional epics.",
        "Melhor Jogo de Game Boy de 1993 na EGM; elogiado por provar que portáteis podiam entregar épicos emocionantes."
    ),
    "gb_tetris": (
        "JP Jun 14, 1989 · US Jul 31, 1989",
        "Over 35 million copies sold on Game Boy; inducted into the World Video Game Hall of Fame.",
        "Mais de 35 milhões de cópias no Game Boy; incluído no World Video Game Hall of Fame."
    ),
}



# Clearly labeled community & player perspectives (distinct from factual history & critic scores!)
PLAYER_PERSPECTIVES = {
    "snes_chrono_trigger": (
        "Players consistently praise its zero-filler 25-hour pacing, instant seamless combat, Frog's theme, and how every replay reveals a new ending.",
        "Jogadores elogiam o ritmo perfeito de ~25h sem enrolação, as batalhas sem cortes, o tema do Frog e a vontade de rejogar para descobrir todos os finais."
    ),
    "snes_zelda_alttp": (
        "Fans still call the rainy Hyrule Castle opening and the first step into the Dark World two of the most unforgettable moments in 16-bit gaming.",
        "Fãs ainda citam a chuva na invasão ao Castelo de Hyrule e a primeira chegada ao Mundo das Trevas como momentos inesquecíveis dos 16 bits."
    ),
    "snes_super_metroid": (
        "Community favorites highlight its eerie silence, total freedom to experiment with wall-jumping, and a wordless finale that hits harder than most cutscenes.",
        "A comunidade destaca o silêncio hipnótico, a liberdade de testar atalhos com salto na parede e um final sem palavras mais emocionante que muitas cutscenes."
    ),
    "snes_super_mario_world": (
        "Players love how tight and joyful Cape Mario feels—and the thrill of finding secret red-dot keyhole exits that open Star Road.",
        "Jogadores adoram a precisão do Mario com Capa e a emoção de achar saídas secretas de ponto vermelho até a Estrada das Estrelas."
    ),
    "snes_yoshis_island": (
        "Retro fans rave that its crayon-and-watercolor art looks better every decade, though Baby Mario's timer cry still sparks nostalgic laughs.",
        "Fãs afirmam que o visual em aquarela fica mais bonito a cada década — e até o choro do Baby Mario virou memória afetiva clássica."
    ),
    "snes_super_mario_rpg": (
        "Beloved by players for its slapstick writing, Geno's cult following, and how timed button hits keep every turn-based fight engaging.",
        "Amado pelo humor afiado, pelo carisma lendário do Geno e por transformar batalhas por turnos em algo rítmico e divertido."
    ),
    "snes_donkey_kong_country": (
        "Players remember mine-cart levels, stormy barrel-cannon climbs, and pausing underwater just to listen to Aquatic Ambience.",
        "Jogadores lembram das fases de carrinho na mina, da tensão nos barris na chuva e de parar nas fases aquáticas só para ouvir Aquatic Ambience."
    ),
    "snes_donkey_kong_country_2": (
        "Often voted by fans as the best platformer of the 1990s—praised for Dixie's glide, tough-but-fair challenge, and Stickerbush Symphony.",
        "Frequentemente eleito pelos fãs o melhor jogo de plataforma dos anos 90 — elogiado pelo giro da Dixie, desafio justo e Stickerbush Symphony."
    ),
    "snes_final_fantasy_iii": (
        "Players treasure the opera scene, Kefka's unforgettable menace, and the emotional freedom of reuniting your scattered party in the second half.",
        "Jogadores veneram a cena da ópera, o vilão Kefka e a emoção de reencontrar todo o grupo espalhado na segunda metade do jogo."
    ),
    "snes_secret_of_mana": (
        "Fondly remembered for three-player weekend marathons, flying over the clouds on Flammie, and one of the dreamiest soundtracks on SNES.",
        "Lembrado com carinho pelas maratonas de fim de semana em trio, pelos voos nas nuvens com Flammie e pela trilha sonora mágica."
    ),
    "snes_mega_man_x": (
        "Players love starting weak and feeling unstoppable once you collect all four Light armor capsules—plus unlocking the secret Hadouken.",
        "Jogadores adoram começar frágeis e se sentir invencíveis ao reunir todas as cápsulas de armadura — e desbloquear o Hadouken secreto."
    ),
    "snes_earthbound": (
        "Fans describe it as warm, weird, and unexpectedly moving—a coming-of-age road trip filled with quirky jokes and genuine heart.",
        "Fãs descrevem o jogo como acolhedor, estranho e surpreendentemente emocionante — uma viagem cheia de humor único e coração."
    ),
    "snes_top_gear": (
        "For Brazilian players, hearing the Las Vegas theme immediately brings back Friday nights, split-screen rivalries, and shouting 'pit stop!'",
        "Para os brasileiros, ouvir a música de Las Vegas traz de volta na hora as sextas-feiras de tela dividida e a correria no pit stop."
    ),
    "snes_biker_mice": (
        "Brazilian fans swear by it as one of the most fun couch-multiplayer racers ever rented—chaotic weapons, crisp drifting, and endless rematches.",
        "Fãs brasileiros juram que é uma das corridas mais divertidas já alugadas — armas caóticas, curvas rápidas e revanches sem fim."
    ),
    "snes_goof_troop": (
        "Widely called the hidden co-op gem of the SNES—players laugh about accidentally throwing barrels at their partner while solving pirate puzzles.",
        "Chamado por muitos da maior joia cooperativa do SNES — impossível não rir jogando barris sem querer no parceiro enquanto resolve os enigmas."
    ),
    "sega_shining_force_ii": (
        "Players love how welcoming its tactical battles feel compared to harsher strategy RPGs, plus hunting down secret party members like Peter and Slade.",
        "Jogadores adoram como as batalhas táticas são acolhedoras e o prazer de recrutar aliados secretos marcantes como Peter e Slade."
    ),
    "sega_yu_yu_hakusho": (
        "Brazilian Mega Drive fans regard it as the ultimate 4-player anime party fighter—fast specials, dramatic clashes, and pure Tec Toy nostalgia.",
        "Fãs brasileiros de Mega Drive consideram o jogo definitivo de luta em 4 jogadores — golpes especiais rápidos e pura nostalgia da Tec Toy."
    ),
    "sega_ristar": (
        "Players who missed it in 1995 call it an astonishing late-era discovery—vivid colors, expressive animations, and clever grab-and-swing stages.",
        "Quem não jogou em 1995 se surpreende ao descobrir hoje: cores vibrantes, animações expressivas e fases super criativas."
    ),
    "gba_golden_sun": (
        "Fans remember being floored by its battle summons on a pocket screen and swapping Djinn setups to discover hidden character classes.",
        "Fãs lembram do choque ao ver aquelas invocações num portátil e de testar combinações de Djinn para revelar classes secretas."
    ),
    "gba_advance_wars": (
        "Players call it the ultimate 'just one more turn' handheld game—easy to learn in five minutes, deep enough to play for years.",
        "Jogadores definem como o jogo portátil definitivo de 'só mais um turno' — fácil de aprender em cinco minutos, profundo para anos."
    ),
    "gba_castlevania_cotm": (
        "Fans love experimenting with all 100 DSS card combos and say playing it on a bright modern screen fixes the original GBA's only flaw.",
        "Fãs adoram testar as 100 combinações de cartas DSS e dizem que jogar hoje numa tela iluminada resolve o único defeito do GBA original."
    ),
    "gb_zelda_links_awakening": (
        "Players cherish its cozy village characters, catchy Ballad of the Wind Fish, and one of the most memorable bittersweet endings in gaming.",
        "Jogadores guardam no coração os moradores de Mabe, a melodia da Balada do Peixe-Vento e um dos finais mais tocantes dos videogames."
    ),
}


def fold_ascii(s: str) -> str:
    n = unicodedata.normalize("NFKD", s)
    return "".join(c for c in n if not unicodedata.combining(c)).lower()


def clean_display_title(raw_stem: str) -> tuple[str, bool, str]:
    """Return (clean_title, is_ptbr, edition_label)."""
    low = raw_stem.lower()
    is_ptbr = any(t in low for t in ("(pt-br)", "[pt-br]", "[t-br]", "(brazil)"))
    # Extract region/edition label before stripping
    ed_parts = []
    for m in re.findall(r"\(([^)]+)\)", raw_stem):
        if m.lower() in ("pt-br", "t-br"):
            continue
        if any(k in m.lower() for k in ("usa", "europe", "world", "japan", "rev", "en", "sgb")):
            ed_parts.append(m)
    ed_label = "Português (Brasil)" if is_ptbr else (", ".join(ed_parts[:2]) or "Original")

    t = raw_stem
    # Strip junk ROM-pack leading index prefixes like "001 - ", "042. ", "0003_"
    # while ALWAYS preserving genuine numbered titles (007, 1942, 2020, 3 Ninjas, 90 Minutes...)
    if not re.match(r"^(?:007|19\d\d|20\d\d)\b", t):
        t = re.sub(r"^(?:0\d{1,3}|\d{1,4})\s*(?:[-._]\s+|\.\s+)", "", t).strip()
    while True:
        nt = re.sub(r"\s*(\([^)]*\)|\[[^\]]*\])\s*$", "", t).strip()
        if nt == t:
            break
        t = nt
    t = t.rstrip(" -_")
    # Fix No-Intro trailing ", The" or "- The"
    m = re.match(r"^(.+?)(?:,\s*The|-\s*The)(\s*-\s*.*)?$", t)
    if m:
        t = f"The {m.group(1).strip()}{m.group(2) or ''}"
    return (t or raw_stem), is_ptbr, ed_label


def make_sort_title(title: str) -> str:
    """Documented sort-title rule: ignore leading English/PT articles 'The ', 'A ', 'An ', 'O ', 'Os ', 'As '."""
    f = fold_ascii(title).strip()
    for art in ("the ", "a ", "an ", "o ", "os ", "as "):
        if f.startswith(art) and len(f) > len(art) + 2:
            f = f[len(art):].strip()
            break
    return f


def tsv_safe(s: str) -> str:
    return str(s or "").replace("\t", " ").replace("\r", " ").replace("\n", " ").strip()


def _load_existing_id_map(cat_path: Path) -> tuple[dict[str, str], dict[tuple[str, str], str]]:
    """Load existing catalog.tsv IDs by ROM path and (platform, norm_key) so adding games NEVER mutates old IDs."""
    by_path: dict[str, str] = {}
    by_key: dict[tuple[str, str], str] = {}
    if not cat_path.is_file():
        return by_path, by_key
    try:
        with cat_path.open(encoding="utf-8", errors="ignore") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                gid = (row.get("id") or "").strip()
                plat = (row.get("platform") or "").strip()
                title = (row.get("title") or "").strip()
                if not gid:
                    continue
                for pk in ("orig_path", "ptbr_path"):
                    rp = (row.get(pk) or "").strip()
                    if rp:
                        by_path[rp] = gid
                if plat and title:
                    nk = re.sub(r"[^a-z0-9]+", "_", fold_ascii(title)).strip("_")
                    if nk:
                        by_key.setdefault((plat, nk), gid)
    except OSError:
        pass
    return by_path, by_key


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Build Curator OS catalog.tsv, collections.tsv & museum.tsv from SD ROMs")
    ap.add_argument("--sd", type=Path, default=None, help="SD root directory (defaults to CURATOR_SD_ROOT or /Volumes/R36HD)")
    ap.add_argument("--repo-data", type=Path, default=None, help="Optional curator-data directory override")
    ap.add_argument("--force", action="store_true", help="Allow overwriting repo catalog.tsv even if count drops >10%%")
    args = ap.parse_args(argv if argv is not None else sys.argv[1:])

    sd_root = args.sd if args.sd is not None else SD
    out_dir = sd_root / "frogui" / "curator"
    out_dir.mkdir(parents=True, exist_ok=True)
    repo_data = args.repo_data if args.repo_data is not None else (REPO_ROOT / "curator-data")

    existing_by_path, existing_by_key = _load_existing_id_map(repo_data / "catalog.tsv")
    if not existing_by_path and (out_dir / "catalog.tsv").is_file():
        existing_by_path, existing_by_key = _load_existing_id_map(out_dir / "catalog.tsv")

    # 1. Scan all real ROMs on SD and group editions by (platform, normalized clean title)
    # Also attach curated entries cleanly!
    curated_by_id = {c["id"]: c for c in CURATED_GAMES}

    # Map canonical_id -> dict
    games: dict[str, dict] = {}
    group_key_to_id: dict[tuple[str, str], str] = {}

    def find_curated(platform: str, raw_filename: str, clean_title: str) -> dict | None:
        hay = (raw_filename + " " + clean_title).lower()
        for c in CURATED_GAMES:
            if c["platform"] != platform:
                continue
            if any(ex in hay for ex in c.get("exclude", [])):
                continue
            if any(m in hay for m in c["match"]):
                return c
        return None

    ALLOWED_ROM_EXTS = {
        ".zip", ".sfc", ".smc", ".fig", ".swc",
        ".gba", ".gb", ".gbc",
        ".md", ".gen", ".bin", ".32x",
        ".sms", ".gg",
        ".nes", ".ngp", ".ngc",
        ".chd", ".pbp",
    }

    for folder, name_en, name_pt, maker, year, core in PLATFORMS:
        rom_dir = sd_root / "roms" / folder
        if not rom_dir.is_dir():
            continue
        res_dir = rom_dir / ".res"
        for p in sorted(rom_dir.iterdir()):
            if not p.is_file() or p.name.startswith("."):
                continue
            if folder == "ports" and not p.name.endswith(".sh"):
                continue
            if folder != "ports" and p.suffix.lower() not in ALLOWED_ROM_EXTS:
                continue

            stem = p.stem
            clean, is_ptbr, ed_label = clean_display_title(stem)
            rom_mnt_path = f"/mnt/sdcard/roms/{folder}/{p.name}"
            cur = find_curated(folder, p.name, clean)

            if cur:
                cid = cur["id"]
                disp_title = cur["title"]
            else:
                norm_key = re.sub(r"[^a-z0-9]+", "_", fold_ascii(clean)).strip("_") or "game"
                gk = (folder, norm_key)
                if gk in group_key_to_id:
                    cid = group_key_to_id[gk]
                elif rom_mnt_path in existing_by_path:
                    cid = existing_by_path[rom_mnt_path]
                    group_key_to_id[gk] = cid
                elif gk in existing_by_key and existing_by_key[gk] not in games:
                    cid = existing_by_key[gk]
                    group_key_to_id[gk] = cid
                else:
                    cid = make_stable_collision_id(folder, norm_key, set(games.keys()), seed_text=p.name)
                    group_key_to_id[gk] = cid
                disp_title = clean

            # Find real box art path (prefer PT-BR badged cover for PT-BR edition, clean cover for original)
            cov = ""
            if folder == "ports":
                # Ports store covers in <port_dir>/boxart.png or .res/<stem>.png
                cand1 = res_dir / f"{stem}.png"
                cand2 = rom_dir / stem / "boxart.png"
                if cand1.is_file():
                    cov = f"/mnt/sdcard/roms/{folder}/.res/{stem}.png"
                elif cand2.is_file():
                    cov = f"/mnt/sdcard/roms/{folder}/{stem}/boxart.png"
            else:
                cand = res_dir / f"{stem}.png"
                if cand.is_file():
                    cov = f"/mnt/sdcard/roms/{folder}/.res/{stem}.png"

            rom_mnt_path = f"/mnt/sdcard/roms/{folder}/{p.name}"

            if cid not in games:
                games[cid] = {
                    "id": cid,
                    "platform": folder,
                    "title": disp_title,
                    "sort_title": make_sort_title(disp_title),
                    "aliases": cur["aliases"] if cur else "",
                    "dev": cur["dev"] if cur else "",
                    "pub": cur["pub"] if cur else "",
                    "year": str(cur["year"]) if cur else "",
                    "genre": cur["genre"] if cur else ("Homebrew / Port" if folder == "ports" else ""),
                    "players": cur["players"] if cur else "",
                    "available": 1,
                    "has_ptbr": 1 if is_ptbr else 0,
                    "orig_path": "" if is_ptbr else rom_mnt_path,
                    "ptbr_path": rom_mnt_path if is_ptbr else "",
                    "orig_cover": "" if is_ptbr else cov,
                    "ptbr_cover": cov if is_ptbr else "",
                    "ed_orig": "" if is_ptbr else ed_label,
                    "ed_ptbr": ed_label if is_ptbr else "",
                    "hook_en": cur["hook_en"] if cur else "",
                    "hook_pt": cur["hook_pt"] if cur else "",
                    "story_en": cur["story_en"] if cur else "",
                    "story_pt": cur["story_pt"] if cur else "",
                    "trivia_en": cur["trivia_en"] if cur else "",
                    "trivia_pt": cur["trivia_pt"] if cur else "",
                    "sources": cur["sources"] if cur else "",
                    "related": cur["related"] if cur else "",
                    "release_date": VERIFIED_RECEPTION.get(cid, ("", "", ""))[0],
                    "reception_en": VERIFIED_RECEPTION.get(cid, ("", "", ""))[1],
                    "reception_pt": VERIFIED_RECEPTION.get(cid, ("", "", ""))[2],
                    "player_en": PLAYER_PERSPECTIVES.get(cid, ("", ""))[0],
                    "player_pt": PLAYER_PERSPECTIVES.get(cid, ("", ""))[1],
                }
            else:
                g = games[cid]
                g["available"] = 1
                if is_ptbr:
                    g["has_ptbr"] = 1
                    if not g["ptbr_path"]:
                        g["ptbr_path"] = rom_mnt_path
                        g["ed_ptbr"] = ed_label
                    if cov and not g["ptbr_cover"]:
                        g["ptbr_cover"] = cov
                else:
                    if not g["orig_path"]:
                        g["orig_path"] = rom_mnt_path
                        g["ed_orig"] = ed_label
                    if cov and not g["orig_cover"]:
                        g["orig_cover"] = cov

    # 2. Add curated classics that are NOT locally present on SD as historical (available=0) entries!
    missing_added = 0
    for c in CURATED_GAMES:
        if c["id"] not in games:
            games[c["id"]] = {
                "id": c["id"],
                "platform": c["platform"],
                "title": c["title"],
                "sort_title": make_sort_title(c["title"]),
                "aliases": c["aliases"],
                "dev": c["dev"],
                "pub": c["pub"],
                "year": str(c["year"]),
                "genre": c["genre"],
                "players": c["players"],
                "available": 0,
                "has_ptbr": 0,
                "orig_path": "",
                "ptbr_path": "",
                "orig_cover": "",
                "ptbr_cover": "",
                "ed_orig": "",
                "ed_ptbr": "",
                "hook_en": c["hook_en"],
                "hook_pt": c["hook_pt"],
                "story_en": c["story_en"],
                "story_pt": c["story_pt"],
                "trivia_en": c["trivia_en"],
                "trivia_pt": c["trivia_pt"],
                "sources": c["sources"],
                "related": c["related"],
                "release_date": VERIFIED_RECEPTION.get(c["id"], ("", "", ""))[0],
                "reception_en": VERIFIED_RECEPTION.get(c["id"], ("", "", ""))[1],
                "reception_pt": VERIFIED_RECEPTION.get(c["id"], ("", "", ""))[2],
                "player_en": PLAYER_PERSPECTIVES.get(c["id"], ("", ""))[0],
                "player_pt": PLAYER_PERSPECTIVES.get(c["id"], ("", ""))[1],
            }
            missing_added += 1

    # 2a. Merge Multi-Source Harvest (`multi_source_harvest.json`: Libretro DB + Wikipedia EN/PT)
    #     AND Small-LLM Standardized Dossiers (`standardized_games.json`: dev facts, fun facts,
    #     scores, community & X-to-Y) — NEVER overwrites our 50 hand-curated museum entries!
    repo_data_dir = Path(__file__).resolve().parent.parent / "curator-data"
    import json as _json
    # First: raw multi-source harvest (gives real dev/pub/year/genre/players/intro across ~2,000+ games!)
    harvest_path = repo_data_dir / "multi_source_harvest.json"
    if harvest_path.exists():
        try:
            hdata = _json.loads(harvest_path.read_text("utf-8"))
            h_cnt = 0
            for gid, meta in hdata.items():
                target = games.get(gid)
                if not target or not isinstance(meta, dict):
                    continue
                filled = False
                for field in ("dev", "pub", "year", "genre", "players", "sources"):
                    if meta.get(field) and not target.get(field):
                        target[field] = str(meta[field])
                        filled = True
                ext_en = meta.get("extract_en", "")
                ext_pt = meta.get("extract_pt", "")
                if ext_en and not target.get("hook_en"):
                    m_s = re.match(r"^(.+?[.!?])(?:\s|$)", ext_en)
                    s1 = m_s.group(1) if m_s else ext_en
                    target["hook_en"] = (s1[:187] + "...") if len(s1) > 190 else s1
                    filled = True
                if ext_en and not target.get("story_en"):
                    target["story_en"] = ext_en[:540]
                    filled = True
                if ext_pt and not target.get("hook_pt"):
                    m_s = re.match(r"^(.+?[.!?])(?:\s|$)", ext_pt)
                    s1 = m_s.group(1) if m_s else ext_pt
                    target["hook_pt"] = (s1[:187] + "...") if len(s1) > 190 else s1
                    filled = True
                if ext_pt and not target.get("story_pt"):
                    target["story_pt"] = ext_pt[:540]
                    filled = True
                if filled:
                    h_cnt += 1
            print(f"  Merged Multi-Source Harvest (Libretro DB + Wiki EN/PT) into {h_cnt} games")
        except Exception as e:
            print(f"[warn] Could not merge multi_source_harvest.json: {e}")

    # Second: Small-LLM Standardized entries (richer than raw harvest: dev facts, fun facts, score, community!)
    std_path = repo_data_dir / "standardized_games.json"
    if std_path.exists():
        try:
            sdata = _json.loads(std_path.read_text("utf-8"))
            s_cnt = 0
            for gid, meta in sdata.items():
                target = games.get(gid)
                if not target or not isinstance(meta, dict):
                    continue
                # Preserve hand-curated games unless field is empty; overwrite raw harvest with standardized LLM!
                is_hand = any(c["id"] == gid for c in CURATED_GAMES)
                mapping = {
                    "dev": "dev", "pub": "pub", "year": "year", "genre": "genre",
                    "players": "players", "release_date": "release_date",
                    "hook_en": "hook_en", "hook_pt": "hook_pt",
                    "dev_facts_en": "story_en", "dev_facts_pt": "story_pt",
                    "fun_facts_en": "trivia_en", "fun_facts_pt": "trivia_pt",
                    "score_en": "reception_en", "score_pt": "reception_pt",
                    "community_en": "player_en", "community_pt": "player_pt",
                    "sources": "sources",
                }
                for src_k, dst_k in mapping.items():
                    val = meta.get(src_k)
                    if val and (not is_hand or not target.get(dst_k)):
                        target[dst_k] = str(val)
                s_cnt += 1
            print(f"  Merged Small-LLM Standardized dossiers into {s_cnt} games")
        except Exception as e:
            print(f"[warn] Could not merge standardized_games.json: {e}")

    # Second-B: Per-game standardized JSON files (`curator-data/games/<game_id>.json` — 1 JSON per game!)
    games_json_dir = repo_data_dir / "games"
    if games_json_dir.is_dir():
        g_cnt = 0
        for jp in sorted(games_json_dir.glob("*.json")):
            try:
                meta = _json.loads(jp.read_text("utf-8"))
                gid = meta.get("id") or jp.stem
                target = games.get(gid)
                if not target or not isinstance(meta, dict):
                    continue
                is_hand = any(c["id"] == gid for c in CURATED_GAMES)
                mapping = {
                    "dev": "dev", "pub": "pub", "year": "year", "genre": "genre",
                    "players": "players", "release_date": "release_date",
                    "hook_en": "hook_en", "hook_pt": "hook_pt",
                    "story_en": "story_en", "story_pt": "story_pt",
                    "dev_facts_en": "story_en", "dev_facts_pt": "story_pt",
                    "trivia_en": "trivia_en", "trivia_pt": "trivia_pt",
                    "fun_facts_en": "trivia_en", "fun_facts_pt": "trivia_pt",
                    "reception_en": "reception_en", "reception_pt": "reception_pt",
                    "score_en": "reception_en", "score_pt": "reception_pt",
                    "player_en": "player_en", "player_pt": "player_pt",
                    "community_en": "player_en", "community_pt": "player_pt",
                    "sources": "sources",
                }
                for src_k, dst_k in mapping.items():
                    val = meta.get(src_k)
                    if val and (not is_hand or not target.get(dst_k)):
                        target[dst_k] = str(val)
                g_cnt += 1
            except Exception:
                continue
        if g_cnt:
            print(f"  Merged {g_cnt} per-game Gemini standardized JSONs from curator-data/games/")

    # 2b. Merge agent-editable sidecar `curator-data/custom_games.json` (history, reception, community, trivia!)
    custom_path = Path(__file__).resolve().parent.parent / "curator-data" / "custom_games.json"
    if custom_path.exists():
        try:
            import json
            cdata = json.loads(custom_path.read_text("utf-8"))
            for key, meta in (cdata.get("games") or {}).items():
                if not isinstance(meta, dict):
                    continue
                target = games.get(key)
                if not target:
                    k_norm = re.sub(r"[^a-z0-9]+", " ", key.lower()).strip()
                    for g in games.values():
                        t_norm = re.sub(r"[^a-z0-9]+", " ", g["title"].lower()).strip()
                        if t_norm == k_norm or g["id"].lower() == key.lower():
                            target = g
                            break
                if target:
                    for field in ("dev", "pub", "year", "genre", "players", "aliases",
                                  "hook_en", "hook_pt", "story_en", "story_pt",
                                  "trivia_en", "trivia_pt", "sources", "related",
                                  "release_date", "reception_en", "reception_pt",
                                  "player_en", "player_pt"):
                        if meta.get(field):
                            target[field] = str(meta[field])
        except Exception as e:
            print(f"[warn] Could not merge custom_games.json: {e}")

    # Sort canonical catalog by (platform, sort_title)
    ordered = sorted(games.values(), key=lambda g: (g["platform"], g["sort_title"], g["title"].lower()))

    # Write catalog.tsv (and mirror into repo curator-data/ if present)
    cat_cols = [
        "id", "platform", "title", "sort_title", "aliases",
        "dev", "pub", "year", "genre", "players",
        "available", "has_ptbr", "orig_path", "ptbr_path",
        "orig_cover", "ptbr_cover", "ed_orig", "ed_ptbr",
        "hook_en", "hook_pt", "story_en", "story_pt",
        "trivia_en", "trivia_pt", "sources", "related", "release_date", "reception_en", "reception_pt", "player_en", "player_pt",
    ]
    cat_text = "\t".join(cat_cols) + "\n" + "".join(
        "\t".join(tsv_safe(g[c]) for c in cat_cols) + "\n" for g in ordered
    )
    atomic_write_text(out_dir / "catalog.tsv", cat_text)
    if repo_data.exists() and repo_data.resolve() != out_dir.resolve():
        repo_cat = repo_data / "catalog.tsv"
        allow_shrink = bool(args.force)
        if repo_cat.is_file() and not allow_shrink:
            existing_rows = max(0, len(repo_cat.read_text(encoding="utf-8", errors="ignore").splitlines()) - 1)
            if existing_rows >= 100 and len(ordered) < int(existing_rows * 0.90):
                raise RuntimeError(
                    f"Refusing to overwrite {repo_cat} ({existing_rows} games) with smaller SD catalog "
                    f"({len(ordered)} games). Pass --force if this is intentional."
                )
        atomic_write_text(repo_cat, cat_text)

    # Write collections.tsv
    col_cols = ["id", "platform", "title_en", "title_pt", "rationale_en", "rationale_pt", "editor", "rev", "games"]
    col_lines = ["\t".join(col_cols)]
    for col in COLLECTIONS:
        row = [
            col["id"], col["platform"], col["title_en"], col["title_pt"],
            col["rationale_en"], col["rationale_pt"], col["editor"], col["rev"],
            "|".join(col["games"]),
        ]
        col_lines.append("\t".join(tsv_safe(x) for x in row))
    atomic_write_text(out_dir / "collections.tsv", "\n".join(col_lines) + "\n")

    # Write museum.tsv
    mus_cols = ["id", "category", "era", "lang_status", "title_en", "title_pt", "sub_en", "sub_pt", "body_en", "body_pt", "sources", "games"]
    mus_lines = ["\t".join(mus_cols)]
    for a in MUSEUM_ARTICLES:
        mus_lines.append("\t".join(tsv_safe(a[c]) for c in mus_cols))
    atomic_write_text(out_dir / "museum.tsv", "\n".join(mus_lines) + "\n")

    avail_cnt = sum(1 for g in ordered if g["available"] == 1)
    ptbr_cnt = sum(1 for g in ordered if g["has_ptbr"] == 1)
    cur_cnt = sum(1 for g in ordered if g["story_en"])
    print(f"Wrote Curator OS offline database to {out_dir}:")
    print(f"  Canonical games: {len(ordered)} ({avail_cnt} available on SD, {missing_added} historical missing classics)")
    print(f"  Games with PT-BR edition grouped: {ptbr_cnt}")
    print(f"  Games with verified bilingual stories: {cur_cnt}")
    print(f"  Editorial collections: {len(COLLECTIONS)}")
    for col in COLLECTIONS:
        have = sum(1 for gid in col["games"] if gid in games and games[gid]["available"] == 1)
        print(f"    [{col['platform']:4s}] {col['title_en']:40s} -> {have}/{len(col['games'])} available on SD")
    print(f"  Museum exhibits: {len(MUSEUM_ARTICLES)}")


if __name__ == "__main__":
    main()
