/* eyes_radar.cpp -- the pointer, the band box and the radar.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* The one cursor blit. draw_frame calls it as its last step in normal play;
   with the pause dialog open the live loop calls it after opt_draw instead,
   so the pointer is over the dialog, never under it and never doubled. */
/* dialogOpen: the pause dialog is up, so the 1995 sprite is the ONLY pointer there is
   -- the console has no pause dialog and therefore no cursor art for one. The flag is
   a parameter rather than a read of g_optOpen because dosopt_gl.h is included further
   down this file; both callers already know which case they are.
   plateScale rides along for exactly the same reason: it is g_optScale, which also lives
   in dosopt_gl.h below this point, and the caller already knows what it just drew. 0
   means "no plate", which is every caller that has a sidebar behind the pointer. */
void draw_cursor_top(int fbw, int fbh, bool dialogOpen,
                            float plateScale, bool dosClassic)
{
    if (!g_cursorOn || g_mouseScrC < 0.0f) return;
    /* RALLY: while racing the pointer is the crosshair (rally_mod.h) */
    if (rly_draw_pointer(fbw, fbh, dialogOpen)) return;
    if (!dialogOpen && pad_frame_on()) return;
    /* N64 and Enhanced draw the CONSOLE cursor in the world (c3d_draw). DOS
       Classic always draws the original MOUSE.SHP over its 2D map. If the pack
       carries no cursor models at all,
       c3d_have() is false and the sprite stays everywhere, which is the honest fallback
       rather than no pointer at all. */
    if (g_cursorOnMap && !dialogOpen && c3d_have() && !dosClassic) return;
    sb_layout(fbw, fbh);                    /* keeps sb_scale() fresh */
    /* Red Alert's radar cursor under Enhanced: its remastered frame in place of the 1996
       sprite, at the sprite's size (24 sprite pixels a cell) on the same hot spot. */
    if (g_raModule && !dialogOpen && !dosClassic && cur_type() == MOUSE_RADAR_CURSOR
        && ecur_on()
        && c3d_overlay(C3D_RA_RADAR, g_mouseScrC, g_mouseScrR,
                       24.0f * cursor_match_scale(fbw, fbh, plateScale), fbw, fbh))
        return;
    /* UNDER ENHANCED THE POINTER OFF THE MAP IS THE REMASTERED ONE TOO. Over the sidebar,
       the plates and the unit card there is no ground for the world pointer to stand on,
       and the 1995 (or 1996) sprite stood in there, so the arrow changed art, and grew,
       as it crossed onto the bar. The remastered model of the same state is drawn flat in
       its place instead, the way the radar frame above is, at the size the world pointer
       had where it left the map: the latched match turned back into pixels a cell, times
       the 3D cursor dial and the remastered set's own size, which c3d_draw and
       c3d_draw_one put on the world pointer. Dialogs keep the sprite, the one pointer the
       menus have in every mode, and so does DOS Classic, whose map is the 1995 picture.
       N64 DRAWS ITS OWN CONSOLE POINTER THE SAME WAY: the cartridge's model, flat, so the
       arrow no longer turned into the 1995 sprite at the edge of the sidebar. */
    /* THE SCREEN-EDGE SCROLL ARROW UNDER ENHANCED is the remastered edge arrow, the model
       the map-edge arrow already draws, laid flat and turned the way the view is going,
       at the pointer's own size. The barred form carries the no-entry ring over it.
       Without the remastered set it falls through to the 1995 (or 1996) arrow sprite
       below, which is also what DOS Classic draws. */
    const int ctype = cur_type();
    const bool edgeShape = ctype >= MOUSE_N && ctype <= MOUSE_NO_NW;
    if (edgeShape && !dialogOpen && !dosClassic && ecur_on()) {
        const int em = c3d_edge_mesh();
        const int dir = (ctype - MOUSE_N) % 8;
        float x0, x1, z0, z1;
        if (c3d_mesh_footprint(em, &x0, &x1, &z0, &z1) && z1 > z0) {
            /* THE POINTER'S OWN SIZE, the one the flat pointer below is drawn at, times
               C3D_EDGE_ARROW_SIZE: at the pointer's own scale the arrow was a few pixels
               long at 1280x720 and easy to miss against the map. */
            const float dial = (g_fx.enabled && g_fx.cursor_scale > 0.01f) ? g_fx.cursor_scale : 1.0f;
            const float ppc = cursor_match_scale(fbw, fbh, plateScale)
                            * (CUR_GLYPH_PX / C3D_CURSOR_CELLS) * dial * ecur_rescale(em)
                            * C3D_EDGE_ARROW_SIZE;
            /* THE TIP ON THE POINTER. At facing 0 the arrow points north, so its tip is
               its most northerly point, -z0 raw units ahead of the model's origin. Turned
               to a screen direction that is a step of that length along it, shortened up
               and down by the overlay's 55 degree tilt; the origin goes that far back from
               the pointer, so the arrow stands inside the window and touches the pointer
               with its point, the way the 1995 sprites' hot spots sit on their tips. */
            static const float DX[8] = { 0.0f, 0.7071f, 1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f };
            static const float DY[8] = { -1.0f, -0.7071f, 0.0f, 0.7071f, 1.0f, 0.7071f, 0.0f, -0.7071f };
            const float tip = (-z0 / 1024.0f) * ppc;
            const float ac = g_mouseScrC - DX[dir] * tip;
            const float ar = g_mouseScrR - DY[dir] * tip * 0.81915f;   /* sin 55 */
            if (c3d_overlay_mesh(em, dir * 32, ac, ar, ppc, fbw, fbh)) {
                if (ctype >= MOUSE_NO_N)
                    c3d_overlay(C3D_NOENTRY_CODE, ac, ar, ppc, fbw, fbh, true);
                return;
            }
        }
    }
    if (!dialogOpen && !dosClassic && !edgeShape && (ecur_on() || c3d_have())) {
        int code = 0, frames = 1, noentry = 0;
        c3d_row_now(cur_type(), &code, &frames, &noentry);
        /* (the size dial is Enhanced's, c3d_draw: N64's pointer is the console's size) */
        const float dial = (g_fx.enabled && g_fx.cursor_scale > 0.01f) ? g_fx.cursor_scale : 1.0f;
        const float ppc = cursor_match_scale(fbw, fbh, plateScale)
                        * (CUR_GLYPH_PX / C3D_CURSOR_CELLS) * dial
                        * ecur_rescale(c3d_mesh_for(code, -1));
        if (c3d_overlay(code, g_mouseScrC, g_mouseScrR, ppc, fbw, fbh, !ecur_on()))
            return;
    }
    begin_overlay(fbw, fbh);
    /* The cursor's own animation clock is the ENGINE frame, not the wall clock:
       MouseClass::AI steps Frame every FrameRate 60ths of a second, and our engine
       tick is the only clock a --shot run can reproduce. With SDL_GetTicks here, two
       identical runs could catch an animating cursor (the pulsing move/attack
       shapes) on different frames and produce different pixels. */
    cur_draw(g_mouseScrC, g_mouseScrR,
             dosClassic ? (g_dos2dRa ? (float)g_ra95WorldScale : (float)g_dbScale)
                                             : cursor_match_scale(fbw, fbh, plateScale),
             (double)g_engineFrame * (1000.0 / 15.0));
    end_overlay();
}

int g_gunHoverSeat = -1;

