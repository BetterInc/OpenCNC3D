/* oc3d_selftest_mp.cpp -- part of the program in opencnc3d.cpp.
 *  The multiplayer screen's own tests (--mpaddr, --mpsort, --mpping, --mpclick).
 *  Each one runs in place of the menu and answers the exit code. */
#include "oc3d_internal.h"

namespace oc3d {

int selftest_mp_addr(SDL_Window* win, SDL_GLContext ctx, DMS& menu)
{
    MP_State mp;
    int fails = 0, checks = 0;
    char host[MP_ADDR_MAX];
    unsigned short port;
    int i;
    /* Every case is one line: what was asked, what came back, and whether that is the
       answer. A gate greps for the failures rather than counting the passes, so a case
       that stops running is a case that stops being asserted -- which is why the total
       is printed too. */
    #define MPA_OK(cond, what) do { checks++; \
        if (!(cond)) { fails++; printf("MPADDR|FAIL|%s\n", (what)); } \
        else printf("MPADDR|ok|%s\n", (what)); } while (0)

    /* ---- the grammar ---- */
    struct { const char* in; int ok; const char* host; unsigned port; } P[] = {
        { "192.168.1.9",        1, "192.168.1.9", 17421 },
        { "192.168.1.9:17435",  1, "192.168.1.9", 17435 },
        { "host.example.com",   1, "host.example.com", 17421 },
        { "a.b.c:1",            1, "a.b.c", 1 },
        { "a.b.c:65535",        1, "a.b.c", 65535 },
        { "  spaced.host  ",    1, "spaced.host", 17421 },
        { "",                   0, "", 0 },     /* nothing typed          */
        { "host:",              0, "", 0 },     /* half-typed port        */
        { "host:0",             0, "", 0 },     /* not a port             */
        { "host:65536",         0, "", 0 },     /* past the top           */
        { "host:12x",           0, "", 0 },     /* trailing rubbish       */
        { ":17421",             0, "", 0 },     /* no host                */
        { "::1",                0, "", 0 },     /* IPv6: refused by name  */
    };
    for (i = 0; i < (int)(sizeof P / sizeof P[0]); i++) {
        char label[160];
        int got;
        port = NM_PORT_DEFAULT;
        host[0] = '\0';
        got = dms_parse_hostport(P[i].in, host, sizeof host, &port);
        snprintf(label, sizeof label, "parse '%s' -> %s host='%s' port=%u",
                 P[i].in, got ? "yes" : "no", host, (unsigned)port);
        MPA_OK(got == P[i].ok
               && (!got || (!strcmp(host, P[i].host) && port == P[i].port)), label);
    }

    /* ---- the two grammars, and that they never meet ---- */
    {
        struct { const char* in; int kind; } T[] = {
            { "192.168.1.9",       DMS_ADDR_HOST },
            { "host.example.com",  DMS_ADDR_HOST },
            { "a.b.c:17435",       DMS_ADDR_HOST },
            { "#K7M-3QX",          DMS_ADDR_ROOM },
            { "#k7m3qx",           DMS_ADDR_ROOM },
            { "  #K7M-3QX",        DMS_ADDR_ROOM },
            { "K7M3QX",            DMS_ADDR_HOST },  /* no sigil: a hostname, and it
                                                        must NEVER reach rc_decode */
            { "#K7M-3Q",           DMS_ADDR_NONE },
            { "#",                 DMS_ADDR_NONE },
            { "",                  DMS_ADDR_NONE },
            { "host:0",            DMS_ADDR_NONE }
        };
        for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
            char label[160];
            unsigned long room = 0ul;
            int got;
            port = NM_PORT_DEFAULT;
            host[0] = '\0';
            got = dms_parse_target(T[i].in, host, sizeof host, &port, &room);
            snprintf(label, sizeof label, "'%s' is %s", T[i].in,
                     got == DMS_ADDR_ROOM ? "a room code"
                   : got == DMS_ADDR_HOST ? "an address" : "neither");
            MPA_OK(got == T[i].kind, label);
        }
        /* The sigil is the whole distinction, so prove the two never cross: a code
           yields a room id and no host, an address yields a host and no room id. */
        {
            unsigned long room = 0ul;
            host[0] = '\0';
            MPA_OK(dms_parse_target("#K7M-3QX", host, sizeof host, &port, &room)
                   == DMS_ADDR_ROOM && room != 0ul && host[0] == '\0',
                   "a room code yields an id and never a hostname");
            room = 0ul;
            MPA_OK(dms_parse_target("K7M3QX", host, sizeof host, &port, &room)
                   == DMS_ADDR_HOST && room == 0ul && !strcmp(host, "K7M3QX"),
                   "and the same six letters without a sigil are a hostname");
        }
    }

    /* ---- the screen ---- */
    mp_init(&mp);
    mp.tab = MP_TAB_JOIN;
    mp.net = MP_NET_LAN;
    MPA_OK(!mp_item_visible(&mp, MP_I_ADDR),
           "the address field is not on the LAN sub-tab");
    mp.net = MP_NET_INTERNET;
    MPA_OK(mp_item_visible(&mp, MP_I_ADDR),
           "the address field IS on the INTERNET sub-tab");
    MPA_OK(mp_item_disabled(&mp, MP_I_JOIN),
           "JOIN is refused with no row and nothing typed");

    /* Type, correct a typo, and read it back: the backspace chain used to know about
       fewer fields than the typing chain did. */
    mp.focus = MP_I_ADDR;
    mp_text(&mp, '1'); mp_text(&mp, '2'); mp_text(&mp, '7'); mp_text(&mp, 'X');
    mp_key(&mp, MP_K_BACK);
    mp_text(&mp, '.'); mp_text(&mp, '0'); mp_text(&mp, '.'); mp_text(&mp, '0');
    mp_text(&mp, '.'); mp_text(&mp, '1');
    MPA_OK(!strcmp(mp.addr, "127.0.0.1"), "typing and backspace reach the address");

    MPA_OK(!mp_item_disabled(&mp, MP_I_JOIN),
           "JOIN goes live once an address is typed, with no row selected");
    MPA_OK(!mp_item_disabled(&mp, MP_I_PASS),
           "the passcode is offered on a typed join, which cannot show a padlock");

    /* An INTERNET game may be OPEN. PRIVATE GAME is left where the player put it: a
       game meant to be found by strangers is the ordinary case for a public list, and
       the passcode is for the other one. This briefly worked the other way -- the box
       forced PRIVATE on and held it there -- which is right only in a world where a
       room code is the sole way in, and wrong the moment games are listed. */
    {
        MP_State h;
        int x, y, w, h2;
        mp_init(&h);
        h.tab = MP_TAB_HOST;
        MPA_OK(h.relay_game == 0, "a new room is not relayed");
        if (mp_item_rect(&h, MP_I_RELAY, &x, &y, &w, &h2)) {
            mp_press(&h, x + 1, y + 1);
            MPA_OK(h.relay_game == 1, "ticking INTERNET GAME arms a relayed room");
            MPA_OK(h.private_game == 0,
                   "and does NOT force PRIVATE on: a public game may be open");
            MPA_OK(!mp_item_disabled(&h, MP_I_PRIVATE),
                   "and PRIVATE GAME stays the player's own choice");
        } else {
            MPA_OK(0, "the INTERNET GAME box has no rectangle");
        }
    }

    /* ---- LIST PUBLICLY, and that an address is never published by inheritance ---- */
    {
        MP_State h;
        int x, y, w, h2;
        mp_init(&h);
        h.tab = MP_TAB_HOST;
        MPA_OK(h.list_game == 0, "a new room is not on the public list");
        MPA_OK(mp_item_visible(&h, MP_I_PUBLIC),
               "LIST PUBLICLY is offered on a room that is not relayed");
        if (mp_item_rect(&h, MP_I_PUBLIC, &x, &y, &w, &h2)) {
            mp_press(&h, x + 1, y + 1);
            MPA_OK(h.list_game == 1, "and ticking it asks for the room to be listed");
        } else {
            MPA_OK(0, "the LIST PUBLICLY box has no rectangle");
        }
        /* THE ROW UNDER THE ROWS: the box sits below the relay box and must not
           overlap it, which is the one thing arithmetic answers exactly. */
        {
            int rx, ry, rw, rh, px, py, pw, ph;
            if (mp_item_rect(&h, MP_I_RELAY, &rx, &ry, &rw, &rh)
                && mp_item_rect(&h, MP_I_PUBLIC, &px, &py, &pw, &ph)) {
                MPA_OK(py >= ry + rh,
                       "and it begins below the INTERNET GAME box rather than on it");
            } else {
                MPA_OK(0, "one of the two checkboxes has no rectangle");
            }
        }
        /* Ticking the relay hides this box, so a tick left in it would be a decision
           about a different kind of room that the player can no longer see or undo. */
        if (mp_item_rect(&h, MP_I_RELAY, &x, &y, &w, &h2)) {
            mp_press(&h, x + 1, y + 1);
            MPA_OK(h.relay_game == 1 && h.list_game == 0,
                   "ticking INTERNET GAME drops a tick left in LIST PUBLICLY");
            MPA_OK(!mp_item_visible(&h, MP_I_PUBLIC),
                   "and takes the box off the screen, because a relayed room is "
                   "listed as a code anyway");
        } else {
            MPA_OK(0, "the INTERNET GAME box has no rectangle on the second pass");
        }
    }

    /* The handle prompt is the field the backspace chain used to miss entirely. */
    mp.focus = MP_I_HANDLE;
    mp_text(&mp, 'A'); mp_text(&mp, 'B'); mp_key(&mp, MP_K_BACK);
    MPA_OK(!strcmp(mp.handle, "A"), "backspace works in the YOUR NAME prompt");

    /* Tab walks the join tab's two fields; it used to give up on this tab. */
    mp.focus = MP_I_ADDR;
    mp_key(&mp, MP_K_TAB);
    MPA_OK(mp.focus == MP_I_PASS, "TAB walks from the address to the passcode");
    mp_key(&mp, MP_K_TAB);
    MPA_OK(mp.focus == MP_I_ADDR, "and back again");

    /* Switching sub-tabs must drop the stale row, or JOIN acts on a game that is no
       longer drawn. */
    {
        MP_State s2;
        int x, y, w, h;
        mp_init(&s2);
        s2.tab = MP_TAB_JOIN;
        s2.net = MP_NET_LAN;
        s2.rowcount = 1; s2.rowsel = 0;
        s2.rows[0].joinable = 1;
        snprintf(s2.rows[0].key, sizeof s2.rows[0].key, "%s", "192.168.1.9:17421");
        snprintf(s2.selkey, sizeof s2.selkey, "%s", s2.rows[0].key);
        MPA_OK(!mp_item_disabled(&s2, MP_I_JOIN), "a LAN row makes JOIN live");
        if (mp_item_rect(&s2, MP_I_NET_NET, &x, &y, &w, &h)) {
            MPA_OK(mp_press(&s2, x + 1, y + 1) == MP_ACT_REFRESH,
                   "choosing INTERNET asks the shell to empty the list");
            MPA_OK(s2.rowsel == -1, "and drops the selected row itself");
            /* THE KEY GOES TOO. The list holds its selection by key, so a key left
               standing would select the same game again on the first refill of the
               other list, if a game there answered to it. */
            MPA_OK(s2.selkey[0] == '\0', "and the key the selection was held by");
        } else {
            MPA_OK(0, "the INTERNET sub-tab has no rectangle");
        }
    }
    /* THE SIGIL HAS TO HAVE INK. A room code is written "#K7M-3QX" and the '#'
       carries the whole distinction between a code and a hostname -- but no string
       this menu draws has ever contained one, so that glyph in GRAD6FNT is unproven.
       db_print draws a blank for a cell that is not there and says nothing about it,
       so a missing glyph would ship as a code the host reads out with its first
       character invisible. Width alone is not enough: an empty cell can still carry
       an advance. */
    {
        const DB_Font* f6 = db_font(menu.pack, "GRAD6FNT");
        if (!f6) f6 = db_font(menu.pack, "6POINT");
        MPA_OK(f6 != NULL, "the menu font loads");
        if (f6) {
            const int wHash = db_string_width(f6, "#", DB_FONT6_XSPACING);
            const int wRef  = db_string_width(f6, "0", DB_FONT6_XSPACING);
            MPA_OK(wHash > 0, "the room code's '#' has a width");
            MPA_OK(wHash >= wRef - 3 && wHash <= wRef + 3,
                   "and it is about as wide as a digit, so it is a glyph and not a gap");
        }
    }
    printf("MPADDR|done|checks=%d|fails=%d\n", checks, fails);
    fflush(stdout);
    #undef MPA_OK
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return fails ? 1 : 0;
}

/* --mpsort: THE GAME LIST'S ORDER, IDENTITY, FILTERS AND SCROLL, asked of the screen's
   own functions with no network and no second process.

   WHY A CALL AND NOT A PICTURE. The list is sorted, and refilled from the network ten
   times a second, and both of those used to hold the selection by POSITION: a refill
   that brought one more game above the selected one moved the highlight onto a
   different game, and JOIN went with it. Whether the same game is still selected is a
   question about identity, which a screenshot cannot see and a key comparison answers
   exactly. The rows below are built to make a weak order show itself: two names that
   differ only in case, one name on two keys, rows tied on players, a padlocked row
   from another build, and round trips with some not known. */
