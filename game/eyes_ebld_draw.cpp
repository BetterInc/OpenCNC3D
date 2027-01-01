/* eyes_ebld_draw.cpp -- enhanced buildings: drawing.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void ebld_away_note(const SimObject& o, long long key, bool ahead, int* budget, int frame,
                           const std::vector<EfxBullet>& gone)
{
    if (o.kind == K_BUILDING && o.str <= 0) return;
    /* (the type's file, read ahead of the switch: buildings and trees alike, as the
       Enhanced tick asks for them) */
    const int m = ahead ? ebld_model_ahead(o.type) : ebld_model_of(o.type);
    if (o.kind != K_BUILDING || m < 0) return;
    std::map<long long, EbldBld>::iterator live = g_ebldBld.find(key);
    if (live != g_ebldBld.end() && ebld_away_same(live->second, o)) {
        const EbldBld& E = live->second;
        if (!E.fresh && !E.deathClaimed && !E.standDown
            && (E.stage == EB_HELD || E.stage == EB_DAMAGED)) {
            EbldBld& A = g_ebldAway[key];
            A = E;
            A.seen = true;
            A.physicsTicket = 0;
            A.awayTick = frame;
        }
        return;
    }
    std::map<long long, EbldBld>::iterator kept = g_ebldAway.find(key);
    if (kept != g_ebldAway.end()) {
        if (ebld_away_same(kept->second, o)) { kept->second.seen = true; return; }
        g_ebldAway.erase(kept);
    }
    if (!ahead || *budget <= 0 || o.str >= o.maxstr || g_ebld[m].nset < 2
        || (g_raModule && !ebld_ra_entry(o)) || live != g_ebldBld.end())
        return;
    /* the first-seen path, as Enhanced's own first tick runs it, into an entry that is
       moved out of the live map before anything steps, draws or emits it */
    (*budget)--;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    EbldBld* E = ebld_entry(o, true);
    if (!E) return;
    ebld_step_entry(o, E, m, frame, key, gone);
    if (!E->fresh && (E->stage == EB_HELD || E->stage == EB_DAMAGED)) {
        EbldBld& A = g_ebldAway[key];
        A = *E;
        A.seen = true;
        A.physicsTicket = 0;
        A.awayTick = frame;
        printf("EBLD|ahead|key=%lld|frame=%d|stage=%d|ms=%.1f\n", key, frame, A.stage,
               (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                   / (double)SDL_GetPerformanceFrequency());
    }
    g_ebldBld.erase(key);
}

EbldBld* ebld_away_restore(const SimObject& o, int m, long long key, int frame,
                                  const std::vector<EfxBullet>& gone)
{
    std::map<long long, EbldBld>::iterator kept = g_ebldAway.find(key);
    if (kept == g_ebldAway.end()) return NULL;
    const EbldBld A = kept->second;
    g_ebldAway.erase(kept);
    if (!ebld_away_same(A, o) || A.model != m || A.maxstr != o.maxstr || o.str <= 0
        || building_constructing(o) || construction_frac(o) < 1.0f
        || (eplc_holds(o) && eplc_selling(o)))
        return NULL;
    EbldBld& E = g_ebldBld[key];
    E = A;
    E.fresh = false;
    E.seen = false;
    const EbldModel& M = g_ebld[E.model];
    const EbldSet& S = M.set[EBS_CUT];
    int away = A.awayTick >= 0 ? frame - A.awayTick : EBLD_SETTLE_TICKS;
    /* HIT WHILE AWAY: the chips its new hits knocked off are off the side the fire is coming
       from now and lie where they fell, and below half it is broken, quietly, exactly as a
       first-seen building's are (ebld_step_entry), on top of what it had already lost. A
       repair needs nothing here: the ordinary tick undoes nothing and makes it whole at
       full strength. */
    bool hitAway = false;
    if (o.str < A.str && M.nset >= 2) {
        hitAway = true;
        const float step = M.param[EBP_CHIP_STEP] * (float)(o.maxstr > 0 ? o.maxstr : 1);
        int steps = (int)floorf((float)(o.maxstr - o.str) / step + 1e-4f);
        if (steps < 0) steps = 0;
        ebld_build_cut(g_ebld[E.model]);
        if (steps > E.applied) {
            if (E.stage == EB_INTACT) { E.stage = EB_HELD; E.heldTick = frame; }
            const char* how = "default";
            const int zone = ebld_hit_zone(E, o, 0, gone, &how);
            E.lastZone = zone;
            for (int s = E.applied; s < steps; s++) {
                if (E.stage != EB_DAMAGED) {
                    E.want[zone] += M.param[EBP_ZONE_ADD];
                    if (E.want[zone] > 1.0f) E.want[zone] = 1.0f;
                }
                ebld_launch_chip(E, M, zone, frame, s, (unsigned)key);
            }
            if (E.stage != EB_DAMAGED)
                for (int z = 0; z < 8; z++) E.cur[z] = E.curPrev[z] = E.want[z];
            E.applied = steps;
        }
        E.str = o.str;
        if (cart_is_damaged(o) && E.stage != EB_DAMAGED) ebld_enter_damaged(E, M, frame, key, 1);
        away = EBLD_SETTLE_TICKS;
    }
    if (away > EBLD_SETTLE_TICKS) away = EBLD_SETTLE_TICKS;
    int ran = 0;
    if (away > 0) {
        EbldGround G;
        ebld_ground_of(E, M, G);
        /* (the tick each run-on step stands for: the ticks it was away, or, for chips its
           new hits knocked off just now, the ticks after this one, so a piece that went into
           the sea in the past is never asked about a tick before it went in) */
        const int base = hitAway ? frame : frame - away;
        g_ebldAwayRun = true;
        for (; ran < away; ran++) {
            bool moving = false;
            for (size_t i = 0; i < E.cut.size() && i < S.piece.size() && !moving; i++) {
                const EbldBody& B = E.cut[i];
                if (!B.live || B.asleep || B.pinned) continue;
                /* (a piece in the sea is still on its way down until it has sunk) */
                moving = B.wet ? !B.sunk
                       : B.v[0] * B.v[0] + B.v[1] * B.v[1] + B.v[2] * B.v[2]
                             >= EBLD_AWAY_TRAVEL * EBLD_AWAY_TRAVEL;
            }
            if (!moving) break;
            /* as the live tick does it (ebld_step): a piece in the sea sinks, a piece that
               has just come down on the water goes in */
            for (size_t i = 0; i < E.cut.size() && i < S.piece.size(); i++) {
                EbldBody& B = E.cut[i];
                if (!B.live || B.asleep) continue;
                if (B.wet) {
                    ebld_body_sea_tick(E, M, B, S.piece[i], base + ran, key, (int)i);
                    continue;
                }
                ebld_body_tick(B, S.piece[i], &M.px[i], G);
                ebld_body_sea_in(E, M, B, S.piece[i], G, base + ran, key, (int)i);
            }
        }
        g_ebldAwayRun = false;
        for (size_t i = 0; i < E.cut.size(); i++) {
            EbldBody& B = E.cut[i];
            for (int c = 0; c < 3; c++) B.pp[c] = B.p[c];
            for (int c = 0; c < 4; c++) B.pq[c] = B.q[c];
        }
    }
    E.awayTick = -1;
    printf("EBLD|restored|key=%lld|frame=%d|stage=%d|away=%d|ran=%d\n", key, frame, E.stage,
           A.awayTick >= 0 ? frame - A.awayTick : -1, ran);
    return &E;
}

void ebld_step(int frame)
{
    /* (under Red Alert the civilian buildings and trees reused from OpenCNC3D, the
       structures with their stages, idle emitters or driven clips, ebld_ra_entry, and the
       walls its engine's map put in g_walls; and, ahead of a switch to Enhanced, the types
       on the map read before a single model is) */
    if (g_ebld.empty() && !enh_ahead_on()) return;
    if (frame == g_ebldLastTick) return;
    const Uint64 traceStart = perf_trace_frame_active() ? SDL_GetPerformanceCounter() : 0;
    if (frame < g_ebldLastTick) {
        for(const auto& item:g_ebldBld)destruction_budget_end(item.second.physicsTicket);
        g_ebldBld.clear();
        g_ebldAway.clear();
        g_ebldAheadAsked.clear();
    }
    g_ebldLastTick = frame;
    for (std::map<long long, EbldBld>::iterator it = g_ebldBld.begin(); it != g_ebldBld.end(); ++it)
        it->second.seen = false;
    g_ebldLights.clear();
    const bool rule = ebld_rule_now();
    const bool ahead = !rule && enh_ahead_on();
    int aheadBudget = 1;                       /* first-seen states worked out per tick */
    for (std::map<long long, EbldBld>::iterator it = g_ebldAway.begin(); it != g_ebldAway.end(); ++it)
        it->second.seen = false;
    /* the bullets that vanished between the last dump and this one: same id AND name */
    std::vector<EfxBullet> gone;
    for (size_t i = 0; i < g_ebldBulletsPrev.size(); i++) {
        const EfxBullet& b = g_ebldBulletsPrev[i];
        bool still = false;
        for (size_t j = 0; j < g_efxBullets.size() && !still; j++)
            if (g_efxBullets[j].id == b.id && !strcmp(g_efxBullets[j].name, b.name)) still = true;
        if (!still) gone.push_back(b);
    }

    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        /* (a terrain object with a remaster, version 6: its idle loop's emitters only) */
        if ((o.kind != K_BUILDING && o.kind != K_TERRAIN) || o.id < 0 || o.limbo) continue;
        if (!rule) ebld_away_note(o, (long long)smooth_key(o), ahead, &aheadBudget, frame, gone);
        if (g_raModule && !ebld_ra_entry(o)) continue;
        if (o.kind == K_TERRAIN) {
            const int tm = ebld_model_of(o.type);
            if (tm < 0 || g_ebld[tm].nset != 1) continue;
        }
        const long long key = (long long)smooth_key(o);
        EbldBld* E = ebld_entry(o, false);
        if (E && E->stage == EB_WRECKED) { E->seen = true; E->str = o.str; continue; }
        if (E && E->deathClaimed) {
            E->seen = true;
            E->str = o.str;
            ebld_enter_wrecked(*E, g_ebld[E->model], frame, key);
            continue;
        }
        const int m = ebld_model_of(o.type);
        if (!rule || m < 0 || (o.kind == K_BUILDING && o.str <= 0)) {
            /* switched off, not ours, or dead without being claimed (the old shatter
               has it): the cartridge draws it */
            if (E) g_ebldBld.erase(key);
            continue;
        }
        if (!E && o.kind == K_BUILDING) E = ebld_away_restore(o, m, key, frame, gone);
        if (!E) E = ebld_entry(o, true);
        if (!E) continue;
        ebld_step_entry(o, E, m, frame, key, gone);
    }
    /* (a kept state whose building is gone, or no longer the remasters', is let go) */
    for (std::map<long long, EbldBld>::iterator it = g_ebldAway.begin(); it != g_ebldAway.end(); )
        if (!it->second.seen) g_ebldAway.erase(it++);
        else ++it;
    /* THE WALLS' CELLS: their damage levels and the cells that were destroyed */
    ebld_wall_step(frame, gone);

    /* THE PHYSICS, THE WRECK TIMELINE AND THE EMITTERS, for every entry including wrecks
       whose building has already left the heap. */
    for (std::map<long long, EbldBld>::iterator it = g_ebldBld.begin(); it != g_ebldBld.end(); ) {
        EbldBld& E = it->second;
        const long long key = it->first;
        /* A SNAG OUTLIVES ITS TREE: the engine has deleted it, and its entry goes on under a
           key of its own until the snag has smoked out and settled (etree_*), unless the
           remasters were switched off */
        if (!E.seen && E.stage != EB_WRECKED && E.treeStage == 2 && rule && g_etreeOn
            && frame - E.treeTick < (int)((ETREE_SNAG_SECONDS + ETREE_SINK_SECONDS) * 15.0f)) {
            if (!E.orphan) {
                EbldBld keep = E;
                keep.orphan = true;
                printf("ETREE|orphan|%s|%d|%d|key=%lld|frame=%d\n", E.type, E.cx, E.cy, key,
                       frame);
                g_ebldBld.erase(it++);
                g_ebldBld[-(++g_ebldOrphan)] = keep;
                continue;
            }
        } else if (!E.seen && E.stage != EB_WRECKED) {
            if (E.orphan) printf("ETREE|gone|%s|%d|%d|frame=%d\n", E.type, E.cx, E.cy, frame);
            g_ebldBld.erase(it++);
            continue;
        }
        const EbldModel& M = g_ebld[E.model];
        EbldGround G;
        ebld_ground_of(E, M, G);
        if (E.stage == EB_HELD) {
            for (int z = 0; z < 8; z++) {
                E.curPrev[z] = E.cur[z];
                E.cur[z] += (E.want[z] - E.cur[z]) * 0.2f;   /* the viewer's 3/s at 15 Hz */
            }
        }
        if (E.stage == EB_HELD || E.stage == EB_DAMAGED) {
            for (size_t i = 0; i < E.cut.size(); i++) {
                if (E.cut[i].wet) {
                    ebld_body_sea_tick(E, M, E.cut[i], M.set[EBS_CUT].piece[i], frame, key, (int)i);
                    continue;
                }
                ebld_body_tick(E.cut[i], M.set[EBS_CUT].piece[i], &M.px[i], G);
                ebld_body_sea_in(E, M, E.cut[i], M.set[EBS_CUT].piece[i], G, frame, key, (int)i);
            }
        }
        if (E.stage == EB_WRECKED) {
            const int t = frame - E.blastTick;
            const int sinkAt = (int)(M.param[EBP_SINK_AFTER] * 15.0f + 0.5f);
            const int sinkEnd = sinkAt + (int)(M.param[EBP_SINK_TIME] * 15.0f + 0.5f);
            int gone = (int)((M.param[EBP_SCORCH_SECONDS] + M.param[EBP_SCORCH_FADE])
                                   * 15.0f + 0.5f);
            if(E.effectsOnly && E.boomBorn>=0) {
                const int tail=E.boomBorn-E.blastTick+(M.boom.empty()?229:M.boomUntil)+17;
                if(tail>gone)gone=tail;
            }
            if (!E.sinking) {
                const int ws = ebld_wreck_set(M);
                for (size_t i = 0; i < E.wreck.size(); i++) {
                    if (E.wreck[i].wet) {
                        ebld_body_sea_tick(E, M, E.wreck[i], M.set[ws].piece[i], frame, key, (int)i);
                        continue;
                    }
                    ebld_body_tick(E.wreck[i], M.set[ws].piece[i],
                                   ws == EBS_CUT ? &M.px[i] : NULL, G);
                    ebld_body_sea_in(E, M, E.wreck[i], M.set[ws].piece[i], G, frame, key, (int)i);
                }
                if (t >= sinkAt) {
                    /* the wreck stops moving and begins to go into the ground */
                    E.sinking = true;
                    for (size_t i = 0; i < E.wreck.size(); i++) {
                        EbldBody& B = E.wreck[i];
                        for (int c = 0; c < 3; c++) B.pp[c] = B.p[c];
                        for (int c = 0; c < 4; c++) B.pq[c] = B.q[c];
                        B.y0 = B.p[1];
                    }
                    printf("EBLD|sink|key=%lld|frame=%d\n", key, frame);
                }
            }
            /* (a piece in the sea goes on sinking by itself while the wreck on land goes
               into the ground) */
            if (E.sinking && !E.dropped) {
                const int ws = ebld_wreck_set(M);
                for (size_t i = 0; i < E.wreck.size(); i++)
                    if (E.wreck[i].wet)
                        ebld_body_sea_tick(E, M, E.wreck[i], M.set[ws].piece[i], frame, key, (int)i);
            }
            if (E.sinking && !E.dropped && t >= sinkEnd) {
                E.dropped = true;
                E.wreck.clear();
                destruction_budget_end(E.physicsTicket);E.physicsTicket=0;
            }
            if (E.dropped && t >= gone && !E.seen) {
                printf("EBLD|gone|key=%lld|frame=%d\n", key, frame);
                g_ebldBld.erase(it++);
                continue;
            }
        }
        if ((E.seen || E.stage == EB_WRECKED || E.orphan) && !E.standDown)
            ebld_emit(E, M, frame, (unsigned)key);
        ++it;
    }
    g_ebldBulletsPrev = g_efxBullets;
    if (traceStart)
        g_destructTrace[21] += (SDL_GetPerformanceCounter()-traceStart)*1000000u/SDL_GetPerformanceFrequency();
    fflush(stdout);
}

EbldBld* ebld_wall_entry(int x, int y, int kind, int icon, bool create)
{
    const long long key = ebld_wall_key(x, y);
    std::map<long long, EbldBld>::iterator it = g_ebldBld.find(key);
    if (it != g_ebldBld.end()) {
        if (!strcmp(it->second.type, EBLD_WALLS[kind])) return &it->second;
        g_ebldBld.erase(it);                  /* another wall on the cell now */
    }
    if (!create) return NULL;
    ebld_wall_models();
    const int o = g_ebldWallModel[kind];
    if (o < 0 || !g_ebld[o].wallStaged) return NULL;
    const int m = g_ebld[o].wallSub[icon & 15];
    if (m < 0 || !g_ebld[m].attached) return NULL;
    EbldBld& E = g_ebldBld[key];
    ebld_entry_init(E, m, EBLD_WALLS[kind], x, y, (float)x + 0.5f, (float)y + 0.5f, 1, 1);
    E.maxstr = ebld_wall_levels(kind);
    E.str = E.maxstr;
    return &E;
}

/* The side a wall cell was struck from: a bullet that vanished beside it, else the side
   it was struck from last, else the south. */