void update_cursor(int fbw, int fbh)
{
    g_gunHoverSeat = -1;
    if ((!g_cursorOn && !g_sb.GunPlayers) || g_mouseScrC < 0.0f) return;
    /* A RALLY picks no object and shows no order cursor: the pointer is the plain arrow
       or the crosshair, and its ground point is where the racer aims (rally_mod.h). */
    if (rly_cursor(fbw, fbh)) return;
    const float col = g_mouseScrC, row = g_mouseScrR;

    /* THE SCREEN-EDGE SCROLL ARROW OWNS THE POINTER WHILE THE EDGE IS SCROLLING, over the
       panel as much as over the map: ScrollClass::AI calls Override_Mouse_Shape(MOUSE_N +
       facing) from the edge, or MOUSE_NO_N + facing when the map cannot move that way
       (scroll.cpp:183-195), before anything else gets a say. The pointer is drawn flat at
       the pointer, not stood on the ground. */
    if (edge_arrow_now()) {
        g_cursorOnMap = false;
        /* ONE SIZE ON EVERY EDGE: the pointer's size at the middle of the screen, latched
           as the pick below latches it. The pointer's own size follows the ground under it,
           which under the perspective camera is far away along the top edge and close
           along the bottom, and an arrow that shrank to a few pixels at the top was hard
           to see at all. */
        float ewx, ewz;
        if (screen_to_world((float)fbw * 0.5f, (float)fbh * 0.5f, fbw, fbh, &ewx, &ewz))
            g_cursorScale = cursor_scale_at(ewx, ewz, fbw, fbh);
        cur_set((g_edgeBlocked ? MOUSE_NO_N : MOUSE_N) + g_edgeDir);
        return;
    }

    const SDL_Keymod km = SDL_GetModState();
    const bool ctrl = (km & KMOD_CTRL) != 0;
    const bool alt  = (km & KMOD_ALT) != 0;

    /* Over the DOS panel, the radar, or while carrying a building: the plain arrow,
       which is what the 1995 game shows outside the tactical window too. */
    /* edit_over_chrome joins the list because --edit turns the game's own sidebar
       off, so sb_over_panel answers false for the whole window and the engine was
       still running a full pick every frame against terrain hidden behind the
       editor panel -- and choosing a move/attack cursor from it. */
    /* codex_holds_the_world joins the list for the reason cnc_sidebar.h already wrote
       down about the OPTIONS plate: with no panel branch, update_cursor runs a full pick
       against the terrain, decides the pointer is over the world, and the cartridge's
       3-D cursor is drawn IN THE WORLD -- underneath the page's overlay. The symptom is
       exactly "the mouse cursor is hiding behind the window". The DATABASE page covers
       the whole screen, so while it is up the pointer is the plain arrow everywhere,
       which is what 1995 shows over a modal dialog. */
    if (sb_over_panel(col, row, fbw, fbh) || sb_placing() || fxp_over_panel(col, fbh)
        || codex_holds_the_world()
        || uc_over(col, row, fbw, fbh)
        || edit_over_chrome(col, row, fbw, fbh)) {
        g_cursorOnMap = false;
        /* RED ALERT'S RADAR CURSOR over its radar map, with nothing selected
           (radar.cpp:1806, the arm where no selection's action applies). With a selection
           the 1996 radar previews that selection's order; this host gives the radar its
           orders (minimap_order) but previews none there, so the plain arrow stays. */
        float rwx, rwz;
        if (g_raModule && g_selCount == 0 && !sb_placing() && !sb_super_armed()
            && minimap_hit(col, row, fbw, fbh, &rwx, &rwz))
            cur_set(MOUSE_RADAR_CURSOR);
        else
            cur_set(MOUSE_NORMAL);
        return;
    }

    const PickInfo p = pick_at(col, row, fbw, fbh);
    if (g_sb.GunPlayers && p.index >= 0) {
        const SimObject& target = g_objects[p.index];
        if (target.str > 0 && !target.dying
            && (target.kind == K_INFANTRY || target.kind == K_UNIT || target.kind == K_AIRCRAFT)) {
            const auto seat = g_gunSeatOfHouse.find(target.house);
            if (seat != g_gunSeatOfHouse.end() && seat->second != gun_seat_self())
                g_gunHoverSeat = seat->second;
        }
    }
    if (!g_cursorOn) return;
    /* WHERE THE 3-D POINTER STANDS: under the mouse, always, and nowhere else.
       It briefly stood on the picked OBJECT's own anchor instead (o.wx/o.wz), to answer
       a report that the bracket drew beside the unit rather than on it on a slope. The
       cure was worse than the complaint: the pointer then JUMPED to the centre of
       whatever it crossed, so dragging it over a column of units made it hop from one
       to the next instead of moving with the hand. The director, on the shipped build:
       "my mouse cursor in the game now snaps to anything selectable. This is horrible,
       it makes the game almost unplayable."
       A pointer must track the pointer. The parallax the earlier note describes is real
       but small, and it belongs to whatever the bracket does, not to where the cursor
       is. Anything that wants the object's own position still has p.index and can ask
       for it. */
    const float curWX = p.wx, curWZ = p.wz;
    g_cursorWX = curWX;
    g_cursorWZ = curWZ;
    g_cursorOnMap = p.onMap;
    /* Latch the stand-in's size here and NOWHERE else. Unconditionally: not behind
       c3d_have() and not behind p.onMap, because both of those can be false on the last
       pick before the pointer reaches the panel, and a latch that skipped those frames
       would leave the sprite carrying a size from further back still. */
    g_cursorScale = cursor_scale_at(curWX, curWZ, fbw, fbh);

    int tx = p.cellX, ty = p.cellY;
    bool hostile = false;
    int picked = -1;
    if (p.index >= 0 && g_objects[p.index].kind != K_TERRAIN) {
        const SimObject& o = g_objects[p.index];
        /* Target_Coord's cell, like ui_order_at -- the same number, so the pointer
           previews the order the click will actually send. The probe cache below keys on
           tx/ty, so it follows this cell and cannot serve a neighbour's answer. */
        tx = o.tcx; ty = o.tcy;
        hostile = !is_players(o);
        picked = p.index;
    }

    /* THE GROUND RAY ONLY GETS A VOTE ON A GROUND TARGET, which is why this gate now
       sits BELOW the pick instead of above it. p.onMap is a separate terrain raycast
       through the same pixel and it passes through the model to land on the ground
       behind it; near the top of the map there is no grid left back there and it answers
       false over a perfectly good object (ui_order_at carries the full account). Up here
       the gate was lying about more than orders: ui_left_click never asks p.onMap, so
       selecting, repairing and selling a structure on the top rows always worked while
       the pointer over it went blank.

       Two things still need the ray and keep the old answer. Bare ground, which has no
       other source for a cell. And an armed special, which targets a CELL rather than a
       thing and whose click is refused off the grid by ui_super_fire: a preview must not
       promise a shot the click is going to eat. */
    if (!p.onMap && (picked < 0 || sb_super_armed())) { cur_set(MOUSE_NORMAL); return; }

    /* AN ARMED SUPERWEAPON OWNS THE POINTER, AND IT OWNS IT FIRST. It is the one mode
       where the next click does not depend on the selection at all, so asking
       Best_Object_Action here would preview an order that cannot happen. cursors.h
       already carries all three frames. SPC_ION_CANNON 1, SPC_NUCLEAR_BOMB 2,
       SPC_AIR_STRIKE 3 (defines.h:311-314).

       THE POSITION OF THIS BLOCK IS THE WHOLE POINT and it is display.cpp's own order.
       In the engine the targeting overrides sit at :3319-3329, after the repair (:3290)
       and sell (:3298) overrides and before the PendingObject one (:3331), all inside
       the no-selection arm that opens at :3279. Arming a special is what puts the
       engine in that arm, because it calls Unselect_All() (sidebar.cpp:2306), and
       sb_super_arm does the same. This block used to sit further down, below the
       `g_selCount == 0` early return, which inverted the rule exactly: the ion
       cursor appeared only with something selected, which is the one state the engine
       can never be in while targeting, and never appeared in the state the engine is
       always in. Placement still wins over targeting: the sb_placing() guard at the top
       of this function is our PendingObject override. */
    if (sb_super_armed() && g_raModule) {
        /* (the Chronosphere's destination takes the engine's verdict: ra_chrono_dest_ok) */
        if (sb_super_id() == 8 && !ra_chrono_dest_ok(p.cellX, p.cellY)) cur_set(MOUSE_NO_MOVE);
        else cur_set(cur_mouse_for_special_ra(sb_super_id()));
        return;
    }
    if (sb_super_armed()) {
        switch (sb_super_id()) {
        case 1:  cur_set(MOUSE_ION_CANNON);   break;
        case 2:  cur_set(MOUSE_NUCLEAR_BOMB); break;
        case 3:  cur_set(MOUSE_AIR_STRIKE);   break;
        default: cur_set(MOUSE_NORMAL);       break;
        }
        return;
    }

    /* AN ARMED ATTACK-MOVE OWNS THE POINTER, for the same reason the armed special above
       does: while a verb is armed the next click does not depend on Best_Object_Action, so
       previewing that answer would preview an order that is not going to happen.

       AND WHILE IT IS ARMED THE SHAPE IS THE ATTACK CURSOR, EVERYWHERE. Over bare ground
       and over the player's own units as much as over an enemy. That is the whole point of
       the verb as it was asked for: press A, the attack cursor appears, click, and the
       units walk there attacking whatever they meet. This arm used to answer the engine's
       guard-area shape for anything that was not an enemy, on the argument that
       guard-area is LITERALLY the order that click sends.

       WHAT THAT COSTS, said out loud rather than glossed. The pointer no longer says which
       of the two orders the click will be: MISSION_GUARD_AREA over bare ground and over the
       player's own units, which travels to the cell, engages on the way and resumes there,
       or an ordinary attack on one object over an enemy, which chases that thing and stops.
       Only the PREVIEW stops separating them; the armed arm in ui_click_action still sends
       exactly the two orders it sent before. The distinction is worth less at the moment of
       aiming than the shape it was crowding out, because both clicks send the selection
       into a fight and that is the only thing the pointer has to promise here.

       NOTHING ELSE NEEDS TO CARRY THE DIFFERENCE, and neither half of that is an assumption:
         - the guard shape is not orphaned. ctrl+alt sends the very same guard-area order
           with no verb armed and still previews MOUSE_AREA_GUARD, at the shroud arm below
           and again at the probe arm at the foot of this function.
         - the armed state is still legible on the pointer. The attack cursor over BARE
           GROUND with no modifier held cannot occur unarmed: the probe answers ACTION_MOVE
           for a cell and only ctrl turns that into force fire. So attack-over-ground is now
           the tell that the verb is armed, exactly as guard-over-ground used to be. */
    if (g_amArmed && g_selCount > 0) {
        cur_set(MOUSE_CAN_ATTACK);
        return;
    }

    /* Repair / Sell mode, latched by the DOS panel toggles. The engine shows these
       cursors only when nothing is selected (display.cpp:3279-3318: the repair and
       sell branches live in the CurrentObject.Count()==0 arm; with a selection,
       Best_Object_Action wins), so the same rule holds here. Transcribed:
         repair  -> ACTION_REPAIR over an own building that Can_Repair()
                    (techno.cpp:2851: buildings only, and only damaged ones),
                    else ACTION_NO_REPAIR.
         sell    -> ACTION_SELL over an own building that Can_Demolish()
                    (building.cpp: not while under (de)construction; the IsUnsellable
                    and buildup-data terms are type data the dump does not carry),
                    ACTION_SELL_UNIT over an own unit that Can_Demolish(), which is a
                    vehicle standing on the player's Repair Bay or Service Depot
                    (foot.cpp; the dump's sellu= carries the answer), else
                    ACTION_NO_SELL.
       Selling works: the shipped CONQUER.MIX carries the 21 buildup entries
       BuildingClass::Sell_Back needs (r030; before that the engine declined every
       sell for lack of buildup data). The click is still only routed here
       (ui_left_click); the engine still decides. NOTE the buildup data is what the
       ENGINE wants for the sell/construction state machine -- the renderer has no
       on-map buildup art pass, so a placed or sold building swaps between its
       finished mesh and absence without the 1995 scaffold animation. */
    if (g_selCount == 0 && (g_sbRepairOn || g_sbSellOn || g_sbPowerOn)) {
        const SimObject* po = (picked >= 0) ? &g_objects[picked] : NULL;
        const bool ownB = po && !hostile && po->kind == K_BUILDING;
        if(g_sbPowerOn){
            /* a power plant is not switched off (BuildingClass::Toggle_Power), so the
               pointer says no over one; one a saved game holds off can be switched on */
            const bool plant = ownB && !g_raModule && po->poweroff == 0
                               && (!strcmp(po->type,"NUKE")||!strcmp(po->type,"NUK2"));
            cur_set(ownB&&!plant?MOUSE_REPAIR:MOUSE_NO_REPAIR);
        }
        else if (g_sbRepairOn) {
            cur_set((ownB && po->str < po->maxstr) ? MOUSE_REPAIR : MOUSE_NO_REPAIR);
        } else {
            /* MISSION_CONSTRUCTION prints as "Construction" and
               MISSION_DECONSTRUCTION as "Selling" (mission.cpp:499 name table). */
            const bool building = ownB && strcmp(po->mission, "Construction") != 0
                                       && strcmp(po->mission, "Selling") != 0;
            /* display.cpp:3306-3313: with no sellable OBJECT, an owned wall on the cell
               under the pointer reads ACTION_SELL too. The cell is p.cellX/p.cellY, the
               ground under the pixel -- not tx/ty, which a picked object rewrites to its
               own cell above. */
            const bool wall = !building && p.onMap
                              && sellable_wall_at(p.cellX, p.cellY) != NULL;
            /* display.cpp maps ACTION_SELL_UNIT to MOUSE_SELL_UNIT, its own shape. Only
               when the brain can take the click: an older one has no door for it. */
            if (po && !hostile && BrainSellUnit && sellable_unit(*po))
                cur_set(MOUSE_SELL_UNIT);
            else
                cur_set((building || wall) ? MOUSE_SELL_BACK : MOUSE_NO_SELL_BACK);
        }
        return;
    }

    if (g_selCount == 0) {
        /* OWNERSHIP IS NOT PART OF THE PROMISE ANY MORE. This asked
           selectable_by_player, which is is_players() plus a known type, so the pointer
           stayed a plain arrow over an enemy and then the click selected it anyway:
           ui_left_click routes a foreign object through the engine's own
           INPUT_REQUEST_SELECT_AT_POSITION door. The cursor was the last thing still
           refusing to say what the click would do.
           What the click needs is a known DllObjectType and a live heap id, which is the
           same test with the house term dropped -- and both halves pick through the same
           pick_at, so the preview and the deed cannot be looking at different objects.
           picked is already never a K_TERRAIN, and dll_type_of answers UNKNOWN for one
           anyway, so a tree still reads as bare ground. */
        const bool canSelect = picked >= 0 && g_objects[picked].id >= 0
                             && dll_type_of(g_objects[picked].kind) != UNKNOWN;
        cur_set(canSelect ? MOUSE_CAN_SELECT : MOUSE_NORMAL);
        return;
    }

    int px, py;
    if (!engine_pixels_for_object(picked >= 0 ? &g_objects[picked] : NULL, tx, ty, &px, &py)) {
        cur_set(MOUSE_NORMAL);
        return;
    }

    /* The shroud gate, before the probe: over an unexplored cell the engine's own
       cursor logic hides the object and shows the move pointer for any ground
       selection (display.cpp shadow branch: even ACTION_NOMOVE renders as CAN_MOVE
       for non-aircraft), and the click really does become a move. Force-fire still
       previews as attack, mirroring ui_order_at's ctrl override.

       "ANY GROUND SELECTION" WAS TOO WIDE, AND A BUILDING PAID FOR IT. The shadow
       branch is a SWITCH on the action, not a blanket move: its ACTION_NONE case sets
       MOUSE_NORMAL, and ACTION_NONE is exactly what BuildingClass::What_Action answers
       for a cell it can do nothing with. So with a power plant, a refinery or a guard
       tower selected, every unexplored cell was showing the green move pointer, and
       with a structure selected a move pointer on bare ground means one thing in this
       build: this building will take a rally point. It takes none. The click reaches
       the engine, Best_Object_Action answers ACTION_NONE, and Mouse_Left_Release does
       nothing whatever with ACTION_NONE.

       THE PROBE CANNOT DECIDE THIS, which is why the answer comes from the selection
       instead. OpenCNC3D_Probe_Object_At calls Close_Object unconditionally, so under
       shroud it sees what the player cannot; asking it here would trade a false green
       light for a leak, with the pointer changing shape over a hidden tree or a hidden
       tank. The probe stays unasked under shroud, exactly as before.

       WHAT THIS GIVES UP, said out loud rather than hidden: a FACTORY does answer
       ACTION_MOVE for a cell, so over UNEXPLORED ground it now gets the plain arrow
       where 1995 showed the move pointer. Nothing else about the rally point changes.
       The click still sets it, the flag still stands on the cell, and over every
       explored cell the move pointer is untouched, which is where a rally point is
       actually placed. Telling a factory from a power plant here needs the engine's own
       IsFactory, and no export answers that today. */
    if (!cell_is_visible(tx, ty)) {
        if (ctrl && alt) cur_set(MOUSE_AREA_GUARD);
        else if (ctrl)   cur_set(MOUSE_CAN_ATTACK);
        /* the shadow switch's ACTION_NONE case */
        else if (selection_is_buildings()) cur_set(MOUSE_NORMAL);
        else                               cur_set(MOUSE_CAN_MOVE);
        return;
    }

    /* NOR OVER A HIDDEN GUN GAME UNIT. The probe would find it (gun_hidden_close) and
       turn bare-looking ground into the attack cursor around it; the click itself is
       moved off it in ui_order_at, so the pointer shows the move that click makes. */
    if (picked < 0 && !ctrl && gun_hidden_close(tx, ty)) {
        cur_set(MOUSE_CAN_MOVE);
        return;
    }

    /* WHAT IS SELECTED, NOT HOW MANY, and the difference was a bug a player could hit on
       every other keypress. Best_Object_Action is asked ON BEHALF OF the selection, so
       swapping the selection changes the answer -- and this cache used to key on
       g_selCount alone, which does not move when one unit is exchanged for one other unit.
       MEASURED, with the pointer held still on a Nod rifleman the player can see and two
       control groups holding one object each: recall the Medium Tank after the Harvester
       and the pointer went on reading MOVE over that rifleman for the full 15 engine ticks
       (one second at 15 Hz) until the age test fired, and recall the Harvester after the
       tank and it went on reading ATTACK for a unit that carries no weapon. Control groups
       make that the common case rather than a corner: the count is one before and after.
       Folding the selection keys in costs one pass over a list that is a handful of ints
       long, and a hash collision can only cost what the old key cost always. */
    int selSig = g_selCount;
    for (size_t si = 0; si < g_selected.size(); si++)
        selSig = (int)((unsigned)selSig * 131u + (unsigned)g_selected[si]);

    static int  lastTx = -9999, lastTy = -9999, lastSel = -1, lastPicked = -2;
    static int  lastFrame = -1000000, lastProbe = -1;
    static bool lastCtrl = false;
    if (BrainProbe &&
        (tx != lastTx || ty != lastTy || selSig != lastSel ||
         picked != lastPicked || ctrl != lastCtrl ||
         g_engineFrame - lastFrame >= 15 || g_engineFrame < lastFrame)) {
        lastProbe = BrainProbe(px, py);
        lastTx = tx; lastTy = ty; lastSel = selSig;
        lastPicked = picked; lastCtrl = ctrl; lastFrame = g_engineFrame;
    }
    const int probe = BrainProbe ? lastProbe : -1;

    int mt;
    if (ctrl && alt)    mt = MOUSE_AREA_GUARD;   /* the engine reads ctrl+alt as guard */
    else if (ctrl)      mt = MOUSE_CAN_ATTACK;   /* force fire, ui_order_at's rule */
    else if (probe < 0) mt = hostile ? MOUSE_CAN_ATTACK : MOUSE_CAN_MOVE;
    else                mt = g_raModule ? cur_mouse_for_action_ra(probe)
                                        : cur_mouse_for_action(probe);
    cur_set(mt);
}

