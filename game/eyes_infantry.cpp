/* eyes_infantry.cpp -- soldiers, corpses and construction.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool dosinf_draw_sprite(const SimObject& o)
{
    std::map<std::string, DosInfType>::iterator ti = g_dosInfTypes.find(o.type);
    if (ti == g_dosInfTypes.end())
        return false;                 /* let the N64 path shout about the miss */
    const DosInfType& t = ti->second;

    /* Walking or standing: the only evidence is that he moved (see AnimState). */
    float phase = 0.0f;
    bool walking = false;
    std::map<int, AnimState>::iterator ai = g_anim.find(o.id);
    if (o.id >= 0 && ai != g_anim.end()) {
        phase = ai->second.phase;
        walking = ai->second.still <= WALK_COAST_TICKS;
    }

    int hs = SPRH_GDI;
    const int liv = sprite_livery(o, &hs);   /* row 0 gold, 1 ltblue; civs carry both */
    int anim = walking ? DA_WALK : DA_STAND;
    /* The engine's live Do beats the renderer's movement inference: a firing man
       raises his rifle, a man under fire lies down, fires prone, crawls, gets up
       (dosinf_live_slot). E6 has no fire art and falls back to STAND, as before. */
    const int live = o.dying ? -1 : dosinf_live_slot(o.doing);
    if (live >= 0)
        anim = live;
    if (o.dying)
        anim = dosinf_death_slot(o.doing);
    if (t.strip[hs][anim] < 0) anim = DA_STAND;
    if (t.strip[hs][anim] < 0) return false;
    /* THE REMASTERED SPRITE IF ONE WAS ASKED FOR AND ONE COULD BE BUILT. The livery is
       baked into the strip, so the seat is part of the key: rows 0 and 1 are the two the
       pack bakes, 2..7 the seats dosinf_livery_build would otherwise recolour. A failure
       here is not an error, it is the DOS sprite -- which is also what a machine with no
       install draws, and what a type the Remaster does not carry draws. */
    int si = t.strip[hs][anim];
    int nativeAction=-1,nativeStrip=-1;
    if (new_sprite_active(o)) {
        nativeAction=o.doing>=0&&o.doing<31?o.doing:(walking?3:0);
        nativeStrip=new_sprite_strip(nativeAction,liv<0?hs:liv);
    }
    if (nativeStrip>=0) si=nativeStrip;
    else if (fx_infset_get() == FX_INF_REMASTER) {
        const int lv = (liv < 0) ? hs : liv;
        const int rs = rm_inf_strip(o.type, anim, lv, t);
        if (rs >= 0) si = rs;
    }
    const DosStrip& sp = g_dosStrips[si];

    /* The engine's facing math, verbatim. Deaths are non-directional. The CAM_ORTHO
       screen-yaw bias is absorbed the same way the N64 path absorbs it. */
    int facenum = 0;
    if (sp.facings > 1 && o.face >= 0)
        facenum = nativeStrip>=0 && sp.facings==2
            ? (((o.face+sprite_facing_bias())&255)<128?1:0)
            : dosinf_facenum(o.face + sprite_facing_bias());

    int stage = 0;
    if (nativeStrip>=0) {
        stage=o.dostage>=0?o.dostage:(nativeAction==3?(int)floorf(phase):0);
        if(stage<0)stage=0;
        stage=o.dying?std::min(stage,sp.stages-1):stage%sp.stages;
    } else if (anim == DA_WALK && sp.stages > 1) {
        stage = (int)floorf(phase) % sp.stages;
        if (stage < 0) stage += sp.stages;
    } else if (anim == live && sp.stages > 0) {
        /* The engine's own Fetch_Stage() drives the live-combat anims (Draw_It
           does stage % Count); src_stages maps it onto a strip that was
           subsampled to fit the Voodoo 2 texture (only E4's 16-as-8 in v2). */
        const int src = sp.src_stages > 0 ? sp.src_stages : sp.stages;
        int s = o.dostage > 0 ? o.dostage : 0;
        s %= src;
        stage = s * sp.stages / src;
    } else if (o.dying) {
        stage = o.dostage > 0 ? o.dostage : 0;
        if (stage >= sp.stages) stage = sp.stages - 1;   /* hold the last frame */
    }
    int frame = facenum * sp.stages + stage;
    if (frame < 0) frame = 0;
    if (frame >= sp.frames) frame = sp.frames - 1;

    if (nativeStrip>=0 && g_dumpanim && !g_spriteShadowPass) {
        printf("NEWSPRITES|pick|id=%d|action=%d|facing=%d|stage=%d|source=%d\n",o.id,nativeAction,facenum,stage,
               ns_frame(g_nsPack.actions[nativeAction],facenum,stage,o.dying));
    }
    if (g_dumpanim && !g_spriteShadowPass) {
        AnimPick ap;
        ap.id = o.id; ap.set = sp.name; ap.anim = anim; ap.oct = facenum;
        ap.stage = stage; ap.frame = frame; ap.phase = phase;
        g_animPicks.push_back(ap);
    }

    /* Frame's texel rect on the grid sheet. */
    const int gx = (frame % sp.cols) * sp.fw;
    const int gy = (frame / sp.cols) * sp.fh;
    const float u0 = (float)gx / (float)sp.texw;
    const float u1 = (float)(gx + sp.fw) / (float)sp.texw;
    const float v0 = (float)gy / (float)sp.texh;
    const float v1 = (float)(gy + sp.fh) / (float)sp.texh;

    /* A strip built from art at another resolution carries its own scale, so the same
       sized man comes off a much bigger cell. The pack's strips leave it zero. */
    const float tpu = inf_card_tpu(sp.tpu > 0.0f ? sp.tpu : sprite_texels_per_unit());
    const float wid = (float)sp.fw / tpu;
    /* THE CARD IS PLACED ON THE MAN, NOT ON THE CELL. sp.drop is how far this strip's
       bottom row falls below his ground line and sp.ox how far its centre lies right of
       his anchor column, both in the strip's own texels; dividing by the strip's own tpu
       turns them into the world units the quad is built in. Every strip the 1995 pack
       bakes leaves both zero -- its actions already share one feet line -- so this is
       arithmetic with no effect there and the DOS and cartridge sprites do not move. */
    const float offw  = sp.ox   / tpu;
    /* THE ROWS BELOW HIS GROUND LINE ARE FOLDED ONTO THE GROUND, NOT SUNK INTO IT. A
       positive drop means the cell carries rows under the man's feet: a flame jet, a
       muzzle flash, a rocket exhaust, the lower half of a prone body. Lowering the whole
       card by that much so his feet land on the terrain, which is what this used to do,
       put those rows UNDER the terrain surface, and since the card leans back at the
       camera pitch the ground plane cuts it drop/cos(pitch) rows up rather than drop:
       47 rows of flame under a standing flamethrower cost him 66 to 78 rows of a 166-row
       cell, which is his boots to his knees, and a prone flamethrower (68 rows under the
       line, 56 rows of body straddling it) vanished at far zoom. The depth test against
       the terrain hid it; nothing about the strip was wrong.

       So the card is split at the ground line. The rows above it stand on the terrain as
       one upright quad, exactly today's card with its bottom trimmed; the rows below it
       lie flat on the ground in front of him, toward the camera, which is what the 2D
       game's blit means by those rows in the first place. `dn` is the fold, in this
       strip's texels, clamped so a cell that is all overhang cannot go negative. */
    float dn = sp.drop;
    if (dn < 0.0f) dn = 0.0f;
    if (dn > (float)sp.fh) dn = (float)sp.fh;
    /* A NEGATIVE DROP RAISES THE CARD ALONG ITS OWN PLANE. The cell ends above the ground
       line (a walk whose crop stops short of the feet line), so the base goes up the card
       by that much and the line the art stands on is again exactly at the ground. A
       vertical raise, which this used to be, left that line low by |drop|(1 - cos pitch),
       two or three rows. */
    const float raisew = sp.drop < 0.0f ? -sp.drop / tpu : 0.0f;
    /* + o.ylift: a rider stands on the LST's deck plate, not in the water. Zero for
       every object that came out of g_objects. The lift has to enter here rather
       than through a matrix push because the Glide port has no matrix stack, so
       every billboard is emitted with explicit vertices. */
    /* The ground is sampled under the MAN (o.wx, o.wz), never under the shifted card:
       ox slides the art across him, it does not move him to other ground. */
    const float gnd = terrain_y(o.wx, o.wz) + o.ylift;
    const float bx = o.wx + g_bbRight[0] * offw + g_bbUp[0] * raisew;
    const float bz = o.wz + g_bbRight[2] * offw + g_bbUp[2] * raisew;
    const float by = gnd + g_bbRight[1] * offw + g_bbUp[1] * raisew;
    /* The two heights, in world units: what stands and what lies. The pack's own strips
       and the cartridge's have drop 0, so dn is 0, hUp is the whole cell, and the single
       quad below is emitted with the vertices it has always had. */
    const float hUp   = ((float)sp.fh - dn) / tpu;
    const float hFlat = dn / tpu;
    /* The texture row of the crease. v runs top to bottom, so the ground line sits
       (fh - dn) rows down the cell. With no fold it is v1 itself, not v1 recomputed
       through a multiply that could land an ulp away from it. */
    const float vG = dn > 0.0f ? v0 + (v1 - v0) * (((float)sp.fh - dn) / (float)sp.fh)
                               : v1;

    /* ONE LINE PER (type, action) PER RUN, so a gate can read where the card was actually
       put rather than trusting that the offsets above were applied. dy is the card's base
       against the ground under him, in cells: 0 for every strip that stands on its ground
       line, and the along-card raise's vertical part for a negative drop. up and flat are
       the fold in texels and must sum to fh; lift is the along-card raise in texels. */
    if (g_dumpanim && !g_spriteShadowPass && sp.tpu > 0.0f) {
        static std::set<std::string> seen;
        char k[96];
        snprintf(k, sizeof k, "%s|%d", sp.name, anim);
        if (seen.insert(std::string(k)).second)
            printf("RMINF|place|%s|%s|drop=%.0f|ox=%.0f|tpu=%.3f|dy=%.4f|dx=%.4f"
                   "|fh=%d|up=%.0f|flat=%.0f|lift=%.0f\n",
                   sp.name, anim >= 0 && anim < DI_SLOT_COUNT ? DI_SLOT_NAME[anim] : "?",
                   sp.drop, sp.ox, tpu,
                   by - gnd, offw,
                   sp.fh, (float)sp.fh - dn, dn, raisew * tpu);
    }

    const float rx = g_bbRight[0] * wid * 0.5f;
    const float ry = g_bbRight[1] * wid * 0.5f;
    const float rz = g_bbRight[2] * wid * 0.5f;
    const float ux = g_bbUp[0] * hUp, uy = g_bbUp[1] * hUp, uz = g_bbUp[2] * hUp;

    /* The shadow caster is a silhouette and reads this sheet for its alpha only, so it
       stays on the pack's own texture and a player's colour costs nothing here. Only the
       standing part casts: the folded rows are on the ground already. */
    if (g_spriteShadowPass) {
        fx_emit_sprite_shadow(o, sp.gl, u0, u1, v0, vG, wid, hUp, bx, by, bz);
        return true;
    }

    /* THE PLAYER'S OWN SHEET WHERE ONE WAS BUILT. The extra sheets are made from the GOLD
       row, and a type's two house rows are the same art with one palette band swapped --
       same crops, same grid, same frame count -- which is why every number worked out
       above can be reused against the other row's texture. That is checked rather than
       assumed, and any disagreement keeps the side's own sheet: a soldier in the wrong
       colour is a nuisance, a soldier reading a frame off the wrong grid is a garble. */
    GLuint tex = sp.gl;
    /* A remastered strip already IS the seat's colour -- the uniform was repainted while
       the sheet was assembled -- so the extra-sheet lookup is skipped rather than left to
       find a zero, which would also have worked but only by accident. tpu is the tell:
       only a strip built at another resolution carries one. */
    if (liv >= 1 && sp.tpu <= 0.0f) {
        const int li = dos_livery_index(liv);
        const int gi = t.strip[SPRH_GDI][anim];
        if (gi >= 0 && gi < (int)g_dosStrips.size()) {
            const DosStrip& gs = g_dosStrips[gi];
            if (gs.gl_extra[li] && gs.texw == sp.texw && gs.texh == sp.texh
                && gs.cols == sp.cols && gs.fw == sp.fw && gs.fh == sp.fh
                && gs.frames == sp.frames)
                tex = gs.gl_extra[li];
        }
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    /* The palette carries the colour, so white is the neutral modulate -- except that
       the shroud darkens whatever stands in it. A sprite is one quad, so it takes the
       console's per-node sample at the object's own position rather than the per-vertex
       gradient the meshes get; an infantryman is about a cell wide and a gradient across
       him would be invisible anyway. Without this an unshrouded-bright soldier stands in
       pitch-black shroud while the tree beside him is correctly dim. */
    {
        const float e = g_objShroud ? shroud_env_at(o.ex, o.ez) : 0.0f;
        const float k = 1.0f - e;
        glColor3f(k, k, k);
    }
    if (o.roll) rollfall_billboard_begin(o, bx, by, bz);
    if (dn <= 0.0f) {
        /* No rows below the ground line: the one card, as always. */
        glBegin(GL_QUADS);
        glTexCoord2f(u0, v1); glVertex3f(bx - rx,      by - ry,      bz - rz);
        glTexCoord2f(u1, v1); glVertex3f(bx + rx,      by + ry,      bz + rz);
        glTexCoord2f(u1, v0); glVertex3f(bx + rx + ux, by + ry + uy, bz + rz + uz);
        glTexCoord2f(u0, v0); glVertex3f(bx - rx + ux, by - ry + uy, bz - rz + uz);
        glEnd();
        if (o.roll) glPopMatrix();
        return true;
    }

    /* THE FOLD. The crease is the ground line, lifted off the terrain by the same margin
       the vehicle shadows use so neither quad z-fights the ground it lies on; the two
       quads share the crease's two vertices exactly, so the seam is watertight.

       The flat part runs along the ground TOWARD the camera, and it is stretched. The
       upright card lies in the image plane and projects one to one, but a length on the
       ground projects onto screen-up by only sin(pitch), the size of g_bbUp's horizontal
       component. Dividing the flat length by that puts every folded row on screen at the
       same pixels per texel as the rows above the crease, so on level ground the picture
       is the 2D game's blit row for row: no step in scale where a prone body or a
       diagonal flame crosses the line. The clamp guards a camera looking straight down
       the card, where the horizontal component vanishes. */
    float fwx = -g_bbUp[0], fwz = -g_bbUp[2];
    float proj = sqrtf(fwx * fwx + fwz * fwz);
    if (proj < 1e-4f) { fwx = 0.0f; fwz = 1.0f; proj = 1e-4f; }
    else              { fwx /= proj; fwz /= proj; }
    if (proj < 0.1f) proj = 0.1f;
    const float len = hFlat / proj;
    const float lift = 0.012f;
    const float fxl = fwx * len, fzl = fwz * len;
    const float cy = by + lift;                       /* the crease's height */
    const float ax = bx - rx + fxl, az = bz - rz + fzl;   /* the far edge's ends */
    const float ex = bx + rx + fxl, ez = bz + rz + fzl;
    const float ay = terrain_y(ax, az) + o.ylift + lift;
    const float ey = terrain_y(ex, ez) + o.ylift + lift;
    glBegin(GL_QUADS);
    /* standing: crease to top */
    glTexCoord2f(u0, vG); glVertex3f(bx - rx,      cy - ry,      bz - rz);
    glTexCoord2f(u1, vG); glVertex3f(bx + rx,      cy + ry,      bz + rz);
    glTexCoord2f(u1, v0); glVertex3f(bx + rx + ux, cy + ry + uy, bz + rz + uz);
    glTexCoord2f(u0, v0); glVertex3f(bx - rx + ux, cy - ry + uy, bz - rz + uz);
    /* lying: crease to the cell's bottom row, out along the ground */
    glTexCoord2f(u0, v1); glVertex3f(ax,      ay,      az);
    glTexCoord2f(u1, v1); glVertex3f(ex,      ey,      ez);
    glTexCoord2f(u1, vG); glVertex3f(bx + rx, cy + ry, bz + rz);
    glTexCoord2f(u0, vG); glVertex3f(bx - rx, cy - ry, bz - rz);
    glEnd();
    if (o.roll) glPopMatrix();
    return true;
}

