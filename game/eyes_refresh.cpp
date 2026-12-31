/* eyes_refresh.cpp -- reading the world from the engine, once every tick.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

unsigned char g_bldDeadTtl[C3D_MAP_MAX * C3D_MAP_MAX];
bool  g_bldCellInit = false;

int dead_house_at(int cx, int cy)
{
    if (cx < 0 || cx >= g_gridW || cy < 0 || cy >= g_gridH)
        return -1;
    const int i = cy * g_gridW + cx;
    if (g_bldDeadTtl[i])
        return (int)g_bldDeadHouse[i];       /* a dead building owns its footprint */
    /* else the unit that VANISHED nearest this cell within the last few ticks */
    float best = 2.0f * 2.0f;
    int house = -1;
    for (size_t k = 0; k < g_vanished.size(); k++) {
        const float dx = g_vanished[k].wx - ((float)cx + 0.5f);
        const float dz = g_vanished[k].wz - ((float)cy + 0.5f);
        const float d2 = dx * dx + dz * dz;
        if (d2 < best) { best = d2; house = g_vanished[k].house; }
    }
    return house;
}

/* Called once per dump, after the new footprint map is built. */
void bld_footprints_age(void)
{
    for (int i = 0; i < g_gridW * g_gridH; i++) {
        const int now = g_bldCellNow[i];
        if (now >= 0) {
            /* Covered RIGHT NOW: keep the claim fresh. The engine spawns a building's
               death explosions on the same tick it marks the building destroyed, while
               the object is still in the heap, so a rule of "gone since last tick" fires
               a tick too late and every turret's rubble came out vehicle-coloured. */
            g_bldDeadKey[i] = now;
            g_bldDeadHouse[i] = g_bldCellHouseNow[i];
            g_bldDeadTtl[i] = BLD_DEAD_TTL;
        } else if (g_bldDeadTtl[i]) {
            g_bldDeadTtl[i]--;                 /* and for a few ticks after it goes */
        }
    }
}

/* Does this building wear a bib whose lower half lands on the row BELOW its footprint?
   Asked of the DUMP rather than of a table of type names: the brain prints one SMUDGE|
   line per cell, a bib is SmudgeType 12..14 (the same test draw_smudges makes), and the
   engine puts the apron's own top-left at the footprint's LAST row, so the apron's second
   row is always z0 + fh. g_smudges is complete when this is asked: refresh_objects parses
   the whole dump before it calls the rebuild below. */
bool bib_row_below(int x0, int z0, int fw, int fh)
{
    for (size_t i = 0; i < g_smudges.size(); i++) {
        const SmudgeCell& s = g_smudges[i];
        if (s.type >= 12 && (int)s.y == z0 + fh && (int)s.x >= x0 && (int)s.x < x0 + fw)
            return true;
    }
    return false;
}

/* Rebuild the pad overlay from the live building list. Cheap (a few hundred byte
   writes), idempotent, and derived only from RAW corners -- a pad that fed on the
   padded height would creep upward one unit per tick. When the map changes the
   terrain's baked light and tint no longer describe the surface, so they are
   invalidated and rebuilt on the next draw. */
void terrain_pads_rebuild(void)
{
    if (g_pack.corner.empty())
        return;
    /* Compare complete inputs, not a lossy hash: unchanged refreshes do no
       footprint closure or pad painting. Raw corners cover editor writes too. */
    static std::vector<int> previous, input;
    static std::vector<unsigned char> corners;
    input.clear(); input.push_back((int)g_groundGen); input.push_back(g_gridW);
    input.push_back(g_gridH); input.push_back(g_flatPads?1:0);
    for (const auto& o : g_objects) if (o.kind==K_BUILDING && !o.limbo) {
        input.push_back(o.cx); input.push_back(o.cy); input.push_back(o.fw); input.push_back(o.fh);
    }
    input.push_back(-2147483647);
    for (const auto& sc : g_smudges) if (sc.type>=12) {
        input.push_back((int)sc.x); input.push_back((int)sc.y);
    }
    if (input==previous && corners==g_pack.corner) return;
    previous=input; corners=g_pack.corner;
    static unsigned char prevH[C3D_CORN_MAX * C3D_CORN_MAX], prevOn[C3D_CORN_MAX * C3D_CORN_MAX];
    memcpy(prevH, g_padH, sizeof prevH);
    memcpy(prevOn, g_padOn, sizeof prevOn);
    memset(g_padH, 0, sizeof g_padH);
    memset(g_padOn, 0, sizeof g_padOn);
    memset(g_padFoot, 0, sizeof g_padFoot);
    int nbld = 0, worst = 0;
    static std::vector<FoundationPad> pads; pads.clear();
    if (g_flatPads) {
        /* Measure raw footprints first; touching foundations share a smooth platform. */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || o.limbo)
                continue;
            FoundationPad p;
            p.w = o.fw > 0 ? o.fw : 1; p.h = o.fh > 0 ? o.fh : 1;
            p.x = o.cx; p.z = o.cy;
            unsigned char top = 0, bot = 255;
            for (int dz = 0; dz <= p.h; dz++)
                for (int dx = 0; dx <= p.w; dx++) {
                    const int cx = p.x + dx, cz = p.z + dz;
                    if (cx < 0 || cx > g_gridW || cz < 0 || cz > g_gridH) continue;
                    const unsigned char h = g_pack.corner[cz * (g_gridW + 1) + cx];
                    if (h > top) top = h;
                    if (h < bot) bot = h;
                }
            nbld++;
            if (bot <= top && (int)(top - bot) > worst) worst = (int)(top - bot);
            /* Keep the apron claim as metadata. Its exposed ground now follows
               the shared, smoothly blended height field rather than a flat shelf.
               Only the original footprint determines a platform's source level. */
            p.rows = bib_row_below(p.x, p.z, p.w, p.h) ? p.h + 1 : p.h;
            p.top = top;
            pads.push_back(p);
        }
    }
    const std::vector<unsigned char> oldCell=g_foundations.cell,oldKind=g_foundations.kind;
    g_foundations.build(g_gridW,g_gridH,g_pack.corner.data(),pads);
    g_foundationGen=g_groundGen;
    memcpy(g_padH,g_foundations.corner.data(),g_foundations.corner.size());
    memcpy(g_padOn,g_foundations.on.data(),g_foundations.on.size());
    memcpy(g_padFoot,g_foundations.foot.data(),g_foundations.foot.size());
    if (memcmp(prevH, g_padH, sizeof prevH) || memcmp(prevOn, g_padOn, sizeof prevOn)
        || oldCell!=g_foundations.cell || oldKind!=g_foundations.kind) {
        /* ANYTHING HOLDING GROUND HEIGHTS IS NOW STALE. A pad is the only thing that moves
           the ground after a map loads, so this counter is what a cache of terrain heights
           can watch instead of recomputing itself on the chance that something changed. */
        g_padEpoch++;
        /* NO g_shadeReady = false here. The pad does not reach terrain_shade_calc (see
           the note there), so the baked light and tint still describe the cartridge's
           own surface and do not need rebuilding when a building goes up. */
        int lev = 0;
        for (int k = 0; k < (g_gridW + 1) * (g_gridH + 1); k++)
            if (g_padOn[k] && g_padH[k] != g_pack.corner[k])
                lev++;
        printf("PAD|buildings=%d|corners-raised=%d|worst-spread=%d\n", nbld, lev, worst);
        fflush(stdout);
    }
}

float mesh_deck_y(int mi)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    float bestArea = 0.0f, bestY = 0.0f;
    for (size_t i = 0; i < tris.size(); i++) {
        const PackTri& t = tris[i];
        if (t.mode == MODE_SHADOW || t.mode == MODE_XLU)
            continue;
        const float y = t.v[0].y;
        if (fabsf(t.v[1].y - y) > 0.01f || fabsf(t.v[2].y - y) > 0.01f)
            continue;                                   /* not a horizontal face */
        const float area = fabsf((t.v[1].x - t.v[0].x) * (t.v[2].z - t.v[0].z)
                               - (t.v[2].x - t.v[0].x) * (t.v[1].z - t.v[0].z));
        if (area > bestArea) { bestArea = area; bestY = y; }
    }
    return bestY * MODEL_SCALE;
}

float mesh_roof_y(int mi)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    float bestY = 0.0f;
    bool  found = false;
    std::vector<float> ys;
    ys.reserve(tris.size() * 3);
    for (size_t i = 0; i < tris.size(); i++) {
        const PackTri& t = tris[i];
        if (t.mode == MODE_SHADOW || t.mode == MODE_XLU)
            continue;
        for (int v = 0; v < 3; v++) ys.push_back(t.v[v].y);
        const float y = t.v[0].y;
        if (fabsf(t.v[1].y - y) > 0.01f || fabsf(t.v[2].y - y) > 0.01f)
            continue;                                   /* not a horizontal face */
        const float area = fabsf((t.v[1].x - t.v[0].x) * (t.v[2].z - t.v[0].z)
                               - (t.v[2].x - t.v[0].x) * (t.v[1].z - t.v[0].z));
        if (area <= MESH_ROOF_MIN_AREA2)
            continue;
        if (!found || y > bestY) { bestY = y; found = true; }
    }
    if (!found && !ys.empty()) {
        std::sort(ys.begin(), ys.end());
        size_t k = (size_t)((float)ys.size() * 0.9f);
        if (k >= ys.size()) k = ys.size() - 1;
        bestY = ys[k];
    }
    return bestY * MODEL_SCALE;
}

/* WHERE A MODEL'S SOLID BODY STARTS, in cells above its anchor: the lowest vertex among
   its opaque faces. The repair wrench's slab is modelled floating 0.099 cell above its
   own anchor (mesh y 101 of a 168 tall box; the only thing at y=0 is its cutout ground
   marker), so a lift that wants the slab's UNDERSIDE a known distance above a roof has
   to know this number, and it is read off the mesh rather than written down. */
float mesh_body_base_y(int mi)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    float low = 0.0f;
    bool  found = false;
    for (size_t i = 0; i < tris.size(); i++) {
        const PackTri& t = tris[i];
        if (t.mode != MODE_OPAQUE)
            continue;
        for (int v = 0; v < 3; v++)
            if (!found || t.v[v].y < low) { low = t.v[v].y; found = true; }
    }
    return found ? low * MODEL_SCALE : 0.0f;
}

int g_cashPrev = -1;
int g_cashLastStep = 0;
int g_cashUp = 0, g_cashDown = 0, g_cashNoVoice = 0, g_cashSilent = 0;

void cash_tick(void)
{
    if (!g_sbState.valid) { g_cashPrev = -1; return; }
    const int cur = g_sbState.creditsCounter;
    if (g_cashPrev >= 0 && cur != g_cashPrev && g_fx.cash_tick) {
        const bool up = cur > g_cashPrev;
        const char* name = g_raModule ? (up ? "CASHUP1" : "CASHDN1")
                                      : (up ? "TONE15" : "TONE16");
        const int gain = g_raModule ? RA_CASH_TICK_GAIN : CASH_TICK_GAIN;
        g_cashLastStep = cur - g_cashPrev;
        const int h = g_raModule
            ? cnc_audio_play_named(g_au, up ? "CASHUP1.AUD" : "CASHDN1.AUD",
                                   MIX_BUS_FX, gain, 0, 10)
            : cnc_audio_on_ui_effect(g_au, up ? CASH_TICK_VOC_UP : CASH_TICK_VOC_DOWN,
                                     gain);
        if (h >= 0) { if (up) g_cashUp++; else g_cashDown++; }
        else if (h == CNC_SFX_NOVOICE) g_cashNoVoice++;
        else if (h != CNC_SFX_DUPLICATE) g_cashSilent++;
        /* FOUR OUTCOMES. "dropped-novoice" is the mixer refusing a voice to the lowest
           priority in the table; a headless run with nothing draining the mixer shows it
           after the pool fills, a run with a device or a WAV sink almost never does.
           SILENT stays reserved for a clip the disc does not have, which is what the
           sound gates count. */
        if (g_dumpsound)
            printf("SOUND|cash|%s|from=%d|to=%d|step=%+d|gain=%d|%s\n",
                   name, g_cashPrev, cur, cur - g_cashPrev, gain,
                   h == CNC_SFX_DUPLICATE ? "dropped-duplicate"
                   : h == CNC_SFX_NOVOICE ? "dropped-novoice"
                                          : (h >= 0 ? "played" : "SILENT"));
    }
    g_cashPrev = cur;
}

long g_efxAirShotsMade = 0, g_efxAirDrawn = 0;

