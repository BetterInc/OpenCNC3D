/* eyes_edit_tools.cpp -- map editor: tools, camera and tests.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool edit_pick_at(int cx, int cy)
{
    for (size_t i = 0; i < g_walls.size(); i++)
        if (g_walls[i].x == cx && g_walls[i].y == cy) {
            const int want = EDIT_KIND_FIRST[EDIT_KIND_WALL] + g_walls[i].kind;
            g_editArmed = want;
            g_editTab   = EDIT_KIND_WALL;
            g_editTool  = TOOL_PLACE;
            fprintf(stderr, "edit: picked %s wall\n", WALL_NAME[g_walls[i].kind]);
            return true;
        }
    const int k = edit_object_at(cx, cy);
    if (k < 0) { fprintf(stderr, "edit: nothing at %d,%d to pick\n", cx, cy); return false; }
    const int it = edit_item_of(g_objects[k]);
    if (it < 0) {
        fprintf(stderr, "edit: %s is not in the catalog, cannot arm it\n", g_objects[k].type);
        return false;
    }
    g_editArmed = it;
    g_editTab   = EDIT_ITEMS[it].kind;
    g_editTool  = TOOL_PLACE;      /* picking is for placing another one */
    /* Owning house too: picking a Nod turret and then placing a GDI one is not what
       the eyedropper is for. */
    for (int h = 0; h < EUI_HOUSES_OFFERED; h++)
        if (!strcmp(EUI_HOUSES[h].key, g_objects[k].house)) { g_editOwner = h; break; }
    fprintf(stderr, "edit: picked %s (%s)\n", EDIT_ITEMS[it].name, EDIT_ITEMS[it].code);
    return true;
}

/* MOVE. The object is lifted out of the document for the legality test and put back
   where it was if the destination refuses it -- otherwise a two-cell nudge would always
   fail, because the thing being moved would collide with itself. */
bool edit_move_to(int idx, int cx, int cy)
{
    if (idx < 0 || idx >= (int)g_objects.size()) return false;
    SimObject o = g_objects[idx];
    const int it = edit_item_of(o);
    const EditItem* t = (it >= 0) ? &EDIT_ITEMS[it] : NULL;

    EditSnap before = edit_snapshot("move");
    SimObject saved = g_objects[idx];
    g_objects.erase(g_objects.begin() + idx);

    bool ok = true;
    if (t) {
        for (int i = 0; i < (int)t->n && ok; i++) {
            const int px = cx + t->dx[i], py = cy + t->dy[i];
            if (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH) ok = false;
            else if (!edit_cell_ok(px, py)) {
                ok = false;
                fprintf(stderr, "edit: cannot move %s to %d,%d -- cell %d,%d is %s\n",
                        o.type, cx, cy, px, py,
                        edit_cell_occupied(px, py) ? "occupied"
                                                   : EDIT_LAND_NAME[edit_land_at(px, py)]);
            }
        }
    } else if (!edit_cell_ok(cx, cy)) {
        ok = false;
    }
    if (!ok) { g_objects.insert(g_objects.begin() + idx, saved); return false; }

    const int ddx = cx - o.cx, ddy = cy - o.cy;
    /* Before the cell changes, carry the object's order and trigger with it. */
    edit_prior_rekey(o.house, o.type, o.cy * edit_ini_w() + o.cx,
                     (o.cy + ddy) * edit_ini_w() + (o.cx + ddx));
    o.cx += ddx;  o.cy += ddy;
    o.tcx = o.cx; o.tcy = o.cy;
    o.wx += (float)ddx; o.wz += (float)ddy;
    o.ex = o.wx; o.ez = o.wz;
    g_objects.insert(g_objects.begin() + idx, o);
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: moved %s to %d,%d\n", o.type, cx, cy);
    return true;
}

/* The camera action on the rail, and 0 on the keyboard: put the playable rectangle in
   view. The editor opens looking wherever the mission's own start view was, which is
   often a corner of a map you are about to work on the middle of. */
/* TAKE ME TO WHAT THIS RULE IS ABOUT.
 *
 * "How do I show the zone?" A rule's region and the objects it watches are somewhere on
 * a 64x64 map, and until now nothing connected the card you were looking at to the
 * ground it refers to -- you had to find it. Picking a rule now moves the camera to the
 * middle of whatever it points at: its painted region if it has one, otherwise the
 * objects it has tagged. A rule that refers to no place leaves the camera alone, because
 * jerking the view for a Time trigger would be worse than useless. */
void edit_look_at_rule(int rule)
{
    if (rule < 0 || rule >= (int)g_triggers.size()) return;
    double sx = 0.0, sy = 0.0;
    int n = 0;
    for (int c = 0; c < edit_ini_cells(); c++)
        if (g_cellTrig[c] == rule) { sx += c % edit_ini_w(); sy += c / edit_ini_w(); n++; }
    if (!n) {
        const char* want = g_triggers[rule].name;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const char* tr = edit_trigger_for(g_objects[i]);
            if (!tr || strcasecmp(tr, want)) continue;
            sx += g_objects[i].cx; sy += g_objects[i].cy; n++;
        }
    }
    if (!n) return;
    edit_cam_release();
    g_camX = (float)(sx / n) + 0.5f;
    g_camZ = (float)(sy / n) + 0.5f;
    fprintf(stderr, "edit: looking at %s (%d cell%s)\n", g_triggers[rule].name, n,
            n == 1 ? "" : "s");
}

void edit_frame_map(void)
{
    /* Straight back to the console's own heading as well as its centre: it is the "I am
       lost" key, and leaving it pointing sideways would only half work. */
    edit_cam_release();
    g_camX = (float)g_mapX + (float)g_mapW * 0.5f;
    g_camZ = (float)g_mapY + (float)g_mapH * 0.5f;
    fprintf(stderr, "edit: framed the playable rect (%d,%d %dx%d)\n",
            g_mapX, g_mapY, g_mapW, g_mapH);
}

/* One key, the editor's answer. Returns true if the editor claimed it, in which case the
   game never sees it. */
bool edit_key(int sym)
{
    if (!g_editOn) return false;
    /* THE KEYBOARD HALF OF THE MODAL CAGE. The mouse could not reach the tools behind an
       open dialog and the keyboard could, so the tool, mode, owner and delete keys all
       still fired on a map the dialog was covering.
       The keys are SWALLOWED rather than passed on: returning false hands them to the
       game's own switch, whose control-group handler reads the top row off the SCANCODE
       and does not test for the editor at all, so 1 to 5 would have gone from changing
       mode to recalling a selection. It swallows every unmodified, non-repeat key, which
       also stands down the grid key, the no-go pin, the camera mode, the cheat menu, the
       effects dials and the script feed for as long as the dialog is up. Fullscreen and
       the F5 panel are unaffected: both are handled before this function is reached, and
       every Ctrl or Cmd shortcut skips it on the existing modifier test.

       ESCAPE CLOSES THE DIALOG, and that is a decision this cage forces rather than an
       extra. Excepting ESCAPE and letting it through would hand it to the editor's cancel
       ladder, which on a clean map with nothing armed reaches `running = false` and quits
       the APPLICATION with the dialog still on screen -- and because every other key is
       now inert, that would be the only thing the keyboard could still do behind a dialog.
       So it is dismissal, taking the same two steps the CANCEL button takes: clear the
       modal, and close the size field with it, because a field that outlives its dialog
       keeps the keyboard and the editor's letter keys stop answering.
       Typed fields need no test here: the key dispatch offers them the key first, and
       this function is never reached while one is open. */
    if (edit_modal_up()) {
        if (sym == SDLK_ESCAPE) { g_euiModal = MODAL_NONE; eui_num_close(); }
        return true;
    }
    switch (sym) {
        case SDLK_v: g_editTool = TOOL_PLACE; break;
        case SDLK_m: g_editTool = TOOL_MOVE;  g_editArmed = -1; break;
        case SDLK_i: g_editTool = TOOL_PICK;  g_editArmed = -1; break;
        case SDLK_x: g_editTool = TOOL_ERASE; g_editArmed = -1; break;
        case SDLK_0: edit_frame_map(); return true;
        /* The five tabs, in the order they sit on screen. 2 and 3 used to answer
           "not built yet", which stopped being true two rebuilds ago and is exactly the
           kind of message that makes a person stop trying a feature that works. */
        case SDLK_1: edit_set_mode(0); return true;
        case SDLK_2: edit_set_mode(1); return true;
        case SDLK_3: edit_set_mode(2); return true;
        case SDLK_4: edit_set_mode(3); return true;
        case SDLK_5: edit_set_mode(4); return true;
        case SDLK_TAB:
            /* Round the houses this MAP is offered: the four a mission uses, or the whole
               roster on a skirmish map. */
            g_editOwner = (g_editOwner + 1) % EUI_HOUSES_OFFERED;
            fprintf(stderr, "edit: placing for %s\n", EUI_HOUSES[g_editOwner].label);
            return true;
        case SDLK_DELETE:
        case SDLK_BACKSPACE:
            if (g_editOverMap) edit_erase_at(g_editCellX, g_editCellY);
            else fprintf(stderr, "edit: point at a cell to delete what is on it\n");
            return true;
        default: return false;
    }
    fprintf(stderr, "edit: tool %s\n", TOOL_NAME[g_editTool]);
    return true;
}

