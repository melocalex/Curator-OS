/* Bounded FIFO of friend invitations. Only update on visits and clock changes. */
static unsigned cw_now(void) { return cw.day*1440u+cw.minute; }

static int cw_stocked(unsigned game) {
    for (int i=0;i<cw.pack->rental.count;i++)
        if (cw.pack->rental.games[i]==game) return 1;
    return 0;
}
static int cw_offer_index(int game) {
    for (int i=0;i<cw.social.count;i++)
        if (cw.social.queue[i].game==game) return i;
    return -1;
}
static void cw_drop_offer(int index) {
    if (index<0 || index>=cw.social.count) return;
    CwOffer *q=cw.social.queue;
    --cw.social.count;
    memmove(q+index,q+index+1,(cw.social.count-index)*sizeof(*q));
    memset(q+cw.social.count,0,sizeof(*q));
}
static void cw_offer_note(char *text,size_t size) {
    const CwOffer *offer=&cw.social.queue[0];
    int speaker=cw.pack->invite[offer->actor].speaker;
    const char *who=cw_label(&cw.pack->nodes[speaker].speaker);
    if (offer->ready) {
        unsigned left=offer->expires-cw_now();
        snprintf(text,size,cw_lang("%s · Fita grátis na Rebobina por %uh%02u","%s · Free rental for %uh%02u"),
                 who,left/60,left%60);
    } else {
        snprintf(text,size,cw_lang("%s · Rebobina amanhã às 8h","%s · Rebobina tomorrow at 8 AM"),who);
    }
}
static void cw_dispatch_offers(void) {
    int notify=0;
    unsigned now=cw_now();
    for (int i=0;i<cw.social.count;) {
        CwOffer *o=&cw.social.queue[i];
        if (now>=o->expires) { cw_drop_offer(i); continue; }
        if (!o->ready && now>=o->opens) { o->ready=1; notify=1; }
        i++;
    }
    if (notify) show_toast(cw_lang("A Rebobina guardou uma fita pra você!","Your free rental is ready!"));
}
static int cw_new_visit(const CwSpot *spot) {
    unsigned id=spot->identity;
    if (!id || !cw.pack->invite[id].game) return 0;
    CwFriend *last=&cw.memory[id];
    return last->room!=cw.pos.room+1 || last->minute/1440!=cw.day;
}
static int cw_visit(const CwSpot *spot) {
    unsigned id=spot->identity;
    unsigned goal=cw.pack->invite[id].visits;
    int game=cw.pack->invite[id].game-1;
    if (!goal || game<0 || game>=CW_GAMES || cw.life.people[id].visits>=goal) return 0;
    if (cw.life.people[id].visits+1<goal) { cw.life.people[id].visits++; return 1; }
    if (cw.social.count>=CW_OFFERS || cw.bag.due[game] || cw_offer_index(game)>=0 ||
        !cw_stocked(game) || cdb3_find_id(cw_string(cw.pack->games[game]))<0) return 0;
    cw.life.people[id].visits=goal;
    unsigned start=(cw.day+1)*1440u+480;
    cw.social.queue[cw.social.count++]=(CwOffer){
        start,start+60u*cw.pack->invite[id].hours,id,game,0,0,cw.pos.room,0
    };
    show_toast(cw_lang("Passe na Rebobina amanhã às 8h. A fita é por minha conta!",
                       "Rebobina tomorrow at 8 AM. The rental is on me!"));
    return 1;
}
#include "world_stock.h"
static void cw_reconcile(int legacy) {
    for (int g=0;g<CW_GAMES;g++) if (cw.bag.due[g]) {
        if (legacy) {
            cw.social.paid[g]=cw.pack->rental.price;
            cw.social.owner[g]=cw.pack->rental.owner;
        }
        if (!cw_store_has(cw.social.owner[g],g) || !*cw_string(cw.pack->games[g]) ||
            cdb3_find_id(cw_string(cw.pack->games[g]))<0) {
            unsigned refund=cw.bag.credits+cw.social.paid[g];
            cw.bag.credits=refund>255?255:refund;
            cw.bag.due[g]=cw.social.owner[g]=cw.social.paid[g]=0;
        }
    }
    for (int i=cw.social.count-1;i>=0;i--) {
        CwOffer *o=&cw.social.queue[i];
        if (!o->actor || o->game>=CW_GAMES || !cw_stocked(o->game) ||
            cw.pack->invite[o->actor].game!=o->game+1 || (unsigned)cw.pack->invite[o->actor].speaker>=CW_NODES ||
            cw.bag.due[o->game] || cw_offer_index(o->game)!=i ||
            cdb3_find_id(cw_string(cw.pack->games[o->game]))<0) cw_drop_offer(i);
    }
    cw_dispatch_offers();
}