void efx_air_shots(int frameno)
{
    for (size_t i = 0; i < g_efxFiresNow.size(); i++) {
        const EfxFire& f = g_efxFiresNow[i];
        const SimObject* by = NULL;
        for (size_t k = 0; k < g_objects.size() && !by; k++)
            if (g_objects[k].kind == K_AIRCRAFT && g_objects[k].id == f.id
                && !strcmp(g_objects[k].type, f.type))
                by = &g_objects[k];
        if (!by || by->alt <= 0) continue;
        EfxAirShot a;
        a.frame = frameno;
        a.shift = (float)by->alt / 24.0f;
        a.fx = f.wx; a.fz = f.wz;
        a.lift0 = alt_lift(*by) - 0.05f;
        if (a.lift0 < 0.0f) a.lift0 = 0.0f;
        a.lift1 = 0.12f;
        a.tx = a.tz = NAN;
        if (by->tar >= 0) {
            const int tc = by->tar;
            a.tx = (float)(tc % g_brainStride) + 0.5f;
            a.tz = (float)(tc / g_brainStride) + 0.5f;
            /* a craft in the air over that cell is the target: arrive at its height */
            for (size_t k = 0; k < g_objects.size(); k++)
                if (g_objects[k].kind == K_AIRCRAFT && g_objects[k].alt > 0
                    && g_objects[k].cx + g_objects[k].cy * g_brainStride == tc)
                    a.lift1 = alt_lift(g_objects[k]);
        }
        a.seen = false;
        g_efxAirShots[f.bullet] = a;
        g_efxAirShotsMade++;
    }
    for (std::map<int, EfxAirShot>::iterator it = g_efxAirShots.begin(); it != g_efxAirShots.end(); ) {
        EfxBullet* b = NULL;
        for (size_t k = 0; k < g_efxBullets.size() && !b; k++)
            if (g_efxBullets[k].id == it->first) b = &g_efxBullets[k];
        EfxAirShot& a = it->second;
        if (!b) {
            /* gone (or not yet in a dump): forgotten once it has flown, or stale */
            if (a.seen || frameno - a.frame > 4) { g_efxAirShots.erase(it++); continue; }
            ++it;
            continue;
        }
        a.seen = true;
        float tx = a.tx, tz = a.tz;
        if (!std::isnan(b->tx) && !std::isnan(b->tz)) { tx = b->tx; tz = b->tz; }
        float u;
        if (!std::isnan(tx)) {
            const float D = hypotf(tx - a.fx, tz - a.fz);
            const float d = hypotf(tx - b->ewx, tz - b->ewz);
            u = D > 0.05f ? 1.0f - d / D : 1.0f;
        } else {
            u = (float)(frameno - a.frame) / (float)EFX_AIR_EASE;
        }
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
        const float w = 1.0f - u;
        b->wx = b->ewx;
        b->wz = b->ewz + a.shift * w;
        const float lift = a.lift0 * w + a.lift1 * u;
        b->alt = (int)lroundf(lift * 256.0f);
        if (b->alt < 1) b->alt = 1;
        g_efxAirDrawn++;
        ++it;
    }
}