int dosmake_strip_for(const SimObject& o)
{
    if (!g_dosmakeOn || o.kind != K_BUILDING)
        return -1;
    if (o.doing != DOSMAKE_BSTATE_CONSTRUCTION)
        return -1;
    std::map<std::string, DosMakeType>::iterator ti = g_dosMakeTypes.find(o.type);
    if (ti == g_dosMakeTypes.end()) {
        if (g_makeMisses.find(o.type) == g_makeMisses.end()) {
            g_makeMisses[o.type] = 1;
            fprintf(stderr, "dosmake: no buildup art for %s -- drawing the finished "
                            "mesh through its construction\n", o.type);
        }
        return -1;
    }
    /* house.cpp:2186: Nod BUILDINGS remap red in single player; everyone else gold. */
    return ti->second.strip[obj_side(o) == 1 ? 1 : 0];
}

/* The N64 construction look, and the default: while the engine runs
   BSTATE_CONSTRUCTION the building's mesh assembles SECTION BY SECTION (the
   display list's own G_VTX pieces, drawn as a growing prefix by draw_mesh), and a
   sold building sheds sections in reverse -- exactly what the project owner's video of the real
   cart shows. Returns the fraction of the mesh that currently exists, 1.0 when
   not constructing. The stage arithmetic is BuildingClass::Draw_It's own: frame =
   Fetch_Stage(), reversed against the ENGINE's count while Mission is 'Selling'
   (that string is MISSION_DECONSTRUCTION's actual name, mission.cpp:502). */
/* ---- A BUILDING COMES APART WHEN IT DIES -------------------------------------------
 *
 * A destroyed building sits in the engine's heap for a short window with str = 0 and
 * limbo = 0, and until now it was drawn WHOLE for every tick of it, still playing its idle
 * loop, and then simply stopped existing. The fireball, the debris and the crater all land
 * on the first of those ticks, so the explosion was happening around an intact building.
 *
 * It sheds its display-list sections, which is the cartridge's own reveal grammar run
 * backwards and is exactly what a sold building already does. Nothing new is baked and no
 * new art exists: these are the same G_VTX batches the buildup walks forwards.
 *
 * OURS, and labelled: the cartridge has no authored collapse for a general structure, so
 * the SHED is our substitution for one. What is not ours is the window, which is the
 * engine's own, and the section list, which is the cartridge's.
 *
 * WHY THE DIVISOR IS COUNT-1. The window is a whole number of dumped samples at integer
 * offsets 0..N-1. Dividing by N leaves the last sample at (N-1)/N and the shed never
 * reaches empty, so the building pops at the end after all, just a little smaller. Dividing
 * by N-1 puts the last sample exactly on 1.0.
 *
 * Returns -1.0f when the object is not in its death window. */
float structure_death_phase(const SimObject& o)
{
    if (o.kind != K_BUILDING || o.id < 0) return -1.0f;
    if (o.limbo || o.str > 0)             return -1.0f;
    std::map<int, int>::iterator it = g_deathFirstFrame.find(o.id);
    if (it == g_deathFirstFrame.end())
        return 0.0f;                 /* seen by the draw before the parse recorded it */
    const int span = BUILDING_DEATH_TICKS - 1;
    float ph = (float)(g_engineFrame - it->second) / (float)(span > 0 ? span : 1);
    if (ph < 0.0f) ph = 0.0f;
    if (ph > 1.0f) ph = 1.0f;
    return ph;
}

float construction_frac(const SimObject& o)
{
    /* Death first: a dying building is not constructing, and the shed has to beat the
       early-out below, which would otherwise hand back a whole mesh. */
    {
        const float d = structure_death_phase(o);
        if (d >= 0.0f) {
            if (!g_deathShed) return 1.0f;      /* --nodeathshed, the A/B */
            return 1.0f - d;
        }
    }
    if (o.kind != K_BUILDING || o.doing != DOSMAKE_BSTATE_CONSTRUCTION
        || o.makecnt <= 0)
        return 1.0f;
    const int count = o.makecnt;
    int stage = o.dostage > 0 ? o.dostage : 0;
    if (stage >= count)
        stage = count - 1;
    const bool selling = !strcmp(o.mission, "Selling");

    /* The console's assembly runs at TWICE the engine's buildup clock (the project owner,
       comparing this build against the cart): a placed building is fully
       assembled halfway through BSTATE_CONSTRUCTION and then stands complete
       for the rest of it.

       BOTH ARMS ARE THE ROM'S OWN NOW, read out of BuildingClass's 3-D draw at
       RAM 0x8003DB94. It branches on Mission:
           MISSION_CONSTRUCTION   (0x11)  RAM 0x8003DCBC..0x8003DCD4   f = 2*stage/count
           MISSION_DECONSTRUCTION (0x12)  RAM 0x8003DCDC..0x8003DD00   f = 2*(count-stage)/count
       Two corrections fall out of that, and the second is the one that showed:

       (1) OFF BY ONE. We used stage+1 where the cartridge uses stage, so every building
           was one section ahead of the console for the whole buildup.

       (2) THE SELL IS NOT THE MIRROR OF THE BUILD, and we had been drawing it as one.
           `1 - f` sheds the building over the FIRST half of MISSION_DECONSTRUCTION and
           leaves nothing to look at for the second. The ROM's arm does the opposite: a
           sold building stands COMPLETE while stage climbs to count/2 (f >= 1 there) and
           sheds over the second half. Same arithmetic, opposite end.

       (3) AND (2) IS A TRAP, CORRECTED 21 Aug 2026. It reads as observed cartridge
           behaviour and it is not. the project owner: "when selling a structure (Example, the
           powerplant), it takes a very long time for the building to actually sell, and
           animate / unfold and disappear."

           THE CONSOLE'S OWN `count` IS 1. All 64 structure records in data/rom/cnc_eu.z64
           carry Anims[0..5] = {0, 1, 0}: 384 byte-identical triples, because the cartridge
           ships no MAKE.SHP art to patch the BuildingTypeClass constructor defaults with
           (bdata.cpp:3739-3741 against the One_Time patch at :3849). So on hardware the
           sell arm reduces to f = 2*(1 - stage): complete at stage 0, gone at stage 1.
           There is no "stands complete for half the sell" on the console, because there
           is no half of anything -- the whole animation is two frames long.

           The dead half is manufactured HERE, by feeding the console's 2x formula the PC
           GPL build's frame counts, which are the length of each building's own MAKE.SHP:
           20 for a power plant and a barracks, 32 for the Construction Yard. A power
           plant sell is 3.87 s, of which the first 2.00 s is motionless.

           The 2x itself is the project owner's, verified by eye against the cartridge -- but for
           CONSTRUCTION, where a building assembles over the first half and stands finished
           for the second, which is what he compared. The SELL arm was never verified
           against anything, and `construction_frac` has never printed a |SELL| line in any
           recorded run. So the deconstruction sheds across its WHOLE duration below: it is
           what the 1995 original does (MAKE.SHP played backwards, end to end), it is what
           the console does once you notice its animation is two frames rather than twenty,
           and it is the only arm here that was resting on an unchecked inference. */
    /* The section reveal is DISCRETE by construction -- draw_mesh turns this into a whole
       number of display-list sections -- so smoothing here does not make the building grow
       continuously, and it is not supposed to: the cartridge pops its sections in and that
       is the look. What it does do is land each pop at an evenly spaced moment instead of
       clumping them onto whichever tick the stage counter happened to change on. */
    /* BOTH ARMS, and the sell one was missed the first time round. the project owner: "Same when they
       are being sold." The construction arm took the smoothed stage and the deconstruction
       arm was left reading the integer, so selling a building stepped exactly as before
       while placing one did not. */
    float sstage = stage_smooth(o);
    if (sstage < (float)stage) sstage = (float)stage;
    if (sstage > (float)stage + 1.0f) sstage = (float)stage + 1.0f;
    /* NOTE THE MISSING 2x ON THE SELL ARM. It is deliberate; see (3) above. Construction
       keeps it because the project owner checked that against the cartridge. Deconstruction drops it so
       the building sheds continuously from the first tick to the last instead of standing
       untouched for half the time. */
    float f = selling ? ((float)count - sstage) / (float)count
                      : 2.0f * sstage           / (float)count;
    if (f > 1.0f)
        f = 1.0f;
    if (f < 0.0f)
        f = 0.0f;
    const float frac = f;

    if (o.id >= 0) {
        const int key = (int)(frac * 1000.0f);
        std::map<int, int>::iterator li = g_makeLastFrame.find(o.id);
        if (li == g_makeLastFrame.end() || li->second != key) {
            g_makeLastFrame[o.id] = key;
            printf("BUILDUP|%s|%s|frac=%.2f|stage=%d/%d|%s|n64-sections-2x\n", o.type,
                   o.house, frac, stage, count,
                   selling ? "SELL" : "construction");
            fflush(stdout);
        }
    }
    return frac;
}

