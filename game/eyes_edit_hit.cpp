/* eyes_edit_hit.cpp -- map editor: clicks and painting.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void edit_undo(void)
{
    if (g_undo.empty()) { fprintf(stderr, "edit: nothing to undo\n"); return; }
    EditSnap now = edit_snapshot(g_undo.back().label);
    g_redo.push_back(now);
    {
        char sub[128];
        snprintf(sub, sizeof sub, "%d steps left", (int)g_undo.size() - 1);
        edit_toast(EUI_DIM, g_undo.back().label, sub);
    }
    edit_restore(g_undo.back());
    g_undo.pop_back();
}

void edit_redo(void)
{
    if (g_redo.empty()) { fprintf(stderr, "edit: nothing to redo\n"); return; }
    EditSnap now = edit_snapshot(g_redo.back().label);
    g_undo.push_back(now);
    {
        char sub[128];
        snprintf(sub, sizeof sub, "%d steps left", (int)g_redo.size() - 1);
        edit_toast(EUI_DIM, g_redo.back().label, sub);
    }
    edit_restore(g_redo.back());
    g_redo.pop_back();
}

void edit_revert(void)
{
    if (!g_editLoadedOk) { fprintf(stderr, "edit: nothing to revert to\n"); return; }
    if (g_undo.empty()) { fprintf(stderr, "edit: no edits to revert\n"); return; }
    EditSnap now = edit_snapshot("revert");
    g_undo.push_back(now);          /* revert is itself undoable */
    if ((int)g_undo.size() > EDIT_UNDO_MAX) g_undo.erase(g_undo.begin());
    g_redo.clear();
    edit_restore(g_editLoaded);
    {
        char sub[128];
        snprintf(sub, sizeof sub, "back to %d objects", (int)g_objects.size());
        edit_toast(EUI_GOLD, "REVERTED TO SAVED", sub);
    }
}

void edit_wall_mask(int x, int y)
{
    WallCell* w = edit_wall_at(x, y);
    if (!w) return;
    /* Only the same KIND connects. A sandbag line running into a chain fence reads as
       two walls meeting, which is what the 1995 game shows. */
    static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
    int mask = 0;
    for (int i = 0; i < 4; i++) {
        const WallCell* n = edit_wall_at(x + DX[i], y + DY[i]);
        if (n && n->kind == w->kind) mask |= (1 << i);
    }
    w->icon = (unsigned char)mask;
}

void edit_wall_put(int x, int y, int kind)
{
    EditSnap before = edit_snapshot(WALL_NAME[kind]);
    WallCell* w = edit_wall_at(x, y);
    if (w) {
        w->kind = (unsigned char)kind;
    } else {
        WallCell wc;
        memset(&wc, 0, sizeof wc);
        wc.x = (short)x; wc.y = (short)y;
        wc.kind = (unsigned char)kind;
        wc.dmg = 0;
        /* A wall the editor lays belongs to the house that will own it in play, which
           is what decides whether it can be sold. */
        snprintf(wc.owner, sizeof wc.owner, "%s", EUI_HOUSES[g_editOwner].key);
        g_walls.push_back(wc);
    }
    edit_wall_mask(x, y);
    edit_wall_mask(x, y - 1); edit_wall_mask(x + 1, y);
    edit_wall_mask(x, y + 1); edit_wall_mask(x - 1, y);
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: wall %s at %d,%d  [%d cells]\n",
            WALL_NAME[kind], x, y, (int)g_walls.size());
}

/* ------------------------------------------------------------------------------------
 *  The tiberium brush
 *
 *  One cell per click, the same as a wall, and the arithmetic that sizes the cell lives
 *  up beside the other cell tests. There is ONE brush for the whole group on purpose:
 *  the engine throws the TI number away. MapClass::Overpass runs over the playable
 *  rectangle as the scenario is read (scenarioini.cpp:489, map.cpp:906) and
 *  Tiberium_Adjust re-picks the overlay at random across TIBERIUM1..12 for every cell
 *  (cell.cpp:1912), so twelve palette entries would be twelve ways to author a number
 *  nobody reads back.
 * ---------------------------------------------------------------------------------- */
void edit_tib_put(int x, int y)
{
    if (edit_tib_index(x, y) >= 0) {
        /* Painting where paint already is is neither a refusal nor an edit: nothing
           changed, so nothing goes on the undo stack for it. */
        fprintf(stderr, "edit: %d,%d is already tiberium\n", x, y);
        return;
    }
    EditSnap before = edit_snapshot("tiberium");
    TibCell tc;
    memset(&tc, 0, sizeof tc);
    tc.x = (short)x; tc.y = (short)y;
    /* WHICH OF THE TWELVE, chosen per cell rather than left at zero. Overpass re-picks
       it the moment the map is read, so this number never survives being played; what it
       decides is whether the field the AUTHOR is looking at is twelve crystal sprites or
       the same one two hundred times. Hashed off the cell -- the renderer's own hash --
       so the same map always draws the same way. */
    tc.kind = (unsigned char)(tib_hash((unsigned)x, (unsigned)y, 0u) % 12u);
    tc.stage = 0;
    g_tib.push_back(tc);
    edit_tib_restage(x, y);
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: tiberium at %d,%d  [%d cells]\n", x, y, (int)g_tib.size());
}

