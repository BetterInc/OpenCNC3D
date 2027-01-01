/* eyes_orders.cpp -- clicks and orders.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_shroudFetchedFrame = -2;
int g_shX, g_shY, g_shW, g_shH;
bool g_shroudOk = false;

bool cell_is_visible(int cx, int cy)
{
    if (!BrainGetState) return true;         /* no state export: claim nothing */
    if (g_shroudFetchedFrame != g_engineFrame) {
        g_shroudFetchedFrame = g_engineFrame;
        g_shroudOk = false;
        g_shX = g_mapX; g_shY = g_mapY; g_shW = g_mapW; g_shH = g_mapH;
        if (g_shX > 0) { g_shX--; g_shW++; }
        if (g_shW < MAP_MAX_CELL_WIDTH) g_shW++;
        if (g_shY > 0) { g_shY--; g_shH++; }
        if (g_shH < MAP_MAX_CELL_HEIGHT) g_shH++;
        const size_t need = sizeof(CNCShroudStruct) +
                            (size_t)g_shW * g_shH * sizeof(CNCShroudEntryStruct) + 4096;
        if (g_gateShroudBuf.size() < need) g_gateShroudBuf.resize(need);
        if (BrainGetState(GAME_STATE_SHROUD, 0, &g_gateShroudBuf[0],
                          (unsigned)g_gateShroudBuf.size())) {
            const CNCShroudStruct* sh = (const CNCShroudStruct*)&g_gateShroudBuf[0];
            if (sh->Count == g_shW * g_shH) {
                g_shroudOk = true;          /* the expanded rect in today's source */
            } else if (sh->Count == g_mapW * g_mapH) {
                /* MEASURED: the dylib actually running fills the RAW map rect (e.g.
                   700 = 28x25 on SCG01EB), not the +1-border rect in the current
                   dllinterface.cpp source. Count identifies the layout, so take it
                   as the evidence it is rather than trusting the source text. */
                g_shX = g_mapX; g_shY = g_mapY; g_shW = g_mapW; g_shH = g_mapH;
                g_shroudOk = true;
            } else {
                /* A count matching neither layout means the grid assumption broke;
                   say so once per tick rather than guessing. */
                printf("SHROUD|count=%d matches neither %dx%d nor %dx%d - IGNORING\n",
                       sh->Count, g_shW, g_shH, g_mapW, g_mapH);
            }
        }
    }
    if (!g_shroudOk) return true;
    if (cx < g_shX || cx >= g_shX + g_shW || cy < g_shY || cy >= g_shY + g_shH)
        return false;                        /* off the shroud grid = unexplored */
    const CNCShroudStruct* sh = (const CNCShroudStruct*)&g_gateShroudBuf[0];
    return sh->Entries[(cy - g_shY) * g_shW + (cx - g_shX)].IsVisible;
}

bool g_amArmed = false;

void am_toggle(void)
{
    if (!g_amArmed && g_selCount == 0) {
        /* Arming with nothing selected would leave the pointer promising an order that
           has no subject, so say why instead of arming. */
        printf("AMOVE|armed=0|nothing selected|selection=0\n");
        fflush(stdout);
        return;
    }
    am_set(!g_amArmed, g_amArmed ? "disarmed" : "armed");
}

int g_amqLastFrame = -1;
int g_amqHush = 0;

/* A NEW ORDER GIVEN WITHOUT SHIFT REPLACES THE QUEUE, which is the rule everywhere this
   gesture exists and the only safe one: without it a plain click would look obeyed and
   then be overridden seconds later by something the player had forgotten queueing. Only
   the SELECTED units lose theirs; a unit that is not being ordered keeps its own. */
void amq_reset_selection(const char* why)
{
    int dropped = 0;
    for (size_t i = 0; i < g_selected.size(); i++) {
        std::map<int, QUnit>::iterator it = g_orderQ.find(g_selected[i]);
        if (it == g_orderQ.end()) continue;
        dropped += (int)it->second.pending.size();
        g_orderQ.erase(it);
    }
    if (dropped) {
        printf("QUEUE|replace|%s|dropped=%d|remaining=%d\n", why, dropped, amq_total());
        fflush(stdout);
    }
}

/* APPEND ONE ORDER TO EVERY SELECTED UNIT'S QUEUE. The selection is the engine's, mirrored
   in g_selected, so the units that get it are exactly the ones wearing brackets. A
   structure is skipped: it goes nowhere and takes no order a cell can carry. */
void amq_push(unsigned char kind, int cx, int cy, int tkey, const char* why)
{
    if (!amq_queue_on()) return;
    int n = 0, full = 0;
    for (size_t i = 0; i < g_selected.size(); i++) {
        const int key = g_selected[i];
        if (key / 100000 == (int)K_BUILDING) continue;
        QUnit& u = g_orderQ[key];
        if ((int)u.pending.size() >= AMQ_MAX) { full++; continue; }
        QOrder q;
        q.cx = cx; q.cy = cy; q.tkey = tkey; q.kind = kind;
        const SimObject* o = amq_find(key);
        q.speak = u.pending.empty() && o && o->nav < 0 && o->tar < 0;
        u.pending.push_back(q);
        /* The order this one is queued BEHIND was given at or about now, so the settle
           window starts here rather than at some frame nobody recorded. */
        u.issued = g_engineFrame;
        n++;
    }
    printf("QUEUE|push|%s|kind=%d|cell=%d,%d|target=%d|units=%d|full=%d|pending=%d\n",
           why, (int)kind, cx, cy, tkey, n, full, amq_total());
    fflush(stdout);
}

/* HAND ONE ORDER TO ONE GROUP OF UNITS. There is no per-object order export:
   INPUT_REQUEST_COMMAND_AT_POSITION runs DisplayClass::TacticalClass::Command_Object over
   CurrentObject (dllinterface.cpp:3768-3785). So the only way to order a subset is to BE
   that subset for the length of the call and then put the selection back. That is exactly
   what a player does by hand, which is why it cannot desynchronise anything, and the
   restore is exact: the same sel_keys through the same door.
   THE COST, said out loud rather than hidden. CNC_Clear_Object_Selection resets AllowVoice
   (dllinterface.cpp:787-828), so a dispatch that has to SWAP the selection costs a
   selection acknowledgement on the way in, the order's own, and another on the way back.
   When the dispatch set IS the current selection -- the ordinary case, because the player
   queued the orders for that group and left it selected -- nothing is swapped and the only
   line spoken is the order's own, exactly as if the click had been made by hand.
   With quiet_queue on none of this is heard, except the answer to a route's first order.
   THE SHIFT BIT IS DELIBERATELY NOT SET. techno.cpp:2756 makes shift mean force-move onto
   an occupied cell, and a queued order must behave exactly like the same order given
   unqueued. Only ctrl and alt are passed, and only when the order itself asks for them. */