int ebld_wall_zone(const EbldBld& E, const std::vector<EfxBullet>& gone, int k,
                          const char** how)
{
    std::vector<EbldVanished> cand;
    for (size_t i = 0; i < gone.size(); i++) {
        const float dx = gone[i].wx - E.wx, dz = gone[i].wz - E.wz;
        if (fabsf(dx) > 2.0f || fabsf(dz) > 2.0f) continue;
        EbldVanished v;
        v.x = dx; v.z = dz; v.d = dx * dx + dz * dz; v.face = gone[i].face; v.id = gone[i].id;
        cand.push_back(v);
    }
    if (!cand.empty()) {
        for (size_t i = 1; i < cand.size(); i++)
            for (size_t j = i; j > 0; j--) {
                const EbldVanished& a = cand[j - 1];
                const EbldVanished& b = cand[j];
                if (a.d < b.d || (a.d == b.d && a.id <= b.id)) break;
                std::swap(cand[j - 1], cand[j]);
            }
        const EbldVanished& v = cand[(size_t)k % cand.size()];
        *how = "bullet";
        if (fabsf(v.x) <= 0.5f && fabsf(v.z) <= 0.5f) {
            const float a = (float)v.face * (2.0f * EBLD_PI / 256.0f);
            return ebld_zone_of(-sinf(a), cosf(a));
        }
        return ebld_zone_of(v.x, v.z);
    }
    if (E.lastZone >= 0) { *how = "last"; return E.lastZone; }
    *how = "default";
    return 6;
}

void ebld_wall_step(int frame, const std::vector<EfxBullet>& gone)
{
    const bool rule = ebld_rule_now();
    /* the walls read at first sight: a kind with a cell on the map (under Red Alert every
       kind, since every type of its is read at first sight, ebld_type_lazy); and ahead of
       a switch to Enhanced (enh_ahead_on), so the switch's tick has none to read */
    if (rule || enh_ahead_on()) {
        bool seen[EBLD_NWALL] = { false, false, false, false, false, false };
        for (size_t i = 0; i < g_walls.size(); i++)
            if (g_walls[i].kind < EBLD_NWALL) seen[g_walls[i].kind] = true;
        /* (Red Alert's Classic collects no wall cells, so ahead of a switch the kinds are
           read off the engine's map itself, now and then: a wall built since is read at
           the switch, a few milliseconds) */
        if (!rule && g_raModule) {
            static char scen[20] = "";
            static int scanned = -1000;
            static unsigned kinds = 0;
            if (strcmp(scen, g_pack.scen) || frame < scanned || frame - scanned >= 150) {
                snprintf(scen, sizeof scen, "%s", g_pack.scen);
                scanned = frame;
                kinds = ra3d_wall_kinds_on_map();
            }
            for (int k = 0; k < EBLD_NWALL; k++)
                if (kinds & (1u << k)) seen[k] = true;
        }
        for (int k = g_raModule ? 0 : 3; k < EBLD_NWALL; k++)
            if (seen[k]) ebld_ensure(EBLD_WALLS[k]);
    }
    ebld_wall_models();
    std::map<long long, EbldWallSeen> now;
    for (size_t i = 0; rule && i < g_walls.size(); i++) {
        const WallCell& w = g_walls[i];
        if (w.kind >= EBLD_NWALL || (w.kind == 5 && !ra3d_props_on())) continue;
        const int o = g_ebldWallModel[w.kind];
        if (o < 0 || !g_ebld[o].wallStaged) continue;
        const long long key = ebld_wall_key(w.x, w.y);
        EbldWallSeen ws = { (int)w.kind, (int)(w.icon & 15) };
        now[key] = ws;
        const int lv = ebld_wall_levels(w.kind);
        const int d = (int)w.dmg < lv ? (int)w.dmg : lv - 1;
        EbldBld* E = ebld_wall_entry(w.x, w.y, w.kind, w.icon, d > 0);
        if (!E) continue;
        if (E->stage == EB_WRECKED) continue;
        /* a cell that was a whole wall last tick is damaged before our eyes, not found so */
        if (E->fresh && g_ebldWallPrev.count(key)) E->fresh = false;
        E->seen = true;
        const EbldModel& M = g_ebld[E->model];
        ebld_build_cut(g_ebld[E->model]);
        E->str = lv - d;
        E->maxstr = lv;
        const int steps = (int)floorf(((float)d / (float)lv) / M.param[EBP_CHIP_STEP] + 1e-4f);
        const bool hurt = 2 * d >= lv;
        E->hurt = hurt;
        if (E->fresh) {
            /* first seen already damaged (a mission that starts with it): its stage as it
               would be, nothing thrown on screen */
            E->fresh = false;
            E->applied = steps;
            if (d > 0) {
                E->stage = EB_HELD;
                E->heldTick = frame;
                const char* how = "default";
                const int zone = ebld_wall_zone(*E, gone, 0, &how);
                E->lastZone = zone;
                for (int st = 0; st < steps; st++) {
                    E->want[zone] += M.param[EBP_ZONE_ADD];
                    if (E->want[zone] > 1.0f) E->want[zone] = 1.0f;
                    ebld_launch_chip(*E, M, zone, frame, st, (unsigned)key);
                }
                for (int z = 0; z < 8; z++) E->cur[z] = E->curPrev[z] = E->want[z];
            }
            if (hurt) ebld_enter_damaged(*E, M, frame, key, 1);
            if (E->stage != EB_INTACT) ebld_settle(*E, M);
            continue;
        }
        int k = 0;
        while (E->applied < steps) {
            const char* how = "default";
            const int zone = ebld_wall_zone(*E, gone, k, &how);
            E->lastZone = zone;
            if (E->stage != EB_DAMAGED) {
                if (E->stage == EB_INTACT) { E->stage = EB_HELD; E->heldTick = frame; }
                E->want[zone] += M.param[EBP_ZONE_ADD];
                if (E->want[zone] > 1.0f) E->want[zone] = 1.0f;
            }
            const int chip = ebld_launch_chip(*E, M, zone, frame, k, (unsigned)key);
            printf("EBLD|hit|key=%lld|zone=%d|how=%s|chip=%s|frame=%d\n", key, zone, how,
                   chip >= 0 ? M.set[EBS_CUT].piece[chip].name : "none", frame);
            E->applied++;
            k++;
        }
        if (d > 0 && E->stage == EB_INTACT) { E->stage = EB_HELD; E->heldTick = frame; }
        if (hurt && E->stage != EB_DAMAGED) ebld_enter_damaged(*E, M, frame, key, 0);
    }
    /* THE CELLS THAT WERE A WALL LAST TICK AND ARE NONE NOW: destroyed */
    for (std::map<long long, EbldWallSeen>::const_iterator it = g_ebldWallPrev.begin();
         rule && it != g_ebldWallPrev.end(); ++it) {
        if (now.count(it->first)) continue;
        const int x = (int)((it->first - EBLD_WALL_KEY0) % 512);
        const int y = (int)((it->first - EBLD_WALL_KEY0) / 512);
        EbldBld* E = ebld_wall_entry(x, y, it->second.kind, it->second.icon, true);
        if (!E || E->stage == EB_WRECKED) continue;
        E->seen = true;
        E->str = 0;
        ebld_enter_wrecked(*E, g_ebld[E->model], frame, it->first);
        /* the lab's death jolt for one cell */
        shake_note(g_ebld[E->model].param[EBP_SHAKE_PER_CELL]);
        cinematic_audio_note(CIN_COLLAPSE, E->wx, E->wz, 1);
    }
    g_ebldWallPrev.swap(now);
}

bool g_ebldBoomLab = false;
long g_ebldBoomFired = 0, g_ebldBoomParts = 0, g_ebldBoomChunks = 0;

/* THE ENGINE'S OWN TABLE as a recipe, for a file without the trailer: Enhanced's FRAG3 rows
   (efx_enhanced.h), at the slot indices they have in the game (after the cartridge's four,
   which Enhanced replaces). The anim's own length is FRAG3's, the lab's dur and until. */
const std::vector<EbldBoomSlot>& ebld_boom_engine(void)
{
    static std::vector<EbldBoomSlot> v;
    if (!v.empty()) return v;
    for (int r = 0; r < 4; r++) {
        EbldBoomSlot S;
        memset(&S, 0, sizeof S);
        snprintf(S.name, sizeof S.name, "cartridge%d", r);
        S.flags = EBB_REP;
        S.every = 1;
        S.src.nvar = 1;
        v.push_back(S);
    }
    for (int j = 0; j < EFX_ENH_NEXTRA; j++) {
        const EfxExtra& x = EFX_ENH_EXTRA[j];
        if (strcmp(x.recipe, "FRAG3")) continue;
        EbldBoomSlot S;
        memset(&S, 0, sizeof S);
        snprintf(S.name, sizeof S.name, "%s", x.src.name);
        for (int i = 0; i < EFX_ENH_NSRCSHEET; i++)
            if (!strcmp(EFX_ENH_SRCSHEET[i].source, x.src.name))
                snprintf(S.sheet, sizeof S.sheet, "%s", EFX_ENH_SRCSHEET[i].sheet);
        S.src = x.src;
        S.src.name = NULL;
        S.stage = x.stage;
        S.flags = x.flat ? EBB_FLAT : 0;
        S.hold = x.hold;
        S.every = x.every > 0 ? x.every : 1;
        S.dx = x.dx; S.dy = x.dy; S.dz = x.dz;
        v.push_back(S);
    }
    return v;
}

/* One stage of one explosion: every slot that emits on it, by the lab's own rules
   (boomTick): a burst slot for its burst's ticks, its count falling by its multiplier; a
   continuous one while the anim lives, or for its own hold, on every Nth tick. */
void ebld_boom_stage(EbldBld& E, const std::vector<EbldBoomSlot>& R, int dur, int st,
                            unsigned key, int born)
{
    for (size_t i = 0; i < R.size(); i++) {
        const EbldBoomSlot& S = R[i];
        if (S.flags & EBB_REP) continue;
        if (efx_explosion_ember(S.name, S.sheet)) continue;     /* (effects_mod.h) */
        const int k = st - S.stage;
        if (k < 0) continue;
        float count = S.src.ppt;
        if (S.src.burst) {
            if (k >= S.src.burst) continue;
            for (int j = 0; j < k; j++) count *= S.src.mult;
        } else {
            if (S.hold) { if (k > S.hold) continue; }
            else if (st >= dur) continue;
            if (S.every > 1 && k % S.every) continue;
        }
        const int n = (int)count;
        if (n <= 0) continue;
        EfxSourceRec src = S.src;
        src.name = S.name;
        const float ex = E.boomX + (float)S.dx * EFX_U;
        const float ey = E.boomY + (float)S.dy * EFX_U;
        const float ez = E.boomZ + (float)S.dz * EFX_U;
        if (src.sys == 2 || src.sys == 3) {
            const int before = g_efxNChunk;
            efx_emit_chunks(src, ex, ey, ez, n, key, born, (int)i, k, E.boomHouse);
            E.boomChunks += g_efxNChunk - before;
            g_ebldBoomChunks += g_efxNChunk - before;
        } else {
            efx_emit(src, ex, ey, ez, n, key, born, (int)i, k,
                     (unsigned char)((S.flags & EBB_FLAT) ? 1 : 0),
                     efx_sheet_slot(S.sheet, src.sys), true);
            E.boomParts += n;
            g_ebldBoomParts += n;
        }
    }
}

/* THE PARTICLE TICK'S OWN HOOK (g_efxBeforeIntegrate): after the anims' recipes fired and
   before the pool integrates, so a stage's particles take this tick's step as the lab's
   do. An explosion armed at a death is born here, on the death's own tick; a stage the
   clock skipped (a long stall) is fired late rather than lost. */
void ebld_boom_step(int frame)
{
    for (std::map<long long, EbldBld>::iterator it = g_ebldBld.begin(); it != g_ebldBld.end(); ++it) {
        EbldBld& E = it->second;
        if (E.boomBorn == -1) continue;
        const EbldModel& M = g_ebld[E.model];
        const bool own = !M.boom.empty();
        const std::vector<EbldBoomSlot>& R = own ? M.boom : ebld_boom_engine();
        const int dur = own ? M.boomDur : 18, until = own ? M.boomUntil : 229;
        if (E.boomBorn == -2) {
            E.boomBorn = frame;
            E.boomLast = -1;
            E.boomY = efx_ground(E.boomX, E.boomZ);
            g_ebldBoomFired++;
            /* (and the jolt it was given where the death was seen, in footprint cells) */
            printf("EBLD|boom|key=%lld|frame=%d|x=%.3f|z=%.3f|recipe=%s|slots=%d|jolt=%.3f\n",
                   it->first, frame, E.boomX, E.boomZ, own ? "file" : "engine", (int)R.size(),
                   M.boomShake > 0.0f ? M.boomShake : (float)(E.fw > E.fh ? E.fw : E.fh));
        }
        const int k = frame - E.boomBorn;
        if (E.boomLast > until + 16) continue;
        const unsigned key = g_ebldBoomLab ? ((4u << 16) | 1u)
                           : efx_hash(0x424F4F4Du, (unsigned)it->first,
                                      (unsigned)((unsigned long long)it->first >> 32), 0u);
        const int born = g_ebldBoomLab ? 0 : E.boomBorn;
        for (int st = E.boomLast + 1; st <= k && st <= until + 16; st++)
            ebld_boom_stage(E, R, dur, st, key, born);
        E.boomLast = k;
    }
}

/* Whether a free anim stands on a building this system draws now: inside its footprint,
   EBLD_DEATH_MARGIN about. */
bool ebld_anim_on_active(const EfxAnim& a, long long* owner)
{
    for (size_t j = 0; j < g_objects.size(); j++) {
        const SimObject& o = g_objects[j];
        if (o.kind != K_BUILDING || o.limbo || o.str <= 0) continue;
        const float hx = 0.5f * (float)(o.fw > 0 ? o.fw : 1) + EBLD_DEATH_MARGIN;
        const float hz = 0.5f * (float)(o.fh > 0 ? o.fh : 1) + EBLD_DEATH_MARGIN;
        if (fabsf(a.wx - o.wx) > hx || fabsf(a.wz - o.wz) > hz) continue;
        if (!ebld_active(o)) continue;
        *owner = (long long)smooth_key(o);
        return true;
    }
    return false;
}

int g_ebldAnimFrame = -1;

/* Called once the dump is parsed (every parse: a tick re-dumped is filtered again, to the
   same answer): the anims this system's buildings own are taken out of g_efxAnims. An anim
   once taken stays taken while it is reported dump after dump, so a fire that loses its
   building, loops, or outlives the death window, does not reappear mid-flame. */
void ebld_anims_filter(int frame)
{
    if (frame < g_ebldAnimFrame) { g_ebldAnimOff.clear(); g_ebldAnimFirst.clear(); }
    g_ebldAnimFrame = frame;
    /* which remastered trees burn, read before any anim is taken out (etree_*) */
    etree_fires_seen();
    if (g_ebld.empty() || !ebld_rule_now()) {
        g_ebldAnimOff.clear();
        g_ebldAnimFirst.clear();
        return;
    }
    for (std::map<long long, EbldBld>::iterator it = g_ebldBld.begin(); it != g_ebldBld.end(); ++it)
        if (it->second.deathClaimed && it->second.deathTick < 0) it->second.deathTick = frame;
    std::map<int, EbldAnimOff> keep;
    std::map<int, std::pair<int, int> > first;
    size_t w = 0;
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        const int key = (a.type << 16) | (a.id & 0xFFFF);
        int born = frame;
        std::map<int, std::pair<int, int> >::const_iterator f = g_ebldAnimFirst.find(key);
        if (f != g_ebldAnimFirst.end() && a.stage >= f->second.second) born = f->second.first;
        first[key] = std::make_pair(born, a.stage);
        const char* why = NULL;
        long long owner = 0;
        std::map<int, EbldAnimOff>::const_iterator h = g_ebldAnimOff.find(key);
        /* (held while it is seen dump after dump, whatever its stage does: a fire loops,
           and its stage starting again is the same fire) */
        if (h != g_ebldAnimOff.end() && frame - h->second.frame <= 4) {
            why = h->second.why;
        } else if (a.attkind == (g_raModule ? 5 : 7) /* RTTI_BUILDING, each brain's */
                   && a.attref >= 0 && ebld_anim_burn_name(a.name)) {
            /* (under Red Alert, a civilian building reused with its stages or a staged structure, whose damaged
               models carry their own fire: ebld_ra_stages) */
            for (size_t j = 0; j < g_objects.size(); j++) {
                const SimObject& o = g_objects[j];
                if (o.kind != K_BUILDING || o.id != a.attref) continue;
                if (g_raModule ? (g_efxEnhOn && ebld_ra_stages(o) && ebld_find(o) != NULL)
                               : ebld_active(o)) {
                    why = "damage"; owner = (long long)smooth_key(o);
                }
                break;
            }
        } else if (a.attkind == etree_rtti_terrain() && ebld_anim_burn_name(a.name)) {
            /* A REMASTERED TREE'S FIRE: its burning model carries the tree's own flames,
               so the engine's two fire anims on it stand down (etree_*) */
            const int oi = etree_fire_owner(a);
            if (oi >= 0 && etree_stage_model(g_objects[(size_t)oi], 1) >= 0) {
                why = "treefire";
                owner = (long long)smooth_key(g_objects[(size_t)oi]);
            }
        } else if (a.attref < 0 && ebld_anim_burn_name(a.name)
                   && ebld_anim_on_active(a, &owner)) {
            /* the engine's invisible companion of a fire it attached (a *_VIRTUAL anim,
               spawned free beside it), or a fire that came loose: on a building of ours */
            why = "damage";
        }
        /* (under Red Alert too while its 3D view draws OpenCNC3D's effects, which is when
           the lab's blast for a reused civilian building shows, ra3d_effects_mod.h) */
        if (!why && (!g_raModule || g_efxEnhOn) && a.attref < 0 && ebld_anim_death_name(a.name)) {
            for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
                 it != g_ebldBld.end() && !why; ++it) {
                const EbldBld& E = it->second;
                if (E.deathTick < 0 || frame - E.deathTick > EBLD_DEATH_WINDOW
                    || born < E.deathTick || it->first >= EBLD_WALL_KEY0)
                    continue;
                const float hx = 0.5f * (float)E.fw + EBLD_DEATH_MARGIN;
                const float hz = 0.5f * (float)E.fh + EBLD_DEATH_MARGIN;
                if (fabsf(a.wx - E.wx) <= hx && fabsf(a.wz - E.wz) <= hz) {
                    why = "death";
                    owner = it->first;
                }
            }
        }
        if (why) {
            if (h == g_ebldAnimOff.end() || h->second.frame < frame - 4) {
                g_ebldAnimOffN[strcmp(why, "death") ? 1 : 0][a.name]++;
                if (!strcmp(why, "treefire")) g_etreeStood++;
                printf("EBLD|standdown|anim=%s|id=%d|why=%s|key=%lld|at=%.2f,%.2f|frame=%d\n",
                       a.name, a.id, why, owner, a.wx, a.wz, frame);
            }
            EbldAnimOff k;
            k.stage = a.stage; k.frame = frame; k.why = why;
            keep[key] = k;
            continue;
        }
        g_efxAnims[w++] = a;
    }
    g_efxAnims.resize(w);
    g_ebldAnimOff.swap(keep);
    g_ebldAnimFirst.swap(first);
}