void refresh_objects(void)
{
    /* The sidebar mirror is refreshed on the same heartbeat as the object list, so a
       frame never shows a build queue from one tick and a map from another. */
    sb_poll();
    /* The credit tick reads the poll just taken. Here and not in the tick loops, because
       every path that advances the engine ends in this function once per tick. */
    cash_tick();
    /* The shroud snapshot rides the same heartbeat, for the same reason. */
    if (g_shroudOn)
        shroud_fetch(BrainGetState);
    if (!BrainDump)
        return;
    g_objects.clear(); ++g_liveryObjectRevision;
    g_tib.clear();
    g_crates.clear();   /* refilled every dump, exactly like g_tib */
    g_fields.clear();
    g_smudges.clear();
    /* Cleared EVERY dump: the brain re-emits one WALL| line per cell every time, so a
       list that survived a dump would draw every wall N times over. */
    g_walls.clear();
    /* Same contract for the deck: rebuilt from scratch every dump. */
    g_riders.clear();
    g_cargoLinks.clear();
    efx_begin();
    /* Last tick's footprints become the reference; this tick's are rebuilt below. */
    if (!g_bldCellInit) {
        /* The FULL ceiling, not the live extent: this is the once-per-mission wipe,
           and a smaller next map must never inherit claims through a stride change. */
        for (int i = 0; i < C3D_MAP_MAX * C3D_MAP_MAX; i++) {
            g_bldCellNow[i] = -1; g_bldDeadKey[i] = -1;
            g_bldCellHouseNow[i] = -1; g_bldDeadHouse[i] = -1;
        }
        memset(g_bldDeadTtl, 0, sizeof(g_bldDeadTtl));
        g_bldCellInit = true;
    }
    memcpy(g_bldCellPrev, g_bldCellNow, sizeof(g_bldCellPrev));
    for (int i = 0; i < g_gridW * g_gridH; i++) {
        g_bldCellNow[i] = -1;
        g_bldCellHouseNow[i] = -1;
        g_bldOccNow[i] = 0;
    }
    /* age the vanished-unit records; the death anim bursts for ~8 ticks */
    for (size_t k = g_vanished.size(); k-- > 0; ) {
        if (--g_vanished[k].ttl == 0)
            g_vanished.erase(g_vanished.begin() + (long)k);
    }

    if (!world_snapshot_begin())
        return;
    /* ROOM FOR THE LONGEST OBJ LINE WITH SPARE. A line longer than the buffer is read as
       two, and every field past the cut (act= is last) then reads as its default.
       Measured: 481 characters for a Tiberian Dawn tank and 486 for a Red Alert one, where
       the old buffer held 511, and a long target or cell number adds digits to each of
       several fields. */
    char line[1024];
    int frameno = g_engineFrame;
    while (world_snapshot_line(line, sizeof(line))) {
        if (!strncmp(line, "OBJDUMP-END", 11)) {
            const char* fr = strstr(line, "frame=");
            if (fr) frameno = atoi(fr + 6);
            continue;
        }
        if (!strncmp(line, "HOUSE|", 6)) {
            /* HOUSE|BadGuy|credits=0|human=1|player=1|units=12|buildings=0
                    |tiberium=..|capacity=..  */
            char* nl2 = strpbrk(line, "\r\n");
            if (nl2) *nl2 = 0;
            char* hf[16];
            const int hn = split_pipes(line, hf, 16);
            if (hn >= 5 && field(hf, hn, "player", 0) == 1) {
                snprintf(g_playerHouse, sizeof(g_playerHouse), "%s", hf[1]);
                g_playerCredits = field(hf, hn, "credits", 0);
            }
            /* EVERY house's store, not just the player's: a silo belongs to whoever owns
               it and reads ITS house's tiberium. The brain has printed these two since
               the HOUSE line existed and the renderer threw them away; that is the whole
               reason the silo strip ran on a timer. The join key is
               HouseTypeClass::IniName, which is the same string SimObject::house holds. */
            if (hn >= 2) {
                HouseStore hs;
                hs.tiberium  = field(hf, hn, "tiberium", -1);
                hs.capacity  = field(hf, hn, "capacity", -1);
                hs.credits   = field(hf, hn, "credits", 0);
                hs.units     = field(hf, hn, "units", 0);
                hs.buildings = field(hf, hn, "buildings", 0);
                g_houseStore[std::string(hf[1])] = hs;
            }
            continue;
        }
        if (!strncmp(line, "EFX|", 4)) {
            efx_parse_line(line);
            continue;
        }
        if (!strncmp(line, "TIB|", 4)) {
            /* TIB|x|y|kind|stage -- one line per tiberium cell, engine truth. */
            int tx, ty, tk, ts;
            if (sscanf(line + 4, "%d|%d|%d|%d", &tx, &ty, &tk, &ts) == 4) {
                TibCell tc;
                tc.x = (short)tx; tc.y = (short)ty;
                tc.kind = (unsigned char)tk; tc.stage = (unsigned char)ts;
                g_tib.push_back(tc);
            }
            continue;
        }
        if (!strncmp(line, "CRATE|", 6)) {
            /* CRATE|x|y|steel -- one line per crate cell, engine truth. */
            int cx, cy, cs;
            if (sscanf(line + 6, "%d|%d|%d", &cx, &cy, &cs) == 3) {
                CrateCell cc;
                cc.x = (short)cx; cc.y = (short)cy;
                cc.steel = (unsigned char)(cs ? 1 : 0);
                g_crates.push_back(cc);
            }
            continue;
        }
        if (!strncmp(line, "FIELD|", 6)) {
            /* FIELD|x|y|name|kind -- one line per field overlay cell, engine truth.
               The name is for people reading a log; kind is what is used. */
            int fx, fy, fk;
            char fname[16];
            if (sscanf(line + 6, "%d|%d|%15[^|]|%d", &fx, &fy, fname, &fk) == 4
                && fk >= 0 && fk <= 6) {
                FieldCell fc;
                fc.x = (short)fx; fc.y = (short)fy;
                fc.kind = (unsigned char)fk;
                g_fields.push_back(fc);
            }
            continue;
        }
        if (!strncmp(line, "SMUDGE|", 7)) {
            /* SMUDGE|x|y|type|data -- one line per cell carrying a scorch, a crater or
               a piece of a building's apron. type is SmudgeType 0..14 and data is the
               console's frame, both verbatim; the art mapping is smudge_mod.h's. */
            int sx, sy, st, sd;
            if (sscanf(line + 7, "%d|%d|%d|%d", &sx, &sy, &st, &sd) == 4
                && st >= 0 && st < 15 && sd >= 0) {
                SmudgeCell sc;
                sc.x = (short)sx; sc.y = (short)sy;
                sc.type = (unsigned char)st; sc.data = (unsigned char)sd;
                g_smudges.push_back(sc);
            }
            continue;
        }
        if (!strncmp(line, "CARGO|", 6)) {
            /* CARGO|tid|ttype|slot|kind|id|type -- one line per passenger in a
               transport's hold, in HOLD ORDER, exported from the transport end because
               CargoClass has no back pointer from passenger to transport. Stored raw
               and resolved after the whole dump is parsed: the passenger's own OBJ|
               line may arrive after the transport's. */
            char* nl2 = strpbrk(line, "\r\n");
            if (nl2) *nl2 = 0;
            char* cf[8];
            const int cn = split_pipes(line, cf, 8);
            if (cn >= 6) {
                CargoLink cl;
                cl.tid = atoi(cf[1]);
                snprintf(cl.ttype, sizeof(cl.ttype), "%s", cf[2]);
                cl.slot = atoi(cf[3]);
                cl.kind = kind_from(cf[4]);
                cl.id = atoi(cf[5]);
                /* Appended LAST, so an older brain (no tkind) still parses and means
                   UNIT, which is what every line meant before aircraft could carry
                   anything.
                   MIND THE INDEX: split_pipes counts the leading "CARGO" token, so the
                   fields are cf[1]..cf[7] and cf[6] is the PASSENGER's type name. Taking
                   cf[6] for tkind reads "E1", kind_from returns K_OTHER, and the guard
                   below then throws away every rider on the hovercraft -- which is
                   exactly what it did until G21 caught it. */
                cl.tkind = (cn >= 8) ? kind_from(cf[7]) : K_UNIT;
                g_cargoLinks.push_back(cl);
            }
            continue;
        }
        if (!strncmp(line, "WALL|", 5)) {
            /* WALL|x|y|NAME|kind|icon|dmg|owner -- one line per wall OVERLAY cell (see
               the WallCell comment). The name is parsed and discarded: kind carries the
               same fact as an index and the two are engine truth for each other. The
               owner is CellClass::Owner, and it is what decides whether the wall can be
               sold: HOUSE_NONE for anything a scenario painted into [OVERLAY], the
               builder's house for anything the player put up. */
            int wx, wy, wk, wi, wd;
            char wname[16] = {0}, wown[16] = {0};
            const int nf = sscanf(line + 5, "%d|%d|%15[^|]|%d|%d|%d|%15[^|\r\n]",
                                  &wx, &wy, wname, &wk, &wi, &wd, wown);
            if (nf >= 6 && wk >= 0 && wk < 5) {
                WallCell wc;
                wc.x = (short)wx; wc.y = (short)wy;
                wc.kind = (unsigned char)wk;
                wc.icon = (unsigned char)(wi & 15);
                wc.dmg  = (unsigned char)(wd < 0 ? 0 : wd);
                /* A brain that predates the owner field reports none, which reads as
                   HOUSE_NONE and so as "not sellable" -- the safe degradation. */
                snprintf(wc.owner, sizeof wc.owner, "%s", (nf >= 7) ? wown : "None");
                g_walls.push_back(wc);
            }
            continue;
        }
        if (!strncmp(line, "VIEW|", 5)) {
            /* VIEW|x|y is Scen.Views[0]. Red Alert stores the home waypoint here:
               scenario.cpp places its tactical top-left about five cells west and
               four cells north of that waypoint. TD's value is a top-left cell.
               Apply once so explicit and later camera moves keep their priority. */
            int vx, vy;
            if (!g_viewApplied && sscanf(line + 5, "%d|%d", &vx, &vy) == 2) {
                g_viewApplied = true;
                g_camX = (float)vx + (g_dos2dRa ? 0.5f : 10.0f);
                g_camZ = (float)vy + (g_dos2dRa ? 0.5f : 7.5f);
                fprintf(stderr, "camera: opened on the scenario's start view %d,%d\n",
                        vx, vy);
            }
            continue;
        }
        if (strncmp(line, "OBJ|", 4) != 0)
            continue;
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        /* THE CAP MUST EXCEED THE FIELD COUNT, and overflowing it is SILENT unless you
           make it loud. The OBJ| line reached 33 fields when the SAM's status= landed and
           this array was 32, so split_pipes stopped one short and field() returned the
           default -- which reads exactly like "the brain does not export that yet" and
           cost a round of hunting in the wrong place. Sized well clear of the line, and
           a line that ever fills it says so once rather than degrading quietly. */
        char* f[96];
        int nf = split_pipes(line, f, 96);
        if (nf >= 96) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                fprintf(stderr, "brain: OBJ| line has %d or more fields and the parser "
                                "caps at 96 -- later fields are being DROPPED\n", nf);
            }
        }
        if (nf < 10) continue;
        field_cols_line(g_objCols, f, nf);

        SimObject o;
        o.rideKey = -1;                 /* only the rider build sets this */
        o.rideDX = o.rideDZ = 0.0f;
        o.kind = kind_from(f[1]);
        snprintf(o.type, sizeof(o.type), "%s", f[2]);
        o.mtype[0] = 0;
        if (const char* art = type_art_alias(o.type)) {
            snprintf(o.mtype, sizeof(o.mtype), "%s", o.type);
            snprintf(o.type, sizeof(o.type), "%s", art);
        }
        snprintf(o.house, sizeof(o.house), "%s", f[3]);
        o.cx = int_after_eq(f[5]);
        o.cy = int_after_eq(f[6]);
        o.str = int_after_eq(f[9]);
        o.maxstr = int_after_eq(f[10]);

        /* The geometry block. clx/cly is the engine's own Center_Coord in leptons (256 per
           cell): for a building that is the footprint centre, computed from the BSIZE the
           type declares in bdata.cpp -- BuildingClass::CenterOffset[Class->Size]. Nothing
           here is a table the renderer keeps; the engine is asked. */
        o.fw = obj_field(f, nf, "fw", 1);
        o.fh = obj_field(f, nf, "fh", 1);
        /* Which cells of that box the building really occupies (Occupy_List). An older
           brain sends none, and 0 then means the whole box, as before. */
        o.occ = (unsigned)obj_field(f, nf, "occ", 0);
        /* Target_Coord's cell (see SimObject::tcx). The default is the anchor cell, so an
           older brain reads exactly as it did before the field existed. */
        o.tcx = obj_field(f, nf, "tcx", o.cx);
        o.tcy = obj_field(f, nf, "tcy", o.cy);
        /* Default -1, not 0: 0 is a legitimate "empty harvester" and would draw a full
           empty strip on a brain that does not export the pair at all. */
        o.alt     = obj_field(f, nf, "alt", 0);
        o.roll    = obj_field(f, nf, "roll", 0);
        /* RED ALERT COUNTS AN AIRCRAFT'S HEIGHT IN LEPTONS (AircraftClass::Height, its
           FLIGHT_LEVEL 256), Tiberian Dawn in pixels (Altitude, FLIGHT_LEVEL 24), and every
           reader here (the lift, the rotors, where a craft shot down explodes) takes
           Tiberian Dawn's scale: Red Alert's is brought to it once, here */
        if (g_raModule && o.alt > 0) o.alt = (o.alt * 24 + 128) / 256;
        o.act     = obj_field(f, nf, "act", -1);
        o.pips    = obj_field(f, nf, "pips", -1);
        o.maxpips = obj_field(f, nf, "maxpips", -1);
        o.face = obj_field(f, nf, "face", -1);
        o.tface = obj_field(f, nf, "tface", -1);
        o.id = obj_field(f, nf, "id", -1);
        o.lx = obj_field(f, nf, "lx", -1);
        o.ly = obj_field(f, nf, "ly", -1);
        obj_str_field(f, nf, "mission", o.mission, sizeof(o.mission));
        /* nav= and tar= are the brain's navcell/tarcell. See SimObject::nav. */
        o.nav = obj_field(f, nf, "nav", -1);
        o.tar = obj_field(f, nf, "tar", -1);
        o.doing = obj_field(f, nf, "doing", -1);
        o.dostage = obj_field(f, nf, "dostage", -1);
        o.ammo = obj_field(f, nf, "ammo", -1);
        o.dying = obj_field(f, nf, "dying", 0);
        o.remap = obj_field(f, nf, "remap", -1);
        o.makecnt = obj_field(f, nf, "makecnt", -1);
        /* A brain that predates the door= export degrades to -1, which the war factory
           arm reads as "no door information" and holds the door shut. */
        o.doorstage = obj_field(f, nf, "door", -1);
        o.status = obj_field(f, nf, "status", -1);
        /* See SimObject::harv. Zero, not -1: zero is the engine's own "no" for all four
           and it is what closes the harvester arm on a brain that does not export them. */
        o.harv     = obj_field(f, nf, "harv", 0);
        o.rotating = obj_field(f, nf, "rotating", 0);
        o.navset   = obj_field(f, nf, "navset", 0);
        o.driving  = obj_field(f, nf, "driving", 0);
        o.dimw = obj_field(f, nf, "dimw", 0);
        /* An older brain with no limbo= key degrades to 0, i.e. the old behaviour --
           which is exactly what field()'s default is for. */
        o.limbo = obj_field(f, nf, "limbo", 0);
        o.blush = obj_field(f, nf, "blush", 0);
        /* WHOSE BLUSH IT IS. blush= is the 1995 bit every machine shares; flashme= is the
           engine's per-house answer (Get_Flashing_Flags for the player at this machine),
           and it is what decides whether the blush is DRAWN. Without it the defender
           watched their own units blush as the attacker clicked them and read the
           attacker's targeting off it (the first online playtest). A brain without the
           field reads -1 and the shared bit stands, which is the old picture. */
        o.flashme = obj_field(f, nf, "flashme", -1);
        if (o.flashme == 0) o.blush = 0;
        o.cloak  = obj_field(f, nf, "cloak", 0);
        o.cstage = obj_field(f, nf, "cstage", 0);
        /* Both default to 0, i.e. "not repairing", so an older brain draws no wrench
           rather than a stuck one. */
        o.poweroff = obj_field(f,nf,"poweroff",0);
        o.repairing = obj_field(f, nf, "repairing", 0);
        o.wrench    = obj_field(f, nf, "wrench", 0);
        /* Defaults to 0, i.e. "not the primary factory", so an older brain draws no label
           rather than one standing over an arbitrary building. */
        o.primary   = obj_field(f, nf, "primary", 0);
        o.sellu     = obj_field(f, nf, "sellu", 0);
        /* What a spy shows (SimObject::spied). Absent fields keep the defaults, which
           draw nothing. */
        o.fake     = obj_field(f, nf, "fake", 0);
        o.spied    = obj_field(f, nf, "spied", 0);
        o.spymoney = obj_field(f, nf, "spymoney", -1);
        o.powpip   = obj_field(f, nf, "powpip", -1);
        obj_str_field(f, nf, "spyprod", o.spyprod, sizeof(o.spyprod));
        if (!strcmp(o.spyprod, "-")) o.spyprod[0] = 0;
        o.flash = obj_field(f, nf, "flash", 0);
        /* -1, not 0: 0 is control group 1, and a brain without the export must read as
           "in no group" rather than putting every unit in the first one. */
        o.group = obj_field(f, nf, "group", -1);
        o.ylift = 0.0f;
        o.deck = 0.0f;                 /* resolved below, once the building cells exist */
        o.stand = 0.0f;                /* resolved below, once the pads have been built  */
        o.wobmode = -1;
        int clx = obj_field(f, nf, "clx", -1);
        int cly = obj_field(f, nf, "cly", -1);
        if (clx >= 0 && cly >= 0) {
            o.ex = (float)clx / 256.0f;
            o.ez = (float)cly / 256.0f;
        } else {
            o.ex = (float)o.cx + 0.5f;     /* old brain build: top-left cell centre */
            o.ez = (float)o.cy + 0.5f;
        }
        o.wx = o.ex;
        o.wz = o.ez;
        /* --legacy reproduces the defect exactly: draw at the centre of the TOP-LEFT cell,
           whatever the footprint, and ignore the facing. The ground truth ex/ez stays put
           so the same instrument measures both. */
        if (g_legacy) { o.wx = (float)o.cx + 0.5f; o.wz = (float)o.cy + 0.5f; o.face = -1; }
        tread_advance(o.id, o.ex, o.ez);
        if (o.dying && o.id >= 0)
            efx_note_dying(o.id, o.wx, o.wz, o.dostage, obj_is_gdi(o));
        /* A DEAD BUILDING'S CLOCK STARTS HERE, in the per-tick parse, and NOT in the draw.
           The first version recorded it lazily inside construction_frac, which is only
           reached from a draw: under --script a plain `tick` advances the sim without
           drawing a frame, so a building could live and die inside its whole eight-tick
           window without the shed ever being told. It also made the phase advance with
           FRAMES rather than engine ticks, which is the wrong clock and would not have
           survived two --shot runs.

           `dying` is no use here: it is set only inside the RTTI_INFANTRY arm of the dump
           (dllinterface.cpp:7939-7947), so a building never carries it. Strength reaching
           zero is the observable, and the window is the engine's own CountDown = 8, set in
           BuildingClass::Take_Damage's RESULT_DESTROYED arm (building.cpp:1562). */
        /* AND THE RECORD IS ERASED WHEN THE SLOT COMES BACK ALIVE. Heap ids are
           recycled -- this file documents it below ("a heap slot recycled into a new
           object on the tick after the old one died") -- so without this the SECOND
           building to die in a given slot finds the FIRST one's death frame, its phase
           clamps to 1.0 on the tick it dies, and it vanishes with no shed at all. */
        if (o.kind == K_BUILDING && o.id >= 0 && o.str > 0)
            g_deathFirstFrame.erase(o.id);
        if (o.kind == K_BUILDING && o.id >= 0 && !o.limbo && o.str <= 0
            && g_deathFirstFrame.find(o.id) == g_deathFirstFrame.end()) {
            g_deathFirstFrame[o.id] = g_engineFrame;
            printf("DEATHSHED|%s|%s|id=%d|begin|frame=%d\n", o.type, o.house, o.id,
                   g_engineFrame);
            fflush(stdout);
            /* and the pieces are queued from the SAME observation, so the shed and the
               shatter can never disagree about when the building died.
               A REMASTERED BUILDING UNDER ENHANCED IS NOT SHATTERED: its own collapse
               (ebld_mod.h) takes it, and the decision is latched here, at the one
               observation of the death. The mesh index goes as -1 rather than the call
               being skipped, because the shatter's pulse fires above its own early-outs
               and is not this system's to stand down; -1 is the early-out that follows
               it, so no piece spawns and no SHATTER| line is printed. */
            const bool ebldOwns = ebld_claims_death(o);
            shatter_note_death(o.id, ebldOwns ? -1 : mesh_for(o), draw_facing(o),
                               mesh_house(o), o.wx, o.wz, o.fw, o.fh, g_engineFrame,
                               o.type, false, 0.0f, 0.0f, 0.0f);
            /* AND THE GROUND JOLTS. Buildings only, and scaled by the footprint, so a
               Construction Yard is felt three times as hard as a Guard Tower. A VEHICLE
               DEATH TAPS THE GROUND TOO NOW, but through shake_tap and at SHAKE_VEHICLE,
               about a third of a Guard Tower: a firefight kills them several a second, so
               they get the strictly-largest-wins rule that stops a screen of them from
               re-arming the shake forever. The shake block carries it.
               0.028 rather than the 0.020 this shipped with, at the project owner's ask.
               At the default shake_amount of 1.0 that is about 3.7 screen pixels of peak
               throw for a 2x2 building at the standard zoom, against 2.6 before. The F5
               dial still scales it from 0 to 3. */
            {
                const int fw = o.fw > 0 ? o.fw : 1, fh = o.fh > 0 ? o.fh : 1;
                /* (a remastered building under Enhanced jolts as the lab's Destroy does:
                   its file's own cells, ebld_mod.h) */
                const float cells = (float)(fw > fh ? fw : fh);
                shake_note(0.028f * (ebldOwns ? ebld_death_cells(o, cells) : cells));
                cinematic_audio_note(CIN_COLLAPSE, o.ex, o.ez, cells);
            }
        }
        if (o.kind == K_BUILDING && !o.limbo) {
            /* Stamp this building's cells with its own origin key. */
            const int key = o.cy * g_gridW + o.cx;
            /* New construction disturbs nearby ground clutter and plays its
               placement sound. Mission structures/scouting/selling do not count
               as fresh construction. The camera stays steady while building. */
            if (g_fx.enabled && o.doing == DOSMAKE_BSTATE_CONSTRUCTION
                && o.cx >= 0 && o.cy >= 0 && o.cx < g_gridW && o.cy < g_gridH
                && g_bldCellPrev[o.cy * g_gridW + o.cx] != key)
                foliage3d_building_placed(o.ex, o.ez, o.fw, o.fh);
            if (g_fx.enabled && o.doing == DOSMAKE_BSTATE_CONSTRUCTION
                && g_playerHouse[0] && !strcmp(o.house, g_playerHouse)
                && o.cx >= 0 && o.cy >= 0
                && o.cx < g_gridW && o.cy < g_gridH
                && g_bldCellPrev[o.cy * g_gridW + o.cx] != key
                /* (a placement whose jolt is later than the press plays it itself) */
                && !eplc_owns_jolt(o.type)) {
                const int fw = o.fw > 0 ? o.fw : 1, fh = o.fh > 0 ? o.fh : 1;
                /* Construction keeps the camera steady; destruction still shakes it. */
                cinematic_audio_note_as(CIN_PLACE, o.ex, o.ez, (float)(fw > fh ? fw : fh),
                                        eplc_splashes(o.type));
            }
            for (int dy = 0; dy < (o.fh > 0 ? o.fh : 1); dy++)
                for (int dx = 0; dx < (o.fw > 0 ? o.fw : 1); dx++) {
                    const int px = o.cx + dx, py = o.cy + dy;
                    if (px >= 0 && px < g_gridW && py >= 0 && py < g_gridH) {
                        g_bldCellNow[py * g_gridW + px] = key;
                        g_bldCellHouseNow[py * g_gridW + px] = (signed char)obj_is_gdi(o);
                        const int bit = dy * (o.fw > 0 ? o.fw : 1) + dx;
                        if (o.occ == 0 || (bit < 32 && (o.occ >> bit) & 1u))
                            g_bldOccNow[py * g_gridW + px] = 1;
                    }
                }
        }
        g_objects.push_back(o);
    }

    /* THE DESYNC ALARM'S INPUT: the same dump this loop just read, hashed, once per engine
       frame. Free, because the brain already printed the whole world for the renderer. */
    if (nm_active()) net_hash_world(frameno);

    terrain_pads_rebuild();

    /* Red Alert's dump has no CRATE| or FIELD| lines: its engine's map fills the lists */
    if (g_raModule) ra3d_cells_from_map();
    if (g_raModule) ra3d_props_tick();   /* (the mines the player cannot see) */

    /* THE ENGINE'S OWN DEATH AND DAMAGE ANIMS OF A REMASTERED BUILDING STAND DOWN under
       Enhanced (ebld_mod.h), and the craters its death leaves: taken out of the anim and
       smudge lists here, once the whole dump is read (the deaths were observed above), so
       the particles, the lights, the ground and every other reader of the lists agree. On
       every parse, to the same answer for a tick re-dumped. */
    ebld_anims_filter(frameno);
    ebld_smudges_filter(frameno);
    if (g_raModule) ra3d_marks_filter_tick(frameno);

    /* ------------------------------------------------------------------------------ *
     *  STAND EVERY PARKED AIRCRAFT ON THE DECK IT IS PARKED ON.
     *
     *  AircraftClass::Altitude is measured from the GROUND, because the 1995 game draws a
     *  helipad as a flat sprite and has no notion of standing on top of a building. In
     *  three dimensions there is one: the cartridge's Helipad model is a raised plate at
     *  mesh y 154, and an Orca placed at terrain height with Altitude 0 stands with 41
     *  percent of its own body inside it -- the Orca's body runs mesh y 19..344.
     *
     *  WHICH BUILDINGS, and it is the engine's answer rather than a preference: the only
     *  structures an aircraft is ever set down on are the two it can be sent to dock
     *  with, Find_Docking_Bay(STRUCT_HELIPAD) and Find_Docking_Bay(STRUCT_REPAIR)
     *  (aircraft.cpp:1911, :3395, :3412). Nothing else is reachable: Is_LZ_Clear
     *  (aircraft.cpp:1337-1346) refuses any cell holding an object that is not the
     *  craft's own radio contact, so an aircraft cannot come to rest on a building it is
     *  not docked with. The repair bay is in the list because a badly damaged helicopter
     *  is sent there by Mission_Guard and lands on it; its plate is at mesh y 5, so it
     *  moves by half a hundredth of a cell and needs no special pleading either way.
     *
     *  AND THE AIRSTRIP IS NOT ONE OF THEM, though Docking_Coord gives it a docking point
     *  (building.cpp:3548). The cargo plane and the A-10 are IsFixedWing, and no
     *  fixed-wing path reaches Process_Landing: all three of its callers (aircraft.cpp:
     *  1244, :1817, :3091) sit past the `if (Class->IsFixedWing)` arm at the head of
     *  their mission handler, and In_Which_Layer returns LAYER_TOP for a fixed wing at
     *  every altitude. A plane never reports Altitude 0 anywhere, so there is nothing to
     *  lift at an airstrip and no height for one had to be settled.
     *
     *  THE CELL IS ENOUGH TO FIND THE PAD. A helipad's docking point is
     *  Coord + XYP_COORD(24, 18), one cell east and three quarters of a cell south of a
     *  2x2's north-west corner, so the craft always stands inside the building's own
     *  footprint and g_bldCellNow -- stamped by the loop above -- names it. A pad whose
     *  model the pack cannot resolve yields no deck and the old behaviour, which is the
     *  same rule mesh_for applies everywhere else.
     * ------------------------------------------------------------------------------ */
    {
        std::map<int, size_t> bldByKey;
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].kind == K_BUILDING && !g_objects[i].limbo)
                bldByKey[g_objects[i].cy * g_gridW + g_objects[i].cx] = i;
        for (size_t i = 0; i < g_objects.size(); i++) {
            SimObject& o = g_objects[i];
            if (o.kind != K_AIRCRAFT) continue;
            if (o.cx < 0 || o.cx >= g_gridW || o.cy < 0 || o.cy >= g_gridH) continue;
            const int key = g_bldCellNow[o.cy * g_gridW + o.cx];
            if (key < 0) continue;
            std::map<int, size_t>::iterator b = bldByKey.find(key);
            if (b == bldByKey.end()) continue;
            const SimObject& pad = g_objects[b->second];
            /* RED ALERT'S AIRFIELD. Unlike the airstrip above, Red Alert's fixed wing
               aircraft DO land: Landing_Takeoff_AI brings a MiG or a Yak down to Altitude 0
               on the Airfield it is docked with, where it parks and rearms, and takes off
               from it again. The remastered Airfield's runway is a raised slab, so a craft
               parked on it stands on the slab's top under its own centre. Red Alert's
               Helipad likewise: its remastered landing plate, not the cartridge's Helipad
               the block below reads (Red Alert's pack has none). Only while the building is
               drawn by its model: its 1996 card has no height. */
            if (g_raModule && (!strcmp(pad.type, "AFLD") || !strcmp(pad.type, "HPAD"))) {
                float d = 0.0f;
                if (ra_airfield_deck(pad, o.ex, o.ez, &d)) o.deck = d;
                continue;
            }
            if (strcmp(pad.type, "HPAD") != 0 && strcmp(pad.type, "FIX") != 0)
                continue;
            o.deck = mesh_deck_y(mesh_for(pad));
        }
    }

    /* AND STAND THE ONES THAT ARE NOT ON A PAD OUT OF THE GROUND. It has to run after
       both of the things above it: the terrain it measures is the PADDED terrain, which
       terrain_pads_rebuild has just finished, and a craft that has a deck is standing on
       a building rather than on the ground and is skipped by the deck the block above
       just gave it. */
    aircraft_stand_resolve();

    /* ------------------------------------------------------------------------------ *
     *  Resolve the deck.
     *
     *  The layout is the 1995 game's own, not a guess. UnitClass::Draw_It
     *  (unit.cpp:2255) draws each piggyback passenger at
     *      Coord + 0xFF80FF80 + StoppingCoordAbs[slot]
     *  with StoppingCoordAbs (const.cpp:56) = {centre, UL, UR, LL, LR} at quarter-cell
     *  spacing, and 0xFF80FF80 = (-128,-128) leptons. The net offsets from the
     *  transport's own position are therefore a quincunx of (0,0) and
     *  (+/-0.25, +/-0.25) cells. The DOS code does NOT rotate them by facing, so
     *  neither do we.
     *
     *  They land on the deck at every facing: the cartridge LST mesh has one large flat
     *  horizontal face, a plate at y=60..62 spanning x -309..326 and z -624..615 model
     *  units, i.e. 0.62 x 1.21 cells. A quarter cell is 256 units and clears it in both
     *  axes. 62 units is the deck top, hence LST_DECK_Y.
     *
     *  TYPE GATE: unit.cpp:2255 reads `*this == UNIT_HOVER`. An APC's passengers were
     *  never drawn in 1995 and are not drawn here, which is why the test is on the
     *  transport's IniName being LST rather than on "is a transport".
     * ------------------------------------------------------------------------------ */
    {
        static const float SLOT_DX[5] = { 0.0f, -0.25f,  0.25f, -0.25f, 0.25f };
        static const float SLOT_DZ[5] = { 0.0f, -0.25f, -0.25f,  0.25f, 0.25f };
        /* the LST mesh's deck plate; the remastered hovercraft's own, where it is drawn */
        const float LST_DECK_Y = evhc_deck_y("LST", 62.0f * MODEL_SCALE);

        std::map<int, size_t> byUnit, byInf;
        for (size_t i = 0; i < g_objects.size(); i++) {
            if (g_objects[i].id < 0) continue;
            if (g_objects[i].kind == K_UNIT)          byUnit[g_objects[i].id] = i;
            else if (g_objects[i].kind == K_INFANTRY) byInf[g_objects[i].id]  = i;
        }
        for (size_t k = 0; k < g_cargoLinks.size(); k++) {
            const CargoLink& cl = g_cargoLinks[k];
            if (strcmp(cl.ttype, "LST") != 0)
                continue;                        /* the 1995 UNIT_HOVER gate, verbatim */
            /* And the transport must be a UNIT, which an LST is. Belt and braces next to
               the name test: heap ids are per-heap, so once aircraft transports started
               emitting CARGO| lines a bare byUnit.find(tid) could match a completely
               unrelated vehicle sharing the number. */
            if (cl.tkind != K_UNIT)
                continue;
            if (cl.kind != K_INFANTRY && cl.kind != K_UNIT)
                continue;
            std::map<int, size_t>::iterator ti = byUnit.find(cl.tid);
            if (ti == byUnit.end()) continue;
            std::map<int, size_t>& heap = (cl.kind == K_INFANTRY) ? byInf : byUnit;
            std::map<int, size_t>::iterator ci = heap.find(cl.id);
            if (ci == heap.end()) continue;

            const SimObject& t = g_objects[ti->second];
            SimObject r = g_objects[ci->second];   /* a COPY: the original stays limboed */
            const int s = (cl.slot >= 0 && cl.slot < 5) ? cl.slot : 0;
            r.wx = t.wx + SLOT_DX[s];
            r.wz = t.wz + SLOT_DZ[s];
            r.rideKey = smooth_kind(t) ? smooth_key(t) : -1;
            r.rideDX  = SLOT_DX[s];
            r.rideDZ  = SLOT_DZ[s];
            /* Visibility is the TRANSPORT's question, so borrow its cell and centre --
               the passenger's own are the 127,127 sentinel. */
            r.cx = t.cx; r.cy = t.cy;
            r.ex = t.ex; r.ez = t.ez;
            /* A reinforcement passenger is constructed and never turned, so its own
               facing is meaningless; it rides pointing the way the craft points.
               draw_facing() still adds this type's own authored-forward bias on top. */
            r.face  = t.face;
            r.tface = -1;
            r.limbo = 0;                           /* the COPY is the drawable one */
            r.ylift = LST_DECK_Y;
            /* The cargo leans with the deck, not on its own washboard phase: a jeep
               tilting against the hull it is standing on reads as a bug. */
            r.wobmode = (!strcmp(t.type, "BOAT") || !strcmp(t.type, "LST"))
                        ? WOBBLE_SHIP : WOBBLE_VEHICLE;
            g_riders.push_back(r);
        }
    }

    ga_refresh_flags();
    if (gun_game_match() && !g_gameOver.valid) {
        /* the combatant itself, so an aircraft tier counts and a decoy left standing
           where the player died does not */
        const SimObject* unit = ga_own_unit();
        const bool alive = unit != nullptr;
        if (alive && !g_gunHadUnit) {
            g_camX = unit->ex;
            g_camZ = unit->ez;
        }
        g_gunHadUnit = alive;
    }

    /* The Obelisk's beams carried by this dump are born on its frame, and the ones whose
       time is over leave the list (laser_mod.h). Every dump, not only the first of a tick:
       a second dump of the same tick carries no new beam and ages none. */
    laser_stamp(frameno);
    efx_air_shots(frameno);
    /* Advance every infantryman's walk cycle by the ground he actually covered.
       Guarded on the engine's own Frame counter: refresh_objects() is called more than
       once for some ticks (the shot path re-dumps, the interactive loop re-dumps on a
       pause), and animation must not double-step or, worse, see a zero delta on the
       second call and drop out of the walk. */
    if (frameno != g_engineFrame) {
        g_engineFrame = frameno;
        wind_tick(frameno);
        /* THE ENHANCED TICK, on the same once-per-engine-frame heartbeat and for exactly
           the same reason: this dump is called more than once for some ticks, and a rule
           whose condition is edge-triggered must not see the same edge twice. It runs
           here rather than beside brain_advance because it reads the world THIS dump
           describes -- the houses' credits and counts, and where every object stands. */
        enh_service(frameno);
        feed_service(frameno);
        /* THE MATCH'S RECORD, on the same heartbeat: what every commander has standing,
           built and banked, read off this dump and the engine's sidebar state. It only
           reads, and nothing it keeps reaches the simulation or the wire. */
        match_timeline_tick(frameno);
        chat_expire(frameno);
        /* THE ORDER QUEUE STEPS HERE AND NOWHERE ELSE. It reads the nav/tar this dump has
           just parsed, so it judges the tick it is standing in, and the heartbeat guard
           is what stops one engine tick advancing a queue twice. */
        amq_service(frameno);
        /* THE PARTICLE TICK. The cartridge's particle system runs on the engine's
           own clock and ONLY here: refresh_objects() is called more than once for
           some ticks (the shot path re-dumps, the interactive loop re-dumps on a
           pause), and a pool that integrated twice would break determinism just as
           surely as a double-stepped walk cycle. efx_step() fires every live anim's
           recipe and integrates the pool; it self-deduplicates on the frame number,
           so this placement is belt and braces. */
        /* Age the just-died building footprints on the SAME heartbeat, and before
           efx_step consumes them, so the substitution sees a stable map. */
        /* The tuning range follows the camera, so the explosions stay in view
           wherever the player pans. Set before efx_step consumes it. */
        g_efxLoopCX = g_camX;
        g_efxLoopCZ = g_camZ;
        bld_footprints_age();
        /* the new wall pieces of this tick, so a wall line can rise piece by piece */
        wall_rise_note_tick();
        /* the soldiers new this tick, so a Hand of Nod's gate opens for them */
        hand_door_note_tick();
        {
            const GunHiddenOffGround hidden;
            /* AND THE GRASS'S RECORD OF THE SAME TICK, immediately after the footprints
               are aged so it reads a stable map. No GL here: this only records. */
            grass_crush_note_tick();
            /* AND THE GROUND'S. Same heartbeat and the same reason: the path a vehicle
               took has to be sampled on the engine's own clock, or a mark becomes a
               function of how many frames were drawn and two runs of one script stop
               agreeing. No GL. */
            treadmark_note_tick();
            /* AND THE SCATTERED FOLIAGE'S: which plants a vehicle has reached this tick
               (foliage3d_mod.h). On the engine's clock for the same reason. No GL. */
            foliage3d_crush_note();
        }
        /* THE VANISH SWEEP. Any unit that was in the previous dump and is not in this
           one just died (or boarded a transport). Detected by heap identity, not by
           proximity, and BEFORE efx_step so this tick's death anims can already ask
           whose wreck they are. Then re-snapshot for next time. */
        {
            std::map<int, std::pair<float, float> > now;
            std::map<int, signed char> nowHouse;
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (o.kind != K_UNIT || o.id < 0)
                    continue;
                /* Truth, not the drawn position: a wreck is left where the ENGINE last
                   had the unit, and the smoothed value trails that by up to a tick. */
                now[o.id] = std::make_pair(o.ex, o.ez);
                nowHouse[o.id] = (signed char)obj_is_gdi(o);
            }
            for (std::map<int, std::pair<float, float> >::iterator it =
                     g_unitPrevPos.begin(); it != g_unitPrevPos.end(); ++it) {
                if (now.find(it->first) != now.end())
                    continue;
                VanishedUnit v;
                v.wx = it->second.first;
                v.wz = it->second.second;
                v.house = g_unitPrevHouse[it->first];
                v.ttl = 10;
                g_vanished.push_back(v);
            }
            g_unitPrevPos.swap(now);
            g_unitPrevHouse.swap(nowHouse);

            /* ======================================================================
               AND THE SAME SWEEP, FOR THE SHATTER. A unit that left the dump did not
               necessarily DIE, and the whole vehicle shatter turns on telling those
               apart. Measured, every way a unit can leave:
                 DIED           str goes 12/150 -> MISSING in one tick. There is no
                                death window at all, unlike a building's eight ticks,
                                and str <= 0 is NEVER observed.
                 DOCKED         a harvester goes limbo=1 and STAYS in the dump for 599
                                ticks. Never reaches this test.
                 BOARDED        infantry in an APC, vehicles in an LST: same, limbo=1
                                and still present. But when the TRANSPORT dies it
                                deletes its cargo, and those passengers vanish WHILE
                                LIMBOED -- clause 3 is the only thing that stops them
                                shattering inside the transport's own explosion.
                 LEFT THE MAP   an A-10 disappears from cell 2,34 with zero live anims.
                 DEPLOYED       an MCV goes at 600/600 with zero live anims and the
                                building count going 17 -> 18.

               A STRENGTH TEST IS DEAD and was the first thing tried: two measured deaths
               happened at FULL health (an Artillery at 75/75 to an Obelisk, an Orca at
               125/125 to a nuclear strike), so its false-negative rate is 100% for
               one-shot kills, not something small.
               What actually separates them is the EXPLOSION: a destroyed vehicle spawns
               its own UnitTypeClass::Explosion anim, free-standing, at its own coord, on
               the very tick it leaves the dump. Each newborn anim may authorise at most
               ONE victim, because a single nuclear strike was measured putting about
               thirty newborn fireballs across a ten-cell area in one tick and thirty
               phantom shatters is a worse bug than the one this fixes. */
            {
                std::map<int, UnitSnap> unow;
                for (size_t i = 0; i < g_objects.size(); i++) {
                    const SimObject& o = g_objects[i];
                    /* (and Red Alert's vessels: a ship with a remastered model breaks
                       into its wreck as a vehicle does; one without stays the cards'
                       business, skip-nomesh below) */
                    if ((o.kind != K_UNIT && o.kind != K_AIRCRAFT && o.kind != K_VESSEL)
                        || o.id < 0)
                        continue;
                    UnitSnap u;
                    u.ex = o.ex; u.ez = o.ez;
                    u.vx = u.vz = 0.0f;
                    u.mi = mesh_for(o); u.face = draw_facing(o); u.id = o.id;
                    u.cx = o.cx; u.cy = o.cy;
                    u.lift = alt_lift(o);
                    u.alt = o.alt;
                    u.kind = (signed char)o.kind;
                    /* THE LIVERY SLOT THE STANDING UNIT DREW THROUGH, kept in the
                       snapshot so its pieces bind the same texture. This byte used to
                       carry the side alone, which was the two-livery answer: with team
                       colours on, every seat whose colour is not its faction's default
                       watched its wreck snap back to that default on the death tick,
                       before the pieces had even launched. The building shatter already
                       passes mesh_house; this is the vehicle and aircraft half of it. */
                    u.house = (signed char)mesh_house(o);
                    u.limbo = (unsigned char)(o.limbo ? 1 : 0);
                    snprintf(u.type, sizeof u.type, "%s", o.type);
                    /* The victim's own motion, read while g_smoothPos still holds LAST
                       tick's window -- the swap that clears it is 60-odd lines below. */
                    std::map<int, SmoothPos>::iterator sp = g_smoothPos.find(smooth_key(o));
                    if (sp != g_smoothPos.end() && g_smoothTaps > 1) {
                        int k = g_smoothTaps;
                        if (k > SMOOTH_MAX - 1) k = SMOOTH_MAX - 1;
                        if (sp->second.n > k) {
                            u.vx = (sp->second.x[SMOOTH_MAX-1] - sp->second.x[SMOOTH_MAX-1-k]) / (float)k;
                            u.vz = (sp->second.z[SMOOTH_MAX-1] - sp->second.z[SMOOTH_MAX-1-k]) / (float)k;
                            const float sp2 = u.vx*u.vx + u.vz*u.vz;
                            if (sp2 > 0.0625f) {          /* 0.25 cells/tick, belt and braces */
                                const float sc = 0.25f / sqrtf(sp2);
                                u.vx *= sc; u.vz *= sc;
                            }
                        }
                    }
                    unow[smooth_key(o)] = u;
                }
                /* which newborn explosion anims are available to authorise a death */
                std::vector<int> claimed(g_efxAnims.size(), 0);
                for (std::map<int, UnitSnap>::iterator it = g_unitPrev.begin();
                     it != g_unitPrev.end(); ++it) {
                    if (unow.find(it->first) != unow.end()) continue;   /* clause 1 */
                    const UnitSnap& u = it->second;
                    /* EVERY CANDIDATE PRINTS A VERDICT, INCLUDING THE REJECTIONS, and that
                       is what makes the guard gates mean anything. A gate that only asserts
                       "no harvester shattered" passes just as well on a build where the
                       sweep never ran at all. Printing the rejection lets it assert the
                       stronger thing: the harvester WAS considered and WAS refused, for
                       the stated reason. */
                    const char* verdict = 0;
                    int witness = -1;
                    if (u.limbo)      verdict = "skip-limbo";           /* clause 3 */
                    /* (a Red Alert type with a remastered model has no cartridge mesh: its
                       death is the remastered wreck's, evhc_take_death below) */
                    else if (u.mi < 0 && !(g_raModule && evhc_claims_type(u.type)))
                        verdict = "skip-nomesh";
                    else if (u.kind == K_AIRCRAFT &&                    /* clause 5 */
                             (u.cx < g_mapX || u.cx >= g_mapX + g_mapW ||
                              u.cy < g_mapY || u.cy >= g_mapY + g_mapH))
                        verdict = "skip-offmap";
                    else if (u.cx >= 0 && u.cx < g_gridW && u.cy >= 0 && u.cy < g_gridH &&
                             g_bldCellNow[u.cy * g_gridW + u.cx] >= 0 &&
                             /* a remastered aircraft in the air over a building is no MCV
                                deploying: it was shot down over the base (Classic keeps the
                                old clause, and its picture) */
                             !(u.kind == K_AIRCRAFT && u.alt > 0 && evhc_claims_type(u.type)))
                        verdict = "skip-bldcell";                       /* clause 6 */
                    else {
                        /* AN AIRCRAFT'S EXPLOSION IS PUT WHERE IT IS DRAWN, not under it: the
                           engine starts it at Target_Coord (aircraft.cpp), the craft's ground
                           point moved north by its altitude, a whole cell at flight level, so
                           an aircraft shot down in the air was a skip-nobang. Looked for
                           there, for the remastered aircraft only: the old shatter keeps its
                           test (and Classic its picture). */
                        float wz0 = u.ez;
                        if (u.kind == K_AIRCRAFT && u.alt > 0 && evhc_claims_type(u.type))
                            wz0 = u.ez - (float)u.alt / 24.0f;
                        for (size_t a = 0; a < g_efxAnims.size(); a++) {    /* clause 4 */
                            if (claimed[a]) continue;
                            const EfxAnim& an = g_efxAnims[a];
                            if (efx_classify(an.name) != EFXC_EXPLOSION) continue;
                            if (g_efxLivePrev[an.name].count(an.id)) continue;  /* not newborn */
                            const float dx = an.wx - u.ex, dz = an.wz - wz0;
                            if (dx*dx + dz*dz > 0.5625f) continue;             /* 0.75 cells */
                            witness = (int)a; break;
                        }
                        verdict = (witness < 0) ? "skip-nobang" : "shatter";
                    }
                    printf("UNITDEATH|%s|id=%d|kind=%d|at=%.3f,%.3f|limbo=%d|frame=%d|verdict=%s\n",
                           u.type, u.id, (int)u.kind, u.ex, u.ez, (int)u.limbo,
                           g_engineFrame, verdict);
                    if (witness < 0) continue;
                    claimed[witness] = 1;
                    /* THE REMASTERED WRECK TAKES IT under Enhanced, for a type with a
                       remastered model (evhc_mod.h): its pieces are that model's, and the
                       old shatter must not throw the cartridge's beside them. The jolt
                       below is kept either way. */
                    if (evhc_take_death(u.type, (int)u.kind, u.id, (int)u.house, u.face,
                                        u.ex, u.ez, u.vx, u.vz, u.lift, it->first,
                                        g_engineFrame)) {
                        if (u.kind == K_UNIT || u.kind == K_VESSEL) {
                            shake_tap(SHAKE_VEHICLE);
                            cinematic_audio_note(CIN_VEHICLE, u.ex, u.ez, 1);
                        }
                        continue;
                    }
                    /* house= is the livery slot the pieces will bind, once per death
                       rather than on every piece line, so a gate can hold it against
                       the seat colour the standing unit wore. */
                    printf("SHATTERUNIT|%s|id=%d|kind=%d|at=%.3f,%.3f|lift=%.3f|v=%.4f,%.4f|by=%s|frame=%d|house=%d\n",
                           u.type, u.id, (int)u.kind, u.ex, u.ez, u.lift, u.vx, u.vz,
                           g_efxAnims[witness].name, g_engineFrame, (int)u.house);
                    shatter_note_death(u.id + (u.kind == K_AIRCRAFT ? 100000 : 0),
                                       u.mi, u.face, u.house,
                                       u.ex, u.ez, 1, 1, g_engineFrame, u.type,
                                       true, u.vx, u.vz, u.lift);
                    /* AND THE GROUND TAPS, from the SAME observation that queued the
                       debris, so the jolt and the pieces can never disagree about when
                       it died. VEHICLES ONLY: an Orca coming apart at altitude has no
                       business moving the ground, and clause 5 above has already passed
                       on-map aircraft through to here as shatterable. */
                    if (u.kind == K_UNIT) {
                        shake_tap(SHAKE_VEHICLE);
                        cinematic_audio_note(CIN_VEHICLE, u.ex, u.ez, 1);
                    }
                }
                g_unitPrev.swap(unow);
                fflush(stdout);
            }
        }

        /* THE LAST TWO REPORTED POSITIONS OF EVERYTHING THAT TRAVELS, for the movement
           smoothing. Once per tick and here, beside the vanish sweep, for the same reason
           that sweep is here: refresh_objects can be called more than once for a tick
           (the shot path re-dumps, the interactive loop re-dumps on a pause) and a table
           that recorded twice would show a unit standing still for a tick and then
           covering two.

           A record is only continuous if BOTH tests pass. Its frame must be exactly the
           previous tick's, and the new position must be one a unit could actually have
           travelled to in one tick. Either failing means there is nothing to filter
           along, and filtering across nothing is a slide across the map, so the window
           is refilled with truth and the object is drawn where the engine put it until
           it has a real history again. */
        {
            std::map<int, SmoothPos> now;
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (!smooth_kind(o))
                    continue;
                const int k = smooth_key(o);
                SmoothPos s;
                std::map<int, SmoothPos>::iterator it = g_smoothPos.find(k);
                bool carry = (it != g_smoothPos.end()
                              && it->second.frame == g_engineFrame - 1
                              && !strcmp(it->second.type, o.type)
                              && !strcmp(it->second.house, o.house));
                if (carry) {
                    /* THE DISCONTINUITY TEST, and it is OURS: inter-tick interpolation
                       is a modern-tier addition, neither the console nor the 1995 game
                       has it, so the question "what does a filter do when the thing it
                       is filtering teleports" is ours to answer too. The answer is that
                       it stops filtering, which reproduces the unsmoothed engine.
                       The threshold is a whole cell per tick. The fastest thing this
                       filter ever sees is MPH_FAST, 40 leptons a tick, which is 0.156 of
                       a cell, and 0.1563 is exactly the largest step measured across a
                       live run (an A-10 on an air strike); the house speed bias can
                       scale a ground unit but not by the six times this leaves in hand,
                       so nothing that travelled there under its own power trips it.
                       Faster things exist, up to MPH_LIGHT_SPEED, but they are all
                       bullets and no bullet is an object this filter handles.
                       What DOES trip it is a position that was never travelled to at
                       all: an object returning from limbo, or a heap slot recycled into
                       a new object on the tick after the old one died, which inherits
                       the dead one's record because its frame is still the previous
                       tick's. */
                    const float jx = o.ex - it->second.x[SMOOTH_MAX - 1];
                    const float jz = o.ez - it->second.z[SMOOTH_MAX - 1];
                    if (jx * jx + jz * jz > SMOOTH_JUMP_CELLS * SMOOTH_JUMP_CELLS)
                        carry = false;
                }
                if (carry) {
                    s = it->second;                 /* shift the window along by one */
                    s.prevFace = s.face; s.prevTface = s.tface;
                    for (int q = 0; q < SMOOTH_MAX - 1; q++) {
                        s.x[q] = s.x[q + 1]; s.z[q] = s.z[q + 1];
                    }
                    if (s.n < SMOOTH_MAX) s.n++;
                } else {
                    /* No history, a GAP in it, or a jump no unit could have walked:
                       just built, just out of a transport, or the mission restarted.
                       Start again from truth. */
                    for (int q = 0; q < SMOOTH_MAX; q++) { s.x[q] = o.ex; s.z[q] = o.ez; }
                    s.n = 1;
                    s.prevFace = o.face; s.prevTface = o.tface;
                }
                s.face = o.face; s.tface = o.tface;
                snprintf(s.type, sizeof s.type, "%s", o.type);
                snprintf(s.house, sizeof s.house, "%s", o.house);
                s.x[SMOOTH_MAX - 1] = o.ex; s.z[SMOOTH_MAX - 1] = o.ez;
                s.frame = g_engineFrame;
                now[k] = s;
            }
            g_smoothPos.swap(now);   /* swap, so a dead unit's record dies with it */
        }
        /* The stage counters, for the rigs that animate off them. Buildings only: nothing
           else carries a dostage the renderer reads. */
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].kind == K_BUILDING && g_objects[i].id >= 0)
                stage_record(g_objects[i]);
        efx_enh_follow();
        effects_lab_step(g_engineFrame);
        efx_step(g_engineFrame);
        ra3d_atom_track();
        ra3d_efxm_track();
        /* THE REMASTERED BUILDINGS' TICK (ebld_mod.h): hits, stages, their pieces'
           physics and their emitters. After efx_step for the same reason as the
           cartridge's emitters below, and before them, so an emitter riding a falling
           piece reads the pose this tick gave it. */
        /* THE PLACEMENT'S TICK (ebld_place.h) first: which buildings are going up or being
           sold part by part, so the remastered buildings' tick knows to hold their idle
           effects, and the placement's dust. */
        eplc_step(g_engineFrame);
        ebld_step(g_engineFrame);
        /* (Red Alert's structures, read at first sight: their stages prepared once they are) */
        ebld_prepare_ra();
        /* (the vehicles' wreck textures and the blast sounds, ahead of the first death) */
        evhc_prepare_tick();
        cinematic_audio_preload();
        /* THE REMASTERED VEHICLES' TICK (evhc_mod.h): each side's travel, the rotors, the
           doors and tilts, the shots read off this tick's newborn muzzle anims, and the
           wrecks' physics. After efx_step, whose newborn test it reads. */
        evhc_step(g_engineFrame);
        ant3d_step(g_engineFrame);
        /* THE BUILDING EMITTERS, AFTER efx_step AND NOT BEFORE. efx_step clears the whole
           pool when the engine clock runs backwards (a new mission, a save load), so a
           push placed ahead of it would be thrown away on exactly the tick a mission
           begins. Firing after it is also the console's own order: the chain walker
           allocates its node during the model draw and the integrator picks it up on the
           following pass, so a bubble's first step is the next tick, not this one. */
        dmg_emit_step(g_engineFrame);
        shatter_step(g_engineFrame);
        harvestfx_step(g_engineFrame);
        /* THE BUILD QUEUE PUMP, and this placement is not optional. It sits inside
           the frameno guard because refresh_objects is called MORE THAN ONCE for
           some ticks -- the shot path re-dumps, and the interactive loop re-dumps on
           a pause -- so a pump outside it would fire twice on a shot frame and
           desynchronise a --shot run from a live one. Same reason the vanish sweep
           and the stage counters are in here. */
        sb_queue_pump();
        for (std::map<int, AnimState>::iterator it = g_anim.begin(); it != g_anim.end(); ++it)
            it->second.seen = false;
        for (std::map<int, UnitAim>::iterator it = g_unitAim.begin(); it != g_unitAim.end(); ++it)
            it->second.seen = false;

        /* Vehicle stillness, for the turret aim (see UnitAim above). */
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_UNIT || o.id < 0 || o.lx < 0)
                continue;
            std::map<int, UnitAim>::iterator it = g_unitAim.find(o.id);
            if (it == g_unitAim.end()) {
                UnitAim a;
                a.lx = o.lx; a.ly = o.ly;
                a.still = AIM_STILL_TICKS;   /* first sight: units start at rest */
                a.seen = true;
                g_unitAim[o.id] = a;
                continue;
            }
            UnitAim& a = it->second;
            a.seen = true;
            const bool moved = (o.lx != a.lx) || (o.ly != a.ly);
            a.lx = o.lx;
            a.ly = o.ly;
            if (moved) a.still = 0;
            else if (a.still < 1000000) a.still++;
        }
        for (std::map<int, UnitAim>::iterator it = g_unitAim.begin(); it != g_unitAim.end(); ) {
            if (!it->second.seen) g_unitAim.erase(it++);
            else ++it;
        }

        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_INFANTRY || o.id < 0 || o.lx < 0)
                continue;
            std::map<int, AnimState>::iterator it = g_anim.find(o.id);
            if (it == g_anim.end()) {
                AnimState a;
                a.lx = o.lx; a.ly = o.ly; a.phase = 0.0f;
                a.still = WALK_COAST_TICKS + 1; a.seen = true;
                a.dist = 0.0f; a.step = 0.0f;
                a.spd = a.gph = a.gphPrev = 0.0f;
                m3inf_tick(a, o, 0.0f, 0.0f, 0.0f, true);
                g_anim[o.id] = a;
                continue;
            }
            AnimState& a = it->second;
            a.seen = true;
            const float dx = (float)(o.lx - a.lx);
            const float dy = (float)(o.ly - a.ly);
            const float dist = sqrtf(dx * dx + dy * dy);
            a.lx = o.lx;
            a.ly = o.ly;
            /* A teleport (heap slot reused by a new man, or a transport unload) is not a
               step. 1.5 cells in one 15 Hz tick is far beyond any infantry speed. */
            if (dist > 384.0f) {
                a.phase = 0.0f; a.still = WALK_COAST_TICKS + 1; a.step = 0.0f;
                a.spd = a.gph = a.gphPrev = 0.0f;
                m3inf_tick(a, o, 0.0f, 0.0f, 0.0f, true);
                continue;
            }
            a.step = dist / 256.0f;                                  /* leptons -> cells */
            if (dist > 0.0f) {
                a.still = 0;
                a.phase += 1.0f / WALK_TICKS_PER_STAGE;              /* in stages */
                if (a.phase > 1.0e6f) a.phase = 0.0f;                /* long-run guard */
                a.dist += a.step;
                if (a.dist > 1.0e5f) a.dist = 0.0f;                  /* long-run guard */
            } else if (a.still < 1000000) {
                a.still++;
            }
            /* THE GAIT: his speed averaged over the last few ticks, standing ticks and all
               (the engine moves a walking man on some ticks and not others), and his stride
               phase moved on by this tick's ground over the stride of the blend at that
               speed, so the feet travel as far as he does. */
            a.spd = (dist > 0.0f && !(a.spd > 0.0f)) ? a.step : a.spd * 0.7f + a.step * 0.3f;
            a.gphPrev = a.gph;
            if (a.step > 0.0f) {
                const float st = m3inf_gait_stride(o, a.spd);
                if (st > 1e-4f) a.gph += a.step / st;
                if (a.gph > 1.0e4f) { a.gph -= floorf(a.gph); a.gphPrev = a.gph; }  /* long-run guard */
            }
            m3inf_tick(a, o, dx, dy, dist, false);
            m3inf_corpse_tick(o, a);
            infdeath_shot_tick(o, a);
        }
        m3inf_corpse_expire();
        {
            const GunHiddenOffGround hidden;   /* a hidden unit shoves no body */
            infdeath_step();
        }
        infdeath_casings_step();
        /* Forget the dead so the map cannot grow without bound over a long run. */
        for (std::map<int, AnimState>::iterator it = g_anim.begin(); it != g_anim.end(); ) {
            if (!it->second.seen) g_anim.erase(it++);
            else ++it;
        }
    }
    /* THE RACE, read on the same heartbeat as the objects it moves (rally_mod.h). */
    rly_after_refresh();
}

