/*
 * curator_i18n.h — Complete Externalized English & Português (Brasil) Catalog
 *
 * All visible strings, action labels, pluralized counters, and recovery copy
 * live here — zero literal UI strings scattered across screens.
 * Uses natural Brazilian Portuguese and exact terminology from Section 15.
 */
#ifndef CURATOR_I18N_H
#define CURATOR_I18N_H

#include <stdio.h>
#include "curator_tokens.h"

typedef enum {
    STR_NAV_HOME = 0,
    STR_NAV_LIBRARY,
    STR_NAV_MUSEUM,
    STR_NAV_SETTINGS,
    STR_CONTINUE_PLAYING,
    STR_PLAY,
    STR_GAME_DETAILS,
    STR_RECENTLY_PLAYED,
    STR_FAVORITES,
    STR_JUMP_TO_LETTER,
    STR_BROWSE_AZ,
    STR_AVAILABLE_ON_DEVICE,
    STR_NOT_IN_LIBRARY,
    STR_STORY_BEHIND_GAME,
    STR_DID_YOU_KNOW,
    STR_APPEARANCE,
    STR_DAY,
    STR_NIGHT,
    STR_AUTOMATIC,
    STR_REDUCE_MOTION,
    STR_UPDATING_INFO,
    STR_SEARCH,
    STR_CONSOLES,
    STR_COLLECTIONS,
    STR_CLASSICS,
    STR_ALL,
    STR_AVAILABLE,
    STR_MISSING,
    STR_PTBR_ONLY,
    STR_UNPLAYED,
    STR_RESET_FILTERS,
    STR_SORT_TITLE,
    STR_SORT_YEAR,
    STR_SORT_PLAYTIME,
    STR_VIEW_LIST,
    STR_VIEW_COMPACT,
    STR_VIEW_GRID,
    STR_CONSOLE_HISTORY,
    STR_EXPLORE_CONSOLE,
    STR_ESSENTIAL_CLASSICS,
    STR_FROM_MUSEUM,
    STR_ADD_FAVORITE,
    STR_REMOVE_FAVORITE,
    STR_WANT_TO_PLAY,
    STR_PLAYING,
    STR_FINISHED,
    STR_STATUS_NONE,
    STR_OVERVIEW,
    STR_STORY_TAB,
    STR_RELATED_GAMES,
    STR_EDITIONS_STATUS,
    STR_SOURCES,
    STR_NO_HISTORY_YET,
    STR_READ_IN_ENGLISH,
    STR_ARTICLE_EN_FALLBACK,
    STR_BACK,
    STR_CONFIRM,
    STR_DETAILS,
    STR_OPTIONS,
    STR_FILTER,
    STR_LETTERS,
    STR_LANGUAGE,
    STR_LANG_NAME_PT,
    STR_LANG_NAME_EN,
    STR_HIGH_CONTRAST,
    STR_TEXT_SIZE,
    STR_STANDARD,
    STR_LARGE,
    STR_DENSITY,
    STR_COMPACT,
    STR_BACKGROUNDS,
    STR_ARTWORK,
    STR_STATIC,
    STR_UI_SOUNDS,
    STR_QUIET,
    STR_OFF,
    STR_ON,
    STR_AMBIENT_MUSIC,
    STR_SWAP_AB,
    STR_SCHEDULE,
    STR_CLOCK_STATUS,
    STR_CLOCK_UNCONFIGURED,
    STR_STORAGE_DISCONNECTED,
    STR_STORAGE_DISCONNECTED_DESC,
    STR_RETRY_STORAGE,
    STR_NO_SEARCH_RESULTS,
    STR_CLEAR_SEARCH,
    STR_SEARCH_PLACEHOLDER,
    STR_SAVE_INCOMPATIBLE,
    STR_SAVE_INCOMPATIBLE_DESC,
    STR_LAUNCH_NORMAL,
    STR_SESSION_SAVED,
    STR_NO_SESSION_SAVED,
    STR_MISSING_PLAY_HINT,
    STR_EDITION_ACTIVE,
    STR_SWITCH_EDITION,
    STR_POWER_SHUTDOWN,
    STR_POWER_REBOOT,
    STR_USB_MODE,
    STR_RESCAN_LIBRARY,
    STR_CLEAR_ART_CACHE,
    STR_CACHE_CLEARED,
    STR_WELCOME_TITLE,
    STR_WELCOME_SUB,
    STR_WELCOME_START,
    STR_MUSEUM_SUB,
    STR_REFERENCED_GAMES,
    STR_GUIDES_TAB,
    STR_TROPHIES_TAB,
    STR_IN_THIS_SERIES,
    STR_IF_YOU_LIKED,
    STR_BECAUSE_YOU_PLAYED,
    STR_SURPRISE_ME,
    STR_TONIGHTS_PICK,
    STR_ROLL_AGAIN,
    STR_QUICK_SWITCHER,
    STR_COUCH_2P,
    STR_ON_THIS_DAY,
    STR_ACCENT_THEME,
    STR_ACCENT_TEAL,
    STR_ACCENT_PURPLE,
    STR_ACCENT_SFC,
    STR_ACCENT_MEGA,
    STR_ACCENT_DMG,
    STR_YOUR_RATING,
    STR_SESSIONS,
    STR_NO_GUIDES_YET,
    STR_NO_TROPHIES_YET,
    STR_MEDAL_TOGGLE_HINT,
    STR_SCROLL_HINT,
    STR_GAME_SPEC,
    STR_RECEPTION,
    STR_PLAYERS_SAY,
    STR_FRANCHISE,
    STR_RELEASE_DATES,
    STR_RA_OFFLINE_NOTE,
    STR_DISCOVER_GAME,
    STR_LEARN_STORY,
    STR_CONTINUE_JOURNEY,
    STR_HAVENT_TRIED_YET,
    STR_PLAY_TOGETHER,
    STR_MUSEUM_DISCOVERIES,
    STR_DISCOVER_SERIES,
    STR_EXPLORE_FULL_LIBRARY,
    STR_CURATOR_SELECTION,
    STR_GALLERY_TAB,
    STR_OPINIONS_TAB,
    STR_EXHIBITIONS_TAB,
    STR_TIMELINE_TAB,
    STR_CATALOG_TAB,
    STR_JUMP_TO_YEAR,
    STR_CRITIC_SCORE,
    STR_PLAYER_SCORE,
    STR_PLAYER_PERSPECTIVES,
    STR_PERIOD_RECEPTION,
    STR_RETROSPECTIVE,
    STR_NO_GALLERY_YET,
    STR_NO_OPINIONS_YET,
    STR_COUNT
} StrId;