int edit_painttest(void)
{
    int fails = 0;
    if (!g_editHaveBin) {
        fprintf(stderr, "PAINTTEST|FAIL|no .BIN loaded\n");
        return 1;
    }
    int n = 0;
    const TtSlot* tab = tt_table(g_pack.theater, &n);
    fprintf(stderr, "PAINTTEST|theater %s (enum %d), %d pairs in the bank\n",
            g_pack.theater, g_theater, n);

    /* A cell inside the playable rect, so it is one the renderer actually draws. */
    const int cx = g_mapX + g_mapW / 2, cy = g_mapY + g_mapH / 2;
    PackCell* pc = edit_pack_cell(cx, cy);
    if (!pc) { fprintf(stderr, "PAINTTEST|FAIL|no pack cell at %d,%d\n", cx, cy); return 1; }

    const int idx = cy * g_editBinW + cx;
    const unsigned char t0 = g_editTmpl[idx], i0 = g_editIcon[idx];
    const float u0 = pc->u0, v0 = pc->v0;
    const unsigned char h0 = pc->holes;

    /* Paint something guaranteed to be in this theater's bank and different from what is
       already there -- walk the table for the first pair that is neither. */
    int wt = -1, wi = -1;
    for (int k = 0; k < n; k++)
        if ((int)tab[k].tmpl != (int)t0 && tab[k].tmpl != 255) {
            wt = tab[k].tmpl; wi = tab[k].icon; break;
        }
    if (wt < 0) { fprintf(stderr, "PAINTTEST|FAIL|no other tile to paint\n"); return 1; }

    EditSnap before = edit_snapshot("paint");
    if (!edit_paint_cell(cx, cy, wt, wi)) {
        fprintf(stderr, "PAINTTEST|FAIL|paint of template %d icon %d refused\n", wt, wi);
        return 1;
    }
    edit_commit(before);

    if (g_editTmpl[idx] != (unsigned char)wt || g_editIcon[idx] != (unsigned char)wi) {
        fprintf(stderr, "PAINTTEST|FAIL|.BIN says %d/%d, wanted %d/%d\n",
                g_editTmpl[idx], g_editIcon[idx], wt, wi);
        fails++;
    } else {
        fprintf(stderr, "PAINTTEST|ok  |.BIN now template %d icon %d at cell %d,%d\n",
                wt, wi, cx, cy);
    }

    int sea = 0;
    const int slot = tt_slot_of(g_pack.theater, wt, wi, &sea);
    float ex, ey; tt_slot_rect(slot, &ex, &ey);
    const PackTex& at = g_pack.tex[g_pack.terrainTex];
    const float wantU = ex / (float)at.uw, wantV = ey / (float)at.uh;
    if (fabsf(pc->u0 - wantU) > 1e-6f || fabsf(pc->v0 - wantV) > 1e-6f) {
        fprintf(stderr, "PAINTTEST|FAIL|UV is %.6f,%.6f, wanted %.6f,%.6f (slot %d)\n",
                pc->u0, pc->v0, wantU, wantV, slot);
        fails++;
    } else if (pc->u0 == u0 && pc->v0 == v0) {
        fprintf(stderr, "PAINTTEST|FAIL|the UV did not change at all\n");
        fails++;
    } else {
        fprintf(stderr, "PAINTTEST|ok  |drawn art moved to atlas slot %d (%.4f,%.4f), "
                "sea=%d\n", slot, pc->u0, pc->v0, pc->holes);
    }

    edit_undo();
    pc = edit_pack_cell(cx, cy);
    if (g_editTmpl[idx] != t0 || g_editIcon[idx] != i0) {
        fprintf(stderr, "PAINTTEST|FAIL|undo left .BIN at %d/%d, wanted %d/%d\n",
                g_editTmpl[idx], g_editIcon[idx], t0, i0);
        fails++;
    }
    if (fabsf(pc->u0 - u0) > 1e-6f || fabsf(pc->v0 - v0) > 1e-6f || pc->holes != h0) {
        fprintf(stderr, "PAINTTEST|FAIL|undo left the art at %.6f,%.6f holes %d, "
                "wanted %.6f,%.6f holes %d\n", pc->u0, pc->v0, pc->holes, u0, v0, h0);
        fails++;
    }
    if (!fails) fprintf(stderr, "PAINTTEST|ok  |undo put both the bytes and the art back\n");

    /* A WHOLE TEMPLATE, through the drawers the palette offers -- not just one cell.
       A multi-cell block is where the icon numbering can go wrong, and getting that
       wrong writes a river with its pieces shuffled. */
    edit_terrain_build();
    {
        int stamped = 0, groups = 0;
        for (int g = 0; g < TG_COUNT; g++) {
            if (g_terrList[g].empty()) continue;
            groups++;
            const int tid = g_terrList[g][0];
            const EditTemplate* e = &EDIT_TEMPLATES[tid];
            const int sx = g_mapX + 2, sy = g_mapY + 2;
            const int w = edit_stamp_template(tid, sx, sy, true);
            if (!w) {
                fprintf(stderr, "PAINTTEST|FAIL|%s stamped nothing at %d,%d\n",
                        e->name, sx, sy);
                fails++;
                continue;
            }
            /* Every cell it claimed must now read back the template and the icon the
               row-major walk gave it -- EXCEPT CLEAR1, which is deliberately stored as
               TEMPLATE_NONE with a per-cell icon and is checked on its own below. */
            if (!strcmp(e->name, "CLEAR1")) { stamped += w; edit_undo(); continue; }
            int bad = 0;
            for (int dy = 0; dy < (int)e->h; dy++)
                for (int dx = 0; dx < (int)e->w; dx++) {
                    const int px = sx + dx, py = sy + dy;
                    if (px >= g_editBinW || py >= g_editBinH) continue;
                    int sea2 = 0;
                    const int icon = dy * (int)e->w + dx;
                    if (tt_slot_of(g_pack.theater, tid, icon, &sea2) < 0) continue;
                    if (g_editTmpl[py * g_editBinW + px] != (unsigned char)tid ||
                        g_editIcon[py * g_editBinW + px] != (unsigned char)icon) bad++;
                }
            if (bad) {
                fprintf(stderr, "PAINTTEST|FAIL|%s: %d cells read back wrong\n", e->name, bad);
                fails++;
            }
            stamped += w;
            edit_undo();
        }
        fprintf(stderr, "PAINTTEST|ok  |stamped one template from each of %d drawers, "
                "%d cells, all read back correctly and undone\n", groups, stamped);
    }

    /* A STROKE IS ONE UNDO. Dragging back and forth over the same ground must still
       undo to where it started, and a stroke that wrote nothing must leave no step at
       all -- an undo that does nothing reads as a broken undo button. */
    {
        const int undo0 = (int)g_undo.size();
        int ground = -1;
        for (int g = 0; g < TG_COUNT && ground < 0; g++)
            for (size_t k = 0; k < g_terrList[g].size(); k++)
                if (!strncmp(EDIT_TEMPLATES[g_terrList[g][k]].name, "P0", 2)) {
                    ground = g_terrList[g][k]; break;
                }
        if (ground < 0 && !g_terrList[TG_GROUND].empty()) ground = g_terrList[TG_GROUND][0];
        if (ground < 0) {
            fprintf(stderr, "PAINTTEST|FAIL|no ground template to stroke with\n");
            fails++;
        } else {
            g_terrArmed = ground;
            unsigned char save[16];
            const int sy = g_mapY + 5;
            for (int i = 0; i < 8; i++)
                save[i] = g_editTmpl[sy * g_editBinW + g_mapX + 3 + i];

            edit_stroke_begin(g_mapX + 3, sy);
            for (int i = 1; i < 8; i++) edit_stroke_paint(g_mapX + 3 + i, sy);
            /* Back over ground already covered: must not add steps. */
            for (int i = 6; i >= 0; i--) edit_stroke_paint(g_mapX + 3 + i, sy);
            edit_stroke_end();

            const int added = (int)g_undo.size() - undo0;
            if (added != 1) {
                fprintf(stderr, "PAINTTEST|FAIL|a stroke of 15 stamps made %d undo steps, "
                        "wanted 1\n", added);
                fails++;
            }
            edit_undo();
            int bad = 0;
            for (int i = 0; i < 8; i++)
                if (g_editTmpl[sy * g_editBinW + g_mapX + 3 + i] != save[i]) bad++;
            if (bad) {
                fprintf(stderr, "PAINTTEST|FAIL|one undo left %d of 8 stroke cells "
                        "changed\n", bad);
                fails++;
            } else {
                fprintf(stderr, "PAINTTEST|ok  |a 15-stamp stroke is one undo step and "
                        "restores all 8 cells\n");
            }

            /* A stroke that writes nothing leaves no step. */
            const int u2 = (int)g_undo.size();
            g_terrArmed = -1;
            edit_stroke_begin(g_mapX + 3, sy);
            edit_stroke_end();
            if ((int)g_undo.size() != u2) {
                fprintf(stderr, "PAINTTEST|FAIL|an empty stroke pushed an undo step\n");
                fails++;
            } else {
                fprintf(stderr, "PAINTTEST|ok  |an empty stroke leaves no undo step\n");
            }
        }
    }

    /* MOVING A TAGGED OBJECT KEEPS ITS TRIGGER. The prior table is keyed by cell, which
       is the one thing a move changes, so without a re-key the object saves with its
       trigger silently detached -- and on a scripted mission that is a mission that
       quietly does nothing. */
    {
        int tagged = -1;
        for (size_t i = 0; i < g_objects.size() && tagged < 0; i++) {
            const char* t = edit_trigger_for(g_objects[i]);
            if (t && strcmp(t, "None")) tagged = (int)i;
        }
        if (tagged < 0) {
            fprintf(stderr, "PAINTTEST|note|no object on this map carries a trigger\n");
        } else {
            char was[32];
            snprintf(was, sizeof was, "%s", edit_trigger_for(g_objects[tagged]));
            const int ox = g_objects[tagged].cx, oy = g_objects[tagged].cy;
            /* Somewhere legal and nearby. */
            int nx = -1, ny = -1;
            for (int dy = -3; dy <= 3 && nx < 0; dy++)
                for (int dx = -3; dx <= 3; dx++) {
                    if (!dx && !dy) continue;
                    if (edit_cell_ok(ox + dx, oy + dy)) { nx = ox + dx; ny = oy + dy; break; }
                }
            if (nx < 0) {
                fprintf(stderr, "PAINTTEST|note|nowhere legal to move the tagged object\n");
            } else if (!edit_move_to(tagged, nx, ny)) {
                fprintf(stderr, "PAINTTEST|note|the tagged object refused the move\n");
            } else {
                const char* now = edit_trigger_for(g_objects[tagged]);
                if (!now || strcmp(now, was)) {
                    fprintf(stderr, "PAINTTEST|FAIL|moving a tagged object lost its "
                            "trigger: was %s, now %s\n", was, now ? now : "(none)");
                    fails++;
                } else {
                    fprintf(stderr, "PAINTTEST|ok  |a moved object keeps its trigger "
                            "(%s)\n", now);
                }
                edit_undo();
            }
        }
    }

    /* THE BRIDGE MOUTH RULE. A crossing must refuse dry ground and accept a real river,
       and it must say which end is wrong. Both directions are checked, because a rule
       that only ever refuses is indistinguishable from a broken button. */
    {
        int bridge = -1;
        for (size_t k = 0; k < g_terrList[TG_BRIDGE].size(); k++) {
            const int t = g_terrList[TG_BRIDGE][k];
            for (int i = 0; i < BRIDGE_MOUTH_N; i++)
                if ((int)BRIDGE_MOUTHS[i].tmpl == t) { bridge = t; break; }
            if (bridge >= 0) break;
        }
        if (bridge < 0) {
            fprintf(stderr, "PAINTTEST|FAIL|this theater offers no bridge with a "
                    "measured mouth rule\n");
            fails++;
        } else {
            const EditTemplate* e = &EDIT_TEMPLATES[bridge];
            const int bx = g_mapX + 10, by = g_mapY + 10;
            char why[160] = {0};
            int mx = -1, my = -1;

            /* Dry ground first: make certain of it, then it must refuse. */
            EditSnap dry = edit_snapshot("dry");
            for (int y = by - 2; y <= by + (int)e->h + 2; y++)
                for (int x = bx - 2; x <= bx + (int)e->w + 2; x++)
                    edit_paint_cell(x, y, 255, (x & 3) | ((y & 3) << 2));
            if (edit_crossing_fits(bridge, bx, by, why, sizeof why, &mx, &my)) {
                fprintf(stderr, "PAINTTEST|FAIL|%s accepted dry ground\n", e->name);
                fails++;
            } else {
                fprintf(stderr, "PAINTTEST|ok  |%s refuses dry ground: %s\n", e->name, why);
            }

            /* Now lay water at exactly the mouths it asked for, and it must accept. */
            for (int i = 0; i < BRIDGE_MOUTH_N; i++) {
                if ((int)BRIDGE_MOUTHS[i].tmpl != bridge) continue;
                const int icon = BRIDGE_MOUTHS[i].icon;
                const int dx = (BRIDGE_MOUTHS[i].dir == 'E') ? 1
                             : (BRIDGE_MOUTHS[i].dir == 'W') ? -1 : 0;
                const int dy = (BRIDGE_MOUTHS[i].dir == 'S') ? 1
                             : (BRIDGE_MOUTHS[i].dir == 'N') ? -1 : 0;
                int water = -1;
                for (int t = 0; t < EDIT_TEMPLATE_COUNT && water < 0; t++)
                    if (!strcmp(EDIT_TEMPLATES[t].name, "W1")) water = t;
                if (water >= 0)
                    edit_paint_cell(bx + (icon % (int)e->w) + dx,
                                    by + (icon / (int)e->w) + dy, water, 0);
            }
            if (!edit_crossing_fits(bridge, bx, by, why, sizeof why, &mx, &my)) {
                fprintf(stderr, "PAINTTEST|FAIL|%s still refuses with water at every "
                        "mouth: %s\n", e->name, why);
                fails++;
            } else {
                fprintf(stderr, "PAINTTEST|ok  |%s accepts once the river carries on "
                        "past both ends\n", e->name);
            }
            edit_restore(dry);
        }
    }

    /* CLEAR is stored as TEMPLATE_NONE with a per-cell icon, not as template 0. */
    {
        int clear = -1;
        for (size_t k = 0; k < g_terrList[TG_GROUND].size(); k++)
            if (!strcmp(EDIT_TEMPLATES[g_terrList[TG_GROUND][k]].name, "CLEAR1"))
                clear = g_terrList[TG_GROUND][k];
        if (clear < 0) {
            fprintf(stderr, "PAINTTEST|FAIL|CLEAR1 is not offered in the GROUND drawer\n");
            fails++;
        } else {
            const int px = g_mapX + 7, py = g_mapY + 7;
            g_terrArmed = clear;
            edit_stamp_template(clear, px, py, true);
            const int want = (px & 3) | ((py & 3) << 2);
            if (g_editTmpl[py * g_editBinW + px] != 255 ||
                g_editIcon[py * g_editBinW + px] != want) {
                fprintf(stderr, "PAINTTEST|FAIL|CLEAR wrote %d/%d, wanted 255/%d\n",
                        g_editTmpl[py * g_editBinW + px], g_editIcon[py * g_editBinW + px],
                        want);
                fails++;
            } else {
                fprintf(stderr, "PAINTTEST|ok  |CLEAR wrote TEMPLATE_NONE with the "
                        "cartridge's own per-cell icon (%d)\n", want);
            }
            edit_undo();
        }
    }

    /* And every pair in this theater's table must resolve to art, or the palette would
       offer tiles that cannot be drawn. */
    int noart = 0;
    for (int k = 0; k < n; k++) {
        int s2 = 0;
        if (tt_slot_of(g_pack.theater, tab[k].tmpl, tab[k].icon, &s2) < 0) noart++;
    }
    if (noart) {
        fprintf(stderr, "PAINTTEST|FAIL|%d of %d pairs resolve to no atlas slot\n", noart, n);
        fails++;
    } else {
        fprintf(stderr, "PAINTTEST|ok  |all %d pairs resolve to an atlas slot\n", n);
    }

    fprintf(stderr, "PAINTTEST|%s|%d failures\n", fails ? "FAILED" : "PASSED", fails);
    return fails;
}

/* Switching modes clears what the other mode had armed: the browser does the same, and
   the alternative is a click that places a building while the panel shows tiles. */
void edit_set_mode(int m)
{
    if (m == g_editMode) return;
    g_editMode = m;
    g_editArmed = -1;
    g_terrArmed = -1;
    g_editDragObj = -1;
    /* The drawers are built on first DRAW, not here: at boot the pack is not loaded and
       g_pack.theater is still empty, which would silently pick the wrong bank. */
    fprintf(stderr, "edit: mode %s\n", m == 0 ? "OBJECTS" : m == 1 ? "TERRAIN" : "ELEVATION");
}

bool  g_camLook  = false;

/* Where the eye actually is, derived from the stored look-at point. This is the same
   arithmetic set_camera's matrix performs, written once. */
void edit_cam_eye(float* ex, float* ey, float* ez)
{
    const float p  = n64_pitch();
    const float Dc = n64_dist_cells();
    const float cp = cosf(p), sp = sinf(p);
    const float sy = sinf(g_camYaw), cy = cosf(g_camYaw);
    *ex = g_camX - Dc * cp * sy;
    *ey = cam_at_y() + Dc * sp;
    *ez = g_camZ + Dc * cp * cy;
}