int g_mcvRigMesh = -2;

int mcvrig_mesh(void)
{
    if (g_mcvRigMesh == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("MCVANIM");
        g_mcvRigMesh = (it == g_pack.type.end()) ? -1 : it->second.mesh;
        if (g_mcvRigMesh >= 0)
            fprintf(stderr, "mcvrig: slot 18 deploy rig resolved from the pack "
                            "(mesh %d)\n", g_mcvRigMesh);
        else
            fprintf(stderr, "mcvrig: no MCVANIM in this pack -- construction yards keep "
                            "the section-by-section reveal (re-bake with bake5.py)\n");
    }
    return g_mcvRigMesh;
}

int g_procRigMesh = -2;
int g_apcDoorMesh = -2, g_tranRampMesh = -2;
bool g_doorsDraw = true;

int door_mesh(const char* code, int* cache)
{
    if (*cache == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find(code);
        *cache = (it == g_pack.type.end()) ? -1 : it->second.mesh;
        if (*cache < 0)
            fprintf(stderr, "doors: no %s in this pack -- the transport will draw without "
                            "its door (re-bake with bake5.py)\n", code);
    }
    return *cache;
}

/* -> the door mesh to draw ALONGSIDE this object, or -1. */
int transport_door_for(const SimObject& o)
{
    /* Aircraft come through as K_OTHER in this renderer's kind enum, so the type name is
       what identifies them, not the kind. */
    if (o.kind == K_BUILDING || o.kind == K_INFANTRY || o.kind == K_TERRAIN) return -1;
    if (!strcmp(o.type, "APC"))  return door_mesh("APCDOOR", &g_apcDoorMesh);
    if (!strcmp(o.type, "TRAN")) return door_mesh("TRANRMP", &g_tranRampMesh);
    return -1;
}

int procrig_mesh(void)
{
    if (g_procRigMesh == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("PROCANIM");
        g_procRigMesh = (it == g_pack.type.end()) ? -1 : it->second.mesh;
        if (g_procRigMesh < 0)
            fprintf(stderr, "procrig: no PROCANIM in this pack -- the refinery will dock "
                            "without its animation (re-bake with bake5.py)\n");
    }
    return g_procRigMesh;
}

/* -> the mesh to draw ALONGSIDE the refinery, or -1. *animT takes its clip frame.

   The arm, transcribed instruction by instruction from RAM 0x8003DFD8, with the engine's
   own refinery stage as its input. Our brain's stage really is that input, with no
   normalisation of any kind, and this is the one arm in the whole table where that is
   provable rather than assumed: bdata.cpp gives STRUCT_REFINERY five animation ranges --
   IDLE {0,6}, FULL {6,6}, ACTIVE {12,7}, AUX1 {19,5}, AUX2 {24,6} -- i.e. stages 0..29,
   and the arm's own hard-coded thresholds are 6, 12, 19, 24, 29 and 30. The cartridge's
   author wrote this against the DOS animation table, which is the same table our brain
   still runs.

       if (stage >= 60) draw nothing at all
       if (stage >= 30) stage -= 30
       if (stage <  6)  PROC frame = 10                      (idle)
       else if (stage < 12) PROC frame = (stage % 2) * 10    (FULL: the lights flash)
       else {
           if      (stage < 19) { rig = stage - 11; own = 1.0 }        (ACTIVE: docking)
           else if (stage < 24) { rig = stage - 11; own = stage - 17 } (AUX1: siphoning)
           else                 { rig = 29 - stage; own = 1.0 }        (AUX2: undocking)
           PROC frame = own * 10
           if (stage != 29) draw slot 20 at rig * 10
       }

   Constants: 10 at RAM 0x80003E2C and 0x80003E34, 1.0 at 0x80003E30. The refinery's own
   frame is computed and then thrown away here, because slot 19 does not move; it is
   written out in full so the next person can see that nothing was dropped. */
int procrig_for(const SimObject& o, float* animT)
{
    *animT = -1.0f;
    if (o.kind != K_BUILDING || strcmp(o.type, "PROC") != 0)
        return -1;
    /* THE BSTATE TEST COMES FIRST, and it is structural rather than a tuning choice.
       BuildingClass::Draw3D reads BState at RAM 0x8003DBF4 and branches
       `bne $v1,$zero -> 0x8003DD20`, the head of the 59-entry per-StructType jump table
       where PROC's two-command arm (RAM 0x8003DFD8) lives. With BState == 0 the ROM falls
       through to the one-command reveal path at 0x8003DC00 and the jump table is never
       reached, so the console physically cannot emit slot 20 for a refinery going up.
       It is a category error as well as a timing slip: during BSTATE_CONSTRUCTION dostage
       is the CONSTRUCTION counter (0..makecnt, 20 for PROC), not the 0..29 IDLE/FULL/
       ACTIVE/AUX1/AUX2 animation stage the thresholds above were written against.
       INSIDE this function rather than at the call site, so the `anims` dump and the draw
       path cannot disagree -- they did, which is why the existing gate was blind to it.
       Measured on SCG01EC --build 6, a PROC built and placed, 80 ticks sampled: 56 with
       bstate==0, of which 21 had the harvester-unload rig drawn (about 1.4 s at 15 Hz).
       This also covers SELLING, which is BSTATE_CONSTRUCTION too. */
    if (o.doing == DOSMAKE_BSTATE_CONSTRUCTION)
        return -1;
    int stage = o.dostage > 0 ? o.dostage : 0;
    if (stage >= 60)
        return -1;                      /* the arm draws nothing at all up here */
    if (stage >= 30)
        stage -= 30;
    if (stage < 12 || stage == 29)
        return -1;                      /* idle and FULL emit the refinery only */
    const int mi = procrig_mesh();
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return -1;
    const PackMesh& m = g_pack.mesh[mi];
    if (m.animFrames <= 1)
        return -1;
    /* THE FRACTIONAL STAGE DRIVES THE FRAME; the INTEGER one decided, above, whether to
       draw at all. Keeping those apart is the whole trick: the on/off thresholds are the
       ROM's own and must stay exact comparisons against the engine's counter, while the
       frame between them is free to be continuous. This is the "Harvester is emptying
       itself into the refinery" animation the project owner named, and it moved 10 frames at a time,
       once every few ticks, because that is how often dostage changes. */
    float sstage = stage_smooth(o);
    if (o.dostage >= 30) sstage -= 30.0f;       /* the same fold the integer took */
    if (sstage < (float)stage) sstage = (float)stage;
    if (sstage > (float)stage + 1.0f) sstage = (float)stage + 1.0f;
    /* Do not let the ramp carry the frame past the end of its own segment: at stage 23
       the arm turns round, and at 28 it stops. */
    if (stage < 24 && sstage > 23.0f) sstage = 23.0f;
    if (stage >= 24 && sstage > 29.0f) sstage = 29.0f;
    const float rig = (stage < 24) ? (sstage - 11.0f) : (29.0f - sstage);
    float frame = rig * 10.0f;          /* RAM 0x80003E34 */
    if (frame < 0.0f) frame = 0.0f;
    if (frame > (float)(m.animFrames - 1)) frame = (float)(m.animFrames - 1);
    *animT = frame;
    return mi;
}

int mcvrig_for(const SimObject& o, float* animT)
{
    *animT = -1.0f;
    if (g_dosmakeOn)                       /* --dosmake asked for the 1995 look */
        return -1;
    if (o.kind != K_BUILDING || strcmp(o.type, "FACT") != 0)
        return -1;
    /* the remastered yard's own deploy out of the remastered MCV (ebld_place.h) */
    if (eplc_owns(o))
        return -1;
    if (o.doing != DOSMAKE_BSTATE_CONSTRUCTION || o.makecnt <= 0)
        return -1;
    const int mi = mcvrig_mesh();
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return -1;
    const PackMesh& m = g_pack.mesh[mi];
    if (m.animFrames <= 1)
        return -1;
    int stage = o.dostage > 0 ? o.dostage : 0;
    if (stage >= o.makecnt)
        stage = o.makecnt - 1;
    /* THE CARTRIDGE'S OWN FORMULA, decoded 17 Aug 2026 and replacing the invented
       (dostage + 1) / makecnt that stood here before. BuildingClass's 3-D draw virtual,
       for a Construction Yard under MISSION_CONSTRUCTION, writes the animation frame
       straight into the draw command as a pure function of the stage counter:

           8003DC6C  addiu a0, zero, 8         ; model index 8, i.e. slot 18 = MCVANIM
           8003DC74  lwc1  f2, 0x3d14(at)      ; the float at RAM 0x80003D14 = 1.5625
           8003DC78  mtc1  s0, f0              ; s0 = the stage at building+0x28
           8003DC7C  cvt.s.w f0, f0
           8003DC80  mul.s f0, f0, f2          ; frame = stage * 1.5625
           8003DC88  mfc1  a1, f0              ; -> the enqueue's frame argument

       and the consumer turns that into clip time as t = frame*160 + 1 (RAM 0x8004C7A8,
       constants at 0x80004964 / 0x80004968), which is exactly the t_formula the
       extractor already records. So the rig SUBSTITUTION we do by hand is the
       cartridge's own behaviour, decoded rather than inferred, and the frame mapping is
       no longer ours.

       WHY THE 64. 1.5625 is 100/64 and the rig's clip is 102 baked frames, so the
       console's stage counter for this building runs 0..64. Our brain's runs 0..31
       against makecnt 32 (measured, not assumed), and feeding 1.5625 to that reaches
       frame 48 of 100 -- the deploy would stop halfway and the yard would never finish
       growing. The stage domain is therefore normalised to the console's, which makes
       this reduce to the ROM's literal constant when makecnt is 64. THAT NORMALISATION
       IS OURS. It is the one remaining piece of this path that is not a decode, and it
       exists because the ROM's own makecnt reads 1 for every structure type while the
       brain reports the Construction Yard's real 32.

       THAT WAS CALLED "a discrepancy nobody has reconciled" HERE UNTIL 21 Aug 2026, and
       it reconciles trivially: both are the same field, `Anims[BSTATE_CONSTRUCTION]`, in
       two states. The BuildingTypeClass constructor sets {0,1,0} (bdata.cpp:3739-3741)
       and One_Time patches it from "<NAME>MAKE.SHP" (bdata.cpp:3839-3849). The cartridge
       ships no MAKE.SHP, so its table is simply unpatched. 32 is FACT's own frame count
       and NOT a global: a power plant and a barracks report 20, AFLD 14, TMPL 36. The
       normalisation above is still ours, and it is still correct, because 64 is the
       console's stage domain and not a makecnt. */
    const float MCVRIG_FRAMES_PER_STAGE = 1.5625f;      /* RAM 0x80003D14 */
    const float MCVRIG_CONSOLE_STAGES   = 64.0f;        /* 100 / 1.5625 */
    /* Fractional, for the same reason as the refinery rig above: this is the MCV
       unfolding into a Construction Yard, and it stepped once per dostage change. */
    float sstage = stage_smooth(o);
    if (sstage < (float)stage) sstage = (float)stage;
    if (sstage > (float)stage + 1.0f) sstage = (float)stage + 1.0f;
    float frame = sstage * MCVRIG_FRAMES_PER_STAGE
                * (MCVRIG_CONSOLE_STAGES / (float)o.makecnt);
    const bool selling = !strcmp(o.mission, "Selling");
    if (selling)
        frame = (float)(m.animFrames - 1) - frame;
    if (frame < 0.0f) frame = 0.0f;
    if (frame > (float)(m.animFrames - 1)) frame = (float)(m.animFrames - 1);
    *animT = frame;

    if (o.id >= 0) {
        const int key = (int)(*animT * 16.0f);
        std::map<int, int>::iterator li = g_mcvRigLastFrame.find(o.id);
        if (li == g_mcvRigLastFrame.end() || li->second != key) {
            g_mcvRigLastFrame[o.id] = key;
            printf("MCVRIG|%s|frame=%.2f/%d|stage=%d/%d|%s|slot18-oneshot\n",
                   o.house, *animT, m.animFrames - 1, stage, o.makecnt,
                   selling ? "SELL (clip reversed -- our choice)" : "deploy");
            fflush(stdout);
        }
    }
    return mi;
}