long g_ebldSmudgeOffN = 0;

void ebld_smudges_filter_on(std::vector<SmudgeCell>& cells, EbldSmudgeHold& H, int frame)
{
    if (frame < H.frame) { H.prev.clear(); H.off.clear(); }
    const bool newTick = frame != H.frame;
    H.frame = frame;
    std::map<int, int> now;
    for (size_t i = 0; i < cells.size(); i++)
        now[(int)cells[i].y * 512 + cells[i].x] = (cells[i].type << 8) | cells[i].data;
    if (g_ebld.empty() || !ebld_rule_now()) {
        H.off.clear();
        if (newTick) H.prev.swap(now);
        return;
    }
    /* Models without an authored scorch retain the engine's ordinary ground mark. */
    std::vector<const EbldBld*> nativeMarks;
    for(const auto& item:g_ebldBld) {
        const EbldBld& entry=item.second;
        if(entry.effectsOnly && entry.model>=0 && (size_t)entry.model<g_ebld.size()
            && g_ebld[entry.model].param[EBP_SCORCH_TEX]<0.0f)nativeMarks.push_back(&entry);
    }
    std::map<int, int> keep;
    size_t w = 0;
    for (size_t i = 0; i < cells.size(); i++) {
        const SmudgeCell& c = cells[i];
        const int ck = (int)c.y * 512 + c.x, v = (c.type << 8) | c.data;
        std::map<int, int>::const_iterator h = H.off.find(ck);
        bool nativeMark=false;
        if(c.type<12)for(const EbldBld* entry:nativeMarks)
            if(c.x>=entry->cx-1 && c.x<=entry->cx+entry->fw && c.y>=entry->cy-1 && c.y<=entry->cy+entry->fh){nativeMark=true;break;}
        bool off = !nativeMark && (h != H.off.end() && h->second == v);
        if (!off && !nativeMark && c.type < 12) {
            std::map<int, int>::const_iterator pv = H.prev.find(ck);
            /* (new since the last tick's dump: a tick re-dumped compares with the same) */
            const bool fresh = (pv == H.prev.end() || pv->second != v);
            for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
                 fresh && it != g_ebldBld.end() && !off; ++it) {
                const EbldBld& E = it->second;
                if (E.deathTick < 0 || frame - E.deathTick > EBLD_DEATH_WINDOW
                    || it->first >= EBLD_WALL_KEY0)
                    continue;
                if (c.x >= E.cx - 1 && c.x <= E.cx + E.fw && c.y >= E.cy - 1 && c.y <= E.cy + E.fh) {
                    off = true;
                    if (!newTick) break;          /* (said on the tick's first parse) */
                    g_ebldSmudgeOffN++;
                    printf("EBLD|standdown|smudge=%d|cell=%d,%d|why=death|key=%lld|frame=%d\n",
                           (int)c.type, (int)c.x, (int)c.y, it->first, frame);
                }
            }
        }
        if (off) { keep[ck] = v; continue; }
        cells[w++] = c;
    }
    cells.resize(w);
    H.off.swap(keep);
    if (newTick) H.prev.swap(now);
}

/* Mission boundary and shutdown: the entries hold engine frames and positions from the
   timeline being abandoned. The models stay; they do not depend on the mission. */
void ebld_reset(void)
{
    for(const auto& item:g_ebldBld)destruction_budget_end(item.second.physicsTicket);
    g_ebldBld.clear();
    g_ebldAway.clear();
    g_ebldAheadAsked.clear();
    g_ebldWallPrev.clear();
    g_ebldLights.clear();
    g_ebldPoseSeen.clear();
    g_ebldBulletsPrev.clear();
    g_ebldLastTick = -1;
    g_ebldOrphan = 0;
    g_ebldAnimOff.clear();
    g_ebldAnimFirst.clear();
    g_ebldAnimFrame = -1;
    g_ebldSmudgeHold = EbldSmudgeHold();
    g_ebldSmudgeHoldRa = EbldSmudgeHold();
}

/* THE UV HOOK for one run: a flipbook's frame, and a pouring liquid's scroll. The frame is
   f = floor(t * fps) mod frames of a grid x grid sheet, row-major from the top, which in
   the pack's v-down convention is a scale of 1/grid and an offset of
   (f % grid, f / grid) / grid. A flipbook on a piece that has fallen is held at its first
   frame (`still`): a lamp on a fallen piece is out.
   THE SCROLL IS +speed * seconds IN v-DOWN. The viewer scrolls its texture offset by
   -speed * seconds in its own v-up texture space, and v_pack = 1 - v_up turns that into
   +speed * seconds on the pack's v: the same rows pass the same way down the surface. */
void ebld_uv_set(const EbldModel& M, int texIdx, float fallSec, float speed,
                        bool still)
{
    float su = 1.0f, sv = 1.0f, ou = 0.0f, ov = 0.0f;
    if (texIdx >= 0 && texIdx < (int)M.tex.size()) {
        const EbldTex& T = M.tex[texIdx];
        if (T.grid > 1) {
            int f = 0;
            if (T.frames > 1 && T.fpsf > 0.0f && !still) {
                f = (int)floorf(engine_time() / 15.0f * T.fpsf);
                f %= T.frames;
                if (f < 0) f += T.frames;
            }
            su = sv = 1.0f / (float)T.grid;
            ou = (float)(f % T.grid) / (float)T.grid;
            ov = (float)(f / T.grid) / (float)T.grid;
        }
    }
    if (fallSec >= 0.0f) {
        const float s = speed * fallSec;
        ov += s - floorf(s);
    }
    g_meshUVScaleU = su; g_meshUVScaleV = sv;
    g_meshUVOffU = ou;   g_meshUVOffV = ov;
}

#ifdef _WIN32
#include "wave_static_cache.h"
static WaveStaticCache g_waveStatic;
static int wave_static_mode(){static const int mode=[](){const char* p=getenv("OPENCNC3D_WAVE_STATIC_CACHE");return p&&!strcmp(p,"verify")?2:!p||strcmp(p,"0")?1:0;}();return mode;}
static unsigned long long g_waveStaticChecks=0,g_waveStaticBad=0;
void wave_static_report(){printf("WAVESTATIC|mode=%d|offers=%llu|hits=%llu|rest_offers=%llu|rest_hits=%llu|verified=%llu|bad=%llu|bytes=%zu\n",wave_static_mode(),g_waveStatic.offers,g_waveStatic.hits,g_waveStatic.restOffers,g_waveStatic.restHits,g_waveStaticChecks,g_waveStaticBad,sizeof g_waveStatic);}
#endif

/* the moving wave's sideways offset at (s, z, t) and its slopes along and up the sheet */
void ebld_wave_at(const EbldWave& W, float s, float z, float t, float gust,
                         float* q, float* qs, float* qz)
{
    const float* a = W.a;
    const float L = a[7], zm = 0.5f * (a[8] + a[9]);
    float zh = 0.5f * (a[9] - a[8]);
    if (zh < 1e-6f) zh = 1e-6f;
    const float f0 = (z - zm) / zh, f = f0 * f0 < 1.0f ? f0 * f0 : 1.0f;
    const float fz = fabsf(f0) < 1.0f ? 2.0f * f0 / zh : 0.0f;
    const float u = -f0, uz = -1.0f / zh;
    const float x = (s > 1e-6f ? s : 1e-6f) / L;
    float Q = 0.0f, QS = 0.0f, QZ = 0.0f;
    for (size_t m = 0; m + 6 < W.mode.size(); m += 7) {
        const float* md = &W.mode[m];
        const float amp = md[0], wl = md[1], hz = md[2], pw = md[3], lag = md[4], skew = md[5];
#ifdef _WIN32
        float env,denv;
        if(wave_static_mode()) {
            g_waveStatic.envelope(x,L,pw,&env,&denv);
            if(wave_static_mode()==2){const float original[]={powf(x,pw),pw/L*powf(x,pw-1.0f)},got[]={env,denv};++g_waveStaticChecks;if(memcmp(original,got,sizeof got))++g_waveStaticBad;}
        }else{env=powf(x,pw);denv=pw/L*powf(x,pw-1.0f);}
#else
        const float env = powf(x, pw), denv = pw / L * powf(x, pw - 1.0f);
#endif
        const float k = 2.0f * EBLD_PI / wl;
        const float ph = k * s - 2.0f * EBLD_PI * hz * t - lag * f - skew * u + md[6];
        const float sn = sinf(ph), cs = cosf(ph);
        Q += amp * env * sn;
        QS += amp * (denv * sn + env * cs * k);
        QZ -= amp * env * cs * (lag * fz + skew * uz);
    }
    *q = Q * gust; *qs = QS * gust; *qz = QZ * gust;
}

/* the still wave the model carries, and its slope along the sheet */
void ebld_wave_rest(const EbldWave& W, float s, float* r, float* rs)
{
    const float* a = W.a;
#ifdef _WIN32
    float cached[2];
    if(wave_static_mode()) {
        g_waveStatic.rest(s,a[7],a[15],a[16],a[17],cached,cached+1);
        if(wave_static_mode()==1){*r=cached[0];*rs=cached[1];return;}
    }
#endif
    const float L = a[7], x = (s > 1e-6f ? s : 1e-6f) / L, P = 2.0f * EBLD_PI / a[16];
    const float env = powf(x, a[17]), denv = a[17] / L * powf(x, a[17] - 1.0f);
    *r = a[15] * env * sinf(P * s);
    *rs = a[15] * (denv * sinf(P * s) + env * cosf(P * s) * P);
#ifdef _WIN32
    if(wave_static_mode()==2){const float original[]={*r,*rs};++g_waveStaticChecks;if(memcmp(original,cached,sizeof cached))++g_waveStaticBad;}
#endif
}

/* the fold light the lab's pass paints on a cloth normal (pack frame) */
float ebld_wave_light(const float* a, const float* n)
{
    float L[3] = { a[24], a[26], -a[25] };
    const float l = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    if (l > 1e-6f) for (int c = 0; c < 3; c++) L[c] /= l;
    float lam = (n[0] * L[0] + n[1] * L[1] + n[2] * L[2] + a[29]) / (1.0f + a[29]);
    if (lam < 0.0f) lam = 0.0f;
    if (lam > 1.0f) lam = 1.0f;
    return a[27] + a[28] * lam;
}

/* Pose the waved triangles of one of a model's pack meshes at t seconds, those in
   [r0, r1) or all of them. */
void ebld_wave(EbldModel& M, int mk, float t, int r0, int r1)
{
    if (mk < 0 || mk >= EBM_N || M.waveMesh[mk].empty()) return;
    const bool full = (r0 == 0 && r1 == 0x7fffffff);
    if (full && M.wavePosed[mk] == t) return;
    const int mi = M.mesh[mk];
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return;
    PackMesh& pm = g_pack.mesh[mi];
    pm.gpuDeformed = true; /* positions, normals and fold colours change in place */
    if (pm.gpuWaveTris.size() != M.waveMesh[mk].size()) {   /* the triangles that move */
        pm.gpuWaveTris.clear();
        for (size_t e = 0; e < M.waveMesh[mk].size(); e++)
            pm.gpuWaveTris.push_back(M.waveMesh[mk][e].first);
        std::sort(pm.gpuWaveTris.begin(), pm.gpuWaveTris.end());
    }
    /* Most detached pieces contain no cloth. Such a range changes no bytes:
       leave the full-pose sentinel and revision intact, so a later pass can reuse
       the actual current wave rather than invalidating it for an empty request. */
    if (!full && ant_perf_switch("OPENCNC3D_WAVE_RANGE_SKIP")) {
        const auto next=std::lower_bound(pm.gpuWaveTris.begin(),pm.gpuWaveTris.end(),r0);
        if(next==pm.gpuWaveTris.end() || *next>=r1)return;
    }
    pm.gpuPoseRevision++;
    const int q = (mk == EBM_INTACT) ? 0 : 1;
    const bool colour = (mk == EBM_INTACT || mk == EBM_CUT || mk == EBM_CUTDMG);
    const bool nrm = pm.nrm.size() == pm.tris.size() * 9;
    for (size_t e = 0; e < M.waveMesh[mk].size(); e++) {
        const int mt = M.waveMesh[mk][e].first;
        if (mt < r0 || mt >= r1 || mt >= (int)pm.tris.size()) continue;
        const int record = M.waveMesh[mk][e].second;
        const EbldWaveT& T = M.waveT[q][record];
        EbldWavePose* cached = NULL;
        bool cacheHit = false;
        if (record >= 0 && (size_t)record < M.waveCache[q].size()) {
            EbldWaveCache& cache = M.waveCache[q][record];
            for (unsigned slot = 0; slot < 2; slot++) {
                if (cache.pose[slot].valid && cache.pose[slot].time == t) {
                    cached = &cache.pose[slot];
                    cacheHit = true;
                    cache.next = 1 - slot;
                    break;
                }
            }
            if (!cached) {
                cached = &cache.pose[cache.next];
                cache.next = (cache.next + 1) % 2;
                cached->valid = false;
                cached->time = t;
            }
        }
        const EbldWave& W = M.wave[T.w];
        const float* a = W.a;
        const float gust = ebld_wave_gust(a, t), g = 1.0f;
        const float AL[3] = { a[2], 0.0f, -a[3] }, AC[3] = { a[4], 0.0f, -a[5] };
        for (int k = 0; k < 3; k++) {
            const EbldWaveV& V = T.v[k];
            PackVert& P = pm.tris[mt].v[k];
            float n[3] = { V.n[0], V.n[1], V.n[2] };
            float kc = 1.0f;
            if (cacheHit) {
                P.x = cached->position[k * 3];
                P.y = cached->position[k * 3 + 1];
                P.z = cached->position[k * 3 + 2];
                for (int component = 0; component < 3; component++)
                    n[component] = cached->normal[k * 3 + component];
                kc = cached->light[k];
            } else {
                float qv, qs, qz, r, rs;
                ebld_wave_at(W, V.s, V.z, t, gust, &qv, &qs, &qz);
                ebld_wave_rest(W, V.s, &r, &rs);
                const float dq = g * (qv - r), es = rs + g * (qs - rs), ez = g * qz;
                /* the cloth keeps its length along each row: the free edge comes in */
                float ds = 0.0f;
                if (a[23] > 0.0f && V.s > 0.0f) {
                    for (int st = 0; st < 12; st++) {
                        const float sk = V.s * ((float)st + 0.5f) / 12.0f;
                        float q2, a2, z2, r2, b2;
                        ebld_wave_at(W, sk, V.z, t, gust, &q2, &a2, &z2);
                        ebld_wave_rest(W, sk, &r2, &b2);
                        const float mm = b2 + g * (a2 - b2);
                        ds -= 0.5f * (mm * mm - b2 * b2) * V.s / 12.0f;
                    }
                    ds *= a[23];
                }
                P.x = V.p[0] + 1024.0f * (a[4] * dq + a[2] * ds);
                P.y = V.p[1];
                P.z = V.p[2] - 1024.0f * (a[5] * dq + a[3] * ds);
                if (V.side) {
                    float zf = (V.z - a[8]) / (a[9] - a[8] > 1e-6f ? a[9] - a[8] : 1e-6f);
                    if (zf < 0.0f) zf = 0.0f;
                    if (zf > 1.0f) zf = 1.0f;
                    const float sp = V.s > 0.0f ? V.s : 0.0f;
                    const float dds = a[18] > 0.0f
                                    ? a[18] * 2.0f * sp / (a[7] * a[7]) * (a[19] + (1.0f - a[19]) * zf)
                                    : 0.0f;
                    float wts[3], wtz[3], wd[3], wr[3];
                    for (int c = 0; c < 3; c++) { wts[c] = AL[c] + AC[c] * es; wtz[c] = AC[c] * ez; }
                    wts[1] -= dds;
                    wtz[1] += 1.0f;
                    eb_cross(wtz, wts, wd);
                    for (int c = 0; c < 3; c++) wd[c] *= (float)V.side;
                    eb_unit(wd);
                    const float up[3] = { 0.0f, 1.0f, 0.0f };
                    for (int c = 0; c < 3; c++) wts[c] = AL[c] + AC[c] * rs;
                    wts[1] -= dds;
                    eb_cross(up, wts, wr);
                    for (int c = 0; c < 3; c++) wr[c] *= (float)V.side;
                    eb_unit(wr);
                    for (int c = 0; c < 3; c++) n[c] += wd[c] - wr[c];
                    eb_unit(n);
                    if (a[31] > 0.5f)
                        kc = 1.0f + a[30] * (ebld_wave_light(a, wd) / ebld_wave_light(a, wr) - 1.0f);
                }
                if (cached) {
                    cached->position[k * 3] = P.x;
                    cached->position[k * 3 + 1] = P.y;
                    cached->position[k * 3 + 2] = P.z;
                    for (int component = 0; component < 3; component++)
                        cached->normal[k * 3 + component] = n[component];
                    cached->light[k] = kc;
                }
            }
            if (nrm)
                for (int c = 0; c < 3; c++) pm.nrm[(size_t)mt * 9 + k * 3 + c] = n[c];
            if (colour) {
                if (kc < 0.0f) kc = 0.0f;
                kc = powf(kc, 1.0f / 2.2f);
                const unsigned char* c0 = V.c;
                unsigned char* d[3] = { &P.r, &P.g, &P.b };
                for (int c = 0; c < 3; c++) {
                    float v = (float)c0[c] * kc * 0.5f + 0.5f;
                    if (v > 255.0f) v = 255.0f;
                    *d[c] = (unsigned char)v;
                }
            }
        }
        if (cached) cached->valid = true;
        if (colour && (size_t)mt < pm.tfl.size()) pm.tfl[mt] |= 2;
    }
    M.wavePosed[mk] = full ? t : -1.0e30f;
}