int selftest_mp_sort(SDL_Window* win, SDL_GLContext ctx, DMS& menu)
{
    int fails = 0, checks = 0;
    int i, j;
    #define MPS_OK(cond, what) do { checks++; \
        if (!(cond)) { fails++; printf("MPSORT|FAIL|%s\n", (what)); } \
        else printf("MPSORT|ok|%s\n", (what)); } while (0)

    struct SortSeed { const char* key; const char* name; const char* map;
                      int now, max, locked, why, relay, ping; };
    static const SortSeed SEED[14] = {
        { "k01", "ALPHA",   "GREEN ACRES",       2, 4, 0, MP_WHY_OK,    1,  40 },
        { "k02", "alpha",   "BLUE LAKES",        3, 4, 0, MP_WHY_OK,    0,  -1 },
        { "k03", "BRAVO",   "MOOSEHEAD BARRENS", 2, 4, 1, MP_WHY_OK,    1,  12 },
        { "k04", "BRAVO",   "RIVER RAID",        5, 8, 0, MP_WHY_OK,    0,  90 },
        { "k05", "CHARLIE", "GREEN ACRES",       2, 4, 0, MP_WHY_OK,    1,  -1 },
        { "k06", "DELTA",   "ALPINE",            1, 2, 0, MP_WHY_OK,    0,  40 },
        { "k07", "ECHO",    "ZEBRA",             7, 8, 0, MP_WHY_OK,    1, 300 },
        { "k08", "foxtrot", "canyon",            4, 6, 1, MP_WHY_OK,    0,  -1 },
        { "k09", "GOLF",    "DESERT",            2, 8, 0, MP_WHY_BUILD, 1,  -1 },
        { "k10", "HOTEL",   "ALPINE",            6, 8, 1, MP_WHY_BUILD, 0,  25 },
        { "k11", "INDIA",   "BAYOU",             4, 4, 0, MP_WHY_FULL,  1,  -1 },
        { "k12", "JULIET",  "GREEN ACRES",       3, 6, 0, MP_WHY_OK,    0,  55 },
        { "k13", "KILO",    "HILLS",             1, 4, 0, MP_WHY_OK,    1,  -1 },
        { "k14", "LIMA",    "MESA",              3, 8, 0, MP_WHY_OK,    0,   5 },
    };
    static const char* const COLNAME[4] = { "GAME", "MAP", "PING", "PLAYERS" };
    static MP_State S;
    int perms[6][14];

    auto ci = [](const char* a, const char* b) -> int {
        for (;; a++, b++) {
            int ca = (unsigned char)*a, cb = (unsigned char)*b;
            if (ca >= 'a' && ca <= 'z') ca -= 'a' - 'A';
            if (cb >= 'a' && cb <= 'z') cb -= 'a' - 'A';
            if (ca != cb) return ca < cb ? -1 : 1;
            if (!ca) return 0;
        }
    };
    auto fill = [](MP_Row* r, const SortSeed& s) {
        memset(r, 0, sizeof *r);
        snprintf(r->key, sizeof r->key, "%s", s.key);
        snprintf(r->name, sizeof r->name, "%s", s.name);
        snprintf(r->map, sizeof r->map, "%s", s.map);
        r->players_now = s.now;
        r->players_max = s.max;
        r->locked = s.locked;
        r->why = s.why;
        r->joinable = (s.why == MP_WHY_OK);
        r->relay = s.relay;
        if (s.ping >= 0) { r->ping_state = MP_PING_MS; r->ping_ms = s.ping; }
    };
    /* The rows in a given arrival order, written at the front the way a refill writes
       them. It starts from mp_init, so it also forgets any selection. */
    auto load = [&](const int* order, int n) {
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        S.net = MP_NET_INTERNET;
        for (int k = 0; k < n; k++) fill(&S.rows[k], SEED[order[k]]);
        S.rowcount = n;
        S.rowhidden = 0;
    };
    auto keyseq = [&]() -> std::string {
        std::string out;
        for (int k = 0; k < S.rowcount; k++) { out += S.rows[k].key; out += ' '; }
        return out;
    };
    auto pos = [&](const char* key) -> int {
        for (int k = 0; k < S.rowcount; k++)
            if (!strcmp(S.rows[k].key, key)) return k;
        return -1;
    };
    /* The pixel a hand would press to reach a row, found through mp_row_at. */
    auto rowPoint = [&](int row, int* px, int* py) -> bool {
        for (int yy = 0; yy < DM_SCREEN_H; yy++)
            for (int xx = 0; xx < DM_SCREEN_W; xx++)
                if (mp_row_at(&S, xx, yy) == row) { *px = xx; *py = yy; return true; }
        return false;
    };
    auto centre = [&](int item, int* px, int* py) -> bool {
        int x, y, w, h;
        if (!mp_item_rect(&S, item, &x, &y, &w, &h)) return false;
        *px = x + w / 2;
        *py = y + h / 2;
        return true;
    };
    auto visible = [&]() -> bool {
        return S.rowsel >= S.rowtop && S.rowsel < S.rowtop + MP_LIST_ROWS_VISIBLE;
    };

    /* SIX ARRIVAL ORDERS: as listed, reversed, rotated by one and by five, the list
       service's own order (relayed rows first, then name as Python compares it), and a
       fixed shuffle. */
    {
        static const int SHUF[14] = { 7, 2, 12, 0, 9, 4, 13, 1, 10, 5, 3, 11, 8, 6 };
        std::vector<int> svc(14);
        for (i = 0; i < 14; i++) {
            perms[0][i] = i;
            perms[1][i] = 13 - i;
            perms[2][i] = (i + 1) % 14;
            perms[3][i] = (i + 5) % 14;
            perms[5][i] = SHUF[i];
            svc[i] = i;
        }
        std::stable_sort(svc.begin(), svc.end(), [](int a, int b) {
            if (SEED[a].relay != SEED[b].relay) return SEED[a].relay > SEED[b].relay;
            return strcmp(SEED[a].name, SEED[b].name) < 0;
        });
        for (i = 0; i < 14; i++) perms[4][i] = svc[i];
    }

    /* ---- 1 and 2: one order whatever order the rows arrived in, joinable first ---- */
    for (int col = 0; col < 4; col++) {
        for (int desc = 0; desc < 2; desc++) {
            std::string ref;
            bool same = true, grouped = true;
            char label[200];
            for (int p = 0; p < 6; p++) {
                bool seenGrey = false;
                load(perms[p], 14);
                S.sortcol = col;
                S.sortdesc = desc;
                mp_view(&S, MP_VIEW_REFILL);
                const std::string got = keyseq();
                if (p == 0) ref = got;
                else if (got != ref) {
                    same = false;
                    printf("MPSORT|why|%s %s|arrival %d gave %s|arrival 0 gave %s\n",
                           COLNAME[col], desc ? "down" : "up", p, got.c_str(), ref.c_str());
                }
                for (j = 0; j < S.rowcount; j++) {
                    if (!S.rows[j].joinable) seenGrey = true;
                    else if (seenGrey) grouped = false;
                }
            }
            snprintf(label, sizeof label, "%s %s: six arrival orders give one order",
                     COLNAME[col], desc ? "descending" : "ascending");
            MPS_OK(same, label);
            snprintf(label, sizeof label, "%s %s: every joinable row comes before every "
                     "row that cannot be joined", COLNAME[col], desc ? "descending" : "ascending");
            MPS_OK(grouped, label);
        }
    }

    /* ---- 3: reversing flips only the sort column ---- */
    {
        int a1, a3, a5;
        load(perms[0], 14);
        S.sortcol = MP_SORT_PLAYERS;
        S.sortdesc = 0;
        mp_view(&S, MP_VIEW_REFILL);
        a1 = pos("k01"); a3 = pos("k03"); a5 = pos("k05");
        S.sortdesc = 1;
        mp_view(&S, MP_VIEW_PLAYER);
        MPS_OK(a1 < a3 && a3 < a5 && pos("k01") < pos("k03") && pos("k03") < pos("k05"),
               "rows tied on PLAYERS stay name A to Z in both directions");
        load(perms[1], 14);
        S.sortcol = MP_SORT_GAME;
        S.sortdesc = 1;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(pos("k03") < pos("k04") && pos("k01") < pos("k02"),
               "one name on two keys, and two names differing only in case, keep key "
               "order while the names run Z to A");
    }

    /* ---- the PING column: unknown last both ways, and what each cell says ---- */
    {
        bool okDir[2] = { true, true };
        for (int desc = 0; desc < 2; desc++) {
            int prev = -1, group = 1;
            bool unknownSeen = false;
            load(perms[5], 14);
            S.sortcol = MP_SORT_PING;
            S.sortdesc = desc;
            mp_view(&S, MP_VIEW_REFILL);
            for (j = 0; j < S.rowcount; j++) {
                const int ms = mp_row_ping_ms(&S.rows[j]);
                if (S.rows[j].joinable != group) {
                    group = S.rows[j].joinable;
                    unknownSeen = false;
                    prev = -1;
                }
                if (ms < 0) { unknownSeen = true; continue; }
                if (unknownSeen) okDir[desc] = false;
                if (prev >= 0 && (desc ? ms > prev : ms < prev)) okDir[desc] = false;
                prev = ms;
            }
        }
        MPS_OK(okDir[0], "PING fastest first puts every unmeasured row after every measured one");
        MPS_OK(okDir[1], "and PING slowest first still puts the unmeasured ones last");
    }
    {
        MP_Row r;
        char t[32];
        memset(&r, 0, sizeof r);
        r.joinable = 1;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(t[0] == '\0' && mp_row_ping_ms(&r) == -1,
               "a row nothing has measured has a blank PING cell and no number to sort by");
        r.ping_state = MP_PING_PROBING;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(!strcmp(t, "...") && mp_row_ping_ms(&r) == -1, "one being measured reads ...");
        r.ping_state = MP_PING_MS; r.ping_ms = 12;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(!strcmp(t, "12 MS") && mp_row_ping_ms(&r) == 12, "a measured one reads 12 MS");
        r.ping_ms = 5000;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(!strcmp(t, "999 MS"), "and a round trip past the cell's three digits reads 999 MS");
        r.ping_state = MP_PING_LOST;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(!strcmp(t, "--") && mp_row_ping_ms(&r) == -1, "one nothing answered reads --");
        /* A LAN ROW'S CELL IS EMPTY, and it is asked with a measured round trip in its
           state fields, so a cell that printed or sorted by that number would show it. */
        r.lan = 1; r.ping_state = MP_PING_MS; r.ping_ms = 12;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(t[0] == '\0' && mp_row_ping_ms(&r) == -1,
               "a LAN row has an empty PING cell and no number to sort by, even carrying one");
        r.lan = 0; r.ping_state = MP_PING_MS; r.ping_ms = 12; r.joinable = 0;
        mp_row_ping_text(&r, t, sizeof t);
        MPS_OK(t[0] == '\0', "and a row this build would be refused from is blank");
    }
    /* THE PING SORT ON THE LAN LIST IS ALL TIES, so it comes out in the order GAME A to Z
       gives. Every row carries a different measured round trip, in an order unrelated to
       the names, so a sort that still read those numbers would not match. */
    {
        auto lanLoad = [&](int col, int desc) -> std::string {
            load(perms[5], 14);
            S.net = MP_NET_LAN;
            for (int k = 0; k < S.rowcount; k++) {
                S.rows[k].lan = 1;
                S.rows[k].relay = 0;
                S.rows[k].ping_state = MP_PING_MS;
                S.rows[k].ping_ms = 10 + (k * 37) % 400;
            }
            S.sortcol = col;
            S.sortdesc = desc;
            mp_view(&S, MP_VIEW_REFILL);
            return keyseq();
        };
        const std::string byName = lanLoad(MP_SORT_GAME, 0);
        const std::string up = lanLoad(MP_SORT_PING, 0);
        const std::string down = lanLoad(MP_SORT_PING, 1);
        if (up != byName || down != byName)
            printf("MPSORT|why|LAN PING|up gave %s|down gave %s|GAME A to Z gave %s\n",
                   up.c_str(), down.c_str(), byName.c_str());
        MPS_OK(up == byName, "on the LAN list PING fastest first leaves every row tied, so the names decide");
        MPS_OK(down == byName, "and PING slowest first gives the same order");
    }

    /* ---- 4: header presses ---- */
    {
        int px, py;
        bool ok;
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.sortcol == MP_SORT_GAME && !S.sortdesc, "a fresh screen sorts by GAME, A to Z");
        if (centre(MP_I_COL_MAP, &px, &py)) {
            mp_press(&S, px, py); mp_release(&S);
            ok = (S.sortcol == MP_SORT_MAP && !S.sortdesc);
            for (j = 1; j < S.rowcount; j++)
                if (S.rows[j].joinable == S.rows[j - 1].joinable
                    && ci(S.rows[j - 1].map, S.rows[j].map) > 0) ok = false;
            MPS_OK(ok, "pressing MAP sorts by map, A to Z");
            mp_press(&S, px, py); mp_release(&S);
            ok = (S.sortcol == MP_SORT_MAP && S.sortdesc);
            for (j = 1; j < S.rowcount; j++)
                if (S.rows[j].joinable == S.rows[j - 1].joinable
                    && ci(S.rows[j - 1].map, S.rows[j].map) < 0) ok = false;
            MPS_OK(ok, "pressing it again runs Z to A");
        } else {
            MPS_OK(0, "MAP has a header cell");
        }
        if (centre(MP_I_COL_PLAYERS, &px, &py)) {
            mp_press(&S, px, py); mp_release(&S);
            ok = (S.sortcol == MP_SORT_PLAYERS && S.sortdesc);
            for (j = 1; j < S.rowcount; j++)
                if (S.rows[j].joinable == S.rows[j - 1].joinable
                    && S.rows[j - 1].players_now < S.rows[j].players_now) ok = false;
            MPS_OK(ok, "pressing PLAYERS sorts most players first");
        } else {
            MPS_OK(0, "PLAYERS has a header cell");
        }
        if (centre(MP_I_COL_PING, &px, &py)) {
            mp_press(&S, px, py); mp_release(&S);
            MPS_OK(S.sortcol == MP_SORT_PING && !S.sortdesc, "pressing PING sorts fastest first");
        } else {
            MPS_OK(0, "PING has a header cell");
        }
        if (centre(MP_I_COL_GAME, &px, &py)) {
            mp_press(&S, px, py); mp_release(&S);
            MPS_OK(S.sortcol == MP_SORT_GAME && !S.sortdesc, "and pressing GAME goes back to A to Z");
        } else {
            MPS_OK(0, "GAME has a header cell");
        }
    }

    /* ---- 5 and 6: the selection follows its game, not its position ---- */
    {
        static MP_Row tmp[MP_MAX_ROWS];
        static const SortSeed NEWROW = { "k00", "AARDVARK", "ALPINE", 1, 4, 0, MP_WHY_OK, 0, -1 };
        char K[MP_KEY_MAX];
        int px = 0, py = 0, n = 0;
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        S.rowtop = 2;
        const bool pressed = rowPoint(5, &px, &py);
        if (pressed) mp_press(&S, px, py);
        snprintf(K, sizeof K, "%s", S.rows[5].key);
        MPS_OK(pressed && S.rowsel == 5 && !strcmp(S.selkey, K),
               "a click on screen line 3 selects that row, by its key");
        for (j = 0; j < 14; j++) tmp[j] = S.rows[13 - j];
        memcpy(S.rows, tmp, sizeof(MP_Row) * 14);
        S.rowcount = 14;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.rowsel >= 0 && !strcmp(S.rows[S.rowsel].key, K) && S.rowsel - S.rowtop == 3,
               "a refill in the opposite order keeps the same game selected, on the same line");
        /* THE CASE A POSITION GETS WRONG: a new game arrives that sorts above it. */
        fill(&tmp[0], NEWROW);
        for (j = 0; j < 14; j++) fill(&tmp[j + 1], SEED[perms[5][j]]);
        memcpy(S.rows, tmp, sizeof(MP_Row) * 15);
        S.rowcount = 15;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.rowsel >= 0 && !strcmp(S.rows[S.rowsel].key, K) && S.rowsel - S.rowtop == 3,
               "a game arriving above it moves it down a row, and the highlight goes with "
               "its game and keeps its screen line");
        for (j = 0; j < 14; j++)
            if (strcmp(SEED[j].key, K)) fill(&tmp[n++], SEED[j]);
        memcpy(S.rows, tmp, sizeof(MP_Row) * (size_t)n);
        S.rowcount = n;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.rowsel == -1 && !strcmp(S.selkey, K),
               "a fetch without that game leaves nothing selected, and remembers which game it was");
        MPS_OK(mp_item_disabled(&S, MP_I_JOIN), "and JOIN is grey while it is gone");
        for (j = 0; j < 14; j++) fill(&S.rows[j], SEED[perms[3][j]]);
        S.rowcount = 14;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.rowsel >= 0 && !strcmp(S.rows[S.rowsel].key, K),
               "and selects it again the moment it is back");
    }

    /* ---- 7: the HIDE boxes ---- */
    {
        int px, py;
        bool noLocked = true, heldLocked = true, allJoinable = true;
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        if (centre(MP_I_HIDE_LOCKED, &px, &py)) mp_press(&S, px, py);
        for (j = 0; j < S.rowcount; j++) if (S.rows[j].locked) noLocked = false;
        for (j = S.rowcount; j < S.rowcount + S.rowhidden; j++) if (!S.rows[j].locked) heldLocked = false;
        MPS_OK(S.hide_locked && S.rowcount == 11 && S.rowhidden == 3 && noLocked && heldLocked,
               "HIDE LOCKED holds back exactly the three locked rows, and counts them");
        S.hide_locked = 0;
        S.hide_grey = 1;
        mp_view(&S, MP_VIEW_PLAYER);
        for (j = 0; j < S.rowcount; j++) if (!S.rows[j].joinable) allJoinable = false;
        MPS_OK(S.rowcount == 11 && S.rowhidden == 3 && allJoinable,
               "HIDE GREYED leaves only rows that can be joined");
        S.hide_locked = 1;
        mp_view(&S, MP_VIEW_PLAYER);
        MPS_OK(S.rowcount == 9 && S.rowhidden == 5,
               "both together count a locked row from another build once");
        S.hide_locked = 0;
        S.hide_grey = 0;
        mp_view(&S, MP_VIEW_PLAYER);
        MPS_OK(S.rowcount == 14 && S.rowhidden == 0, "and with both clear every row is back");
    }

    /* ---- 8: the thumb ---- */
    {
        int bx = 0, by = 0, bw = 0, bh = 0, ty = 0, th = 0;
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        MPS_OK(mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh), "the list has a scroll bar");
        S.rowcount = 14; S.rowtop = 0;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(ty == by && th == bh * 10 / 14,
               "fourteen rows at the top: the thumb starts at the top and is ten fourteenths of the track");
        S.rowtop = 4;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(ty + th == by + bh, "at the last page it ends exactly at the bottom of the track");
        S.rowcount = 32; S.rowtop = 22;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(th == bh * 10 / 32 && ty + th == by + bh,
               "thirty-two rows at the last page: a smaller thumb, still flush with the bottom");
        S.rowcount = 11; S.rowtop = 0;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(ty == by && th == bh * 10 / 11,
               "eleven rows, one more than fit: there is a thumb, ten elevenths of the track");
        S.rowcount = 10; S.rowtop = 0;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(th == 0, "ten rows, every one in view: there is no thumb");
        S.rowcount = 0;
        mp_bar_thumb(&S, &ty, &th);
        MPS_OK(th == 0, "no rows at all: there is no thumb, and nothing divides by zero");
    }

    /* ---- 8b: with nothing to scroll, the track does nothing ----
       Every shown game in view, whether ten of them or none because both HIDE boxes
       emptied the list. A press on the top, the middle and the bottom of the track,
       each one dragged the length of it, must take hold of nothing, scroll nothing and
       move no selection. All three places are pressed because a thumb that filled the
       track would have been under every one of them. */
    {
        int bx = 0, by = 0, bw = 0, bh = 0, ty = 0, th = 0;
        for (int pass = 0; pass < 2; pass++) {
            const bool none = (pass == 1);
            const char* who = none ? "every game hidden, none shown" : "ten games shown, all in view";
            char K[MP_KEY_MAX];
            char what[240];
            load(perms[0], none ? 14 : 10);
            mp_view(&S, MP_VIEW_REFILL);
            mp_key(&S, MP_K_HOME); mp_key(&S, MP_K_DOWN); mp_key(&S, MP_K_DOWN);
            snprintf(K, sizeof K, "%s", S.selkey);
            if (none) {
                for (j = 0; j < S.rowcount; j++) if (S.rows[j].joinable) S.rows[j].locked = 1;
                S.hide_locked = 1;
                S.hide_grey = 1;
                mp_view(&S, MP_VIEW_PLAYER);
            }
            const int sel = S.rowsel, top = S.rowtop, count = S.rowcount;
            mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh);
            mp_bar_thumb(&S, &ty, &th);
            snprintf(what, sizeof what, "%s: there is no thumb", who);
            MPS_OK(count == (none ? 0 : 10) && K[0] && th == 0, what);
            int held = 0, moved = 0;
            const int ys[3] = { by, by + bh / 2, by + bh - 1 };
            for (int q = 0; q < 3; q++) {
                mp_press(&S, bx + 2, ys[q]);
                held |= S.drag;
                if (S.rowtop != top) moved = 1;
                mp_motion(&S, bx + 2, by + bh - 1);
                if (S.rowtop != top) moved = 1;
                mp_motion(&S, bx + 2, by);
                if (S.rowtop != top) moved = 1;
                held |= S.drag;
                mp_release(&S);
            }
            snprintf(what, sizeof what, "%s: a press on the top, middle and bottom of the track, "
                     "each dragged its length, takes hold of nothing, scrolls nothing and selects nothing", who);
            MPS_OK(!held && !moved && S.rowtop == top && S.rowsel == sel && !strcmp(S.selkey, K), what);
        }
        /* A THUMB HELD WHILE A REFILL SHRINKS THE LIST until every game fits is let go by
           the next move, rather than left marked as held over a track with no thumb. */
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh);
        mp_bar_thumb(&S, &ty, &th);
        mp_press(&S, bx + 2, ty + 1);
        const int heldBefore = S.drag;
        S.rowcount = 8;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        mp_motion(&S, bx + 2, by + bh - 1);
        MPS_OK(heldBefore && !S.drag && S.rowtop == 0,
               "a thumb still held when a refill leaves eight games is let go by the next move");
        mp_release(&S);
    }

    /* ---- 9, 10, 11: the track, the drag and the wheel ---- */
    {
        int bx = 0, by = 0, bw = 0, bh = 0, ty = 0, th = 0, t1, t2, t3, t4;
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        S.rowcount = 32;
        mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh);
        mp_press(&S, bx + 2, by + bh - 1); mp_release(&S); t1 = S.rowtop;
        mp_press(&S, bx + 2, by + bh - 1); mp_release(&S); t2 = S.rowtop;
        mp_press(&S, bx + 2, by + bh - 1); mp_release(&S); t3 = S.rowtop;
        mp_press(&S, bx + 2, by);          mp_release(&S); t4 = S.rowtop;
        MPS_OK(t1 == 10 && t2 == 20, "a press on the track below the thumb pages down ten rows");
        MPS_OK(t3 == 22, "and stops at the last page");
        MPS_OK(t4 == 12, "a press above the thumb pages back up ten");
        MPS_OK(S.rowsel == -1 && S.selkey[0] == '\0', "and none of it selected a row");

        S.rowtop = 0;
        mp_bar_thumb(&S, &ty, &th);
        mp_press(&S, bx + 2, ty + 1);
        const int held = S.drag;
        mp_motion(&S, bx + 2, by + bh - 1);
        const int atBottom = S.rowtop;
        mp_motion(&S, bx + 2, by);
        const int atTop = S.rowtop;
        mp_release(&S);
        mp_motion(&S, bx + 2, by + bh - 1);
        MPS_OK(held, "a press on the thumb takes hold of it");
        MPS_OK(atBottom == 22, "dragged to the bottom of the track, the list is at its last page");
        MPS_OK(atTop == 0, "dragged to the top, at its first");
        MPS_OK(S.rowtop == 0 && !S.drag, "and once it is let go, moving the pointer scrolls nothing");

        mp_scroll(&S, 100); t1 = S.rowtop;
        mp_scroll(&S, -100); t2 = S.rowtop;
        MPS_OK(t1 == 22 && t2 == 0, "the wheel runs to the last page and back to the first, and no further");
    }

    /* ---- 12: the keys ---- */
    {
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        mp_key(&S, MP_K_HOME);
        MPS_OK(S.rowsel == 0 && visible() && !strcmp(S.selkey, S.rows[0].key),
               "HOME selects the first row, by key");
        snprintf(S.status, sizeof S.status, "%s", "THIS GAME IS LOCKED: TYPE THE HOST'S PASSCODE.");
        mp_key(&S, MP_K_END);
        MPS_OK(S.rowsel == 13 && S.rowtop == 4 && visible(), "END selects the last row and scrolls to show it");
        MPS_OK(S.status[0] == '\0', "and a key that moves the selection clears a refusal about the last one");
        mp_key(&S, MP_K_HOME);
        mp_key(&S, MP_K_PGDN);
        MPS_OK(S.rowsel == 10 && visible(), "PAGE DOWN moves ten rows and shows the row");
        mp_key(&S, MP_K_PGUP);
        MPS_OK(S.rowsel == 0 && visible(), "PAGE UP moves back ten");
    }

    /* ---- 13: only the rows band selects ---- */
    {
        int px = 0, py = 0, bx = 0, by = 0, bw = 0, bh = 0, hx = 0, hy = 0, hw = 0, hh = 0;
        char K[MP_KEY_MAX];
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        mp_key(&S, MP_K_HOME); mp_key(&S, MP_K_DOWN); mp_key(&S, MP_K_DOWN);
        snprintf(K, sizeof K, "%s", S.selkey);
        rowPoint(2, &px, &py);
        mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh);
        mp_item_rect(&S, MP_I_COL_GAME, &hx, &hy, &hw, &hh);
        mp_press(&S, bx - 2, py); mp_release(&S);
        mp_press(&S, bx - 1, py); mp_release(&S);
        MPS_OK(S.rowsel == 2 && !strcmp(S.selkey, K),
               "a press in the gap between the rows and the bar selects nothing");
        mp_press(&S, bx + 2, py); mp_release(&S);
        MPS_OK(S.rowsel == 2 && !strcmp(S.selkey, K), "a press on the bar, level with a row, selects nothing");
        MPS_OK(mp_row_at(&S, hx + 20, hy + 4) < 0 && mp_row_at(&S, bx + 2, hy + 4) < 0,
               "the header row is not a row");
        mp_press(&S, bx + 2, hy + 4); mp_release(&S);
        MPS_OK(S.rowsel == 2 && !strcmp(S.selkey, K), "a press on the header above the bar selects nothing");
        mp_press(&S, hx + 20, hy + 4); mp_release(&S);
        MPS_OK(!strcmp(S.selkey, K) && S.rowsel >= 0 && !strcmp(S.rows[S.rowsel].key, K),
               "a press on a header re-sorts, and the same game stays selected");
    }

    /* ---- 14: keys, LAN and internet ---- */
    {
        static MP_Row tmp[2];
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        S.net = MP_NET_LAN;
        for (j = 0; j < 2; j++) {
            MP_Row* r = &S.rows[j];
            memset(r, 0, sizeof *r);
            snprintf(r->name, sizeof r->name, "%s", "LAN GAME");
            snprintf(r->addr, sizeof r->addr, "192.168.1.%d", 5 + j);
            r->port = 17421;
            r->lan = 1;
            r->joinable = 1;
            mp_row_key(r, NULL);
        }
        S.rowcount = 2;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(strcmp(S.rows[0].key, S.rows[1].key) != 0 && !strcmp(S.rows[1].key, "192.168.1.6:17421"),
               "two LAN games with one name are two keys, by the address each answers on");
        mp_key(&S, MP_K_END);
        tmp[0] = S.rows[1];
        tmp[1] = S.rows[0];
        memcpy(S.rows, tmp, sizeof tmp);
        S.rowcount = 2;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        MPS_OK(S.rowsel >= 0 && !strcmp(S.rows[S.rowsel].addr, "192.168.1.6"),
               "and the one selected stays selected when they arrive the other way round");
        {
            MP_Row r;
            memset(&r, 0, sizeof r);
            snprintf(r.room, sizeof r.room, "%s", "#850-RZ2");
            snprintf(r.addr, sizeof r.addr, "%s", "81.2.69.160");
            r.port = 17421;
            r.relay = 1;
            mp_row_key(&r, "0123456789abcdef0123456789abcdef");
            MPS_OK(!strcmp(r.key, "0123456789abcdef0123456789abcdef"),
                   "an internet row is keyed by the list's own id when it has one");
            mp_row_key(&r, NULL);
            MPS_OK(!strcmp(r.key, "#850-RZ2"), "a relayed row without one, by its room code");
            r.relay = 0;
            mp_row_key(&r, "");
            MPS_OK(!strcmp(r.key, "81.2.69.160:17421"), "a direct row without one, by address and port");
        }
    }

    /* ---- 15: the status line's sentences ---- */
    {
        char t[128], label[200];
        int px = 0, py = 0;
        auto say = [&](const char* want, const char* what) {
            mp_status_line(&S, t, sizeof t);
            snprintf(label, sizeof label, "status, %s: \"%s\"", what, t);
            MPS_OK(!strcmp(t, want), label);
        };
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        S.net = MP_NET_INTERNET;
        S.rowcount = 1;
        S.rowsel = 0;
        MP_Row* r = &S.rows[0];
        memset(r, 0, sizeof *r);
        r->players_now = 2; r->players_max = 4;
        r->why = MP_WHY_BUILD; r->joinable = 0;
        say("ANOTHER BUILD HOSTS THIS GAME.", "another build");
        r->why = MP_WHY_FULL; r->players_now = 4;
        say("FULL: 4 OF 4 PLAYERS.", "full");
        r->why = MP_WHY_OK; r->joinable = 1; r->players_now = 2; r->locked = 1;
        say("LOCKED: TYPE THE HOST'S 4 DIGIT PASSCODE.", "locked");
        r->locked = 0; r->relay = 1;
        snprintf(r->room, sizeof r->room, "%s", "#850-RZ2");
        say("RELAYED. ROOM #850-RZ2. NO PORTS NEEDED.", "relayed");
        r->relay = 0;
        snprintf(r->addr, sizeof r->addr, "%s", "255.255.255.255");
        r->port = 65535;
        say("DIRECT TO 255.255.255.255:65535.", "direct");
        r->lan = 1;
        snprintf(r->addr, sizeof r->addr, "%s", "192.168.100.200");
        say("ON THIS NETWORK, 192.168.100.200.", "LAN");
        S.rowsel = -1; S.rowhidden = 3;
        say("3 GAMES HIDDEN.", "three held back and nothing selected");
        S.rowhidden = 1;
        say("1 GAME HIDDEN.", "one held back");
        S.rowhidden = 0;
        say("", "nothing selected and nothing held back");
        S.focus = MP_I_ADDR;
        say("OR TYPE A CODE. #K7M-3QX NEEDS NO PORTS.", "the ROOM CODE field has the caret");
        S.focus = -1;
        snprintf(S.status, sizeof S.status, "%s", "THIS GAME IS LOCKED: TYPE THE HOST'S PASSCODE.");
        const bool got = rowPoint(0, &px, &py);
        if (got) mp_press(&S, px, py);
        MPS_OK(got && S.rowsel == 0 && S.status[0] == '\0',
               "clicking a row clears a refusal that described the last one");
    }

    /* ---- 16: the YOUR NAME box is modal, and a text field keeps its own keys ----
       While the box is up the list behind it cannot be pressed or keyed: either would
       change which game the box's OK joins while the box hides the list. And with the
       caret in a field, HOME and END belong to the field. */
    {
        int px = 0, py = 0, jx = 0, jy = 0, ax = 0, ay = 0, ox = 0, oy = 0, act;
        char K[MP_KEY_MAX];
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        mp_key(&S, MP_K_HOME); mp_key(&S, MP_K_DOWN); mp_key(&S, MP_K_DOWN);
        snprintf(K, sizeof K, "%s", S.selkey);
        /* Found before the box opens: while it is up, mp_row_at answers no row at all. */
        const bool havePoint = rowPoint(6, &px, &py);
        const bool haveJoin = centre(MP_I_JOIN, &jx, &jy);
        act = haveJoin ? mp_press(&S, jx, jy) : -1;
        mp_release(&S);
        MPS_OK(act == MP_ACT_NONE && S.prompt == MP_ACT_JOIN && S.focus == MP_I_HANDLE,
               "JOIN with no name opens the YOUR NAME box in front of the selected game");
        if (havePoint) { mp_press(&S, px, py); mp_release(&S); }
        MPS_OK(havePoint && S.rowsel == 2 && !strcmp(S.selkey, K) && S.prompt == MP_ACT_JOIN,
               "a press on a row behind the box selects nothing");
        mp_key(&S, MP_K_END); mp_key(&S, MP_K_PGDN); mp_key(&S, MP_K_HOME);
        mp_key(&S, MP_K_PGUP); mp_key(&S, MP_K_UP); mp_key(&S, MP_K_DOWN);
        MPS_OK(S.rowsel == 2 && !strcmp(S.selkey, K) && S.rowtop == 0,
               "and END, PAGE DOWN, HOME, PAGE UP, UP and DOWN behind the box move nothing");
        /* The press behind the box landed on nothing, which takes the caret out of the
           field as any such press does; the player clicks back into it. */
        {
            int fx = 0, fy = 0;
            if (centre(MP_I_HANDLE, &fx, &fy)) { mp_press(&S, fx, fy); mp_release(&S); }
        }
        mp_text(&S, 'Z');
        act = mp_key(&S, MP_K_ENTER);
        MPS_OK(act == MP_ACT_JOIN && S.prompt == 0 && !strcmp(S.handle, "Z") && S.rowsel == 2,
               "Enter in the box is its OK: the name is taken and JOIN goes ahead, for the same game");

        /* THE GAME LEAVES THE LIST WHILE THE BOX IS UP. */
        S.handle[0] = '\0';
        mp_press(&S, jx, jy); mp_release(&S);
        const int reopened = S.prompt;
        {
            static MP_Row keep[MP_MAX_ROWS];
            int n = 0;
            for (j = 0; j < S.rowcount + S.rowhidden; j++)
                if (strcmp(S.rows[j].key, K)) keep[n++] = S.rows[j];
            memcpy(S.rows, keep, sizeof(MP_Row) * (size_t)n);
            S.rowcount = n;
            S.rowhidden = 0;
            mp_view(&S, MP_VIEW_REFILL);
        }
        mp_text(&S, 'Y');
        const bool haveOk = centre(MP_I_HANDLE_OK, &ox, &oy);
        act = haveOk ? mp_press(&S, ox, oy) : -1;
        mp_release(&S);
        MPS_OK(reopened == MP_ACT_JOIN && act == MP_ACT_NONE && S.prompt == 0
               && !strcmp(S.handle, "Y") && S.rowsel == -1,
               "if that game leaves the list while the box is up, OK keeps the name and joins nothing");

        /* A TYPED CODE WAS JOIN'S DESTINATION, AND THE SELECTED GAME COMES BACK. */
        S.handle[0] = '\0';
        snprintf(S.addr, sizeof S.addr, "%s", "#K7M-3QX");
        mp_press(&S, jx, jy); mp_release(&S);
        const int typedPrompt = S.prompt;
        for (j = 0; j < 14; j++) fill(&S.rows[j], SEED[perms[1][j]]);
        S.rowcount = 14;
        S.rowhidden = 0;
        mp_view(&S, MP_VIEW_REFILL);
        mp_text(&S, 'X');
        act = mp_key(&S, MP_K_ENTER);
        MPS_OK(typedPrompt == MP_ACT_JOIN && S.rowsel >= 0 && act == MP_ACT_NONE && S.prompt == 0,
               "and if a typed code was JOIN's destination and the selected game comes back under "
               "the box, OK joins nothing either");

        /* ESC. */
        S.addr[0] = '\0';
        S.handle[0] = '\0';
        mp_press(&S, jx, jy); mp_release(&S);
        const int escOpened = S.prompt;
        mp_text(&S, 'Q');
        act = mp_key(&S, MP_K_ESC);
        MPS_OK(escOpened == MP_ACT_JOIN && act == MP_ACT_NONE && S.prompt == 0
               && S.handle[0] == '\0' && S.focus == -1,
               "ESC shuts the box and forgets the name nobody confirmed, without leaving the screen");
        MPS_OK(mp_key(&S, MP_K_ESC) == MP_ACT_CANCEL, "and a second ESC leaves");
        snprintf(S.handle, sizeof S.handle, "%s", "A");
        mp_prompt_close(&S);
        MPS_OK(!strcmp(S.handle, "A"), "shutting a box that is not open leaves the name alone");

        /* THE CARET IN ROOM CODE. */
        load(perms[0], 14);
        mp_view(&S, MP_VIEW_REFILL);
        const bool haveAddr = centre(MP_I_ADDR, &ax, &ay);
        if (haveAddr) { mp_press(&S, ax, ay); mp_release(&S); }
        mp_text(&S, '#');
        mp_key(&S, MP_K_HOME); mp_key(&S, MP_K_END); mp_key(&S, MP_K_PGDN);
        mp_key(&S, MP_K_PGUP); mp_key(&S, MP_K_DOWN); mp_key(&S, MP_K_UP);
        MPS_OK(haveAddr && S.focus == MP_I_ADDR && S.rowsel == -1 && S.selkey[0] == '\0'
               && !strcmp(S.addr, "#"),
               "with the caret in ROOM CODE, HOME, END and the page and arrow keys select no game");
        mp_key(&S, MP_K_ESC);
        mp_key(&S, MP_K_HOME);
        MPS_OK(S.focus == -1 && S.rowsel == 0, "ESC takes the caret out, and HOME then selects the first game");
    }

    /* ---- 17: a held thumb whose release never arrived scrolls nothing ---- */
    {
        int bx = 0, by = 0, bw = 0, bh = 0, ty = 0, th = 0, hx = 0, hy = 0;
        mp_init(&S);
        S.tab = MP_TAB_JOIN;
        S.rowcount = 32;
        mp_item_rect(&S, MP_I_LIST_BAR, &bx, &by, &bw, &bh);
        mp_bar_thumb(&S, &ty, &th);
        mp_press(&S, bx + 2, ty + 1);
        const int held = S.drag;
        const bool haveHost = centre(MP_I_TAB_HOST, &hx, &hy);
        if (haveHost) mp_press(&S, hx, hy);          /* no release in between */
        mp_motion(&S, bx + 2, by + bh - 1);
        MPS_OK(held && haveHost && S.tab == MP_TAB_HOST && !S.drag && S.rowtop == 0,
               "a thumb still held when HOST GAME is pressed is let go, and moving the pointer scrolls nothing");
        S.tab = MP_TAB_JOIN;
        mp_press(&S, bx + 2, ty + 1);
        const int held2 = S.drag;
        S.tab = MP_TAB_HOST;                          /* its list went off screen, button down */
        mp_motion(&S, bx + 2, by + bh - 1);
        MPS_OK(held2 && !S.drag && S.rowtop == 0,
               "one still marked held once its list is off screen is let go by the first move, not followed");
        S.tab = MP_TAB_JOIN;
        mp_press(&S, bx + 2, ty + 1);
        const int held3 = S.drag;
        S.prompt = MP_ACT_HOST;
        mp_motion(&S, bx + 2, by + bh - 1);
        MPS_OK(held3 && !S.drag && S.rowtop == 0, "nor does a thumb behind the YOUR NAME box follow the pointer");
        S.prompt = 0;
    }

    /* ---- 18: what a settings write holds while the YOUR NAME box is open ---- */
    {
        MP_Prefs saved, out;
        mp_init(&S);
        memset(&saved, 0, sizeof saved);
        snprintf(saved.handle, sizeof saved.handle, "%s", "ACE");
        S.sortcol = MP_SORT_PLAYERS;
        S.sortdesc = 1;
        S.hide_grey = 1;
        S.prompt = MP_ACT_JOIN;
        snprintf(S.handle, sizeof S.handle, "%s", "AC");
        mp_prefs_to_save(&S, &saved, &out);
        MPS_OK(out.sortcol == MP_SORT_PLAYERS && out.sortdesc == 1 && out.hide_grey == 1
               && !strcmp(out.handle, "ACE"),
               "with the YOUR NAME box open, a settings write takes the sort and the HIDE box but not the half typed name");
        S.prompt = 0;
        mp_prefs_to_save(&S, &saved, &out);
        MPS_OK(!strcmp(out.handle, "AC"), "and once the box is shut, the name as it stands");
    }

    printf("MPSORT|done|checks=%d|fails=%d\n", checks, fails);
    fflush(stdout);
    #undef MPS_OK
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return fails ? 1 : 0;
}