bool amq_issue(const std::vector<int>& keys, const QOrder& q, int cx, int cy)
{
    if (!BrainInput || !BrainSelect || !BrainClearSel || keys.empty()) return false;
    int px, py;
    if (!engine_pixels_for_cell(cx, cy, &px, &py)) return false;

    bool same = (g_selected.size() == keys.size());
    for (size_t i = 0; same && i < keys.size(); i++) {
        bool found = false;
        for (size_t j = 0; !found && j < g_selected.size(); j++)
            found = (g_selected[j] == keys[i]);
        same = found;
    }
    const std::vector<int> saved = g_selected;
    const int hush = g_fx.quiet_queue ? 1 : 0;
    g_amqHush += hush;
    if (!same) {
        BrainClearSel(0);
        for (size_t i = 0; i < keys.size(); i++)
            BrainSelect(0, dll_type_of((ObjKind)(keys[i] / 100000)), keys[i] % 100000);
    }
    const unsigned char flags =
        (unsigned char)((q.kind == AMQ_FORCEFIRE) ? 1 : (q.kind == AMQ_ATTACKMOVE) ? 3 : 0);
    BrainInput(INPUT_REQUEST_SPECIAL_KEYS, flags, 0, 0, 0, 0, 0);
    if (q.speak) g_amqHush -= hush;
    BrainInput(INPUT_REQUEST_COMMAND_AT_POSITION, 0, 0, px, py, 0, 0);
    if (q.speak) g_amqHush += hush;
    BrainInput(INPUT_REQUEST_SPECIAL_KEYS, 0, 0, 0, 0, 0, 0);
    if (!same) {
        BrainClearSel(0);
        for (size_t i = 0; i < saved.size(); i++)
            BrainSelect(0, dll_type_of((ObjKind)(saved[i] / 100000)), saved[i] % 100000);
    }
    g_amqHush -= hush;
    sync_selection_from_brain();
    if (g_orderMarksOn)
        add_order_mark(cx, cy, (q.kind == AMQ_CONTEXT) ? 0 : 1);
    return true;
}

/* Every unit's queue state, for a script to assert against. The per-unit rows cover what
   is queued; the sel rows cover what the SELECTION is doing whether it has a queue or not,
   which is what proves a unit reached the second destination on its own. */
void amq_dump(void)
{
    printf("QDUMP|units=%d|pending=%d|armed=%d|enhanced=%d\n",
           (int)g_orderQ.size(), amq_total(), g_amArmed ? 1 : 0, amq_queue_on() ? 1 : 0);
    for (std::map<int, QUnit>::const_iterator it = g_orderQ.begin();
         it != g_orderQ.end(); ++it) {
        const SimObject* o = amq_find(it->first);
        const QUnit& u = it->second;
        const QOrder* h = u.pending.empty() ? NULL : &u.pending[0];
        printf("QDUMP|q|%s|id=%d|cell=%d,%d|mission=%s|nav=%d|tar=%d|pending=%d"
               "|head=%d,%d,%d\n",
               o ? o->type : "GONE", it->first % 100000,
               o ? o->cx : -1, o ? o->cy : -1, o ? o->mission : "-",
               o ? o->nav : -1, o ? o->tar : -1, (int)u.pending.size(),
               h ? (int)h->kind : -1, h ? h->cx : -1, h ? h->cy : -1);
    }
    for (size_t i = 0; i < g_selected.size(); i++) {
        const SimObject* o = amq_find(g_selected[i]);
        if (o == NULL) continue;
        printf("QDUMP|sel|%s|id=%d|cell=%d,%d|mission=%s|nav=%d|tar=%d|pending=%d\n",
               o->type, o->id, o->cx, o->cy, o->mission, o->nav, o->tar,
               amq_pending(g_selected[i]));
    }
    fflush(stdout);
}

void amq_service(int frame)
{
    /* A NEW WORLD RESTARTS THE FRAME COUNTER, and heap ids start again with it, so a queue
       that survived would hand the next mission's units the last one's orders. */
    if (frame < g_amqLastFrame) amq_clear("the world restarted");
    g_amqLastFrame = frame;
    if (g_orderQ.empty()) return;
    if (!BrainInput || !BrainSelect || !BrainClearSel) return;
    /* The pointer is in another mode and a selection swap would be visible in it. */
    if (sb_placing() || sb_super_armed()) return;

    /* Sweep the dead, and run the idle clock on everything still here. */
    std::vector<int> dead;
    for (std::map<int, QUnit>::iterator it = g_orderQ.begin(); it != g_orderQ.end(); ++it) {
        const SimObject* o = amq_find(it->first);
        if (o == NULL || o->limbo) { dead.push_back(it->first); continue; }
        if (o->nav >= 0 || o->tar >= 0) it->second.idleSince = -1;
        else if (it->second.idleSince < 0) it->second.idleSince = frame;
    }
    for (size_t i = 0; i < dead.size(); i++) {
        printf("QUEUE|drop|key=%d|its unit has left the world|lost=%d\n",
               dead[i], (int)g_orderQ[dead[i]].pending.size());
        g_orderQ.erase(dead[i]);
    }
    if (!dead.empty()) fflush(stdout);
    if (g_orderQ.empty()) return;

    /* ONE BATCH PER ENGINE TICK. Everything whose next order is ready AND identical goes
       together, which is the ordinary case: a group given one shift click carries the same
       next order and finishes the current one within a tick or two of itself. */
    std::vector<int> group;
    QOrder lead;
    lead.cx = -1; lead.cy = -1; lead.tkey = -1; lead.kind = AMQ_CONTEXT; lead.speak = false;
    for (std::map<int, QUnit>::iterator it = g_orderQ.begin(); it != g_orderQ.end(); ++it) {
        QUnit& u = it->second;
        if (u.pending.empty() || u.idleSince < 0)  continue;
        if (frame - u.idleSince < AMQ_IDLE)        continue;
        if (frame - u.issued   < AMQ_SETTLE)       continue;
        const QOrder& q = u.pending[0];
        if (group.empty()) { lead = q; group.push_back(it->first); }
        else if (q.kind == lead.kind && q.cx == lead.cx && q.cy == lead.cy
                 && q.tkey == lead.tkey) group.push_back(it->first);
    }
    if (group.empty()) return;

    /* A QUEUED ORDER AIMED AT AN OBJECT FOLLOWS THE OBJECT. The cell it was standing on
       when the click happened is stale by the time the order comes up, so the target is
       re-resolved here from its own Target_Coord cell. If it has died in the meantime the
       order is IMPOSSIBLE: it is dropped with a reason rather than sending the unit to an
       empty patch of ground, and the rest of that unit's queue is untouched. */
    int cx = lead.cx, cy = lead.cy;
    bool possible = true;
    if (lead.tkey >= 0) {
        const SimObject* t = amq_find(lead.tkey);
        if (t == NULL) possible = false;
        else { cx = t->tcx; cy = t->tcy; }
    }
    const bool sent = possible && amq_issue(group, lead, cx, cy);

    /* The step comes off the queue whether it was sent or not. A cell the engine view
       rejects can never be sent, and retrying it every tick forever would be worse than
       losing it loudly. */
    for (size_t i = 0; i < group.size(); i++) {
        QUnit& u = g_orderQ[group[i]];
        u.pending.erase(u.pending.begin());
        u.issued = frame;
        u.idleSince = -1;
        if (u.pending.empty()) g_orderQ.erase(group[i]);
    }
    printf("QUEUE|%s|units=%d|kind=%d|cell=%d,%d|frame=%d|remaining=%d%s\n",
           sent ? "issue" : "impossible", (int)group.size(), (int)lead.kind, cx, cy,
           frame, amq_total(),
           !possible ? "|its target is gone"
                     : (sent ? "" : "|the engine view rejects that cell"));
    fflush(stdout);
}

