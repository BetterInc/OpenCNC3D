/* eyes_script_b.cpp -- script verbs, second part.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

SCRIPT_VERB_NOINLINE bool script_verbs_09_remission(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "remission")) {
        /* remission [SCEN [PACK]] -- end this mission and start the next one, IN THIS
           PROCESS. GATE ONLY, like superrecharge: no key, no menu, no command-line
           switch.

           It is game_shutdown() followed by game_boot(), which is exactly the pair the
           application shell runs between one mission and the next, in that order and
           with nothing else between them. That pair is the only place a latch
           describing A MISSION rather than the program can survive into the next
           mission, and until this verb existed no gate could reach it: the standalone
           renderer boots one mission and exits, and the shell's own two-mission flow
           has no script. With no argument the same scenario and pack are booted again,
           which is all a cross-mission carry-over test needs.

           The warm-up ticks are the ones --ticks asked for, so the second mission
           starts in the same state the first one did. */
        if (!g_scriptOpts) {
            printf("SCRIPT|remission is only available from the script runner\n");
            g_scriptFails++;
        } else {
            static char rscen[32], rpack[40];
            GameOpts next = *g_scriptOpts;
            char a1[32] = {0}, a2[40] = {0};
            const int na = sscanf(arg, "%31s %39s", a1, a2);
            if (na >= 1) {
                snprintf(rscen, sizeof rscen, "%s", a1);
                next.scen = rscen;
                snprintf(rpack, sizeof rpack, "%s",
                         na >= 2 ? a2 : (std::string(a1) + ".pack").c_str());
                next.pack = rpack;
            }
            printf("REMISSION|shutdown|%s\n", g_scenLabel);
            game_shutdown();
            if (!game_boot(win, &next)) {
                printf("REMISSION|boot FAILED|%s\n", next.scen ? next.scen : "");
                g_scriptFails++;
                return false;
            }
            for (int i = 0; i < next.ticks; i++) {
                if (edit_sim_frozen()) { /* the editor's world does not move */ } else
                if (!brain_advance(0)) break;
                g_simTicks++;
            }
            refresh_objects();
            startup_trace_prepare_loading(true);
            printf("REMISSION|booted|%s|pack=%s|warmup=%d\n",
                   next.scen ? next.scen : "", next.pack ? next.pack : "", next.ticks);
        }
    } else if (!strcmp(cmd, "seldump")) {
        if (BrainDumpSel) BrainDumpSel();
        else { printf("SCRIPT|no OpenCNC3D_Dump_Selection\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cargodump")) {
        /* Every rider the deck resolver built: where it was placed, how far off the
           ground, and whether it actually reached the screen. This is what makes the
           fix provable without measuring pixels, for the same reason seldump exists. */
        /* The limbo guard in visible() is GLOBAL, not transport-specific, so the dump
           says exactly which objects it is hiding. On a transport-free scenario that
           list must be EMPTY: anything in it is something the guard took off the screen
           that is not a passenger, which is the one way this fix could quietly break
           something else. */
        int nlimbo = 0;
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].limbo) nlimbo++;
        printf("CARGO|riders=%d|limboed=%d\n", (int)g_riders.size(), nlimbo);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.limbo)
                printf("CARGO|limbo|%s#%d|kind=%d|cell=%d,%d\n",
                       o.type, o.id, (int)o.kind, o.cx, o.cy);
        }
        for (size_t k = 0; k < g_riders.size(); k++) {
            const SimObject& r = g_riders[k];
            printf("CARGO|%s#%d|kind=%d|at=%.3f,%.3f|ylift=%.4f|face=%d|drawn=%d\n",
                   r.type, r.id, (int)r.kind, r.wx, r.wz, r.ylift, r.face,
                   visible(r) ? 1 : 0);
        }
    } else if (!strcmp(cmd, "expectcargo")) {
        int want = -1;
        if (sscanf(arg, "%d", &want) == 1) {
            printf("EXPECTCARGO|want=%d|have=%d|%s\n", want, (int)g_riders.size(),
                   want == (int)g_riders.size() ? "PASS" : "FAIL");
            if (want != (int)g_riders.size()) g_scriptFails++;
        } else { printf("SCRIPT|expectcargo wants N\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cursor3d")) {
        /* cursor3d 0|1 -- draw the console's world cursor or fall back to the 1995
           screen-space sprite. The gate's control leg. */
        g_c3dDraw = (atoi(arg) != 0);
        printf("CURSOR3D|draw=%d|have=%d\n", g_c3dDraw ? 1 : 0, c3d_have() ? 1 : 0);
    } else if (!strcmp(cmd, "cursor3dstate")) {
        /* cursor3dstate N -- pin the console cursor STATE (0..19), -1 to follow the
           engine's MouseType again. Several animated states (deploy, the four
           superweapons) need a game situation no shipped mission reaches on demand, and
           a cursor that cannot be put on the screen cannot be asserted. It changes only
           which of the cartridge's own 20 rows is used; the models, the clock and the
           tracks are untouched. */
        g_c3dForceState = atoi(arg);
        if (g_c3dForceState < -1 || g_c3dForceState > 19) g_c3dForceState = -1;
        c3d_dump(cur_type());
    } else if (!strcmp(cmd, "cursor3dmouse")) {
        /* cursor3dmouse NAME|-1 -- Red Alert: draw the world cursor for this mouse state
           (cursors.h's names: heal, damage, grepair, chrono-dest...), -1 to follow the
           engine again. The Red Alert counterpart of cursor3dstate: the state rows are its
           own (c3d_ra_row), and several need situations no mission reaches on demand.
           Changes nothing but which row the world cursor is drawn from. */
        int want = -1;
        for (int t = 0; t < MOUSE_TYPE_COUNT; t++)
            if (!strcmp(arg, cur_name(t))) want = t;
        if (want < 0 && strcmp(arg, "-1")) {
            printf("SCRIPT|cursor3dmouse: no mouse state %s\n", arg);
            g_scriptFails++;
        }
        g_c3dForceMouse = want;
        c3d_dump(cur_type());
    } else if (!strcmp(cmd, "cursor3danim")) {
        /* cursor3danim 0|1 -- run the cursor animation clock or freeze every state at
           its rest pose. The animation's own negative control. */
        g_c3dAnim = (atoi(arg) != 0);
        c3d_dump(cur_type());
    } else if (!strcmp(cmd, "cursor3ddump")) {
        /* The state, the clock, the resolved mesh and every animated node's delta for
           THIS frame -- the numbers a screenshot cannot produce on its own. */
        c3d_dump(cur_type());
    } else if (!strcmp(cmd, "edgearrow")) {
        /* edgearrow WX WZ -- the scroll arrow at a world point, asked of the same two
           functions the draw asks, without going through a screen pick. It exists because
           a picture cannot settle this one: the arrow is a small white model at eight
           rotations, a shot taken at the west edge and a shot taken at the east edge differ
           by hundreds of pixels whichever way the arrows point, and the cursor having moved
           on screen accounts for the difference on its own.

           deg is the cartridge's counter-clockwise degrees, face the engine's clockwise
           DirType the model is turned by. They are deliberately NOT the same number and both
           are printed, so a regression that drops the negation between them shows up in one
           line: west is deg=90 face=192, east is deg=270 face=64. Off the edge both read -1. */
        float ex, ez;
        if (sscanf(arg, "%f %f", &ex, &ez) == 2) {
            printf("EDGEARROW|world=%.3f,%.3f|deg=%.1f|face=%d\n",
                   ex, ez, c3d_edge_heading(ex, ez), c3d_edge_face(ex, ez));
        } else { printf("SCRIPT|edgearrow wants WX WZ\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "riders")) {
        /* riders 0|1 -- draw the transport deck or not. The gate's control leg. */
        g_ridersDraw = (atoi(arg) != 0);
        printf("RIDERS|draw=%d\n", g_ridersDraw ? 1 : 0);
    } else if (!strcmp(cmd, "infdraw")) {
        /* infdraw 0|1 -- draw the infantry billboards or not. The gate's control leg,
           the same shape as riders above; it changes nothing the brain reports. */
        g_infantryDraw = (atoi(arg) != 0);
        printf("INFDRAW|draw=%d\n", g_infantryDraw ? 1 : 0);
    } else if (!strcmp(cmd, "walls")) {
        /* walls 0|1 -- draw the wall passes or not. The gate's control leg (see
           g_wallsDraw); it changes nothing the brain reports. */
        g_wallsDraw = (atoi(arg) != 0);
        printf("WALLS|draw=%d\n", g_wallsDraw ? 1 : 0);
    } else if (!strcmp(cmd, "ebld")) {
        /* ebld 0|1 -- the remastered buildings, walls, props and trees (ebld_mod.h) in force
           or not, --noebld inside one run: a gate's frame with them and the same frame
           without, the world unchanged between the two. Takes hold at once for the draw;
           the stages' entries follow on the next tick. */
        g_ebldOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EBLDSWITCH|%d\n", g_ebldOn ? 1 : 0);
    } else if (!strcmp(cmd, "vhshow")) {
        g_vShowUnits = atoi(arg) != 0;
        printf("VHSHOW|draw=%d\n", g_vShowUnits ? 1 : 0);
    } else if (!strcmp(cmd, "antprobe")) {
        ant3d_probe();
    } else if (!strcmp(cmd, "evhc")) {
        /* evhc 0|1 -- the remastered vehicles and aircraft (evhc_mod.h) in force or not,
           --noevhc inside one run: under Red Alert the same frame with the models and with
           the 1996 cards, the world unchanged between the two. Takes hold at once for the
           draw; the motion state follows on the next tick. */
        g_evhcOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCSWITCH|%d\n", g_evhcOn ? 1 : 0);
    } else if (!strcmp(cmd, "bldshow")) {
        /* bldshow 0|1 -- draw the buildings or not, the editor's BUILDINGS view switch.
           A gate's control leg (G305: which pixels of a frame are a structure's at all,
           with `walls 0`); it changes nothing the brain reports. */
        g_vShowBuildings = (atoi(arg) != 0);
        printf("BLDSHOW|draw=%d\n", g_vShowBuildings ? 1 : 0);
    } else if (!strcmp(cmd, "wreck")) {
        /* wreck 0|1 -- draw the terrain's cell-decoration wreck or not. The gate's
           control leg, the same shape as `walls` above; it changes nothing the brain
           reports and nothing the scan found. */
        g_wreckDraw = (atoi(arg) != 0);
        printf("WRECK|draw=%d\n", g_wreckDraw ? 1 : 0);
    } else if (!strcmp(cmd, "wreckdump")) {
        /* g_fbW/g_fbH are the LAST framebuffer draw_frame was handed, which is why the
           gate script takes its shot before it asks for this dump: the screen point in
           the dump has to be the one the pixels in that shot were projected with, and
           before the first frame these still hold their startup defaults. The size is
           echoed on the END line so a script that got the order wrong shows up as a
           mismatch rather than as a quietly wrong number. */
        wreck_dump(g_fbW, g_fbH);
    } else if (!strcmp(cmd, "crates")) {
        /* crates 0|1 -- draw the crate pass or not, exactly as `walls` does for the
           walls, and for exactly the same reason: the crate gate proves the pass puts
           PIXELS on the glass by shooting the identical frame twice and diffing, which
           needs a way to take the crates back out again. A presentation switch, not a
           gameplay one: the brain still exports every crate cell and cratedump still
           reports them. */
        g_cratesDraw = (atoi(arg) != 0);
        printf("CRATES|draw=%d\n", g_cratesDraw ? 1 : 0);
    } else if (!strcmp(cmd, "cratedump")) {
        /* Every crate cell the brain reported, which kind it is, which mesh resolved
           for it, whether it passed the cull, and -- for a cell the cube pass actually
           emitted -- WHERE draw_mesh was told to put it. This is the leg no picture can
           fake: mesh=-1 on both kinds means the pack was not re-baked and the 1995
           sprites are drawing; drawn=0 on a cell the camera is looking at means the cull
           is wrong rather than the art; and ax/az/lift are read back out of draw_mesh
           itself, so a cube drawn a cell to the east or half a cell in the air says so
           here in numbers however convincing the screenshot looks.
             ax, az   the cell-space anchor draw_mesh received. A crate on cell (x, y)
                      is authored centred on its cell, so these must be x+0.5 and y+0.5.
             lift     the anchor's world y MINUS the terrain height under it. The cube's
                      own vertices start at +2 mesh units and stop at +187, i.e. it is
                      modelled standing on the ground, so the only correct lift is 0.
           RUN IT AFTER A `shot`. Ticking the world does not draw it, so a dump before
           the first frame reports placed=0, which is a failure and not an absence. */
        if (!g_crateArtReady) crate_art_init();
        int drawn = 0;
        for (size_t i = 0; i < g_crates.size(); i++) {
            const CrateCell& cc = g_crates[i];
            const int mi = g_crateMesh[cc.steel ? 1 : 0];
            const bool vis = cell_shown(cc.x, cc.y) && !shroud_cell_hidden(cc.x, cc.y);
            if (vis) drawn++;
            const CrateDraw* rec = NULL;
            for (size_t k = 0; k < g_crateDrawn.size(); k++)
                if (g_crateDrawn[k].x == cc.x && g_crateDrawn[k].y == cc.y)
                    rec = &g_crateDrawn[k];
            if (rec)
                printf("CRATE|%d|%d|%s|mesh=%d|drawn=%d|ax=%.4f|az=%.4f|lift=%.4f\n",
                       cc.x, cc.y, cc.steel ? "SCRATE" : "WCRATE", mi, vis ? 1 : 0,
                       rec->ax, rec->az, rec->ay - terrain_y(rec->ax, rec->az));
            else
                printf("CRATE|%d|%d|%s|mesh=%d|drawn=%d|ax=-|az=-|lift=-\n",
                       cc.x, cc.y, cc.steel ? "SCRATE" : "WCRATE", mi, vis ? 1 : 0);
        }
        printf("CRATEDUMP|cells=%zu|drawn=%d|placed=%zu|wood=%d|steel=%d|art=%s\n",
               g_crates.size(), drawn, g_crateDrawn.size(),
               g_crateMesh[0], g_crateMesh[1],
               (g_crateMesh[0] >= 0 && g_crateMesh[1] >= 0) ? "cube" : "sprite");
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_10_fields(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "fields")) {
        /* fields 0|1 -- draw the field overlays or not, as `crates` does for the crates:
           the gate's control leg. The brain still reports every cell and fielddump still
           lists them. */
        g_fieldsDraw = (atoi(arg) != 0);
        printf("FIELDS|draw=%d\n", g_fieldsDraw ? 1 : 0);
    } else if (!strcmp(cmd, "fielddump")) {
        /* Every field overlay cell the brain reported, the mesh it resolved to, whether
           it passed the cull, and for a cell the lit pass emitted, WHERE draw_mesh put
           it (ax/az must be x+0.5/y+0.5; lift must be 0). The per-kind counts on the END
           line are what the gate compares against the scenario's own [OVERLAY] section.
           Run it after a `shot`: before the first frame placed=0. */
        if (!g_fieldArtReady) field_art_init();
        int drawn = 0;
        int perKind[7] = { 0, 0, 0, 0, 0, 0, 0 };
        for (size_t i = 0; i < g_fields.size(); i++) {
            const FieldCell& fc = g_fields[i];
            const int mi = g_fieldMesh[fc.kind];
            const bool vis = cell_shown(fc.x, fc.y) && !shroud_cell_hidden(fc.x, fc.y);
            if (vis) drawn++;
            perKind[fc.kind]++;
            const FieldDraw* rec = NULL;
            for (size_t k = 0; k < g_fieldDrawn.size(); k++)
                if (g_fieldDrawn[k].x == fc.x && g_fieldDrawn[k].y == fc.y)
                    rec = &g_fieldDrawn[k];
            if (rec)
                printf("FIELDAT|%d|%d|%s|mesh=%d|as=%s|drawn=%d|ax=%.4f|az=%.4f|lift=%.4f\n",
                       fc.x, fc.y, FIELD_NAME[fc.kind], mi, FIELD_MESH_KEY[fc.kind],
                       vis ? 1 : 0, rec->ax, rec->az, rec->ay - terrain_y(rec->ax, rec->az));
            else
                printf("FIELDAT|%d|%d|%s|mesh=%d|as=%s|drawn=%d|ax=-|az=-|lift=-\n",
                       fc.x, fc.y, FIELD_NAME[fc.kind], mi, FIELD_MESH_KEY[fc.kind],
                       vis ? 1 : 0);
        }
        printf("FIELDDUMP|cells=%zu|drawn=%d|placed=%zu", g_fields.size(), drawn,
               g_fieldDrawn.size());
        for (int k = 0; k < 7; k++)
            printf("|%s=%d", FIELD_NAME[k], perKind[k]);
        for (int k = 0; k < 7; k++)
            printf("|m%s=%d", FIELD_NAME[k], g_fieldMesh[k]);
        printf("\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "walldump")) {
        /* Every wall cell the brain reported, the variant and rotation the table
           resolved for it, the mesh that resolved, and whether it actually reached the
           screen. This is the leg of the wall gate that a wrong rotation cannot fake:
           a mesh index of -1 means the pack was not re-baked, and drawn=0 on a cell the
           camera is looking at means the cull is wrong rather than the art. */
        if (!g_wallArtReady) wall_art_init();
        int drawn = 0;
        for (size_t i = 0; i < g_walls.size(); i++) {
            const WallCell& w = g_walls[i];
            if (w.kind > 4) continue;     /* (Red Alert's fence, kind 5: no cartridge wall) */
            const WallVariant& v = WALL_VARIANT[w.icon];
            const WallArt& a = g_wallArt[w.kind];
            const int m = (w.dmg > 0 && a.dmgd[v.variant] >= 0) ? a.dmgd[v.variant]
                                                                : a.body[v.variant];
            const int vis = g_wallArtUsable && m >= 0
                            && cell_shown(w.x, w.y) && !shroud_cell_hidden(w.x, w.y);
            printf("WALLDUMP|%d,%d|%s|icon=%d|dmg=%d|variant=%d|face=%d|mesh=%d|"
                   "drawn=%d\n",
                   w.x, w.y, WALL_NAME[w.kind], (int)w.icon, (int)w.dmg,
                   (int)v.variant, (int)v.face, m, vis);
            drawn += vis;
        }
        printf("WALLDUMP-END|cells=%d|drawn=%d\n", (int)g_walls.size(), drawn);
    } else if (!strcmp(cmd, "rainterior")) {
        /* rainterior [0|1] -- Red Alert's indoor walls (ra3d_interior_mod.h): with no argument
           what is read and what the last frame drew; 0 draws the 1996 art again (the walls
           flat, the shadow floors back), 1 the walls */
        int on = -1;
        if (sscanf(arg, "%d", &on) == 1) {
            g_ra3dInteriorOn = on != 0;
            printf("RA3DINT|switch|%d\n", g_ra3dInteriorOn ? 1 : 0);
            fflush(stdout);
        } else {
            ra3d_interior_dump();
        }
    } else if (!strcmp(cmd, "raprops")) {
        /* raprops [0|1] -- Red Alert's props (ra3d_props_mod.h): with no argument a line per
           prop and whether its model draws it; 0 draws their 1996 pictures again, 1 the
           models (set before the mission's first tick, for an A/B) */
        int on = -1;
        if (sscanf(arg, "%d", &on) == 1) {
            g_ra3dPropsOn = on != 0;
            printf("RA3DPROP|switch|%d\n", g_ra3dPropsOn ? 1 : 0);
            fflush(stdout);
        } else {
            ra3d_props_dump();
        }
    } else if (!strcmp(cmd, "raore")) {
        /* raore [0|1] -- Red Alert's ore, gems and ore mine (ra3d_ore_mod.h): with no argument
           a line per cell and mine and the totals of the last frame; 0 draws the 1996 decals
           and the mine's card again, 1 the models */
        int on = -1;
        if (sscanf(arg, "%d", &on) == 1) {
            g_ra3dOreOn = on != 0;
            printf("RA3DORE|switch|%d\n", g_ra3dOreOn ? 1 : 0);
            fflush(stdout);
        } else {
            ra3d_ore_dump();
        }
    } else if (!strcmp(cmd, "atomdump")) {
        ra3d_atom_dump();
    } else if (!strcmp(cmd, "efxmdump")) {
        ra3d_efxm_dump();
    } else if (!strcmp(cmd, "efxdump")) {
        efx_dump();
        /* WHERE EACH BULLET MESH'S CENTRE LANDS ON THE GLASS, one line per drawn bullet,
           projected exactly as the bullet pass draws it (ground under the coordinate,
           the altitude lift, the middle of the box). efx_dump itself cannot say this:
           the effects module predates the projection. A gate reads the bright box off
           the screenshot and holds it to this pixel, which is what proves a laid shell
           is centred on its own coordinate and not trailing or leading it. */
        for (size_t i = 0; i < g_efxBullets.size(); i++) {
            const EfxBullet& b = g_efxBullets[i];
            if (b.invis || efx_bullet_model(b.name) < 0) continue;
            const bool flat = efx_bullet_lays_flat(b.name);
            /* plus the launch offset the bullet pass draws with (g_efxBulletOffset) */
            float off[3] = { 0.0f, 0.0f, 0.0f };
            if (g_efxBulletOffset) g_efxBulletOffset(b.id, b.type, b.wx, b.wz, off);
            const float y = terrain_y(b.wx, b.wz)
                          + efx_bullet_centre_lift(efx_bullet_lift(b), flat) + off[1];
            float c, r;
            world_to_screen(b.wx + off[0], y, b.wz + off[2], fbw, fbh, &c, &r);
            printf("EFXDUMP|BULLETSCR|%s|id=%d|scr=%.1f,%.1f|flat=%d\n",
                   b.name, b.id, c, r, flat ? 1 : 0);
        }
    } else if (!strcmp(cmd, "eterrdump")) {
        /* THE REMASTERED CELL DECORATIONS (ebld_terr.h): which model each crate, field
           and wreck type draws with, and where the last frame put each remastered cell.
           Run it after a `shot`. */
        eterr_dump();
    } else if (!strcmp(cmd, "eterrstain")) {
        /* eterrstain FILE -- the blossom trees' ground stain tile as drawn, for the lab */
        eterr_stain_png(arg && *arg ? arg : "eterrstain.png");
    } else if (!strcmp(cmd, "resourceprepare")) {
        const int beforeEngine = g_engineFrame, beforeTicks = g_simTicks;
        startup_trace_prepare_required(fbw, fbh);
        printf("RESOURCEPREPARE|engine_before=%d|engine_after=%d|ticks_before=%d|ticks_after=%d\n",
               beforeEngine, g_engineFrame, beforeTicks, g_simTicks);
    } else if (!strcmp(cmd, "resourceprepdump")) {
        ebld_prepare_dump();
    } else if (!strcmp(cmd, "gaugedump")) {
        /* THE REFINERY GAUGES DRAWN since the last dump (ebld_mod.h, ebld_gauge_lit): per
           refinery its animation stage and how many of its blocks were lit (-1: the
           model's own look, every block). */
        for (std::map<int, EbldGaugeSeen>::const_iterator it = g_ebldGaugeSeen.begin();
             it != g_ebldGaugeSeen.end(); ++it)
            printf("GAUGE|PROC|id=%d|stage=%d|lit=%d|of=%d|drawn=%ld\n", it->first,
                   it->second.stage, it->second.lit, it->second.n, it->second.drawn);
        if (g_ebldGaugeSeen.empty()) printf("GAUGE|none\n");
        g_ebldGaugeSeen.clear();
        fflush(stdout);
    } else if (!strcmp(cmd, "ebldump")) {
        /* THE REMASTERED BUILDINGS (ebld_mod.h): EBLD is the set and the switches,
           EBLDMESH each model as attached to this pack, EBLDOBJ every building the
           system holds, wrecks whose object is gone included. The EBLD|hit, damaged,
           wreck, sink and gone lines print as they happen, from the tick. */
        ebld_dump();
        if (g_ra3dSprites)
            printf("RASPRITES|modelroots=%d|modelsubs=%d|fallbackbuildings=%d|cards=%d\n",
                   g_ra3dModelRoots, g_ra3dModelSubs, g_ra3dFallbackBuildings, g_ra3dCards);
    } else if (!strcmp(cmd, "eplcplay")) {
        /* eplcplay TYPE [N] -- play a standing building's placement again from now
           (ebld_place.h), the lab's Place button, for a type the sidebar cannot build */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (!eplc_rule_now()) {
                /* (Classic or --noeplc: nothing to play, and that is the answer) */
                printf("EPLCPLAY|%s|OFF\n", objlab(type, nth));
            } else if (oi < 0 || !eplc_force(g_objects[oi])) {
                printf("EPLCPLAY|%s|FAILED\n", objlab(type, nth));
                g_scriptFails++;
            }
        }
    } else if (!strcmp(cmd, "eplcdump")) {
        /* THE PLACEMENTS (ebld_place.h): EPLC the set and the switches, EPLCMODEL each as
           attached to this pack, EPLCOBJ every building going up or being sold and the
           pose it is drawn at, EPLCSHAKE the camera's rumble now. EPLC|start and end
           lines print as they happen, from the tick. */
        eplc_dump();
    } else if (!strcmp(cmd, "ebldbodies")) {
        /* one EBLDBODY line per moving piece: where it lies and how it lies */
        ebld_dump_bodies();
    } else if (!strcmp(cmd, "ebldprepplay")) {
        /* ebldprepplay N -- the in-play preparation of the remastered buildings' textures
           (ebld_prepare_idle, as the live loop calls it once a frame, with the world
           running), N times, each after the texture worker (ebld_async_run) has finished
           what it was given, so a scripted run reaches the same textures on the card as a
           live one does over N frames, in an order that does not hang on the clock. */
        const int k = arg && atoi(arg) > 0 ? atoi(arg) : 1;
        const int64_t before = g_ebldResidentBytes;
        int waited = 0;
        for (int i = 0; i < k; i++) {
            for (int w = 0; g_ebldAsyncThread && !SDL_AtomicGet(&g_ebldAsyncDone) && w < 10000; w++) {
                SDL_Delay(1);
                waited++;
            }
            ebld_prepare_idle(false);
        }
        printf("EBLDPREPPLAY|calls=%d|waited_ms=%d|resident_mb=%.1f|added_mb=%.1f|async=%d\n", k,
               waited, (double)g_ebldResidentBytes / 1048576.0,
               (double)(g_ebldResidentBytes - before) / 1048576.0, ebld_async_on() ? 1 : 0);
        fflush(stdout);
    } else if (!strcmp(cmd, "ebldtexhash")) {
        /* ebldtexhash TYPE -- every texture of the remastered model TYPE as it is on the card
           (its colour look, the GDI look, each livery and faction copy, the specular map),
           read back level 0 and hashed: EBLDTEXHASH|TYPE|texture|copy|WxH|hash, or a dash
           for a texture not on the card. Two runs that put the textures up by different
           roads compare these to show they put up the same bytes. */
        char type[32] = {0};
        sscanf(arg ? arg : "", "%31s", type);
        int shown = 0;
        std::vector<unsigned char> px;
        for (size_t mi = 0; type[0] && mi < g_ebld.size(); mi++) {
            const EbldModel& M = g_ebld[mi];
            if (M.type != type || !M.attached || M.tex0 < 0) continue;
            for (size_t t = 0; t < M.tex.size() && (size_t)M.tex0 + t < g_pack.tex.size(); t++) {
                const PackTex& pt = g_pack.tex[(size_t)M.tex0 + t];
                GLuint ids[18] = { pt.gl, pt.gl_gdi, pt.gl_spec };
                for (int e = 0; e < 7; e++) ids[3 + e] = pt.gl_extra[e];
                for (int f = 0; f < 8; f++) ids[10 + f] = pt.gl_faction[f];
                static const char* const KIND[18] = { "gl", "gdi", "spec", "extra0", "extra1",
                    "extra2", "extra3", "extra4", "extra5", "extra6", "faction0", "faction1",
                    "faction2", "faction3", "faction4", "faction5", "faction6", "faction7" };
                if (!pt.gl) { printf("EBLDTEXHASH|%s|%zu|gl|-\n", type, t); shown++; continue; }
                for (int k = 0; k < 18; k++) {
                    if (!ids[k]) continue;
                    GLint w = 0, h = 0;
                    glBindTexture(GL_TEXTURE_2D, ids[k]);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
                    px.assign((size_t)w * h * 4, 0);
                    if (w > 0 && h > 0) glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                    unsigned long long hsh = 1469598103934665603ull;
                    for (size_t q = 0; q < px.size(); q++) { hsh ^= px[q]; hsh *= 1099511628211ull; }
                    printf("EBLDTEXHASH|%s|%zu|%s|%dx%d|%016llx\n", type, t, KIND[k], w, h, hsh);
                    shown++;
                }
            }
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        if (!shown) printf("EBLDTEXHASH|%s|none\n", type);
        fflush(stdout);
    } else if (!strcmp(cmd, "ebldtris")) {
        /* ebldtris TYPE [N] -- every triangle of a standing remastered building's whole
           model, projected with the frame just drawn: EBLDTRI|k|ny=|c=X,Y,Z|scr=COL,ROW,
           DEPTH;... with ny the up part of its unit normal as wound, c its centre in the
           model's own units and DEPTH the distance along the view (larger is farther).
           A gate rebuilds from these which pixels a part of the model owns (a roof, not
           the walls round it, and not its shadow on the ground), by geometry rather than
           by colour. The transform is the one draw_mesh gives the whole model (anchor,
           facing, ground, lift). Read-only; the shadow plate's triangles are left out. */
        char type[32] = {0};
        int nth = 0;
        sscanf(arg, "%31s %d", type, &nth);
        const int oi = type[0] ? find_object(type, nth) : -1;
        const int em = oi >= 0 ? ebld_model_of(g_objects[oi].type) : -1;
        const int mi = em >= 0 ? g_ebld[em].mesh[EBM_INTACT] : -1;
        if (mi < 0 || mi >= (int)g_pack.mesh.size() || g_fx.dos_classic) {
            printf("EBLDTRIS|%s|none\n", objlab(type, nth));
            g_scriptFails++;
        } else {
            const SimObject& o = g_objects[oi];
            float rs, rc;
            facing_rot((float)draw_facing(o), &rs, &rc);
            const float ground = terrain_y(o.wx, o.wz) + alt_lift(o);
            const std::vector<PackTri>& T = g_pack.mesh[mi].tris;
            printf("EBLDTRIS|%s|id=%d|mesh=%d|tris=%d|fb=%dx%d|cam=%s\n", o.type, o.id, mi,
                   (int)T.size(), fbw, fbh, cam_mode_name());
            for (size_t i = 0; i < T.size(); i++) {
                if (T[i].mode == MODE_SHADOW) continue;
                float w[3][3];
                for (int k = 0; k < 3; k++) {
                    const PackVert& v = T[i].v[k];
                    w[k][0] = o.wx + (v.x * rc + v.z * rs) * MODEL_SCALE;
                    w[k][1] = v.y * MODEL_SCALE + ground;
                    w[k][2] = o.wz + (-v.x * rs + v.z * rc) * MODEL_SCALE;
                }
                const float ax = w[1][0] - w[0][0], ay = w[1][1] - w[0][1], az = w[1][2] - w[0][2];
                const float bx = w[2][0] - w[0][0], by = w[2][1] - w[0][1], bz = w[2][2] - w[0][2];
                const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
                const float nl = sqrtf(nx * nx + ny * ny + nz * nz);
                printf("EBLDTRI|%d|ny=%.3f|c=%.4f,%.4f,%.4f|scr=", (int)i, nl > 0.0f ? ny / nl : 0.0f,
                       (T[i].v[0].x + T[i].v[1].x + T[i].v[2].x) / 3.0f,
                       (T[i].v[0].y + T[i].v[1].y + T[i].v[2].y) / 3.0f,
                       (T[i].v[0].z + T[i].v[1].z + T[i].v[2].z) / 3.0f);
                for (int k = 0; k < 3; k++) {
                    float c = 0.0f, r = 0.0f;
                    project_point(w[k][0], w[k][1], w[k][2], fbw, fbh, &c, &r);
                    double depth;
                    if (g_camMode == CAM_N64) {
                        double xe, ye;
                        n64_eye(w[k][0], w[k][1], w[k][2], &xe, &ye, &depth);
                    } else {
                        /* the orthographic view's own axis: up the screen is farther */
                        const double dx = w[k][0] - g_camX, dz = w[k][2] - g_camZ;
                        depth = (dx - dz) * COS45 * COS_PITCH - w[k][1] * SIN_PITCH;
                    }
                    printf("%s%.2f,%.2f,%.5f", k ? ";" : "", c, r, depth);
                }
                printf("\n");
            }
        }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_11_evhcscreen(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "evhcscreen")) {
        /* where each remastered vehicle stands on screen in the frame just drawn, so a
           picture can be cropped to it: EVHCSCR|TYPE|id=|house=|scr=COL,ROW */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (evhc_for(o) < 0 || !visible(o)) continue;
            float c = 0.0f, r = 0.0f;
            world_to_screen(o.wx, terrain_y(o.wx, o.wz) + alt_lift(o) + 0.15f, o.wz, fbw, fbh,
                            &c, &r);
            printf("EVHCSCR|%s|id=%d|kind=%d|house=%s|scr=%.0f,%.0f|alt=%d\n", o.type, o.id,
                   (int)o.kind, o.house, c, r, o.alt);
        }
    } else if (!strcmp(cmd, "evhclamps")) {
        /* evhclamps 0|1 -- the remastered vehicles' lamps out and back on
           (--novehiclelights at run time), for a same-run A/B; evhclampdump lists them */
        g_evhcLampsOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCLAMP|switch|on=%d\n", g_evhcLampsOn ? 1 : 0);
    } else if (!strcmp(cmd, "harvsusp")) {
        g_evhcHarvSuspOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCSUSP|switch|on=%d\n", g_evhcHarvSuspOn ? 1 : 0);
    } else if (!strcmp(cmd, "harvlift")) {
        /* harvlift 0|1 -- the Harvester's claws, their rams and its mouth's lower jaw held
           at the model's rest and back to following the harvest (--noharvlift at run time),
           for a same-run A/B; evhcdump's EVHCHARV lines say where they stand */
        g_evhcHarvLiftOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCHARV|switch|on=%d\n", g_evhcHarvLiftOn ? 1 : 0);
    } else if (!strcmp(cmd, "evhclampdump")) {
        evhc_lamp_dump();
    } else if (!strcmp(cmd, "evhcnormals")) {
        /* evhcnormals 0|1 -- the remastered vehicles' normals out of the light pass's
           normal target and back (--noevhcnormals at run time): a same-run A/B for the
           picture and the frame time */
        g_evhcNrmOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCNRM|switch|on=%d\n", g_evhcNrmOn ? 1 : 0);
    } else if (!strcmp(cmd, "evhcspec")) {
        /* evhcspec 0|1 -- the remastered vehicles' specular maps off and back
           (--noevhcspec at run time): a same-run A/B for the picture */
        g_evhcSpecOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("EVHCSPEC|switch|on=%d\n", g_evhcSpecOn ? 1 : 0);
    } else if (!strcmp(cmd, "evhcdump")) {
        /* THE REMASTERED VEHICLES (evhc_mod.h): EVHC is the set and the switches, EVHCART
           each model against the cartridge model it stands in for, EVHCOBJ every unit the
           system holds with what the colour picture last drew of it, EVHCWRECK every
           wreck. The EVHC|fire, death, impact, sink and gone lines print as they happen. */
        evhc_dump();
    } else if (!strcmp(cmd, "shatterdump")) {
        shatter_dump();
    } else if (!strcmp(cmd, "rally")) {
        /* rally TYPE N CX CY  -- set that factory's rally point, or CX < 0 to clear.
           Goes through the SAME EventClass::ARCHIVE the click path posts. */
        char ty[24] = {0}; int nth = 0, cx = -1, cy = -1;
        if (sscanf(arg, "%23s %d %d %d", ty, &nth, &cx, &cy) >= 2) {
            const int oi = find_object(ty, nth);
            if (oi < 0 || !BrainSetRally) {
                printf("RALLY|%s#%d|FAIL|%s\n", ty, nth,
                       oi < 0 ? "no such object" : "no OpenCNC3D_Set_Rally export");
                g_scriptFails++;
            } else {
                const SimObject& o = g_objects[oi];
                const bool ok = BrainSetRally(0, o.id, cx, cy);
                printf("RALLY|set|%s|id=%d|cell=%d,%d|accepted=%d\n",
                       o.type, o.id, cx, cy, ok ? 1 : 0);
            }
        } else { printf("SCRIPT|rally wants TYPE N CX CY\n"); g_scriptFails++; }
        fflush(stdout);
    } else if (!strcmp(cmd, "rallydump")) {
        {
            const int cc = curcirc_mesh();
            printf("RALLYDUMP|have=%d|curcirc=%d|animFrames=%d\n", BrainGetRally ? 1 : 0,
                   cc, (cc >= 0 && cc < (int)g_pack.mesh.size()) ? g_pack.mesh[cc].animFrames : -1);
        }
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || o.id < 0) continue;
            int cx = -1, cy = -1;
            if (BrainGetRally && BrainGetRally(o.id, &cx, &cy))
                printf("RALLY|%s|id=%d|cell=%d,%d\n", o.type, o.id, cx, cy);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "sbtip")) {
        /* sbtip -- what the sidebar tooltip resolved for whatever the pointer is over.
           Its own line prefix. This is what lets a gate assert the tooltip WITHOUT
           reading pixels: the name and the price are the two things that can be wrong,
           and both are strings the renderer looked up rather than drew. */
        sb_poll();
        sb_pointer_refresh(fbw, fbh);   /* same reason as sbstate's own call */
        sb_tip_resolve();
        printf("SBTIP|hover=%d|col=%d|slot=%d|name=%s|cost=%d\n",
               (int)g_sbHover, g_sbHoverCol, g_sbHoverSlot,
               g_tipName[0] ? g_tipName : "-", g_tipCost);
        if(g_tipRequires[0])printf("SBTIPREQ|%s\n",g_tipRequires);
        if (g_tipHelp[0]) {       /* one line: the breaks print as slashes */
            std::string s = g_tipHelp;
            for (char& ch : s) if (ch == '\n') ch = '/';
            printf("SBTIPHELP|%s\n", s.c_str());
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "sbtipnames")) {
        /* Every name the bake produced, so a gate can assert the TABLE rather than one
           lucky lookup -- the "one structure is a sample, not a test" lesson. */
        printf("SBTIPNAMES|count=%d\n", DOSNAMES_COUNT);
        for (int i = 0; i < DOSNAMES_COUNT; i++)
            printf("SBTIPNAME|%s|%s\n", DOSNAMES[i].asset, DOSNAMES[i].title);
        fflush(stdout);
    } else if (!strcmp(cmd, "dmgdump")) {
        /* THE DAMAGE ART, as the renderer sees it right now. Two line prefixes, both NEW:
           nothing is appended to OBJ|, which gates.sh anchors to end of line.
           DMGPACK| is read out of the PACK and is what catches a binary running against a
           pack that was never re-baked -- the failure that would otherwise look exactly
           like "the feature does not work". */
        {
            int codes = 0, tris = 0;
            std::map<std::string, int> seen;
            for (std::map<std::string, PackType>::iterator it = g_pack.type.begin();
                 it != g_pack.type.end(); ++it) {
                const std::string& k = it->first;
                if (k.size() < 4 || k.compare(k.size() - 3, 3, "DMG") != 0) continue;
                codes++;
                const int mi = it->second.mesh;
                if (mi < 0 || mi >= (int)g_pack.mesh.size()) continue;
                if (seen.find(g_pack.mesh[mi].name) != seen.end()) continue;
                seen[g_pack.mesh[mi].name] = 1;
                tris += (int)g_pack.mesh[mi].tris.size();
            }
            printf("DMGPACK|codes=%d|meshes=%d|tris=%d\n", codes, (int)seen.size(), tris);
            /* THE EMITTER TABLE, on its own prefix. rows= catches a truncated or
               hand-edited DMG_EMIT, which is the one failure that would leave every
               other emitter assertion quietly weaker instead of red; frame= is the tick
               the EMITART rows below were read at; spawned= is cumulative for the
               mission and is the anti-vacuity number. */
            printf("EMITTAB|rows=%d|frame=%d|spawned=%ld|on=%d\n",
                   DMG_EMIT_N, g_engineFrame, g_dmgEmitSpawned, g_dmgEmit ? 1 : 0);
            /* THE DAMAGED TABLE, on a prefix of its own rather than folded into the line
               above. A gate anchors EMITTAB's rows=, frame=, spawned= and on= end to end,
               so a field inserted into that line turns its legs into silent no-ops -- the
               same trap the DMGART line below carries a written warning about. on= reports
               the master switch AND this arm's own, because either one silences it. */
            printf("SMOKETAB|rows=%d|frame=%d|spawned=%ld|on=%d\n",
                   DMG_SMOKE_N, g_engineFrame, g_dmgSmokeSpawned,
                   (g_dmgEmit && g_dmgSmoke) ? 1 : 0);
        }
        {
            int n = 0;
            for (size_t i = 0; i < g_objects.size(); i++)
                if (g_objects[i].kind == K_BUILDING && !g_objects[i].limbo) n++;
            printf("DMGDUMP-BEGIN count=%d\n", n);
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (o.kind != K_BUILDING || o.limbo) continue;
                const int mi = dmg_mesh_for(o);
                const bool dmg = cart_is_damaged(o);
                /* TWO FIELDS, NOT ONE, because they answer two different questions and
                   folding them lost both answers.
                     `drawn` is the CARTRIDGE'S RULE and nothing else: ratio < 0x80 with art
                       to draw. That is what G93's rule leg asserts, and it must stay pure
                       or the leg conflates "the rule is wrong" with "we suppressed the
                       draw for a good reason" -- and its failure text would then report a
                       legitimate suppression as the <= off-by-one.
                     `sup` is why OUR renderer declined to draw it anyway. The overlay is
                       suppressed on a corpse (str <= 0), on a shell under construction or
                       being sold, and on a building the shatter pool has taken ownership
                       of. An earlier version folded all three into `drawn`, which made the
                       field describe the draw but stopped it describing the rule.
                   The actual draw is (drawn && sup == none).

                   SUP GOES BEFORE str=, NOT AFTER drawn=. gates.sh anchors this line with
                   `\|drawn=(\d)$` and matches `\|ratio=..\|mesh=..\|drawn=` as one run,
                   so a field appended at the end -- or inserted into that run -- silently
                   turns both legs into no-ops. This project has been bitten by exactly that
                   three times; the safe place for a new field is before the anchored run. */
                const char* sup = "none";
                if (o.str <= 0)                   sup = "dead";
                else if (building_constructing(o)) sup = "construct";
                /* a remastered building under Enhanced never reaches the overlay's draw:
                   its own damaged look replaces it (ebld_mod.h) */
                else if (ebld_active(o))           sup = "ebld";
                else if (shatter_owns(o))          sup = "shatter";
                const int drawn = (dmg && mi >= 0) ? 1 : 0;
                printf("DMGART|%s|id=%d|sup=%s|str=%d/%d|ratio=0x%X|mesh=%d|drawn=%d\n",
                       o.type, o.id, sup, o.str, o.maxstr,
                       (unsigned)hb_ratio256(o.str, o.maxstr), mi, drawn);
                /* THE FORCED FRAME, on its own prefix, and only for the three structures
                   whose damage record carries one. It is the only way to SEE that a
                   damaged dish is frozen: a pixel diff cannot tell "the dish stopped"
                   from "nothing happened to be moving this tick". */
                if (!strcmp(o.type, "EYE") || !strcmp(o.type, "HQ") ||
                    !strcmp(o.type, "WEAP")) {
                    const int bmi = mesh_for(o);
                    const int nf = (bmi >= 0 && bmi < (int)g_pack.mesh.size())
                                 ? g_pack.mesh[bmi].animFrames : 0;
                    printf("DMGANIM|%s|id=%d|frames=%d|t=%.2f|dmg=%d\n",
                           o.type, o.id, nf,
                           (nf > 1 ? structure_anim_frame(o, nf) : -1.0f), dmg ? 1 : 0);
                }
                /* EVERY EMITTER ROW THIS BUILDING OWNS, and whether its chain is live.
                   state comes from dmg_emit_off, which is the same call the spawn loop
                   branches on -- one switch reported, not a second one written out here
                   that could drift away from the first. */
                for (int e = 0; e < DMG_EMIT_N; e++) {
                    if (strcmp(DMG_EMIT[e].ident, o.type)) continue;
                    const char* ewhy = dmg_emit_off(o);
                    printf("EMITART|%s|id=%d|node=%d|ram=0x%08X|mask=%u|state=%s|why=%s\n",
                           o.type, o.id, e, DMG_EMIT[e].ram, DMG_EMIT[e].mask,
                           ewhy ? "off" : "on", ewhy ? ewhy : "none");
                }
                /* THE SAME, FOR THE DAMAGED ARM, and state comes from the same call the
                   spawn loop branches on so the two cannot drift. acc= is carried here and
                   nowhere else: the EFXP| particle line is anchored on rgba= at end of
                   line, so this row is the one place a gate can read a node's horizontal
                   acceleration back out of the binary. */
                for (int e = 0; e < DMG_SMOKE_N; e++) {
                    if (strcmp(DMG_SMOKE[e].ident, o.type)) continue;
                    const char* swhy = dmg_smoke_off(o);
                    printf("SMOKEART|%s|id=%d|node=%d|ram=0x%08X|mask=%u"
                           "|acc=%.3f,%.3f,%.3f|state=%s|why=%s\n",
                           o.type, o.id, e, DMG_SMOKE[e].ram, DMG_SMOKE[e].mask,
                           DMG_SMOKE[e].ax, DMG_SMOKE[e].ay, DMG_SMOKE[e].az,
                           swhy ? "off" : "on", swhy ? swhy : "none");
                }
            }
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "expectefx")) {
        /* expectefx NAME [N] -- at least N spawns of that anim (by its DOS art name:
           MINIGUN, PIFF, FBALL1...) must have been witnessed this run. */
        char name[24] = {0};
        int atleast = 1;
        if (sscanf(arg, "%23s %d", name, &atleast) >= 1) {
            if (!efx_expect(name, atleast)) g_scriptFails++;
        } else { printf("SCRIPT|expectefx wants NAME [N]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "expectpart")) {
        /* expectpart NAME KIND N -- the cartridge recipe for that anim must have
           emitted at least N particles this run. KIND is sprite (the textured
           billboards), chunk (the ballistic debris) or any. This is the assertion a
           one-billboard-per-anim renderer cannot fake. */
        char name[24] = {0}, kind[16] = {0};
        int atleast = 1;
        if (sscanf(arg, "%23s %15s %d", name, kind, &atleast) == 3) {
            if (!efx_expect_part(name, kind, atleast)) g_scriptFails++;
        } else { printf("SCRIPT|expectpart wants NAME KIND N\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "expectmove")) {
        /* expectmove CELLS -- since the previous efxdump, some live particle must
           have MOVED at least this far. A pool that spawns but never integrates
           looks perfect in a screenshot and fails here. */
        float cells = 0.02f;
        if (sscanf(arg, "%f", &cells) == 1) {
            if (!efx_expect_move(cells)) g_scriptFails++;
        } else { printf("SCRIPT|expectmove wants CELLS\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "expectdeath")) {
        /* expectdeath N -- at least N infantrymen must have been seen dying (the
           engine's own dying=1 flag), i.e. the death animation was actually shown. */
        if (!efx_expect_death(atoi(arg))) g_scriptFails++;
    } else if (!strcmp(cmd, "expectsel")) {
        const int want = atoi(arg);
        printf("EXPECTSEL|want=%d|have=%d|%s\n", want, g_selCount,
               want == g_selCount ? "PASS" : "FAIL");
        if (want != g_selCount) g_scriptFails++;
    } else if (!strcmp(cmd, "expectcell")) {
        /* expectcell TYPE NTH CX CY -- the object dump is the witness that an order
           actually moved something. */
        char type[32] = {0};
        int nth = 0, cx = 0, cy = 0;
        if (sscanf(arg, "%31s %d %d %d", type, &nth, &cx, &cy) == 4) {
            const int oi = find_object(type, nth);
            if (oi < 0) {
                printf("EXPECTCELL|%s|MISSING|FAIL\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const bool ok = (g_objects[oi].cx == cx && g_objects[oi].cy == cy);
                printf("EXPECTCELL|%s|want=%d,%d|have=%d,%d|%s\n", objlab(type, nth), cx, cy,
                       g_objects[oi].cx, g_objects[oi].cy, ok ? "PASS" : "FAIL");
                if (!ok) g_scriptFails++;
            }
        } else { printf("SCRIPT|expectcell wants TYPE NTH CX CY\n"); g_scriptFails++; }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_12_watch(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "watch")) {
        /* watch TYPE NTH TICKS -- run the sim and print the cell every time it changes,
           which is the frame-by-frame evidence that a unit walked rather than teleported. */
        char type[32] = {0};
        int nth = 0, ticks = 0;
        if (sscanf(arg, "%31s %d %d", type, &nth, &ticks) == 3) {
            int lastx = -1, lasty = -1, steps = 0;
            for (int i = 0; i <= ticks; i++) {
                const int oi = find_object(type, nth);
                if (oi >= 0) {
                    const SimObject& o = g_objects[oi];
                    if (o.cx != lastx || o.cy != lasty) {
                        printf("WATCH|%s|f=%d|cell=%d,%d|mission=%s\n",
                               objlab(type, nth), i, o.cx, o.cy, o.mission);
                        if (lastx >= 0) steps++;
                        lastx = o.cx; lasty = o.cy;
                    }
                }
                if (i < ticks) script_tick(1);
            }
            printf("WATCH|%s|ticks=%d|cells entered=%d\n", objlab(type, nth), ticks, steps);
        } else { printf("SCRIPT|watch wants TYPE NTH TICKS\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "facewatch")) {
        /* facewatch TYPE NTH TICKS -- the facing audit. Every tick the unit MOVED,
           print engine facing, lepton displacement direction, and the compass direction
           of the art the renderer would draw. PASS = on at least 8 moving ticks the
           drawn art agreed with the actual motion at least 70% of the time (the 30%
           allowance is the turn-in / turn-out transient, when facing legitimately
           leads or lags the track). */
        char type[32] = {0};
        int nth = 0, ticks = 0;
        if (sscanf(arg, "%31s %d %d", type, &nth, &ticks) == 3) {
            int plx = -1000000, ply = -1000000;
            int moved = 0, okRD = 0, okFace = 0;
            for (int i = 0; i <= ticks; i++) {
                const int oi = find_object(type, nth);
                if (oi >= 0) {
                    const SimObject& o = g_objects[oi];
                    if (plx != -1000000 && (o.lx != plx || o.ly != ply)) {
                        const int dx = o.lx - plx, dy = o.ly - ply;
                        const int dd = dir_of_disp(dx, dy);
                        char desc[64];
                        const int rd = object_render_dir(o, desc, sizeof(desc));
                        const int eF = dir_diff(o.face, dd);
                        const int eR = (rd >= 0) ? dir_diff(rd, dd) : 999;
                        moved++;
                        if (rd >= 0 && eR >= -16 && eR <= 16) okRD++;
                        if (eF >= -16 && eF <= 16) okFace++;
                        printf("FACEWATCH|%s|t=%d|face=%d|d=%+d,%+d|dispdir=%d|"
                               "renderdir=%d|%s|dF=%+d|dR=%d\n",
                               objlab(type, nth), i, o.face, dx, dy, dd, rd, desc,
                               eF, (rd >= 0) ? eR : 999);
                    }
                    plx = o.lx; ply = o.ly;
                }
                if (i < ticks) script_tick(1);
            }
            const bool pass = (moved >= 8 && okRD * 10 >= moved * 7);
            printf("FACEWATCH|%s|moved=%d|render-matches-motion=%d|"
                   "face-matches-motion=%d|%s\n",
                   objlab(type, nth), moved, okRD, okFace, pass ? "PASS" : "FAIL");
            if (!pass) g_scriptFails++;
        } else { printf("SCRIPT|facewatch wants TYPE NTH TICKS\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "facedump")) {
        report_facing();
    } else if (!strcmp(cmd, "drawheading")) {
        char type[32] = {0}; int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0) { printf("DRAWHEADING|MISSING|%s\n", type); g_scriptFails++; }
            else {
                const SimObject& o = g_objects[oi];
                const int mi = evhc_for(o);
                const float hull = mi >= 0 ? evhc_draw_face(o) : draw_heading(o);
                const float turret = mi >= 0 ? evhc_draw_turret_delta(g_evhc[mi], o)
                                               : draw_turret_heading(o);
                printf("DRAWHEADING|%s|frame=%d|alpha=%.3f|smooth=%d|face=%d|tface=%d"
                       "|primary=%.6f|secondary=%.6f|hull=%.6f|turret=%.6f\n",
                       objlab(type,nth), g_engineFrame, g_tickAlpha, g_smoothMove,
                       o.face, o.tface, smooth_heading_of(o,false), smooth_heading_of(o,true),
                       hull, turret);
            }
        } else { printf("SCRIPT|drawheading wants TYPE [N]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "aimwatch")) {
        /* Diagnostic instrumentation: aimwatch TYPE NTH TICKS [SHOTEVERY PREFIX] --
           every tick, moving or not, print the engine facing, the turret facing, the
           stillness counter and the yaw draw_facing() actually hands the mesh, so a
           rendered flip that FACEWATCH's moved-only filter hides is caught in the
           act. Optional SHOTEVERY > 0 writes PREFIX_tNNNN.png. */
        char type[32] = {0}; char prefix[256] = {0};
        int nth = 0, ticks = 0, shotevery = 0;
        if (sscanf(arg, "%31s %d %d %d %255s", type, &nth, &ticks, &shotevery, prefix) >= 3) {
            int lastyaw = -1000, flips = 0;
            for (int i = 0; i <= ticks; i++) {
                const int oi = find_object(type, nth);
                if (oi >= 0) {
                    const SimObject& o = g_objects[oi];
                    int stillv = -1;
                    std::map<int, UnitAim>::const_iterator it = g_unitAim.find(o.id);
                    if (it != g_unitAim.end()) stillv = it->second.still;
                    const int yaw = draw_facing(o);
                    const int jump = (lastyaw != -1000) ? dir_diff(yaw, lastyaw) : 0;
                    if (jump) flips++;
                    printf("AIMWATCH|%s|t=%d|lx=%d|ly=%d|face=%d|tface=%d|still=%d|"
                           "isstill=%d|yaw=%d|jump=%+d|mission=%s\n",
                           objlab(type, nth), i, o.lx, o.ly, o.face, o.tface, stillv,
                           unit_is_still(o.id) ? 1 : 0, yaw, jump, o.mission);
                    lastyaw = yaw;
                    if (shotevery > 0 && prefix[0] && (i % shotevery) == 0) {
                        g_camX = o.wx; g_camZ = o.wz; clamp_camera(fbw, fbh);
                        char path[320];
                        snprintf(path, sizeof(path), "%s_t%04d.png", prefix, i);
                        int dw = fbw, dh = fbh;
                        SDL_GL_GetDrawableSize(win, &dw, &dh);
                        draw_frame(dw, dh);
                        glFinish();
                        grab_and_write(path, dw, dh);
                    }
                }
                if (i < ticks) script_tick(1);
            }
            printf("AIMWATCH|%s|ticks=%d|yaw-changes=%d\n", objlab(type, nth), ticks, flips);
        } else { printf("SCRIPT|aimwatch wants TYPE NTH TICKS [SHOTEVERY PREFIX]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "terrainplanar")) {
        /* Prove the height SAMPLER is the surface the renderer DRAWS, without
           re-deriving either. draw_terrain splits every cell into two triangles on
           the SW-NE diagonal (the cartridge's own split), so inside one triangle the
           height must be AFFINE in (x, z): h = a + b*x + c*z, exactly. A bilinear
           patch -- what terrain_y used to be -- carries an x*z term and is affine
           only when the cell is flat or untwisted, so this test separates the two on
           the twisted cells and says nothing on the flat ones.
           Method: for each of the most twisted cells, fit the plane from the
           triangle's own three corners, then measure interior sample points against
           it. Reported worst deviation is in world cells. */
        double worst = 0.0, worstTwist = 0.0;
        int tested = 0;
        for (int cz = 0; cz < g_gridH; cz++) {
            for (int cx = 0; cx < g_gridW; cx++) {
                const double h00 = terrain_cell_corner_y(cx,cz,cx, cz);
                const double h10 = terrain_cell_corner_y(cx,cz,cx + 1, cz);
                const double h01 = terrain_cell_corner_y(cx,cz,cx, cz + 1);
                const double h11 = terrain_cell_corner_y(cx,cz,cx + 1, cz + 1);
                const double twist = fabs(h00 + h11 - h10 - h01);
                if (twist < 1.0e-6) continue;      /* planar either way: no evidence */
                tested++;
                if (twist > worstTwist) worstTwist = twist;
                /* 0.15/0.35 lie inside the NW-SW-NE half (fx+fz <= 1);
                   0.85/0.65 lie inside the NE-SW-SE half. */
                const double sam[4][2] = {{0.15,0.35},{0.35,0.15},{0.85,0.65},{0.65,0.85}};
                for (int k = 0; k < 4; k++) {
                    const double fx = sam[k][0], fz = sam[k][1];
                    const double got = terrain_y((float)((double)cx + fx),
                                                 (float)((double)cz + fz));
                    const double want = (fx + fz <= 1.0)
                        ? h00 + (h10 - h00) * fx + (h01 - h00) * fz
                        : h11 + (h01 - h11) * (1.0 - fx) + (h10 - h11) * (1.0 - fz);
                    const double e = fabs(got - want);
                    if (e > worst) worst = e;
                }
            }
        }
        printf("TERRAINPLANAR|cells=%d|twist=%.6f|worst=%.9f\n",
               tested, worstTwist, worst);
    } else if (!strcmp(cmd, "cmcombine")) {
        /* Prove the env chain against READ-BACK PIXELS, not against the code that
           set it up. See cm_combine_selftest. */
        if (cm_combine_selftest(fbw, fbh)) g_scriptFails++;
    } else if (!strcmp(cmd, "cmdump")) {
        /* THE CM TINT LAYER, out of the renderer's own grid -- the same bytes
           draw_terrain sends as the vertex colour, not a re-derivation. Prints the
           totals a gate asserts on, then every corner that reaches a channel maximum
           so the gate can name COORDINATES and not just counts. Bare `cmdump` covers
           the whole 65x65 grid; `cmdump CX CY` prints one corner.

           The counts are taken over the whole grid on purpose: the tint is identically
           zero outside the scenario's playable rect, so a whole-grid figure is the one
           an extractor run reproduces without needing the INI. */
        int qx = -1, qy = -1;
        if (sscanf(arg, "%d %d", &qx, &qy) == 2) {
            const unsigned char* t = terrain_tint(qx, qy);
            const unsigned cm = g_pack.cmtint.empty() ? 0u
                              : (unsigned)g_pack.cmtint[(size_t)(qy < 0 ? 0 : qy > g_gridH ? g_gridH : qy) * (g_gridW + 1)
                                                        + (qx < 0 ? 0 : qx > g_gridW ? g_gridW : qx)];
            printf("CMAT|%d,%d|cm=0x%04X|r5=%u|g5=%u|b5=%u|lit=%u|tint=%u,%u,%u\n",
                   qx, qy, cm, (cm >> 11) & 31u, (cm >> 6) & 31u, (cm >> 1) & 31u,
                   (unsigned)(terrain_shade(qx, qy) * 255.0f + 0.5f),
                   t[0], t[1], t[2]);
        } else {
            const bool live = terrain_tint_live();
            int nz = 0, mx[3] = {0, 0, 0};
            /* over48 comes from the PRE-CLAMP counter, not from re-testing the clamped
               grid: the old form could only ever print 0. */
            const long over = g_tintOver48;
            for (int z = 0; z <= g_gridH; z++)
                for (int x = 0; x <= g_gridW; x++) {
                    const unsigned char* t = terrain_tint(x, z);
                    if (t[0] | t[1] | t[2]) nz++;
                    for (int i = 0; i < 3; i++)
                        if (t[i] > mx[i]) mx[i] = t[i];
                }
            printf("CMDUMP-BEGIN live=%d block=%d corners=%d nonzero=%d "
                   "max=%d,%d,%d over48=%ld\n",
                   live ? 1 : 0, g_pack.cmtint.empty() ? 0 : 1,
                   (g_gridW + 1) * (g_gridH + 1), nz,
                   mx[0], mx[1], mx[2], over);
            /* Every corner that hits a channel peak, in grid order, so a gate can
               assert WHERE the strongest tint lands and not merely how strong it is. */
            for (int z = 0; z <= g_gridH; z++)
                for (int x = 0; x <= g_gridW; x++) {
                    const unsigned char* t = terrain_tint(x, z);
                    if ((mx[0] && t[0] == mx[0]) || (mx[1] && t[1] == mx[1])
                        || (mx[2] && t[2] == mx[2]))
                        printf("CMPEAK|%d,%d|%u,%u,%u\n", x, z, t[0], t[1], t[2]);
                }
            printf("CMDUMP-END\n");
        }
    } else if (!strcmp(cmd, "firevisdump")) {
        if (BrainFireVisDump) BrainFireVisDump();
        else {printf("FIREVIS|unsupported\n");g_scriptFails++;}
        for(size_t fi=0;fi+1<g_shroudFireFading.size();fi+=2)
            printf("FIREFADER|cell=%d,%d|alpha=%.4f\n",g_shroudFireFading[fi],g_shroudFireFading[fi+1],
                shroud_fire_alpha(g_shroudFireFading[fi],g_shroudFireFading[fi+1]));
    } else if (!strcmp(cmd, "shroudstat")) {
        /* Grid totals straight out of the fetched snapshot: measured, not eyeballed. */
        int hidden = 0, dark = 0, clear = 0;
        shroud_counts(&hidden, &dark, &clear);
        printf("SHROUDSTAT|on=%d|valid=%d|grid=%d,%d %dx%d|hidden=%d|dark=%d|clear=%d"
               "|revealed=%d|rim=%d|cli_off=%d\n",
               g_shroudOn, g_shroudValid, g_shroudGX, g_shroudGY, g_shroudGW, g_shroudGH,
               hidden, dark, clear, g_shroudRevealed, g_shroudRimOn, g_shroudCLIOff ? 1 : 0);
    } else if (!strcmp(cmd, "shroudat")) {
        /* shroudat CX CY -- one cell's state, for pinning known ground truth
           (own base clear, far map corner hidden). */
        int cx = 0, cy = 0;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            static const char* names[] = {"CLEAR", "DARK", "HIDDEN"};
            printf("SHROUDAT|%d,%d|%s\n", cx, cy, names[shroud_state_at(cx, cy)]);
        } else { printf("SCRIPT|shroudat wants CX CY\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "rim")) {
        /* rim 0|1: the always-shrouded edge ring, off for the A/B and back on. */
        g_shroudRimOn = atoi(arg) ? 1 : 0;
        g_shroudCornersDirty = 1;
        printf("RIM|on=%d\n", g_shroudRimOn);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_13_shroudsoft(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "shroudsoft")) {
        /* shroudsoft 0|1 -- pick the hard per-cell squares or the N64 vertex fade,
           for A/B screenshots inside one run of one binary. */
        g_shroudSoft = atoi(arg) ? 1 : 0;
        printf("SHROUDSOFT|%d (%s)\n", g_shroudSoft,
               g_shroudSoft ? "N64 vertex fade" : "hard per-cell");
    } else if (!strcmp(cmd, "shroudlight")) {
        /* shroudlight 0|1 -- whether the shroud byte darkens the TERRAIN's own vertex
           light, which is what the console does. 0 draws the ground under the shroud at
           full light and leaves the blanket's translucency as the only thing hiding it,
           so the two can be shot from one binary and the leak counted. */
        g_shroudTerrainLight = atoi(arg) ? 1 : 0;
        printf("SHROUDLIGHT|%d (%s)\n", g_shroudTerrainLight,
               g_shroudTerrainLight ? "shroud byte darkens the ground"
                                    : "ground under the shroud drawn fully lit");
    } else if (!strcmp(cmd, "shroudperf")) {
        /* shroudperf N -- draw N frames with the shroud pass glFinish-bracketed and
           report min/mean/max milliseconds for the pass alone, in the CURRENT
           soft/hard mode. Measured GPU+CPU cost of the pass, not an impression. */
        int nf = atoi(arg);
        if (nf <= 0) nf = 60;
        {
            int dw = fbw, dh = fbh;
            double sum = 0.0, mn = 1e9, mx = 0.0;
            SDL_GL_GetDrawableSize(win, &dw, &dh);
            g_shroudPerfOn = 1;
            for (int i = 0; i < nf; i++) {
                draw_frame(dw, dh);
                glFinish();
                sum += g_shroudLastMs;
                if (g_shroudLastMs < mn) mn = g_shroudLastMs;
                if (g_shroudLastMs > mx) mx = g_shroudLastMs;
            }
            g_shroudPerfOn = 0;
            printf("SHROUDPERF|mode=%s|frames=%d|min=%.3fms|mean=%.3fms|max=%.3fms\n",
                   g_shroudSoft ? "soft" : "hard", nf, mn, sum / nf, mx);
        }
    } else if (!strcmp(cmd, "frameperf")) {
        /* frameperf N -- draw N whole frames, each glFinish-bracketed, and report
           min/mean/max milliseconds for draw_frame as it stands (every dial as set).
           The shroud's twin, for the whole picture: the way to price a pass is to run
           this with the pass off and on and read the difference, not to guess. */
        int nf = atoi(arg);
        if (nf <= 0) nf = 60;
        {
            int dw = fbw, dh = fbh;
            double sum = 0.0, mn = 1e9, mx = 0.0;
            SDL_GL_GetDrawableSize(win, &dw, &dh);
            for (int i = 0; i < nf; i++) {
                glFinish();
                const Uint64 t0 = SDL_GetPerformanceCounter();
                draw_frame(dw, dh);
                glFinish();
                const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                                  / (double)SDL_GetPerformanceFrequency();
                sum += ms;
                if (ms < mn) mn = ms;
                if (ms > mx) mx = ms;
            }
            printf("FRAMEPERF|frames=%d|size=%dx%d|min=%.3fms|mean=%.3fms|max=%.3fms|rain=%d\n",
                   nf, dw, dh, mn, sum / nf, mx, g_fx.rain_fx ? 1 : 0);
        }
    } else if (!strcmp(cmd, "shrouddarktest")) {
        /* SYNTHETIC: photograph the blended DARK pass, which TD's engine can never
           feed organically (see shroud_test_darken's comment). Local projection only;
           the next tick's fetch restores truth. */
        shroud_test_darken();
        printf("SHROUDDARKTEST|clear cells reclassified DARK for the next frame only\n");
    } else if (!strcmp(cmd, "expectshroud")) {
        /* expectshroud MINHIDDEN MINCLEAR -- fails the script when the map is not
           actually shrouded (or not actually explored where it must be). */
        int minh = 0, minc = 0;
        if (sscanf(arg, "%d %d", &minh, &minc) == 2) {
            int hidden = 0, dark = 0, clear = 0;
            shroud_counts(&hidden, &dark, &clear);
            const bool ok = g_shroudValid && hidden >= minh && clear >= minc;
            printf("EXPECTSHROUD|want hidden>=%d clear>=%d|have hidden=%d dark=%d "
                   "clear=%d valid=%d|%s\n",
                   minh, minc, hidden, dark, clear, g_shroudValid, ok ? "PASS" : "FAIL");
            if (!ok) g_scriptFails++;
        } else { printf("SCRIPT|expectshroud wants MINHIDDEN MINCLEAR\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "repairmode")) {
        /* THE PANEL'S REPAIR LATCH, FROM A SCRIPT, because nothing else in the script
           language can reach it. The repair button lives on the sidebar and the only
           caller of sb_click is the SDL event loop, which a --script run never enters, so
           the one gesture that starts a building repairing was untestable and the wrench
           shipped without a gate. Same kind of instrument as cursor3dstate: a way to put
           a state on screen that no shipped mission can be relied on to reach on cue.
           It goes THROUGH sb_toggle_repair rather than writing the flag, so the latch,
           the engine's own REPAIR_START request and the printed line are the real ones,
           and a build where the panel's repair mode is broken cannot pass by this door. */
        int on = 1;
        if (!arg || sscanf(arg, "%d", &on) != 1) on = 1;
        if ((on != 0) != g_sbRepairOn) sb_toggle_repair();
        printf("REPAIRMODE|%d\n", g_sbRepairOn ? 1 : 0);
    } else if (!strcmp(cmd, "sellmode")) {
        /* THE PANEL'S SELL LATCH, FROM A SCRIPT, for the same reason as repairmode above:
           the sell button is a sidebar click and a --script run never enters the event
           loop. Through sb_toggle_sell, so the latch, the engine's SELL_START request and
           the printed line are the real ones. With the latch on, lclickobj on an owned
           building is the sale. */
        int on = 1;
        if (!arg || sscanf(arg, "%d", &on) != 1) on = 1;
        if ((on != 0) != g_sbSellOn) sb_toggle_sell();
        printf("SELLMODE|%d\n", g_sbSellOn ? 1 : 0);
    } else if (!strcmp(cmd, "powermode")) {
        /* THE PANEL'S POWER LATCH, FROM A SCRIPT, as repairmode and sellmode are: the
           same steps the lightning-bolt button takes (cnc_sidebar.h, SBH_POWER). glyph=1
           says the Enhanced HUD's power icon is the pointer; glyph=0 says the world
           pointer is drawn, so power mode always has a pointer on the map. */
        int on = 1;
        if (!arg || sscanf(arg, "%d", &on) != 1) on = 1;
        if ((on != 0) != g_sbPowerOn) {
            g_sbPowerOn = !g_sbPowerOn;
            if (g_sbPowerOn && g_sb.Unselect) g_sb.Unselect();
            g_sbRepairOn = g_sbSellOn = false;
            sb_cancel_placement();
            if (g_sb.StructureReq) g_sb.StructureReq(INPUT_STRUCTURE_CANCEL, 0, 0);
        }
        printf("POWERMODE|%d|glyph=%d\n", g_sbPowerOn ? 1 : 0, eh_power_glyph_is_pointer() ? 1 : 0);
    } else if (!strcmp(cmd, "hurtobj")) {
        /* hurtobj TYPE[:HOUSE] [N] -- 1000 points of HE on the cell under a named object,
           through the engine's own DEBUG_REQUEST_KILL_OBJECT. GATE ONLY. It exists because
           nothing else in the script language can damage a building on a skirmish map,
           and a repair cannot be tested without one: Can_Repair refuses a building at
           full strength, so the REPAIR order is never even queued.

           IN A MATCH THIS IS A DESYNC BY CONSTRUCTION unless every peer's script runs it
           on the same engine tick, because it changes one machine's world directly. That
           is what the loopback repair test does, on purpose: both scripts hurt the same
           building at the same tick, and the hashes going on agreeing afterwards is part
           of what the test proves. It is not refused in a match for exactly that reason;
           the cheat switches are, because they act on one machine only. */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            int px = 0, py = 0;
            if (oi < 0) {
                printf("HURTOBJ|%s|MISSING\n", objlab(type, nth));
                g_scriptFails++;
            } else if (!BrainDebug) {
                printf("HURTOBJ|%s|NO DEBUG EXPORT\n", objlab(type, nth));
                g_scriptFails++;
            } else if (!engine_pixels_for_cell(g_objects[oi].cx, g_objects[oi].cy, &px, &py)) {
                printf("HURTOBJ|%s|cell=%d,%d|REJECTED by the engine view\n",
                       objlab(type, nth), g_objects[oi].cx, g_objects[oi].cy);
                g_scriptFails++;
            } else {
                BrainDebug(DEBUG_REQUEST_KILL_OBJECT, 0, "", px, py, false, false);
                printf("HURTOBJ|%s|id=%d|cell=%d,%d|str-before=%d/%d\n", objlab(type, nth),
                       g_objects[oi].id, g_objects[oi].cx, g_objects[oi].cy,
                       g_objects[oi].str, g_objects[oi].maxstr);
            }
        } else { printf("SCRIPT|hurtobj wants TYPE [N]\n"); g_scriptFails++; }
        fflush(stdout);
    } else if (!strcmp(cmd, "hurtcell")) {
        /* hurtcell X Y -- hurtobj's 1000 points of HE on one CELL rather than under an
           object's origin. GATE ONLY, a desync in a match for hurtobj's reason. Two things
           need it: a building that does not stand on its own top-left cell (most civilian
           houses block only part of their footprint, and hurtobj aimed there hits nothing),
           and a wall, which is no object at all: on a cell holding no object the engine's
           debug request knocks the wall down one level (Debug_Kill_Unit's Reduce_Wall). */
        int hx = -1, hy = -1, px = 0, py = 0;
        if (sscanf(arg, "%d %d", &hx, &hy) != 2) {
            printf("SCRIPT|hurtcell wants X Y\n"); g_scriptFails++;
        } else if (!BrainDebug) {
            printf("HURTCELL|%d,%d|NO DEBUG EXPORT\n", hx, hy); g_scriptFails++;
        } else if (!engine_pixels_for_cell(hx, hy, &px, &py)) {
            printf("HURTCELL|%d,%d|REJECTED by the engine view\n", hx, hy); g_scriptFails++;
        } else {
            BrainDebug(DEBUG_REQUEST_KILL_OBJECT, 0, "", px, py, false, false);
            printf("HURTCELL|%d,%d|frame=%d\n", hx, hy, g_engineFrame);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "spawnobj")) {
        /* spawnobj TYPE X Y [enemy] -- the engine's own debug spawn (DEBUG_REQUEST_SPAWN_OBJECT,
           Debug_Spawn_Unit) of a TYPE for the player, or for the strongest other house, on
           cell X,Y or the nearest free one. GATE ONLY, a desync in a match for hurtobj's
           reason. It exists to stage a fight the mission does not: a flamethrower beside a
           tree, a launcher in range of a building. */
        char type[32] = {0}, who[16] = {0};
        int sx = -1, sy = -1, px = 0, py = 0;
        if (sscanf(arg, "%31s %d %d %15s", type, &sx, &sy, who) < 3) {
            printf("SCRIPT|spawnobj wants TYPE X Y [enemy]\n"); g_scriptFails++;
        } else if (!BrainDebug) {
            printf("SPAWNOBJ|%s|NO DEBUG EXPORT\n", type); g_scriptFails++;
        } else if (!engine_pixels_for_cell(sx, sy, &px, &py)) {
            printf("SPAWNOBJ|%s|%d,%d|REJECTED by the engine view\n", type, sx, sy); g_scriptFails++;
        } else {
            BrainDebug(DEBUG_REQUEST_SPAWN_OBJECT, 0, type, px, py, false, !strcmp(who, "enemy"));
            printf("SPAWNOBJ|%s|%d,%d|%s|frame=%d\n", type, sx, sy,
                   !strcmp(who, "enemy") ? "enemy" : "player", g_engineFrame);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "storeore")) {
        /* storeore HOUSE AMOUNT -- AMOUNT credits of ore into HOUSE's store as a harvest
           unloads it (up to its capacity), or spent from it when negative, through the brain's
           OpenCNC3D_Store_Ore. GATE ONLY, a desync in a match for hurtobj's reason. It exists
           for the Ore Silo, whose fill is the house's stored ore against its capacity: no
           mission fills a store on cue. */
        char house[32] = {0};
        int amount = 0;
        if (!arg || sscanf(arg, "%31s %d", house, &amount) != 2) {
            printf("SCRIPT|storeore wants HOUSE AMOUNT\n"); g_scriptFails++;
        } else if (!BrainStoreOre) {
            printf("STOREORE|%s|NO BRAIN EXPORT\n", house); g_scriptFails++;
        } else {
            const int now = BrainStoreOre(house, amount);
            printf("STOREORE|%s|amount=%d|stored=%d\n", house, amount, now);
            if (now < 0) g_scriptFails++;
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "hurtunit")) {
        /* hurtunit TYPE[:HOUSE] [N] [DAMAGE] -- DAMAGE (default 1000) points of HE to the
           unit, aircraft or infantry itself, through the brain's OpenCNC3D_Hurt_Object. GATE ONLY, and a
           desync in a match for hurtobj's reason. It exists for the aircraft: hurtobj hits
           the occupier of a cell, and a craft in flight occupies none. */
        char type[32] = {0};
        int nth = 0, dmg = 1000;
        if (sscanf(arg, "%31s %d %d", type, &nth, &dmg) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0) {
                printf("HURTUNIT|%s|MISSING\n", objlab(type, nth));
                g_scriptFails++;
            } else if (!BrainHurtObject) {
                printf("HURTUNIT|%s|NO BRAIN EXPORT\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const SimObject& o = g_objects[oi];
                /* Red Alert defines RTTI_AIRCRAFT=1 and RTTI_UNIT=28; the
                   Tiberian Dawn probe uses 5 and 3. These are brain enum
                   values, so the test hook must send the active brain's. */
                const int rtti = brain_rtti_of(o.kind);
                const bool ok = rtti >= 0 && BrainHurtObject(rtti, o.id, dmg);
                printf("HURTUNIT|%s|id=%d|kind=%d|alt=%d|str-before=%d/%d|%s\n",
                       objlab(type, nth), o.id, (int)o.kind, o.alt, o.str, o.maxstr,
                       ok ? "hit" : "REFUSED");
                if (!ok) g_scriptFails++;
            }
        } else { printf("SCRIPT|hurtunit wants TYPE [N] [DAMAGE]\n"); g_scriptFails++; }
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_14_wrenchdump(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "wrenchdump")) {
        /* TWO LISTS, deliberately. The second is every wrench the NEXT frame will draw,
           from the same collector the draw pass uses, so it cannot claim an undrawn one.
           The first is every building carrying either engine bit whether it draws or not,
           because "repairing, blinked off this instant" and "not repairing at all" are
           different states and a gate that cannot tell them apart cannot test the blink. */
        const std::vector<WrenchQuad> qs = collect_wrenches();
        /* THE MODEL, ITS SHAPE AND THE CLOCK'S ANSWER THIS FRAME. mesh is CUR05 out of
           the pack (-1 = this pack has none and the sprite fallback is what draws);
           frame is what c3d_anim_frame says for the wrench's own state row and face is
           what c3d_spin_face makes of it, both computed here the way the draw computes
           them so a gate can separate "the law is wrong" from "the draw ignores it" --
           the drawn facing comes out of draw_mesh, further down. tris/opaque/cutout and
           the box are read off the baked mesh, so the shape this feature claims for CUR05
           -- and in particular the ONE cutout triangle the building draw deliberately
           leaves out -- is a measurement rather than an assertion. */
        const int wmesh = c3d_wrench_mesh();
        const int wframe = wrench_anim_frame();
        int wtris = 0, wop = 0, wcut = 0;
        float bx0 = 0, bx1 = 0, by0 = 0, by1 = 0, bz0 = 0, bz1 = 0;
        if (wmesh >= 0 && wmesh < (int)g_pack.mesh.size()) {
            const PackMesh& wm = g_pack.mesh[wmesh];
            wtris = (int)wm.tris.size();
            bx0 = by0 = bz0 =  1e9f;
            bx1 = by1 = bz1 = -1e9f;
            for (size_t t = 0; t < wm.tris.size(); t++) {
                if (wm.tris[t].mode == MODE_OPAQUE) wop++;
                else if (wm.tris[t].mode == MODE_CUTOUT) wcut++;
                for (int v = 0; v < 3; v++) {
                    const PackVert& pv = wm.tris[t].v[v];
                    if (pv.x < bx0) bx0 = pv.x;   if (pv.x > bx1) bx1 = pv.x;
                    if (pv.y < by0) by0 = pv.y;   if (pv.y > by1) by1 = pv.y;
                    if (pv.z < bz0) bz0 = pv.z;   if (pv.z > bz1) bz1 = pv.z;
                }
            }
        }
        printf("WRENCHDUMP-BEGIN art=%d mesh=%d count=%zu frames=%d frame=%d face=%d "
               "tris=%d opaque=%d cutout=%d box=%.0fx%.0fx%.0f\n",
               g_doswrenchHave ? 1 : 0, wmesh, qs.size(),
               C3D_STATE[C3D_WRENCH_STATE][2], wframe,
               c3d_spin_face(C3D_WRENCH_CODE, wframe),
               wtris, wop, wcut,
               (wtris > 0) ? (bx1 - bx0) : 0.0f,
               (wtris > 0) ? (by1 - by0) : 0.0f,
               (wtris > 0) ? (bz1 - bz0) : 0.0f);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            if (!o.repairing && !o.wrench) continue;
            printf("WRENCH|%s|%s|id=%d|repairing=%d|wrench=%d|str=%d/%d\n",
                   o.type, o.house, o.id, o.repairing, o.wrench, o.str, o.maxstr);
        }
        /* WORLD quantities, like hbdump's: two runs at different camera distances must
           print identical numbers here, which is the proof this is world space. top is
           the building's roof off its own model and base the height of the slab's
           underside above the wrench's anchor, both in cells, so a gate can assert the
           lift against the two numbers it was chosen from rather than recompute them. */
        for (size_t i = 0; i < qs.size(); i++) {
            const SimObject& o = g_objects[qs[i].idx];
            printf("WRENCHQUAD|%s|id=%d|dimw=%d|x0=%.4f|x1=%.4f|y0=%.4f|y1=%.4f|z=%.4f"
                   "|top=%.4f|base=%.4f\n",
                   o.type, o.id, o.dimw, qs[i].x0, qs[i].x1, qs[i].y0, qs[i].y1, qs[i].z,
                   qs[i].top, qs[i].base);
        }
        /* WHAT THE LAST FRAME ACTUALLY DREW, out of draw_mesh's own witnesses. This is
           the leg a dead or reversed animation cannot survive: `face` is the DirType the
           draw was handed and yaw is the angle facing_rot turned it into, in degrees
           clockwise, so a build that stopped spending the facing prints a constant here
           whatever c3d_spin_face computes above. Empty until a frame has been drawn. */
        for (size_t i = 0; i < g_wrenchDrawn.size(); i++) {
            const WrenchDraw& d = g_wrenchDrawn[i];
            float deg = -atan2f(d.yaws, d.yawc) * 180.0f / (float)M_PI;
            if (deg < 0.0f) deg += 360.0f;
            printf("WRENCH3D|%s|id=%d|mesh=%d|face=%d|yawdeg=%.2f"
                   "|ax=%.4f|az=%.4f|ay=%.4f\n",
                   d.type, d.id, d.mesh, d.face, deg, d.ax, d.az, d.ay);
        }
        printf("WRENCHDUMP-END\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "primarydump")) {
        /* TWO LISTS, the wrenchdump shape and for the same reason. The second is every
           label the NEXT frame will draw, from the collector the draw pass itself uses, so
           it cannot claim an undrawn one. The first is every building the brain says is
           primary whether it draws or not, because "primary but not selected" and "not
           primary" are different states and a gate that cannot tell them apart cannot test
           the selected-only rule at all.

           The rectangle is printed in whole screen pixels so a gate can crop a shot on the
           frame's own answer instead of on a hard-coded box that drifts with the camera. */
        const std::vector<PrimLabel> ls = collect_primary_labels(fbw, fbh);
        printf("PRIMARYDUMP-BEGIN font=%d plate=%dx%d count=%zu\n",
               g_primTex ? 1 : 0, g_primW, g_primH, ls.size());
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            if (!o.primary) continue;
            printf("PRIMARY-FLAG|%s|%s|id=%d|primary=%d|sel=%d\n",
                   o.type, o.house, o.id, o.primary, is_selected(o) ? 1 : 0);
        }
        for (size_t i = 0; i < ls.size(); i++) {
            const SimObject& o = g_objects[ls[i].idx];
            printf("PRIMARY|%s|id=%d|zoom=%.1f|rect=%d,%d,%d,%d\n",
                   o.type, o.id, ls[i].zoom,
                   (int)ls[i].x0, (int)ls[i].y0, (int)ls[i].x1, (int)ls[i].y1);
        }
        printf("PRIMARYDUMP-END\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "gapringdump")) {
        /* THE GAP GENERATOR'S RANGE RING (draw_gap_rings, dos2d_gap_rings). The brain's
           radius, every Gap Generator and Mobile Gap Generator on the field with its owner
           and selection, then each ring the LAST frame drew (so draw one first: `shot` or
           `frames 1`) with sixteen of its points in window pixels. Last, for each ring, the
           engine's own jam against it: the cells the player's generators jam
           (CellClass::Is_Jamming, GAME_STATE_SHROUD), split by whether their centre lies
           inside the ring, and the cells inside it that are not jammed. */
        printf("GAPRING-BEGIN mode=%s radius=%d export=%d count=%zu\n",
               g_fx.dos_classic ? "classic" : "3d", gap_radius_cells(), BrainGapRadius ? 1 : 0,
               g_gapRingRecs.size());
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!((o.kind == K_BUILDING && !strcmp(o.type, "GAP"))
                  || (o.kind == K_UNIT && !strcmp(o.type, "MGG")))) continue;
            printf("GAPRING-OBJ|%s|%s|id=%d|sel=%d|mine=%d|ex=%.3f|ez=%.3f|wx=%.3f|wz=%.3f\n",
                   o.type, o.house, o.id, is_selected(o) ? 1 : 0, is_players(o) ? 1 : 0,
                   o.ex, o.ez, o.wx, o.wz);
        }
        (void)cell_is_visible(0, 0);          /* fetches this tick's shroud state */
        for (size_t i = 0; i < g_gapRingRecs.size(); i++) {
            const GapRingRec& q = g_gapRingRecs[i];
            printf("GAPRING|%s|id=%d|classic=%d|cx=%.3f|cz=%.3f|r=%.3f|pts=",
                   q.type, q.id, q.classic, q.cx, q.cz, q.r);
            for (int k = 0; k < 16; k++) printf("%s%.1f,%.1f", k ? ";" : "", q.col[k], q.row[k]);
            printf("\n");
            if (!g_shroudOk) { printf("GAPJAM|%s|id=%d|NO SHROUD STATE\n", q.type, q.id); continue; }
            const CNCShroudStruct* sh = (const CNCShroudStruct*)&g_gateShroudBuf[0];
            int jamIn = 0, jamOut = 0, discFree = 0, disc = 0;
            for (int y = 0; y < g_shH; y++)
                for (int x = 0; x < g_shW; x++) {
                    const float dx = (float)(g_shX + x) + 0.5f - q.cx;
                    const float dz = (float)(g_shY + y) + 0.5f - q.cz;
                    const bool in = sqrtf(dx * dx + dz * dz) <= q.r + 0.001f;
                    const bool jam = sh->Entries[y * g_shW + x].IsJamming;
                    disc += in ? 1 : 0;
                    if (jam && in) jamIn++;
                    else if (jam) jamOut++;
                    else if (in) discFree++;
                }
            printf("GAPJAM|%s|id=%d|jammed_inside=%d|jammed_outside=%d|inside_not_jammed=%d|inside=%d\n",
                   q.type, q.id, jamIn, jamOut, discFree, disc);
        }
        printf("GAPRING-END\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "rangeringdump")) {
        /* THE WEAPON RANGE OUTLINES (draw_range_rings, dos2d_range_rings). First every object
           that is selected, or is a launcher or a structure, with what the brain says of its
           weapons (range, firing-centre offset and muzzle, primary and secondary; -9 without
           the export), then each outline the LAST frame drew (so draw one first: `shot` or
           `frames 1`) with what it measured of its own drawn points: the clock and the
           dashes' angle (phase, radians), how many dashes, the nearest and furthest drawn
           point from the centre and the drawn point nearest each compass direction (rdir,
           cells; adir, degrees off it), and sixteen dash middles in world cells (wpts) and
           window pixels (pts), with the middles of the gaps after them (gpts). The head
           carries the clock now, the turn's length and the tactical view's rectangle in
           window pixels (band_view_rect), outside which the ring is hidden by the bar. */
        float rv0 = 0.0f, rv1 = 0.0f, rv2 = 0.0f, rv3 = 0.0f;
        band_view_rect(fbw, fbh, &rv0, &rv1, &rv2, &rv3);
        printf("RANGERING-BEGIN mode=%s export=%d count=%zu clock=%.5f turn=%.1f hz=%.2f duty=%.3f"
               " view=%.0f,%.0f,%.0f,%.0f\n",
               g_fx.dos_classic ? "classic" : "3d", BrainWeaponRange ? 1 : 0, g_rangeRingRecs.size(),
               range_ring_clock(), RANGE_RING_TURN_SEC, (double)m3inf_tick_hz(),
               (double)RANGE_RING_DUTY, rv0, rv1, rv2, rv3);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!is_selected(o) && !range_ring_launcher(o) && o.kind != K_BUILDING) continue;
            const int rtti = range_rtti_of(o);
            int rg[2] = { -9, -9 }, fdx[2] = { 0, 0 }, fdy[2] = { 0, 0 }, mz[2] = { 0, 0 };
            for (int w = 0; w < 2; w++)
                if (BrainWeaponRange && rtti >= 0)
                    rg[w] = BrainWeaponRange(rtti, o.id, w, &fdx[w], &fdy[w], &mz[w]);
            printf("RANGERING-OBJ|%s|%s|kind=%d|id=%d|sel=%d|mine=%d|ex=%.3f|ez=%.3f|wx=%.3f|wz=%.3f"
                   "|range0=%d|fdx0=%d|fdy0=%d|muzzle0=%d|range1=%d|muzzle1=%d\n",
                   o.type, o.house, (int)o.kind, o.id, is_selected(o) ? 1 : 0, is_players(o) ? 1 : 0,
                   o.ex, o.ez, o.wx, o.wz, rg[0], fdx[0], fdy[0], mz[0], rg[1], mz[1]);
        }
        for (size_t i = 0; i < g_rangeRingRecs.size(); i++) {
            const RangeRingRec& q = g_rangeRingRecs[i];
            printf("RANGERING|%s|kind=%d|id=%d|classic=%d|range=%d|muzzle=%d|cx=%.3f|cz=%.3f|r=%.4f"
                   "|clock=%.5f|phase=%.6f|dashes=%d|rmin=%.4f|rmax=%.4f|rdir=",
                   q.type, q.kind, q.id, q.classic, q.range, q.muzzle, q.cx, q.cz, q.r,
                   q.clock, q.phase, q.dashes, q.rmin, q.rmax);
            for (int k = 0; k < 8; k++) printf("%s%.4f", k ? ";" : "", q.rdir[k]);
            printf("|adir=");
            for (int k = 0; k < 8; k++) printf("%s%.2f", k ? ";" : "", q.adir[k]);
            printf("|wpts=");
            for (int k = 0; k < 16; k++) printf("%s%.4f,%.4f", k ? ";" : "", q.wx[k], q.wz[k]);
            printf("|pts=");
            for (int k = 0; k < 16; k++) printf("%s%.1f,%.1f", k ? ";" : "", q.col[k], q.row[k]);
            printf("|gpts=");
            for (int k = 0; k < 16; k++) printf("%s%.1f,%.1f", k ? ";" : "", q.gcol[k], q.grow[k]);
            printf("\n");
        }
        printf("RANGERING-END\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "groupdump")) {
        /* THE CONTROL-GROUP DIGITS, in the primarydump shape. First every object the brain
           puts in a group or that is selected, drawn or not, so "in a group but not
           selected" and "selected in no group" can both be told from a missing digit. Then
           every digit: in the 3D modes from the collector the NEXT frame draws with, in
           Classic from what the LAST Classic frame drew, so a Classic script draws a frame
           (`shot` or `frames 1`) before asking. */
        const bool classic = g_fx.dos_classic != 0;
        std::vector<GroupDigit> ds;
        if (!classic) ds = collect_group_digits(fbw, fbh);
        printf("GROUPDUMP-BEGIN mode=%s atlas=%d frame=%dx%d count=%zu\n",
               classic ? "classic" : "3d", grp_atlas() ? 1 : 0, g_grpW, g_grpH,
               classic ? g_dos2dGroupRecs.size() : ds.size());
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.group < 0 && !is_selected(o)) continue;
            printf("GROUP-OBJ|%s|%s|id=%d|group=%d|sel=%d\n",
                   o.type, o.house, o.id, o.group, is_selected(o) ? 1 : 0);
        }
        if (classic) {
            for (size_t i = 0; i < g_dos2dGroupRecs.size(); i++) {
                const Dos2DGroupRec& r = g_dos2dGroupRecs[i];
                printf("GROUP-DIGIT|%s|id=%d|group=%d|digit=%d|rect=%d,%d,%d,%d\n",
                       r.type, r.id, r.group, r.digit,
                       (int)r.x0, (int)r.y0, (int)r.x1, (int)r.y1);
            }
        } else {
            for (size_t i = 0; i < ds.size(); i++) {
                const SimObject& o = g_objects[ds[i].idx];
                printf("GROUP-DIGIT|%s|id=%d|group=%d|digit=%d|zoom=%.1f|rect=%d,%d,%d,%d\n",
                       o.type, o.id, o.group, ds[i].digit, ds[i].zoom,
                       (int)ds[i].x0, (int)ds[i].y0, (int)ds[i].x1, (int)ds[i].y1);
            }
        }
        printf("GROUPDUMP-END\n");
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_15_spydump(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "spydump")) {
        /* WHAT A SPY SHOWS (spyinfo_mod.h). First every building that carries anything to
           show, drawn or not, with the brain's own numbers; then what was drawn: in the 3D
           modes from the collector the NEXT frame draws with, in Classic from what the LAST
           Classic frame drew, so a Classic script draws a frame before asking. */
        const bool classic = g_fx.dos_classic != 0;
        if (!classic) {
            const std::vector<Spy3D> ds = collect_spy_3d(fbw, fbh);
            g_spyRecs.clear();
            for (size_t i = 0; i < ds.size(); i++) g_spyRecs.push_back(ds[i].rec);
        }
        printf("SPYDUMP-BEGIN mode=%s atlas=%d frame=%dx%d count=%zu\n",
               classic ? "classic" : "3d", spy_atlas() ? 1 : 0, g_spyW, g_spyH, g_spyRecs.size());
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            if (!o.spied && !o.fake && o.powpip < 0) continue;
            printf("SPY-OBJ|%s|%s|id=%d|sel=%d|spied=%d|fake=%d|prod=%s|money=%d|powpip=%d\n",
                   o.type, o.house, o.id, is_selected(o) ? 1 : 0, o.spied, o.fake,
                   o.spyprod[0] ? o.spyprod : "-", o.spymoney, o.powpip);
        }
        for (size_t i = 0; i < g_spyRecs.size(); i++) {
            const SpyRec& r = g_spyRecs[i];
            printf("SPY-DRAWN|%s|id=%d|spied=%d|fake=%d|prod=%s|money=%s|powpips=%d|powframe=%d"
                   "|decoy=%d|rect=%d,%d,%d,%d\n",
                   r.type, r.id, r.spied, r.fake, r.prod[0] ? r.prod : "-",
                   r.money[0] ? r.money : "-", r.powpips, r.powframe, r.decoy,
                   (int)r.x0, (int)r.y0, (int)r.x1, (int)r.y1);
        }
        /* Every house's money as the HOUSE| line gives it (credits and stored ore, which
           HouseClass::Available_Money adds), read apart from the OBJ line's spymoney= so a
           gate can hold the two against each other. */
        for (std::map<std::string, HouseStore>::const_iterator hi = g_houseStore.begin();
             hi != g_houseStore.end(); ++hi)
            printf("SPY-HOUSE|%s|credits=%d|tiberium=%d\n", hi->first.c_str(),
                   hi->second.credits, hi->second.tiberium);
        printf("SPYDUMP-END\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "spyinfo")) {
        /* spyinfo 0|1 -- what a spy shows, off or on: a gate's control leg */
        g_spyOn = atoi(arg) != 0;
        printf("SPYINFO|%s\n", g_spyOn ? "on" : "off");
    } else if (!strcmp(cmd, "groupdigits")) {
        /* groupdigits 0|1 -- the control-group digits off or on, for a gate that pictures
           the same frame both ways and finds the digit by difference. */
        g_grpOn = atoi(arg) != 0;
        printf("GROUPDIGITS|%s\n", g_grpOn ? "on" : "off");
    } else if (!strcmp(cmd, "hbdump")) {
        /* Every bar the NEXT frame will draw, with the engine arithmetic shown. The
           same collector feeds the draw pass, so this cannot claim an undrawn bar. */
        hb_hover_find(fbw, fbh);
        const std::vector<HBar> bars = collect_health_bars(fbw, fbh);
        printf("HBDUMP-BEGIN count=%zu\n", bars.size());
        for (size_t i = 0; i < bars.size(); i++) {
            const SimObject& o = g_objects[bars[i].idx];
            const unsigned ratio = hb_ratio256(o.str, o.maxstr);
            const char* colour = ratio < 0x3F ? "RED" : ratio < 0x7F ? "YELLOW" : "GREEN";
            /* WORLD quantities now, because that is what the bar is. Two runs at
               different camera distances must print IDENTICAL numbers here: that is
               the proof it is world-space and not screen-space. */
            printf("HB|%s|%s|str=%d/%d|ratio=0x%02X|colour=%s|sel=%d|dimw=%d|"
                   "x0=%.4f|x1=%.4f|z=%.4f|y0=%.4f|yfill=%.4f|ytop=%.4f|hscale=%.4f\n",
                   o.type, o.house, o.str, o.maxstr, ratio, colour,
                   is_selected(o) ? 1 : 0, o.dimw,
                   bars[i].x0, bars[i].x1, bars[i].z,
                   bars[i].yBot, bars[i].yFill, bars[i].yTop, hb_height_scale());
        }
        printf("HBDUMP-END\n");
    } else if (!strcmp(cmd, "obj")) {
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0) { printf("OBJ|%s|MISSING\n", objlab(type, nth)); }
            else {
                const SimObject& o = g_objects[oi];
                /* THE FIELD LIST HERE IS A CONTRACT, not a convenience. Gates match this
                   line anchored to its end, so appending anything silently turns their
                   assertions into no-ops: adding three cloak fields for one debugging
                   session took G82's subject-held-still count from 8 to 4 while every
                   pixel measurement it makes still passed. Anything new that a gate needs
                   to see about an object goes on a line of its own. */
                printf("OBJ|%s|%s|%s|cell=%d,%d|str=%d/%d|mission=%s|face=%d\n",
                       objlab(type, nth), kind_name(o.kind), o.house, o.cx, o.cy,
                       o.str, o.maxstr, o.mission, o.face);
            }
        }
    } else if (!strcmp(cmd, "expectgone")) {
        /* "This object is no longer in the world." Use the #ID spec form: an nth-index
           cannot say this, because the index just slides onto the next survivor. */
        char type[32] = {0};
        if (sscanf(arg, "%31s", type) == 1) {
            const int oi = find_object(type, 0);
            printf("EXPECTGONE|%s|%s\n", type,
                   oi < 0 ? "PASS gone from the object list" : "FAIL still present");
            if (oi >= 0) {
                const SimObject& o = g_objects[oi];
                printf("EXPECTGONE|%s|still at cell=%d,%d|str=%d/%d|mission=%s\n",
                       type, o.cx, o.cy, o.str, o.maxstr, o.mission);
                g_scriptFails++;
            }
        } else { printf("SCRIPT|expectgone wants TYPE[:HOUSE]#ID\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "funpark")) {
        /* funpark [WANT]: the brain's Funpark mode (OpenCNC3D_Funpark_State), printed as
           its parts. WANT 1 asserts the mode is on and the player's colours are the light
           blue 1995 gave the Funpark player, in the engine's table and in the 3D modes'
           livery; WANT 0 asserts the mode is off and the player wears its side's colour. */
        int want = -1;
        sscanf(arg, "%d", &want);
        if (!BrainFunparkState) {
            printf("FUNPARK|the brain has no OpenCNC3D_Funpark_State|FAIL\n");
            g_scriptFails++;
        } else {
            const int st = BrainFunparkState();
            const int jur = st & 1, things = (st >> 1) & 1, nod = (st >> 2) & 1;
            const int remap = (st >> 8) & 0xFF, level = (st >> 16) & 0xFF;
            static const char* const REMAPS[] = { "Gold", "Red", "LtBlue", "Orange",
                                                  "Green", "Blue", "None" };
            /* and what the 3D modes paint the player's house with, which is a separate
               question: the engine's table is what Classic draws, the livery is what N64
               and Enhanced draw (funpark_livery_seat) */
            const int paint = livery_of_house(g_playerHouse);
            const bool ok = want < 0 ? true
                          : want ? (jur && things && remap == 2 && level == 98 && paint == 1)
                                 : (!jur && !things && paint < 0);
            printf("FUNPARK|jurassic=%d|thingies=%d|actlike=%s|remap=%s|buildlevel=%d"
                   "|player=%s|paint=%s%s\n",
                   jur, things, nod ? "Nod" : "GDI", remap < 7 ? REMAPS[remap] : "other",
                   level, g_playerHouse, paint >= 0 && paint < LIVERY_COUNT ? LIVERY_NAME[paint]
                   : "side", want < 0 ? "" : ok ? "|PASS" : "|FAIL");
            if (!ok) g_scriptFails++;
        }
    } else if (!strcmp(cmd, "count")) {
        char type[32] = {0};
        int want = -1;
        const int got = sscanf(arg, "%31s %d", type, &want);
        const int have = count_objects(type);
        if (got >= 2) {
            printf("COUNT|%s|want=%d|have=%d|%s\n", type, want, have,
                   want == have ? "PASS" : "FAIL");
            if (want != have) g_scriptFails++;
        } else {
            printf("COUNT|%s|have=%d\n", type, have);
        }
    } else if (!strcmp(cmd, "expecttar")) {
        /* The only honest proof that an ATTACK order took: the selected object's TarCom.
           tarcell is a raw engine CELL, which is y*128+x under MEGAMAPS. */
        int cx, cy;
        if (!strcmp(arg, "none")) {
            const bool ok = (g_selTar < 0);
            printf("EXPECTTAR|want=none|have=%d|nav=%d|%s\n",
                   g_selTar, g_selNav, ok ? "PASS" : "FAIL");
            if (!ok) g_scriptFails++;
        } else if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            const int want = cy * g_brainStride + cx;
            const bool ok = (g_selTar == want);
            printf("EXPECTTAR|want=%d,%d(cell %d)|have=cell %d (%d,%d)|nav=%d|%s\n",
                   cx, cy, want, g_selTar,
                   g_selTar >= 0 ? g_selTar % g_brainStride : -1,
                   g_selTar >= 0 ? g_selTar / g_brainStride : -1,
                   g_selNav, ok ? "PASS" : "FAIL");
            if (!ok) g_scriptFails++;
        } else { printf("SCRIPT|expecttar wants CELLX CELLY\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "takeover")) {
        /* takeover PID -- hand one player's house to the computer, which is what the
           lobby's AI TAKEOVER checkbox does to a seat that walks out of a match. The
           verb exists because the match path needs a second peer and a real departure
           before it can be reached at all, and the ENGINE half of it -- does the house stop being human, does
           it start playing -- is a plain single-player question. 0 is this machine's own
           player; a network seat is its index plus one, the same key the departure
           block uses.

           The before and after are both read back off the brain rather than assumed, so
           a build whose export went missing reads was=-1 and fails rather than printing
           a confident ok=0 that looks like a refusal. */
        const unsigned long long pid = (unsigned long long)(arg && arg[0] ? atoi(arg) : 0);
        if (!BrainPlayerToAI || !BrainPlayerIsAI) {
            printf("TAKEOVER|pid=%llu|NO EXPORT (old TiberianDawn build)\n", pid);
            g_scriptFails++;
        } else {
            const int was = BrainPlayerIsAI(pid);
            const bool ok = BrainPlayerToAI(pid);
            const int now = BrainPlayerIsAI(pid);
            printf("TAKEOVER|pid=%llu|was=%d|ok=%d|now=%d\n", pid, was, ok ? 1 : 0, now);
        }
    } else if (!strcmp(cmd, "say")) {
        /* say TEXT -- the same call the Return key's line makes when it is sent, so a
           gate exercises the real path rather than the transport underneath it. */
        if (arg && arg[0]) {
            snprintf(g_chatBuf, sizeof g_chatBuf, "%s", arg);
            g_chatEntry = true;
            chat_close(true);
        }
    } else if (!strcmp(cmd, "wait")) {
        /* wait MS -- let REAL time pass, which `tick` cannot do.
           Almost everything in this game is measured in engine ticks, and a script can
           step those as fast as the machine allows: 3000 ticks run in about two seconds.
           A few things are deliberately wall-clock instead, because they are about how
           long a PERSON looks at something rather than how long the world runs: the
           victory reveal before the banner, and the banner's own dwell. Without this
           verb those were unreachable by any gate, which is how a timed sequence ends up
           with nothing watching it. */
        const int ms = arg && arg[0] ? atoi(arg) : 0;
        if (ms > 0) {
            const Uint32 t0 = SDL_GetTicks();
            while ((int)(SDL_GetTicks() - t0) < ms) SDL_Delay(5);
        }
        printf("WAIT|ms=%d\n", ms);
        fflush(stdout);
    } else if (!strcmp(cmd, "hud")) {
        /* hud 0|1 -- the DOS bar or the 640 replacement, from a script.
           The HUD switch deliberately does not come from --gfx (see
           game_visuals_default_enhanced), which is right for a player and leaves the
           standalone renderer unable to draw the plate a gate needs to measure against:
           anything anchored to the OPTIONS plate could only be checked by eye. A
           presentation switch, like `walls` and `crates`. */
        sb_set_hud_new(atoi(arg) != 0);
        printf("HUD|new=%d\n", sb_hud_is_new());
        fflush(stdout);
    } else if (!strcmp(cmd, "chatopen")) {
        /* chatopen [TEXT] -- open the typing line and leave it open, with TEXT already
           in it. What Return does, minus the sending, so a picture can be taken of the
           caret and the half typed line. */
        chat_open();
        if (arg && arg[0]) snprintf(g_chatBuf, sizeof g_chatBuf, "%s", arg);
        printf("CHATOPEN|on=%d|chrome=%.1f|hudnew=%d|scale=%d|buf=%s\n",
               g_chatEntry ? 1 : 0, sb_chrome_bottom(), sb_hud_is_new(), sb_scale(),
               g_chatBuf);
        fflush(stdout);
    } else if (!strcmp(cmd, "chatdump")) {
        /* chatdump -- the player's pane, row by row, oldest first. The ROWS line is what
           proves the ten row cap and the thirty second expiry; each line carries the tick
           it was said on so a gate can measure the age it died at. */
        printf("CHAT|rows=%d|frame=%d\n", (int)g_chat.size(), g_engineFrame);
        for (size_t i = 0; i < g_chat.size(); i++)
            printf("CHAT|%d|tick=%d|rgb=%06X|%s\n", (int)i, g_chat[i].tick,
                   g_chat[i].colour & 0xFFFFFFu, g_chat[i].text);
        fflush(stdout);
    } else if (!strcmp(cmd, "roster")) {
        /* roster 0|1 -- open or shut the MAP button's player list.
           The button itself is a sidebar hit, and the probe verb next to it only
           REPORTS hits, so this panel could be dumped as data but never drawn for a
           picture. A presentation switch, like `hud`. */
        g_sbRoster = atoi(arg) != 0;
        printf("ROSTERPANEL|shown=%d\n", g_sbRoster ? 1 : 0);
        fflush(stdout);
    } else if (!strcmp(cmd, "rosterdump")) {
        /* rosterdump -- the MAP button's player list, as data.
           This panel has now been wrong three times in a row and had no gate: it showed
           every player as PLAYER because the lobby's handles were dropped on the way to
           the match, it asked the engine for player ids that exist on no machine in a
           net game, and it sized itself off the COMPUTER count, which is zero in an all
           human room. None of those are visible in a screenshot of a two player game,
           and all three are one line each here. */
        SbRosterRow rr[SB_ROSTER_MAX];
        const int rn = sb_roster_fetch(rr, SB_ROSTER_MAX);
        printf("ROSTER|rows=%d\n", rn);
        for (int i = 0; i < rn; i++)
            printf("ROSTER|%d|name=%s|colour=%d|house=%d|kills=%d|defeated=%d\n",
                   i, rr[i].name, rr[i].colour, rr[i].house, rr[i].kills, rr[i].defeated);
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_16_blowup(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "blowup")) {
        /* blowup PID -- destroy one player's house, the way a surrender or a departure
           without AI Takeover does. 0 is this machine's own player; a network seat is
           its index plus one, the same key the departure block uses. */
        const unsigned long long pid = (unsigned long long)(arg && arg[0] ? atoi(arg) : 0);
        if (!BrainPlayerBlowup) {
            printf("BLOWUP|pid=%llu|NO EXPORT (old TiberianDawn build)\n", pid);
            g_scriptFails++;
        } else {
            const bool ok = BrainPlayerBlowup(pid);
            printf("BLOWUP|pid=%llu|ok=%d\n", pid, ok ? 1 : 0);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "creditsdump")) {
        /* The bank as the engine holds it, the value the readout is printing, and how
           often the credit tick has sounded each way since the world booted. */
        printf("CREDITS|credits=%d|counter=%d|tib=%d|prev=%d|laststep=%+d"
               "|up=%d|down=%d|novoice=%d|silent=%d\n",
               g_sbState.valid ? g_sbState.credits : -1,
               g_sbState.valid ? g_sbState.creditsCounter : -1,
               g_sbState.valid ? g_sbState.tiberium : -1,
               g_cashPrev, g_cashLastStep, g_cashUp, g_cashDown, g_cashNoVoice, g_cashSilent);
        fflush(stdout);
    } else if (!strcmp(cmd, "player")) {
        printf("PLAYER|house=%s|credits=%d|selection=%d|what=%s|mission=%s|nav=%d|tar=%d\n",
               g_playerHouse[0] ? g_playerHouse : "(unknown)", g_playerCredits,
               g_selCount, g_selWhat[0] ? g_selWhat : "-",
               g_selMission[0] ? g_selMission : "-", g_selNav, g_selTar);
    } else if (!strcmp(cmd, "clickcell")) {
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            float col, row;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &col, &row);
            printf("CLICKCELL|cell=%d,%d|screen=%.1f,%.1f\n", cx, cy, col, row);
            do_click(col, row, fbw, fbh, false);
        }
    } else if (!strcmp(cmd, "save")) {
        /* save SLOT [DESCRIPTION...] */
        int sl = -1;
        char desc[64] = {0};
        if (arg && sscanf(arg, "%d", &sl) == 1) {
            const char* sp = strchr(arg, ' ');
            if (sp) snprintf(desc, sizeof desc, "%s", sp + 1);
            if (!game_save_slot(sl, desc)) g_scriptFails++;
        } else { printf("SCRIPT|save wants SLOT [DESCRIPTION]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "load")) {
        int sl = -1;
        if (arg && sscanf(arg, "%d", &sl) == 1) {
            if (!game_load_slot(sl)) g_scriptFails++;
        } else { printf("SCRIPT|load wants SLOT\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "slots")) {
        DS_Slot list[DS_SLOTS];
        const int n = game_slot_list(list, DS_SLOTS);
        for (int k = 0; k < n; k++)
            printf("SLOT|%d|%s|scen=%s|pack=%s|frame=%d|bytes=%u|loadable=%d\n",
                   list[k].slot, list[k].descr, list[k].scen, list[k].pack,
                   list[k].frame, list[k].bytes,
                   ds_slot_loadable(list[k].slot, DS_HOST_WIN64));
        printf("SLOTS|%d occupied of %d\n", n, DS_SLOTS);
        fflush(stdout);
    } else if (!strcmp(cmd, "lclickcell")) {
        /* clickcell's PLAY-path twin. clickcell exercises the picker through do_click and
           never reaches ui_left_click, so it cannot see the sell/repair arms at all --
           which is why nothing caught that walls were unsellable. */
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            float col, row;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &col, &row);
            printf("LCLICKCELL|cell=%d,%d|screen=%.1f,%.1f\n", cx, cy, col, row);
            ui_left_click(col, row, fbw, fbh, false);
        } else {
            printf("SCRIPT|lclickcell wants CX CY\n");
            g_scriptFails++;
        }
    } else if (!strcmp(cmd, "addobj")) {
        /* shift-click on a named object: same aim as clickobj, but adds to the
           selection instead of replacing it. */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("ADDOBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly s = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(s, &c, &r);
                printf("ADDOBJ|%s|screen=%.1f,%.1f\n", objlab(type, nth), c, r);
                do_click(c, r, fbw, fbh, true);
            }
        }
    } else if (!strcmp(cmd, "clickobj")) {
        /* The proof case: aim at a known object's own anchor and require that exact
           object back. Prints EXPECT and GOT so a mismatch is unmissable. */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0) {
                printf("CLICKOBJ|%s|MISSING - no such object in the dump\n", objlab(type, nth));
                g_scriptFails++;
            } else if (!visible(g_objects[oi])) {
                /* Outside the tactical rectangle: the renderer does not draw it, so the
                   picker must not find it either. Not a failure, just not a test case. */
                printf("CLICKOBJ|%s at %d,%d|NOT DRAWN (outside the tactical "
                       "rectangle %d,%d %dx%d) - skipped\n", objlab(type, nth),
                       g_objects[oi].cx, g_objects[oi].cy, g_mapX, g_mapY, g_mapW, g_mapH);
            } else {
                const SimObject want = g_objects[oi];
                const ScreenPoly s = object_screen_poly(want, fbw, fbh, false);
                if (!s.ok) {
                    printf("CLICKOBJ|%s|NO SILHOUETTE (no mesh)\n", objlab(type, nth));
                    g_scriptFails++;
                    return true;
                }
                /* One pixel is not a fair test. Sample a grid across the object's own
                   silhouette and report how much of it actually selects the object: a
                   partial score says "something is drawn in front of the rest of it",
                   which on this map is often the truth rather than a bug. */
                int tried = 0, hit = 0;
                float firstC = -1.0f, firstR = -1.0f;
                int   otherIdx = -1;
                for (int gy = 1; gy <= 5; gy++) {
                    for (int gx = 1; gx <= 5; gx++) {
                        const float c = s.c0 + (s.c1 - s.c0) * (float)gx / 6.0f;
                        const float r = s.r0 + (s.r1 - s.r0) * (float)gy / 6.0f;
                        if (!poly_contains(s, c, r)) continue;
                        if (c < 0 || r < 0 || c > fbw || r > fbh) continue;
                        tried++;
                        const PickInfo pk = pick_at(c, r, fbw, fbh);
                        if (pk.index >= 0 && g_objects[pk.index].id == want.id &&
                            g_objects[pk.index].kind == want.kind) {
                            if (!hit) { firstC = c; firstR = r; }
                            hit++;
                        } else if (otherIdx < 0 && pk.index >= 0) {
                            otherIdx = pk.index;
                        }
                    }
                }
                float col, row;
                poly_centre(s, &col, &row);
                printf("CLICKOBJ|want=%s id=%d cell=%d,%d|silhouette=%.0f,%.0f..%.0f,%.0f"
                       "|hits=%d/%d\n", want.type, want.id, want.cx, want.cy,
                       s.c0, s.r0, s.c1, s.r1, hit, tried);
                if (!tried) {
                    printf("CLICKOBJ|OFFSCREEN - not clickable from this camera\n");
                    printf("CLICKOBJ|FAIL\n");
                    g_scriptFails++;
                    return true;
                }
                if (hit) { col = firstC; row = firstR; }
                if (g_markClicks) { g_marks.push_back(col); g_marks.push_back(row); }
                const PickInfo pk = pick_at(col, row, fbw, fbh);
                print_pick(col, row, pk);
                if (otherIdx >= 0) {
                    const SimObject& q = g_objects[otherIdx];
                    printf("CLICKOBJ|part of the silhouette belongs to %s id=%d cell=%d,%d "
                           "(drawn in front)\n", q.type, q.id, q.cx, q.cy);
                }
                const bool ok = (hit > 0 && pk.index >= 0 &&
                                 g_objects[pk.index].id == want.id &&
                                 g_objects[pk.index].kind == want.kind);
                printf("CLICKOBJ|%s\n", ok ? "PASS" : "FAIL");
                if (!ok) g_scriptFails++;
                g_selected.clear();
                if (pk.index >= 0) select_add(g_objects[pk.index]);
            }
        }
    } else if (!strcmp(cmd, "probe")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) probe_at(c, r, fbw, fbh);
    } else if (!strcmp(cmd, "probecell")) {
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            float col, row;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &col, &row);
            probe_at(col, row, fbw, fbh);
        }
    } else if (!strcmp(cmd, "apronscreen")) {
        /* apronscreen -- every building apron cell the grass claims (the same list
           crush_apron_rects reads), with whether a footprint covers it and the screen
           box of its four ground corners, so a gate can measure the grass on the
           aprons in a shot of this frame. Rows count down from the top of the frame. */
        const std::vector<SmudgeCell>& cells = g_raModule ? g_crushApronRa : g_smudges;
        int n = 0;
        for (size_t i = 0; i < cells.size(); i++) {
            const SmudgeCell& c = cells[i];
            if (c.type < 12 || c.type > 14) continue;
            if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
            float c0 = 1e9f, r0 = 1e9f, c1 = -1e9f, r1 = -1e9f;
            for (int k = 0; k < 4; k++) {
                const float wx = (float)(c.x + (k & 1)), wz = (float)(c.y + (k >> 1));
                float col, row;
                world_to_screen(wx, terrain_y(wx, wz), wz, fbw, fbh, &col, &row);
                if (col < c0) c0 = col;
                if (col > c1) c1 = col;
                if (row < r0) r0 = row;
                if (row > r1) r1 = row;
            }
            printf("APRON|%d,%d|type=%d|foot=%d|box=%.1f,%.1f,%.1f,%.1f\n", (int)c.x,
                   (int)c.y, (int)c.type, g_bldCellNow[c.y * g_gridW + c.x] >= 0 ? 1 : 0,
                   c0, r0, c1, r1);
            n++;
        }
        printf("APRON|count=%d|claim=%d\n", n, g_crushApronOn ? 1 : 0);
    } else if (!strcmp(cmd, "mark")) {
        if (!strcmp(arg, "on"))       g_markClicks = true;
        else if (!strcmp(arg, "off")) g_markClicks = false;
        else if (!strcmp(arg, "clear")) g_marks.clear();
        else {
            float c, r;
            if (sscanf(arg, "%f %f", &c, &r) == 2) {
                g_marks.push_back(c); g_marks.push_back(r);
                printf("MARK|%.1f,%.1f\n", c, r);
            }
        }
    } else if (!strcmp(cmd, "shadecheck")) {
        int cx = 0, cy = 0;
        sscanf(arg, "%d %d", &cx, &cy);
        printf("SHADE|%d,%d|shade=%.3f|corner=%d|y=%.3f|shown=%d\n", cx, cy,
               terrain_shade(cx, cy), (int)g_pack.corner[cy * (g_gridW + 1) + cx],
               terrain_corner_y(cx, cy), cell_shown(cx, cy) ? 1 : 0);
    } else if (!strcmp(cmd, "uvcheck")) {
        /* uvcheck X Y -- what the BAKE put on this cell, against what the editor would
           compute for the same (template, icon). If those disagree the editor is
           painting somewhere else in the atlas than the renderer expects. */
        int cx = 0, cy = 0;
        sscanf(arg, "%d %d", &cx, &cy);
        const PackCell* c = edit_pack_cell(cx, cy);
        const int t = g_editTmpl[cy * g_gridW + cx], ic = g_editIcon[cy * g_gridW + cx];
        int sea = 0;
        const int slot = tt_slot_of(g_pack.theater, t == 255 ? 0 : t,
                                    t == 255 ? ((cx & 3) | ((cy & 3) << 2)) : ic, &sea);
        float x0 = -1, y0 = -1;
        if (slot >= 0) tt_slot_rect(slot, &x0, &y0);
        const PackTex& at = g_pack.tex[terrain_atlas_index()];
        printf("UVCHECK|%d,%d|bin=%d/%d|baked uv=%.5f,%.5f|slot=%d -> uv=%.5f,%.5f|"
               "sea=%d|holes=%d\n", cx, cy, t, ic,
               c ? c->u0 : -1, c ? c->v0 : -1, slot,
               slot >= 0 ? x0 / at.uw : -1.0f, slot >= 0 ? y0 / at.uh : -1.0f,
               sea, c ? c->holes : -1);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_17_zoom(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "zoom")) {
        /* zoom N -- N wheel steps out (negative = in), so the black-on-zoom-out report
           can be reproduced without a hand on the wheel. */
        int n = 0;
        sscanf(arg, "%d", &n);
        for (int i = 0; i < (n < 0 ? -n : n); i++) zoom_step(n < 0 ? +1 : -1);
        printf("ZOOM|dist=%.0f|pitch=%.1f\n", g_dist, n64_pitch() * 180.0f / (float)M_PI);
    } else if (!strcmp(cmd, "editsave")) {
        edit_save();
        printf("EDITSAVE|%s|kind=%s\n", g_editScen, g_mapIsMulti ? "Multi" : "Single");
    } else if (!strcmp(cmd, "elevpaint")) {
        /* elevpaint BX BY [TOOL [TIER [BRUSH]]] -- one elev_paint through the same
           entry the mouse uses. GATE/PROOF ONLY. Tools: 0 raise/lower, 1 pass,
           2 ramp. */
        int bx = 0, by = 0, tool = 0, tier = 2, brush = 1;
        sscanf(arg, "%d %d %d %d %d", &bx, &by, &tool, &tier, &brush);
        char why[220] = {0};
        const int n = elev_paint(bx, by, brush, tier, tool, why, sizeof why);
        printf("ELEVPAINT|%d,%d|tool=%d|tier=%d|wrote=%d%s%s\n",
               bx, by, tool, tier, n, why[0] ? "|" : "", why);
    } else if (!strcmp(cmd, "editstart")) {
        /* editstart I CX CY -- place waypoint I (0-based; starts are 0..7, HOME 26,
           REINFORCE 27) through edit_place_waypoint, the same function a map click
           runs. GATE/PROOF ONLY, following the elevpaint precedent. */
        int wi = -1, wx = -1, wy = -1;
        if (sscanf(arg, "%d %d %d", &wi, &wx, &wy) != 3) {
            printf("EDITSTART|need I CX CY\n");
            g_scriptFails++;
        } else {
            edit_place_waypoint(wi, wx, wy);
            const int got = (wi >= 0 && wi < EDIT_WAYPT_COUNT) ? g_waypoint[wi] : -2;
            printf("EDITSTART|%d|at %d,%d|cell=%d|%s\n", wi, wx, wy, got,
                   got >= 0 ? "placed" : "refused");
            if (got < 0) g_scriptFails++;
        }
    } else if (!strcmp(cmd, "newmap")) {
        /* newmap SIZE THEATER KIND -- what pressing CREATE does, from a script. */
        int sz = 1, th = 0, kd = 0;
        sscanf(arg, "%d %d %d", &sz, &th, &kd);
        g_newSize = sz; g_newTheater = th; g_newMulti = kd;
        edit_request_new();
        /* A theater change queues a reboot onto the donor pack; the live loop services
           that at its top, but a script never gets there between verbs, so service it
           here the way editplay does -- otherwise "newmap" onto another theater reports
           the OLD map's rect and the shot that follows shows the old bank. */
        if (g_editOpenReq && g_scriptOpts && edit_service_play(win, g_scriptOpts))
            printf("NEWMAP|rebooted|pack=%s|theater=%s\n", g_editScen, g_pack.theater);
        printf("NEWMAP|size=%d|theater=%d|kind=%d|rect=%d,%d %dx%d|objects=%d\n",
               sz, th, kd, g_mapX, g_mapY, g_mapW, g_mapH, (int)g_objects.size());
    } else if (!strcmp(cmd, "editmenu")) {
        /* editmenu open|new|openmap|close -- drive the editor's own menu from a script,
           so a screenshot of it needs no hand on the mouse. */
        if (!strncmp(arg, "open", 4) && strlen(arg) == 4) g_euiMenuOpen = true;
        else if (!strcmp(arg, "new"))     { g_euiMenuOpen = false; g_euiModal = MODAL_NEW; }
        else if (!strcmp(arg, "openmap")) { g_euiMenuOpen = false; g_euiModal = MODAL_OPEN;
                                            g_mapListBuilt = false; }
        else if (!strcmp(arg, "check"))   { g_euiMenuOpen = false; edit_check_run();
                                            g_checkScroll = 0; g_euiModal = MODAL_CHECK;
                                            printf("EDITMENU|check|%d errors|%d warnings\n",
                                                   g_checkErrors, g_checkWarns); }
        else { g_euiMenuOpen = false; g_euiModal = MODAL_NONE; }
        printf("EDITMENU|menu=%d|modal=%d\n", g_euiMenuOpen ? 1 : 0, g_euiModal);
    } else if (!strcmp(cmd, "terrpaint")) {
        /* terrpaint NAME X Y [LEN] -- arm a template by name and stroke it eastward, so
           a screenshot can show painted ground without a hand on the mouse. */
        char nm[32] = {0}; int px = 0, py = 0, len = 1;
        sscanf(arg, "%31s %d %d %d", nm, &px, &py, &len);
        edit_terrain_build();
        int tid = -1;
        for (int t = 0; t < EDIT_TEMPLATE_COUNT && tid < 0; t++)
            if (!strcmp(EDIT_TEMPLATES[t].name, nm)) tid = t;
        if (tid < 0) { printf("TERRPAINT|no such template|%s\n", nm); }
        else {
            g_editMode = 1;
            g_terrArmed = tid;
            edit_stroke_begin(px, py);
            for (int i = 1; i < len; i++) edit_stroke_paint(px + i, py);
            edit_stroke_end();
            printf("TERRPAINT|%s|at %d,%d|len %d|%dx%d|land now", nm, px, py, len,
                   (int)EDIT_TEMPLATES[tid].w, (int)EDIT_TEMPLATES[tid].h);
            for (int i = 0; i < len && i < 6; i++)
                printf(" %s", EDIT_LAND_NAME[edit_land_at(px + i, py)]);
            printf("\n");
        }
    } else if (!strcmp(cmd, "look")) {          /* centre the camera on an object */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0) { printf("LOOK|%s|MISSING\n", objlab(type, nth)); g_scriptFails++; }
            else {
                g_camX = g_objects[oi].wx;
                g_camZ = g_objects[oi].wz;
                clamp_camera(fbw, fbh);
                printf("LOOK|%s at %d,%d\n", objlab(type, nth), g_objects[oi].cx, g_objects[oi].cy);
                print_cam("look");
            }
        }
    } else if (!strcmp(cmd, "minimap")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) {
            float wx, wz;
            if (minimap_hit(c, r, fbw, fbh, &wx, &wz)) {
                g_camX = wx; g_camZ = wz;
                clamp_camera(fbw, fbh);
                printf("MINIMAP|at=%.1f,%.1f|jump-to=%.2f,%.2f\n", c, r, wx, wz);
                print_cam("minimap");
            } else {
                printf("MINIMAP|at=%.1f,%.1f|MISS (radar rect is %d,%d %dx%d)\n",
                       c, r, g_mmX, g_mmY, g_mmW, g_mmH);
                g_scriptFails++;
            }
        }
    } else if (!strcmp(cmd, "minimapcell")) {
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            minimap_layout(fbw, fbh);
            const float c = (float)g_mmX + ((float)cx + 0.5f - g_mapX) * g_mmScale;
            const float r = (float)g_mmY + ((float)cy + 0.5f - g_mapY) * g_mmScale;
            printf("MINIMAPCELL|cell=%d,%d|screen=%.1f,%.1f\n", cx, cy, c, r);
            float wx, wz;
            if (minimap_hit(c, r, fbw, fbh, &wx, &wz)) {
                g_camX = wx; g_camZ = wz;
                clamp_camera(fbw, fbh);
                printf("MINIMAP|jump-to=%.2f,%.2f\n", wx, wz);
                print_cam("minimap");
            } else {
                printf("MINIMAP|MISS\n");
                g_scriptFails++;
            }
        }
    } else if (!strcmp(cmd, "mmclick")) {
        /* THE RADAR PRESS A HAND MAKES, addressed by cell so a script never has to know
           either HUD's radar rectangle. `minimap` and `minimapcell` above stay what they
           always were, the camera-jump probe; this verb is the BUTTON. A third argument
           "r" presses the right one, and it goes through the whole ui_right_press ladder
           rather than the radar rung alone, so the ORDER of that ladder is under test
           too. A press that lands outside the plotted radar is a MISS and a failure,
           like the two verbs above: on the DOS bar a map larger than the radar hole has
           outer cells that are not plotted and so cannot be reached at all. */
        int cx, cy;
        char mods[8] = {0};
        if (sscanf(arg, "%d %d %7s", &cx, &cy, mods) >= 2) {
            minimap_layout(fbw, fbh);
            const float c = (float)g_mmX + ((float)cx + 0.5f - g_mapX) * g_mmScale;
            const float r = (float)g_mmY + ((float)cy + 0.5f - g_mapY) * g_mmScale;
            const bool right = (strchr(mods, 'r') != NULL);
            float wx, wz;
            printf("MMCLICK|cell=%d,%d|screen=%.1f,%.1f|%s\n", cx, cy, c, r,
                   right ? "right" : "left");
            if (!minimap_hit(c, r, fbw, fbh, &wx, &wz)) {
                printf("MMCLICK|MISS (radar rect is %d,%d %dx%d)\n",
                       g_mmX, g_mmY, g_mmW, g_mmH);
                g_scriptFails++;
            } else if (right) {
                /* "rm": the Modern scheme's right button, which orders here */
                bool lp = false, bd = false;
                if (strchr(mods, 'm')) ui_right_modern(c, r, fbw, fbh, &lp, &bd, KMOD_NONE);
                else                   ui_right_press(c, r, fbw, fbh, &lp, &bd);
                clamp_camera(fbw, fbh);
                print_cam("mmclick");
            } else if (strchr(mods, 'm') || !minimap_order(wx, wz)) {
                /* "m": the Modern scheme's left button, which only ever jumps here */
                g_camX = wx; g_camZ = wz;
                clamp_camera(fbw, fbh);
                print_cam("mmclick");
            }
        } else { printf("SCRIPT|mmclick wants CELLX CELLY [r][m]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "deselect")) {
        if (BrainClearSel) BrainClearSel(0);
        g_selected.clear();
        g_selCount = 0;
        printf("SELECT|cleared\n");
    } else if (!strcmp(cmd, "select")) {
        printf("SELECT|%zu selected:", g_selected.size());
        for (size_t i = 0; i < g_objects.size(); i++)
            if (is_selected(g_objects[i]))
                printf(" %s#%d@%d,%d", g_objects[i].type, g_objects[i].id,
                       g_objects[i].cx, g_objects[i].cy);
        printf("\n");
    } else if (!strcmp(cmd, "bracketdump")) {
        /* bracketdump -- the rectangle the selection bracket of every selected object is
           drawn on (sel_bracket_rect), in world cells, beside the engine's box (fw x fh
           from its top-left cell) and the occ= cells, so a gate can hold the bracket to
           the cells a building stands on without measuring pixels. */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!is_selected(o)) continue;
            float x0, z0, x1, z1;
            sel_bracket_rect(o, &x0, &z0, &x1, &z1);
            printf("BRACKET|%s#%d|cell=%d,%d|box=%dx%d|occ=%u|rect=%.3f,%.3f..%.3f,%.3f|cells=%.3fx%.3f\n",
                   o.type, o.id, o.cx, o.cy, o.fw, o.fh, o.occ, x0, z0, x1, z1,
                   x1 - x0, z1 - z0);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "frames")) {
        /* frames N -- draw N frames and write nothing, the engine standing still. What a
           presentation animation does between two engine ticks (the production queue
           strip's cards sliding, for one) is otherwise invisible to a script, which only
           draws when it takes a shot. */
        int k = arg && arg[0] ? atoi(arg) : 1;
        int dw = fbw, dh = fbh;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        for (int i = 0; i < k; i++) {
            draw_frame(dw, dh);
            /* With OPENCNC3D_FRAMEPROF set, each frame is closed as the live loop closes
               its own, so a run of scripted frames at chosen moments of an animation can
               be profiled and printed with fprofreport. Finished on the card by default,
               the wait as a section of its own (framebench's method): every frame then
               starts with the card idle, which is the clean cost of the frame's own work.
               OPENCNC3D_FRAMEPROF_END=swap presents the frame instead, as the live loop
               does, and =flush only flushes it: both let the frames run ahead of the card
               as play does, so a stall on a buffer the card is still reading shows where
               it is paid. */
            if (g_fpOn > 0) {
                static const int endMode = [](){
                    const char* e = getenv("OPENCNC3D_FRAMEPROF_END");
                    return (e && !strcmp(e, "swap")) ? 1 : (e && !strcmp(e, "flush")) ? 2 : 0;
                }();
                if (endMode == 1) {
                    static bool swapSet = false;
                    if (!swapSet) { SDL_GL_SetSwapInterval(0); swapSet = true; }
                    SDL_GL_SwapWindow(win);
                    fprof_mark("swap");
                } else if (endMode == 2) {
                    glFlush();
                    fprof_mark("flush");
                } else {
                    glFinish();
                    fprof_mark("gpu finish");
                }
                fprof_end();
            }
            gls_frame_end();
        }
        printf("FRAMES|%d\n", k);
    } else if (!strcmp(cmd, "fprofreport")) {
        /* fprofreport -- print the frame profiler's window so far (the frames closed
           since the last report, in a scripted run the frames of `frames` and
           `framebench`) and start a new window; FRAMEPROF|off without the profiler. */
        g_fpManual = true;
        if (g_fpOn > 0 && g_fpFrames) fprof_flush();
        else printf("FRAMEPROF|off\n");
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}
