/* Stable room and badge slots. Each pair of letters forms a chapter.
 * Low five bits of the former zero-filled V4 history byte hold the cursor.
 * Bit 5 records the publication decision. Bit 6 marks a collected page. Bit 7 records which tapes went on. */
typedef struct { uint8_t room, badge; const char *place,*pt,*en; } CwLetter;
static const CwLetter cw_letters[] = {
 {80,3,"Téo · CSU","O segundo controle tá com fita isolante. Foi a Bia que emendou. No dia da final ela me ganhou com ele. Por que será que só saiu meu nome na revista?",
 "Bia taped that second controller together. Then she beat me with it in the final. Why did the magazine only print my name?"},
 {2,0,"Dito · Rebobina","Olha o carbono da inscrição. A caneta falhou no nome dela. Tenho até sexta pra vender a TV e pagar o aluguel. Se levar o caderno, me deixa os recibos.",
 "Look at this carbon copy. The pen skipped her name. I have until Friday to sell the TV and make rent. Take the ledger but leave the receipts."},
 {1,1,"Vó Lia · Casa / Home","Passei a folha no avesso da costura. Dá pra sentir as letras. B. I. A. Aqui embaixo tem o endereço de uma caixa postal em Tóquio. Fui eu que paguei o selo.",
 "I pressed the sheet against the back of my sewing. You can feel the letters. B. I. A. Below them is a Tokyo PO box. I paid for the stamp."},
 {5,7,"Mercado · Feira","O vendedor guardou o envelope com as cartas de troca. Bia pediu que ninguém publicasse o endereço de casa. A revista quer a página inteira. Você manda?",
 "The vendor kept the envelope with the trade letters. Bia asked us to keep her home address private. The magazine wants the whole page. Send it?"},
 {106,16,"Narita · Terminal","No verso do cartão de embarque, uma nota de Emi, a correspondente. “Recebi o placar. Preciso saber quem segurava o controle azul. Aqui só chegou a foto.”",
 "Emi, the correspondent, wrote on a boarding pass. “I got the scores. Who held the blue controller? All we got here was the photo.”"},
 {107,2,"Akihabara · Eco","O balconista lembra da foto. Pendurou entre duas TVs pra acabar com a briga sobre qual console era melhor. Todo mundo queria saber como Bia jogava com o polegar enfaixado.",
 "The clerk hung the photo between two TVs to settle a console argument. Everyone wanted to know how Bia played with a bandaged thumb."},
 {109,5,"Taito · Akihabara","Emi marcou o tempo de cada rodada numa ficha de fliperama. O último combate tem três minutos a mais que a gravação. Alguém cortou o começo da fita.",
 "Emi timed each round on an arcade scorecard. The last match ran three minutes longer than the recording. Someone cut the start of the tape."},
 {111,6,"Kyoto · Estúdio / Studio","Um impressor encontra a prova dobrada dentro de uma caixa de cartas. O título era “Dois campeões”. Na margem, a lápis, alguém pediu uma foto menor.",
 "A printer finds the proof folded inside a box of cards. Its title was “Two Champions”. In the margin someone pencilled in a request for a smaller picture."},
 {112,8,"Shibuya · Eco","Emi largou o emprego. Na última noite gravou a entrevista por cima de uma aula de inglês. A primeira voz é de Téo. “Posso entregar a taça pra ela agora?”",
 "Emi quit. On her last night she taped the interview over an English lesson. The first voice is Téo’s. “Can I give her the cup now?”"},
 {113,9,"Shibuya · Tower","Na pausa entre duas músicas dá pra ouvir a resposta. “Espera a luz voltar.” A fita parou no apagão. A segunda câmera era do rapaz de Chicago.",
 "Between songs you hear the reply. “Wait for the power.” The tape stopped in a blackout. The second camera belonged to the guy from Chicago."},
 {115,14,"Chicago · Avenida / Avenue","A câmera veio numa mala de demonstração. O operador reconhece a fita pelo defeito. O relógio volta pra 1992 toda vez que ele troca a bateria.",
 "The camera came in a demo case. The operator knows the tape by its fault. The clock resets to 1992 every time he changes the battery."},
 {116,4,"Chicago · Midway","Debaixo da etiqueta de uma sessão de captura, três minutos da praça. Bia tira o controle da tomada. Um menino de muletas senta no lugar dela.",
 "Under a motion capture label are three minutes of the square. Bia unplugs the controller. A boy on crutches takes her seat."},
 {117,12,"Los Angeles · E3 Plaza","O menino cresceu. Hoje monta estandes. “Meu nome é Rui. A cadeira era alta. Ela saiu pra buscar uma caixa de refrigerante pros meus pés.”",
 "The boy grew up. He builds booths now. “I’m Rui. The seat was too high. She went to get a soda crate for my feet.”"},
 {118,13,"E3 · Pavilhão / Hall","Rui empresta o crachá pra abrir o arquivo. A súmula diz desistência. O fiscal viu a cadeira vazia, assinou e pegou o ônibus antes da luz voltar.",
 "Rui lends you his pass. The report says forfeit. The referee saw an empty chair, signed and caught his bus before the power returned."},
 {119,10,"Califórnia · Píer / Pier","Um skatista filmava os amigos mesmo depois da queda. Rui fez igual. Na fita dele, o jogo recomeça debaixo da marquise da locadora, com os dois controles.",
 "A skater kept filming his friends after a fall. Rui did the same. His tape shows the match restarting under the rental shop awning with both controllers."},
 {120,11,"Seattle · Campus","Emi manda duas cópias. Na final oficial, Téo está sozinho com a taça. Na revanche, a rua inteira grita o nome de Bia. Ela pergunta o que deve seguir pro estúdio.",
 "Emi sends two copies. In the official final Téo stands alone with the cup. In the rematch the whole street chants Bia’s name. She asks what should go on to the studio."},
 {121,17,"Seattle · Estúdio / Studio","Depois do turno da madrugada, Rui digitaliza as duas fitas. A última imagem é do Dito fechando o caixa. Ele vendeu a TV naquela sexta.",
 "After the night shift Rui digitizes both tapes. The last frame shows Dito closing the till. He sold the TV that Friday."},
 {114,18,"EUA · Terminal / USA","Uma carta de Bia espera na volta. “Eu não quero a taça do Téo. Quero a fita sem corte. Meu irmão nunca viu a parte em que a gente inventou a nossa própria final.”",
 "A letter from Bia awaits. “I don’t want Téo’s cup. I want the uncut tape. My brother never saw the part where we made up our own final.”"},
 {38,15,"Albertão · Tiago","A arquibancada emprestou um projetor. Dito trouxe a chave da loja vazia. A gente estica um lençol na parede e, pela primeira vez, ele assiste sentado.",
 "The stadium lent us a projector. Dito brought the key to the empty shop. We stretch a sheet across the wall. For once he gets to sit and watch."},
 {73,19,"Museu do Piauí · 2008","Na vitrine ficam as duas súmulas. Bia põe a caixa de refrigerante no chão, ao lado do banco. “Tem criança que ainda vai precisar.”",
 "Both scorecards go on display. Bia sets the soda crate on the floor beside the bench. “Some kid is still going to need that.”"}
};
enum { CW_PAGES=sizeof(cw_letters)/sizeof(cw_letters[0]) };
static int cw_page(void) { return cw.hist.letters & 31; }
/* The bit set by the second answer (L) of a letter that asks something, or 0. */
static int cw_letter_choice(int i) { return i==3 ? 32 : i==15 ? 128 : 0; }
static int cw_letter_spot(int i,int spot) {
    return i==0 ? spot==7 : i==1 ? spot==0 : i==2 ? spot!=2 : i==3 ? spot>=3 : i!=18 || spot==1;
}
static void cw_collect_letter(int spot) {
    int i=cw_page();
    if (i>=CW_PAGES || (cw.hist.letters&64) || cw.pos.room!=cw_letters[i].room || !cw_letter_spot(i,spot)) return;
    cw.hist.letters|=64;
    if (!cw_save()) { cw.hist.letters&=~64; return; }
    show_toast(cw_lang("Carta no caderno · Y","Letter in notebook · Y"));
}
static void cw_letter_input(int a,int back) {
    int i=cw_page();
    if (back) { cw.book=0; cw.book_tab=0; return; }
    if (i>=CW_PAGES || !(cw.hist.letters&64)) return;
    if (input_was_pressed(FROG_BTN_X)) { cw_badge_open_game_pov(cw_letters[i].badge); return; }
    int second=cw_letter_choice(i) && input_was_pressed(FROG_BTN_L1);
    if (!a && !second) return;
    unsigned old=cw.hist.letters;
    cw.hist.letters=(old&160)|(i+1)|(second ? cw_letter_choice(i) : 0);
    if (!cw_save()) cw.hist.letters=old;
}
/* The studio letter depends on which tapes were sent there. */
static const char *cw_letter_text(int i) {
    if (i==16 && (cw.hist.letters&128))
        return cw_lang("Depois do turno da madrugada, Rui digitaliza a revanche. A outra fita volta pra caixa sem ninguém assistir. A última imagem é do Dito fechando o caixa. Ele vendeu a TV naquela sexta.",
                       "After the night shift Rui digitizes the rematch. The other tape goes back in its box unwatched. The last frame shows Dito closing the till. He sold the TV that Friday.");
    return cw_lang(cw_letters[i].pt,cw_letters[i].en);
}
/* Four endings: whether Bia's address was hidden, then whether only the rematch was sent. */
static const char *cw_letter_ending(int title) {
    static const char *const end[2][2][4]={
        {{"A legenda que falta","The missing caption",
          "A revista publicou o endereço e Bia pediu o original de volta. No museu, as duas fitas passam lado a lado. Embaixo do segundo controle não há nome. Téo fica ali todo domingo e conta pra quem pergunta.",
          "The magazine printed the address and Bia took the original back. At the museum the two tapes play side by side. No name sits under the second controller. Téo stands there every Sunday and tells whoever asks."},
         {"O nome gritado","The name they chanted",
          "A revista publicou o endereço e Bia pediu o original de volta. Ficou só a cópia da revanche. Ninguém escreveu o nome dela na parede, mas a rua grita Bia na fita a cada três minutos.",
          "The magazine printed the address and Bia took the original back. Only a copy of the rematch stayed. Nobody wrote her name on the wall, but on the tape the street chants it every three minutes."}},
        {{"As duas finais","Two finals",
          "Você cobriu o endereço e Bia confiou a você o original da fita. No museu, Téo narra a final em que ficou sozinho. Bia narra a revanche. No fim, os dois discutem quem ganhou.",
          "You hid the address and Bia trusted you with the original tape. At the museum Téo narrates the final he stood alone in. Bia narrates the rematch. At the end they argue about who won."},
         {"A nossa final","Our own final",
          "Você cobriu o endereço e Bia confiou a você o original da fita. No museu, ela narra a revanche do começo ao fim. A taça ficou na caixa. Téo disse que nunca soube onde guardar aquilo.",
          "You hid the address and Bia trusted you with the original tape. At the museum she narrates the rematch from start to finish. The cup stayed in its box. Téo says he never knew where to put it."}}};
    const char *const *e=end[(cw.hist.letters>>5)&1][(cw.hist.letters>>7)&1];
    return title ? cw_lang(e[0],e[1]) : cw_lang(e[2],e[3]);
}