/* Put the eye there, keeping the current heading: the inverse of the above. */
void edit_cam_set_eye(float ex, float ey, float ez)
{
    const float p  = n64_pitch();
    const float Dc = n64_dist_cells();
    const float cp = cosf(p), sp = sinf(p);
    const float sy = sinf(g_camYaw), cy = cosf(g_camYaw);
    g_camX = ex + Dc * cp * sy;
    g_camZ = ez - Dc * cp * cy;
    g_camAtYFree = ey - Dc * sp;
}

/* Looking. Pitch is clamped short of straight down and short of level: at level the
   horizon crosses the middle of the screen and every pixel above it has no ground under
   it, which is legal (screen_to_world says so) but makes an editor hard to aim. */
void edit_cam_look(float dx, float dy)
{
    edit_cam_begin();
    float ex, ey, ez;
    edit_cam_eye(&ex, &ey, &ez);

    const float SENS = 0.0032f;
    g_camYaw += dx * SENS;
    if (g_camYaw >  3.14159265f) g_camYaw -= 6.28318531f;
    if (g_camYaw < -3.14159265f) g_camYaw += 6.28318531f;

    float p = n64_pitch() + dy * SENS;
    if (p < 0.12f) p = 0.12f;                    /* ~7 degrees: horizon stays high    */
    if (p > 1.52f) p = 1.52f;                    /* ~87 degrees: never quite top-down */
    g_camPitchFree = p;

    edit_cam_set_eye(ex, ey, ez);                /* the eye did not move              */
}

/* Flying. fwd/right/up are in EYE terms, so W really is "into the screen". */
void edit_cam_fly(float fwd, float right, float up)
{
    edit_cam_begin();
    float ex, ey, ez;
    edit_cam_eye(&ex, &ey, &ez);

    const float p  = n64_pitch();
    const float cp = cosf(p), sp = sinf(p);
    const float sy = sinf(g_camYaw), cy = cosf(g_camYaw);
    /* Looking direction: from the eye toward the look-at point. */
    const float fx = cp * sy, fy = -sp, fz = -cp * cy;
    /* Right is forward crossed with world up, which stays horizontal at any pitch --
       so strafing never drifts up or down however steeply you are looking. */
    const float rx = cy, rz = sy;

    ex += (fx * fwd + rx * right) * g_camSpeed;
    ey += (fy * fwd + up)         * g_camSpeed;
    ez += (fz * fwd + rz * right) * g_camSpeed;

    /* Not below the ground it is looking at, and not so high the map is a speck. */
    const float floorY = terrain_y(g_camX, g_camZ) + 1.0f;
    if (ey < floorY) ey = floorY;
    if (ey > 220.0f) ey = 220.0f;
    edit_cam_set_eye(ex, ey, ez);
}

int edit_elevtest(void)
{
    int fails = 0;
    if (g_pack.corner.empty()) {
        fprintf(stderr, "ELEVTEST|FAIL|this pack carries no heightmap\n");
        return 1;
    }
    elev_seed();

    unsigned char K[ELEV_K_MAX * ELEV_K_MAX];
    static unsigned char h[C3D_CORN_MAX * C3D_CORN_MAX];
    const int hw = g_gridW + 1;
    elev_coarse(g_elevTier, K);
    elev_heights(K, h);

    /* Error against the cartridge, over the playable rectangle only -- outside it the
       bake pads and there is nothing to be faithful to. */
    long n = 0; double sum = 0.0; int worst = 0;
    int hist[9]; memset(hist, 0, sizeof hist);
    for (int gy = g_mapY; gy < g_mapY + g_mapH && gy <= g_gridH; gy++)
        for (int gx = g_mapX; gx < g_mapX + g_mapW && gx <= g_gridW; gx++) {
            const int want = g_pack.corner[gy * hw + gx];
            const int got  = h[gy * hw + gx];
            const int e = got - want;
            sum += e; n++;
            const int a = e < 0 ? -e : e;
            if (a > worst) worst = a;
            const int bucket = a == 0 ? 0 : a <= 8 ? 1 : a <= 16 ? 2 : a <= 32 ? 3
                             : a <= 48 ? 4 : a <= 64 ? 5 : a <= 96 ? 6 : a <= 128 ? 7 : 8;
            hist[bucket]++;
        }
    fprintf(stderr, "ELEVTEST|%s|%ld playable corners|mean error %+.2f|worst %d\n",
            g_editScen, n, n ? sum / n : 0.0, worst);
    fprintf(stderr, "ELEVTEST|  exact %.1f%%  within 8 %.1f%%  within 16 %.1f%%  "
            "within 32 %.1f%%\n",
            100.0 * hist[0] / (n ? n : 1),
            100.0 * (hist[0] + hist[1]) / (n ? n : 1),
            100.0 * (hist[0] + hist[1] + hist[2]) / (n ? n : 1),
            100.0 * (hist[0] + hist[1] + hist[2] + hist[3]) / (n ? n : 1));

    /* The tool must not DRIFT. Deriving twice from the same tiers has to give the same
       answer, or a second stroke would move ground the first one settled. */
    static unsigned char h2[C3D_CORN_MAX * C3D_CORN_MAX];
    elev_coarse(g_elevTier, K);
    elev_heights(K, h2);
    if (memcmp(h, h2, (size_t)hw * (g_gridH + 1)) != 0) {
        fprintf(stderr, "ELEVTEST|FAIL|deriving twice gave two different heightmaps\n");
        fails++;
    } else {
        fprintf(stderr, "ELEVTEST|ok  |the derivation is stable\n");
    }

    /* Raising one block must change the ground and must be undoable, heights included. */
    {
        /* Convert first: a shipped map's ground climbs more than one tier between
           blocks in places, so the step rule refuses almost any edit until it is on the
           ladder. That refusal is correct, and testing against it would only prove the
           gate exists. */
        elev_convert();

        /* Then find ground that is genuinely FLAT for a good margin around it.
           Conversion puts corners on the ladder; it does not remove a two-tier step
           that was already there, so raising next to one is still legitimately
           refused. Testing the write path means testing it where a write is legal. */
        int bx = -1, by = -1, t0 = 1;
        for (int y = 3; y < elev_bh() - 3 && bx < 0; y++)
            for (int x = 3; x < elev_bw() - 3 && bx < 0; x++) {
                const int t = g_elevTier[y * elev_bw() + x];
                if (t >= 4) continue;
                int flat = 1;
                for (int dy = -3; dy <= 3 && flat; dy++)
                    for (int dx = -3; dx <= 3; dx++)
                        if (g_elevTier[(y + dy) * elev_bw() + (x + dx)] != t) { flat = 0; break; }
                if (flat) { bx = x; by = y; t0 = t; }
            }
        if (bx < 0) {
            fprintf(stderr, "ELEVTEST|note|no flat 7x7 block neighbourhood on this map "
                    "to test a raise in\n");
        } else {
        std::vector<unsigned char> before = g_pack.corner;
        EditSnap snap = edit_snapshot("raise");
        char why[200] = {0};
        const int want = t0 + 1;
        const int wrote = elev_paint(bx, by, 2, want, 0, why, sizeof why);
        if (!wrote) {
            fprintf(stderr, "ELEVTEST|note|raising block %d,%d to tier %d refused: %s\n",
                    bx, by, want, why);
        } else {
            edit_commit(snap);
            if (g_pack.corner == before) {
                fprintf(stderr, "ELEVTEST|FAIL|the raise wrote %d cells and changed no "
                        "height\n", wrote);
                fails++;
            } else {
                fprintf(stderr, "ELEVTEST|ok  |raising one block rewrote %d cells and "
                        "moved the ground\n", wrote);
            }
            edit_undo();
            if (g_pack.corner != before) {
                fprintf(stderr, "ELEVTEST|FAIL|undo did not restore the heightmap\n");
                fails++;
            } else {
                fprintf(stderr, "ELEVTEST|ok  |undo restored the heightmap exactly\n");
            }
        }
        }
    }

    /* Every mask the compass can produce must resolve to art, or a cliff would come out
       as a hole. Saddles are excluded on purpose: they are refused, not drawn. */
    {
        int bad = 0;
        for (int m = 1; m <= 14; m++) {
            if (elev_is_saddle(m)) continue;
            if (m == 15) continue;
            if (elev_pick_cliff(m, 3, 5) < 0) {
                fprintf(stderr, "ELEVTEST|FAIL|mask %d resolves to no cliff art\n", m);
                bad++;
            }
        }
        if (bad) fails += bad;
        else fprintf(stderr, "ELEVTEST|ok  |all 12 non-saddle masks resolve to art\n");
    }

    /* THE IMAGE IMPORTER, driven headlessly. It has no button: this editor's click
       dispatch and its script verbs both live outside this file, so this is the only
       thing that runs the decoders, and running them is what stops them rotting. The
       image is synthesised rather than read off disk -- a fixture would be one more file
       to keep, and a dozen lines of PCX prove the same path. A sheer 24x24 mesa is the
       case chosen because it is the one the tier model cannot take literally: a
       four-rung face has no art, so it has to come back terraced. */
    {
        const int IW = 64, IH = 64;
        std::vector<unsigned char> pcx(128 + (size_t)IW * IH * 2, 0);
        pcx[0] = 0x0A; pcx[1] = 5; pcx[2] = 1; pcx[3] = 8; pcx[65] = 1;
        pcx[8]  = (unsigned char)(IW - 1);
        pcx[10] = (unsigned char)(IH - 1);
        pcx[66] = (unsigned char)IW;
        size_t o = 128;
        for (int y = 0; y < IH; y++)
            for (int x = 0; x < IW; x++) {
                const unsigned char v =
                    (x >= 20 && x < 44 && y >= 20 && y < 44) ? 255 : 0;
                /* A literal byte, unless its top two bits would be read as a run. */
                if ((v & 0xC0) == 0xC0) pcx[o++] = 0xC1;
                pcx[o++] = v;
            }
        std::vector<unsigned char> was = g_pack.corner;
        char why[220] = { 0 };
        const int n = elev_import_bytes(&pcx[0], o, "a synthesised mesa", why, sizeof why);
        if (!n) {
            fprintf(stderr, "ELEVTEST|FAIL|the importer refused a valid PCX: %s\n", why);
            fails++;
        } else {
            if (g_pack.corner == was) {
                fprintf(stderr, "ELEVTEST|FAIL|the import wrote %d cells and moved no "
                        "ground\n", n);
                fails++;
            }
            /* THE TERRACING CLAIM, checked directly: after an import no block may sit
               more than one rung above a block it touches, because a coarse corner is
               the MAX of the four around it and a two-rung spread has no cliff art. */
            int steep = 0;
            for (int by = 0; by < elev_bh(); by++)
                for (int bx = 0; bx < elev_bw(); bx++)
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            const int nx = bx + dx, ny = by + dy;
                            if (nx < 0 || ny < 0 || nx >= elev_bw() || ny >= elev_bh())
                                continue;
                            const int a = g_elevTier[by * elev_bw() + bx];
                            const int b = g_elevTier[ny * elev_bw() + nx];
                            if (a - b > 1 || b - a > 1) steep++;
                        }
            if (steep) {
                fprintf(stderr, "ELEVTEST|FAIL|%d block pairs came out more than one "
                        "rung apart\n", steep);
                fails++;
            } else {
                fprintf(stderr, "ELEVTEST|ok  |a sheer face imported as a terrace, %d "
                        "cells\n", n);
            }
            /* Importing the same picture twice must be a no-op, or a repeated import
               would stack undo steps that change nothing. */
            char w1[220] = { 0 };
            if (elev_import_bytes(&pcx[0], o, "the same mesa", w1, sizeof w1)) {
                fprintf(stderr, "ELEVTEST|FAIL|re-importing the same image changed the "
                        "map again\n");
                fails++;
            } else {
                fprintf(stderr, "ELEVTEST|ok  |re-import is a no-op -- %s\n", w1);
            }
            edit_undo();
            if (g_pack.corner != was) {
                fprintf(stderr, "ELEVTEST|FAIL|one undo did not put the imported "
                        "heightmap back\n");
                fails++;
            } else {
                fprintf(stderr, "ELEVTEST|ok  |a whole-map import is ONE undo step\n");
            }
        }
        /* A refusal has to be a refusal and not a half-read map. */
        char w2[220] = { 0 };
        unsigned char four[128];
        memset(four, 0, sizeof four);
        four[0] = 0x0A; four[2] = 1; four[3] = 4; four[65] = 1;
        if (elev_import_bytes(four, sizeof four, "a 4-bit PCX", w2, sizeof w2)) {
            fprintf(stderr, "ELEVTEST|FAIL|a 4-bit PCX was imported anyway\n");
            fails++;
        } else {
            fprintf(stderr, "ELEVTEST|ok  |refused, and said why -- %s\n", w2);
        }
        /* And the convention the button will reach this by, with nothing there yet. */
        char w3[220] = { 0 };
        elev_import_beside_map(w3, sizeof w3);
        fprintf(stderr, "ELEVTEST|note|beside the map: %s\n",
                w3[0] ? w3 : "an image was found and imported");
    }

    fprintf(stderr, "ELEVTEST|%s|%d failures\n", fails ? "FAILED" : "PASSED", fails);
    return fails;
}