void dosmake_draw_card(const SimObject& o, int si)
{
    const DosMakeStrip& sp = g_dosMakeStrips[si];

    /* The ENGINE's count rules the reversal (it is what Draw_It reverses against);
       the pack's count rules the memory access. They agree today -- both come from
       the same MAKE.SHP -- but only the clamp keeps a disagreement harmless. */
    const int count = o.makecnt > 0 ? o.makecnt : sp.frames;
    int stage = o.dostage > 0 ? o.dostage : 0;
    if (stage >= count)
        stage = count - 1;
    /* MISSION_DECONSTRUCTION's NAME is "Selling" (mission.cpp:502 Missions[]), not
       "Deconstruction" -- checked against the table, not guessed from the enum. */
    const bool selling = !strcmp(o.mission, "Selling");
    int frame = selling ? (count - 1 - stage) : stage;
    if (frame < 0) frame = 0;
    if (frame >= sp.frames) frame = sp.frames - 1;

    if (o.id >= 0) {
        std::map<int, int>::iterator li = g_makeLastFrame.find(o.id);
        if (li == g_makeLastFrame.end() || li->second != frame) {
            g_makeLastFrame[o.id] = frame;
            printf("BUILDUP|%s|%s|frame=%d/%d|stage=%d|%s\n", o.type, o.house,
                   frame, count, stage, selling ? "SELL (reversed)" : "construction");
            fflush(stdout);
        }
    }

    /* Frame's texel rect: paged sheets, frame -> sheet f/per, slot f%per. */
    const int per = sp.cols * sp.rows;
    const int sh = per > 0 ? frame / per : 0;
    const int slot = per > 0 ? frame % per : 0;
    const int gx = (slot % sp.cols) * sp.fw;
    const int gy = (slot / sp.cols) * sp.fh;
    const float u0 = (float)gx / (float)sp.texw;
    const float u1 = (float)(gx + sp.fw) / (float)sp.texw;
    const float v0 = (float)gy / (float)sp.texh;
    const float v1 = (float)(gy + sp.fh) / (float)sp.texh;

    /* Same native-scale rule as the DOS infantry: 24 px per cell over tpu 24 puts
       the scaffold exactly on its footprint, feet on the ground at the engine's own
       Center_Coord. */
    const float tpu = sprite_texels_per_unit();
    const float hgt = (float)sp.fh / tpu;
    const float wid = (float)sp.fw / tpu;
    const float bx = o.wx, bz = o.wz, by = terrain_y(o.wx, o.wz);

    const float rx = g_bbRight[0] * wid * 0.5f;
    const float ry = g_bbRight[1] * wid * 0.5f;
    const float rz = g_bbRight[2] * wid * 0.5f;
    const float ux = g_bbUp[0] * hgt, uy = g_bbUp[1] * hgt, uz = g_bbUp[2] * hgt;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sp.gl[sh]);
    /* The palette carries the colour, so white is the neutral modulate -- except that
       the shroud darkens whatever stands in it. A sprite is one quad, so it takes the
       console's per-node sample at the object's own position rather than the per-vertex
       gradient the meshes get; an infantryman is about a cell wide and a gradient across
       him would be invisible anyway. Without this an unshrouded-bright soldier stands in
       pitch-black shroud while the tree beside him is correctly dim. */
    {
        const float e = g_objShroud ? shroud_env_at(o.ex, o.ez) : 0.0f;
        const float k = 1.0f - e;
        glColor3f(k, k, k);
    }
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v1); glVertex3f(bx - rx,      by - ry,      bz - rz);
    glTexCoord2f(u1, v1); glVertex3f(bx + rx,      by + ry,      bz + rz);
    glTexCoord2f(u1, v0); glVertex3f(bx + rx + ux, by + ry + uy, bz + rz + uz);
    glTexCoord2f(u0, v0); glVertex3f(bx - rx + ux, by - ry + uy, bz - rz + uz);
    glEnd();
}

/* The clip standing for a state on this model, or -1. Fidgets and deaths are numbered
   families (idle2.., die1.., dieprone1..); a variant past what the model carries wraps,
   and a prone death on a model with none uses an upright one. */
int m3inf_slot_clip(const M3Model& m, int slot, int variant)
{
    char nm[16];
    switch (slot) {
    case M3INF_IDLE:      return m3_clip(m, "idle");
    case M3INF_RUN:       return m3_clip(m, "run");
    case M3INF_SHOOT:     return m3_clip(m, "shoot");
    case M3INF_AIM:       return m3_clip(m, "aim");
    case M3INF_LIEDOWN:   return m3_clip(m, "liedown");
    case M3INF_PRONE:     return m3_clip(m, "prone");
    case M3INF_CRAWL:     return m3_clip(m, "crawl");
    case M3INF_FIREPRONE: return m3_clip(m, "fireprone");
    case M3INF_GETUP:     return m3_clip(m, "getup");
    case M3INF_FIDGET: {
        int n = 0;
        while (n < 6) { snprintf(nm, sizeof nm, "idle%d", n + 2); if (m3_clip(m, nm) < 0) break; n++; }
        if (!n) return -1;
        snprintf(nm, sizeof nm, "idle%d", (variant % n) + 2);
        return m3_clip(m, nm);
    }
    case M3INF_DIE: {
        const char* fam = variant >= 100 ? "dieprone" : "die";
        for (int pass = 0; pass < 2; pass++) {
            int n = 0;
            while (n < 9) { snprintf(nm, sizeof nm, "%s%d", fam, n + 1); if (m3_clip(m, nm) < 0) break; n++; }
            if (n) {
                snprintf(nm, sizeof nm, "%s%d", fam, ((variant % 100) % n) + 1);
                return m3_clip(m, nm);
            }
            fam = "die";
        }
        return -1;
    }
    default: return -1;
    }
}

const char* m3inf_model_type(const SimObject& o)
{
    /* The remastered set has no test types: E1TR is the Minigunner under another name
       for everything but the experimental set's model, so in Enhanced it wears the
       Minigunner's (type is already the art type, type_art_alias). */
    if (m3inf_set_now())
        return o.type;
    return o.mtype[0] ? o.mtype : o.type;
}

/* The soldier's skinned model whether or not it is being DRAWN: the state a man is in
   is stepped every tick from engine facts and must not change with the display (a panel
   row, experimental art, or no frame drawn yet), or two runs of one script would hold
   different clips. The draw keeps asking m3inf_find, which answers only when it may. */
int m3inf_model_any(const SimObject& o)
{
    const char* t = m3inf_model_type(o);
    const bool enh = m3inf_set_now();
    for (size_t i = 0; i < g_m3.size(); i++)
        if (g_m3[i].type == t && !g_m3[i].bone.empty() && g_m3[i].enh == enh)
            return (int)i;
    return -1;
}

M3Gait m3inf_gait(const M3Model& m, float cellsPerTick, float scale)
{
    static const char* const GAITS[3] = { "walk", "trot", "run" };
    M3Gait g;
    g.n = 0; g.stride = 0.0f;
    int ci[3], n = 0;
    float v[3], st[3];
    const float cellsPerUnit = MODEL_SCALE * scale;
    for (int i = 0; i < 3; i++) {
        const int c = m3_clip(m, GAITS[i]);
        if (c < 0) continue;
        const M3Clip& k = m.clip[c];
        if (!(k.stride > 0.0f) || k.nframe < 2 || !(k.fps > 0.0f)) continue;
        ci[n] = c; st[n] = k.stride * cellsPerUnit;
        v[n] = st[n] * k.fps / (float)k.nframe;       /* cells a second */
        n++;
    }
    for (int i = 1; i < n; i++)                          /* slowest first */
        for (int j = i; j > 0 && v[j] < v[j - 1]; j--) {
            std::swap(v[j], v[j - 1]); std::swap(st[j], st[j - 1]); std::swap(ci[j], ci[j - 1]);
        }
    if (n == 0) return g;
    const float rate = g_fx.m3inf_runrate > 0.0f ? g_fx.m3inf_runrate : 1.0f;
    const float sp = cellsPerTick * m3inf_tick_hz() * rate;
    if (sp <= v[0] || n == 1 || sp >= v[n - 1]) {
        const int j = (sp <= v[0]) ? 0 : n - 1;
        g.n = 1; g.ci[0] = ci[j]; g.w[0] = 1.0f; g.stride = st[j];
        return g;
    }
    int i = 0;
    while (i + 2 < n && sp > v[i + 1]) i++;
    const float t = (sp - v[i]) / (v[i + 1] - v[i]);
    g.n = 2;
    g.ci[0] = ci[i];     g.w[0] = 1.0f - t;
    g.ci[1] = ci[i + 1]; g.w[1] = t;
    g.stride = st[i] * (1.0f - t) + st[i + 1] * t;
    return g;
}

int m3inf_slot_ticks(const SimObject& o, int slot, int variant)
{
    const int mi = m3inf_model_any(o);
    if (mi < 0) return 0;
    const int ci = m3inf_slot_clip(g_m3[mi], slot, variant);
    if (ci < 0) return 0;
    const M3Clip& c = g_m3[mi].clip[ci];
    const int n = (c.flags & 1u) ? c.nframe : c.nframe - 1;      /* bit 0: loops */
    return (int)ceilf((float)(n > 0 ? n : 1) / c.fps * M3INF_TICKS_PER_SECOND);
}

/* The engine's own stage of the Do he is in, as a fraction of its strip, for a clip that
   must land its beats on the engine's (the shot, the prone shot). -1 when the strip is
   not known. Read off the minigunner-family DOS strip the sprite path would draw. */
float m3inf_engine_phase(const SimObject& o, int da)
{
    std::map<std::string, DosInfType>::iterator ti = g_dosInfTypes.find(o.type);
    if (ti == g_dosInfTypes.end()) return -1.0f;
    const int si = ti->second.strip[SPRH_GDI][da];
    if (si < 0 || si >= (int)g_dosStrips.size()) return -1.0f;
    const DosStrip& sp = g_dosStrips[si];
    const int src = sp.src_stages > 0 ? sp.src_stages : sp.stages;
    if (src <= 0) return -1.0f;
    return (float)((o.dostage > 0 ? o.dostage : 0) % src) / (float)src;
}