/* Right click on the map: the context order. The engine decides move / attack / guard
   from what is under the cell plus the modifier flags. We hand it the OBJECT's own cell
   when something was picked, not the ground cell under the cursor, because a mesh can be
   drawn up to a cell away from the cell the engine files it under (see --measure).
   ctrl = force fire, alt = force move, ctrl+alt = guard area.

   WHICH of the object's cells is the engine's own answer, not ours: SimObject::tcx/tcy is
   Coord_Cell(Target_Coord()), the cell BuildingClass::Target_Coord walks to inside the
   type's Occupy_List. Aiming at the footprint's top-left corner instead -- what this did
   -- put the order on bare ground for the fifteen types whose occupy
   list has no offset 0, so Best_Object_Action answered ACTION_MOVE, Clicked_As_Target
   never fired and the target never even blushed. Measured on SCG41EA, twelve enemy
   structure types, engine probe per type: HAND 1, OBLI 1, TMPL 2 and nine 5s before;
   twelve 5s after. */
/* A GUN GAME UNIT HIDDEN FROM THIS VIEWER that the engine would find at the centre of
   cell (cx, cy). Close_Object, which answers both the cursor probe and a click, takes the
   nearest object within three quarters of a cell (its own distance measure; an aircraft
   is measured from where it flies) and knows nothing of what this viewer may see, so it
   would hand back a unit that stealth or smoke hides. False outside a Gun Game. */
bool gun_hidden_close(int cx, int cy)
{
    if (!g_sb.GunPlayers) return false;
    const int px = cx * 256 + 128, pz = cy * 256 + 128;
    const auto close = [px, pz](float x, float z) {
        const int dx = abs((int)lroundf(x * 256.0f) - px), dz = abs((int)lroundf(z * 256.0f) - pz);
        return (dx > dz ? dx + dz / 2 : dz + dx / 2) <= 0xC0;
    };
    for (const SimObject& o : g_objects) {
        if (!o.gahide || o.limbo) continue;
        if (close(o.ex, o.ez)) return true;
        if (o.kind == K_AIRCRAFT && o.alt > 0 && close(o.ex, o.ez - (float)o.alt / 24.0f)) return true;
    }
    return false;
}

void ui_order_at(float col, float row, int fbw, int fbh, bool ctrl, bool alt)
{
    /* Right-click leaves a latched Repair / Sell mode before anything else, exactly
       like display.cpp:3573 (Mouse_Right_Press clears IsRepairMode / IsSellMode).
       The toggles also tell the engine to cancel its own mode. */
    if(g_sbPowerOn){g_sbPowerOn=false;return;}
    if (g_sbRepairOn) { sb_toggle_repair(); return; }
    if (g_sbSellOn)   { sb_toggle_sell();   return; }

    if (!BrainInput) { printf("ORDER|NO INPUT EXPORTS\n"); return; }
    if (g_selCount == 0) { printf("ORDER|at=%.1f,%.1f|nothing selected\n", col, row); return; }

    const PickInfo p = pick_at(col, row, fbw, fbh);
    int tx = p.cellX, ty = p.cellY;
    const char* target = "ground";
    bool hostile = false;
    bool onObject = false;             /* tx/ty came from the pick, not from the ray */
    const SimObject* aim = NULL;       /* the picked object, for engine_pixels_for_object */
    if (p.index >= 0) {
        const SimObject& o = g_objects[p.index];
        if (o.kind != K_TERRAIN) {
            tx = o.tcx; ty = o.tcy;        /* Target_Coord's cell, not the anchor */
            target = o.type;
            hostile = !is_players(o);
            onObject = true;
            aim = &o;
        }
    }
    /* THE GROUND RAY ONLY GETS A VOTE ON A GROUND ORDER. p.onMap is not a fact about the
       thing under the pointer: it is the verdict of a SEPARATE raycast through the same
       pixel, cast against the terrain alone, and that ray does not stop at the model. It
       passes through it and lands on the ground BEHIND it, about one cell further from
       the camera per cell of model height at the console's pitch, and more than twice
       that near the top of the screen where the ray is shallowest.

       Near the top of the map there is no ground left back there. A mission's tactical
       rectangle can begin at row 1 or 2 of the cell grid the pack carries, so the ray
       leaving a structure that stands on the top rows lands at a negative row,
       screen_to_cell answers false, and a perfectly good silhouette pick was refused
       with "off map" while that same enemy went on shooting back. A click on the BOTTOM
       of the same sprite worked, because the ray leaving the model's feet lands on the
       object's own cell, and that is what made the failure look random instead of
       positional. It is also why no gate saw it: the `order` verb aims at a cell centre
       projected at terrain height, which is a ground pixel and never a pixel up a body.

       A picked object carries its own target cell, so the ray has nothing to add here.
       Only a bare-ground order needs it, and for that it is still the whole answer. */
    if (!onObject && !p.onMap) { printf("ORDER|at=%.1f,%.1f|off map\n", col, row); return; }

    /* A MOVE ONTO GROUND WHERE A HIDDEN GUN GAME UNIT STANDS would reach the engine as an
       attack on that unit, which the engine then drops: the unit would stop instead of
       moving, telling the player something is there. The move goes to the nearest cell
       the engine will read as bare ground instead. */
    if (!onObject && !ctrl && gun_hidden_close(tx, ty)) {
        int best = -1, bx = tx, by = ty;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx) {
                const int cx = tx + dx, cy = ty + dy;
                if (cx < g_mapX || cy < g_mapY || cx >= g_mapX + g_mapW || cy >= g_mapY + g_mapH) continue;
                if (gun_hidden_close(cx, cy)) continue;
                const int d = dx * dx + dy * dy;
                if (best < 0 || d < best) { best = d; bx = cx; by = cy; }
            }
        tx = bx; ty = by;
    }

    int px, py;
    if (!engine_pixels_for_object(aim, tx, ty, &px, &py)) {
        printf("ORDER|cell=%d,%d|REJECTED by the engine view\n", tx, ty);
        return;
    }
    /* OpenCNC3D_Probe_Object_At asks Best_Object_Action what the selection WOULD do there.
       It is shroud-blind: it calls Close_Object unconditionally, while the real path
       (DisplayClass::TacticalClass::Command_Object) first tests
       Map[cell].Is_Visible(PlayerPtr) and, on an unexplored cell, sees no object at all
       and degrades an attack into a move. So this number is a hint, not the verdict.
       The verdict is the selection's TarCom on the next tick. */
    const int probe = BrainProbe ? BrainProbe(px, py) : -1;
    const unsigned char flags = (unsigned char)((ctrl ? 1 : 0) | (alt ? 2 : 0));
    BrainInput(INPUT_REQUEST_SPECIAL_KEYS, flags, 0, 0, 0, 0, 0);
    BrainInput(INPUT_REQUEST_COMMAND_AT_POSITION, 0, 0, px, py, 0, 0);
    BrainInput(INPUT_REQUEST_SPECIAL_KEYS, 0, 0, 0, 0, 0, 0);

    /* HONEST FEEDBACK. The probe is Best_Object_Action for the current selection:
       ACTION_NONE (0) means a click here does nothing at all, ACTION_NOMOVE (2) means
       the engine considers this an illegal destination. Painting the green "heard you,
       moving" diamond for those was a lie, so they now paint the red no-entry ring
       and the ORDER line says REFUSED for a script to assert.

       One measured subtlety: the probe is shroud-blind, but the engine's real click
       path checks Is_Visible FIRST and treats an unexplored cell as bare ground, so
       an order into shroud is a real move no matter what the probe said (verified:
       ordering the MCV onto a shrouded tree cell probed 0 yet the engine moved it 4
       cells). cell_is_visible is the same gate the engine uses, so REFUSED is only
       claimed where the engine would actually refuse. The input is still handed to
       the engine in every case: it stays the authority. ACTION_ATTACK is 5. */
    const bool vis = cell_is_visible(tx, ty);
    /* CUR_ACTION_NO_DEPLOY (21) belongs here with NONE and NOMOVE. It is what the engine
       answers when an MCV is asked to deploy somewhere it cannot: the click is discarded,
       and without this the order mark said it had been accepted. */
    /* AND THE SHROUD EXEMPTION IS ABOUT A MOVE, so it stops at the edge of a building.
       `vis &&` says "an order into shroud is a real move whatever the probe answered",
       and that is true of a unit. A structure moves nowhere: under shadow the engine
       looks up no object at all and asks the CELL overload, which answers ACTION_NONE
       for anything that is not a factory or a deployable Construction Yard, and
       Mouse_Left_Release does nothing with ACTION_NONE. The green destination ring was
       reporting an accepted rally point where nothing at all had happened. A factory
       still probes ACTION_MOVE, so its ring and its ORDER line are unchanged. */
    const bool refused = (vis || selection_is_buildings())
                       && !ctrl && (probe == 0 || probe == 2 || probe == 21);
    const bool attack = ctrl || (vis && (probe == 5 || (probe < 0 && hostile)));
    if (g_orderMarksOn)
        add_order_mark(tx, ty, refused ? 2 : (attack ? 1 : 0));
    if (refused && probe == 21) say_cannot_deploy();
    printf("ORDER|at=%.1f,%.1f|cell=%d,%d|enginepx=%d,%d|target=%s|probe=%d|%s%s%s%s\n",
           col, row, tx, ty, px, py, target, probe,
           refused ? (probe == 2 ? "REFUSED(nomove)" : "REFUSED(none)")
                   : (attack ? "ATTACK" : "MOVE"),
           vis ? "" : "|shroud",
           ctrl ? "|ctrl" : "", alt ? "|alt" : "");
}