static const char *const STR_EN[STR_COUNT] = {
    [STR_NAV_HOME]             = "Home",
    [STR_NAV_LIBRARY]          = "Library",
    [STR_NAV_MUSEUM]           = "Museum",
    [STR_NAV_SETTINGS]         = "Settings",
    [STR_CONTINUE_PLAYING]     = "Continue playing",
    [STR_PLAY]                 = "Play",
    [STR_GAME_DETAILS]         = "Game details",
    [STR_RECENTLY_PLAYED]      = "Recently played",
    [STR_FAVORITES]            = "Favorites",
    [STR_JUMP_TO_LETTER]       = "Jump to letter",
    [STR_BROWSE_AZ]            = "Browse A–Z",
    [STR_AVAILABLE_ON_DEVICE]  = "Available on this device",
    [STR_NOT_IN_LIBRARY]       = "Not in your library",
    [STR_STORY_BEHIND_GAME]    = "The story behind the game",
    [STR_DID_YOU_KNOW]         = "Did you know?",
    [STR_APPEARANCE]           = "Appearance",
    [STR_DAY]                  = "Day",
    [STR_NIGHT]                = "Night",
    [STR_AUTOMATIC]            = "Automatic",
    [STR_REDUCE_MOTION]        = "Reduce motion",
    [STR_UPDATING_INFO]        = "Updating game information...",
    [STR_SEARCH]               = "Search",
    [STR_CONSOLES]             = "Consoles",
    [STR_COLLECTIONS]          = "Collections",
    [STR_CLASSICS]             = "Classics",
    [STR_ALL]                  = "All",
    [STR_AVAILABLE]            = "Available",
    [STR_MISSING]              = "Missing",
    [STR_PTBR_ONLY]            = "PT-BR",
    [STR_UNPLAYED]             = "Unplayed",
    [STR_RESET_FILTERS]        = "Reset filters",
    [STR_SORT_TITLE]           = "Sort: Title",
    [STR_SORT_YEAR]            = "Sort: Release year",
    [STR_SORT_PLAYTIME]        = "Sort: Playtime",
    [STR_VIEW_LIST]            = "List",
    [STR_VIEW_COMPACT]         = "Compact",
    [STR_VIEW_GRID]            = "Cover grid",
    [STR_CONSOLE_HISTORY]      = "Console history",
    [STR_EXPLORE_CONSOLE]      = "Explore a console",
    [STR_ESSENTIAL_CLASSICS]   = "Essential classics",
    [STR_FROM_MUSEUM]          = "From the Museum",
    [STR_ADD_FAVORITE]         = "Add to favorites",
    [STR_REMOVE_FAVORITE]      = "In favorites",
    [STR_WANT_TO_PLAY]         = "Want to play",
    [STR_PLAYING]              = "Playing",
    [STR_FINISHED]             = "Finished",
    [STR_STATUS_NONE]          = "Not set",
    [STR_OVERVIEW]             = "Overview",
    [STR_STORY_TAB]            = "Story & history",
    [STR_RELATED_GAMES]        = "Related games",
    [STR_EDITIONS_STATUS]      = "Editions & status",
    [STR_SOURCES]              = "Sources",
    [STR_NO_HISTORY_YET]       = "No verified historical notes yet for this title.",
    [STR_READ_IN_ENGLISH]      = "Read in English",
    [STR_ARTICLE_EN_FALLBACK]  = "English archival text (Portuguese translation not yet available)",
    [STR_BACK]                 = "Back",
    [STR_CONFIRM]              = "Confirm",
    [STR_DETAILS]              = "Details",
    [STR_OPTIONS]              = "Options",
    [STR_FILTER]               = "Filter",
    [STR_LETTERS]              = "A–Z",
    [STR_LANGUAGE]             = "Language",
    [STR_LANG_NAME_PT]         = "Português (Brasil)",
    [STR_LANG_NAME_EN]         = "English",
    [STR_HIGH_CONTRAST]        = "High contrast",
    [STR_TEXT_SIZE]            = "Text size",
    [STR_STANDARD]             = "Standard",
    [STR_LARGE]                = "Large",
    [STR_DENSITY]              = "Library density",
    [STR_COMPACT]              = "Compact",
    [STR_BACKGROUNDS]          = "Backgrounds",
    [STR_ARTWORK]              = "Artwork",
    [STR_STATIC]               = "Static",
    [STR_UI_SOUNDS]            = "Interface sounds",
    [STR_QUIET]                = "Quiet",
    [STR_OFF]                  = "Off",
    [STR_ON]                   = "On",
    [STR_AMBIENT_MUSIC]        = "Ambient music",
    [STR_SWAP_AB]              = "Swap Confirm / Back",
    [STR_SCHEDULE]             = "Auto schedule",
    [STR_CLOCK_STATUS]         = "Device clock",
    [STR_CLOCK_UNCONFIGURED]   = "Clock unverified — using saved theme",
    [STR_STORAGE_DISCONNECTED] = "Storage temporarily unavailable",
    [STR_STORAGE_DISCONNECTED_DESC] = "Your remembered catalog and saves are safe. Reinsert the SD card to play.",
    [STR_RETRY_STORAGE]        = "Check storage again",
    [STR_NO_SEARCH_RESULTS]    = "No games match your search",
    [STR_CLEAR_SEARCH]         = "Clear search",
    [STR_SEARCH_PLACEHOLDER]   = "Type title, studio, or alias...",
    [STR_SAVE_INCOMPATIBLE]    = "Saved session needs a fresh start",
    [STR_SAVE_INCOMPATIBLE_DESC] = "Your previous state file was kept safe, but does not match this core.",
    [STR_LAUNCH_NORMAL]        = "Launch normally",
    [STR_SESSION_SAVED]        = "Resumable session ready",
    [STR_NO_SESSION_SAVED]     = "Ready to play",
    [STR_MISSING_PLAY_HINT]    = "View details (not on this device)",
    [STR_EDITION_ACTIVE]       = "Selected edition",
    [STR_SWITCH_EDITION]       = "Switch edition",
    [STR_POWER_SHUTDOWN]       = "Safe shutdown",
    [STR_POWER_REBOOT]         = "Restart console",
    [STR_USB_MODE]             = "USB transfer mode",
    [STR_RESCAN_LIBRARY]       = "Refresh library index",
    [STR_CLEAR_ART_CACHE]      = "Clear artwork cache",
    [STR_CACHE_CLEARED]        = "Artwork cache cleared (saves untouched)",
    [STR_WELCOME_TITLE]        = "Welcome to your game collection",
    [STR_WELCOME_SUB]          = "Choose your language and appearance to begin.",
    [STR_WELCOME_START]        = "Open library",
    [STR_MUSEUM_SUB]           = "Stories, hardware milestones, and Brazilian gaming history.",
    [STR_REFERENCED_GAMES]     = "Games featured in this exhibit",
    [STR_GUIDES_TAB]           = "Moves & Codes",
    [STR_TROPHIES_TAB]         = "Trophies",
    [STR_IN_THIS_SERIES]       = "In this series",
    [STR_IF_YOU_LIKED]         = "If you play this, you'll like",
    [STR_BECAUSE_YOU_PLAYED]   = "Because you played",
    [STR_SURPRISE_ME]          = "Surprise me",
    [STR_TONIGHTS_PICK]        = "Tonight's classic pick",
    [STR_ROLL_AGAIN]           = "Roll another",
    [STR_QUICK_SWITCHER]       = "Quick Switcher",
    [STR_COUCH_2P]             = "2P Couch",
    [STR_ON_THIS_DAY]          = "Gaming history milestone",
    [STR_ACCENT_THEME]         = "Console accent",
    [STR_ACCENT_TEAL]          = "Museum Teal",
    [STR_ACCENT_PURPLE]        = "Atomic Purple",
    [STR_ACCENT_SFC]           = "Super Famicom",
    [STR_ACCENT_MEGA]          = "Mega Drive Crimson",
    [STR_ACCENT_DMG]           = "Game Boy Olive",
    [STR_YOUR_RATING]          = "Your rating",
    [STR_SESSIONS]             = "Sessions played",
    [STR_NO_GUIDES_YET]        = "Quick Controls Reference",
    [STR_NO_TROPHIES_YET]      = "No RetroAchievements set cached for this title yet. Sync via R36HD Studio on Mac.",
    [STR_MEDAL_TOGGLE_HINT]    = "Confirm toggles offline Curator Medal",
    [STR_SCROLL_HINT]          = "Up/Down: Scroll sections",
    [STR_GAME_SPEC]            = "Details & credits",
    [STR_RECEPTION]            = "Critical reception",
    [STR_PLAYERS_SAY]          = "What players say",
    [STR_FRANCHISE]            = "Series",
    [STR_RELEASE_DATES]        = "Release dates",
    [STR_RA_OFFLINE_NOTE]      = "Offline trophy checklist (sync live RetroAchievements in R36HD Studio)",
    [STR_DISCOVER_GAME]        = "Discover this game",
    [STR_LEARN_STORY]          = "Read its story",
    [STR_CONTINUE_JOURNEY]     = "Continue your journey",
    [STR_HAVENT_TRIED_YET]     = "Games you haven't tried yet",
    [STR_PLAY_TOGETHER]        = "Play together (2P)",
    [STR_MUSEUM_DISCOVERIES]   = "Discoveries from the Museum",
    [STR_DISCOVER_SERIES]      = "Discover series",
    [STR_EXPLORE_FULL_LIBRARY] = "Explore the full Library",
    [STR_CURATOR_SELECTION]    = "Curated for you",
    [STR_GALLERY_TAB]          = "Gallery",
    [STR_OPINIONS_TAB]         = "Opinions",
    [STR_EXHIBITIONS_TAB]      = "Exhibitions",
    [STR_TIMELINE_TAB]         = "Timeline",
    [STR_CATALOG_TAB]          = "Explore catalog",
    [STR_JUMP_TO_YEAR]         = "Jump to year",
    [STR_CRITIC_SCORE]         = "Critic score",
    [STR_PLAYER_SCORE]         = "Player score",
    [STR_PLAYER_PERSPECTIVES]  = "Player perspectives",
    [STR_PERIOD_RECEPTION]     = "At launch",
    [STR_RETROSPECTIVE]        = "Retrospective",
    [STR_NO_GALLERY_YET]       = "Gallery images not yet archived for this title.",
    [STR_NO_OPINIONS_YET]      = "No verified scores or perspectives archived yet.",
};