int g_m3ForceLod = -2;
int g_m3InfLod[4] = { 0, 0, 0, 0 };
int g_m3InfCloth = 0;

int m3inf_lod(const M3Model& m, const SimObject& o, float scale, float ground)
{
    if (m.lod.empty()) return -1;
    if (g_m3ForceLod >= -1) return g_m3ForceLod < (int)m.lod.size() ? g_m3ForceLod : -1;
    const float ex = m.bb[3] - m.bb[0], ey = m.bb[4] - m.bb[1], ez = m.bb[5] - m.bb[2];
    const float r = 0.5f * sqrtf(ex * ex + ey * ey + ez * ez) * MODEL_SCALE * scale;
    float size;
    if (g_camMode == CAM_N64) {
        double xe, ye, depth;
        n64_eye(o.wx, ground + o.ylift + 0.5f * ey * MODEL_SCALE * scale, o.wz, &xe, &ye, &depth);
        const double dist = sqrt(xe * xe + ye * ye + depth * depth);
        size = (float)(cam_f() * (double)r / (dist > 1e-3 ? dist : 1e-3));
    } else {
        size = 2.0f * r * g_zoom / (float)g_viewH;
    }
    int pick = -1;
    for (int l = 0; l < (int)m.lod.size(); l++)
        if (size < m.lod[l].screen) pick = l;
    return pick;
}

/* Is the pose the engine has him in one the model can show? The state is the soldier's
   own (m3inf_tick) where there is one, else read straight off the Do. */
bool m3inf_down(const SimObject& o, const M3Model& m, const AnimState* a)
{
    int slot = a ? a->slot : -1;
    if (slot < 0) {
        AnimState tmp;
        memset(&tmp, 0, sizeof tmp);
        tmp.still = WALK_COAST_TICKS + 1;
        slot = m3inf_want_clip(o, tmp);
    }
    if (slot == M3INF_DIE || m3inf_is_down_slot(slot) || slot == M3INF_GETUP)
        return m3inf_slot_clip(m, slot, a ? a->variant : 0) < 0;
    return false;
}

/* DRAW ONE 3D SOLDIER from his state `a` (NULL before his first tick). `corpse` is set
   for a body the engine has already let go of. */
bool m3inf_draw_as(const SimObject& o, const AnimState* a, bool corpse)
{
    if (o.kind != K_INFANTRY || new_sprite_active(o))
        return false;
    const GunAbilityLook abilityLook(o);
    const int mi = m3inf_find(m3inf_model_type(o));
    if (mi < 0)
        return false;
    M3Model& m = g_m3[mi];
    const int cIdle = m3_clip(m, "idle");
    if (m.bone.empty() || cIdle < 0)
        return false;             /* a model with no idle has nothing to stand in */
    const bool counted = !g_spriteShadowPass && !g_m3NormalPass && !g_m3Mirrored;
    if(a && o.id>=0 && a->slot==M3INF_DIE && !infdeath_body_shown(ir_key(o.id,a->since)))return true;

    if (m3inf_down(o, m, a)) {
        if (counted) g_m3InfFall++;
        return false;
    }
    /* A SOLDIER WITH A SUN MAP OF HIS OWN stays out of the shared one (fx_post.h,
       fx_render_inf_shadow_map, which is drawn first and so has already answered).
       Claimed rather than refused, so the caller does not fall through to the sprite's
       shadow card either. The claim sits HERE, above the layer build and the pose, on
       purpose: the shared map would throw the skin away, and posing him only to discard
       it cost a whole skin per soldier per frame. It stays below m3inf_down, so a pose
       the model cannot show still hands back to the sprite and casts its card. Nothing
       skipped here is read later: every m3_draw of a skinned model is preceded by that
       object's own pose (m3_pose_blend below), and a soldier always has at least one
       layer with weight (m3inf_tick keeps the current state's weight above zero, and a
       state with no clip hands its weight to idle). */
    if (g_m3CasterDepth && g_fxInfLive && !g_m3InfOwnPass) {
        m.drawLod = -1;
        return true;
    }
    /* claimed, as a soldier drawn whole would be, so no sprite card stands in for him */
    if (aux_object_outside(o.wx, o.wz, 3.0f, 8.0f))
        return true;
    /* OFF THE COLOUR PICTURE. aux_object_outside leaves this pass alone, so every soldier
       the shroud shows, the whole map once it is explored, used to be posed, skinned and
       submitted here every frame, and the frame grew with the size of the armies rather
       than with what is on screen. A box round him (3 cells either way across the ground,
       from under the lowest ground to 8 above the highest or above his own lift, whichever
       is higher) against the current clip: outside it, every triangle he has would have
       been clipped away. Still counted as drawn, at the level of detail he would have had,
       so the per-frame soldier counts are the same either way; still posed, without a
       skin, when a shot, a burst or a flash is waiting to read his muzzle (his sockets
       are drawn from that pose). The dying and the dead keep their own path (the bodies
       in view are chosen elsewhere, and a ragdoll may reach past this box), and so do
       the soldiers of a pose sheet. OPENCNC3D_INF_VIEW_CULL=0 turns it off for an A/B. */
    bool viewCulled = false;
    if (!(g_spriteShadowPass || g_m3NormalPass || g_m3Mirrored || g_m3CasterDepth || g_meshBakePass)
        && !corpse && !(a && a->slot == M3INF_DIE) && o.id > M3INF_SHEET_ID
        && mesh_perf_switch("OPENCNC3D_INF_VIEW_CULL")) {
        const float gy = terrain_y(o.wx, o.wz);
        const float lo[3] = { o.wx - 3.0f, std::min(g_terrainHBot, gy + o.ylift) - 2.0f, o.wz - 3.0f };
        const float hi[3] = { o.wx + 3.0f, std::max(g_terrainHTop, gy + o.ylift) + 8.0f, o.wz + 3.0f };
        if (mesh_box_outside(lo, hi)) {
            viewCulled = true;
            g_m3InfViewCulled++;
            if (!(uvfx_sock_wanted(m) && uvfx_sock_demand(o))) {
                m.drawLod = m3inf_lod(m, o, m3inf_scale(m), gy);
                float team[3], cloth[3], camt = 0.0f, ckey = 0.0f;
                soldier_colours(o, team, cloth, &camt, &ckey, m.enh);
                g_m3InfDrawn++;
                g_m3InfLod[m.drawLod + 1 < 4 ? m.drawLod + 1 : 3]++;
                if (camt > 0.0f)
                    for (size_t k = 0; k < m.mat.size(); k++)
                        if (m.mat[k].flags & M3_MAT_CLOTH) { g_m3InfCloth++; break; }
                m.drawLod = -1;
                return true;
            }
            g_m3InfSockOnly++;
        }
    }

    float ground = 0.0f;
    /* THE BODY'S HEADING AND CLIP WEIGHTS come from his own state (m3inf_tick), between
       the last two ticks in live play and at the tick itself in a scripted frame. A
       soldier seen before his first tick has none, and stands in the clip he should be
       in, facing the engine's way. */
    float yawDeg = (o.face >= 0) ? (float)o.face * (360.0f / 256.0f) : 0.0f;
    float w[M3INF_SLOTS];
    for (int k = 0; k < M3INF_SLOTS; k++) w[k] = 0.0f;
    int since = g_engineFrame, variant = 0;
    if (a) {
        const float al = (g_smoothMove && !corpse) ? g_tickAlpha : 1.0f;
        ground = a->dist + (corpse ? 0.0f : g_tickAlpha * a->step);
        yawDeg = a->yawPrev + m3inf_wrap180(a->yaw - a->yawPrev) * al;
        for (int k = 0; k < M3INF_SLOTS; k++)
            w[k] = a->wPrev[k] + (a->w[k] - a->wPrev[k]) * al;
        since = a->since;
        variant = a->variant;
    } else {
        w[M3INF_IDLE] = 1.0f;
    }
    /* Desynchronised by the heap id, so a squad standing together does not breathe in
       step. A fixed function of a stable id, so it is the same on every run. */
    const float tsec = engine_time() / M3INF_TICKS_PER_SECOND
                     + (float)((o.id * 7919) % 1000) * 0.001f * 3.0f;
    /* Seconds into the state he is in now: the clock a once-clip plays on. */
    const float tin = (engine_time() - (float)since) / M3INF_TICKS_PER_SECOND;

    /* THE LAYERS: every state with weight, its clip and its frame. A state the model has
       no clip for hands its weight to idle rather than dropping it. At most
       M3_MAX_LAYERS are mixed; a fade only ever has two or three in play. */
    int   lc[M3_MAX_LAYERS];
    float lf[M3_MAX_LAYERS], lw[M3_MAX_LAYERS];
    int   nl = 0;
    const float scale = m3inf_scale(m);
    float wIdle = w[M3INF_IDLE];
    for (int k = 0; k < M3INF_SLOTS; k++) {
        if (k == M3INF_IDLE || !(w[k] > 1e-4f)) continue;
        if (k == M3INF_RUN && a) {
            /* MOVING: the gait blend at his speed, every clip of it on his one phase */
            const M3Gait gt = m3inf_gait(m, a->spd, scale);
            if (gt.n > 0) {
                float ph = corpse ? a->gph : a->gphPrev + (a->gph - a->gphPrev) * g_tickAlpha;
                ph -= floorf(ph);
                for (int j = 0; j < gt.n; j++) {
                    if (nl < M3_MAX_LAYERS - 1) {
                        lc[nl] = gt.ci[j]; lf[nl] = ph * (float)m.clip[gt.ci[j]].nframe;
                        lw[nl] = w[k] * gt.w[j]; nl++;
                    } else wIdle += w[k] * gt.w[j];
                }
                continue;
            }
        }
        /* the state he is in now plays the fidget or death he chose; a fading one the
           variant it was showing, on its own clock from when it began (outSince) */
        const bool cur = k == (a ? a->slot : -1);
        int ci = m3inf_slot_clip(m, k, cur ? variant : (a ? a->outVar[k] : 0));
        const float tk = cur || !a ? tin : (engine_time() - (float)a->outSince[k]) / M3INF_TICKS_PER_SECOND;
        /* a dog's maul (Red Alert's DO_DOG_MAUL, 40) is the shoot state on its own clip */
        if (k == M3INF_SHOOT && o.doing == 40 && m3_clip(m, "maul") >= 0) ci = m3_clip(m, "maul");
        if (ci < 0) { wIdle += w[k]; continue; }
        const M3Clip& c = m.clip[ci];
        float fr = tsec * c.fps;
        if (k == M3INF_RUN || k == M3INF_CRAWL) {
            /* stride is in model units; the scale the man is drawn at shrinks it with him */
            const float strideCells = c.stride * MODEL_SCALE * scale;
            fr = (strideCells > 1e-4f) ? ground / strideCells * (float)c.nframe : tsec * c.fps;
        } else if ((k == M3INF_SHOOT || k == M3INF_FIREPRONE) && !(c.flags & 1u)) {
            /* played whole, on its own clock from the shot (m3inf_tick restarts it) */
            fr = tk * c.fps;
        } else if (k == M3INF_SHOOT || k == M3INF_FIREPRONE) {
            const float ph = (o.doing == (k == M3INF_SHOOT ? 4 : 8))
                           ? m3inf_engine_phase(o, k == M3INF_SHOOT ? DA_FIRE : DA_FIRE_PRONE)
                           : -1.0f;
            if (ph >= 0.0f) fr = ph * (float)c.nframe;
        } else if (k == M3INF_LIEDOWN || k == M3INF_GETUP || k == M3INF_FIDGET
                   || k == M3INF_DIE) {
            fr = tk * c.fps;
        }
        if (nl < M3_MAX_LAYERS - 1) { lc[nl] = ci; lf[nl] = fr; lw[nl] = w[k]; nl++; }
        else wIdle += w[k];
    }
    if (wIdle > 1e-4f) {
        lc[nl] = cIdle; lf[nl] = tsec * m.clip[cIdle].fps; lw[nl] = wIdle; nl++;
    }
    /* A pose-sheet soldier: his row's frame of the sheet's clip, alone. A loop's rows
       share its whole cycle; a once-clip's run from its first frame to its last. */
    if (o.id <= M3INF_SHEET_ID && g_infSheetClip[0]) {
        const int ci = m3_clip(m, g_infSheetClip);
        if (ci >= 0) {
            const M3Clip& c = m.clip[ci];
            const int row = (M3INF_SHEET_ID - o.id) / 8;
            const bool loop = (c.flags & 1u) != 0;
            const int span = loop ? g_infSheetRows : g_infSheetRows - 1;
            const float u = span > 0 ? (float)row / (float)span : 0.0f;
            nl = 1;
            lc[0] = ci;
            lf[0] = u * (float)(loop ? c.nframe : c.nframe - 1);
            lw[0] = 1.0f;
        }
    }
    /* EASED: each fading weight through a smoothstep (the blend renormalises), so a
       change of state starts and settles softly instead of on a straight ramp's corners */
    for (int l = 0; l < nl; l++) lw[l] = m3inf_ease(lw[l]);
    /* a once-clip starting over itself: the one it was playing, held where it was left,
       fading out over the new one */
    if (a && nl < M3_MAX_LAYERS) {
        const float gw = a->ghostWPrev + (a->ghostW - a->ghostWPrev) * ((g_smoothMove && !corpse) ? g_tickAlpha : 1.0f);
        const int gc = gw > 1e-4f ? m3inf_slot_clip(m, a->ghostSlot, a->ghostVar) : -1;
        if (gc >= 0) {
            const float ge = m3inf_ease(gw);
            for (int l = 0; l < nl; l++) lw[l] *= 1.0f - ge;
            lc[nl] = gc;
            lf[nl] = (float)(since - a->ghostSince) / M3INF_TICKS_PER_SECOND * m.clip[gc].fps;
            lw[nl] = ge;
            nl++;
        }
    }
    const float groundY = terrain_y(o.wx, o.wz);
    m.drawLod = m3inf_lod(m, o, scale, groundY);
    /* a fall the ragdoll has taken over draws from its points (infdeath_mod.h) */
    static float s_ragPose[M3_MAX_BONES * 8];
    const bool rag = a && a->slot == M3INF_DIE && infdeath_pose(mi, o, *a, s_ragPose);
    /* a body torn apart is drawn whole-mesh (m3inf_draw_pieces): the torn ends and the
       vertices split across its cuts lie past every coarser level's vertices */
    const int pieces = rag ? infdeath_npieces(mi, o, *a) : 1;
    /* A body in one piece, living, falling or a ragdoll, is skinned on the card where the
       model allows (m3_skin_gpu); a torn one stays with the CPU and the frame's poses. */
    m.drawGpuSkin = 0;
    if (pieces > 1)
        m.drawLod = -1;
    else if (rag) {
        if (!m3_skin_gpu(m, s_ragPose)) m3_skin(m, s_ragPose);
    } else if (viewCulled)
        m3_pose_blend(m, nl, lc, lf, lw, false, true);   /* for his sockets alone */
    else
        m3_pose_blend(m, nl, lc, lf, lw, true);

    M3Draw d;
    memset(&d, 0, sizeof d);
    d.cx = o.wx;
    d.cz = o.wz;
    d.ground = terrain_y(o.wx, o.wz);
    d.ylift = o.ylift;
    if (corpse && a && !(g_fx.enabled && g_fx.einf_corpse_keep)) {
        const int after = g_engineFrame - since
                        - m3inf_slot_ticks(o, M3INF_DIE, variant) - M3INF_CORPSE_LIE;
        if (after > 0)
            d.ylift -= 0.1f * (float)after / (float)M3INF_CORPSE_SINK;
    }
    /* HIS OWN HEADING, NOT THE ENGINE'S 8 STEPS. The model is authored facing north at
       heading zero, the engine's own convention, so the only change of sense is that the
       draw turns about +Y the other way round: facing_rot's -angle. No per-type bias (a
       nose-south vehicle mesh needs one) and no sprite screen-yaw correction (a sprite is
       a picture taken from one fixed direction; a model is not). */
    d.yaw = -yawDeg;
    if (o.roll) d.rollFall = rollfall_angle(o.roll);
    /* Sampled where he is DRAWN (d.cx, d.cz), as draw_object_model3d samples a vehicle:
       with movement smoothing on, the engine's ex/ez runs ahead of the mesh, and a man
       walking out of the shroud was lit for the cell he had not reached yet. */
    d.shroud = g_objShroud ? shroud_env_at(o.wx, o.wz) : 0.0f;
    {
        float team[3], cloth[3];
        soldier_colours(o, team, cloth, &d.camt, &d.ckey, m.enh);
        d.normalizeCloth = g_raModule && ra_infantry_source_cloth(o.remap, o.type, m.enh, ra_infantry_campaign_palette());
        d.pr = team[0]; d.pg = team[1]; d.pb = team[2];
        d.cr = cloth[0]; d.cg = cloth[1]; d.cb = cloth[2];
        d.side = (obj_side(o) == 1) ? 1.0f : 0.0f;   /* Nod's emblem, else the eagle */
    }
    d.tintR = (float)g_meshTintR / 255.0f;
    d.tintG = (float)g_meshTintG / 255.0f;
    d.tintB = (float)g_meshTintB / 255.0f;
    d.alpha = (float)g_meshAlphaScale / 255.0f;
    if (a && a->slot == M3INF_DIE) {
        /* the dead darken, so a field of bodies does not read as men still fighting */
        const float k = infdeath_tint(o, *a, corpse);
        d.tintR *= k; d.tintG *= k; d.tintB *= k;
    }
    d.flash = (!corpse && g_flashOn && o.blush != 0) ? 1 : 0;
    /* The Enhanced infantry size dial moves the model with the sprites it stands among. */
    d.scale = scale;
    d.soldier = 1;

    if (g_spriteShadowPass) {
        /* The caster pass has alpha test on for the sprite cards it cuts out. The model
           draws untextured into depth, so the test would read the current colour's alpha
           and nothing else; it is taken off for the one draw and handed back. */
        const GLboolean at = glIsEnabled(GL_ALPHA_TEST);
        glDisable(GL_ALPHA_TEST);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        m3inf_draw_pieces(mi, d, o, a, pieces, s_ragPose);
        if (at) glEnable(GL_ALPHA_TEST);
        m.drawLod = -1;
        return true;
    }
    if (!viewCulled)
        m3inf_draw_pieces(mi, d, o, a, pieces, s_ragPose);
    if (counted) {
        if (!corpse) uvfx_sock_soldier(o, m, d);   /* where his rifle's muzzle is now */
        if(a && o.id>=0 && a->slot==M3INF_DIE)g_irViewDrawn.insert(ir_key(o.id,a->since));
        g_m3InfDrawn++;
        g_m3InfLod[m.drawLod + 1 < 4 ? m.drawLod + 1 : 3]++;
        if (d.camt > 0.0f)
            for (size_t k = 0; k < m.mat.size(); k++)
                if (m.mat[k].flags & M3_MAT_CLOTH) { g_m3InfCloth++; break; }
    }
    m.drawLod = -1;
    return true;
}