bool  g_bandOn = false;
float g_bandC0, g_bandR0, g_bandC1, g_bandR1;
float g_bandWX0, g_bandWZ0, g_bandEX, g_bandEZ;
bool  g_bandAnchored = false;
bool  g_bandHeld = false;
bool  g_bandWorld = true;

/* WHERE THE BAND'S POINTER CORNER MAY GO: the tactical view, which is what 1995 and 1996
   hold it to (Mouse_Left_Held bounds both corners with Bound() in both games). Without it
   the rectangle ran on under the sidebar, took units standing hidden behind the panel and
   drew its walls over the radar. Under Classic the view is the DOS tactical page, the same
   bounds screen_to_world answers true inside; elsewhere it is the window left of the bar,
   which sb_tactical_right answers as the window width when no bar is drawn. Inclusive. */
void band_view_rect(int fbw, int fbh, float* x0, float* y0, float* x1, float* y1)
{
    if (g_fx.dos_classic) {
        sb_layout(fbw, fbh);
        const float scale = g_dos2dRa ? (float)g_ra95WorldScale : (float)g_dbScale;
        const int viewW = g_dos2dRa ? g_ra95ViewW : sb_td_classic_view_w();
        const int viewH = g_dos2dRa ? g_ra95ViewH : 200;
        *x0 = g_dbX0 - viewW * scale;
        *x1 = g_dbX0 - 1.0f;
        *y0 = g_dbY0;
        *y1 = g_dbY0 + viewH * scale - 1.0f;
        return;
    }
    *x0 = 0.0f;
    *y0 = 0.0f;
    *x1 = sb_tactical_right(fbw, fbh) - 1.0f;
    *y1 = (float)fbh - 1.0f;
}

/* The button went down at (c, r): pin the band to the ground under it. The press pixel is
   held inside the tactical view first, as 1995's Bound() holds both corners. That matters
   under Classic, where the DOS page leaves black margins beside it that take a press: a
   press there starts its band on the page edge, anchored, instead of off the page with no
   ground under it, a side of the 1995 box missing and a test reaching past the page. */
void band_anchor(float c, float r, int fbw, int fbh)
{
    band_clamp_pointer(&c, &r, fbw, fbh);
    g_bandC0 = c;
    g_bandR0 = r;
    g_bandAnchored = screen_to_world(c, r, fbw, fbh, &g_bandWX0, &g_bandWZ0);
    g_bandEX = g_bandWX0;
    g_bandEZ = g_bandWZ0;
}

/* THE PRESS CORNER, FRESH: where the anchor stands on the screen under the camera as it is
   NOW. Asked every frame by the drawing and once more at the release, so the walls drawn
   and the rectangle tested are always the same one, whatever moved the camera in between.
   That is the whole fix for a band that selected units it was never drawn round: the
   walls used to be unprojected only when the mouse moved, the test used the press PIXEL
   at the release, and any scroll between the two separated them.

   BEHIND THE EYE. Under the N64 perspective a band held while the map scrolls a long way
   can carry its anchor so far below the bottom of the screen that it passes behind the
   eye, where a screen position stops meaning anything. The anchor is then slid along the
   ground towards the pointer's ground point until it is BAND_NEAR_CELLS in front of the
   eye. Nothing behind the eye can be taken anyway (ui_band_select only tests what has a
   silhouette on the screen), so this loses nothing that could have been selected. */
void band_track(int fbw, int fbh)
{
    if (!g_bandOn || !g_bandAnchored) return;
    float wx = g_bandWX0, wz = g_bandWZ0;
    if (!g_fx.dos_classic && g_camMode == CAM_N64) {
        double xe, ye, d;
        n64_eye(wx, terrain_y(wx, wz), wz, &xe, &ye, &d);
        float px, pz;
        if (d < BAND_NEAR_CELLS && screen_to_world(g_bandC1, g_bandR1, fbw, fbh, &px, &pz)) {
            double xe1, ye1, d1;
            n64_eye(px, terrain_y(px, pz), pz, &xe1, &ye1, &d1);
            if (d1 > BAND_NEAR_CELLS) {
                const float t = (float)((BAND_NEAR_CELLS - d) / (d1 - d));
                wx += (px - wx) * t;
                wz += (pz - wz) * t;
            }
        }
    }
    g_bandEX = wx;
    g_bandEZ = wz;
    world_to_screen(wx, terrain_y(wx, wz), wz, fbw, fbh, &g_bandC0, &g_bandR0);
}