float structure_anim_frame(const SimObject& o, int frames)
{
    const char* type = o.type;
    if (frames <= 1)
        return -1.0f;

    /* --- A DAMAGED BUILDING FREEZES ITS MOVING PART ----------------------------------
     *
     * The cartridge's damage record carries a forced animation frame at +0x14, and when
     * a building is below half health the model draw handler overrides the per-StructType
     * frame with it (the second bit-3 test, ROM 0x04D2C0 / RAM 0x8004C6C0, which computes
     * t = record[+0x14] * 160 + the global anim base). Only THREE of the 24 records use
     * it, and they are exactly the three structures with a moving part: two dishes and a
     * door. A damaged Advanced Comm Center's dish stops turning, a damaged Comms Center's
     * does the same, and a damaged Weapons Factory's door stops working.
     *
     * THE VALUES ARE FRAME INDICES AND THEY CLAMP, which is a reading rather than a
     * transcription, so here is the measurement behind it. The three values are EYE 1000,
     * HQ 1000, WEAP 100, and the baked clips are EYE 1003 frames, WEAP 101, HQ 49.
     *   clamped: all three mean THE LAST FRAME -- 1000 of 1003, 100 of 101, and HQ's
     *            out-of-range 1000 pinned to 48. One rule, one meaning, and it is
     *            "hold the end of the clip", which is what a frozen dish looks like.
     *   wrapped: EYE and WEAP still land near the end by luck, but HQ lands on frame 20,
     *            which is the middle of its clip and means nothing.
     * HQ is the discriminator and it only reads sensibly clamped. Note HQ shares EYE's
     * damage DISPLAY LIST too (both records point at dl_0142208), so a 1000 copied from
     * EYE's record into HQ's is exactly what one would expect to find.
     * Clamping is also what every arm below already does with its own frame.
     *
     * The values are inlined here rather than read from damage_art.json because the
     * renderer never loads that file, and because every other decoded constant in this
     * function is inlined with its ROM address beside it. */
    if (hb_ratio256(o.str, o.maxstr) < 0x80u && o.str > 0) {
        int forced = 0;
        if      (!strcmp(type, "EYE"))  forced = 1000;   /* record 1,  +0x14 */
        else if (!strcmp(type, "HQ"))   forced = 1000;   /* record 11, +0x14 */
        else if (!strcmp(type, "WEAP")) forced = 100;    /* record 2,  +0x14 */
        if (forced > 0)
            return (float)(forced > frames - 1 ? frames - 1 : forced);
    }

    /* --- the SAM site: three states of one 501-frame clip, all engine-driven ---------
     *
     * DECODED at RAM 0x8003DE24, and unlike every arm below it this one needs no counter
     * of ours at all -- the cartridge's own mission code writes the stage by hand, so the
     * numbers line up with our brain exactly:
     *
     *   Status = MissionClass::Status, the SAM_* step of building.cpp's Mission_Attack.
     *   if (Status == 2 || Status == 3 || Status == 6)          SAM_READY / FIRING / LOCKING
     *        f = wrap(PrimaryFacing * 0.15625, 40)              ; 0..255 -> 0..40
     *        frame = (40 - f) * 5 + 200                         ; 200..400, the launcher
     *                                                           ;   turned to its target
     *   else
     *        if (stage >= 33) stage = 64 - stage                ; the lowering fold
     *        frame = stage * 12.5                               ; 0..200
     *
     * and Mission_Attack drives that stage itself, in DOS code the cartridge kept
     * verbatim: Set_Rate(2); Set_Stage(0) to rise, finished at Fetch_Stage() == 15;
     * Set_Rate(2); Set_Stage(48) to lower, finished at >= 63. So rising walks frames
     * 0..187.5 and lowering walks the same band backwards, 200 down to 12.5.
     *
     * The constants are the ROM's: 0.15625 at 0x80003E08, 40 at 0x0E0C/0E10, 5 at 0x0E14,
     * 200 at 0x0E18, 12.5 at 0x0E1C. The clip is 501 frames, which is where the old note
     * about "SAM frames reach 400 against a 100-frame clip" came from: the clip was never
     * 100 frames, the index was misread. See docs/animation-drivers.md section 9.3.
     *
     * Before this the SAM was in no arm at all and fell through to the generic idle loop,
     * so it ran all 501 frames on a timer -- rising, tracking and lowering in a continuous
     * cycle whatever it was actually doing. */
    if (!strcmp(type, "SAM")) {
        float frame;
        if (o.status == 2 || o.status == 3 || o.status == 6) {
            /* The launcher is up and turned to its target. face is PrimaryFacing, 0..255,
               which is the same byte the arm reads at building+0x3C. */
            const int facing = (o.face >= 0) ? o.face : 0;
            float f = (float)facing * 0.15625f;
            if (f < 0.0f)  f += 40.0f;
            if (f > 40.0f) f -= 40.0f;
            frame = (40.0f - f) * 5.0f + 200.0f;
        } else {
            int stage = o.dostage > 0 ? o.dostage : 0;
            if (stage >= 33)
                stage = 64 - stage;
            frame = (float)stage * 12.5f;
        }
        if (frame < 0.0f) frame = 0.0f;
        if (frame > (float)(frames - 1)) frame = (float)(frames - 1);
        return frame;
    }

    /* --- the War Factory door: no counter, no loop, the engine's door position ------- */
    if (!strcmp(type, "WEAP")) {
        float frame = weap_door_frame(o);
        if (frame < 0.0f) frame = 0.0f;
        if (frame > (float)(frames - 1)) frame = (float)(frames - 1);
        return frame;
    }

    /* THE IDLE ANIMATION TABLE, straight out of the engine's own bdata.cpp `_anims[]`.
       Rate is the DOS tick rate for one stage of that building's BSTATE_IDLE animation;
       `folded` marks the two arms that ping-pong. Cited so it is clearly engine data and
       not a taste value:
           {STRUCT_CONST,          BSTATE_IDLE, 0,  4,  3}   FACT
           {STRUCT_EYE,            BSTATE_IDLE, 0, 16,  4}   EYE
           {STRUCT_RADAR,          BSTATE_IDLE, 0, 16,  4}   HQ
           {STRUCT_AIRSTRIP,       BSTATE_IDLE, 0, 16,  3}   AFLD
           {STRUCT_BARRACKS,       BSTATE_IDLE, 0, 10,  3}   HAND / PYLE
           {STRUCT_PUMP,           BSTATE_IDLE, 0, 14,  4}   V19
           {STRUCT_POWER,          BSTATE_IDLE, 0,  4, 15}   NUKE
           {STRUCT_ADVANCED_POWER, BSTATE_IDLE, 0,  4, 15}   NUK2
       perStage is the arm's OWN constant -- how many animation frames one stage of the
       building's counter advances. So a cycle takes (segment / perStage) * rate engine
       ticks, and both numbers come from somewhere real rather than from taste.

       seg1 is the frame at which the clip stops being the idle animation, measured from
       the per-frame node motion in the baked pack; 0 means "the whole clip idles".

       THREE structures have one. The Construction Yard's second segment is its
       BSTATE_ACTIVE animation, the yard building something.

       ATWR AND EYE SHARE ONE AUTHORED EVENT at t = 153760..160000, bake indices 963..1002.
       THIS USED TO SAY "the weapon discharge" AND THAT WAS WRONG. Walked node by node, the
       tail is the antenna masts and dishes FALLING OVER: three tall things travel and tip,
       nothing extends, nothing emits, nothing becomes visible that was not. Slot 11 is not
       the Ion Cannon at all, the cartridge names it GDI_STR_ADVCOMZ1, the Advanced
       Communications Centre, and neither model carries beam geometry, a beam texture or a
       visibility channel. So the event is a destruction sequence, not a firing one. That
       changes the label and not the decision: an animation with no trigger is declined
       either way, and a building collapsing on a timer would be worse than a gun firing on
       one. ATWR's T track holds (-199.384, 126.241, 1141.580) from
       t = -320 all the way to t = 153761 and only then travels, in three keys; EYE's two
       extra nodes 0x801BD5D0 and 0x801BDD10 have their FIRST key at t = 153760 and exist
       for nothing else. Both nodes' delta is identity at bake index 0, so ending the idle
       at 963 loses nothing.

       963 is the BAKE index, not the cartridge frame. The extractor's f0 is -2 on both
       slots (a T key at t = -320), so bake index = cartridge frame + 2, and writing 961
       here would cut the idle two frames short.

       Neither EYE nor ATWR has a BSTATE_ACTIVE row in bdata.cpp's _anims[] (only OBELISK,
       BARRACKS, CONST, HELIPAD, REFINERY, REPAIR, TEMPLE and WEAP do), so the tail now
       never plays -- which is the point. It was playing at random before, because a
       three-stage idle counter was being mapped across the whole clip and landing inside
       the tail. Declining to play an animation we cannot yet trigger is honest; collapsing
       a building that nothing has destroyed is not. The driver it would need is a
       registered gap.

       THE IDLE WINDOW, idle0..idle1, is a second fence inside the idle segment, and only
       EYE carries one. Its authored idle is 963 frames and only the first 113 of them are
       a dish turning: cartridge frames 0..113 are one clean sweep of 412 degrees about the
       vertical (a full turn at frame 100, 0.46 degrees from rest), and everything after
       that is the dish tumbling through its remaining key poses, boresight to the sky at
       frame 288, upside down at 384, at the ground at 480, over again at 744..936. Read
       off the console's own curve evaluator, not off ours, so it is the authored motion
       and not an extraction error; it was reported as the dish turning on the wrong axis
       and in on itself. The console itself never plays any of it: its counter stays at
       frame 0 and the dish stands still. Holding it still would be the faithful answer;
       the choice made here is to loop the one segment that reads as a radar dish,
       cartridge frames 0..100, bake indices 2..102 (the extractor's f0 is -2), which at
       3.6 degrees a frame joins back onto itself with no visible seam because frame 100
       is within half a degree of frame 0. The loop lerps INTO idle1 and wraps to idle0,
       so idle1 is the last frame the eye sees and not a frame it holds. A deliberate
       deviation from the console, registered as such. */
    struct Arm {
        const char* type; float perStage; int rate; bool folded; int seg1;
        int idle0, idle1;   /* bake indices; both 0 = the whole idle segment */
    };
    static const Arm ARMS[] = {
        { "FACT", 1.0f,     3,  false, 50,  0, 0   },  /* RAM 0x8003DFC0  frame = stage       */
        { "EYE",  1.0f,     4,  false, 963, 2, 102 },  /* RAM 0x8003DDE8  frame = stage       */
        { "HQ",   1.0f,     4,  false, 0,   0, 0   },  /* RAM 0x8003DDD0  frame = stage       */
        { "PYLE", 10.0f,    3,  false, 0,   0, 0   },  /* RAM 0x8003E1A4  frame = stage * 10  */
        { "AFLD", 2.0f,     3,  false, 0,   0, 0   },  /* RAM 0x8003DF48  frame = stage * 2   */
        { "HAND", 10.0f,    3,  false, 0,   0, 0   },  /* RAM 0x8003DE00  frame = stage * 10  */
        { "V19",  2.5f,     4,  false, 0,   0, 0   },  /* RAM 0x8003E1C8  frame = stage * 2.5 */
        { "NUKE", 1.0f,     15, true,  0,   0, 0   },  /* RAM 0x8003DF64  stage<20 ? stage : 39-stage */
        { "NUK2", 1.0f,     15, true,  0,   0, 0   },
        /* ATWR HOLDS ITS REST POSE, and the 0 below is the reason rather than an omission.
           Every other arm here borrows a real BSTATE_IDLE row out of bdata.cpp's _anims[]:
           FACT from STRUCT_CONST, EYE from STRUCT_EYE, HQ from STRUCT_RADAR, PYLE and HAND
           from STRUCT_BARRACKS, AFLD from STRUCT_AIRSTRIP, V19 from STRUCT_PUMP, NUKE and
           NUK2 from the two power plants. STRUCT_ATOWER has no row in that table at all, so
           its idle AnimControlType is whatever the BuildingTypeClass constructor leaves
           behind: {Start 0, Count 1, Rate 0} (bdata.cpp:3743-3745). One frame, rate zero.
           Begin_Mode hands that Rate straight to Set_Rate, a StageClass with rate 0 stops
           counting, and the arm is frame = stage, so the only frame it can ever address is
           frame 0. There is no rate to borrow and no stage domain to spread across, which
           means a counter here is not standing in for the engine's counter, it is an
           invention with nothing behind it. The stage survey further down says the same
           thing from the other side: our own stage sits at 0 forever for this type.

           And it is an expensive invention. Measured off the baked slot: the dish pod at
           the mast top leaves its rest pose by up to 73 degrees and travels over 400 model
           units across the idle segment, and the horizontal weapon pod swings 19 degrees
           over that segment's first 200 frames. The whole top of the tower therefore points
           somewhere different depending on when you look at it, which is exactly how the
           Advanced Guard Tower was reported: as a building that keeps turning up rotated a
           different way. This is the same call the function already makes for HAND, for the
           War Factory's frames 60..100 and for the collapse tail below -- an animation whose
           driver we do not have is declined, not run on a timer.

           perStage stays the cartridge's own arm constant and seg1 stays where it is, so
           the tail is still fenced off precisely where it always was. */
        { "ATWR", 1.0f,     0,  false, 963, 0, 0   },  /* RAM 0x8003DDB8  frame = stage       */
    };
    const Arm* arm = NULL;
    for (size_t i = 0; i < sizeof(ARMS) / sizeof(ARMS[0]); i++)
        if (!strcmp(type, ARMS[i].type)) { arm = &ARMS[i]; break; }
    if (!arm)
        return -1.0f;

    /* Which segment of the clip the engine's own BState selects. A building with no second
       segment ignores its BState entirely and idles, exactly as before. */
    int f0 = 0, f1 = frames;
    if (arm->seg1 > 0 && arm->seg1 < frames) {
        if (o.doing == BS_ACTIVE) { f0 = arm->seg1; f1 = frames; }
        else                      { f0 = 0;         f1 = arm->seg1; }
    }
    /* ...and the idle window inside that, when the row carries one (see the table). The
       window's end is a lerp target, not a held frame, so the clamp below lets the frame
       run up to it rather than stopping one short. */
    bool window = false;
    if (o.doing != BS_ACTIVE && arm->idle1 > arm->idle0 && arm->idle1 < f1) {
        f0 = arm->idle0; f1 = arm->idle1; window = true;
    }
    const int segFrames = f1 - f0;
    if (segFrames <= 1)
        return (float)f0;

    /* AN ARM WITH NO ENGINE RATE HOLDS ITS REST POSE. `rate` is ticks-per-stage taken from
       bdata.cpp's _anims[], and 0 there does not mean "as fast as possible": it is the
       number Begin_Mode passes to Set_Rate, and a StageClass with rate 0 never counts, so
       the arm's stage input is frozen and frame 0 is the only frame the arm can address. A
       structure type with no _anims[] row at all inherits {Start 0, Count 1, Rate 0} from
       the BuildingTypeClass constructor and lands here too, which is the ATWR case above.

       Deliberately ABOVE the free-running counter rather than folded into it. That counter
       is justified by walking a segment at the DOS building's own idle rate; a type with no
       idle rate gives it no speed to walk at and no stage domain to spread, so there is
       nothing for it to reproduce. Every other row in the table carries a real borrowed
       rate and is untouched by this. */
    if (arm->rate <= 0)
        return (float)f0;

    /* AN ARM WHOSE STEP IS LONGER THAN ITS OWN CLIP IS NOT INDEXING THAT CLIP, so hold the
       rest pose instead of cycling it.

       The Hand of Nod is the case this exists for, and it was reported twice by different
       players two days apart: the building holds a globe above the fist, and it was being
       dropped to the ground and picked up again, over and over. One report called it
       dribbling a ball and the other joked that Nod had a new weapon.

       Measured, on a mission where a Hand of Nod stands and does nothing: the baked mesh has
       animFrames = 2, while HAND's arm (RAM 0x8003DE00) is frame = stage * 10. A counter
       stepping ten frames at a time across a two-frame clip is not an animation, it is a
       modulo, and it flips between the two authored poses forever. The frame numbers the
       dump prints across seven ticks are 0, 1, 0.67, 0, 1, 0.67, 0.

       Frame 0 is the correct pose, and the reason is stronger than "the counter is dead".
       HAND is the only armed structure whose baked clip is an EXCERPT rather than the start
       of the cartridge's own timeline: the extractor cut cartridge frames 0..98 because they
       all hold one identical pose and kept 99..100, so this pack's frame 0 IS that held pose
       and its frame 1 is the single jump at the very end. Now take the arm at its word.
       frame = stage * 10, and the 1995 engine's _anims[] gives STRUCT_BARRACKS Count 10 in
       both BSTATE_IDLE and BSTATE_ACTIVE (bdata.cpp), so stage runs 0..9 and the arm spans
       cartridge frames 0..90. That range does not intersect [99,100] at any stage. The
       cartridge's own arm can therefore never reach the jump, whatever drives the counter,
       and every frame it CAN reach is the pose this pack calls frame 0. On the console the
       stage does not move either, which says the same thing a second way.

       So the globe held up is not a preference, it is the only pose the arm addresses.

       The free-running counter this project substitutes for the dead stage counter is
       deliberate and stays, because reproducing "every structure stands still" would delete
       almost every structure animation in the game. It is justified only where the clip is
       long enough to read as motion. This is the one place where it is not, and the test is
       the arm's own constant rather than a frame count picked by eye: if a single stage
       advances further than the whole segment, the arm and the clip do not belong to each
       other. Checked against every armed type, only HAND trips it. FACT, EYE, HQ and ATWR
       step 1 frame per stage over 50, 100 (its idle window), 49 and 963; AFLD steps 2 over
       41; V19 steps 2.5
       over 141; NUKE and NUK2 step 1 over 40; PYLE, which is this same building on the other
       side and whose flag speed is confirmed correct, steps 10 over 301.

       This is the same call the file already makes twice above: the War Factory's frames
       60..100 and the collapse tail on ATWR and EYE are both animations the cartridge's own
       arm never reaches, and both are declined rather than played on a timer.

       WHAT IS NOT SETTLED, and is registered rather than guessed at: what the second pose is
       FOR, and what triggers it. It is one jump at the very end of a timeline whose first 99
       frames are one held pose, and nothing yet found says what fires it. Declining to play
       it costs nothing, because no stage of the arm addresses it. */
    if (arm->perStage >= (float)segFrames)
        return (float)f0;

    /* WHY THE STAGE FREE-RUNS instead of reading the brain's `dostage`, which is the
       quantity the cartridge's arms actually index. Two independent reasons, and the
       second is new this session:

       (1) The 1995 idle animation and the cartridge's 3-D clip are not the same length and
           are not close. bdata.cpp gives the Construction Yard FOUR idle stages and the
           cartridge authored it a fifty-frame idle segment; driving fifty frames from four
           stages plays 8% of it in a four-step stutter. Measured on SCB13EA, our stage
           cycles 0..3 for FACT, 0..15 for EYE, 0..5 for PROC, and sits at 0 forever for
           ATWR, GTWR, SILO and WEAP.
       (2) The console's own counter cannot settle it either, because on the cartridge it
           does not move at all (Anims flat, rate 0 -- see the header note).

       So the counter is ours, and so is the WRAP. The arms are unclamped (PYLE's writes
       frame = stage*10 with no modulo), and the BEEFED02 curves the clips come from are
       authored as one cycle each, but their evaluator does not fold time into that
       cycle: every descriptor in the cartridge selects the CONSTANT end mode of the cycle
       controller at RAM 0x8007F264, which holds the last key once the period is over (an
       earlier reading of its `base += n*period` arithmetic as a wrap was the CYCLE mode,
       which nothing selects). Looping the authored cycle is this renderer's convention,
       chosen because a flag that ripples once and freezes would be worse than one that
       keeps rippling. The rate has no free parameter: perStage frames per stage, rate
       engine ticks per stage, wrapped by the segment length.

       THE 2x, AND WHY IT IS PROBABLY A CORRECTION RATHER THAN A FUDGE. the project owner watched the
       Barracks flag at the rate above and asked for double, then confirmed the result as
       correct. The rate has one borrowed term in it: `rate` is DOS's ticks-per-stage, i.e.
       stages counted against the 15 Hz GAME TICK. The N64 runs its display at roughly
       30 Hz, and a console that advances this counter once per VIDEO frame rather than
       once per game tick would run at exactly twice our speed -- which is the factor the project owner
       arrived at independently by eye. Implemented as that hypothesis and named for it.
       IT IS STILL NOT A DECODE: the console's clock source was never found (see
       docs/animation-drivers.md section 8). If someone later reads it out of the ROM, this
       constant is the thing to delete. Driven off g_engineFrame, never a wallclock, so two
       --shot runs stay byte-identical. */
    const int span = arm->folded ? (segFrames - 1) * 2 : segFrames;
    if (span <= 0)
        return (float)f0;
    const float ANIM_VIDEO_VS_TICK = 2.0f;
    const float ticksPerStage = (arm->rate > 0 ? (float)arm->rate : 1.0f)
                              / ANIM_VIDEO_VS_TICK;
    /* Fractional for the same reason as mesh_anim_t above: the counter used to be an
       int, so the Barracks flag and every other arm advanced in whole frames on the
       15 Hz tick and held each one for four presented frames. The ARITHMETIC is
       unchanged, including the fold; only the type is. */
    const float counter = engine_time() / (ticksPerStage > 0.0f ? ticksPerStage : 1.0f);
    float t = fmodf(counter * arm->perStage, (float)span);
    if (t < 0.0f) t += (float)span;
    float frame = t;
    if (arm->folded && t >= (float)segFrames)   /* ...and back down again */
        frame = (float)((segFrames - 1) * 2) - t;
    const float last = window ? (float)segFrames : (float)(segFrames - 1);
    if (frame < 0.0f) frame = 0.0f;
    if (frame > last) frame = last;
    return (float)f0 + frame;
}