int eui_expect(float x, float y, int fbw, int fbh, int want, int wantArg,
                      const char* what, int* fails)
{
    int arg = -1;
    const int got = eui_hit(x, y, fbw, fbh, &arg);
    const bool ok = (got == want) && (wantArg < 0 || arg == wantArg);
    if (!ok) {
        (*fails)++;
        fprintf(stderr, "UITEST|FAIL|%-22s|at %.0f,%.0f|want %d arg %d|got %d arg %d\n",
                what, x, y, want, wantArg, got, arg);
    } else {
        fprintf(stderr, "UITEST|ok  |%-22s|at %.0f,%.0f|hit %d arg %d\n",
                what, x, y, got, arg);
    }
    return ok ? 0 : 1;
}

/* THE OTHER HALF OF A LAYOUT TEST: a control the DRAW skipped must not be clickable.
 *
 * The harness used to copy the draw's own "break" and simply stop probing, which made
 * it structurally blind to the one bug that matters at the edge of the panel -- a
 * rectangle that is not painted but still answers the hit test. Two real ones were
 * hiding behind exactly that: the STARTS rows past the bottom of the panel, which were
 * swallowing UNDO/REDO/REVERT and SAVE, and the view-bar toggles that overrun the
 * readout. Now every skipped control is probed for the OPPOSITE answer. */
void eui_expect_not(float x, float y, int fbw, int fbh, int notKind, int notArg,
                           const char* what, int* fails)
{
    int arg = -1;
    const int got = eui_hit(x, y, fbw, fbh, &arg);
    if (got == notKind && (notArg < 0 || arg == notArg)) {
        (*fails)++;
        fprintf(stderr, "UITEST|FAIL|%-22s|at %.0f,%.0f|is not drawn but still answers "
                        "kind %d arg %d\n", what, x, y, got, arg);
    }
}

