/* 1996 Teresina School Time Interactive Quiz & Live Concert Spotlight Helper.
 * Zero heap allocations, MIPS32r2 safe. */

typedef struct {
    const char *pt_q, *en_q;
    const char *pt_a[3], *en_a[3];
    uint8_t correct;
} CwSchoolQ;

static const CwSchoolQ cw_school_questions[8] = {
    {
        "Quais dois rios banham Teresina e se encontram no Poti Velho?",
        "Which two rivers flow through Teresina and meet at Poti Velho?",
        {"Parnaíba e Poti", "São Francisco e Poti", "Amazonas e Parnaíba"},
        {"Parnaíba & Poti", "São Francisco & Poti", "Amazon & Parnaíba"},
        0
    },
    {
        "O que significa o famoso 'B-R-Ó BRÓ' de Teresina?",
        "What does Teresina's famous 'B-R-Ó BRÓ' season refer to?",
        {"Um campeonato de futebol", "Os meses mais quentes (Set a Dez)", "Uma linha de ônibus"},
        {"A soccer tournament", "The hottest dry months (Sep-Dec)", "A city bus route"},
        1
    },
    {
        "Qual bebida típica dourada do Piauí é feita do suco de caju clarificado?",
        "Which golden Piauí cultural drink is made from clarified cashew juice?",
        {"Guaraná", "Caldo de Cana", "Cajuína"},
        {"Guaraná", "Sugarcane Juice", "Cajuína"},
        2
    },
    {
        "Qual lenda famosa do folclore teresinense vive nas águas do Rio Parnaíba?",
        "Which famous Teresina folklore legend roams the Parnaíba River?",
        {"Cabeça de Cuia", "Boto Cor-de-Rosa", "Saci-Pererê"},
        {"Cabeça de Cuia", "Pink River Dolphin", "Saci-Pererê"},
        0
    },
    {
        "Em que ano Teresina foi fundada como a 1ª capital planejada do Brasil?",
        "In what year was Teresina founded as Brazil's 1st planned capital?",
        {"1920", "1852", "1960"},
        {"1920", "1852", "1960"},
        1
    },
    {
        "Qual prédio histórico rosa de 1894 fica na Praça Pedro II?",
        "Which historic 1894 rose-pink building stands on Pedro II Square?",
        {"Estádio Albertão", "Palácio de Karnak", "Theatro 4 de Setembro"},
        {"Albertão Stadium", "Karnak Palace", "Theatro 4 de Setembro"},
        2
    },
    {
        "Qual prato típico piauiense mistura arroz soltinho com carne de sol?",
        "Which signature Piauí dish mixes fluffy rice with sun-dried beef?",
        {"Maria Isabel", "Feijoada", "Acarajé"},
        {"Maria Isabel", "Feijoada", "Acarajé"},
        0
    },
    {
        "Onde fica o famoso centro comunitário e praça esportiva do Parque Piauí?",
        "What is the beloved community & sports center of Parque Piauí?",
        {"Terminal Itararé", "CSU do Parque Piauí", "Ponte Metálica"},
        {"Itararé Terminal", "Parque Piauí CSU", "Steel Railway Bridge"},
        1
    }
};

