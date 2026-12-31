/* eyes_edit_popup.cpp -- map editor: popups, viewport and drawing.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void edit_check_run(void)
{
    g_check.clear();
    g_checkErrors = g_checkWarns = 0;
    g_checkRan = true;
    char w[96], y[160];

    /* ---- the world ---- */
    {
        /* Ground only, not occupancy: two buildings on one cell is a shipped-data
           reality in a few missions and the engine copes, but a building standing on
           water is a building the editor would refuse to place and the check should
           say so. The cells come from the type's real occupy list -- PROC is four
           cells inside a 3x2 rectangle, not six. */
        int bad = 0;
        const char* firstBad = "";
        const char* firstLand = "";
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            int it = -1;
            for (int k = 0; k < EDIT_ITEM_N && it < 0; k++)
                if (!strcmp(EDIT_ITEMS[k].code, o.type)) it = k;
            if (it < 0) continue;
            for (int c = 0; c < EDIT_ITEMS[it].n; c++) {
                const int px = o.cx + EDIT_ITEMS[it].dx[c];
                const int py = o.cy + EDIT_ITEMS[it].dy[c];
                if (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH ||
                    !edit_can_build(px, py)) {
                    if (!bad) {
                        firstBad = o.type;
                        firstLand = (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH)
                                  ? "off the map"
                                  : EDIT_LAND_NAME[edit_land_at(px, py)];
                    }
                    bad++;
                    break;
                }
            }
        }
        if (bad) {
            snprintf(w, sizeof w, "%d structure%s stand%s on ground it cannot be built on",
                     bad, bad == 1 ? "" : "s", bad == 1 ? "s" : "");
            snprintf(y, sizeof y, "first is %s, over %s", firstBad, firstLand);
            chk_add(CHK_ERROR, w, y);
        }
    }
    {
        /* THE PLAYABLE RECTANGLE. A 64x64 grid is always the whole map; the rectangle
           inside it is what is actually played, and the border outside is scenery the
           camera never reaches. Anything placed out there exists in the file, costs the
           house its upkeep, and can never be got to. */
        int out = 0, wout = 0, zout = 0;
        const char* firstOut = "";
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING && o.kind != K_UNIT && o.kind != K_INFANTRY) continue;
            if (o.cx >= g_mapX && o.cx < g_mapX + g_mapW &&
                o.cy >= g_mapY && o.cy < g_mapY + g_mapH) continue;
            if (!out) firstOut = o.type;
            out++;
        }
        if (out) {
            snprintf(w, sizeof w, "%d object%s outside the playable area", out,
                     out == 1 ? " is" : "s are");
            snprintf(y, sizeof y, "first is %s -- the played rectangle is %d,%d %dx%d, "
                                  "and nothing outside it can be reached",
                     firstOut, g_mapX, g_mapY, g_mapW, g_mapH);
            chk_add(CHK_WARN, w, y);
        }
        /* Named one at a time rather than counted: which waypoint it is decides whether
           it matters. 25 of the campaign's waypoints sit outside their rectangle, so
           this is uncommon rather than unheard of, and the row has to be specific enough
           to judge. */
        for (int i = 0; i < EDIT_WAYPT_COUNT; i++) {
            const int c = g_waypoint[i];
            if (c < 0) continue;
            const int wx = c % edit_ini_w(), wy = c / edit_ini_w();
            if (wx >= g_mapX && wx < g_mapX + g_mapW &&
                wy >= g_mapY && wy < g_mapY + g_mapH) continue;
            wout++;
            if (wout <= 3) {
                snprintf(w, sizeof w, "%s is outside the playable area",
                         edit_waypoint_label(i));
                snprintf(y, sizeof y, "it is at %d,%d and the played rectangle is "
                                      "%d,%d %dx%d", wx, wy, g_mapX, g_mapY,
                         g_mapW, g_mapH);
                chk_add(CHK_WARN, w, y);
            }
        }
        for (int c = 0; c < edit_ini_cells(); c++) {
            if (g_cellTrig[c] < 0 && g_enhCell[c] < 0) continue;
            const int zx = c % edit_ini_w(), zy = c / edit_ini_w();
            if (zx >= g_mapX && zx < g_mapX + g_mapW &&
                zy >= g_mapY && zy < g_mapY + g_mapH) continue;
            zout++;
        }
        if (zout) {
            snprintf(w, sizeof w, "%d zone cell%s outside the playable area", zout,
                     zout == 1 ? " is" : "s are");
            chk_add(CHK_WARN, w, "nothing can walk into them, so that part of the zone "
                                 "never fires");
        }
    }
    {
        /* THE ECONOMY. A map with no tiberium is a map where a refinery is a building
           that does nothing and a harvester drives in circles, and until this row
           existed the only way to find that out was to PLAY it.

           The worth is the engine's arithmetic rather than an estimate. MapClass::
           Overpass runs as the scenario is read (scenarioini.cpp:489, map.cpp:905) and
           calls CellClass::Tiberium_Adjust, which counts the cell's eight tiberium
           neighbours, sets OverlayData to {0,1,3,4,6,7,8,10,11}[count] and values the
           cell at (OverlayData + 1) * 25 credits (cell.cpp:1901-1934; TIBERIUM_STEP is
           25 and a harvester carries 28 of those steps, type.h:897-899). So a cell
           standing alone is worth 25 and a cell buried inside a field is worth 300, and
           a scatter of single cells is not a small field, it is almost no field at all.

           Counted over every tiberium cell on the grid. The engine's own pass covers the
           playable rectangle bar its last row, so the two agree wherever the tiberium is
           inside the played area, which is the only place it can be harvested from.

           SO THE SUM IS OVER THE PLAYED RECTANGLE and the cells outside it are counted
           apart. Overpass never sizes them and nothing can drive to them, so adding them
           in reported an income the map does not have -- and now that there is a brush,
           painting past the rectangle is an easy thing to do by hand.

           THE RECTANGLE THIS ASKS IS ONE CELL WIDER ON EVERY SIDE than the one Overpass
           walks, and deliberately so. The brain hands the renderer a grown rect --
           CNCMapDataStruct keeps the real one in OriginalMapCell* and widens MapCell* by
           a cell in each direction before returning it (dllinterface.cpp:2925-2941) --
           and g_mapX..g_mapH is that grown one, which is what every other "outside the
           playable area" row in this check already measures against. Staying with it
           keeps the check consistent with itself and errs quiet: a one-cell overhang is
           not worth a row. Measured over the 100 shipped mission files, 81 carry
           tiberium and 3 of those put every one of their seventeen cells outside even
           the grown rect, with no refinery anywhere to want them -- and all three are
           the same map: the first GDI mission, its EB variant, and the copy of it that
           sits in a multiplayer slot, which carry the identical cell list.

           The NEIGHBOUR count still walks the whole grid, exactly as Tiberium_Adjust
           does: a cell on the border of the rectangle is fed by what is beside it
           whether or not that neighbour is playable. */
        static unsigned char tibmap[EDIT_GRID_MAX];
        memset(tibmap, 0, sizeof tibmap);
        for (size_t i = 0; i < g_tib.size(); i++) {
            const int tx = g_tib[i].x, ty = g_tib[i].y;
            if (tx >= 0 && ty >= 0 && tx < g_gridW && ty < g_gridH)
                tibmap[ty * g_gridW + tx] = 1;
        }
        int worth = 0, outside = 0;
        for (size_t i = 0; i < g_tib.size(); i++) {
            const int tx = g_tib[i].x, ty = g_tib[i].y;
            if (tx < 0 || ty < 0 || tx >= g_gridW || ty >= g_gridH) continue;
            if (tx < g_mapX || tx >= g_mapX + g_mapW ||
                ty < g_mapY || ty >= g_mapY + g_mapH) { outside++; continue; }
            int nb = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    if (!dx && !dy) continue;
                    const int px = tx + dx, py = ty + dy;
                    if (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH) continue;
                    if (tibmap[py * g_gridW + px]) nb++;
                }
            worth += (EDIT_TIB_ADJ[nb] + 1) * 25;
        }
        int procs = 0, harvs = 0;
        for (size_t i = 0; i < g_objects.size(); i++) {
            if (!strcmp(g_objects[i].type, "PROC")) procs++;
            else if (!strcmp(g_objects[i].type, "HARV")) harvs++;
        }
        if (g_tib.empty()) {
            if (g_mapIsMulti) {
                chk_add(CHK_ERROR, "no tiberium anywhere on the map",
                        "a skirmish map with no tiberium has no economy: every house is "
                        "stuck on the credits its own section gives it");
            } else if (procs || harvs) {
                snprintf(y, sizeof y, "%d refiner%s and %d harvester%s have nothing to "
                                      "harvest", procs, procs == 1 ? "y" : "ies",
                         harvs, harvs == 1 ? "" : "s");
                chk_add(CHK_ERROR, "no tiberium anywhere on the map", y);
            } else {
                chk_add(CHK_WARN, "no tiberium anywhere on the map",
                        "nothing here can be harvested, so every house lives on the "
                        "credits its own house section gives it");
            }
        } else if (outside == (int)g_tib.size()) {
            /* The same fault as an empty map, arrived at a different way, so it is
               judged the same way: severe when something on the map expects an income,
               and worth saying either way. */
            snprintf(w, sizeof w, "all %d tiberium cells are outside the playable area",
                     outside);
            snprintf(y, sizeof y, "the played rectangle is %d,%d %dx%d; nothing out there "
                                  "is reachable or sized (%d refineries, %d harvesters)",
                     g_mapX, g_mapY, g_mapW, g_mapH, procs, harvs);
            chk_add((g_mapIsMulti || procs || harvs) ? CHK_ERROR : CHK_WARN, w, y);
        } else {
            const int inside = (int)g_tib.size() - outside;
            if (outside) {
                snprintf(w, sizeof w, "%d of %d tiberium cells are outside the playable "
                         "area", outside, (int)g_tib.size());
                snprintf(y, sizeof y, "nothing can drive to them and the engine never "
                                      "sizes them, so the reachable field is the %d "
                                      "credits below", worth);
                chk_add(CHK_WARN, w, y);
            }
            if (worth < 700) {
                snprintf(w, sizeof w, "the map's tiberium is worth %d credits", worth);
                snprintf(y, sizeof y, "%d reachable cell%s, less than the 700 one "
                                      "harvester carries. A cell is sized by its eight "
                                      "neighbours: 25 alone against 300 inside a field",
                         inside, inside == 1 ? "" : "s");
                chk_add(CHK_WARN, w, y);
            }
        }
    }
    {
        /* A start nobody placed is a mission that opens with the camera on cell 0. */
        if (!g_mapIsMulti) {
            if (g_waypoint[EDIT_WAYPT_HOME] < 0)
                chk_add(CHK_ERROR, "no player start",
                        "HOME is unset, so the mission opens on the corner of the map");
        } else {
            int seats = 0;
            for (int i = 0; i < 6; i++) if (g_waypoint[i] >= 0) seats++;
            if (seats < 2) {
                snprintf(w, sizeof w, "%d multiplayer start%s", seats,
                         seats == 1 ? "" : "s");
                chk_add(CHK_ERROR, w, "a skirmish map needs at least two");
            }
        }
    }

    /* ---- the script: rules ---- */
    for (size_t i = 0; i < g_triggers.size(); i++) {
        const EditTrigger& t = g_triggers[i];
        const bool named = trig_action_has_team(t.action);
        if (named && (!t.team[0] || !strcasecmp(t.team, "None"))) {
            snprintf(w, sizeof w, "rule %s names no team", t.name);
            snprintf(y, sizeof y, "its action is %s, which needs one -- it will do nothing",
                     TRIG_ACTION_HUMAN[t.action]);
            chk_add(CHK_ERROR, w, y);
        } else if (named && edit_team_by_name(t.team) < 0) {
            snprintf(w, sizeof w, "rule %s calls up team %s, which does not exist",
                     t.name, t.team);
            snprintf(y, sizeof y, "nothing will happen when it fires");
            chk_add(CHK_ERROR, w, y);
        }
        const bool hasHouse = t.house[0] && strcasecmp(t.house, "None");

        /* An object-routed event with nothing attached can only ever be sprung by a
           cell, and only Player Enters has a cell route. This is the shape of most of
           the campaign's sixteen dead triggers.
         *
         * ATTACKED IS THE EXCEPTION, and this used to call it dead too. HouseClass::
         * Attacked springs EVENT_ATTACKED for every trigger in HouseTriggers[house]
         * (house.cpp:1692-1694), and Read_INI puts a trigger there whenever its House is
         * not None (trigger.cpp:1053). So an Attacked rule with a real house fires when
         * that house is attacked, attached to nothing at all. Discovered and Destroyed
         * really are object-only -- techno.cpp:565/649/3142/3145/3148 are all
         * Trigger->Spring(..., this) -- so they keep the error. */
        if (trig_event_reads_tag(t.event) && t.event != 1 &&
            edit_tagged_count((int)i) == 0 && !(t.event == 3 && hasHouse)) {
            snprintf(w, sizeof w, "rule %s waits on %s and is attached to nothing",
                     t.name, TRIG_EVENT_HUMAN[t.event]);
            snprintf(y, sizeof y, "%s", t.event == 3
                     ? "give it a house, or tag the objects it should watch"
                     : "tag the objects it should watch, or it can never fire");
            chk_add(CHK_ERROR, w, y);
        }

        /* A HOUSE-ROUTED EVENT WITH NO HOUSE. Spring's house arm opens with
           "if (event != Event || house != House) return false", and HouseClass::AI only
           ever passes a real house -- so House=None on one of these is a rule nothing
           can ever match. The editor's own house cycler offers None, which is how a map
           acquires one; no shipped mission has any. */
        if (trig_event_reads_house(t.event) && !hasHouse) {
            snprintf(w, sizeof w, "rule %s has no house", t.name);
            snprintf(y, sizeof y, "%s is house-routed, and nothing matches None -- it "
                                  "can never fire", TRIG_EVENT_HUMAN[t.event]);
            chk_add(CHK_ERROR, w, y);
        }

        /* AND THE ONE THAT CRASHES. The object route runs
           "HouseClass::As_Pointer(House)->Begin_Production()" with no null check
           (trigger.cpp:482-484), and As_Pointer returns 0 for HOUSE_NONE
           (house.cpp:180-188). An object-routed rule with House=None and this action
           takes the engine down the moment it springs. */
        if (t.action == 3 && !hasHouse && trig_event_reads_tag(t.event)) {
            snprintf(w, sizeof w, "rule %s starts production for nobody", t.name);
            chk_add(CHK_ERROR, w, "the engine dereferences a null house here and dies -- "
                                  "give it a house");
        }
        if (t.event == 1 && edit_zone_cells((int)i) == 0 &&
            edit_tagged_count((int)i) == 0) {
            snprintf(w, sizeof w, "rule %s waits for a player to arrive somewhere",
                     t.name);
            snprintf(y, sizeof y, "but has no zone painted and no object tagged");
            chk_add(CHK_ERROR, w, y);
        }
        if (!trig_event_reads_zone(t.event) && edit_zone_cells((int)i) > 0) {
            snprintf(w, sizeof w, "rule %s has a zone its event ignores", t.name);
            snprintf(y, sizeof y, "%s is not cell-routed; the painted cells do nothing",
                     TRIG_EVENT_HUMAN[t.event]);
            chk_add(CHK_WARN, w, y);
        }
        if (!trig_event_reads_tag(t.event) && edit_tagged_count((int)i) > 0) {
            snprintf(w, sizeof w, "rule %s has tagged objects its event ignores", t.name);
            snprintf(y, sizeof y, "%s is house-routed; the tags do nothing",
                     TRIG_EVENT_HUMAN[t.event]);
            chk_add(CHK_WARN, w, y);
        }
        /* Destroy-trigger actions double-delete in the engine when the target exists:
           Spring calls Remove(), which ends in delete this, and then deletes it again
           (trigger.cpp:438-444). */
        if (t.action >= 12 && t.action <= 14) {
            static const char* TGT[3] = { "XXXX", "YYYY", "ZZZZ" };
            const int tgt = edit_trigger_by_name(TGT[t.action - 12]);
            if (tgt < 0) {
                snprintf(w, sizeof w, "rule %s cancels %s, which does not exist",
                         t.name, TGT[t.action - 12]);
                chk_add(CHK_WARN, w, "the action will do nothing");
            }
        }
        if (t.event == 16 && (t.data < 0 || t.data >= EDIT_STRUCT_N)) {
            snprintf(w, sizeof w, "rule %s fires on building %d, which is not a building",
                     t.name, t.data);
            chk_add(CHK_ERROR, w, "it can never fire");
        }
    }

    /* ---- the script: teams ---- */
    for (size_t i = 0; i < g_teams.size(); i++) {
        const EditTeam& T = g_teams[i];
        /* A team with no orders is only broken if something CREATES it. Delivered as
           reinforcements it is the normal shape -- SCG01EA's GDIR1 and GDIR2 are two
           of about forty in the campaign -- because Do_Reinforcements drops the members
           and they act on their own from there. Created by a rule, the same team runs
           out of orders on its first tick and disbands (team.cpp:491-494). */
        int usedCreate = 0, usedAny = 0;
        for (size_t k = 0; k < g_triggers.size(); k++) {
            if (strcasecmp(g_triggers[k].team, T.name)) continue;
            usedAny++;
            if (g_triggers[k].action == 4) usedCreate++;   /* Create Team */
        }
        if (!T.nmission && usedCreate) {
            snprintf(w, sizeof w, "team %s is created with no orders", T.name);
            chk_add(CHK_ERROR, w, "it runs out on its first tick and disbands; only a "
                                  "reinforcement team can go without orders");
        }
        /* "Never used" means nothing can create it AT ALL. A team no rule names can
           still be raised by the AI on its own: Suggested_New_Team's gate for a
           non-autocreate type is simply "live count < MaxAllowed" (teamtype.cpp:870),
           so any positive cap is a way in. Only a team with no rule, no autocreate and
           a cap of zero is unreachable. */
        if (!usedAny && !T.autocreate && T.maxallowed == 0) {
            snprintf(w, sizeof w, "team %s can never be created", T.name);
            chk_add(CHK_WARN, w, "no rule names it, it is not autocreate, and it allows "
                                 "none at once");
        }
        /* NOT flagged: a team that does not end in Loop. It disbands when it finishes,
           which is normal -- 14 of SCG09EA's 18 teams do exactly that -- and saying so
           on every one buries the rows that matter. */
        if (!T.nclass) {
            snprintf(w, sizeof w, "team %s has no members", T.name);
            chk_add(CHK_ERROR, w, "nothing can be recruited into it");
        }
        for (int m = 0; m < T.nmission; m++) {
            const int k = T.mis[m].mission, a = T.mis[m].arg;
            if (TEAM_MIS_ARG[k] == 1 && a < 0) {
                /* team.cpp:475 tests "Argument < WAYPT_COUNT" and a negative passes it,
                   so the engine indexes Scen.Waypoint[-65]. That is a read off the front
                   of the array, not a missing waypoint. SCB21EA ships two of them. */
                snprintf(w, sizeof w, "team %s order %d uses waypoint %d", T.name, m, a);
                chk_add(CHK_ERROR, w, "a negative index reads off the front of the "
                                      "waypoint array; the engine does not check");
            } else if (TEAM_MIS_ARG[k] == 1 && (a >= EDIT_WAYPT_COUNT ||
                                                g_waypoint[a] < 0)) {
                snprintf(w, sizeof w, "team %s order %d goes to waypoint %d", T.name, m, a);
                chk_add(CHK_ERROR, w, "that waypoint is not placed on this map, so the "
                                      "team is sent to nowhere");
            }
            if (TEAM_MIS_ARG[k] == 3 && (a < 0 || a >= T.nmission)) {
                snprintf(w, sizeof w, "team %s loops back to order %d", T.name, a);
                chk_add(CHK_ERROR, w, "there is no such order in its list");
            }
        }
        char probe[512];
        if (edit_team_line(T, probe, sizeof probe) >= TEAM_LINE_MAX) {
            snprintf(w, sizeof w, "team %s is too long to save", T.name);
            chk_add(CHK_ERROR, w, "the engine reads a team into a 255-byte buffer and "
                                  "a longer one smashes its stack");
        }
        /* MaxAllowed 0 on its own is normal and not flagged: a rule creates its team
           inside a ScenarioInit bracket, which bypasses the cap entirely
           (teamtype.cpp:812-818). What contradicts itself is AUTOCREATE with a cap of
           zero -- the flag says "let the AI raise this once alerted" and the cap says
           "never", and Suggested_New_Team reads the cap. */
        if (T.maxallowed == 0 && T.autocreate) {
            snprintf(w, sizeof w, "team %s is autocreate but allows none at once", T.name);
            chk_add(CHK_WARN, w, "the AI is told to raise it and then told it may have "
                                 "zero, so it never will");
        }
    }

    /* ---- the script: Enhanced ---- */
    for (size_t i = 0; i < g_enh.size(); i++) {
        const EnhRule& R = g_enh[i];
        if (!R.nclause) {
            snprintf(w, sizeof w, "Enhanced rule %s has no conditions", R.name);
            chk_add(CHK_ERROR, w, "it can never become true");
        }
        if (!R.carrier[0]) {
            snprintf(w, sizeof w, "Enhanced rule %s has no carrier", R.name);
            chk_add(CHK_ERROR, w, "its conditions are watched and nothing happens");
        } else {
            const int ci = edit_trigger_by_name(R.carrier);
            if (ci < 0) {
                snprintf(w, sizeof w, "Enhanced rule %s names carrier %s, which is gone",
                         R.name, R.carrier);
                chk_add(CHK_ERROR, w, "nothing will happen when it fires");
            } else if (g_triggers[ci].event != 0) {
                snprintf(w, sizeof w, "carrier %s has an event of its own", R.carrier);
                snprintf(y, sizeof y, "%s -- so the engine will fire it too, and the "
                                      "action happens twice",
                         TRIG_EVENT_HUMAN[g_triggers[ci].event]);
                chk_add(CHK_ERROR, w, y);
            }
        }
        for (int c = 0; c < R.nclause; c++) {
            const EnhClause& C = R.clause[c];
            if (C.kind == ENH_ZONE && enh_zone_cells((int)i) == 0) {
                snprintf(w, sizeof w, "Enhanced rule %s watches a zone with no cells",
                         R.name);
                chk_add(CHK_ERROR, w, "paint one, or the condition is never true");
            }
            if (C.kind == ENH_FIRED) {
                const int ti = edit_trigger_by_name(C.name);
                if (ti < 0) {
                    snprintf(w, sizeof w, "Enhanced rule %s waits on rule %s, which does "
                                          "not exist", R.name, C.name);
                    chk_add(CHK_ERROR, w, "the condition can never become true");
                } else if (g_triggers[ti].persist == 2) {
                    snprintf(w, sizeof w, "Enhanced rule %s waits on %s, which is "
                                          "persistent", R.name, C.name);
                    chk_add(CHK_ERROR, w, "a persistent rule never leaves the game, so "
                                          "this can never become true");
                }
            }
        }
        char probe[512];
        if (enh_rule_line(R, probe, sizeof probe) >= ENH_LINE_MAX) {
            snprintf(w, sizeof w, "Enhanced rule %s is too long to save", R.name);
            chk_add(CHK_ERROR, w, "split it and join the halves with a counter");
        }
    }
    /* A carrier with no rule pointing at it is inert -- the mirror of the check above. */
    for (size_t i = 0; i < g_triggers.size(); i++) {
        if (g_triggers[i].event != 0) continue;
        bool claimed = false;
        for (size_t k = 0; k < g_enh.size() && !claimed; k++)
            if (!strcasecmp(g_enh[k].carrier, g_triggers[i].name)) claimed = true;
        if (!claimed) {
            snprintf(w, sizeof w, "rule %s has no event", g_triggers[i].name);
            chk_add(CHK_WARN, w, "nothing in the engine springs a rule whose event is "
                                 "None, and no Enhanced rule claims it");
        }
    }

    if (!g_enh.empty()) {
        snprintf(w, sizeof w, "this map uses %d Enhanced rule%s", (int)g_enh.size(),
                 g_enh.size() == 1 ? "" : "s");
        chk_add(CHK_OK, w, "it will only run in OpenCNC3D; the 1995 engine would skip them");
    }
    if (!g_checkErrors && !g_checkWarns)
        chk_add(CHK_OK, "nothing wrong found",
                "every rule can fire, every team can run, every start is placed");
}