/* THE FOUR GROUND CORNERS OF THE BAND, in screen order: press corner, (pointer col, press
   row), pointer corner, (press col, pointer row). They are the screen rectangle
   ui_band_select tests, unprojected onto the ground, so the walls stand round exactly
   what will be taken in every camera: the N64 one at any turn, the old 45 degree one, and
   the editor's free camera. The cartridge's own box was the world-axis box spanned by the
   two drag corners, which reads as a diamond under the old camera and as a trapezoid wider
   than the tested strip under perspective; see THE CARTRIDGE'S RUBBER BAND above. False
   when any corner has no ground under it (sky under the free camera, or off the DOS page
   under Classic); the caller then draws the flat screen loop for that frame. */
bool band_world_corners(int fbw, int fbh, float wx[4], float wz[4])
{
    const float C[4] = { g_bandC0, g_bandC1, g_bandC1, g_bandC0 };
    const float R[4] = { g_bandR0, g_bandR0, g_bandR1, g_bandR1 };
    for (int i = 0; i < 4; i++) {
        if (i == 0 && g_bandAnchored) {
            /* the anchor itself, not a fresh unprojection of its pixel: a hill that now
               stands in front of it from this side would otherwise steal the corner */
            wx[0] = g_bandEX;
            wz[0] = g_bandEZ;
            continue;
        }
        if (!screen_to_world(C[i], R[i], fbw, fbh, &wx[i], &wz[i])) return false;
    }
    return true;
}

/* THE BAND'S OWN ROUND TRIP, and it exists because of a real bug rather than on
   principle. The band is tested as a screen rectangle and drawn as walls on the ground,
   and those must describe the same rectangle. They stopped doing so the moment
   fullscreen arrived: the unprojection was handed the size the window was ASKED for
   rather than the size it now IS, so the 3D box was computed against a 1280x720 viewport
   that no longer existed and drew nowhere near the pointer. They stopped again whenever
   the camera moved under a held band, which is why the corners are now derived from the
   screen rectangle every frame.

   Projecting the four ground corners back and comparing them with the screen rectangle is
   the whole invariant; --autoplay asserts it mid-drag and the bandrt script verb prints
   it. Returns the worst corner error in pixels, or 0 when nothing is drawn in 3D. */
float band_roundtrip_error(int fbw, int fbh)
{
    if (!g_bandOn || !g_bandWorld) return 0.0f;
    band_track(fbw, fbh);
    float wx[4], wz[4];
    if (!band_world_corners(fbw, fbh, wx, wz)) return 0.0f;
    const float C[4] = { g_bandC0, g_bandC1, g_bandC1, g_bandC0 };
    const float R[4] = { g_bandR0, g_bandR0, g_bandR1, g_bandR1 };
    float e = 0.0f;
    for (int i = 0; i < 4; i++) {
        float c, r;
        world_to_screen(wx[i], terrain_y(wx[i], wz[i]), wz[i], fbw, fbh, &c, &r);
        if (fabsf(c - C[i]) > e) e = fabsf(c - C[i]);
        if (fabsf(r - R[i]) > e) e = fabsf(r - R[i]);
    }
    return e;
}

void band_house_colour(unsigned char* r, unsigned char* g, unsigned char* b,
                              unsigned char* a)
{
    /* GDI gold, Nod red. The cartridge keys this off the scenario name's third
       character; we key it off the player house we already track, which is the same
       answer without re-parsing the name. */
    const bool nod = (g_playerHouse[0] && !strcmp(g_playerHouse, "BadGuy"));
    *r = nod ? 190 : 200;
    *g = nod ?   0 : 165;
    *b = nod ?   0 :  50;
    *a = nod ? 120 : 125;
}

void band_wall(float c0, float r0, float c1, float r1,
                      float ax, float az, float bx, float bz, int fbw, int fbh)
{
    const float len = sqrtf((c1 - c0) * (c1 - c0) + (r1 - r0) * (r1 - r0));
    if (len < 0.5f && fabsf(bx - ax) + fabsf(bz - az) < 1e-4f) return;
    int steps = (int)(len / (float)BAND_CUT_PX) + 1;
    if (steps > BAND_CUTS_MAX) steps = BAND_CUTS_MAX;
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / (float)steps;
        float x, z;
        if (i == 0)          { x = ax; z = az; }
        else if (i == steps) { x = bx; z = bz; }
        else if (!screen_to_world(c0 + (c1 - c0) * t, r0 + (r1 - r0) * t, fbw, fbh, &x, &z)) {
            x = ax + (bx - ax) * t;
            z = az + (bz - az) * t;
        }
        const float y = terrain_y(x, z) + BAND_LIFT;
        glVertex3f(x, y, z);
        glVertex3f(x, y + BAND_WALL_H, z);
    }
    glEnd();
}

void draw_band(int fbw, int fbh)
{
    if (!g_bandOn) return;
    band_track(fbw, fbh);
    float wx[4], wz[4];
    if (!g_bandWorld || !band_world_corners(fbw, fbh, wx, wz)) {
        begin_overlay(fbw, fbh);
        glColor3f(0.35f, 1.0f, 0.45f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(g_bandC0, g_bandR0);
        glVertex2f(g_bandC1, g_bandR0);
        glVertex2f(g_bandC1, g_bandR1);
        glVertex2f(g_bandC0, g_bandR1);
        glEnd();
        end_overlay();
        return;
    }
    unsigned char cr, cg, cb, ca;
    band_house_colour(&cr, &cg, &cb, &ca);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);          /* the ROM clears both cull bits */
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);            /* Z_UPD is clear */
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4ub(cr, cg, cb, ca);
    const float C[4] = { g_bandC0, g_bandC1, g_bandC1, g_bandC0 };
    const float R[4] = { g_bandR0, g_bandR0, g_bandR1, g_bandR1 };
    for (int i = 0; i < 4; i++) {
        const int j = (i + 1) & 3;
        band_wall(C[i], R[i], C[j], R[j], wx[i], wz[i], wx[j], wz[j], fbw, fbh);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor3f(1.0f, 1.0f, 1.0f);
}

int   g_radZoom = 1;
int   g_radOx = 0, g_radOy = 0;
int   g_mmX = 0, g_mmY = 0, g_mmW = 0, g_mmH = 0;
float g_mmScale = 1.0f;
int   g_fbW = 1280, g_fbH = 720;

/* Ask the current LOCAL camera, not a shadow/reflection camera or the whole map.
   The tactical right edge excludes the sidebar. Near-plane crossings stay conservative. */
bool local_viewport_box(const float lo[3],const float hi[3])
{
    float x0=1e30f,y0=1e30f,x1=-1e30f,y1=-1e30f;int front=0,behind=0;
    for(int i=0;i<8;i++) {
        float x,y;
        if(!project_point((i&1)?hi[0]:lo[0],(i&2)?hi[1]:lo[1],(i&4)?hi[2]:lo[2],g_fbW,g_fbH,&x,&y)){behind++;continue;}
        if(!std::isfinite(x)||!std::isfinite(y))return true;
        front++;x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
    }
    if(!front)return false;
    if(behind)return true;
    return x1>=0 && y1>=0 && x0<sb_tactical_right(g_fbW,g_fbH) && y0<g_fbH;
}

/* cursor3d_mod.h's question for Red Alert's NO_SCROLL: can the view go any further toward
   (dx, dz)? The camera's own clamp answers it: the target is moved half a cell that way,
   clamped as every frame clamps it, and put back. Blocked when it could not move along
   any axis the direction has. Nothing else the clamp touches is changed, because the frame
   being drawn was already clamped before the cursor is. */
bool c3d_cam_blocked(float dx, float dz)
{
    const float x0 = g_camX, z0 = g_camZ;
    g_camX = x0 + dx * 0.5f;
    g_camZ = z0 + dz * 0.5f;
    clamp_camera(g_fbW, g_fbH);
    const float mx = (g_camX - x0) * dx, mz = (g_camZ - z0) * dz;
    g_camX = x0; g_camZ = z0;
    return mx < 0.01f && mz < 0.01f;
}

unsigned char g_palLut[32768];
bool g_palLutReady = false;
unsigned char g_palLutSource[768];

void build_pal_lut(const unsigned char* pal8)
{
    if (g_palLutReady && memcmp(g_palLutSource, pal8, sizeof g_palLutSource) == 0) return;
    memcpy(g_palLutSource, pal8, sizeof g_palLutSource);
    for (int i = 0; i < 32768; i++) {
        const int r = ((i >> 10) & 31) * 255 / 31;
        const int g = ((i >> 5) & 31) * 255 / 31;
        const int b = (i & 31) * 255 / 31;
        int best = 1, bestd = 1 << 30;
        /* index 0 is the transparent one and is never a legal radar colour */
        for (int c = 1; c < 256; c++) {
            const int dr = r - pal8[c * 3 + 0];
            const int dg = g - pal8[c * 3 + 1];
            const int db = b - pal8[c * 3 + 2];
            const int d = dr * dr + dg * dg + db * db;
            if (d < bestd) { bestd = d; best = c; }
        }
        g_palLut[i] = (unsigned char)best;
    }
    g_palLutReady = true;
}

/* Cells -> DOS radar pixels. Depends on the MAP only, never on the window, so it is the
   same whether a frame is being drawn or a headless click is being tested. The engine
   picks a zoom that makes the map fit the 72x69 hole and centres it; at one pixel per
   cell this is what the lo-res build did. */
void radar_dos_transform(void)
{
    if (g_mapW <= 0 || g_mapH <= 0) { g_radZoom = 1; g_radOx = g_radOy = 0; return; }
    const int rw = g_sbRa ? 73 : DB_RAD_I_WIDTH;
    const int rh = g_sbRa ? 65 : DB_RAD_I_HEIGHT;
    const int rx = g_sbRa ? 246 : DB_RAD_X + DB_RAD_OFF_X;
    const int ry = g_sbRa ? 14 : DB_RAD_Y + DB_RAD_OFF_Y;
    int zx = rw / g_mapW, zy = rh / g_mapH;
    int z = zx < zy ? zx : zy;
    if (z < 1) z = 1;
    g_radZoom = z;
    g_radOx = rx + (rw - g_mapW * z) / 2;
    g_radOy = ry + (rh - g_mapH * z) / 2;
    if (g_radOx < rx) g_radOx = rx;
    if (g_radOy < ry) g_radOy = ry;
}