static const char *const STR_PT[STR_COUNT] = {
    [STR_NAV_HOME]             = "Início",
    [STR_NAV_LIBRARY]          = "Biblioteca",
    [STR_NAV_MUSEUM]           = "Museu",
    [STR_NAV_SETTINGS]         = "Configurações",
    [STR_CONTINUE_PLAYING]     = "Continuar jogando",
    [STR_PLAY]                 = "Jogar",
    [STR_GAME_DETAILS]         = "Sobre o jogo",
    [STR_RECENTLY_PLAYED]      = "Jogados recentemente",
    [STR_FAVORITES]            = "Favoritos",
    [STR_JUMP_TO_LETTER]       = "Ir para a letra",
    [STR_BROWSE_AZ]            = "Ver de A a Z",
    [STR_AVAILABLE_ON_DEVICE]  = "Disponível neste aparelho",
    [STR_NOT_IN_LIBRARY]       = "Fora da sua biblioteca",
    [STR_STORY_BEHIND_GAME]    = "A história por trás do jogo",
    [STR_DID_YOU_KNOW]         = "Você sabia?",
    [STR_APPEARANCE]           = "Aparência",
    [STR_DAY]                  = "Dia",
    [STR_NIGHT]                = "Noite",
    [STR_AUTOMATIC]            = "Automático",
    [STR_REDUCE_MOTION]        = "Reduzir movimento",
    [STR_UPDATING_INFO]        = "Atualizando informações dos jogos...",
    [STR_SEARCH]               = "Buscar",
    [STR_CONSOLES]             = "Consoles",
    [STR_COLLECTIONS]          = "Coleções",
    [STR_CLASSICS]             = "Clássicos",
    [STR_ALL]                  = "Todos",
    [STR_AVAILABLE]            = "Disponíveis",
    [STR_MISSING]              = "Faltando",
    [STR_PTBR_ONLY]            = "Em PT-BR",
    [STR_UNPLAYED]             = "Não jogados",
    [STR_RESET_FILTERS]        = "Limpar filtros",
    [STR_SORT_TITLE]           = "Ordem: Título",
    [STR_SORT_YEAR]            = "Ordem: Ano",
    [STR_SORT_PLAYTIME]        = "Ordem: Tempo jogado",
    [STR_VIEW_LIST]            = "Lista",
    [STR_VIEW_COMPACT]         = "Compacta",
    [STR_VIEW_GRID]            = "Grade de capas",
    [STR_CONSOLE_HISTORY]      = "História do console",
    [STR_EXPLORE_CONSOLE]      = "Explorar um console",
    [STR_ESSENTIAL_CLASSICS]   = "Clássicos essenciais",
    [STR_FROM_MUSEUM]          = "Do Museu",
    [STR_ADD_FAVORITE]         = "Favoritar",
    [STR_REMOVE_FAVORITE]      = "Nos favoritos",
    [STR_WANT_TO_PLAY]         = "Quero jogar",
    [STR_PLAYING]              = "Jogando",
    [STR_FINISHED]             = "Finalizado",
    [STR_STATUS_NONE]          = "Sem status",
    [STR_OVERVIEW]             = "Resumo",
    [STR_STORY_TAB]            = "História",
    [STR_RELATED_GAMES]        = "Jogos relacionados",
    [STR_EDITIONS_STATUS]      = "Edições e status",
    [STR_SOURCES]              = "Fontes",
    [STR_NO_HISTORY_YET]       = "Ainda não há notas históricas verificadas para este título.",
    [STR_READ_IN_ENGLISH]      = "Ler em inglês",
    [STR_ARTICLE_EN_FALLBACK]  = "Texto arquivado em inglês (tradução em português ainda indisponível)",
    [STR_BACK]                 = "Voltar",
    [STR_CONFIRM]              = "Confirmar",
    [STR_DETAILS]              = "Sobre",
    [STR_OPTIONS]              = "Opções",
    [STR_FILTER]               = "Filtrar",
    [STR_LETTERS]              = "A–Z",
    [STR_LANGUAGE]             = "Idioma",
    [STR_LANG_NAME_PT]         = "Português (Brasil)",
    [STR_LANG_NAME_EN]         = "English",
    [STR_HIGH_CONTRAST]        = "Alto contraste",
    [STR_TEXT_SIZE]            = "Tamanho do texto",
    [STR_STANDARD]             = "Padrão",
    [STR_LARGE]                = "Grande",
    [STR_DENSITY]              = "Densidade da lista",
    [STR_COMPACT]              = "Compacta",
    [STR_BACKGROUNDS]          = "Planos de fundo",
    [STR_ARTWORK]              = "Com arte",
    [STR_STATIC]               = "Estático",
    [STR_UI_SOUNDS]            = "Sons da interface",
    [STR_QUIET]                = "Suaves",
    [STR_OFF]                  = "Desligado",
    [STR_ON]                   = "Ligado",
    [STR_AMBIENT_MUSIC]        = "Música ambiente",
    [STR_SWAP_AB]              = "Inverter Confirmar / Voltar",
    [STR_SCHEDULE]             = "Horário automático",
    [STR_CLOCK_STATUS]         = "Relógio do aparelho",
    [STR_CLOCK_UNCONFIGURED]   = "Relógio não ajustado — mantendo tema salvo",
    [STR_STORAGE_DISCONNECTED] = "Armazenamento temporariamente indisponível",
    [STR_STORAGE_DISCONNECTED_DESC] = "Seu catálogo e seus saves continuam protegidos. Reinsira o cartão SD para jogar.",
    [STR_RETRY_STORAGE]        = "Verificar cartão novamente",
    [STR_NO_SEARCH_RESULTS]    = "Nenhum jogo encontrado para sua busca",
    [STR_CLEAR_SEARCH]         = "Limpar busca",
    [STR_SEARCH_PLACEHOLDER]   = "Digite título, estúdio ou apelido...",
    [STR_SAVE_INCOMPATIBLE]    = "Sessão salva precisa de novo início",
    [STR_SAVE_INCOMPATIBLE_DESC] = "O arquivo anterior foi preservado com segurança, mas não combina com este núcleo.",
    [STR_LAUNCH_NORMAL]        = "Iniciar normalmente",
    [STR_SESSION_SAVED]        = "Sessão pronta para continuar",
    [STR_NO_SESSION_SAVED]     = "Pronto para jogar",
    [STR_MISSING_PLAY_HINT]    = "Ver detalhes (fora deste aparelho)",
    [STR_EDITION_ACTIVE]       = "Edição selecionada",
    [STR_SWITCH_EDITION]       = "Trocar edição",
    [STR_POWER_SHUTDOWN]       = "Desligar com segurança",
    [STR_POWER_REBOOT]         = "Reiniciar console",
    [STR_USB_MODE]             = "Modo transferência USB",
    [STR_RESCAN_LIBRARY]       = "Atualizar índice da biblioteca",
    [STR_CLEAR_ART_CACHE]      = "Limpar cache de capas",
    [STR_CACHE_CLEARED]        = "Cache de capas limpo (saves intactos)",
    [STR_WELCOME_TITLE]        = "Bem-vindo à sua coleção",
    [STR_WELCOME_SUB]          = "Escolha seu idioma e aparência para começar.",
    [STR_WELCOME_START]        = "Abrir biblioteca",
    [STR_MUSEUM_SUB]           = "Histórias, marcos de hardware e a história dos games no Brasil.",
    [STR_REFERENCED_GAMES]     = "Jogos citados nesta exposição",
    [STR_GUIDES_TAB]           = "Golpes e códigos",
    [STR_TROPHIES_TAB]         = "Conquistas",
    [STR_IN_THIS_SERIES]       = "Na mesma série",
    [STR_IF_YOU_LIKED]         = "Se você gostou, vai curtir",
    [STR_BECAUSE_YOU_PLAYED]   = "Porque você jogou",
    [STR_SURPRISE_ME]          = "Me surpreenda",
    [STR_TONIGHTS_PICK]        = "Clássico escolhido para hoje",
    [STR_ROLL_AGAIN]           = "Sortear outro",
    [STR_QUICK_SWITCHER]       = "Troca rápida",
    [STR_COUCH_2P]             = "2P / TV",
    [STR_ON_THIS_DAY]          = "Marco na história dos games",
    [STR_ACCENT_THEME]         = "Cor de destaque",
    [STR_ACCENT_TEAL]          = "Verde Museu",
    [STR_ACCENT_PURPLE]        = "Roxo Atômico",
    [STR_ACCENT_SFC]           = "Super Famicom",
    [STR_ACCENT_MEGA]          = "Mega Drive Carmesim",
    [STR_ACCENT_DMG]           = "Game Boy Oliva",
    [STR_YOUR_RATING]          = "Sua nota",
    [STR_SESSIONS]             = "Sessões jogadas",
    [STR_NO_GUIDES_YET]        = "Referência rápida de controles",
    [STR_NO_TROPHIES_YET]      = "Sem conquistas em cache para este jogo. Sincronize via R36HD Studio no Mac.",
    [STR_MEDAL_TOGGLE_HINT]    = "Confirmar marca/desmarca Medalha offline",
    [STR_SCROLL_HINT]          = "Cima/Baixo: Rolar seções",
    [STR_GAME_SPEC]            = "Ficha técnica",
    [STR_RECEPTION]            = "Recepção e crítica",
    [STR_PLAYERS_SAY]          = "O que dizem os jogadores",
    [STR_FRANCHISE]            = "Série",
    [STR_RELEASE_DATES]        = "Datas de lançamento",
    [STR_RA_OFFLINE_NOTE]      = "Checklist offline de conquistas (sincronize RetroAchievements no R36HD Studio)",
    [STR_DISCOVER_GAME]        = "Conheça este jogo",
    [STR_LEARN_STORY]          = "Conhecer a história",
    [STR_CONTINUE_JOURNEY]     = "Continue sua jornada",
    [STR_HAVENT_TRIED_YET]     = "Jogos que você ainda não experimentou",
    [STR_PLAY_TOGETHER]        = "Para jogar com alguém",
    [STR_MUSEUM_DISCOVERIES]   = "Descobertas do Museu",
    [STR_DISCOVER_SERIES]      = "Descubra a série",
    [STR_EXPLORE_FULL_LIBRARY] = "Explorar toda a Biblioteca",
    [STR_CURATOR_SELECTION]    = "Seleção da curadoria",
    [STR_GALLERY_TAB]          = "Galeria",
    [STR_OPINIONS_TAB]         = "Opiniões",
    [STR_EXHIBITIONS_TAB]      = "Exposições",
    [STR_TIMELINE_TAB]         = "Linha do tempo",
    [STR_CATALOG_TAB]          = "Explorar catálogo",
    [STR_JUMP_TO_YEAR]         = "Ir para o ano",
    [STR_CRITIC_SCORE]         = "Nota da crítica",
    [STR_PLAYER_SCORE]         = "Nota dos jogadores",
    [STR_PLAYER_PERSPECTIVES]  = "Opiniões dos jogadores",
    [STR_PERIOD_RECEPTION]     = "Na época do lançamento",
    [STR_RETROSPECTIVE]        = "Retrospectiva",
    [STR_NO_GALLERY_YET]       = "Imagens da galeria ainda não arquivadas para este título.",
    [STR_NO_OPINIONS_YET]      = "Sem notas ou opiniões verificadas arquivadas ainda.",
};