EbldGL ebld_gl_begin(bool aux)
{
    EbldGL s;
    memset(&s, 0, sizeof s);
    /* Colour, normals and sun agree on the shell's front faces. The normal target
       also keeps internal cut faces behind the surface, avoiding false shadow seams. */
    s.on = !aux || g_m3CasterDepth || g_m3NormalPass;
    if (!s.on) return s;
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    s.cullMode=gls_cull_mode();
    s.front=gls_front_face();
    gls_polygon_offset_values(&s.factor,&s.units);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_CULL_FACE);
    if (!g_m3CasterDepth) {
        glPolygonOffset(1.0f, 2.0f);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    return s;
}

void ebld_gl_end(const EbldGL& s)
{
    if (!s.on) return;
    if (s.cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (s.offset) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
    glCullFace((GLenum)s.cullMode);
    glFrontFace((GLenum)s.front);
    glPolygonOffset(s.factor, s.units);
}

bool g_ebldWallCullLazy = false, g_ebldWallCullHeld = false;
unsigned long g_ebldWallCullEntered = 0, g_ebldWallCullCells = 0;
EbldWallCull g_ebldWallCullSaved = { false, false, GL_BACK, GL_CCW };

EbldWallCull ebld_wall_cull_begin(void)
{
    EbldWallCull s = { false, false, GL_BACK, GL_CCW };
    if (g_m3CasterDepth || g_m3Mirrored || g_meshBakePass) return s;
    if (g_ebldWallCullLazy) {
        g_ebldWallCullCells++;
        if (!g_ebldWallCullHeld) {
            g_ebldWallCullEntered++;
            g_ebldWallCullLazy = false;
            g_ebldWallCullSaved = ebld_wall_cull_begin();
            g_ebldWallCullLazy = g_ebldWallCullHeld = true;
        }
        return s;      /* (not on: the end leaves the state held) */
    }
    s.on = true;
    s.cull = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    s.mode=gls_cull_mode();
    s.front=gls_front_face();
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_CULL_FACE);
    return s;
}

bool g_ebldNoBroken = false;

/* A run of a mesh at rest in its building, optionally through a matrix (the drain, a turn,
   a loop, a bend). */
void ebld_draw_rest(const EbldBld& E, int mi, int r0, int r1, int pass, const float* Mx)
{
    if (r1 <= r0) return;          /* triLast 0 would mean "to the end" */
    const EbldModel& M=g_ebld[E.model];
    const int phase=bservice_phase(M.service.kind,E.serviceDoing,E.serviceStage,
                                  E.servicePowerOff,E.str>0 && E.stage!=EB_WRECKED);
    bservice_draw(M,mi,r0,r1,phase,[&](int mesh,int a,int b){
        draw_mesh(mesh, E.wx, E.wz, -1, pass, 0, 0.0f, E.house, 1.0f, 0.0f, false,
                  WOBBLE_NONE, -1.0f, Mx, (size_t)a, (size_t)b);
    });
}

/* A piece's flipbook triangles, each texture's run with its own frame. */
void ebld_draw_tail(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                           const float* Mx, bool still, float px, float pz, float lift)
{
    const int a = ebld_fa(r), b = r[EBR_B];
    if (b <= a || mi < 0 || mi >= (int)g_pack.mesh.size()) return;
    const std::vector<PackTri>& T = g_pack.mesh[mi].tris;
    int i = a;
    while (i < b) {
        int j = i + 1;
        while (j < b && T[j].tex == T[i].tex) j++;
        ebld_uv_set(M, T[i].tex - M.tex0, -1.0f, 0.0f, still);
        const int phase=bservice_phase(M.service.kind,E.serviceDoing,E.serviceStage,
                         E.servicePowerOff,!still && E.str>0 && E.stage!=EB_WRECKED);
        bservice_draw(M,mi,i,j,phase,[&](int mesh,int a,int b){
            draw_mesh(mesh, px, pz, -1, pass, 0, 0.0f, E.house, 1.0f, lift, false, WOBBLE_NONE,
                      -1.0f, Mx, (size_t)a, (size_t)b);
        });
        ebld_uv_clear();
        i = j;
    }
}

unsigned long long g_ebldBodyBoundsTests=0,g_ebldBodyBoundsCulled=0;

bool ebld_body_outside(int mi,const int* ranges,const EbldPiece& piece,
                              const float* position,float fillY)
{
    if(!g_fx.enabled || g_meshBatchEditor || debug_meshes_on()
        || !ant_perf_switch("OPENCNC3D_BODY_PASS_CULL")
        || fillY<1.0e38f || mi<0 || mi>=(int)g_pack.mesh.size())return false;
    const PackMesh& mesh=g_pack.mesh[mi];
    if(mesh.gpuDeformed || !mesh.sway.empty() || mesh.animFrames>0)return false;
    std::array<int,7> key={{ranges[EBR_A],ranges[EBR_B],ranges[EBR_RA],ranges[EBR_RB],0,0,0}};
    memcpy(&key[4],piece.c,3*sizeof(float));
    auto known=mesh.gpuBodyRadius.find(key);
    float radius=0;
    if(known!=mesh.gpuBodyRadius.end())radius=known->second;
    else {
        double square=0;
        for(int block=0;block<2;block++) {
            const int first=key[block*2],last=key[block*2+1];
            if(first<0 || last<first || last>(int)mesh.tris.size())return false;
            for(int i=first;i<last;i++)for(int k=0;k<3;k++) {
                const PackVert& v=mesh.tris[i].v[k];
                const double x=(double)v.x-piece.c[0],y=(double)v.y-piece.c[1],z=(double)v.z-piece.c[2];
                const double d=x*x+y*y+z*z;
                if(!std::isfinite(d))return false;
                square=std::max(square,d);
            }
        }
        radius=(float)sqrt(square);
        if(!std::isfinite(radius))return false;
        if(mesh.gpuBodyRadius.size()<4096)mesh.gpuBodyRadius.emplace(key,radius);
    }
    /* Include transform/terrain cancellation roundoff and polygon offset. */
    radius=radius*fabsf(MODEL_SCALE)*1.001f+0.02f;
    float lo[3],hi[3];
    for(int k=0;k<3;k++) {
        if(!std::isfinite(position[k]))return false;
        lo[k]=position[k]-radius;hi[k]=position[k]+radius;
    }
    g_ebldBodyBoundsTests++;
    if(!mesh_box_outside(lo,hi))return false;
    g_ebldBodyBoundsCulled++;return true;
}

/* One piece of a mesh at a body's pose, lerped between the last two ticks: its surfaces,
   then its broken faces pushed back. `sink` lowers a sinking wreck from where it
   stopped; the slab fades where it lies. `fillY` flattens a fill to its level. */
void ebld_draw_body(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                           const EbldPiece& P, const EbldBody& B, bool sinking, float sink,
                           const EbldGL& st, float fillY)
{
    if (r[EBR_B] <= r[EBR_A] && r[EBR_RB] <= r[EBR_RA]) return;
    if (B.sunk) return;                             /* gone under the sea */
    /* (a piece in the sea sinks by itself: it is drawn where its own motion has it) */
    if (B.wet) sinking = false;
    const float a = sinking ? 0.0f : g_tickAlpha;   /* 0 under --shot and --script */
    float p[3], q[4];
    for (int c = 0; c < 3; c++) p[c] = B.pp[c] + (B.p[c] - B.pp[c]) * a;
    float d = B.pq[0] * B.q[0] + B.pq[1] * B.q[1] + B.pq[2] * B.q[2] + B.pq[3] * B.q[3];
    const float sg = d < 0.0f ? -1.0f : 1.0f;
    for (int c = 0; c < 4; c++) q[c] = B.pq[c] + (sg * B.q[c] - B.pq[c]) * a;
    eb_qnorm(q);
    if (sinking) p[1] = (P.flags & EBF_SLAB) ? B.y0 : B.y0 - sink;
    if(ebld_body_outside(mi,r,P,p,fillY))return;
    float R[9], Mx[12];
    eb_qmat(q, R);
    for (int i = 0; i < 3; i++) {
        for (int c = 0; c < 3; c++) Mx[i * 4 + c] = R[i * 3 + c];
        Mx[i * 4 + 3] = -(R[i * 3] * P.c[0] + R[i * 3 + 1] * P.c[1] + R[i * 3 + 2] * P.c[2]);
    }
    const float lift = p[1] - terrain_y(p[0], p[2]);
    const bool two = (P.flags & EBF_DOUBLE) != 0;
    if (two) ebld_gl_sides(st, true);
    const bool cacheWas = g_meshBatchRestPose;
    g_meshBatchRestPose = (B.asleep || B.pinned) && !sinking;
    g_meshFillY = fillY;
    for (int blk = 0; blk < (g_ebldNoBroken ? 1 : 2); blk++) {
        const int r0 = blk ? r[EBR_RA] : r[EBR_A], r1 = blk ? r[EBR_RB] : ebld_fa(r);
        if (r1 > r0) {
            ebld_gl_broken(st, blk == 1);
            bservice_draw(M,mi,r0,r1,0,[&](int mesh,int first,int last){
                draw_mesh(mesh, p[0], p[2], -1, pass, 0, 0.0f, E.house, 1.0f, lift, false,
                          WOBBLE_NONE, -1.0f, Mx, (size_t)first, (size_t)last);
            });
        }
        if (blk == 0) {
            ebld_gl_broken(st, false);
            ebld_draw_tail(E, M, mi, r, pass, Mx, true, p[0], p[2], lift);
        }
    }
    g_meshFillY = 3.0e38f;
    ebld_gl_broken(st, false);
    if (two) ebld_gl_sides(st, false);
    g_meshBatchRestPose = cacheWas;
}

/* A STANDING PIECE THAT MOVES (turned, looping, bent), at its pose this frame, through
   draw_mesh's extra matrix: its surfaces, its flipbook triangles with their frame, then
   its broken faces pushed back. */
void ebld_draw_moving(const EbldBld& E, const EbldModel& M, int mi, const int* r, int pass,
                             const EbldPiece& P, const float* Mx, const EbldGL& st, bool tail)
{
    const bool two = (P.flags & EBF_DOUBLE) != 0;
    if (two) ebld_gl_sides(st, true);
    ebld_draw_rest(E, mi, r[EBR_A], ebld_fa(r), pass, Mx);
    if (tail) ebld_draw_tail(E, M, mi, r, pass, Mx, false, E.wx, E.wz, 0.0f);
    ebld_gl_broken(st, true);
    if (!g_ebldNoBroken) ebld_draw_rest(E, mi, r[EBR_RA], r[EBR_RB], pass, Mx);
    ebld_gl_broken(st, false);
    if (two) ebld_gl_sides(st, false);
}

/* THE SHROUD, PRICED ONCE A BUILDING. draw_mesh darkens every vertex by the shroud where
   it stands, which is ten lookups a vertex, and a cut model has ten times the vertices of
   a whole one. Where no corner of the shroud field under the building and everything it
   can have thrown is darkened at all, every vertex would subtract nothing, so the draw is
   told to skip the lookups: the same picture, computed once instead of per vertex. */
bool ebld_shroud_clear(const EbldBld& E)
{
    if (!g_objShroud || g_shroudEditorOff) return true;
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed)) return true;
    shroud_corners_sync();
    const float r = 0.5f * (float)(E.fw > E.fh ? E.fw : E.fh) + 3.5f;
    const int x0 = (int)floorf(E.wx - r), x1 = (int)floorf(E.wx + r) + 1;
    const int z0 = (int)floorf(E.wz - r), z1 = (int)floorf(E.wz + r) + 1;
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++)
            if (shroud_corner_a(x, z) != 0.0f) return false;
    return true;
}

/* A drain, as the viewer steps it: the level falls on an ease-out curve, the body of
   liquid shrinks onto its floor, and it fades after a third of the time. A pour starts at
   once, thins as the level falls, and is gone soon after. */
void ebld_drain(const EbldBld& E, const EbldLiquid& L, float* scale, float* alpha,
                       float* fall, float* shift)
{
    const float T = L.seconds > 0.01f ? L.seconds : 0.01f;
    float t = (engine_time() - (float)E.drainTick) / 15.0f;
    if (t < 0.0f) t = 0.0f;
    float k = t / T;
    if (k > 1.0f) k = 1.0f;
    const float lvl0 = L.a, drop = L.b;
    const float flo = L.c;
    const float lvl = lvl0 - (lvl0 - drop) * (1.0f - powf(1.0f - k, 1.6f));
    float s = 1.0f;
    if (lvl0 - flo > 1e-3f) s = (lvl - flo) / (lvl0 - flo);
    if (s < 0.001f) s = 0.001f;
    *scale = s;
    /* (version 6, SHIFT: a drain with no floor is moved down by the level's drop instead) */
    if (shift) *shift = lvl - lvl0;
    float al = 1.0f - ((k - 0.35f) / 0.65f > 0.0f ? (k - 0.35f) / 0.65f : 0.0f);
    *alpha = al < 0.0f ? 0.0f : al;
    /* the pour starts at once, thins as the level falls, and is gone soon after */
    const float on = t / 0.4f < 1.0f ? t / 0.4f : 1.0f;
    float off = 1.0f - ((t - T * 0.55f) / (T * 0.55f) > 0.0f ? (t - T * 0.55f) / (T * 0.55f) : 0.0f);
    if (off < 0.0f) off = 0.0f;
    *fall = 0.9f * on * off;
}

/* How far a sinking wreck has gone: e runs 0..1 over the sink, and the depth follows it
   on a smoothstep. Both 0 until the wreck starts to sink. */
void ebld_sink(const EbldBld& E, const EbldModel& M, float now, float* e, float* sink)
{
    *e = 0.0f;
    *sink = 0.0f;
    if (!E.sinking) return;
    const float T = M.param[EBP_SINK_TIME] > 0.01f ? M.param[EBP_SINK_TIME] : 0.01f;
    float k = ((now - (float)E.blastTick) / 15.0f - M.param[EBP_SINK_AFTER]) / T;
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    *e = k;
    *sink = M.param[EBP_SINK_DEPTH] * k * k * (3.0f - 2.0f * k);
}

void ebld_overlay_begin(EbldOverlayGL& s)
{
    glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &s.env);
    glGetTexEnvfv(GL_TEXTURE_ENV, GL_ALPHA_SCALE, &s.scale);
    glGetIntegerv(GL_BLEND_SRC, &s.src);
    glGetIntegerv(GL_BLEND_DST, &s.dst);
    s.blend = glIsEnabled(GL_BLEND);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.0f);
    glTexEnvf(GL_TEXTURE_ENV, GL_ALPHA_SCALE, 4.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glAlphaFunc(GL_GREATER, 0.0f);
}

void ebld_overlay_end(const EbldOverlayGL& s)
{
    g_meshAlphaScale = 255;
    glAlphaFunc(GL_GREATER, 0.5f);
    glBlendFunc((GLenum)s.src, (GLenum)s.dst);
    if (!s.blend) glDisable(GL_BLEND);
    glTexEnvf(GL_TEXTURE_ENV, GL_ALPHA_SCALE, s.scale);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, s.env);
}

/* ONE ENTRY'S PIECES in one pass. `fading` selects the pieces below full opacity, which
   need the blended micro-pass; everything else draws in its own mode's pass. */