void minimap_layout(int fbw, int fbh)
{
    radar_dos_transform();
    sb_layout(fbw, fbh);
    if (g_mapW <= 0 || g_mapH <= 0) { g_mmW = g_mmH = 0; return; }
    if (g_sb.GunPlayers) {
        const GunHudLayout layout = sb_gun_layout(fbw, fbh);
        int ox, oy;
        const float zoom = radar_fit(layout.map_w, layout.map_h, &ox, &oy);
        g_mmX = layout.map_x + ox * layout.scale;
        g_mmY = layout.map_y + oy * layout.scale;
        g_mmW = (int)(g_mapW * zoom) * layout.scale;
        g_mmH = (int)(g_mapH * zoom) * layout.scale;
        g_mmScale = zoom * layout.scale;
        return;
    }

    /* THE 640x480 HUD HAS ITS OWN RADAR RECTANGLE and it is not the DOS one: a 136x120
       surface at a different place, at a different zoom. Computing the click hotspot
       from DOS geometry under the new HUD put click-to-jump in the wrong place and at
       the wrong size, which is a quieter fault than the missing map and would have
       outlived it. */
    if (sb_hud_active()) {
        const int rw=rah_enabled()?156:eh_enabled()?160:H6_RADAR_W,rh=rah_enabled()?151:eh_enabled()?144:H6_RADAR_H;
        int ox, oy;
        const float z = radar_fit(rw, rh, &ox, &oy);
        const float sc = g_h6Scale;
        g_mmX = (int)(g_dbX0 + ((float)(rah_enabled()?30:eh_enabled()?-1:H6_RADAR_X) + (ox > 0 ? ox : 0)) * sc);
        g_mmY = (int)(g_dbY0 + ((float)(rah_enabled()?34:H6_RADAR_Y) + (oy > 0 ? oy : 0)) * sc);
        g_mmScale = z * sc;
        int wc = (int)((float)g_mapW * z), hc = (int)((float)g_mapH * z);
        if (wc > rw) wc = rw;
        if (hc > rh) hc = rh;
        g_mmW = (int)(wc * sc);
        g_mmH = (int)(hc * sc);
        return;
    }

    const int s = sb_scale();
    float c0, r0;
    sb_dos_to_screen(g_radOx, g_radOy, &c0, &r0);
    g_mmX = (int)c0;
    g_mmY = (int)r0;
    g_mmScale = (float)(g_radZoom * s);
    int wcells = g_mapW * g_radZoom, hcells = g_mapH * g_radZoom;
    if (wcells > (g_sbRa ? 73 : DB_RAD_I_WIDTH))  wcells = g_sbRa ? 73 : DB_RAD_I_WIDTH;
    if (hcells > (g_sbRa ? 65 : DB_RAD_I_HEIGHT)) hcells = g_sbRa ? 65 : DB_RAD_I_HEIGHT;
    g_mmW = wcells * s;
    g_mmH = hcells * s;
}

void radar_put(const RadarTarget* t, int x, int y, unsigned char idx)
{
    if (x < t->cx0 || x > t->cx1 || y < t->cy0 || y > t->cy1) return;
    if (t->s8) { db_put_pixel(t->s8, x, y, idx); return; }
    if (!t->rgba || x < 0 || y < 0 || x >= t->w || y >= t->h) return;
    {
        unsigned char* d = t->rgba + ((size_t)y * t->w + x) * 4;
        d[0] = t->pal[idx * 3 + 0];
        d[1] = t->pal[idx * 3 + 1];
        d[2] = t->pal[idx * 3 + 2];
        d[3] = 255;
    }
}

void radar_plot_into(const RadarTarget* t, float z, int ox, int oy)
{
    const int ix0 = t->cx0, iy0 = t->cy0, ix1 = t->cx1, iy1 = t->cy1;
    const int g_radOx = ox, g_radOy = oy;

    /* 1. terrain, one z-by-z block per cell. The 1995 radar plots BLACK for any cell
          the player has not explored (radar.cpp Cell_Color: !IsMapped returns BLACK),
          and the bezel already left the hole black, so unexplored cells are simply
          skipped. DARK cells (mapped, momentarily out of sight) keep their terrain
          colour, exactly like the DOS radar, which never dimmed by visibility.
          --noshroud plots the whole map, matching the tactical view. */
    /* RED ALERT'S ground under Enhanced (ra3d_terrain.h): its own cells, its paintings'
       colours, the same reveal and the same span arithmetic as below */
    if (ra3d_radar_on()) {
        for (int i = 0; i < ra3d_radar_count(); i++) {
            int cx, cy;
            unsigned char rgb[3];
            ra3d_radar_cell(i, &cx, &cy, rgb);
            if (cx < g_mapX || cx >= g_mapX + g_mapW || cy < g_mapY || cy >= g_mapY + g_mapH) continue;
            if (shroud_cell_hidden(cx, cy)) continue;
            const unsigned char idx = pal_index(rgb[0], rgb[1], rgb[2]);
            const int px0 = g_radOx + (int)((float)(cx - g_mapX) * z);
            const int py0 = g_radOy + (int)((float)(cy - g_mapY) * z);
            int px1 = g_radOx + (int)((float)(cx + 1 - g_mapX) * z);
            int py1 = g_radOy + (int)((float)(cy + 1 - g_mapY) * z);
            if (px1 <= px0) px1 = px0 + 1;
            if (py1 <= py0) py1 = py0 + 1;
            for (int yy = py0; yy < py1; yy++)
                for (int xx = px0; xx < px1; xx++)
                    radar_put(t, xx, yy, idx);
        }
    }
    for (size_t i = 0; i < (ra3d_radar_on() ? 0 : g_pack.cell.size()); i++) {
        const PackCell& c = g_pack.cell[i];
        if (c.x < g_mapX || c.x >= g_mapX + g_mapW) continue;
        if (c.y < g_mapY || c.y >= g_mapY + g_mapH) continue;
        /* THROUGH THE REVEAL, not around it. Asking shroud_state_at directly skipped the
           one switch that turns the fog off, so a commander who had surrendered got an
           open battlefield and a minimap still holed by everything they had never
           explored. shroud_cell_hidden is that switch plus the same self-degrading
           answer, which is what the tactical view has always asked. */
        if (shroud_cell_hidden(c.x, c.y))
            continue;
        /* The triple belonging to the set the ground is drawing from, so the radar and
           the battlefield cannot disagree about what colour the theatre is. */
        const int ts = terrain_texset_drawn();
        int r = c.avg[ts][0], g = c.avg[ts][1], b = c.avg[ts][2];
        if (c.holes) { r = 28; g = 51; b = 74; }        /* water reads blue on the radar */
        const unsigned char idx = pal_index(r, g, b);
        /* Each cell paints the pixel span it owns at this scale. At whole zooms this
           is exactly the old z-by-z block; below 1.0 (a 128-tall map downsampled to
           the surface) spans collapse to one pixel and neighbouring cells share it,
           last writer standing -- a nearest-cell downsample with no holes. */
        const int px0 = g_radOx + (int)((float)(c.x - g_mapX) * z);
        const int py0 = g_radOy + (int)((float)(c.y - g_mapY) * z);
        int px1 = g_radOx + (int)((float)(c.x + 1 - g_mapX) * z);
        int py1 = g_radOy + (int)((float)(c.y + 1 - g_mapY) * z);
        if (px1 <= px0) px1 = px0 + 1;
        if (py1 <= py0) py1 = py0 + 1;
        for (int yy = py0; yy < py1; yy++)
            for (int xx = px0; xx < px1; xx++)
                radar_put(t, xx, yy, idx);
    }

    /* 2. tiberium, over the ground and under the blips. The 1995 radar needs no pass of
          its own for this, because its per-cell colour is never an art average:
          CellClass::Cell_Color asks Land_Type(), which answers LAND_TIBERIUM for any
          cell carrying a tiberium overlay, and const.cpp:258 gives that land type radar
          colour 143. Ours does need one. What pass 1 plots is the pack-load average of
          that cell's rectangle of the TERRAIN atlas -- ground art only -- and tiberium
          is a runtime overlay the engine reports separately, on the TIB dump lines that
          fill g_tib and feed draw_tiberium. Without a pass of its own a field never
          reaches the radar at all, however much of the map it covers.
          Palette index 143 verbatim rather than a requantised RGB, for the same reason
          the blips below use the DOS ramp's own entries: it is the entry the engine
          names, and both radar surfaces then resolve the same one.
          It reads against our own ground, which is the comparison that matters here and
          is not the one 1995 makes: pass 1 does not paint LAND_CLEAR's 66, it paints the
          atlas average quantised, and temperate ground lands on index 141 (48,84,44)
          against this cell's (72,120,68). The editor's minimap reached the same green
          independently (edit_mod.h, EDIT_LAND_TIBERIUM 0x3f7a4a); the game radar was the
          only one of the three plotters with no answer for tiberium at all.
          One departure, deliberately: 143 in 1995 is an entry of the CURRENT THEATER
          palette, so a desert radar's tiberium is a desert colour there. Our radar has
          one fixed palette, dossidebar.pack's, so tiberium is this green in every
          theater. Tiberium being one colour everywhere is the better read on a 72x69
          hole and we are keeping it.
          The growth stage is not read, because the 1995 radar does not read it on the
          branch this plot is. Plot_Radar_Pixel (radar.cpp:765-855) only reaches
          Cell_Color at ZoomFactor 1 -- the whole-map plot -- and there the land type is
          the entire answer. Zoomed in it does read the stage, scaling
          otype->Radar_Icon(OverlayData) through FadingGreen, but that branch blits the
          24x24 template art underneath it and ours never does.
          Shrouded exactly like pass 1, and for the same reason -- an unexplored cell is
          black before its land type is ever asked. Not because it closes anything: the
          blip pass below has no shroud test at all (visible(), :8925), so an unexplored
          corner will show a blip with no field beneath it. Pass 1's rule is the one a
          terrain pass should follow, and that is what this is. */
    {
        /* BRIGHT GREEN, AND THAT IS A DEPARTURE FROM 1995 ON PURPOSE.
           The faithful answer is palette index 143, LAND_TIBERIUM, measured (72,120,68).
           It shipped that way and the report back was that it is too dark to pick out:
           against our own ground, which is the atlas average quantised and lands on index
           141 (48,84,44), 143 is barely a shade apart. DB_GREEN is (0,168,0), twice the
           ground's brightness and a saturated hue rather than another grey-green, so a
           field reads at a glance on a 72x69 hole.
           IT MUST NOT BE DB_LTGREEN. That is (84,252,84) and the view brackets below own
           it (radar.cpp:1198-1211); a field painted in it would be the same colour as the
           camera rectangle drawn over it. DB_GREEN is the next entry down the same ramp
           and is already the ramp this radar quantises everything else into. */
        const unsigned char tibcol = DB_GREEN;
        for (size_t i = 0; i < g_tib.size(); i++) {
            const TibCell& tc = g_tib[i];
            if (tc.x < g_mapX || tc.x >= g_mapX + g_mapW) continue;
            if (tc.y < g_mapY || tc.y >= g_mapY + g_mapH) continue;
            if (shroud_state_at(tc.x, tc.y) == SHROUD_HIDDEN)
                continue;
            const int px0 = g_radOx + (int)((float)(tc.x - g_mapX) * z);
            const int py0 = g_radOy + (int)((float)(tc.y - g_mapY) * z);
            int px1 = g_radOx + (int)((float)(tc.x + 1 - g_mapX) * z);
            int py1 = g_radOy + (int)((float)(tc.y + 1 - g_mapY) * z);
            if (px1 <= px0) px1 = px0 + 1;
            if (py1 <= py0) py1 = py0 + 1;
            for (int yy = py0; yy < py1; yy++)
                for (int xx = px0; xx < px1; xx++)
                    radar_put(t, xx, yy, tibcol);
        }
    }

    /* 3. object blips. Buildings fill their footprint; everything else is one cell.
          The colours are the DOS GUI ramp's own house colours, not a requantised RGB:
          GDI yellow, Nod red, neutral light grey, and white for the selection. */
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o)) continue;
        unsigned char col;
        if (is_selected(o))                     col = DB_WHITE;
        else if (o.kind == K_TERRAIN)           col = pal_index(41, 87, 36);
        /* By SIDE, not by owner name: in a skirmish every house is Multi1..Multi6, and
           keying the blip colour on the name turned the whole radar light blue. */
        else if (!strcmp(o.house, "Neutral"))   col = DB_LTGREY;
        /* RED ALERT'S BLIPS ARE EACH HOUSE'S OWN COLOUR, as its radar plots them: the "Bar"
           colour of the owner's remap, which Red Alert takes from column 6 of its row of the
           disc's PALETTE.CPS (init.cpp, ColorRemaps[].Bar). The brain exports that row as
           remap=, so a country, a capture and a multiplayer seat's chosen colour all come
           out right. Without it every Red Alert house fell to the side colours below, which
           are C&C's GDI yellow and Nod red. */
        else if (g_raModule && o.remap >= 0 && o.remap < 8)
            col = pal_index(RA_RADAR_BAR[o.remap][0], RA_RADAR_BAR[o.remap][1], RA_RADAR_BAR[o.remap][2]);
        /* THE PLAYER'S OWN COLOUR IN A SKIRMISH, quantised through the same pal_index the
           terrain goes through so the 8-bit bar and the 640x480 HUD stay one picture. A
           campaign house is not in the table and falls through to the side below, so GDI
           yellow and Nod red are untouched there. */
        else if (livery_of_house(o.house) >= 0)
            col = pal_index(LIVERY_BAND[livery_of_house(o.house)][2][0],
                            LIVERY_BAND[livery_of_house(o.house)][2][1],
                            LIVERY_BAND[livery_of_house(o.house)][2][2]);
        else if (obj_side(o) == 1)              col = DB_RED;
        else if (obj_side(o) == 0)              col = DB_YELLOW;
        else if (obj_side(o) == 2)              col = DB_LTGREY;
        else                                    col = DB_LTBLUE;
        float x0, z0, x1, z1;
        if (o.kind == K_BUILDING) {
            footprint_rect(o, &x0, &z0, &x1, &z1);
        } else {
            x0 = o.wx - 0.5f; x1 = o.wx + 0.5f;
            z0 = o.wz - 0.5f; z1 = o.wz + 0.5f;
        }
        int px0 = g_radOx + (int)((x0 - g_mapX) * z);
        int py0 = g_radOy + (int)((z0 - g_mapY) * z);
        int px1 = g_radOx + (int)((x1 - g_mapX) * z);
        int py1 = g_radOy + (int)((z1 - g_mapY) * z);
        if (px1 <= px0) px1 = px0 + 1;
        if (py1 <= py0) py1 = py0 + 1;
        for (int yy = py0; yy < py1; yy++)
            for (int xx = px0; xx < px1; xx++)
                radar_put(t, xx, yy, col);
    }

    /* 4. the tactical view, as the DOS radar cursor: four LTGREEN corner brackets and
          never a full rectangle (radar.cpp:1198-1211). The four screen corners are
          unprojected onto the ground and the bracket is their bounding box, which is
          the honest reading under both cameras -- CAM_N64's view is a trapezoid, and a
          bounding box says "at least this much is on screen" without inventing a shape
          the 1995 radar never drew. */
    {
        const float sc[4] = { 0.0f, (float)g_fbW, (float)g_fbW, 0.0f };
        const float sr[4] = { 0.0f, 0.0f, (float)g_fbH, (float)g_fbH };
        float wx0 = 1e9f, wx1 = -1e9f, wz0 = 1e9f, wz1 = -1e9f;
        for (int k = 0; k < 4; k++) {
            float wx, wz;
            screen_to_world(sc[k], sr[k], g_fbW, g_fbH, &wx, &wz);
            if (wx < wx0) wx0 = wx;
            if (wx > wx1) wx1 = wx;
            if (wz < wz0) wz0 = wz;
            if (wz > wz1) wz1 = wz;
        }
        int x1 = g_radOx + (int)((wx0 - g_mapX) * z);
        int x2 = g_radOx + (int)((wx1 - g_mapX) * z);
        int y1 = g_radOy + (int)((wz0 - g_mapY) * z);
        int y2 = g_radOy + (int)((wz1 - g_mapY) * z);
        if (x1 < ix0) x1 = ix0;
        if (y1 < iy0) y1 = iy0;
        if (x2 > ix1) x2 = ix1;
        if (y2 > iy1) y2 = iy1;
        if (x2 > x1 && y2 > y1) {
            int bar = (x2 - x1) / 4;
            if (bar > (y2 - y1) / 4) bar = (y2 - y1) / 4;
            if (bar < 2) bar = 2;
            if (bar > 6) bar = 6;
            radar_hline(t, x1, x1 + bar, y1, DB_LTGREEN);
            radar_vline(t, x1, y1, y1 + bar, DB_LTGREEN);
            radar_hline(t, x2 - bar, x2, y1, DB_LTGREEN);
            radar_vline(t, x2, y1, y1 + bar, DB_LTGREEN);
            radar_vline(t, x1, y2 - bar, y2, DB_LTGREEN);
            radar_hline(t, x1, x1 + bar, y2, DB_LTGREEN);
            radar_vline(t, x2, y2 - bar, y2, DB_LTGREEN);
            radar_hline(t, x2 - bar, x2, y2, DB_LTGREEN);
        }
    }

}