static inline const char *T(StrId id) {
    if (id < 0 || id >= STR_COUNT) return "";
    return (g_prefs.language == LANG_PT) ? STR_PT[id] : STR_EN[id];
}

/* Locale-aware plural formatting for 0 / 1 / many */
static inline void i18n_fmt_games_count(int n, char *out, size_t sz) {
    if (g_prefs.language == LANG_PT) {
        if (n == 0)      snprintf(out, sz, "Nenhum jogo");
        else if (n == 1) snprintf(out, sz, "1 jogo");
        else             snprintf(out, sz, "%d jogos", n);
    } else {
        if (n == 0)      snprintf(out, sz, "No games");
        else if (n == 1) snprintf(out, sz, "1 game");
        else             snprintf(out, sz, "%d games", n);
    }
}

static inline void i18n_fmt_classics_progress(int have, int total, char *out, size_t sz) {
    if (g_prefs.language == LANG_PT) {
        snprintf(out, sz, "%d de %d disponíveis neste aparelho", have, total);
    } else {
        snprintf(out, sz, "%d of %d available on this device", have, total);
    }
}

static inline void i18n_fmt_playtime(long secs, char *out, size_t sz) {
    if (secs < 60) {
        if (g_prefs.language == LANG_PT) snprintf(out, sz, "Menos de 1 min");
        else                             snprintf(out, sz, "Under 1 min");
        return;
    }
    long h = secs / 3600;
    long m = (secs % 3600) / 60;
    if (h > 0) snprintf(out, sz, "%ldh %ldmin", h, m);
    else       snprintf(out, sz, "%ld min", m);
}