float mesh_anim_t(const PackMesh& m)
{
    if (m.animFrames <= 0)
        return -1.0f;
    const int tpf = m.animTicksPerFrame > 0 ? m.animTicksPerFrame : 1;
    /* The clip table's first entry is the idle loop by convention (the baker writes the
       t = 0 range first). A mesh with no clip table loops over all its frames. */
    int f0 = 0, f1 = m.animFrames;
    bool loop = true;
    if (!m.clips.empty()) {
        f0 = m.clips[0].t0 / tpf;
        f1 = m.clips[0].t1 / tpf;
        loop = m.clips[0].loop != 0;
        if (f1 <= f0 || f1 > m.animFrames) { f0 = 0; f1 = m.animFrames; }
    }
    const int span = f1 - f0;
    if (span <= 0)
        return -1.0f;
    /* FRACTIONAL, which is the whole of the smoothing. This was
     *     const int t = g_engineFrame / tpf;  return f0 + (t % span);
     * so the clip advanced one whole frame per engine tick and sat there for the four
     * presented frames that follow it. draw_mesh's two-keyframe lerp has been waiting
     * for the remainder since the day it was written.
     *
     * fmodf rather than %, and the negative fold below it because g_engineFrame is -1
     * until the first dump lands. */
    const float t = engine_time() / (float)tpf;
    if (!loop && t >= (float)span)
        return (float)(f1 - 1);
    float w = fmodf(t, (float)span);
    if (w < 0.0f) w += (float)span;
    return (float)f0 + w;
}