/* THE CHRONOSPHERE'S DESTINATION, AS THE ENGINE JUDGES IT. While the engine waits for it
   (SPC_CHRONO2), OpenCNC3D_Probe_Object_At with nothing selected answers the 1996 cursor
   rule: ACTION_NOMOVE over unmapped ground and wherever the chosen unit could not be
   teleported (an infantryman anywhere, water for a tank), ACTION_CHRONO2 elsewhere. The
   placement does not check any of it, so a refused cell must not be clicked through.
   Asked once per cell and engine frame, since the probe prints a line per call; a brain
   without that answer reads as "allowed". */
bool ra_chrono_dest_ok(int cx, int cy)
{
    static int lastX = -1, lastY = -1, lastFrame = -1;
    static bool lastOk = true;
    if (cx == lastX && cy == lastY && lastFrame == g_engineFrame) return lastOk;
    int px, py;
    lastOk = !(BrainProbe && engine_pixels_for_cell(cx, cy, &px, &py)
               && BrainProbe(px, py) == CUR_ACTION_NOMOVE);
    lastX = cx; lastY = cy; lastFrame = g_engineFrame;
    return lastOk;
}

/* THE SUPERWEAPON SHOT. Armed by clicking a ready special on the sidebar; this is the
   map click that launches it. The pixel conversion is the renderer's because it owns the
   camera, and it is the SAME engine_pixels_for_cell the order path uses, so a special
   lands on the cell the player is pointing at rather than one the projection guessed. */
bool ui_super_fire(float col, float row, int fbw, int fbh)
{
    if (!sb_super_armed()) return false;
    const PickInfo p = pick_at(col, row, fbw, fbh);
    if (!p.onMap) { printf("SUPER|fire|off map\n"); return true; }   /* eaten, not fired */
    int px, py;
    if (!engine_pixels_for_cell(p.cellX, p.cellY, &px, &py)) {
        printf("SUPER|fire|cell=%d,%d|REJECTED by the engine view\n", p.cellX, p.cellY);
        return true;
    }
    if (g_raModule && sb_super_id() == 8 && !ra_chrono_dest_ok(p.cellX, p.cellY)) {
        /* the no-move cursor's click: nothing is sent and the destination is still wanted */
        printf("SUPER|target|cell=%d,%d|REFUSED by the engine\n", p.cellX, p.cellY);
        return true;
    }
    printf("SUPER|target|cell=%d,%d\n", p.cellX, p.cellY);
    if (g_sb.GunPlayers) {
        static std::mt19937 rng(static_cast<unsigned>(SDL_GetPerformanceCounter()));
        std::uniform_int_distribution<int> letter(0, 25);
        g_gunLaunch = {};
        g_gunLaunch.active = true;
        g_gunLaunch.cell_x = p.cellX;
        g_gunLaunch.cell_y = p.cellY;
        for (char& key : g_gunLaunch.keys) key = char('A' + letter(rng));
    } else {
        sb_super_fire(px, py);
    }
    return true;
}