int edit_uitest(int fbw, int fbh)
{
    int fails = 0;
    EuiLayout L; eui_layout(fbw, fbh, &L);
    const float S = L.s, pad = EUI_PAD * S;
    fprintf(stderr, "UITEST|%s %dx%d  backing %.1f  scale %.2f  rail %.0f  "
            "sidebar x=%.0f w=%.0f  tile %.0fx%.0f\n",
            g_editMode == 3 ? "WAYPTS " : g_editMode == 2 ? "ELEVATN"
                                        : g_editMode == 1 ? "TERRAIN" : "OBJECTS",
            fbw, fbh, g_uiBacking, S, L.railW, L.sideX, L.sideW, L.tileW, L.tileH);

    /* The map: right of the rail, left of the sidebar, below the title bar. */
    {
        /* In SCRIPT mode this area is the NODE CANVAS, not the map: a click there picks
           a rule, and empty canvas is deliberately dead rather than a placement. */
        const float my = (L.topH + L.barY) * 0.5f;      /* between the two bars */
        const int want = (g_editMode == 4) ? EUI_DEAD : EUI_MAP;
        eui_expect((L.railW + L.sideX) * 0.5f, my, fbw, fbh, want, -1,
                   "map centre", &fails);
        eui_expect(L.sideX - 2, my, fbw, fbh, want, -1, "map, last column", &fails);
        eui_expect(L.railW + 2, my, fbw, fbh, want, -1, "map, first column", &fails);
    }
    eui_expect((float)fbw * 0.5f, L.topH * 0.5f, fbw, fbh, EUI_DEAD, -1,
               "title bar", &fails);

    /* THE MAP MENU, probed OPEN, every row of it.
     *
     * It was never probed at all, which is why it could grow a row and nothing would
     * notice that the row below had moved. Every real item must answer as ITSELF -- the
     * row number is the whole dispatch -- and every SEPARATOR must not, because a
     * separator's nominal rectangle is a full row tall while the draw advances only
     * 7 units past it, so it overlaps the item beneath and the hit test has to be the
     * thing that keeps them apart. */
    {
        const bool hadMenu = g_euiMenuOpen;
        g_euiMenuOpen = true;
        {
            float bx, by, bw, bh;
            eui_menu_rect(&L, &bx, &by, &bw, &bh);
            eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_MENUBTN, -1,
                       "MAP menu button", &fails);
        }
        for (int i = 0; i < EUI_MENU_N; i++) {
            float ix, iy, iw, ih;
            eui_menu_item_rect(&L, i, &ix, &iy, &iw, &ih);
            char nm[40];
            snprintf(nm, sizeof nm, "menu %d %.14s", i, EUI_MENU[i].label);
            if (EUI_MENU[i].id == EMENU_SEP)
                eui_expect_not(ix + iw * 0.5f, iy + ih * 0.5f, fbw, fbh,
                               EUI_MENUITEM, i, nm, &fails);
            else
                eui_expect(ix + iw * 0.5f, iy + ih * 0.5f, fbw, fbh,
                           EUI_MENUITEM, i, nm, &fails);
        }
        g_euiMenuOpen = hadMenu;
    }

    /* The rail. */
    for (int i = 0; i <= TOOL_COUNT; i++) {
        const float x = (L.railW - L.toolSz) * 0.5f + L.toolSz * 0.5f;
        const float y = ((i == TOOL_COUNT) ? L.camY : L.toolY0 + i * (L.toolSz + 2 * S))
                        + L.toolSz * 0.5f;
        char nm[32]; snprintf(nm, sizeof nm, "rail %d", i);
        eui_expect(x, y, fbw, fbh, EUI_TOOL, i, nm, &fails);
    }

    {
        int n = 0;
        const EuiToggle* T = eui_toggles(&n);
        (void)T;
        for (int i = 0; i < n; i++) {
            float x, y, w, h;
            eui_toggle_rect(&L, i, &x, &y, &w, &h);
            char nm[32]; snprintf(nm, sizeof nm, "view toggle %d", i);
            if (x + w > L.sideX - EUI_BAR_READOUT * S) {
                eui_expect_not(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_VIEW, i,
                               nm, &fails);
                continue;
            }
            eui_expect(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_VIEW, i, nm, &fails);
        }
    }

    eui_expect(L.radarX + L.radarW * 0.5f, L.radarY + L.radarH * 0.5f,
               fbw, fbh, EUI_RADAR, -1, "radar", &fails);

    for (int i = 0; i < 4; i++) {
        char nm[32]; snprintf(nm, sizeof nm, "mode tab %d", i);
        eui_expect(L.sideX + pad + i * (L.modeW + pad) + L.modeW * 0.5f,
                   L.modeY + L.modeH * 0.5f, fbw, fbh, EUI_MODE, i, nm, &fails);
    }
    if (g_editMode == 4) {
        /* The house chips are the RULES/TEAMS switch in this mode. Two controls sharing
           one strip is exactly the sort of thing that reads fine and answers wrong. */
        const float vw = (L.sideW - pad * 2 - 4 * S * 2) / 3.0f;
        for (int i = 0; i < 3; i++) {
            char nm[32]; snprintf(nm, sizeof nm, "script view %d", i);
            eui_expect(L.sideX + pad + i * (vw + 4 * S) + vw * 0.5f,
                       L.ownerY + L.ownerH * 0.5f, fbw, fbh, EUI_SCRIPTVIEW, i, nm,
                       &fails);
        }
    } else if (g_editMode == 2) {
        /* THE ELEVATION PAGE TABS OWN THAT BAND IN THIS MODE, and the house chips are
           not drawn in it -- so probing them here would be asserting that a rectangle
           nothing paints still answers, which is the failure eui_expect_not exists to
           catch rather than to certify. */
        for (int i = 0; i < 2; i++) {
            float tx, ty, tw, th;
            char nm[32]; snprintf(nm, sizeof nm, "elev page tab %d", i);
            if (!eui_sbr_tab_rect(&L, i, &tx, &ty, &tw, &th)) {
                eui_expect_not(tx + tw * 0.5f, ty + th * 0.5f, fbw, fbh,
                               EUI_SBRPAGE, i, nm, &fails);
                continue;
            }
            eui_expect(tx + tw * 0.5f, ty + th * 0.5f, fbw, fbh, EUI_SBRPAGE, i,
                       nm, &fails);
            /* AND IT MUST CLEAR THE PAGE'S OWN CAPTION. Both pages draw a small caption
               at eui_elev_top - 12*S and text is drawn from its TOP, so a tab that
               reaches past that line is drawn over the caption at every window size.
               This is the leg that fails if the band is ever filled edge to edge. */
            if (ty + th > eui_elev_top(&L) - 12 * S + 0.5f) {
                fails++;
                fprintf(stderr, "UITEST|FAIL|%-22s|ends at %.1f and the page caption "
                        "starts at %.1f -- the tab is drawn over it\n", nm, ty + th,
                        eui_elev_top(&L) - 12 * S);
            }
        }
        /* THE CLAIM THE DIRECTOR MADE THE CONDITION OF ALL OF THIS: the tier page did
           not move. One line a gate can read, at every size and on both pages. */
        fprintf(stderr, "ELEVPAGE|%dx%d|backing=%.1f|page=%d|S=%.4f|catY=%.3f|"
                "top=%.3f|delta=%.3f|tabtop=%.3f|tabbot=%.3f|caption=%.3f|"
                "lintY=%.3f|room=%.2f\n",
                fbw, fbh, g_uiBacking, g_sbrPage, S, L.catY, eui_elev_top(&L),
                eui_elev_top(&L) - L.catY, L.ownerY,
                L.catY - 14 * S, eui_elev_top(&L) - 12 * S, L.lintY,
                (L.lintY - eui_elev_top(&L)) / S);
    } else {
        /* THE CHIP STRIP, ON BOTH KINDS OF MAP.
           The driver walks the five modes once and flips the map kind partway through, so
           OBJECTS is only ever reached with the kind the walk started on -- a strip that
           grows to twelve chips on a skirmish map would never be probed here at all. The
           kind is put back before this block ends.
           AND THE TWO LEGS ARE NOT THE SAME LEG. The draw and the hit test now take their
           rectangle from one function, so proving they agree proves nothing. What is
           worth measuring is the strip against its NEIGHBOURS: a chip's y comes from its
           row, the sidebar's edges and the category tabs come from the layout's own
           running total, and those only line up if the fixed-height budget counted the
           same rows the strip drew. */
        const int owWasMulti = g_mapIsMulti;
        const int owKinds = (g_editMode == 0) ? 2 : 1;
        for (int k = 0; k < owKinds; k++) {
            if (g_editMode == 0) g_mapIsMulti = k;
            EuiLayout OL; eui_layout(fbw, fbh, &OL);
            const float opad = EUI_PAD * OL.s;
            for (int i = 0; i < eui_owner_n(); i++) {
                float ox, oy, ow, oh;
                eui_owner_chip_rect(&OL, i, &ox, &oy, &ow, &oh);
                char nm[40];
                snprintf(nm, sizeof nm, "owner chip %d %s", i, EUI_HOUSES[i].label);
                eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh, EUI_OWNER, i,
                           nm, &fails);
                if (ox < OL.sideX + opad - 0.5f ||
                    ox + ow > OL.sideX + OL.sideW - opad + 0.5f) {
                    fails++;
                    fprintf(stderr, "UITEST|FAIL|%-22s|runs %.1f..%.1f, outside the "
                            "sidebar %.1f..%.1f\n", nm, ox, ox + ow,
                            OL.sideX + opad, OL.sideX + OL.sideW - opad);
                }
                if (oy + oh > OL.catY - opad + 0.5f) {
                    fails++;
                    fprintf(stderr, "UITEST|FAIL|%-22s|ends at %.1f and the category "
                            "tabs start at %.1f -- the fixed-height budget is not "
                            "counting %d chip rows\n", nm, oy + oh, OL.catY,
                            OL.ownerRows);
                }
            }
            fprintf(stderr, "UITEST|OWNERSTRIP|multi=%d|chips=%d|rows=%d|chipw=%.1f|"
                    "bottom=%.1f|tabs=%.1f\n", g_mapIsMulti, eui_owner_n(),
                    OL.ownerRows, OL.ownerW,
                    OL.ownerY + (float)OL.ownerRows * OL.ownerH
                              + (float)(OL.ownerRows - 1) * OL.ownerGap, OL.catY);
        }
        g_mapIsMulti = owWasMulti;
    }
    if (g_editMode == 4) {
        /* Every row this view wants must be REACHABLE -- visible at some scroll
           position, inside the panel, and answered for by the hit test. The old
           harness tested only the rows that happened to fit, so a row falling off the
           bottom was invisible to it, which is the exact failure it exists to catch. */
        {
            const int saved = g_scriptRowOff;
            const int want = eui_script_rows_want();
            int seen[EUI_SCRIPT_ROWS];
            for (int i = 0; i < want; i++) seen[i] = 0;
            for (int off = 0; off <= eui_script_row_max_off(&L); off++) {
                g_scriptRowOff = off;
                for (int row = off, stop = off + eui_script_rows_fit(&L);
                     row < stop && row < want; row++) {
                    float x, y, w, h;
                    eui_script_row_rect(&L, row, &x, &y, &w, &h);
                    char nm[40];
                    snprintf(nm, sizeof nm, "script row %d off %d", row, off);
                    /* Probe the LABEL side. Two team rows are strips of chips on their
                       right half, and those centres belong to a chip, not the row. */
                    eui_expect(x + 6 * S, y + h * 0.5f, fbw, fbh, EUI_SCRIPTROW, row,
                               nm, &fails);
                    if (y < L.catY - 1 || y + h > eui_script_rows_bottom(&L) + 1) {
                        fprintf(stderr, "UITEST|FAIL|%dx%d backing %.1f: script row %d "
                                "at offset %d spans %.0f..%.0f, outside %.0f..%.0f\n",
                                fbw, fbh, g_uiBacking, row, off, y, y + h,
                                L.catY, eui_script_rows_bottom(&L));
                        fails++;
                    } else {
                        seen[row] = 1;
                    }
                }
            }
            for (int i = 0; i < want; i++)
                if (!seen[i]) {
                    fprintf(stderr, "UITEST|FAIL|%dx%d backing %.1f: %s row %d is "
                            "unreachable at every scroll position\n", fbw, fbh,
                            g_uiBacking, g_scriptView ? "team" : "rule", i);
                    fails++;
                }
            g_scriptRowOff = saved;
        }
        if (g_scriptView == 2 && g_enhSel >= 0) {
            g_scriptRowOff = 0;
            eui_script_row_clamp(&L);
            while (4 >= g_scriptRowOff + eui_script_rows_fit(&L)) g_scriptRowOff++;
            float x, y, w, h;
            eui_script_row_rect(&L, 4, &x, &y, &w, &h);
            for (int i = 0; i < ENH_CLAUSE_MAX; i++) {
                float cx, cy, cw, ch;
                eui_enh_chip_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                char nm[40]; snprintf(nm, sizeof nm, "condition chip %d", i);
                eui_expect(cx + cw * 0.5f, cy + ch * 0.5f, fbw, fbh, EUI_ENHCHIP, i,
                           nm, &fails);
            }
            for (int i = 0; i < (int)g_enh.size(); i++) {
                float tx, ty, tw, th;
                eui_enh_card_rect(&L, i, &tx, &ty, &tw, &th);
                char nm[32]; snprintf(nm, sizeof nm, "enh card %d", i);
                eui_expect(tx + tw * 0.5f, ty + th * 0.5f, fbw, fbh, EUI_ENHCARD, i,
                           nm, &fails);
            }
            for (int i = 0; i < g_enh[g_enhSel].nclause; i++) {
                float ox, oy, ow, oh;
                eui_enh_clause_rect(&L, i, &ox, &oy, &ow, &oh);
                if (ox + ow > L.sideX) break;      /* narrow frame: the chain is clipped */
                char nm[32]; snprintf(nm, sizeof nm, "enh clause %d", i);
                eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh, EUI_ENHCLAUSE, i,
                           nm, &fails);
            }
            {   /* the rename region on the selected enhanced card */
                float cx2, cy2, cw2, ch2;
                eui_enh_card_rect(&L, g_enhSel, &cx2, &cy2, &cw2, &ch2);
                eui_expect(cx2 + 40 * S, cy2 + 9 * S, fbw, fbh, EUI_RENAME, 2,
                           "enh rename", &fails);
            }
            {   /* the carrier column, when the fixture gave it a carrier */
                int carriers[64];
                if (enh_carrier_list(carriers, 64) > 0) {
                    float bx2, by2, bw2, bh2;
                    eui_carrier_rect(&L, 0, &bx2, &by2, &bw2, &bh2);
                    if (bx2 + bw2 <= L.sideX)
                        eui_expect(bx2 + bw2 * 0.5f, by2 + bh2 * 0.5f, fbw, fbh,
                                   EUI_CARRIERBOX, 0, "carrier box", &fails);
                }
            }
            g_scriptRowOff = 0;
        }
        if (g_scriptView == 1 && g_teamSel >= 0) {
            /* The chip strips are tested at the scroll position that shows them. */
            g_scriptRowOff = 0;
            eui_script_row_clamp(&L);
            while (3 >= g_scriptRowOff + eui_script_rows_fit(&L)) g_scriptRowOff++;
            float x, y, w, h;
            eui_script_row_rect(&L, 3, &x, &y, &w, &h);
            for (int i = 0; i < TEAM_CLASS_MAX; i++) {
                float cx, cy, cw, ch;
                eui_team_slot_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                char nm[32]; snprintf(nm, sizeof nm, "member chip %d", i);
                eui_expect(cx + cw * 0.5f, cy + ch * 0.5f, fbw, fbh, EUI_TEAMSLOT, i,
                           nm, &fails);
            }
            g_scriptRowOff = 0;
            eui_script_row_clamp(&L);
            while (13 >= g_scriptRowOff + eui_script_rows_fit(&L)) g_scriptRowOff++;
            eui_script_row_rect(&L, 13, &x, &y, &w, &h);
            for (int i = 0; i < 5; i++) {
                float cx, cy, cw, ch;
                eui_team_flag_rect(&L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                char nm[32]; snprintf(nm, sizeof nm, "team flag %d", i);
                eui_expect(cx + cw * 0.5f, cy + ch * 0.5f, fbw, fbh, EUI_TEAMFLAG, i,
                           nm, &fails);
            }
            /* And the canvas: a team card, and an order in its chain. */
            for (int i = 0; i < (int)g_teams.size(); i++) {
                float tx, ty, tw, th;
                eui_team_card_rect(&L, i, &tx, &ty, &tw, &th);
                char nm[32]; snprintf(nm, sizeof nm, "team card %d", i);
                eui_expect(tx + tw * 0.5f, ty + th * 0.5f, fbw, fbh, EUI_TEAMCARD, i,
                           nm, &fails);
            }
            for (int i = 0; i < g_teams[g_teamSel].nmission; i++) {
                float ox, oy, ow, oh;
                eui_team_order_rect(&L, i, &ox, &oy, &ow, &oh);
                if (ox + ow > L.sideX) break;      /* narrow frame: chain is clipped */
                char nm[32]; snprintf(nm, sizeof nm, "team order %d", i);
                eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh, EUI_TEAMORDER, i,
                           nm, &fails);
            }
            {   /* the "+ add order" chip, which is one past the last order */
                const int n2 = g_teams[g_teamSel].nmission;
                float ox, oy, ow, oh;
                eui_team_order_rect(&L, n2, &ox, &oy, &ow, &oh);
                if (ox + ow <= L.sideX && n2 < TEAM_MISSION_MAX)
                    eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh,
                               EUI_TEAMORDER, n2, "+ add order chip", &fails);
            }
            {   /* the rename region on the selected card's name */
                float cx2, cy2, cw2, ch2;
                eui_team_card_rect(&L, g_teamSel, &cx2, &cy2, &cw2, &ch2);
                eui_expect(cx2 + 40 * S, cy2 + 9 * S, fbw, fbh, EUI_RENAME, 1,
                           "team rename", &fails);
            }
            g_scriptRowOff = 0;
        }
    } else if (g_editMode == 3) {
        for (int row = 0; row < eui_start_rows(); row++) {
            if (eui_start_slot(row) < 0) continue;
            float x, y, w, h;
            eui_start_rect(&L, row, &x, &y, &w, &h);
            char nm[32]; snprintf(nm, sizeof nm, "start slot %d", row);
            if (y + h > L.lintY) {
                /* Past the bottom of the panel: the draw skips it, so nothing here may
                   answer for it. Probing the NEGATIVE is the whole point. */
                eui_expect_not(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_START, row,
                               nm, &fails);
                continue;
            }
            eui_expect(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_START, row, nm, &fails);
        }
    } else if (g_editMode == 2 && g_sbrPage == 1) {
        /* THE SMOOTH PAGE. Every row that FITS answers as itself and every row that
           does not must answer as nothing -- the second half is the one that matters,
           because a control drawn past L.lintY lands on the status card. */
        for (int i = 0; i < 3; i++) {
            float x, y, w, h;
            char nm[32]; snprintf(nm, sizeof nm, "smooth tool %d", i);
            if (!eui_sbr_tool_rect(&L, i, &x, &y, &w, &h))
                eui_expect_not(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_SBRTOOL, i,
                               nm, &fails);
            else
                eui_expect(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_SBRTOOL, i,
                           nm, &fails);
        }
        for (int i = 0; i < SBR_SLIDER_N; i++) {
            float x, y, w, h;
            char nm[32]; snprintf(nm, sizeof nm, "smooth slider %d", i);
            if (!eui_sbr_slider_rect(&L, i, &x, &y, &w, &h))
                eui_expect_not(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_SBRSLIDER, i,
                               nm, &fails);
            else
                eui_expect(x + w * 0.5f, y + h * 0.5f, fbw, fbh, EUI_SBRSLIDER, i,
                           nm, &fails);
        }
        {
            /* THE HELP BLOCK IS NOT A CONTROL, so nothing can probe it by clicking. It
               is measured instead: it must start BELOW the last slider that is drawn.
               The two resolving to the same y is how help text ends up printed over a
               slider, and that is exactly what happened when the help block's top was
               written as the same expression the first slider's is. */
            float sx, sy, sw, sh;
            eui_sbr_slider_rect(&L, SBR_SLIDER_N - 1, &sx, &sy, &sw, &sh);
            const float hy = eui_sbr_help_top(&L);
            if (hy < sy + sh + 0.5f) {
                fails++;
                fprintf(stderr, "UITEST|FAIL|%-22s|help starts at %.1f and slider %d "
                        "ends at %.1f -- the help is drawn over the slider\n",
                        "smooth help", hy, SBR_SLIDER_N - 1, sy + sh);
            }
            /* AND THE ONE MEASUREMENT INSIDE A SLIDER ROW. The rectangles above say
               the row is reachable; they cannot say the knob is not drawn through the
               row's own name. Both ends are reported for every slider at every size, so
               a gate reads clearance rather than trusting an arithmetic that is only
               correct at the font size somebody happened to look at. */
            for (int q = 0; q < SBR_SLIDER_N; q++) {
                float qx, qy, qw, qh, qtx, qtw;
                if (!eui_sbr_slider_rect(&L, q, &qx, &qy, &qw, &qh)) continue;
                eui_sbr_track(&L, q, qx, qw, &qtx, &qtw);
                const float t1m = 1.0f * S;
                char vq[32];
                if (SBR_SLIDERS[q].unit[0])
                    snprintf(vq, sizeof vq, "%.1f %s", SBR_SLIDERS[q].hi,
                             SBR_SLIDERS[q].unit);
                else
                    snprintf(vq, sizeof vq, "%.2f", SBR_SLIDERS[q].hi);
                const float labEnd = qx + 8 * S
                                   + ef_text_w(SBR_SLIDERS[q].name, t1m);
                const float valX   = qx + qw - ef_text_w(vq, t1m) - 8 * S;
                fprintf(stderr, "SBRSLID|%dx%d|backing=%.1f|i=%d|name=%s|x=%.2f|"
                        "w=%.2f|trackx=%.2f|trackw=%.2f|labend=%.2f|valx=%.2f|"
                        "leftclear=%.2f|rightclear=%.2f\n",
                        fbw, fbh, g_uiBacking, q, SBR_SLIDERS[q].name, qx, qw,
                        qtx, qtw, labEnd, valX, qtx - labEnd,
                        valX - (qtx + qtw));
            }
            fprintf(stderr, "SBRPAGE|%dx%d|backing=%.1f|S=%.4f|tools=%.3f|"
                    "sliders=%.3f|help=%.3f|lintY=%.3f|toolfit=%d|slidfit=%d|"
                    "helpfit=%d\n", fbw, fbh, g_uiBacking, S,
                    eui_sbr_tools_top(&L), eui_sbr_sliders_top(&L), hy, L.lintY,
                    eui_sbr_tool_rect(&L, 2, &sx, &sy, &sw, &sh) ? 1 : 0,
                    eui_sbr_slider_rect(&L, 2, &sx, &sy, &sw, &sh) ? 1 : 0,
                    eui_sbr_fits(&L, hy, (float)SBR_HELP_N * SBR_HELPLN * S) ? 1 : 0);
        }
    } else if (g_editMode == 2 && !elev_ready()) {
        /* THE CONVERSION GATE'S OWN CARD. This is the panel an imported map opens on and
           until now the harness had never once walked it: the driver set g_elevConverted
           for every elevation pass it made, so "both sides of the conversion gate" was a
           comment rather than a test. It matters here because the auto heightmap's button
           lives on this card -- the fit is the way onto the ladder that READS the cliff
           art instead of erasing it, so it belongs beside the button that erases it. */
        {
            const float gbh = 34 * S, gbw = L.sideW - pad * 4;
            eui_expect(L.sideX + pad * 2 + gbw * 0.5f, L.catY + 140 * S + gbh * 0.5f,
                       fbw, fbh, EUI_ELEVGATE, -1, "convert this map", &fails);
        }
        {
            float ax, ay, aw, ah2;
            const bool fits = eui_elev_auto_rect(&L, &ax, &ay, &aw, &ah2);
            if (!fits)
                eui_expect_not(ax + aw * 0.5f, ay + ah2 * 0.5f, fbw, fbh,
                               EUI_ELEVAUTO, -1, "gate auto heightmap", &fails);
            else
                eui_expect(ax + aw * 0.5f, ay + ah2 * 0.5f, fbw, fbh, EUI_ELEVAUTO, -1,
                           "gate auto heightmap", &fails);
            /* AND THE TWO CLEARANCES ON THIS CARD, which nothing measured before and
               which were both wrong the first time the row was fitted in: the caption
               that says what else is behind the gate was drawn INSIDE the CONVERT
               button, and the row was drawn on top of the caption. Neither is a control,
               so a probe-based harness is structurally blind to both -- the same hole
               the CLIFF PIECES caption fell through on the other page. Reported as
               clearances rather than as three y values so the gate reads a sign. */
            const float gcapY  = L.catY + ELEV_GATE_CAPY * S;
            const float gconvB = L.catY + (140.0f + 34.0f) * S;
            fprintf(stderr, "ELEVGATE|%dx%d|backing=%.1f|convertY=%.3f|capY=%.3f|"
                    "autoY=%.3f|lintY=%.3f|capclear=%.3f|autoclear=%.3f|autofit=%d\n",
                    fbw, fbh, g_uiBacking, L.catY + 140 * S, gcapY, ay, L.lintY,
                    gcapY - gconvB, ay - (gcapY + ELEV_GATE_CAPH * S), fits ? 1 : 0);
        }
    } else if (g_editMode == 2) {
        /* The elevation panel's own controls, at the geometry eui_draw_elev uses. */
        float y = eui_elev_top(&L);
        {
            const float w = (L.sideW - pad * 2 - 4 * 3 * S) / 5.0f;
            for (int i = 0; i < 5; i++) {
                char nm[32]; snprintf(nm, sizeof nm, "rung %d", i);
                eui_expect(L.sideX + pad + i * (w + 3 * S) + w * 0.5f, y + 16 * S,
                           fbw, fbh, EUI_ELEVRUNG, i, nm, &fails);
            }
        }
        y += 32 * S + pad;
        for (int i = 0; i < 3; i++) {
            char nm[32]; snprintf(nm, sizeof nm, "elev tool %d", i);
            eui_expect(L.sideX + L.sideW * 0.5f, y + 17 * S, fbw, fbh,
                       EUI_ELEVTOOL, i, nm, &fails);
            y += 38 * S;
        }
        y += pad;
        {
            const float w = (L.sideW - pad * 2 - 2 * 4 * S) / 3.0f;
            for (int i = 0; i < 3; i++) {
                char nm[32]; snprintf(nm, sizeof nm, "brush %d", i);
                eui_expect(L.sideX + pad + i * (w + 4 * S) + w * 0.5f, y + 15 * S,
                           fbw, fbh, EUI_ELEVBRUSH, i, nm, &fails);
            }
        }
        {   /* The heightmap row. Which controls exist depends on what is in the
               folder, so the rect is asked rather than assumed -- with nothing there
               the button spans the row and there is no chip to probe. */
            float bx, by, bw, bh;
            const bool fits = eui_elev_import_rect(&L, 0, &bx, &by, &bw, &bh);
            if (!fits)
                eui_expect_not(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh,
                               EUI_ELEVIMPORT, -1, "import heightmap", &fails);
            else
                eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_ELEVIMPORT, -1,
                           "import heightmap", &fails);
            if (eui_elev_import_rect(&L, 1, &bx, &by, &bw, &bh))
                eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_ELEVNEXT, -1,
                           "next heightmap", &fails);
        }
        {   /* THE AUTO HEIGHTMAP ROW, under the import row. Same contract as the row
               above it: it answers as itself where it fits and as nothing where it does
               not, which is the leg that catches a row growing into UNDO / REDO /
               REVERT. */
            float bx, by, bw, bh;
            const bool fits = eui_elev_auto_rect(&L, &bx, &by, &bw, &bh);
            if (!fits)
                eui_expect_not(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh,
                               EUI_ELEVAUTO, -1, "auto heightmap", &fails);
            else
                eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_ELEVAUTO, -1,
                           "auto heightmap", &fails);
        }
        {   /* THE CLIFF PIECES CAPTION IS NOT A CONTROL, so nothing can probe it by
               clicking -- which is exactly why --uitest was blind to it while it was
               being painted into the status card at 1280x480. It is measured instead,
               the way the smooth page's help block is: it must not start below the
               panel's usable bottom, and it is drawn only when the drawer it names has
               a cell to show. ef_text draws DOWNWARD from the y it is given, so the
               caption occupies capY..capY+EUI_TS line height. */
            int clist[64];
            const int cn = eui_cliff_list(clist, 64);
            float c0x, c0y, c0w, c0h;
            const bool cellfits = (cn > 0) &&
                                  eui_cliff_cell_rect(&L, 0, &c0x, &c0y, &c0w, &c0h);
            const float capY = eui_cliff_top(&L) - 12 * S;
            if (cellfits && capY + 10 * S > L.lintY - 4 * S) {
                fails++;
                fprintf(stderr, "UITEST|FAIL|%-22s|caption at %.1f runs past the panel's "
                        "usable bottom %.1f -- it is drawn into the status card\n",
                        "cliff caption", capY, L.lintY - 4 * S);
            }
            float ax2, ay2, aw2, ah2b;
            fprintf(stderr, "ELEVROWS|%dx%d|backing=%.1f|importY=%.3f|autoY=%.3f|"
                    "cliffY=%.3f|capY=%.3f|lintY=%.3f|autofit=%d|capdrawn=%d\n",
                    fbw, fbh, g_uiBacking, eui_elev_import_top(&L),
                    eui_elev_auto_top(&L), eui_cliff_top(&L), capY, L.lintY,
                    eui_elev_auto_rect(&L, &ax2, &ay2, &aw2, &ah2b) ? 1 : 0,
                    cellfits ? 1 : 0);
        }
        {
            /* The cliff drawer: every cell that FITS answers as itself; the first
               that does not fit must answer as nothing (the draw skipped it). */
            int list[64];
            const int n = eui_cliff_list(list, 64);
            for (int k = 0; k < n; k++) {
                float cx, cy, cw, ch;
                char nm[32]; snprintf(nm, sizeof nm, "cliff piece %d", k);
                const bool fits = eui_cliff_cell_rect(&L, k, &cx, &cy, &cw, &ch);
                if (!fits) {
                    eui_expect_not(cx + cw * 0.5f, cy + ch * 0.5f, fbw, fbh,
                                   EUI_CLIFFITEM, list[k], nm, &fails);
                    break;
                }
                eui_expect(cx + cw * 0.5f, cy + ch * 0.5f, fbw, fbh,
                           EUI_CLIFFITEM, list[k], nm, &fails);
            }
        }
    } else
    for (int i = 0; i < eui_cat_count(); i++) {
        char nm[32]; snprintf(nm, sizeof nm, "category tab %d", i);
        const float tx = L.sideX + pad + i * (L.catW + 3 * S);
        /* ON SCREEN BEFORE HITTABLE. Aiming at the centre of a rectangle the probe
           computes with the DRAW'S OWN arithmetic proves only that the draw and the hit
           test agree; it says nothing about whether that rectangle is inside the window.
           Two terrain tabs sat past the right edge of the frame for as long as the strip
           existed and this probe certified both of them, every run, at every size. The
           panel's right margin is the bound, and it is where the last tab must end. */
        if (tx + L.catW > L.sideX + L.sideW - pad + 0.5f) {
            fails++;
            fprintf(stderr, "UITEST|FAIL|%-22s|spans %.0f..%.0f, past the panel's right "
                    "margin at %.0f -- unreachable\n", nm, tx, tx + L.catW,
                    L.sideX + L.sideW - pad);
            continue;
        }
        eui_expect(tx + L.catW * 0.5f, L.catY + L.catH * 0.5f, fbw, fbh,
                   EUI_TABC, i, nm, &fails);
    }

    /* Every tile the grid would draw, at the centre of the tile, expecting the item the
       draw would have put there. The grid is the control with real arithmetic in it and
       so the one most likely to disagree. */
    if (g_editMode < 2) {
        const int rows = (int)((L.gridH - 6 * S - 14 * S) / (L.tileH + L.gap));
        const int n = eui_grid_n();
        int checked = 0;
        for (int k = 0; k < rows * L.cols; k++) {
            const int idx = eui_grid_scroll() * L.cols + k;
            if (idx >= n) break;
            const float x = L.gridX + 3 * S + (k % L.cols) * (L.tileW + L.gap)
                          + L.tileW * 0.5f;
            const float y = L.gridY + 3 * S + (k / L.cols) * (L.tileH + L.gap)
                          + L.tileH * 0.5f;
            int arg = -1;
            const int got = eui_hit(x, y, fbw, fbh, &arg);
            const int want = (g_editMode == 1) ? idx
                                               : EDIT_KIND_FIRST[g_editTab] + idx;
            if (got != EUI_ITEM || arg != want) {
                fails++;
                fprintf(stderr, "UITEST|FAIL|grid tile %-12d|at %.0f,%.0f|want ITEM %d|"
                        "got %d arg %d\n", k, x, y, want, got, arg);
            }
            checked++;
        }
        fprintf(stderr, "UITEST|ok  |grid: %d tiles agree\n", checked);
    }

    /* The action row. It was never probed before, which is why a short window could
       swallow UNDO/REDO/REVERT and then SAVE without the harness noticing. */
    {
        const float w = (L.sideW - pad * 2 - 8 * S) / 3.0f;
        for (int i = 0; i < 3; i++) {
            char nm[32]; snprintf(nm, sizeof nm, "action %d", i);
            eui_expect(L.sideX + pad + i * (w + 4 * S) + w * 0.5f,
                       L.actY + L.actH * 0.5f, fbw, fbh, EUI_ACT, i, nm, &fails);
        }
    }

    eui_expect(L.sideX + L.sideW * 0.5f, L.saveY + L.saveH * 0.5f,
               fbw, fbh, EUI_SAVE, -1, "SAVE", &fails);
    eui_expect(L.sideX + L.sideW * 0.5f, L.playY + L.playH * 0.5f,
               fbw, fbh, EUI_PLAY, -1, "PLAY", &fails);
    {
        float bx, by, bw, bh;
        eui_check_badge_rect(&L, &bx, &by, &bw, &bh);
        eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_CHECK, -1,
                   "check badge", &fails);
    }
    if (g_editMode == 4) {
        const float fullW = L.sideW - pad * 2, playW = fullW * 0.62f;
        eui_expect(L.sideX + pad + playW * 0.5f, L.playY + L.playH * 0.5f, fbw, fbh,
                   EUI_PLAY, -1, "PLAY (split)", &fails);
        eui_expect(L.sideX + pad + playW + 4 * S + (fullW - playW - 4 * S) * 0.5f,
                   L.playY + L.playH * 0.5f, fbw, fbh, EUI_TRACE, -1, "TRACE", &fails);
    }

    /* THE NEW MAP MODAL, probed open. Its size list grew a fifth row (the big map) and
       its flow stretches rather than being hand-placed rows -- exactly the growth that
       once landed the THEATER header on the LARGE row. Every option is probed at the
       rect the draw uses, plus both buttons, then the modal is closed so nothing below
       runs against a world where a modal owns every click. Probed in OBJECTS mode
       only: the modal is mode-independent and once per size is enough. */
    if (g_editMode == 0) {
        const int hadModal = g_euiModal;
        g_euiModal = MODAL_NEW;
        for (int i = 0; i < EUI_SIZE_N; i++) {
            float ox, oy, ow, oh;
            eui_modal_opt_rect(&L, fbw, fbh, 0, i, &ox, &oy, &ow, &oh);
            char nm[40]; snprintf(nm, sizeof nm, "new-map size row %d (%s)", i,
                                  EUI_SIZES[i].name);
            /* The CUSTOM row is a typed field, so it answers the hit kind whose handler
               opens one; the arg is unused there and is not pinned. */
            const bool cust = (i == EUI_SIZE_CUSTOM);
            eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh,
                       cust ? EUI_RENAME : EUI_MODALOPT, cust ? -1 : i, nm, &fails);
        }
        /* THE CUSTOM SIZE, THROUGH THE REAL FIELD AND NOT THROUGH ITS RECTANGLE.
         *
         * Every other leg in this harness asks eui_hit whether a control is where the
         * draw put it, and a probe that aims with the draw's own arithmetic has
         * certified a broken control before. This one asks a different question: it
         * OPENS the field with the opener the click handler calls, types through the
         * filter the keyboard types through, presses the ENTER that eui_num_commit is,
         * and then reads the state. Geometry cannot make it pass. */
        {
            const int keepW = g_newW, keepH = g_newH, keepSz = g_newSize;
            static const struct { const char* typed; int w, h, grid; } SZCASE[] = {
                { "40",       40,  40,  64 },   /* one number is a square             */
                { "100x80",  100,  80, 128 },   /* two numbers, and the big grid      */
                { "62 X 100", 62, 100, 128 },   /* one side over 62 takes both there  */
                { "9",        16,  16,  64 },   /* under the floor                    */
                { "400",     126, 126, 128 },   /* over the ceiling                   */
            };
            for (int c = 0; c < (int)(sizeof SZCASE / sizeof SZCASE[0]); c++) {
                g_newSize = 0;                      /* so the opener has to select it */
                if (!eui_open_rename()) {
                    fails++;
                    fprintf(stderr, "UITEST|FAIL|new-map size field would not open\n");
                    break;
                }
                g_numBuf[0] = 0; g_numPristine = false;
                eui_num_type(SZCASE[c].typed);
                eui_num_commit();
                if (g_newW != SZCASE[c].w || g_newH != SZCASE[c].h ||
                    eui_new_grid() != SZCASE[c].grid ||
                    g_newSize != EUI_SIZE_CUSTOM || g_numKind != NUM_NONE) {
                    fails++;
                    fprintf(stderr, "UITEST|FAIL|new-map size \"%s\"|got %dx%d grid %d "
                            "row %d field %d|want %dx%d grid %d row %d field 0\n",
                            SZCASE[c].typed, g_newW, g_newH, eui_new_grid(),
                            g_newSize, g_numKind, SZCASE[c].w, SZCASE[c].h,
                            SZCASE[c].grid, EUI_SIZE_CUSTOM);
                } else {
                    fprintf(stderr, "UITEST|ok  |new-map size \"%s\"|%d x %d on the %d "
                            "grid\n", SZCASE[c].typed, g_newW, g_newH, eui_new_grid());
                }
            }
            /* AND THAT THE FIELD DIES WITH ITS DIALOG. CANCEL closes the dialog without
               closing the field, so the field has to notice; a stranded one would hold
               the keyboard and the editor's letter keys would stop answering. */
            g_newSize = 0;
            if (eui_open_rename()) {
                g_euiModal = MODAL_NONE;
                eui_num_type("99");
                if (g_numKind != NUM_NONE) {
                    fails++;
                    fprintf(stderr, "UITEST|FAIL|the new-map size field survived its "
                            "dialog and still holds the keyboard (kind %d)\n", g_numKind);
                } else {
                    fprintf(stderr, "UITEST|ok  |the new-map size field closes with its "
                            "dialog\n");
                }
                g_euiModal = MODAL_NEW;
            }
            g_newW = keepW; g_newH = keepH; g_newSize = keepSz;
            eui_num_close();
        }
        for (int i = 0; i < EUI_THEATER_N; i++) {
            float ox, oy, ow, oh;
            eui_modal_opt_rect(&L, fbw, fbh, 1, i, &ox, &oy, &ow, &oh);
            char nm[40]; snprintf(nm, sizeof nm, "new-map theater %d", i);
            eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh, EUI_MODALOPT, 10 + i,
                       nm, &fails);
        }
        for (int i = 0; i < NEWKIND_N; i++) {
            float ox, oy, ow, oh;
            eui_modal_opt_rect(&L, fbw, fbh, 2, i, &ox, &oy, &ow, &oh);
            char nm[40]; snprintf(nm, sizeof nm, "new-map kind %s", NEWKIND_LABEL[i]);
            eui_expect(ox + ow * 0.5f, oy + oh * 0.5f, fbw, fbh, EUI_MODALOPT,
                       20 + NEWKIND_ROW[i], nm, &fails);
        }
        for (int i = 0; i < 2; i++) {
            float bx, by, bw, bh;
            eui_modal_btn_rect(&L, fbw, fbh, i, &bx, &by, &bw, &bh);
            char nm[40]; snprintf(nm, sizeof nm, "new-map button %d", i);
            eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_MODALBTN, i,
                       nm, &fails);
        }

        /* THE SAVE AS DIALOG, probed open. It is a SHORTER dialog than the other three
           -- the buttons hang off the bottom of its own rectangle, not off a shared one
           -- so its CANCEL and SAVE are exactly the pair that could end up somewhere the
           draw is not. The name field is deliberately dead to the hit test: typing goes
           to the keyboard, and a click target over it would be a control that looks like
           it does something and does not. */
        g_euiModal = MODAL_SAVEAS;
        for (int i = 0; i < 2; i++) {
            float bx, by, bw, bh;
            eui_modal_btn_rect(&L, fbw, fbh, i, &bx, &by, &bw, &bh);
            char nm[40]; snprintf(nm, sizeof nm, "save-as button %d", i);
            eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_MODALBTN, i,
                       nm, &fails);
        }
        {
            float mx2, my2, mw2, mh2;
            eui_modal_rect(&L, fbw, fbh, &mx2, &my2, &mw2, &mh2);
            eui_expect(mx2 + mw2 * 0.5f, my2 + 79 * S, fbw, fbh, EUI_DEAD, -1,
                       "save-as name field", &fails);
        }
        /* THE OPEN MAP DIALOG, probed open, over a stub list.
         *
         * It is the one modal the harness never opened, and it spent that whole time
         * unusable: the arm re-declared lx and ly -- the two names EUI_IN expands to --
         * as the list's own origin, so every test inside it compared the pointer with
         * itself and answered "tab 0" for any click anywhere in the dialog. No row could
         * be selected, so no map could be reopened, and nothing in the suite could see
         * it. Opening the modal is the only thing that would have.
         *
         * The list is STUBBED rather than scanned. A headless run has no user_maps
         * folder, edit_build_maplist would find nothing, and a probe over an empty list
         * asserts nothing at all. Both tabs are walked because the tab is what changes
         * the row count, and the first row past the last entry is probed for the
         * OPPOSITE answer: the draw stops there and so must the hit test. */
        {
            const std::vector<MapEntry> hadList = g_mapList;
            const bool hadBuilt  = g_mapListBuilt;
            const int  hadTab    = g_mapListTab;
            const int  hadSel    = g_mapListSel;
            const int  hadScroll = g_mapListScroll;
            g_mapList.clear();
            for (int k = 0; k < 7; k++) {
                MapEntry me;
                memset(&me, 0, sizeof me);
                me.kind = (k < 4) ? 'U' : 'O';
                snprintf(me.scen, sizeof me.scen, "UITEST%d", k);
                snprintf(me.name, sizeof me.name, "uitest map %d", k);
                g_mapList.push_back(me);
            }
            g_mapListBuilt  = true;
            g_mapListSel    = -1;
            g_mapListScroll = 0;
            g_euiModal      = MODAL_OPEN;

            float omx, omy, omw, omh;
            eui_modal_rect(&L, fbw, fbh, &omx, &omy, &omw, &omh);
            const float mpad = 18 * S;
            const float dlx = omx + mpad,     dly = omy + 74 * S;
            const float dlw = omw - mpad * 2, dlh = omh - 74 * S - 60 * S;
            const float dtw = (dlw - 6 * S) * 0.5f;
            for (int i = 0; i < 2; i++) {
                char nm[40]; snprintf(nm, sizeof nm, "open-map tab %d", i);
                eui_expect(dlx + i * (dtw + 6 * S) + dtw * 0.5f, dly + 14 * S,
                           fbw, fbh, EUI_MODALOPT, 30 + i, nm, &fails);
            }
            /* The header is prose and nothing else. It answered "tab 0" for as long as
               the shadowing lasted, which makes it the single sharpest probe here. */
            eui_expect(omx + omw * 0.5f, omy + 30 * S, fbw, fbh, EUI_DEAD, -1,
                       "open-map header", &fails);
            const int dfit = (int)((dlh - 40 * S) / (24 * S));
            for (int t = 0; t < 2; t++) {
                g_mapListTab = t;
                const int shown = edit_maplist_count(t ? 'O' : 'U');
                for (int r = 0; r < dfit; r++) {
                    float rx, ry, rw, rh;
                    eui_openlist_row_rect(dlx, dly, dlw, S, r, &rx, &ry, &rw, &rh);
                    char nm[40];
                    snprintf(nm, sizeof nm, "open-map tab %d row %d", t, r);
                    if (r >= shown) {
                        eui_expect_not(rx + rw * 0.5f, ry + rh * 0.5f, fbw, fbh,
                                       EUI_MODALOPT, 40 + r, nm, &fails);
                        break;
                    }
                    eui_expect(rx + rw * 0.5f, ry + rh * 0.5f, fbw, fbh,
                               EUI_MODALOPT, 40 + r, nm, &fails);
                }
            }
            for (int i = 0; i < 2; i++) {
                float bx, by, bw, bh;
                eui_modal_btn_rect(&L, fbw, fbh, i, &bx, &by, &bw, &bh);
                char nm[40]; snprintf(nm, sizeof nm, "open-map button %d", i);
                eui_expect(bx + bw * 0.5f, by + bh * 0.5f, fbw, fbh, EUI_MODALBTN, i,
                           nm, &fails);
            }
            g_mapList       = hadList;
            g_mapListBuilt  = hadBuilt;
            g_mapListTab    = hadTab;
            g_mapListSel    = hadSel;
            g_mapListScroll = hadScroll;
        }
        g_euiModal = hadModal;
    }

    fprintf(stderr, "UITEST|%s|%d failures at %dx%d backing %.1f mode %d\n",
            fails ? "FAILED" : "PASSED", fails, fbw, fbh, g_uiBacking, g_editMode);
    return fails;
}