int eui_hit(float mx, float my, int fbw, int fbh, int* arg)
{
    /* AN OPEN PICKER OWNS EVERY CLICK, like a menu. Its rows answer, and anywhere else
       is DEAD -- the click handler closes it on a dead hit rather than activating
       whatever sat underneath, which is how every menu on earth behaves. */
    if (g_popKind != POP_NONE) {
        EuiLayout PL;
        eui_layout(fbw, fbh, &PL);
        float px, py, pw, ph;
        int rows;
        eui_pop_rect(&PL, fbh, &px, &py, &pw, &ph, &rows);
        const float rowH = 26 * PL.s;
        for (int r = 0; r < rows; r++) {
            const int i = g_popScroll + r;
            if (i >= (int)g_popItems.size()) break;
            if (mx >= px && mx < px + pw &&
                my >= py + 4 * PL.s + r * rowH && my < py + 4 * PL.s + (r + 1) * rowH) {
                *arg = i;
                return EUI_POPITEM;
            }
        }
        return EUI_DEAD;
    }
    *arg = -1;
    if (!g_editOn) return EUI_MAP;
    EuiLayout L; eui_layout(fbw, fbh, &L);
    const float S = L.s, pad = EUI_PAD * S;
    const float lx = mx, ly = my;
    #define EUI_IN(X,Y,W,H) (lx >= (X) && lx < (X)+(W) && ly >= (Y) && ly < (Y)+(H))

    /* A MODAL TAKES EVERYTHING. Nothing behind it is reachable, which is what makes it
       a modal rather than a floating panel that happens to be on top. */
    if (g_euiModal) {
        float mx2, my2, mw, mh;
        eui_modal_rect(&L, fbw, fbh, &mx2, &my2, &mw, &mh);
        for (int i = 0; i < 2; i++) {
            float bx, by, bw, bh;
            eui_modal_btn_rect(&L, fbw, fbh, i, &bx, &by, &bw, &bh);
            if (EUI_IN(bx, by, bw, bh)) { *arg = i; return EUI_MODALBTN; }
        }
        /* CHECK is a readout with one button; everything inside it is text. */
        if (g_euiModal == MODAL_CHECK) return EUI_DEAD;
        if (g_euiModal == MODAL_NEW) {
            for (int g = 0; g < 3; g++)
                for (int i = 0; i < (g == 0 ? EUI_SIZE_N
                                   : g == 1 ? EUI_THEATER_N : NEWKIND_N); i++) {
                    float ox, oy, ow, oh;
                    eui_modal_opt_rect(&L, fbw, fbh, g, i, &ox, &oy, &ow, &oh);
                    if (EUI_IN(ox, oy, ow, oh)) {
                        /* THE CUSTOM ROW IS NOT A CHOICE, IT IS A FIELD, so it answers
                           the one hit kind whose handler asks this file to open the
                           typed entry under the pointer and start text input. The
                           opener selects the row as well, so a single click both picks
                           CUSTOM and puts the caret in it. */
                        if (g == 0 && i == EUI_SIZE_CUSTOM) {
                            *arg = -1;
                            return EUI_RENAME;
                        }
                        /* The kind group answers with its VALUE, not with its row. What
                           receives this stores the number as given, and the two orders
                           are deliberately different. */
                        *arg = g * 10 + (g == 2 ? NEWKIND_ROW[i] : i);
                        return EUI_MODALOPT;
                    }
                }
        } else if (g_euiModal == MODAL_OPEN) {
            /* EUI_IN IS A TEXTUAL MACRO OVER lx AND ly, and those two names belong to
               the POINTER, declared at the head of this function. Naming the list's own
               origin lx and ly here shadowed them, so every test inside this block
               compared the pointer against itself: tab 0 reduced to lx >= lx &&
               lx < lx + tw, true for any click anywhere in the dialog. The dialog
               answered "tab 0" to everything, no row could be selected, and a map editor
               that cannot reopen its own maps is not one. The origin is olx/oly now, and
               no local in this function may take either of the macro's two names. */
            const float pad = 18 * S;
            const float olx = mx2 + pad, oly = my2 + 74 * S;
            const float lw = mw - pad * 2, lh = mh - 74 * S - 60 * S;
            const float tw = (lw - 6 * S) * 0.5f;
            for (int i = 0; i < 2; i++)
                if (EUI_IN(olx + i * (tw + 6 * S), oly, tw, 28 * S)) {
                    *arg = 30 + i; return EUI_MODALOPT;
                }
            /* ONLY THE ROWS THE DRAW PAINTS MAY ANSWER. eui_draw_openlist stops at the
               last entry of the shown tab; the hit test ran the full height of the list,
               so the empty space under a short list answered as a row that is not there.
               The dispatcher survived it -- edit_maplist_at returns -1 and the selection
               is left alone -- but a rectangle that answers and is not drawn is the exact
               defect the layout harness exists to catch. */
            const int shown = edit_maplist_count(g_mapListTab ? 'O' : 'U');
            int rows = (int)((lh - 40 * S) / (24 * S));
            if (rows > shown - g_mapListScroll) rows = shown - g_mapListScroll;
            for (int r = 0; r < rows; r++) {
                float x, y, w, h;
                eui_openlist_row_rect(olx, oly, lw, S, r, &x, &y, &w, &h);
                if (EUI_IN(x, y, w, h)) { *arg = 40 + r; return EUI_MODALOPT; }
            }
        }
        return EUI_DEAD;
    }

    /* The menu, when it is open, likewise takes everything under it. */
    {
        float bx, by, bw, bh;
        eui_menu_rect(&L, &bx, &by, &bw, &bh);
        if (EUI_IN(bx, by, bw, bh)) return EUI_MENUBTN;
        if (g_euiMenuOpen) {
            for (int i = 0; i < EUI_MENU_N; i++) {
                if (EUI_MENU[i].id == EMENU_SEP) continue;
                float ix, iy, iw, ih;
                eui_menu_item_rect(&L, i, &ix, &iy, &iw, &ih);
                if (EUI_IN(ix, iy, iw, ih)) { *arg = i; return EUI_MENUITEM; }
            }
        }
    }

    if (my < L.topH) return EUI_DEAD;

    /* The view bar, across the bottom of the map area. */
    if (mx < L.sideX && my >= L.barY) {
        int n = 0;
        const EuiToggle* T = eui_toggles(&n);
        for (int i = 0; i < n; i++) {
            float x, y, w, h;
            eui_toggle_rect(&L, i, &x, &y, &w, &h);
            /* Same rule as STARTS: the draw leaves the bar's readout room and breaks
               here, so the hit test must too, or a narrow window puts an invisible
               toggle over the readout. */
            if (x + w > L.sideX - EUI_BAR_READOUT * L.s) break;
            if (EUI_IN(x, y, w, h)) { *arg = i; return EUI_VIEW; }
        }
        (void)T;
        return EUI_DEAD;
    }

    /* The rail, before the map: it is chrome on the left edge, and the map starts to
       the right of it. */
    if (mx < L.railW) {
        const float x = (L.railW - L.toolSz) * 0.5f;
        for (int i = 0; i <= TOOL_COUNT; i++) {
            const float y = (i == TOOL_COUNT) ? L.camY
                                              : L.toolY0 + i * (L.toolSz + 2 * S);
            if (EUI_IN(x, y, L.toolSz, L.toolSz)) { *arg = i; return EUI_TOOL; }
        }
        return EUI_DEAD;
    }
    /* In SCRIPT mode the map area is the node canvas, so a click there is a node and
       not a placement. */
    if (g_editMode == 4 && !g_zonePaint && !g_tagMode && !g_enhPaint &&
        mx < L.sideX) {
        if (g_scriptView == 2) {
            /* Carrier pins first (they overlap the cards), then the carrier boxes. */
            for (size_t i = 0; i < g_enh.size(); i++) {
                float x, y, w, h;
                eui_enh_card_rect(&L, (int)i, &x, &y, &w, &h);
                const float r = EUI_PIN_R * S + 3 * S;
                if (EUI_IN(x + w - r, y + h * 0.5f - r, r * 2, r * 2)) {
                    *arg = (int)i;
                    return EUI_CARRIERPIN;
                }
            }
            {
                int carriers[64];
                const int nc = enh_carrier_list(carriers, 64);
                for (int c = 0; c < nc; c++) {
                    float bx, by, bw, bh;
                    eui_carrier_rect(&L, c, &bx, &by, &bw, &bh);
                    if (EUI_IN(bx - EUI_PIN_R * S - 4 * S, by,
                               bw + EUI_PIN_R * S + 4 * S, bh)) {
                        *arg = c;
                        return EUI_CARRIERBOX;
                    }
                }
            }
            if (g_enhSel >= 0 && g_enhSel < (int)g_enh.size()) {
                float x, y, w, h;
                eui_enh_card_rect(&L, g_enhSel, &x, &y, &w, &h);
                if (EUI_IN(x + 8 * S, y + 2 * S, 110 * S, 16 * S)) {
                    *arg = 2;
                    return EUI_RENAME;
                }
            }
            for (size_t i = 0; i < g_enh.size(); i++) {
                float x, y, w, h;
                eui_enh_card_rect(&L, (int)i, &x, &y, &w, &h);
                if (EUI_IN(x, y, w, h)) { *arg = (int)i; return EUI_ENHCARD; }
            }
            if (g_enhSel >= 0 && g_enhSel < (int)g_enh.size())
                for (int i = 0; i < g_enh[g_enhSel].nclause; i++) {
                    float x, y, w, h;
                    eui_enh_clause_rect(&L, i, &x, &y, &w, &h);
                    if (g_enh[g_enhSel].clause[i].kind == ENH_ZONE) {
                        const float r = EUI_PIN_R * S + 3 * S;
                        if (EUI_IN(x + w - r, y + h * 0.5f - r, r * 2, r * 2)) {
                            *arg = i;
                            return EUI_ENHZONEPIN;
                        }
                    }
                    if (EUI_IN(x, y, w, h)) { *arg = i; return EUI_ENHCLAUSE; }
                }
            return EUI_DEAD;
        }
        if (g_scriptView == 1) {
            if (g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                float x, y, w, h;
                eui_team_card_rect(&L, g_teamSel, &x, &y, &w, &h);
                if (EUI_IN(x + 8 * S, y + 2 * S, 110 * S, 16 * S)) {
                    *arg = 1;
                    return EUI_RENAME;
                }
            }
            for (size_t i = 0; i < g_teams.size(); i++) {
                float x, y, w, h;
                eui_team_card_rect(&L, (int)i, &x, &y, &w, &h);
                if (EUI_IN(x, y, w, h)) { *arg = (int)i; return EUI_TEAMCARD; }
            }
            if (g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                const int nOrd = g_teams[g_teamSel].nmission;
                const int last = (nOrd < TEAM_MISSION_MAX) ? nOrd : nOrd - 1;
                for (int i = 0; i <= last; i++) {
                    float x, y, w, h;
                    eui_team_order_rect(&L, i, &x, &y, &w, &h);
                    if (EUI_IN(x, y, w, h)) { *arg = i; return EUI_TEAMORDER; }
                }
            }
            return EUI_DEAD;
        }
        /* PINS FIRST. A pin sits on the card's edge and overlaps it, and the pin is the
           smaller, more deliberate target -- so it wins, exactly as it does in a node
           editor. Only rules whose action can carry a team have one. */
        for (size_t i = 0; i < g_triggers.size(); i++) {
            const float r = EUI_PIN_R * S + 3 * S;
            float px, py;
            if (trig_action_has_team(g_triggers[i].action)) {
                eui_rule_pin(&L, (int)i, &px, &py);
                if (EUI_IN(px - r, py - r, r * 2, r * 2)) { *arg = (int)i; return EUI_RULEPIN; }
            }
            if (g_triggers[i].event == 1) {
                eui_zone_pin(&L, (int)i, &px, &py);
                if (EUI_IN(px - r, py - r, r * 2, r * 2)) { *arg = (int)i; return EUI_ZONEPIN; }
            }
            if (trig_event_reads_tag(g_triggers[i].event)) {
                eui_watch_pin(&L, (int)i, &px, &py);
                if (EUI_IN(px - r, py - r, r * 2, r * 2)) { *arg = (int)i; return EUI_WATCHPIN; }
            }
        }
        for (size_t k = 0; k < g_teams.size(); k++) {
            float tx, ty, tw, th;
            eui_wire_team_rect(&L, (int)k, &tx, &ty, &tw, &th);
            /* The drop target is the box AND its pin, widened to the left so a wire
               dropped just short of the box still lands. */
            if (EUI_IN(tx - EUI_PIN_R * S - 4 * S, ty, tw + EUI_PIN_R * S + 4 * S, th)) {
                *arg = (int)k; return EUI_WIRETEAM;
            }
        }
        if (g_trigSel >= 0 && g_trigSel < (int)g_triggers.size()) {
            float x, y, w, h;
            eui_script_node_rect(&L, g_trigSel, &x, &y, &w, &h);
            if (EUI_IN(x + 8 * S, y + 2 * S, 110 * S, 18 * S)) {
                *arg = 0;
                return EUI_RENAME;
            }
        }
        for (size_t i = 0; i < g_triggers.size(); i++) {
            float x, y, w, h;
            eui_script_node_rect(&L, (int)i, &x, &y, &w, &h);
            if (EUI_IN(x, y, w, h)) { *arg = (int)i; return EUI_SCRIPTNODE; }
        }
        return EUI_DEAD;
    }
    if (mx < L.sideX) return EUI_MAP;

    if (EUI_IN(L.radarX, L.radarY, L.radarW, L.radarH)) {
        const int cx = (int)((lx - L.radarX - 3 * S) / (L.radarW - 6 * S) * (float)g_gridW);
        const int cy = (int)((ly - L.radarY - 3 * S) / (L.radarH - 6 * S) * (float)g_gridH);
        /* The arg is a flat cell in the map's own INI stride; the RADAR handler
           decodes it with the same stride. */
        *arg = (cy < 0 ? 0 : cy >= g_gridH ? g_gridH - 1 : cy) * edit_ini_w()
             + (cx < 0 ? 0 : cx >= g_gridW ? g_gridW - 1 : cx);
        return EUI_RADAR;
    }
    {
        /* Claimed BEFORE the per-mode panels: it sits in the readout block, which those
           panels can reach into when the window is short. */
        float bx, by, bw, bh;
        eui_check_badge_rect(&L, &bx, &by, &bw, &bh);
        if (EUI_IN(bx, by, bw, bh)) return EUI_CHECK;
    }
    for (int i = 0; i < 5; i++)
        if (EUI_IN(L.sideX + pad + i * (L.modeW + pad), L.modeY, L.modeW, L.modeH)) {
            *arg = i; return EUI_MODE;
        }
    if (g_editMode == 4) {
        /* The strip the house chips use elsewhere is the RULES/TEAMS switch here. It
           has to be claimed before the owner loop, which would otherwise answer for it
           and quietly change which house new objects belong to. */
        const float vw = (L.sideW - pad * 2 - 4 * S * 2) / 3.0f;
        for (int i = 0; i < 3; i++)
            if (EUI_IN(L.sideX + pad + i * (vw + 4 * S), L.ownerY, vw, L.ownerH)) {
                *arg = i; return EUI_SCRIPTVIEW;
            }
    } else if (g_editMode == 2) {
        /* THE ELEVATION PAGE TABS SIT IN THE SAME BAND, and are claimed here for the
           same reason the RULES/TEAMS switch is: the owner loop below would otherwise
           answer for them. ELEVATN draws no house chips -- a tile has no house -- so
           this band was answering EUI_OWNER over ground nothing was drawn on. */
        for (int i = 0; i < 2; i++) {
            float tx, ty, tw, th;
            if (!eui_sbr_tab_rect(&L, i, &tx, &ty, &tw, &th)) break;
            if (EUI_IN(tx, ty, tw, th)) { *arg = i; return EUI_SBRPAGE; }
        }
    } else
    for (int i = 0; i < eui_owner_n(); i++) {
        float ox, oy, ow, oh;
        eui_owner_chip_rect(&L, i, &ox, &oy, &ow, &oh);
        if (EUI_IN(ox, oy, ow, oh)) { *arg = i; return EUI_OWNER; }
    }
    if (g_editMode == 4) {
        eui_script_row_clamp(&L);
        for (int row = g_scriptRowOff,
                 stop = g_scriptRowOff + eui_script_rows_fit(&L);
             row < stop; row++) {
            float x, y, w, h;
            eui_script_row_rect(&L, row, &x, &y, &w, &h);
            if (!EUI_IN(x, y, w, h)) continue;
            /* Two rows in the team view are strips of chips rather than one value. */
            if (g_scriptView == 2 && g_enhSel >= 0 && g_enhSel < (int)g_enh.size() &&
                row == 4) {
                for (int i = 0; i < ENH_CLAUSE_MAX; i++) {
                    float cx, cy, cw, ch;
                    eui_enh_chip_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    if (EUI_IN(cx, cy, cw, ch)) { *arg = i; return EUI_ENHCHIP; }
                }
            }
            if (g_scriptView == 1 && g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                if (row == 3) for (int i = 0; i < TEAM_CLASS_MAX; i++) {
                    float cx, cy, cw, ch;
                    eui_team_slot_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    if (EUI_IN(cx, cy, cw, ch)) { *arg = i; return EUI_TEAMSLOT; }
                }
                if (row == 13) for (int i = 0; i < 5; i++) {
                    float cx, cy, cw, ch;
                    eui_team_flag_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    if (EUI_IN(cx, cy, cw, ch)) { *arg = i; return EUI_TEAMFLAG; }
                }
            }
            *arg = row; return EUI_SCRIPTROW;
        }
    } else if (g_editMode == 3) {
        for (int row = 0; row < eui_start_rows(); row++) {
            if (eui_start_slot(row) < 0) continue;
            float x, y, w, h;
            eui_start_rect(&L, row, &x, &y, &w, &h);
            /* STOP WHERE THE DRAW STOPS. eui_draw_starts breaks at this same bound and
               this did not, so in a short window the rows nobody could see were still
               clickable -- and STARTS is tested before ACT, SAVE and PLAY, so those
               invisible rows swallowed UNDO, REDO, REVERT and the top of SAVE. */
            if (y + h > L.lintY) break;
            if (EUI_IN(x, y, w, h)) { *arg = row; return EUI_START; }
        }
    } else if (g_editMode == 2 && g_sbrPage == 1) {
        /* THE SMOOTH PAGE. Its rows come from the same four functions the draw calls,
           so a row the draw skipped for want of height is a row this skips too. */
        for (int i = 0; i < 3; i++) {
            float x, y, w, h;
            if (!eui_sbr_tool_rect(&L, i, &x, &y, &w, &h)) break;
            if (EUI_IN(x, y, w, h)) { *arg = i; return EUI_SBRTOOL; }
        }
        for (int i = 0; i < SBR_SLIDER_N; i++) {
            float x, y, w, h;
            if (!eui_sbr_slider_rect(&L, i, &x, &y, &w, &h)) break;
            if (EUI_IN(x, y, w, h)) { *arg = i; return EUI_SBRSLIDER; }
        }
        /* fall through to the action row, save and play, which are shared */
    } else if (g_editMode == 2) {
        /* The elevation panel replaces the category strip and the grid, and its
           geometry is laid out by eui_draw_elev -- repeated here rather than shared,
           and --uitest is what keeps the two honest. */
        float y = eui_elev_top(&L);
        if (!elev_ready()) {
            const float bh = 34 * S, bw = L.sideW - pad * 4;
            if (EUI_IN(L.sideX + pad * 2, y + 140 * S, bw, bh)) return EUI_ELEVGATE;
            /* THE FIT IS ON THIS CARD TOO, and it is not behind the gate: it reads
               cliff art out of the .BIN and writes corner bytes, and neither of those
               needs the ladder. Tested after CONVERT because the two rectangles do not
               overlap and CONVERT is the one that has always been here. */
            {
                float ax, ay, aw, ahh;
                if (eui_elev_auto_rect(&L, &ax, &ay, &aw, &ahh) &&
                    EUI_IN(ax, ay, aw, ahh)) return EUI_ELEVAUTO;
            }
            /* AND THEN FALL THROUGH, WHICH THIS BRANCH DID NOT DO. It returned
               EUI_DEAD here, and the action row, SAVE and PLAY are tested BELOW the
               whole panel chain -- so on any map that arrives off the ladder, with the
               ELEVATION panel open, UNDO, REDO, REVERT, SAVE and PLAY every one of
               them answered dead and not one could be clicked. It went unseen because
               the layout harness set g_elevConverted for every elevation pass it made
               and so never walked this card once. Those five controls are drawn under
               every panel and are not part of this card; the ready side has always
               fallen through to them and now both sides do. Undoing a fit from the
               card the fit is on is the immediate reason it has to. */
        } else {
        {
            const float w = (L.sideW - pad * 2 - 4 * 3 * S) / 5.0f;
            for (int i = 0; i < 5; i++)
                if (EUI_IN(L.sideX + pad + i * (w + 3 * S), y, w, 32 * S)) {
                    *arg = i; return EUI_ELEVRUNG;
                }
        }
        y += 32 * S + pad;
        for (int i = 0; i < 3; i++) {
            if (EUI_IN(L.sideX + pad, y, L.sideW - pad * 2, 34 * S)) {
                *arg = i; return EUI_ELEVTOOL;
            }
            y += 34 * S + 4 * S;
        }
        y += pad;
        {
            const float w = (L.sideW - pad * 2 - 2 * 4 * S) / 3.0f;
            for (int i = 0; i < 3; i++)
                if (EUI_IN(L.sideX + pad + i * (w + 4 * S), y, w, 30 * S)) {
                    *arg = i; return EUI_ELEVBRUSH;
                }
        }
        {
            float bx, by, bw, bh;
            if (eui_elev_import_rect(&L, 0, &bx, &by, &bw, &bh) &&
                EUI_IN(bx, by, bw, bh)) return EUI_ELEVIMPORT;
            if (eui_elev_import_rect(&L, 1, &bx, &by, &bw, &bh) &&
                EUI_IN(bx, by, bw, bh)) return EUI_ELEVNEXT;
            /* AND THE ROW UNDER THEM. Before the cliff cells, because it sits above
               them and the drawer's first row starts where this one ends. */
            if (eui_elev_auto_rect(&L, &bx, &by, &bw, &bh) &&
                EUI_IN(bx, by, bw, bh)) return EUI_ELEVAUTO;
        }
        {
            int list[64];
            const int n = eui_cliff_list(list, 64);
            for (int k = 0; k < n; k++) {
                float cx, cy, cw, ch;
                if (!eui_cliff_cell_rect(&L, k, &cx, &cy, &cw, &ch)) break;
                if (EUI_IN(cx, cy, cw, ch)) { *arg = list[k]; return EUI_CLIFFITEM; }
            }
        }
        if (EUI_IN(L.sideX + pad, L.actY, L.sideW - pad * 2, L.actH)) { }
        }
        /* fall through to the action row, save and play, which are shared */
    } else
    for (int i = 0; i < eui_cat_count(); i++)
        if (EUI_IN(L.sideX + pad + i * (L.catW + 3 * S), L.catY, L.catW, L.catH)) {
            *arg = i; return EUI_TABC;
        }
    /* THE ACTION ROW, SAVE AND PLAY BEFORE THE GRID. The grid has a minimum height and
       the buttons are pinned to the bottom, so in a short window the clamped grid
       overlaps them -- and the grid returns EUI_DEAD for an interior miss, which would
       swallow SAVE. Testing the buttons first costs nothing and cannot be got wrong. */
    {
        const float w = (L.sideW - pad * 2 - 8 * S) / 3.0f;
        for (int i = 0; i < 3; i++)
            if (EUI_IN(L.sideX + pad + i * (w + 4 * S), L.actY, w, L.actH)) {
                *arg = i; return EUI_ACT;
            }
    }
    if (EUI_IN(L.sideX + pad, L.saveY, L.sideW - pad * 2, L.saveH)) return EUI_SAVE;
    if (g_editMode == 4) {
        const float fullW = L.sideW - pad * 2;
        const float playW = fullW * 0.62f;
        if (EUI_IN(L.sideX + pad, L.playY, playW, L.playH)) return EUI_PLAY;
        if (EUI_IN(L.sideX + pad + playW + 4 * S, L.playY, fullW - playW - 4 * S,
                   L.playH)) return EUI_TRACE;
    } else
    if (EUI_IN(L.sideX + pad, L.playY, L.sideW - pad * 2, L.playH)) return EUI_PLAY;
    if (g_editMode < 2 && EUI_IN(L.gridX, L.gridY, L.gridW, L.gridH)) {
        const int col = (int)((lx - L.gridX - 3 * S) / (L.tileW + L.gap));
        const int row = (int)((ly - L.gridY - 3 * S) / (L.tileH + L.gap));
        if (col >= 0 && col < L.cols && row >= 0) {
            const int idx = eui_grid_scroll() * L.cols + row * L.cols + col;
            if (idx < eui_grid_n()) {
                /* In terrain mode the argument is an index into the drawer, not into
                   EDIT_ITEMS: the two palettes hold different things. */
                *arg = (g_editMode == 1) ? idx : EDIT_KIND_FIRST[g_editTab] + idx;
                return EUI_ITEM;
            }
        }
        return EUI_DEAD;
    }
    #undef EUI_IN
    return EUI_DEAD;
}

