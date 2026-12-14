<p align="center"><img src="docs/assets/banner.svg" alt="Curator OS" width="100%"></p>
<p align="center">
  <b>Frontend nativo em C99, museu interativo, RetroAchievements offline e Copiloto IA para o portátil R36HD.</b><br>
  Versão atual: <b><code>7.5.0</code></b> (<a href="VERSION"><code>VERSION</code></a>) ·
  <a href="#rodando-em-3-passos">Começar</a> ·
  <a href="#telas-reais-640480">Telas reais</a> ·
  <a href="#copiloto-ia--estúdio-ia-100-offline">Copiloto IA</a> ·
  <a href="#para-fazer-x-leia-y">Documentação</a> ·
  <a href="CHANGELOG.md">Novidades</a>
</p>

## Sobre o Curator OS

O **Curator OS** substitui a interface padrão do **R36HD** (`HiChip HC16xx MIPS32r2`, 169 MB RAM, `640×480`) por um sistema editorial bilíngue (PT-BR e EN) com vitrine dinâmica de clássicos, museu de consoles e criadores, conquistas offline via `rcheevos` e um **Copiloto IA** rodando 100% sem internet no aparelho.

O repositório entrega o firmware do portátil (`curator-os/`), o proxy de conquistas e overlay in-game (`tools/curator_ra_proxy.c`) e o **R36HD Studio** (`server.py`), um painel local no Mac com simulador 60 FPS, espelho USB-C ao vivo e sincronização de conquistas.

```text
Curator-OS/
├── VERSION                 versão atual do sistema (7.5.0)
├── curator-os/             frontend nativo C99 (Home, Biblioteca, Museu, Estúdio IA, RA)
├── tools/                  proxy Libretro + Copiloto C99, ponte USB-C, utilitários e testes
├── scripts/bootstrap.sh    baixa dependências third_party com hashes fixos (rcheevos, esp32-ai)
├── build_curator.sh        compila macOS (.dylib) e R36HD MIPS32r2 (.so + .ko)
├── server.py               R36HD Studio local (simulador, espelho USB-C, capas, PT-BR, RA)
├── curator-data/           catálogo editorial, relações, entidades e vozes da comunidade
├── tests/                  suíte pytest (segurança HTTP + pipeline de dossiês)
└── docs/                   arquitetura, benchmark 8.38M vs 15.42M e capturas reais
```

## Pré-requisitos

| Você precisa de | Para quê |
|---|---|
| **Python 3.10+** e `pytest` | Rodar o R36HD Studio local, scripts de dados e testes automatizados |
| **macOS + Clang** (`freetype`, `harfbuzz` via Homebrew) | Compilar e testar o simulador nativo (`frogui_real.dylib`) |
| **Zig** (`brew install zig`) | Cross-compilar todos os binários MIPS32r2 para o R36HD físico |
| **SDK TreeFrogUI** em `frogui-src/` (`libretro.h`, `font.c`, `input.c`) | Compilar o núcleo gráfico do frontend |

Os testes Python (`pytest tests`) e a verificação de sintaxe C não exigem hardware físico nem SD montado.

## Rodando em 3 passos

```bash
# 1. Clone e baixe as dependências third_party pinadas (rcheevos + esp32-ai)
git clone https://github.com/melocalex/Curator-OS.git
cd Curator-OS
./scripts/bootstrap.sh

# 2. Compile o simulador macOS (ou "both" para gerar também os binários MIPS32r2)
./build_curator.sh mac

# 3. Inicie o R36HD Studio local (aponte CURATOR_SD_ROOT para o seu SD ou backup)
CURATOR_SD_ROOT=/Volumes/R36HD python3 server.py
```

Abra `http://127.0.0.1:8765/` no navegador para controlar o simulador em `640×480`, testar o Estúdio IA, gerenciar capas/traduções PT-BR ou espelhar o R36HD físico via USB-C.

> [!IMPORTANT]
> O repositório nunca inclui ROMs, BIOS ou credenciais. Para sincronizar conquistas no modo Casual (`h=0`), faça login no **R36HD Studio** — o token fica salvo localmente com permissão `0600` e nunca é versionado.

> [!WARNING]
> Ao gerar binários para o R36HD físico (`./build_curator.sh mips`), mantenha as flags `-mcpu=mips32r2 -mnan=legacy -mfp32`. O script valida automaticamente que o módulo de kernel `curator_mac_usb.ko` não toca registradores reservados (`$gp/$k0/$k1`) e que nenhuma biblioteca C++ vaza no `frogui_libretro_mips.so`.

## Telas reais (640×480)

Capturas geradas diretamente no **R36HD físico** (via ponte USB-C live) e no proxy nativo em execução:

| Vitrine & Estúdio IA na Home | Humor & Estilo (21 tags · `< 1,5 ms`) |
|---|---|
| <img src="docs/screenshots/v75/03_home_ai_studio_card.png" alt="Home e Estúdio IA" width="100%"> | <img src="docs/screenshots/v75/04_ai_studio_mood_style.png" alt="Humor e Estilo" width="100%"> |

| Misturar Cartuchos (`128-dim` vetores) | Copiloto IA ao vivo no R36HD (`MIPS 74Kc`) |
|---|---|
| <img src="docs/screenshots/v75/05_ai_studio_mashup_roadrash.png" alt="Misturar Cartuchos" width="100%"> | <img src="docs/screenshots/v75/01_r36hd_hardware_tinylm_live.png" alt="TinyLM 8.38M ao vivo no R36HD" width="100%"> |

<p align="center">
  <img src="docs/screenshots/v75/02_snes_ingame_fable52_bubble.png" alt="Balão do Copiloto in-game no SNES" width="420"><br>
  <sub>Balão RGB565 do <b>Copiloto</b> dentro de <i>Super Mario World</i> (<code>0,52 ms/frame</code>, zero queda de FPS).</sub>
</p>

## Copiloto IA & Estúdio IA (100% offline)

O **Copiloto** usa uma arquitetura híbrida de duas camadas para responder instantaneamente na abertura dos jogos e ainda gerar falas inéditas ao vivo durante a partida via leitura de RAM (`RichPresencePatch`):

| Camada | O que faz | Tamanho | Latência medida |
|---|---|---|---|
| **Camada 1 · Pack `FBL1`** (`curator_fable_pack.bin`) | **38.400** falas validadas (Claude Fable 5.2) com busca binária `mmap` (`0 KB` RAM) — cobre **99,90%** dos 6.120 jogos em PT-BR e **99,79%** em EN na abertura | `4,16 MB` | **`< 0,05 ms`** no R36HD |
| **Camada 2 · `TinyLM 8.38M`** (`curator_couch_llm.bin`) | Rede neural 4-bit PLE (baseada em `slvDev/esp32-ai`) retreinada em 74.570 pares naturais sem cópia de enciclopédia, rodando em `pthread` assíncrona para eventos inéditos | `4,51 MB` | **`~27 s`** no R36HD · `153 ms` no Mac |
| **Vetores `CVEC` 128-dim** (`v8_vectors.bin`) | Busca combinatória de Humor & Estilo, Misturar Cartuchos, Troca de Console e Próxima Sugestão | `789 KB` | **`< 1,5 ms`** no R36HD |

> [!TIP]
> O benchmark cego com 2.000 saídas C99 comparando `8.38M` vs `15.42M` está documentado em [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md). O modelo `8.38M` venceu em qualidade, diversidade, velocidade (`1,49×`) e memória (`1,84×` menor).

## Para fazer X, leia Y

| Para fazer | Leia |
|---|---|
| Conferir tudo que mudou em cada versão | [`CHANGELOG.md`](CHANGELOG.md) |
| Baixar dependências pinadas (`rcheevos`, `esp32-ai`) | [`scripts/bootstrap.sh`](scripts/bootstrap.sh) |
| Compilar para macOS e/ou R36HD MIPS32r2 | [`build_curator.sh`](build_curator.sh) |
| Rodar testes de segurança do Studio e pipeline de dossiês | [`tests/test_server.py`](tests/test_server.py) e [`tests/test_dossier_pipeline.py`](tests/test_dossier_pipeline.py) |
| Entender a arquitetura offline de RetroAchievements (`Casual`) | [`docs/RA_ARCHITECTURE_ADR.md`](docs/RA_ARCHITECTURE_ADR.md) |
| Ler o benchmark cego `8.38M` vs `15.42M` do Copiloto | [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md) |
| Entender a ponte USB-C ao vivo no Mac | [`docs/USB_LIVE_ARCHITECTURE.md`](docs/USB_LIVE_ARCHITECTURE.md) |
| Re-empacotar falas do Copiloto ou treinar a rede neural natural | [`tools/build_fable_pack.py`](tools/build_fable_pack.py) e [`tools/train_couch_llm_natural.py`](tools/train_couch_llm_natural.py) |

## Atualização de versão & testes

```bash
git pull
cat VERSION                 # 7.5.0
python3 -m pytest -q tests  # valida segurança HTTP + pipeline de dossiês
./build_curator.sh both     # gera macOS (.dylib) + R36HD MIPS32r2 (.so / .ko)
```

---

<p align="center"><img src="docs/assets/curator-mark.svg" alt="Curator OS" width="48"></p>
