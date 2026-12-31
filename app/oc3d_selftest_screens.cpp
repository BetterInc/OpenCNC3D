/* oc3d_selftest_screens.cpp -- part of the program in opencnc3d.cpp.
 *  Screens drawn from a script, one flag each, for a picture and a check.
 *  Each one runs in place of the menu and answers the exit code. */
#include "oc3d_internal.h"

namespace oc3d {

int selftest_mp_shot(DMS& menu, GameOpts& opt)
{
    /* Both pages and both tabs, so one command answers "does every string fit" for the
       whole screen rather than for the page that happened to be showing. */
    MP_State mp;
    int bad = 0, n = 0;
    mp_init(&mp);
    {
        /* FIVE PAGES, NOT FOUR. The INTERNET sub-tab was never drawn here, so the
           one page carrying a typed address -- the longest string this screen can be
           asked to render -- was neither pictured nor measured by mp_check_layout.
           A page that no audit visits is a page whose labels can quietly outgrow
           their boxes. */
        /* SIX PAGES, NOT FIVE. The host page draws INTERNET GAME ticked, which
           HIDES the LIST PUBLICLY box under it, so the warning that box carries was
           drawn nowhere and pictured nowhere. A sixth page holds the other half of
           that choice: the relay off and the room listed by its address. */
        /* SEVEN. join-hidden is the list emptied by its HIDE boxes, the one state in
           which the list has to say WHY it is empty rather than that it is waiting. */
        static const char* const NAMES[7] = {
            "host", "join", "join-net", "wait-host", "wait-join", "host-direct",
            "join-hidden"
        };
        /* FOURTEEN ROWS ON EACH LIST PAGE, more than the ten that fit, so the scroll
           bar has somewhere to go. Built for the audit as much as the picture: a
           thirty-one character name of the widest letter, the widest official map
           name, a padlock, a row from another build and a full one, a direct row on
           the longest IPv4 address, and relayed rows. The PING cells are set here by
           hand, so that every form a cell can take is pictured and measured on one
           page whatever a live run happens to find; --mpping pictures the measured
           ones. */
        struct ShotRow { const char* name; const char* map; int now, max, locked, why, relay;
                         const char* room; const char* addr; const char* lanaddr;
                         int ping, ms; };
        static const ShotRow SHOT[14] = {
            { "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "GREEN ACRES", 7, 8, 0, MP_WHY_OK, 1,
              "#K7M-3QX", "", "192.168.1.20", MP_PING_MS, 12 },
            { "ECHO ROOM",    "ALPINE",            6, 8, 0, MP_WHY_OK,    1, "#Q2Z-9WX", "", "192.168.1.21", MP_PING_MS, 48 },
            { "LOCKED ROOM",  "RIVER RAID",        5, 8, 1, MP_WHY_OK,    1, "#850-RZ2", "", "192.168.1.22", MP_PING_PROBING, 0 },
            { "RELAYED ROOM", "DESERT",            5, 6, 0, MP_WHY_OK,    1, "#7HT-4KD", "", "192.168.1.23", MP_PING_MS, 1400 },
            { "MOOSE FANS",   "MOOSEHEAD BARRENS", 4, 8, 0, MP_WHY_OK,    1, "#M00-5E1", "", "192.168.1.24", MP_PING_UNKNOWN, 0 },
            { "DIRECT DAVE",  "CANYON",            4, 6, 0, MP_WHY_OK,    0, "", "255.255.255.255", "192.168.100.200", MP_PING_LOST, 0 },
            { "HOTEL",        "HILLS",             3, 8, 0, MP_WHY_OK,    0, "", "81.2.69.160", "192.168.1.26", MP_PING_UNKNOWN, 0 },
            { "JULIET",       "BLUE LAKES",        3, 4, 1, MP_WHY_OK,    1, "#JUL-137", "", "192.168.1.27", MP_PING_MS, 77 },
            { "KILO",         "LAGOON",            2, 8, 0, MP_WHY_OK,    1, "#K1L-000", "", "192.168.1.28", MP_PING_MS, 5 },
            { "LIMA",         "MESA",              2, 4, 0, MP_WHY_OK,    0, "", "203.0.113.9", "192.168.1.29", MP_PING_MS, 999 },
            { "MIKE",         "SWAMP",             1, 2, 0, MP_WHY_OK,    1, "#M1K-E00", "", "192.168.1.30", MP_PING_MS, 31 },
            { "FULL HOUSE",   "BAYOU",             4, 4, 0, MP_WHY_FULL,  1, "#FUL-444", "", "192.168.1.31", MP_PING_MS, 20 },
            { "OTHER BUILD",  "TUNDRA",            3, 8, 0, MP_WHY_BUILD, 0, "", "198.51.100.4", "192.168.1.32", MP_PING_MS, 20 },
            { "OLD BUILD",    "RAVINE",            1, 8, 1, MP_WHY_BUILD, 1, "#0LD-BLD", "", "192.168.1.33", MP_PING_UNKNOWN, 0 },
        };
        auto fillList = [](MP_State* s, int lan) {
            s->rowcount = 14;
            s->rowhidden = 0;
            for (int q = 0; q < 14; q++) {
                MP_Row* r = &s->rows[q];
                const ShotRow& d = SHOT[q];
                memset(r, 0, sizeof *r);
                snprintf(r->name, sizeof r->name, "%s", d.name);
                snprintf(r->map, sizeof r->map, "%s", d.map);
                r->players_now = d.now;
                r->players_max = d.max;
                r->locked = d.locked;
                r->why = d.why;
                r->joinable = (d.why == MP_WHY_OK);
                if (lan) {
                    r->lan = 1;
                    snprintf(r->addr, sizeof r->addr, "%s", d.lanaddr);
                    r->port = 17421;
                } else {
                    r->relay = d.relay;
                    snprintf(r->room, sizeof r->room, "%s", d.room);
                    snprintf(r->addr, sizeof r->addr, "%s", d.addr);
                    r->port = d.relay ? 0 : 65535;
                    r->ping_state = d.ping;
                    r->ping_ms = d.ms;
                }
                mp_row_key(r, NULL);
            }
        };
        int k;
        for (k = 0; k < 7; k++) {
            char path[512];
            const int list = (k == 1 || k == 2 || k == 6);
            mp.page = (k == 3 || k == 4) ? MP_PAGE_WAIT : MP_PAGE_PICK;
            mp.tab = list ? MP_TAB_JOIN : MP_TAB_HOST;
            mp.net = (k == 2 || k == 6) ? MP_NET_INTERNET : MP_NET_LAN;
            mp.wait_ishost = (k == 3);
            mp.wait_humans = 4;
            mp.wait_myseat = (k == 3) ? 0 : 1;
            /* The host's readout, on the page the host actually sits on. */
            snprintf(mp.myaddr, sizeof mp.myaddr, "%s", "192.168.1.204:17421");
            /* A LONG one on purpose: it is past the old thirty-two character cap, so
               this page is also the regression test for the field keeping its tail. */
            /* The INTERNET page carries a LONG address on purpose -- it is past the
               old thirty-two character cap, so this page is the regression test for
               the field keeping its tail -- and the host's own line carries a ROOM
               CODE, so the sigil that distinguishes a code from a hostname appears in
               a picture rather than only in an assertion. */
            snprintf(mp.addr, sizeof mp.addr, "%s",
                     (k == 2) ? "somebody-longish.duckdns.org:17421" : "");
            mp.wait_taken[0] = mp.wait_taken[1] = 1;
            mp.wait_ready[0] = 1;
            mp.private_game = 1;
            /* The host page shows the relay checkbox TICKED, so its own line and the
               forced PRIVATE GAME are both in a picture and both measured. */
            mp.relay_game = (k == 0);
            /* THE WARNING LINE, on the one page that can show it. */
            mp.list_game = (k == 5);
            snprintf(mp.pass, sizeof mp.pass, "%s", "1234");
            /* THE LIST PAGES CARRY NO SHELL STATUS, so the status line shows what it
               says about the selected row, which is the sentence worth measuring. */
            snprintf(mp.status, sizeof mp.status, "%s",
                     list ? "" : "WAITING FOR EVERYONE TO PRESS READY.");
            /* EVERY PAGE STARTS FROM AN EMPTY LIST, so no page draws rows, a sort or a
               ticked HIDE box it inherited from the page before it in this loop. */
            mp.rowcount = 0;
            mp.rowhidden = 0;
            mp.rowsel = -1;
            mp.rowtop = 0;
            mp.selkey[0] = '\0';
            mp.sortcol = MP_SORT_GAME;
            mp.sortdesc = 0;
            mp.hide_locked = 0;
            mp.hide_grey = 0;
            if (list) {
                fillList(&mp, k == 1);
                /* Sorted PLAYERS most first, so the header shows its downward marker. */
                mp.sortcol = MP_SORT_PLAYERS;
                mp.sortdesc = 1;
                if (k == 6) {
                    /* Every row either padlocked or grey, and both boxes ticked: the
                       list is empty because of the filters, and says so. Sorted GAME
                       A to Z, so the upward marker is in a picture as well as the
                       downward one. */
                    for (int q = 0; q < 14; q++)
                        if (mp.rows[q].joinable) mp.rows[q].locked = 1;
                    mp.hide_locked = 1;
                    mp.hide_grey = 1;
                    mp.sortcol = MP_SORT_GAME;
                    mp.sortdesc = 0;
                }
                mp_view(&mp, MP_VIEW_REFILL);
                if (k != 6) {
                    /* Scrolled three rows, so the thumb is mid-travel, with the direct
                       row on the third visible line selected, so its sentence is drawn. */
                    mp.rowtop = 3;
                    mp.rowsel = 5;
                    snprintf(mp.selkey, sizeof mp.selkey, "%s", mp.rows[5].key);
                }
            }
            bad += mp_check_layout(menu.pack, &mp);
            db_fill_rect(&menu.surf, 0, 0, menu.surf.w - 1, menu.surf.h - 1, 0);
            dm_draw_plate(&menu.surf, menu.pack);
            mp_draw(&menu.surf, menu.pack, &mp);
            snprintf(path, sizeof path, "%s_%s.png", g_mpShot, NAMES[k]);
            menu.browser = &mp;
            if (dms_write_shot(&menu, path)) n++;
            menu.browser = NULL;
            /* WHERE THE SCROLL BAR AND ITS THUMB ARE on each list page, in menu pixels,
               so a gate can measure the thumb against its well in the picture itself.
               thumb_h=0 says no thumb is drawn, because every shown game fits. */
            if (list) {
                int bx, by, bw, bh, ty, th;
                if (mp_item_rect(&mp, MP_I_LIST_BAR, &bx, &by, &bw, &bh)) {
                    mp_bar_thumb(&mp, &ty, &th);
                    printf("MPSHOT|bar|%s|x=%d|y=%d|w=%d|h=%d|thumb_y=%d|thumb_h=%d\n",
                           NAMES[k], bx, by, bw, bh, ty, th);
                }
            }
        }
        /* THE TRACK WITH NOTHING TO SCROLL, read off the drawn surface rather than a
           picture, because no page shows a list of ten or fewer games that is not
           empty. Each state is drawn exactly as a page is, and the bar's rectangle is
           compared pixel by pixel with an empty track: the well's green, a shadow line
           on the top and left, a lit line on the bottom and right. off counts the
           pixels that differ. Eleven games, one more than fit, is the control: it has
           a thumb, so a probe that could not see one would say so. No picture is
           written, and every page after this clears the surface before it draws. */
        {
            static const int PROBE[3] = { 11, 10, 0 };
            for (int q = 0; q < 3; q++) {
                int bx, by, bw, bh, ty, th, off = 0;
                mp.page = MP_PAGE_PICK;
                mp.tab = MP_TAB_JOIN;
                mp.net = MP_NET_INTERNET;
                mp.prompt = 0;
                mp.drag = 0;
                mp.hover = -1;
                mp.pressed = -1;
                mp.addr[0] = '\0';
                mp.status[0] = '\0';
                mp.rowsel = -1;
                mp.rowtop = 0;
                mp.selkey[0] = '\0';
                mp.sortcol = MP_SORT_GAME;
                mp.sortdesc = 0;
                mp.hide_locked = 0;
                mp.hide_grey = 0;
                fillList(&mp, 0);
                mp.rowcount = PROBE[q];
                mp.rowhidden = 0;
                mp_view(&mp, MP_VIEW_REFILL);
                if (!mp_item_rect(&mp, MP_I_LIST_BAR, &bx, &by, &bw, &bh)) {
                    printf("MPSHOT|track|rows=%d|nobar\n", PROBE[q]);
                    continue;
                }
                mp_bar_thumb(&mp, &ty, &th);
                db_fill_rect(&menu.surf, 0, 0, menu.surf.w - 1, menu.surf.h - 1, 0);
                dm_draw_plate(&menu.surf, menu.pack);
                mp_draw(&menu.surf, menu.pack, &mp);
                for (int yy = by; yy < by + bh; yy++) {
                    for (int xx = bx; xx < bx + bw; xx++) {
                        unsigned char want = DM_GREEN_BKGD;
                        if (xx == bx + bw - 1 || yy == by + bh - 1) want = DM_LIGHT_GREEN;
                        else if (xx == bx || yy == by) want = DM_GREEN_SHADOW;
                        if (menu.surf.px[yy * menu.surf.w + xx] != want) off++;
                    }
                }
                printf("MPSHOT|track|rows=%d|thumb_h=%d|off=%d\n", mp.rowcount, th, off);
            }
        }
    }
    /* AND THE LOBBY AS A NETWORK LOBBY, both sides, because that screen is the
       waiting room now and it is the one with the most to get wrong: a joiner must
       see the map and the rules and be refused them, and see its own row and not be. */
    skirmish_scan(opt.dir);
    if (!g_skirmishMaps.empty()) {
        /* THREE PAGES: the host's room, the joiner's, and the host's with the map
           PICKER open -- the window nothing else pictures, opened through the public
           path so the state is the one a hand makes. */
        static const char* const NETNAMES[3] = { "lobby-host", "lobby-join", "lobby-pick" };
        int k;
        for (k = 0; k < 3; k++) {
            SK_State lob;
            char path[512];
            sk_init(&lob, &g_skirmishMaps[0], (int)g_skirmishMaps.size(),
                    skirmish_previews());
            lob.net = (k == 1) ? 2 : 1;
            lob.net_seat = (k == 1) ? 1 : 0;
            lob.net_humans = 2;
            lob.net_seats = 4;                 /* a four-start map's room */
            lob.net_taken[0] = lob.net_taken[1] = 1;
            lob.net_ready[0] = 1;
            lob.mode[2] = SK_SEAT_BOT;         /* one computer, one empty seat */
            /* A POPULATED CHAT, so the audit measures a pane with lines in it and the
               picture shows the per-speaker colours rather than an empty well. */
            sk_chat_push(&lob, -1, "PLAYER 2 joined the game");
            sk_chat_push(&lob, 0, "HOST: ready when you are");
            sk_chat_push(&lob, 1, "PLAYER 2: one moment");
            sk_chat_push(&lob, -1, "PLAYER 2 is Ready!");
            snprintf(lob.chat_in, sizeof lob.chat_in, "%s", "good luck");
            lob.chat_focus = 1;
            lob.caret_on = 1;
            /* The host's join line, which is the only place a room code is ever shown.
               Only the host page carries it, which is also the rule on screen. */
            if (k == 0)
                snprintf(lob.net_join, sizeof lob.net_join, "%s", "ROOM CODE  #K7M-3QX");
            if (k == 2) {
                int px, py, pw, ph;
                if (sk_item_rect(&lob, SK_I_CHANGEMAP, &px, &py, &pw, &ph)) {
                    sk_press(&lob, px + 1, py + 1);
                    sk_release(&lob, px + 1, py + 1);
                }
            }
            bad += sk_check_layout(menu.pack, &lob);
            db_fill_rect(&menu.surf, 0, 0, menu.surf.w - 1, menu.surf.h - 1, 0);
            dm_draw_plate(&menu.surf, menu.pack);
            sk_draw(&menu.surf, menu.pack, &lob);
            snprintf(path, sizeof path, "%s_%s.png", g_mpShot, NETNAMES[k]);
            menu.lobby = &lob;
            if (dms_write_shot(&menu, path)) n++;
            menu.lobby = NULL;
        }
    }
    printf("MPSHOT|shots=%d|overflow=%d\n", n, bad);
    fflush(stdout);
    dms_close(&menu);
    return bad ? 1 : 0;
}

int selftest_import_ui(SDL_Window* win, DMS& menu, GameOpts& opt)
{
    /* Traverse the real main menu and User Maps button, instead of opening
       the importer directly and missing delivery/navigation regressions. */
    int x, y, w, h;
    dms_redraw(&menu); dms_draw(&menu); SDL_GL_SwapWindow(win);
    dms_item_window_rect(&menu, DM_USERMAPS, &x, &y, &w, &h);
    harness_click(x + w / 2, y + h / 2);
    if (dms_run(&menu) != DM_USERMAPS) { dms_close(&menu); return 1; }
    if (g_ra3dPreview) ra_usermaps_scan(); else usermaps_scan(base_dir(opt.dir));
    const std::string list_shot = g_importShots ? std::string(g_importShots) + "/usermaps-button.png" : "";
    const int pick = dms_usermaps_import_probe(&menu,
        g_usermapRows.empty() ? NULL : g_usermapRows.data(), (int)g_usermapRows.size(),
        list_shot.empty() ? NULL : list_shot.c_str());
    if (pick != DMS_IMPORT) { dms_close(&menu); return 1; }
    printf("MAPIMPORTUI|menu-route|PASS\n"); fflush(stdout);
    dms_import_probe(g_importUi, g_importShots, 1);
    const int result = dms_import_map(&menu, &IMPORT_HOOKS);
    dms_import_probe(NULL, NULL, 0);
    dms_close(&menu);
    return result == 1 ? 0 : 1;
}

int selftest_specops_shot(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au)
{
    /* THE SPECIAL OPS LIST, TWICE: its first page and, after END, its last. The
       second picture is where the TEST MAPS section and the Test Map row live, and
       a picture of the first page alone could not show that the list ends where it
       should. dms_special is not driven here because it is a loop waiting for a
       hand; the list state is built and drawn through the same redraw the loop
       uses, so the pixels are the loop's pixels. */
    int src = 0;
    if (g_ra3dPreview && ra_ant_scenario(g_harnessScen)) ra_ants_scan();
    else if (g_ra3dPreview) ra_expansions_scan();
    else specops_scan(base_dir(opt.dir));
    if (g_specops.empty()) {
        fprintf(stderr, "specops: no missions in '%s'\n", opt.dir ? opt.dir : "missions/");
        src = 1;
    } else {
        DO_State ops;
        char path[512];
        int dw = 0, dh = 0, k;
        do_state_init(&ops, &g_specopsRows[0], (int)g_specopsRows.size());
        ops.red_alert=g_ra3dPreview;
        ops.ants=g_ra3dPreview && ra_ant_scenario(g_harnessScen);
        menu.ops = &ops;
        menu.mx = DM_SCREEN_W / 2;
        menu.my = DM_SCREEN_H / 2;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        bool funtab = false;
        for (const SpecOp& row : g_specops)
            if (row.header && row.group == SPECOP_G_FUNPARK) funtab = true;
        funtab = funtab && !g_ra3dPreview && game_enhanced_menu_enabled();
        for (k = 0; k < (funtab ? 3 : 2); k++) {
            if (k == 1) { if (game_enhanced_menu_enabled()) em_ops_filter(&ops,1); else do_move_end(&ops); }
            if (k == 2) em_ops_filter(&ops, 2);
            dms_redraw(&menu);
            dms_draw(&menu);          /* lays the letterbox out itself */
            snprintf(path, sizeof path, "%s/specops_%s.png", g_specopsShot,
                     k == 0 ? "top" : k == 1 ? "end" : "funpark");
            if (!game_grab_png(path, dw, dh)) src = 1;
            printf("SPECOPSSHOT|%s|%s|top=%d|selected=%d\n",
                   k == 0 ? "top" : k == 1 ? "end" : "funpark", path, ops.top, ops.selected);
            SDL_GL_SwapWindow(win);
        }
        if (game_enhanced_menu_enabled()) printf("SPECOPS|enhanced|%s|%s-first|no-tests\n", g_ra3dPreview ? "Counterstrike,Aftermath" : funtab ? "Covert Ops,Special Ops,Funpark" : "Covert Ops,Special Ops", g_ra3dPreview ? "Allied" : "GDI");
        menu.ops = NULL;
        /* The filing, as text, so a gate can read it without a picture. */
        {
            int missions = 0, headings = 0;
            std::string order;
            for (size_t i = 0; i < g_specops.size(); i++) {
                if (g_specops[i].header) {
                    headings++;
                    if (!order.empty()) order += ",";
                    order += g_specops[i].name;
                    printf("SPECOPS|heading|%d|%s\n", (int)i, g_specops[i].name.c_str());
                } else {
                    missions++;
                    printf("SPECOPS|row|%d|%s|%s|%s\n", (int)i, g_specops[i].scen.c_str(),
                           g_specops[i].pack.c_str(), g_specops[i].name.c_str());
                }
            }
            printf("SPECOPSSHOT|rows=%d|missions=%d|headings=%d|order=%s|last=%s|"
                   "selected=%d|rc=%d\n",
                   (int)g_specops.size(), missions, headings, order.c_str(),
                   g_specops.empty() ? "" : g_specops.back().scen.c_str(),
                   ops.selected, src);
        }
        fflush(stdout);
    }
    dms_close(&menu);
    game_set_audio(NULL);
    audio_boot_shutdown(au);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return src;
}

int selftest_lobby_shot(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au)
{
    DMS_LobbyProbe probe;
    SK_Lobby lob;
    memset(&probe, 0, sizeof probe);
    memset(&lob, 0, sizeof lob);
    probe.script = LOBBY_SCRIPT;
    probe.steps = (int)(sizeof LOBBY_SCRIPT / sizeof LOBBY_SCRIPT[0]);
    probe.shotdir = g_lobbyShot;
    int lrc = 0;
    skirmish_scan(opt.dir);
    if (g_skirmish.empty()) {
        fprintf(stderr, "lobby: no skirmish maps in '%s'\n",
                opt.dir ? opt.dir : "missions/");
        lrc = 1;
    } else {
        const int r = dms_lobby(&menu, &g_skirmishMaps[0],
                                (int)g_skirmishMaps.size(), skirmish_previews(),
                                &lob, &probe);
        printf("LOBBYSHOT|rc=%d|shots=%d|overflow=%d|map=%d(%s)|side=%s|ai=%d|"
               "build=%d|credits=%d|bases=%d|tiberium=%d|crates=%d|super=%d|"
               "units=%d|mode=%s\n",
               r, probe.shots, probe.overflow, lob.map,
               (lob.map >= 0 && lob.map < (int)g_skirmish.size())
                   ? g_skirmish[lob.map].scen.c_str() : "-",
               lob.side ? "Nod" : "GDI", lob.ai_count, lob.build, lob.credits,
               lob.bases, lob.tiberium, lob.crates, lob.superweapons,
               lob.unit_count,
               lob.rally_laps > 0 ? "rally" : lob.gun_game ? "gungame" : "ffa");
        /* The per-seat half of the answer, through the same writer --lobbyplay uses
           so one grep covers both routes and the two cannot drift. --lobbyshot never
           boots a match, so this is the SCREEN's word and nothing more; --lobbyplay
           is where it is checked against the engine's. */
        lobby_report_seats(&lob);
        fflush(stdout);
        if (r != 0 || probe.overflow != 0) lrc = 1;
    }
    dms_close(&menu);
    game_set_audio(NULL);
    audio_boot_shutdown(au);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return lrc;
}

/* --lobbyhost / --lobbyjoin: the two halves of one measurement, and see the flags'
   own comment above for what it is and why it exists. Placed here beside --lobbyshot
   because the joining half needs exactly what that one needs and nothing else: the
   menu shell open (the lobby borrows its window, its surface and its letterbox) and
   the skirmish list scanned. Neither half ever reaches the main menu.

   ONE ARM FOR BOTH ROLES, because the two are read as a pair and a reader who has to
   hold one of them in their head while finding the other in a different file will
   eventually change one and not the other. */
int selftest_lobby_seats(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au)
{
    int lsrc = 0;
    skirmish_scan(opt.dir);
    if (g_skirmishMaps.empty() || mp_map_index(LOBBYSEAT_MAP) < 0) {
        fprintf(stderr, "LOBBYSEAT|FAIL|%s is not in '%s', so there is no room to open\n",
                LOBBYSEAT_MAP, base_dir(opt.dir));
        lsrc = 1;
    } else if (g_lobbyHostMs > 0) {
        /* THE HOST. Every call here is one the lobby screen makes; the only things
           missing are the drawing and START, and START is missing on purpose.

           IT REPORTS ON THE EDGE, not on every poll. A table of eight seats printed
           ten times a second would bury the one line that matters under six thousand
           that say nothing happened, and a line written when the setup CHANGES is the
           room's own account of what reached it, in the order it reached it. The
           final table below is the answer, and it is printed whatever happened: a
           gate that could only read edges would pass a room that changed and changed
           back again. */
        NmSetup hs;
        SK_Lobby hlob;
        SK_State tmp;
        unsigned hscen = 0, t0;
        unsigned char seen_c[NM_MAX_SEATS], seen_s[NM_MAX_SEATS];
        int i;
        sk_init(&tmp, &g_skirmishMaps[0], (int)g_skirmishMaps.size(), NULL);
        tmp.sel = mp_map_index(LOBBYSEAT_MAP);
        sk_result(&tmp, &hlob);
        if (!mp_build_setup(&hs, &hlob, NULL, base_dir(opt.dir), &hscen)) {
            fprintf(stderr, "LOBBYSEAT|FAIL|host|could not describe %s\n", LOBBYSEAT_MAP);
            lsrc = 1;
        } else {
            /* THE ROOM IS NARROWED TO LOBBYSEAT_ROOM SEATS, which is the same room a
               host makes by setting the seats it does not want to BLOCK. See the
               constant: an eight seat room has every colour spoken for. */
            hs.seats = (unsigned char)LOBBYSEAT_ROOM;
            for (i = LOBBYSEAT_ROOM; i < NM_MAX_SEATS; i++) {
                hs.mode[i] = NM_SEAT_BLOCK;
                hs.is_ai[i] = 0;
            }
            if (!nm_lobby_host(NM_PORT_DEFAULT, &hs, mp_brain_abi(opt.dylib), hscen,
                               LOBBYSEAT_ROOM, "G211", NULL)) {
                fprintf(stderr, "LOBBYSEAT|FAIL|host|%s\n", nm_lobby_error());
                lsrc = 1;
            } else {
                printf("LOBBYSEAT|host|open|map=%s|seats=%d\n", hs.scenario,
                       (int)hs.seats);
                fflush(stdout);
                /* 0xFF is not a colour and not a start, so the first pass through the
                   loop prints the whole table as the room opened it. That baseline is
                   evidence too: it is what says seat 1 began on colour 1 with no
                   start, which is what makes the picks below non-defaults. */
                for (i = 0; i < NM_MAX_SEATS; i++) { seen_c[i] = 0xFF; seen_s[i] = 0xFF; }
                t0 = SDL_GetTicks();
                while (SDL_GetTicks() - t0 < (unsigned)g_lobbyHostMs) {
                    const NmSetup* ns;
                    nm_lobby_poll();
                    ns = nm_lobby_setup();
                    for (i = 0; i < NM_MAX_SEATS; i++) {
                        if (ns->colour[i] == seen_c[i] && ns->start[i] == seen_s[i])
                            continue;
                        seen_c[i] = ns->colour[i];
                        seen_s[i] = ns->start[i];
                        printf("LOBBYSEAT|host|seat=%d|colour=%d|start=%d|mode=%d|taken=%d\n",
                               i, (int)ns->colour[i],
                               (ns->start[i] == OPENCNC3D_START_RANDOM) ? -1 : (int)ns->start[i],
                               (int)ns->mode[i], nm_lobby_seat_taken(i));
                        fflush(stdout);
                    }
                    SDL_Delay(10);
                }
                {
                    const NmSetup* ns = nm_lobby_setup();
                    for (i = 0; i < NM_MAX_SEATS; i++)
                        printf("LOBBYSEAT|hostfinal|seat=%d|colour=%d|start=%d|mode=%d\n",
                               i, (int)ns->colour[i],
                               (ns->start[i] == OPENCNC3D_START_RANDOM) ? -1 : (int)ns->start[i],
                               (int)ns->mode[i]);
                }
                printf("LOBBYSEAT|host|done\n");
                fflush(stdout);
                nm_lobby_cancel();
            }
        }
    } else {
        /* THE JOINER, AND THE REAL SCREEN. */
        DMS_LobbyProbe probe;
        DMS_LobbyStep script[LOBBYSEAT_STEPS];
        SK_Lobby jlob;
        const NmSetup* ns;
        unsigned t0;
        int seat = -1, n = 0, lr = 0;
        if (!nm_lobby_join("127.0.0.1", NM_PORT_DEFAULT, mp_brain_abi(opt.dylib),
                           mp_scen_hash(base_dir(opt.dir), LOBBYSEAT_MAP), NULL)) {
            fprintf(stderr, "LOBBYSEAT|FAIL|join|%s\n", nm_lobby_error());
            lsrc = 1;
        } else {
            /* SEATED FIRST, THEN THE SCREEN, and the order is not tidiness. The row
               the script has to reach is the seat the HOST hands out, which nothing on
               this machine knows until the first WELCOME lands. A script built before
               that would click row 0 -- the host's own -- be refused for entirely the
               right reason, and prove nothing while looking like it ran. */
            printf("LOBBYSEAT|join|asked\n");
            fflush(stdout);
            t0 = SDL_GetTicks();
            while (SDL_GetTicks() - t0 < (unsigned)g_lobbyJoinMs) {
                const int ls = nm_lobby_poll();
                if (nm_lobby_seat() >= 0) break;
                if (ls == NM_LOBBY_REFUSED || ls == NM_LOBBY_FAILED) break;
                SDL_Delay(10);
            }
            seat = nm_lobby_seat();
            if (seat < 1) {
                /* SEAT 0 IS THE HOST'S AND -1 IS NOBODY'S: either way this process is
                   not a joiner and anything it did to a row would be a different
                   test. Said by name rather than measured as a silent zero. */
                fprintf(stderr, "LOBBYSEAT|FAIL|join|never seated (seat=%d): %s\n",
                        seat, nm_lobby_error());
                nm_lobby_cancel();
                lsrc = 1;
            }
        }
        if (lsrc == 0) {
            ns = nm_lobby_setup();
            printf("LOBBYSEAT|join|seat=%d|was-colour=%d|was-start=%d"
                   "|want-colour=%d|want-start=%d\n",
                   seat, (int)ns->colour[seat],
                   (ns->start[seat] == OPENCNC3D_START_RANDOM) ? -1 : (int)ns->start[seat],
                   LOBBYSEAT_COLOUR, LOBBYSEAT_START);
            fflush(stdout);
            /* THE SCRIPT, BUILT HERE RATHER THAN WRITTEN OUT, because the seat is only
               now known. Three clicks and two Escapes: open my own row's drop down,
               take a colour, take a start, shut the drop down, wait, leave. The first
               Escape is its own small assertion -- if the drop down ever stopped being
               modal it would leave the LOBBY instead and the run would end early with
               no report at all. */
            memset(script, 0, sizeof script);
            script[n].item = SK_ROW_ITEM(seat);              script[n].fx = 500; script[n].fy = 500; n++;
            script[n].item = SK_COLOUR_ITEM(LOBBYSEAT_COLOUR); script[n].fx = 500; script[n].fy = 500; n++;
            script[n].item = SK_START_ITEM(LOBBYSEAT_START);  script[n].fx = 500; script[n].fy = 500; n++;
            script[n].key = SDLK_ESCAPE; n++;   /* shuts the drop down, NOT the lobby */
            /* THE SETTLE. F13 is a key dms_lobby_key does not translate, so each of
               these costs a frame and changes nothing -- which is exactly what is
               wanted: time, spent inside the real loop, with the real poll running. */
            while (n < LOBBYSEAT_STEPS - 1) { script[n].key = SDLK_F13; n++; }
            script[n].key = SDLK_ESCAPE; n++;   /* and now the lobby: the way out */
            memset(&probe, 0, sizeof probe);
            probe.script = script;
            probe.steps = n;
            memset(&jlob, 0, sizeof jlob);
            lr = dms_lobby_net(&menu, &g_skirmishMaps[0], (int)g_skirmishMaps.size(),
                               skirmish_previews(), &jlob, &probe, 2);
            /* WHAT THE ROOM SAYS MY ROW IS, read after the screen has closed. This is
               this peer's copy of the HOST's setup -- the last WELCOME it was sent --
               so it is the host's answer coming back, and not this machine's opinion
               of its own click. nm_lobby_cancel drops the socket and the seat on the
               way out and deliberately leaves the setup alone, which is what makes it
               readable from here. */
            ns = nm_lobby_setup();
            printf("LOBBYSEAT|join|left|rc=%d|seat=%d|colour=%d|start=%d|overflow=%d\n",
                   lr, seat, (int)ns->colour[seat],
                   (ns->start[seat] == OPENCNC3D_START_RANDOM) ? -1 : (int)ns->start[seat],
                   probe.overflow);
            printf("LOBBYSEAT|join|done\n");
            fflush(stdout);
            if (probe.overflow != 0) lsrc = 1;
        }
    }
    dms_close(&menu);
    game_set_audio(NULL);
    audio_boot_shutdown(au);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return lsrc;
}

int selftest_match_shot(SDL_Window* win, Camp& camp)
{
    /* Eight commanders with unmistakably different numbers, so the sort, the standings
       and the colours are all being exercised rather than merely drawn. EIGHT, the worst
       case, on purpose: a shot of a two player game proves nothing about whether a full
       room still fits, and eight is what the lobby seats. */
    static const CampMatchRow SAMPLE[8] = {
        { "COMMANDER", 0, 41, 12,  7, 9200, 0, 0, 1 },
        { "VEGA",      2, 28,  6, 19, 6100, 0, 0, 0 },
        { "GREINER",   5, 22,  9, 12, 5400, 0, 0, 0 },
        { "MOEBIUS",   4, 17,  3, 25, 4100, 0, 0, 0 },
        { "NIKOOMBA",  3, 12,  1, 31, 2400, 0, 1, 0 },
        { "SEPH",      1,  4,  0, 44,  800, 0, 1, 0 },
        { "GIDEON",    6,  2,  0, 51,  300, 0, 1, 0 },
        { "COMPUTER",  7,  0,  0, 58,    0, 0, 1, 0 },
    };
    static MatchStats ms;
    int i, r, local = -1;
    memset(&ms, 0, sizeof ms);
    ms.valid = 1; ms.nrows = 8; ms.seconds = 1182; ms.net = 1;
    /* --flowside nod draws the board of a commander who played Nod: the side column, the
       score theme and, on the older plate, the medallion follow the player rather than
       the campaign. */
    ms.side = camp_autopilot_side ? 1 : 0;
    snprintf(ms.map, sizeof ms.map, "%s", "GREEN ACRES");
    for (i = 0; i < 8; i++) {
        MatchStatRow* o = &ms.row[i];
        snprintf(o->name, sizeof o->name, "%s", SAMPLE[i].name);
        o->colour = SAMPLE[i].colour;
        o->killed = SAMPLE[i].killed;
        o->razed = SAMPLE[i].razed;
        o->lost = SAMPLE[i].lost;
        o->harvested = SAMPLE[i].harvested;
        o->defeated = SAMPLE[i].defeated;
        o->is_local = SAMPLE[i].is_local;
        o->score = o->killed * 2 + o->razed * 5 + o->harvested / 10;
        /* The rest of each commander's page figures, made to agree with the four
           above: lost split into units and structures, a little more built than lost,
           the beaten with nothing standing at the end. */
        o->units_lost = o->lost * 3 / 4;
        o->structures_lost = o->lost - o->units_lost;
        o->units_built = o->units_lost + 14 - i;
        o->structures_built = o->structures_lost + 9 - i / 2;
        o->army_peak = 26 - 2 * i;
        o->army_end = o->defeated ? 0 : o->army_peak - 6;
        o->structures_end = o->defeated ? 0 : o->structures_built - o->structures_lost + 1;
        o->credits_start = 5000;
        o->credits_end = o->defeated ? 0 : 1800 + 300 * i;
        o->spent = o->credits_start + o->harvested - o->credits_end;
        o->leadership = o->defeated ? 0 : 100 * (o->army_end + o->structures_end)
                        / (o->army_end + o->structures_end + o->lost);
        o->efficiency = 100 * (o->credits_end + 1) / (o->harvested + o->credits_start + 1);
        /* the sides alternate down the sample, starting from the player's own */
        o->faction = (i & 1) ? !ms.side : ms.side;
        o->country = g_ra3dPreview ? (i + 1) & 7 : o->faction;
    }
    /* WHOSE BOARD IT IS. The sample's own commander also leads it, so a result line that
       always said "1st" would pass on it. OPENCNC3D_MATCHSHOT_LOCAL=<row> hands the local
       mark to another row of the sample (1 is VEGA, second on the board; 4 is NIKOOMBA,
       beaten, which makes it a lost match), and "none" takes it away altogether, which
       is the board a machine draws when its own seat's numbers could not be read. */
    {
        const char* who = getenv("OPENCNC3D_MATCHSHOT_LOCAL");
        if (who && *who) {
            const int pick = !strcmp(who, "none") ? -1 : atoi(who);
            for (i = 0; i < 8; i++) ms.row[i].is_local = (i == pick);
        }
    }
    /* HOW MANY COMMANDERS. OPENCNC3D_MATCHSHOT_ROWS=<n> keeps the first n of the
       sample (2 to 8), for the boards a smaller room draws. */
    {
        const char* rows = getenv("OPENCNC3D_MATCHSHOT_ROWS");
        if (rows && *rows) {
            const int n = atoi(rows);
            if (n >= 2 && n <= 8) ms.nrows = n;
        }
    }
    /* AND THE MATCH OVER TIME: forty-eight samples five seconds apart (four minutes),
       each line shaped differently and ending on the row's own figures, the beaten
       losing their army and base before the end, so the graph has something to say. */
    ms.timeline.count = 48;
    ms.timeline.interval = 75;
    for (i = 0; i < 8; i++) {
        const MatchStatRow* o = &ms.row[i];
        for (int k = 0; k < 48; k++) {
            const double t = k / 47.0;
            const double grow = pow(t, 1.0 + 0.25 * i);
            const double end = o->defeated ? (t < 0.75 ? 1.0 : (1.0 - t) * 4.0) : 1.0;
            ms.timeline.v[i][MATCH_S_SCORE][k] = (int32_t)(o->score * grow);
            ms.timeline.v[i][MATCH_S_ARMY][k] = (int32_t)((4 + o->army_peak * sin(3.1416 * (0.15 + 0.7 * t))) * end);
            ms.timeline.v[i][MATCH_S_STRUCTURES][k] = (int32_t)((1 + (o->structures_built + 1) * sqrt(t)) * end);
            ms.timeline.v[i][MATCH_S_HARVESTED][k] = (int32_t)(o->harvested * t);
            ms.timeline.v[i][MATCH_S_CREDITS][k] = (int32_t)((o->credits_start + 1500 * sin(6.0 * t + i)) * (0.5 + 0.5 * end));
            ms.timeline.v[i][MATCH_S_KILLS][k] = (int32_t)((o->killed + o->razed) * grow);
        }
    }
    /* The match was won when the local commander is still standing. */
    for (i = 0; i < ms.nrows; i++) if (ms.row[i].is_local) local = i;
    ms.win = local >= 0 && !ms.row[local].defeated;
    if (local >= 0) ms.side = ms.row[local].faction;
    camp_autopilot = 1;
    g_debriefNoWait = 1;
    /* The route a finished match takes (app_match_score), so the picture is the screen a
       player sees: the Enhanced debrief, or with the old menus asked for, Tiberian Dawn's
       older match plate. */
    r = app_match_score(&camp, &ms);
    printf("MATCHSHOT|rc=%d|rows=%d\n", r ? 0 : -1, ms.nrows);
    fflush(stdout);
    camp_close(&camp);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

}  // namespace oc3d