/* Localize Museum exhibit categories (e.g. "Brazil" -> "Brasil" in pt-BR) */
static inline const char *i18n_localize_category(const char *cat) {
    if (!cat || !*cat) return "";
    if (g_prefs.language != LANG_PT) return cat;
    if (strcmp(cat, "Brazil") == 0)    return "Brasil";
    if (strcmp(cat, "Culture") == 0)   return "Cultura";
    if (strcmp(cat, "Franchise") == 0) return "Franquias";
    if (strcmp(cat, "Genre") == 0)     return "Gêneros";
    if (strcmp(cat, "Timeline") == 0)  return "Linha do tempo";
    if (strcmp(cat, "Studio") == 0)    return "Estúdios";
    return cat;
}

/* Localize English regional dates ("JP Mar 11, 1995 · US Aug 11, 1995") to pt-BR ("JP 11 mar 1995 · EUA 11 ago 1995") */
static inline void i18n_localize_dates(const char *in, char *out, size_t sz) {
    if (!in || !*in) { if (sz) out[0] = '\0'; return; }
    if (g_prefs.language != LANG_PT) {
        strncpy(out, in, sz - 1);
        out[sz - 1] = '\0';
        return;
    }
    static const char *const m_en[12] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    static const char *const m_pt[12] = {"jan","fev","mar","abr","mai","jun","jul","ago","set","out","nov","dez"};
    size_t w = 0;
    const char *p = in;
    while (*p && w + 12 < sz) {
        if (strncmp(p, "US ", 3) == 0) {
            memcpy(out + w, "EUA ", 4); w += 4; p += 3; continue;
        }
        if (strncmp(p, "EU ", 3) == 0) {
            memcpy(out + w, "EUR ", 4); w += 4; p += 3; continue;
        }
        if (strncmp(p, "BR ", 3) == 0) {
            memcpy(out + w, "BR ", 3); w += 3; p += 3; continue;
        }
        /* Match "Mon DD, YYYY" -> "DD mon YYYY" */
        int matched = 0;
        for (int m = 0; m < 12; m++) {
            if (strncmp(p, m_en[m], 3) == 0 && p[3] == ' ') {
                const char *q = p + 4;
                int day = 0, yr = 0;
                if (*q >= '0' && *q <= '9') {
                    while (*q >= '0' && *q <= '9') { day = day * 10 + (*q - '0'); q++; }
                    if (*q == ',' && q[1] == ' ') {
                        q += 2;
                        while (*q >= '0' && *q <= '9') { yr = yr * 10 + (*q - '0'); q++; }
                        w += (size_t)snprintf(out + w, sz - w, "%d %s %d", day, m_pt[m], yr);
                        p = q; matched = 1; break;
                    }
                }
                /* Match "Mon YYYY" -> "mon YYYY" */
                if (!matched) {
                    w += (size_t)snprintf(out + w, sz - w, "%s ", m_pt[m]);
                    p += 4; matched = 1; break;
                }
            }
        }
        if (!matched) out[w++] = *p++;
    }
    out[w] = '\0';
}

#endif /* CURATOR_I18N_H */
