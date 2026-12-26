/* Inventory and save reconciliation must use the exact same shop catalog. */
static const uint8_t *cw_stock_list(int room,int *length) {
    static const uint8_t shelf_mega[6]   = {21, 1, 15, 11, 20, 10};
    static const uint8_t shelf_rpg[6]    = {9, 16, 19, 17, 13, 18};
    static const uint8_t shelf_arcade[6] = {14, 22, 8, 23, 1, 10};
    static const uint8_t shelf_csu[8]    = {3, 7, 6, 0, 2, 5, 12, 4};
    const uint8_t *list = cw.pack->rental.games;
    int len = cw.pack->rental.count;
    if (room == 48) { list = shelf_mega; len = 6; }
    else if (room == 26) { list = shelf_rpg; len = 6; }
    else if (room == 25) { list = shelf_arcade; len = 6; }
    else if (room == 82) { list = shelf_csu; len = 8; }
    else if (room!=cw.pack->rental.owner) len=0;
    *length=len;
    return list;
}

static int cw_store_has(int room,int game) {
    int len;
    const uint8_t *list=cw_stock_list(room,&len);
    for (int i=0;i<len;i++) if (list[i]==game) return 1;
    return 0;
}

/* One copy at each specialty counter circulates among local customers.
 * Re-evaluate by shift, including after time skips. Never hide a reserved copy. */
static int cw_local_loan(int room,int game) {
    if (room==cw.pack->rental.owner || cw.bag.due[game] || cw_offer_index(game)>=0) return 0;
    int len;
    const uint8_t *list=cw_stock_list(room,&len);
    return len>1 && list[(cw.day*3u+cw.minute/480u+(unsigned)room)%len]==game;
}