/* The wheel scrolls the drawer when the pointer is over it, and the camera otherwise. */
bool eui_wheel(float mx, float my, int fbw, int fbh, int dir)
{
    if (!g_editOn) return false;
    EuiLayout L; eui_layout(fbw, fbh, &L);
    /* An open picker scrolls before anything else does. */
    if (g_popKind != POP_NONE) {
        g_popScroll -= dir;
        eui_pop_clamp();
        return true;
    }
    /* A MODAL OWNS THE WHEEL. It used to own only the CHECK one, so OPEN MAP printed
       "WHEEL SCROLLS" under a list of 95 missions and scrolled none of them -- and the
       wheel fell through to the panel behind, scrolling a drawer nobody could see. */
    if (g_euiModal) {
        int* sc = (g_euiModal == MODAL_CHECK) ? &g_checkScroll
                : (g_euiModal == MODAL_OPEN)  ? &g_mapListScroll : NULL;
        const int last = (g_euiModal == MODAL_CHECK) ? (int)g_check.size() - 1
                       : (g_euiModal == MODAL_OPEN)
                           ? edit_maplist_count(g_mapListTab ? 'O' : 'U') - 1 : 0;
        if (sc) {
            *sc -= dir;
            if (*sc > last) *sc = last;
            if (*sc < 0)    *sc = 0;
        }
        return true;                 /* NEW MAP has no list; it still eats the wheel */
    }
    if (my < L.topH) return false;
    /* The canvas. It never scrolled at all before, which meant a mission with more
       rules than fit down the window simply hid the rest -- SCG09EA has eighteen
       teams and the window shows about ten. */
    if (g_editMode == 4 && mx < L.sideX && !g_zonePaint && !g_tagMode && !g_enhPaint) {
        const float step = 40.0f * L.s;
        /* THREE views, not two. This was a two-way ternary, so ENHANCED measured its
           span against the number of TEAMS -- and a map with rules but no teams could
           not scroll its rule list at all. */
        const int n = (g_scriptView == 2) ? (int)g_enh.size()
                    : (g_scriptView == 1) ? (int)g_teams.size()
                                          : (int)g_triggers.size();
        float card, gap;
        if (g_scriptView) { card = 42 * L.s; gap = 6 * L.s; }   /* teams and enhanced */
        else              { card = 58 * L.s; gap = 10 * L.s; }
        float span = n * (card + gap);
        float room = L.barY - L.topH - 40 * L.s;
        float max = span - room;
        if (max < 0) max = 0;
        g_scriptScroll -= dir * step;
        if (g_scriptScroll > max) g_scriptScroll = max;
        if (g_scriptScroll < 0)   g_scriptScroll = 0;
        return true;
    }
    if (mx < L.sideX) return false;
    /* SCRIPT has no item grid; the same area is the property rows, and in a short
       window there are more of them than fit. */
    if (g_editMode == 4) {
        if (my >= L.catY && my < L.lintY) {
            g_scriptRowOff -= dir;
            eui_script_row_clamp(&L);
        }
        return true;
    }
    /* STARTS has no item grid either, and twenty-eight waypoint rows fit no window, so
       the wheel moves the window over them. Without this arm the wheel fell through to
       the palette test below and scrolled the object drawer -- a drawer this mode does
       not draw, so the wheel did nothing anyone could see. */
    if (g_editMode == 3) {
        if (my >= L.catY && my < L.lintY) {
            g_startScroll -= dir;
            eui_start_scroll_clamp(&L);
        }
        return true;
    }
    if (mx < L.gridX || mx >= L.gridX + L.gridW ||
        my < L.gridY || my >= L.gridY + L.gridH) return true;   /* swallow, don't zoom */
    const int rows = (int)((L.gridH - 6 * L.s - 14 * L.s) / (L.tileH + L.gap));
    const int n = eui_grid_n();
    int last = (n - 1) / L.cols - rows + 1;
    if (last < 0) last = 0;
    int* sc = (g_editMode == 1) ? &g_terrScroll : &g_editScroll;
    *sc -= dir;
    if (*sc > last) *sc = last;
    if (*sc < 0)    *sc = 0;
    return true;
}