void eui_pop_anchor_row(int fbw, int fbh, int row)
{
    EuiLayout L;
    eui_layout(fbw, fbh, &L);
    float x, y, w, h;
    eui_script_row_rect(&L, row, &x, &y, &w, &h);
    g_popAX = x;
    g_popAY = y + h + 2 * L.s;
    g_popAW = w;
}

/* TRUE if the row opened a picker; false means the row keeps its old click behaviour. */
bool eui_open_row_popup(int row, int fbw, int fbh)
{
    const bool teams = (g_scriptView == 1), enh = (g_scriptView == 2);
    eui_pop_close();

    if (!teams && !enh) {
        if (g_trigSel < 0 && row >= 2) return false;
        const EditTrigger* t = g_trigSel >= 0 ? &g_triggers[g_trigSel] : NULL;
        if (row == 2) {
            g_popKind = POP_EVENT; g_popCtx = g_trigSel; g_popCur = t->event;
            for (int i = 0; i < TRIG_EVENT_N; i++)
                eui_pop_add(TRIG_EVENT_HUMAN[i], TRIG_EVENT[i], i);
        } else if (row == 3) {
            g_popKind = POP_ACTION; g_popCtx = g_trigSel; g_popCur = t->action;
            for (int i = 0; i < TRIG_ACTION_N; i++)
                eui_pop_add(TRIG_ACTION_HUMAN[i], TRIG_ACTION[i], i);
        } else if (row == 4 && t->event == 16) {
            g_popKind = POP_STRUCT; g_popCtx = g_trigSel; g_popCur = t->data;
            for (int i = 0; i < EDIT_STRUCT_N; i++)
                eui_pop_add(trig_struct_name(i), EDIT_STRUCT_CODE[i], i);
        } else if (row == 5) {
            static const char* H[4] = { "GoodGuy", "BadGuy", "Neutral", "None" };
            g_popKind = POP_RULEHOUSE; g_popCtx = g_trigSel;
            g_popCur = 3;
            for (int k = 0; k < 4; k++) if (!strcasecmp(t->house, H[k])) g_popCur = k;
            for (int k = 0; k < 4; k++)
                eui_pop_add(H[k], t->event == 1 && k < 3 ? "their units trip it" : "", k);
        } else if (row == 6) {
            if (!trig_action_has_team(t->action)) {
                edit_toast(EUI_FAINT, "THIS ACTION HAS NO TEAM",
                           TRIG_ACTION_HUMAN[t->action]);
                return true;               /* claimed: do not fall back to cycling */
            }
            g_popKind = POP_TEAM; g_popCtx = g_trigSel;
            g_popCur = edit_team_by_name(t->team);
            eui_pop_add("none", "no team", -1);
            for (size_t k = 0; k < g_teams.size(); k++) {
                char roster[64];
                eui_team_roster(g_teams[k], roster, sizeof roster);
                eui_pop_add(g_teams[k].name, roster, (int)k);
            }
            eui_pop_add("+ new team", "make one and connect it", -2);
        } else if (row == 7) {
            /* The same correction as the rule card. Status 1 springs ONCE, after
               every tagged object has triggered it, because the engine counts the
               attachments down and fires on the last one. All three of these change
               what a mission does, and the detail column was sitting empty, so each
               one now states the consequence rather than leaving the label to carry
               it alone. */
            static const char* P[3] = { "once only", "once, when all tagged",
                                        "every time it happens" };
            static const char* PD[3] = { "then the rule leaves", "not once per object",
                                         "the rule never leaves" };
            g_popKind = POP_PERSIST; g_popCtx = g_trigSel; g_popCur = t->persist;
            for (int k = 0; k < 3; k++) eui_pop_add(P[k], PD[k], k);
        } else return false;
        eui_pop_anchor_row(fbw, fbh, row);
        return true;
    }

    if (teams) {
        if (g_teamSel < 0 && row >= 2) return false;
        EditTeam* T = g_teamSel >= 0 ? &g_teams[g_teamSel] : NULL;
        if (row == 2) {
            static const char* H[8] = { "GoodGuy", "BadGuy", "Neutral", "Special",
                                        "Multi1", "Multi2", "Multi3", "Multi4" };
            g_popKind = POP_TEAMHOUSE; g_popCtx = g_teamSel;
            g_popCur = 0;
            for (int k = 0; k < 8; k++) if (!strcasecmp(T->house, H[k])) g_popCur = k;
            for (int k = 0; k < 8; k++)
                eui_pop_add(H[k], k >= 4 ? "a multiplayer seat" : "", k);
        } else if (row == 4) {
            if (g_teamMember >= T->nclass) return false;
            g_popKind = POP_MEMBERTYPE; g_popCtx = g_teamSel;
            g_popCur = edit_team_type_index(T->cls[g_teamMember].code);
            for (int i = 0; i < edit_team_type_n(); i++) {
                const char* code = edit_team_type_at(i);
                const char* nm = code;
                for (int k = 0; k < EDIT_ITEM_N; k++)
                    if (!strcmp(EDIT_ITEMS[k].code, code)) { nm = EDIT_ITEMS[k].name; break; }
                eui_pop_add(nm, code, i);
            }
        } else if (row == 8) {
            if (g_teamOrder < 0 || g_teamOrder >= T->nmission) return false;
            static const char* AM[5] = { "runs for N x 6 seconds", "goes to a waypoint",
                                         "goes to a raw cell", "jumps back to an order",
                                         "raw target value" };
            g_popKind = POP_ORDERTYPE; g_popCtx = g_teamSel;
            g_popCur = T->mis[g_teamOrder].mission;
            for (int i = 0; i < TEAM_MIS_N; i++)
                eui_pop_add(TEAM_MIS[i], AM[TEAM_MIS_ARG[i]], i);
        } else if (row == 9 && g_teamOrder >= 0 && g_teamOrder < T->nmission &&
                   TEAM_MIS_ARG[T->mis[g_teamOrder].mission] == 1) {
            /* A waypoint argument picks from the waypoints that EXIST, each with its
               cell, and says which ones are not placed instead of offering a number
               that sends the team to nowhere -- the mission check's commonest error. */
            g_popKind = POP_ORDERARG; g_popCtx = g_teamSel;
            g_popCur = T->mis[g_teamOrder].arg;
            for (int i = 0; i < EDIT_WAYPT_COUNT; i++) {
                char lbl[48], det[48];
                snprintf(lbl, sizeof lbl, "%s", edit_waypoint_label(i));
                if (g_waypoint[i] >= 0)
                    snprintf(det, sizeof det, "at %d,%d", g_waypoint[i] % edit_ini_w(),
                             g_waypoint[i] / edit_ini_w());
                else
                    snprintf(det, sizeof det, "NOT PLACED");
                eui_pop_add(lbl, det, i);
            }
        } else if (row == 9 && g_teamOrder >= 0 && g_teamOrder < T->nmission &&
                   TEAM_MIS_ARG[T->mis[g_teamOrder].mission] == 3) {
            /* A Loop target picks from the team's own order list, drawn as the list. */
            g_popKind = POP_ORDERARG; g_popCtx = g_teamSel;
            g_popCur = T->mis[g_teamOrder].arg;
            for (int i = 0; i < T->nmission; i++) {
                char lbl[64];
                snprintf(lbl, sizeof lbl, "order %d: %s %d", i,
                         TEAM_MIS[T->mis[i].mission], T->mis[i].arg);
                eui_pop_add(lbl, i == g_teamOrder ? "this order" : "", i);
            }
        } else return false;
        eui_pop_anchor_row(fbw, fbh, row);
        return true;
    }

    /* enhanced */
    if (g_enhSel < 0 && row >= 2) return false;
    EnhRule* R = g_enhSel >= 0 ? &g_enh[g_enhSel] : NULL;
    const int cs = (R && g_enhClause >= 0 && g_enhClause < R->nclause) ? g_enhClause : -1;
    if (row == 5 && cs >= 0) {
        g_popKind = POP_ENH_CLAUSE; g_popCtx = g_enhSel;
        g_popCur = R->clause[cs].kind;
        for (int i = 0; i < ENH_CLAUSE_N; i++)
            eui_pop_add(ENH_SHAPE[i].human, ENH_CLAUSE[i], i);
    } else if (row == 7 && cs >= 0 && ENH_SHAPE[R->clause[cs].kind].house) {
        static const char* H[4] = { "GoodGuy", "BadGuy", "Neutral", "Special" };
        g_popKind = POP_ENH_HOUSE; g_popCtx = g_enhSel;
        g_popCur = 0;
        for (int k = 0; k < 4; k++) if (!strcasecmp(R->clause[cs].house, H[k])) g_popCur = k;
        for (int k = 0; k < 4; k++) eui_pop_add(H[k], "", k);
    } else if (row == 8 && cs >= 0 && ENH_SHAPE[R->clause[cs].kind].name) {
        g_popKind = POP_ENH_NAME; g_popCtx = g_enhSel;
        g_popCur = -1;
        const EnhClause* C = &R->clause[cs];
        if (C->kind == ENH_TYPE) {
            for (int i = 0; i < EDIT_ITEM_N; i++) {
                if (!strcasecmp(EDIT_ITEMS[i].code, C->name)) g_popCur = i;
                eui_pop_add(EDIT_ITEMS[i].name, EDIT_ITEMS[i].code, i);
            }
        } else if (C->kind == ENH_FIRED) {
            for (size_t i = 0; i < g_triggers.size(); i++) {
                if (!strcasecmp(g_triggers[i].name, C->name)) g_popCur = (int)i;
                eui_pop_add(g_triggers[i].name,
                            g_triggers[i].persist == 2 ? "persistent: never true"
                                                       : TRIG_EVENT[g_triggers[i].event],
                            (int)i);
            }
        } else {   /* a counter */
            int v = 0;
            std::vector<std::string> names;
            for (size_t i = 0; i < g_enh.size(); i++)
                for (int e = 0; e < g_enh[i].neffect; e++) {
                    bool got = false;
                    for (size_t k = 0; k < names.size(); k++)
                        if (!strcasecmp(names[k].c_str(), g_enh[i].effect[e].name)) got = true;
                    if (!got) names.push_back(g_enh[i].effect[e].name);
                }
            for (size_t k = 0; k < names.size(); k++) {
                if (!strcasecmp(names[k].c_str(), C->name)) g_popCur = v;
                eui_pop_add(names[k].c_str(), "a counter", v++);
            }
            char fresh[16];
            snprintf(fresh, sizeof fresh, "c%d", (int)g_enh.size());
            eui_pop_add(fresh, "a new counter", v);
        }
    } else return false;
    eui_pop_anchor_row(fbw, fbh, row);
    return true;
}