void ebld_draw_entry(const EbldBld& E, const EbldModel& M, int pass, bool fading,
                            bool aux, const EbldGL& st)
{
    const float now = engine_time();
    if (E.stage == EB_HELD || E.stage == EB_DAMAGED) {
        const bool dmg = (E.stage == EB_DAMAGED);
        const int mk = dmg ? EBM_CUTDMG : EBM_CUT;
        const int mi = M.mesh[mk];
        const EbldSet& S = M.set[EBS_CUT];
        const std::vector<int>& rg = M.rng[mk];
        ebld_wave_c(M, mk, now / 15.0f);         /* the flag on what stands, now */
        if (!E.standDown) {
            if (!fading) {
                g_meshFlash = g_flashOn && E.blush;
                /* glass is drawn from both sides, as the viewer draws it */
                const bool two = (pass == MODE_XLU && M.hasTwo);
                if (two) ebld_gl_sides(st, true);
                /* the pieces still standing, merged into as few runs as possible */
                ebld_draw_standing(E, S, mi, rg, pass, st, [&](size_t k) {
                    return M.liqOf[k] < 0 && !ebld_stand_moves(E, M, (int)k);
                });
                /* their flipbooks (a glowing pool, a signal chase), each with its frame */
                for (size_t k = 0; k < S.piece.size(); k++) {
                    const int* r = &rg[k * EBR];
                    if (E.cut[k].live || M.liqOf[k] >= 0 || ebld_fa(r) >= r[EBR_B]
                        || ebld_stand_moves(E, M, (int)k))
                        continue;
                    ebld_draw_tail(E, M, mi, r, pass, NULL, false, E.wx, E.wz, 0.0f);
                }
                if (two) ebld_gl_sides(st, false);
                /* the standing pieces that move: turned with their turning part, looping,
                   bent */
                for (size_t k = 0; k < S.piece.size(); k++) {
                    if (E.cut[k].live || M.liqOf[k] >= 0 || !ebld_stand_moves(E, M, (int)k))
                        continue;
                    EbXf X;
                    float Mx[12];
                    if (!ebld_stand_xf(E, M, (int)k, now, &X)) continue;
                    ebxf_mat(X, Mx);
                    if (two) ebld_gl_sides(st, true);
                    ebld_draw_moving(E, M, mi, &rg[k * EBR], pass, S.piece[k], Mx, st, true);
                    if (two) ebld_gl_sides(st, false);
                }
            }
            /* THE LIQUIDS, one run each with their own UVs: a body of water or a pool
               standing, then once broken shrinking onto its floor as it fades; a pour
               (a waterfall, a spill) only once broken, scrolling and fading; the fill at
               the owner's store, sinking once broken */
            for (size_t k = 0; k < S.piece.size(); k++) {
                const EbldPiece& P = S.piece[k];
                if (E.cut[k].live || M.liqOf[k] < 0) continue;
                const EbldLiquid& L = M.liquid[M.liqOf[k]];
                const int* r = &rg[k * EBR];
                const bool fall = (L.kind == EBL_FALL);
                if (fall && !dmg) continue;              /* nothing pours until it breaks */
                float al = 1.0f, fillY = 3.0e38f;
                const float* Mx = NULL;
                float Wm[12];
                if (L.kind == EBL_FILL) {
                    float fr = 0.0f;
                    fillY = ebld_fill_y(E, M, now, &fr);
                    if (!(fr > 0.0f)) continue;         /* empty: nothing to see */
                } else if (dmg) {
                    float wScale = 1.0f, wAlpha = 1.0f, fAlpha = 0.0f, wShift = 0.0f;
                    ebld_drain(E, L, &wScale, &wAlpha, &fAlpha, &wShift);
                    if (!fall) {
                        const float flo = L.c;
                        const bool sh = (L.flags & EBL_SHIFT) != 0;
                        const float W[12] = { 1, 0, 0, 0,
                                              0, sh ? 1.0f : wScale, 0,
                                              sh ? wShift : flo * (1.0f - wScale),
                                              0, 0, 1, 0 };
                        memcpy(Wm, W, sizeof W);
                        Mx = Wm;
                        al = wAlpha;
                    } else {
                        al = fAlpha;
                        /* a spill fed by the fill pours only while the silo holds some,
                           and only if its level stood above the spill when it broke */
                        if (L.flags & EBL_GATE) {
                            float fr = 0.0f;
                            (void)ebld_fill_y(E, M, now, &fr);
                            if (!(fr > 0.0f) || !(E.fillH0 > L.gate)) al = 0.0f;
                        }
                    }
                }
                if (al <= 0.0f) continue;
                int as = (int)(255.0f * al + 0.5f);
                if (aux) { if (as < 128) continue; as = 255; }
                else if ((as < 255) != fading) continue;
                const bool fl = g_meshFlash;
                g_meshFlash = false;
                g_meshAlphaScale = (unsigned char)as;
                ebld_gl_sides(st, (P.flags & EBF_DOUBLE) != 0);
                ebld_uv_set(M, r[EBR_TEX], fall ? (now - (float)E.drainTick) / 15.0f : -1.0f,
                            L.speed);
                g_meshFillY = fillY;
                ebld_draw_rest(E, mi, r[EBR_A], r[EBR_B], pass, Mx);
                g_meshFillY = 3.0e38f;
                ebld_uv_clear();
                ebld_gl_sides(st, false);
                g_meshAlphaScale = 255;
                g_meshFlash = fl;
            }
            g_meshFlash = false;
            /* THE DAMAGE CREEPING IN, zone by zone: the same surfaces again, blended over
               the standing ones by the zone's weight at each corner times the zone's
               progress, through a texture whose alpha is patch noise, so the soot arrives
               in patches rather than as a flat tint (ebld_overlay_begin has the state and
               the reason). Same vertices, same draw, so they win the depth test with no
               bias. Colour picture only, and only on pieces still standing.
               NOT WHILE IT BLUSHES: the surfaces under it have just been drawn white, and
               the overlay would put its textured patches back on top of them, so a struck
               side flashed white with its damage blotches still showing. The cartridge's
               own overlay whitens with the rest of the object for the same reason. */
            if (!dmg && pass == MODE_CUTOUT && !fading && !aux && !(g_flashOn && E.blush)) {
                const float a = g_tickAlpha;
                EbldOverlayGL ov;
                bool on = false;
                for (int z = 0; z < 8; z++) {
                    const float c = E.curPrev[z] + (E.cur[z] - E.curPrev[z]) * a;
                    if (c <= 0.01f) continue;
                    if (!on) { ebld_overlay_begin(ov); on = true; }
                    g_meshAlphaScale = ebld_overlay_alpha(c);
                    const std::vector<int>& og = M.rng[EBM_OVER0 + z];
                    const int omi = M.mesh[EBM_OVER0 + z];
                    ebld_wave_c(M, EBM_OVER0 + z, now / 15.0f);
                    EbldRuns orun = ebld_runs(E, omi, pass);
                    for (size_t k = 0; k < S.piece.size(); k++)
                        if (!E.cut[k].live && !ebld_stand_moves(E, M, (int)k))
                            orun.add(og[k * EBR + EBR_A], og[k * EBR + EBR_B]);
                    orun.flush();
                    /* and on the standing pieces that move, where they are now */
                    for (size_t k = 0; k < S.piece.size(); k++) {
                        if (E.cut[k].live || !ebld_stand_moves(E, M, (int)k)) continue;
                        const int o0 = og[k * EBR + EBR_A], o1 = og[k * EBR + EBR_B];
                        EbXf X;
                        float Mx[12];
                        if (o1 <= o0 || !ebld_stand_xf(E, M, (int)k, now, &X)) continue;
                        ebxf_mat(X, Mx);
                        ebld_draw_rest(E, omi, o0, o1, pass, Mx);
                    }
                }
                if (on) ebld_overlay_end(ov);
            }
        }
        /* the pieces that are off: chips, and once it breaks the loose parts */
        if (!fading) {
            /* A damaged building's detached pieces have the same ordered polygon
               state contract as wreck fragments. Keep their original piece order,
               but submit a shared stream instead of one VBO/state scope per piece. */
            MeshFragmentScope fragments(ant_perf_switch("OPENCNC3D_DAMAGED_FRAGMENT_BATCH"),
                                        &E, 16u+(unsigned)pass);
            for (size_t k = 0; k < S.piece.size(); k++) {
                if (!E.cut[k].live) continue;
                ebld_wave_body(M, mk, &rg[k * EBR], E.cut[k]);
                ebld_draw_body(E, M, mi, &rg[k * EBR], pass, S.piece[k], E.cut[k], false, 0.0f,
                               st);
            }
        }
        return;
    }
    if (E.stage == EB_WRECKED) {
        if (!E.dropped) {
            float e = 0.0f, sink = 0.0f;
            ebld_sink(E, M, now, &e, &sink);
            int as = (int)(255.0f * (1.0f - e) + 0.5f);
            bool show = as > 0;
            if (aux) { show = show && as >= 128; as = 255; }
            else if ((as < 255) != fading) show = false;
            if (show) {
                /* the shards, or with no DESTROYED set the CUT pieces in their damaged look */
                const int wm = (M.nset == EBS_N) ? EBM_WRECK : EBM_CUTDMG;
                const int mi = M.mesh[wm];
                const EbldSet& S = M.set[ebld_wreck_set(M)];
                const std::vector<int>& rg = M.rng[wm];
                /* A FADING WRECK LAYS ITS DEPTH DOWN FIRST. The micro-pass it fades in
                   writes no depth, so its two hundred shards would composite in piece
                   order rather than depth order: a shard behind drawn after one in front
                   painted over it, the ground slab (drawn late) covered everything lying
                   on it, and the ember glow that follows, testing against a depth buffer
                   with none of the wreck in it, added through every hidden broken face.
                   The pile scrambled and brightened on the tick it began to sink. So the
                   same bodies go down once into depth only, cutouts under their own alpha
                   test, and the colour is then drawn where it is nearest: the front
                   surface shows, as the viewer's transparent material draws it, and the
                   glow is hidden where the shards hide it. The translucent faces keep
                   writing no depth, as they do everywhere. Fixed function only: a colour
                   mask and a depth mask.
                   THE SLAB IS LEFT OUT OF IT. It stays where it lay and fades in place
                   rather than sinking, so its depth would outlast its picture: a slab
                   almost gone still hid the infantry and the fire drawn after it. Tested
                   but not written, it still cannot paint over a shard lying on it. The
                   shards themselves sink as they fade, so what depth they leave goes
                   into the ground with them.
                   AND ONLY WHILE IT IS AT LEAST HALF THERE, the same line the sun and
                   reflection casters draw it to (`aux` above). Past it the shards are
                   more than half sunk and their glow under half strength, and a shard
                   still writing depth at a tenth of its opacity showed as a dark cut-out
                   in the fire drawn behind it. */
                const bool prime = fading && !aux && pass != MODE_XLU && as >= 128;
                GLint depthFunc = GL_LEQUAL, alphaFunc = GL_GREATER;
                GLfloat alphaRef = 0.5f;
                GLboolean depthMask = GL_FALSE, alphaTest = GL_FALSE;
                if (prime) {
                    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
                    alphaTest = glIsEnabled(GL_ALPHA_TEST);
                    glGetIntegerv(GL_ALPHA_TEST_FUNC, &alphaFunc);
                    glGetFloatv(GL_ALPHA_TEST_REF, &alphaRef);
                    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
                    glDepthMask(GL_TRUE);
                    glDepthFunc(GL_LEQUAL);
                    if (pass == MODE_CUTOUT) {
                        glEnable(GL_ALPHA_TEST);
                        glAlphaFunc(GL_GREATER, 0.5f);
                    }
                    g_meshAlphaScale = 255;
                    {
                        MeshFragmentScope fragments(&E,0u+(unsigned)pass*4u);
                        for (size_t k = 0; k < S.piece.size() && k < E.wreck.size(); k++) {
                            if (S.piece[k].flags & (EBF_WATER | EBF_WATERFALL)) continue;
                            if ((S.piece[k].flags & EBF_SLAB) || !E.wreck[k].live) continue;
                            ebld_draw_body(E, M, mi, &rg[k * EBR], pass, S.piece[k], E.wreck[k],
                                           E.sinking, sink, st, ebld_wreck_fill(E, M, (int)k));
                        }
                    }
                    if (pass == MODE_CUTOUT) {
                        if (!alphaTest) glDisable(GL_ALPHA_TEST);
                        glAlphaFunc((GLenum)alphaFunc, alphaRef);
                    }
                    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                    glDepthMask(depthMask);
                }
                g_meshAlphaScale = (unsigned char)as;
                {
                    MeshFragmentScope fragments(&E,1u+(unsigned)pass*4u);
                    for (size_t k = 0; k < S.piece.size() && k < E.wreck.size(); k++) {
                        if (S.piece[k].flags & (EBF_WATER | EBF_WATERFALL)) continue;
                        if (!E.wreck[k].live) continue;
                        const float fy = ebld_wreck_fill(E, M, (int)k);
                        if (fy < -1.0e29f) continue;          /* an empty fill: nothing there */
                        ebld_draw_body(E, M, mi, &rg[k * EBR], pass, S.piece[k], E.wreck[k],
                                       E.sinking, sink, st, fy);
                    }
                }
                g_meshAlphaScale = 255;
                if (prime) glDepthFunc((GLenum)depthFunc);
            }
        }
        /* THE SCORCH, on the ground under it all, following the terrain vertex by
           vertex. It stays, then fades. Colour picture only. */
        if (pass == MODE_XLU && !fading && !aux) {
            const float t = (now - (float)E.blastTick) / 15.0f;
            const float fd = M.param[EBP_SCORCH_FADE] > 0.01f ? M.param[EBP_SCORCH_FADE] : 0.01f;
            float f = 1.0f - (t - M.param[EBP_SCORCH_SECONDS]) / fd;
            if (f > 1.0f) f = 1.0f;
            if (f > 0.0f) {
                g_meshAlphaScale = (unsigned char)(255.0f * f + 0.5f);
                g_meshGroundPerVertex = true;
                ebld_gl_sides(st, true);
                const int smi = M.mesh[EBM_SCORCH];
                const int n = (int)g_pack.mesh[smi].tris.size();
                /* a mark sized per footprint cell (an intact-only model's, and one borrowed
                   by a model with no DESTROYED set) is stretched to the footprint of the
                   building it lies under */
                const float Sx[12] = { (float)E.fw, 0, 0, 0,  0, 1, 0, 0,  0, 0, (float)E.fh, 0 };
                /* centred on the death's centre (version 6: a civilian building's blocked
                   cells), the footprint's centre otherwise */
                if (n > 0)
                    draw_mesh(smi, E.wx + M.param[EBP_BLAST_X] * MODEL_SCALE,
                              E.wz + M.param[EBP_BLAST_Z] * MODEL_SCALE, -1, MODE_XLU, 0, 0.0f,
                              E.house, 1.0f, 0.012f,
                              false, WOBBLE_NONE, -1.0f, ebld_scorch_cell(M) ? Sx : NULL, 0,
                              (size_t)n);
                ebld_gl_sides(st, false);
                g_meshGroundPerVertex = false;
                g_meshAlphaScale = 255;
            }
        }
    }
}

/* Every entry's pieces, from the same sites as the old shatter's draw (the opaque,
   cutout and translucent passes and the fading micro-pass) and from the sun and
   reflection casters and the relight bake, so the pieces cast shadows and are relit
   like everything else. */
/* A snag on its own entry, drawn whole through ebld_draw_object as the tree it stands
   for: a stand-in object of the tree's type on its cell, with no strength (so the snag
   model is the one drawn), settled by etree_sink. */
void etree_draw_orphan(const EbldBld& E, int pass, bool aux)
{
    if (E.model < 0 || E.model >= (int)g_ebld.size() || !g_etreeOn) return;
    if (!cell_shown(E.cx, E.cy) || shroud_cell_hidden(E.cx, E.cy)) return;
    if (!ebld_anchor_shown(E) || ebld_off_screen(E, aux)) return;
    SimObject o = SimObject();
    o.kind = K_TERRAIN;
    snprintf(o.type, sizeof o.type, "%s", E.type);
    o.cx = o.tcx = E.cx; o.cy = o.tcy = E.cy;
    o.wx = o.ex = E.wx; o.wz = o.ez = E.wz;
    o.fw = o.fh = 1;
    o.face = o.tface = -1;
    o.id = -1;
    o.str = 0; o.maxstr = 1;
    o.act = o.pips = o.maxpips = o.doing = o.dostage = o.remap = o.makecnt = -1;
    o.doorstage = o.status = o.flashme = o.group = o.nav = o.tar = -1;
    o.wobmode = -1;
    if (eterr_object_off(o)) return;
    const int mi = mesh_for(o);
    if (mi < 0) return;
    g_etreeSink = etree_sink(E, (float)engine_time());
    if (ebld_draw_object(mi, o, pass) && pass == MODE_OPAQUE && !aux) g_etreeOrphanDrawn++;
    g_etreeSink = 0.0f;
}

void ebld_draw(int pass, bool fading)
{
    if (g_ebldBld.empty()) return;
    MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_DAMAGED_ARRAY_SCOPE"));
    const bool aux = ebld_aux_pass();
    if (aux && fading) return;
    const bool rule = ebld_rule_now();
    bool began = false;
    EbldGL st;
    memset(&st, 0, sizeof st);
    for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
         it != g_ebldBld.end(); ++it) {
        const EbldBld& E = it->second;
        /* A SNAG WHOSE TREE THE ENGINE HAS DELETED: drawn here, from its own entry, in every
           pass ebld_draw is asked for, as the tree's whole model was (etree_*) */
        if (E.orphan) {
            if (!fading && rule) etree_draw_orphan(E, pass, aux);
            continue;
        }
        if (E.stage == EB_INTACT) continue;                 /* draw_object_mesh has it */
        /* switched off: the cartridge. A dying building too, once the picture is N64's or
           Classic's: it went on coming apart there in its remastered pieces. */
        if (!rule && (E.stage != EB_WRECKED || !g_fx.enabled)) continue;
        if (E.model < 0 || E.model >= (int)g_ebld.size()) continue;
        if (E.effectsOnly && (aux || fading || pass!=MODE_XLU)) continue;
        if (!ebld_meshes_ok(g_ebld[E.model]) || (!E.effectsOnly && !ebld_cut_ok(g_ebld[E.model]))
            || !ebld_anchor_shown(E) || ebld_off_screen(E, aux)) continue;
        if(E.effectsOnly) {
            const EbldModel& model=g_ebld[E.model];
            const int scorch=(int)model.param[EBP_SCORCH_TEX];
            if(scorch>=0 && !ebld_resident(g_ebld[E.model],true,(size_t)-1,(size_t)scorch))continue;
        } else if (!ebld_resident_stage(g_ebld[E.model], E.stage)) continue;
        const EbldModel& M = g_ebld[E.model];
        if (!began) { st = ebld_gl_begin(aux); began = true; }
        const bool ns = g_meshNoShroud;
        if (ebld_shroud_clear(E)) g_meshNoShroud = true;
        g_ebldNoBroken = g_m3CasterDepth && (M.flags & EBX_REST);
        ebld_draw_entry(E, M, pass, fading, aux, st);
        g_ebldNoBroken = false;
        g_meshNoShroud = ns;
    }
    if (began) ebld_gl_end(st);
    g_meshAlphaScale = 255;
    g_meshFlash = false;
}

/* THE EMBER GLOW, additively over the damaged and wrecked pieces, in the colour picture
   only and inside the scene target so the bloom sees it. Its strength flickers on two
   sines of the engine clock, phased per building, the way the viewer scrolls two
   noise layers over it. It is drawn one-sided and with the broken faces pushed back,
   exactly as the pieces it lies on were, so it meets their depth exactly. */