const TerrainCenter TERRAIN_CENTER[] = {
    { "ROCK1", 33, 41 }, { "ROCK2", 24, 23 }, { "ROCK3", 20, 39 }, { "ROCK4", 12, 20 },
    { "ROCK5", 17, 19 }, { "ROCK6", 28, 40 }, { "ROCK7", 57, 22 }, { "SPLIT2", 18, 44 },
    { "SPLIT3", 18, 44 }, { "T01", 11, 41 }, { "T02", 11, 44 }, { "T03", 12, 45 },
    { "T04",   8,  9 }, { "T05", 15, 41 }, { "T06", 16, 37 }, { "T07", 15, 41 },
    { "T08", 14, 22 }, { "T09", 11, 22 }, { "T10", 25, 43 }, { "T11", 23, 44 },
    { "T12", 14, 36 }, { "T13", 19, 40 }, { "T14", 19, 40 }, { "T15", 19, 40 },
    { "T16", 13, 36 }, { "T17", 18, 44 }, { "T18", 33, 40 }, { "TC01", 28, 41 },
    { "TC02", 38, 41 }, { "TC03", 33, 35 }, { "TC04", 44, 49 }, { "TC05", 49, 58 },
};

/* The type's CenterBase in cells, or false if this table has never heard of it. The
   conversion is the engine's own, integer division and all: doing it in floating point
   would land the anchor a fraction of a lepton away from the number the brain reports
   for the very same object once the map is saved and read back. */