/* One pick, applied. Values were captured with the list, so the switch is small. */
void eui_pop_apply(int idx)
{
    if (idx < 0 || idx >= (int)g_popItems.size()) { eui_pop_close(); return; }
    const int v = g_popItems[idx].value;
    const char* label = g_popItems[idx].label;
    switch (g_popKind) {
    case POP_EVENT:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            g_triggers[g_popCtx].event = v;
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ACTION:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            g_triggers[g_popCtx].action = v;
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_STRUCT:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            g_triggers[g_popCtx].data = v;
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_RULEHOUSE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            snprintf(g_triggers[g_popCtx].house, sizeof g_triggers[0].house, "%s", label);
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_TEAM:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            EditTrigger& t = g_triggers[g_popCtx];
            if (v == -2) {
                edit_team_row(0, false);       /* makes one and selects it */
                if (g_teamSel >= 0)
                    snprintf(t.team, sizeof t.team, "%s", g_teams[g_teamSel].name);
            } else if (v < 0) {
                snprintf(t.team, sizeof t.team, "None");
            } else if (v < (int)g_teams.size()) {
                snprintf(t.team, sizeof t.team, "%s", g_teams[v].name);
            }
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_PERSIST:
        if (g_popCtx >= 0 && g_popCtx < (int)g_triggers.size()) {
            g_triggers[g_popCtx].persist = v;
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_TEAMHOUSE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_teams.size()) {
            snprintf(g_teams[g_popCtx].house, sizeof g_teams[0].house, "%s", label);
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_MEMBERTYPE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_teams.size() &&
            g_teamMember < g_teams[g_popCtx].nclass) {
            snprintf(g_teams[g_popCtx].cls[g_teamMember].code,
                     sizeof g_teams[0].cls[0].code, "%s", edit_team_type_at(v));
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ORDERTYPE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_teams.size() &&
            g_teamOrder >= 0 && g_teamOrder < g_teams[g_popCtx].nmission) {
            g_teams[g_popCtx].mis[g_teamOrder].mission = v;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ORDERARG:
        if (g_popCtx >= 0 && g_popCtx < (int)g_teams.size() &&
            g_teamOrder >= 0 && g_teamOrder < g_teams[g_popCtx].nmission) {
            g_teams[g_popCtx].mis[g_teamOrder].arg = v;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ENH_CLAUSE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_enh.size() &&
            g_enhClause >= 0 && g_enhClause < g_enh[g_popCtx].nclause) {
            EnhClause* C = &g_enh[g_popCtx].clause[g_enhClause];
            C->kind = (unsigned char)v;
            if (ENH_SHAPE[v].house && !C->house[0])
                snprintf(C->house, sizeof C->house, "BadGuy");
            if (ENH_SHAPE[v].name && !C->name[0])
                snprintf(C->name, sizeof C->name, v == ENH_TYPE ? "HAND" : "n");
            g_enhDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ENH_HOUSE:
        if (g_popCtx >= 0 && g_popCtx < (int)g_enh.size() &&
            g_enhClause >= 0 && g_enhClause < g_enh[g_popCtx].nclause) {
            snprintf(g_enh[g_popCtx].clause[g_enhClause].house,
                     sizeof g_enh[0].clause[0].house, "%s", label);
            g_enhDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_ENH_NAME:
        if (g_popCtx >= 0 && g_popCtx < (int)g_enh.size() &&
            g_enhClause >= 0 && g_enhClause < g_enh[g_popCtx].nclause) {
            EnhClause* C = &g_enh[g_popCtx].clause[g_enhClause];
            if (C->kind == ENH_TYPE && v >= 0 && v < EDIT_ITEM_N)
                snprintf(C->name, sizeof C->name, "%s", EDIT_ITEMS[v].code);
            else if (C->kind == ENH_FIRED && v >= 0 && v < (int)g_triggers.size())
                snprintf(C->name, sizeof C->name, "%s", g_triggers[v].name);
            else
                snprintf(C->name, sizeof C->name, "%s", label);
            g_enhDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_CARRIER:
        if (g_popCtx >= 0 && g_popCtx < (int)g_enh.size()) {
            if (v == -2) {
                /* make the carrier here, the same pair ADD RULE makes: an ordinary
                   trigger with event None, which only this rule will ever fire */
                EditTrigger t2;
                memset(&t2, 0, sizeof t2);
                enh_new_carrier(t2.name, sizeof t2.name);
                t2.event = 0;
                t2.action = 4;
                snprintf(t2.house, sizeof t2.house, "BadGuy");
                snprintf(t2.team, sizeof t2.team, "None");
                g_triggers.push_back(t2);
                g_trigDirty = true;
                snprintf(g_enh[g_popCtx].carrier, sizeof g_enh[0].carrier, "%s", t2.name);
            } else {
                int carriers[64];
                const int nc = enh_carrier_list(carriers, 64);
                if (v >= 0 && v < nc)
                    snprintf(g_enh[g_popCtx].carrier, sizeof g_enh[0].carrier, "%s",
                             g_triggers[carriers[v]].name);
            }
            g_enhDirty = true;
            edit_trace_invalidate();
        }
        break;
    case POP_WIREDROP:
        /* handled where the wire was dropped; see the release handler */
        break;
    default: break;
    }
    eui_pop_close();
}

/* Open typed entry for a numeric row, seeded with the current value in HUMAN units --
   Time is typed in minutes because that is how the row displays it. Returns false when
   the row is not numeric so the caller can fall through. */
bool eui_open_num_edit(int row)
{
    const bool teams = (g_scriptView == 1), enh = (g_scriptView == 2);
    eui_num_close();
    if (!teams && !enh) {
        if (g_trigSel < 0) return false;
        const EditTrigger& t = g_triggers[g_trigSel];
        if (row != 4 || !trig_event_has_data(t.event) || t.event == 16) return false;
        g_numKind = NUM_RULE_DATA;
        if (t.event == 11) snprintf(g_numBuf, sizeof g_numBuf, "%.1f", t.data / 10.0f);
        else               snprintf(g_numBuf, sizeof g_numBuf, "%d", t.data);
    } else if (teams) {
        if (g_teamSel < 0) return false;
        const EditTeam& T = g_teams[g_teamSel];
        if (row == 5 && g_teamMember < T.nclass) {
            g_numKind = NUM_TEAM_COUNT;
            snprintf(g_numBuf, sizeof g_numBuf, "%d", T.cls[g_teamMember].num);
        } else if (row == 9 && g_teamOrder >= 0 && g_teamOrder < T.nmission) {
            g_numKind = NUM_ORDER_ARG;
            snprintf(g_numBuf, sizeof g_numBuf, "%d", T.mis[g_teamOrder].arg);
        } else if (row == 11) {
            g_numKind = NUM_TEAM_PRI;
            snprintf(g_numBuf, sizeof g_numBuf, "%d", T.priority);
        } else if (row == 12) {
            g_numKind = NUM_TEAM_MAX;
            snprintf(g_numBuf, sizeof g_numBuf, "%d", T.maxallowed);
        } else return false;
    } else {
        if (g_enhSel < 0 || g_enhClause < 0 ||
            g_enhClause >= g_enh[g_enhSel].nclause) return false;
        const EnhClause& C = g_enh[g_enhSel].clause[g_enhClause];
        if (row != 9 || !ENH_SHAPE[C.kind].num) return false;
        g_numKind = NUM_ENH_NUM;
        if (C.kind == ENH_TIME) snprintf(g_numBuf, sizeof g_numBuf, "%.1f", C.num / 10.0f);
        else                    snprintf(g_numBuf, sizeof g_numBuf, "%d", C.num);
    }
    g_numRow = row;
    return true;
}

/* Click the NAME on a selected card to rename it. Names are identity here: a rule's
   name is what tags, zones-by-name, FIRED clauses and carriers refer to, so a rename
   PROPAGATES to every reference -- leaving them behind would silently orphan the lot. */
/* While a rename is open, the card draws the buffer instead of the name. */
bool eui_rename_draws(int view, int idx, float x, float y, float scale)
{
    if (!eui_num_is_name()) return false;
    /* The MAP's name is not a card on this canvas -- it belongs to the SAVE AS dialog,
       which draws its own field. Without this it would fall through to the ENHRULE
       branch below and be painted over an enhanced rule's name. */
    if (g_numKind == NAME_MAP) return false;
    const int want = g_numKind == NAME_RULE ? 0 : g_numKind == NAME_TEAM ? 1 : 2;
    if (want != view) return false;
    const int sel = view == 0 ? g_trigSel : view == 1 ? g_teamSel : g_enhSel;
    if (idx != sel) return false;
    char ed[56];
    snprintf(ed, sizeof ed, "%s_", g_numBuf);
    ef_text(x, y, ed, scale, EUI_RGB(EUI_GOLD));
    return true;
}

bool eui_open_rename(void)
{
    eui_num_close();
    /* NEW MAP'S SIZE FIELD COMES FIRST. While that dialog is up nothing behind it is
       reachable, so the script panel's selection cannot be what was clicked. The row is
       SELECTED here as well: the custom row answers EUI_RENAME instead of EUI_MODALOPT,
       so nothing else is going to set it and one click has to do both. */
    if (g_euiModal == MODAL_NEW) {
        g_newSize = EUI_SIZE_CUSTOM;
        g_numKind = NUM_NEWSIZE;
        snprintf(g_numBuf, sizeof g_numBuf, "%d x %d", g_newW, g_newH);
        g_numPristine = true;        /* the first digit replaces what is shown */
        g_numRow  = -1;
        return true;
    }
    if (g_scriptView == 0 && g_trigSel >= 0) {
        g_numKind = NAME_RULE;
        snprintf(g_numBuf, sizeof g_numBuf, "%s", g_triggers[g_trigSel].name);
    } else if (g_scriptView == 1 && g_teamSel >= 0) {
        g_numKind = NAME_TEAM;
        snprintf(g_numBuf, sizeof g_numBuf, "%s", g_teams[g_teamSel].name);
    } else if (g_scriptView == 2 && g_enhSel >= 0) {
        g_numKind = NAME_ENHRULE;
        snprintf(g_numBuf, sizeof g_numBuf, "%s", g_enh[g_enhSel].name);
    } else return false;
    snprintf(g_renOld, sizeof g_renOld, "%s", g_numBuf);
    g_numRow = -1;
    return true;
}

void eui_rename_commit(void)
{
    /* The map's name is not one of this canvas's names: it is a document title and
       committing it writes a file. Routed before the empty check, because a blank map
       name must be REFUSED out loud rather than quietly dropped. */
    if (g_numKind == NAME_MAP) { edit_saveas_commit(); return; }
    if (!g_numBuf[0]) { eui_num_close(); return; }
    if (g_numKind == NAME_RULE && g_trigSel >= 0) {
        const int clash = edit_trigger_by_name(g_numBuf);
        if (clash >= 0 && clash != g_trigSel) {
            edit_toast(EUI_DANGER, "THAT NAME IS TAKEN", g_numBuf);
            return;                        /* keep editing */
        }
        snprintf(g_triggers[g_trigSel].name, sizeof g_triggers[0].name, "%s", g_numBuf);
        /* every reference follows */
        for (size_t i = 0; i < g_editPrior.size(); i++)
            if (!strcasecmp(g_editPrior[i].trig, g_renOld))
                snprintf(g_editPrior[i].trig, sizeof g_editPrior[0].trig, "%s", g_numBuf);
        for (size_t i = 0; i < g_enh.size(); i++) {
            if (!strcasecmp(g_enh[i].carrier, g_renOld))
                snprintf(g_enh[i].carrier, sizeof g_enh[0].carrier, "%s", g_numBuf);
            for (int c = 0; c < g_enh[i].nclause; c++)
                if (g_enh[i].clause[c].kind == ENH_FIRED &&
                    !strcasecmp(g_enh[i].clause[c].name, g_renOld))
                    snprintf(g_enh[i].clause[c].name, sizeof g_enh[0].clause[0].name,
                             "%s", g_numBuf);
        }
        g_trigDirty = true;
    } else if (g_numKind == NAME_TEAM && g_teamSel >= 0) {
        const int clash = edit_team_by_name(g_numBuf);
        if (clash >= 0 && clash != g_teamSel) {
            edit_toast(EUI_DANGER, "THAT NAME IS TAKEN", g_numBuf);
            return;
        }
        snprintf(g_teams[g_teamSel].name, sizeof g_teams[0].name, "%s", g_numBuf);
        for (size_t i = 0; i < g_triggers.size(); i++)
            if (!strcasecmp(g_triggers[i].team, g_renOld))
                snprintf(g_triggers[i].team, sizeof g_triggers[0].team, "%s", g_numBuf);
        g_teamDirty = true;
    } else if (g_numKind == NAME_ENHRULE && g_enhSel >= 0) {
        if (enh_rule_by_name(g_numBuf) >= 0 &&
            enh_rule_by_name(g_numBuf) != g_enhSel) {
            edit_toast(EUI_DANGER, "THAT NAME IS TAKEN", g_numBuf);
            return;
        }
        snprintf(g_enh[g_enhSel].name, sizeof g_enh[0].name, "%s", g_numBuf);
        g_enhDirty = true;
    }
    edit_trace_invalidate();
    edit_toast(EUI_GOLD, "RENAMED", g_numBuf);
    eui_num_close();
}

/* Enter pressed: parse in the same human units the seed used, clamp to what the engine
   can hold, write it back. */
void eui_num_commit(void)
{
    const double v = atof(g_numBuf);
    switch (g_numKind) {
    case NUM_RULE_DATA:
        if (g_trigSel >= 0 && g_trigSel < (int)g_triggers.size()) {
            EditTrigger& t = g_triggers[g_trigSel];
            int d = (t.event == 11) ? (int)(v * 10.0 + 0.5) : (int)v;
            if (d < 0) d = 0;
            t.data = d;
            g_trigDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_TEAM_COUNT:
        if (g_teamSel >= 0 && g_teamMember < g_teams[g_teamSel].nclass) {
            int d = (int)v;
            if (d < 1) d = 1;
            if (d > 255) d = 255;      /* the field is a byte */
            g_teams[g_teamSel].cls[g_teamMember].num = d;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_TEAM_PRI:
        if (g_teamSel >= 0) {
            int d = (int)v;
            if (d < 0) d = 0;
            if (d > 30) d = 30;
            g_teams[g_teamSel].priority = d;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_TEAM_MAX:
        if (g_teamSel >= 0) {
            int d = (int)v;
            if (d < 0) d = 0;
            if (d > 255) d = 255;
            g_teams[g_teamSel].maxallowed = d;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_ORDER_ARG:
        if (g_teamSel >= 0 && g_teamOrder >= 0 &&
            g_teamOrder < g_teams[g_teamSel].nmission) {
            EditTeam& T = g_teams[g_teamSel];
            int d = (int)v;
            if (d < 0) d = 0;
            const int k = T.mis[g_teamOrder].mission;
            if (TEAM_MIS_ARG[k] == 1 && d >= EDIT_WAYPT_COUNT) d = EDIT_WAYPT_COUNT - 1;
            if (TEAM_MIS_ARG[k] == 3 && d >= T.nmission) d = T.nmission - 1;
            T.mis[g_teamOrder].arg = d;
            g_teamDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_ENH_NUM:
        if (g_enhSel >= 0 && g_enhClause >= 0 &&
            g_enhClause < g_enh[g_enhSel].nclause) {
            EnhClause& C = g_enh[g_enhSel].clause[g_enhClause];
            int d = (C.kind == ENH_TIME) ? (int)(v * 10.0 + 0.5) : (int)v;
            if (d < 0) d = 0;
            C.num = d;
            g_enhDirty = true;
            edit_trace_invalidate();
        }
        break;
    case NUM_NEWSIZE: {
        /* "62", "100x80", "100 X 80" -- one number is a SQUARE. Parsed by hand rather
           than with sscanf so that a missing or unreadable second number means square
           and can never mean zero. */
        const char* q = g_numBuf;
        while (*q == ' ') q++;
        int w = atoi(q);
        while (*q && *q != 'x' && *q != 'X') q++;
        int h = *q ? atoi(q + 1) : 0;
        if (h <= 0) h = w;
        /* THE GRID IS DECIDED BY THE LONGER SIDE and then BOTH are held inside it. A
           62x100 map is a big map, and 62 is legal there too; deciding per side would
           let a rect claim the legacy stride for its width and the big one for its
           height, and there is only one stride in a file. */
        const int hi = (w <= EUI_SIZE_MAX_64 && h <= EUI_SIZE_MAX_64)
                     ? EUI_SIZE_MAX_64 : EUI_SIZE_MAX_BIG;
        const int rawW = w, rawH = h;
        if (w < EUI_SIZE_MIN) w = EUI_SIZE_MIN;
        if (h < EUI_SIZE_MIN) h = EUI_SIZE_MIN;
        if (w > hi) w = hi;
        if (h > hi) h = hi;
        g_newW = w; g_newH = h;
        g_newSize = EUI_SIZE_CUSTOM;
        {
            char sub[160];
            if (rawW != w || rawH != h)
                snprintf(sub, sizeof sub, "%dx%d became %dx%d -- the engine keeps one "
                         "blank cell outside the rect on a %d grid, so %d..%d a side",
                         rawW, rawH, w, h, eui_new_grid(), EUI_SIZE_MIN, hi);
            else
                snprintf(sub, sizeof sub, "%d x %d on the %d grid, saved as %s",
                         w, h, eui_new_grid(),
                         eui_new_grid() == 64 ? "a legacy map" : "[MAP] Version=1");
            edit_toast(EUI_GOLD, "CUSTOM SIZE", sub);
        }
        break;
    }
    default: break;
    }
    eui_num_close();
}

EuiToggle* eui_toggles(int* n)
{
    static EuiToggle T[] = {
        { "GRID",      "`", &g_grid,           false },
        { "SHADE",     "",  &g_terrainShade,   false },
        { "WALLS",     "",  &g_wallsDraw,      false },
        { "SHROUD",    "",  NULL,              true  },   /* g_shroudEditorOff, inverted */
        { "BUILDINGS", "",  &g_vShowBuildings, false },
        { "UNITS",     "",  &g_vShowUnits,     false },
        { "INFANTRY",  "",  &g_vShowInfantry,  false },
        { "SCENERY",   "",  &g_vShowTerrainObj,false },
        { "NO-GO",     "N", &g_nogoPin,        false },
    };
    *n = (int)(sizeof(T) / sizeof(T[0]));
    return T;
}

/* Each switch's rectangle. One function, so the draw and the hit test cannot drift. */
void eui_toggle_rect(const EuiLayout* L, int i, float* x, float* y,
                            float* w, float* h)
{
    const float S = L->s;
    const float bw = 62 * S, pad = 5 * S;
    *w = bw; *h = 26 * S;
    *x = L->railW + 10 * S + i * (bw + pad);
    *y = L->barY + (L->barH - *h) * 0.5f;
}

void eui_draw_bar(const EuiLayout* L, int fbw, float t1)
{
    const float S = L->s;
    eui_rect(L->railW, L->barY, L->sideX - L->railW, L->barH, 0x141b24, 1.0f);
    eui_rect(L->railW, L->barY, L->sideX - L->railW, S, 0x05080c, 1.0f);

    int n = 0;
    const EuiToggle* T = eui_toggles(&n);
    for (int i = 0; i < n; i++) {
        float x, y, w, h;
        eui_toggle_rect(L, i, &x, &y, &w, &h);
        if (x + w > L->sideX - EUI_BAR_READOUT * S) break;   /* leave the readout room */
        const bool on  = eui_toggle_get(&T[i]);
        const bool hot = (g_euiHotKind == EUI_VIEW && g_euiHotArg == i);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 1.0f);
        eui_frame(x, y, w, h, on ? EUI_CYAN : EUI_LINE, 1.0f);
        char lbl[16]; snprintf(lbl, sizeof lbl, "%.8s", T[i].label);
        ef_text(x + (w - ef_text_w(lbl, EUI_TS(t1))) * 0.5f, y + h * 0.5f - 3 * S, lbl,
                EUI_TS(t1), EUI_RGB(on ? EUI_CYAN : EUI_FAINT));
        if (T[i].key[0])
            ef_text(x + w - ef_text_w(T[i].key, EUI_TS(t1)) - 3 * S, y + h - 9 * S,
                    T[i].key, EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }

    /* Right-aligned: where the camera is and how fast it flies, which is the one thing
       you want to read while flying and cannot get from the picture. */
    {
        float ex, ey, ez;
        edit_cam_eye(&ex, &ey, &ez);
        char r[128];
        snprintf(r, sizeof r, "EYE %.0f,%.0f,%.0f   YAW %.0f   SPEED %.2f",
                 ex, ey, ez, g_camYaw * 57.2958f, g_camSpeed);
        ef_text(L->sideX - ef_text_w(r, EUI_TS(t1)) - 12 * S,
                L->barY + L->barH * 0.5f - 3 * S, r, EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }
}

void eui_kbd(float* x, float y, const char* key, const char* what, float t, float S)
{
    const float kw = ef_text_w(key, t);
    eui_rect(*x, y - 2 * S, kw + 8 * S, t * 9.0f + 4 * S, EUI_PANEL2, 0.95f);
    eui_frame(*x, y - 2 * S, kw + 8 * S, t * 9.0f + 4 * S, EUI_LINE, 1.0f);
    ef_text(*x + 4 * S, y, key, t, EUI_RGB(EUI_DIM));
    *x += kw + 12 * S;
    ef_text(*x, y, what, t, EUI_RGB(EUI_FAINT));
    *x += ef_text_w(what, t) + 16 * S;
}

void eui_draw_viewport(const EuiLayout* L, int fbw, int fbh, float t1)
{
    const float S = L->s;
    static const char* MODES[5] = { "OBJECTS", "TERRAIN", "ELEVATION", "WAYPOINTS", "SCRIPT" };
    static const unsigned MC[5] = { 0xe0b070, 0x7ee0a0, 0x8fe4ff, 0xb98fe4, 0xff9a5a };
    const unsigned mc = MC[g_editMode];

    /* ---- mode badge, top-left of the map ---- */
    if (!(!g_editOn && g_playFromEditor)) {
        char line[96];
        snprintf(line, sizeof line, "%s", MODES[g_editMode]);
        char sub[96];
        if (g_editMode == 4)
            snprintf(sub, sizeof sub, "%d rules", (int)g_triggers.size());
        else if (g_editMode == 3)
            snprintf(sub, sizeof sub, "%s",
                     g_waypointArmed >= 0 ? edit_waypoint_label(g_waypointArmed)
                                          : "pick a waypoint, then click");
        else if (g_editMode == 2 && g_sbrPage == 1)
            snprintf(sub, sizeof sub, "smooth brush -- %s", SBR_TOOL_NAME[g_sbrTool]);
        else if (g_editMode == 2)
            snprintf(sub, sizeof sub, "%s", elev_ready() ? "raise ground, cliffs follow"
                                                         : "not on the ladder");
        else if (g_editMode == 1)
            snprintf(sub, sizeof sub, "%s", g_terrArmed >= 0
                     ? EDIT_TEMPLATES[g_terrArmed].name : "no tile armed");
        else
            snprintf(sub, sizeof sub, "placing for %s", EUI_HOUSES[g_editOwner].label);
        const float w = 22 * S + ef_text_w(line, t1) + 14 * S + ef_text_w(sub, t1) + 14 * S;
        const float x = L->railW + 14 * S, y = L->topH + 12 * S, h = 26 * S;
        eui_rect(x, y, w, h, 0x0a0e14, 0.86f);
        eui_frame(x, y, w, h, mc, 1.0f);
        eui_rect(x, y, 3 * S, h, mc, 1.0f);
        ef_text(x + 12 * S, y + h * 0.5f - 4 * S, line, t1, EUI_RGB(mc));
        ef_text(x + 12 * S + ef_text_w(line, t1) + 14 * S, y + h * 0.5f - 4 * S,
                sub, t1, EUI_RGB(EUI_DIM));
    }


    /* ---- the terrain probe, top-right ----
       What is actually under the pointer, in three lines: the cell and its land family,
       what the ground does there, and what is standing on it. The status card says
       whether the armed thing FITS; this says what the place is, which is the question
       you ask before you arm anything. */
    if (g_editOverMap && !(!g_editOn && g_playFromEditor)) {
        const int cx = g_editCellX, cy = g_editCellY;
        char l[3][160];
        int n = 0;
        snprintf(l[n++], sizeof l[0], "cell %d,%d   %s   %s", cx, cy,
                 EDIT_LAND_NAME[edit_land_at(cx, cy)],
                 edit_can_build(cx, cy) ? "buildable" : "no building here");

        /* The four corners, in rungs rather than raw bytes: the elevation tool works in
           rungs and a byte of 191 means nothing to anyone. A drop of more than one rung
           across a cell is what the cliff art is for, so it is called out. */
        const int cw = g_gridW + 1;
        if ((int)g_pack.corner.size() >= cw * (g_gridH + 1) &&
            cx >= 0 && cy >= 0 && cx < g_gridW && cy < g_gridH) {
            const int c[4] = {
                elev_tier_of(g_pack.corner[cy * cw + cx]),
                elev_tier_of(g_pack.corner[cy * cw + cx + 1]),
                elev_tier_of(g_pack.corner[(cy + 1) * cw + cx]),
                elev_tier_of(g_pack.corner[(cy + 1) * cw + cx + 1]) };
            int lo = c[0], hi = c[0];
            for (int i = 1; i < 4; i++) { if (c[i] < lo) lo = c[i]; if (c[i] > hi) hi = c[i]; }
            if (hi == lo) snprintf(l[n++], sizeof l[0], "height   rung %d, flat", lo);
            else snprintf(l[n++], sizeof l[0], "height   rungs %d %d %d %d, drops %d",
                          c[0], c[1], c[2], c[3], hi - lo);
        }

        /* Everything standing here, not just the topmost -- infantry share a cell five
           at a time and "there is a rifleman here" is a different fact from "there are
           five". */
        {
            char who[128]; who[0] = 0;
            int k = 0, m = 0;
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                const int ow = o.fw > 0 ? o.fw : 1, oh = o.fh > 0 ? o.fh : 1;
                if (cx < o.cx || cx >= o.cx + ow || cy < o.cy || cy >= o.cy + oh) continue;
                k++;
                if (m < (int)sizeof who - 24)
                    m += snprintf(who + m, sizeof who - m, "%s%s", m ? " " : "", o.type);
            }
            if (k) snprintf(l[n++], sizeof l[0], "here     %s", who);
        }

        for (int i = 0; i < n; i++) {
            const float w = ef_text_w(l[i], t1);
            ef_text(L->sideX - w - 16 * S, L->topH + 16 * S + i * 15 * S, l[i], t1,
                    EUI_RGB(i ? EUI_FAINT : EUI_DIM));
        }
    }

    /* ---- the status card, bottom-centre of the map ---- */
    if (!( !g_editOn && g_playFromEditor )) {
        const float cw = (L->sideX - L->railW) * 0.62f;
        const float cx = L->railW + ((L->sideX - L->railW) - cw) * 0.5f;
        const float ch = 62 * S;
        const float cy = L->barY - 14 * S - ch;
        if (cw > 200 * S) {
            eui_rect(cx, cy, cw, ch, 0x090d12, 0.94f);
            eui_frame(cx, cy, cw, ch, mc, 1.0f);

            char l1[128], l2[160];
            unsigned l2col = EUI_GREEN;
            if (g_editMode == 4 && g_scriptView == 2) {
                if (g_enhSel >= 0 && g_enhSel < (int)g_enh.size()) {
                    const EnhRule& R = g_enh[g_enhSel];
                    snprintf(l1, sizeof l1, "ENHANCED RULE %s", R.name);
                    snprintf(l2, sizeof l2, "%s of %d condition%s -> %s, %s",
                             R.all ? "ALL" : "ANY", R.nclause,
                             R.nclause == 1 ? "" : "s",
                             R.carrier[0] ? R.carrier : "no carrier",
                             R.repeat ? "every time" : "once only");
                    l2col = EUI_DIM;
                } else {
                    snprintf(l1, sizeof l1, "%d ENHANCED RULES", (int)g_enh.size());
                    snprintf(l2, sizeof l2, g_enh.empty()
                             ? "this map runs on any engine"
                             : "this map needs OpenCNC3D; the 1995 engine would skip these");
                    l2col = g_enh.empty() ? EUI_FAINT : EUI_GREEN;
                }
            } else if (g_editMode == 4 && g_scriptView == 1) {
                if (g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                    const EditTeam& T = g_teams[g_teamSel];
                    snprintf(l1, sizeof l1, "TEAM %s", T.name);
                    char roster[96];
                    eui_team_roster(T, roster, sizeof roster);
                    snprintf(l2, sizeof l2, "%s   %s   %d order%s", T.house, roster,
                             T.nmission, T.nmission == 1 ? "" : "s");
                    l2col = EUI_DIM;
                } else {
                    snprintf(l1, sizeof l1, "%d TEAMS", (int)g_teams.size());
                    snprintf(l2, sizeof l2, "click one to edit it, or ADD TEAM");
                    l2col = EUI_FAINT;
                }
            } else if (g_editMode == 4) {
                if (g_trigSel >= 0) {
                    const EditTrigger& t = g_triggers[g_trigSel];
                    snprintf(l1, sizeof l1, "RULE %s", t.name);
                    snprintf(l2, sizeof l2, "%s -> %s",
                             TRIG_EVENT[t.event], TRIG_ACTION[t.action]);
                    l2col = EUI_DIM;
                } else {
                    snprintf(l1, sizeof l1, "%d RULES", (int)g_triggers.size());
                    snprintf(l2, sizeof l2, "click one to edit it, or ADD RULE");
                    l2col = EUI_FAINT;
                }
            } else if (g_editMode == 2 && g_sbrPage == 1) {
                /* THE SMOOTH PAGE HAS ITS OWN READOUT. Reading the rung tool's state
                   here is how a status card ends up describing a tool that is not the
                   one the click will run. */
                snprintf(l1, sizeof l1, "SMOOTH %s", SBR_TOOL_NAME[g_sbrTool]);
                if (g_sbrWhy[0]) {
                    snprintf(l2, sizeof l2, "%s", g_sbrWhy);
                    l2col = EUI_GOLD;
                } else {
                    snprintf(l2, sizeof l2, "centre %.1f, falloff %.1f, strength %.2f",
                             g_sbrVal[0], g_sbrVal[1], g_sbrVal[2]);
                }
            } else if (g_editMode == 2) {
                static const char* RUNGN[5] = { "LOW", "GROUND", "+1", "+2", "+3" };
                static const char* TOOLN[3] = { "RAISE / LOWER", "GRADED PASS",
                                                "RAMP" };
                if (!elev_ready()) {
                    snprintf(l1, sizeof l1, "NOT ON THE LADDER");
                    snprintf(l2, sizeof l2, "%d of %d corners are off it -- convert first",
                             g_elevOffLadder, g_elevTotal);
                    l2col = EUI_DANGER;
                } else if (g_terrArmed >= 0 && eui_is_slope(g_terrArmed)) {
                    snprintf(l1, sizeof l1, "STAMP %s", EDIT_TEMPLATES[g_terrArmed].name);
                    /* The footprint overlay draws nothing over a cell that is off the
                       map -- there is no ground under the pointer to tint -- so at the
                       edge the preview goes quiet exactly where it matters. TERRAIN says
                       this on its own status line a few lines below; ELEVATN could not
                       reach that branch, so it says it here. */
                    int xs[64], ys[64], ics[64];
                    const int n = edit_template_cells(g_terrArmed, g_editCellX,
                                                      g_editCellY, xs, ys, ics, 64);
                    int off = 0;
                    for (int i = 0; i < n; i++)
                        if (xs[i] >= g_gridW || ys[i] >= g_gridH) off++;
                    if (off) {
                        snprintf(l2, sizeof l2, "%d of %d cells fall off the map",
                                 off, n);
                        l2col = EUI_DANGER;
                    } else {
                        snprintf(l2, sizeof l2,
                                 "click the map; drag paints; a tool disarms");
                    }
                } else {
                    snprintf(l1, sizeof l1, "%s", TOOLN[g_elevTool]);
                    if (g_elevWhy[0]) {
                        snprintf(l2, sizeof l2, "%s", g_elevWhy);
                        l2col = EUI_DANGER;
                    } else {
                        snprintf(l2, sizeof l2, "rung %s, brush %dx%d",
                                 RUNGN[g_elevTierSel], g_elevBrush * 2, g_elevBrush * 2);
                    }
                }
            } else if (g_editMode == 1) {
                if (g_terrArmed < 0) {
                    snprintf(l1, sizeof l1, "NO TILE ARMED");
                    snprintf(l2, sizeof l2, "pick one from the drawer on the right");
                    l2col = EUI_FAINT;
                } else {
                    const EditTemplate* e = &EDIT_TEMPLATES[g_terrArmed];
                    snprintf(l1, sizeof l1, "%s", e->name);
                    if (!g_editOverMap) {
                        snprintf(l2, sizeof l2, "point at the map");
                        l2col = EUI_FAINT;
                    } else {
                        int xs[64], ys[64], ics[64];
                        const int n = edit_template_cells(g_terrArmed, g_editCellX,
                                                          g_editCellY, xs, ys, ics, 64);
                        int off = 0;
                        for (int i = 0; i < n; i++)
                            if (xs[i] >= g_gridW || ys[i] >= g_gridH) off++;
                        char why[160] = {0};
                        int bx = -1, by = -1;
                        if (off) {
                            snprintf(l2, sizeof l2, "%d of %d cells fall off the map",
                                     off, n);
                            l2col = EUI_DANGER;
                        } else if (edit_is_crossing(g_terrArmed) &&
                                   !edit_crossing_fits(g_terrArmed, g_editCellX,
                                                       g_editCellY, why, sizeof why,
                                                       &bx, &by)) {
                            /* The measured mouth rule, said on screen rather than only
                               in a log: a bridge that silently will not place is the
                               most confusing thing this editor could do. */
                            snprintf(l2, sizeof l2, "%s", why);
                            l2col = EUI_DANGER;
                        } else {
                            const int skipped = (int)e->w * (int)e->h - n;
                            if (skipped)
                                snprintf(l2, sizeof l2, "%dx%d, %d cells (%d not in this "
                                         "theater)", (int)e->w, (int)e->h, n, skipped);
                            else
                                snprintf(l2, sizeof l2, "%dx%d, %d cells",
                                         (int)e->w, (int)e->h, n);
                        }
                    }
                }
            } else if (g_editTool == TOOL_ERASE) {
                snprintf(l1, sizeof l1, "ERASE");
                /* Named off the SAME stack the press walks, so the card cannot offer one
                   thing and DELETE take another. It also has to name the rungs the old
                   line could not see at all: a cell carrying only tiberium or only a
                   crater read as "nothing under the pointer" while DELETE had work to
                   do on it. */
                char nxt[40];
                const int lay = g_editOverMap
                    ? edit_erase_peek(g_editCellX, g_editCellY, nxt, sizeof nxt)
                    : EDL_EMPTY;
                if (lay == EDL_GROUND)
                    snprintf(l2, sizeof l2, "click to put the ground back to clear");
                else if (lay != EDL_EMPTY)
                    snprintf(l2, sizeof l2, "click to remove %s", nxt);
                else { snprintf(l2, sizeof l2, "nothing left on this cell");
                       l2col = EUI_FAINT; }
            } else if (g_editTool == TOOL_PICK) {
                snprintf(l1, sizeof l1, "PICK");
                snprintf(l2, sizeof l2, "click something to arm it");
                l2col = EUI_FAINT;
            } else if (g_editTool == TOOL_MOVE) {
                snprintf(l1, sizeof l1, "MOVE");
                if (g_editDragObj >= 0)
                    snprintf(l2, sizeof l2, "holding %s -- release on a cell",
                             g_objects[g_editDragObj].type);
                else { snprintf(l2, sizeof l2, "press on something to pick it up");
                       l2col = EUI_FAINT; }
            } else if (g_editArmed >= 0) {
                const EditItem* it = &EDIT_ITEMS[g_editArmed];
                snprintf(l1, sizeof l1, "%s", it->name);
                /* Whether it would go down here, and if not, WHICH cell says no. The
                   legibility rail: a refusal has to name its reason. */
                if (!g_editOverMap) {
                    snprintf(l2, sizeof l2, "point at the map");
                    l2col = EUI_FAINT;
                } else {
                    int badx = -1, bady = -1;
                    for (int i = 0; i < (int)it->n; i++) {
                        const int px = g_editCellX + it->dx[i], py = g_editCellY + it->dy[i];
                        if (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH ||
                            !edit_cell_ok(px, py)) {
                            badx = px; bady = py; break;
                        }
                    }
                    if (badx < 0) {
                        snprintf(l2, sizeof l2, "fits here");
                    } else {
                        snprintf(l2, sizeof l2, "no: %d,%d is %s", badx, bady,
                                 (badx < 0 || badx >= g_gridW || bady < 0 || bady >= g_gridH)
                                     ? "off the map"
                                     : edit_cell_occupied(badx, bady)
                                         ? "already occupied"
                                         : EDIT_LAND_NAME[edit_land_at(badx, bady)]);
                        l2col = EUI_DANGER;
                    }
                }
            } else {
                snprintf(l1, sizeof l1, "NOTHING ARMED");
                snprintf(l2, sizeof l2, "pick a cameo from the palette on the right");
                l2col = EUI_FAINT;
            }

            ef_text_fit(cx + 12 * S, cy + 9 * S, l1, EUI_TL(t1), cw - 24 * S,
                        EUI_RGB(EUI_GOLD));
            if (g_editMode == 0 && g_editArmed >= 0 && g_editTool == TOOL_PLACE) {
                char sz[48];
                snprintf(sz, sizeof sz, "%s  %d cells", EDIT_ITEMS[g_editArmed].code,
                         (int)EDIT_ITEMS[g_editArmed].n);
                ef_text(cx + 16 * S + ef_text_w(l1, EUI_TL(t1)), cy + 11 * S, sz, t1,
                        EUI_RGB(EUI_DIM));
            }
            ef_text_fit(cx + 12 * S, cy + 26 * S, l2, t1, cw - 24 * S, EUI_RGB(l2col));

            eui_rect(cx + 10 * S, cy + 42 * S, cw - 20 * S, S, EUI_LINE, 1.0f);
            float kx = cx + 12 * S;
            eui_kbd(&kx, cy + 48 * S, "V M I X", "tools", EUI_TS(t1), S);
            eui_kbd(&kx, cy + 48 * S, "TAB", "house", EUI_TS(t1), S);
            eui_kbd(&kx, cy + 48 * S, "DEL", "erase", EUI_TS(t1), S);
            if (g_editOverMap) {
                char cc[48];
                snprintf(cc, sizeof cc, "cell %d,%d", g_editCellX, g_editCellY);
                ef_text(cx + cw - ef_text_w(cc, EUI_TS(t1)) - 12 * S, cy + 48 * S, cc,
                        EUI_TS(t1), EUI_RGB(EUI_DIM));
            }
        }
    }
}

GLuint g_euiRadarTex = 0;

void eui_radar_build(void)
{
    if (!g_editHaveBin) return;
    /* Static: at the 128 ceiling this is 64 KB, which has no business on the stack. */
    static unsigned char px[C3D_MAP_MAX * C3D_MAP_MAX * 4];
    for (int cy = 0; cy < g_gridH; cy++) for (int cx = 0; cx < g_gridW; cx++) {
        const int land = edit_land_at(cx, cy);
        unsigned c;
        switch (land) {
            case EDIT_LAND_WATER:    c = 0x1d4a63; break;
            case EDIT_LAND_ROCK:     c = 0x5c554a; break;
            case EDIT_LAND_BEACH:    c = 0x8a7a55; break;
            case EDIT_LAND_ROAD:     c = 0x6b6350; break;
            case EDIT_LAND_TIBERIUM: c = 0x3f7a4a; break;
            default:                 c = 0x4a6b3a; break;
        }
        /* shade by height so relief reads at 64 pixels across */
        const float k = 0.72f + 0.55f * (float)terrain_corner_y(cx, cy);
        const int inside = (cx >= g_mapX && cx < g_mapX + g_mapW &&
                            cy >= g_mapY && cy < g_mapY + g_mapH);
        const float d = inside ? 1.0f : 0.45f;
        int r = (int)(((c >> 16) & 255) * k * d);
        int g = (int)(((c >>  8) & 255) * k * d);
        int b = (int)(((c      ) & 255) * k * d);
        const int i = (cy * g_gridW + cx) * 4;
        px[i]   = (unsigned char)(r > 255 ? 255 : r);
        px[i+1] = (unsigned char)(g > 255 ? 255 : g);
        px[i+2] = (unsigned char)(b > 255 ? 255 : b);
        px[i+3] = 255;
    }
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind == K_TERRAIN) continue;
        if (o.cx < 0 || o.cx >= g_gridW || o.cy < 0 || o.cy >= g_gridH) continue;
        /* THE OWNER'S OWN COLOUR, which is the colour its chip is painted in. This read
           GDI for GoodGuy OR Multi1 and Nod for BadGuy OR Multi2, and neither of those
           pairs is one house: Multi1 is light blue and Multi2 is orange. Everything else
           -- Special and the other six multiplayer seats -- came out as one grey-blue, so
           a skirmish map's blips said nothing about who owned what.
           Nothing moves for the three houses that were already right: the three constants
           this replaces are byte for byte the GDI, NOD and NEUTRAL entries of the chip
           table, so those blips keep the exact colour they had. A house the table does not
           carry keeps the neutral grey rather than going black. */
        const int hh = eui_house_index(o.house);
        const unsigned hc = (hh >= 0) ? EUI_HOUSES[hh].colour : EUI_HOUSES[2].colour;
        const int i4 = (o.cy * g_gridW + o.cx) * 4;
        px[i4]   = (unsigned char)((hc >> 16) & 255);
        px[i4+1] = (unsigned char)((hc >>  8) & 255);
        px[i4+2] = (unsigned char)( hc        & 255);
    }
    if (!g_euiRadarTex) glGenTextures(1, &g_euiRadarTex);
    glBindTexture(GL_TEXTURE_2D, g_euiRadarTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g_gridW, g_gridH, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, px);
    g_euiRadarDirty = 0;
}

void eui_draw(int fbw, int fbh)
{
    /* During a contained playtest the chrome keeps drawing -- rail, panel, title, view
       bar, all at their exact editing size and place -- while the game owns the map
       viewport between them. eui_playtest gates the parts that would paint over it. */
    const bool eui_playtest = !g_editOn && g_playFromEditor;
    if (!g_editOn && !eui_playtest) return;
    edit_clock_step();
    EuiLayout L; eui_layout(fbw, fbh, &L);
    const float S = L.s;
    const float pad = EUI_PAD * S;
    /* Text is scaled by the same factor as everything else. sb_text's own unit is the
       FONT.SHP glyph, so 1.0 is one cartridge pixel and the panel is unreadable at any
       real resolution without this. */
    const float t1 = 1.0f * S, t2 = 2.0f * S;
    /* One accent, recoloured per mode -- the browser's --mode token. */
    static const unsigned MODE_C[5] = { 0xe0b070, 0x7ee0a0, 0x8fe4ff, 0xb98fe4, 0xff9a5a };
    const unsigned mode = MODE_C[g_editMode];

    begin_overlay(fbw, fbh);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    /* ---- top strip ---- */
    eui_rect(0, 0, (float)fbw, L.topH, EUI_PANEL, 1.0f);
    eui_rect(0, L.topH - S, (float)fbw, S, EUI_LINE, 1.0f);
    eui_coin(L.topH * 0.68f, L.topH * 0.5f, L.topH * 0.34f, g_editFrame);
    {
        const float nameX = L.topH * 1.24f;
        ef_text(nameX, L.topH * 0.34f, "OpenCNC3D", t2, EUI_RGB(EUI_GOLD));
        const float subX = nameX + ef_text_w("OpenCNC3D", t2) + 10 * S;
        ef_text(subX, L.topH * 0.39f,
                eui_playtest ? "PLAYTESTING" : "MISSION EDITOR", t1,
                EUI_RGB(eui_playtest ? EUI_GOLD : EUI_DIM));

        /* WHAT THE MAP IS CALLED, and WHICH SLOT IT IS IN. Both, always, and in that
           order: the name is the thing the project owner typed and the thing every list shows, and
           the slot is USERnn -- the filename the game probes for -- so it stays on
           screen in the dim meta text however the map is named. An unnamed map has only
           its slot, and then the slot IS the title and is not repeated. */
        const char* title = edit_map_title();
        char meta[160];
        if (eui_playtest)
            snprintf(meta, sizeof meta, "%s%s--   ESC RETURNS TO THE EDITOR",
                     g_editTitle[0] ? g_editScen : "", g_editTitle[0] ? "   " : "");
        else
            snprintf(meta, sizeof meta, "%s%s%dx%d   %d OBJECTS",
                     g_editTitle[0] ? g_editScen : "", g_editTitle[0] ? "   " : "",
                     g_mapW, g_mapH, (int)g_objects.size());
        /* Clear of the MAP menu button, which sits between subtitle and meta. */
        float mbx, mby, mbw, mbh;
        eui_menu_rect(&L, &mbx, &mby, &mbw, &mbh);
        const float metaX = mbx + mbw + 16 * S;
        ef_text(metaX, L.topH * 0.39f, title, t1, EUI_RGB(EUI_INK));
        const float metaW = ef_text_w(title, t1) + 12 * S + ef_text_w(meta, t1);
        ef_text(metaX + ef_text_w(title, t1) + 12 * S, L.topH * 0.39f, meta, t1,
                EUI_RGB(EUI_DIM));

        /* The hint is the first thing to go when the window is narrow: a reminder
           overlapping the map's name is worse than no reminder. */
        const char* hint = "RIGHT-DRAG LOOK   WASD FLY   Q E DOWN UP   SHIFT FASTER";
        const float hintW = ef_text_w(hint, t1);
        const float hintX = L.sideX - hintW - 16 * S;
        if (hintX > metaX + metaW + 24 * S)
            ef_text(hintX, L.topH * 0.39f, hint, t1, EUI_RGB(EUI_FAINT));
    }

    if (g_editMode == 4 && !g_zonePaint && !g_tagMode && !g_enhPaint &&
        !eui_playtest) {
        if (g_scriptView == 2)      eui_draw_enh(&L, fbw, fbh, t1);
        else if (g_scriptView == 1) eui_draw_teams(&L, fbw, fbh, t1);
        else                        eui_draw_script(&L, fbw, fbh, t1);
    }
    eui_draw_viewport(&L, fbw, fbh, t1);
    eui_draw_bar(&L, fbw, t1);
    eui_draw_rail(&L, fbh, t1);

    /* ---- the sidebar ground ---- */
    eui_rect(L.sideX, L.topH, L.sideW, (float)fbh - L.topH, EUI_BG, 1.0f);
    eui_rect(L.sideX, L.topH, S, (float)fbh - L.topH, 0x05080c, 1.0f);

    /* ---- radar ---- */
    eui_panel(L.radarX, L.radarY, L.radarW, L.radarH, EUI_PANEL);
    if (g_euiRadarDirty) eui_radar_build();
    if (g_euiRadarTex) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_euiRadarTex);
        glColor4f(1, 1, 1, 1);
        const float x = L.radarX + 3 * S, y = L.radarY + 3 * S;
        const float w = L.radarW - 6 * S, h = L.radarH - 6 * S;
        glBegin(GL_TRIANGLES);
        glTexCoord2f(0,0); glVertex2f(x, y);
        glTexCoord2f(1,0); glVertex2f(x+w, y);
        glTexCoord2f(1,1); glVertex2f(x+w, y+h);
        glTexCoord2f(0,0); glVertex2f(x, y);
        glTexCoord2f(1,1); glVertex2f(x+w, y+h);
        glTexCoord2f(0,1); glVertex2f(x, y+h);
        glEnd();
        glDisable(GL_TEXTURE_2D);
        if (g_editOverMap) {
            const float px = x + (float)g_editCellX / (float)g_gridW * w;
            const float py = y + (float)g_editCellY / (float)g_gridH * h;
            eui_rect(px - S, py - S, 3 * S, 3 * S, EUI_CYAN, 0.95f);
        }
    }
    {
        char t[96];
        const float rx = L.radarX + L.radarW + 10 * S;
        ef_text(rx, L.radarY + 4 * S, "RADAR", t1, EUI_RGB(EUI_DIM));
        snprintf(t, sizeof t, "%d,%d  %dx%d", g_mapX, g_mapY, g_mapW, g_mapH);
        ef_text(rx, L.radarY + 22 * S, t, t1, EUI_RGB(EUI_FAINT));
        snprintf(t, sizeof t, "CELL %d,%d", g_editCellX, g_editCellY);
        ef_text(rx, L.radarY + 38 * S, g_editOverMap ? t : "OFF THE MAP", t1,
                EUI_RGB(g_editOverMap ? EUI_CYAN : EUI_FAINT));
        snprintf(t, sizeof t, "%s", EDIT_LAND_NAME[edit_land_at(g_editCellX, g_editCellY)]);
        if (g_editOverMap) ef_text(rx, L.radarY + 54 * S, t, t1, EUI_RGB(EUI_FAINT));
    }

    /* ---- mode tabs ---- */
    {
        static const char* MODES[5] = { "OBJECTS", "TERRAIN", "ELEVATN", "WAYPTS", "SCRIPT" };
        static const unsigned MC[5] = { 0xe0b070, 0x7ee0a0, 0x8fe4ff, 0xb98fe4, 0xff9a5a };
        for (int i = 0; i < 5; i++) {
            const float x = L.sideX + pad + i * (L.modeW + pad);
            const bool on = (i == g_editMode);
            const bool live = true;          /* all three modes are built now */
            eui_panel(x, L.modeY, L.modeW, L.modeH, on ? EUI_PANEL3 : EUI_PANEL);
            if (on) eui_rect(x, L.modeY + L.modeH - 3 * S, L.modeW, 3 * S, MC[i], 1.0f);
            const float tw = ef_text_w(MODES[i], t1);
            ef_text(x + (L.modeW - tw) * 0.5f, L.modeY + L.modeH * 0.5f - 4 * S,
                    MODES[i], t1,
                    EUI_RGB(on ? MC[i] : live ? EUI_DIM : EUI_FAINT));
            (void)live;
        }
    }

    /* ---- owner chips: objects only. A tile has no house. ----
       EVERY HOUSE THE MAP OFFERS, over as many rows as that takes, and the rectangle
       comes from the one function the hit test and the layout harness also call. */
    if (g_editMode == 0) for (int i = 0; i < eui_owner_n(); i++) {
        float chx, chy, chw, chh;
        eui_owner_chip_rect(&L, i, &chx, &chy, &chw, &chh);
        const bool on = (i == g_editOwner);
        eui_panel(chx, chy, chw, chh, on ? EUI_PANEL3 : EUI_PANEL);
        eui_rect(chx, chy, chw, 3 * S, EUI_HOUSES[i].colour, on ? 1.0f : 0.28f);
        /* Fitted rather than drawn at whatever width it wants. Measured in this panel's
           own face, the longest label needs 51 px and the chip's inside is 45 at the
           shortest frame the harness runs, so it used to run out over its neighbour. */
        float tw = ef_text_w(EUI_HOUSES[i].label, t1);
        if (tw > chw - 6 * S) tw = chw - 6 * S;
        ef_text_fit(chx + (chw - tw) * 0.5f, chy + chh * 0.5f - 3 * S,
                    EUI_HOUSES[i].label, t1, chw - 6 * S,
                    EUI_RGB(on ? EUI_HOUSES[i].colour : EUI_FAINT));
    }

    if (g_editMode == 1) {
        /* Where the chips were: what the drawer is for. */
        char t[96];
        snprintf(t, sizeof t, "%s TILES   CLICK TO ARM, CLICK THE MAP TO PAINT",
                 g_pack.theater);
        ef_text(L.sideX + pad, L.ownerY + L.ownerH * 0.5f - 3 * S, t, EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
    }

    if (g_editMode == 4) {
        eui_draw_script_panel(&L, t1);
    } else if (g_editMode == 3) {
        eui_draw_starts(&L, t1);
    } else if (g_editMode == 2) {
        eui_draw_elev(&L, t1);
    } else
    /* ---- category tabs: seven object kinds, or seven terrain families ---- */
    {
        const int nc = eui_cat_count(), sel = eui_cat_sel();
        for (int i = 0; i < nc; i++) {
            const float x = L.sideX + pad + i * (L.catW + 3 * S);
            const bool on = (i == sel);
            eui_panel(x, L.catY, L.catW, L.catH, on ? EUI_PANEL3 : EUI_PANEL);
            char lbl[16];
            snprintf(lbl, sizeof lbl, "%.4s", eui_cat_name(i));
            const float tw = ef_text_w(lbl, t1);
            ef_text(x + (L.catW - tw) * 0.5f, L.catY + 5 * S, lbl, t1,
                    EUI_RGB(on ? mode : EUI_DIM));
            char n[8]; snprintf(n, sizeof n, "%d", eui_cat_n(i));
            const float nw = ef_text_w(n, t1);
            ef_text(x + (L.catW - nw) * 0.5f, L.catY + 18 * S, n, t1, EUI_RGB(EUI_FAINT));
        }
    }

    /* ---- the palette grid ---- */
    if (g_editMode < 2) {
    eui_panel(L.gridX, L.gridY, L.gridW, L.gridH, EUI_PANEL);
    {
        const bool terr = (g_editMode == 1);
        const int base = terr ? 0 : EDIT_KIND_FIRST[g_editTab];
        const int n = eui_grid_n();
        /* The "N of M" footer owns the bottom of the grid box, so the rows are counted
           against the space ABOVE it. Without this the last row of cameos and the
           footer were drawn in the same place. */
        const float footer = 14 * S;
        const int rows = (int)((L.gridH - 6 * S - footer) / (L.tileH + L.gap));
        const int first = eui_grid_scroll() * L.cols;
        for (int k = 0; k < rows * L.cols; k++) {
            const int idx = first + k;
            if (idx >= n) break;
            if (terr) {
                const int tid = g_terrList[g_terrGroup][idx];
                const float x = L.gridX + 3 * S + (k % L.cols) * (L.tileW + L.gap);
                const float y = L.gridY + 3 * S + (k / L.cols) * (L.tileH + L.gap);
                const bool on  = (g_terrArmed == tid);
                const bool hov = (g_euiHotKind == EUI_ITEM && g_euiHotArg == idx);
                eui_rect(x, y, L.tileW, L.tileH, on ? EUI_PANEL3 : EUI_PANEL2,
                         (on || hov) ? 1.0f : 0.75f);
                eui_frame(x, y, L.tileW, L.tileH,
                          on ? EUI_GREEN : hov ? EUI_CYAN : EUI_LINE, 1.0f);
                eui_template_thumb(x + 2 * S, y + 2 * S, L.tileW - 4 * S,
                                   L.tileH - 14 * S, tid);
                char lbl[24];
                snprintf(lbl, sizeof lbl, "%.7s", EDIT_TEMPLATES[tid].name);
                const float tw2 = ef_text_w(lbl, t1);
                ef_text(x + (L.tileW - tw2) * 0.5f, y + L.tileH - 11 * S, lbl, t1,
                        EUI_RGB(on ? EUI_INK : EUI_DIM));
                continue;
            }
            const EditItem* it = &EDIT_ITEMS[base + idx];
            const float x = L.gridX + 3 * S + (k % L.cols) * (L.tileW + L.gap);
            const float y = L.gridY + 3 * S + (k / L.cols) * (L.tileH + L.gap);
            const bool on   = (g_editArmed == base + idx);
            const bool hov  = (g_euiHotKind == EUI_ITEM && g_euiHotArg == base + idx);
            eui_rect(x, y, L.tileW, L.tileH,
                     on ? EUI_PANEL3 : hov ? EUI_PANEL2 : EUI_PANEL2, on ? 1.0f : hov ? 1.0f : 0.75f);
            eui_frame(x, y, L.tileW, L.tileH,
                      on ? mode : hov ? EUI_CYAN : EUI_LINE, 1.0f);
            eui_cameo(x + 2 * S, y + 2 * S, L.tileW - 4 * S, L.tileH - 14 * S,
                      it->code, t1);
            const float tw = ef_text_w(it->code, t1);
            ef_text(x + (L.tileW - tw) * 0.5f, y + L.tileH - 11 * S, it->code, t1,
                    EUI_RGB(on ? EUI_INK : EUI_DIM));
        }
        const int page = rows * L.cols;
        if (n > page) {
            char nav[64];
            snprintf(nav, sizeof nav, "%d-%d OF %d   WHEEL SCROLLS",
                     first + 1, (first + page > n ? n : first + page), n);
            ef_text_fit(L.gridX + 4 * S, L.gridY + L.gridH - 12 * S, nav, EUI_TS(t1),
                        L.gridW - 8 * S, EUI_RGB(EUI_FAINT));
        }
    }
    }

    /* ---- what is armed, and the map's tally ---- */
    eui_panel(L.sideX + pad, L.lintY, L.sideW - pad * 2, L.lintH, EUI_PANEL);
    {
        const float tx = L.sideX + pad + 8 * S;
        if (g_editArmed >= 0) {
            const EditItem* it = &EDIT_ITEMS[g_editArmed];
            char line[128];
            snprintf(line, sizeof line, "%s", it->name);
            ef_text_fit(tx, L.lintY + 7 * S, line, t1,
                        L.sideW - EUI_PAD * S * 2 - 16 * S, EUI_RGB(EUI_GOLD));
            snprintf(line, sizeof line, "%s   %d CELLS   %d HP",
                     it->code, (int)it->n, (int)it->str);
            ef_text(tx, L.lintY + 23 * S, line, t1, EUI_RGB(EUI_FAINT));
        } else {
            ef_text(tx, L.lintY + 7 * S, "NOTHING ARMED", t1, EUI_RGB(EUI_DIM));
            ef_text_fit(tx, L.lintY + 23 * S, "PICK A CAMEO, THEN CLICK THE MAP", t1,
                        L.sideW - EUI_PAD * S * 2 - 16 * S, EUI_RGB(EUI_FAINT));
        }
        char row[128];
        int nb = 0;
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].kind == K_BUILDING) nb++;
        snprintf(row, sizeof row, "%d STRUCTURES   %d OBJECTS", nb, (int)g_objects.size());
        ef_text_fit(tx, L.lintY + 45 * S, row, t1,
                    L.sideW - EUI_PAD * S * 2 - 16 * S, EUI_RGB(EUI_FAINT));
        snprintf(row, sizeof row, "%d WALLS   %d TIBERIUM", (int)g_walls.size(),
                 (int)g_tib.size());
        ef_text_fit(tx, L.lintY + 61 * S, row, t1,
                    L.sideW - EUI_PAD * S * 2 - 16 * S, EUI_RGB(EUI_FAINT));
        ef_text_fit(tx, L.lintY + 79 * S, "CTRL+S SAVES   CTRL+P PLAYS", t1,
                    L.sideW - EUI_PAD * S * 2 - 16 * S, EUI_RGB(EUI_FAINT));
    }

    /* ---- actions ---- */
    {
        static const char* ACT[3] = { "UNDO", "REDO", "REVERT" };
        const float w = (L.sideW - pad * 2 - 8 * S) / 3.0f;
        for (int i = 0; i < 3; i++) {
            const float x = L.sideX + pad + i * (w + 4 * S);
            const bool live = eui_action_live(i);
            const bool hov  = live && g_euiHotKind == EUI_ACT && g_euiHotArg == i;
            eui_panel(x, L.actY, w, L.actH, hov ? EUI_PANEL3 : EUI_PANEL);
            const float tw = ef_text_w(ACT[i], t1);
            ef_text(x + (w - tw) * 0.5f, L.actY + L.actH * 0.5f - 3 * S, ACT[i], t1,
                    EUI_RGB(live ? EUI_DIM : EUI_FAINT));
        }
    }

    /* ---- save and play ---- */
    {
        const bool hs = (g_euiHotKind == EUI_SAVE), hp = (g_euiHotKind == EUI_PLAY);
        eui_rect(L.sideX + pad, L.saveY, L.sideW - pad * 2, L.saveH, EUI_GOLD,
                 hs ? 1.0f : 0.9f);
        const char* s1 = "SAVE   .INI + .BIN";
        const float tw = ef_text_w(s1, t1);
        ef_text(L.sideX + (L.sideW - tw) * 0.5f, L.saveY + L.saveH * 0.5f - 3 * S, s1, t1,
                0.08f, 0.07f, 0.05f);

        /* In SCRIPT mode the run button splits: PLAY watches the mission, TRACE runs it
           with nothing drawn and comes back with the tick each rule fired on. They sit
           together because they are the same act -- let the mission happen -- and differ
           only in whether you are there to see it. */
        const bool split = (g_editMode == 4);
        const float fullW = L.sideW - pad * 2;
        const float playW = split ? fullW * 0.62f : fullW;
        eui_rect(L.sideX + pad, L.playY, playW, L.playH, EUI_CYAN, hp ? 1.0f : 0.9f);
        const char* s2 = split ? "PLAY" : "PLAY IN THIS WINDOW";
        const float pw = ef_text_w(s2, t1);
        ef_text(L.sideX + pad + (playW - pw) * 0.5f, L.playY + L.playH * 0.5f - 3 * S,
                s2, t1, 0.05f, 0.07f, 0.09f);
        if (split) {
            const bool ht = (g_euiHotKind == EUI_TRACE);
            const float tx = L.sideX + pad + playW + 4 * S;
            const float tw2 = fullW - playW - 4 * S;
            eui_rect(tx, L.playY, tw2, L.playH, EUI_GREEN, ht ? 1.0f : 0.85f);
            char lbl[32];
            snprintf(lbl, sizeof lbl, "TRACE %dm", g_editTraceMin);
            const float lw = ef_text_w(lbl, t1);
            ef_text(tx + (tw2 - lw) * 0.5f, L.playY + L.playH * 0.5f - 3 * S, lbl, t1,
                    0.04f, 0.08f, 0.05f);
        }
    }

    /* THE BADGE. A map with something broken in it should say so without being asked --
       that is the whole legibility rail. It sits on the readout, is red when something
       cannot work, and opens the full list. */
    if (g_editOn) {
        if (!g_checkRan) edit_check_run();
        char badge[64];
        if (g_checkErrors)
            snprintf(badge, sizeof badge, "%d PROBLEM%s", g_checkErrors,
                     g_checkErrors == 1 ? "" : "S");
        else if (g_checkWarns)
            snprintf(badge, sizeof badge, "%d TO LOOK AT", g_checkWarns);
        else
            snprintf(badge, sizeof badge, "CHECKS OUT");
        float bx, by, bw, bh;
        eui_check_badge_rect(&L, &bx, &by, &bw, &bh);
        const bool hot = (g_euiHotKind == EUI_CHECK);
        const unsigned col = g_checkErrors ? EUI_DANGER
                           : g_checkWarns  ? EUI_GOLD : EUI_GREEN;
        eui_rect(bx, by, bw, bh, hot ? EUI_PANEL3 : EUI_PANEL2, 1.0f);
        eui_rect(bx, by, 3 * S, bh, col, 1.0f);
        ef_text_fit(bx + 8 * S, by + bh * 0.5f - 3 * S, badge, EUI_TS(t1), bw - 14 * S,
                    EUI_RGB(col));
    }

    eui_draw_toast(&L, fbw, t1);
    eui_draw_menu(&L, t1);
    eui_draw_modal(&L, fbw, fbh, t1);
    eui_draw_popup(&L, fbw, fbh, t1);

    /* ---- THE POINTER, last of all -------------------------------------------------
       The game hides the OS cursor and draws its own inside draw_frame(), which is
       UNDER this panel -- so over the sidebar there was no pointer at all, and an
       interface you cannot see yourself pointing at reads as an interface that does
       not respond. Drawn here, after everything, whenever the pointer is on the
       chrome. */
    if (g_euiHotKind != EUI_MAP && g_euiMouseX >= 0.0f) {
        const float x = g_euiMouseX, y = g_euiMouseY;
        const float a = 11 * S, w = 3.4f * S;
        /* A plain arrow: black body, white fill, so it reads on gold and on near-black
           alike without a texture. */
        for (int pass = 0; pass < 2; pass++) {
            /* Pass 0 is the ENLARGED black outline, pass 1 the white body on top.
               The other order paints the outline over the fill and the whole arrow
               reads black -- on this near-black chrome, an invisible cursor. */
            const float g = pass ? 1.0f : 0.0f;
            const float o = pass ? 0.0f : w;
            glColor4f(g, g, g, 1.0f);
            glBegin(GL_TRIANGLES);
            glVertex2f(x - o * 0.4f,       y - o * 0.4f);
            glVertex2f(x + a * 0.62f + o,  y + a * 0.86f + o);
            glVertex2f(x + a * 0.06f - o,  y + a * 1.02f + o);
            glVertex2f(x - o * 0.4f,       y - o * 0.4f);
            glVertex2f(x + a * 0.06f - o,  y + a * 1.02f + o);
            glVertex2f(x - o * 0.5f,       y + a * 1.30f + o);
            glEnd();
        }
    }

    glDisable(GL_BLEND);
    end_overlay();
}

PackCell* edit_pack_cell(int cx, int cy)
{
    /* Row-major first: grown grids (edit_set_world_grid) and most baked packs store
       cell (x,y) at index y*W+x, and a whole-map repaint on a 128 grid is 16k lookups
       -- a linear scan each would be 268M compares. The scan stays as the fallback for
       any pack that orders its cells differently. */
    const size_t guess = (size_t)cy * (size_t)g_gridW + (size_t)cx;
    if (guess < g_pack.cell.size() &&
        g_pack.cell[guess].x == cx && g_pack.cell[guess].y == cy)
        return &g_pack.cell[guess];
    for (size_t i = 0; i < g_pack.cell.size(); i++)
        if (g_pack.cell[i].x == cx && g_pack.cell[i].y == cy) return &g_pack.cell[i];
    return NULL;
}

/* Point one cell's art at the tile its (template, icon) names. Returns false when this
   theater's bank has no such tile, which is a real answer rather than an error: the two
   theaters carry different banks and a template that exists in one may not in the other. */
bool edit_repaint_cell(int cx, int cy)
{
    PackCell* pc = edit_pack_cell(cx, cy);
    if (!pc || !g_editHaveBin) return false;
    const int idx  = cy * g_editBinW + cx;
    const int tmpl = g_editTmpl[idx], icon = g_editIcon[idx];

    int sea = 0;
    /* TEMPLATE_NONE is plain ground, and the cartridge picks its icon from the cell's
       own coordinates (CellClass::Clear_Icon) so a field of it does not visibly tile. */
    const int t = (tmpl == 255) ? 0 : tmpl;
    const int i = (tmpl == 255) ? ((cx & 3) | ((cy & 3) << 2)) : icon;
    const int slot = tt_slot_of(g_pack.theater, t, i, &sea);
    if (slot < 0) return false;

    const PackTex& at = g_pack.tex[g_pack.terrainTex];
    if (at.uw <= 0 || at.uh <= 0) return false;
    /* A pack whose atlas is not the packing this table was generated for takes the right
       slot pixels and lands them on the wrong art. Refusing is the same answer this
       function already gives for a tile the theater's bank does not carry, so the caller
       puts the .BIN back and the cell keeps what it had. */
    if (!tt_atlas_matches(at)) return false;
    float x0, y0;
    tt_slot_rect(slot, &x0, &y0);
    pc->u0 = x0 / (float)at.uw;
    pc->v0 = y0 / (float)at.uh;
    pc->u1 = (x0 + TT_TS) / (float)at.uw;
    pc->v1 = (y0 + TT_TS) / (float)at.uh;
    /* The sea plane shows through an alpha-hole tile, so the hole flag has to follow the
       art or painting a river leaves dry ground with a river drawn on it. */
    const unsigned char holes = (unsigned char)(sea ? 1 : 0);
    if (pc->holes != holes) g_cellHolesGen++;   /* a dry map that gains water builds its field */
    pc->holes = holes;
    return true;
}

/* Write one cell and repaint it. The .BIN is what gets saved; the PackCell is what gets
   drawn; they must not disagree. */
bool edit_paint_cell(int cx, int cy, int tmpl, int icon)
{
    if (cx < 0 || cy < 0 || cx >= g_editBinW || cy >= g_editBinH || !g_editHaveBin)
        return false;
    const int idx = cy * g_editBinW + cx;
    const unsigned char ot = g_editTmpl[idx], oi = g_editIcon[idx];
    g_editTmpl[idx] = (unsigned char)tmpl;
    g_editIcon[idx] = (unsigned char)icon;
    if (!edit_repaint_cell(cx, cy)) {
        g_editTmpl[idx] = ot; g_editIcon[idx] = oi;   /* put it back: no art for this */
        return false;
    }
    g_euiRadarDirty = 1;
    return true;
}

int elev_tier_of(int b)
{
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 5; i++) {
        const int d = b > ELEV_RUNG[i] ? b - ELEV_RUNG[i] : ELEV_RUNG[i] - b;
        if (d < bd) { bd = d; best = i; }      /* ties keep the LOWER rung */
    }
    return best;
}

const ElevCliff ELEV_CLIFF[] = {
    {  1, 1, { ELEV_S(32), 0, 0 } },
    {  2, 1, { ELEV_S(29), 0, 0 } },
    {  3, 3, { ELEV_S(3),  ELEV_S(4),  ELEV_S(5)  } },
    {  4, 1, { ELEV_S(31), 0, 0 } },
    {  5, 3, { ELEV_S(25), ELEV_S(24), ELEV_S(26) } },
    {  7, 1, { ELEV_S(34), 0, 0 } },
    {  8, 1, { ELEV_S(30), 0, 0 } },
    { 10, 3, { ELEV_S(11), ELEV_S(10), ELEV_S(12) } },
    { 11, 1, { ELEV_S(35), 0, 0 } },
    { 12, 3, { ELEV_S(17), ELEV_S(18), ELEV_S(19) } },
    { 13, 1, { ELEV_S(33), 0, 0 } },
    { 14, 1, { ELEV_S(36), 0, 0 } },
};

/* The corner mask of one block, off the coarse grid -- the same derivation the
   dress pass makes inline, needed there for NEIGHBOURS too. */
int elev_mask_at(const unsigned char* K, int bx, int by)
{
    const int kw = elev_kw();
    const int nw = K[by * kw + bx],       ne = K[by * kw + bx + 1];
    const int sw = K[(by + 1) * kw + bx], se = K[(by + 1) * kw + bx + 1];
    int lo = nw;
    if (ne < lo) lo = ne;
    if (sw < lo) lo = sw;
    if (se < lo) lo = se;
    return (nw > lo ? 1 : 0) | (ne > lo ? 2 : 0) |
           (sw > lo ? 4 : 0) | (se > lo ? 8 : 0);
}

unsigned char g_elevTier[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
unsigned char g_elevPass[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
unsigned char g_elevRamp[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
bool g_elevSeeded = false;
bool g_elevConverted = false;
bool g_elevTouched = false;

bool elev_art_gone(const unsigned char* K, int x, int y)
{
    if (x < 0 || y < 0 || x >= elev_bw() || y >= elev_bh()) return false;
    const int m = elev_mask_at(K, x, y);
    /* An outer tip's arms run along the two blocks sharing its RAISED corner; an
       inner corner's along the two sharing its LOW corner. Either way the corner
       bit of interest picks the pair. */
    int bit = 0;
    if (m == 1 || m == 2 || m == 4 || m == 8)      bit = m;
    else if (m == 7 || m == 11 || m == 13 || m == 14) bit = 15 ^ m;
    else return false;
    const int dx = (bit == 2 || bit == 8) ? 1 : -1;   /* NE/SE: east, else west  */
    const int dy = (bit == 4 || bit == 8) ? 1 : -1;   /* SW/SE: south, else north */
    return elev_rampish_b(x + dx, y) || elev_rampish_b(x, y + dy);
}

/* Read a tier field back out of the map's authored corner heights. A block's tier is
   the LOWEST of its four outer corners: that is the ground it stands on, with any cliff
   rising out of it. */
void elev_seed(void)
{
    g_elevOffLadder = 0; g_elevTotal = 0;
    memset(g_elevPass, 0, sizeof g_elevPass);
    memset(g_elevRamp, 0, sizeof g_elevRamp);
    if (g_pack.corner.empty()) { memset(g_elevTier, 1, sizeof g_elevTier); return; }
    for (int by = 0; by < elev_bh(); by++)
        for (int bx = 0; bx < elev_bw(); bx++) {
            int lo = 4;
            static const int D[4][2] = { {0,0}, {2,0}, {0,2}, {2,2} };
            for (int k = 0; k < 4; k++) {
                const int gx = 2 * bx + D[k][0], gy = 2 * by + D[k][1];
                if (gx > g_gridW || gy > g_gridH) continue;
                const int b = g_pack.corner[gy * (g_gridW + 1) + gx];
                const int t = elev_tier_of(b);
                if (t < lo) lo = t;
                if (gx >= g_mapX && gx < g_mapX + g_mapW &&
                    gy >= g_mapY && gy < g_mapY + g_mapH) {
                    g_elevTotal++;
                    int on = 0;
                    for (int r = 0; r < 5; r++) if (b == ELEV_RUNG[r]) on = 1;
                    if (!on) g_elevOffLadder++;
                }
            }
            g_elevTier[by * elev_bw() + bx] = (unsigned char)lo;
        }
    g_elevSeeded = true;
    fprintf(stderr, "edit: elevation seeded -- %d of %d playable corners are off the "
            "ladder (%.1f%%)\n", g_elevOffLadder, g_elevTotal,
            g_elevTotal ? 100.0 * g_elevOffLadder / g_elevTotal : 0.0);
}

/* The coarse corner tiers a tier field implies. MAX, not min: the cliff belongs OUTSIDE
   the plateau you painted, so raising a block raises the ground it stands on and the
   step appears around it. The cost is real and is refused below -- a low area narrower
   than three blocks has no corner left that is still low and would silently fill in. */
void elev_coarse(const unsigned char* tier, unsigned char* K /* elev_kw()^2 */)
{
    for (int gy = 0; gy <= elev_bh(); gy++)
        for (int gx = 0; gx <= elev_bw(); gx++) {
            int hi = 0;
            static const int D[4][2] = { {-1,-1}, {0,-1}, {-1,0}, {0,0} };
            for (int k = 0; k < 4; k++) {
                const int bx = gx + D[k][0], by = gy + D[k][1];
                if (bx < 0 || bx >= elev_bw() || by < 0 || by >= elev_bh()) continue;
                const int t = tier[by * elev_bw() + bx];
                if (t > hi) hi = t;
            }
            K[gy * elev_kw() + gx] = (unsigned char)hi;
        }
}

/* Corner heights by bilinear interpolation across each block. Verified against the
   cartridge: the median error of its own mid-edge corners against this formula is
   +0.000 over 12,964 samples, and of the block-centre corner -0.008. */
void elev_heights(const unsigned char* K, unsigned char* h /* (W+1)^2 */)
{
    const int kw = elev_kw(), hw = g_gridW + 1;
    for (int gy = 0; gy <= elev_bh(); gy++)
        for (int gx = 0; gx <= elev_bw(); gx++) {
            const int gx1 = gx + 1 > elev_bw() ? elev_bw() : gx + 1;
            const int gy1 = gy + 1 > elev_bh() ? elev_bh() : gy + 1;
            const int a = ELEV_RUNG[K[gy * kw + gx]];
            const int b = ELEV_RUNG[K[gy * kw + gx1]];
            const int c = ELEV_RUNG[K[gy1 * kw + gx]];
            const int d = ELEV_RUNG[K[gy1 * kw + gx1]];
            const int x0 = 2 * gx, y0 = 2 * gy;
            if (x0 <= g_gridW && y0 <= g_gridH) h[y0 * hw + x0] = (unsigned char)a;
            if (x0 + 1 <= g_gridW && y0 <= g_gridH)
                h[y0 * hw + x0 + 1] = (unsigned char)((a + b + 1) / 2);
            if (x0 <= g_gridW && y0 + 1 <= g_gridH)
                h[(y0 + 1) * hw + x0] = (unsigned char)((a + c + 1) / 2);
            if (x0 + 1 <= g_gridW && y0 + 1 <= g_gridH)
                h[(y0 + 1) * hw + x0 + 1] = (unsigned char)((a + b + c + d + 2) / 4);
        }
}

/* One of the interchangeable siblings for this mask, chosen by POSITION so the same map
   always redraws the same way and a long cliff is not visibly tiled. */
int elev_pick_cliff(int mask, int bx, int by)
{
    const ElevCliff* e = NULL;
    for (int i = 0; i < ELEV_CLIFF_N; i++)
        if ((int)ELEV_CLIFF[i].mask == mask) { e = &ELEV_CLIFF[i]; break; }
    if (!e) return -1;
    unsigned short usable[3]; int n = 0;
    for (int i = 0; i < (int)e->n; i++) {
        int sea = 0;
        if (tt_slot_of(g_pack.theater, e->t[i], 0, &sea) >= 0) usable[n++] = e->t[i];
    }
    if (!n) return -1;
    unsigned int x = (unsigned int)(bx * 73856093) ^ (unsigned int)(by * 19349663);
    x = (x ^ (x >> 13));
    return (int)usable[x % (unsigned int)n];
}

/* Why a block cannot be derived. Returns NULL when it is fine. */
const char* elev_refusal(const unsigned char* K, const unsigned char* tier,
                                int bx, int by)
{
    const int kw = elev_kw();
    const int nw = K[by * kw + bx],       ne = K[by * kw + bx + 1];
    const int sw = K[(by + 1) * kw + bx], se = K[(by + 1) * kw + bx + 1];
    int lo = nw, hi = nw;
    if (ne < lo) lo = ne; if (ne > hi) hi = ne;
    if (sw < lo) lo = sw; if (sw > hi) hi = sw;
    if (se < lo) lo = se; if (se > hi) hi = se;
    const int mask = (nw > lo ? 1 : 0) | (ne > lo ? 2 : 0) |
                     (sw > lo ? 4 : 0) | (se > lo ? 8 : 0);
    if (hi - lo > 1)
        return "a step of more than one tier at once. The cartridge has no art for it "
               "-- terrace it one rung at a time.";
    if (elev_is_saddle(mask))
        return "a diagonal pinch. There are five of these in the whole cartridge, so "
               "this editor will not guess at one -- widen it.";
    if (lo > tier[by * elev_bw() + bx])
        return "too narrow to stay low. Raised ground claims the cliff outside itself, "
               "so a low area needs to be three blocks across or it fills in.";
    return NULL;
}

void edit_read_waypoints(const char* path)
{
    edit_waypoints_clear();
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[512];
    bool in = false;
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { in = !strncasecmp(p, "[Waypoints]", 11); continue; }
        if (!in) continue;
        int k = -1, v = -1;
        if (sscanf(p, "%d=%d", &k, &v) == 2 && k >= 0 && k < EDIT_WAYPT_COUNT)
            g_waypoint[k] = v;
    }
    fclose(f);
    int n = 0;
    for (int i = 0; i < EDIT_WAYPT_COUNT; i++) if (g_waypoint[i] >= 0) n++;
    fprintf(stderr, "edit: %d waypoints (home %d, reinforce %d)\n", n,
            g_waypoint[EDIT_WAYPT_HOME], g_waypoint[EDIT_WAYPT_REINF]);
}

bool          g_editAutosave = true;
unsigned long g_editSavedAt = 0;
bool     g_editLoadedOk = false;
bool          g_editDirty = false;
bool          g_editQuitAsked = false;
unsigned long g_editQuitAskedAt = 0;

EditSnap edit_snapshot(const char* label)
{
    EditSnap s;
    s.objects  = g_objects;
    s.walls    = g_walls;
    s.tib      = g_tib;
    s.smudges  = g_smudges;
    if (g_editHaveBin) {
        s.tmpl.assign(g_editTmpl, g_editTmpl + g_editBinW * g_editBinH);
        s.icon.assign(g_editIcon, g_editIcon + g_editBinW * g_editBinH);
    }
    /* Heights AND the tier field the tool derives them from. Restoring the heights
       without the tiers would leave the next elevation stroke deriving from a field
       that no longer matches the ground. */
    if (!g_pack.corner.empty()) s.corner = g_pack.corner;
    if (g_elevSeeded) {
        s.tier.assign(g_elevTier, g_elevTier + elev_bw() * elev_bh());
        s.pass.assign(g_elevPass, g_elevPass + elev_bw() * elev_bh());
        s.ramp.assign(g_elevRamp, g_elevRamp + elev_bw() * elev_bh());
    }
    memcpy(s.waypoint, g_waypoint, sizeof s.waypoint);
    s.prior = g_editPrior;
    s.cellTrig.assign(g_cellTrig, g_cellTrig + edit_ini_cells());
    s.smoothUnlock = g_elevSmoothUnlock;
    snprintf(s.label, sizeof s.label, "%s", label ? label : "edit");
    return s;
}

void edit_restore(const EditSnap& s)
{
    g_objects = s.objects;
    g_walls   = s.walls;
    g_tib     = s.tib;
    g_smudges = s.smudges;
    if (!s.tmpl.empty() && g_editHaveBin) {
        memcpy(g_editTmpl, &s.tmpl[0], s.tmpl.size());
        memcpy(g_editIcon, &s.icon[0], s.icon.size());
        edit_repaint_all();      /* the drawn art has to follow the restored .BIN */
    }
    /* THE HEIGHTS, AND THE THREE THINGS DERIVED FROM THEM. Putting a different set of
       corners back is exactly the situation the baked light, the building pads and the
       off-the-ladder count all have to be told about: undoing an elevation edit used to
       restore the ground and leave the picture, the pads and the readout describing the
       ground that had just been taken away. Guarded on the heights ACTUALLY differing,
       so an ordinary object undo still costs nothing. */
    if (!s.corner.empty() && s.corner.size() == g_pack.corner.size()) {
        const bool hmoved =
            memcmp(&g_pack.corner[0], &s.corner[0], s.corner.size()) != 0;
        g_pack.corner = s.corner;
        if (hmoved) {
            g_shadeReady = false;
            terrain_pads_rebuild();
            sbr_recount_ladder();
        }
    }
    if (!s.tier.empty()) {
        memcpy(g_elevTier, &s.tier[0], s.tier.size());
        memcpy(g_elevPass, &s.pass[0], s.pass.size());
        memcpy(g_elevRamp, &s.ramp[0], s.ramp.size());
    }
    memcpy(g_waypoint, s.waypoint, sizeof g_waypoint);
    g_editPrior = s.prior;
    if ((int)s.cellTrig.size() == edit_ini_cells())
        memcpy(g_cellTrig, &s.cellTrig[0], s.cellTrig.size() * sizeof(short));
    /* THE AUTO HEIGHTMAP'S REPORT DESCRIBES ONE STATE OF THE GROUND, and this is the
       function that puts a different one back. Undo, redo, revert and the importer's own
       rollback all come through here, so this is the one place that has to say so. */
    ah_report_clear();
    g_elevSmoothUnlock = s.smoothUnlock;
    g_euiRadarDirty = 1;
    /* An armed index survives, but a MOVE in flight cannot: the object it was holding
       may not exist any more. */
    g_editDragObj = -1;
}

/* Commit a snapshot taken before a mutation that has now succeeded. */
void edit_commit(EditSnap& before)
{
    /* THE FIRST SNAPSHOT EVER PUSHED IS THE MAP AS LOADED, by definition -- it is the
       state before the first edit. Taking the REVERT baseline here rather than at boot
       removes an ordering problem that had already bitten: the obvious place, right
       after refresh_objects(), runs BEFORE g_editOn is set, so the capture was skipped
       and revert silently did nothing. */
    if (!g_editLoadedOk) { g_editLoaded = before; g_editLoadedOk = true; }
    /* EVERY mutating edit lands here, which makes it the one place the check has to be
       told the map has moved on. Doing it per-edit-site would have meant remembering
       it at each of them, and the one that was forgotten would leave the badge quietly
       describing a map that no longer exists. */
    edit_check_dirty();
    /* AND THE SAME ARGUMENT: every undoable mutation lands here, so this is where the
       auto heightmap's report is told the ground has moved. A stroke of the rung brush
       after a fit would otherwise leave marks describing corners that are no longer
       there, and a report that outlives its map is worse than no report. The fit itself
       commits BEFORE it fills the report in, so it does not clear its own. */
    ah_report_clear();
    /* THE MAP NO LONGER MATCHES THE DISK. Same argument as the line above: this is the
       one place every undoable mutation reaches, so it is the one place that has to say
       so. Doing it per-edit-site would mean remembering it at each of them, and the one
       that was forgotten would let ESC throw the work away without asking. */
    g_editDirty = true;
    g_undo.push_back(before);
    if ((int)g_undo.size() > EDIT_UNDO_MAX) g_undo.erase(g_undo.begin());
    /* A new edit invalidates the redo branch, which is what every editor does and what
       the browser one does too. */
    g_redo.clear();

    /* AUTOSAVE, off the same flag and the same funnel.
       A clock on its own would rewrite an unchanged file forever, so the trigger is an
       EDIT that arrives more than EDIT_AUTOSAVE_FRAMES after the last write: no edits,
       no writes, and the most an unattended crash can cost is that interval plus the
       edit in hand. It writes where SAVE writes -- user_maps/, never the cartridge's own
       missions -- and it toasts like SAVE does, because a write to the disk that says
       nothing is indistinguishable from one that failed. */
    if (g_editAutosave && g_editDirty &&
        g_editFrame - g_editSavedAt >= EDIT_AUTOSAVE_FRAMES)
        edit_save();
}