void ebld_draw_glow(void)
{
    if (g_ebldBld.empty() || ebld_aux_pass()) return;
    MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_DAMAGED_ARRAY_SCOPE"));
    const bool oldTransient = g_meshTransientColor;
    g_meshTransientColor = mesh_perf_switch("OPENCNC3D_MESH_GLOW_DYNAMIC");
    const bool rule = ebld_rule_now();
    GLint depthFunc = GL_LEQUAL;
    GLboolean depthMask = GL_FALSE;
    bool began = false;
    EbldGL st;
    memset(&st, 0, sizeof st);
    const float now = engine_time();
    for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
         it != g_ebldBld.end(); ++it) {
        const EbldBld& E = it->second;
        if (E.stage != EB_DAMAGED && E.stage != EB_WRECKED) continue;
        if (!rule && (E.stage == EB_DAMAGED || !g_fx.enabled)) continue;
        if (E.stage == EB_WRECKED && E.dropped) continue;
        if (E.model < 0 || E.model >= (int)g_ebld.size()) continue;
        const EbldModel& M = g_ebld[E.model];
        /* the wreck glows on the shards, or with no DESTROYED set on the CUT pieces */
        const int gx = (M.nset == EBS_N) ? EBM_GLOWX : EBM_GLOWC;
        if (!M.attached || M.mesh[gx] < 0 || M.mesh[gx] >= (int)g_pack.mesh.size()
            || M.mesh[EBM_GLOWC] < 0 || M.mesh[EBM_GLOWC] >= (int)g_pack.mesh.size())
            continue;
        if (!ebld_cut_ok(M) || !ebld_anchor_shown(E) || ebld_off_screen(E, false)
            || !ebld_resident_stage(g_ebld[E.model], E.stage))
            continue;
        if (!began) {
            began = true;
            glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
            st = ebld_gl_begin(false);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glDepthMask(GL_FALSE);
            glDepthFunc(GL_LEQUAL);
        }
        const unsigned ph = efx_hash(0x4542464Cu, (unsigned)it->first, 0u, 0u);
        const float t = now / 15.0f;
        float fl = 0.5f + 0.3f * sinf(t * 2.3f + 6.2831853f * eb_r(ph, 0))
                        + 0.2f * sinf(t * 5.7f + 6.2831853f * eb_r(ph, 1));
        if (fl < 0.0f) fl = 0.0f;
        if (fl > 1.0f) fl = 1.0f;
        float k = 0.45f + 0.55f * fl;
        const bool ns = g_meshNoShroud;
        if (ebld_shroud_clear(E)) g_meshNoShroud = true;
        if (E.stage == EB_DAMAGED) {
            const int mi = M.mesh[EBM_GLOWC];
            const EbldSet& S = M.set[EBS_CUT];
            const std::vector<int>& rg = M.rng[EBM_GLOWC];
            g_meshAlphaScale = (unsigned char)(255.0f * k + 0.5f);
            {
                MeshFragmentScope fragments(&E,2u);
                for (size_t i = 0; i < S.piece.size(); i++)
                    if (E.cut[i].live) {
                        ebld_wave_body(M, EBM_GLOWC, &rg[i * EBR], E.cut[i]);
                        ebld_draw_body(E, M, mi, &rg[i * EBR], MODE_OPAQUE, S.piece[i], E.cut[i],
                                       false, 0.0f, st);
                    }
            }
            ebld_wave_c(M, EBM_GLOWC, now / 15.0f);
            /* standing pieces are the cartridge's while it is being sold */
            if (!E.standDown) {
                ebld_draw_standing(E, S, mi, rg, MODE_OPAQUE, st, [&](size_t i) {
                    return !(S.piece[i].flags & (EBF_WATER | EBF_WATERFALL))
                        && !ebld_stand_moves(E, M, (int)i);
                });
                for (size_t i = 0; i < S.piece.size(); i++) {
                    if (E.cut[i].live || !ebld_stand_moves(E, M, (int)i)) continue;
                    EbXf X;
                    float Mx[12];
                    if (!ebld_stand_xf(E, M, (int)i, now, &X)) continue;
                    ebxf_mat(X, Mx);
                    ebld_draw_moving(E, M, mi, &rg[i * EBR], MODE_OPAQUE, S.piece[i], Mx, st,
                                     false);
                }
            }
        } else {
            float e = 0.0f, sink = 0.0f;
            ebld_sink(E, M, now, &e, &sink);
            k *= (1.0f - e);
            if (k <= 0.0f) { g_meshNoShroud = ns; continue; }
            const int mi = M.mesh[gx];
            const EbldSet& S = M.set[ebld_wreck_set(M)];
            const std::vector<int>& rg = M.rng[gx];
            g_meshAlphaScale = (unsigned char)(255.0f * k + 0.5f);
            {
                MeshFragmentScope fragments(&E,3u);
                for (size_t i = 0; i < S.piece.size() && i < E.wreck.size(); i++)
                    if (E.wreck[i].live)
                        ebld_draw_body(E, M, mi, &rg[i * EBR], MODE_OPAQUE, S.piece[i], E.wreck[i],
                                       E.sinking, sink, st);
            }
        }
        g_meshNoShroud = ns;
    }
    g_meshAlphaScale = 255;
    g_meshTransientColor = oldTransient;
    if (began) {
        ebld_gl_end(st);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(depthMask);
        glDepthFunc((GLenum)depthFunc);
    }
}

bool ebld_draw_object(int mi, const SimObject& o, int pass)
{
    if (g_raModule && !ebld_ra_ready(o)) return false;
    /* Construction owns the same geometry in colour, normals and lighting in both
       games. TD's normal pass reaches this entry directly too. */
    if (eplc_draw_object(mi, o, pass)) return true;
    /* (a terrain object, version 6: a remaster that stands whole, its idle loop playing) */
    if ((o.kind != K_BUILDING && o.kind != K_TERRAIN) || g_ebld.empty()) return false;
    /* The same tree choice gates lit, normals, shadows, reflection and charred snags. */
    if (o.kind == K_TERRAIN && o.type[0] == 'T'
        && ((o.type[1] >= '0' && o.type[1] <= '9') || ebld_packless_type(o.type))
        && !g_fx.tree3d) return false;
    const EbldBld* E = ebld_find(o);
    int m = -1;
    bool dead = false;
    if (E && E->stage == EB_WRECKED && g_fx.enabled) {
        /* LATCHED AT DEATH, as long as the picture is Enhanced's. A full model's pieces are ebld_draw's. An intact-only model
           has none, and stands whole until the engine lets the dead object go, whatever
           the switch does in between (the old shatter was already refused for it). */
        if (E->model < 0 || E->model >= (int)g_ebld.size()) return true;
        m = E->model;
        if (g_ebld[m].nset >= 2 || !ebld_meshes_ok(g_ebld[m])) return true;
        dead = true;
    } else {
        if (!ebld_rule_now()) return false;
        m = ebld_model_of(o.type);
        if (m < 0) return false;
        /* THE AUTHORED MODEL WINS where the experimental art set has one and is switched
           on (the Construction Yard's models3d/FACT.c3m): it is the opted-in look, and
           every other pass (its normals, the baked-light removal) draws it too, so the
           colour picture must not show a different model over its normals. */
        if (object_model3d(o) >= 0) return false;
        /* A REMASTERED TREE'S STAGE (etree_*): burning, or the charred snag, which is drawn
           while the engine crumbles the tree with no strength left; -2 hands the crumble of
           a type with no snag to the cartridge */
        const bool snag = o.kind == K_TERRAIN && o.str <= 0;
        if (o.kind == K_TERRAIN) {
            m = etree_draw_model(o, E, m);
            if (m < 0) return false;
        }
        /* going up, being sold, or dead without being claimed: the cartridge's orders */
        if ((o.str <= 0 && !snag) || building_constructing(o) || construction_frac(o) < 1.0f)
            return false;
        /* hurt, and not yet seen by a tick (see ebld_active): the cartridge's damaged
           model for those frames rather than this model whole */
        if (!g_raModule && !E && o.str < o.maxstr && o.kind == K_BUILDING) return false;
        /* a terrain object is drawn whole and nothing else */
        if (o.kind == K_TERRAIN && g_ebld[m].nset != 1) return false;
    }
    const bool broken = E && E->stage != EB_INTACT && !dead;
    /* in pieces, the pieces are ebld_draw's, and only the shadow plate is left here */
    if (broken && pass != MODE_SHADOW) return true;
    const bool cullBeforeResidency = mesh_perf_switch("OPENCNC3D_EBLD_CULL_BEFORE_RESIDENCY");
    const auto ensureResident = [&]() {
        if (broken && ebld_stage_residency_enabled(g_ebld[m])) return g_ebld[m].attached;
        return ebld_resident(g_ebld[m]);
    };
    if (!cullBeforeResidency && !ensureResident()) return dead;
    /* OUTSIDE THIS PASS'S VIEW, NOTHING TO DO. Every pass (the view, the sun's map, the
       sea's reflection, the normal target) walks every building, tree and prop the shroud
       shows, the
       whole map once it is explored, and each draw_mesh below already drops a piece whose
       box is outside the pass's clip (mesh_batch_outside), after building its key and
       finding it. A box round the whole building tested against the same clip first:
       the footprint either way of where it is drawn plus room for anything that
       overhangs it, from under the lowest ground to well above any roof. Outside it,
       every piece would have been dropped, so the picture is the same.
       OPENCNC3D_OBJ_CULL=0 turns it off for an A/B. */
    const bool sceneryBounds = o.kind == K_TERRAIN && eterr_preparation_cull_enabled();
    float sceneryLo[3], sceneryHi[3];
    const bool scenerySupported = sceneryBounds && eterr_preparation_supported(o, m, pass);
    const bool sceneryBounded = scenerySupported
        && eterr_preparation_bounds(o, m, pass, sceneryLo, sceneryHi);
    /* Unsupported animation retains the existing cull path. A supported pose
       whose bound fails (invalid math/allocation) prepares normally, without
       substituting an unrelated fixed-height box. */
    if (sceneryBounds && !sceneryBounded) g_eterrPrepUnsupported++;
    if (sceneryBounded && mesh_perf_switch("OPENCNC3D_OBJ_CULL")) {
        g_eterrPrepTests++;
        if (mesh_box_outside(sceneryLo, sceneryHi)) { g_eterrPrepCulled++; return true; }
    } else if (!scenerySupported && (o.kind == K_BUILDING || o.kind == K_TERRAIN)
               && mesh_perf_switch("OPENCNC3D_OBJ_CULL")) {
        const float r = (float)(o.fw > o.fh ? o.fw : o.fh) + 4.0f;
        const float lo[3] = { o.wx - r, g_terrainHBot - 2.0f, o.wz - r };
        const float hi[3] = { o.wx + r, g_terrainHTop + 12.0f, o.wz + r };
        if (mesh_box_outside(lo, hi)) return true;
    }
    if (cullBeforeResidency && !ensureResident()) return dead;
    /* AND IN THE SUN'S PASS, OUTSIDE EVERY TEXEL THE LIGHT PASS READS (fx_post.h, the
       receiver window): the same box asked whether any of it can land where a pixel
       looks. Asked after the model is made resident, so what is loaded and when is the
       same as without it. Everything below sets its own state and the brackets around
       each piece put back what they change. The only difference a building left out
       here can make is the current texture coordinate, normal and colour that a culled
       piece would have written on its way past, and every sun caster sets those before
       it reads them. */
    if (sceneryBounded && g_fxRecvArmed) {
        if (fx_recv_object_outside(sceneryLo, sceneryHi)) { g_eterrPrepCulled++; return true; }
    } else if (!scenerySupported && (o.kind == K_BUILDING || o.kind == K_TERRAIN) && g_fxRecvArmed) {
        const float r = (float)(o.fw > o.fh ? o.fw : o.fh) + 4.0f;
        const float lo[3] = { o.wx - r, g_terrainHBot - 2.0f, o.wz - r };
        const float hi[3] = { o.wx + r, g_terrainHTop + 12.0f, o.wz + r };
        if (fx_recv_object_outside(lo, hi)) return true;
    }
    /* A PASS THE MODEL HAS NO TRIANGLE OF draws nothing below: every piece reaches
       draw_mesh, which returns at its own pass test before any GL call. So such a pass is
       answered here, after every refusal above and after residency, which happen exactly
       as before. The meshes asked are the intact mesh and every one the service rig can
       draw in its place. Not the opaque pass, whose walk also records what it drew; not
       under the debug pack, which swaps meshes inside draw_mesh; and only while the
       per-draw hooks the walk would hand back are already at rest, so the state left
       behind is the walk's. The flag is still posed, as the walk would have posed it.
       OPENCNC3D_EBLD_PASS_EARLY_OUT=0 walks every piece as before. */
    if (pass != MODE_OPAQUE && pass >= 0 && pass < 32 && !debug_meshes_on()
        && g_meshFillY >= 3.0e38f && g_meshUVScaleU == 1.0f && g_meshUVScaleV == 1.0f
        && g_meshUVOffU == 0.0f && g_meshUVOffV == 0.0f
        && mesh_perf_switch("OPENCNC3D_EBLD_PASS_EARLY_OUT")) {
        const EbldModel& Q = g_ebld[m];
        const int imi = Q.mesh[EBM_INTACT];
        const unsigned bit = 1u << pass;
        const auto has = [&](int k) { return k >= 0 && k < (int)g_pack.mesh.size() && (g_pack.mesh[k].modeMask & bit); };
        bool any = imi < 0 || imi >= (int)g_pack.mesh.size() || has(imi);
        if (!any && Q.service.kind) {
            const std::map<int, BServiceMesh>::const_iterator it = Q.service.meshes.find(imi);
            if (it != Q.service.meshes.end()) {
                any = has(it->second.body);
                for (int k = 0; k < 6 && !any; k++) any = has(it->second.part[k]);
            }
        }
        if (!any) {
            /* (a broken model's walk is its shadow plate alone, and touches neither) */
            if (!broken) {
                if (!Q.wave.empty()) ebld_wave(g_ebld[m], EBM_INTACT, engine_time() / 15.0f);
                g_meshFlash = false;
                g_meshSwayT = -1.0f;
            }
            g_ebldPassEarlyOuts++;
            return true;
        }
    }
    MeshArrayScope arrays;
    const EbldModel& M = g_ebld[m];
    const int imi = M.mesh[EBM_INTACT];
    const EbldSet& S = M.set[EBS_INTACT];
    const std::vector<int>& rg = M.rng[EBM_INTACT];
    /* THE SAME ARGUMENTS THE BASE MODEL WOULD HAVE BEEN GIVEN, so the remastered model
       stands exactly where the cartridge's stood, in every pass. */
    struct Draw {
        int mi, pass, face, house, tur, wob;
        float x, z, frac, lift, at, rot;
        const EbldModel* model; int servicePhase;
        bool tree,stone;float treeMatrix[12];
        void run(int a, int b, const float* mx = NULL) const
        {
            if (b <= a) return;
            float composed[12];const float* transform=mx;
            if(tree && (g_fx.etree_height!=1.0f || g_fx.etree_width!=1.0f || g_fx.etree_vary!=0.0f || g_fx.etree_lean!=0.0f)) {
                if(mx) {
                    for(int r=0;r<3;r++)for(int c=0;c<4;c++) {
                        composed[r*4+c]=c==3?treeMatrix[r*4+3]:0.0f;
                        for(int k=0;k<3;k++)composed[r*4+c]+=treeMatrix[r*4+k]*mx[k*4+c];
                    }
                }else memcpy(composed,treeMatrix,sizeof composed);
                transform=composed;
            }
            const float gain=g_meshTreeGain;const bool stoneWas=g_meshNeutralStone;
            g_meshNeutralStone=stone;
            if(tree)g_meshTreeGain=g_fx.etree_gain;
            bservice_draw(*model,mi,a,b,servicePhase,[&](int mesh,int first,int last){
                draw_mesh(mesh, x, z, face, pass, tur, rot, house, frac, lift, false, wob, at,
                          transform, (size_t)first, (size_t)last);
            });
            g_meshTreeGain=gain;g_meshNeutralStone=stoneWas;
        }
    } D;
    D.stone=o.kind==K_TERRAIN && !strncmp(o.type,"ROCK",4) && fx_unified_lighting()
        && fx_texset_get()==FX_TEX_ENH && ebld_pack_theater()==1;
    D.tree=o.kind==K_TERRAIN&&o.type[0]=='T'&&((o.type[1]>='0'&&o.type[1]<='9')||o.type[1]=='C');
    const float variation=((float)(efx_hash(0x54524545u,(unsigned)o.cx,(unsigned)o.cy,0u)%2001u)/1000.0f-1.0f)*g_fx.etree_vary;
    const float leanAngle=(float)(efx_hash(0x4c45414eu,(unsigned)o.cx,(unsigned)o.cy,0u)%6283u)*0.001f;
    const float width=g_fx.etree_width*(1.0f+variation),height=g_fx.etree_height*(1.0f+variation);
    const float tm[12]={width,sinf(leanAngle)*g_fx.etree_lean,0,0, 0,height,0,0, 0,cosf(leanAngle)*g_fx.etree_lean,width,0};
    memcpy(D.treeMatrix,tm,sizeof tm);
    D.model=&M;D.servicePhase=bservice_phase(M.service.kind,o.doing,o.dostage,
                              o.poweroff!=0,o.str>0 && !dead);
    D.mi = imi; D.pass = pass; D.face = draw_facing(o); D.house = mesh_house(o);
    D.tur = turret_delta(o); D.wob = wobble_of(o);
    D.x = o.wx; D.z = o.wz; D.frac = dead ? 1.0f : construction_frac(o); D.lift = alt_lift(o);
    /* (a snag smoked out settles into the ground, etree_sink) */
    D.lift -= g_etreeSink;
    /* (a tree clump has no cartridge mesh, mi -1, and so no cartridge clip to follow) */
    D.at = g_raModule ? ebld_ra_clip_at(M, o) : (mi >= 0 ? object_anim_t(mi, o) : -1.0f);
    D.rot = rotor_spin(o);
    /* (a standing Weapons Factory's intact clip is its door, on the engine's door stage at
       every strength: THE WEAPONS FACTORY'S DOOR) */
    if (D.at >= 0.0f && ebld_door_at(o) >= 0.0f) D.at = ebld_door_at(o);
    /* THE GROUND-SHADOW PLATE OUTLIVES THE FIRST HIT. It is the one thing the cartridge's
       shadow pass draws, and it exists only in the intact mesh (no cut set carries shadow
       triangles), so a worn or broken building still puts it down from here, while the
       building stands. Without this it vanished on the first chip wherever the sun shadow
       is off, where the cartridge's own plate had stayed through the damage. */
    if (broken) {
        D.run(M.shadow0, M.shadow1);
        return true;
    }
    if (pass == MODE_OPAQUE && !ebld_aux_pass()) g_ebld[m].drawn++;
    /* the flag waves on the engine clock (version 5) */
    if (!M.wave.empty()) ebld_wave(g_ebld[m], EBM_INTACT, engine_time() / 15.0f);
    /* the blush covers the whole object, as the cartridge path brackets it */
    g_meshFlash = g_flashOn && o.blush != 0;
    /* A TREE'S WIND (draw_mesh, g_meshSwayT): its own clock, the engine's in seconds with a
       head start from its cell, so a stand of them does not lean in step */
    if (!M.sway.empty() && g_meshSwayOn && pass == MODE_OPAQUE && !ebld_aux_pass())
        g_ebld[m].windDrawn++;
    if (!M.sway.empty())
        g_meshSwayT = (float)wind_seconds()
                    + (float)(efx_hash(0x57494E44u, (unsigned)o.cx, (unsigned)o.cy, 0u) % 997u)
                      * 0.0371f;
    int run0 = -1, run1 = -1;
    if (pass != MODE_SHADOW)
        for (size_t k = 0; k < S.piece.size(); k++) {
            const EbldPiece& P = S.piece[k];
            const int* r = &rg[k * EBR];
            const int r0 = r[EBR_A], r1 = r[EBR_B], tx = r[EBR_TEX];
            const int mv = (k < M.moveOf.size()) ? M.moveOf[k] : -1;
            if (P.flags & EBF_WATERFALL) continue;       /* nothing pours from it intact */
            /* THE REFINERY'S GAUGE (ebld_gauge_prepare): the run up to the last lit block
               as it is, then the blocks the engine has not lit, dimmed to a dark lamp */
            if ((int)k == M.gaugePiece && r0 <= M.gaugeAt[0] && M.gaugeAt[M.gaugeN] <= r1) {
                const int lit = ebld_gauge_lit(o, M.gaugeN);
                if (pass == MODE_OPAQUE && !ebld_aux_pass()) {
                    EbldGaugeSeen& gs = g_ebldGaugeSeen[o.id];
                    gs.stage = o.dostage; gs.lit = lit; gs.n = M.gaugeN; gs.drawn++;
                }
                if (lit >= 0 && lit < M.gaugeN) {
                    if (run0 >= 0 && r0 != run1) { D.run(run0, run1); run0 = -1; }
                    D.run(run0 >= 0 ? run0 : r0, M.gaugeAt[lit]);
                    run0 = -1;
                    const float gainWas = g_meshTreeGain;
                    g_meshTreeGain = EBLD_GAUGE_OFF;
                    D.run(M.gaugeAt[lit], M.gaugeAt[M.gaugeN]);
                    g_meshTreeGain = gainWas;
                    if (M.gaugeAt[M.gaugeN] < r1) { run0 = M.gaugeAt[M.gaugeN]; run1 = r1; }
                    continue;
                }
            }
            if (!(P.flags & EBF_WATER) && !ebld_flipbook(M, tx) && mv < 0) {
                if (r1 <= r0) continue;
                if (run0 >= 0 && r0 != run1) { D.run(run0, run1); run0 = -1; }
                if (run0 < 0) run0 = r0;
                run1 = r1;
                continue;
            }
            if (run0 >= 0) { D.run(run0, run1); run0 = -1; }
            /* THE ANIMATED PIECES, one run each: a flipbook's frame through the UV hook, a
               turning or aiming part through the extra matrix, a fill through the level
               hook. Each hook is handed back straight after its run. */
            float Mx[12], fillY = 3.0e38f;
            const float* mx = NULL;
            if (mv >= 0) {
                float seen = 0.0f;
                bool show = true;
                if (M.move[mv].kind == EBV_CLIP) {
                    /* A PART OF A CLIP (version 6): the cartridge's own frame for the object,
                       or the idle loop's at the object's idle clock */
                    const EbldClip& C = M.clip[(int)M.move[mv].a[0]];
                    /* (a Hand of Nod's intact clip is its gate, which the engine has no state
                       for: it opens for each soldier trained, hand_door_open) */
                    const float at = (C.set == 0 && !C.idle && !strcmp(o.type, "HAND"))
                                     ? hand_door_open(o) * (float)(C.frames - 1) : D.at;
                    const int f = ebld_clip_frame(C, at, ebld_idle_t(engine_time(),
                                                                     E ? E->idlePhase
                                                                       : ra3d_prop_phase(o, C)));
                    EbXf X;
                    /* (a Red Alert motion played by time: blended between its frames) */
                    if (ebld_ra_motion(M) && C.set == 0 && !C.idle && at >= 0.0f)
                        ebld_clip_xf_at(C, at, (int)M.move[mv].a[1], &X);
                    else
                        ebld_clip_xf(C, f, (int)M.move[mv].a[1], &X);
                    ebxf_mat(X, Mx);
                    seen = (float)f;
                } else {
                    show = ebld_move_pose(M.move[mv], o, Mx, &fillY, &seen);
                }
                if (pass == MODE_OPAQUE && !ebld_aux_pass()) {
                    EbldPoseSeen& ps = g_ebldPoseSeen[std::make_pair(
                        (long long)smooth_key(o), (int)k)];
                    snprintf(ps.type, sizeof ps.type, "%s", o.type);
                    ps.id = o.id;
                    ps.kind = M.move[mv].kind;
                    ps.value = seen;
                }
                if (!show) continue;
                if (M.move[mv].kind != EBV_FILL) mx = Mx;
            }
            if (ebld_flipbook(M, tx)) ebld_uv_set(M, tx, -1.0f);
            g_meshFillY = fillY;
            D.run(r0, r1, mx);
            g_meshFillY = 3.0e38f;
            ebld_uv_clear();
        }
    /* and the borrowed ground-shadow plate, the only thing the shadow pass draws */
    if (run0 >= 0 && run1 == M.shadow0) {
        D.run(run0, M.shadow1);
    } else {
        if (run0 >= 0) D.run(run0, run1);
        D.run(M.shadow0, M.shadow1);
    }
    g_meshFlash = false;
    g_meshSwayT = -1.0f;
    return true;
}