void gun_game_launch_key(SDL_Keycode key)
{
    GunLaunchPuzzle& p = g_gunLaunch;
    if (p.next == (int)sizeof p.keys) return;
    if (key == SDLK_ESCAPE) {
        gun_game_launch_cancel();
        return;
    }
    const Uint32 now = SDL_GetTicks();
    if (key == SDLK_a + p.keys[p.next] - 'A') {
        p.wrong = false;
        if (++p.next == (int)sizeof p.keys) p.complete_at = now;
    } else {
        p.wrong_at = now;
        p.wrong = true;
    }
}

void gun_game_launch_update()
{
    GunLaunchPuzzle& p = g_gunLaunch;
    if (!p.active || p.next != (int)sizeof p.keys || SDL_GetTicks() - p.complete_at < 120) return;
    int px, py;
    if (engine_pixels_for_cell(p.cell_x, p.cell_y, &px, &py)) {
        sb_super_fire(px, py);
        p = {};
    } else {
        gun_game_launch_cancel();
    }
}

/* ---- THE LEFT BUTTON: select AND order, which is what C&C has always been ----------
 *
 *  Reported: "Left click should be movement/attack. Not right click." That is
 *  not a preference, it is the 1995 game's own scheme, and ours had drifted to the
 *  StarCraft one (left selects, right orders) without anybody deciding to.
 *
 *  THE ENGINE ALREADY CONTAINS THE ANSWER, so none of the decision below is invented.
 *  The Remaster split 1995's single left click into two halves that are meant to be
 *  used together (display.cpp:3418 and :3492):
 *
 *    Selection_At_Mouse  picks the object under the pointer, or unselects all.
 *    Command_Object      computes Best_Object_Action and issues it -- and explicitly
 *                        does NOTHING when that action is ACTION_SELECT:
 *                            if (action != ACTION_SELECT) Mouse_Left_Release(...)
 *
 *  That guard is the whole design: Command_Object stands aside precisely when the right
 *  answer is "select", because its sibling owns that case. So the front end's job is to
 *  ask Best_Object_Action which half to call, and Best_Object_Action is exactly what
 *  BrainProbe returns. We are re-joining two halves of one click, not inventing a rule.
 *
 *  Consequences, all of them 1995's behaviour rather than ours:
 *    - click your own other unit while something is selected -> ACTION_SELECT -> selects
 *      it. The order is NOT issued, so units cannot be told to attack each other.
 *    - click bare ground with a selection  -> ACTION_MOVE   -> moves, selection KEPT.
 *    - click an enemy with a selection     -> ACTION_ATTACK -> attacks. Selecting that
 *      enemy instead is the other arm, and it wants the selection cleared first. That is
 *      1995's rule and not a limit added here: What_Action reaches ACTION_SELECT only
 *      where firing is impossible (techno.cpp:2635-2670).
 *    - click with nothing selected         -> selects, or clears on empty ground.
 *
 *  The cursor needed no change at all, which is the good kind of surprise: update_cursor
 *  already previews Best_Object_Action through cur_mouse_for_action, and cursors.h
 *  already maps ACTION_SELECT to MOUSE_CAN_SELECT. It was previewing the LEFT click's
 *  answer the whole time while the left button did something else. The preview and the
 *  deed now agree, which is what the legibility rail asks for.
 */