/* --mpprefsread PATH: READ THE SETTINGS FILE THE WAY A PLAYER'S LAUNCH DOES, through the
   same call, into a screen straight out of mp_init, and say what came back. Nothing is
   written. A separate process from whatever wrote the file, which is what makes it a
   relaunch rather than a round trip through memory. */
int selftest_mp_prefs_read(SDL_Window* win, SDL_GLContext ctx, DMS& menu)
{
    static MP_State mp;
    static const char* const WORD[4] = { "game", "map", "ping", "players" };
    MP_Prefs p;
    FILE* f = fopen(g_mpPrefsRead, "r");
    const int had = (f != NULL);
    if (f) fclose(f);
    mp_init(&mp);
    dms_mp_remember(g_mpPrefsRead, &mp);
    mp_prefs_get(&mp, &p);
    printf("MPPREFS|file=%d|sort=%s|order=%s|hide_locked=%d|hide_greyed=%d|handle=%s\n",
           had, WORD[(p.sortcol >= 0 && p.sortcol < 4) ? p.sortcol : 0],
           p.sortdesc ? "down" : "up", p.hide_locked, p.hide_grey, p.handle);
    fflush(stdout);
    dms_mp_remember(NULL, NULL);
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

/* --mpsortclick: THE SAME LIST, PRESSED, through the real dms_multiplayer loop against a
   game list on this machine that the caller has seeded with fourteen games. --mpsort
   proves the rules; this proves they are the rules the screen runs, with the network's
   own refill landing between the presses.

   WHAT THE CALLER SEEDS, and the harness checks rather than assumes: fourteen rows,
   three of them locked, two from another build (abi other than the one passed below)
   and one full, arranged so that fewest-players-first ends on a locked row from
   another build. The expected orders are worked out here from the list itself, by the
   rule written out a second time, so the screen is compared with an independent
   statement of it rather than with its own output.

   A SNAPSHOT STEP between presses hands the state back mid-visit, so each press is
   judged before the next one changes things. With --mpprefs, the visits also prove that
   a visit that changes nothing writes no settings file and one that does writes it. */
int selftest_mp_sort_click(SDL_Window* win, SDL_GLContext ctx, DMS& menu)
{
    static MP_State mp;
    static MP_State snap[16];
    static int took[16];
    /* The third visit's settings file, and what it held at each snapshot. */
    static std::string p2;
    static int p2Had[16];
    static MP_Prefs p2Seen[16];
    int fails = 0, checks = 0, r, i;
    /* NONZERO, so the build check is live: the seed's two rows from another build
       must be grey. */
    const unsigned abi = 0x5EED0001u;
    #define MPK_OK(cond, what) do { checks++; \
        if (!(cond)) { fails++; printf("MPSORTCLICK|FAIL|%s\n", (what)); } \
        else printf("MPSORTCLICK|ok|%s\n", (what)); } while (0)

    if (strncmp(mb_url(), "http://127.0.0.1", 16) != 0
        && strncmp(mb_url(), "http://localhost", 16) != 0) {
        fprintf(stderr, "MPSORTCLICK|FAIL|--mpsortclick needs --mplist pointing at a "
                        "game list on this machine, and was given %s\n", mb_url());
        dms_close(&menu);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    /* The seed's relayed rows are asked how far away they are through a relay; see
       --mpclick for why that relay is a closed port on this machine here. */
    nm_probe_set_relay("127.0.0.1", 9);

    MB_Row seed[MB_MAX_ROWS];
    int nseed;
    mb_forget();
    mb_refresh();
    for (i = 0; i < 300 && mb_phase() != MB_READY && mb_phase() != MB_FAILED; i++)
        SDL_Delay(50);
    nseed = mb_rows(seed, MB_MAX_ROWS);
    mb_forget();
    MPK_OK(nseed == 14, "the fourteen seeded games are on the list before the screen opens");

    struct Ref { std::string key, name, map; int now, max, joinable, locked; };
    std::vector<Ref> ref;
    int locked = 0, grey = 0, ids = 0;
    for (i = 0; i < nseed; i++) {
        Ref x;
        x.key = seed[i].id;
        x.name = seed[i].name;
        x.map = seed[i].map[0] ? seed[i].map : seed[i].scenario;
        x.now = seed[i].players_now;
        x.max = seed[i].players_max;
        x.joinable = !(seed[i].abi != 0 && seed[i].abi != abi) && x.now < x.max;
        x.locked = seed[i].locked;
        locked += x.locked;
        grey += !x.joinable;
        ids += (strlen(seed[i].id) == 32);
        ref.push_back(x);
    }
    MPK_OK(locked == 3 && grey == 3 && ids == nseed,
           "and the seed is the one this run needs: three locked, three grey, every row with an id");
    auto ci = [](const std::string& a, const std::string& b) -> int {
        size_t k;
        for (k = 0;; k++) {
            int ca = k < a.size() ? (unsigned char)a[k] : 0;
            int cb = k < b.size() ? (unsigned char)b[k] : 0;
            if (ca >= 'a' && ca <= 'z') ca -= 'a' - 'A';
            if (cb >= 'a' && cb <= 'z') cb -= 'a' - 'A';
            if (ca != cb) return ca < cb ? -1 : 1;
            if (!ca) return 0;
        }
    };
    auto expect = [&](int col, int desc) -> std::vector<std::string> {
        std::vector<Ref> v = ref;
        std::sort(v.begin(), v.end(), [&](const Ref& a, const Ref& b) {
            int d = 0;
            if (a.joinable != b.joinable) return a.joinable > b.joinable;
            if (col == MP_SORT_MAP) d = ci(a.map, b.map);
            else if (col == MP_SORT_PLAYERS)
                d = (a.now != b.now) ? (a.now < b.now ? -1 : 1)
                  : (a.max != b.max) ? (a.max < b.max ? -1 : 1) : 0;
            else d = ci(a.name, b.name);
            if (desc) d = -d;
            if (d) return d < 0;
            d = ci(a.name, b.name);
            if (d) return d < 0;
            return a.key < b.key;
        });
        std::vector<std::string> out;
        for (size_t k = 0; k < v.size(); k++) out.push_back(v[k].key);
        return out;
    };
    auto order = [](const MP_State& s) -> std::vector<std::string> {
        std::vector<std::string> out;
        for (int k = 0; k < s.rowcount; k++) out.push_back(s.rows[k].key);
        return out;
    };
    auto onScreen = [](const MP_State& s) -> bool {
        return s.rowsel >= s.rowtop && s.rowsel < s.rowtop + MP_LIST_ROWS_VISIBLE;
    };

    memset(took, 0, sizeof took);
    dms_mp_snap([](const MP_State* st, int n, void*) {
        if (n >= 0 && n < 16) {
            snap[n] = *st;
            took[n] = 1;
            if (!p2.empty()) {
                memset(&p2Seen[n], 0, sizeof p2Seen[n]);
                p2Had[n] = mp_prefs_read(p2.c_str(), &p2Seen[n]);
            }
        }
    }, NULL);
    dms_mp_autoleave(40000, NULL, NULL);
    mp_init(&mp);
    if (g_mpPrefsPath) dms_mp_remember(g_mpPrefsPath, &mp);

    const std::vector<std::string> byGame = expect(MP_SORT_GAME, 0);

    /* ---- one: JOIN, INTERNET, and the list in its default order ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN,  500, 500, 0, 0,    0 },
            { MP_I_NET_NET,   500, 500, 0, 0,  200 },
            { DMS_MP_SNAP(0),   0,   0, 0, 0, 2500 },
            { 0, 0, 0, SDLK_ESCAPE, 0,         300 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, abi, 0u);
        dms_mp_script(NULL, 0);
        MPK_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the first visit ran");
        MPK_OK(r == DMS_CANCEL, "and ESC left the screen");
        MPK_OK(took[0] && snap[0].rowcount == 14 && snap[0].rowhidden == 0,
               "JOIN, INTERNET: the screen's own poll drew all fourteen games");
        MPK_OK(took[0] && order(snap[0]) == byGame,
               "in the default order, GAME A to Z, as worked out here from the list itself");
        if (g_mpPrefsPath) {
            FILE* pf = fopen(g_mpPrefsPath, "r");
            MPK_OK(pf == NULL, "a visit that changed no setting wrote no settings file");
            if (pf) fclose(pf);
        }
    }

    /* ---- two: select, sort both ways, a refetch, END, the track, both HIDE boxes,
           and the player's name ---- */
    {
        static const DMS_MpStep S[] = {
            { DMS_MP_SNAP(1),     0,   0, 0, 0, 2500 },
            { DMS_MP_ROW(2),      0,   0, 0, 0,  100 },
            { DMS_MP_SNAP(2),     0,   0, 0, 0,  250 },
            { MP_I_COL_PLAYERS, 500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(3),     0,   0, 0, 0,  250 },
            { MP_I_COL_PLAYERS, 500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(4),     0,   0, 0, 0,  250 },
            /* LONGER THAN ONE FETCH INTERVAL, so a real refetch lands in the wait. */
            { DMS_MP_SNAP(5),     0,   0, 0, 0, 4500 },
            { 0, 0, 0, SDLK_END, 0,                100 },
            { DMS_MP_SNAP(6),     0,   0, 0, 0,  250 },
            { MP_I_LIST_BAR,    500,   0, 0, 0,  100 },
            { DMS_MP_SNAP(7),     0,   0, 0, 0,  250 },
            { MP_I_HIDE_LOCKED, 500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(8),     0,   0, 0, 0,  250 },
            { MP_I_HIDE_LOCKED, 500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(9),     0,   0, 0, 0,  250 },
            { MP_I_HIDE_GREY,   500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(10),    0,   0, 0, 0,  250 },
            /* THE NAME, through the first-run YOUR NAME box. HOST with no match set up
               refuses in words and stays on the screen, which is what lets the name be
               typed here without opening a room. */
            { MP_I_TAB_HOST,    500, 500, 0, 0,  100 },
            { MP_I_HOST,        500, 500, 0, 0,  200 },
            { 0, 0, 0, 0, 'A',                     150 },
            { 0, 0, 0, 0, 'C',                      60 },
            { 0, 0, 0, 0, 'E',                      60 },
            { MP_I_HANDLE_OK,   500, 500, 0, 0,  200 },
            { DMS_MP_SNAP(11),    0,   0, 0, 0,  250 },
            { 0, 0, 0, SDLK_ESCAPE, 0,             250 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, abi, 0u);
        dms_mp_script(NULL, 0);
        MPK_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the second visit ran");
        MPK_OK(r == DMS_CANCEL, "and ESC left the screen");

        const std::string K = byGame.size() > 2 ? byGame[2] : std::string();
        MPK_OK(took[1] && snap[1].rowcount == 14, "back on the screen, the fourteen games are there again");
        MPK_OK(took[2] && snap[2].rowsel == 2 && K == snap[2].selkey,
               "clicking row 2 selects that game, by the list's own id");
        MPK_OK(took[3] && order(snap[3]) == expect(MP_SORT_PLAYERS, 1),
               "PLAYERS: most players first, joinable games before the grey ones");
        MPK_OK(took[3] && snap[3].rowsel >= 0 && K == snap[3].rows[snap[3].rowsel].key && onScreen(snap[3]),
               "and the same game is still selected, and on screen");
        MPK_OK(took[4] && order(snap[4]) == expect(MP_SORT_PLAYERS, 0),
               "PLAYERS again: fewest first");
        MPK_OK(took[4] && snap[4].rowsel >= 0 && K == snap[4].rows[snap[4].rowsel].key && onScreen(snap[4]),
               "and still the same game, on screen");
        MPK_OK(took[5] && order(snap[5]) == order(snap[4]) && K == snap[5].selkey
               && snap[5].rowsel >= 0 && K == snap[5].rows[snap[5].rowsel].key,
               "four and a half seconds and a real refetch later, the order and the selection are unchanged");
        MPK_OK(took[6] && snap[6].rowsel == 13 && snap[6].rowtop == 4 && snap[6].rows[13].locked,
               "END selects the last row, a locked one, and scrolls to show it");
        const std::string LK = took[6] ? snap[6].rows[13].key : "";
        MPK_OK(took[7] && snap[7].rowtop == 0 && snap[7].rowsel == 13,
               "a press at the top of the scroll bar pages back to the top and leaves the selection alone");
        {
            bool noneLocked = true;
            for (i = 0; took[8] && i < snap[8].rowcount; i++) if (snap[8].rows[i].locked) noneLocked = false;
            MPK_OK(took[8] && snap[8].rowcount == 11 && snap[8].rowhidden == 3 && noneLocked,
                   "HIDE LOCKED: eleven games shown, three held back, none of them locked");
            MPK_OK(took[8] && snap[8].rowsel == -1 && mp_item_disabled(&snap[8], MP_I_JOIN),
                   "the selected game was one of the three, so nothing is selected and JOIN is grey");
        }
        MPK_OK(took[9] && snap[9].rowcount == 14 && snap[9].rowsel >= 0 && LK == snap[9].rows[snap[9].rowsel].key,
               "HIDE LOCKED again: all fourteen back, and the locked game is selected again");
        {
            bool allJoinable = true;
            for (i = 0; took[10] && i < snap[10].rowcount; i++) if (!snap[10].rows[i].joinable) allJoinable = false;
            MPK_OK(took[10] && snap[10].rowcount == 11 && allJoinable,
                   "HIDE GREYED: only the eleven games this build can join");
        }
        MPK_OK(took[11] && !strcmp(snap[11].handle, "ACE") && snap[11].prompt == 0,
               "the YOUR NAME box took a typed name and OK closed it");
        if (g_mpPrefsPath) {
            MP_Prefs p;
            memset(&p, 0, sizeof p);
            /* Seeded WRONG on purpose, so only the file can make every value right. */
            p.sortcol = MP_SORT_GAME; p.sortdesc = 1; p.hide_locked = 1; p.hide_grey = 0;
            MPK_OK(mp_prefs_read(g_mpPrefsPath, &p),
                   "leaving after changing the sort, a HIDE box and the name wrote the settings file");
            MPK_OK(p.sortcol == MP_SORT_PLAYERS && p.sortdesc == 0 && p.hide_locked == 0
                   && p.hide_grey == 1 && !strcmp(p.handle, "ACE"),
                   "and it holds PLAYERS fewest first, HIDE GREYED ticked, HIDE LOCKED clear and the name ACE");
        }
    }

    /* ---- three: the YOUR NAME box, shut by ESC, and left open when the screen goes ----
       A name typed into the box and never confirmed is not a name: ESC shuts the box
       and drops it, and so does leaving the screen with the box still up, which is the
       way out this visit takes, by the watchdog, so nothing is pressed to leave. The
       settings are remembered in a file of this visit's own, so the first file keeps
       what the relaunch check reads. */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN,    500, 500, 0, 0,    0 },
            { MP_I_HIDE_LOCKED, 500, 500, 0, 0, 1500 },
            { MP_I_TAB_HOST,    500, 500, 0, 0,  150 },
            { MP_I_HOST,        500, 500, 0, 0,  150 },
            { 0, 0, 0, 0, 'Z',                     150 },
            { DMS_MP_SNAP(12),    0,   0, 0, 0,  250 },
            { 0, 0, 0, SDLK_ESCAPE, 0,             150 },
            { DMS_MP_SNAP(13),    0,   0, 0, 0,  250 },
            { MP_I_HOST,        500, 500, 0, 0,  150 },
            { 0, 0, 0, 0, 'Q',                     150 },
            { DMS_MP_SNAP(14),    0,   0, 0, 0,  250 }
        };
        if (g_mpPrefsPath) {
            p2 = std::string(g_mpPrefsPath) + ".prompt";
            remove(p2.c_str());
        }
        mp.handle[0] = '\0';
        if (!p2.empty()) dms_mp_remember(p2.c_str(), &mp);
        dms_mp_autoleave(6000, NULL, NULL);
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, abi, 0u);
        dms_mp_script(NULL, 0);
        MPK_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the third visit ran");
        MPK_OK(r == DMS_CANCEL, "and the watchdog took it off the screen with the box still open");
        MPK_OK(took[12] && snap[12].prompt == MP_ACT_HOST && !strcmp(snap[12].handle, "Z"),
               "HOST with no name opened the YOUR NAME box, and a letter went into it");
        if (!p2.empty())
            MPK_OK(took[12] && p2Had[12] && p2Seen[12].hide_locked == 1 && p2Seen[12].handle[0] == '\0',
                   "the HIDE box ticked before it was written at once, and the letter in the open box was not");
        MPK_OK(took[13] && snap[13].prompt == 0 && snap[13].handle[0] == '\0' && snap[13].focus == -1,
               "ESC shut the box and dropped the letter, and the screen stayed");
        MPK_OK(took[14] && snap[14].prompt == MP_ACT_HOST && !strcmp(snap[14].handle, "Q"),
               "HOST again opened the box again, and another letter went in");
        MPK_OK(mp.prompt == 0 && mp.handle[0] == '\0',
               "leaving the screen with the box open shut it, and kept no name nobody confirmed");
        if (!p2.empty()) {
            MP_Prefs p;
            memset(&p, 0, sizeof p);
            const int had = mp_prefs_read(p2.c_str(), &p);
            MPK_OK(had && p.hide_locked == 1 && p.hide_grey == 1 && p.sortcol == MP_SORT_PLAYERS
                   && p.sortdesc == 0 && p.handle[0] == '\0',
                   "and the settings file holds the sort and both HIDE boxes, and no name");
            remove(p2.c_str());
        }
    }

    dms_mp_snap(NULL, NULL);
    dms_mp_remember(NULL, NULL);
    printf("MPSORTCLICK|done|checks=%d|fails=%d\n", checks, fails);
    fflush(stdout);
    #undef MPK_OK
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return fails ? 1 : 0;
}

