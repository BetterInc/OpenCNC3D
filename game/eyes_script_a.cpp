/* eyes_script_a.cpp -- script verbs, first part.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool script_line(char* line, SDL_Window* win, int fbw, int fbh)
{
    char* p = line;
    while (*p == ' ' || *p == '\t') p++;
    char* nl = strpbrk(p, "\r\n");
    if (nl) *nl = 0;
    if (!*p || *p == '#') return true;

    char cmd[32] = {0};
    int n = 0;
    if (sscanf(p, "%31s%n", cmd, &n) != 1) return true;
    char* arg = p + n;
    while (*arg == ' ' || *arg == '\t') arg++;

    /* The script drives the camera, so the listener has to follow it here too, or a
       scripted `cam` move would leave every sound panned from where the camera used
       to be. Cheap, and it makes the headless recording match what a player at that
       camera position would hear. */
    audio_follow_camera(fbw, fbh);

    /* The build verbs live in cnc_sidebar.h and go through exactly the functions the
       mouse handler calls, so a green script is evidence about the real UI. */
    {
        char a1[64] = {0}, a2[64] = {0}, a3[64] = {0};
        sscanf(arg, "%63s %63s %63s", a1, a2, a3);
        const int before = g_sbFails;
        if (sb_script_verb(cmd, a1, a2, a3, script_tick, fbw, fbh)) {
            /* A sidebar refusal is a script failure. Folding the counter in here is the
               difference between an exit code that means something and one that does not. */
            g_scriptFails += g_sbFails - before;
            /* And the OPTIONS plate opens the pause dialog from the SCRIPT path too, so a
               gate exercises the same route a player does rather than a parallel one. */
            if (sb_take_options_request())
                opt_show(g_scenLabel);
            if (sb_take_database_request())
                codex_toggle();
            return true;
        }
    }

    /* THE RALLY VERBS (rally_mod.h): rallyauto, rallykeys, rallyaim, rallypick, rallyclick,
       rallyuntil, rallyalpha, rallydebug, rallystate and expectrally, which counts a script
       failure when it does not hold. */
    if (rly_script_verb(cmd, arg, fbw, fbh, script_tick, &g_scriptFails))
        return true;

    /* Some scripts are pinned to one window size, because they click raw pixels. Say so
       in the script rather than finding out from a silent miss. */
    if (!strcmp(cmd, "harvestfx")) {
        if (!strncmp(arg,"drawmask ",9)) {
            unsigned mask=0;char trailing=0;
            if(sscanf(arg+9,"%u %c",&mask,&trailing)==1 && mask<(1u<<HFX_KINDS))g_hfxDrawMask=mask;
            else { printf("SCRIPT|harvestfx drawmask wants 0..31\n");g_scriptFails++; }
        } else if (!strcmp(arg,"reset")) {
            g_hfxParticles.clear(); g_hfxEmitters=0;
            for(int i=0;i<HFX_KINDS;i++)g_hfxBirths[i]=0;
        } else if (!strcmp(arg,"0") || !strcmp(arg,"1")) {
            g_hfxOn=atoi(arg)!=0;
            if(!g_hfxOn)g_hfxParticles.clear();
        } else if (strcmp(arg,"dump")) {
            printf("SCRIPT|harvestfx wants 0|1|reset|dump|drawmask N\n");g_scriptFails++;
        }
        harvestfx_dump();
        return true;
    } else if (!strcmp(cmd, "expectres")) {
        int w = 0, h = 0;
        const bool ok = (sscanf(arg, "%d %d", &w, &h) == 2 && w == fbw && h == fbh);
        printf("EXPECTRES|want=%dx%d|have=%dx%d|%s\n", w, h, fbw, fbh, ok ? "PASS" : "FAIL");
        if (!ok) g_scriptFails++;
        return true;
    }

    /* GUN GAME ABILITIES: gagrant gause gaauto gafail gaselftest gastate gafx gatimer
       (gun_game_ability_hud.h), and gaflag here because it names an object. */
    if (!strncmp(cmd, "ga", 2)) {
        if (!strcmp(cmd, "gaflag") || !strcmp(cmd, "gafocus")) {
            const bool focus = !strcmp(cmd, "gafocus");   /* gaflag starts with "gaf" too */
            char type[32] = {0};
            int nth = 0;
            unsigned bits = 0;
            if (sscanf(arg, "%31s %d %u", type, &nth, &bits) >= (focus ? 2 : 3)) {
                /* @me is the player's combatant, @enemy the nth other combatant */
                int oi = -1;
                if (!strcmp(type, "@me") || !strcmp(type, "@enemy")) {
                    const bool me = type[1] == 'm';
                    int seen = 0;
                    for (size_t i = 0; i < g_objects.size() && oi < 0; ++i) {
                        const SimObject& c = g_objects[i];
                        if (!ga_combatant(c) || ga_own(c) != me || !strcmp(c.house, "Neutral")) continue;
                        if (seen++ == nth) oi = (int)i;
                    }
                } else {
                    oi = find_object(type, nth);
                }
                if (oi < 0) { printf("GAHUD|flag|%s %d|MISSING\n", type, nth); g_scriptFails++; }
                else if (focus) {
                    /* the camera on that combatant, for a look at what its flags do */
                    g_camX = g_objects[oi].wx; g_camZ = g_objects[oi].wz;
                    clamp_camera(fbw, fbh);
                    printf("GAHUD|focus|%s|id=%d|at=%.1f,%.1f\n", g_objects[oi].type, g_objects[oi].id, g_objects[oi].wx, g_objects[oi].wz);
                } else {
                    g_gaFakeFlags[ga_key(g_objects[oi].kind, g_objects[oi].id)] = bits;
                    ga_refresh_flags();
                    printf("GAHUD|flag|%s|id=%d|bits=%u|fake=%d\n", g_objects[oi].type, g_objects[oi].id, bits, g_gaFake ? 1 : 0);
                }
            } else { printf("SCRIPT|%s wants TYPE|@me|@enemy NTH%s\n", cmd, focus ? "" : " BITS"); g_scriptFails++; }
            return true;
        }
        if (ga_script_verb(cmd, arg, fbw, fbh, &g_scriptFails)) return true;
    }

    /* Every other verb: the groups below, asked in the chain's own order. */
    bool script_verb_mine_ = true;
    bool script_verb_more_ = true;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_00_echo(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_01_zoom(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_02_sbrshade(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_03_terrpaint(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_04_edgecover(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_05_m3lod(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_06_silodump(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_07_rclick(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_08_orderqdump(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_09_remission(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_10_fields(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_11_evhcscreen(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_12_watch(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_13_shroudsoft(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_14_wrenchdump(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_15_spydump(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_16_blowup(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_17_zoom(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_18_shroudcache(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_19_stagepos(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_20_mottledump(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_21_radarcolour(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_22_shot(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_23_ra3dprobe(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_24_optvis(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    script_verb_mine_ = true; script_verb_more_ = script_verbs_25_opttex(SCRIPT_VERB_ARGS);
    if (script_verb_mine_) return script_verb_more_;
    return script_verbs_26_emclick(SCRIPT_VERB_ARGS);   /* the last group also answers an unknown verb */
}

SCRIPT_VERB_NOINLINE bool script_verbs_00_echo(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "echo")) {
        printf("ECHO|%s\n", arg);
    } else if (!strcmp(cmd, "codex")) {
        /* codex open|close|toggle | cat N | row N | house gdi|nod | state
         *
         * The DATABASE page, driven from a script so a gate can prove the tab opens, the
         * axes select and the row it lands on is the row the table says it is. Every one
         * of these goes through the SAME functions the plate and the keyboard call --
         * codex_open, codex_select -- rather than poking the state, which is the only
         * way a green gate is evidence about what a player gets. */
        char a1[32] = {0};
        int  n = 0;
        sscanf(arg, "%31s %d", a1, &n);
        if (!strcmp(a1, "open"))        codex_open();
        else if (!strcmp(a1, "close"))  codex_close();
        else if (!strcmp(a1, "toggle")) codex_toggle();
        else if (!strcmp(a1, "cat"))    codex_select(n < 0 ? 0 : (n % CODEX_CATS),
                                                     g_cxSel[n % CODEX_CATS]);
        else if (!strcmp(a1, "row"))    codex_select(g_cxCat, n);
        else if (!strcmp(a1, "hit")) {
            /* codex hit X Y -- what the tab strip's hit test answers at a framebuffer
               point. This is how a gate asks "is there a DATABASE plate there" without
               measuring pixels: the hit test and the plate draw ask the same
               codex_available(), so an answer of DATABASE is an answer about the drawn
               strip. A pixel comparison against the OPTIONS plate cannot do the same job
               -- the two are only alike while neither is latched, and the camera readout
               is painted over both of them. */
            float hx = 0.0f, hy = 0.0f;
            sscanf(arg, "%*s %f %f", &hx, &hy);
            const SbHit ch = sb_chrome_hit(hx, hy, fbw, fbh);
            const char* nm = ch == SBH_OPTIONS  ? "OPTIONS"
                           : ch == SBH_DATABASE ? "DATABASE"
                           : ch == SBH_CREDITS  ? "CREDITS"
                           : ch == SBH_SIDEBAR  ? "SIDEBAR" : "NONE";
            printf("CODEX|hit|at=%.0f,%.0f|chrome=%s|avail=%d\n", hx, hy, nm,
                   codex_available() ? 1 : 0);
        }
        else if (!strcmp(a1,"point")) {
            float x=0,y=0;sscanf(arg,"%*s %f %f",&x,&y);codex_click(x,y,fbw,fbh);
        }
        else if (!strcmp(a1,"models")) {
            int found=0;
            for(int i=0;i<CODEX_N;i++){
                int mesh=codex_mesh_for(CODEX[i].code),m3=codex_enhanced_m3(CODEX[i].code);
                if(mesh>=0||m3>=0)found++;
                printf("CODEXMODEL|%s|source=%s|mesh=%d|m3=%d|triangles=%zu\n",CODEX[i].code,
                    m3>=0?"enhanced-c3m":mesh>=0?"enhanced-pack":"unavailable",mesh,m3,
                    m3>=0?g_m3[m3].idx.size()/3:mesh>=0?g_pack.mesh[mesh].tris.size():0);
            }
            printf("CODEXMODELS|available=%d|total=%d|cartridge=0\n",found,CODEX_N);
        }
        else if (!strcmp(a1, "settle")) {
            /* THE DRAWER'S END STATE, for a script that has no frame clock. The slide is
               16 drawn frames (H6_SLIDE_STEP) and a script's `shot` draws once, so a
               screenshot taken straight after `codex open` catches the bar mid-travel and
               reads as "the sidebar did not fold away". This jumps it to where those 16
               frames would have put it and changes nothing a player sees -- the animation
               is untouched. It is the settled picture, not a shortcut past the slide. */
            g_h6SlideX = g_h6SlideTarget;
        }
        else if (!strcmp(a1, "house")) {
            char h[32] = {0};
            sscanf(arg, "%*s %31s", h);
            g_cxHouse = (!strcmp(h, "nod") || !strcmp(h, "NOD"))
                        ? CODEX_HOUSE_NOD : CODEX_HOUSE_GDI;
            for (int i = 0; i < CODEX_CATS; i++) { g_cxSel[i] = 0; g_cxTop[i] = 0; }
            g_cxDirty = true;
        }
        {
            const int ci = codex_current();
            printf("CODEX|state|open=%d|avail=%d|house=%s|cat=%s|row=%d|of=%d|code=%s"
                   "|name=%s|hp=%d|dmg=%d|spd=%d|rof=%d|duck=%.2f|ceil=%d|seeded=%d"
                   "|scale=%d|strip=%d|boxtop=%d|duckto=%.2f|detail=%d\n",
                   g_cxOpen ? 1 : 0, codex_available() ? 1 : 0,
                   g_cxHouse == CODEX_HOUSE_NOD ? "NOD" : "GDI",
                   CODEX_CAT_NAME[g_cxCat], g_cxSel[g_cxCat], codex_count(g_cxCat),
                   ci >= 0 ? CODEX[ci].code : "-", ci >= 0 ? CODEX[ci].name : "-",
                   ci >= 0 ? CODEX[ci].hitpoints : -1, ci >= 0 ? CODEX[ci].damage : -1,
                   ci >= 0 ? CODEX[ci].speed : -1, ci >= 0 ? CODEX[ci].rof : -1,
                   g_cxDuck, codex_music_ceiling(), g_optSeeded ? 1 : 0,
                   g_cxL.scale, g_cxL.stripFb, g_cxL.boxY * g_cxL.scale,
                   (double)CODEX_DUCK_TO,g_cxDetail);
        }
    } else if (!strcmp(cmd, "height")) {
        /* height X Y -- the terrain height the renderer would put a mesh anchored at that
           cell's centre on, plus the four corners of the cell. Added because a wall takes
           ONE sample at its centre and a pitched camera turns "higher" into "nearer", so
           two neighbouring walls on a slope can occlude each other the wrong way round
           while the depth buffer is behaving perfectly. Without this there was no way to
           ask the question at all. */
        int hx = 0, hy = 0;
        if (sscanf(arg, "%d %d", &hx, &hy) == 2) {
            const float cx = (float)hx + 0.5f, cz = (float)hy + 0.5f;
            printf("HEIGHT|%d,%d|centre=%.4f|nw=%.4f|ne=%.4f|sw=%.4f|se=%.4f|land=%s\n",
                   hx, hy, terrain_y(cx, cz),
                   terrain_y((float)hx, (float)hy),
                   terrain_y((float)hx + 1.0f, (float)hy),
                   terrain_y((float)hx, (float)hy + 1.0f),
                   terrain_y((float)hx + 1.0f, (float)hy + 1.0f),
                   EDIT_LAND_NAME[edit_land_at(hx, hy)]);
        }
    } else if (!strcmp(cmd, "anims")) {
        /* One line per building: the engine state that selects its animation, and the clip
           frame that state resolves to. This is the only way to see a TRIGGER working
           without a human watching the screen, so the structure-animation gate reads it. */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING)
                continue;
            const int mi = mesh_for(o);
            const int nf = (mi >= 0 && mi < (int)g_pack.mesh.size())
                         ? g_pack.mesh[mi].animFrames : 0;
            float rigT = -1.0f;
            const int rig = procrig_for(o, &rigT);
            printf("ANIM|%s|id=%d|bstate=%d|stage=%d|door=%d|status=%d|face=%d"
                   "|frames=%d|rig=%.2f|frame=%.2f\n",
                   o.type, o.id, o.doing, o.dostage, o.doorstage, o.status, o.face, nf,
                   rig >= 0 ? rigT : -1.0f,
                   nf > 1 ? structure_anim_frame(o, nf) : -1.0f);
        }
    } else if (!strcmp(cmd, "armdump")) {
        /* armdump TYPE PART: the animation delta one part of every building of TYPE is
           being drawn with RIGHT NOW, as a bearing rather than nine numbers. Read off the
           same baked matrices and the same frame draw_mesh uses, lerped the same way, so
           this is what is on screen and not a second opinion. az is the part's local +Z
           (the boresight of a dish, its feed spike) turned into a compass bearing about
           the vertical, el its elevation above the horizon, roll the angle the part's own
           up axis makes with vertical. A dish that pans keeps roll near 0 and walks az;
           a dish that has gone over shows roll climbing past 90. */
        char want[32] = ""; int part = 0;
        if (sscanf(arg, "%31s %d", want, &part) < 1) {
            printf("SCRIPT|armdump wants TYPE [PART]\n"); g_scriptFails++;
        } else {
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (o.kind != K_BUILDING || strcmp(o.type, want)) continue;
                const int mi = mesh_for(o);
                if (mi < 0 || mi >= (int)g_pack.mesh.size()) continue;
                const PackMesh& m = g_pack.mesh[mi];
                const int nf = m.animFrames;
                const int nparts = (int)m.parts.size();
                if (nf <= 1 || part < 0 || part >= nparts) {
                    printf("ARMMAT|%s|id=%d|frames=%d|parts=%d|part=%d|none\n",
                           o.type, o.id, nf, nparts, part);
                    continue;
                }
                float t = structure_anim_frame(o, nf);
                if (t < 0.0f) t = 0.0f;
                int af0 = (int)t;
                float mix = t - (float)af0;
                if (af0 >= nf) { af0 = nf - 1; mix = 0.0f; }
                int af1 = af0 + 1;
                if (af1 >= nf) af1 = nf - 1;
                const float* m0 = &m.animMat[((size_t)af0 * nparts + part) * 12];
                const float* m1 = &m.animMat[((size_t)af1 * nparts + part) * 12];
                float am[12];
                for (int q = 0; q < 12; q++) am[q] = m0[q] + (m1[q] - m0[q]) * mix;
                /* local +Z and local +Y after the delta (column-vector form, as drawn) */
                const float fx = am[2], fy = am[6], fz = am[10];
                const float uy = am[5];
                const float az = atan2f(fx, fz) * 57.29578f;
                const float el = asinf(fy > 1.0f ? 1.0f : (fy < -1.0f ? -1.0f : fy)) * 57.29578f;
                const float roll = acosf(uy > 1.0f ? 1.0f : (uy < -1.0f ? -1.0f : uy)) * 57.29578f;
                printf("ARMMAT|%s|id=%d|frame=%.2f|part=%d|az=%.1f|el=%.1f|roll=%.1f"
                       "|m=%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f|t=%.2f,%.2f,%.2f\n",
                       o.type, o.id, t, part, az, el, roll,
                       am[0], am[1], am[2], am[4], am[5], am[6], am[8], am[9], am[10],
                       am[3], am[7], am[11]);
            }
        }
    } else if (!strcmp(cmd, "state")) {
        print_cam("state");
    } else if (!strcmp(cmd, "persp")) {
        /* persp [classic|iso]: the Advanced page's Perspective row, driven headlessly.
           `gfx perspective N` reaches the same dial; this one also reads back the yaw
           the camera actually holds, and says whether Enhanced is on, because the row
           is Enhanced only (cam_option_yaw) and a run without --gfx would otherwise
           look like a row that does nothing. */
        if (!strcasecmp(arg, "classic") || !strcmp(arg, "0"))
            g_fx.perspective = (float)FX_PERSP_CLASSIC;
        else if (!strcasecmp(arg, "iso") || !strcasecmp(arg, "isometric") || !strcmp(arg, "1"))
            g_fx.perspective = (float)FX_PERSP_ISO;
        else if (arg[0]) { printf("SCRIPT|persp wants classic|iso\n"); g_scriptFails++; }
        cam_apply_option();
        clamp_camera(fbw, fbh);
        /* The dials' fields are APPENDED: G207 cuts fields 2 and 3 of this line. The
           distance is the dial as set; cells is what the rig actually uses, so under
           Classic the two disagree on purpose (dist parked, cells unscaled). */
        printf("PERSP|%d|yaw=%.1f|enhanced=%d|mode=%s|pitch=%.1f|fov=%.1f|dist=%.2f|cells=%.2f\n",
               (int)(g_fx.perspective + 0.5f), g_camYaw * 180.0f / (float)M_PI + 0.0f,
               g_fx.enabled, cam_mode_name(), n64_pitch() * 180.0f / (float)M_PI,
               cam_fovy_deg(), g_fx.iso_dist, n64_dist_cells());
        print_cam("persp");
    } else if (!strcmp(cmd, "cam")) {
        float x, z;
        if (sscanf(arg, "%f %f", &x, &z) == 2) { g_camX = x; g_camZ = z; }
        clamp_camera(fbw, fbh);
        print_cam("cam");
    } else if (!strcmp(cmd, "cinematicaudio")) {
        cinematic_audio_update(g_fbW, g_fbH, true);
        cinematic_audio_dump();
    } else if (!strcmp(cmd, "infantryaudio")) {
        infantry_audio_update(g_fbW, g_fbH, true);
        infantry_audio_dump();
    } else if (!strcmp(cmd, "vehicleaudio")) {
        vehicle_audio_update(g_fbW, g_fbH, true);
        vehicle_audio_dump();
    } else if (!strcmp(cmd, "ambience")) {
        ambience_update(g_fbW, g_fbH);
        printf("AMBIENCE|state|theater=%s|zoom=%.4f|near=%.4f|far=%.4f|ocean=%.4f|river=%.4f|voices=%d|bus=%d\n",
               g_pack.theater, g_ambZoom, ambience_near_mix(g_ambZoom),
               1 - ambience_near_mix(g_ambZoom), g_ambOcean, g_ambRiver,
               g_au ? mixer_active_voices(cnc_audio_mixer(g_au)) : 0,
               g_au ? mixer_bus_gain_get(cnc_audio_mixer(g_au), MIX_BUS_AMBIENCE) : 0);
    } else if (!strcmp(cmd, "hudprobe")) {
        /* hudprobe hover|click X Y, or hudprobe hover|click opt LABEL: the second form
           aims at the centre of the open Options dialog's control of that DOS label,
           and prints the dialog's own hit test there, so a probe meant for a control
           cannot quietly land on the plate around it. */
        char kind[16], label[128]; int x = 0, y = 0;
        bool good = false;
        if (sscanf(arg, "%15s opt %127[^\n]", kind, label) == 2) {
            const int n = dopt_page_count(&g_optState);
            int item = -1, rx, ry, rw, rh;
            for (int i = 0; i < n; i++)
                if (!strcasecmp(dopt_item_label(&g_optState, i), label)) { item = i; break; }
            if (item >= 0 && dopt_item_rect(&g_optState, item, &rx, &ry, &rw, &rh)) {
                opt_layout(g_fbW, g_fbH);
                x = g_optX0 + (rx + rw / 2) * g_optScale + g_optScale / 2;
                y = g_optY0 + (ry + rh / 2) * g_optScale + g_optScale / 2;
                int dx, dy;
                opt_to_dos(x, y, &dx, &dy);
                printf("HUDAUDIO|target|opt=%s|item=%d|at=%d,%d|dialog_hit=%d|open=%d\n",
                       label, item, x, y, dopt_hit_test(&g_optState, dx, dy),
                       g_optOpen ? 1 : 0);
                good = true;
            } else {
                printf("SCRIPT|hudprobe|no Options control named '%s' on page %d\n",
                       label, g_optState.page);
            }
        } else {
            good = sscanf(arg, "%15s %d %d", kind, &x, &y) == 3;
        }
        if (!good || (strcmp(kind, "hover") && strcmp(kind, "click"))) {
            ++g_scriptFails;
            printf("SCRIPT|hudprobe|usage: hover|click X Y, or hover|click opt LABEL\n");
        } else {
            SDL_Event event; SDL_zero(event);
            if (!strcmp(kind, "hover")) {
                event.type = SDL_MOUSEMOTION; event.motion.x = x; event.motion.y = y;
            } else {
                event.type = SDL_MOUSEBUTTONDOWN; event.button.x = x; event.button.y = y;
                event.button.button = SDL_BUTTON_LEFT;
            }
            hud_audio_event(event, g_fbW, g_fbH, 1, 1);
            /* card= is the unit card's own hit test at the same pixel (0 is off it), so
               a probe aimed at the card shows it landed there. */
            printf("HUDAUDIO|%s|hit=%d|hover=%u|click=%u|clip=%s|card=%d\n", kind,
                   hud_audio_hit(x, y, g_fbW, g_fbH), g_ambHudPlays[0], g_ambHudPlays[1],
                   g_ambHudLastClip >= 0 ? g_ambNames[g_ambHudLastClip] : "none",
                   uc_hit(x, y, g_fbW, g_fbH, NULL));
        }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_01_zoom(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "zoom")) {
        /* "min" and "max" mean least and most MAGNIFICATION in both modes, which is the
           far and the near distance respectively under CAM_N64: the console's number
           runs the other way from ours and the script should not have to know that.
           A bare number is px-per-cell under CAM_ORTHO and leptons under CAM_N64. */
        if (g_camMode == CAM_N64) {
            /* PINNED TO THE CARTRIDGE'S FAR LIMIT, not to ours. Every shot gate that
               frames itself with this verb was measured at 3800 and would reframe if the
               verb followed our extra range out. A script that wants the real far limit
               says `dist` and a number, which clamps to it. */
            if (!strcmp(arg, "min"))      set_dist(N64_DIST_MAX);
            else if (!strcmp(arg, "max")) set_dist(N64_DIST_MIN);
            else {
                const float want = (float)atof(arg);
                /* Say so out loud. A script written for the old camera says "zoom 34",
                   meaning 34 pixels per cell, and 34 leptons is an eighth of a cell:
                   silently clamping that to the near limit would look like the verb had
                   been ignored. */
                if (want < dist_min_now() || want > DIST_MAX_OURS)
                    printf("SCRIPT|zoom %s is outside the N64 range %.0f..%.0f leptons, "
                           "clamped\n", arg, dist_min_now(), DIST_MAX_OURS);
                set_dist(want);
            }
        } else {
            if (!strcmp(arg, "min"))      g_zoom = ZOOM_MIN;
            else if (!strcmp(arg, "max")) g_zoom = ZOOM_MAX;
            else                          set_zoom((float)atof(arg));
        }
        clamp_camera(fbw, fbh);
        print_cam("zoom");
    } else if (!strcmp(cmd, "shakedump")) {
        /* THE GATE'S ONLY WINDOW ON THE JOLT. Without it a shake is a sub-pixel camera
           move that no assertion can see, and the rule that stops taps piling up is
           exactly the thing worth asserting. Prints the live amplitude, how many ticks
           into its decay it is, and the offset it is applying this instant. */
        float sdx, sdz;
        shake_offset(&sdx, &sdz);
        printf("SHAKE|amp=%.4f|frame=%d|age=%d|on=%d|scale=%.3f|dx=%.4f|dz=%.4f\n",
               g_shakeAmp, g_shakeFrame, g_engineFrame - g_shakeFrame,
               g_fx.shake_on, g_fx.shake_amount, sdx, sdz);
        fflush(stdout);
    } else if (!strcmp(cmd, "dist")) {
        set_dist((float)atof(arg));
        clamp_camera(fbw, fbh);
        print_cam("dist");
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
    } else if (!strcmp(cmd, "elevimport")) {
        /* GATE ONLY: the elevation panel's heightmap row, without a mouse.
             elevimport            look in the folder and print what the row would show
             elevimport next       the chip
             elevimport pick NAME  the chip, pressed until that file is the armed one
             elevimport go         the button
           Every one of them runs the function the CLICK runs -- pick walks the list
           with the chip rather than assigning the index -- so what a gate proves is the
           control and not a parallel copy of it, following the elevpaint precedent. */
        char sub[64] = { 0 }, nm[64] = { 0 };
        sscanf(arg ? arg : "", "%63s %63s", sub, nm);
        if (!strcmp(sub, "next")) {
            elev_import_cycle();
        } else if (!strcmp(sub, "go")) {
            elev_import_selected();
        } else if (!strcmp(sub, "pick")) {
            elev_scan_images();
            int at = -1;
            for (int i = 0; i < g_elevImgN; i++)
                if (!strcasecmp(g_elevImg[i], nm)) at = i;
            if (at < 0) {
                printf("ELEVIMPORT|pick|no such image|%s\n", nm);
                g_scriptFails++;
            } else {
                /* Bounded: the chip rescans, so a folder changing underneath this could
                   otherwise walk for ever. */
                for (int g = 0; g <= g_elevImgN && g_elevImgSel != at; g++)
                    elev_import_cycle();
                if (g_elevImgSel != at) g_scriptFails++;
                else g_elevWhy[0] = 0;   /* landing on a file clears the last refusal,
                                            which is what the chip itself does */
            }
        } else {
            elev_scan_images();
        }
        printf("ELEVIMPORT|%s|%d image(s)|sel=%s|blocks=%dx%d|why=%s\n",
               sub[0] ? sub : "list", g_elevImgN,
               g_elevImgN > 0 ? g_elevImg[g_elevImgSel] : "none",
               elev_bw(), elev_bh(), g_elevWhy);
    } else if (!strcmp(cmd, "sbrset")) {
        /* sbrset PAGE TOOL SIZE FALLOFF STRENGTH -- the smooth brush's panel, from a
           script. GATE/PROOF ONLY, following the elevpaint precedent: it moves the same
           variables the tabs, the tool buttons and the sliders move, so what a gate
           proves is the tool and not a parallel copy of it. */
        int page = g_sbrPage, tool = g_sbrTool;
        float a = g_sbrVal[0], b = g_sbrVal[1], c = g_sbrVal[2];
        sscanf(arg ? arg : "", "%d %d %f %f %f", &page, &tool, &a, &b, &c);
        g_sbrPage = (page == 1);
        g_sbrTool = (tool < 0) ? 0 : (tool > 2) ? 2 : tool;
        const float in[SBR_SLIDER_N] = { a, b, c };
        for (int i = 0; i < SBR_SLIDER_N; i++) {
            float v = in[i];
            if (v < SBR_SLIDERS[i].lo) v = SBR_SLIDERS[i].lo;
            if (v > SBR_SLIDERS[i].hi) v = SBR_SLIDERS[i].hi;
            g_sbrVal[i] = v;
        }
        printf("SBRSET|page=%d|tool=%s|size=%.3f|fall=%.3f|str=%.3f\n",
               g_sbrPage, SBR_TOOL_NAME[g_sbrTool],
               g_sbrVal[0], g_sbrVal[1], g_sbrVal[2]);
    } else if (!strcmp(cmd, "sbrstroke")) {
        /* sbrstroke CX CY HELD_MS FRAME_MS [ABANDON_MS] -- one held stroke over cell
           CX,CY, driven through THE SAME DOOR THE FRAME LOOP USES: sbr_frame, fed the
           clock in FRAME_MS steps. GATE/PROOF ONLY.

           IT DRIVES sbr_frame AND NOT sbr_stroke_frame, and that is the whole point of
           the verb. The loop's journey from its clock to the brush is sbr_frame; a verb
           that called the pump underneath it would be measuring a path no player takes,
           which is exactly how a clamp on the frame's dt sat above a "framerate
           independent" gate and went unseen.

           THE POINT OF FRAME_MS is that it must not matter: the same HELD_MS at two
           different FRAME_MS has to write the same bytes, which is what the corner
           digest on this line lets a gate compare in one grep. A FRAME_MS past any
           stall ceiling is the interesting one.

           ABANDON_MS, when it is given and is less than HELD_MS, is the millisecond at
           which the button stops being held WITHOUT a release ever arriving -- focus
           lost, a dialog over the map, the page changed. The verb then hands sbr_frame
           `false` and does NOT call sbr_stroke_end itself, so what the line reports is
           whether the PUMP closed the stroke. */
        int cx = 0, cy = 0, held = 500, frame = 16, abandon = -1;
        sscanf(arg ? arg : "", "%d %d %d %d %d", &cx, &cy, &held, &frame, &abandon);
        if (frame < 1) frame = 1;
        if (held < 0) held = 0;
        sbr_stroke_begin(cx, cy);
        /* THE CLOCK STARTS AT ZERO AND THE FIRST PUMP CHARGES NOTHING, which is what a
           real press does: sbr_stroke_begin drops the latch and the first frame after it
           only reads the clock. */
        sbr_frame(0u, true);
        /* EXACTLY held MILLISECONDS, whatever the frame size, so that two runs with
           different frame sizes are two runs of the SAME stroke and the comparison
           between them means what the gate says it means. A last short frame carries
           the remainder rather than the loop overshooting or falling short. */
        bool dropped = false;
        for (int done = 0; done < held; ) {
            const int step = (held - done < frame) ? (held - done) : frame;
            done += step;
            if (abandon >= 0 && done >= abandon && !dropped) {
                sbr_frame((unsigned)done, false);
                dropped = true;
                break;
            }
            sbr_frame((unsigned)done, true);
        }
        const int wet = g_sbrWet, foot = g_sbrFoot, ticks = g_sbrTicks;
        const bool moved = g_sbrMoved;
        if (!dropped) sbr_stroke_end();
        /* READ AFTER THE END, not before it: the question this answers is whether a
           stroke is STILL RUNNING when the verb returns, which is only interesting on
           the abandon path -- where nothing here called sbr_stroke_end and the pump had
           to. A 1 there is a stroke left integrating with no undo entry. */
        const int stillOn = g_sbrOn ? 1 : 0;
        printf("SBRSTROKE|%d,%d|held=%d|frame=%d|abandon=%d|ticks=%d|moved=%d|"
               "onafter=%d|wet=%d/%d|unlock=%d|ready=%d|touched=%d|flat=%d|"
               "corners=%08x\n",
               cx, cy, held, frame, abandon, ticks, moved ? 1 : 0, stillOn, wet, foot,
               g_elevSmoothUnlock ? 1 : 0, elev_ready() ? 1 : 0,
               g_elevTouched ? 1 : 0, (int)sbr_flat_byte(), sbr_corner_hash());
    } else if (!strcmp(cmd, "sbrraw")) {
        /* sbrraw X Y -- ONE CORNER, as the raw byte and as the building pad answers for
           it. GATE/PROOF ONLY, and it reads two things that "height" cannot separate:
           terrain_y subtracts g_terrainBase, which on a shipped map is that map's own
           MEDIAN corner and not the flat, so world y 0.000 is not the same question as
           byte 64; and every height query prefers the pad, so a corner whose raw byte
           moved and whose pad did not is a stroke the game will go on ignoring. */
        int rx = 0, ry = 0;
        sscanf(arg ? arg : "", "%d %d", &rx, &ry);
        if (rx < 0) rx = 0; if (rx > g_gridW) rx = g_gridW;
        if (ry < 0) ry = 0; if (ry > g_gridH) ry = g_gridH;
        const int ri = ry * (g_gridW + 1) + rx;
        const int raw = g_pack.corner.empty() ? -1 : (int)g_pack.corner[ri];
        printf("SBRRAW|%d,%d|raw=%d|padon=%d|pad=%d|seen=%d\n", rx, ry, raw,
               g_padOn[ri] ? 1 : 0, (int)g_padH[ri], (int)corner_raw(rx, ry));
    } else if (!strcmp(cmd, "padsteps")) {
        const auto& steps=foundation_steps_now();int highest=0;
        for(const auto& s:steps)highest=std::max(highest,std::max(abs((int)s.a0-s.b0),abs((int)s.a1-s.b1)));
        printf("PADSTEPS|edges=%zu|max-height=%d|colour=%zu|normals=%zu|depth=%zu\n",
               steps.size(),highest,g_foundationDrawn[0],g_foundationDrawn[1],g_foundationDrawn[2]);
    } else if (!strcmp(cmd, "padcheck")) {
        /* padcheck -- THE PAD'S ONE PROMISE, AS A READOUT: no standing building has a
           footprint corner above the height it is drawn at. GATE/PROOF ONLY. One line
           per building: raw is the highest of its own footprint corners before any
           neighbour touched them, pad and low are the highest and lowest padded corners
           of its footprint box, anchor is the ground draw_mesh stands the model on, in
           the same 1/64-cell units (terrain_y is re-zeroed on the map's median corner,
           so the base is added back), and buried says whether the pad is above the
           anchor. The summary counts the buried, the lifted (raised above their own
           ground by a neighbour) and the flat (every footprint corner at one height).
           A building sunk into the ground was only ever visible by looking; this turns
           it into a number a gate can refuse. */
        int nb = 0, nburied = 0, nlifted = 0, nflat = 0, maxlift = 0;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || o.limbo)
                continue;
            const int fw = o.fw > 0 ? o.fw : 1, fh = o.fh > 0 ? o.fh : 1;
            int raw = -1, pad = -1, low = 256;
            for (int dz = 0; dz <= fh; dz++)
                for (int dx = 0; dx <= fw; dx++) {
                    const int cx = o.cx + dx, cz = o.cy + dz;
                    if (cx < 0 || cx > g_gridW || cz < 0 || cz > g_gridH) continue;
                    const int r = g_pack.corner.empty() ? 0
                                : (int)g_pack.corner[cz * (g_gridW + 1) + cx];
                    const int sx=o.cx+std::min(dx,fw-1),sz=o.cy+std::min(dz,fh-1);
                    const int h = g_pack.corner.empty() ? 0 : (int)terrain_cell_corner_byte(sx,sz,cx,cz);
                    if (r > raw) raw = r;
                    if (h > pad) pad = h;
                    if (h < low) low = h;
                }
            const float anchor = (terrain_y(o.wx, o.wz) + g_terrainBase) * 64.0f;
            const int buried = (float)pad > anchor + 0.5f;
            nb++;
            nburied += buried;
            if (pad > raw) { nlifted++; if (pad - raw > maxlift) maxlift = pad - raw; }
            if (low == pad) nflat++;
            printf("PADCHECK|%s|id=%d|cell=%d,%d|size=%dx%d|raw=%d|pad=%d|low=%d"
                   "|anchor=%.2f|buried=%d\n",
                   o.type, o.id, o.cx, o.cy, fw, fh, raw, pad, low, anchor, buried);
        }
        printf("PADCHECK|summary|buildings=%d|buried=%d|lifted=%d|maxlift=%d|flat=%d\n",
               nb, nburied, nlifted, maxlift, nflat);
        fflush(stdout);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_02_sbrshade(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "sbrshade")) {
        /* sbrshade X Y -- the baked terrain LIGHT at one corner, built on demand.
           GATE/PROOF ONLY, and it exists because the shading is this brush's entire
           visual read: raising ground and leaving g_shadeReady set means the ground
           moves and the picture does not, which is indistinguishable from a tool that
           does nothing. terrain_shade builds the grid when the flag is clear, so
           calling it before and after a stroke turns "the light followed the ground"
           into two numbers. */
        int sx = g_gridW / 2, sy = g_gridH / 2;
        sscanf(arg ? arg : "", "%d %d", &sx, &sy);
        const float lit = terrain_shade(sx, sy);
        printf("SBRSHADE|%d,%d|lit=%.4f|ready=%d\n", sx, sy, lit,
               g_shadeReady ? 1 : 0);
    } else if (!strcmp(cmd, "ahstate")) {
        /* ahstate -- the auto heightmap's report, without touching it. GATE/PROOF ONLY.
           It exists because the report's LIFETIME is the thing that had to be gated and
           there was no way to read it: AHOVERLAY is a draw-time line printed only when
           its count CHANGES, so its absence after a map change proves nothing at all. A
           gate that reads a state directly can fail; one that reads the absence of a
           one-shot line cannot, and that was measured rather than argued. */
        printf("AHSTATE|valid=%d|marked=%d|places=%d|grid=%dx%d|armed=%d\n",
               g_ah.valid ? 1 : 0, g_ah.marked, g_ah.places,
               g_ah.gridW, g_ah.gridH, g_ahArmed ? 1 : 0);
    } else if (!strcmp(cmd, "sbrstate")) {
        /* sbrstate -- everything a gate needs to say what the map and the brush are,
           without changing either. */
        /* flat= IS THE MAP'S OWN GROUND DATUM, the byte ERASE lands on. It is on this
           line so a gate can read it as a NUMBER rather than parsing it back out of the
           pack loader's prose, and so the difference between the datum and the byte 64
           is visible on every map the suite opens. */
        printf("SBRSTATE|page=%d|tool=%s|size=%.3f|fall=%.3f|str=%.3f|unlock=%d|"
               "ready=%d|touched=%d|offladder=%d/%d|shade=%d|flat=%d|corners=%08x\n",
               g_sbrPage, SBR_TOOL_NAME[g_sbrTool], g_sbrVal[0], g_sbrVal[1],
               g_sbrVal[2], g_elevSmoothUnlock ? 1 : 0, elev_ready() ? 1 : 0,
               g_elevTouched ? 1 : 0, g_elevOffLadder, g_elevTotal,
               g_shadeReady ? 1 : 0, (int)sbr_flat_byte(), sbr_corner_hash());
    } else if (!strcmp(cmd, "autohgt")) {
        /* GATE ONLY: the AUTO HEIGHTMAP button, without a mouse.
             autohgt          press it -- so the FIRST press on a map with relief only
                              arms the warning, exactly as a click does
             autohgt report   print the standing report and change nothing
           Both print the same line, and every number on it comes out of the one report
           the fit filled in. The overlay prints its own drawn count on its own AHOVERLAY
           line, and a gate that puts the two side by side is comparing the array against
           the number taken off it rather than two counts of two different things.

           off=A/B IS THE SAFETY PROPERTY, ON THE LINE. A is the playable corners off the
           ladder before the fit and B after it, and B may never exceed A -- that is what
           "the map is at least as usable as the fit found it" reduces to, because the
           elevation panel replaces itself with the conversion gate the moment that count
           is not zero. ready= is the panel's own answer to the same question, and stray=
           is B with the shoreline excuse removed: corners still off the ladder that the
           sea does not touch, of which there is no honest reason for there to be one.

           THERE IS NO editundo HERE, and that is deliberate: the smooth brush already
           added one that prints the corner digest and the unlock, and a second copy of a
           verb is dead code from the day it is written. */
        edit_set_mode(2);
        if (strcmp(arg ? arg : "", "report") != 0) ah_button();
        printf("AUTOHGT|valid=%d|places=%d|orphans=%d|wrote=%d|moved=%d|held=%d"
               "|marked=%d|disagree=%d|clamped=%d|grid=%dx%d|armed=%d|off=%d/%d"
               "|stray=%d|wetkept=%d|ready=%d|unlock=%d|why=%s\n",
               g_ah.valid ? 1 : 0, g_ah.places, g_ah.orphans, g_ah.wrote, g_ah.moved,
               g_ah.held, g_ah.marked, g_ah.disagree, g_ah.clamped,
               g_ah.gridW, g_ah.gridH, g_ahArmed ? 1 : 0,
               g_ah.offBefore, g_ah.offAfter, g_ah.stray, g_ah.wetkept ? 1 : 0,
               elev_ready() ? 1 : 0,
               g_elevSmoothUnlock ? 1 : 0, g_elevWhy);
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
        /* editmenu open|new|openmap|saveas|check|close -- drive the editor's own menu
           from a script, so a screenshot of it needs no hand on the mouse.
           The ROW each of these sits on is printed too: the dispatch is keyed by what a
           row means rather than by where it sits (EuiMenuId, edit_mod.h), and a gate
           that prints the row can prove the menu still lines up after it grows. */
        if (!strncmp(arg, "open", 4) && strlen(arg) == 4) g_euiMenuOpen = true;
        else if (!strcmp(arg, "new"))     { g_euiMenuOpen = false; g_euiModal = MODAL_NEW; }
        else if (!strcmp(arg, "openmap")) { g_euiMenuOpen = false; g_euiModal = MODAL_OPEN;
                                            g_mapListBuilt = false;
                                            g_mapListTab = 0;
                                            edit_build_maplist();
                                            /* Row by row, exactly what the browser will
                                               draw: the slot, then the map's own name
                                               out of [Basic]. A gate can then prove a
                                               named map is LISTED by its name. */
                                            for (int i = 0, n = edit_maplist_count('U');
                                                 i < n; i++) {
                                                const int mi = edit_maplist_at(i);
                                                if (mi < 0) continue;
                                                printf("MAPLIST|%s|%s\n",
                                                       g_mapList[mi].scen,
                                                       g_mapList[mi].name);
                                            } }
        else if (!strcmp(arg, "saveas"))  { edit_saveas_open();
                                            /* The name printed here is the one the field
                                               was SEEDED with, which is the map's title
                                               as it was read off disk. */
                                            printf("EDITMENU|saveas|row=%d|slot=%s|name=%s\n",
                                                   eui_menu_row(EMENU_SAVEAS),
                                                   g_saveasSlot, g_numBuf); }
        else if (!strcmp(arg, "check"))   { g_euiMenuOpen = false; edit_check_run();
                                            g_checkScroll = 0; g_euiModal = MODAL_CHECK;
                                            printf("EDITMENU|check|%d errors|%d warnings\n",
                                                   g_checkErrors, g_checkWarns); }
        else { g_euiMenuOpen = false; g_euiModal = MODAL_NONE; }
        printf("EDITMENU|menu=%d|modal=%d\n", g_euiMenuOpen ? 1 : 0, g_euiModal);
    } else if (!strcmp(cmd, "edittype")) {
        /* GATE ONLY: edittype TEXT -- type into whatever field is open, through the
           SAME filter and cap the keyboard uses (eui_num_type), so what a gate proves is
           the real field and not a parallel copy of it. Following editplace and
           elevpaint, which drive their real functions the same way. */
        if (g_numKind == NUM_NONE) {
            printf("EDITTYPE|no field is open\n");
            g_scriptFails++;
        } else {
            eui_num_type(arg ? arg : "");
            printf("EDITTYPE|%s|kind=%d\n", g_numBuf, g_numKind);
        }
    } else if (!strcmp(cmd, "editundo")) {
        /* editundo [N] -- press UNDO N times (default 1), through the same edit_undo the
           action row runs. GATE/PROOF ONLY. There was no way for a script to undo
           anything at all before this, so no gate could ask the one question an undo
           stack exists to answer: does the state that came back match the state that
           went in? The corner digest on this line is what makes that a comparison. */
        int n = 1;
        if (arg && *arg) sscanf(arg, "%d", &n);
        if (n < 1) n = 1;
        for (int i = 0; i < n; i++) edit_undo();
        printf("EDITUNDO|did=%d|left=%d|unlock=%d|ready=%d|touched=%d|corners=%08x\n",
               n, (int)g_undo.size(), g_elevSmoothUnlock ? 1 : 0,
               elev_ready() ? 1 : 0, g_elevTouched ? 1 : 0, sbr_corner_hash());
    } else if (!strcmp(cmd, "editcommit")) {
        /* GATE ONLY: the ENTER key on the open field, through the same two functions the
           key handler calls. Prints whether the field CLOSED, because a field that
           refuses what was typed stays open on purpose. */
        if (g_numKind == NUM_NONE) {
            printf("EDITCOMMIT|no field is open\n");
            g_scriptFails++;
        } else {
            if (eui_num_is_name()) eui_rename_commit();
            else                   eui_num_commit();
            printf("EDITCOMMIT|%s|scen=%s|name=%s\n",
                   g_numKind == NUM_NONE ? "accepted" : "refused, still open",
                   g_editScen, edit_map_title());
        }
    } else if (!strcmp(cmd, "editscen")) {
        /* GATE ONLY: rename the map that is open, so a script can save a NEW map under a
           name of its own rather than over the mission it opened. The menu does this
           through New Map's own naming; this is the same field. */
        if (arg && *arg) snprintf(g_editScen, sizeof g_editScen, "%.20s", arg);
        printf("EDITSCEN|%s\n", g_editScen);
    } else if (!strcmp(cmd, "editplace")) {
        /* GATE ONLY: editplace CODE X Y [OWNER] -- arm a palette item and put it down,
           through the same edit_place the click path uses, so what a gate exercises is
           the real placement and not a parallel copy of it. */
        char code[32] = {0};
        int px = 0, py = 0, own = -1;
        if (sscanf(arg, "%31s %d %d %d", code, &px, &py, &own) < 3) {
            printf("EDITPLACE|need CODE X Y\n");
            g_scriptFails++;
        } else {
            int it = -1;
            for (int i = 0; i < EDIT_ITEM_N && it < 0; i++)
                if (!strcasecmp(EDIT_ITEMS[i].code, code)) it = i;
            if (it < 0) {
                printf("EDITPLACE|no such type|%s\n", code);
                g_scriptFails++;
            } else {
                /* ANY HOUSE THE ROSTER CARRIES, not the first four. The strip offers
                   twelve on a skirmish map, and this verb is the only way a script can
                   reach one: clamping to four here left the widened roster untestable
                   even after the chips could show it. */
                if (own >= 0 && own < EUI_HOUSE_N) g_editOwner = own;
                g_editMode = 0;
                g_editTool = TOOL_PLACE;
                g_editArmed = it;
                const bool ok = edit_place(px, py);
                printf("EDITPLACE|%s|at %d,%d|%s|objects=%d\n", code, px, py,
                       ok ? "placed" : "refused", (int)g_objects.size());
                if (!ok) g_scriptFails++;
            }
        }
    } else if (!strcmp(cmd, "editerase")) {
        /* GATE ONLY: editerase X Y -- the X tool's click, through the same edit_erase_at
           the mouse and the DELETE key both call. The eraser was the one editor gesture
           no script could reach, so nothing in the suite could see it undo its own work:
           it takes a wall off a cell, an object off a cell and now a cell of tiberium,
           and each of those has neighbour bookkeeping behind it that a place-only gate
           cannot exercise. */
        int ex = 0, ey = 0;
        if (sscanf(arg ? arg : "", "%d %d", &ex, &ey) != 2) {
            printf("EDITERASE|need X Y\n");
            g_scriptFails++;
        } else {
            g_editMode = 0;
            g_editTool = TOOL_ERASE;
            const bool got = edit_erase_at(ex, ey);
            /* THE SMUDGE COUNT GOES IN BEFORE tiberium=, NEVER AFTER IT. G126 anchors
               `tiberium=24` to the END of this line twice, so a field appended past it
               stops matching in silence and that gate goes vacuous rather than red. Same
               rule as SHATTER|rest, and it is written here because this is the second
               time this family of log lines has been extended. */
            printf("EDITERASE|at %d,%d|%s|objects=%d|walls=%d|smudges=%d|tiberium=%d\n",
                   ex, ey, got ? "erased" : "nothing", (int)g_objects.size(),
                   (int)g_walls.size(), (int)g_smudges.size(), (int)g_tib.size());
            if (!got) g_scriptFails++;
        }
    } else if (!strcmp(cmd, "editpop")) {
        /* GATE ONLY: "editpop ROW" opens that panel row's picker; "editpop pick N"
           applies item N. Drives the same functions the clicks do. */
        int n = -1;
        if (arg && sscanf(arg, "pick %d", &n) == 1) {
            eui_pop_apply(n);
            printf("EDITPOP|picked %d|open=%d\n", n, g_popKind != POP_NONE ? 1 : 0);
        } else {
            const int row = arg ? atoi(arg) : 0;
            const bool opened = eui_open_row_popup(row, fbw, fbh);
            printf("EDITPOP|row %d|%s|%d items|current %d\n", row,
                   opened ? "opened" : "not-a-picker", (int)g_popItems.size(), g_popCur);
        }
    } else if (!strcmp(cmd, "editrule")) {
        /* GATE ONLY: pick a rule by name or index, exactly as clicking its card does,
           so a screenshot can show a selected rule and the region it points at. */
        int idx = -1;
        if (arg && *arg) {
            idx = edit_trigger_by_name(arg);
            if (idx < 0 && arg[0] >= '0' && arg[0] <= '9') idx = atoi(arg);
        }
        if (idx < 0 || idx >= (int)g_triggers.size()) {
            printf("EDITRULE|no such rule|%s\n", arg ? arg : "");
            g_scriptFails++;
        } else {
            g_trigSel = idx;
            edit_look_at_rule(idx);
            printf("EDITRULE|%s|zone=%d|tagged=%d\n", g_triggers[idx].name,
                   edit_zone_cells(idx), edit_tagged_count(idx));
        }
    } else if (!strcmp(cmd, "editnogo")) {
        /* GATE ONLY: pin the no-go overlay, so a screenshot of it needs no keypress. */
        g_nogoPin = (!arg || !*arg || atoi(arg) != 0);
        printf("EDITNOGO|%d\n", g_nogoPin ? 1 : 0);
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_03_terrpaint(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "terrpaint")) {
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
    } else if (!strcmp(cmd, "editlook")) {
        /* editlook DX DY -- drive the editor camera's free-look from a script, so a
           screenshot can be taken from a heading no human had to aim by hand.
           RENAMED FROM `look` ON 25 AUG 2026, AND IT HAD TO BE. This arm sits ~1250 lines
           ABOVE the older `look TYPE N` (centre the camera on an object), and in an
           else-if chain the first match wins -- so adding it made the older verb
           unreachable dead code. `look E1:GoodGuy 0` then parsed "E1:GoodGuy" and "0" as
           two floats, got 0 and 0, and moved nothing.
           TEN committed gate scripts use the object form -- gate_gunboat,
           gate_structanim_procplace, gate_targetcell, gate_targetcursor, selfplay,
           finale, s_deploy, s_proof, dbg_efx, fight_efx -- and ZERO used this one, so the
           rename costs nothing and the collision cost four gates (G3, G5, G7, G31e).
           The failure was invisible in the diagnostics: the click still reported a hit,
           just at a pixel 108 rows below the bottom of the window. selfplay.txt's own
           comment describes that exact symptom as the bug `look` was added to fix. */
        float dx = 0.0f, dy = 0.0f;
        sscanf(arg, "%f %f", &dx, &dy);
        edit_cam_look(dx, dy);
        printf("LOOK|yaw=%.2fdeg|pitch=%.2fdeg\n",
               g_camYaw * 180.0f / (float)M_PI, n64_pitch() * 180.0f / (float)M_PI);
    } else if (!strcmp(cmd, "freecam")) {
        /* freecam 1|0: F5's header toggle, as a click on it would set it */
        freecam_set(atoi(arg) != 0);
        printf("FREECAM|%s|at=%.3f,%.3f|dist=%.1f|yaw=%.2f\n", g_freeCam ? "on" : "off",
               g_camX, g_camZ, g_dist, g_camYaw);
    } else if (!strcmp(cmd, "camfly")) {
        /* camfly FWD RIGHT UP */
        float f = 0.0f, r = 0.0f, u = 0.0f;
        sscanf(arg, "%f %f %f", &f, &r, &u);
        edit_cam_fly(f, r, u);
        {
            float ex, ey, ez;
            edit_cam_eye(&ex, &ey, &ez);
            printf("FLY|eye=%.2f,%.2f,%.2f|at=%.2f,%.2f\n", ex, ey, ez, g_camX, g_camZ);
        }
    } else if (!strcmp(cmd, "cammode")) {
        if (!strcasecmp(arg, "n64"))      set_cam_mode(CAM_N64);
        else if (!strcasecmp(arg, "old")) set_cam_mode(CAM_ORTHO);
        else if (!strcasecmp(arg, "toggle"))
            set_cam_mode(g_camMode == CAM_N64 ? CAM_ORTHO : CAM_N64);
        else { printf("SCRIPT|cammode wants n64|old|toggle\n"); g_scriptFails++; }
        clamp_camera(fbw, fbh);
        print_cam("cammode");
    } else if (!strcmp(cmd, "zoomin") || !strcmp(cmd, "zoomout")) {
        int steps = atoi(arg);
        if (steps <= 0) steps = 1;
        for (int i = 0; i < steps; i++)
            zoom_step(cmd[4] == 'i' ? +1 : -1);
        clamp_camera(fbw, fbh);
        print_cam(cmd);
    } else if (!strcmp(cmd, "pan")) {
        float dc = 0, dr = 0;
        sscanf(arg, "%f %f", &dc, &dr);
        pan_screen_px(dc, dr, fbw, fbh);
        clamp_camera(fbw, fbh);
        print_cam("pan");
    } else if (!strcmp(cmd, "edge")) {
        /* Park the pointer two pixels inside one edge of the TACTICAL VIEW and hold it
           there for a number of frames. Right uses the map's right edge, which is the
           sidebar's left edge, not the window's: that is where the right-hand scroll
           strip lives, and it is the only place a player can reach it from.

           The guard is asked here for the same reason the live loop asks it. This verb
           used to call edge_scroll raw, so it scrolled from pixels the live loop
           refuses, and every gate written with it measured a path no player has. */
        char side[8] = {0};
        int frames = 0;
        if (sscanf(arg, "%7s %d", side, &frames) >= 1) {
            if (frames <= 0) frames = 30;
            const int tacR = (int)sb_tactical_right(fbw, fbh);
            int mx = fbw / 2, my = fbh / 2;
            for (const char* s = side; *s; s++) {
                if (*s == 'L' || *s == 'l') mx = 2;
                if (*s == 'R' || *s == 'r') mx = tacR - 2 > 0 ? tacR - 2 : 0;
                if (*s == 'U' || *s == 'u') my = 2;
                if (*s == 'D' || *s == 'd') my = fbh - 2;
            }
            /* The push and the grab are asked about HERE as well as in the live loop,
               for the reason this verb's own comment gives: it used to call edge_scroll
               raw and so scrolled from pixels the live loop refuses. */
            const bool busy = cam_pan_busy();
            const bool allowed = edge_scroll_allowed(mx, my, fbw, fbh) && !busy;
            if (allowed)
                for (int i = 0; i < frames; i++)
                    edge_scroll(mx, my, fbw, fbh, 1.0f / 60.0f);
            clamp_camera(fbw, fbh);
            printf("EDGE|%s|frames=%d|mouse=%d,%d|tacright=%d|guard=%s|busy=%d\n",
                   side, frames, mx, my, tacR, allowed ? "pass" : "blocked",
                   busy ? 1 : 0);
            print_cam("edge");
        }
    } else if (!strcmp(cmd, "edgeat")) {
        /* Edge scroll from an EXACT window pixel, guard included. `edge` picks the
           pixel for you, which is convenient and hides the one question this cluster
           turned on: whether a given pixel scrolls at all. This verb answers that
           directly, so a gate can park the pointer on the sidebar and assert nothing
           moves, then park it on the map's right edge and assert something does. */
        int mx = -1, my = -1, frames = 0;
        if (sscanf(arg, "%d %d %d", &mx, &my, &frames) >= 2) {
            if (frames <= 0) frames = 30;
            const bool busy = cam_pan_busy();
            const bool allowed = edge_scroll_allowed(mx, my, fbw, fbh) && !busy;
            if (allowed)
                for (int i = 0; i < frames; i++)
                    edge_scroll(mx, my, fbw, fbh, 1.0f / 60.0f);
            clamp_camera(fbw, fbh);
            printf("EDGEAT|frames=%d|mouse=%d,%d|tacright=%d|guard=%s|busy=%d\n",
                   frames, mx, my, (int)sb_tactical_right(fbw, fbh),
                   allowed ? "pass" : "blocked", busy ? 1 : 0);
            print_cam("edgeat");
        }
    } else if (!strcmp(cmd, "edgecursor")) {
        /* edgecursor X Y [FRAMES [HZ]] -- the pointer parked on an exact window pixel for
           FRAMES frames (1 by default, at HZ frames a second, 60 by default) of the live
           loop's own edge step, the map clamp included as every drawn frame has it, then
           the cursor picked the way the live loop picks it, so the EDGECURSOR line and a following
           `shot` show the pointer a player sees there. `edgeat` moves the camera from a
           pixel without moving the pointer; this verb moves both. */
        int mx = -1, my = -1, frames = 1, hz = 60;
        if (sscanf(arg, "%d %d %d %d", &mx, &my, &frames, &hz) >= 2) {
            if (frames <= 0) frames = 1;
            if (hz <= 0) hz = 60;
            const bool busy = cam_pan_busy();
            const bool allowed = edge_scroll_allowed(mx, my, fbw, fbh) && !busy;
            g_edgeDir = -1; g_edgeBlocked = false;
            if (allowed)
                for (int i = 0; i < frames; i++)
                    edge_step(mx, my, fbw, fbh, 1.0f / (float)hz);
            g_mouseScrC = (float)mx; g_mouseScrR = (float)my;
            update_cursor(fbw, fbh);
            printf("EDGECURSOR|mouse=%d,%d|guard=%s|dir=%d|blocked=%d|mode=%s|shape=%s"
                   "|onmap=%d|overlays=%d\n",
                   mx, my, allowed ? "pass" : "blocked", g_edgeDir, g_edgeBlocked ? 1 : 0,
                   FX_MODE_NAME[fx_mode_of(&g_fx)], cur_name(cur_type()),
                   g_cursorOnMap ? 1 : 0, g_c3dOverlayDraws);
            print_cam("edgecursor");
        } else { printf("SCRIPT|edgecursor wants X Y [FRAMES [HZ]]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "scrollspeeds")) {
        /* scrollspeeds EDGE PUSH DRAG -- the three scroll speed settings, written through
           dopt_enh_setting exactly as the Settings screen's sliders write them (and so
           clamped the way they clamp), then applied. Prints what each gesture now spends. */
        int e = -1, pu = -1, g = -1;
        if (sscanf(arg, "%d %d %d", &e, &pu, &g) == 3) {
            if (!g_optSeeded) dopt_settings_init(&g_optState.set);
            dopt_enh_setting(&g_optState, DOPT_ES_SCROLL, e);
            dopt_enh_setting(&g_optState, DOPT_ES_SCROLLPUSH, pu);
            dopt_enh_setting(&g_optState, DOPT_ES_SCROLLGRAB, g);
            opt_apply_settings(NULL, &g_optState.set);
            printf("SCROLLSPEEDS|edge=%d|push=%d|drag=%d|max=%d,%d,%d|edge_px_s=%.0f"
                   "|key_px_s=%.0f|push_px_s=%.0f|drag_gain=%.2f\n",
                   g_optState.set.scrollrate, g_optState.set.scrollpush,
                   g_optState.set.scrollgrab, dopt_enh_setting_max(DOPT_ES_SCROLL),
                   dopt_enh_setting_max(DOPT_ES_SCROLLPUSH),
                   dopt_enh_setting_max(DOPT_ES_SCROLLGRAB), EDGE_SPEED, KEY_SPEED,
                   PUSH_SPEED, g_grabGain);
        } else { printf("SCRIPT|scrollspeeds wants EDGE PUSH DRAG\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "controlsfile")) {
        /* controlsfile save PATH | load PATH -- the game controls file, written and read
           by the very functions the pause menu and the launch use, so a round trip through
           it is the round trip a player's settings make between two sessions. */
        char what[8] = {0}, path[400] = {0};
        if (sscanf(arg, "%7s %399s", what, path) == 2
            && (!strcmp(what, "save") || !strcmp(what, "load"))) {
            int ok;
            if (what[0] == 's') ok = opt_controls_save(path);
            else {
                DOPT_Settings t;
                dopt_settings_init(&t);
                ok = opt_controls_load(path, &t);
                if (ok) { g_optState.set = t; opt_apply_settings(NULL, &g_optState.set); }
            }
            printf("CONTROLSFILE|%s|ok=%d|scroll=%d|scrollpush=%d|scrollgrab=%d\n", what, ok,
                   g_optState.set.scrollrate, g_optState.set.scrollpush,
                   g_optState.set.scrollgrab);
        } else { printf("SCRIPT|controlsfile wants save|load PATH\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "camclock")) {
        /* camclock MS MS ... -- feed the camera's clock a sequence of raw frame times and
           print what the camera spends for each, so the smoothing can be measured on a
           known input. The clock's state is put back afterwards: this is a probe, not a
           frame. */
        const double savedAvg = g_camDtAvg;
        g_camDtAvg = -1.0;
        double inSum = 0.0, outSum = 0.0;
        float inMin = 1e9f, inMax = 0.0f, outMin = 1e9f, outMax = 0.0f;
        int n = 0, skip = 0;
        const char* q = arg;
        char out[4096]; int len = 0; out[0] = 0;
        while (q && *q) {
            char* end = NULL;
            const double ms = strtod(q, &end);
            if (end == q) break;
            q = end;
            const float o = cam_dt_smooth(ms / 1000.0) * 1000.0f;
            n++;
            if (len < (int)sizeof out - 16) len += snprintf(out + len, sizeof out - len, "%s%.2f", len ? "," : "", o);
            /* the first few frames are the average finding its level; measured after them */
            if (n <= 8) { skip++; continue; }
            inSum += ms; outSum += o;
            if ((float)ms < inMin) inMin = (float)ms;
            if ((float)ms > inMax) inMax = (float)ms;
            if (o < outMin) outMin = o;
            if (o > outMax) outMax = o;
        }
        g_camDtAvg = savedAvg;
        printf("CAMCLOCK|n=%d|settle=%d|in_sum=%.3f|out_sum=%.3f|in_spread=%.3f"
               "|out_spread=%.3f|out=%s\n", n, skip, inSum, outSum,
               n > skip ? inMax - inMin : 0.0f, n > skip ? outMax - outMin : 0.0f, out);
    } else if (!strcmp(cmd, "winfit")) {
        /* winfit DX DY DW DH  UX UY UW UH  TOP LEFT BOTTOM RIGHT  W H -- the windowed
           placement worked out for a display, its usable room, a window frame and an
           asked-for client size, against what centring on the whole display used to do.
           Pure arithmetic (fs_fit_windowed), so a gate can hand it displays it does not
           have: a taskbar, a Dock, a menu bar. */
        int a[14];
        if (sscanf(arg, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d", &a[0], &a[1], &a[2],
                   &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9], &a[10], &a[11], &a[12],
                   &a[13]) == 14) {
            const SDL_Rect disp = { a[0], a[1], a[2], a[3] }, use = { a[4], a[5], a[6], a[7] };
            int w = a[12], h = a[13];
            /* what SDL_WINDOWPOS_CENTERED did with a size clamped to the usable room alone */
            int ow = w < use.w ? w : use.w, oh = h < use.h ? h : use.h;
            const SDL_Rect old = { disp.x + (disp.w - ow) / 2, disp.y + (disp.h - oh) / 2, ow, oh };
            SDL_Rect got;
            fs_fit_windowed(&use, a[8], a[9], a[10], a[11], w, h, &got);
            printf("WINFIT|old=%d,%d,%d,%d|old_hidden=%d,%d|new=%d,%d,%d,%d|hidden=%d,%d"
                   "|frame_hidden=%d,%d\n",
                   old.x, old.y, old.w, old.h,
                   fs_overhang_top(&old, &use, a[8]), fs_overhang_bottom(&old, &use, 0),
                   got.x, got.y, got.w, got.h,
                   fs_overhang_top(&got, &use, 0), fs_overhang_bottom(&got, &use, 0),
                   fs_overhang_top(&got, &use, a[8]), fs_overhang_bottom(&got, &use, a[10]));
        } else { printf("SCRIPT|winfit wants 14 numbers\n"); g_scriptFails++; }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_04_edgecover(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "edgecover")) {
        /* edgecover RX RY WW WH DW DH -- edge_cover_decide's answer for a pointer SDL says
           has left the window, at RX,RY points from the window's corner, over a window of
           WW x WH points drawn at DW x DH pixels: whether it presses the bottom edge (a
           task bar or Dock that has come up over the game) and the pixel it stands for. */
        int a[6];
        if (sscanf(arg, "%d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6) {
            int c = -1, r = -1;
            const bool push = edge_cover_decide(a[0], a[1], a[2], a[3], a[4], a[5], &c, &r);
            printf("EDGECOVER|at=%d,%d|push=%d|px=%d,%d\n", a[0], a[1], push ? 1 : 0, c, r);
        } else { printf("SCRIPT|edgecover wants 6 numbers\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "drag")) {              /* middle-button drag */
        float c1, r1, c2, r2;
        if (sscanf(arg, "%f %f %f %f", &c1, &r1, &c2, &r2) == 4) {
            pan_drag(c1, r1, c2, r2, fbw, fbh);
            clamp_camera(fbw, fbh);
            printf("DRAG|%.0f,%.0f -> %.0f,%.0f\n", c1, r1, c2, r2);
            print_cam("drag");
        }
    } else if (!strcmp(cmd, "click") || !strcmp(cmd, "shiftclick")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2)
            do_click(c, r, fbw, fbh, cmd[0] == 's');

    /* ---- the play verbs: exactly the calls the SDL mouse handler makes -------------- */
    } else if (!strcmp(cmd, "lclick") || !strcmp(cmd, "lshiftclick")) {
        float c, r;
        if (sscanf(arg, "%f %f", &c, &r) == 2) {
            if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
            ui_left_click(c, r, fbw, fbh, cmd[1] == 's');
        } else { printf("SCRIPT|lclick wants COL ROW\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "lclickobj")) {
        /* aim at the centre of a named object's own silhouette, the way a hand would.
           A third argument "shift" holds SHIFT down, which is the only way to test
           add-to-selection without hard-coding pixels that move with the camera. */
        char type[32] = {0}, mod[16] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d %15s", type, &nth, mod) >= 1) {
            const bool add = (mod[0] && !strcasecmp(mod, "shift"));
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("LCLICKOBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly s = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(s, &c, &r);
                if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
                printf("LCLICKOBJ|%s|aim=%.1f,%.1f%s\n", objlab(type, nth), c, r,
                       add ? "|shift" : "");
                if (aim_on_screen("LCLICKOBJ", objlab(type, nth), c, r, fbw, fbh))
                    ui_left_click(c, r, fbw, fbh, add);
            }
        }
    /* ---- the REAL left button, select-or-order, as a hand would use it -------------
       lclick/lclickobj below are the SELECTION primitive and stay that way, because
       every gate that sets up a selection depends on them. This verb is the whole
       button: it runs ui_click_action, so a script can prove the select-versus-order
       decision rather than assuming it. */
    } else if (!strcmp(cmd, "actclick")) {
        float c, r;
        char mods[8] = {0};
        const int got = sscanf(arg, "%f %f %7s", &c, &r, mods);
        if (got >= 2) {
            if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
            if (!gun_game_hud(fbw, fbh, (int)c, (int)r))
                ui_click_action(c, r, fbw, fbh,
                                strchr(mods, 's') != NULL,
                                strchr(mods, 'c') != NULL, strchr(mods, 'a') != NULL);
        } else { printf("SCRIPT|actclick wants COL ROW [sca]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "actclickobj")) {
        char type[32] = {0}, mods[8] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d %7s", type, &nth, mods) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("ACTCLICKOBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly sp = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(sp, &c, &r);
                if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
                printf("ACTCLICKOBJ|%s|aim=%.1f,%.1f\n", objlab(type, nth), c, r);
                if (aim_on_screen("ACTCLICKOBJ", objlab(type, nth), c, r, fbw, fbh))
                    ui_click_action(c, r, fbw, fbh,
                                    strchr(mods, 's') != NULL,
                                    strchr(mods, 'c') != NULL,
                                    strchr(mods, 'a') != NULL);
            }
        }
    } else if (!strcmp(cmd, "airdump")) {
        /* Every aircraft the brain sent us, with the height it is flying at and whether
           a mesh resolved for it. Written for v0.6.0: before it, this list was ALWAYS
           empty because the dump never walked the Aircraft heap, so "no Orca on the
           helipad" and "the airstrike never comes" looked like different bugs.

           The four facing columns are appended so a gate can assert the DRAWN direction as
           engine state rather than by eye: face is the flight path (PrimaryFacing), tface
           the body (SecondaryFacing), yaw the number handed to the mesh, and renderdir the
           compass direction the drawn nose ends up pointing. renderdir must equal tface for
           a helicopter; -1 there means the aircraft is being drawn unrotated. */
        int n = 0;
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].kind == K_AIRCRAFT) n++;
        printf("AIRDUMP|aircraft=%d\n", n);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_AIRCRAFT) continue;
            char fdesc[64];
            const int rd = object_render_dir(o, fdesc, sizeof(fdesc));
            printf("AIR|%s|id=%d|house=%s|cell=%d,%d|alt=%d|lift=%.4f|stand=%.4f"
                   "|mesh=%d|visible=%d"
                   "|pips=%d/%d|dimw=%d|face=%d|tface=%d|yaw=%d|renderdir=%d\n",
                   o.type, o.id, o.house, o.cx, o.cy, o.alt, alt_lift(o), o.stand,
                   mesh_for(o), visible(o) ? 1 : 0, o.pips, o.maxpips, o.dimw,
                   o.face, o.tface, draw_facing(o), rd);
            /* the height it is drawn at and the ground under it (flight_floor) */
            printf("AIRY|%s|id=%d|alt=%d|y=%.4f|ground=%.4f\n", o.type, o.id, o.alt,
                   terrain_y(o.wx, o.wz) + alt_lift(o), terrain_y(o.wx, o.wz));
        }
    } else if (!strcmp(cmd,"rahcat")) {
        int cat=atoi(arg);if(!rah_enabled()||cat<0||cat>4){g_scriptFails++;printf("RAHUD|category|unavailable\n");}
        else{sb_layout(fbw,fbh);sb_click(g_dbX0+(46+31*cat)*g_h6Scale,244*g_h6Scale,fbw,fbh,false);sb_pointer_up();}
    } else if (!strcmp(cmd, "hudscale")) {
        /* hudscale -- the sidebar's layout for this window as sb_layout leaves it: which bar
           is up (the tabbed HUD or the DOS bar), its whole-number zoom, its build rows, the
           UI scale divisor, and how much of the window's height it covers. */
        sb_layout(fbw, fbh);
        printf("HUDSCALE|fb=%dx%d|eh=%d|hud=%d|div=%d|scale=%.0f|dbscale=%d|rows=%d|barh=%.0f|cover=%.3f\n",
               fbw, fbh, eh_enabled() ? 1 : 0, sb_hud_is_new(), g_sbUiDiv, g_h6Scale, g_dbScale,
               g_h6Rows, g_dbH, fbh > 0 ? g_dbH / (float)fbh : 0.0f);
    } else if (!strcmp(cmd,"rahdump")) {
        sb_layout(fbw,fbh);eh_refresh();
        printf("RAHUD|state|enabled=%d|pack=%d|category=%d|items=%d|top=%d|rows=%d|scale=%.0f|x=%.0f|y=%.0f|power=%d/%d|credits=%d|repair=%d|sell=%d|powerMode=%d\n",rah_enabled()?1:0,g_raHudPack?1:0,g_ehCategory,(int)g_ehItems.size(),g_ehTop[g_ehCategory],g_h6Rows,g_h6Scale,g_dbX0,g_dbY0,g_sbState.powerProduced,g_sbState.powerDrained,g_sbState.creditsCounter,g_sbRepairOn?1:0,g_sbSellOn?1:0,g_sbPowerOn?1:0);
        for(size_t k=0;k<g_ehItems.size();k++)printf("RAHUD|item|%s|live=%d\n",g_ehItems[k].name,g_ehItems[k].engine>=0?1:0);
    } else if (!strcmp(cmd, "powerdump")) {
        /* Both halves of the gauge, watts AND bar pixels, plus the colour each rule
           would choose. Printed together because the whole v0.5.9 defect was that the
           colour was being decided on the pixels: with a saturating Power_Height the two
           columns disagree, and only seeing them side by side makes that legible. */
        sb_poll();
        sb_fill_dos_state();     /* g_dbState is filled while DRAWING; a script that only
                                    ticks would otherwise read a stale or empty one. */
        const int pw = g_dbState.power_watts, dw = g_dbState.drain_watts;
        const int pp = g_dbState.power_total, dp = g_dbState.power_drain;
        const int cw = (dw > pw * 2) ? 2 : (dw > pw ? 1 : 0);
        const int cp = (dp > pp * 2) ? 2 : (dp > pp ? 1 : 0);
        /* AND WHERE THE 640 HUD ACTUALLY PUTS THE TWO. Both y values come out of
           hud640_meter_y, which is the meter's only scale: the fill is whole segments
           tiled up from the channel floor, so it travels segs * H6_METER_PITCH and not
           the channel's full height. Printing them beside each other is what proves the
           drain marker and the fill are on one lattice, which is the thing that cannot
           be seen in a screenshot and was wrong the first time it was tried. Appended at
           the end of the line so the fields this verb already published keep their
           positions. */
        const int plim = DB_POW_HEIGHT - 2;
        const int flvl = plim > 0 ? (pp * 100) / plim : 0;
        const int dlvl = plim > 0 ? (dp * 100) / plim : 0;
        printf("POWER|watts=%d/%d|pixels=%d/%d|colour_by_watts=%d|colour_by_pixels=%d"
               "|src=%d/%d|meter_rows=%d|meter_segs=%d|meter_fill_y=%d|meter_drain_y=%d\n",
               pw, dw, pp, dp, cw, cp,
               g_sbState.powerProduced, g_sbState.powerDrained,
               g_h6Rows, hud640_meter_segs(g_h6Rows),
               hud640_meter_y(g_h6Rows, flvl), hud640_meter_y(g_h6Rows, dlvl));
    } else if (!strcmp(cmd, "powerforce")) {
        /* powerforce PRODUCED DRAINED | powerforce off -- replace the brain's two power
           numbers where the sidebar receives them (sb_poll), so a gate can reach a state
           no shipped scenario starts in. Test instrument only; nothing in play calls it.
           The drawn-colour records are cleared, so a `powerdrawn` after this can only
           report frames drawn under the forced reading. */
        int p = 0, d = 0;
        if (arg && !strcmp(arg, "off")) {
            g_sbPowerForce = false;
        } else if (arg && sscanf(arg, "%d %d", &p, &d) == 2 && p >= 0 && d >= 0) {
            g_sbPowerForce = true;
            g_sbPowerForceP = p;
            g_sbPowerForceD = d;
        } else {
            printf("POWERFORCE|FAILED|want PRODUCED DRAINED or off [%s]\n", arg ? arg : "");
            g_scriptFails++;
            return true;
        }
        g_sbDrawnDosPower = g_sbDrawnHudPower = -2;
        g_sbDrawnDosIndex = -1;
        g_sbDrawnHudCount[0] = g_sbDrawnHudCount[1] = g_sbDrawnHudCount[2] = 0;
        sb_poll();
        printf("POWERFORCE|on=%d|watts=%d/%d\n", g_sbPowerForce ? 1 : 0,
               g_sbState.powerProduced, g_sbState.powerDrained);
    } else if (!strcmp(cmd, "powerdrawn")) {
        /* The power colour each sidebar last DREW, read back out of its own pixels
           (sb_draw_panel and sb_draw_panel_640). powerdump above says what each rule
           would choose; this says what reached the screen, which is the thing a player
           sees and the only thing that can catch a sidebar deciding on the wrong rule.
           Take a `shot` with `hud 0` and another with `hud 1` first: each sidebar is only
           read back on a frame that draws it. */
        /* glyph_frame and glyph_at: the engine frame the Enhanced HUD's power glyph was
           last drawn as the pointer, and where (-1 when it never was). */
        printf("POWERDRAWN|dos=%d|dos_index=%d|hud=%d|hud_green=%d|hud_amber=%d"
               "|hud_red=%d|force=%d|glyph_frame=%d|glyph_at=%.0f,%.0f\n",
               g_sbDrawnDosPower, g_sbDrawnDosIndex, g_sbDrawnHudPower,
               g_sbDrawnHudCount[0], g_sbDrawnHudCount[1], g_sbDrawnHudCount[2],
               g_sbPowerForce ? 1 : 0, g_ehPowerGlyphDrawn, g_ehPowerGlyphAt[0],
               g_ehPowerGlyphAt[1]);
    } else if (!strcmp(cmd, "tmarkdump")) {
        /* What the ground tracks hold right now: trails on the book, points in them,
           band quads drawn in the last frame, and the dials that decide all three. A
           gate needs the quad count because "the pass ran" and "the pass drew
           something" are different claims, and a picture alone cannot tell a track that
           faded out from a track that was never laid. Plus the column the map stops at,
           because the sidebar's left edge moves with the UI scale and a reader that
           assumes one counts ground as chrome. */
        treadmark_dump(fbw, fbh);
    } else if (!strcmp(cmd, "infsheet")) {
        /* infsheet TYPE CLIP [ROWS] [SPACING] [X Z] [REMAP]: the pose sheet (M3INF_SHEET_ID).
           Every object on the field is replaced by ROWS (default 6) rows of eight TYPE
           soldiers SPACING cells apart (default 0.9), the columns facing N, NE, E, SE, S,
           SW, W and NW, the rows stepping through CLIP from the top, laid out from cell
           X,Z (default about the camera). A `tick` brings the engine's own objects back.
           For looking at clips, not for play. */
        char type[16] = {0}, clip[32] = {0};
        int rows = 6, remap = g_raModule ? 1 : -1;
        float sp = 0.9f, x0 = -1.0f, z0 = -1.0f;
        const int got = sscanf(arg, "%15s %31s %d %f %f %f %d", type, clip, &rows, &sp, &x0, &z0, &remap);
        if (got < 2 || rows < 1 || rows > 16 || !(sp > 0.1f)) {
            printf("SCRIPT|infsheet wants TYPE CLIP [ROWS 1..16] [SPACING] [X Z]\n"); g_scriptFails++;
        } else {
            if (got < 6) { x0 = g_camX - 3.5f * sp; z0 = g_camZ - 0.5f * (float)(rows - 1) * sp; }
            snprintf(g_infSheetClip, sizeof g_infSheetClip, "%s", clip);
            g_infSheetRows = rows;
            g_objects.clear(); ++g_liveryObjectRevision;
            g_riders.clear();
            g_cargoLinks.clear();
            for (int r = 0; r < rows; r++)
                for (int k = 0; k < 8; k++) {
                    SimObject so;
                    memset(&so, 0, sizeof(so));
                    so.kind = K_INFANTRY;
                    so.remap = remap;
                    snprintf(so.type, sizeof(so.type), "%s", type);
                    snprintf(so.house, sizeof(so.house), "%s", "GoodGuy");
                    so.id = M3INF_SHEET_ID - (r * 8 + k);
                    so.wx = so.ex = x0 + sp * (float)k;
                    so.wz = so.ez = z0 + sp * (float)r;
                    so.cx = (int)so.wx;
                    so.cy = (int)so.wz;
                    so.lx = (int)(so.wx * 256.0f);
                    so.ly = (int)(so.wz * 256.0f);
                    so.fw = so.fh = 1;
                    so.face = k * 32;
                    so.tface = -1;
                    so.tar = -1;
                    so.str = so.maxstr = 100;
                    g_objects.push_back(so);
                }
            /* each soldier's feet and a point a man's height above them, on the glass, so
               a reader can cut the sheet into one picture per pose */
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& so = g_objects[i];
                const float gy = terrain_y(so.wx, so.wz);
                float c0, r0, c1, r1;
                world_to_screen(so.wx, gy, so.wz, fbw, fbh, &c0, &r0);
                world_to_screen(so.wx, gy + 0.45f, so.wz, fbw, fbh, &c1, &r1);
                printf("INFSHEETPOS|%d|%d|feet=%.1f,%.1f|head=%.1f,%.1f|fb=%dx%d\n",
                       (M3INF_SHEET_ID - so.id) / 8, (M3INF_SHEET_ID - so.id) % 8,
                       c0, r0, c1, r1, fbw, fbh);
            }
            const int mi = m3inf_find(type);
            const int ci = mi >= 0 ? m3_clip(g_m3[mi], clip) : -1;
            printf("INFSHEET|%s|%s|rows=%d|at=%.2f,%.2f|model=%s|frames=%d|loop=%d\n", type, clip, rows,
                   x0, z0, mi >= 0 ? "yes" : "no", ci >= 0 ? g_m3[mi].clip[ci].nframe : 0,
                   ci >= 0 ? (int)(g_m3[mi].clip[ci].flags & 1u) : -1);
            if (ci < 0) g_scriptFails++;
        }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_05_m3lod(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "m3lod")) {
        /* Pin every 3D soldier to one level of detail: "auto", "full", or 1.. (the
           coarser levels). For comparing levels on one frame; a live game is always auto. */
        if (!strcmp(arg, "auto"))      g_m3ForceLod = -2;
        else if (!strcmp(arg, "full")) g_m3ForceLod = -1;
        else if (atoi(arg) >= 1)       g_m3ForceLod = atoi(arg) - 1;
        else { printf("SCRIPT|m3lod wants auto, full or a level number\n"); g_scriptFails++; }
        printf("M3LOD|%s\n", arg);
    } else if (!strcmp(cmd, "efxanim")) {
        /* efxanim TYPE X Z: the engine starts anim TYPE (an AnimType number) at world
           cell coordinates X, Z. The explosion is the engine's own, so the renderer draws
           it exactly as it would one a battle produced. */
        int ty = -1; float ax = 0, az = 0;
        if (sscanf(arg, "%d %f %f", &ty, &ax, &az) != 3 || !BrainSpawnAnim) {
            printf("SCRIPT|efxanim wants TYPE X Z and a brain that exports OpenCNC3D_Spawn_Anim\n");
            g_scriptFails++;
        } else {
            const bool ok = BrainSpawnAnim(ty, (int)(ax * 256.0f), (int)(az * 256.0f));
            printf("EFXANIM|type=%d|at=%.2f,%.2f|%s\n", ty, ax, az, ok ? "ok" : "refused");
        }
    } else if (!strcmp(cmd, "forcefire")) {
        /* forcefire TYPE WEAPON [N]: the Nth vehicle of that type fires that weapon now,
           at its target or its nearest enemy (OpenCNC3D_Force_Fire). */
        char ty[32] = ""; int wh = 0, nth = 0;
        if (sscanf(arg, "%31s %d %d", ty, &wh, &nth) < 2 || !BrainForceFire) {
            printf("SCRIPT|forcefire wants TYPE WEAPON [N] and a brain that exports it\n"); g_scriptFails++;
        } else {
            int seen = 0, id = -1;
            for (size_t i = 0; i < g_objects.size(); i++)
                if (g_objects[i].kind == K_UNIT && !strcmp(g_objects[i].type, ty) && seen++ == nth) { id = g_objects[i].id; break; }
            const bool ok = id >= 0 && BrainForceFire(id, wh);
            printf("FORCEFIRE|%s|%d|id=%d|%s\n", ty, wh, id, ok ? "ok" : "refused");
        }
    } else if (!strcmp(cmd, "uvfxstage")) {
        /* uvfxstage SEED SECONDS [PACK]: the test stage (unityvfx_mod.h), for diffing
           against Unity's reference frames; PACK is a folder under vfx3d/, the Generic
           explosion when left out. uvfxstage off ends it. */
        /* uvfxstage SEED SECONDS PACK DIST aims a gun effect as the bake fired it (along
           Unity's +z) from DIST metres instead of the explosions' 36. */
        uvfx_ensure();   /* (the Unity explosions load at their first use: boot_art.h) */
        int sd = 0; float st = 0.0f, dist = 36.0f; char pk[128] = "";
        const int n = sscanf(arg, "%d %f %127s %f", &sd, &st, pk, &dist);
        if (!strcmp(arg, "off")) g_uvStage.on = 0;
        else if (n >= 2 && (n < 3 || uvfx_pack_get(pk) >= 0)) {
            g_uvStage.on = 1; g_uvStage.seed = sd; g_uvStage.t = st;
            g_uvStage.dist = n >= 4 ? dist : 36.0f;
            g_uvStage.aim = n >= 4 ? 1 : 0;
            g_uvStage.pack = n >= 3 ? uvfx_pack_index(pk) : (uvfx_pack_index("generic") >= 0 ? uvfx_pack_index("generic") : 0);
        } else { printf("SCRIPT|uvfxstage wants SEED SECONDS [PACK] or off\n"); g_scriptFails++; }
        printf("UVFX|stage|on=%d|seed=%d|t=%.4f|pack=%s\n", g_uvStage.on, g_uvStage.seed, g_uvStage.t,
               g_uvStage.pack < (int)g_uvPacks.size() ? g_uvPacks[g_uvStage.pack].name.c_str() : "-");
    } else if (!strcmp(cmd, "uvfxmuzzle")) {
        /* uvfxmuzzle TYPE WEAPON SET PACK SIZE [BURST GAP]: that weapon's muzzle flash
           becomes this Unity prefab from now on, BURST flashes a shot GAP ticks apart
           (unityvfx_mod.h); uvfxmuzzle TYPE WEAPON off takes its flashes away. For filming
           candidates side by side. */
        uvfx_ensure();
        char ty[32] = "", set[32] = "", pk[128] = "";
        int wh = 0, bu = 1; float sz = 1.0f, gp = 0.0f;
        const int n = sscanf(arg, "%31s %d %31s %127s %f %d %f", ty, &wh, set, pk, &sz, &bu, &gp);
        if (n >= 3 && (!strcmp(set, "off") || (n >= 4 && uvfx_muzzle_override(ty, wh, set, pk, n >= 5 ? sz : 1.0f,
                                                                               n >= 7 ? bu : 1, n >= 7 ? gp : 0.0f)))) {
            if (!strcmp(set, "off")) uvfx_muzzle_override(ty, wh, "off", "", 0.0f);
        } else { printf("SCRIPT|uvfxmuzzle wants TYPE WEAPON SET PACK [SIZE [BURST GAP]] or TYPE WEAPON off\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "uvfxclaim")) {
        /* uvfxclaim TYPE PACK LIFT [SIZE]: engine anim TYPE draws that Unity explosion from
           now on (LIFT metres up, SIZE times as made); uvfxclaim TYPE off hands it back. */
        uvfx_ensure();
        int ty = -1; char pk[128] = ""; float lf = 0.0f, sz = 1.0f;
        const int n = sscanf(arg, "%d %127s %f %f", &ty, pk, &lf, &sz);
        if (n < 2 || !uvfx_claim_override(ty, pk, n >= 3 ? lf : 0.0f, n >= 4 ? sz : 1.0f)) {
            printf("SCRIPT|uvfxclaim wants TYPE PACK [LIFT [SIZE]] or TYPE off\n"); g_scriptFails++;
        }
    } else if (!strcmp(cmd, "uvfxtrail")) {
        /* uvfxtrail BULLETTYPE PACK SIZE [OPACITY [RISE]]: that projectile type's trail becomes
           this Unity recording from now on (unityvfx_mod.h); uvfxtrail BULLETTYPE off takes it away. */
        uvfx_ensure();
        int bt = -1; char pk[128] = ""; float sz = 1.0f, op = 1.0f, ri = 1.0f;
        const int n = sscanf(arg, "%d %127s %f %f %f", &bt, pk, &sz, &op, &ri);
        if (n < 2 || !uvfx_trail_override(bt, pk, n >= 3 ? sz : 1.0f, n >= 4 ? op : 1.0f, n >= 5 ? ri : 1.0f)) {
            printf("SCRIPT|uvfxtrail wants BULLETTYPE PACK [SIZE [OPACITY [RISE]]] or BULLETTYPE off\n"); g_scriptFails++;
        }
    } else if (!strcmp(cmd, "rockpulse")) {
        /* rockpulse X Z [W H]: the pulse a structure going up sends, at cell X,Z, without
           a structure, for looking at the rocks' physics on its own. */
        float px = 0.0f, pz = 0.0f; int pw = 1, ph = 1;
        if (sscanf(arg, "%f %f %d %d", &px, &pz, &pw, &ph) >= 2) {
            foliage3d_building_placed(px + 0.5f * pw, pz + 0.5f * ph, pw, ph);
            printf("ROCKPULSE|at=%.1f,%.1f|%dx%d\n", px, pz, pw, ph);
        } else { printf("SCRIPT|rockpulse wants X Z [W H]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "foldump")) {
        /* The scattered bushes and grass clumps: how many, on how many eligible cells,
           and what the last frame drew. "foldump all" adds one line per plant with its
           cell and that cell's atlas slot, so a reader can check none stands off grass. */
        foliage3d_dump(!strcmp(arg, "all"));
    } else if (!strcmp(cmd, "uvfxdump")) {
        /* The Unity explosion: whether it is loaded and switched on as the renderer
           reads it, how many are live, how many (explosion, system) pairs drew on the
           last frame, and how many were ever spawned. */
        uvfx_ensure();
        uvfx_dump();
    } else if (!strcmp(cmd, "memledger")) {
        /* memledger [LABEL]: what the scene holds, as one MEM|ledger line (memledger.h,
           memledger_scene.h). Read only. */
        memledger_script(arg && *arg ? arg : "");
    } else if (!strcmp(cmd, "letgodecodes")) {
        /* letgodecodes: Red Alert's buildings let their painting decodes go from now to
           the end of the mission, the step to take when memory is short (ebld_mod.h
           ebld_decodes_let_go); prints one EBLDDECODES line */
        ebld_decodes_let_go("script");
    } else if (!strcmp(cmd, "infpalette")) {
        /* Read only: the actual owner remains rawremap. uniformremap says which source
           ramp the soldier draw uses, separately from the engine's country/player data. */
        const bool campaign=ra_infantry_campaign_palette();
        for (size_t i=0;i<g_objects.size();++i) {
            const SimObject& o=g_objects[i];
            if (o.kind!=K_INFANTRY) continue;
            const int mi=m3inf_model_any(o);
            const bool enhanced=mi>=0 && g_m3[mi].enh;
            const int uniform=g_raModule?ra_infantry_uniform_remap(o.remap,campaign):o.remap;
            const bool source=g_raModule&&ra_infantry_source_cloth(o.remap,o.type,enhanced,campaign);
            const bool valid=g_raModule&&uniform>=0&&uniform<8;
            printf("INFPALETTE|id=%d|type=%s|house=%s|rawremap=%d|uniformremap=%d"
                   "|campaign=%d|enhanced=%d|normalize=%d|targetrgb=%d,%d,%d\n",
                   o.id,o.type,o.house,o.remap,uniform,campaign?1:0,enhanced?1:0,source?1:0,
                   valid?RA_RADAR_BAR[uniform][0]:-1,valid?RA_RADAR_BAR[uniform][1]:-1,
                   valid?RA_RADAR_BAR[uniform][2]:-1);
        }
    } else if (!strcmp(cmd, "m3upload")) {
        /* m3upload TYPE: the experimental model's textures onto the card now, hashed with
           the texture-hash switch on (model3d_mod.h m3_upload_verb). A test verb. */
        m3_upload_verb(arg);
    } else if (!strcmp(cmd, "m3modeldump")) {
        for(size_t i=0;i<g_m3.size();i++) {
            const auto& m=g_m3[i];
            printf("M3MODEL|index=%zu|verts=%zu|indices=%zu|skin=%zu|bones=%zu|materials=%zu|textures=%zu\n",
                i,m.vert.size(),m.idx.size(),m.skin.size(),m.bone.size(),m.mat.size(),m.tex.size());
        }
    } else if (!strcmp(cmd, "m3dump")) {
        infdeath_log();          /* the bodies, ragdolls, blood, flashes and casings */
        /* What the authored art set did on the last frame. It reports SUBMITTED
           geometry, not finished pixels, because a picture cannot tell "Classic drew
           the cartridge model" from "the authored model was built and then discarded",
           and those are different bugs. `on` is the switch as the renderer actually
           read it, which is not the same as the dial: a driver with no shader stage
           also puts every vehicle back on its cartridge model. */
        printf("M3DUMP|on=%d|models=%d|drawn=%d|tris=%d|turned=%d|sun=%.2f|fill=%.2f"
               "|env=%d|envlod=%d|inf=%d|inffall=%d|infcloth=%d|inflod=%d,%d,%d,%d\n",
               m3_available() ? 1 : 0, (int)g_m3.size(), g_m3Drawn, g_m3Tris, g_m3Turn,
               g_fx.m3_sun, g_fx.m3_ambient,
               (g_sky3dHave && g_fx.m3_env) ? 1 : 0, g_sky3dMips,
               g_m3InfDrawn, g_m3InfFall, g_m3InfCloth,
               g_m3InfLod[0], g_m3InfLod[1], g_m3InfLod[2], g_m3InfLod[3]);
        /* of those, how many were off the colour picture and so neither posed nor
           drawn there, and how many of those were posed anyway for their sockets */
        printf("M3INFCULL|culled=%d|sockonly=%d\n", g_m3InfViewCulled, g_m3InfSockOnly);
        /* the sun pass's early answer for Red Alert's buildings and trees, both halves
           of the pass, since the last dump */
        printf("SUNPRE|tested=%llu|culled=%llu\n", g_sunPreTested, g_sunPreCulled);
        g_sunPreTested = g_sunPreCulled = 0;
        /* THE FRAME'S POSE CACHE: skins written, draws served from it, skins that found
           it full, and, under OPENCNC3D_POSECHECK, hits whose re-skin came out different
           (which must be 0). One skin per soldier drawn, whatever the pass count. Then
           the GPU copies (m3_pose_gpu): poses sent to the card, and draws that read one
           from there; at most one upload per skin, however many passes draw it. */
        printf("M3POSE|skins=%d|hits=%d|full=%d|check=%d|bad=%d|uploads=%d|gpudraws=%d"
               "|gpuskin=%d|palettes=%d\n",
               g_m3PoseSkins, g_m3PoseHits, g_m3PoseFull, m3_pose_check(), g_m3PoseBad,
               g_m3PoseUploads, g_m3PoseGpuDraws, g_m3SkinGpuDraws, g_m3SkinPalettes);
        /* THE SKIN ON THE CARD (model3d_mod.h m3_skin_gpu): the switch as read (0 the CPU,
           1 the card, 2 verify), whether its programs linked, draws and palettes this frame,
           and under verify the vertices checked against the CPU's skin, those off and the
           worst distance. auxfull and auxrange are the uniform cache's array sets inside the
           ground-normal and bake passes this frame: the ones that still forgot every kept
           value (which must be 0) and the ones that forgot only their own locations. Then
           how an unset switch was decided: auto, a macOS build, and whether the vendor
           string named Apple or NVIDIA (m3_skin_gpu_mode). */
        const int m3SkinMode = m3_skin_gpu_mode();
        printf("M3GPUSKIN|mode=%d|programs=%d|maxbones=%d|draws=%d|palettes=%d|checked=%ld|bad=%ld"
               "|worst=%.3g|auxfull=%u|auxrange=%u|auto=%d|apple=%d|applegl=%d|nvidia=%d\n",
               m3SkinMode, g_m3SkinState, M3_GPU_BONES, g_m3SkinGpuDraws, g_m3SkinPalettes,
               g_m3SkinChecked, g_m3SkinCheckBad, (double)g_m3SkinCheckWorst,
               g_glsUniformArrayFull - g_m3AuxArrayFull0, g_glsUniformArrayRange - g_m3AuxArrayRange0,
               g_m3SkinAuto, g_m3SkinApple, g_m3SkinAppleGl, g_m3SkinNvidia);
        m3_rest_dump();
        /* THE SOLDIERS' LIGHT AND SHADOW as the renderer read them: their shares of the
           model light, whether their own sun map was drawn, and one texel of it and of
           the shared map in cells, which is the number that decides whether a shadow
           can have legs. */
        printf("M3INFLIGHT|sun=%.2f|fill=%.2f|paint=%.2f|infsh=%d|shtexel=%.4f|inftexel=%.4f\n",
               g_fx.m3inf_sun, g_fx.m3inf_fill, g_fx.m3inf_paint, g_fxInfLive,
               g_fxShadow.w ? 2.0f * g_fxSunR / (float)g_fxShadow.w : 0.0f,
               g_fxInfShadow.w ? 2.0f * g_fxInfR / (float)g_fxInfShadow.w : 0.0f);
        /* Every infantryman the 3D soldier state knows: the engine's facing beside his
           own heading, and his clip weights. The heading is the claim that he is not on
           the sprite's eight steps, so a gate reads it here rather than off a picture. */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_INFANTRY || o.id < 0) continue;
            std::map<int, AnimState>::const_iterator ai = g_anim.find(o.id);
            if (ai == g_anim.end()) continue;
            const AnimState& a = ai->second;
            /* idle= is every upright standing state together (idle, aim, fidget), which
               is what it meant before those were told apart and what a model without
               aim or fidget clips draws as idle. */
            printf("M3INF|id=%d|doing=%d|face=%.1f|yaw=%.1f|idle=%.2f|run=%.2f|shoot=%.2f\n",
                   o.id, o.doing, o.face >= 0 ? (float)o.face * (360.0f / 256.0f) : -1.0f,
                   a.yaw, a.w[M3INF_IDLE] + a.w[M3INF_AIM] + a.w[M3INF_FIDGET],
                   a.w[M3INF_RUN], a.w[M3INF_SHOOT]);
            /* The full state, on its own line so M3INF| keeps the shape its gate reads:
               the model type (E1TR for the test infantry), the state and since when, the
               fidget or death variant, and whether that state's clip is on the model. */
            static const char* const SN[M3INF_SLOTS] = { "idle", "run", "shoot", "aim",
                "fidget", "liedown", "prone", "crawl", "fireprone", "getup", "die" };
            const int mi = m3inf_model_any(o);
            const int ci = mi >= 0 ? m3inf_slot_clip(g_m3[mi], a.slot, a.variant) : -1;
            printf("M3INF2|id=%d|type=%s|state=%s|since=%d|variant=%d|clip=%s|w=%.2f|doing=%d\n",
                   o.id, m3inf_model_type(o), SN[a.slot], a.since, a.variant,
                   ci >= 0 ? g_m3[mi].clip[ci].name.c_str() : "-", a.w[a.slot], o.doing);
            /* Where he is, in leptons, beside the heading he is drawn at: two of these a
               tick apart give the way he actually went, so a script can ask whether he
               faces where he walks (a man drawn walking backwards is the failure). */
            printf("M3INFMOVE|id=%d|lx=%d|ly=%d|yaw=%.1f|still=%d\n",
                   o.id, o.lx, o.ly, a.yaw, a.still);
            /* The gait blend while he moves: his speed in cells a second, the two clips
               mixed and their shares, and the stride phase they share. */
            if (mi >= 0 && a.w[M3INF_RUN] > 1e-4f) {
                const M3Gait gt = m3inf_gait(g_m3[mi], a.spd, m3inf_scale(g_m3[mi]));
                printf("M3GAIT|id=%d|speed=%.3f|%s=%.2f|%s=%.2f|phase=%.3f\n", o.id,
                       a.spd * m3inf_tick_hz(),
                       gt.n > 0 ? g_m3[mi].clip[gt.ci[0]].name.c_str() : "-", gt.n > 0 ? gt.w[0] : 0.0f,
                       gt.n > 1 ? g_m3[mi].clip[gt.ci[1]].name.c_str() : "-", gt.n > 1 ? gt.w[1] : 0.0f,
                       a.gph - floorf(a.gph));
            }
        }
        printf("M3CORPSE|n=%d|detached=%d\n", (int)g_m3Corpses.size(),
               (int)std::count_if(g_m3Corpses.begin(), g_m3Corpses.end(),
                                  [](const M3Corpse& c) { return c.lastSeen < g_engineFrame; }));
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (strcmp(o.type, "FACT")) continue;
            printf("M3FACT|id=%d|cell=%d,%d|model=%d|visible=%d|construct=%d|damaged=%d"
                   "|ground=%.4f\n", o.id, o.cx, o.cy, object_model3d(o),
                   visible(o) ? 1 : 0, building_constructing(o) ? 1 : 0,
                   cart_is_damaged(o) ? 1 : 0, terrain_y(o.wx, o.wz));
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "bservicedump")) {
        bservice_dump();
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_06_silodump(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "silodump")) {
        /* Which image of the silo's fill book each SILO is showing, and why. `state` is
           the cartridge's own arm; -1 there means the renderer fell back to the clock,
           which is the pre-v0.5.9 behaviour and is what this verb exists to catch. */
        for (std::map<std::string, HouseStore>::const_iterator hi = g_houseStore.begin();
             hi != g_houseStore.end(); ++hi)
            printf("HOUSESTORE|%s|tiberium=%d|capacity=%d\n",
                   hi->first.c_str(), hi->second.tiberium, hi->second.capacity);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (strcmp(o.type, "SILO") != 0) continue;
            const int n = texbook_slots(o.type, 0);
            const int st = texbook_state_slot(o, 0, n);
            printf("SILOBOOK|id=%d|house=%s|cell=%d,%d|slots=%d|state=%d|clock=%d"
                   "|frame=%d|zoff=%.4f\n",
                   o.id, o.house, o.cx, o.cy, n, st,
                   (g_engineFrame / 2) % (n > 0 ? n : 1),
                   g_engineFrame, overlay_zoff(o));
        }
    } else if (!strcmp(cmd, "n64fixdump")) {
        /* THE FIXED CARTRIDGE BUILDINGS (n64fix_mod.h), read back three ways. N64FIX is
           the set and the switches, with `drawn` the count the last frame's solid pass
           actually submitted. N64FIXMESH is each attached model against the cartridge
           model it stands in for, with its texture books: `bookslots` is how many of the
           pack's book slots for the type exist, `bookdrawn` how many draw a fixed book
           mesh (the rest show the base's own image), and `booktris` / `bookon` the fixed
           book triangles and how many of them are exactly a triangle of the fixed mesh.
           A book is drawn over its base under a less-or-equal depth test, so bookon <
           booktris is a book that no longer sits on its model.
           N64FIXOBJ is every building on the map with the mesh its base draw uses now. */
        int attached = 0;
        for (size_t i = 0; i < g_n64fixOf.size(); i++) if (g_n64fixOf[i] >= 0) attached++;
        printf("N64FIX|loaded=%d|attached=%d|on=%d|enhanced=%d|drawn=%d\n",
               (int)g_n64fix.size(), attached, g_n64fixOn ? 1 : 0, g_fx.enabled ? 1 : 0,
               g_n64fixDrawn);
        for (size_t cmi = 0; cmi < g_n64fixOf.size(); cmi++) {
            const int fi = g_n64fixOf[cmi];
            if (fi < 0 || fi >= (int)g_pack.mesh.size()) continue;
            const PackMesh& cm = g_pack.mesh[cmi];
            const PackMesh& fm = g_pack.mesh[fi];
            int nsh = 0;
            for (size_t t = 0; t < fm.tris.size(); t++) if (fm.tris[t].mode == MODE_SHADOW) nsh++;
            const char* type = fm.name + 5;          /* "n64x:" */
            int bslots = 0, bdrawn = 0, btris = 0, bon = 0;
            std::set<int> seen;
            for (int book = 0; book < 4; book++)
                for (int k = 0; k <= 400; k++) {
                    char code[24];
                    snprintf(code, sizeof code, "%s%c%d", type, "TUVW"[book], k);
                    std::map<std::string, PackType>::iterator vi = g_pack.type.find(code);
                    if (vi == g_pack.type.end()) break;
                    bslots++;
                    const int fb = n64fix_book_for(vi->second.mesh);
                    if (fb < 0) continue;
                    bdrawn++;
                    if (!seen.insert(fb).second) continue;
                    const PackMesh& vm = g_pack.mesh[fb];
                    for (size_t i = 0; i < vm.tris.size(); i++) {
                        btris++;
                        for (size_t j = 0; j < fm.tris.size(); j++) {
                            int same = 0;
                            for (int q = 0; q < 3; q++)
                                if (vm.tris[i].v[q].x == fm.tris[j].v[q].x
                                    && vm.tris[i].v[q].y == fm.tris[j].v[q].y
                                    && vm.tris[i].v[q].z == fm.tris[j].v[q].z) same++;
                            if (same == 3) { bon++; break; }
                        }
                    }
                }
            printf("N64FIXMESH|%s|cart=%d|fix=%d|carttris=%d|fixtris=%d|parts=%d|shadow=%d"
                   "|anim=%d|bookslots=%d|bookdrawn=%d|bookmeshes=%d|booktris=%d|bookon=%d\n",
                   type, (int)cmi, fi, (int)cm.tris.size(), (int)fm.tris.size(),
                   (int)fm.parts.size(), nsh, fm.animFrames, bslots, bdrawn,
                   (int)seen.size(), btris, bon);
        }
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            const int mi = mesh_for(o);
            const int bmi = n64fix_mesh_for(mi, o);
            printf("N64FIXOBJ|id=%d|type=%s|cell=%d,%d|cart=%d|base=%d|fixed=%d|model3d=%d"
                   "|construct=%d|damaged=%d|str=%d\n", o.id, o.type, o.cx, o.cy, mi, bmi,
                   /* the authored model answers first and the base draw never happens */
                   (bmi != mi && object_model3d(o) < 0) ? 1 : 0, object_model3d(o),
                   building_constructing(o) ? 1 : 0,
                   cart_is_damaged(o) ? 1 : 0, o.str);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "texbookdump")) {
        /* Every texture-book variant in the loaded pack against the base mesh it is drawn
           over: how many of its triangles land exactly on a base triangle (all three
           positions equal, wherever in the base's list that triangle sits). The console
           draws a book's geometry once with a substituted image; this renderer draws the
           base and then the variant, and the two are one picture only when they coincide.
           A variant that misses its base stands beside the building as a second copy, or
           inside it as an invisible one: the refinery once wore two storage strips and
           the silo's fill dome once hid inside the building's own dome, both because the
           variant was baked without its node's pose. onbase < tris on any line here is
           that bug, in whatever pack is loaded. One line per book, taken at its first
           slot, since every slot of a book is the same triangles reskinned. */
        for (std::map<std::string, PackType>::const_iterator ti = g_pack.type.begin();
             ti != g_pack.type.end(); ++ti) {
            const std::string& type = ti->first;
            const int bmi = ti->second.mesh;
            if (bmi < 0 || bmi >= (int)g_pack.mesh.size()) continue;
            for (int book = 0; book < 4; book++) {
                const int n = texbook_slots(type.c_str(), book);
                if (n <= 0) continue;
                char code[24];
                snprintf(code, sizeof code, "%s%c0", type.c_str(), "TUVW"[book]);
                std::map<std::string, PackType>::iterator vi = g_pack.type.find(code);
                if (vi == g_pack.type.end()) continue;
                const int vmi = vi->second.mesh;
                if (vmi < 0 || vmi >= (int)g_pack.mesh.size()) continue;
                const PackMesh& bm = g_pack.mesh[bmi];
                const PackMesh& vm = g_pack.mesh[vmi];
                int onbase = 0;
                for (size_t i = 0; i < vm.tris.size(); i++) {
                    bool hit = false;
                    for (size_t j = 0; j < bm.tris.size() && !hit; j++) {
                        bool same = true;
                        for (int k = 0; k < 3 && same; k++) {
                            const PackVert& a = vm.tris[i].v[k];
                            const PackVert& b = bm.tris[j].v[k];
                            same = (a.x == b.x && a.y == b.y && a.z == b.z);
                        }
                        hit = same;
                    }
                    if (hit) onbase++;
                }
                printf("TEXBOOK|%s|book=%d|slots=%d|code=%s|mesh=%d|tris=%d|onbase=%d"
                       "|over=%d\n",
                       type.c_str(), book, n, code, vmi, (int)vm.tris.size(), onbase,
                       texbook_overdraws(bmi, vmi) ? 1 : 0);
            }
        }
    } else if (!strcmp(cmd, "pipdump")) {
        /* Every pip row the frame WOULD draw, off the same collector the draw pass uses,
           so a script cannot be told about a strip that was never emitted. */
        const std::vector<PipRow> rows = collect_pip_rows();
        printf("PIPDUMP|rows=%d|on=%d\n", (int)rows.size(), g_pipOn ? 1 : 0);
        for (size_t i = 0; i < rows.size(); i++) {
            const PipRow& r = rows[i];
            const SimObject& o = g_objects[r.idx];
            printf("PIPROW|%s|id=%d|pips=%d/%d|x=%.4f..%.4f|y=%.4f..%.4f..%.4f|z=%.4f"
                   "|zoff=%.4f\n",
                   o.type, o.id, r.count, r.max, r.x0, r.x1, r.yBot, r.yFill, r.yTop, r.z,
                   overlay_zoff(o));
        }
    } else if (!strcmp(cmd, "cancel")) {
        /* The right button's ladder, in the same order the SDL handler runs it: an armed
           special is the thing being cancelled if there is one, otherwise this is the
           deselect. Kept in step deliberately -- the first cut of this verb called
           ui_cancel() alone, so a script could never disarm a superweapon the way a hand
           does, and the gate for it would have been measuring nothing. */
        if (sb_super_armed()) sb_super_disarm("cancel verb");
        else                  ui_cancel();
    } else if (!strcmp(cmd, "rbutton")) {
        /* The REAL right-button ladder, the one the mouse drives. `rclick` is a legacy
           name that calls ui_order_at instead, so it cannot test the cancel ladder or the
           rally rung above it. */
        /* rbutton COL ROW m -- the Modern scheme's right click instead (ui_right_modern).
           rbutton cell CX CY [m] -- the same, on that cell's centre at terrain height.
           rbutton obj TYPE N [m] -- on the centre of that object's own silhouette, the way
           lclickobj aims. */
        float c, r;
        char how[8] = {0}, otype[32] = {0};
        int ccx, ccy, onth = 0;
        bool got = false;
        if (sscanf(arg, "obj %31s %d %7s", otype, &onth, how) >= 2) {
            const int oi = find_object(otype, onth);
            if (oi >= 0 && visible(g_objects[oi])) {
                poly_centre(object_screen_poly(g_objects[oi], fbw, fbh, false), &c, &r);
                got = true;
            } else { printf("RBUTTON|%s|MISSING or not drawn\n", objlab(otype, onth)); g_scriptFails++; }
        } else if (sscanf(arg, "cell %d %d %7s", &ccx, &ccy, how) >= 2) {
            world_to_screen((float)ccx + 0.5f, terrain_y((float)ccx + 0.5f, (float)ccy + 0.5f),
                            (float)ccy + 0.5f, fbw, fbh, &c, &r);
            got = true;
        } else got = sscanf(arg, "%f %f %7s", &c, &r, how) >= 2;
        if (got) {
            bool lp = false, bd = false;
            if (strchr(how, 'm')) ui_right_modern(c, r, fbw, fbh, &lp, &bd, KMOD_NONE);
            else                  ui_right_press(c, r, fbw, fbh, &lp, &bd);
        } else { printf("SCRIPT|rbutton wants COL ROW [m]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "rdown") || !strcmp(cmd, "rmove") ||
               !strcmp(cmd, "rup")) {
        /* THE RIGHT BUTTON AS A PRESS, A MOVE AND A RELEASE, which is the only way a
           script can reach the drag-or-click decision at all: `rbutton` above calls the
           cancel ladder directly and so can never see it. Three verbs rather than one,
           because the decision is made BETWEEN the press and the release and a gate has
           to be able to put a measured amount of travel there. `rup` takes no argument:
           the click is delivered at the point the button went down.
           THE REAL BAND, not a throwaway: g_bandOn is what the `band` verb raises and
           what the mouse hands the ladder, so a script can put a marquee in flight and
           watch a right press abandon it. There is no script-side left press to offer --
           lpress is a local of the SDL loop and nothing outside it can latch one -- so
           that pointer is null, which the ladder and the press both already allow. */
        /* `rdown C R mg`: m latches the Modern scheme's order on the release, g makes the
           right button the map drag button for this press, as the SDL handler would. */
        float c = 0.0f, r = 0.0f;
        char how[8] = {0};
        int ccx, ccy;
        if (cmd[1] == 'u') {
            ui_rbtn_up(fbw, fbh, NULL, &g_bandOn);
            clamp_camera(fbw, fbh);
            print_cam("rup");
        } else if (cmd[1] == 'd' && sscanf(arg, "cell %d %d %7s", &ccx, &ccy, how) >= 2) {
            /* rdown cell CX CY [mg]: pressed on that cell's centre at terrain height */
            world_to_screen((float)ccx + 0.5f, terrain_y((float)ccx + 0.5f, (float)ccy + 0.5f),
                            (float)ccy + 0.5f, fbw, fbh, &c, &r);
            ui_rbtn_down(c, r, fbw, fbh, NULL, &g_bandOn, strchr(how, 'm') != NULL,
                         strchr(how, 'g') != NULL);
            clamp_camera(fbw, fbh);
            print_cam(cmd);
        } else if (sscanf(arg, "%f %f %7s", &c, &r, how) >= 2) {
            if (cmd[1] == 'd') ui_rbtn_down(c, r, fbw, fbh, NULL, &g_bandOn,
                                            strchr(how, 'm') != NULL, strchr(how, 'g') != NULL);
            else               ui_rbtn_move(c, r, fbw, fbh);
            clamp_camera(fbw, fbh);
            print_cam(cmd);
        } else { printf("SCRIPT|%s wants COL ROW\n", cmd); g_scriptFails++; }
    } else if (!strcmp(cmd, "rpush")) {
        /* rpush N -- run the right button's push for N frames at 1/60 s from the pointer
           the last rmove left. It exists for the same reason `edge` takes a frame count:
           the push is spent per FRAME and a script has no frames. It calls the SAME
           function the live loop calls, on the same shape of dt. */
        int frames = atoi(arg);
        int i, moved = 0;
        if (frames <= 0) frames = 30;
        for (i = 0; i < frames; i++)
            if (rpush_step(g_rbPushC, g_rbPushR, fbw, fbh, 1.0f / 60.0f)) moved++;
        clamp_camera(fbw, fbh);
        printf("RPUSH|frames=%d|at=%.0f,%.0f|armed=%d|moved=%d|dead=%d,%d|speed=%.0f\n",
               frames, g_rbPushC, g_rbPushR, g_rbPush ? 1 : 0, moved,
               (int)((float)fbw * PUSH_DEAD), (int)((float)fbh * PUSH_DEAD), PUSH_SPEED);
        print_cam("rpush");
    } else if (!strcmp(cmd, "mdown") || !strcmp(cmd, "mmove") ||
               !strcmp(cmd, "mup")) {
        /* THE MIDDLE BUTTON'S PRESS, MOVE AND RELEASE. `drag` above is a one shot that
           calls pan_drag directly and never touches the owner, so without these there is
           no way to script two buttons held at once, and the rule that the first button
           to start a drag keeps it would be a claim with nothing behind it. */
        float c = 0.0f, r = 0.0f;
        if (cmd[1] == 'u') {
            cam_drag_end(SDL_BUTTON_MIDDLE);
            print_cam("mup");
        } else if (sscanf(arg, "%f %f", &c, &r) == 2) {
            if (cmd[1] == 'd')      cam_drag_begin(SDL_BUTTON_MIDDLE, c, r);
            else if (g_camDrag && g_camDragBtn == SDL_BUTTON_MIDDLE)
                                    cam_drag_to(c, r, fbw, fbh);
            clamp_camera(fbw, fbh);
            print_cam(cmd);
        } else { printf("SCRIPT|%s wants COL ROW\n", cmd); g_scriptFails++; }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_07_rclick(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "rclick")) {
        float c, r;
        char mods[8] = {0};
        const int got = sscanf(arg, "%f %f %7s", &c, &r, mods);
        if (got >= 2) {
            if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
            ui_order_at(c, r, fbw, fbh,
                           strchr(mods, 'c') != NULL, strchr(mods, 'a') != NULL);
        } else { printf("SCRIPT|rclick wants COL ROW [ca]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "order")) {
        /* right click aimed at a CELL rather than a pixel: the script says where on the
           map it wants the unit, and the renderer's own projection finds the pixel. */
        int cx, cy;
        char mods[8] = {0};
        if (sscanf(arg, "%d %d %7s", &cx, &cy, mods) >= 2) {
            float c, r;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &c, &r);
            if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
            printf("ORDERCELL|cell=%d,%d|screen=%.1f,%.1f\n", cx, cy, c, r);
            /* A cell that does not project onto the glass cannot be right-clicked by a
               player, and ordering one anyway is how gate_gunboat came to issue its move
               from pixel (-14802, 6952) and quietly reach cell 33,29 instead of the 30,30
               it asked for. */
            if (!aim_on_screen("ORDERCELL", "cell", c, r, fbw, fbh)) {}
            else ui_order_at(c, r, fbw, fbh,
                           strchr(mods, 'c') != NULL, strchr(mods, 'a') != NULL);
            /* THE CELL THE SCRIPT ASKED FOR MUST BE THE CELL THE ENGINE GOT, and until
               now nothing joined the two. These verbs projected the cell at world height
               ZERO while ui_order_at unprojects against the real heightfield, so on
               any cell with relief the order landed somewhere else: measured over
               SCG01EB's rect, 162 of 182 orders reached a different cell, worst error 3
               cells, and 17 drifted outside the tactical rectangle and were rejected.
               The script printed the cell it wanted on one line and the cell it hit on
               another, and no assertion compared them. Both halves are fixed: the
               projection uses terrain_y above, and the mismatch is now a failure. */
            {
                int gx = -1, gy = -1;
                if (screen_to_cell(c, r, fbw, fbh, &gx, &gy) && (gx != cx || gy != cy)) {
                    printf("ORDERCELL|MISMATCH|wanted=%d,%d|reached=%d,%d\n",
                           cx, cy, gx, gy);
                    g_scriptFails++;
                }
            }
        } else { printf("SCRIPT|order wants CELLX CELLY [ca]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "orderobj")) {
        /* right click on a named object, e.g. the enemy jeep */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("ORDEROBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly s = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(s, &c, &r);
                if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
                printf("ORDEROBJ|%s|aim=%.1f,%.1f|cell=%d,%d\n", objlab(type, nth), c, r,
                       g_objects[oi].cx, g_objects[oi].cy);
                if (aim_on_screen("ORDEROBJ", objlab(type, nth), c, r, fbw, fbh))
    ui_order_at(c, r, fbw, fbh, false, false);
            }
        }
    } else if (!strcmp(cmd, "band") || !strcmp(cmd, "shiftband")) {
        float c0, r0, c1, r1;
        if (sscanf(arg, "%f %f %f %f", &c0, &r0, &c1, &r1) == 4) {
            /* An instant press and release. g_bandOn stays up afterwards only so a shot
               shows the walls; it is not a held band (g_bandHeld), so nothing else
               treats it as one. */
            g_bandOn = true;
            g_bandHeld = false;
            band_anchor(c0, r0, fbw, fbh);
            g_bandC1 = c1; g_bandR1 = r1;
            band_clamp_pointer(&g_bandC1, &g_bandR1, fbw, fbh);
            ui_band_select(g_bandC0, g_bandR0, c1, r1, fbw, fbh, cmd[0] == 's');
        } else { printf("SCRIPT|band wants C0 R0 C1 R1\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "engineband")) {
        /* engineband CX0 CY0 CX1 CY1 [s] -- THE ENGINE'S OWN BAND, for a gate to compare
           against: INPUT_REQUEST_MOUSE_AREA runs DisplayClass::Select_These over the cells
           from CX0,CY0 to CX1,CY1 (centres), exactly as the 1995 and 1996 mouse did. The
           renderer never selects this way (see ui_band_select); this is the reference
           for which unit a band lets speak. `s` adds to the selection. */
        int x0, y0, x1, y1, px0, py0, px1, py1;
        char how[4] = {0};
        if (sscanf(arg, "%d %d %d %d %3s", &x0, &y0, &x1, &y1, how) < 4) {
            printf("SCRIPT|engineband wants CX0 CY0 CX1 CY1 [s]\n"); g_scriptFails++;
        } else if (!BrainInput) {
            printf("ENGINEBAND|NO INPUT EXPORT\n"); g_scriptFails++;
        } else if (!engine_pixels_for_cell(x0, y0, &px0, &py0)
                   || !engine_pixels_for_cell(x1, y1, &px1, &py1)) {
            printf("ENGINEBAND|%d,%d..%d,%d|REJECTED by the engine view\n", x0, y0, x1, y1);
            g_scriptFails++;
        } else {
            const long before = g_sfxAsked;
            BrainInput(how[0] == 's' ? INPUT_REQUEST_MOUSE_AREA_ADDITIVE : INPUT_REQUEST_MOUSE_AREA,
                       0, 0, px0, py0, px1, py1);
            sync_selection_from_brain();
            printf("ENGINEBAND|%d,%d..%d,%d|pixels=%d,%d..%d,%d|selection=%d|voices=%ld\n",
                   x0, y0, x1, y1, px0, py0, px1, py1, g_selCount, g_sfxAsked - before);
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "bandhold")) {
        /* bandhold C0 R0 C1 R1 -- THE LEFT BUTTON HELD: down at C0 R0, dragged to C1 R1,
           and NOT let go, so a script can move the camera under a live band (edge,
           edgeat, pan, zoom, cammode) and then let go with bandrelease. The SDL loop's own
           pieces, in its order: band_anchor at the press, the clamped pointer corner and
           band_track on the motion. */
        float c0, r0, c1, r1;
        if (sscanf(arg, "%f %f %f %f", &c0, &r0, &c1, &r1) == 4) {
            g_bandOn = true;
            g_bandHeld = true;
            band_anchor(c0, r0, fbw, fbh);
            g_bandC1 = c1; g_bandR1 = r1;
            band_clamp_pointer(&g_bandC1, &g_bandR1, fbw, fbh);
            band_track(fbw, fbh);
            printf("BANDHOLD|press=%.0f,%.0f|anchored=%d|anchor=%.3f,%.3f|pointer=%.0f,%.0f\n",
                   c0, r0, g_bandAnchored ? 1 : 0, g_bandWX0, g_bandWZ0, g_bandC1, g_bandR1);
        } else { printf("SCRIPT|bandhold wants C0 R0 C1 R1\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "bandmove")) {
        /* bandmove C R -- the held band's pointer moves to C R (held inside the view). */
        float c, r;
        if (!band_held()) { printf("SCRIPT|bandmove wants a bandhold first\n"); g_scriptFails++; }
        else if (sscanf(arg, "%f %f", &c, &r) == 2) {
            g_bandC1 = c; g_bandR1 = r;
            band_clamp_pointer(&g_bandC1, &g_bandR1, fbw, fbh);
            band_track(fbw, fbh);
            printf("BANDMOVE|pointer=%.0f,%.0f|press=%.1f,%.1f\n",
                   g_bandC1, g_bandR1, g_bandC0, g_bandR0);
        } else { printf("SCRIPT|bandmove wants COL ROW\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "bandrelease")) {
        /* bandrelease [s] -- let the held band go through the SDL loop's own release,
           ui_lbtn_release, from where the pressed ground stands now. `s` holds SHIFT. */
        if (!band_held()) { printf("SCRIPT|bandrelease wants a bandhold first\n"); g_scriptFails++; }
        else {
            band_track(fbw, fbh);
            printf("BANDRELEASE|press=%.1f,%.1f|pointer=%.0f,%.0f\n",
                   g_bandC0, g_bandR0, g_bandC1, g_bandR1);
            ui_lbtn_release(g_bandC0, g_bandR0, g_bandC1, g_bandR1, fbw, fbh, true, false,
                            (SDL_Keymod)(strchr(arg, 's') ? KMOD_SHIFT : KMOD_NONE));
            g_bandOn = false;
            g_bandHeld = false;
        }
    } else if (!strcmp(cmd, "bandrt")) {
        /* bandrt -- the band's four corners, as tested (screen) and as drawn (ground,
           projected back), and the worst disagreement in pixels. */
        if (!g_bandOn) { printf("BANDROUNDTRIP|none\n"); }
        else {
            band_track(fbw, fbh);
            float wx[4], wz[4];
            const bool ok = g_bandWorld && band_world_corners(fbw, fbh, wx, wz);
            printf("BANDROUNDTRIP|err=%.2f|held=%d|world=%d|screen=%.1f,%.1f..%.1f,%.1f",
                   band_roundtrip_error(fbw, fbh), g_bandHeld ? 1 : 0, ok ? 1 : 0,
                   g_bandC0, g_bandR0, g_bandC1, g_bandR1);
            if (ok)
                for (int i = 0; i < 4; i++) printf("|g%d=%.3f,%.3f", i, wx[i], wz[i]);
            printf("\n");
        }
    } else if (!strcmp(cmd, "bandobj")) {
        /* bandobj SPEC N PAD [s] -- a band PAD pixels each way round the centre of a named
           object's silhouette (SPEC as lclickobj takes it, TYPE, TYPE:House or TYPE#id),
           `s` for SHIFT. The same box in every graphics mode and at every camera, where a
           pixel rectangle would be aimed at whatever the projection put there. */
        char type[32] = {0}, mods[8] = {0};
        int nth = 0;
        float pad = 0.0f;
        if (sscanf(arg, "%31s %d %f %7s", type, &nth, &pad, mods) >= 3 && pad > 0.0f) {
            const int oi = find_object(type, nth);
            const ScreenPoly sp = oi >= 0 ? object_screen_poly(g_objects[oi], fbw, fbh, false)
                                          : ScreenPoly();
            if (oi < 0 || !visible(g_objects[oi]) || !sp.ok) {
                printf("BANDOBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                float c, r;
                poly_centre(sp, &c, &r);
                const float c0 = c - pad, r0 = r - pad, c1 = c + pad, r1 = r + pad;
                printf("BANDOBJ|%s|centre=%.1f,%.1f|pad=%.0f\n", objlab(type, nth), c, r, pad);
                g_bandOn = true;
                g_bandHeld = false;
                band_anchor(c0, r0, fbw, fbh);
                g_bandC1 = c1; g_bandR1 = r1;
                band_clamp_pointer(&g_bandC1, &g_bandR1, fbw, fbh);
                ui_band_select(g_bandC0, g_bandR0, c1, r1, fbw, fbh, strchr(mods, 's') != NULL);
            }
        } else { printf("SCRIPT|bandobj wants SPEC N PAD [s]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "bandoff")) {
        g_bandOn = false;
        g_bandHeld = false;
    } else if (!strcmp(cmd, "lgesture")) {
        /* lgesture C0 R0 C1 R1 [s] -- THE LEFT BUTTON AS A HAND USES IT: down at C0 R0, a
           straight move, up at C1 R1. `band` above forces a band whatever the distance;
           this asks the SDL loop's own question, lband_travelled, and hands the release
           to the SDL loop's own ui_lbtn_release, so a press that drifts short of the
           threshold is proved to stay an order. `s` holds SHIFT.
           lgesture cell CX CY DC DR [s] -- the same, pressed on that cell's centre (the
           `actcell` projection, at terrain height) and let go DC DR pixels away, so a
           gate names the ground it presses on rather than a pixel that moves with the
           camera. */
        float c0 = 0.0f, r0 = 0.0f, c1 = 0.0f, r1 = 0.0f, dc = 0.0f, dr = 0.0f;
        int cx = 0, cy = 0;
        char mods[8] = {0};
        bool got = false;
        if (sscanf(arg, "cell %d %d %f %f %7s", &cx, &cy, &dc, &dr, mods) >= 4) {
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &c0, &r0);
            c1 = c0 + dc; r1 = r0 + dr;
            got = true;
        } else {
            got = sscanf(arg, "%f %f %f %f %7s", &c0, &r0, &c1, &r1, mods) >= 4;
        }
        if (got) {
            const bool band = lband_travelled(c0, r0, c1, r1, fbh);
            printf("LGESTURE|from=%.0f,%.0f|to=%.0f,%.0f|thresh=%d|band=%d\n",
                   c0, r0, c1, r1, lband_px(fbh), band ? 1 : 0);
            /* the press corner a band starts from, held in the view as the live press is */
            if (band) band_clamp_pointer(&c0, &r0, fbw, fbh);
            /* m: the release as the Modern mouse scheme reads it */
            ui_lbtn_release(c0, r0, c1, r1, fbw, fbh, band, false,
                            (SDL_Keymod)(strchr(mods, 's') ? KMOD_SHIFT : KMOD_NONE),
                            strchr(mods, 'm') != NULL);
        } else {
            printf("SCRIPT|lgesture wants C0 R0 C1 R1 [s] or cell CX CY DC DR [s]\n");
            g_scriptFails++;
        }
    } else if (!strcmp(cmd, "stop")) {
        ui_stop();
    } else if (!strcmp(cmd, "amove")) {
        /* Exactly what the A key does -- am_toggle is the function case SDLK_a calls -- so
           a green run here is evidence about the keyboard and not about a parallel copy. */
        am_toggle();
    } else if (!strcmp(cmd, "actcell")) {
        /* The WHOLE left button aimed at a CELL rather than a pixel: `actclick` in the form
           `order` already has. A queued order is given in map terms and a pixel pair moves
           with the camera, so a gate written in pixels stops testing what it was named
           after. Same projection at real terrain height and the same wanted-versus-reached
           check the `order` verb carries, for the same measured reason. */
        int cx, cy;
        char mods[8] = {0};
        if (sscanf(arg, "%d %d %7s", &cx, &cy, mods) >= 2) {
            float c, r;
            world_to_screen((float)cx + 0.5f,
                            terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                            (float)cy + 0.5f, fbw, fbh, &c, &r);
            if (g_markClicks) { g_marks.push_back(c); g_marks.push_back(r); }
            printf("ACTCELL|cell=%d,%d|screen=%.1f,%.1f|mods=%s\n",
                   cx, cy, c, r, mods[0] ? mods : "-");
            if (aim_on_screen("ACTCELL", "cell", c, r, fbw, fbh)) {
                ui_click_action(c, r, fbw, fbh,
                                strchr(mods, 's') != NULL,
                                strchr(mods, 'c') != NULL,
                                strchr(mods, 'a') != NULL);
                int gx = -1, gy = -1;
                if (screen_to_cell(c, r, fbw, fbh, &gx, &gy) && (gx != cx || gy != cy)) {
                    printf("ACTCELL|MISMATCH|wanted=%d,%d|reached=%d,%d\n", cx, cy, gx, gy);
                    g_scriptFails++;
                }
            }
        } else { printf("SCRIPT|actcell wants CELLX CELLY [sca]\n"); g_scriptFails++; }
    } else { script_verb_mine_ = false; }
    return true;
}

SCRIPT_VERB_NOINLINE bool script_verbs_08_orderqdump(SCRIPT_VERB_PARAMS)
{
    if (!strcmp(cmd, "orderqdump")) {
        /* NOT "queuedump". The SIDEBAR build queue owned that name first, and its
           dispatcher is consulted BEFORE this chain and returns true for it, so every
           queuedump in a script printed SBQUEUEDUMP and this arm never ran at all. */
        amq_dump();
    } else if (!strcmp(cmd, "guard")) {
        ui_guard();
    } else if (!strcmp(cmd, "scatter")) {
        ui_scatter();
    } else if (!strcmp(cmd, "padframe")) {
        pad_frame_script(arg, fbw, fbh);
    } else if (!strcmp(cmd, "padwheel")) {
        pad_script(arg, fbw, fbh);
    } else if (!strcmp(cmd, "base")) {
        ui_base_jump(fbw, fbh);
    } else if (!strcmp(cmd, "rebuild")) {
        ui_rebuild_last();
    } else if (!strcmp(cmd, "dbltapobj")) {
        /* dbltapobj TYPE [N] -- the gesture a second left click makes, aimed at that
           object's own drawn centre. The object form and not raw pixels, for the reason
           lclickobj exists: a pixel pair moves with the camera and stops testing what it
           was named after. A DECLINE is a script failure here: the verb is only ever
           pointed at something the gesture is supposed to accept. */
        char type[32] = {0};
        int nth = 0;
        if (sscanf(arg, "%31s %d", type, &nth) >= 1) {
            const int oi = find_object(type, nth);
            if (oi < 0 || !visible(g_objects[oi])) {
                printf("DBLTAPOBJ|%s|MISSING or not drawn\n", objlab(type, nth));
                g_scriptFails++;
            } else {
                const ScreenPoly s = object_screen_poly(g_objects[oi], fbw, fbh, false);
                float c, r;
                poly_centre(s, &c, &r);
                /* THE WHOLE GESTURE, not half of it, because the live loop's second
                   half is now reachable. A decline used to mean one thing -- not the
                   player's own mobile unit -- and was counted as a failure. It has a
                   second meaning since the tap learned to stand aside for a deploy, and
                   in the live loop a decline FALLS THROUGH to the ordinary click. A verb
                   that stopped at the decline could not test the thing the gesture now
                   does, and would have called the correct behaviour a failure. */
                if (aim_on_screen("DBLTAPOBJ", objlab(type, nth), c, r, fbw, fbh)) {
                    if (!ui_select_same_type(c, r, fbw, fbh, false)) {
                        printf("DBLTAPOBJ|%s|DECLINED, falling through to the click\n",
                               objlab(type, nth));
                        ui_click_action(c, r, fbw, fbh, false, false, false);
                    }
                }
            }
        } else { printf("SCRIPT|dbltapobj wants TYPE [N]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "group")) {
        /* group KEY [ACTION] -- KEY is the digit as printed on the keyboard, 1..9 then 0,
           so the script reads the way the binding does. ACTION is Handle_Team's own number:
           0 recall (default), 1 additive SELECT (adds the group to what is already held,
           it does not put the held units into the group), 2 assign, 3 recall and centre. */
        int key = -1, act = 0;
        if (sscanf(arg, "%d %d", &key, &act) >= 1) {
            const int slot = (key == 0) ? 9 : key - 1;
            ui_group(slot, act, fbw, fbh);
        } else {
            printf("GROUP|BAD ARGS|%s\n", arg ? arg : "");
            fflush(stdout);
        }
    } else if (!strcmp(cmd, "groupkey")) {
        /* groupkey KEY MS [modern] -- a bare press of a control group's number key at MS
           milliseconds on a clock of the script's own, through ui_group_key, the function
           the SDL handler's number row calls. With `modern` the press is read the way the
           Modern mouse scheme reads it, so two presses of one key MS apart within
           GROUP_DOUBLE_MS centre the camera; without it they never do. `modern repeat`
           is the keyboard's own repeat of a held key, which is never a second tap. */
        int key = -1; unsigned ms = 0; char sch[16] = {0}, rep[16] = {0};
        if (arg && sscanf(arg, "%d %u %15s %15s", &key, &ms, sch, rep) >= 2 && key >= 0 && key <= 9) {
            ui_group_key(key == 0 ? 9 : key - 1, 0, !strcmp(sch, "modern"), (Uint32)ms, fbw, fbh,
                         !strcmp(rep, "repeat"));
            print_cam("groupkey");
        } else { printf("SCRIPT|groupkey wants KEY MS [modern [repeat]]\n"); g_scriptFails++; }
    } else if (!strcmp(cmd, "keypress")) {
        /* keypress [shift|ctrl|alt|repeat] NAME -- one key press, by SDL's own key name (S,
           Home, F9, Space), through kb_key, the function the SDL key handler calls first, so a
           gate presses the player's binding and not a copy of it. KEYPRESS|unanswered says
           the key is not a command and would have gone on to the fixed keys. `repeat` hands
           it over as the keyboard's own repeat of a held key. */
        const char* rest = arg ? arg : "";
        Uint16 mod = KMOD_NONE;
        bool rep = false;
        for (;;) {
            if (!strncmp(rest, "repeat ", 7)) { rep = true; rest += 7; }
            else if (!strncmp(rest, "shift ", 6)) { mod |= KMOD_LSHIFT; rest += 6; }
            else if (!strncmp(rest, "ctrl ", 5)) { mod |= KMOD_LCTRL; rest += 5; }
            else if (!strncmp(rest, "alt ", 4)) { mod |= KMOD_LALT; rest += 4; }
            else break;
        }
        const SDL_Keycode k = SDL_GetKeyFromName(rest);
        if (k == SDLK_UNKNOWN) { printf("SCRIPT|keypress|SDL knows no key named '%s'\n", rest); g_scriptFails++; }
        else if (!kb_key(k, mod, rep, fbw, fbh, false)) printf("KEYPRESS|unanswered|%s\n", rest);
        fflush(stdout);
    } else if (!strcmp(cmd, "keybind")) {
        /* keybind COMMAND NAME -- what the Key Bindings page does when a box is given a key
           (kb_assign: refused when reserved, swapped when taken). COMMAND is the settings
           file's name for it (stop, scatter, view1 ...). */
        char c[32] = {0};
        int n = 0;
        if (arg && sscanf(arg, "%31s %n", c, &n) >= 1 && n > 0) {
            int k;
            char msg[160] = "";
            for (k = 0; k < FXK_COUNT; k++) if (!strcmp(c, FX_KEYS[k].key)) break;
            const SDL_Keycode code = SDL_GetKeyFromName(arg + n);
            const int done = kb_assign(k, (int)code, (int)SDL_GetScancodeFromKey(code), msg, sizeof msg);
            printf("KEYBIND|%s|%s\n", done ? "done" : "refused", msg);
        } else { printf("SCRIPT|keybind wants COMMAND KEYNAME\n"); g_scriptFails++; }
        fflush(stdout);
    } else if (!strcmp(cmd, "keyreset")) {
        kb_reset();
    } else if (!strcmp(cmd, "keys")) {
        /* keys -- the whole binding as the game holds it: every command's key and its
           default, then the mouse scheme and the drag button. */
        for (int k = 0; k < FXK_COUNT; k++) {
            char now[64], def[64];
            snprintf(now, sizeof now, "%s", SDL_GetKeyName((SDL_Keycode)g_fx.keybind[k]));
            snprintf(def, sizeof def, "%s", SDL_GetKeyName((SDL_Keycode)FX_KEYS[k].code));
            printf("KEYS|bind|cmd=%s|key=%s|default=%s\n", FX_KEYS[k].key, now, def);
        }
        printf("KEYS|mouse|scheme=%s|grab=%s\n", FX_MOUSE_NAME[fx_mouse_scheme(&g_fx)],
               FX_GRAB_NAME[fx_grab_button(&g_fx)]);
        fflush(stdout);
    } else if (!strcmp(cmd, "emkey")) {
        /* emkey NAME -- the key the Key Bindings page is waiting for, handed over the way
           the SDL handler hands it (em_keys_capture), after an emclick on a key box. */
        const SDL_Keycode k = SDL_GetKeyFromName(arg ? arg : "");
        if (!em_keys_capturing()) { printf("SCRIPT|emkey|no key box is waiting\n"); g_scriptFails++; }
        else {
            em_keys_capture((int)k, (int)SDL_GetScancodeFromKey(k));
            printf("OPTIONS|script|emkey|%s\n", arg ? arg : "");
        }
        fflush(stdout);
    } else if (!strcmp(cmd, "unitcard")) {
        /* The unit card's state and where its controls are; see unitcard_mod.h. */
        uc_script_report(fbw, fbh);
    } else if (!strcmp(cmd, "cardclick")) {
        /* cardclick tab N | mini N | main -- a press on one of the card's controls, at
           that control's own centre, through the same uc_click a hand reaches. */
        uc_script_click(arg, fbw, fbh);
    } else if (!strcmp(cmd, "superrecharge")) {
        /* GATE ONLY, and deliberately reachable from nothing else: no key, no menu, no
           command-line switch. It exists because no shipped scenario starts with the
           Ion Cannon or the Nuclear Strike charged, so the targeting path for those two
           could otherwise only be measured on the Air Strike. The brain's own debug
           entry point charges all three (dllinterface.cpp:6824-6828). */
        if (BrainDebug) {
            BrainDebug(DEBUG_REQUEST_SUPERWEAPON_RECHARGE, 0, "", 0, 0, false, false);
            printf("SUPERRECHARGE|all three specials forced to full charge\n");
        } else {
            printf("SCRIPT|no CNC_Handle_Debug_Request\n");
            g_scriptFails++;
        }
    } else if (!strcmp(cmd, "editplay")) {
        /* GATE ONLY, like remission. Drives the editor's own Play through the same
           function the interactive loop calls, so what is tested here is what Ctrl+P
           runs -- not a parallel copy of it that could drift.
             editplay play   save the map and start the mission on it
             editplay edit   come back to the editor */
        if (!g_scriptOpts) {
            printf("SCRIPT|editplay needs the script runner\n");
            g_scriptFails++;
        } else {
            const bool toPlay = !arg || !*arg || !strncmp(arg, "play", 4);
            if (toPlay) edit_request_play(); else edit_request_edit();
            if (!g_editPlayReq) {
                printf("EDITPLAY|refused|already %s\n", g_editOn ? "editing" : "playing");
                g_scriptFails++;
            } else if (edit_service_play(win, g_scriptOpts)) {
                printf("EDITPLAY|ok|edit=%d|objects=%d\n",
                       g_editOn ? 1 : 0, (int)g_objects.size());
            } else {
                printf("EDITPLAY|failed\n");
                g_scriptFails++;
            }
        }
    } else if (!strcmp(cmd, "editopen")) {
        /* GATE ONLY: editopen SCEN -- the OPEN button, exactly. It looks the scenario up
           in the browser's own list and hands edit_request_open both the name AND the
           folder that row was listed from, which is precisely what the button does.

           IT EXISTS BECAUSE NOTHING COULD REACH THAT BUTTON. edit_request_open had one
           caller, the SDL mouse handler, and eui_hit is only called from the event
           handler, so no script and no gate could open a map from the browser. --uitest
           is a hit-test harness that stubs the list and never boots anything. That is why
           a defect which made EVERY user map except two unopenable from Editor.app went
           unnoticed: the one path a player uses was the one path nothing tested.

           editopen SCEN now -- and boot it at once, the way newmap services its own
           reboot, so the next line runs on the opened map and not on the old one. Without
           "now" the open waits for the live loop, which a script never reaches between
           lines; that is what G193 relies on. The opened line says what the map was read
           as: the theater of the pack it booted on, its kind and its smoothing unlock. */
        char scen[64] = "", how[16] = "";
        sscanf(arg ? arg : "", "%63s %15s", scen, how);
        if (!g_scriptOpts) {
            printf("SCRIPT|editopen needs the script runner\n");
            g_scriptFails++;
        } else if (!g_editOn) {
            printf("EDITOPEN|refused|not editing\n");
            g_scriptFails++;
        } else {
            edit_build_maplist();
            int hit = -1;
            for (size_t i = 0; i < g_mapList.size() && hit < 0; i++)
                if (!strcasecmp(g_mapList[i].scen, scen)) hit = (int)i;
            if (hit < 0) {
                printf("EDITOPEN|no such map|%s\n", scen);
                g_scriptFails++;
            } else {
                printf("EDITOPEN|picked|%s|kind=%c|dir=%s\n", g_mapList[hit].scen,
                       g_mapList[hit].kind, g_mapList[hit].dir);
                edit_request_open(g_mapList[hit].scen, g_mapList[hit].dir);
                if (!strcmp(how, "now")) {
                    if (g_editOpenReq && edit_service_play(win, g_scriptOpts))
                        printf("EDITOPEN|opened|%s|theater=%s|kind=%s|unlock=%d\n",
                               g_editScen, g_pack.theater,
                               g_mapIsMulti ? "Multi" : "Single", g_elevSmoothUnlock ? 1 : 0);
                    else {
                        printf("EDITOPEN|failed|%s\n", scen);
                        g_scriptFails++;
                    }
                }
            }
        }
    } else if (!strcmp(cmd, "editmapstate")) {
        /* Read-only gate witness for Play/Trace/Open round trips. */
        printf("EDITOR-MAP|scene=%s|grid=%dx%d|origin=%d,%d|size=%dx%d|corners=%08x|objects=%zu|editing=%d\n",
               g_editScen, g_gridW, g_gridH, g_mapX, g_mapY, g_mapW, g_mapH,
               sbr_corner_hash(), g_objects.size(), g_editOn ? 1 : 0);
    } else if (!strcmp(cmd, "edittrace")) {
        /* GATE ONLY. Drives the editor's TRACE through the same function the button
           does, including both reboots, so the gate proves the round trip rather than
           the trace in isolation -- the trip is where the results were nearly lost.
             edittrace [minutes]  */
        if (!g_scriptOpts) {
            printf("SCRIPT|edittrace needs the script runner\n");
            g_scriptFails++;
        } else if (!g_editOn) {
            printf("EDITTRACE|refused|not editing\n");
            g_scriptFails++;
        } else {
            if (arg && *arg) g_editTraceMin = atoi(arg);
            edit_request_trace();
            if (edit_service_play(win, g_scriptOpts)) {
                printf("EDITTRACE|ok|edit=%d|minutes=%d|fired=%d|enhfired=%d\n",
                       g_editOn ? 1 : 0, g_editTraceMin, (int)g_traceFired.size(),
                       (int)g_traceEnhFired.size());
            } else {
                printf("EDITTRACE|failed\n");
                g_scriptFails++;
            }
        }
    } else { script_verb_mine_ = false; }
    return true;
}