void ui_click_action(float col, float row, int fbw, int fbh,
                            bool additive, bool ctrl, bool alt, bool select_only)
{
    /* AN ARMED SUPERWEAPON EATS THE CLICK, before anything else looks at it. This lives
       here rather than in the SDL handler so that the script verbs and a real mouse take
       exactly the same path: the first version guarded only the SDL branch, and
       `actclick` then sailed straight past an armed Ion Cannon and issued a move order
       instead. A test that cannot reach the code the player reaches is not a test. */
    if (g_gunLaunch.active || ga_open() || gun_game_reward_click((int)col, (int)row, fbw, fbh)
        || ui_super_fire(col, row, fbw, fbh)) return;
    /* MIRROR MADNESS on this player: a move or attack lands mirrored left-right about
       the combatant's own column on screen. */
    if (ga_mirrored()) col = ga_mirror_col(col, fbw, fbh);

    /* Repair / Sell latch, placement and the sidebar are handled before this is reached
       (the SDL branch and ui_left_click's own head), and a latched mode must stay a
       selection-side click: it is a structure command, never an order. */
    if (g_sbRepairOn || g_sbSellOn || g_sbPowerOn) { ui_left_click(col, row, fbw, fbh, additive); return; }

    /* Nothing selected: there is no order to give, so this is 1995's Selection_At_Mouse
       arm and nothing else. Note Best_Object_Action is not even asked -- the probe only
       answers when something IS selected (OpenCNC3D_Probe_Object_At), so asking here would
       return a number that means nothing. */
    if (g_selCount == 0) {
        /* An armed attack-move with nothing selected has no subject, so the arm goes
           rather than leaving the pointer promising an order nobody can carry out. */
        if (g_amArmed) am_set(false, "nothing selected");
        ui_left_click(col, row, fbw, fbh, additive);
        return;
    }

    /* THE MODERN SCHEME'S LEFT BUTTON ONLY SELECTS (ui_lbtn_release asks for it). Every
       mode above has already taken the click it owns, and an armed attack-move still
       takes it below, as an armed verb does in that scheme too. Anything else is
       Selection_At_Mouse's half alone: the object under the pointer is selected (Shift
       adds), and empty ground clears the selection. The order is the right button's. */
    if (select_only && !g_amArmed && !ctrl && !alt) {
        printf("MOUSE|modern|left|select only\n");
        ui_left_click(col, row, fbw, fbh, additive);
        return;
    }

    /* SHIFT is add-to-selection, and in the engine it is what turns ACTION_SELECT into
       ACTION_TOGGLE_SELECT (Selection_At_Mouse reads KN_LSHIFT itself). A shift click is
       therefore always a selection gesture, never an order: shift-clicking the ground
       while a tank is selected must not send it there.

       THAT IS STILL TRUE OF THE GESTURE THAT SELECTS, and it is decided BELOW now instead
       of here, because in Enhanced a shift click can be either add-to-selection or a
       QUEUED order and only Best_Object_Action can tell those apart. The probe is asked
       first and the split is made on its answer; see the shift arm at the foot of this
       function. */

    /* CTRL is force fire and ALT is force move. Both are orders BY DEFINITION -- their
       whole purpose is to override what the engine would otherwise choose -- so neither
       may be talked out of it by a probe that says SELECT. Without this, ctrl-clicking
       your own building to force fire on it would select the building instead, which is
       exactly what gate_flash does (`order 50 51 c` aims at the player's OWN power
       plant) and is how this was caught. update_cursor already overrides the same two
       the same way, so the preview and the deed stay in step. */
    /* NOT WHILE SHIFT IS HELD, AND NOT WHILE A IS ARMED. Shift needs the probe below to
       tell an add-to-selection from a queued order, and a ctrl+shift click that skipped it
       would stop adding to the selection, which is a gesture this build has today. An
       armed attack-move supplies its own modifiers. A plain ctrl or alt click still never
       reaches the probe, exactly as before, so gate_flash and gate_damage are untouched. */
    if (!additive && !g_amArmed && (ctrl || alt)) {
        amq_reset_selection("a new order");
        ui_order_at(col, row, fbw, fbh, ctrl, alt);
        return;
    }

    /* Ask the engine which half of the click this is, on the exact pixels the order
       would go to -- the same pick, the same Target_Coord substitution and the same
       engine_pixels_for_cell that ui_order_at uses, so the question and the deed cannot
       disagree about where they are pointing. */
    const PickInfo p = pick_at(col, row, fbw, fbh);
    int tx = p.cellX, ty = p.cellY;
    bool ours = false;
    bool onObject = false;             /* tx/ty came from the pick, not from the ray */
    const SimObject* aim = NULL;
    if (p.index >= 0) {
        const SimObject& o = g_objects[p.index];
        if (o.kind != K_TERRAIN) {
            tx = o.tcx; ty = o.tcy;
            ours = is_players(o);
            onObject = true;
            aim = &o;
        }
    }

    /* p.onMap is the GROUND ray's verdict and it governs a ground target only: see
       ui_order_at for why a picked object must not be judged by it. Asking the probe in
       that case anyway is what keeps the question and the deed in step, because
       ui_order_at now issues the order there instead of discarding the click. */
    int probe = -1;
    int px, py;
    if ((onObject || p.onMap) && BrainProbe && engine_pixels_for_object(aim, tx, ty, &px, &py))
        probe = BrainProbe(px, py);

    /* The engine's own guard, transcribed: SELECT and TOGGLE_SELECT belong to the
       selection half, everything else to the command half. When the probe cannot be had
       (no export, off map, a cell the engine view rejects) fall back to the only honest
       reading left -- something of the player's own under the pointer is a selection,
       anything else is an order. That mirrors update_cursor's own probe<0 fallback. */
    const bool selecting = (probe >= 0)
                         ? (probe == CUR_ACTION_SELECT || probe == CUR_ACTION_TOGGLE_SELECT)
                         : ours;

    /* The picked object's own selection key, so a queued order aimed at something that
       MOVES can follow it instead of the cell it was standing on when it was clicked. */
    const int pkey = (onObject && g_objects[p.index].id >= 0)
                   ? sel_key(g_objects[p.index]) : -1;

    /* ATTACK-MOVE OWNS THE CLICK, because an armed verb owns it the way an armed special
       does: what happens next is decided by the verb, not by Best_Object_Action.
       On an ENEMY it is the ordinary order, which the engine resolves to ACTION_ATTACK --
       "attack that specific unit, as a normal attack order". On everything else, bare
       ground and the player's own units alike, it is ctrl+alt, the engine's own guard-area
       order (see the block above ui_order_at for what that already does).
       AIMING AT AN OWN UNIT'S CELL RATHER THAN FORCE-FIRING AT IT IS DELIBERATE: a plain
       order on your own unit is ACTION_SELECT and Command_Object stands aside for it, so
       an attack there would be a promise the click cannot keep -- and update_cursor draws
       the same distinction, so the preview and the deed stay in step. */
    if (g_amArmed) {
        const bool hostile = onObject && !ours;
        am_set(false, "used");
        if (additive && amq_queue_on()) {
            amq_push(hostile ? (unsigned char)AMQ_CONTEXT : (unsigned char)AMQ_ATTACKMOVE,
                     tx, ty, hostile ? pkey : -1, "attack-move");
            if (g_orderMarksOn) add_order_mark(tx, ty, 1);
        } else {
            amq_reset_selection("a new order");
            if (hostile) ui_order_at(col, row, fbw, fbh, false, false);
            else         ui_order_at(col, row, fbw, fbh, true,  true);
        }
        return;
    }

    /* SHIFT. It has meant add-to-selection since this front end existed and it still does,
       whenever the click COULD add something. The test is the engine's own and it is the
       same `selecting` the plain click uses. Everything else a shift click can land on --
       bare ground, terrain, an enemy -- did NOTHING AT ALL before this: ui_left_click's
       additive arm clears nothing and can select nothing there, and its own comment
       records that it deliberately refuses the enemy door under shift. So the queue is
       built out of gestures that were already dead and no live one is taken away.
       In CLASSIC those gestures stay dead, which is what Enhanced means here. */
    if (additive) {
        if (selecting || !amq_queue_on()) {
            ui_left_click(col, row, fbw, fbh, true);
            return;
        }
        amq_push(ctrl ? (unsigned char)AMQ_FORCEFIRE : (unsigned char)AMQ_CONTEXT,
                 tx, ty, onObject ? pkey : -1, ctrl ? "shift+ctrl" : "shift");
        if (g_orderMarksOn) add_order_mark(tx, ty, ctrl ? 1 : 0);
        return;
    }

    printf("CLICK|at=%.1f,%.1f|cell=%d,%d|probe=%d|%s\n",
           col, row, tx, ty, probe, selecting ? "SELECT" : "ORDER");

    if (selecting) ui_left_click(col, row, fbw, fbh, false);
    else {
        amq_reset_selection("a new order");
        ui_order_at(col, row, fbw, fbh, ctrl, alt);
    }
}

void ui_right_press(float mc, float mr, int dw, int dh, bool* lpress, bool* band)
{
    /* THE RADAR NAVIGATES ON THE RIGHT BUTTON, and this is the FIRST rung because the
       next one would swallow the press: the radar interior is inside sb_over_panel, so
       sb_hit_at answers SBH_RADAR, sb_click does nothing with it and still reports the
       press consumed. That is why a right press on the radar has never done anything
       here, and it is also why this rung takes nothing away -- there was no cancel
       behaviour on the radar to lose. Off the radar the ladder below is exactly what it
       was, so right still means cancel everywhere else.
       No clamp: the frame's own clamp_camera runs before anything is drawn. */
    float rwx, rwz;
    if (minimap_hit(mc, mr, dw, dh, &rwx, &rwz)) {
        g_camX = rwx; g_camZ = rwz;
        printf("MINIMAP|jump|by=right|to=%.2f,%.2f\n", rwx, rwz);
        return;
    }
    if (uc_over(mc, mr, dw, dh)) {
        /* The card takes the right button too, so a miss on a tab does not deselect
           the very units the card is showing. */
        printf("UNITCARD|right|consumed\n");
    } else if (sb_click(mc, mr, dw, dh, true)) {
        /* consumed */
    } else if (sb_placing()) {
        sb_cancel_placement();
    } else if ((band && *band) || (lpress && *lpress)) {
        if (lpress) *lpress = false;
        if (band) *band = false;               /* abandon the band */
    } else if (g_amArmed) {
        /* An armed attack-move is a MODE, so it leaves on the right button with the other
           modes and before the deselect at the bottom of this ladder. */
        am_set(false, "right click");
    } else if (sb_super_armed()) {
        sb_super_disarm("right click");
    } else if(g_sbPowerOn){
        g_sbPowerOn=false;
    } else if (g_sbRepairOn) {
        sb_toggle_repair();
    } else if (g_sbSellOn) {
        sb_toggle_sell();
    } else if (!sb_over_panel(mc, mr, dw, dh)) {
        /* RIGHT-CLICK DOES NOT SET A RALLY POINT. It briefly did, on 24 Aug, because that
           is the gesture the project owner first asked for -- and he changed his mind once he had it,
           on 25 Aug: "Should only be left click". He is right, and the reason is visible
           in this ladder: every other arm here is a MODE BEING LEFT, so the right button
           has exactly one meaning in this build and a rally point is not it. Putting it
           here also cost right-click its ability to deselect a factory, which is a real
           loss for one gesture that was already available on the left button.
           LEFT-CLICK still sets it, and needs nothing here: BuildingClass::What_Action
           answers ACTION_MOVE for a factory, so the ordinary order path carries it. */
        ui_cancel();
    }
}