/* --mpping: THE PING COLUMN, MEASURED, through the real dms_multiplayer loop.

   WHAT THE CALLER STARTS, and this checks rather than assumes: a game list and a relay
   stand-in on this machine (--mplist, --mprelay); a DIRECT headless room listed at its
   address as "A DIRECT HOST", whose log is --mppingdirect; a RELAYED headless room
   listed by its code as "B RELAYED ROOM", whose log is --mppingrelayed; and eleven
   seeded rows: nine relayed rooms nobody holds ("GONE 1" to "GONE 9"), a direct row on a
   port that only counts what reaches it ("C QUIET DIRECT") and a full relayed room
   ("D FULL ROOM").

   TWO VISITS. The first selects nothing for nine seconds, across two fetches of the
   list: the relayed room reads a number, the rooms nobody holds read "--", the full
   room and both direct rooms stay blank and are never handed to the prober, no more
   than NM_PROBE_RUNNING_MAX rooms are asked at once while the rest wait, and a PING
   sort puts the unknowns last both ways. Between the visits the direct room's own log
   must show no probe at all, and the relayed room's exactly one round. The second visit
   selects the direct room: its log shows nothing up to the moment of the click and one
   round after it, and its cell reads a number. Then REFRESH asks the relayed room again
   and forgets the direct one, which is no longer selected.

   What this cannot see, the caller counts: the registrations the relay saw, and every
   datagram that reached the quiet port. */