/* The DOS bar's radar, into its own 8-bit surface. Handed to the sidebar as
   SbHooks::RadarPlot and called between db_draw_sidebar and the one RGBA conversion. */
void dos_radar_plot(DB_Surface* s, const DB_Pack* p, int active)
{
    if (!active) return;                    /* the bezel already left the hole black */
    build_pal_lut(p->pal8);
    radar_dos_transform();

    RadarTarget t;
    memset(&t, 0, sizeof t);
    t.s8  = s;
    t.pal = p->pal8;
    t.cx0 = g_sbRa ? 246 : DB_RAD_X + DB_RAD_OFF_X;
    t.cy0 = g_sbRa ? 14 : DB_RAD_Y + DB_RAD_OFF_Y;
    t.cx1 = t.cx0 + (g_sbRa ? 73 : DB_RAD_I_WIDTH) - 1;
    t.cy1 = t.cy0 + (g_sbRa ? 65 : DB_RAD_I_HEIGHT) - 1;
    db_clip(s, t.cx0, t.cy0, t.cx1, t.cy1);
    radar_plot_into(&t, (float)g_radZoom, g_radOx, g_radOy);
    db_clip_reset(s);
}

/* THE 640x480 HUD'S RADAR, and until now there was not one: h6_fill_state left
   radar_rgba NULL, so hud640_draw_bar took its "no map" branch and stamped the faction
   emblem over the bezel for ever. the project owner: "Minimap is not working at all on the New Hud."
   The emblem is still what a radar-less base shows; it is just no longer what a working
   radar shows too.

   Its own zoom and its own centring, because the surface is 136x120 against the DOS
   bar's own box. hud640_radar_zoom is the cartridge-side answer for the first and was
   written for this and never called; the centring is the same "never stretch, always
   centre" rule the sidebar handoff sets out. */
void h6_radar_plot(unsigned char* rgba, int w, int h, const DB_Pack* p, int active)
{
    if (!rgba || !p || !active) return;
    if(w<=0||h<=0||w>160||h>160)return;   /* the buffer is that size or nothing */
    memset(rgba, 0, (size_t)w*h * 4);
    if (g_mapW <= 0 || g_mapH <= 0) return;
    build_pal_lut(p->pal8);

    /* Fractional when it must be: a 128-tall map does not fit the 136x120 surface at
       even 1 px/cell, and the old integer floor silently cropped its bottom rows. */
    int ox, oy;
    const float z = radar_fit(w, h, &ox, &oy);

    RadarTarget t;
    memset(&t, 0, sizeof t);
    t.rgba = rgba;
    t.pal  = p->pal8;
    t.w = w; t.h = h;
    t.cx0 = 0; t.cy0 = 0; t.cx1 = w - 1; t.cy1 = h - 1;
    radar_plot_into(&t, z, ox > 0 ? ox : 0, oy > 0 ? oy : 0);
}

void begin_overlay(int fbw, int fbh)
{
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, (double)fbw, (double)fbh, 0.0, -1.0, 1.0);   /* y down, pixel space */
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
}

float EDGE_SPEED = 800.0f;
float KEY_SPEED  = 900.0f;
float PUSH_SPEED = PUSH_SPEED_BASE;
float g_grabGain = 1.0f;
bool g_rbPush = false;