int elev_convert(void)
{
    if (!g_elevSeeded) elev_seed();
    unsigned char all[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memset(all, 1, sizeof all);
    const int wrote = elev_write(all);
    g_elevConverted = true;
    {
        char sub[160];
        snprintf(sub, sizeof sub, "%d cells rewritten; every corner is on the ladder",
                 wrote);
        edit_toast(EUI_CYAN, "ELEVATION CONVERTED", sub);
    }
    return wrote;
}

/* Write a derived elevation into the map -- but ONLY where the brush has been.
 *
 * The browser's first version rebuilt all 1,024 blocks from the tier field every time,
 * which is correct for a map made of nothing but tiers and wrong for every map that
 * exists: it quantised heights nobody had touched and, far worse, overwrote the sea, the
 * shore, the roads and the tiberium with plain ground, because a tier field knows about
 * steps and knows nothing about water.
 *
 * So the tool owns exactly two things, and only inside the region painted: the corner
 * heights, and the CLIFF art. Raising a block changes its neighbours' masks too -- a
 * mask is read off the four coarse corners it shares with them -- so the region is the
 * painted blocks GROWN BY ONE in every direction.
 */
int elev_write(const unsigned char* dirty /* elev_bw() x elev_bh() */)
{
    if (g_pack.corner.empty() || !g_editHaveBin) return 0;
    unsigned char K[ELEV_K_MAX * ELEV_K_MAX];
    static unsigned char h[C3D_CORN_MAX * C3D_CORN_MAX];
    const int kw = elev_kw(), hw = g_gridW + 1;
    elev_coarse(g_elevTier, K);
    elev_heights(K, h);

    int wrote = 0;
    for (int by = 0; by < elev_bh(); by++)
        for (int bx = 0; bx < elev_bw(); bx++) {
            const int b = by * elev_bw() + bx;
            if (!dirty[b]) continue;

            const int nw = K[by * kw + bx],       ne = K[by * kw + bx + 1];
            const int sw = K[(by + 1) * kw + bx], se = K[(by + 1) * kw + bx + 1];
            int lo = nw;
            if (ne < lo) lo = ne;
            if (sw < lo) lo = sw;
            if (se < lo) lo = se;
            const int mask = (nw > lo ? 1 : 0) | (ne > lo ? 2 : 0) |
                             (sw > lo ? 4 : 0) | (se > lo ? 8 : 0);

            /* Flat, a saddle we refuse to guess at, or a block the player asked to
               leave undressed: plain ground, and the slope in the corner heights
               carries the climb on its own. That is what the cartridge does on 81.4%
               of the passable edges where it gains a tier. */
            int t = -1;
            if (!(mask == 0 || mask == 15 || g_elevPass[b] || elev_is_saddle(mask))) {
                /* RAMP: S14 is the game's ONE self-contained ramp block and it faces
                   east (mask 10). A ramp asked of any other face goes UNDRESSED
                   instead -- the corner heights carry the climb as a graded slope,
                   which is what the cartridge itself does on 81.4% of its passable
                   tier-gaining edges. One button, every face climbable; only the
                   east face has rocky ramp art to wear. */
                if (g_elevRamp[b]) {
                    t = elev_rampable(mask) ? ELEV_RAMP_EAST : -1;
                } else if (elev_art_gone(K, bx, by)) {
                    /* A corner piece beside a ramp channel: undressed, see the
                       helpers above ("the corner pieces have hard cuts"). */
                    t = -1;
                } else {
                    t = elev_pick_cliff(mask, bx, by);
                    /* A RUN THAT MEETS A RAMP MUST DIE OUT, NOT STOP: wear the
                       corner END-CAP facing away from the ramp -- or away from a
                       corner piece the ramp already undressed. */
                    int capmask = 0;
                    const bool runNS = (mask == 10 || mask == 5);
                    const bool runEW = (mask == 3 || mask == 12);
                    if (runNS || runEW) {
                        const int ax = runEW ? bx - 1 : bx;
                        const int ay = runEW ? by : by - 1;
                        const int zx = runEW ? bx + 1 : bx;
                        const int zy = runEW ? by : by + 1;
                        const bool ra = elev_rampish_b(ax, ay) || elev_art_gone(K, ax, ay);
                        const bool rz = elev_rampish_b(zx, zy) || elev_art_gone(K, zx, zy);
                        if (ra && !rz)
                            capmask = (mask == 10) ? 8 : (mask == 5) ? 4
                                    : (mask == 3) ? 2 : 8;
                        else if (rz && !ra)
                            capmask = (mask == 10) ? 2 : (mask == 5) ? 1
                                    : (mask == 3) ? 1 : 4;
                    }
                    if (capmask) t = elev_pick_cliff(capmask, bx, by);
                }
            }
            for (int dy = 0; dy < 2; dy++)
                for (int dx = 0; dx < 2; dx++) {
                    const int cx = 2 * bx + dx, cy = 2 * by + dy;
                    if (cx >= g_gridW || cy >= g_gridH) continue;
                    if (t < 0) {
                        edit_paint_cell(cx, cy, 255, (cx & 3) | ((cy & 3) << 2));
                    } else {
                        int sea = 0;
                        const int icon = dy * 2 + dx;
                        /* S14 icon 3 and S32 icon 3 have no art in either bank; the
                           cartridge fills that cell with plain CLEAR1, which is
                           passable anyway, and so does this. */
                        if (tt_slot_of(g_pack.theater, t, icon, &sea) < 0)
                            edit_paint_cell(cx, cy, 255, (cx & 3) | ((cy & 3) << 2));
                        else
                            edit_paint_cell(cx, cy, t, icon);
                    }
                    wrote++;
                }

            /* Heights, for the corners this block owns. Copying the whole regenerated
               array would quantise the rest of the map back to the ladder behind the
               player's back. */
            for (int gy = 2 * by; gy <= 2 * by + 2; gy++)
                for (int gx = 2 * bx; gx <= 2 * bx + 2; gx++)
                    if (gx <= g_gridW && gy <= g_gridH)
                        g_pack.corner[gy * hw + gx] = h[gy * hw + gx];
        }
    g_euiRadarDirty = 1;
    if (wrote) g_elevTouched = true;
    return wrote;
}

/* Paint a tier over a square of blocks, and derive the consequences. Returns the number
   of cells rewritten, or 0 if every block under the brush refused. */
int elev_paint(int bx, int by, int radius, int tier, int tool, char* why, int whyN)
{
    if (!g_elevSeeded) elev_seed();
    if (!elev_ready()) {
        if (why && whyN > 0)
            snprintf(why, whyN, "this map's heights are not on the ladder yet -- "
                     "%d of %d playable corners are off it. Convert first.",
                     g_elevOffLadder, g_elevTotal);
        return 0;
    }
    unsigned char save[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memcpy(save, g_elevTier, sizeof save);

    unsigned char dirty[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memset(dirty, 0, sizeof dirty);
    int touched = 0;
    for (int y = by - radius + 1; y <= by + radius - 1; y++)
        for (int x = bx - radius + 1; x <= bx + radius - 1; x++) {
            if (x < 0 || y < 0 || x >= elev_bw() || y >= elev_bh()) continue;
            const int b = y * elev_bw() + x;
            if (tool == 0)      g_elevTier[b] = (unsigned char)tier;
            else if (tool == 1) g_elevPass[b] = (unsigned char)!g_elevPass[b];
            else                g_elevRamp[b] = (unsigned char)!g_elevRamp[b];
            dirty[b] = 1;
            touched++;
        }
    if (!touched) return 0;

    /* A mask is read off corners shared with the neighbours, so the region that has to
       be re-derived is the painted blocks grown by one in every direction. */
    unsigned char grown[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memcpy(grown, dirty, sizeof grown);
    for (int y = 0; y < elev_bh(); y++)
        for (int x = 0; x < elev_bw(); x++) {
            if (!dirty[y * elev_bw() + x]) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= elev_bw() || ny >= elev_bh()) continue;
                    grown[ny * elev_bw() + nx] = 1;
                }
        }

    /* Refuse BEFORE writing anything. A half-applied elevation edit is worse than none:
       the heights and the art would disagree. */
    unsigned char K[ELEV_K_MAX * ELEV_K_MAX];
    elev_coarse(g_elevTier, K);
    for (int y = 0; y < elev_bh(); y++)
        for (int x = 0; x < elev_bw(); x++) {
            if (!grown[y * elev_bw() + x]) continue;
            const char* r = elev_refusal(K, g_elevTier, x, y);
            if (r) {
                if (why && whyN > 0) snprintf(why, whyN, "%s", r);
                memcpy(g_elevTier, save, sizeof save);   /* nothing happened */
                return 0;
            }
        }
    return elev_write(grown);
}

bool elev_slurp(const char* path, std::vector<unsigned char>* out)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long L = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (L <= 0 || L > 64L * 1024 * 1024) { fclose(f); return false; }
    out->resize((size_t)L);
    const size_t got = fread(&(*out)[0], 1, (size_t)L, f);
    fclose(f);
    return got == (size_t)L;
}

/* PCX. Header fields at their fixed offsets: 3 bits-per-plane, 4..11 the window,
   65 planes, 66 bytes-per-line. The body is one RLE stream, planes*bpl bytes a row. */
bool elev_read_pcx(const unsigned char* f, size_t n, ElevImage* out,
                          char* why, int whyN)
{
    if (n < 128 || f[0] != 0x0A) { snprintf(why, whyN, "not a PCX"); return false; }
    const int enc    = f[2];
    const int bpp    = f[3];
    const int xmin   = f[4] | (f[5] << 8),  ymin = f[6]  | (f[7] << 8);
    const int xmax   = f[8] | (f[9] << 8),  ymax = f[10] | (f[11] << 8);
    const int planes = f[65];
    const int bpl    = f[66] | (f[67] << 8);
    const int w = xmax - xmin + 1, h = ymax - ymin + 1;
    if (enc != 1) {
        snprintf(why, whyN, "this PCX is not run-length encoded, which no paint "
                 "program writes -- re-save it");
        return false;
    }
    if (bpp != 8 || (planes != 1 && planes != 3)) {
        snprintf(why, whyN, "this PCX is bits-per-plane %d, planes %d. The importer reads "
                 "8-bit paletted and 24-bit PCX -- re-save as one of those", bpp, planes);
        return false;
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || bpl < w) {
        snprintf(why, whyN, "this PCX declares a %dx%d image at %d bytes a line, which "
                 "does not describe a picture", w, h, bpl);
        return false;
    }
    /* The 256-colour palette lives in the last 769 bytes behind a 0x0C marker. Without
       one the byte IS the grey, which is what a plain greyscale ramp amounts to. */
    const unsigned char* pal = NULL;
    if (planes == 1 && n >= 769 && f[n - 769] == 0x0C) pal = f + n - 768;

    const size_t rowbytes = (size_t)planes * (size_t)bpl;
    std::vector<unsigned char> row(rowbytes);
    out->w = w; out->h = h;
    out->g.assign((size_t)w * (size_t)h, 0);
    size_t p = 128;
    for (int y = 0; y < h; y++) {
        size_t got = 0;
        while (got < rowbytes) {
            if (p >= n) {
                snprintf(why, whyN, "this PCX ends %d rows early", h - y);
                return false;
            }
            unsigned char b = f[p++];
            int run = 1;
            if ((b & 0xC0) == 0xC0) {
                run = b & 0x3F;
                if (p >= n) { snprintf(why, whyN, "this PCX ends mid-run"); return false; }
                b = f[p++];
            }
            while (run-- > 0 && got < rowbytes) row[got++] = b;
        }
        for (int x = 0; x < w; x++) {
            unsigned char v;
            if (planes == 3)      v = elev_luma(row[x], row[bpl + x], row[2 * bpl + x]);
            else if (pal)         v = elev_luma(pal[row[x] * 3], pal[row[x] * 3 + 1],
                                                pal[row[x] * 3 + 2]);
            else                  v = row[x];
            out->g[(size_t)y * w + x] = v;
        }
    }
    return true;
}

int elev_paeth(int a, int b, int c)
{
    const int q  = a + b - c;
    const int qa = q > a ? q - a : a - q;
    const int qb = q > b ? q - b : b - q;
    const int qc = q > c ? q - c : c - q;
    if (qa <= qb && qa <= qc) return a;
    return qb <= qc ? b : c;
}

/* PNG. Depth 8 and no interlace, which is what every paint program's default save is. */
bool elev_read_png(const unsigned char* f, size_t n, ElevImage* out,
                          char* why, int whyN)
{
    static const unsigned char SIG[8] = { 137, 'P', 'N', 'G', '\r', '\n', 26, '\n' };
    if (n < 8 || memcmp(f, SIG, 8) != 0) { snprintf(why, whyN, "not a PNG"); return false; }

    int w = 0, h = 0, depth = 0, ctype = 0, interlace = 0;
    bool sawIHDR = false;
    std::vector<unsigned char> idat, plte;
    size_t p = 8;
    while (p + 12 <= n) {
        const unsigned len = elev_be32(f + p);
        if ((size_t)len > n || p + 12 + (size_t)len > n) {
            snprintf(why, whyN, "this PNG is truncated"); return false;
        }
        const char* tag = (const char*)(f + p + 4);
        const unsigned char* d = f + p + 8;
        if (!memcmp(tag, "IHDR", 4) && len >= 13) {
            w = (int)elev_be32(d); h = (int)elev_be32(d + 4);
            depth = d[8]; ctype = d[9]; interlace = d[12];
            sawIHDR = true;
        } else if (!memcmp(tag, "PLTE", 4)) {
            plte.assign(d, d + len);
        } else if (!memcmp(tag, "IDAT", 4)) {
            idat.insert(idat.end(), d, d + len);
        } else if (!memcmp(tag, "IEND", 4)) {
            break;
        }
        p += 12 + (size_t)len;
    }
    if (!sawIHDR || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        snprintf(why, whyN, "this PNG has no usable header"); return false;
    }
    if (interlace) {
        snprintf(why, whyN, "this PNG is interlaced. Re-save it without interlacing -- "
                 "reading it as if it were not would give a wrong map that looks right");
        return false;
    }
    if (depth != 8) {
        snprintf(why, whyN, "this PNG is %d bits a sample. The ladder has five rungs, "
                 "so save it as 8-bit", depth);
        return false;
    }
    int spp;
    switch (ctype) {
        case 0: spp = 1; break;      /* grey            */
        case 2: spp = 3; break;      /* rgb             */
        case 3: spp = 1; break;      /* palette         */
        case 4: spp = 2; break;      /* grey + alpha    */
        case 6: spp = 4; break;      /* rgba            */
        default:
            snprintf(why, whyN, "this PNG uses colour type %d, which PNG does not "
                     "define", ctype);
            return false;
    }
    if (ctype == 3 && plte.size() < 3) {
        snprintf(why, whyN, "this PNG is paletted and carries no palette"); return false;
    }
    const size_t stride = 1 + (size_t)w * (size_t)spp;
    std::vector<unsigned char> raw(stride * (size_t)h);
    uLongf got = (uLongf)raw.size();
    if (idat.empty() ||
        uncompress(&raw[0], &got, &idat[0], (uLong)idat.size()) != Z_OK ||
        (size_t)got != raw.size()) {
        snprintf(why, whyN, "this PNG's image data did not unpack");
        return false;
    }
    /* Unfilter in place, top down: every row's predictor is the row above it, already
       reconstructed by the time it is read. */
    for (int y = 0; y < h; y++) {
        unsigned char* cur = &raw[(size_t)y * stride] + 1;
        const unsigned char* up = y ? &raw[(size_t)(y - 1) * stride] + 1 : NULL;
        const int ft = raw[(size_t)y * stride];
        const int nb = w * spp;
        for (int x = 0; x < nb; x++) {
            const int a = x >= spp ? cur[x - spp] : 0;
            const int b = up ? up[x] : 0;
            const int c = (up && x >= spp) ? up[x - spp] : 0;
            int v = cur[x];
            switch (ft) {
                case 0:                              break;
                case 1: v += a;                      break;
                case 2: v += b;                      break;
                case 3: v += (a + b) >> 1;           break;
                case 4: v += elev_paeth(a, b, c);    break;
                default:
                    snprintf(why, whyN, "row %d of this PNG uses filter %d, which PNG "
                             "does not define", y, ft);
                    return false;
            }
            cur[x] = (unsigned char)v;
        }
    }
    out->w = w; out->h = h;
    out->g.assign((size_t)w * (size_t)h, 0);
    for (int y = 0; y < h; y++) {
        const unsigned char* r = &raw[(size_t)y * stride] + 1;
        for (int x = 0; x < w; x++) {
            const unsigned char* q = r + (size_t)x * (size_t)spp;
            unsigned char v;
            if (ctype == 3) {
                const size_t i = (size_t)q[0] * 3;
                v = (i + 2 < plte.size())
                        ? elev_luma(plte[i], plte[i + 1], plte[i + 2]) : q[0];
            } else if (ctype == 2 || ctype == 6) {
                v = elev_luma(q[0], q[1], q[2]);
            } else {
                v = q[0];
            }
            out->g[(size_t)y * w + x] = v;
        }
    }
    return true;
}

/* THE QUANTISER IS THE SEEDER'S, not a second one. elev_tier_of takes the nearest of the
   five rungs with ties going down, which puts a grey of 0..32 on tier 0, 33..96 on 1,
   97..159 on 2, 160..223 on 3 and 224..255 on 4. Those are the 0/25/50/75/100 percent
   greys a paint tool leaves, and that is how the cartridge's own heightmaps were
   painted, so a heightmap exported as an image and imported back comes home as the
   tiers it left as.

   THE IMAGE IS THE WHOLE BLOCK GRID, not the playable rectangle. Stretching it over
   [MAP] X/Y/Width/Height and leaving the border alone is the tempting alternative and it
   makes a seam the model cannot express: an imported plateau at tier 3 meeting a border
   still at tier 1 is a two-rung step, and there is no cliff art for one. So the whole
   field is sampled and legalised. What is WRITTEN back is a smaller thing and
   deliberately so, for a reason set out beside the dirty mask below.

   TERRACING IS DOWNWARD ONLY. No block may sit more than one rung above a block it
   touches, because a coarse corner takes the MAX of the four blocks around it and a
   two-rung corner spread is the single thing the compass has no art for. A painted image
   knows nothing about that, so a sheer face in the source comes out as a stair. Lowering
   is the conservative direction: raising would grow the plateau outward over ground the
   image never asked to raise. */
int elev_import_bytes(const unsigned char* file, size_t n, const char* what,
                             char* why, int whyN)
{
    if (why && whyN > 0) why[0] = 0;
    if (g_pack.corner.empty() || !g_editHaveBin) {
        if (why) snprintf(why, whyN, "this map carries no heightmap to write into");
        return 0;
    }
    ElevImage img;
    char bad[220] = { 0 };
    bool ok;
    if (n >= 8 && file[0] == 137 && file[1] == 'P')
        ok = elev_read_png(file, n, &img, bad, sizeof bad);
    else if (n >= 1 && file[0] == 0x0A)
        ok = elev_read_pcx(file, n, &img, bad, sizeof bad);
    else {
        ok = false;
        snprintf(bad, sizeof bad, "this is neither a PNG nor a PCX, and those are the "
                 "two the importer reads");
    }
    if (!ok || img.w <= 0 || img.h <= 0) {
        if (why) snprintf(why, whyN, "%s", bad);
        return 0;
    }

    /* SEED BEFORE THE SNAPSHOT. An unseeded tier field is not carried in a snapshot at
       all, so an import taken before the seed would undo its heights and leave its
       tiers standing. */
    if (!g_elevSeeded) elev_seed();

    const int bw = elev_bw(), bh = elev_bh();
    std::vector<unsigned char> want((size_t)bw * (size_t)bh, 1);
    for (int by = 0; by < bh; by++) {
        const int y0 = by * img.h / bh;
        int y1 = (by + 1) * img.h / bh;
        if (y1 <= y0) y1 = y0 + 1;
        for (int bx = 0; bx < bw; bx++) {
            const int x0 = bx * img.w / bw;
            int x1 = (bx + 1) * img.w / bw;
            if (x1 <= x0) x1 = x0 + 1;
            long sum = 0;
            int cnt = 0;
            for (int y = y0; y < y1 && y < img.h; y++)
                for (int x = x0; x < x1 && x < img.w; x++) {
                    sum += img.g[(size_t)y * img.w + x];
                    cnt++;
                }
            want[(size_t)by * bw + bx] =
                (unsigned char)elev_tier_of(cnt ? (int)(sum / cnt) : 0);
        }
    }

    const std::vector<unsigned char> asPainted(want);
    for (int pass = 0; pass < bw + bh + 8; pass++) {
        int moved = 0;
        for (int by = 0; by < bh; by++)
            for (int bx = 0; bx < bw; bx++) {
                int lo = 4;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        if (!dx && !dy) continue;
                        const int nx = bx + dx, ny = by + dy;
                        if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                        const int t = want[(size_t)ny * bw + nx];
                        if (t < lo) lo = t;
                    }
                if (want[(size_t)by * bw + bx] > lo + 1) {
                    want[(size_t)by * bw + bx] = (unsigned char)(lo + 1);
                    moved++;
                }
            }
        if (!moved) break;
    }
    int terraced = 0;
    for (size_t i = 0; i < want.size(); i++) if (want[i] != asPainted[i]) terraced++;

    /* WHAT THE MODEL COULD NOT KEEP, counted before anything is written so the toast can
       say it out loud. A PINCH is the diagonal saddle: it is drawn undressed, the corner
       heights carry the climb and no cliff art goes on, which is what the cartridge does
       on most of its tier-gaining edges, so it is cosmetic. A LOST LOW BLOCK is not
       cosmetic: raised ground claims the cliff outside itself, so a low block whose four
       coarse corners have all been claimed comes out raised and a channel the image
       painted has closed. The brush REFUSES both; an import states them, because
       throwing a whole map away over one block would make the feature useless. */
    unsigned char K[ELEV_K_MAX * ELEV_K_MAX];
    elev_coarse(&want[0], K);
    int pinches = 0, lost = 0;
    {
        const int kw = elev_kw();
        for (int by = 0; by < bh; by++)
            for (int bx = 0; bx < bw; bx++) {
                if (elev_is_saddle(elev_mask_at(K, bx, by))) pinches++;
                const int nw = K[by * kw + bx],       ne = K[by * kw + bx + 1];
                const int sw = K[(by + 1) * kw + bx], se = K[(by + 1) * kw + bx + 1];
                int lo = nw;
                if (ne < lo) lo = ne;
                if (sw < lo) lo = sw;
                if (se < lo) lo = se;
                if (lo > want[(size_t)by * bw + bx]) lost++;
            }
    }

    /* ONLY WHERE THE IMAGE DISAGREES, and this is the part that must not be skipped.
       elev_write DRESSES every block it is handed: a flat one gets plain CLEAR painted
       over all four of its cells. Hand it the whole map and it erases the sea, the
       shore, the roads and the tiberium of every block the image did not actually move
       -- the exact defect this tool was already fixed for once, and the reason the brush
       writes the painted blocks GROWN BY ONE rather than the field. An import is a very
       wide brush stroke and obeys the same rule. The ring of one is not optional: a
       block's cliff mask is read off corners it shares with its neighbours, so a block
       the image left alone beside one it raised still has to be re-dressed. */
    unsigned char dirty[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memset(dirty, 0, sizeof dirty);
    int changed = 0;
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++)
            if (want[(size_t)by * bw + bx] != g_elevTier[by * bw + bx]) {
                dirty[by * bw + bx] = 1;
                changed++;
            }
    if (!changed) {
        if (why) snprintf(why, whyN, "this image is the ground the map already has, so "
                          "nothing changed");
        return 0;
    }
    unsigned char grown[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    memcpy(grown, dirty, sizeof grown);
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            if (!dirty[by * bw + bx]) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = bx + dx, ny = by + dy;
                    if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                    grown[ny * bw + nx] = 1;
                }
        }

    EditSnap before = edit_snapshot("import heightmap");
    memcpy(g_elevTier, &want[0], (size_t)bw * (size_t)bh);
    /* PASS AND RAMP GO WITH THE FIELD THEY DECORATED. They are per-block choices about a
       tier field that no longer exists, and leaving them behind would dress imported
       ground with ramp art in blocks the image never mentioned. Both are inside the
       snapshot, so undo puts them back with everything else. */
    memset(g_elevPass, 0, sizeof g_elevPass);
    memset(g_elevRamp, 0, sizeof g_elevRamp);

    const int wrote = elev_write(grown);
    if (!wrote) {
        edit_restore(before);
        if (why) snprintf(why, whyN, "the import wrote nothing");
        return 0;
    }
    /* THE CONVERT GATE IS LEFT ALONE ON PURPOSE. That gate asks whether this map's
       CORNER BYTES are on the five-rung ladder, and it is answered by a count elev_seed
       takes over the whole heightmap. An import legalises the TIER FIELD everywhere and
       rewrites corners only where it drew, so corners it never touched may still be off
       the ladder, and claiming otherwise would be asserting a number nobody measured. A
       map made by NEW MAP is already through the gate, which is the workflow this
       feature is for. */
    /* ONE UNDO ENTRY FOR THE WHOLE MAP, which is the entire reason the import goes
       through the snapshot funnel rather than calling elev_paint a thousand times. A
       snapshot already carries the corner array, so an import costs one ordinary step. */
    edit_commit(before);

    {
        char sub[220];
        snprintf(sub, sizeof sub, "%s, %dx%d over %dx%d blocks -- %d blocks moved, %d "
                 "cells re-dressed; terraced %d, pinches %d, low blocks lost %d",
                 what ? what : "an image", img.w, img.h, bw, bh, changed, wrote,
                 terraced, pinches, lost);
        edit_toast(EUI_CYAN, "HEIGHTMAP IMPORTED", sub);
    }
    return wrote;
}