static void cw_school_input(void) {
    int wd = (int)((cw.day + cw.pack->start_day) % 7u);
    int hr = (cw.minute / 60) % 24;
    int class_time = (wd < 5) && (hr >= 7 && hr < 12);

    if (btn_back_pressed()) {
        cw.school_menu = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }
    if (!class_time) {
        if (btn_confirm_pressed()) {
            /* Jump cleanly to Monday 08:00 morning class! */
            while (((cw.day + cw.pack->start_day) % 7u) >= 5u) cw.day++;
            if (hr >= 12) {
                cw.day++;
                while (((cw.day + cw.pack->start_day) % 7u) >= 5u) cw.day++;
            }
            cw.minute = 8 * 60;
            cw.school_idx = 0;
            cw.school_q = (int)((cw.day + cw.prog.rq_done) % 8u);
            cw_save();
            show_toast(cw_lang("Trimmm! 08:00 — Hora da aula com a Professora Helena!",
                               "Ring! 08:00 — School class starts with Teacher Helena!"));
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        }
        return;
    }

    if (input_was_pressed(FROG_BTN_UP)) {
        cw.school_idx = (cw.school_idx + 2) % 3;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    if (input_was_pressed(FROG_BTN_DOWN)) {
        cw.school_idx = (cw.school_idx + 1) % 3;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    if (btn_confirm_pressed()) {
        const CwSchoolQ *q = &cw_school_questions[cw.school_q & 7];
        if (cw.school_idx == q->correct) {
            if (cw.prog.reais <= 250) cw.prog.reais += 5;
            cw.minute = (cw.minute + 35) % 1440;
            cw.school_q = (cw.school_q + 1) & 7;
            cw_rq_on_visit(cw.pos.room, CW_QUIZ);
            cw_save();
            char msg[96];
            snprintf(msg, sizeof(msg),
                     cw_lang("Nota 10! Ganhou +R$5 de mesada! (Carteira: R$%u)",
                             "A+ Grade! Earned +R$5 allowance! (Wallet: R$%u)"),
                     (unsigned)cw.prog.reais);
            show_toast(msg);
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
            cw.school_menu = 0;
        } else {
            show_toast(cw_lang("Quase! Tente outra resposta no quadro!", "Almost! Try another answer on the board!"));
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        }
    }
}

static void cw_school_draw(const CuratorPalette *P) {
    int wd = (int)((cw.day + cw.pack->start_day) % 7u);
    int hr = (cw.minute / 60) % 24;
    int class_time = (wd < 5) && (hr >= 7 && hr < 12);

    cw_panel(P, 48, 54, 544, 372);
    /* Classic 1996 Brazilian green classroom chalkboard header! */
    fill_rect(g_fb, 62, 68, 516, 40, RGB565(26, 78, 54));
    fill_rect(g_fb, 62, 106, 516, 3, RGB565(204, 162, 104));
    draw_role_text(g_fb, 76, 76, 360,
                   cw_lang("Hora da Escola · Estudos de Teresina", "School Time · Teresina Class"),
                   RGB565(250, 248, 232), TYPE_ACTION);
    char clk[40];
    snprintf(clk, sizeof(clk), "%s %02d:%02d", cw_weekday_short(), hr, cw.minute % 60);
    draw_role_text(g_fb, 462, 78, 108, clk, RGB565(255, 228, 118), TYPE_META);

    if (!class_time) {
        draw_role_wrapped_clean(
            g_fb, 76, 138, 488, 4,
            cw_lang("As aulas da Professora Helena acontecem de SEGUNDA a SEXTA das 07:00 às 12:00! Responda perguntas sobre Teresina e o Piauí para ganhar mesada (R$5) e aproveitar o recreio!",
                    "Teacher Helena's classes run MONDAY to FRIDAY from 07:00 to 12:00! Answer Teresina & Piauí quiz questions to earn R$5 allowance and enjoy school recess!"),
            P->text, TYPE_BODY, 124, 260);
        draw_role_wrapped_clean(
            g_fb, 76, 256, 488, 2,
            cw_lang("Aperte A para ir direto para o próximo dia de aula às 08:00!",
                    "Press A to jump straight to the next school morning at 08:00!"),
            P->focus, TYPE_BODY, 248, 330);
        int fx = draw_action_hint(g_fb, P, 70, 374, glyph_confirm(), cw_lang("Ir para Aula 08:00", "Go to Class 08:00"));
        draw_action_hint(g_fb, P, fx, 374, glyph_back(), cw_lang("Voltar", "Back"));
        return;
    }

    const CwSchoolQ *q = &cw_school_questions[cw.school_q & 7];
    draw_role_wrapped_clean(g_fb, 74, 124, 492, 3, cw_lang(q->pt_q, q->en_q), P->focus, TYPE_BODY, 118, 200);

    for (int i = 0; i < 3; i++) {
        int sel = (cw.school_idx == i);
        int ry = 212 + i * 48;
        fill_rect(g_fb, 70, ry, 500, 40, sel ? P->focus : RGB565(56, 68, 82));
        fill_rect(g_fb, 72, ry + 2, 496, 36, sel ? P->raised : RGB565(28, 38, 48));
        char opt[96];
        snprintf(opt, sizeof(opt), "%c)  %s", 'A' + i, cw_lang(q->pt_a[i], q->en_a[i]));
        draw_role_text(g_fb, 86, ry + 10, 470, opt, sel ? P->focus : P->text, TYPE_ACTION);
    }

    int fx = draw_action_hint(g_fb, P, 70, 374, "^v", cw_lang("Opção", "Choice"));
    fx = draw_action_hint(g_fb, P, fx, 374, glyph_confirm(), cw_lang("Responder (+R$5)", "Answer (+R$5)"));
    draw_action_hint(g_fb, P, fx, 374, glyph_back(), cw_lang("Sair", "Leave"));
}