bool ebld_wall_draw(int kind, int icon, float cx, float cz, int pass)
{
    if (kind < 0 || kind >= EBLD_NWALL || icon < 0 || icon > 15 || g_ebld.empty()
        || !ebld_rule_now())
        return false;
    if (kind == 5 && !ra3d_props_on()) return false;   /* (Red Alert's fence, for an A/B) */
    if (pass != MODE_OPAQUE && pass != MODE_CUTOUT) return false;
    ebld_wall_models();
    const int m = g_ebldWallModel[kind];
    if (m < 0) return false;
    /* A CELL IN PIECES is drawn by ebld_draw, from its entry: nothing whole here */
    if (!g_ebldBld.empty()) {
        std::map<long long, EbldBld>::const_iterator it =
            g_ebldBld.find(ebld_wall_key((int)floorf(cx), (int)floorf(cz)));
        if (it != g_ebldBld.end() && it->second.stage != EB_INTACT) return true;
    }
    EbldModel& M = g_ebld[m];
    if (!ebld_resident(M)) return false;
    const int* r = &M.rng[EBM_INTACT][(size_t)icon * EBR];
    if (pass == MODE_OPAQUE && !ebld_aux_pass()) M.drawn++;
    if (r[EBR_B] > r[EBR_A]) {
        const EbldWallCull cs = ebld_wall_cull_begin();     /* one-sided, as the viewer */
        draw_mesh(M.mesh[EBM_INTACT], cx, cz, -1, pass, 0, 0.0f, 0, 1.0f, g_wallLiftNow, false,
                  WOBBLE_NONE, -1.0f, NULL, (size_t)r[EBR_A], (size_t)r[EBR_B]);
        ebld_wall_cull_end(cs);
    }
    return true;
}

const char* EBLD_NRM_VS =
    "#version 120\n"
    "uniform mat4 uPose;\n"
    "varying vec3 vN,vW;varying vec2 vUV;varying float vEmit;\n"
    "void main(){vN=mat3(uPose)*gl_Normal;vW=gl_Vertex.xyz;vUV=gl_MultiTexCoord0.xy;vEmit=gl_Color.a;\n"
    "gl_ClipVertex=gl_ModelViewMatrix*gl_Vertex;gl_Position=ftransform();}\n";

const float EBLD_POSE_IDENTITY[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                              0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };

void ebld_pose_identity(GLuint p)
{
    if (!p) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    fx_glUseProgram(p);
    fx_setmat(p, "uPose", EBLD_POSE_IDENTITY);
    fx_glUseProgram((GLuint)was);
}

std::string ebld_nrm_fs(void)
{
    return std::string("#version 120\n"
        "varying vec3 vN,vW;varying vec2 vUV;varying float vEmit;\n"
        "uniform sampler2D uTex,uStoneMap;uniform int uCut,uStoneMapOn;\n"
        "uniform float uClass,uEmitClass;\n" CLOAK_DOOR_GLSL)+STONE_TBN_GLSL+
        "void main(){\n"
        "if(cloakDoorShut())discard;\n"
        "if(uCut==1&&texture2D(uTex,vUV).a<=0.5)discard;\n"
        "vec3 N=normalize(vN);if(!gl_FrontFacing)N=-N;float cls=uClass;\n"
        "if(uStoneMapOn==1){vec4 m=texture2D(uStoneMap,vUV);N=stoneNormal(N,vW,vUV,normalize(m.rgb*2.0-1.0));\n"
        "if(cls>0.86&&cls<0.89)cls=0.861+0.028*clamp((m.a-0.48)/0.42,0.0,1.0); }\n"
        "gl_FragColor=vec4(N*0.5+0.5,vEmit>0.5?uEmitClass:cls); }\n";
}

GLuint g_ebldNrmProg = 0;
bool g_ebldNrmTried = false;

GLuint ebld_nrm_prog(void)
{
    if (g_ebldNrmProg || g_ebldNrmTried) return g_ebldNrmProg;
    g_ebldNrmTried = true;
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, EBLD_NRM_VS, "ebld-normals");
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, ebld_nrm_fs().c_str(), "ebld-normals");
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "ebld: the normal target's program FAILED TO LINK\n");
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    g_ebldNrmProg = p;g_stoneMeshNormalProgram=p;
    ebld_pose_identity(p);
    return p;
}

long g_ebldNrmDraws = 0;

void ebld_draw_normals(void)
{
    MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_AUX_ARRAY_SCOPE"));
    if (g_ebld.empty() || !ebld_rule_now() || !g_ebldNrmOn) return;
    const GLuint prog = ebld_nrm_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1f(prog, "uClass", EBLD_NORMAL_CLASS);
    fx_set1f(prog, "uEmitClass", EBLD_SELFLIT_CLASS);
    const int was3 = g_m3NormalPass;
    g_m3NormalPass = 1;                       /* an auxiliary pass for every check here */
    g_meshNrmOut = 1;
    g_ebldNrmDraws = 0;
    for (int pi = 0; pi < 2; pi++) {
        const int pass = pi ? MODE_CUTOUT : MODE_OPAQUE;
        fx_set1i(prog, "uCut", pi);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || !visible(o)) continue;
            if (ebld_draw_object(mesh_for(o), o, pass)) g_ebldNrmDraws++;
        }
        ebld_draw(pass, false);
        draw_walls(pi ? WALLPASS_CUTOUT : WALLPASS_OPAQUE);
    }
    g_meshNrmOut = 0;
    g_m3NormalPass = was3;
    fx_glUseProgram((GLuint)was);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* ebldump -- the models, and every building this system holds. The event lines (hit,
   damaged, wreck, sink, gone) print as they happen, from ebld_step. */