int elev_import_image(const char* path, char* why, int whyN)
{
    std::vector<unsigned char> file;
    if (!elev_slurp(path, &file) || file.empty()) {
        if (why && whyN > 0) snprintf(why, whyN, "cannot read %s", path);
        return 0;
    }
    const char* base = strrchr(path, '/');
    return elev_import_bytes(&file[0], file.size(), base ? base + 1 : path, why, whyN);
}

/* THE IMAGE BESIDE THE MAP. This editor has no file picker and no field a path could be
   typed into, so the location is a convention instead: put the painted image in
   user_maps/ under the map's own scenario name. Four spellings are tried because a paint
   program picks its own case and half the filesystems this runs on care which. */
int elev_import_beside_map(char* why, int whyN)
{
    static const char* const EXT[4] = { ".PNG", ".png", ".PCX", ".pcx" };
    char dir[1024];
    edit_userdir(dir, sizeof dir);
    for (int i = 0; i < 4; i++) {
        char p[1200];
        snprintf(p, sizeof p, "%s/%s%s", dir, g_editScen, EXT[i]);
        FILE* t = fopen(p, "rb");
        if (!t) continue;
        fclose(t);
        return elev_import_image(p, why, whyN);
    }
    if (why && whyN > 0)
        snprintf(why, whyN, "no %s.PNG and no %s.PCX in user_maps -- paint one and put "
                 "it there", g_editScen, g_editScen);
    return 0;
}