void ui_cancel(void)
{
    if (!BrainClearSel) { printf("CANCEL|NO INPUT EXPORTS\n"); return; }
    /* Losing the selection loses the arm with it: there is nothing left to attack-move. */
    if (g_amArmed) am_set(false, "deselect");
    const int had = g_selCount;
    BrainClearSel(0);
    sync_selection_from_brain();
    printf("CANCEL|deselect|was=%d|now=%d\n", had, g_selCount);
}

/* ---- SbHooks::Unselect and SbHooks::Speak ------------------------------------------
 *  Arming a special enters a targeting mode, and the engine clears the selection on the
 *  way in and says "select target" (sidebar.cpp:2304-2307). Neither can live in the
 *  sidebar file: the selection is the brain's, mirrored here, and the speech queue
 *  belongs to the audio engine. The clear goes through the same BrainClearSel plus
 *  sync_selection_from_brain pair ui_cancel uses, so the renderer's g_selCount and the
 *  engine's CurrentObject cannot disagree about what is selected. */
void ui_unselect_for_targeting(void)
{
    if (!BrainClearSel) return;
    const int had = g_selCount;
    BrainClearSel(0);
    sync_selection_from_brain();
    printf("SUPER|unselect|was=%d|now=%d\n", had, g_selCount);
    fflush(stdout);
}

/* An index into the VOX table. cnc_audio_on_speech drops a line while another one is
   playing or already queued, exactly as Speak() does, so a swallowed line here is the
   1995 rule working rather than a fault. */
void ui_speak_vox(int index)
{
    if (!g_au) return;
    if (g_raAudio) {
        if (index >= 0 && (size_t)index < RA_SPEECH_COUNT)
            cnc_audio_on_named_speech(g_au, RA_SPEECH_NAMES[index]);
    } else {
        cnc_audio_on_speech(g_au, index);
    }
}

/* CONTROL GROUPS. The engine owns them; this hands it the key and re-reads the result.
 *
 * `slot` is 0..9 with key '1' meaning slot 0 and key '0' meaning slot 9, which is the DOS
 * binding (conquer.cpp:742-781 maps KN_1..KN_9 to Handle_Team(0..8) and KN_0 to 9).
 *
 * `act` is HANDLE_TEAM's action number and NOT the request enum, because the two do not
 * agree and mixing them up is silent: Handle_Team is 0 toggle, 1 additive, 2 create,
 * 3 toggle-then-centre (conquer.cpp:478-489), while ControlGroupRequestEnum is CREATE,
 * TOGGLE, ADDITIVE in that order (dllinterface.h:386-391). REQ[] below is the map, written
 * out rather than cast.
 *
 * Action 3's centring is OURS and has to be: Handle_Team's own arm calls Map.Center_Map,
 * which moves the ENGINE's tactical rectangle, and this renderer does not use that
 * rectangle for anything. So the request is sent as a plain toggle and the camera is moved
 * here instead, over the same objects the engine just selected.
 *
 * The GROUP| line is a NEW prefix on its own line. It is not appended to any existing
 * diagnostic, because gate patterns match those anchored to end of line and appending to
 * one silently disarms it. That has already cost this project two rounds. */
void ui_group(int slot, int act, int fbw, int fbh)
{
    if (!BrainCtrlGroup) { printf("GROUP|NO CONTROL GROUP EXPORT\n"); fflush(stdout); return; }
    if (slot < 0 || slot > 9)   { printf("GROUP|BAD SLOT|%d\n", slot); fflush(stdout); return; }
    static const int REQ[4] = { 1 /*TOGGLE*/, 2 /*ADDITIVE*/, 0 /*CREATE*/, 1 /*TOGGLE*/ };
    if (act < 0 || act > 3) act = 0;
    BrainCtrlGroup(REQ[act], 0, (unsigned char)slot);
    sync_selection_from_brain();

    if (act == 3 && g_selCount > 0) {
        /* DisplayClass::Center_Map's job, done on our camera: the mean of what is selected.
           ex/ez is the object's own drawn centre, which is Center_Coord in cells. */
        double sx = 0.0, sz = 0.0; int n = 0;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.id < 0) continue;
            if (!is_selected(o)) continue;
            sx += o.ex; sz += o.ez; n++;
        }
        if (n > 0) {
            g_camX = (float)(sx / n);
            g_camZ = (float)(sz / n);
            clamp_camera(fbw, fbh);
        }
    }
    /* "addselect" and not "add": action 1 adds the GROUP'S MEMBERS TO THE SELECTION, it
       does not add the selection to the group. Measured, because the shorter word had it
       backwards: with a jeep selected, SHIFT on a group holding one tank gives a selection
       of two, and recalling that group afterwards still gives one. The 1995 way to grow a
       group is to select what you want and re-assign the whole thing with CTRL, which also
       drops those units out of whatever group they were in before. */
    printf("GROUP|%s|key=%d|slot=%d|selection=%d\n",
           act == 2 ? "assign" : act == 1 ? "addselect" : act == 3 ? "recallcenter" : "recall",
           slot == 9 ? 0 : slot + 1, slot, g_selCount);
    fflush(stdout);
}

void ui_stop(void)
{
    if (!BrainUnitReq) { printf("UNITREQ|NO INPUT EXPORTS\n"); return; }
    /* STOP MEANS STOP, and a queue that survived it would restart the unit a second later
       from an order the player has just cancelled. */
    amq_reset_selection("stop");
    BrainUnitReq(INPUT_UNIT_STOP, 0);
    printf("UNITREQ|stop|selection=%d\n", g_selCount);
}

