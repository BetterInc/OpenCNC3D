/* eyes_script_c.cpp -- script verbs, third part and the script runner.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

SCRIPT_VERB_NOINLINE bool script_verbs_18_shroudcache(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "shroudcache")) {
        /* shroudcache [reset] -- what the shroud's kept copies did since the last reset
           (shroud_mod.h, OPENCNC3D_SHROUD_CACHE): each pair is built/kept, fogtex is the
           fog field texture sent/not sent, and under verify checks/mismatches count the
           comparisons. For the blanket and the ground patches built/kept counts the
           draws that forgot or kept what was worked out; blanketcells and mottlepatches
           count the cells and patches then worked out, and blanketview is the last
           draw's cells on screen over the cells of its whole range. `reset` prints and
           then zeroes the counts. */
        const ShroudCacheStats& c = g_shroudCache;
        printf("SHROUDCACHE|stats|mode=%d|gen=%u|field=%lu/%lu|blanket=%lu/%lu|fog=%lu/%lu"
               "|fogtex=%lu/%lu|vis=%lu/%lu|sigreset=%lu|mottle=%lu/%lu|checks=%lu|mismatches=%lu"
               "|blanketcells=%lu|mottlepatches=%lu|blanketview=%lu/%lu\n",
               shroud_cache_mode(), g_shroudFieldGen, c.fieldBuilt, c.fieldKept,
               c.blanketBuilt, c.blanketKept, c.fogBuilt, c.fogKept,
               g_fxFogGridSent, g_fxFogGridKept, c.visBuilt, c.visKept, c.sigReset,
               c.mottleBuilt, c.mottleKept, c.checks, c.mismatches,
               c.blanketCells, c.mottleCells, c.blanketView, c.blanketRange);
        if (arg && !strcmp(arg, "reset")) {
            memset(&g_shroudCache, 0, sizeof g_shroudCache);
            g_fxFogGridSent = g_fxFogGridKept = 0;
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "label")) {
        /* label TEXT -- print LABEL|TEXT, so a script can mark a stretch of its log. */
        printf("LABEL|%s\n", arg ? arg : "");
        fflush(stdout);
    } else if (!strcmp(cmd, "tick")) {
        int k = atoi(arg);
        if (k <= 0) k = 1;
        script_tick(k);
        printf("TICK|%d|objects=%zu|frame=%d|selection=%d\n",
               k, g_objects.size(), g_engineFrame, g_selCount);
    } else if (!strcmp(cmd, "ticklaser")) {
        /* ticklaser MAX -- tick one at a time until the engine reports a new laser line
           (an Obelisk's shot, EFX|LINE), at most MAX ticks, so a script can stand on the
           very frame the beam is first drawn. Prints the ticks it took and the frame. */
        int mx = (arg && *arg) ? atoi(arg) : 600, n = 0;
        if (mx <= 0) mx = 600;
        const long before = g_laserNoted;
        while (g_laserNoted == before && n < mx) { script_tick(1); n++; }
        printf("TICKLASER|ticks=%d|frame=%d|noted=%ld|live=%d|%s\n", n, g_engineFrame,
               g_laserNoted, laser_live_count(), g_laserNoted == before ? "TIMEOUT" : "fired");
        if (g_laserNoted == before) g_scriptFails++;
        fflush(stdout);
    } else if (!strcmp(cmd, "laser")) {
        /* laser 0|1 -- the Obelisk's beam off and on again, in every mode: the A/B a
           gate needs to find the beam's pixels as the frame's difference. */
        g_laserOn = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("LASER|switch|on=%d\n", g_laserOn ? 1 : 0);
    } else if (!strcmp(cmd, "laserdump")) {
        laser_dump();
    } else if (!strcmp(cmd, "tickstr")) {
        /* tickstr TYPE[:HOUSE] N PERCENT MAX -- tick one at a time until the named object's
           strength is at or below PERCENT of its maximum (or it is gone), at most MAX ticks.
           So a script can stop the guns the tick a building breaks, whatever the shells'
           luck, and shoot its damaged stage at a known age. Prints the ticks it took. */
        char type[32] = {0};
        int nth = 0, pct = 50, mx = 1000, n = 0;
        if (sscanf(arg, "%31s %d %d %d", type, &nth, &pct, &mx) < 3) {
            printf("SCRIPT|tickstr wants TYPE N PERCENT [MAX]\n"); g_scriptFails++;
        } else {
            int oi = find_object(type, nth);
            while (oi >= 0 && n < mx
                   && 100 * g_objects[oi].str > pct * g_objects[oi].maxstr) {
                script_tick(1);
                n++;
                oi = find_object(type, nth);
            }
            printf("TICKSTR|%s|ticks=%d|str=%d/%d|frame=%d|%s\n", objlab(type, nth), n,
                   oi >= 0 ? g_objects[oi].str : 0, oi >= 0 ? g_objects[oi].maxstr : 0,
                   g_engineFrame, oi < 0 ? "gone" : n >= mx ? "TIMEOUT" : "reached");
            if (oi >= 0 && n >= mx) g_scriptFails++;
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "fbdump")) {
        /* Whole-map mesh-resolution audit: every object the brain reports, whether it
           resolves to a real mesh, and if not, why. Independent of camera and shroud so
           the enumeration covers the map and not just the boot viewport. */
        int nbad = 0;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            const int mi = mesh_for(o);
            if (mi >= 0)
                continue;
            const std::map<std::string, PackType>::iterator it = g_pack.type.find(o.type);
            const char* why = (it == g_pack.type.end()) ? "no-table-entry"
                            : (it->second.mesh < 0)     ? "null-mesh"
                            :                             "low-confidence";
            printf("FBDUMP|%s|%s|house=%s|cell=%d,%d|fw=%d|fh=%d|why=%s\n",
                   o.type, kind_name(o.kind), o.house, o.cx, o.cy, o.fw, o.fh, why);
            nbad++;
        }
        printf("FBDUMP-END|objects=%zu|unresolved=%d\n", g_objects.size(), nbad);
    /* ---- the Tier 2 presentation verbs ------------------------------------------
       These exist so the PANEL's own file format can be gated. The file the SAVE
       button writes is the deliverable of this whole feature -- it is what comes back
       and becomes the next set of defaults -- so "it round-trips" has to be a measured
       property and not a hope. See gate_gfx.sh. */
    } else if (!strcmp(cmd, "gfx")) {
        char key[64], val[64];
        if (sscanf(arg, "%63s %63s", key, val) == 2) {
            if (fx_retired_water_key(key)) {
                printf("GFX|retired|%s ignored (water reflections removed)\n", key);
            } else {
            const FxParam* hit = NULL;
            for (const FxParam* q = FX_PARAMS; q->kind != FXP_END; q++)
                if (q->kind != FXP_GROUP && !strcmp(q->key, key)) { hit = q; break; }
            if (!hit) { printf("GFX|unknown dial '%s'\n", key); g_scriptFails++; }
            else {
                if (hit->kind == FXP_BOOL) *fx_iptr(&g_fx, hit) = atoi(val) ? 1 : 0;
                else *fx_fptr(&g_fx, hit) = fx_quant(hit, (float)atof(val));
                fxp_after_change(hit);
                printf("GFX|%s=%s\n", key, val);
            }
            }
        } else { printf("SCRIPT|gfx wants KEY VALUE\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "dumpobj")) {
        /* EXPORT ONE CARTRIDGE MODEL AS WAVEFRONT OBJ, for looking at outside the game.
           Deliberately a script verb rather than a standalone tool: it goes through the
           SAME load_pack this renderer draws with, so what lands in the .obj is what is
           on screen and not a second decoder's opinion of the format. A separate reader
           would be a second place for the format to drift.

           Emits: NAME.obj, NAME.mtl, and one NAME_texNN.png per texture the model uses
           (plus NAME_texNN_a.png when that texture has real transparency, since OBJ has
           nowhere to put an alpha channel). Vertices carry the cartridge's own per-vertex
           colours in the extended `v x y z r g b` form that Blender and MeshLab read;
           those are the N64's baked lighting, not a material colour.

              dumpobj MTNK /some/dir
        */
        char want[32] = ""; char dir[256] = ".";
        if (sscanf(arg, "%31s %255s", want, dir) < 1) {
            printf("SCRIPT|dumpobj wants TYPE [DIR]\n"); g_scriptFails++;
        } else {
            std::map<std::string, PackType>::iterator ti = g_pack.type.find(want);
            int mi = (ti == g_pack.type.end()) ? -1 : ti->second.mesh;
            if (mi < 0 || mi >= (int)g_pack.mesh.size()) {
                printf("DUMPOBJ|MISSING|%s not in this pack\n", want);
                g_scriptFails++;
            } else {
                const PackMesh& m = g_pack.mesh[mi];
                char path[512];
                /* Which textures this model actually uses, in first-seen order. */
                std::vector<int> used;
                for (size_t i = 0; i < m.tris.size(); i++) {
                    const int t = m.tris[i].tex;
                    if (t < 0) continue;
                    bool seen = false;
                    for (size_t j = 0; j < used.size(); j++) if (used[j] == t) seen = true;
                    if (!seen) used.push_back(t);
                }
                /* The texels, read back out of GL because the pack keeps no CPU copy. */
                std::vector<int> hasAlpha(used.size(), 0);
                for (size_t u = 0; u < used.size(); u++) {
                    const PackTex& tx = g_pack.tex[used[u]];
                    std::vector<unsigned char> rgba((size_t)tx.w * tx.h * 4, 0);
                    glBindTexture(GL_TEXTURE_2D, tx.gl);
                    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0]);
                    std::vector<unsigned char> rgb((size_t)tx.w * tx.h * 3, 0);
                    std::vector<unsigned char> al((size_t)tx.w * tx.h * 3, 0);
                    int nclear = 0;
                    for (size_t p = 0; p < (size_t)tx.w * tx.h; p++) {
                        rgb[p * 3 + 0] = rgba[p * 4 + 0];
                        rgb[p * 3 + 1] = rgba[p * 4 + 1];
                        rgb[p * 3 + 2] = rgba[p * 4 + 2];
                        const unsigned char a = rgba[p * 4 + 3];
                        al[p * 3 + 0] = al[p * 3 + 1] = al[p * 3 + 2] = a;
                        if (a < 250) nclear++;
                    }
                    snprintf(path, sizeof path, "%s/%s_tex%02d.png", dir, want, (int)u);
                    write_png(path, tx.w, tx.h, &rgb[0]);
                    if (nclear > 0) {
                        snprintf(path, sizeof path, "%s/%s_tex%02d_a.png", dir, want, (int)u);
                        write_png(path, tx.w, tx.h, &al[0]);
                        hasAlpha[u] = 1;
                    }
                    printf("DUMPOBJ|tex%02d|%dx%d|used=%dx%d|transparent_texels=%d\n",
                           (int)u, tx.w, tx.h, tx.uw, tx.uh, nclear);
                }
                glBindTexture(GL_TEXTURE_2D, 0);

                snprintf(path, sizeof path, "%s/%s.mtl", dir, want);
                FILE* mf = fopen(path, "w");
                if (mf) {
                    fprintf(mf, "# %s, from the C&C N64 cartridge via OpenCNC3D\n", want);
                    for (size_t u = 0; u < used.size(); u++) {
                        fprintf(mf, "newmtl %s_tex%02d\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\n"
                                    "illum 1\nmap_Kd %s_tex%02d.png\n",
                                want, (int)u, want, (int)u);
                        /* Only when one was actually written: an MTL naming a file that
                           is not there makes Blender's importer complain on every load. */
                        if (hasAlpha[u])
                            fprintf(mf, "map_d %s_tex%02d_a.png\n", want, (int)u);
                        fprintf(mf, "\n");
                    }
                    fclose(mf);
                }

                snprintf(path, sizeof path, "%s/%s.obj", dir, want);
                FILE* of = fopen(path, "w");
                if (!of) {
                    printf("DUMPOBJ|FAILED|cannot write %s\n", path); g_scriptFails++;
                } else {
                    fprintf(of, "# %s -- Command & Conquer (N64) model, exported by OpenCNC3D\n", want);
                    fprintf(of, "# Axes: x east, y UP, z south.\n");
                    fprintf(of, "# SCALE: these are the cartridge's own model units.\n");
                    fprintf(of, "#   1 map cell = 1024 units (the renderer's MODEL_SCALE\n"
                                "#   is 1/1024). Divide by 1024 for cells, or by 1024/24\n"
                                "#   = 42.667 for 1995 DOS pixels. Left unscaled on\n"
                                "#   purpose: this is the authored data, not a view of it.\n");
                    fprintf(of, "# Vertex colours are the cartridge's own baked lighting,\n"
                                "# in the extended 'v x y z r g b' form (Blender reads it).\n");
                    fprintf(of, "# %d triangles, %d textures, %d parts, %d animation frames.\n",
                            (int)m.tris.size(), (int)used.size(), (int)m.parts.size(),
                            m.animFrames);
                    fprintf(of, "mtllib %s.mtl\n", want);
                    /* One OBJ group per PART, so the turret arrives separable from the
                       hull exactly as the cartridge's own scene graph has it. */
                    long vi = 1;
                    const size_t nparts = m.parts.size();
                    /* TWO SWEEPS PER PART: the model, then its baked SHADOW. The
                       cartridge stores a flat shadow blob in the same triangle list as
                       the hull, so an export that did not separate them would drop a
                       black plate through anything opened in Blender. It is a real part
                       of the asset, so it is exported rather than dropped, in its own
                       object that can be hidden with one click. */
                    for (size_t p = 0; p < (nparts ? nparts : 1); p++) {
                      for (int sweep = 0; sweep < 2; sweep++) {
                        const int tri0 = nparts ? m.parts[p].tri0 : 0;
                        const int ntri = nparts ? m.parts[p].ntris : (int)m.tris.size();
                        int count = 0;
                        for (int i = tri0; i < tri0 + ntri && i < (int)m.tris.size(); i++)
                            if (((int)m.tris[i].mode == MODE_SHADOW) == (sweep == 1)) count++;
                        if (!count) continue;
                        const char* role = "static";
                        if (nparts) role = (m.parts[p].role == ROLE_TURRET) ? "turret"
                                         : (m.parts[p].role == ROLE_ROTOR)  ? "rotor" : "static";
                        fprintf(of, "\no %s_part%d_%s\n", want, (int)p,
                                sweep ? "SHADOW" : role);
                        int curtex = -2;
                        for (int i = tri0; i < tri0 + ntri && i < (int)m.tris.size(); i++) {
                            const PackTri& t = m.tris[i];
                            if (((int)t.mode == MODE_SHADOW) != (sweep == 1)) continue;
                            if (t.tex != curtex) {
                                curtex = t.tex;
                                int slot = -1;
                                for (size_t u = 0; u < used.size(); u++)
                                    if (used[u] == curtex) slot = (int)u;
                                if (slot >= 0) fprintf(of, "usemtl %s_tex%02d\n", want, slot);
                            }
                            for (int k = 0; k < 3; k++) {
                                const PackVert& v = t.v[k];
                                fprintf(of, "v %.6f %.6f %.6f %.4f %.4f %.4f\n",
                                        v.x, v.y, v.z,
                                        v.r / 255.0f, v.g / 255.0f, v.b / 255.0f);
                            }
                            for (int k = 0; k < 3; k++)
                                /* OBJ puts v=0 at the BOTTOM of the image, GL at the top. */
                                fprintf(of, "vt %.6f %.6f\n", t.v[k].u, 1.0f - t.v[k].v);
                            fprintf(of, "f %ld/%ld %ld/%ld %ld/%ld\n",
                                    vi, vi, vi + 1, vi + 1, vi + 2, vi + 2);
                            vi += 3;
                        }
                      }
                    }
                    fclose(of);
                    printf("DUMPOBJ|%s|%s/%s.obj|tris=%d|verts=%ld|textures=%d|parts=%d|animframes=%d\n",
                           want, dir, want, (int)m.tris.size(), vi - 1,
                           (int)used.size(), (int)m.parts.size(), m.animFrames);
                }
            }
        }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_19_stagepos(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "stagepos")) {
        /* THE ENGINE'S STAGE COUNTER BESIDE THE SMOOTHED ONE. The rigs that animate off
           dostage clamp and fold their frames, so a gate cannot see the ramp by reading
           the frame alone -- it lands on a plateau. This shows the ramp itself. Same
           shape and same reason as `drawpos` for movement. */
        char want[16] = ""; int nth = 0;
        if (sscanf(arg, "%15s %d", want, &nth) >= 1) {
            int seen = 0, found = 0;
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (strcmp(o.type, want)) continue;
                if (seen++ != nth) continue;
                /* The buildup's triangle count too, through the SAME function draw_mesh
                   uses, because that is the number that decides whether a building
                   assembles smoothly or in lurches. Counting pixels cannot see it: the
                   building shares its screen space with terrain, scaffolding, the yard's
                   crane and passing infantry, all of which move every frame. */
                const int bmi = mesh_for(o);
                long btl = -1, bns = -1;
                if (bmi >= 0 && bmi < (int)g_pack.mesh.size()) {
                    const PackMesh& bm = g_pack.mesh[bmi];
                    btl = (long)build_tri_limit(bm, bm.tris.size(), construction_frac(o));
                    bns = (long)bm.sections.size();
                }
                printf("STAGEPOS|%s|%d|bstate=%d|stage=%d|smooth=%.4f|on=%d|alpha=%.3f"
                       "|tris=%ld|sections=%ld\n",
                       o.type, o.id, o.doing, o.dostage, stage_smooth(o),
                       g_smoothMove, g_tickAlpha, btl, bns);
                found = 1;
                break;
            }
            if (!found) { printf("STAGEPOS|MISSING|%s#%d\n", want, nth); g_scriptFails++; }
        } else { printf("SCRIPT|stagepos wants TYPE N\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "drawpos")) {
        /* WHERE A UNIT IS DRAWN, beside where the ENGINE says it is. The two are the same
           number until movement smoothing is on, and the whole safety of that feature is
           that they stay separable: ex/ez is what a click picks and what the engine is
           handed, wx/wz is only ever what the mesh is drawn at. A gate that asserts the
           smoothing works needs to see both, and pixels cannot tell them apart. */
        char want[16] = ""; int nth = 0;
        if (sscanf(arg, "%15s %d", want, &nth) >= 1) {
            int seen = 0, found = 0;
            apply_move_smoothing();          /* the frame's own answer, not last frame's */
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (strcmp(o.type, want)) continue;
                if (seen++ != nth) continue;
                printf("DRAWPOS|%s|%d|ex=%.4f|ez=%.4f|wx=%.4f|wz=%.4f|smooth=%d|alpha=%.3f\n",
                       o.type, o.id, o.ex, o.ez, o.wx, o.wz, g_smoothMove, g_tickAlpha);
                found = 1;
                break;
            }
            if (!found) { printf("DRAWPOS|MISSING|%s#%d\n", want, nth); g_scriptFails++; }
        } else { printf("SCRIPT|drawpos wants TYPE N\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "footdump")) {
        /* EVERY BUILDING'S CELLS ON THE SCREEN, beside what is drawn over them: the
           footprint rectangle the engine gives it (top-left cell, Width x Height) projected
           at the ground's height, the model's world box when a model draws it, its pick
           silhouette, and under Red Alert's 3D modes the card a 1996 sprite stands on.
           `footdump grid X0 Y0 X1 Y1` prints the cell corners of that rectangle instead,
           so a picture can carry the grid. Read-only; it projects the last frame's camera. */
        int gx0, gy0, gx1, gy1;
        if (sscanf(arg, "grid %d %d %d %d", &gx0, &gy0, &gx1, &gy1) == 4) {
            for (int y = gy0; y <= gy1; y++)
                for (int x = gx0; x <= gx1; x++) {
                    float c, r;
                    const bool front = project_point((float)x, terrain_corner_y(x, y), (float)y,
                                                     fbw, fbh, &c, &r);
                    printf("FOOTGRID|%d,%d|%.1f,%.1f|%d\n", x, y, c, r, front ? 1 : 0);
                }
        } else {
            printf("FOOTCAM|x=%.3f|z=%.3f|dist=%.1f|pitch=%.3f|mode=%s|classic=%d|enhanced=%d|fb=%dx%d\n",
                   g_camX, g_camZ, g_dist,
                   g_camMode == CAM_N64 ? n64_pitch() * 180.0 / M_PI : (double)PITCH_DEG,
                   cam_mode_name(), g_fx.dos_classic ? 1 : 0, g_fx.enabled ? 1 : 0, fbw, fbh);
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (o.kind != K_BUILDING || o.limbo) continue;
                const float fx[4] = { (float)o.cx, (float)(o.cx + o.fw), (float)(o.cx + o.fw), (float)o.cx };
                const float fz[4] = { (float)o.cy, (float)o.cy, (float)(o.cy + o.fh), (float)(o.cy + o.fh) };
                printf("FOOT|%s|%d|cell=%d,%d|size=%d,%d|centre=%.3f,%.3f|scr=", o.type, o.id,
                       o.cx, o.cy, o.fw, o.fh, o.ex, o.ez);
                for (int k = 0; k < 4; k++) {
                    float c, r;
                    project_point(fx[k], terrain_y(fx[k], fz[k]), fz[k], fbw, fbh, &c, &r);
                    printf("%s%.1f,%.1f", k ? ";" : "", c, r);
                }
                const ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
                printf("|sil=%.1f,%.1f,%.1f,%.1f|silok=%d\n", s.c0, s.r0, s.c1, s.r1, s.ok ? 1 : 0);
                int mi = g_fx.dos_classic ? -1 : (g_raModule ? ebld_ra_pick_mesh(o) : mesh_for(o));
                /* Tiberian Dawn's Enhanced draws the remastered model where it has one */
                if (!g_raModule && !g_fx.dos_classic && ebld_rule_now()) {
                    const int em = ebld_model_of(o.type);
                    if (em >= 0 && g_ebld[em].mesh[EBM_INTACT] >= 0) mi = g_ebld[em].mesh[EBM_INTACT];
                }
                if (mi >= 0) {
                    const WorldBox w = mesh_world_box(mi, o.ex, o.ez, draw_facing(o));
                    if (w.ok) {
                        const float bx[4] = { w.x0, w.x1, w.x1, w.x0 }, bz[4] = { w.z0, w.z0, w.z1, w.z1 };
                        printf("FOOTMODEL|%s|%d|mesh=%d|box=%.3f,%.3f,%.3f,%.3f|top=%.3f|wide=%.3f|deep=%.3f|scr=",
                               o.type, o.id, mi, w.x0, w.x1, w.z0, w.z1, w.y1 - terrain_y(o.ex, o.ez),
                               w.x1 - w.x0, w.z1 - w.z0);
                        for (int k = 0; k < 4; k++) {
                            float c, r;
                            project_point(bx[k], terrain_y(bx[k], bz[k]), bz[k], fbw, fbh, &c, &r);
                            printf("%s%.1f,%.1f", k ? ";" : "", c, r);
                        }
                        printf("\n");
                    }
                }
            }
            for (size_t i = 0; i < g_ra3dCardRecs.size(); i++) {
                const Ra3dCardRec& r = g_ra3dCardRecs[i];
                printf("FOOTCARD|%d|%s|scr=", r.id, r.art);
                for (int k = 0; k < 4; k++) {
                    float c, rr;
                    project_point(r.v[k][0], r.v[k][1], r.v[k][2], fbw, fbh, &c, &rr);
                    printf("%s%.1f,%.1f", k ? ";" : "", c, rr);
                }
                printf("|world=%.3f,%.3f,%.3f;%.3f,%.3f,%.3f", r.v[0][0], r.v[0][1], r.v[0][2],
                       r.v[2][0], r.v[2][1], r.v[2][2]);
                /* the foot row on the drawn card, and where the 2D game lays that row: the
                   ground under the sprite's centre column, (foot + 1) rows below its top */
                if (r.h > 0) {
                    const float t = (r.foot + 1.0f) / (float)r.h;
                    float f[3];
                    for (int k = 0; k < 3; k++) {
                        const float top = 0.5f * (r.v[0][k] + r.v[1][k]);
                        const float bot = 0.5f * (r.v[2][k] + r.v[3][k]);
                        f[k] = top + (bot - top) * t;
                    }
                    const float zf = r.cz - r.h / 48.0f + (r.foot + 1.0f) / 24.0f;
                    float c0, r0, c1, r1;
                    project_point(f[0], f[1], f[2], fbw, fbh, &c0, &r0);
                    project_point(r.cx, terrain_y(r.cx, zf), zf, fbw, fbh, &c1, &r1);
                    printf("|foot=%d/%d|footscr=%.1f,%.1f|ground2d=%.1f,%.1f", r.foot, r.h, c0, r0, c1, r1);
                }
                printf("\n");
            }
        }
    } else if (!strcmp(cmd, "infshroud")) {
        /* EVERY SOLDIER THE FRAME DRAWS, WITH THE SHROUD HE IS DRAWN UNDER: the env term
           m3inf_draw_as hands the soldier shader (sampled at his drawn position) and the
           centre of his screen silhouette, so a gate can hold his pixels to that number.
           Read-only. */
        int n = 0;
        apply_move_smoothing();
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_INFANTRY || !visible(o)) continue;
            const ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
            float c, r;
            poly_centre(s, &c, &r);
            printf("INFSHROUD|%s|%d|wx=%.4f|wz=%.4f|vis=%.4f|env=%.4f|screen=%.1f,%.1f\n",
                   o.type, o.id, o.wx, o.wz, shroud_vis_at(o.wx, o.wz),
                   g_objShroud ? shroud_env_at(o.wx, o.wz) : 0.0f, c, r);
            n++;
        }
        printf("INFSHROUD|count=%d\n", n);
    } else if (!strcmp(cmd, "decalsoft")) {
        /* GATES ONLY, like tickalpha and smoothmove beside it. The dial reaches the
           renderer through the Enhanced path and the Visuals dialog, neither of which a
           bare --script run touches, so the suite keeps measuring the cartridge's hard
           decal edge. This verb is how a gate reaches the softened one on purpose. */
        decal_set_soft((float)atof(arg));
        printf("DECALSOFT|%.3f\n", g_smSoftLive);
    } else if (!strcmp(cmd, "smoothmove")) {
        /* GATES ONLY, exactly like tickalpha beside it. The live loop turns smoothing on
           from the wall clock, which a reproducible run cannot have, so the script path
           leaves it OFF and every existing pixel gate keeps drawing at engine truth.
           This verb plus tickalpha is how a gate reaches a smoothed frame on purpose. */
        g_smoothMove = atoi(arg) ? 1 : 0;
        printf("SMOOTHMOVE|%d|alpha=%.3f\n", g_smoothMove, g_tickAlpha);
    } else if (!strcmp(cmd, "taawarm")) {
        /* taawarm 0|1 -- whether a shot first settles the TAA history (1, the default).
           0 keeps the picture exactly as the blend has it after the frames the script
           drew, which is how a moving camera or a moving unit is shot mid-motion to look
           for smearing. */
        g_fxTaaShotWarm = atoi(arg) ? 1 : 0;
        printf("TAAWARM|%d\n", g_fxTaaShotWarm);
    } else if (!strcmp(cmd, "tickalpha")) {
        /* SET THE SUB-TICK PHASE BY HAND, for gates only. The interactive loop derives
           g_tickAlpha from the wall clock, which a reproducible run cannot have, so the
           script path leaves it at 0 and every existing pixel gate keeps measuring the
           pose it always measured. This command is how a gate reaches the OTHER phases
           deliberately: shoot one tick at 0.0 and again at 0.5 and the poses must differ,
           which is the only way to prove the blend is doing anything at all. It stays
           exactly as set until changed, so the run remains a pure function of its script.
           Gate G58 uses it. */
        float a = (float)atof(arg);
        if (a < 0.0f) a = 0.0f;
        if (a > 0.999f) a = 0.999f;
        g_tickAlpha = a;
        printf("TICKALPHA|%.3f|frame=%d|t=%.3f\n", g_tickAlpha, g_engineFrame,
               engine_time());
    } else if (!strcmp(cmd, "bibhue")) {
        /* bibhue 0|1 -- the remastered aprons by their three passes alone (0), or by the
           Tier 2 pass that reads the ground under them (1, the default): the A/B for
           what the apron does to ground that is not the colour it was calibrated on. */
        g_beHue = (arg && *arg) ? (atoi(arg) != 0) : true;
        printf("BIBHUE|%d\n", g_beHue ? 1 : 0);
    } else if (!strcmp(cmd, "bibdump")) {
        /* bibdump [arm] -- what the last apron draw did; `arm` reads the next one back.
           ground and out are the means over the pixels the apron changed, in the scene
           buffer as the aprons see it (before the post chain lights it), 0..255. */
        if (arg && !strcmp(arg, "arm")) {
            g_beStat.armed = 1;
            g_beStat.probed = 0;
            printf("BIBENH|armed\n");
        } else {
            printf("BIBENH|path=%s|have=%d|theater=%d|cells=%d|hue=%d|rect=%d,%d,%d,%d\n",
                   g_beStat.path == 2 ? "shader" : g_beStat.path == 1 ? "passes" : "none",
                   g_beHave ? 1 : 0, g_beStat.theater, g_beStat.cells, g_beStat.hue,
                   g_beStat.rect[0], g_beStat.rect[1], g_beStat.rect[2], g_beStat.rect[3]);
            if (g_beStat.probed) {           /* reported once: a read-back per `arm` */
                printf("BIBENH|probe|px=%d|pink=%d|ground=%.2f,%.2f,%.2f|out=%.2f,%.2f,%.2f\n",
                       g_beStat.px, g_beStat.pink,
                       g_beStat.ground[0] * 255.0, g_beStat.ground[1] * 255.0,
                       g_beStat.ground[2] * 255.0, g_beStat.out[0] * 255.0,
                       g_beStat.out[1] * 255.0, g_beStat.out[2] * 255.0);
                g_beStat.probed = 0;
            } else if (g_beStat.armed)
                printf("BIBENH|probe|pending: no apron was drawn on screen since `bibdump arm`\n");
        }
    } else if (!strcmp(cmd, "decalenh")) {
        /* decalenh 0|1 -- the remastered craters and scorch marks (the decal_enh dial),
           for the A/B inside one run. */
        g_fx.decal_enh = (arg && *arg) ? (atoi(arg) != 0) : 1;
        printf("DECALENH|dial=%d\n", g_fx.decal_enh);
    } else if (!strcmp(cmd, "decaldump")) {
        /* decaldump -- what the last decal pass did with the remastered craters and scorch
           marks: drawn from the pack (path=enh) or not, and on how many cells. */
        printf("DECALENH|path=%s|have=%d|on=%d|dial=%d|enhanced=%d|theater=%d|cells=%d|cell=%d\n",
               g_deStat.path ? "enh" : "none", g_deHave ? 1 : 0, g_deOn ? 1 : 0,
               g_fx.decal_enh, g_fx.enabled ? 1 : 0, g_theater, g_deStat.cells, g_deCell);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_20_mottledump(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "mottledump")) {
        printf("MOTTLE|theater=%s|bank=%s|materials=%d|available=%d|drawn=%d|density=%.5f|strength=%.5f\n",
               g_pack.theater, g_mottlePath.c_str(), (int)g_mottle.size(),
               g_mottleActive ? 1 : 0, g_mottleDrawn, g_fx.mottle_density, g_fx.mottle_strength);
    } else if (!strcmp(cmd, "gfxsave")) {
        if (arg[0] && fx_save(&g_fx, arg)) printf("GFX|saved|%s\n", arg);
        else { printf("GFX|save FAILED|%s\n", arg); g_scriptFails++; }
    } else if (!strcmp(cmd, "gfxload")) {
        if (arg[0] && fx_load(&g_fx, arg)) {
            fx_lighting_select(&g_fx,fx_lighting_theater(g_pack.theater));
            fxp_apply_all_side_effects();
            printf("GFX|loaded|%s\n", arg);
        } else { printf("GFX|load FAILED|%s\n", arg); g_scriptFails++; }
    /* THE F5 PANEL'S STRUCTURES GROUP, as the last frame drew it: whether the light pass
       took its path (a dial off neutral and a normal target to read), how many buildings
       were drawn into that target with the cartridge structures' class, and the dials. */
    } else if (!strcmp(cmd, "livebench")) {
        /* Real tick/present loop from a prepared base. Use the player's pipelined
           TAA path by default: scripted screenshot barriers otherwise distort a
           throughput measurement. "capture" retains those barriers for image QA.
           Both modes keep the automated window hidden and the settings private. */
        double seconds=0.0;char mode[16]="play",extra=0;
        const int fields=sscanf(arg?arg:"","%lf %15s %c",&seconds,mode,&extra);
        if(!g_scriptOpts||fields<1||fields>2||!std::isfinite(seconds)||seconds<=0.0||seconds>1800.0
           ||(strcmp(mode,"play")&&strcmp(mode,"capture")))g_scriptFails++;
        else {
            const double old=g_run_seconds;g_run_seconds=seconds;
            const int oldSync=g_fxTaaSync;g_fxTaaSync=!strcmp(mode,"capture");
            printf("LIVEBENCH|begin|requested=%.1f|taa_sync=%d\n",seconds,g_fxTaaSync);
            const Uint64 start=SDL_GetPerformanceCounter();
            const int before=g_engineFrame,rc=game_loop(win,g_scriptOpts);
            const int sync=g_fxTaaSync;g_fxTaaSync=oldSync;
            printf("LIVEBENCH|requested=%.1f|elapsed=%.3f|ticks=%d|result=%d|taa_sync=%d\n",seconds,
                fprof_now_ms(start,SDL_GetPerformanceCounter())*0.001,g_engineFrame-before,rc,sync);
            if(rc==GAME_EXIT_ERROR)g_scriptFails++;
            g_run_seconds=old;fprof_flush();
        }
    } else if (!strcmp(cmd, "meshcaptest")) {
        if(!mesh_batch_selftest())g_scriptFails++;
    } else if (!strcmp(cmd, "physicsdump")) {
        destruction_budget_dump();vehicle_budget_dump();
        physics_capture();
        building_physics_capture();
    } else if (!strcmp(cmd, "renderdump")) {
        if(!arg||!*arg||!render_capture(arg))g_scriptFails++;
    } else if (!strcmp(cmd, "antperf")) {
        const int mode=arg?atoi(arg):-2;
        if(mode < -1 || mode>1) {printf("ANTPERF|invalid\n");g_scriptFails++;}
        else {g_antPerfOverride=mode;printf("ANTPERF|override=%d\n",mode);}
    } else if (!strcmp(cmd, "shorecachedump")) {
        water_shore_film_dump();
        water_array_cache_dump();
        shore_frame_dump();
    } else if (!strcmp(cmd, "meshperfdump")) {
        printf("MESHNORMALUNSHADED|loops=%llu|prepared=%llu\n",
               g_meshNormalUnshadedLoops,g_meshNormalUnshadedPrepared);
        actor_depth_dump();
        mesh_miss_dump();
        ambience_sample_report();
        mesh_batch_dump();mesh_prepared_draw_dump();mesh_prepared_bulk_dump();mesh_prepared_cache_dump();ebld_texture_ready_dump();livery_wanted_cache_dump();mesh_range_cull_dump();mesh_depth_direct_dump();clear_blend_gpu_dump();mesh_direct_glow_dump();
#ifdef _WIN32
        wave_static_report();
#endif
        evhc_pick_frame_dump();pick_projection_dump();world_snapshot_dump();
        printf("RESOLVE|ebld_model_of|hits=%lu|scans=%lu\n",g_ebldResolveHits,g_ebldResolveScans);
        printf("EBLDNOOP|early_outs=%lu\n",g_ebldPassEarlyOuts);
        printf("BODYBOUNDS|tested=%llu|culled=%llu\n",g_ebldBodyBoundsTests,g_ebldBodyBoundsCulled);
        printf("SCENERYCULL|tested=%llu|culled=%llu|unsupported=%llu\n",
               g_eterrPrepTests,g_eterrPrepCulled,g_eterrPrepUnsupported);
        printf("WALLSCOPE|cells=%lu|entered=%lu\n",g_ebldWallCullCells,g_ebldWallCullEntered);
        mesh_wind_unique_dump();
        mesh_pick_bounds_dump();
        printf("TERRAINSUNCACHE|hits=%lu|misses=%lu\n",g_terrainShadowHits,g_terrainShadowMisses);
    } else if (!strcmp(cmd, "vhdump")) {
        printf("VEHICLE|on=%d|active=%d|enhanced=%d|cartdraws=%ld|gamma=%.3f|bright=%.3f"
               "|contrast=%.3f|sat=%.3f|shade=%.3f|sun=%.3f|glow=%.3f|ao=%.3f\n",
               g_fxVehicleOn, fx_vehicle_active(&g_fx), g_fx.enabled ? 1 : 0, g_vhClassDraws,
               g_fx.vh_gamma, g_fx.vh_bright, g_fx.vh_contrast, g_fx.vh_sat, g_fx.vh_shade,
               g_fx.vh_sun, g_fx.vh_glow, g_fx.vh_ao);
    } else if (!strcmp(cmd, "stdump")) {
        printf("STRUCT|on=%d|active=%d|enhanced=%d|cartdraws=%ld|cartskips=%ld|gamma=%.3f|bright=%.3f"
               "|contrast=%.3f|sat=%.3f|shade=%.3f|sun=%.3f|glow=%.3f|ao=%.3f\n",
               g_fxStructOn, fx_struct_active(&g_fx), g_fx.enabled ? 1 : 0, g_strClassDraws, g_strClassSkips,
               g_fx.st_gamma, g_fx.st_bright, g_fx.st_contrast, g_fx.st_sat, g_fx.st_shade,
               g_fx.st_sun, g_fx.st_glow, g_fx.st_ao);
    /* WHAT IS UNDER THIS PIXEL, straight out of the sidebar's own hit test. The build
       rows follow the screen height now (hud640.h), so "row 6 exists and a click on it
       lands on row 6" is a claim that has to be measurable rather than looked at. Gate
       G38 walks every visible row with this. */
    } else if (!strcmp(cmd, "sbhit")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) {
            int col = -1, slot = -1;
            /* Lay the bar out first. A probe that only works after something happened
               to draw a frame is a probe that reports the PREVIOUS window's geometry,
               and the row count is exactly the thing being measured. */
            sb_layout(fbw, fbh);
            const SbHit h = sb_hit_at(c, r, &col, &slot);
            /* ONE NAME PER SbHit, IN ENUM ORDER, and the list has to grow with the
               enum. SBH_DATABASE was appended to SbHit and not here, so every probe on
               the new plate printed "?" -- the bounds test below turned what would have
               been a read off the end into a wrong answer, which is safer and just as
               wrong. G141's x=400 arm is what surfaced it. */
            static const char* NM[] = { "none", "item", "up", "down",
                                        "repair", "sell", "map", "radar",
                                        "options", "sidebar", "credits", "database",
                                        "power", "category", "locked", "meter" };
            const int n = (int)(sizeof NM / sizeof NM[0]);
            printf("SBHIT|%.0f,%.0f|%s|column=%d|slot=%d|rows=%d\n", c, r,
                   ((int)h >= 0 && (int)h < n) ? NM[(int)h] : "?", col, slot,
                   sb_visible_rows());
        } else { printf("SCRIPT|sbhit wants COL ROW\n"); g_scriptFails++; }
    /* WALK EVERY VISIBLE BUILD CELL and check that a click on its centre lands on that
       cell. It computes its own coordinates from the layout rather than being handed
       them, which is the point: the row count follows the screen height now, so a test
       carrying hardcoded pixels would have to be rewritten for every window size and
       would stop testing the thing it is named after. Gate G38. */
    /* THE WHOLE POINTER CHAIN OVER THE F5 PANEL, in one probe: does the panel swallow
       the motion event, does the game therefore learn where the pointer is, and does
       that leave the DOS sprite drawing rather than the 3D world cursor (which is under
       the panel and so invisible)? The panel swallowing motion is what broke this, and
       it is a fault no screenshot of a static frame can see, because the script `cursor`
       verb sets the position directly and bypasses the very step that failed. G39. */
    } else if (!strcmp(cmd, "panelclick")) {
        /* Same SDL button path as a real F5 click, available to hidden gates. */
        int x=0,y=0;
        if(sscanf(arg,"%d %d",&x,&y)!=2)g_scriptFails++;
        else {
            SDL_Event event;memset(&event,0,sizeof event);
            event.type=SDL_MOUSEBUTTONDOWN;event.button.button=SDL_BUTTON_LEFT;
            event.button.x=x;event.button.y=y;
            const int eaten=fxp_event(&event,fbw,fbh,1,1);
            event.type=SDL_MOUSEBUTTONUP;fxp_event(&event,fbw,fbh,1,1);
            printf("PANELCLICK|%d,%d|eaten=%d|tab=%d|new_sprites=%d\n",x,y,eaten,g_fxpTab,g_fx.new_sprites);
            if(!eaten)g_scriptFails++;
        }
    } else if (!strcmp(cmd, "panelprobe")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) {
            SDL_Event m;
            memset(&m, 0, sizeof m);
            m.type = SDL_MOUSEMOTION;
            m.motion.x = (int)c; m.motion.y = (int)r;
            const int eaten = fxp_event(&m, fbw, fbh, 1.0f, 1.0f);
            if (!eaten) { g_mouseScrC = c; g_mouseScrR = r; }
            update_cursor(fbw, fbh);
            const int sprite = (g_cursorOn && g_mouseScrC >= 0.0f &&
                                !(g_cursorOnMap && c3d_have())) ? 1 : 0;
            printf("PANELPROBE|%.0f,%.0f|panel=%d|motion_eaten=%d|onmap=%d|sprite=%d\n",
                   c, r, fxp_over_panel(c, fbh) ? 1 : 0, eaten,
                   g_cursorOnMap ? 1 : 0, sprite);
        } else { printf("SCRIPT|panelprobe wants COL ROW\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "sbwalk")) {
        sb_layout(fbw, fbh);
        const int rows = sb_visible_rows();
        int cells = 0, ok = 0;
        if (eh_enabled()) {
            /* THE ENHANCED HUD'S GRID is the art HUD's build grid composited EH_GRID_SHIFT
               rows lower, and a cell holds whatever the current category lists there: a
               buildable, a locked catalogue entry, or nothing past the end of the list.
               Each probe must answer for exactly what is drawn in its cell, at its own
               row and column. It has no scroll arrows (the wheel scrolls it), so the last
               probe is the row BELOW the last one drawn, which is the housing's foot and
               must not answer as a cell, or the hit grid would run past the drawn one. */
            for (int r = 0; r <= rows; r++) {
                for (int c = 0; c < H6_COLUMNS; c++) {
                    if (r == rows && c > 0) break;
                    const float cx = g_dbX0 + ((float)(rah_enabled()?RAH_GRID_X+c*RAH_DX:H6_COL_X[c]) + (rah_enabled()?RAH_CW:H6_CELL_W) * 0.5f) * g_h6Scale;
                    const float cy = g_dbY0 + ((float)(rah_enabled()?RAH_GRID_Y+r*RAH_DY:hud640_row_y(r) + EH_GRID_SHIFT)
                                               + (rah_enabled()?RAH_CH:H6_CELL_H) * 0.5f) * g_h6Scale;
                    const EH_Display* d = (r < rows) ? eh_display(c, r) : NULL;
                    const SbHit want = d ? (d->engine < 0 ? SBH_LOCKED : SBH_ITEM) : SBH_NONE;
                    int hc = -1, hs = -1;
                    const SbHit h = sb_hit_at(cx, cy, &hc, &hs);
                    const bool good = (h == want) && (!d || (hc == c && hs == r));
                    cells++;
                    if (good) ok++;
                    if (r == rows)
                        printf("SBWALK|below|at %.0f,%.0f|hit=%d|%s\n", cx, cy, (int)h,
                               good ? "none" : "MISS");
                    else if (!good)
                        printf("SBWALK|MISS|row=%d col=%d at %.0f,%.0f -> hit=%d c=%d s=%d want=%d\n",
                               r, c, cx, cy, (int)h, hc, hs, (int)want);
                }
            }
        } else if (sb_hud_active()) {
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < H6_COLUMNS; c++) {
                    const float cx = g_dbX0 + ((float)H6_COL_X[c] + H6_CELL_W * 0.5f) * g_h6Scale;
                    const float cy = g_dbY0 + ((float)hud640_row_y(r) + H6_CELL_H * 0.5f) * g_h6Scale;
                    int hc = -1, hs = -1;
                    const SbHit h = sb_hit_at(cx, cy, &hc, &hs);
                    const bool good = (h == SBH_ITEM && hc == c && hs == r);
                    cells++;
                    if (good) ok++;
                    else printf("SBWALK|MISS|row=%d col=%d at %.0f,%.0f -> hit=%d c=%d s=%d\n",
                                r, c, cx, cy, (int)h, hc, hs);
                }
            }
            /* The scroll arrows have to have moved down with the rows, or a taller bar
               puts them under the last cell. */
            {
                const float ax = g_dbX0 + ((float)H6_ARROW_X[0] + H6_ARROW_UP_W * 0.5f) * g_h6Scale;
                const float ay = g_dbY0 + ((float)hud640_arrow_y(rows) + H6_ARROW_UP_H * 0.5f) * g_h6Scale;
                int hc = -1, hs = -1;
                const SbHit h = sb_hit_at(ax, ay, &hc, &hs);
                printf("SBWALK|arrow|at %.0f,%.0f|hit=%s\n", ax, ay,
                       h == SBH_UP ? "up" : (h == SBH_DOWN ? "down" : "MISS"));
                cells++;
                if (h == SBH_UP) ok++;
            }
        }
        printf("SBWALK|rows=%d|barh=%d|scale=%.0f|probes=%d|ok=%d\n",
               rows, eh_enabled() ? hud_enhanced_height(rows) : hud640_bar_h(rows),
               g_h6Scale, cells, ok);
        if (cells != ok) g_scriptFails++;
    } else if (!strcmp(cmd, "newspritepose")) {
        /* Presentation-only fixture: change draw records, never the engine or saves.
           A subsequent simulation tick replaces these records normally. */
        int doing=-1,stage=-1,face=-1,count=0;
        if(sscanf(arg,"%d %d %d",&doing,&stage,&face)!=3||doing<0||doing>=31||stage<0||face<0||face>255)g_scriptFails++;
        else for(size_t k=0;k<g_objects.size();k++) {
            SimObject& actor=g_objects[k];
            if(actor.kind!=K_INFANTRY||strcmp(actor.type,"E1"))continue;
            actor.doing=doing;actor.dostage=stage;actor.face=face;
            actor.dying=doing==17||doing==20||(doing>=22&&doing<=26);count++;
        }
        printf("NEWSPRITES|fixture|action=%d|stage=%d|face=%d|actors=%d\n",doing,stage,face,count);
        if(!count)g_scriptFails++;
    } else if (!strcmp(cmd, "gfxpanel")) {
        /* THE HARNESS'S DOOR, and deliberately not cooked out: see fxp_toggle.
              gfxpanel 1            open it at wherever it was left
              gfxpanel 1 grass      open it and scroll to the group that row sits in
           The second form exists because the table is deeper than one screen: without
           it nothing below the fold can be photographed or asserted at all. */
        int want = 0; char row[64] = "";
        const int nread = sscanf(arg, "%d %63s", &want, row);
        want = (nread >= 1 && want) ? 1 : 0;
        if (want != fxp_is_open()) fxp_toggle();
        int scrolled = 1;
        if (want && row[0]) {
            scrolled = fxp_scroll_to(row, fbh);
            if (!scrolled) { printf("GFX|panel|no row named '%s'\n", row); g_scriptFails++; }
        }
        printf("GFX|panel=%s%s%s\n", fxp_is_open() ? "open" : "closed",
               (want && row[0] && scrolled) ? "|at=" : "",
               (want && row[0] && scrolled) ? row : "");
    } else if (!strcmp(cmd, "minimapoff")) {
        sb_set_radar(false);
        printf("MINIMAP|off\n");
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_21_radarcolour(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "radarcolour")) {
        /* THE COLOUR THE RADAR WOULD PAINT ONE CELL, and which atlas that came off.
           The radar only paints when the engine says the player has radar, so on a
           mission that has none the panel draws the house emblem and no picture gate can
           reach this path at all. That is exactly how the radar came to disagree with the
           ground when the DOS tile art landed: the per-cell average was taken off the
           cartridge atlas only, so the map read bright cartridge green under dark DOS
           olive, and nothing could see it. This prints the pair the read site picks. */
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            const PackCell* hit = NULL;
            for (size_t i = 0; i < g_pack.cell.size(); i++)
                if (g_pack.cell[i].x == cx && g_pack.cell[i].y == cy) {
                    hit = &g_pack.cell[i];
                    break;
                }
            if (!hit) {
                printf("SCRIPT|radarcolour|no cell at %d,%d\n", cx, cy);
                g_scriptFails++;
            } else {
                static const char* const SET[4] = { "cartridge", "dos", "remaster", "enhanced" };
                const int ts = terrain_texset_drawn();
                printf("RADAR|cell=%d,%d|drawing=%s|paints=%d,%d,%d"
                       "|cart=%d,%d,%d|dos=%d,%d,%d|remaster=%d,%d,%d|enhanced=%d,%d,%d|holes=%d\n",
                       cx, cy, SET[ts],
                       hit->avg[ts][0], hit->avg[ts][1], hit->avg[ts][2],
                       hit->avg[0][0], hit->avg[0][1], hit->avg[0][2],
                       hit->avg[1][0], hit->avg[1][1], hit->avg[1][2],
                       hit->avg[2][0], hit->avg[2][1], hit->avg[2][2],
                       hit->avg[3][0], hit->avg[3][1], hit->avg[3][2],
                       hit->holes);
            }
        } else { printf("SCRIPT|radarcolour wants CELLX CELLY\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "minimapon")) {
        sb_set_radar(true);
        printf("MINIMAP|on\n");
    /* ---- the cursor verbs -----------------------------------------------------------
       They move the same virtual mouse the SDL motion handler moves and run the same
       update_cursor the live loop runs, so a CURSOR line is evidence about the real
       hover path and a following `shot` shows the real pixels. */
    } else if (!strcmp(cmd, "cursor")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) {
            g_mouseScrC = c; g_mouseScrR = r;
            g_edgeDir = -1;   /* a parked pointer, not an edge scroll */
            update_cursor(fbw, fbh);
            /* onmap, the picked point and the blit size are appended so a gate can
               assert the stand-in sprite's size directly instead of inferring it from
               pixels: it is the number the camera used to be able to run away with. */
            printf("CURSOR|at=%.1f,%.1f|shape=%s|frames=%d|rate=%d|hotspot=%d,%d"
                   "|onmap=%d|world=%.3f,%.3f|scale=%.3f\n",
                   c, r, cur_name(cur_type()), cur_control(cur_type())->count,
                   cur_control(cur_type())->rate, cur_control(cur_type())->hx,
                   cur_control(cur_type())->hy,
                   g_cursorOnMap ? 1 : 0, g_cursorWX, g_cursorWZ,
                   cursor_match_scale(fbw, fbh));
        } else { printf("SCRIPT|cursor wants COL ROW\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cursorcell")) {
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            float c, r;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &c, &r);
            g_mouseScrC = c; g_mouseScrR = r;
            g_edgeDir = -1;   /* a parked pointer, not an edge scroll */
            update_cursor(fbw, fbh);
            printf("CURSORCELL|cell=%d,%d|at=%.1f,%.1f|shape=%s\n",
                   cx, cy, c, r, cur_name(cur_type()));
        } else { printf("SCRIPT|cursorcell wants CX CY\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cursorat")) {
        /* cursorat WX WZ -- the pointer on a world point given in cells, not a cell's
           centre: the map-edge scroll arrow answers only within 16 leptons of the map's
           bounds, which no cell centre is. */
        float wx, wz;
        if (sscanf(arg, "%f %f", &wx, &wz) == 2) {
            float c, r;
            world_to_screen(wx, terrain_y(wx, wz), wz, fbw, fbh, &c, &r);
            g_mouseScrC = c; g_mouseScrR = r;
            g_edgeDir = -1;   /* a parked pointer, not an edge scroll */
            update_cursor(fbw, fbh);
            printf("CURSORAT|world=%.3f,%.3f|at=%.1f,%.1f|picked=%.3f,%.3f|shape=%s\n",
                   wx, wz, c, r, g_cursorWX, g_cursorWZ, cur_name(cur_type()));
        } else { printf("SCRIPT|cursorat wants WX WZ\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cursorradar")) {
        /* cursorradar CX CY -- the pointer over that cell of the radar map, pressing
           nothing, addressed by cell as mmclick is so a script needs neither HUD's
           rectangle. */
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            minimap_layout(fbw, fbh);
            g_mouseScrC = (float)g_mmX + ((float)cx + 0.5f - g_mapX) * g_mmScale;
            g_mouseScrR = (float)g_mmY + ((float)cy + 0.5f - g_mapY) * g_mmScale;
            update_cursor(fbw, fbh);
            printf("CURSORRADAR|cell=%d,%d|at=%.1f,%.1f|onmap=%d|shape=%s\n", cx, cy,
                   g_mouseScrC, g_mouseScrR, g_cursorOnMap ? 1 : 0, cur_name(cur_type()));
        } else { printf("SCRIPT|cursorradar wants CX CY\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "cursorobj")) {
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("CURSOROBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly s = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(s, &c, &r);
                (void)aim_on_screen("CURSOROBJ", objlab(type, nth), c, r, fbw, fbh);
                g_mouseScrC = c; g_mouseScrR = r;
                update_cursor(fbw, fbh);
                /* WHERE THE POINTER LANDED versus where the thing it is pointing at is
                   actually drawn, both in cells, and the distance between them. Without
                   this the verb could only say which SHAPE appeared, so a pointer that
                   drew a body length behind the unit -- the terrain ray's hit rather than
                   the unit's own anchor -- reported exactly the same line as one standing
                   on it, and the fault was invisible to every gate. */
                const float ox = g_objects[oi].wx, oz = g_objects[oi].wz;
                const float gap = sqrtf((g_cursorWX - ox) * (g_cursorWX - ox)
                                      + (g_cursorWZ - oz) * (g_cursorWZ - oz));
                /* AND WHAT THE BARE RAY WOULD HAVE SAID, so a gate on `gap` cannot go
                   quietly vacuous: if the two ever agree everywhere the gate is measuring
                   a camera in which the fault cannot appear, not a fix. */
                float rx = 0.0f, rz = 0.0f;
                screen_to_world(c, r, fbw, fbh, &rx, &rz);
                const float rgap = sqrtf((rx - ox) * (rx - ox) + (rz - oz) * (rz - oz));
                /* THE SAME RAY ON THE PLANE THE OBJECT STANDS ON, closed form, and how
                   far the terrain search's answer is from it. raygap mixes two things:
                   whether the search found the ground, and how high up the figure the
                   aim point sits (the ray through a standing man's middle meets the
                   ground behind his feet, further the taller he is drawn). planegap is
                   the first alone: near zero on locally flat ground whatever the size
                   of the target, and about a cell when the search stops at the wrong
                   height. `tall` is the drawn height the aim point is half of, in
                   cells: the billboard for infantry, 0 for anything else. */
                float qx = 0.0f, qz = 0.0f;
                screen_to_plane(c, r, terrain_y(ox, oz), fbw, fbh, &qx, &qz);
                const float pgap = sqrtf((rx - qx) * (rx - qx) + (rz - qz) * (rz - qz));
                float twid = 0.0f, tall = 0.0f;
                if (g_objects[oi].kind == K_INFANTRY
                    && !infantry_quad_size(g_objects[oi], &twid, &tall))
                    tall = 0.0f;
                /* THE NEW FIELDS GO BEFORE shape=, NOT AFTER IT, and that is not
                   cosmetic. This line ended in `shape=X` from the day it was written and
                   at least one gate greps for that with the end-of-line anchor
                   (`shape=deploy$`, G73's opening click). Appending to the end turned that
                   gate red without touching anything it was about -- the pointer read
                   deploy exactly as before, the pattern simply stopped matching. Anything
                   added here goes in the middle, so the line keeps the tail it has
                   always had. */
                printf("CURSOROBJ|%s|at=%.1f,%.1f"
                       "|world=%.3f,%.3f|obj=%.3f,%.3f|gap=%.3f"
                       "|ray=%.3f,%.3f|raygap=%.3f|planegap=%.3f|tall=%.3f|shape=%s\n",
                       objlab(type, nth), c, r,
                       g_cursorWX, g_cursorWZ, ox, oz, gap, rx, rz, rgap, pgap, tall,
                       cur_name(cur_type()));
            }
        }
    } else if (!strcmp(cmd, "expectcursor")) {
        /* expectcursor NAME -- names are cursors.h's CUR_CONTROL names: normal, move,
           no-move, attack, select, enter, deploy, guard, sell, repair, ... */
        char want[24] = {0};
        if (sscanf(arg, "%23s", want) == 1) {
            const bool ok = !strcmp(want, cur_name(cur_type()));
            printf("EXPECTCURSOR|want=%s|have=%s|%s\n",
                   want, cur_name(cur_type()), ok ? "PASS" : "FAIL");
            if (!ok) g_scriptFails++;
        } else { printf("SCRIPT|expectcursor wants NAME\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "shroudgate")) {
        /* shroudgate CX CY -- what the CURSOR gate's own GAME_STATE_SHROUD fetch says
           about one cell (renamed from the cursors module's `shroudat` at assembly:
           the shroud module owns that verb name now; this one shows the raw entry
           plus the order-honesty gate's verdict). */
        int cx, cy;
        if (sscanf(arg, "%d %d", &cx, &cy) == 2) {
            const bool vis = cell_is_visible(cx, cy);
            if (g_shroudOk) {
                const CNCShroudStruct* sh = (const CNCShroudStruct*)&g_gateShroudBuf[0];
                if (cx >= g_shX && cx < g_shX + g_shW && cy >= g_shY && cy < g_shY + g_shH) {
                    const CNCShroudEntryStruct& e =
                        sh->Entries[(cy - g_shY) * g_shW + (cx - g_shX)];
                    printf("SHROUDAT|cell=%d,%d|visible=%d|mapped=%d|shadow=%d|gate=%s\n",
                           cx, cy, e.IsVisible ? 1 : 0, e.IsMapped ? 1 : 0,
                           (int)e.ShadowIndex, vis ? "visible" : "shrouded");
                } else {
                    printf("SHROUDAT|cell=%d,%d|OFF GRID %d,%d %dx%d|gate=%s\n",
                           cx, cy, g_shX, g_shY, g_shW, g_shH, vis ? "visible" : "shrouded");
                }
            } else {
                printf("SHROUDAT|cell=%d,%d|NO SHROUD STATE|gate=%s\n",
                       cx, cy, vis ? "visible" : "shrouded");
            }
        }
    } else if (!strcmp(cmd, "cursorstate")) {
        /* The full cursor state, for asserting animation: which MOUSE.SHP frame is
           actually in the texture right now (start + animframe). */
        const CurControl* cc = &CUR_CONTROL[cur_type()];
        printf("CURSORSTATE|shape=%s|animframe=%d/%d|shpframe=%d|rate=%d\n",
               cur_name(cur_type()), cur_anim_frame(), cc->count,
               cc->start + cur_anim_frame(), cc->rate);
    } else if (!strcmp(cmd, "cursoranim")) {
        /* cursoranim MS -- spin the cursor clock forward without rendering, so two
           shots can show two different animation frames deterministically. */
        const double ms = atof(arg);
        g_curStepMs -= ms;                    /* older step time = further into the anim */
        printf("CURSORANIM|advanced=%.0fms|shape=%s\n", ms, cur_name(cur_type()));
    } else if (!strcmp(cmd, "framebench")) {
        /* framebench N: draw the frame N times, each finished on the GPU, and print the
           median and the 90th percentile in milliseconds. For A/B cost measurements of a
           renderer feature against its own row off; the clock is the wall clock, so a
           busy machine reads slower and only a same-run comparison means anything. */
        const int n = atoi(arg) > 0 ? atoi(arg) : 60;
        int dw = fbw, dh = fbh;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        std::vector<double> ms;
        for (int i = 0; i < n; i++) {
            const Uint64 t0 = SDL_GetPerformanceCounter();
            draw_frame(dw, dh);
            glFinish();
            /* With OPENCNC3D_FRAMEPROF set, each pass's CPU time as the live loop reports
               it, the wait for the GPU being this mark's own section. */
            fprof_mark("gpu finish");
            fprof_end();
            gls_frame_end();
            ms.push_back((double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                         / (double)SDL_GetPerformanceFrequency());
        }
        fprof_flush();
        std::sort(ms.begin(), ms.end());
        printf("FRAMEBENCH|n=%d|median=%.2f|p90=%.2f\n", n, ms[ms.size() / 2],
               ms[(ms.size() * 9) / 10]);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_22_shot(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "shot")) {
        int dw = fbw, dh = fbh;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        /* A scripted shot of a PLAYTEST is the live frame: the game confined to the
           editor's map viewport, the whole editor chrome around it. Same arithmetic
           as game_loop. */
        const int dwFull2 = dw, dhFull2 = dh;
        int contained2 = 0;
        if (g_playFromEditor && !g_editOn) {
            EuiLayout PL2;
            eui_layout(dwFull2, dhFull2, &PL2);
            const int gx2 = (int)PL2.railW, gy2 = (int)PL2.topH;
            const int gw2 = (int)(PL2.sideX - PL2.railW);
            const int gh2 = (int)(PL2.barY - PL2.topH);
            if (gw2 > 64 && gh2 > 64) {
                g_vpOffX = gx2;
                g_vpOffY = dhFull2 - (gy2 + gh2);
                dw = gw2;
                dh = gh2;
                contained2 = 1;
            }
        }
        /* TAA: a still is the settled picture, so the blend is given its history first.
           The engine does not tick between these frames, and the per-frame housekeeping
           waits while they are drawn (fx_taa_settle_begin), so only the history moves. */
        for (int warm = fx_taa_settle_begin(); warm > 0; warm--) { draw_frame(dw, dh); gls_frame_end(); }
        fx_taa_settle_end();
        draw_frame(dw, dh);
        /* The editor panel is part of the picture in edit mode, and a scripted shot
           that omits it is not a shot of the editor -- which is exactly how an earlier
           spin test came back as four identical black crops and "proved" nothing. */
        if (g_editOn) {
            edit_draw_footprint(dw, dh);
            edit_draw_overlay(dw, dh);
            eui_draw_nogo(dw, dh);
            eui_draw_ahmark(dw, dh);
            eui_draw_waypoints(dw, dh);
            eui_draw_zones(dw, dh);
            eui_draw_tags(dw, dh);
            eui_draw(dw, dh);
        }
        /* No-op unless the pause dialog is open, which is what makes a scripted
           screenshot of it possible at all. */
        opt_draw(dw, dh, dw / 2, dh / 2);
        if (g_optOpen)   /* sized by the dialog, as the live loop sizes it */
            draw_cursor_top(dw, dh, true, (float)g_optScale);
        if (contained2) {
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, dwFull2, dhFull2);
            eui_draw(dwFull2, dhFull2);
            g_vpOffX = 0;
            g_vpOffY = 0;
        }
        glFinish();
        const bool ok = grab_and_write(arg, dwFull2, dhFull2);
        printf("SHOT|%s|%dx%d|%s\n", arg, dwFull2, dhFull2, ok ? "ok" : "FAILED");
        if (!ok) g_scriptFails++;
    } else if (!strcmp(cmd, "cheats")) {
        /* The cheat page, opened the way the star key opens it, so a gate exercises the
           real entry point rather than a private one. */
        if (nm_active()) {
            printf("CHEATS|REFUSED|network match\n");
        } else {
            cheat_show("SCRIPT");
            printf("CHEATS|open|page=%d|selected=%d\n", g_optState.page,
                   g_optState.selected);
        }
    } else if (!strcmp(cmd, "proximity")) {
        /* proximity CODE X Y -- would the engine let CODE be placed at X,Y as far as the
           base-adjacency rule is concerned? Gate G107 asks it either side of the Build
           Anywhere switch; it answers the same routine a real placement answers. */
        char code[16]; int px = -1, py = -1;
        if (sscanf(arg, "%15s %d %d", code, &px, &py) != 3) {
            printf("PROXIMITY|need CODE X Y\n");
        } else if (!BrainProximityOk) {
            printf("PROXIMITY|NO EXPORT (old TiberianDawn build)\n");
        } else {
            printf("PROXIMITY|%s|%d,%d|%s\n", code, px, py,
                   BrainProximityOk(0, code, px, py) ? "OK" : "REFUSED");
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "cheatset")) {
        /* cheatset <money|instant|tech|super|fog|invuln> <0|1>. Drives the same switch the
           checkbox drives, so a gate can turn one on without simulating a click. */
        char which[24] = {0};
        int on = 0, idx = -1;
        if (sscanf(arg, "%23s %d", which, &on) == 2) {
            if (!strcmp(which, "money"))   idx = DOPT_CH_MONEY;
            if (!strcmp(which, "instant")) idx = DOPT_CH_INSTANT;
            if (!strcmp(which, "tech"))    idx = DOPT_CH_TECH;
            if (!strcmp(which, "fog"))     idx = DOPT_CH_FOG;
            if (!strcmp(which, "invuln"))  idx = DOPT_CH_INVULN;
            if (!strcmp(which, "super"))   idx = DOPT_CH_SUPER;
            if (!strcmp(which, "buildany")) idx = DOPT_CH_BUILDANY;
        }
        cheat_defaults_once();
        if (nm_active()) {
            /* The same refusal the key gets. Not armed, not set: a switch left set here
               would act again the moment a single-player mission boots. */
            printf("CHEATSET|REFUSED|network match\n");
        } else if (idx >= 0) {
            g_cheatsArmed = true;   /* a script asking for a switch is asking for it to act */
            g_cheats.on[idx] = on ? 1 : 0;
            printf("CHEATSET|%s=%d\n", which, g_cheats.on[idx]);
        } else {
            printf("CHEATSET|FAILED|unknown switch [%s]\n", arg ? arg : "");
            g_scriptFails++;
        }
    } else if (!strcmp(cmd, "cheatdump")) {
        cheat_defaults_once();
        printf("CHEATDUMP|money=%d|instant=%d|tech=%d|fog=%d|invuln=%d"
               "|shroudon=%d|credits=%d\n",
               g_cheats.on[DOPT_CH_MONEY], g_cheats.on[DOPT_CH_INSTANT],
               g_cheats.on[DOPT_CH_TECH], g_cheats.on[DOPT_CH_FOG],
               g_cheats.on[DOPT_CH_INVULN], g_shroudOn, g_playerCredits);
        /* ON ITS OWN LINE, and deliberately. G77 matches the line above as a CONTIGUOUS
           run -- '|money=0|instant=0|tech=0|fog=1|invuln=0|shroudon=1|' -- so inserting a
           field anywhere inside it, even in the middle, silently turns that assertion into
           a no-op. This project has been bitten by exactly that three times. */
        printf("CHEATDUMP|super|on=%d|sent=%d|have=%d\n",
               g_cheats.on[DOPT_CH_SUPER], g_cheatSuperSent, BrainGrantSupers ? 1 : 0);
        printf("CHEATDUMP|sent|tech=%d|fog=%d|invuln=%d|haveinvuln=%d\n",
               g_cheatTechSent, g_cheatFogSent, g_cheatInvulnSent,
               BrainSetInvincible ? 1 : 0);
        /* NEW PREFIX, not a new field on the run above, for the reason that block spells
           out: G77 matches the first line as one contiguous string. */
        printf("CHEATDUMP|buildany|on=%d|sent=%d|have=%d\n",
               g_cheats.on[DOPT_CH_BUILDANY], g_cheatBuildAnySent,
               BrainSetBuildAnywhere ? 1 : 0);
        printf("CHEATDUMP|verdict|have=%d\n", BrainForceVerdict ? 1 : 0);
        {
            /* Every item's rectangle on the page as it is drawn, so a gate can prove
               nothing overlaps anything else. The cheat page grew from six rows to
               seven plus a second button row and the old geometry
               comment's "SIX rows ... still end clear" was the only thing standing
               between that and two controls sharing a pixel. */
            int i, x, y, w, h;
            for (i = 0; i < DOPT_CH_COUNT; i++)
                if (dopt_item_rect(&g_optState, i, &x, &y, &w, &h))
                    printf("CHEATRECT|%d|%s|%d,%d|%dx%d\n", i,
                           dopt_cheat_label(i), x, y, w, h);
        }
    } else if (!strcmp(cmd, "options")) {
        /* The pause dialog, driven headlessly through exactly the functions the
           keyboard and the mouse reach. `options` opens it; the rest of the verbs
           below act on it. */
        opt_show("SCRIPT");
        printf("OPTIONS|script|open|page=%d|selected=%d\n", g_optState.page,
               g_optState.selected);
    /* WHAT THE VISUALS PAGES SAY, and what the chain says back. The two must agree:
       the dialog holds nine booleans and the chain holds a float among other things, so
       "the checkbox is ticked" and "the picture has it" are two claims, not one. G42
       walks them together. */
    } else if (!strcmp(cmd, "dosdrawprobe")) {
        std::vector<unsigned char> bytes(8u * 1024u * 1024u);
        const bool ok = BrainGetState && BrainGetState(GAME_STATE_LAYERS, 0, bytes.data(), (unsigned)bytes.size());
        const CNCObjectListStruct* list = (const CNCObjectListStruct*)bytes.data();
        printf("DOSDRAW|ok=%d|count=%d\n", ok ? 1 : 0, ok ? list->Count : 0);
        if (ok) for (int li=0;li<list->Count && li<8192;li++) {
            const CNCObjectStruct& layer=list->Objects[li];
            if (g_dos2dRa && layer.FlashingFlags)
                printf("DOSDRAW|flash|%s|%s|id=%d|blush=%d|flags=%u|player=%s\n",
                       layer.TypeName, layer.AssetName, layer.ID,
                       layer.IsBlushing ? 1 : 0, layer.FlashingFlags, g_playerHouse);
            if (layer.Type==BUILDING || layer.Type==AIRCRAFT || layer.IsSelectedMask
                || (g_dos2dRa && layer.Type==INFANTRY))
                printf("DOSDRAW|layer|%s|asset=%s|frame=%d|size=%d,%d|dimensions=%d,%d|flags=%d|selected=%u|id=%d|sub=%d|pos=%d,%d\n",
                       layer.TypeName,layer.AssetName,layer.ShapeIndex,
                       layer.Width,layer.Height,layer.DimensionX,layer.DimensionY,
                       layer.DrawFlags,layer.IsSelectedMask,layer.ID,layer.SubObject,
                       layer.PositionX,layer.PositionY);
        }
        int fogHidden=0, fogPartial=0;
        for (size_t ci=0;ci<g_pack.cell.size();ci++) {
            const PackCell& c=g_pack.cell[ci];
            if (shroud_cell_hidden(c.x,c.y)) fogHidden++;
            if (shroud_shadow_at(c.x,c.y)>=0) fogPartial++;
        }
        printf("DOSDRAW|fog|hidden=%d|partial=%d\n",fogHidden,fogPartial);
        /* The ground marks Classic draws, split by kind. The engine exports a smudge cell
           only when its shape loaded from the theater archive, so a theater archive
           without the 1995 BIB, CR and SC members exports none of them and Classic draws
           bare ground under every building. */
        {
            std::vector<unsigned char> dyn(sizeof(CNCDynamicMapStruct) + 8192*sizeof(CNCDynamicMapEntryStruct));
            const bool dok = BrainGetState && BrainGetState(GAME_STATE_DYNAMIC_MAP, 0, dyn.data(), (unsigned)dyn.size());
            int total = 0, smudges = 0, bibs = 0, craters = 0, scorches = 0;
            if (dok) {
                const CNCDynamicMapStruct* dm = (const CNCDynamicMapStruct*)dyn.data();
                total = dm->Count < 8192 ? dm->Count : 8192;
                for (int i = 0; i < total; i++) {
                    const CNCDynamicMapEntryStruct& e = dm->Entries[i];
                    if (!e.IsSmudge) continue;
                    smudges++;
                    if (!strncmp(e.AssetName, "BIB", 3)) bibs++;
                    else if (!strncmp(e.AssetName, "CR", 2)) craters++;
                    else if (!strncmp(e.AssetName, "SC", 2)) scorches++;
                }
            }
            printf("DOSDRAW|dynamic|ok=%d|count=%d|smudges=%d|bibs=%d|craters=%d|scorches=%d\n",
                   dok ? 1 : 0, total, smudges, bibs, craters, scorches);
        }
        for (size_t ai=0;ai<g_efxAnims.size();ai++) {
            const EfxAnim& a=g_efxAnims[ai];
            if (a.etype>=0 && a.etype<80 && a.stages>0 && a.stage>=0
                && a.stage<a.stages)
                printf("DOSDRAW|anim|%s|frame=%d|stage=%d|type=%d\n",
                       a.name,a.start+a.stage,a.stage,a.etype);
        }
        printf("DOSDRAW|tibcells=%zu", g_tib.size());
        for (size_t i = 0; i < g_tib.size() && i < 8; i++)
            printf("|%d,%d,%d,%d", g_tib[i].x, g_tib[i].y, g_tib[i].kind, g_tib[i].stage);
        putchar('\n');
        if (BrainGetView) { int v[11]; BrainGetView(v); printf("DOSDRAW|view=%d,%d,%d,%d|map=%d,%d,%d,%d\n", v[4],v[5],v[0],v[1],v[6],v[7],v[8],v[9]); }
        if (ok) for (int i = 0; i < list->Count && i < 25; i++) {
            const CNCObjectStruct& o = list->Objects[i];
            printf("DOSDRAW|%d|%s|%s|frame=%u|pos=%d,%d|size=%d,%d|type=%d|sort=%d\n",
                   i, o.TypeName, o.AssetName, o.ShapeIndex, o.PositionX, o.PositionY,
                   o.Width, o.Height, o.Type, o.SortOrder);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "dosairprobe")) {
        /* What the last Classic frame drew for each aircraft: its body, its shadow and
           its rotor, each as the SHP's rectangle in framebuffer pixels from the top
           left, with the blend the shadows were tinted by and the colour of palette
           index 4 (LTGREEN), which a rotor drawn raw would show. */
        const Dos2DShadowBlend sb = dos2d_shadow_blend();
        const unsigned char* pal = dos2d_palette();
        printf("DOSAIR|frame|records=%zu|fb=%dx%d|theater=%s|tint=%d,%d,%d,%d"
               "|ltgreen=%d,%d,%d|shadows=%d\n",
               g_dos2dAirRecs.size(), g_fbW, g_fbH, g_pack.theater,
               sb.r, sb.g, sb.b, sb.a, pal[12], pal[13], pal[14], !g_dos2dShadowsOff);
        for (size_t i = 0; i < g_dos2dAirRecs.size(); i++) {
            const Dos2DAirRec& r = g_dos2dAirRecs[i];
            printf("DOSAIR|%s|id=%d|sub=%d|flags=%d|shadow=%d|drawn=%d"
                   "|rect=%.0f,%.0f,%.0f,%.0f\n",
                   r.asset, r.id, r.sub, r.flags, r.shadow, r.drawn,
                   r.x0, r.y0, r.x1, r.y1);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "dosanimprobe")) {
        /* What the last Classic frame drew for each animation: its SHP frame, the table
           it went through and its rectangle in framebuffer pixels from the top left,
           with the theater and the colour palette index 15 (WHITE) decodes to. */
        const unsigned char* pal = dos2d_palette();
        printf("DOSANIM|frame|records=%zu|theater=%s|white=%d,%d,%d\n",
               g_dos2dAnimRecs.size(), g_pack.theater, pal[45], pal[46], pal[47]);
        for (size_t i = 0; i < g_dos2dAnimRecs.size(); i++) {
            const Dos2DAnimRec& r = g_dos2dAnimRecs[i];
            printf("DOSANIM|%s|frame=%d|ghost=%d|trans=%d|rect=%.0f,%.0f,%.0f,%.0f\n",
                   r.name, r.frame, r.ghost, r.trans, r.x0, r.y0, r.x1, r.y1);
        }
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_23_ra3dprobe(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "ra3dprobe")) {
        /* What the last Red Alert 3D frame's sprite pass drew (ra3d_sprites_mod.h): its
           cards, the Tesla bolt's pieces among them, and the building parts an imported
           model stood in for. Run it after a `shot`. */
        printf("RA3DPROBE|frame|engineframe=%d|cards=%d|zap=%d|zapoff=%d|modelroots=%d"
               "|modelsubs=%d|fallbackbuildings=%d|treemodels=%d|marks=%d"
               "|vehiclemodels=%d|vehicleparts=%d\n",
               g_engineFrame, g_ra3dCards, g_ra3dZapCards, g_ra3dZapOff ? 1 : 0,
               g_ra3dModelRoots, g_ra3dModelSubs, g_ra3dFallbackBuildings,
               g_ra3dTreeModels, g_ra3dMarks, g_ra3dVehicleModels, g_ra3dVehicleCards);
        /* the structures going up by their placement (ebld_place.h) against their 1996 cards */
        printf("RA3DPROBE|place|models=%d|cards=%d\n", g_ra3dPlacedModels, g_ra3dPlacedCards);
        /* and OpenCNC3D's effects in place of the anim cards (ra3d_effects_mod.h) */
        ra3d_efx_probe();
        /* each unit and aircraft: whether its remastered model draws it (evhc_mod.h) or its
           1996 card, its point, the engine's facing and turret facing, its height (Tiberian
           Dawn's scale) and the lift it is drawn at, its strength, and with a model the
           model's box on the ground there at the facing it is drawn with (cells; height
           over the anchor's ground, the lift included) */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if ((o.kind != K_UNIT && o.kind != K_AIRCRAFT && o.kind != K_VESSEL) || o.id < 0)
                continue;
            int face = 0;
            float lift = 0.0f;
            const int mi = evhc_ra_pick(o, &face, &lift);
            WorldBox b; b.ok = false; b.x0 = b.x1 = b.z0 = b.z1 = b.y0 = b.y1 = 0.0f;
            if (mi >= 0) b = mesh_world_box(mi, o.wx, o.wz, face);
            printf("RA3DPROBE|vehicle|%s|id=%d|kind=%s|house=%s|remap=%d|model=%d|at=%.3f,%.3f"
                   "|face=%d|tface=%d|alt=%d|lift=%.3f|str=%d/%d|limbo=%d|visible=%d"
                   "|box=%.3f,%.3f,%.3f,%.3f|height=%.3f\n",
                   o.type, o.id,
                   o.kind == K_UNIT ? "unit" : o.kind == K_VESSEL ? "vessel" : "aircraft",
                   o.house, o.remap,
                   mi >= 0 ? 1 : 0, o.wx, o.wz, o.face, o.tface, o.alt, alt_lift(o), o.str,
                   o.maxstr, o.limbo ? 1 : 0, visible(o) ? 1 : 0, b.x0, b.x1, b.z0, b.z1,
                   b.ok ? b.y1 + lift - terrain_y(o.wx, o.wz) : -1.0f);
        }
        /* each bolt a model's coil fired: its source on the 2D game's ground, the
           nearest and furthest piece from it (the walk starts one 8-pixel step out), the
           target and the model's crown it was laid from */
        for (size_t i = 0; i < g_ra3dBolts.size(); i++) {
            const Ra3dBolt& b = g_ra3dBolts[i];
            printf("RA3DPROBE|bolt|source=%.2f,%.2f|near=%.2f|far=%.2f|target=%.2f,%.2f"
                   "|crown=%.2f,%.2f,%.2f\n", b.sx, b.sz, sqrtf(b.near2), sqrtf(b.far2),
                   b.tx, b.tz, b.cx, b.cy, b.cz);
        }
        /* each tree and ore mine: its engine cell, draw flags, sprite size, whether it
           hung from its top left, and the card's centre in cells; a tree drawn as its
           reused model, the point the model stands on */
        for (size_t i = 0; i < g_ra3dTerrainRecs.size(); i++) {
            const Ra3dTerrainRec& r = g_ra3dTerrainRecs[i];
            printf("RA3DPROBE|terrain|%s|cell=%d,%d|flags=%d|size=%dx%d|topleft=%d|centre=%.3f,%.3f"
                   "|model=%d|at=%.3f,%.3f\n",
                   r.type, r.cellX, r.cellY, r.flags, r.w, r.h, r.topLeft ? 1 : 0, r.cx, r.cz,
                   r.model ? 1 : 0, r.mx, r.mz);
        }
        /* each civilian building and tree drawn as a model reused from OpenCNC3D's art: the
           engine's cell and footprint, the point the model stands on and the model's box
           on the ground there (cells; y1 its height over the anchor's ground), and its
           stage (0 whole, 1 worn, 2 broken, 3 wrecked) */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!ebld_ra_ready(o) || (o.kind == K_BUILDING && !ebld_ra_civil(o.type))) continue;
            const int m = ebld_model_of(o.type);
            if (m < 0) continue;
            const WorldBox b = mesh_world_box(g_ebld[m].mesh[EBM_INTACT], o.wx, o.wz, draw_facing(o));
            const EbldBld* E = ebld_find(o);
            printf("RA3DPROBE|model|%s|%s|cell=%d,%d|foot=%dx%d|at=%.3f,%.3f|box=%.3f,%.3f,%.3f,%.3f"
                   "|height=%.3f|str=%d/%d|stage=%d\n",
                   o.kind == K_TERRAIN ? "tree" : "civil", o.type, o.cx, o.cy, o.fw, o.fh,
                   o.wx, o.wz, b.x0, b.x1, b.z0, b.z1,
                   b.ok ? b.y1 - terrain_y(o.wx, o.wz) : -1.0f, o.str, o.maxstr,
                   E ? E->stage : 0);
        }
        /* and every wall cell a reused piece stands on, by kind, and the cells in pieces */
        {
            int byKind[6] = { 0, 0, 0, 0, 0, 0 }, cells = 0;
            for (size_t i = 0; i < g_walls.size(); i++)
                if (g_walls[i].kind < 6) { byKind[g_walls[i].kind]++; cells++; }
            int broken = 0;
            for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
                 it != g_ebldBld.end(); ++it)
                if (it->first >= EBLD_WALL_KEY0 && it->second.stage != EB_INTACT) broken++;
            ebld_wall_models();
            printf("RA3DPROBE|walls|cells=%d|SBAG=%d|CYCL=%d|BRIK=%d|BARB=%d|WOOD=%d|FENC=%d"
                   "|models=%d,%d,%d,%d,%d|broken=%d|crates=%d|fields=%d\n",
                   cells, byKind[0], byKind[1], byKind[2], byKind[3], byKind[4], byKind[5],
                   g_ebldWallModel[0] >= 0, g_ebldWallModel[1] >= 0, g_ebldWallModel[2] >= 0,
                   g_ebldWallModel[3] >= 0, g_ebldWallModel[4] >= 0, broken,
                   g_ra3dCellsCrates, g_ra3dCellsFields);
        }
        /* the share of each body card and wall on screen, from the frame `ra3dcardvis`
           armed (type: the brain's object type, -1 a wall or a fence) */
        for (size_t i = 0; i < g_ra3dVis.size(); i++) {
            const Ra3dCardVis& v = g_ra3dVis[i];
            printf("RA3DPROBE|vis|%s|type=%d|full=%u|seen=%u|share=%.3f\n", v.art, v.type,
                   v.full, v.seen, v.full ? (double)v.seen / (double)v.full : 0.0);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "ra3danchor")) {
        /* ra3danchor 0|1 -- 0 centres every Red Alert sprite card on its draw point again,
           trees included, the drawing before the anchors were read */
        g_ra3dCentreAll = (arg && *arg) ? !atoi(arg) : false;
        printf("RA3DANCHOR|%d\n", g_ra3dCentreAll ? 0 : 1);
    } else if (!strcmp(cmd, "ra3dstand")) {
        /* ra3dstand 0|1 -- 0 puts the Red Alert sprite cards back where they stood before
           they stood on their own feet (ra3d_stand): centred on their draw point, a
           building lifted to its foot at its centre, so a gate can compare the two. */
        g_ra3dStandOff = (arg && *arg) ? !atoi(arg) : false;
        printf("RA3DSTAND|%d\n", g_ra3dStandOff ? 0 : 1);
    } else if (!strcmp(cmd, "ra3dcardvis")) {
        /* the next Red Alert 3D frame measures how much of each card is on screen
           (ra3d_sprites_mod.h); take a `shot`, then ra3dprobe prints it */
        g_ra3dVisArm = true;
        printf("RA3DCARDVIS|armed\n");
    } else if (!strcmp(cmd, "ra3dzap")) {
        /* ra3dzap 0|1 -- 0 leaves the Tesla bolt out when an imported model draws its
           coil, the drawing before the bolt was exempted, so a gate can find its pixels
           by difference within one frame. */
        g_ra3dZapOff = (arg && *arg) ? !atoi(arg) : false;
        printf("RA3DZAP|%d\n", g_ra3dZapOff ? 0 : 1);
    } else if (!strcmp(cmd, "dosshadows")) {
        /* dosshadows 0|1 -- leave out of Classic's frame every aircraft layer the
           engine draws with SHAPE_FADING | SHAPE_PREDATOR (shadows, flying rotors), so a
           gate can find their pixels by difference whatever the renderer made of them. */
        g_dos2dShadowsOff = (arg && *arg) ? !atoi(arg) : 0;
        printf("DOSSHADOWS|%d\n", !g_dos2dShadowsOff);
    } else if (!strcmp(cmd, "doscloakprobe")) {
        /* What the last Classic frame met for every vehicle and vessel in the view, one
           line per layer: the engine's cloak state and stage, the 1995 visual character
           worked out from them, the engine's draw flags, what was drawn for it (sprite,
           darken, shimmer, or hidden / invisible / omitted for nothing at all), and the
           SHP's rectangle in framebuffer pixels from the top left. */
        printf("DOSCLOAK|frame|records=%zu|engineframe=%d|player=%s|omit=%s\n",
               g_dos2dCloakRecs.size(), g_engineFrame, g_playerHouse,
               g_dos2dOmit[0] ? g_dos2dOmit : "-");
        for (size_t i = 0; i < g_dos2dCloakRecs.size(); i++) {
            const Dos2DCloakRec& r = g_dos2dCloakRecs[i];
            printf("DOSCLOAK|%s|id=%d|sub=%d|owner=%d|ours=%d|cloak=%d|cstage=%d|visual=%s"
                   "|flags=%d|as=%s|rect=%.0f,%.0f,%.0f,%.0f\n",
                   r.type, r.id, r.sub, r.owner, r.ours, r.cloak, r.cstage,
                   D2V_NAME[r.visual], r.flags, r.as, r.x0, r.y0, r.x1, r.y1);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "cloakprobe")) {
        /* The 3D view's cloaking vehicles: the engine's cloak state and stage, the share of
           each drawn (cloak_alpha; -1 is not drawn), whether it went to the see-through
           pass, how many that pass drew last frame, how many the Enhanced shimmer reached
           (fx_cloak_shimmer_apply) and each one's shimmer strength. */
        /* (pix: the shimmer's 1995 pixel in the scene target's pixels; overlays: whether
           the last frame marked the health bars and the other per-object overlays out of
           the chain's neighbourhood passes, fx_overlay_stamp) */
        printf("CLOAK3D|frame|engineframe=%d|ghosts=%d|shimmer=%d|pix=%.3f|overlays=%d\n",
               g_engineFrame, g_cloakGhosts, g_fxCloakShimmered,
               g_fxCloakShimmered > 0 ? g_cloakShimmerPix : 0.0f, g_fxOvStamped);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_UNIT || (o.cloak == 0 && strcmp(o.type, "STNK"))) continue;
            /* (tint: how much of the player's ghost's darkening it wears, cloak_tint) */
            printf("CLOAK3D|%s|id=%d|house=%s|ours=%d|cloak=%d|cstage=%d|alpha=%.3f|ghost=%d"
                   "|tint=%.3f|shimmer=%.3f\n",
                   o.type, o.id, o.house, cloak_ours(o) ? 1 : 0,
                   o.cloak, o.cstage, cloak_alpha(o), cloak_ghost(o) ? 1 : 0, cloak_tint(o),
                   cloak_shimmer_mode() ? cloak_shimmer(o) : 0.0f);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "occprobe")) {
        /* occprobe X Y W H: the placement grid's "a structure stands here" (place_cell_structure),
           one row per line, # occupied and . free, for the W x H cells from X,Y. */
        int x0 = 0, y0 = 0, w = 1, h = 1;
        if (sscanf(arg, "%d %d %d %d", &x0, &y0, &w, &h) == 4) {
            for (int y = y0; y < y0 + h; y++) {
                char row[80]; int n = 0;
                for (int x = x0; x < x0 + w && n < 79; x++) row[n++] = place_cell_structure(x, y) ? '#' : '.';
                row[n] = 0;
                printf("OCCPROBE|%d|%s\n", y, row);
            }
        } else { printf("SCRIPT|occprobe wants X Y W H\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "dosomit")) {
        /* dosomit TYPE | dosomit - -- leave every layer of every object of that type out
           of Classic's frame, whatever this renderer would have made of it: a gate's
           control leg, so what was drawn for the type is the difference of two frames. */
        snprintf(g_dos2dOmit, sizeof g_dos2dOmit, "%s",
                 (arg && *arg && strcmp(arg, "-")) ? arg : "");
        printf("DOSOMIT|%s\n", g_dos2dOmit[0] ? g_dos2dOmit : "-");
    } else if (!strcmp(cmd, "gfxprebuild")) {
        /* Let this automated run build ahead what the other modes need, as a player's run
           does, so the path can be measured: the frame hook's tasks and warm-up
           (gmw_prewarm), and, while Enhanced is not on screen, the remastered buildings'
           loading preparation, which a player's run did at loading (enh_ahead_on). */
        g_rtpAllow = 1;
        g_rtpAsked = true;
        ebld_prepare_required_loading();
        ebld_prepare_loading(2000.0);
        gmw_prewarm_loading();
        printf("GFXWIPE|prebuild allowed\n");
        fflush(stdout);
    } else if (!strcmp(cmd, "gfxwhoosh")) {
        /* gfxwhoosh PATH: the mode switch's rumble alone, through the mixer, panned as in
           play, to WAV. The verb's name predates the rumble; gates use it. */
        if (!arg || !*arg || !gmw_rumble_wav(arg)) {
            printf("SCRIPT|gfxwhoosh wants a writable PATH\n");
            g_scriptFails++;
        }
    } else if (!strcmp(cmd, "reveal")) {
        /* reveal [0|1] -- lift the shroud on THIS screen, as a surrender does for a
           spectator. Presentation only: the engine's exploration is untouched. For shots
           of a whole mission. */
        const int on = (arg && *arg) ? (atoi(arg) != 0) : 1;
        shroud_reveal(on);
        printf("REVEAL|%d\n", on);
    } else if (!strcmp(cmd, "gfxmode")) {
        /* gfxmode 0|1|2 -- Classic, N64 or Enhanced, through the very apply SPACE and the
           Visuals screen use (gmw_switch_quiet), without the wipe's wall-clock crossing. */
        const int m = (arg && *arg) ? atoi(arg) : 2;
        if (m >= 0 && m < FX_MODE_COUNT) {
            gmw_switch_quiet(m);
            printf("GFXMODE|%s|script|texset=%d\n", FX_MODE_NAME[m], (int)g_fx.texset);
            fflush(stdout);   /* (in order with the build lines on stderr, for G461) */
        } else { printf("SCRIPT|gfxmode wants 0, 1 or 2\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "gfxcycle")) {
        /* SPACE, headless: the same request the key makes. The switch itself happens in
           the next frame's hook, after the old picture has been copied. */
        gmw_request();
        printf("GFXWIPE|request|from=%s|state=%d|queued=%d\n",
               FX_MODE_NAME[fx_mode_of(&g_fx)], g_gmwState, g_gmwQueued);
        fflush(stdout);
    } else if (!strcmp(cmd, "gfxwipe")) {
        /* gfxwipe freeze | run | at SECONDS | report. The wipe runs on the wall clock;
           a gate stands it still and places it, so a shot of the middle of the crossing
           is the same picture every run. `at` sets the line and the title together. */
        char what[16] = {0};
        float at = 0.0f;
        const int na = sscanf(arg ? arg : "", "%15s %f", what, &at);
        if (na >= 1 && !strcmp(what, "freeze")) g_gmwFrozen = 1;
        else if (na >= 1 && !strcmp(what, "run")) g_gmwFrozen = 0;
        else if (na == 2 && !strcmp(what, "at")) { g_gmwT = at; if (g_gmwTitleT >= 0.0f) g_gmwTitleT = at; }
        else if (na >= 1 && strcmp(what, "report")) {
            printf("SCRIPT|gfxwipe wants freeze|run|at SECONDS|report\n");
            g_scriptFails++;
        }
        printf("GFXWIPE|state=%d|t=%.3f|title=%.3f|mode=%s|target=%s|frozen=%d|snap=%dx%d|font=%dx%d\n",
               g_gmwState, g_gmwT, g_gmwTitleT, FX_MODE_NAME[fx_mode_of(&g_fx)],
               FX_MODE_NAME[g_gmwTarget], g_gmwFrozen, g_gmwSnapW, g_gmwSnapH,
               g_gmwFontW, g_gmwFontH);
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_24_optvis(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "optvis")) {
        const DOPT_Profile* ovp = &g_optState.vis.prof[g_optState.vis.mode >= 0
                                                        && g_optState.vis.mode < DOPT_MODE_COUNT
                                                        ? g_optState.vis.mode : 0];
        printf("OPTVIS|page=%d|enhanced=%d|advdisabled=%d"
               "|bilinear=%d|gamma=%d|ss=%d|shadows=%d|ao=%d|light=%d|bloom=%d"
               "|grade=%d|crt=%d"
               "|fx_enabled=%d|fx_bilinear=%d|fx_gamma=%d|fx_ss=%.2f|fx_shadow=%d"
               "|fx_ao=%d|fx_light=%d|fx_bloom=%d|fx_grade=%d|fx_crt=%d"
               /* APPENDED AT THE END on purpose: G42 matches substrings of this line, so
                  a new field in the middle would silently change what its patterns mean.
                  hud is the checkbox, sb_hud the sidebar that is actually being drawn --
                  two claims, like every other pair here, and the pair that the project owner's "not
                  working at all" report needed. */
               "|hud=%d|fx_hud=%d|sb_hud=%d\n",
               g_optState.page, g_optState.vis.mode != DOPT_MODE_CLASSIC,
               dopt_item_disabled(&g_optState, DOPT_V_ADVANCED),
               /* THE MODE IN USE's checkboxes, which are the ones its dials must match.
                  The tab the Advanced page is editing is on the OPTMODE line below. */
               ovp->elem[DOPT_VE_BILINEAR],
               ovp->elem[DOPT_VE_GAMMA],
               ovp->elem[DOPT_VE_SUPERSAMPLE],
               ovp->elem[DOPT_VE_SHADOWS],
               ovp->elem[DOPT_VE_OCCLUSION],
               ovp->elem[DOPT_VE_LIGHT],
               ovp->elem[DOPT_VE_BLOOM],
               ovp->elem[DOPT_VE_GRADE],
               ovp->elem[DOPT_VE_CRT],
               g_fx.enabled, g_fx.bilinear, g_fx.gamma_on, g_fx.ss_scale,
               g_fx.shadow_on, g_fx.ssao_on, g_fx.lights_on, g_fx.bloom_on,
               g_fx.grade_on, g_fx.crt_on,
               ovp->elem[DOPT_VE_NEWHUD], g_fx.new_hud, sb_hud_is_new());
        /* THE GRAPHICS MODES, on a line of their own for the reason OPTMOUSE gives. The mode
           the dialog holds and the one the two switches say (fx_mode), the tab the Advanced
           page is editing, and for each mode what choosing it would give for the rows that
           tell the three apart. `fx_` fields are what is on screen now. */
        {
            const DOPT_Visuals* ov = &g_optState.vis;
            printf("OPTMODE|mode=%d|fx_mode=%d|tab=%d|fx_enabled=%d|fx_exp=%d"
                   "|vsync=%d|fx_vsync=%d|fps=%d|fx_fps=%d"
                   "|n_bilinear=%d|n_hud=%d|n_tex=%d|e_bloom=%d|e_trees=%d|e_tex=%d"
                   "|r_grass=%d|r_audio=%d|r_soldiers=%d"
                   "|fx_bloom=%d|fx_trees=%d|fx_grass=%d|fx_audio=%d|fx_tex=%d|drawing=%s\n",
                   ov->mode, fx_mode_of(&g_fx), g_optState.advTab, g_fx.enabled,
                   g_fx.experimental_textures, ov->vsync, (int)(g_fx.vsync + 0.5f), ov->fps,
                   g_fx.show_stats,
                   ov->prof[DOPT_MODE_N64].elem[DOPT_VE_BILINEAR],
                   ov->prof[DOPT_MODE_N64].elem[DOPT_VE_NEWHUD],
                   ov->prof[DOPT_MODE_N64].texset,
                   ov->prof[DOPT_MODE_ENHANCED].elem[DOPT_VE_BLOOM],
                   ov->prof[DOPT_MODE_ENHANCED].elem[DOPT_VE_TREES],
                   ov->prof[DOPT_MODE_ENHANCED].texset,
                   ov->prof[DOPT_MODE_N64].elem[DOPT_VE_GRASS],
                   ov->prof[DOPT_MODE_N64].elem[DOPT_VE_NEWAUDIO],
                   ov->prof[DOPT_MODE_N64].elem[DOPT_VE_SOLDIERS],
                   g_fx.bloom_on, g_fx.tree3d, g_fx.grass, g_fx.new_audio,
                   (int)(g_fx.texset + 0.5f), fx_texset_name(fx_texset_get()));
        }
        /* THE MOUSE SCHEME GETS ITS OWN LINE and is not another field on the one above, for the
           reason the control-group diagnostic states out loud: gate patterns anchored to
           the end of a line go silently dead the moment that line grows, and the HUD
           triple is read with exactly such an anchor. Two claims here as everywhere else
           on this screen -- the checkbox, and the dial the event boundary actually
           reads. */
        printf("OPTMOUSE|scheme=%d|fx_scheme=%d|enhanced=%d\n",
               g_optState.gp.on[DOPT_G_MOUSE], fx_mouse_scheme(&g_fx), g_fx.enabled);
        /* THE DISPLAY ROWS, on a line of their own for the reason OPTMOUSE gives. Two
           claims per row again: the dialog's value and the dial it wrote. */
        {
            int nfit = 0, k;
            for (k = 0; k < g_optState.vis.nres; k++)
                if (g_optState.vis.res_fit[k]) nfit++;
            /* The three display fields are APPENDED, for the reason OPTVIS gives: the
               gates that read this line match substrings of it. */
            printf("OPTDISP|mode=%d|res=%d|nres=%d|uiscale=%d|resdisabled=%d|uidisabled=%d"
                   "|fx_mode=%d|fx_res=%dx%d|fx_ui=%d|sb_div=%d"
                   "|desktop=%dx%d|usable=%dx%d|nfit=%d\n",
                   g_optState.vis.dispmode, g_optState.vis.residx, g_optState.vis.nres,
                   ovp->uiscale,
                   dopt_item_disabled(&g_optState, DOPT_VE_RESOLUTION),
                   dopt_item_disabled(&g_optState, DOPT_VE_UISCALE),
                   (int)g_fx.display_mode, (int)g_fx.res_w, (int)g_fx.res_h,
                   (int)g_fx.ui_scale, g_sbUiDiv,
                   g_resInfo.deskw, g_resInfo.deskh, g_resInfo.usablew, g_resInfo.usableh,
                   nfit);
        }
        /* THE PERSPECTIVE ROW (v0.6.8), on a line of its own for the same reason: the
           dialog's value, the dial, and the yaw the camera actually holds. */
        printf("OPTPERSP|value=%d|disabled=%d|fx_persp=%d|yaw=%.1f|enhanced=%d"
               "|pitch=%.1f|fov=%.1f|dist=%.2f\n",
               ovp->perspective,
               dopt_item_disabled(&g_optState, DOPT_VE_PERSPECTIVE),
               (int)(g_fx.perspective + 0.5f), g_camYaw * 180.0f / (float)M_PI + 0.0f,
               g_fx.enabled, n64_pitch() * 180.0f / (float)M_PI, cam_fovy_deg(), g_fx.iso_dist);
        /* EVERY RECTANGLE ON THE ADVANCED PAGE while that is the page showing, so a gate
           can prove no two controls share a pixel. The cheat page already carries this
           dump for the same reason, and this column has just grown a twelfth row: the
           only thing standing between that and a checkbox drawn through the OK button was
           arithmetic in a comment. Same field order as that dump, so one reader does
           both. */
        if (g_optState.page == DOPT_PAGE_ADVANCED) {
            int i, x, y, w, h;
            for (i = 0; i < DOPT_A_COUNT; i++)
                if (dopt_item_rect(&g_optState, i, &x, &y, &w, &h))
                    printf("ADVRECT|%d|%s|%d,%d|%dx%d\n", i,
                           dopt_item_label(&g_optState, i), x, y, w, h);
            /* THE DROP ROWS' VALUE BOXES, on a prefix of their own (G121 and G143 count
               ADVRECT lines and split them by position): where the row's label ends,
               where its box starts, and the least width the box's widest entry needs.
               A label running under its box is what this line exists to show: three
               rows did, for a day, while every rectangle audit was green. */
            for (i = 0; i < DOPT_VE_COUNT; i++) {
                int bx, by, bw, bh;
                if (!dopt_texset_box_rect_pub(&g_optState, i, &bx, &by, &bw, &bh)) continue;
                int rx, ry, rw, rh, lx;
                if (!dopt_item_rect(&g_optState, i, &rx, &ry, &rw, &rh)) continue;
                lx = rx + DOPT_A_BOX + 6;   /* where dopt_draw_advanced prints the label */
                printf("ADVDROP|%d|%s|lab=%d..%d|box=%d,%d|%dx%d|need=%d|gap=%d\n", i,
                       dopt_item_label(&g_optState, i), lx,
                       lx + g_optState.labw[i] - 1, bx, by, bw, bh,
                       dopt_drop_need_pub(&g_optState, g_dbPack, i),
                       bx - (lx + g_optState.labw[i]));
            }
        }
    } else if (!strcmp(cmd, "optgp")) {
        /* WHAT THE GAMEPLAY PAGE SAYS, AND WHAT THE GAME SAYS BACK. Two claims per switch.
           ITS OWN PREFIX, and not another field on OPTVIS: G63's OPTVIS pattern is anchored
           with $ on sb_hud and dies the moment that line grows.
           fx_enabled is printed so a gate can assert INDEPENDENCE. */
        int hx = 0, hy = 0, hw = 0, hh = 0;
        const int head = dopt_gp_head_rect(&g_optState, g_dbPack, &hx, &hy, &hw, &hh);
        /* cash= sits BEFORE fx_enabled= and never at the end: box= is extracted anchored
           to the end of the line, so a field appended after it would break that read. */
        printf("OPTGP|page=%d|scheme=%d|fx_scheme=%d|push=%d|fx_push=%d|cash=%d|fx_cash=%d"
               "|wasd=%d|fx_wasd=%d|fx_enabled=%d"
               "|head=%d|headrect=%d,%d %dx%d|box=%d..%d,%d..%d\n",
               g_optState.page,
               g_optState.gp.on[DOPT_G_MOUSE], fx_mouse_scheme(&g_fx),
               g_optState.gp.on[DOPT_G_RPUSH], g_fx.right_drag_scroll,
               g_optState.gp.on[DOPT_G_CASHTICK], g_fx.cash_tick,
               g_optState.gp.on[DOPT_G_WASD], g_fx.wasd_scroll,
               g_fx.enabled, head, hx, hy, hw, hh,
               DOPT_V_X, DOPT_V_X + DOPT_V_W - 1, DOPT_V_Y, DOPT_V_Y + DOPT_V_H - 1);
        if (g_optState.page == DOPT_PAGE_GAMEPLAY) {
            int i, x, y, w, h;
            for (i = 0; i < DOPT_G_COUNT; i++)
                if (dopt_item_rect(&g_optState, i, &x, &y, &w, &h))
                    printf("GPRECT|%d|%s|%d,%d|%dx%d\n", i,
                           dopt_item_label(&g_optState, i), x, y, w, h);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "optctl")) {
        /* WHAT THE GAME CONTROLS PAGE HOLDS, READ WITHOUT TOUCHING IT. The five values
           could only be read off the line optslider prints, and that line is printed
           AFTER a drag, so reading all five untouched took one run per slider. This
           verb moves nothing, so a gate can ask what a player is handed.

           seeded says whether the block has been filled in yet, and tick is the answer
           game_speed_setting is giving the tick loop at this instant. Both halves are
           printed because the promise is that they AGREE: before the dialog is opened
           the block is still zero and the tick rate comes from the shipped defaults,
           and after it is seeded it comes from the same place, so a player's first
           mission must not change pace the first time ESC is pressed.

           THE ship_ HALF IS THE SHIPPED BLOCK ITSELF, and it is here because the live
           block cannot stand in for it. Opening the dialog seeds speed and scroll out of
           dopt_settings_init, but it then overwrites all three VOLUMES with what the
           mixer is actually playing at, so the numbers on the sliders are an answer about
           this launch's volume switches and not about the shipped defaults at all. A
           reader of the first half alone would think the volume defaults were covered
           when changing them could not move it. These five come straight out of the
           seeder and move the moment it does. */
        DOPT_Settings shipped;
        dopt_settings_init(&shipped);
        printf("OPTCTL|seeded=%d|speed=%d|scroll=%d|music=%d|sound=%d|speech=%d"
               "|tick=%d|vol_top=%d"
               "|ship_speed=%d|ship_scroll=%d|ship_music=%d|ship_sound=%d|ship_speech=%d\n",
               g_optSeeded ? 1 : 0,
               g_optState.set.speed, g_optState.set.scrollrate,
               g_optState.set.music, g_optState.set.sound, g_optState.set.speech,
               game_speed_setting(), DOPT_VOL_TOP,
               shipped.speed, shipped.scrollrate,
               shipped.music, shipped.sound, shipped.speech);
        fflush(stdout);
    } else if (!strcmp(cmd, "optscroll")) {
        /* optscroll N: the wheel, headless. It calls dopt_scroll, which is exactly what
           the SDL_MOUSEWHEEL arm of both dialog loops calls, so what a gate proves with
           this is the shipped path and not a setter standing beside it. Positive scrolls
           down. The rows come back under their own prefix rather than ADVRECT's, because
           the swapped-buttons gate counts ADVRECT lines and a second source of them would
           silently change what that count means. */
        const int delta = (arg && *arg) ? atoi(arg) : 1;
        opt_scroll(delta);
        printf("OPTIONS|script|scroll|delta=%d|page=%d|advtop=%d\n", delta,
               g_optState.page, g_optState.advTop);
        if (g_optState.page == DOPT_PAGE_ADVANCED) {
            int i, x, y, w, h;
            for (i = 0; i < DOPT_A_COUNT; i++)
                if (dopt_item_rect(&g_optState, i, &x, &y, &w, &h))
                    printf("ADVROW|%d|%s|%d,%d|%dx%d\n", i,
                           dopt_item_label(&g_optState, i), x, y, w, h);
        }
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_25_opttex(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "opttex") || !strcmp(cmd, "optinf") || !strcmp(cmd, "optpersp")) {
        /* One verb per drop list, sharing every leg: `opttex` drives the terrain row and
           `optinf` the infantry one, so a gate can say which it means. */
        const int g_optTexRow = !strcmp(cmd, "optinf")   ? DOPT_VE_INFSET
                              : !strcmp(cmd, "optpersp") ? DOPT_VE_PERSPECTIVE
                              :                            DOPT_VE_TEXSET;
        /* THE TERRAIN-ART DROP LIST, driven headlessly. It is the one control on the
           Advanced page that optclick cannot reach, because its entries are not dialog
           items -- they are drawn over them and hit-tested ahead of them -- so it needs
           a verb of its own or it could only ever be tested by a human looking.
             opttex              report
             opttex open|close   work the list
             opttex hover N      put the pointer on entry N (this is what raises a tooltip)
             opttex pick N       click entry N, which a disabled entry refuses */
        int n = -1;
        char what[24] = {0};
        const int nargs = sscanf(arg, "%23s %d", what, &n);
        if (nargs >= 1 && !strcmp(what, "open")) {
            int bx, by, bw, bh;
            if (g_optState.page == DOPT_PAGE_ADVANCED
                && !dopt_texset_box_rect_pub(&g_optState, g_optTexRow, &bx, &by, &bw, &bh)) {
                /* SCROLL THE WELL TO THE ROW, the way optclick does: a row past the fold
                   has no rectangle on purpose, and a list cannot open on a row that is
                   not showing. The Perspective row pushed the infantry art
                   row past the fold at every size, which is how this arm was found
                   missing: G202 could open its list only while the list's row happened
                   to fit. Same clamp as optclick's. */
                if (dopt_adv_reveal(&g_optState, g_optTexRow))
                    printf("OPTIONS|script|scrolled|advTop=%d|for=%s\n", g_optState.advTop, cmd);
                else
                    printf("OPTIONS|script|%s|the tab on screen has no such row\n", cmd);
            }
            g_optState.texdrop = g_optTexRow;
        }
        else if (nargs >= 1 && !strcmp(what, "close")) { g_optState.texdrop = -1;
                                                         g_optState.texhot = -1; }
        else if (nargs == 2 && (!strcmp(what, "hover") || !strcmp(what, "pick"))) {
            int x, y, w, h;
            if (!dopt_texset_item_rect_pub(&g_optState, g_optTexRow, n, &x, &y, &w, &h)) {
                printf("SCRIPT|opttex|entry %d has no rectangle (list shut, or row "
                       "scrolled out of the well)\n", n);
                g_scriptFails++;
            } else if (!strcmp(what, "hover")) {
                em_opt_motion(&g_optState, x + w / 2, y + h / 2);
            } else {
                em_opt_press(&g_optState, x + w / 2, y + h / 2);
            }
        } else if (nargs >= 1) {
            printf("SCRIPT|opttex wants open|close|hover N|pick N\n");
            g_scriptFails++;
        }
        {
            int i;
            int bx, by, bw, bh;
            const int haverow = dopt_texset_box_rect_pub(&g_optState, g_optTexRow, &bx,&by,&bw,&bh);
            printf("%s|page=%d|advTop=%d|boxrect=%d|open=%d|value=%d|dos_tex_ok=%d|hot=%d",
                   g_optTexRow == DOPT_VE_INFSET ? "OPTINF"
                   : g_optTexRow == DOPT_VE_PERSPECTIVE ? "OPTPERSP" : "OPTTEX",
                   g_optState.page, g_optState.advTop, haverow,
                   g_optState.texdrop == g_optTexRow,
                   g_optTexRow == DOPT_VE_INFSET ? g_optState.vis.prof[g_optState.advTab].infset
                   : g_optTexRow == DOPT_VE_PERSPECTIVE ? g_optState.vis.prof[g_optState.advTab].perspective
                                                        : g_optState.vis.prof[g_optState.advTab].texset,
                   g_optState.vis.dos_tex_ok, g_optState.texhot);
            /* The entries by the row's own count and text, so the Perspective list (two
               entries, no art tooltips) reads through the same door; for the two art
               rows count and text are what they were, so those lines do not move. */
            {
                const int nent = dopt_drop_count(&g_optState, g_optTexRow);
                for (i = 0; i < nent; i++) {
                    if (!dopt_drop_listed(g_optTexRow, i)) continue;   /* withdrawn art */
                    const char* tip = g_optTexRow == DOPT_VE_PERSPECTIVE
                                    ? NULL : dopt_texset_tooltip(&g_optState, i);
                    printf("|%d=%s%s", i, dopt_drop_text(&g_optState, g_optTexRow, i),
                           tip ? " (DISABLED)" : "");
                }
            }
            if (g_optTexRow == DOPT_VE_PERSPECTIVE)
                printf("|fx_persp=%d|yaw=%.1f|enhanced=%d|pitch=%.1f|fov=%.1f|dist=%.2f\n",
                       (int)(g_fx.perspective + 0.5f), g_camYaw * 180.0f / (float)M_PI + 0.0f,
                       g_fx.enabled, n64_pitch() * 180.0f / (float)M_PI, cam_fovy_deg(),
                       g_fx.iso_dist);
            else if (g_optTexRow == DOPT_VE_INFSET)
                printf("|fx_infset=%d|drawing=%s\n", (int)g_fx.infset,
                       fx_infset_name(fx_infset_get()));
            else
                /* `asked` AND `drawing`, because they are not the same thing and the
                   line used to print only the first while calling it "drawing". A pack
                   with no DOS atlas answers the request with the cartridge, and the
                   readout said DOS: the one instrument that could have named this bug
                   was repeating the request back. */
                printf("|fx_texset=%d|asked=%s|drawing=%s|atlasN64=%d|atlasDos=%d|atlasNow=%d\n",
                       (int)g_fx.texset, fx_texset_name(fx_texset_get()),
                       fx_texset_name(terrain_texset_drawn()),
                       g_pack.terrainTex, g_pack.terrainTexDos, terrain_atlas_index());
            if (g_optState.texhot >= 0) {
                const char* tip = dopt_texset_tooltip(&g_optState, g_optState.texhot);
                if (tip) printf("OPTTEX|tooltip|%s\n", tip);
            }
        }
    } else if (!strcmp(cmd, "optres")) {
        /* THE RESOLUTION LIST, driven headlessly: the opttex family's twin for the one
           drop list whose entries come from the display, with the legs that list needs
           and the others do not.
             optres                 report
             optres open|close      work the list (open scrolls the current entry into view)
             optres hover N         put the pointer on entry N (raises its tip)
             optres pick N          click entry N, scrolled into view first; a greyed entry refuses
             optres scroll D        the wheel, D rows, while the list is open
             optres bar upper|lower press the slider well at its top or bottom pixel
             optres inject DW DH UW UH W1xH1,W2xH2,...
                                    build the list for THAT display instead of this one:
                                    desktop DWxDH, usable room UWxUH, the driver's modes
           The readout carries every entry, with (DISABLED) after one the open list
           refuses (through the same tooltip the pointer would raise), and then what the
           list was built from: the dial, the desktop, the usable room, the counts, and
           where the desktop landed. */
        int n = -1;
        char what[24] = {0};
        const int nargs = sscanf(arg, "%23s %d", what, &n);
        if (nargs >= 1 && !strcmp(what, "inject")) {
            int dw = 0, dh = 0, uw = 0, uh = 0, at = 0;
            char list[512] = {0};
            if (sscanf(arg, "%23s %d %d %d %d %511s", what, &dw, &dh, &uw, &uh, list) == 6) {
                const char* s = list;
                g_resInject.n = 0;
                while (*s && g_resInject.n < (int)(sizeof g_resInject.mw / sizeof g_resInject.mw[0])) {
                    int w = 0, h = 0, used = 0;
                    if (sscanf(s, "%dx%d%n", &w, &h, &used) < 2 || used <= 0) break;
                    g_resInject.mw[g_resInject.n] = w;
                    g_resInject.mh[g_resInject.n] = h;
                    g_resInject.n++;
                    s += used;
                    if (*s == ',') s++;
                }
                g_resInject.on = 1;
                g_resInject.deskw = dw; g_resInject.deskh = dh;
                g_resInject.usablew = uw; g_resInject.usableh = uh;
                vis_seed_res(&g_optState.vis);
                g_optState.texdrop = -1;
                g_optState.texhot = -1;
                g_optState.restop = 0;
                at = g_resInject.n;
                printf("OPTRES|inject|desktop=%dx%d|usable=%dx%d|modes=%d|nres=%d\n",
                       dw, dh, uw, uh, at, g_optState.vis.nres);
            } else {
                printf("SCRIPT|optres inject wants DESKW DESKH USABLEW USABLEH W1xH1,W2xH2,...\n");
                g_scriptFails++;
            }
        }
        else if (nargs >= 1 && !strcmp(what, "open")) {
            int bx, by, bw, bh;
            if (g_optState.page == DOPT_PAGE_ADVANCED
                && !dopt_texset_box_rect_pub(&g_optState, DOPT_VE_RESOLUTION, &bx, &by, &bw, &bh)) {
                /* The same well scroll opttex does, for a row past the fold. */
                dopt_adv_reveal(&g_optState, DOPT_VE_RESOLUTION);
                printf("OPTIONS|script|scrolled|advTop=%d|for=%s\n", g_optState.advTop, cmd);
            }
            dopt_drop_open(&g_optState, DOPT_VE_RESOLUTION);
        }
        else if (nargs >= 1 && !strcmp(what, "close")) { g_optState.texdrop = -1;
                                                         g_optState.texhot = -1; }
        else if (nargs == 2 && !strcmp(what, "scroll")) {
            if (g_optState.texdrop != DOPT_VE_RESOLUTION) {
                printf("SCRIPT|optres scroll|the list is not open\n");
                g_scriptFails++;
            } else {
                opt_scroll(n);
            }
        }
        else if (nargs >= 1 && !strcmp(what, "bar")) {
            char half[16] = {0};
            int bx, by, bw, bh;
            sscanf(arg, "%23s %15s", what, half);
            if (!dopt_res_bar_rect(&g_optState, &bx, &by, &bw, &bh)) {
                printf("SCRIPT|optres bar|no slider well (list shut, or it holds no more than it shows)\n");
                g_scriptFails++;
            } else if (!strcmp(half, "upper")) {
                em_opt_press(&g_optState, bx + bw / 2, by);
            } else if (!strcmp(half, "lower")) {
                em_opt_press(&g_optState, bx + bw / 2, by + bh - 1);
            } else {
                printf("SCRIPT|optres bar wants upper|lower\n");
                g_scriptFails++;
            }
        }
        else if (nargs == 2 && (!strcmp(what, "hover") || !strcmp(what, "pick"))) {
            int x, y, w, h;
            if (!strcmp(what, "pick") && g_optState.texdrop == DOPT_VE_RESOLUTION
                && n >= 0 && n < g_optState.vis.nres) {
                /* SCROLL THE LIST TO THE ENTRY, the way a hand would with the wheel
                   before clicking: an entry outside the list's window has no rectangle
                   on purpose. */
                const int shown = g_optState.vis.nres < DOPT_RES_VIEW ? g_optState.vis.nres : DOPT_RES_VIEW;
                int top = g_optState.restop;
                if (n < top) top = n;
                if (n >= top + shown) top = n - shown + 1;
                if (top != g_optState.restop) {
                    opt_scroll(top - g_optState.restop);
                    printf("OPTIONS|script|scrolled|restop=%d|for=optres pick %d\n",
                           g_optState.restop, n);
                }
            }
            if (!dopt_texset_item_rect_pub(&g_optState, DOPT_VE_RESOLUTION, n, &x, &y, &w, &h)) {
                printf("SCRIPT|optres|entry %d has no rectangle (list shut, row scrolled "
                       "out of the well, or entry outside the list's window)\n", n);
                g_scriptFails++;
            } else if (!strcmp(what, "hover")) {
                em_opt_motion(&g_optState, x + w / 2, y + h / 2);
            } else {
                em_opt_press(&g_optState, x + w / 2, y + h / 2);
            }
        } else if (nargs >= 1) {
            printf("SCRIPT|optres wants open|close|hover N|pick N|scroll D|bar upper|lower|inject ...\n");
            g_scriptFails++;
        }
        {
            int i, bx, by, bw, bh, lx = 0, ly = 0, lw = 0, lh = 0, lany = 0, rowh = 0;
            int barx = 0, bary = 0, barw = 0, barh = 0;
            const int haverow = dopt_texset_box_rect_pub(&g_optState, DOPT_VE_RESOLUTION, &bx, &by, &bw, &bh);
            const int open = (g_optState.texdrop == DOPT_VE_RESOLUTION);
            const int havebar = dopt_res_bar_rect(&g_optState, &barx, &bary, &barw, &barh);
            int over = 0, nfit = 0;
            for (i = 0; i < g_optState.vis.nres; i++) {
                int ex, ey, ew, eh;
                if (g_optState.vis.res_fit[i]) nfit++; else over++;
                if (dopt_texset_item_rect_pub(&g_optState, DOPT_VE_RESOLUTION, i, &ex, &ey, &ew, &eh)) {
                    if (!lany) { lx = ex; ly = ey; lw = ew; lh = eh; lany = 1; }
                    else {
                        if (ey < ly) { lh += ly - ey; ly = ey; }
                        if (ey + eh > ly + lh) lh = ey + eh - ly;
                    }
                    rowh = eh;
                }
            }
            printf("OPTRES|page=%d|advTop=%d|boxrect=%d|open=%d|value=%d|hot=%d|nres=%d",
                   g_optState.page, g_optState.advTop, haverow, open,
                   g_optState.vis.residx, g_optState.texhot, g_optState.vis.nres);
            for (i = 0; i < g_optState.vis.nres; i++) {
                const char* tip = dopt_texset_tooltip(&g_optState, i);
                printf("|%d=%s%s", i, dopt_drop_text(&g_optState, DOPT_VE_RESOLUTION, i),
                       tip ? " (DISABLED)" : "");
            }
            printf("|fx_res=%dx%d|fx_mode=%d|desktop=%dx%d|usable=%dx%d|bounds=%d"
                   "|nmodes=%d|nmodes_distinct=%d|desktop_listed=%d|desktop_entry=%d"
                   "|over_desktop=%d|nfit=%d|restop=%d|shown=%d|list=%d,%d,%dx%d|rowh=%d"
                   "|bar=%d,%d,%dx%d|display=%d|injected=%d\n",
                   (int)g_fx.res_w, (int)g_fx.res_h, (int)g_fx.display_mode,
                   g_resInfo.deskw, g_resInfo.deskh, g_resInfo.usablew, g_resInfo.usableh,
                   (g_resInfo.usablew > 0 && g_resInfo.usableh > 0) ? 1 : 0,
                   g_resInfo.nmodes, g_resInfo.ndistinct, g_resInfo.desktop_listed,
                   /* entry 0 is the desktop by construction; say so from the list, not the rule */
                   (g_optState.vis.nres > 0 && g_optState.vis.res_w[0] == g_resInfo.deskw
                    && g_optState.vis.res_h[0] == g_resInfo.deskh) ? 0 : -1,
                   over, nfit, g_optState.restop,
                   open ? (g_optState.vis.nres < DOPT_RES_VIEW ? g_optState.vis.nres : DOPT_RES_VIEW) : 0,
                   lx, ly, lw, lh, rowh,
                   havebar ? barx : -1, havebar ? bary : -1, havebar ? barw : 0, havebar ? barh : 0,
                   g_resInfo.display, g_resInject.on);
            if (g_optState.texhot >= 0) {
                const char* tip = dopt_texset_tooltip(&g_optState, g_optState.texhot);
                const char* info = dopt_texset_infotip(&g_optState, g_optState.texhot);
                if (tip) printf("OPTRES|tooltip|%s\n", tip);
                else if (info) printf("OPTRES|tooltip|%s\n", info);
            }
            fflush(stdout);
        }
    } else if (!strcmp(cmd, "opttype")) {
        /* opttype TEXT: type into the save dialog's description field, through the
           same dopt_text the SDL_TEXTINPUT branch calls. "opttype" alone clears the
           field with backspaces, one per character, through the same key path. */
        if (arg && *arg) {
            dopt_text(&g_optState, arg);
        } else {
            int n = (int)strlen(dopt_slot_descr(&g_optState));
            while (n-- > 0) em_opt_key(&g_optState, DOPT_KEY_BACKSPACE);
        }
        printf("OPTIONS|script|type|descr=%s|ok-disabled=%d\n", dopt_slot_descr(&g_optState),
               g_optState.page == DOPT_PAGE_SLOTS
                   ? dopt_item_disabled(&g_optState, DOPT_SL_OK) : -1);
    } else if (!strcmp(cmd, "optrow")) {
        /* optrow N: press the Nth row of the slot list, by its rectangle, the way a
           pointer would: the click lands in the well and the row is worked out from
           the y, exactly as dopt_activate does it for a hand. */
        int r = -1, x, y, w, h;
        if (arg && sscanf(arg, "%d", &r) == 1 && g_optState.page == DOPT_PAGE_SLOTS
            && dopt_item_rect(&g_optState, DOPT_SL_LIST, &x, &y, &w, &h)
            && r >= g_optState.sl.top && r < g_optState.sl.nrows
            && (r - g_optState.sl.top) * DOPT_SL_ROW_H < h) {
            const int ry = y + 1 + (r - g_optState.sl.top) * DOPT_SL_ROW_H + DOPT_SL_ROW_H / 2;
            em_opt_press(&g_optState, x + w / 2, ry);
            em_opt_release(&g_optState, x + w / 2, ry);
            printf("OPTIONS|script|row|%d|sel=%d|descr=%s\n", r, g_optState.sl.sel,
                   dopt_slot_descr(&g_optState));
        } else {
            printf("SCRIPT|optrow|no such visible row '%s'\n", arg ? arg : "");
            g_scriptFails++;
        }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_26_emclick(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "emclick")) {
        /* emclick LABEL: press and release the Enhanced dialog's seat with that label the
           way the pointer does (em_to_legacy, the seat's own action), where optclick aims at
           the 1995 rectangle underneath. */
        int dw = fbw, dh = fbh, fx, fy, dx, dy, act;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        if (!g_optOpen || !g_optEnhanced) {
            printf("SCRIPT|emclick|no Enhanced dialog is open\n");
            g_scriptFails++;
        } else {
            em_title_mode(g_optOnTitle ? 1 : 0);
            em_options(&g_optState); em_viewport(dw, dh);
            if (!em_seat_point(arg, &fx, &fy)) {
                printf("SCRIPT|emclick|no live seat named '%s' on page %d\n", arg, g_optState.page);
                g_scriptFails++;
            } else {
                em_to_legacy(fx, fy, &dx, &dy); em_opt_press(&g_optState, dx, dy);
                em_options(&g_optState); em_viewport(dw, dh);
                em_to_legacy(fx, fy, &dx, &dy); act = em_opt_release(&g_optState, dx, dy);
                printf("OPTIONS|script|emclick|%s|act=%d|page=%d|caption=%s\n", arg, act, g_optState.page,
                       g_optState.page == DOPT_PAGE_NOTICE ? g_optState.ncaption : "");
                if (act == DOPT_ACT_RESUME) { g_optOpen = false; cur_unlock(); }
                else if (act == DOPT_ACT_SAVE) { if (opt_do_save()) { g_optOpen = false; cur_unlock(); } }
                else if (act == DOPT_ACT_LOAD) { if (opt_do_load()) { g_optOpen = false; cur_unlock(); } }
                else if (act == DOPT_ACT_DELETE) { opt_do_delete(); }
            }
        }
    } else if (!strcmp(cmd, "optclick")) {
        /* optclick NAME: press and release on an item, by its DOS label. */
        int i, hit = -1, x, y, w, h, act;
        const int n = dopt_page_count(&g_optState);
        for (i = 0; i < n; i++)
            if (!strcasecmp(dopt_item_label(&g_optState, i), arg)) { hit = i; break; }
        if (hit < 0) {
            printf("SCRIPT|optclick|no item named '%s' on page %d\n", arg,
                   g_optState.page);
            g_scriptFails++;
        } else {
            int have = dopt_item_rect(&g_optState, hit, &x, &y, &w, &h);
            if (!have && g_optState.page == DOPT_PAGE_ADVANCED && hit < DOPT_VE_COUNT
                && dopt_adv_reveal(&g_optState, hit)) {
                /* SCROLL THE WELL TO THE ROW, the way a person would before clicking it:
                   a mode's list holds more rows than the well shows, and a row past the
                   fold has no rectangle on purpose. A row the tab on screen does not list
                   is not revealed and stays without one, which fails below. */
                printf("OPTIONS|script|scrolled|advTop=%d|for=%s\n", g_optState.advTop, arg);
                have = dopt_item_rect(&g_optState, hit, &x, &y, &w, &h);
            }
            if (!have) {
                printf("SCRIPT|optclick|%s has no rectangle\n", arg);
                g_scriptFails++;
                goto optclick_done;
            }
            em_opt_press(&g_optState, x + w / 2, y + h / 2);
            act = em_opt_release(&g_optState, x + w / 2, y + h / 2);
            printf("OPTIONS|script|click|%s|at=%d,%d|act=%d|page=%d\n", arg,
                   x + w / 2, y + h / 2, act, g_optState.page);
            /* Every door out of the dialog reverts the pointer override (cur_lock in
               opt_show). A save or a load that FAILS leaves the dialog up, so it must
               keep the arrow too -- hence the unlock rides inside each branch. */
            if (act == DOPT_ACT_RESUME) { g_optOpen = false; cur_unlock(); }
            else if (act == DOPT_ACT_SAVE) { if (opt_do_save()) { g_optOpen = false; cur_unlock(); } }
            else if (act == DOPT_ACT_LOAD) { if (opt_do_load()) { g_optOpen = false; cur_unlock(); } }
            else if (act == DOPT_ACT_DELETE) { opt_do_delete(); }
            else if (act == DOPT_ACT_VIDEO) {
                /* The standalone renderer has no player, so this arm is reached only
                   through a Restate with no text (which goes straight to the movie).
                   The dialog closes as it would have; nothing plays. */
                g_optOpen = false; cur_unlock();
                printf("OPTIONS|restate|video|none|no player in this binary\n");
            }
            if (g_optOpen && g_optState.page == DOPT_PAGE_SLOTS) {
                /* The slot dialog is up: its mode, rows and field, so a gate can read
                   what the player would see rather than trust the click. */
                int ri;
                printf("SLOTS|open|mode=%d|rows=%d|sel=%d|top=%d|descr=%s|ok-disabled=%d\n",
                       g_optState.sl.mode, g_optState.sl.nrows, g_optState.sl.sel,
                       g_optState.sl.top, g_optState.sl.descr,
                       dopt_item_disabled(&g_optState, DOPT_SL_OK));
                for (ri = 0; dopt_slot_row_text(&g_optState, ri); ri++)
                    printf("SLOTS|row|%d|slot=%d|%s%s\n", ri, g_optState.sl.rows[ri].slot,
                           dopt_slot_row_text(&g_optState, ri),
                           g_optState.sl.rows[ri].disabled ? "|unloadable" : "");
            }
            if (g_optState.page == DOPT_PAGE_RESTATE) {
                /* The objective box is up: say what it holds, so a gate can compare
                   the lines against the mission file rather than trust the click. */
                int li;
                printf("RESTATE|open|lines=%d|video=%d|box=%d,%d %dx%d\n",
                       g_optState.brlines, g_optState.rvideo, g_optState.rx,
                       g_optState.ry, g_optState.rw, g_optState.rh);
                for (li = 0; dopt_brief_line(&g_optState, li); li++)
                    printf("RESTATE|line|%s\n", dopt_brief_line(&g_optState, li));
            }
            /* Abort and Restart both END the mission interactively. A script cannot
               follow them out, because the script path has no exit_reason to hand back:
               `quit` simply returns false and the run finishes. So the dialog is closed
               here and the ANSWER is what a gate reads, off the act= field the click line
               above already prints (DOPT_ACT_ABORT is 2, DOPT_ACT_RESTART is 6). That is
               enough to prove the confirmation routes the three buttons correctly, which
               is the part that could silently rot. Whether the shell then boots the same
               scenario again is the campaign flow's own business and G14 already walks
               that seam between missions. */
            else if (act == DOPT_ACT_CHEAT_WIN || act == DOPT_ACT_CHEAT_LOSE) {
                /* The same arm the interactive path runs, so a gate is exercising the
                   real button rather than the export behind it. The verdict is NOT
                   instant: Flag_To_Win only raises the engine's flag and HouseClass::AI
                   ends the scenario a tick or more later, so a script has to keep
                   ticking after this to see it land.

                   THE DECIDED-SCENARIO GUARD IS THE INTERACTIVE ARM'S, and it was
                   missing here. A scenario that has already been
                   decided must not have a second verdict flagged over the top of the win
                   chain that is already running, and a script can reach that state as
                   easily as a player can -- more easily, because it can click faster.
                   The main loop tracks this in its own `sim_over` local, which is not in
                   scope here; g_gameOver.valid is the same fact, set by ev_cb the moment
                   the engine fires its game-over event. */
                const bool wantwin = (act == DOPT_ACT_CHEAT_WIN);
                g_optOpen = false;
                cur_unlock();
                if (nm_active()) {
                    /* The one engine-moving cheat that had no nm_active() guard: the
                       switches are refused in cheat_tick, but Instant Win went straight
                       to BrainForceVerdict. Identical to the interactive arm below. */
                    printf("CHEAT|verdict|%s|REFUSED, this is a network match\n",
                           wantwin ? "win" : "lose");
                } else if (g_gameOver.valid) {
                    printf("CHEAT|verdict|%s|IGNORED, this scenario is already decided\n",
                           wantwin ? "win" : "lose");
                } else if (!BrainForceVerdict) {
                    printf("CHEAT|verdict|%s|NO EXPORT (old TiberianDawn build)\n",
                           wantwin ? "win" : "lose");
                } else {
                    const bool got = BrainForceVerdict(0, wantwin);
                    printf("CHEAT|verdict|%s|flagged=%d|frame=%d\n",
                           wantwin ? "win" : "lose", got ? 1 : 0, g_engineFrame);
                }
                fflush(stdout);
            }
            else if (act == DOPT_ACT_SURRENDER) {
                g_optOpen = false;
                cur_unlock();
                surrender_request(g_scriptOpts);
                printf("OPTIONS|surrender|frame=%d\n", g_engineFrame);
                fflush(stdout);
            }
            else if (act == DOPT_ACT_LEAVE) {
                g_optOpen = false;
                cur_unlock();
                printf("OPTIONS|leave-match|frame=%d\n", g_engineFrame);
                fflush(stdout);
            }
            else if (act == DOPT_ACT_ABORT || act == DOPT_ACT_RESTART) {
                g_optOpen = false;
                cur_unlock();
                if (g_playFromEditor && g_scriptOpts && act == DOPT_ACT_ABORT) {
                    /* the same road home the interactive abort takes, serviced at once
                       so the next script line runs in the editor */
                    edit_request_edit();
                    if (edit_service_play(win, g_scriptOpts))
                        printf("OPTIONS|abort|to-editor|edit=%d\n", g_editOn ? 1 : 0);
                } else
                printf("OPTIONS|%s|frame=%d\n",
                       act == DOPT_ACT_RESTART ? "restart" : "abort", g_engineFrame);
                fflush(stdout);
            }
        optclick_done: ;
        }
    } else if (!strcmp(cmd, "optslider")) {
        /* optslider NAME FRACTION: drag a slider to a fraction of its travel, through
           dopt_press/dopt_motion/dopt_release, so what is proved is the drag and not
           a setter nobody's mouse can reach. */
        char nm[64] = {0};
        double frac = 0.0;
        int i, hit = -1, x, y, w, h, px;
        /* The label is everything up to the LAST space, because the DOS captions have
           spaces in them ("Music Volume:") and a %s would stop at the first one. */
        const char* sp = strrchr(arg, ' ');
        if (!sp || sp == arg) {
            printf("SCRIPT|optslider|usage: optslider LABEL 0.0..1.0\n");
            g_scriptFails++;
        } else {
            size_t nlen = (size_t)(sp - arg);
            if (nlen >= sizeof nm) nlen = sizeof nm - 1;
            memcpy(nm, arg, nlen);
            nm[nlen] = 0;
            frac = atof(sp + 1);
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            int sliderCount = g_optState.page == DOPT_PAGE_SOUND ? (int)DOPT_S_LIST : (int)DOPT_C_OK;
            for (i = 0; i < sliderCount; i++)
                if (!strcasecmp(dopt_item_label(&g_optState, i), nm)) { hit = i; break; }
            if (hit < 0 || !dopt_item_rect(&g_optState, hit, &x, &y, &w, &h)) {
                printf("SCRIPT|optslider|no slider named '%s'\n", nm);
                g_scriptFails++;
            } else {
                px = x + 1 + (int)((w - 2) * frac);
                em_opt_press(&g_optState, x + 1, y + h / 2);
                em_opt_motion(&g_optState, px, y + h / 2);
                em_opt_release(&g_optState, px, y + h / 2);
                printf("OPTIONS|script|slider|%s|frac=%.2f|speed=%d|scroll=%d|"
                       "music=%d|sound=%d|speech=%d|audio_music=%d|audio_sound=%d|ambience=%d|audio_ambience=%d\n",
                       nm, frac, g_optState.set.speed, g_optState.set.scrollrate,
                       g_optState.set.music, g_optState.set.sound, g_optState.set.speech,
                       cnc_audio_get_music_volume(g_au), cnc_audio_get_sound_volume(g_au),
                       g_optState.set.ambience, mixer_bus_gain_get(cnc_audio_mixer(g_au), MIX_BUS_AMBIENCE));
            }
        }
    } else if (!strcmp(cmd, "animdump")) {
        /* Draw one frame and print the ANIM| lines, so a script can prove which
           strip/frame every infantryman wears against the engine's own state. */
        const bool was = g_dumpanim;
        g_dumpanim = true;
        int dw = fbw, dh = fbh;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        draw_frame(dw, dh);
        report_anim();
        g_dumpanim = was;
    } else if (!strcmp(cmd, "unprojtest")) {
        if (unproject_test(fbw, fbh)) g_scriptFails++;
    } else if (!strcmp(cmd, "quit")) {
        return false;
    } else {
        printf("SCRIPT|unknown command '%s'\n", cmd);
        g_scriptFails++;
    }
    return true;
}