unsigned char g_ahMark[EDIT_GRID_MAX];

/* THE REPORT DOES NOT OUTLIVE THE MAP IT DESCRIBES. Called from the undo funnel and
   from the restore, which between them are every path that can move the ground: any
   committed edit invalidates it, and so does undo, redo and revert. */
void ah_report_clear(void)
{
    /* THE ARM GOES TOO, and before the early return. An arm is a promise about the map
       as it stands: carrying one across an edit, an undo or a map change would let the
       next press replace relief the player was never warned about. */
    g_ahArmed = false;
    if (!g_ah.valid) return;
    memset(&g_ah, 0, sizeof g_ah);
    memset(g_ahMark, 0, sizeof g_ahMark);
    fprintf(stderr, "edit: the auto heightmap report describes a map that has moved on; "
                    "cleared\n");
}

/* HOW MANY CELLS THE OVERLAY HAS TO DRAW. One walk, over the grid stride the rest of
   this file uses, and the ONLY place that number is produced. */
int ah_mark_count(void)
{
    if (!g_ah.valid) return 0;
    int n = 0;
    for (int cy = 0; cy < g_gridH; cy++)
        for (int cx = 0; cx < g_gridW; cx++)
            if (g_ahMark[cy * g_gridW + cx]) n++;
    return n;
}

/* HOW MUCH RELIEF THIS MAP ALREADY HAS, counted over the whole corner grid, which is
   what the fit writes. Zero means flat ground and the button may run straight away;
   anything else is hand-authored relief the fit is about to replace, and it asks. */
int ah_relief_corners(void)
{
    if (g_pack.corner.empty()) return 0;
    const int hw = g_gridW + 1;
    int lo = 255, n = 0;
    for (int gy = 0; gy <= g_gridH; gy++)
        for (int gx = 0; gx <= g_gridW; gx++) {
            const int v = g_pack.corner[gy * hw + gx];
            if (v < lo) lo = v;
        }
    for (int gy = 0; gy <= g_gridH; gy++)
        for (int gx = 0; gx <= g_gridW; gx++)
            if (g_pack.corner[gy * hw + gx] != lo) n++;
    return n;
}