int selftest_mp_ping(SDL_Window* win, SDL_GLContext ctx, DMS& menu)
{
    static MP_State mp;
    static MP_State snap[24];
    static int took[24], running[24], queued[24];
    static int directPoll[24], quietPoll[24], fullPoll[24];
    static long directBytes = -1;
    static long directBytes3 = -1;          /* the direct room's log as the third visit began */
    static int directLinesBefore = -1;
    static std::string directKey, relayedRoom, quietKey, fullRoom;
    static std::vector<std::string> goneRooms;
    int fails = 0, checks = 0, r, i;
    #define MPP_OK(cond, what) do { checks++; \
        if (!(cond)) { fails++; printf("MPPING|FAIL|%s\n", (what)); } \
        else printf("MPPING|ok|%s\n", (what)); } while (0)

    const bool localRelay = g_mpRelay && !strcmp(g_mpRelay, "127.0.0.1");
    if ((strncmp(mb_url(), "http://127.0.0.1", 16) != 0
         && strncmp(mb_url(), "http://localhost", 16) != 0)
        || !localRelay || !g_mpPingDirectLog || !g_mpPingRelayedLog) {
        fprintf(stderr, "MPPING|FAIL|--mpping needs --mplist on this machine, --mprelay "
                        "127.0.0.1:PORT, --mppingdirect and --mppingrelayed\n");
        dms_close(&menu);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 2;
    }
    nm_probe_set_relay(g_mpRelay, g_mpRelayPort);

    /* THE NET|probes LINES A ROOM'S LOG HOLDS between two byte offsets (to < 0 is the
       end), and how many probes they say were answered. `size` is where the last whole
       line ends, so an offset taken from it never cuts a line a room is still writing.
       -1 when the log cannot be read. */
    static auto probeLines = [](const char* path, long from, long to, int* answered,
                                long* size) -> int {
        FILE* f = fopen(path, "rb");
        char line[512];
        int lines = 0, ans = 0;
        long start = 0, whole = 0;
        if (answered) *answered = 0;
        if (size) *size = 0;
        if (!f) return -1;
        while (fgets(line, sizeof line, f)) {
            const long end = ftell(f);
            const size_t len = strlen(line);
            if (len > 0 && line[len - 1] == '\n') {
                if (start >= from && (to < 0 || start < to)
                    && !strncmp(line, "NET|probes|", 11)) {
                    const char* a = strstr(line, "answered=");
                    lines++;
                    if (a) ans += atoi(a + 9);
                }
                whole = end;
                start = end;
            }
        }
        fclose(f);
        if (answered) *answered = ans;
        if (size) *size = whole;
        return lines;
    };

    /* ---- the list, before the screen opens: every row this run needs, by name ---- */
    MB_Row got[MB_MAX_ROWS];
    int ngot = 0;
    const unsigned tlist = SDL_GetTicks();
    for (;;) {
        mb_forget();
        mb_refresh();
        for (i = 0; i < 100 && mb_phase() != MB_READY && mb_phase() != MB_FAILED; i++)
            SDL_Delay(50);
        ngot = mb_rows(got, MB_MAX_ROWS);
        directKey.clear(); relayedRoom.clear(); quietKey.clear(); fullRoom.clear();
        goneRooms.clear();
        for (i = 0; i < ngot; i++) {
            const MB_Row& g = got[i];
            char at[96];
            snprintf(at, sizeof at, "%s:%u", g.addr, (unsigned)g.port);
            if (!g.relay && !strcmp(g.name, "A DIRECT HOST")) directKey = at;
            else if (g.relay && !strcmp(g.name, "B RELAYED ROOM")) relayedRoom = g.room;
            else if (!g.relay && !strcmp(g.name, "C QUIET DIRECT")) quietKey = at;
            else if (g.relay && !strcmp(g.name, "D FULL ROOM")) fullRoom = g.room;
            else if (g.relay && !strncmp(g.name, "GONE ", 5)) goneRooms.push_back(g.room);
        }
        if ((!directKey.empty() && !relayedRoom.empty() && !quietKey.empty()
             && !fullRoom.empty() && goneRooms.size() == 9)
            || SDL_GetTicks() - tlist > 30000u)
            break;
        SDL_Delay(500);
    }
    mb_forget();
    printf("MPPING|list|rows=%d|direct=%s|relayed=%s|quiet=%s|full=%s|gone=%d\n", ngot,
           directKey.c_str(), relayedRoom.c_str(), quietKey.c_str(), fullRoom.c_str(),
           (int)goneRooms.size());
    MPP_OK(ngot == 13 && !directKey.empty() && !relayedRoom.empty() && !quietKey.empty()
           && !fullRoom.empty() && goneRooms.size() == 9,
           "the list carries both live rooms and the eleven seeded rows");
    if (fails) {
        printf("MPPING|done|checks=%d|fails=%d\n", checks, fails);
        fflush(stdout);
        dms_close(&menu);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    /* AT EVERY SNAPSHOT the prober itself is asked about the rows, not only the cells:
       a cell can be blank while a probe is on its way, and "never handed to the prober"
       is the claim. Asking is safe; nm_probe_poll starts nothing. */
    memset(took, 0, sizeof took);
    dms_mp_snap([](const MP_State* st, int n, void*) {
        NmProbeResult pr;
        size_t k;
        if (n < 0 || n >= 24) return;
        snap[n] = *st;
        took[n] = 1;
        running[n] = queued[n] = 0;
        for (k = 0; k <= goneRooms.size(); k++) {
            const std::string& room = k < goneRooms.size() ? goneRooms[k] : relayedRoom;
            if (nm_probe_poll(room.c_str(), &pr) == NM_PROBE_PROBING) {
                if (pr.sent > 0) running[n]++;
                else queued[n]++;
            }
        }
        directPoll[n] = nm_probe_poll(directKey.c_str(), NULL);
        quietPoll[n] = nm_probe_poll(quietKey.c_str(), NULL);
        fullPoll[n] = nm_probe_poll(fullRoom.c_str(), NULL);
        /* THE MOMENT BEFORE THE CLICK: what the direct room had logged by then. */
        if (n == 11)
            directLinesBefore = probeLines(g_mpPingDirectLog, 0, -1, NULL, &directBytes);
        if (n == 16)
            probeLines(g_mpPingDirectLog, 0, -1, NULL, &directBytes3);
    }, NULL);
    dms_mp_autoleave(40000, NULL, NULL);
    mp_init(&mp);

    auto rowOf = [](const MP_State& s, const char* name) -> int {
        for (int k = 0; k < s.rowcount + s.rowhidden; k++)
            if (!strcmp(s.rows[k].name, name)) return k;
        return -1;
    };
    auto cellOf = [](const MP_Row& row) -> std::string {
        char b[16];
        mp_row_ping_text(&row, b, (int)sizeof b);
        return b;
    };
    auto measured = [&](const MP_State& s, int k) -> bool {
        char want[16];
        if (k < 0 || s.rows[k].ping_state != MP_PING_MS) return false;
        if (s.rows[k].ping_ms < 0 || s.rows[k].ping_ms > 50) return false;
        snprintf(want, sizeof want, "%d MS", s.rows[k].ping_ms);
        return cellOf(s.rows[k]) == want;
    };
    auto blank = [&](const MP_State& s, int k) -> bool {
        return k >= 0 && s.rows[k].ping_state == MP_PING_UNKNOWN && cellOf(s.rows[k]).empty();
    };
    /* Unknown values last: every row with a number comes before every row without. */
    auto unknownsLast = [](const MP_State& s) -> bool {
        bool seenUnknown = false;
        for (int k = 0; k < s.rowcount; k++) {
            if (!s.rows[k].joinable) continue;
            const bool known = mp_row_ping_ms(&s.rows[k]) >= 0;
            if (known && seenUnknown) return false;
            if (!known) seenUnknown = true;
        }
        return true;
    };
    auto sayRows = [&](const MP_State& s, const char* when) {
        for (int k = 0; k < s.rowcount + s.rowhidden; k++)
            printf("MPPING|row|%s|%d|%s|state=%d|cell=%s\n", when, k, s.rows[k].name,
                   s.rows[k].ping_state, cellOf(s.rows[k]).c_str());
    };

    /* ---- one: nothing selected, for nine seconds ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN,  500, 500, 0, 0,    0 },
            { MP_I_NET_NET,   500, 500, 0, 0,  200 },
            { DMS_MP_SNAP(0),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(1),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(2),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(3),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(4),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(5),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(6),   0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(7),   0,   0, 0, 0,  250 },
            /* LONGER THAN TWO FETCH INTERVALS, so two refetches land in the wait and a
               probe per fetch would show in the relayed room's log. */
            { DMS_MP_SNAP(8),   0,   0, 0, 0, 7000 },
            { MP_I_COL_PING,  500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(9),   0,   0, 0, 0,  250 },
            { MP_I_COL_PING,  500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(10),  0,   0, 0, 0,  250 },
            { 0, 0, 0, SDLK_ESCAPE, 0,         300 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPP_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the first visit ran");
        MPP_OK(r == DMS_CANCEL, "and ESC left the screen");
    }
    {
        const MP_State& s = snap[8];
        const int rel = rowOf(s, "B RELAYED ROOM");
        bool gone = true, directNever = true, quietNever = true, fullNever = true;
        bool bounded = true, sawQueue = false, sawDots = false;
        if (took[8]) sayRows(s, "settled");
        MPP_OK(took[8] && s.rowcount == 13 && s.rowhidden == 0, "the screen drew all thirteen rows");
        MPP_OK(took[8] && measured(s, rel),
               "the relayed room reads a round trip in milliseconds, as \"NN MS\", with nobody selecting it");
        for (size_t k = 0; k < goneRooms.size(); k++) {
            char name[16];
            snprintf(name, sizeof name, "GONE %d", (int)k + 1);
            const int g = rowOf(s, name);
            if (g < 0 || s.rows[g].ping_state != MP_PING_LOST || cellOf(s.rows[g]) != "--") gone = false;
        }
        MPP_OK(took[8] && gone, "all nine relayed rooms nobody holds read \"--\"");
        for (i = 0; i <= 8; i++) {
            if (!took[i]) continue;
            if (directPoll[i] != NM_PROBE_UNKNOWN) directNever = false;
            if (quietPoll[i] != NM_PROBE_UNKNOWN) quietNever = false;
            if (fullPoll[i] != NM_PROBE_UNKNOWN) fullNever = false;
        }
        const int full = rowOf(s, "D FULL ROOM");
        MPP_OK(took[8] && full >= 0 && !s.rows[full].joinable && blank(s, full) && fullNever,
               "the full room is blank and was never handed to the prober");
        MPP_OK(took[8] && blank(s, rowOf(s, "A DIRECT HOST")) && blank(s, rowOf(s, "C QUIET DIRECT")),
               "both direct rooms are blank while neither has been selected");
        MPP_OK(directNever && quietNever,
               "and neither was handed to the prober at any of nine snapshots across nine seconds");
        for (i = 0; i <= 7; i++) {
            if (!took[i]) continue;
            printf("MPPING|queue|snap=%d|running=%d|waiting=%d\n", i, running[i], queued[i]);
            if (running[i] > NM_PROBE_RUNNING_MAX) bounded = false;
            if (running[i] == NM_PROBE_RUNNING_MAX && queued[i] > 0) sawQueue = true;
            for (int k = 0; k < snap[i].rowcount; k++)
                if (cellOf(snap[i].rows[k]) == "...") sawDots = true;
        }
        MPP_OK(bounded, "ten relayed rooms were never asked more than eight at a time");
        MPP_OK(sawQueue, "and while eight were being asked, the others waited their turn");
        MPP_OK(sawDots, "a room being asked, or waiting to be, reads \"...\"");

        const MP_State& up = snap[9];
        const MP_State& down = snap[10];
        MPP_OK(took[9] && up.sortcol == MP_SORT_PING && !up.sortdesc && up.rowcount > 0
               && !strcmp(up.rows[0].name, "B RELAYED ROOM") && unknownsLast(up),
               "PING, fastest first: the measured room leads and every unknown comes after it");
        MPP_OK(took[10] && down.sortcol == MP_SORT_PING && down.sortdesc && down.rowcount > 0
               && !strcmp(down.rows[0].name, "B RELAYED ROOM") && unknownsLast(down),
               "PING, slowest first: the unknowns are still last, not first");
        MPP_OK(took[9] && took[10] && rowOf(up, "A DIRECT HOST") > rowOf(up, "B RELAYED ROOM")
               && rowOf(down, "A DIRECT HOST") > rowOf(down, "B RELAYED ROOM"),
               "and a direct room nobody selected sorts with the unknowns both ways");
    }

    /* ---- between the visits: what the two rooms logged ---- */
    SDL_Delay(1500);
    {
        int ans = 0;
        long sz = 0;
        const int dl = probeLines(g_mpPingDirectLog, 0, -1, &ans, &sz);
        printf("MPPING|between|direct-log|probe-lines=%d|answered=%d|bytes=%ld\n", dl, ans, sz);
        MPP_OK(dl == 0, "the direct room's own log shows no probe at all while nobody selected it");
        const int rl = probeLines(g_mpPingRelayedLog, 0, -1, &ans, &sz);
        printf("MPPING|between|relayed-log|probe-lines=%d|answered=%d\n", rl, ans);
        MPP_OK(rl >= 1 && ans == NM_PROBE_COUNT,
               "the relayed room answered exactly one round of probes in a visit that spanned two fetches of the list");
    }

    /* ---- two: select the direct room, then REFRESH ---- */
    {
        const int di = took[8] ? rowOf(snap[8], "A DIRECT HOST") : -1;
        /* THE SAME ORDER AS THE FIRST VISIT'S NINE SECONDS, GAME A to Z, so the row's
           number is known before the visit and the click is not aimed at a moving list. */
        mp.sortcol = MP_SORT_GAME;
        mp.sortdesc = 0;
        mp.rowtop = 0;
        /* AND FROM THE HOST TAB ON THE LAN, as the first visit began. A screen reopened on
           the internet list asks its relayed rooms on its first frame, and the two presses
           below are each a REFRESH that asks them again, so the relayed room's count would
           depend on how quickly the list came back rather than on the rule. */
        mp.tab = MP_TAB_HOST;
        mp.net = MP_NET_LAN;
        const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN,     500, 500, 0, 0,    0 },
            { MP_I_NET_NET,      500, 500, 0, 0,  200 },
            { DMS_MP_SNAP(11),     0,   0, 0, 0, 2500 },
            { DMS_MP_ROW(di),      0,   0, 0, 0,  100 },
            { DMS_MP_SNAP(12),     0,   0, 0, 0,  250 },
            { DMS_MP_SNAP(13),     0,   0, 0, 0, 2500 },
            { MP_I_REFRESH,      500, 500, 0, 0,  100 },
            { DMS_MP_SNAP(14),     0,   0, 0, 0,  300 },
            { DMS_MP_SNAP(15),     0,   0, 0, 0, 3000 },
            { 0, 0, 0, SDLK_ESCAPE, 0,            300 }
        };
        MPP_OK(di >= 0 && di < MP_LIST_ROWS_VISIBLE, "the direct room's row is on the first screen of the list");
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPP_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the second visit ran");
        MPP_OK(r == DMS_CANCEL, "and ESC left the screen");
    }
    {
        const int d11 = took[11] ? rowOf(snap[11], "A DIRECT HOST") : -1;
        const int d12 = took[12] ? rowOf(snap[12], "A DIRECT HOST") : -1;
        const int d13 = took[13] ? rowOf(snap[13], "A DIRECT HOST") : -1;
        const int d14 = took[14] ? rowOf(snap[14], "A DIRECT HOST") : -1;
        const int r14 = took[14] ? rowOf(snap[14], "B RELAYED ROOM") : -1;
        const int r15 = took[15] ? rowOf(snap[15], "B RELAYED ROOM") : -1;
        bool quietNever = true, fullNever = true;
        printf("MPPING|direct-log|before-select|bytes=%ld|probe-lines=%d\n", directBytes,
               directLinesBefore);
        MPP_OK(took[11] && blank(snap[11], d11) && directPoll[11] == NM_PROBE_UNKNOWN,
               "back on the list, before the click: the direct room is blank and not handed to the prober");
        MPP_OK(directLinesBefore == 0 && directBytes >= 0,
               "and its own log, read at that moment, shows no probe");
        MPP_OK(took[12] && d12 >= 0 && !strcmp(snap[12].selkey, snap[12].rows[d12].key)
               && directPoll[12] != NM_PROBE_UNKNOWN
               && (snap[12].rows[d12].ping_state == MP_PING_PROBING
                   || snap[12].rows[d12].ping_state == MP_PING_MS),
               "clicking it selects it, and it is asked at once");
        if (took[13]) sayRows(snap[13], "selected");
        MPP_OK(took[13] && measured(snap[13], d13) && snap[13].rowsel == d13,
               "the selected direct room reads a round trip in milliseconds");
        MPP_OK(took[14] && !snap[14].selkey[0] && blank(snap[14], d14)
               && directPoll[14] == NM_PROBE_UNKNOWN,
               "REFRESH forgets the selection, and with it the direct room's number");
        MPP_OK(took[14] && r14 >= 0 && snap[14].rows[r14].ping_state == MP_PING_PROBING,
               "and the relayed room is being asked again");
        MPP_OK(took[15] && measured(snap[15], r15) && blank(snap[15], rowOf(snap[15], "A DIRECT HOST")),
               "which reads a number once more, while the direct room, no longer selected, stays blank");
        for (i = 11; i <= 15; i++) {
            if (!took[i]) continue;
            if (quietPoll[i] != NM_PROBE_UNKNOWN) quietNever = false;
            if (fullPoll[i] != NM_PROBE_UNKNOWN) fullNever = false;
        }
        MPP_OK(quietNever && fullNever,
               "the other direct room and the full room were never handed to the prober on this visit either");
    }

    SDL_Delay(1500);
    {
        int ansBefore = 0, ansAfter = 0, ansRelayed = 0;
        long sz = 0;
        const int before = directBytes >= 0
            ? probeLines(g_mpPingDirectLog, 0, directBytes, &ansBefore, &sz) : -1;
        const int after = directBytes >= 0
            ? probeLines(g_mpPingDirectLog, directBytes, -1, &ansAfter, &sz) : -1;
        const int rl = probeLines(g_mpPingRelayedLog, 0, -1, &ansRelayed, &sz);
        printf("MPPING|direct-log|after|bytes-before=%ld|lines-before=%d|lines-after=%d|answered-after=%d\n",
               directBytes, before, after, ansAfter);
        printf("MPPING|relayed-log|after|probe-lines=%d|answered=%d\n", rl, ansRelayed);
        MPP_OK(before == 0 && after >= 1 && ansAfter == NM_PROBE_COUNT,
               "the direct room's log: nothing before the click, one round of probes after it, and no more");
        MPP_OK(ansRelayed == 3 * NM_PROBE_COUNT,
               "the relayed room's log: three rounds, one per visit and one for the REFRESH");
    }

    /* ---- three: keys that pass over a direct room, and keys that belong to a field ----
       THE ARROW KEYS WALK DOWN OVER BOTH DIRECT ROOMS to a relayed one and rest there. A
       row the selection only passed through was not chosen, so neither direct room may be
       handed to the prober. Then REFRESH, a code typed into ROOM CODE, and HOME with the
       caret still in the field: HOME belongs to the field and selects nothing, so nothing
       is asked, and Enter joins the typed address rather than a row. The address is a
       port nobody listens on, so the join goes nowhere and the lobby is shut after. */
    {
        mp.sortcol = MP_SORT_GAME;
        mp.sortdesc = 0;
        mp.rowtop = 0;
        mp.tab = MP_TAB_HOST;
        mp.net = MP_NET_LAN;
        mp.selkey[0] = '\0';
        mp.addr[0] = '\0';
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN,     500, 500, 0, 0,    0 },
            { MP_I_NET_NET,      500, 500, 0, 0,  200 },
            { DMS_MP_SNAP(16),     0,   0, 0, 0, 2500 },
            { 0, 0, 0, SDLK_DOWN, 0,               100 },
            { 0, 0, 0, SDLK_DOWN, 0,               120 },
            { 0, 0, 0, SDLK_DOWN, 0,               120 },
            { 0, 0, 0, SDLK_DOWN, 0,               120 },
            { DMS_MP_SNAP(17),     0,   0, 0, 0, 1200 },
            { MP_I_REFRESH,      500, 500, 0, 0,  100 },
            { MP_I_ADDR,         500, 500, 0, 0, 1500 },
            { 0, 0, 0, 0, '1', 100 }, { 0, 0, 0, 0, '2', 40 }, { 0, 0, 0, 0, '7', 40 },
            { 0, 0, 0, 0, '.', 40 },  { 0, 0, 0, 0, '0', 40 }, { 0, 0, 0, 0, '.', 40 },
            { 0, 0, 0, 0, '0', 40 },  { 0, 0, 0, 0, '.', 40 }, { 0, 0, 0, 0, '1', 40 },
            { 0, 0, 0, 0, ':', 40 },  { 0, 0, 0, 0, '9', 40 },
            { DMS_MP_SNAP(18),     0,   0, 0, 0,  250 },
            { 0, 0, 0, SDLK_HOME, 0,               100 },
            { DMS_MP_SNAP(19),     0,   0, 0, 0,  800 },
            { 0, 0, 0, SDLK_RETURN, 0,             100 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPP_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]), "every step of the third visit ran");
        MPP_OK(r == DMS_MP_LOBBY, "and Enter left the screen for a lobby");
        if (r == DMS_MP_LOBBY) nm_lobby_cancel();
        const int g17 = took[17] ? rowOf(snap[17], "GONE 1") : -1;
        MPP_OK(took[17] && g17 >= 0 && snap[17].rowsel == g17
               && directPoll[17] == NM_PROBE_UNKNOWN && quietPoll[17] == NM_PROBE_UNKNOWN,
               "walking the arrow keys down over both direct rooms, to rest on a relayed one, handed "
               "neither direct room to the prober");
        MPP_OK(took[18] && snap[18].focus == MP_I_ADDR && !strcmp(snap[18].addr, "127.0.0.1:9")
               && snap[18].selkey[0] == '\0' && snap[18].rowsel == -1,
               "after REFRESH, a click on ROOM CODE took a typed address, with no game selected");
        MPP_OK(took[19] && snap[19].selkey[0] == '\0' && snap[19].rowsel == -1
               && snap[19].focus == MP_I_ADDR && directPoll[19] == NM_PROBE_UNKNOWN,
               "HOME with the caret in the field selected no game, and the direct room was not asked");
        MPP_OK(!strcmp(mp.name, "127.0.0.1:9"),
               "and Enter joined the typed address, not a row of the list");
        if (strcmp(mp.name, "127.0.0.1:9")) printf("MPPING|why|joined=%s\n", mp.name);
    }
    SDL_Delay(1500);
    {
        int ans = 0;
        long sz = 0;
        const int pl = directBytes3 >= 0 ? probeLines(g_mpPingDirectLog, directBytes3, -1, &ans, &sz) : -1;
        int joins = -1;
        FILE* f = directBytes3 >= 0 ? fopen(g_mpPingDirectLog, "rb") : NULL;
        if (f) {
            char line[512];
            long start = 0;
            joins = 0;
            while (fgets(line, sizeof line, f)) {
                const long end = ftell(f);
                const size_t len = strlen(line);
                if (len > 0 && line[len - 1] == '\n') {
                    if (start >= directBytes3 && (!strncmp(line, "NET|joiner|", 11)
                                                  || !strncmp(line, "NET|refused|", 12)))
                        joins++;
                    start = end;
                }
            }
            fclose(f);
        }
        printf("MPPING|direct-log|third-visit|from=%ld|probe-lines=%d|answered=%d|joins=%d\n",
               directBytes3, pl, ans, joins);
        MPP_OK(pl == 0 && joins == 0,
               "the direct room's own log shows no probe and no one joining across the whole third visit");
    }

    /* ---- the pictures, drawn from the states the loop itself held ---- */
    if (g_mpPingShot) {
        int best = -1, bestDots = 0, bad = 0, shots = 0;
        for (i = 0; i <= 7; i++) {
            int dots = 0;
            if (!took[i]) continue;
            for (int k = 0; k < snap[i].rowcount; k++)
                if (cellOf(snap[i].rows[k]) == "...") dots++;
            if (dots > bestDots) { bestDots = dots; best = i; }
        }
        const int pick[3] = { best, 8, 13 };
        static const char* const PNAME[3] = { "join-net-probing", "join-net-live", "join-net-live-direct" };
        for (i = 0; i < 3; i++) {
            char path[512];
            if (pick[i] < 0 || !took[pick[i]]) continue;
            bad += mp_check_layout(menu.pack, &snap[pick[i]]);
            db_fill_rect(&menu.surf, 0, 0, menu.surf.w - 1, menu.surf.h - 1, 0);
            dm_draw_plate(&menu.surf, menu.pack);
            mp_draw(&menu.surf, menu.pack, &snap[pick[i]]);
            snprintf(path, sizeof path, "%s_%s.png", g_mpPingShot, PNAME[i]);
            if (dms_write_shot(&menu, path)) shots++;
        }
        printf("MPPING|shots=%d|overflow=%d\n", shots, bad);
        MPP_OK(shots == 3 && bad == 0, "three pictures of the live list, and every string in them fits");
    }

    dms_mp_snap(NULL, NULL);
    nm_probe_shutdown();
    printf("MPPING|done|checks=%d|fails=%d\n", checks, fails);
    fflush(stdout);
    #undef MPP_OK
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return fails ? 1 : 0;
}