void ui_base_jump(int fbw, int fbh)
{
    if (!BrainSelect || !BrainClearSel) { printf("BASE|NO INPUT EXPORTS\n"); fflush(stdout); return; }
    int pick = -1;
    for (size_t i = 0; i < g_objects.size() && pick < 0; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING || o.limbo || o.id < 0) continue;
        if (is_players(o) && strcmp(o.type, "FACT") == 0) pick = (int)i;
    }
    for (size_t i = 0; i < g_objects.size() && pick < 0; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_UNIT || o.limbo || o.id < 0) continue;
        if (is_players(o) && strcmp(o.type, "MCV") == 0) pick = (int)i;
    }
    if (pick < 0) {
        printf("BASE|none|no Construction Yard and no MCV of the player's own\n");
        fflush(stdout);
        return;
    }
    const SimObject& o = g_objects[pick];
    BrainClearSel(0);
    BrainSelect(0, dll_type_of(o.kind), o.id);
    sync_selection_from_brain();
    g_camX = o.ex;
    g_camZ = o.ez;
    camera_centre_on_map(fbw, fbh);
    clamp_camera(fbw, fbh);
    printf("BASE|%s|id=%d|house=%s|cell=%d,%d|cam=%.2f,%.2f|selection=%d\n",
           o.type, o.id, o.house, o.cx, o.cy, g_camX, g_camZ, g_selCount);
    fflush(stdout);
}

/* REPEAT THE LAST BUILD. g_sbLastBuilt is written in sb_start, which is the single funnel
   every start goes through -- the cameo click, the script's build verb and the queue pump
   all call it -- so what this repeats is what the player actually pressed.

   THE LADDER IS THE CLICK PATH'S OWN, and literally so: a finished BUILDING goes into
   placement, which is the "place current built" half of the request, and everything else
   goes through sb_click_build, the same function the cameo click calls. So a unit whose
   category is busy is queued behind what is building, exactly as a click would queue it,
   rather than sent as a start the house would refuse (it holds at most one FactoryClass
   per category and Begin_Production refuses outright); a building still under way says
   so. */
void ui_rebuild_last(void)
{
    if (!g_sbLastBuilt[0]) {
        printf("REBUILD|none|nothing has been built yet\n"); fflush(stdout); return;
    }
    if (sb_placing()) {
        printf("REBUILD|placing|put the pending building down first\n"); fflush(stdout); return;
    }
    sb_poll();
    const int i = sb_find(g_sbLastBuilt);
    if (i < 0) {
        printf("REBUILD|%s|gone|nothing left standing can build it\n", g_sbLastBuilt);
        fflush(stdout); return;
    }
    const SbEntry& e = g_sbState.entry[i];
    if (e.completed && e.type == BUILDING_TYPE) {
        sb_start_placement(i);
        printf("REBUILD|%s|startplace\n", e.name);
    } else {
        const char* nm = e.name;
        const float prog = e.progress;
        const int cost = e.cost;
        const SbClickBuild did = sb_click_build(i);
        if (did == SBCB_START)
            printf("REBUILD|%s|start|cost=%d|credits=%d\n", nm, cost, g_sbState.credits);
        else if (did == SBCB_QUEUED)
            printf("REBUILD|%s|queued\n", nm);
        else
            printf("REBUILD|%s|already building|prog=%.3f\n", nm, prog);
    }
    fflush(stdout);
}

bool  g_cursorOn = true;
float g_cursorWX = 0.0f, g_cursorWZ = 0.0f;
bool  g_cursorOnMap = false;
int   g_edgeDir = -1;
bool  g_edgeBlocked = false;
bool  g_edgeArrows = true;
float g_cursorScale = 1.0f;

/* The size match evaluated at ONE world point against the CURRENT camera. Only ever
   called with a point that was just picked, which is what keeps its input and the camera
   consistent. */
float cursor_scale_at(float wx, float wz, int fbw, int fbh)
{
    /* Scale with px_per_cell at the cursor's own world point. Both this and the mesh go
       as 1/depth, which is why a single constant tracks them together.
       MEASURED height match against the mesh, at the three camera distances:
           dist 2400 (near)     108%
           dist 3000 (default)  100%
           dist 3800 (far)       89%
       Exact where it matters and within a tenth at the extremes. Projecting the mesh's
       vertical extent instead was tried and is WORSE - 91/76/60% across the same range -
       because a vertical world segment foreshortens under the tilted camera far faster
       than the mesh's actual screen footprint, which is dominated by its ground wedge. */
    /* Under Enhanced the mesh is held at its default-distance size through the zoom
       (cursor_zoom_factor), so the sprite that stands in for it is too: the same factor,
       or the arrow over the sidebar would still swell as the view closes in. Exactly 1
       at the default distance and always under Classic. */
    const float ppc = px_per_cell_at(wx, wz, fbw, fbh) * cursor_zoom_factor(wx, wz);
    const float hi  = ((float)fbh * CUR_MAX_WINDOW_FRAC) / CUR_GLYPH_PX;
    float s = (C3D_CURSOR_CELLS * ppc) / CUR_GLYPH_PX;
    if (s < 1.0f) s = 1.0f;
    if (s > hi)   s = hi;
    return s;
}

/* plateScale: the whole-number magnification of the DOS plate the pointer is standing
   on, or 0 for "there is no plate". It replaces sb_scale() and ONLY sb_scale. The
   c3d_have() question is still asked FIRST and unconditionally, and that ordering is
   load-bearing rather than tidy: this is the one call to it the menu's Visuals screen
   reaches, and it is what re-resolves the console cursor models against whatever pack is
   loaded at the time. A short circuit ahead of it would leave a menu visit silently
   agreeing with whatever the last mission resolved.

   WHY A PLATE IS NEEDED AT ALL. At the main menu there is no sidebar on the screen, so
   sb_scale() there is the magnification of a panel nobody can see -- and not even a
   stable one. sb_layout picks its arm on g_hudNew && g_h6Pack, hud640.pack is loaded by
   sb_init and never released, and the dial is re-armed on the way into this screen, so
   the FIRST visit measures the DOS bar's 200-row zoom and every visit after a mission
   measures the 640x480 HUD's 480-row zoom instead. Same window, same dialog, a pointer
   that changes size. The dialog underneath it has a magnification of its own and that is
   the one the sprite should match.

   AND THE PLATE WINS WHENEVER THERE IS ONE, mesh or no mesh. The plate used to be read only
   on the no-mesh arm, which is the title screen before any mission. Once a mission had
   loaded its cursor models the pause dialog's pointer took the size latched for the WORLD
   pointer instead, several times the dialog's own magnification at desktop sizes, so the
   same Settings page showed a small arrow from the title and a large one from the game.
   The world match means nothing over a dialog that covers the world. c3d_have() is still
   asked first, for the reason above. */
float cursor_match_scale(int fbw, int fbh, float plateScale)
{
    (void)fbw; (void)fbh;
    const bool have = c3d_have();
    if (plateScale > 0.0f) return plateScale;    /* a dialog: the dialog's own size */
    if (!have)                                   /* no mesh to match: old behaviour */
        return (float)sb_scale();
    return g_cursorScale;                        /* latched at the pick, see above */
}