void end_overlay(void)
{
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

GLuint g_ehPowerGlyph=0;
float g_ehPowerGlyphAt[2]={-1,-1};
int g_ehPowerGlyphDrawn=-1;

void eh_draw_power_feedback(int fbw,int fbh){
    if(!eh_enabled())return;
    const H6_Asset *icon=eh_power_icon();if(!icon)return;
    bool needed=g_sbPowerOn;for(size_t i=0;i<g_objects.size()&&!needed;i++)needed=g_objects[i].poweroff!=0;
    if(!needed)return;
    h6_upload(&g_ehPowerGlyph,icon->rgba,icon->w,icon->h);
    begin_overlay(fbw,fbh);glEnable(GL_TEXTURE_2D);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    for(size_t i=0;i<g_objects.size();i++){
        const SimObject& o=g_objects[i];if(!o.poweroff||o.kind!=K_BUILDING||!is_players(o)||o.str<=0||!visible(o))continue;
        ScreenPoly bounds=object_screen_poly(o,fbw,fbh,false);if(!bounds.ok)continue;
        float x=(bounds.c0+bounds.c1)*.5f,y=bounds.r0-12;
        if(x<0||y<0||x>=fbw||y>=fbh)continue;
        glColor4f(.05f,.04f,.01f,.85f);h6_tex_quad(g_ehPowerGlyph,icon->w,icon->h,x-11,y-11,x+12,y+12);
        glColor4f(1,.65f,.14f,1);h6_tex_quad(g_ehPowerGlyph,icon->w,icon->h,x-9,y-9,x+10,y+10);
    }
    glDisable(GL_TEXTURE_2D);glColor4f(1,1,1,1);end_overlay();
}

/* THE POINTER ITSELF, on the glass: below the seam, with the HUD's other screen-space
   marks, rather than in the world pass with the markers above. Drawn in the world pass it
   went through the post chain like a surface of the map, whose occlusion and grade took a
   glyph over a building down to a dark smudge (a Red Alert refinery's crevices left its
   body at about a quarter of its brightness). A pointer is not part of the scene. */
void eh_draw_power_pointer(int fbw,int fbh){
    if(!eh_power_glyph_is_pointer()||g_mouseScrC<0||sb_over_panel(g_mouseScrC,g_mouseScrR,fbw,fbh))return;
    const H6_Asset *icon=eh_power_icon();
    h6_upload(&g_ehPowerGlyph,icon->rgba,icon->w,icon->h);
    begin_overlay(fbw,fbh);glEnable(GL_TEXTURE_2D);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1,.78f,.3f,1);float x=floorf(g_mouseScrC),y=floorf(g_mouseScrR);
    h6_tex_quad(g_ehPowerGlyph,icon->w,icon->h,x,y,x+19,y+19);
    g_ehPowerGlyphAt[0]=x;g_ehPowerGlyphAt[1]=y;g_ehPowerGlyphDrawn=g_engineFrame;
    glDisable(GL_TEXTURE_2D);glColor4f(1,1,1,1);end_overlay();
}

float g_fcSaveX = 0.0f, g_fcSaveZ = 0.0f, g_fcSaveDist = 0.0f;

void freecam_set(bool on)
{
    if (on == g_freeCam) return;
    if (on) {
        if (g_editOn || g_camMode != CAM_N64) return;
        g_fcSaveX = g_camX; g_fcSaveZ = g_camZ; g_fcSaveDist = g_dist;
        g_freeCam = true;
        edit_cam_begin();
    } else {
        g_freeCam = false;
        if (g_camLook) { g_camLook = false; SDL_SetRelativeMouseMode(SDL_FALSE); }
        edit_cam_release();
        g_camX = g_fcSaveX; g_camZ = g_fcSaveZ; g_dist = g_fcSaveDist;
    }
    fprintf(stderr, "FREECAM|%s\n", g_freeCam ? "on" : "off");
}

int enh_w_inzone(const char* house, const short* cells, int rule)
{
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (house[0] && strcasecmp(o.house, house)) continue;
        const int cx = o.cx, cy = o.cy;
        if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
        /* The zone table's stride is the world grid's. g_enhCell (enhanced_mod.h)
           is sized at the C3D_MAP_MAX ceiling and keyed by the INI's own flat cell
           number, which equals y*g_gridW+x for both strides this project ships
           (64 legacy, 128 Version=1). */
        if (cells[cy * g_gridW + cx] == (short)rule) n++;
    }
    return n;
}

void enh_seed_fired(void)
{
    g_enhFiredAtStart.clear();
    if (!BrainTriggerInfo) return;
    for (size_t i = 0; i < g_enh.size(); i++)
        for (int c = 0; c < g_enh[i].nclause; c++) {
            const EnhClause& cl = g_enh[i].clause[c];
            if (cl.kind != ENH_FIRED || !cl.name[0]) continue;
            g_enhFiredAtStart[std::string(cl.name)] =
                BrainTriggerInfo(cl.name, 0, 0, 0, 0);
        }
}

int  g_enhTick0 = -1;
bool g_enhWarned = false;

void enh_service(int frame)
{
    if (g_enh.empty()) return;
    if (g_editOn) return;              /* the editor is not a running mission */
    if (!BrainSpringTrigger) {
        if (!g_enhWarned) {
            g_enhWarned = true;
            fprintf(stderr, "enhanced: this brain cannot fire carriers, so %d Enhanced "
                            "rule%s will not run. The rest of the mission is unaffected.\n",
                    (int)g_enh.size(), g_enh.size() == 1 ? "" : "s");
        }
        return;
    }
    if (g_enhTick0 < 0) { g_enhTick0 = frame; enh_seed_fired(); }
    EnhWorld w;
    w.tick      = frame - g_enhTick0;
    w.credits   = enh_w_credits;
    w.units     = enh_w_units;
    w.buildings = enh_w_buildings;
    w.typecount = enh_w_typecount;
    w.inzone    = enh_w_inzone;
    w.fired     = enh_w_fired;
    w.spring    = enh_w_spring;
    enh_tick(w);
}

/* ---------------------------------------------------------------------------------- *
 *  THE CM COMBINER SELF-TEST.
 *
 *  draw_terrain claims its two texture-env stages compute the cartridge's own
 *  ground combiner. That claim is worth exactly nothing until a real pixel comes
 *  back out of the framebuffer and matches the console's arithmetic, so this draws
 *  known texels through the identical env chain, reads them back with glReadPixels
 *  and compares against
 *
 *      out = clamp8( ((T - tint) * lit + 0x80) >> 8 )
 *
 *  the RDP's own expression (ROM 0x19A5AC). Every case is a pixel, not an exit code.
 *
 *  The one expected difference is the multiplier: the RDP divides by 256 with a
 *  +0x80 round, GL divides by 255. That is at most a one-level gap and the test
 *  reports the residual explicitly rather than widening a tolerance and calling it
 *  a pass -- if it ever exceeds one level, the wiring is wrong, not the rounding. */
int cm_combine_selftest(int fbw, int fbh)
{
    (void)fbh;
    static const unsigned char TEX[]  = { 0, 32, 96, 160, 208, 255 };
    static const unsigned char TINT[] = { 0, 1, 8, 20, 33, 48 };
    static const unsigned char LIT[]  = { 0, 64, 160, 200, 255 };
    const int PX = 8;                      /* a small solid quad per case */
    int cases = 0, bad = 0, worst = 0, exact = 0, brighter = 0, darker = 0;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    begin_overlay(fbw, fbh);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    /* The IDENTICAL env chain draw_terrain sets. Copied by hand would prove nothing;
       if these two ever drift apart the test stops testing the shipped path, so the
       comment is the contract: keep them the same. */
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_SUBTRACT);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE1);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);

    printf("CMCOMBINE-BEGIN cases=%d\n",
           (int)(sizeof TEX * sizeof TINT * sizeof LIT));
    for (size_t ti = 0; ti < sizeof TEX; ti++) {
        /* One 2x2 texture per texel value; the same value in all three channels so
           each case tests all three lanes at once. */
        unsigned char px[2 * 2 * 4];
        for (int k = 0; k < 4; k++) {
            px[k * 4 + 0] = px[k * 4 + 1] = px[k * 4 + 2] = TEX[ti];
            px[k * 4 + 3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, px);
        for (size_t ci = 0; ci < sizeof TINT; ci++)
            for (size_t li = 0; li < sizeof LIT; li++) {
                const float k = 1.0f / 255.0f;
                glColor4f(TINT[ci] * k, TINT[ci] * k, TINT[ci] * k, LIT[li] * k);
                glBegin(GL_QUADS);
                glTexCoord2f(0.5f, 0.5f); glVertex2f(0.0f,        0.0f);
                glTexCoord2f(0.5f, 0.5f); glVertex2f((float)PX,   0.0f);
                glTexCoord2f(0.5f, 0.5f); glVertex2f((float)PX,   (float)PX);
                glTexCoord2f(0.5f, 0.5f); glVertex2f(0.0f,        (float)PX);
                glEnd();
                glFinish();
                unsigned char got[3] = { 0, 0, 0 };
                /* begin_overlay's projection is y-down, so the quad drawn at
                   (0,0)..(PX,PX) lands at the TOP of the window; glReadPixels is
                   y-up, hence fbh - PX/2. */
                glReadPixels(PX / 2, fbh - PX / 2, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, got);
                int d = ((int)TEX[ti] - (int)TINT[ci]) * (int)LIT[li];
                d = (d + 0x80) >> 8;
                if (d < 0) d = 0; else if (d > 255) d = 255;
                const int err = (int)got[0] - d;
                const int aerr = err < 0 ? -err : err;
                if (aerr > worst) worst = aerr;
                if (err == 0) exact++; else if (err > 0) brighter++; else darker++;
                if (aerr > 1 || got[0] != got[1] || got[1] != got[2]) {
                    printf("CMCASE|T=%u tint=%u lit=%u|console=%d|gl=%u,%u,%u|FAIL\n",
                           TEX[ti], TINT[ci], LIT[li], d, got[0], got[1], got[2]);
                    bad++;
                }
                cases++;
            }
    }
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    end_overlay();
    glDeleteTextures(1, &tex);

    printf("CMCOMBINE-END cases=%d failures=%d exact=%d gl_brighter_by_1=%d "
           "gl_darker_by_1=%d worst_residual=%d "
           "(the 255-vs-256 divide costs at most 1 level and can only make GL the "
           "BRIGHTER of the two; anything else is wiring)|%s\n",
           cases, bad, exact, brighter, darker, worst,
           (bad || darker) ? "FAIL" : "PASS");
    if (darker) bad += darker;
    return bad;
}

void game_set_n64_unavailable(int unavailable)
{
    dopt_set_n64_unavailable(&g_optState, unavailable);
    /* The frontend calls this before the first mission, when g_raModule has not
       been set by game_boot yet. Its menu Visuals dialog shares the pause skin. */
    g_optRedAlert = unavailable != 0;
}

bool g_optSeeded = false;
const double SPEED_HZ_TABLE[DOPT_MAX_SPEED] = {
    7.5, 10.0, 12.5, 15.0, 18.0, 27.0, 36.0
};

int game_speed_setting(void)
{
    /* THE TICK RATE IS A PROPERTY OF THE MATCH, not of this machine's slider: the host's
       setting travels in the handshake and both peers run it, because under lockstep a
       faster peer only spends its life waiting at the barrier and a slower one holds
       everybody up. Phase 1's last item, landed here because this is where the agreed
       value first exists. */
    if (nm_active()) return g_netSpeed;
    /* A RALLY KEEPS THE RATE IT WAS ARMED AT: the race works out every speed and timer
       from it once, before the scenario loads (rally_mod.h, rly_arm). */
    if (g_rlySpeed >= 0) return g_rlySpeed;
    if (!g_optSeeded) {
        DOPT_Settings d;
        dopt_settings_init(&d);              /* the shipped block, not a second copy */
        return d.speed;
    }
    int sp = g_optState.set.speed;
    if (sp < 0) sp = 0;
    if (sp >= DOPT_MAX_SPEED) sp = DOPT_MAX_SPEED - 1;
    return sp;
}