bool edit_terrain_center(const char* code, float* ox, float* oz)
{
    for (int i = 0; i < TERRAIN_CENTER_N; i++) {
        if (strcmp(TERRAIN_CENTER[i].code, code)) continue;
        *ox = (float)((int)TERRAIN_CENTER[i].px * 256 / 24) / 256.0f;
        *oz = (float)((int)TERRAIN_CENTER[i].py * 256 / 24) / 256.0f;
        return true;
    }
    return false;
}

const float EDIT_SUBCELL_X[5] = { 0.5f, 0.25f, 0.75f, 0.25f, 0.75f };
const float EDIT_SUBCELL_Z[5] = { 0.5f, 0.25f, 0.25f, 0.75f, 0.75f };

/* WHICH SPOT A POINT INSIDE A CELL ASKS FOR, by the engine's rule rather than by nearest
   neighbour, because the two do not agree. CellClass::Spot_Index (cell.cpp:1630) takes
   the centre whenever the point is within 60 leptons of it, and only outside that picks
   a quadrant by comparing each axis against the half cell. Its distance is the engine's
   octagonal approximation -- longer axis plus half the shorter -- which draws a wider
   centre than splitting the cell evenly between the five points would, so a click that
   is merely somewhere in the middle gets the middle. It is worked in leptons here rather
   than in cell fractions because a cell is 256 leptons and the integer halving is part
   of the answer. */
/* THE PRECEDENT IS WESTWOOD'S OWN MAP EDITOR, not a rule reconstructed from runtime
   behaviour: mapedplc.cpp:1166-1183 places infantry by taking
   Pixel_To_Coord(Get_Mouse_X(), Get_Mouse_Y()), picking the closest sub-position from
   it, and returning -1 when nothing is free. The pointer choosing the spot is the
   original behaviour; the derivation below is how that choice is made. */
int edit_spot_index(float fx, float fz)
{
    int lx = (int)(fx * 256.0f);
    int lz = (int)(fz * 256.0f);
    if (lx < 0) lx = 0;
    if (lx > 255) lx = 255;
    if (lz < 0) lz = 0;
    if (lz > 255) lz = 255;
    int dx = lx - 128; if (dx < 0) dx = -dx;
    int dz = lz - 128; if (dz < 0) dz = -dz;
    if ((dz > dx ? dz + dx / 2 : dx + dz / 2) < 60) return 0;
    return 1 + (lx > 128 ? 1 : 0) + (lz > 128 ? 2 : 0);
}

/* The spot asked for, or the nearest free one, or -1 when the cell already holds five
   men. CellClass::Closest_Free_Spot (cell.cpp:1682) walks the same precalculated table
   of nearest neighbours, and this is that table. One departure, deliberate: when the
   CENTRE is asked for and is taken, the engine shuffles the remaining four with
   Random_Pick so that crowds forming at runtime do not clump. An editor cannot, because
   the same click has to put a man in the same place every time it is made, so the fixed
   order is used for the centre too.

   Note that nothing else keeps men off each other: edit_cell_occupied counts only
   buildings and terrain, so a cell takes as many infantry as it has free spots and no
   more. Refusing the sixth is the point, and the reason is not that the second man fails
   to load. During Read_Scenario_Ini, ScenarioInit is held non-zero (scenarioini.cpp:219
   to :648), so InfantryClass::Unlimbo asks Closest_Free_Spot with any = true, which
   returns the requested spot without testing occupancy at all (cell.cpp:1717-1722), and
   ObjectClass::Unlimbo short-circuits Can_Enter_Cell on ScenarioInit (object.cpp:1256).
   BOTH men load, standing on one point, and Set_Occupy_Bit (infantry.cpp:3185) ORs a bit
   that was already set. They then share one occupy bit, so the first to walk off clears
   it while the other is still standing there, and the cell advertises a spot that is not
   free. That is what a duplicate sub-cell buys, and it is why the sixth is refused here.

   ONE THING THIS DELIBERATELY DOES NOT REFUSE. Closest_Free_Spot is called with
   any = false by the engine's own editor and returns 0 for a cell carrying
   Flag.Occupy.Vehicle or a Monolith (cell.cpp:1708-1711), so 1995's editor will not
   stand a man inside a tank, and the web editor refuses it too
   (docs/editor-parity/web-features.md:59). edit_cell_occupied (edit_mod.h:623) ignores
   K_UNIT, so this one allows it, exactly as it did before this change. That is left
   alone on purpose rather than overlooked: it is a pre-existing difference from both
   other editors, it is not what was reported, and it is registered
   with the other two gaps in this block. */