/* The bodies the engine has let go of, in whichever pass is drawing infantry. */
void m3inf_draw_corpses(void)
{
    if (!m3inf_available())
        return;
    for (size_t i = 0; i < g_m3Corpses.size(); i++) {
        const M3Corpse& c = g_m3Corpses[i];
        if (c.lastSeen >= g_engineFrame || !visible(c.o))
            continue;
        m3inf_draw_as(c.o, &c.a, true);
    }
}

/* Once a tick, after every soldier's state has stepped: keep each dying man's body
   current while the engine has him, and forget a body once it has sunk. */
void m3inf_corpse_tick(const SimObject& o, const AnimState& a)
{
    if (a.slot != M3INF_DIE || m3inf_slot_ticks(o, M3INF_DIE, a.variant) <= 0)
        return;                  /* only a model with a death clip leaves a body */
    for (size_t i = 0; i < g_m3Corpses.size(); i++) {
        M3Corpse& c = g_m3Corpses[i];
        if (c.o.id == o.id && c.a.since == a.since) {
            c.o = o; c.a = a; c.lastSeen = g_engineFrame;
            return;
        }
    }
    M3Corpse c;
    c.o = o; c.a = a; c.lastSeen = g_engineFrame;
    g_m3Corpses.push_back(c);
    infdeath_cap();              /* past the cap, the oldest body goes for this one */
}

void m3inf_corpse_expire(void)
{
    for (size_t i = 0; i < g_m3Corpses.size(); ) {
        const M3Corpse& c = g_m3Corpses[i];
        const int end = c.a.since + m3inf_slot_ticks(c.o, M3INF_DIE, c.a.variant)
                      + M3INF_CORPSE_LIE + M3INF_CORPSE_SINK;
        /* Enhanced keeps the bodies (under infdeath_cap's limit) unless told not to */
        const bool keep = g_fx.enabled && g_fx.einf_corpse_keep;
        if ((!keep && g_engineFrame > end) || g_engineFrame < c.a.since)
            g_m3Corpses.erase(g_m3Corpses.begin() + i);
        else
            i++;
    }
}

/* HOW MANY FRAMES THE ENGINE'S CURRENT DO RUNS FOR: the 1995 DoControls Count, which
   this renderer holds as the DOS pack's src_stages (m3inf_engine_phase reads it the same
   way). 0 when that pack is not loaded or does not know the type. */
int inf_engine_count(const SimObject& o)
{
    const int da = dosinf_live_slot(o.doing);
    std::map<std::string, DosInfType>::iterator ti = g_dosInfTypes.find(o.type);
    if (da < 0 || ti == g_dosInfTypes.end()) return 0;
    const int si = ti->second.strip[SPRH_GDI][da];
    if (si < 0 || si >= (int)g_dosStrips.size()) return 0;
    const DosStrip& sp = g_dosStrips[si];
    return sp.src_stages > 0 ? sp.src_stages : sp.stages;
}