void opt_apply_settings(void* user, const DOPT_Settings* set)
{
    (void)user;
    if (g_au) {
        /* options.cpp:271-277 Set_Score_Volume / Set_Sound_Volume take 0..255 and the
           gauges run to 239 (255 minus the 16 pixel thumb), so the top of the slider
           has to mean full volume rather than 94 percent of it. */
        cnc_audio_set_music_volume(g_au, set->music * 255 / DOPT_VOL_TOP);
        cnc_audio_set_sound_volume(g_au, set->sound * 255 / DOPT_VOL_TOP);
        mixer_bus_gain(cnc_audio_mixer(g_au), MIX_BUS_AMBIENCE,
                       set->ambience * MIX_UNITY / DOPT_VOL_TOP, 50);
        /* The speech row is ours: the 1995 engine mixed EVA at the effects volume. */
        mixer_bus_gain(cnc_audio_mixer(g_au), MIX_BUS_SPEECH,
                       set->speech * MIX_UNITY / DOPT_VOL_TOP, 0);
    }
    /* OptionsClass::Set_Scroll_Rate, options.cpp:283: 0 is slowest, and index 3 is the
       speed the camera had before this slider existed. The first seven steps are the 1995
       slider's; the three above them are faster than it ever went.

       THREE SPEEDS, ONE PER GESTURE. scrollrate drives the screen edges and the arrow
       keys, scrollpush the right-button push and scrollgrab the middle-button drag. They
       used to share the one slider (the drag had no speed at all), and each default is
       the speed it had then, so a player who never touches them sees no change. */
    {
        static const float rate[DOPT_MAX_SCROLL_EXT] =
            { 0.30f, 0.50f, 0.75f, 1.00f, 1.35f, 1.80f, 2.40f, 3.20f, 4.20f, 5.50f };
        const int i = opt_scroll_index(set->scrollrate);
        EDGE_SPEED = 800.0f * rate[i];
        KEY_SPEED  = 900.0f * rate[i];
        PUSH_SPEED = PUSH_SPEED_BASE * rate[opt_scroll_index(set->scrollpush)];
        /* THE DRAG'S OWN TABLE, because its default is not a speed but the exact grab,
           where the ground under the pointer stays under it: 1.00 at index 3. Below it
           the map follows the hand more slowly, above it faster. A ground offset rather
           than a pixel rate, see cam_drag_to. */
        static const float grab[DOPT_MAX_SCROLL_EXT] =
            { 0.50f, 0.65f, 0.80f, 1.00f, 1.25f, 1.50f, 2.00f, 2.50f, 3.00f, 4.00f };
        g_grabGain = grab[opt_scroll_index(set->scrollgrab)];
    }
}

char g_optCfgPath[512] = "";
DOPT_Settings g_optOnDisk;
bool g_optHaveBaseline = false;

int opt_controls_save(const char* path)
{
    FILE* f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# OpenCNC3D game controls -- the pause menu's Game Controls page.\n"
               "#\n"
               "# Written when the player moves one of these and closes the dialog.\n"
               "# speed is 0..%d and scroll 0..%d, slowest to fastest. scroll is the\n"
               "# screen edges and the arrow keys, scrollpush the right-button push and\n"
               "# scrollgrab the middle-button drag, each 0..%d with 3 the default.\n"
               "# The volumes run 0..%d, because the 1995 gauges top out at 255 minus\n"
               "# the 16 pixel slider thumb. Delete this file to go back to the shipped\n"
               "# defaults.\n"
               "#\n",
            DOPT_MAX_SPEED - 1, DOPT_MAX_SCROLL_EXT - 1, DOPT_MAX_SCROLL_EXT - 1,
            DOPT_VOL_TOP);
    fprintf(f, "speed   %d\n", g_optState.set.speed);
    fprintf(f, "scroll  %d\n", g_optState.set.scrollrate);
    fprintf(f, "scrollpush %d\n", g_optState.set.scrollpush);
    fprintf(f, "scrollgrab %d\n", g_optState.set.scrollgrab);
    fprintf(f, "music   %d\n", g_optState.set.music);
    fprintf(f, "sound   %d\n", g_optState.set.sound);
    fprintf(f, "speech  %d\n", g_optState.set.speech);
    fprintf(f, "ambience %d\n", g_optState.set.ambience);
    /* the language Settings chose (lang_mod.h): en, or a pack's code */
    fprintf(f, "language %s\n", g_langCode);
    fclose(f);
    return 1;
}

/* Unknown keys are REPORTED rather than passed over in silence, for the reason fx_load
   gives: a file written by an older build and quietly half-applied is the same trap as a
   test that passes because nothing objected. Every value is clamped on the way in,
   because this file is hand-editable and an out-of-range speed indexes SPEED_HZ.
   Returns 0 when there is no file, which is the ordinary first run and not an error. */
int opt_controls_load(const char* path, DOPT_Settings* s)
{
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char* h = strchr(line, '#'); if (h) *h = 0;
        char key[64]; int val = 0;
        char word[16];
        if (sscanf(line, "%63s %15s", key, word) == 2 && !strcmp(key, "language")) {
            snprintf(g_langCode, sizeof g_langCode, "%s", word);
            continue;
        }
        if (sscanf(line, "%63s %d", key, &val) != 2) continue;
        if      (!strcmp(key, "speed"))  s->speed      = opt_clampi(val, 0, DOPT_MAX_SPEED - 1);
        else if (!strcmp(key, "scroll")) s->scrollrate = opt_clampi(val, 0, DOPT_MAX_SCROLL_EXT - 1);
        else if (!strcmp(key, "scrollpush")) s->scrollpush = opt_clampi(val, 0, DOPT_MAX_SCROLL_EXT - 1);
        else if (!strcmp(key, "scrollgrab")) s->scrollgrab = opt_clampi(val, 0, DOPT_MAX_SCROLL_EXT - 1);
        else if (!strcmp(key, "music"))  s->music      = opt_clampi(val, 0, DOPT_VOL_TOP);
        else if (!strcmp(key, "sound"))  s->sound      = opt_clampi(val, 0, DOPT_VOL_TOP);
        else if (!strcmp(key, "ambience")) s->ambience = opt_clampi(val, 0, DOPT_VOL_TOP);
        else if (!strcmp(key, "speech")) s->speech     = opt_clampi(val, 0, DOPT_VOL_TOP);
        else fprintf(stderr, "controls: %s carries a key this build does not know (%s); "
                             "it was ignored\n", path, key);
    }
    fclose(f);
    return 1;
}

void opt_controls_restore(const char* path, bool remember)
{
    if (!path || !*path) { g_optCfgPath[0] = 0; return; }
    /* A bare background launch still reads the player's controls. Keep its load
       path separate from write permission: the empty save path makes every later
       pause-dialog sync read-only, including when no file existed on this launch. */
    char loadPath[sizeof g_optCfgPath];
    snprintf(loadPath, sizeof loadPath, "%s", path);
    const bool readOnly = !remember;
    if (readOnly) g_optCfgPath[0] = 0;
    else snprintf(g_optCfgPath, sizeof g_optCfgPath, "%s", loadPath);

    DOPT_Settings s;
    dopt_settings_init(&s);
    if (!opt_controls_load(loadPath, &s)) {
        /* NOTHING IS SEEDED HERE ON A FIRST RUN, deliberately. Pushing the compiled
           defaults in now would set g_optSeeded, which stands opt_show's own seeding
           down, and that seeding is what makes --musicvol and --soundvol mean anything
           on the sliders. So the block is left exactly as it was and the baseline is
           taken later, when the dialog has shown the player what it has. */
        if (readOnly)
            fprintf(stderr, "controls: no %s yet; the shipped defaults; this read-only "
                            "background run will not create one\n", loadPath);
        else
            fprintf(stderr, "controls: no %s yet; the shipped defaults, and the first change "
                            "the player makes will write one\n", loadPath);
        return;
    }
    g_optState.set = s;
    g_optOnDisk    = s;
    g_optHaveBaseline = true;
    /* AND THE SPEED IS LIVE FROM THE FIRST TICK. game_speed_setting reports the 1995
       default until this flag is set, which is the right answer for a block that is still
       zero and the wrong one for a block just read off the disc. Setting it here is also
       what stops opt_show putting the compiled defaults back over the player's own file
       the first time ESC is pressed. */
    g_optSeeded = true;
    /* Push it at the mixer and the camera NOW rather than when the pause menu is first
       opened. These are the settings for the whole session, and somebody who turned the
       music down last time should not have to open a dialog to get that back. dopt_bind
       fires the same call again on open, harmlessly, with the same values. */
    opt_apply_settings(NULL, &g_optState.set);
    fprintf(stderr, "controls: restored from %s (speed %d, scroll %d, scrollpush %d,"
                    " scrollgrab %d, music %d, sound %d, speech %d)\n", loadPath, s.speed,
            s.scrollrate, s.scrollpush, s.scrollgrab, s.music, s.sound, s.speech);
}

/* Explicit remembering remains an opt-in even for automated/background callers.
   The shell's automatic background restore uses the separate read-only entry. */
void game_controls_remember(const char* path)
{
    opt_controls_restore(path, true);
}

void game_controls_load_readonly(const char* path)
{
    opt_controls_restore(path, false);
}

/* THE WRITE, and it happens on the way OUT of the dialog rather than on every slider
   move. Eight places clear g_optOpen and a drag calls apply on every pixel of travel, so
   hooking either would mean eight hooks or sixty files a second. One check per frame,
   short-circuited by the memcmp on every frame where nothing moved, answers the same
   question in one place. */
void opt_controls_sync(void)
{
    if (!g_optCfgPath[0]) return;      /* remembering is off: every automated run */
    if (!g_optHaveBaseline) return;    /* nothing has been shown yet, so nothing moved */
    if (g_optOpen) return;             /* still on the glass; the player is not done */
    if (memcmp(&g_optOnDisk, &g_optState.set, sizeof g_optOnDisk) == 0) return;
    if (!opt_controls_save(g_optCfgPath))
        fprintf(stderr, "controls: cannot write %s, so this session's settings will not "
                        "be remembered\n", g_optCfgPath);
    /* Taken as done either way. A folder that cannot be written to will not become
       writable during the mission, and the alternative is that line once a frame for the
       rest of the run, burying everything else in the log. */
    g_optOnDisk = g_optState.set;
}