int wobble_of(const SimObject& o)
{
    if (o.wobmode >= 0)
        return o.wobmode;
    if (evhc_suspension_vehicle(o)) return WOBBLE_SUSPENDED;
    /* (Red Alert's vessels: only its remastered models are meshes, evhc_mod.h) */
    if (o.kind == K_VESSEL)
        return WOBBLE_SHIP;
    if (o.kind != K_UNIT)
        return WOBBLE_NONE;
    if (!strcmp(o.type, "BOAT") || !strcmp(o.type, "LST"))
        return WOBBLE_SHIP;
    return WOBBLE_VEHICLE;
}

const char* const LIVERY_NAME[LIVERY_COUNT] = {
    "GOLD", "LTBLUE", "RED", "GREEN", "ORANGE", "BLUE", "GREY", "BROWN"
};

/* What that ramp becomes under each PlayerColorType: DOS palette entries
   Remap<colour>[176+k] read out of TEMPERAT.PAL with the 6-bit DAC widened by << 2.
   Gold keeps its original texture. Multiplayer light blue is built from this table,
   independently of the cartridge's campaign Nod decode; house_colour reads the same
   ramp for flags and swatches. */
const unsigned char LIVERY_BAND[LIVERY_COUNT][16][3] = {
    { {244,212,120},{220,188,104},{196,168, 92},{176,148, 80},
      {136,112, 56},{ 96, 76, 36},{ 56, 44, 20},{ 16, 12,  4},
      {192,172, 96},{168,152, 84},{144,136, 76},{124,116, 64},
      {108,100, 56},{ 88, 84, 44},{ 72, 68, 36},{ 56, 52, 28} },
    { {216,252,252},{220,220,228},{192,192,208},{164,164,188},
      {100,100,124},{ 72, 72, 92},{ 44, 44, 60},{  0,  0,  0},
      {192,192,208},{164,164,188},{132,132,156},{100,100,124},
      { 72, 72, 92},{ 56, 72, 76},{ 52, 52, 52},{ 36, 44, 52} },
    { {244,  0,  0},{220, 20,  8},{196, 40, 20},{172, 52, 28},
      {120, 48, 36},{ 96,  8,  0},{ 56, 32, 20},{ 16,  0,  0},
      {196, 40, 20},{172, 52, 28},{152, 48, 36},{120, 48, 36},
      {112, 24,  0},{ 88, 44, 28},{ 56, 32, 20},{ 56, 32, 20} },
    { {252,252, 84},{208,240,  0},{160,224, 28},{140,200,  8},
      { 60,152, 56},{ 60,100, 56},{ 40, 68, 36},{ 24, 24, 24},
      {160,224, 28},{140,200,  8},{172,176, 32},{  0,168,  0},
      { 60,152, 56},{ 72,120, 68},{ 60,100, 56},{ 48, 84, 44} },
    { {236,172, 72},{228,148, 48},{212,120, 16},{196, 96,  0},
      {164, 56,  0},{136, 24,  0},{ 96,  8,  0},{ 16,  0,  0},
      {212,120, 16},{196, 96,  0},{180, 72,  0},{164, 56,  0},
      {152, 40,  0},{136, 24,  0},{112,  8,  0},{ 16,  0,  0} },
    { {  0,168,168},{116,148,156},{100,128,136},{  0,112,112},
      {  4, 92,100},{ 16, 60, 80},{  4,  4,  8},{  0,  0,  0},
      {100,128,136},{  0,112,112},{  4, 92,100},{  8, 76, 92},
      { 16, 60, 80},{ 20, 52, 72},{ 36, 44, 52},{  4,  4,  8} },
    { {216,216,216},{188,188,188},{160,160,160},{132,132,132},
      {108,108,108},{ 80, 80, 80},{ 52, 52, 52},{ 24, 24, 24},
      {188,188,188},{160,160,160},{132,132,132},{108,108,108},
      {108,108,108},{ 80, 80, 80},{ 80, 80, 80},{ 52, 52, 52} },
    { {252,196,120},{164,120, 88},{168,112, 76},{128, 92, 72},
      {104, 76, 56},{ 72, 36, 24},{ 56, 32, 20},{ 16,  0,  0},
      {164,120, 88},{128, 92, 72},{128, 92, 72},{104, 76, 56},
      {104, 76, 56},{ 72, 36, 24},{ 72, 36, 24},{ 56, 32, 20} }
};

bool g_teamColours = true;