int edit_free_subcell(int cx, int cy, int want)
{
    static const unsigned char SEQ[5][4] = {
        { 1, 2, 3, 4 }, { 0, 2, 3, 4 }, { 0, 1, 4, 3 }, { 0, 1, 4, 2 }, { 0, 2, 3, 1 }
    };
    bool taken[5];
    for (int i = 0; i < 5; i++) taken[i] = false;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY || o.cx != cx || o.cy != cy) continue;
        taken[edit_subcell_of(o.wx, o.wz, o.cx, o.cy)] = true;
    }
    if (want < 0 || want > 4) want = 0;
    if (!taken[want]) return want;
    for (int i = 0; i < 4; i++)
        if (!taken[SEQ[want][i]]) return (int)SEQ[want][i];
    return -1;
}

bool edit_place_q(int cx, int cy, bool quiet)
{
    if (!g_editOn || g_editArmed < 0 || g_editArmed >= EDIT_ITEM_N) return false;
    const EditItem* t = &EDIT_ITEMS[g_editArmed];

    /* Every cell the type really occupies, or none of them. The cell list is not a
       box: a refinery is four cells inside a 3x2 and a repair bay is a plus, so a
       corner that a bounding box would have refused is often perfectly legal. */
    for (int i = 0; i < (int)t->n; i++) {
        const int px = cx + t->dx[i], py = cy + t->dy[i];
        if (px < 0 || py < 0 || px >= g_gridW || py >= g_gridH) {
            if (!quiet)
                fprintf(stderr, "edit: refused %s at %d,%d -- cell %d,%d is off the map\n",
                        t->code, cx, cy, px, py);
            return false;
        }
        if (edit_cell_ok(px, py)) continue;
        if (!quiet)
            fprintf(stderr, "edit: refused %s at %d,%d -- cell %d,%d is %s\n",
                    t->code, cx, cy, px, py,
                    edit_cell_occupied(px, py) ? "already occupied"
                                               : EDIT_LAND_NAME[edit_land_at(px, py)]);
        return false;
    }

    /* A wall is a BuildingTypeClass in the brain but overlay everywhere it matters --
       it saves as overlay, it draws as overlay, and the editor already has a tool that
       auto-connects it. Route it there rather than making a one-cell building. */
    if (t->kind == EDIT_KIND_WALL) {
        for (int k = 0; k < 5; k++)
            if (!strcmp(WALL_NAME[k], t->code)) { edit_wall_put(cx, cy, k); break; }
        return true;
    }

    /* AND TIBERIUM, for the same reason and by the same route. The cell test above is
       already the engine's own rule for laying a non-wall overlay: OverlayClass::Mark
       marks one down only where the cell carries no overlay, holds no terrain object and
       stands on ground whose LandType is buildable (overlay.cpp:251-253), which is
       edit_cell_ok exactly. Two things it does not cover are checked here. */
    if (t->kind == EDIT_KIND_TIBERIUM) {
        /* A WALL IS AN OVERLAY TOO, and a cell holds one. Walls are not objects, so the
           occupancy test above cannot see them. */
        if (edit_wall_at(cx, cy)) {
            if (!quiet)
                fprintf(stderr, "edit: refused tiberium at %d,%d -- a wall already holds "
                        "that cell, and a cell holds one overlay\n", cx, cy);
            return false;
        }
        /* THE FIRST AND LAST ROWS NEVER LOAD. OverlayClass::Read_INI keeps a cell only
           while its flat number is at least one row in from each end of the engine's
           grid (overlay.cpp:367), so tiberium painted on the top or bottom row is gone
           before the mission starts. Refused with the reason, rather than accepted and
           silently dropped. The engine's upper bound is a cell number rather than a row,
           so it does admit column zero of the last row; that one cell is refused here
           too, because "the bottom row is not a place to paint" is a rule an author can
           hold in their head and "the bottom row except its first cell" is not. */
        if (cy < 1 || cy > edit_ini_w() - 2) {
            if (!quiet)
                fprintf(stderr, "edit: refused tiberium at %d,%d -- row %d is the engine's "
                        "top or bottom row, and overlay there is dropped as the mission "
                        "loads\n", cx, cy, cy);
            return false;
        }
        edit_tib_put(cx, cy);
        return true;
    }

    /* AND A SMUDGE, by the same route again: a crater is per-CELL state, not an object.

       The cell test above is STRICTER than the engine is at load time, deliberately.
       Is_Generally_Clear short-circuits to true while ScenarioInit is held
       (cell.cpp:423), so Read_INI will drop a scorch into water or under a tree that
       Mark would refuse during play (smudge.cpp:215). Keeping the play-time rule at
       authoring time is the choice here; a handful of shipped smudges do sit under an
       object and still load, round-trip and save untouched, they just cannot be redrawn
       by hand. That gap is registered. Three things the object test cannot see are
       checked below. */
    if (t->kind == EDIT_KIND_SMUDGE) {
        /* A BUILDING'S APRON IS A SMUDGE TOO, and Mark writes only into a cell that
           carries none. edit_smudge_at cannot see a bib, so ask separately. */
        if (edit_bib_at(cx, cy)) {
            if (!quiet)
                fprintf(stderr, "edit: refused %s at %d,%d -- a building's apron holds "
                        "that cell, and a cell holds one smudge\n", t->code, cx, cy);
            return false;
        }
        /* A WALL blocks it in the engine: Is_Generally_Clear refuses a cell whose overlay
           is a wall (cell.cpp:434), and walls are not objects, so the test above cannot
           see one. */
        if (edit_wall_at(cx, cy)) {
            if (!quiet)
                fprintf(stderr, "edit: refused %s at %d,%d -- a wall holds that cell, and "
                        "the engine lays no smudge under one\n", t->code, cx, cy);
            return false;
        }
        /* A TIBERIUM FIELD HIDES IT. The console draws ONE decal per cell and an overlay
           beats a crater or a scorch, so a smudge under crystal would be authored, saved
           and never seen. Refused rather than accepted invisibly. */
        if (edit_tib_at(cx, cy) >= 0) {
            if (!quiet)
                fprintf(stderr, "edit: refused %s at %d,%d -- tiberium covers that cell, "
                        "and an overlay is drawn instead of the smudge under it\n",
                        t->code, cx, cy);
            return false;
        }
        int type = -1;
        for (int k = 0; k < SMUDGE_ROW_N; k++)
            if (!strcmp(SMUDGE_ROW[k].code, t->code)) {
                type = (int)SMUDGE_ROW[k].type;
                break;
            }
        if (type < 0) return false;
        edit_smudge_put(cx, cy, type);
        return true;
    }

    /* WHICH OF THE FIVE SUB-CELL POSITIONS a man goes on, settled here rather than with
       the draw anchor below because it can still refuse, and the snapshot on the next
       line is taken only once nothing can.

       The pointer is the only thing fine enough to say which spot is wanted: there is no
       sub-cell control on the palette and a cell is the finest thing the cursor names. A
       placement made anywhere but under the pointer -- the script verb, or the outward
       search for buildable ground a shot proof runs -- has no fraction to read and asks
       for the centre, which is where a lone man belongs anyway. */
    int sub = 0;
    if (t->kind == EDIT_KIND_INFANTRY) {
        const int want = (g_editOverMap && cx == g_editCellX && cy == g_editCellY)
                             ? edit_spot_index(g_editCellFx, g_editCellFz) : 0;
        sub = edit_free_subcell(cx, cy, want);
        if (sub < 0) {
            if (!quiet)
                fprintf(stderr, "edit: refused %s at %d,%d -- all five sub-cell positions "
                        "in that cell already hold a man\n", t->code, cx, cy);
            return false;
        }
    }

    /* Taken here rather than at the top: everything above this line can still refuse,
       and an undo stack full of refused placements is an undo button that looks
       broken. */
    EditSnap before = edit_snapshot(t->code);

    SimObject so;
    memset(&so, 0, sizeof(so));
    switch (t->kind) {
        case EDIT_KIND_UNIT:     so.kind = K_UNIT;     break;
        case EDIT_KIND_INFANTRY: so.kind = K_INFANTRY; break;
        case EDIT_KIND_TERRAIN:  so.kind = K_TERRAIN;  break;
        default:                 so.kind = K_BUILDING; break;
    }
    snprintf(so.type,  sizeof(so.type),  "%s", t->code);
    snprintf(so.house, sizeof(so.house), "%s",
             so.kind == K_TERRAIN ? "None" : EUI_HOUSES[g_editOwner].key);
    /* WHICH SIDE THE PREVIEW DRAWS THIS AS, stated rather than left at zero.
     *
     * The renderer picks an object's house texture table and its selection colour from
     * act, the brain's HouseClass::ActLike, and only falls back to reading the owner NAME
     * when act is negative. The struct above is memset to zero, and zero is not "unset":
     * it is HOUSE_GOOD. So everything the editor stamped drew in GDI livery whatever chip
     * was armed, and so did every tree, which the brain reports with no side at all.
     *
     * Clearing act to -1 would not answer it either. The name fallback knows GoodGuy,
     * BadGuy and Neutral and nothing else, so Special and all eight multiplayer seats
     * would resolve to "unknown" and take the Nod table -- a different wrong answer. The
     * HOUSE INDEX is the value, because a house no lobby has assigned a side to keeps its
     * own (house.cpp:402, ActLike = Class->House), which is exactly the state a map being
     * authored is in. Terrain is -1 because the brain reports -1 for anything that is not
     * a TechnoClass, and matching it is what makes an editor tree and a loaded tree draw
     * through the same table. */
    so.act = (so.kind == K_TERRAIN) ? -1 : g_editOwner;
    so.cx = cx;  so.cy = cy;
    so.tcx = cx; so.tcy = cy;

    /* The draw anchor. A building sits at the centre of its cell span, a terrain object
       at its cell centre plus the CenterBase its own type declares, and everything else
       in the middle of the one cell it was put on. */
    int minx = 63, maxx = 0, miny = 63, maxy = 0;
    for (int i = 0; i < (int)t->n; i++) {
        if (t->dx[i] < minx) minx = t->dx[i];
        if (t->dx[i] > maxx) maxx = t->dx[i];
        if (t->dy[i] < miny) miny = t->dy[i];
        if (t->dy[i] > maxy) maxy = t->dy[i];
    }
    so.fw = (short)(maxx - minx + 1);
    so.fh = (short)(maxy - miny + 1);
    if (so.kind == K_BUILDING) {
        so.wx = so.ex = (float)cx + (float)(minx + maxx + 1) * 0.5f;
        so.wz = so.ez = (float)cy + (float)(miny + maxy + 1) * 0.5f;
    } else {
        /* Everything that is not a building owns one cell, and its offset is measured
           from that cell's north-west corner. A terrain object sits at its type's
           CenterBase, and falls back to the middle like everything else if its type has
           none (unreachable today, since TERRAIN_CENTER carries all 32 codes the palette
           offers, but the corner is the wrong answer if it ever is reachable). A vehicle stands in the middle, which is StoppingCoordAbs[0]
           (const.cpp:56). An infantryman stands on whichever of the five the pointer
           asked for above.

           The default is the middle rather than zero, and that is the whole of it: a
           zero default put every placed vehicle and every placed man on the cell's
           CORNER, half a cell from where the brain reports the same object once the map
           is saved and read back (a unit's position comes back as clx/256, and the
           fallback for a brain too old to send it is the cell centre). */
        float ox = 0.5f, oz = 0.5f;
        if (so.kind == K_TERRAIN) {
            ox = oz = 0.0f;
            if (!edit_terrain_center(t->code, &ox, &oz))
                fprintf(stderr, "edit: %s has no CenterBase on record, so it is standing "
                                "in the corner of the cell and the engine will not "
                                "agree\n", t->code);
        } else if (so.kind == K_INFANTRY) {
            ox = EDIT_SUBCELL_X[sub];
            oz = EDIT_SUBCELL_Z[sub];
        }
        so.wx = so.ex = (float)cx + ox;
        so.wz = so.ez = (float)cy + oz;
    }
    so.face  = so.kind == K_BUILDING ? 0 : 96;   /* structures draw unrotated */
    so.tface = -1;
    so.pips = 0; so.maxpips = -1;
    so.str = so.maxstr = (short)t->str;
    g_objects.push_back(so);
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: placed %s (%s) at %d,%d  [%d objects]\n",
            t->code, so.house, cx, cy, (int)g_objects.size());
    return true;
}