void draw_sprite(const SimObject& o, size_t idx)
{
    (void)idx;

    /* An authored, animated model answers first where one is installed and has a clip
       for what the man is doing; everything else is the sprite, as it always was. */
    if (m3inf_draw(o))
        return;

    /* The DOS art wins whenever it is loaded and knows the type; anything it does
       not know falls through to the N64 path (and its loud miss counter). */
    if ((new_sprite_active(o) || inf_use_sprites()) && dosinf_draw_sprite(o))
        return;

    /* Which sprite set this INI type wears. Resolved in bake.py from idata.cpp's
       DoControls tables, so C1..C10 get the civilian, not the Nod rifleman. */
    std::map<std::string, PackInf>::iterator ti = g_pack.inf.find(o.type);
    if (ti == g_pack.inf.end()) {
        /* Unknown infantry type. Say so out loud rather than quietly drawing a rifleman. */
        g_spriteMisses[o.type]++;
        ti = g_pack.inf.find("E1");
        if (ti == g_pack.inf.end())
            return;
    }
    const PackInf& pi = ti->second;

    /* Walking or standing. The only evidence is that he moved; see AnimState. */
    float phase = 0.0f;
    bool walking = false;
    std::map<int, AnimState>::iterator ai = g_anim.find(o.id);
    if (o.id >= 0 && ai != g_anim.end()) {
        phase = ai->second.phase;
        walking = ai->second.still <= WALK_COAST_TICKS;
    }

    int hs = sprite_house(o);
    const int liv = sprite_livery(o, &hs);
    if (liv >= 1) hs = SPRH_GDI;  /* extra palettes are built from the Gold row */
    int anim = walking ? SPR_RUN : SPR_STAND;
    /* A dying man plays the ROM's DETH strip, stepped by the ENGINE's own death-Do
       stage (OBJ dostage), not a renderer clock: the engine deletes him the tick after
       the last stage, so following its counter keeps sprite and heap in lockstep. The
       one DETH1 strip stands in for every death Do (gun/explosion/grenade/fire) --
       the N64 ROM has DETH2/FDETH strips but the pack does not carry them yet. */
    if (o.dying) anim = SPR_DETH;
    if (pi.strip[hs][anim] < 0) anim = SPR_STAND;
    if (pi.strip[hs][anim] < 0) return;
    const PackSprite* sp = &g_pack.sprite[pi.strip[hs][anim]];
    const PackTex& tx = g_pack.tex[sp->tex];

    /* FIRING, PRONE OR CRAWLING: the cartridge's own strip for the engine's Do
       (n64inf_mod.h), which the scenario pack does not carry. Without it a man in a
       firefight stood in his standing frame, and since the rifle's flash is painted into
       the firing frames there was no muzzle flash either. NULL keeps the pick above. */
    int lift = 0;
    const N64InfStrip* act = o.dying ? NULL : n64inf_strip(o.type, hs, o.doing, &lift);
    const char* sname = act ? act->name : sp->name;
    const int sframes = act ? act->frames : sp->frames;
    const int sfw = act ? act->fw : sp->fw, sfh = act ? act->fh : sp->fh;
    const int stw = act ? act->texw : tx.w, sth = act ? act->texh : tx.h;
    GLuint sgl = act ? act->gl : tx.gl;
    if (liv >= 1) {
        const int i = dos_livery_index(liv);
        if (act && act->gl_livery[i]) sgl = act->gl_livery[i];
        else if (!act) sgl = livery_texture(tx, team_livery_slot(liv));
    }

    /* Facing -> strip row. 8 compass octants collapse onto the 5 the ROM stores; the
       stored half is the WESTERN one (rows are N, NW, W, SW, S: see sprite_pick_facing),
       so it is the eastern octants that draw mirrored. */
    const int nfac = act ? (act->facings > 0 ? act->facings : 1)
                         : (sp->facings > 0 ? sp->facings : 1);
    int oct = 0, facingRow = 0;
    bool mirror = false;
    sprite_pick_facing(nfac, o.face, &oct, &facingRow, &mirror);

    /* Stage within the cycle. STAND has one stage per facing, RUN has six. DETH is
       non-directional (facings=1) and follows the engine's stage; if the engine Do has
       more stages than the strip has frames (fire death), hold the last frame. */
    const int stages = sframes / nfac;
    int stage = 0;
    if (act && stages > 0) {
        /* The cartridge's own stage rule, read off its sprite accessor (RAM 0x801FB600):
           the engine's stage modulo the Do's frame count, scaled onto the strip,
           (stage % count) * stages / count. It is the 1995 pack's src_stages rule too,
           and that is where the count comes from; with no count the stage wraps on
           the strip's own length. */
        const int c = inf_engine_count(o);
        const int s = o.dostage > 0 ? o.dostage : 0;
        stage = c > 0 ? (s % c) * stages / c : s % stages;
    } else if (anim == SPR_DETH) {
        stage = o.dostage > 0 ? o.dostage : 0;
        if (stage >= stages) stage = stages - 1;
    } else if (anim == SPR_RUN && stages > 1) {
        stage = (int)floorf(phase) % stages;
        if (stage < 0) stage += stages;
    }
    int frame = facingRow * stages + stage;
    if (frame < 0) frame = 0;
    if (frame >= sframes) frame = sframes - 1;

    if (g_dumpanim) {
        AnimPick ap;
        ap.id = o.id; ap.set = sname; ap.anim = anim; ap.oct = oct;
        ap.stage = stage; ap.frame = frame; ap.phase = phase;
        g_animPicks.push_back(ap);
    }

    const float fu = (float)sfw / (float)stw;
    const float v0 = (float)(frame * sfh) / (float)sth;
    const float v1 = (float)((frame + 1) * sfh) / (float)sth;
    float ua = 0.0f, ub = fu;
    if (mirror) { ua = fu; ub = 0.0f; }

    const float tpu = inf_card_tpu(sprite_texels_per_unit());
    const float hgt = (float)sfh / tpu;
    const float wid = (float)sfw / tpu;

    /* wx/wz is the engine's own lepton position, so a walking man slides between cells
       instead of snapping. */
    /* + o.ylift: a rider stands on the LST's deck plate, not in the water. Zero for
       every object that came out of g_objects. The lift has to enter here rather
       than through a matrix push because the Glide port has no matrix stack, so
       every billboard is emitted with explicit vertices. */
    float bx = o.wx, bz = o.wz, by = terrain_y(o.wx, o.wz) + o.ylift;
    if (act) {
        /* AND STOOD WHERE THE CARTRIDGE STANDS IT: lowered by half its anchor byte and
           brought the whole byte nearer the camera, 256 to the cell (n64inf_mod.h). A
           prone frame carries five to nine empty rows under the body; stood on the plain
           ground point, a man firing prone would rise off the ground with every shot.
           "Nearer the camera" is the horizontal at right angles to the camera's right,
           which is world south under the unturned camera the cartridge has. */
        const float k = (float)lift / 256.0f;
        by -= (float)(lift >> 1) / 256.0f;
        bx -= g_bbRight[2] * k;
        bz += g_bbRight[0] * k;
    }

    const float rx = g_bbRight[0] * wid * 0.5f;
    const float ry = g_bbRight[1] * wid * 0.5f;
    const float rz = g_bbRight[2] * wid * 0.5f;
    const float ux = g_bbUp[0] * hgt, uy = g_bbUp[1] * hgt, uz = g_bbUp[2] * hgt;

    if (g_spriteShadowPass) {
        fx_emit_sprite_shadow(o, sgl, ua, ub, v0, v1, wid, hgt, bx, by, bz);
        return;
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sgl);
    /* The palette carries the colour, so white is the neutral modulate -- except that
       the shroud darkens whatever stands in it. A sprite is one quad, so it takes the
       console's per-node sample at the object's own position rather than the per-vertex
       gradient the meshes get; an infantryman is about a cell wide and a gradient across
       him would be invisible anyway. Without this an unshrouded-bright soldier stands in
       pitch-black shroud while the tree beside him is correctly dim. */
    {
        const float e = g_objShroud ? shroud_env_at(o.ex, o.ez) : 0.0f;
        const float k = 1.0f - e;
        glColor3f(k, k, k);
    }
    if (o.roll) rollfall_billboard_begin(o, bx, by, bz);
    glBegin(GL_QUADS);
    glTexCoord2f(ua, v1); glVertex3f(bx - rx,      by - ry,      bz - rz);
    glTexCoord2f(ub, v1); glVertex3f(bx + rx,      by + ry,      bz + rz);
    glTexCoord2f(ub, v0); glVertex3f(bx + rx + ux, by + ry + uy, bz + rz + uz);
    glTexCoord2f(ua, v0); glVertex3f(bx - rx + ux, by - ry + uy, bz - rz + uz);
    glEnd();
    if (o.roll) glPopMatrix();
}

const ClumpDef CLUMPS[5] = {
    {"TC01", 2, {{0,1},{1,1}}},
    {"TC02", 3, {{1,0},{0,1},{1,1}}},
    {"TC03", 4, {{0,0},{1,0},{0,1},{1,1}}},
    {"TC04", 4, {{0,1},{1,1},{2,1},{0,2}}},
    {"TC05", 6, {{2,0},{0,1},{1,1},{2,1},{1,2},{2,2}}},
};

int  g_nInvisible = 0, g_nComposed = 0;
int  g_nClumpModel = 0;
int  g_nNoCartType = 0;
int  g_nVShadow = 0;

void nocarttype_log(const SimObject& o)
{
    char key[64];
    snprintf(key, sizeof(key), "%s@%d,%d", o.type, o.cx, o.cy);
    if (g_ncSeen.count(key))
        return;
    g_ncSeen.insert(key);
    fprintf(stderr, "NOCARTTYPE|%s|cell=%d,%d|house=%s|drawn=nothing|"
                    "why=absent-from-the-cartridge-64-record-structure-array\n",
            o.type, o.cx, o.cy, o.house);
}

/* WHAT IS STANDING ON A CELL THAT THIS RENDERER DRAWS NOTHING FOR, or NULL.

   The placement overlay refuses a cell out of the engine's own GenerallyClear flag and
   paints it red. That is legible over a rock and illegible over a clump, because the
   clump has no pixels: the proof above shows the cartridge passing model index -1 for
   TC01..TC05 in all three theaters. Only the two families this file already draws
   nothing for are answered, because they are the only refusals with no visible cause.
   Anything else the player can see for themselves and needs no caption.

   THE WORD IS THE GAME'S, not this file's. tdata.cpp gives Clump1Class..Clump5Class the
   text id TXT_TREE, conquer.h defines TXT_TREE as string 38, and CONQUER.ENG string 38
   inside LOCAL.MIX is "Tree". That is the same three-source join bake_dosnames.py
   performs for the buildables, done here for the five idents tdata.cpp holds and the
   baked table therefore does not. ARCO needs no such join: the cartridge has no record
   for it (see cart_lacks_structure_type) so nothing is drawn, and the buildable table
   already carries its name.

   A CELL UNDER SHROUD IS NEVER NAMED. The placement grid already refuses it, and saying
   what is hiding there would hand out ground truth the console never gives.

   With the composition switch on the clumps have trees on them, so they are visible and
   fall silent here for the same reason a rock does. */
/* The kind of wall (0 SBAG .. 4 WOOD, the WALL| line's own index) the player owns on this
   cell, or -1. The wall line preview anchors on it, as the brain's fill does on
   CellClass::Owner and the overlay type. */
int place_own_wall_kind(int cellx, int celly)
{
    if (!g_playerHouse[0]) return -1;
    for (size_t i = 0; i < g_walls.size(); i++) {
        const WallCell& w = g_walls[i];
        if (w.x == cellx && w.y == celly)
            return strcmp(w.owner, g_playerHouse) ? -1 : (int)w.kind;
    }
    return -1;
}

const char* place_blocker_name(int cellx, int celly)
{
    if (shroud_cell_hidden(cellx, celly))
        return NULL;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.limbo)
            continue;                       /* off the map: it occupies nothing */
        if (o.kind == K_TERRAIN) {
            /* Composed or not, the blocker is the clump, and it is named either way: a
               tree the player can now see still deserves the word when the cursor says
               no over it, and the caption gate counts on it. */
            const ClumpDef* cd = clump_def(o.type);
            if (!cd)
                continue;
            for (int c = 0; c < cd->n; c++)
                if (o.cx + cd->at[c].dx == cellx && o.cy + cd->at[c].dy == celly)
                    return "Tree";
        } else if (cart_lacks_structure_type(o)) {
            if (cellx >= o.cx && cellx < o.cx + o.fw &&
                celly >= o.cy && celly < o.cy + o.fh)
                return object_title(o.type);
        }
    }
    return NULL;
}

/* ONE CELL OF A CLUMP AS A SINGLE TREE OBJECT, so the composition can go through the
   same doors a placed single tree does: under Enhanced that is the rebuilt tree
   (tree3d_claims / tree3d_draw), and there the cartridge mesh the four draw arms below
   fall back to would stand out as the one cartridge tree in a wood of rebuilt ones. The
   species is clump_tree_mesh's own pick for the cell, so Classic and Enhanced agree on
   what grows where; the identity is the cell (tree3d hashes on cx, cy), so the tree
   neither shimmers nor moves between frames. Full strength: a clump takes no damage. */
const char* clump_tree_type(int cellx, int celly)
{
    static const char* PICK[4] = {"T01", "T02", "T05", "T07"};
    return PICK[(cellx * 3 + celly * 5) & 3];
}