void ebld_dump(void)
{
    /* (the models the files are: a staged wall's sixteen masks are not counted apart) */
    int attached = 0, loaded = 0;
    for (size_t i = 0; i < g_ebld.size(); i++)
        if (g_ebld[i].wallMask < 0 && g_ebld[i].stageOf < 0) {
            loaded++;
            if (g_ebld[i].attached) attached++;
        }
    if (g_raModule) {
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING) continue;
            printf("RASTRUCT|%s|id=%d|cell=%d,%d|str=%d/%d|doing=%d|door=%d|remap=%d|draw=%s\n",
                   o.type, o.id, o.cx, o.cy, o.str, o.maxstr, o.doing, o.doorstage, o.remap,
                   ebld_ra_ready(o) ? "model" : "original");
        }
    }
    /* `on` is whether the system is in force now: its switch AND the Enhanced picture */
    printf("EBLD|loaded=%d|attached=%d|on=%d|enhanced=%d\n", loaded, attached,
           ebld_rule_now() ? 1 : 0, g_fx.enabled ? 1 : 0);
    for (size_t i = 0; i < g_ebld.size(); i++) {
        const EbldModel& M = g_ebld[i];
        if (M.wallMask >= 0 || M.stageOf >= 0) continue;     /* (a tree's stage: ETREE) */
        int n[3] = { -1, -1, -1 };
        const int which[3] = { EBM_INTACT, EBM_CUT, EBM_WRECK };
        for (int k = 0; k < 3; k++)
            if (M.attached && M.mesh[which[k]] >= 0 && M.mesh[which[k]] < (int)g_pack.mesh.size())
                n[k] = (int)g_pack.mesh[M.mesh[which[k]]].tris.size();
        /* the cut's and the wreck's meshes, made at the first hit, hold every triangle of
           their set: said from the set before they are made */
        if (M.attached && !M.cutBuilt && M.nset >= 2) {
            n[1] = (int)M.set[EBS_CUT].tri.size();
            if (M.nset == EBS_N) n[2] = (int)M.set[EBS_DESTROYED].tri.size();
        }
        printf("EBLDMESH|%s%s%s|intact=%d|cut=%d|wreck=%d|pieces=%d,%d|chips=%d|tex=%d\n",
               M.type.c_str(), M.theater >= 0 ? "_" : "",
               M.theater >= 0 ? EBLD_THEATERS[M.theater % 3] : "", n[0], n[1], n[2], (int)M.set[EBS_CUT].piece.size(),
               (int)M.set[EBS_DESTROYED].piece.size(), M.nchip, (int)M.tex.size());
    }
    /* THE ART, one line a model: what kind of file it is, its moving parts and
       flipbooks, how many times the colour picture drew it whole since the last dump
       (the observer), and where its intact model lies against the cartridge model it
       stands in for, both in pack units: x from west to east, z from north to south, and
       the highest y. A wall's own piece is its straight east-west one, which is what the
       cartridge's plain wall mesh is. */
    for (size_t i = 0; i < g_ebld.size(); i++) {
        EbldModel& M = g_ebld[i];
        if (M.wallMask >= 0 || M.stageOf >= 0) continue;     /* (a tree's stage: ETREE) */
        int nk[4] = { 0, 0, 0, 0 }, nflip = 0;
        for (size_t k = 0; k < M.move.size(); k++) nk[M.move[k].kind & 3]++;
        for (size_t t = 0; t < M.tex.size(); t++) if (M.tex[t].grid > 1) nflip++;
        float b[2][5];
        for (int w = 0; w < 2; w++) {
            b[w][0] = b[w][2] = b[w][4] = -1e9f;
            b[w][1] = b[w][3] = 1e9f;
        }
        if (M.attached) {
            const EbldSet& S = M.set[EBS_INTACT];
            const bool wall = (M.flags & EBX_WALL) != 0;
            for (size_t k = 0; k < S.piece.size(); k++) {
                if (wall && k != 10) continue;
                const EbldPiece& P = S.piece[k];
                for (int t = P.tri0; t < P.tri0 + P.ntri; t++)
                    for (int q = 0; q < 3; q++) {
                        const EbldVert& v = S.tri[t].v[q];
                        if (v.x < b[0][1]) b[0][1] = v.x;
                        if (v.x > b[0][0]) b[0][0] = v.x;
                        if (v.z < b[0][3]) b[0][3] = v.z;
                        if (v.z > b[0][2]) b[0][2] = v.z;
                        if (v.y > b[0][4]) b[0][4] = v.y;
                    }
            }
            std::map<std::string, PackType>::const_iterator ct = g_pack.type.find(M.type);
            if (ct != g_pack.type.end() && ct->second.mesh >= 0
                && ct->second.mesh < (int)g_pack.mesh.size()) {
                const PackMesh& cm = g_pack.mesh[ct->second.mesh];
                for (size_t t = 0; t < cm.tris.size(); t++) {
                    if (cm.tris[t].mode == MODE_SHADOW) continue;
                    for (int q = 0; q < 3; q++) {
                        const PackVert& v = cm.tris[t].v[q];
                        if (v.x < b[1][1]) b[1][1] = v.x;
                        if (v.x > b[1][0]) b[1][0] = v.x;
                        if (v.z < b[1][3]) b[1][3] = v.z;
                        if (v.z > b[1][2]) b[1][2] = v.z;
                        if (v.y > b[1][4]) b[1][4] = v.y;
                    }
                }
            }
        }
        /* (version 6 appends: the parts its clips move, idle or not, and whether its cut
           has a loop of its own; the death's centre; the theater whose look it is) */
        printf("EBLDART|%s%s%s|v=%d|sets=%d|wall=%d|spin=%d|turret=%d|fill=%d|flipbooks=%d"
               "|emit=%d|drawn=%ld|x=%.0f,%.0f|z=%.0f,%.0f|top=%.0f|cartx=%.0f,%.0f"
               "|cartz=%.0f,%.0f|carttop=%.0f|clipparts=%d|idle=%d|cutclip=%d|blast=%.0f,%.0f"
               "|wind=%d|winddrawn=%ld\n",
               M.type.c_str(), M.theater >= 0 ? "_" : "",
               M.theater >= 0 ? EBLD_THEATERS[M.theater % 3] : "", M.version, M.nset, (M.flags & EBX_WALL) ? 1 : 0, nk[EBV_SPIN],
               nk[EBV_TURRET], nk[EBV_FILL], nflip, (int)M.emit.size(), M.drawn,
               b[0][1], b[0][0], b[0][3], b[0][2], b[0][4],
               b[1][1], b[1][0], b[1][3], b[1][2], b[1][4], nk[EBV_CLIP],
               (M.clipIntact >= 0 && M.clip[M.clipIntact].idle) ? 1 : 0,
               M.clipCut >= 0 ? (int)M.clip[M.clipCut].nparts : 0,
               M.param[EBP_BLAST_X], M.param[EBP_BLAST_Z], (int)(M.sway.size() / 6),
               M.windDrawn);
        M.drawn = 0;
        M.windDrawn = 0;
    }
    static const char* const MOVEK[4] = { "spin", "turret", "fill", "clip" };
    for (std::map<std::pair<long long, int>, EbldPoseSeen>::const_iterator it =
             g_ebldPoseSeen.begin(); it != g_ebldPoseSeen.end(); ++it)
        printf("EBLDPOSE|%s|key=%lld|id=%d|piece=%d|kind=%s|%s=%.3f\n", it->second.type,
               it->first.first, it->second.id, it->first.second, MOVEK[it->second.kind & 3],
               it->second.kind == EBV_FILL ? "level" : it->second.kind == EBV_CLIP ? "frame"
                                                                                : "deg",
               it->second.value);
    g_ebldPoseSeen.clear();
    /* THE DEATHS' EXPLOSIONS fired since the mission began and what they emitted, and the
       engine's own anims that stood down for this system's buildings, by name: those of a
       death and those of the damage */
    {
        std::string nm[2];
        for (int w = 0; w < 2; w++) {
            for (std::map<std::string, long>::const_iterator it = g_ebldAnimOffN[w].begin();
                 it != g_ebldAnimOffN[w].end(); ++it) {
                char one[48];
                snprintf(one, sizeof one, "%s%s:%ld", nm[w].empty() ? "" : ",",
                         it->first.c_str(), it->second);
                nm[w] += one;
            }
            if (nm[w].empty()) nm[w] = "none";
        }
        printf("EBLDOFF|booms=%ld|parts=%ld|chunks=%ld|lab=%d|death=%s|damage=%s|smudges=%ld\n",
               g_ebldBoomFired, g_ebldBoomParts, g_ebldBoomChunks, g_ebldBoomLab ? 1 : 0,
               nm[0].c_str(), nm[1].c_str(), g_ebldSmudgeOffN);
    }
    static const char* const STAGE[4] = { "INTACT", "HELD", "DAMAGED", "WRECKED" };
    for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
         it != g_ebldBld.end(); ++it) {
        const EbldBld& E = it->second;
        int bodies = 0, resting = 0;
        for (size_t k = 0; k < E.cut.size(); k++)
            if (E.cut[k].live) { bodies++; if (E.cut[k].asleep) resting++; }
        for (size_t k = 0; k < E.wreck.size(); k++)
            if (E.wreck[k].live) {
                bodies++;
                if (E.wreck[k].asleep || E.wreck[k].pinned || E.sinking) resting++;
            }
        printf("EBLDOBJ|%s|key=%lld|id=%d|stage=%s|str=%d|max=%d|steps=%d|chips=%d"
               "|zones=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f|bodies=%d|resting=%d\n",
               E.type, it->first, E.id, STAGE[E.stage & 3], E.str, E.maxstr, E.applied,
               E.chips, E.want[0], E.want[1], E.want[2], E.want[3], E.want[4], E.want[5],
               E.want[6], E.want[7], bodies, resting);
        /* a Hand of Nod's gate: how far it is open now and where its opening is (world
           cells), which every stage's leaves follow and a trained soldier comes out of */
        if (E.model >= 0 && E.model < (int)g_ebld.size() && ebld_hand_door(E, g_ebld[E.model])) {
            float gx = 0.0f, gz = 0.0f;
            const bool g = ebld_gate_of(g_ebld[E.model], E.wx, E.wz, &gx, &gz);
            printf("EBLDDOOR|%s|key=%lld|id=%d|stage=%s|open=%.3f|gate=%d|x=%.3f|z=%.3f\n",
                   E.type, it->first, E.id, STAGE[E.stage & 3], hand_door_at(E.id, engine_time()),
                   g ? 1 : 0, gx, gz);
        }
        if (E.boomBorn != -1)
            printf("EBLDBOOM|%s|key=%lld|born=%d|stage=%d|parts=%ld|chunks=%ld|x=%.3f|z=%.3f\n",
                   E.type, it->first, E.boomBorn, E.boomLast, E.boomParts, E.boomChunks,
                   E.boomX, E.boomZ);
        if (E.model < 0 || E.model >= (int)g_ebld.size()) continue;
        const EbldModel& M = g_ebld[E.model];
        const float now = engine_time();
        /* VERSION 6, the clips: the intact frame the cartridge shows it at (or the idle
           loop's), and once damaged the tick of the cut's own loop and where it started */
        if (M.clipIntact >= 0) {
            const EbldClip& C = M.clip[M.clipIntact];
            const int fi = ebld_clip_frame(C, E.animF, ebld_idle_t(now, E.idlePhase));
            const int tick = (E.stage == EB_DAMAGED && M.clipCut >= 0)
                           ? ebld_clip_tick(M.clip[M.clipCut], E.clipI0, E.damagedTick, now) : -1;
            printf("EBLDCLIP|%s|key=%lld|stage=%s|intact=%d|idle=%d|phase=%.3f|cut=%d|start=%d\n",
                   E.type, it->first, STAGE[E.stage & 3], fi, C.idle ? 1 : 0, E.idlePhase, tick,
                   E.stage == EB_DAMAGED ? E.clipI0 : -1);
        }
        /* A RED ALERT STRUCTURE'S DRIVEN CLIP (RA_DRIVE): the engine's state and door stage
           this tick, how far out the motion is and whether it is on its way back (or a
           loop's frame), the intact clip's frame shown, and where the motion lies in it */
        if (g_raModule && M.raDrive >= 0 && M.clipIntact >= 0) {
            static const char* const KIND[8] = { "none", "door", "ramp", "stage", "cycle", "anim", "charge", "fired" };
            /* how far the clip's parts stand moved at the frame drawn (the largest translation
               of a part, pack units: a roller door's lift) and at the motion's full extent */
            const EbldClip& C = M.clip[M.clipIntact];
            float lift = 0.0f, full = 0.0f;
            for (int pt = 0; pt < C.nparts; pt++) {
                EbXf X;
                ebld_clip_xf(C, ebld_clip_frame(C, E.animF, ebld_idle_t(now, E.idlePhase)), pt, &X);
                lift = fmaxf(lift, sqrtf(X.t[0] * X.t[0] + X.t[1] * X.t[1] + X.t[2] * X.t[2]));
                ebld_clip_xf(C, M.drvSeg[1] >= 0 ? M.drvSeg[1] : C.frames - 1, pt, &X);
                full = fmaxf(full, sqrtf(X.t[0] * X.t[0] + X.t[1] * X.t[1] + X.t[2] * X.t[2]));
            }
            printf("EBLDDRIVE|%s|key=%lld|kind=%s|sprite=%d|stage=%s|doing=%d|door=%d|out=%.3f|closing=%d"
                   "|cycle=%.2f|frame=%.2f|seg=%d,%d,%d,%d|frames=%d|lift=%.4f|full=%.4f\n", E.type, it->first,
                   KIND[RA_DRIVE[M.raDrive].kind >= 1 && RA_DRIVE[M.raDrive].kind <= 7 ? RA_DRIVE[M.raDrive].kind : 0],
                   M.drvSprite ? 1 : 0,
                   STAGE[E.stage & 3], E.serviceDoing, E.doorStage, E.drvCur,
                   E.drvClosing ? 1 : 0, E.cycCur, ebld_ra_drive_frame(E, M, 1.0f),
                   M.drvSeg[0], M.drvSeg[1], M.drvSeg[2], M.drvSeg[3],
                   M.clip[M.clipIntact].frames, lift, full);
        }
        /* THE WEAPONS FACTORY'S DOOR: the engine's door stage, the frame the door clips show
           for it, and the frames the intact and damaged clips are at (-1 none) */
        if (E.doorF >= 0.0f) {
            const int fi = M.clipIntact >= 0 ? ebld_clip_frame(M.clip[M.clipIntact], E.animF, 0.0) : -1;
            const int fc = (E.stage == EB_DAMAGED && M.clipCut >= 0)
                         ? ebld_clip_frame(M.clip[M.clipCut], E.doorF, 0.0) : -1;
            printf("EBLDWEAPDOOR|%s|key=%lld|stage=%s|door=%d|at=%.3f|intact=%d|cut=%d\n", E.type,
                   it->first, STAGE[E.stage & 3], E.doorStage, E.doorF, fi, fc);
        }
        /* a wall cell's entry: its cell, and the connection mask whose stages play it */
        if (M.wallMask >= 0)
            printf("EBLDWALL|%s|key=%lld|cell=%d,%d|mask=%d|level=%d/%d|cutchips=%d\n", E.type,
                   it->first, E.cx, E.cy, M.wallMask, E.maxstr - E.str, E.maxstr, M.nchip);
        /* THE STANDING PIECES THAT MOVE, where they are this frame: the angle their pose
           is turned by (degrees), how far their centre has moved (pack units), and for a
           looping one its try and shudder weight. */
        if ((E.stage == EB_HELD || E.stage == EB_DAMAGED) && M.nset >= 2)
            for (size_t k = 0; k < M.set[EBS_CUT].piece.size(); k++) {
                if (E.cut[k].live || !ebld_stand_moves(E, M, (int)k)) continue;
                EbXf X;
                if (!ebld_stand_xf(E, M, (int)k, now, &X)) continue;
                const EbldPiece& P = M.set[EBS_CUT].piece[k];
                float tr = (X.R[0] + X.R[4] + X.R[8] - 1.0f) * 0.5f;
                if (tr > 1.0f) tr = 1.0f;
                if (tr < -1.0f) tr = -1.0f;
                float d = 0.0f;
                for (int i = 0; i < 3; i++) {
                    const float c = X.R[i * 3] * P.c[0] + X.R[i * 3 + 1] * P.c[1]
                                  + X.R[i * 3 + 2] * P.c[2] + X.t[i] - P.c[i];
                    d += c * c;
                }
                const EbldPX& PX = M.px[k];
                const char* kind = (k < M.clipPart.size() && M.clipPart[k] >= 0
                                    && !ebld_door_loops(E, M, (int)k)) ? "clip"
                                 : ebld_loops_now(E, M, (int)k) ? "loop"
                                 : ((PX.flags & EBQ_BEND) && E.stage == EB_DAMAGED) ? "bend"
                                 : "turn";
                int tk = -1;
                float w = 0.0f;
                if (!strcmp(kind, "loop") && !PX.mo.empty()) {
                    float f;
                    EbldLoopCache c = E.lc[(size_t)M.motion0[k]];
                    for (size_t i = 0; i < PX.mo.size(); i++) {
                        float wi;
                        int ti;
                        c = E.lc[(size_t)M.motion0[k] + i];
                        ebld_loop_value(PX.mo[i], ebld_loop_T(E, M, (int)k, now),
                                        (double)PX.seed + (double)i * 17.0, &c, &f, &wi, &ti);
                        if (ti > tk) tk = ti;
                        if (wi > w) w = wi;
                    }
                }
                printf("EBLDMOVE|%s|key=%lld|piece=%s|kind=%s|deg=%.3f|moved=%.2f|try=%d"
                       "|weight=%.3f\n", E.type, it->first, P.name, kind,
                       acosf(tr) * (180.0f / EBLD_PI), sqrtf(d), tk, w);
            }
        /* THE EMITTERS, what each has given off on this building so far */
        for (size_t e = 0; e < E.es.size() && e < M.emit.size(); e++) {
            const EbldEmit& em = M.emit[e];
            static const char* const SRC[7] = { "steam", "embers", "smoke", "fire", "sparks",
                                                "glow", "ion" };
            printf("EBLDEMIT|%s|key=%lld|e=%d|src=%s|state=%d|piece=%s|flags=%d|spawned=%ld"
                   "|bursts=%d\n", E.type, it->first, (int)e, SRC[em.src % 7], em.state,
                   em.piece >= 0 ? M.set[EBS_CUT].piece[em.piece].name : "-", em.eflags,
                   E.es[e].spawned, E.es[e].nburst);
        }
        /* THE LIQUIDS: how far a drain has gone (0..1 of its time), and the fill's level */
        if (M.nset >= 2)
            for (size_t i = 0; i < M.liquid.size(); i++) {
                const EbldLiquid& L = M.liquid[i];
                static const char* const LK[3] = { "drain", "fall", "fill" };
                float k = 0.0f, fr = 0.0f, y = 0.0f;
                if (E.stage == EB_DAMAGED) {
                    k = ((now - (float)E.drainTick) / 15.0f) / (L.seconds > 0.01f ? L.seconds : 0.01f);
                    if (k > 1.0f) k = 1.0f;
                }
                if (L.kind == EBL_FILL) y = ebld_fill_y(E, M, now, &fr);
                /* how opaque it is drawn now: a drain's surface, a pour (with its gate) */
                float shown = (L.kind == EBL_FALL) ? 0.0f : 1.0f;
                if (E.stage == EB_DAMAGED && L.kind != EBL_FILL) {
                    float sc = 1.0f, al = 1.0f, fa = 0.0f;
                    ebld_drain(E, L, &sc, &al, &fa);
                    shown = (L.kind == EBL_FALL) ? fa : al;
                    if (L.kind == EBL_FALL && (L.flags & EBL_GATE)) {
                        float f2 = 0.0f;
                        (void)ebld_fill_y(E, M, now, &f2);
                        if (!(f2 > 0.0f) || !(E.fillH0 > L.gate)) shown = 0.0f;
                    }
                }
                printf("EBLDLIQ|%s|key=%lld|piece=%s|kind=%s|drained=%.3f|fill=%.3f|level=%.1f"
                       "|shown=%.3f\n", E.type, it->first, M.set[EBS_CUT].piece[L.piece].name,
                       LK[L.kind % 3], k, fr, y, shown);
            }
    }
    printf("EBLDLIGHT|lights=%d\n", (int)g_ebldLights.size());
    /* VERSION 5: the normal target's draw (whole buildings it drew last frame) and the
       waves (how many triangles move, and the time each mesh was last posed at) */
    printf("EBLDNRM|on=%d|objects=%ld\n", (ebld_rule_now() && g_ebldNrmOn) ? 1 : 0,
           g_ebldNrmDraws);
    for (size_t i = 0; i < g_ebld.size(); i++) {
        const EbldModel& M = g_ebld[i];
        if (M.wave.empty() || M.wallMask >= 0) continue;
        printf("EBLDWAVE|%s|waves=%d|tris=%d,%d|posed=%.3f,%.3f\n", M.type.c_str(),
               (int)M.wave.size(), (int)M.waveT[0].size(), (int)M.waveT[1].size(),
               M.wavePosed[EBM_INTACT] > -1.0e29f ? M.wavePosed[EBM_INTACT] : -1.0f,
               M.wavePosed[EBM_CUT] > -1.0e29f ? M.wavePosed[EBM_CUT] : -1.0f);
    }
    fflush(stdout);
}

/* ebldbodies -- every moving piece, one line each, for judging the physics from numbers:
   where it is (world cells), how far it lies from the building's anchor, how high its
   lowest contact point sits above the ground under that point (negative is into the
   ground), which way its outer surface faces (the world y of its first surface
   triangle's normal: +1 face up, -1 face down), and whether it is asleep. */
void ebld_dump_bodies(void)
{
    for (std::map<long long, EbldBld>::const_iterator it = g_ebldBld.begin();
         it != g_ebldBld.end(); ++it) {
        const EbldBld& E = it->second;
        if (E.model < 0 || E.model >= (int)g_ebld.size()) continue;
        const EbldModel& M = g_ebld[E.model];
        for (int s = 0; s < 2; s++) {
            const std::vector<EbldBody>& V = s ? E.wreck : E.cut;
            const EbldSet& S = M.set[s ? ebld_wreck_set(M) : EBS_CUT];
            for (size_t k = 0; k < V.size() && k < S.piece.size(); k++) {
                const EbldBody& B = V[k];
                if (!B.live) continue;
                const EbldPiece& P = S.piece[k];
                float R[9];
                eb_qmat(B.q, R);
                float low = 1e9f, bottom = 1e9f;
                const int nh = P.nhull > 0 ? P.nhull : 1;
                for (int h = 0; h < nh; h++) {
                    float hp[3] = { 0.0f, 0.0f, 0.0f }, r[3];
                    if (P.nhull > 0)
                        for (int c = 0; c < 3; c++) hp[c] = P.hull[h][c] * MODEL_SCALE;
                    eb_mulv(R, hp, r);
                    const float gap = B.p[1] + r[1] - efx_ground(B.p[0] + r[0], B.p[2] + r[2]);
                    if (gap < low) low = gap;
                    if (B.p[1] + r[1] < bottom) bottom = B.p[1] + r[1];
                }
                float up = 0.0f;
                for (int t = P.tri0; t < P.tri0 + P.ntri; t++) {
                    const EbldTri& T = S.tri[t];
                    if (T.kind != 0) continue;
                    const EbldVert *v0 = &T.v[0], *v1 = &T.v[1], *v2 = &T.v[2];
                    const float a[3] = { v1->x - v0->x, v1->y - v0->y, v1->z - v0->z };
                    const float b[3] = { v2->x - v0->x, v2->y - v0->y, v2->z - v0->z };
                    float n[3], wn[3];
                    eb_cross(a, b, n);
                    const float L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    if (L < 1e-6f) continue;
                    for (int c = 0; c < 3; c++) n[c] /= L;
                    eb_mulv(R, n, wn);
                    up = wn[1];
                    break;
                }
                const float dx = B.p[0] - E.wx, dz = B.p[2] - E.wz;
                printf("EBLDBODY|key=%lld|set=%s|piece=%s|at=%.3f,%.3f,%.3f|dist=%.3f|low=%.4f"
                       "|bottom=%.4f|ground=%.4f|up=%.2f|v=%.3f|asleep=%d|pinned=%d\n",
                       it->first, s ? "wreck" : "cut", P.name, B.p[0], B.p[1], B.p[2],
                       sqrtf(dx * dx + dz * dz), low, bottom, efx_ground(B.p[0], B.p[2]), up,
                       sqrtf(B.v[0] * B.v[0] + B.v[1] * B.v[1] + B.v[2] * B.v[2]),
                       B.asleep ? 1 : 0, B.pinned ? 1 : 0);
            }
        }
    }
    fflush(stdout);
}

void bservice_dump(void)
{
    for(size_t i=0;i<g_objects.size();i++){
        const SimObject& o=g_objects[i];const int m=ebld_model_of(o.type);
        if(m<0 || !g_ebld[m].service.kind)continue;
        const EbldModel& M=g_ebld[m];const int phase=bservice_phase(M.service.kind,o.doing,
            o.dostage,o.poweroff!=0,o.str>0);
        printf("BSERVICE|%s|id=%d|house=%s|doing=%d|stage=%d|poweroff=%d|phase=%d|str=%d/%d\n",
               o.type,o.id,o.house,o.doing,o.dostage,o.poweroff,phase,o.str,o.maxstr);
    }
}