/* --mpclick: THE MULTIPLAYER SCREEN, PRESSED. Three visits through the real SDL loop
   in dms_multiplayer, with synthetic mouse and keyboard events pushed onto the same
   queue a hand fills, against a game list running on this machine.

   WHY IT EXISTS. --mpaddr calls the screen's pure functions and --mpshot draws a
   state it was handed; neither one presses anything. So the three questions that
   matter about the browser -- does a row highlight when it is clicked, does clicking
   one and pressing JOIN reach a lobby, and does the ROOM CODE field under the rows
   still take a typed code -- had no answer in this tree at all, and the honest
   account of the screen said so.

   IT REFUSES TO RUN AGAINST ANYTHING BUT THIS MACHINE. The row it publishes is not a
   real game, so putting one on a list other people read would be advertising a door
   that is not there. */
int selftest_mp_click(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt)
{
    MP_State mp;
    int fails = 0, checks = 0;
    int r;

    #define MPC_OK(cond, what) do { checks++; \
        if (!(cond)) { fails++; printf("MPCLICK|FAIL|%s\n", (what)); } \
        else printf("MPCLICK|ok|%s\n", (what)); } while (0)

    if (strncmp(mb_url(), "http://127.0.0.1", 16) != 0
        && strncmp(mb_url(), "http://localhost", 16) != 0) {
        fprintf(stderr, "MPCLICK|FAIL|--mpclick needs --mplist pointing at a game "
                        "list on this machine, and was given %s\n", mb_url());
        dms_close(&menu);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    /* THE PING COLUMN'S RELAY IS NOBODY. The internet list asks relayed rooms how far
       away they are through a relay, and the built-in one is a public server; a gate
       that runs on every push has no business sending it anything. Relayed probes go
       to a closed port on this machine instead and read as unanswered. */
    nm_probe_set_relay("127.0.0.1", 9);

    /* A ROW TO CLICK ON, put on the real list through the real sender so the screen
       finds it the way it finds any other: a POST, a GET and a parse, with nothing
       planted in the screen's own array. It is a DIRECT row on this machine, because
       that is the one kind of row a joiner can be pointed at with no relay and no
       second machine, which is what keeps this gate offline.

       IT IS PUT BACK BEFORE EVERY LEG, because leaving the screen withdraws whatever
       this program had listed and that is correct behaviour rather than a nuisance.
       The withdrawal has to be allowed to LAND first: the sender carries one request
       at a time and silently skips a second, so a publish issued while the withdrawal
       was still in flight did nothing at all and the next leg opened on an empty list
       -- which reads exactly like the click being broken, and cost a run here. */
    static const char* const MPC_NAME = "CLICKED GAME";
    #define MPC_LIST_ROW() do { \
        MB_Row pub; \
        int tries; \
        MB_Row got[MB_MAX_ROWS]; \
        SDL_Delay(400); \
        memset(&pub, 0, sizeof pub); \
        snprintf(pub.name, sizeof pub.name, "%s", MPC_NAME); \
        snprintf(pub.map, sizeof pub.map, "%s", "GREEN ACRES"); \
        snprintf(pub.scenario, sizeof pub.scenario, "%s", "SCM01EA"); \
        pub.relay = 0; \
        pub.port = NM_PORT_DEFAULT; \
        pub.players_now = 1; \
        pub.players_max = 4; \
        pub.locked = 0; \
        pub.abi = 0u; \
        pub.scen = 0u; \
        mb_publish(&pub); \
        for (tries = 0; tries < 60; tries++) { \
            SDL_Delay(50); \
            mb_refresh(); \
            SDL_Delay(50); \
            if (mb_rows(got, MB_MAX_ROWS) > 0) break; \
        } \
        MPC_OK(mb_rows(got, MB_MAX_ROWS) > 0, \
               "the game is on the list before the screen is opened"); \
    } while (0)
    /* ZERO abi AND scen ON PURPOSE above: zero means "cannot answer" on either side of
       the compatibility check, so the row stays joinable whatever this build hashes to
       and this gate is testing the CLICK rather than the handshake. */

    MPC_LIST_ROW();

    /* A WATCHDOG, NOT THE MECHANISM. Every leg leaves by pressing something; this is
       what stops a leg whose last press was refused from sitting on the screen for
       ever. It answers DMS_CANCEL, which is also what a correct ESC answers, so each
       leg also checks that every one of its steps ran. */
    dms_mp_autoleave(25000, NULL, NULL);

    mp_init(&mp);

    /* ---- one: a row is clicked, and it takes the highlight ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN, 500, 500, 0, 0,    0 },
            { MP_I_NET_NET,  500, 500, 0, 0,  200 },
            { DMS_MP_ROW(0),   0,   0, 0, 0, 2500 },
            { 0, 0, 0, SDLK_ESCAPE, 0,        400 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPC_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]),
               "every step of the first script ran");
        MPC_OK(mp.tab == MP_TAB_JOIN && mp.net == MP_NET_INTERNET,
               "the tabs walk to JOIN and then to INTERNET");
        MPC_OK(mp.rowcount >= 1, "the internet list fills from the service");
        MPC_OK(mp.rowcount >= 1 && !strcmp(mp.rows[0].name, MPC_NAME),
               "and the row on it is the game that was published");
        MPC_OK(mp.rowsel == 0, "clicking a row selects it, which is what draws it lit");
        MPC_OK(r == DMS_CANCEL, "and ESC leaves the screen");
    }

    /* ---- two: that row, JOIN, the name prompt, and a lobby ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN, 500, 500, 0, 0,    0 },
            { MP_I_NET_NET,  500, 500, 0, 0,  200 },
            { DMS_MP_ROW(0),   0,   0, 0, 0, 2500 },
            /* JOIN with no handle yet opens the YOUR NAME box, which is the first
               thing a new player meets and had never been driven. */
            { MP_I_JOIN,     500, 500, 0, 0,  300 },
            { 0, 0, 0, 0, 'A', 200 },
            { 0, 0, 0, 0, 'C', 60 },
            { 0, 0, 0, 0, 'E', 60 },
            { MP_I_HANDLE_OK, 500, 500, 0, 0, 200 }
        };
        /* The row went when the last visit ended, and correctly. Put it back. */
        MPC_LIST_ROW();
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPC_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]),
               "every step of the join script ran");
        MPC_OK(!strcmp(mp.handle, "ACE"),
               "the YOUR NAME box takes a typed handle and OK closes it");
        MPC_OK(r == DMS_MP_LOBBY, "clicking a row and pressing JOIN reaches a lobby");
        if (r != DMS_MP_LOBBY)
            printf("MPCLICK|why|status=%s|lobby=%s\n", mp.status, nm_lobby_error());
        nm_lobby_cancel();
    }

    /* ---- three: the ROOM CODE field under the rows still takes a code ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_JOIN, 500, 500, 0, 0,    0 },
            { MP_I_NET_NET,  500, 500, 0, 0,  200 },
            /* THE FIELD IS CLICKED, not focused by hand. It sits four pixels under the
               last row a click can land on, and this is the leg that would fail if
               the two ever drifted: the press would select the row behind it and the
               characters below would go nowhere. */
            { MP_I_ADDR,     500, 500, 0, 0,  300 },
            { 0, 0, 0, 0, '#', 150 },
            { 0, 0, 0, 0, 'K', 60 },
            { 0, 0, 0, 0, '7', 60 },
            { 0, 0, 0, 0, 'M', 60 },
            { 0, 0, 0, 0, '-', 60 },
            { 0, 0, 0, 0, '3', 60 },
            { 0, 0, 0, 0, 'Q', 60 },
            { 0, 0, 0, 0, 'X', 60 },
            { 0, 0, 0, SDLK_ESCAPE, 0, 250 },   /* drops the caret                */
            { 0, 0, 0, SDLK_ESCAPE, 0, 250 }    /* and then leaves the screen     */
        };
        /* WITH A ROW ON THE LIST, deliberately: the field four pixels under the last
           clickable row is only interesting while there is a row to steal the press. */
        MPC_LIST_ROW();
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPC_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]),
               "every step of the room code script ran");
        MPC_OK(mp.focus != MP_I_ADDR, "ESC drops the caret out of the field");
        MPC_OK(!strcmp(mp.addr, "#K7M-3QX"),
               "clicking the ROOM CODE field and typing a code fills it");
        if (strcmp(mp.addr, "#K7M-3QX"))
            printf("MPCLICK|why|addr=%s\n", mp.addr);
        MPC_OK(r == DMS_CANCEL, "and a second ESC leaves the screen");
    }

    /* ---- four: LIST PUBLICLY, and that it cannot publish an address by accident ---- */
    {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_HOST, 500, 500, 0, 0,   0 },
            { MP_I_PUBLIC,   500, 500, 0, 0, 250 },
            { MP_I_RELAY,    500, 500, 0, 0, 250 },
            { MP_I_RELAY,    500, 500, 0, 0, 250 },
            { 0, 0, 0, SDLK_ESCAPE, 0,       250 }
        };
        dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
        r = dms_multiplayer(&menu, &mp, NULL, 0u, 0u);
        dms_mp_script(NULL, 0);
        MPC_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]),
               "every step of the listing script ran");
        /* The middle two steps tick the relay and untick it again. What must survive
           that round trip is NOTHING: a tick left in a box the relay hid is a decision
           about a different kind of room that the player can no longer see, and it
           would put a home address on a public list without anybody choosing to. */
        MPC_OK(mp.relay_game == 0 && mp.list_game == 0,
               "ticking LIST PUBLICLY and then walking the relay box in and out "
               "leaves the address unlisted");
        MPC_OK(mp_item_visible(&mp, MP_I_PUBLIC),
               "and the box is back on the screen with the relay off again");
        MPC_OK(r == DMS_CANCEL, "and ESC leaves the screen");
    }

    /* ---- five: HOST with INTERNET GAME ticked ----
       THE ACTION A CRASH WAS REPORTED ON, and the reason a driver for this screen was
       worth building at all: it could not be reproduced from a picture, because every
       page of it renders clean, so it needs the press itself. Opt-in, because it arms
       a relay and the screen dials the built-in one.

       WHAT IS ASSERTED IS SURVIVAL, not success. A machine with no route to the relay
       must refuse in words and stay on the screen; a machine with one must open a
       room. Either is a pass. Reaching the assertion at all is the answer to the
       question this leg exists for. */
    if (g_mpClickHost) {
        static const DMS_MpStep S[] = {
            { MP_I_TAB_HOST, 500, 500, 0, 0,    0 },
            { MP_I_RELAY,    500, 500, 0, 0,  250 },
            { MP_I_HOST,     500, 500, 0, 0,  250 }
        };
        SK_State tmp;
        SK_Lobby lob;
        NmSetup ns;
        unsigned hscen = 0;
        skirmish_scan(opt.dir);
        if (g_skirmishMaps.empty()) {
            MPC_OK(0, "there is a multiplayer map to host, which HOST needs");
        } else {
            sk_init(&tmp, &g_skirmishMaps[0], (int)g_skirmishMaps.size(), NULL);
            tmp.sel = 0;
            sk_result(&tmp, &lob);
            if (!mp_build_setup(&ns, &lob, &mp, base_dir(opt.dir), &hscen)) {
                MPC_OK(0, "a match setup can be packed for the wire");
            } else {
                dms_mp_script(S, (int)(sizeof S / sizeof S[0]));
                r = dms_multiplayer(&menu, &mp, &ns, 0u, 0u);
                dms_mp_script(NULL, 0);
                MPC_OK(dms_mp_script_ran() == (int)(sizeof S / sizeof S[0]),
                       "every step of the host script ran");
                MPC_OK(mp.relay_game == 1,
                       "INTERNET GAME is ticked when HOST is pressed");
                MPC_OK(r == DMS_MP_LOBBY || mp.status[0] != '\0',
                       "HOST with INTERNET GAME ticked either opens a room or says "
                       "why, and does not take the program down");
                printf("MPCLICK|host|rc=%d|room=%s|status=%s\n",
                       r, nm_room_code(), mp.status);
                nm_lobby_cancel();
                mb_unpublish();
            }
        }
    }

    mb_unpublish();
    SDL_Delay(200);
    printf("MPCLICK|done|checks=%d|fails=%d\n", checks, fails);
    fflush(stdout);
    #undef MPC_LIST_ROW
    #undef MPC_OK
    dms_close(&menu);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return fails ? 1 : 0;
}

}  // namespace oc3d