SimObject clump_part(const SimObject& o, int cellx, int celly)
{
    SimObject t = o;
    snprintf(t.type, sizeof t.type, "%s", clump_tree_type(cellx, celly));
    t.cx = cellx; t.cy = celly;
    t.fw = 1; t.fh = 1;
    t.id = -1;
    t.wx = (float)cellx + 0.5f; t.wz = (float)celly + 0.5f;
    t.ex = t.wx; t.ez = t.wz;
    t.lx = cellx * 256 + 128; t.ly = celly * 256 + 128;
    t.str = t.maxstr;
    return t;
}

void clump_whole_log(const SimObject& o)
{
    char key[64];
    snprintf(key, sizeof(key), "%s@%d,%d", o.type, o.cx, o.cy);
    if (g_clumpWholeSeen.count(key))
        return;
    g_clumpWholeSeen.insert(key);
    fprintf(stderr, "CLUMP|%s|cell=%d,%d|centre=%.3f,%.3f|anchor=%.3f,%.3f|drawn=whole\n",
            o.type, o.cx, o.cy, o.ex, o.ez, g_meshAnchorX, g_meshAnchorZ);
}

void terrain_missing_log(const SimObject& o, const char* how)
{
    char key[64];
    snprintf(key, sizeof(key), "%s@%d,%d", o.type, o.cx, o.cy);
    if (g_terrainMissSeen.count(key))
        return;
    g_terrainMissSeen.insert(key);
    fprintf(stderr, "terrain: %s at %d,%d has no N64 model in any theater "
                    "(the console draws nothing here) -- %s\n", o.type, o.cx, o.cy, how);
}

/* THE GROUND AN AIRCRAFT FLIES OVER IS SMOOTHED, not the point under it. An aircraft's
   height was the ground's at its own spot plus its altitude, and its altitude (under one
   cell) is less than a cliff's step, so it followed every dip: over a lake or off a cliff
   it dropped in a jump and climbed back up the far side in another. Its floor is now the
   highest ground at its spot and on rings one, two and three cells out (so a climb starts
   before the rise reaches it), followed per engine tick at a capped rate: up quickly, down
   slowly, and between ticks interpolated. Per aircraft and per tick, so two runs of one
   script fly the same heights. alt_lift blends it in with the altitude, so a landing still
   ends on the pad. */
float flight_floor_at(float wx, float wz)
{
    float top = terrain_y(wx, wz);
    static const float D[8][2] = { {1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
                                   {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f} };
    for (int r = 1; r <= 3; r++)
        for (int k = 0; k < 8; k++) {
            const float h = terrain_y(wx + D[k][0] * (float)r, wz + D[k][1] * (float)r);
            if (h > top) top = h;
        }
    return top;
}

float flight_floor(const SimObject& o)
{
    const float RISE = 0.25f, FALL = 0.05f;      /* world units a tick */
    const float want = flight_floor_at(o.wx, o.wz);
    std::map<int, FlightFloor>::iterator it = g_flightFloor.find(o.id);
    if (it == g_flightFloor.end() || g_engineFrame < 0) {
        FlightFloor f = { g_engineFrame, want, want };
        if (g_engineFrame >= 0) g_flightFloor[o.id] = f;
        return want;
    }
    FlightFloor& f = it->second;
    const int d = g_engineFrame - f.frame;
    if (d < 0 || d > 30) { f.frame = g_engineFrame; f.prev = f.cur = want; }
    else if (d > 0) {
        f.prev = f.cur;
        for (int k = 0; k < d; k++)
            f.cur = want > f.cur ? std::min(want, f.cur + RISE) : std::max(want, f.cur - FALL);
        f.frame = g_engineFrame;
    }
    float v = f.prev + (f.cur - f.prev) * g_tickAlpha;
    const float here = terrain_y(o.wx, o.wz);
    return v < here ? here : v;
}

float alt_lift(const SimObject& o)
{
    float rally;   /* a racer in the air, or turned over (rally_mod.h) */
    if (g_rlyDraw && rly_lift(o, &rally)) return rally;
    if (o.kind == K_UNIT) return (float)o.alt / 256.0f + ship_ride(o);
    if (o.kind == K_VESSEL) return ship_ride(o);
    if (o.kind != K_AIRCRAFT) return 0.0f;
    const int FLIGHT = 24;              /* AircraftClass::FLIGHT_LEVEL, aircraft.h:83 */
    int alt = o.alt;
    if (alt < 0) alt = 0;
    if (alt > FLIGHT) alt = FLIGHT;
    const float up = (float)alt / (float)FLIGHT;
    return (float)alt * 10.0f / 256.0f
           + (o.deck + o.stand) * (1.0f - up)
           + (up > 0.0f ? (flight_floor(o) - terrain_y(o.wx, o.wz)) * up : 0.0f);
}

int mesh_for(const SimObject& o)
{
    std::map<std::string, PackType>::iterator it = g_pack.type.find(o.type);
    if (it == g_pack.type.end())
        return -1;
    if (it->second.conf < 1)          /* 0 = low */
        return -1;
    return it->second.mesh;
}

/* THE STEP A PARKED AIRCRAFT IS STANDING AGAINST, in cells, resolved once per dump.

   A mesh is drawn from ONE terrain height, sampled under its own anchor, and every vertex
   is lifted by that single number. On sloping ground the end that points uphill is
   therefore drawn under the surface. For most of the bank the buried wedge is smaller
   than the model and reads as a vehicle sitting low. The Chinook is where it stops being
   cosmetic. Measured off the shipped pack: its hull spans 1.348 cells of length and
   stands 0.351 of a cell tall, so a third of a cell of rise across it takes the nose off
   entirely. It is not the longest body in the bank and an earlier draft of this comment
   said it was: C17 spans 1.513 by 1.487 and the LST hull 1.403. What makes the Chinook
   the one that shows is that it is long AND it lands on open ground. A third of a cell is ordinary ground:
   across the 91 shipped heightfields, 12,252 of 372,736 cells climb far enough to do it,
   and the steepest single cell climbs 215 height units, 3.36 cells.

   A BUILDING GUARANTEES ONE, which is why this is seen beside them. The pad levels a
   footprint to the HIGHEST corner it stands on and never digs, so the whole of that lift
   arrives as one hard step in the cell row at the pad's edge, and that row is open ground
   that things park on.

   THE RULE IS THE PAD'S OWN, TURNED ON THE OBJECT: no part of the mesh may be under the
   ground it is over. Level with the high side can never bury anything, and the low side
   is left with air under it, which on a helicopter reads as a craft about to lift off
   rather than as a craft with its nose cut off.

   PER VERTEX RATHER THAN OVER A FOOTPRINT BOX, so a part authored up in the air asks only
   for ground that is genuinely above IT.

   THE ROTORS ARE EXCLUDED, and that is the one part of this that is not obvious. A rotor
   has no fixed footprint to level against: draw_mesh spins every ROLE_ROTOR part about
   its pivot on any frame rotor_spin returns non-zero, which since v0.6.5 gave the idle
   blades their half rate is 1023 frames in every 1024 even for a craft standing still.
   Sampling those plates in their authored pose therefore measures geometry that is not
   what gets drawn, and it is wrong in both directions: over the steep cells of eight
   shipped packs at four facings, 10,656 samples, the spun plate wanted MORE lift than the
   unspun sample 259 times and by as much as 0.2952 of a cell, most of a Chinook's hull
   height, while the unspun plate won the lift outright 307 times. The alternative that
   would be correct is the SWEPT radius, asking the ground over the whole circle the
   vertex traces; that is a bigger question than this fix and it buys a disc authored a
   third of a cell clear of the hull. So the craft is levelled against its BODY, which is
   what it actually rests on, and the discs are left to pass through a hillside on ground
   steep enough that the buried hull was already the story.
   Do NOT be tempted to feed rotor_spin(o) in here instead: that makes o.stand a function
   of g_engineFrame, and a parked Chinook would rise and fall in time with its blades.

   NOT CLAMPED. A ceiling would put the nose back under the ground on exactly the ground
   that needs the lift most, and the engine picks the cell, so a craft is not parked inside
   a cliff face to begin with.

   AIRCRAFT ONLY, AND ON OPEN GROUND ONLY. A craft with a deck under it is standing on a
   building whose pad has already levelled what it stands on, and is skipped so its lift
   stays exactly the plate. Every ground mesh has the identical defect, but widening this
   moves every vehicle in the game on every slope, which is a change to how the world sits
   on its terrain rather than a repair; it is written down as an open remainder instead.

   ONCE PER DUMP AND FOLDED INTO alt_lift, for the reason written on the deck: the hull,
   the transport door, the health bar, the pip row and the shatter all take their height
   from that one helper, and a second place to compute it is a second answer waiting to
   disagree. The engine's own once-per-tick position is used, like the deck's, so a craft
   in motion carries a step measured a tick ago; at Altitude 0 a helicopter is landed and
   the two are the same point. */
void aircraft_stand_resolve(void)
{
    for (size_t i = 0; i < g_objects.size(); i++) {
        SimObject& o = g_objects[i];
        if (o.kind != K_AIRCRAFT || o.limbo)
            continue;
        if (o.deck != 0.0f)                       /* on a plate, not on the ground */
            continue;
        const int mi = mesh_for(o);
        if (mi < 0 || mi >= (int)g_pack.mesh.size())
            continue;
        float rs, rc;
        facing_rot(draw_facing(o), &rs, &rc);
        const float base = terrain_y(o.ex, o.ez);
        const PackMesh& mesh = g_pack.mesh[mi];
        const std::vector<PackTri>& tris = mesh.tris;
        const int nparts = (int)mesh.parts.size();
        int pi = 0;
        float need = 0.0f;
        for (size_t t = 0; t < tris.size(); t++) {
            /* The same part cursor draw_mesh walks, so a triangle is attributed to the
               part that actually owns it rather than to the one before it. */
            while (pi + 1 < nparts && (int)t >= mesh.parts[pi].tri0 + mesh.parts[pi].ntris)
                pi++;
            if (nparts > 0 && mesh.parts[pi].role == ROLE_ROTOR)
                continue;                         /* a spinning plate has no footprint */
            if (tris[t].mode == MODE_SHADOW)      /* the blob is not the body */
                continue;
            for (int k = 0; k < 3; k++) {
                const PackVert& v = tris[t].v[k];
                /* The SAME yaw transform draw_mesh puts the vertices through, so the
                   ground is asked about where the vertex actually lands. */
                const float wx = o.ex + ( v.x * rc + v.z * rs) * MODEL_SCALE;
                const float wz = o.ez + (-v.x * rs + v.z * rc) * MODEL_SCALE;
                const float d = terrain_y(wx, wz) - (base + v.y * MODEL_SCALE);
                if (d > need) need = d;
            }
        }
        o.stand = need;
    }
}

void fallback_log(const SimObject& o, const char* how)
{
    char key[64];
    snprintf(key, sizeof(key), "%s@%d,%d", o.type, o.cx, o.cy);
    if (g_fbSeen.count(key))
        return;
    g_fbSeen.insert(key);
    const std::map<std::string, PackType>::iterator it = g_pack.type.find(o.type);
    const char* why = (it == g_pack.type.end()) ? "no-table-entry"
                    : (it->second.mesh < 0)     ? "null-mesh"
                    :                             "low-confidence";
    fprintf(stderr, "FALLBACK|%s|kind=%d|cell=%d,%d|house=%s|draw=%s|why=%s\n",
            o.type, (int)o.kind, o.cx, o.cy, o.house, how, why);
}

/* How far into its cloak the tank is, 0 solid to 1 cloaked, on the engine's stage. */
float cloak_depth(const SimObject& o)
{
    if (o.cloak == 0) return 0.0f;          /* UNCLOAKED */
    if (o.cloak == 2) return 1.0f;          /* CLOAKED   */
    float st = (float)o.cstage;
    if (st < 0.0f) st = 0.0f;
    if (st > CLOAK_MAX_UNCLOAK_STAGE) st = CLOAK_MAX_UNCLOAK_STAGE;
    const float f = st / CLOAK_MAX_UNCLOAK_STAGE;
    return o.cloak == 1 ? f : 1.0f - f;     /* CLOAKING : UNCLOAKING */
}
