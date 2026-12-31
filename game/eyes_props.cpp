/* eyes_props.cpp -- walls, crates, fields and shots.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool g_wallsDraw = true;
float g_wallLiftNow = 0.0f;

/* OFF THIS PASS'S VIEW, IN A PASS THAT IS NOT THE COLOUR PICTURE: the sun's map, the
   sea's reflection, the normal target and the relight's bake. Each walks every wall,
   soldier and vehicle the shroud shows, the whole map once it is explored, and every piece
   is dropped only at the draw, by its own box against the pass's clip, after its pose and
   its key were built. A box round the whole object (r cells either way across the ground,
   from under the lowest ground to `up` above the highest) tested against the same clip
   first: outside it, every piece would have been dropped. The colour picture keeps its
   path, because drawing there also counts and marks what the player sees.
   OPENCNC3D_OBJ_CULL=0 turns it off for an A/B. */
bool aux_object_outside(float x, float z, float r, float up)
{
    if (!(g_spriteShadowPass || g_m3NormalPass || g_m3Mirrored || g_m3CasterDepth || g_meshBakePass))
        return false;
    const float lo[3] = { x - r, g_terrainHBot - 2.0f, z - r };
    const float hi[3] = { x + r, g_terrainHTop + up, z + r };
    if (mesh_perf_switch("OPENCNC3D_OBJ_CULL") && mesh_box_outside(lo, hi)) return true;
    /* and, in the sun's two passes, outside every texel the light pass reads
       (fx_post.h, the receiver window): the same box, the same answer */
    return fx_recv_object_outside(lo, hi);
}

void draw_walls(int wallpass)
{
    if (!g_wallsDraw)
        return;
    if (g_walls.empty())
        return;
    const bool walkScope = mesh_perf_switch("OPENCNC3D_WALL_WALK_SCOPE");
    /* RED ALERT'S WALLS (ra3d_cells_from_map fills g_walls from its engine's map): the five
       both games share, each drawn as its remastered piece where one is in force, in every
       pass that asks (the colour picture, the sun's casters, the normal target), rising and
       wearing down as Tiberian Dawn's do. A scene of Red Alert's has no cartridge wall to
       fall back on: a cell with no remastered piece (its own fence FENC where no approved
       model is staged, or the remasters switched off) is the sprite pass's 1996 picture
       (ra3d_draw_sprites); its fence, where staged, is kind 5 here. There is no
       separate shadow set, the sun shadow being the models' own. */
    if (g_raModule) {
        if (wallpass == WALLPASS_SHADOW) return;
        const int mode = wallpass == WALLPASS_OPAQUE ? MODE_OPAQUE : MODE_CUTOUT;
        g_meshGroundPerVertex = true;
        MeshArrayScope arrays(walkScope);
        WallWalkScope cull;
        for (size_t i = 0; i < g_walls.size(); i++) {
            const WallCell& w = g_walls[i];
            if (w.kind > 5 || !cell_shown(w.x, w.y) || shroud_cell_hidden(w.x, w.y))
                continue;
            const float cx = (float)w.x + 0.5f, cz = (float)w.y + 0.5f;
            float rise = 0.0f;
            if (!wall_rise_lift(w.x, w.y, &rise) || aux_object_outside(cx, cz, 3.0f, 6.0f))
                continue;
            const float rt = wall_rise_secs(w.x, w.y);
            if (rt >= 0.0f && eplc_wall_draw(w.kind, w.icon, cx, cz, mode, rt))
                continue;
            g_wallLiftNow = rise;
            ebld_wall_draw(w.kind, w.icon, cx, cz, mode);
            g_wallLiftNow = 0.0f;
        }
        g_meshGroundPerVertex = false;
        return;
    }
    if (!g_wallArtReady)
        wall_art_init();
    if (!g_wallArtUsable)
        return;

    /* Every wall piece overhangs its cell, so every one of them wants the per-vertex
       ground. See g_meshGroundPerVertex. */
    g_meshGroundPerVertex = true;
    MeshArrayScope arrays(walkScope);
    WallWalkScope cull;
    for (size_t i = 0; i < g_walls.size(); i++) {
        const WallCell& w = g_walls[i];
        if (w.kind > 4)
            continue;
        /* Same two tests every drawn object gets: inside the terrain the pack carries,
           and out of the shroud. SCG01EA's own 42 sandbag cells include a 38-cell
           compound north of the [MAP] rect that is correctly culled here. */
        if (!cell_shown(w.x, w.y) || shroud_cell_hidden(w.x, w.y))
            continue;

        const WallArt& a = g_wallArt[w.kind];
        const WallVariant& v = WALL_VARIANT[w.icon];
        /* Every wall straight spans x[-500,+501] model units and MODEL_SCALE is 1/1024,
           so the piece is authored CENTRED on its cell: the draw anchor is the centre.
           Confirmed against the cartridge on 18 Aug: its own wall builder computes
           x = cellX + 128, z = cellY + 128 in leptons (RAM 0x801F5804-0x801F5818), i.e.
           the same cell centre, and applies NO per-variant offset -- it picks the model as
           `base + table[mask].variant` (0x801F5848) and passes the facing through. So the
           L and T being authored off-centre is deliberate on the cartridge's part and not
           something the placement is supposed to compensate for. */
        const float cx = (float)w.x + 0.5f, cz = (float)w.y + 0.5f;
        /* a piece of a new wall line that has not come up yet draws nothing, shadow
           included; one coming up is drawn sunk by its rise */
        float rise = 0.0f;
        if (!wall_rise_lift(w.x, w.y, &rise))
            continue;
        if (aux_object_outside(cx, cz, 3.0f, 6.0f))
            continue;

        if (wallpass == WALLPASS_SHADOW) {
            cull.release();                 /* (the shadow sets are drawn unbracketed) */
            const int m4 = a.sha4[v.variant];
            if (m4 >= 0) {
                /* SBAG 157-160 and BRIK 180/183 are flat untextured quads modelled at
                   y ~ 5/1024 with vertex colour (0,0,0,89). They are MODE_XLU as of
                   19 Aug 2026, and the reason written here before that was INVERTED: it
                   said their display list "never asks the RDP for a shadow blender", when
                   in fact the list DOES set the XLU blender 0x005049D8 -- what it lacks
                   is the prim_texa combiner and the I-format texture that would make the
                   baker call it MODE_SHADOW. They still draw HERE, inside pass 3's
                   blended depth-write-off state, and still take the +0.012 lift as an
                   explicit ylift, because draw_mesh's own ybias is keyed on MODE_SHADOW
                   and these are not that. */
                /* AND THE CARTRIDGE DISPLACES THEM. The wall draw builder at
                   RAM 0x801F54D8 enqueues the body, then for shadow bases 0x93 (SBAG,
                   slots 157-160) and 0xAA (BRIK, 180-183) loads the float 32.0 at
                   RAM 0x801C8844 and does x += 32, z -= 32 (ROM 0x1976EC / 0x1976F8)
                   BEFORE the second enqueue. +X is east and -Z is north, so the shadow
                   sits north-east of the wall -- the same direction as the soldier's
                   (+5,-5), which is what independently settles that sign.
                   We drew it dead centre, and slot 180's footprint is byte-identical to
                   BRIK's straight body, so the shadow lay exactly under its own wall and
                   could never be seen. The CYCL/WOOD eleven-piece sets below take NO
                   offset: theirs is already baked into the mesh (they are the fence
                   displaced by its own height), which is why only this branch moves. */
                draw_mesh(m4, cx + 32.0f / 256.0f, cz - 32.0f / 256.0f,
                          wall_face(v.face), MODE_XLU,
                          0, 0.0f, 0, 1.0f, 0.012f + rise);
            } else {
                const int m11 = a.sha11[WALL_SHADOW11[w.icon]];
                if (m11 >= 0)   /* CYCL / WOOD: real MODE_SHADOW tris, and unrotated */
                    draw_mesh(m11, cx, cz, -1, MODE_SHADOW, 0, 0.0f, 0, 1.0f, rise);
            }
            continue;   /* BARB has NO shadow set in the ROM -- see known-gap notes */
        }

        /* A REMASTERED WALL CELL RISING (ebld_place.h): its piece's own placement, course by
           course, for as long as that plays. */
        {
            const float rt = wall_rise_secs(w.x, w.y);
            if (rt >= 0.0f && eplc_wall_draw(w.kind, w.icon, cx, cz,
                                             wallpass == WALLPASS_OPAQUE ? MODE_OPAQUE
                                                                         : MODE_CUTOUT, rt))
                continue;
        }
        /* THE REMASTERED WALL (ebld_mod.h), Enhanced only: its piece for this cell's own
           connection nibble, unturned. It answers for the cell, or the cartridge draws. */
        g_wallLiftNow = rise;
        const bool remastered = ebld_wall_draw(w.kind, w.icon, cx, cz,
                                               wallpass == WALLPASS_OPAQUE ? MODE_OPAQUE
                                                                           : MODE_CUTOUT);
        g_wallLiftNow = 0.0f;
        if (remastered)
            continue;
        const int m = (w.dmg > 0 && a.dmgd[v.variant] >= 0) ? a.dmgd[v.variant]
                                                            : a.body[v.variant];
        if (m < 0)
            continue;
        cull.release();                     /* (the cartridge's wall is drawn unbracketed) */
        draw_mesh(m, cx, cz, wall_face(v.face),
                  wallpass == WALLPASS_OPAQUE ? MODE_OPAQUE : MODE_CUTOUT,
                  0, 0.0f, 0, 1.0f, rise);
    }
    g_meshGroundPerVertex = false;
}

bool g_cratesDraw = true;
int  g_crateMesh[2] = { -1, -1 };
bool g_crateArtReady = false;

void crate_art_init(void)
{
    /* wall_mesh_named is the generic pack-type lookup with the confidence floor on it;
       it is named for its first caller rather than for its job. Same rule applies here:
       a type entry the bake could only guess at must not become art. */
    g_crateArtReady = true;
    g_crateMesh[0] = wall_mesh_named("WCRATE");
    g_crateMesh[1] = wall_mesh_named("SCRATE");
    if (g_crateMesh[0] >= 0 && g_crateMesh[1] >= 0)
        fprintf(stderr, "crates: the cartridge's own 3D cubes, WCRATE mesh %d and "
                        "SCRATE mesh %d, resolved from the pack\n",
                g_crateMesh[0], g_crateMesh[1]);
    else
        fprintf(stderr, "crates: this pack has no 3D crate (WCRATE mesh %d, SCRATE mesh "
                        "%d) -- drawing the 1995 sprites instead. Re-bake with "
                        "tools/bakery/bake5.py for the cartridge's own cubes.\n",
                g_crateMesh[0], g_crateMesh[1]);
}

void draw_crates(void)
{
    if (!g_cratesDraw)
        return;
    if (g_crates.empty())
        return;
    if (!g_crateArtReady)
        crate_art_init();

    /* BOTH or NEITHER. A pack that resolved one kind and not the other would draw a
       steel crate where a wooden one stands, or the reverse, and a wrong crate is worse
       than a flat one because the steel crate means something different in play. */
    if (g_crateMesh[0] >= 0 && g_crateMesh[1] >= 0) {
        g_crateDrawn.clear();
        for (size_t i = 0; i < g_crates.size(); i++) {
            const CrateCell& cc = g_crates[i];
            /* The same two tests every drawn object gets, and the same two the wall pass
               above applies: inside the terrain the pack carries, and out of the shroud. */
            if (!cell_shown(cc.x, cc.y) || shroud_cell_hidden(cc.x, cc.y))
                continue;
            /* Facing -1: the console's cell-decoration path passes yaw 0 on a piece whose
               connectivity is 0, and a cube has no facing to carry anyway. All ten of the
               mesh's triangles bake MODE_OPAQUE (measured on the baked pack), so this one
               pass draws the whole cube and no cutout or shadow leg is owed. */
            const int mi = g_crateMesh[cc.steel ? 1 : 0];
            /* the remastered crate under Enhanced (ebld_terr.h), at the same anchor */
            const int er = eterr_cell_draw(ETERR_CRATE, cc.steel ? "SCRATE" : "WCRATE",
                                           cc.x, cc.y, MODE_OPAQUE);
            if (er == ETERR_OFF)
                continue;
            if (er == ETERR_NONE)
                draw_mesh(mi, (float)cc.x + 0.5f, (float)cc.y + 0.5f, -1, MODE_OPAQUE);
            /* Straight out of draw_mesh, which has just written what it was given.
               Not recomputed from cc: a record built from the cell would agree with
               itself no matter what the draw did, and agreeing with itself is the one
               thing a position witness must not do. */
            CrateDraw d;
            d.x = cc.x; d.y = cc.y; d.steel = cc.steel; d.mesh = mi;
            d.ax = g_meshAnchorX; d.az = g_meshAnchorZ; d.ay = g_meshAnchorY;
            g_crateDrawn.push_back(d);
        }
        return;
    }

    /* ---- the fallback: the 1995 DOS art out of doscrate.pack ----------------------
       It used to ride inside the tiberium pass and inherit that pass's state, which had
       two consequences worth naming rather than repeating: a map with crates and NO
       tiberium drew no crate at all (draw_tiberium returns early on an empty field), and
       the block sat inside the per-sheet rebind so it re-emitted itself once per texture
       change. Standing on its own it sets and restores its own state.
       Alpha-tested cutout, depth writes off, depth test on: a sprite lying on the ground
       is a decal and must not occlude. Flat white, not the terrain's shade: a crate is a
       placed object sitting ON the ground rather than a growth OF it, and shading it with
       the corner light made it read as a scorch mark. */
    if (!g_doscrateHave)
        return;
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    int cbound = -1;
    for (size_t i = 0; i < g_crates.size(); i++) {
        const CrateCell& cc = g_crates[i];
        if (!cell_shown(cc.x, cc.y) || shroud_cell_hidden(cc.x, cc.y))
            continue;
        const int k = cc.steel ? 1 : 0;
        if (k != cbound) {
            if (cbound >= 0) glEnd();
            glBindTexture(GL_TEXTURE_2D, g_doscrateTex[k]);
            glBegin(GL_QUADS);
            cbound = k;
        }
        /* NOT CELL-SIZED. The DOS cell is 24 pixels and the sprite is 10x11, so the quad
           is that fraction of a cell and sits in the middle of it. A cell-sized crate
           would be the size of a Construction Yard pad. */
        const float hw = (float)g_doscrateW[k] / DOSCRATE_CELL_PX * 0.5f;
        const float hh = (float)g_doscrateH[k] / DOSCRATE_CELL_PX * 0.5f;
        const float cx = (float)cc.x + 0.5f, cz = (float)cc.y + 0.5f;
        const float y  = terrain_y(cx, cz) + 0.012f;   /* just over the tiberium */
        glColor4ub(255, 255, 255, 255);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(cx - hw, y, cz - hh);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(cx + hw, y, cz - hh);
        glTexCoord2f(1.0f, 1.0f); glVertex3f(cx + hw, y, cz + hh);
        glTexCoord2f(0.0f, 1.0f); glVertex3f(cx - hw, y, cz + hh);
    }
    if (cbound >= 0) glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
}

const char* const FIELD_MESH_KEY[7] = { "V13", "V13", "V14", "V15", "V16", "V17", "V18" };
bool g_fieldsDraw = true;
int  g_fieldMesh[7] = { -1, -1, -1, -1, -1, -1, -1 };
bool g_fieldArtReady = false;
bool g_fieldRecord = false;

void field_art_init(void)
{
    g_fieldArtReady = true;
    int n = 0;
    for (int k = 0; k < 7; k++) {
        g_fieldMesh[k] = wall_mesh_named(FIELD_MESH_KEY[k]);
        if (g_fieldMesh[k] >= 0) n++;
    }
    if (n == 7)
        fprintf(stderr, "fields: the cartridge's V12..V18 overlay meshes resolved from "
                        "the pack (overlay V12 draws the V13 mesh %d, as the console "
                        "does)\n", g_fieldMesh[0]);
    else
        fprintf(stderr, "fields: only %d of 7 field overlay meshes resolved from the "
                        "pack; a field without one is not drawn. Re-bake with "
                        "tools/bakery/bake5.py.\n", n);
}

void draw_fields(int mode)
{
    if (!g_fieldsDraw)
        return;
    if (g_fields.empty())
        return;
    if (!g_fieldArtReady)
        field_art_init();
    if (g_fieldRecord)
        g_fieldDrawn.clear();
    for (size_t i = 0; i < g_fields.size(); i++) {
        const FieldCell& fc = g_fields[i];
        /* The same two tests the crates and walls get: inside the terrain the pack
           carries, and out of the shroud. */
        if (!cell_shown(fc.x, fc.y) || shroud_cell_hidden(fc.x, fc.y))
            continue;
        const int mi = g_fieldMesh[fc.kind];
        /* the remastered field or haystack under Enhanced (ebld_terr.h), at the same
           anchor; the overlay V12 takes V13's model as it takes V13's mesh */
        const int er = eterr_cell_draw(ETERR_FIELD, FIELD_MESH_KEY[fc.kind], fc.x, fc.y,
                                       mode);
        /* (Red Alert's fields come from its engine's map, ra3d_cells_from_map, and a
           scene of Red Alert's has no cartridge field to fall back on: a field with no
           reused model keeps its 1996 picture) */
        if (er == ETERR_OFF || (er == ETERR_NONE && (mi < 0 || g_raModule)))
            continue;
        if (er == ETERR_NONE)
            draw_mesh(mi, (float)fc.x + 0.5f, (float)fc.y + 0.5f, -1, mode);
        if (g_fieldRecord) {
            FieldDraw d;
            d.x = fc.x; d.y = fc.y; d.kind = fc.kind; d.mesh = mi;
            d.ax = g_meshAnchorX; d.az = g_meshAnchorZ; d.ay = g_meshAnchorY;
            g_fieldDrawn.push_back(d);
        }
    }
}

/* ---------------------------------------------------------------------------------- *
 *  Bullet models (the mesh side of effects_mod.h's bullet pass).
 *
 *  The cartridge's bullet table (CodeOverlay ROM 0x1693B0) draws 120MM, DRAGON,
 *  MISSILE and BOMBLET as models 92..95 -- a white-hot shell slab and three finned
 *  missiles with the 2x16 body texture (dark nosecone, white body, red band, ROM
 *  0xF6C30). The bake ships them in the pack under their bullet-table names, so the
 *  lookup is just the type map. 50CAL and FLAME carry -1 in that table and never
 *  reach here (the dump's invis flag).
 * ---------------------------------------------------------------------------------- */
int efx_bullet_model(const char* name)
{
    /* The engine's bullet IniNames are case-inconsistent ("DRAGON" but "120mm"),
       and two bullets carry a different IMAGE name, exactly as the DOS data does:
       the grenade flies as BOMB and both nuke halves as ATOMICUP. Fold case, remap
       those, then the pack's type table has the mesh. */
    char up[16];
    size_t n = 0;
    for (; name[n] && n + 1 < sizeof(up); n++)
        up[n] = (char)toupper((unsigned char)name[n]);
    up[n] = 0;
    const char* key = up;
    if (!strcmp(up, "GRENADE"))
        key = "BOMB";
    else if (!strcmp(up, "ATOMIC") || !strcmp(up, "ATOMICDN"))
        key = "ATOMICUP";
    std::map<std::string, PackType>::iterator it = g_pack.type.find(key);
    return it == g_pack.type.end() ? -1 : it->second.mesh;
}

int  g_chunkMesh[2][7];
bool g_chunkReady = false;

void chunk_init(void)
{
    int have = 0;
    for (int fam = 0; fam < 2; fam++)
        for (int i = 0; i < 7; i++) {
            char key[8];
            snprintf(key, sizeof key, "DBR%c%d", fam ? 'S' : 'V', i);
            std::map<std::string, PackType>::iterator it = g_pack.type.find(key);
            g_chunkMesh[fam][i] = (it == g_pack.type.end()) ? -1 : it->second.mesh;
            if (g_chunkMesh[fam][i] >= 0) have++;
        }
    g_chunkReady = true;
    if (have && have != 14)
        fprintf(stderr, "debris: only %d of 14 chunk meshes in this pack -- re-bake with "
                        "tools/bakery/bake5.py\n", have);
    else if (have)
        fprintf(stderr, "debris: 14 of 14 chunk meshes resolved from the pack\n");
}

/* wy is the chunk's ABSOLUTE world height: it bounces off the ground and carries its
   own y. draw_mesh stands a model on terrain_y under its anchor and then adds ylift, so
   the lift handed over is (wy - ground) and the two cancel exactly. Passing wy straight
   in is the double-count that made rockets fly away from their own smoke in wave 4.

   The tumble is the cartridge's (RAM 0x80050558): three euler angles in DEGREES, each
   `lifeRemaining * 0.05 * (byte - 127)`, so a chunk spins fast when young and unwinds to
   nothing as it dies. It rides draw_mesh's runtime-matrix slot, which also carries the
   live shrink: `scale` is 0.25 at birth, which IS the renderer's MODEL_SCALE, so the
   matrix scales by scale/0.25 and a fresh chunk draws at its authored size. */
void efx_chunk_draw_model(int mi, float wx, float wy, float wz,
                                 float degX, float degY, float degZ,
                                 float scale, int house)
{
    if (mi < 0) return;
    const float k = (float)(M_PI / 180.0);
    const float cx_ = cosf(degX * k), sx_ = sinf(degX * k);
    const float cy_ = cosf(degY * k), sy_ = sinf(degY * k);
    const float cz_ = cosf(degZ * k), sz_ = sinf(degZ * k);
    /* R = Rz * Ry * Rx, column-vector form. */
    const float m00 =  cz_ * cy_;
    const float m01 =  cz_ * sy_ * sx_ - sz_ * cx_;
    const float m02 =  cz_ * sy_ * cx_ + sz_ * sx_;
    const float m10 =  sz_ * cy_;
    const float m11 =  sz_ * sy_ * sx_ + cz_ * cx_;
    const float m12 =  sz_ * sy_ * cx_ - cz_ * sx_;
    const float m20 = -sy_;
    const float m21 =  cy_ * sx_;
    const float m22 =  cy_ * cx_;
    const float f = scale / 0.25f;              /* 0.25 == MODEL_SCALE at birth */
    const float M[12] = { m00 * f, m01 * f, m02 * f, 0.0f,
                          m10 * f, m11 * f, m12 * f, 0.0f,
                          m20 * f, m21 * f, m22 * f, 0.0f };
    const float lift = wy - terrain_y(wx, wz);

    /* The console's own state for these: untextured faces OPA_SURF2 and textured faces
       TEX_EDGE2, both DEPTH WRITE ON, neither blended. The effects pass runs blended
       with depth writes off, so both are set here and handed back afterwards. */
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glColor3f(1.0f, 1.0f, 1.0f);
    draw_mesh(mi, wx, wz, -1, MODE_OPAQUE, 0, 0.0f, house, 1.0f, lift, false,
              WOBBLE_NONE, -1.0f, M);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    draw_mesh(mi, wx, wz, -1, MODE_CUTOUT, 0, 0.0f, house, 1.0f, lift, false,
              WOBBLE_NONE, -1.0f, M);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
}

void efx_bullet_draw_model(int mi, float wx, float ylift, float wz, int face,
                                  bool lay_flat)
{
    /* Solid little model in mid-air: opaque mesh state, then hand the effects pass
       back the state it runs on (blend on, depth writes off).

       THE +128 IS THE AUTHORED-SOUTH CONVENTION OF THE UNIT HULLS, and every bullet
       mesh has now been measured against it rather than the one it was first checked
       on. The four bullet-table names bake to only TWO display lists, so there are two
       answers and not four, and both of them come out of the pack bytes:

         DRAGON = MISSILE = BOMBLET, one list shared by all three in every mission
         pack. A 28 x 23 x 189 box, long axis z, skinned with the 2 x 16 body texture.
         That texture's two BLACK rows are its first two, at v = 0, and the UVs put
         v = 0 at z = +94. The dark nosecone is at +z, so the mesh is authored pointing
         SOUTH and +128 is right for it. Same verdict the on-screen check gave, now off
         the data, and it covers three of the four names rather than one.

         120MM = BOMB, the other list. An untextured 24 x 77 x 20 box carrying one flat
         colour per face, and it maps exactly onto ITSELF under a 180 degree yaw:
         rotate all twelve triangles and the positions, UVs, vertex colours and winding
         all land back on the originals. It has no authored forward to get wrong, and
         (face + 128) and face draw the same pixels for it. The engine says the same
         thing from the other end: the 120mm round is flagged as having no visual
         difference between projectile facings, and BulletClass::Draw_It takes shape 0
         for it whatever the facing is.

       THE CARTRIDGE YAWS A BULLET, AND ONLY YAWS IT, and that is read off the console's
       own draw rather than inferred. Its bullet draw (RAM 0x801D6418, the ObjectClass
       draw virtual; the vtable word sits at ROM 0x164EE0) reads the bullet-table model
       id (-1 skips, which is the invis rule), the altitude and PrimaryFacing, and
       enqueues the model through RAM 0x8004A384 with flags 0, tag 3, a lift of
       1.5 x altitude and a facing of 0x80 - PrimaryFacing, the same form the unit draw
       at RAM 0x80013C68 uses. The draw interpreter (RAM 0x8004BF80, type-1 arm at
       0x8004C108) applies that facing as the Y euler only when tag bit 1 is set
       (0x8004C5AC..0x8004C5E8, times 2pi/256) and adds the lift when bit 0 is set
       (0x8004C41C..0x8004C43C); the extra-rotation arm at 0x8004C540 needs tag bit 2,
       which is clear. No pitch anywhere, and the table's faceless bit is never read by
       the draw. So on the console the 120MM box stands on end in every flight
       direction, yawed about the vertical: a 24 x 77 x 20 pillar that never points
       along its travel, and the grenade is the same pillar because model-table slots
       92 and 96 point at one scene node (RAM 0x801B5044). This function draws exactly
       that, and Classic keeps it. At 320x240 the pillar is a two-pixel spark; at
       1280x720 it is a 3 x 6 px stick with a legible vertical, which is why it reads
       worse here than on the console.

       lay_flat is the Enhanced-only departure described at EFX_SHELL_LAY_FLAT: the
       same draw with the authored vertical turned along travel and ten mesh units of
       extra lift so the laid box clears the ground. */
    const float* M   = lay_flat ? EFX_SHELL_LAY_FLAT : NULL;
    const float lift = lay_flat ? ylift + 10.0f * MODEL_SCALE : ylift;
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glColor3f(1.0f, 1.0f, 1.0f);
    draw_mesh(mi, wx, wz, (face + 128) & 255, MODE_OPAQUE, 0, 0.0f, 0, 1.0f, lift,
              false, WOBBLE_NONE, -1.0f, M);
    glEnable(GL_TEXTURE_2D); /* draw_mesh may leave it off after untextured tris */
    draw_mesh(mi, wx, wz, (face + 128) & 255, MODE_CUTOUT, 0, 0.0f, 0, 1.0f, lift,
              false, WOBBLE_NONE, -1.0f, M);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
}

int  g_nukeMeshCache = -2;
int  g_ionMeshCache[ION_SNAPSHOTS];
bool g_ionMeshReady = false;
int  g_rallyFlagCache = -2;
int  g_scriptShowWindow = 0;

int efx_nuke_model(void)
{
    if (g_nukeMeshCache == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("NUKEFX");
        g_nukeMeshCache = (it == g_pack.type.end()) ? -1 : it->second.mesh;
        if (g_nukeMeshCache < 0)
            fprintf(stderr, "effects: this pack has no NUKEFX mesh; the nuclear strike "
                            "draws its light and particles only\n");
    }
    return g_nukeMeshCache;
}

bool efx_nuke_draw_model(int mi, float wx, float wz, float frame)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return false;
    const PackMesh& m = g_pack.mesh[mi];
    if (m.animFrames <= 1)
        return false;
    /* A CLIP FRAME, already scaled by the cartridge's own constant at the call site. It
       used to be a normalised [0,1] progress that this function multiplied out, which is
       what let a renormalisation stand in for the ROM's 10/9 and run the clip 42% fast. */
    const float last = (float)(m.animFrames - 1);
    if (frame < 0.0f) frame = 0.0f;
    float fade = 1.0f;
    if (frame > last) {
        fade = 1.0f - (frame - last) / NUKE_FADE_FRAMES;
        if (fade <= 0.0f)
            return false;                 /* dissipated: stop drawing rather than pop */
        frame = last;                     /* hold the finished pose while it fades */
    }
    const unsigned char a = (unsigned char)(fade * 255.0f + 0.5f);
    g_meshAlphaScale = a;
    if (a == 255) {
        /* Opaque, depth-writing: the shipped state, and byte-identical to before. */
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    } else {
        /* Fading: blended and depth-TESTED but not depth-writing, the same state the
           shatter's own fading micro-pass runs in. A depth-writing translucent cloud
           would punch a hole in everything drawn after it. */
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
    }
    glColor3f(1.0f, 1.0f, 1.0f);
    draw_mesh(mi, wx, wz, 0, MODE_OPAQUE, 0, 0.0f, 0, 1.0f, 0.0f,
              false, WOBBLE_NONE, frame);
    glEnable(GL_TEXTURE_2D);   /* draw_mesh may leave it off after untextured tris */
    draw_mesh(mi, wx, wz, 0, MODE_CUTOUT, 0, 0.0f, 0, 1.0f, 0.0f,
              false, WOBBLE_NONE, frame);
    glDisable(GL_TEXTURE_2D);
    g_meshAlphaScale = 255;    /* caller-set for ONE draw; hand it back like every user */
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    return true;
}

/* ---- THE ION CANNON ------------------------------------------------------------------
   Ten snapshot meshes ION0..ION9, one per 160-tick clip slot, each already carrying the
   motion AND the texture for that instant; see bake_ion_effect in bake5.py for why the
   effect is baked as snapshots rather than as one animated mesh with a texture book.

   THE STAGE MAPPING IS THE CARTRIDGE'S, and it is a DOUBLING rather than a 1:1.
   ANIM_ION_CANNON declares 15 stages (measured: `stage=1/15 ... biggest=11` on a live
   strike) and the console's arm doubles the stage to index its clip, so engine stage s is
   clip tick s*320 and therefore snapshot s*2. The event's tracks all end by clip 1600, so
   stages 0..5 walk the whole strike and everything after that holds the finished pose --
   which is correct and not a clamp bug: the anim outlives its own animation by design and
   its stage was measured running to 31 and beyond while the picture stood still.

   The three passes are not decoration. A snapshot mixes all three of the beam's groups:
   28 opaque core triangles, one untextured lilac disc, and 72 translucent halo triangles
   that carry the shell's PRIM tint with the I8 texture supplying alpha, plus up to three
   shock rings that are translucent too. Opaque and cutout want depth writes on; XLU wants
   the blended, depth-tested, depth-write-off state the effects pass already runs in, so it
   goes last and the state is handed back exactly as received. */
int efx_ion_model(int snapshot)
{
    if (!g_ionMeshReady) {
        g_ionMeshReady = true;
        int have = 0;
        for (int i = 0; i < ION_SNAPSHOTS; i++) {
            char key[8];
            snprintf(key, sizeof key, "ION%d", i);
            std::map<std::string, PackType>::iterator it = g_pack.type.find(key);
            g_ionMeshCache[i] = (it == g_pack.type.end()) ? -1 : it->second.mesh;
            if (g_ionMeshCache[i] >= 0) have++;
        }
        if (have != ION_SNAPSHOTS)
            fprintf(stderr, "effects: this pack carries %d of the %d ION snapshots; the "
                            "ion cannon draws only what is there\n", have, ION_SNAPSHOTS);
    }
    if (snapshot < 0) snapshot = 0;
    if (snapshot > ION_SNAPSHOTS - 1) snapshot = ION_SNAPSHOTS - 1;
    return g_ionMeshCache[snapshot];
}

void efx_ion_draw_model(int mi, float wx, float wz)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return;
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glColor3f(1.0f, 1.0f, 1.0f);
    draw_mesh(mi, wx, wz, 0, MODE_OPAQUE);
    glEnable(GL_TEXTURE_2D);   /* draw_mesh may leave it off after untextured tris */
    draw_mesh(mi, wx, wz, 0, MODE_CUTOUT);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    draw_mesh(mi, wx, wz, 0, MODE_XLU);
    /* AND TEXTURING BACK OFF. draw_mesh enables it per textured triangle and ends with a
       bare glEnd, and every ION snapshot's last XLU triangle IS textured, so without this
       the helper exits with texturing on and a ring texture bound -- contradicting its own
       comment above. efx_draw opens with glDisable(GL_TEXTURE_2D) and its later billboard
       passes (the additive leftovers, the procedural bullet dart, the alpha smoke) issue
       glBegin(GL_QUADS) with no texcoords, so with an ion strike on screen they were
       modulated by one stale texel of the ion ring. Every sibling helper restores it. */
    glDisable(GL_TEXTURE_2D);
}

const MuzzleGeom* muzzle_geom(int mi)
{
    std::map<int, MuzzleGeom>::const_iterator it = g_muzzleGeom.find(mi);
    if (it != g_muzzleGeom.end())
        return &it->second;
    MuzzleGeom g;
    g.have = false; g.fwd = g.up = g.px = g.pz = 0.0f;
    if (mi >= 0 && mi < (int)g_pack.mesh.size()) {
        const PackMesh& m = g_pack.mesh[mi];
        for (size_t pi = 0; pi < m.parts.size(); pi++) {
            const PackPart& pt = m.parts[pi];
            if (pt.role != ROLE_TURRET)
                continue;
            float best = -1.0f, bestY = 0.0f;
            for (int t = pt.tri0; t < pt.tri0 + pt.ntris && t < (int)m.tris.size(); t++)
                for (int k = 0; k < 3; k++) {
                    const PackVert& v = m.tris[t].v[k];
                    const float dx = v.x - pt.px, dz = v.z - pt.pz;
                    const float d = sqrtf(dx * dx + dz * dz);
                    if (d > best) { best = d; bestY = v.y; }
                }
            if (best > 0.0f) {
                g.have = true;
                g.fwd = best * MODEL_SCALE;
                g.up  = bestY * MODEL_SCALE;
                g.px  = pt.px * MODEL_SCALE;
                g.pz  = pt.pz * MODEL_SCALE;
            }
            break;
        }
    }
    g_muzzleGeom[mi] = g;
    return &g_muzzleGeom[mi];
}

/* Does a mesh carry a part with the given role. */
bool mesh_has_role(int mi, int role)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return false;
    const std::vector<PackPart>& ps = g_pack.mesh[mi].parts;
    for (size_t i = 0; i < ps.size(); i++)
        if (ps[i].role == role)
            return true;
    return false;
}

bool g_dumpanim = false;

/* Facing -> strip row + mirror. THE ROW ORDER IS COUNTER-CLOCKWISE AND STORES THE
   WESTERN HALF: rows 0..4 depict N, NW, W, SW, S. Proven from the pack bytes, not from
   the renderer: pk4dump.py crops stage 0 of every row of E1_RUN straight out of
   SCG01EA.pack, and rows 1..3 all hold the rifle to the LEFT (row 2 is a clean west
   profile). The eastern half is produced by mirroring rows 1..3.

   The pre-audit code assumed the classic PC order (clockwise, eastern half stored) and
   so drew every east-ish mover west-ish: the reported "infantry walk backwards".
   --nofacefix reproduces that for before/after measurement.

   `oct` is the screen-space octant 0..7 clockwise from screen-north, after
   sprite_facing_bias() has absorbed the CAM_ORTHO yaw. */
void sprite_pick_facing(int nfac, int face, int* oct, int* row, bool* mirror)
{
    int o = 0;
    bool m = false;
    if (nfac > 1 && face >= 0) {
        o = ((face + sprite_facing_bias() + 16) & 255) >> 5;    /* nearest of 8 */
        if (g_nofacefix) m = o > 4;
        else             m = (o >= 1 && o <= 3);
    }
    int r = (o <= 4) ? o : 8 - o;
    if (g_nofacefix) r = m ? 8 - o : o;
    if (r >= nfac) r = nfac - 1;
    *oct = o;
    *row = r;
    *mirror = m;
}

/* Multiplayer uniforms use the player's palette. Gold reuses its existing row;
   light blue, like the other colours, is built from the original 176..191 indices.
   Campaigns and unseated civilian houses retain their existing faction row. */
int sprite_livery(const SimObject& o, int* row)
{
    *row = sprite_house(o);
    const int c = livery_of_house(o.house);
    if (c < 0 || c >= LIVERY_COUNT) return -1;
    if (c == 0) { *row = SPRH_GDI; return -1; }
    if (c == 1) { *row = g_raModule ? SPRH_NOD : SPRH_GDI; return g_raModule ? -1 : c; }
    return c;
}

RtMeg  g_rmInfMeg, g_rmInfCfg;
RiBand g_rmInfBand;
bool   g_rmInfOpen = false, g_rmInfTried = false;

bool rm_inf_open(void)
{
    char dir[RM_PATH_MAX], data[RM_PATH_MAX], real[256], path[RM_PATH_MAX];
    if (g_rmInfOpen) return true;
    if (g_rmInfTried) return false;
    g_rmInfTried = true;
    if (!rm_find_install(dir, sizeof dir) || !rm_data_dir(dir, data, sizeof data)) {
        fprintf(stderr, "remaster: no Remastered Collection found; the infantry stay on "
                        "the 1995 sprites\n");
        return false;
    }
    if (!rm_find_entry(data, "CONFIG.MEG", real, sizeof real)) return false;
    rm_join(path, sizeof path, data, real);
    if (!rt_meg_open(&g_rmInfCfg, path)) return false;
    if (!ri_read_band(&g_rmInfCfg, &g_rmInfBand)) { rt_meg_close(&g_rmInfCfg); return false; }
    if (!rm_find_entry(data, "TEXTURES_TD_SRGB.MEG", real, sizeof real)) {
        rt_meg_close(&g_rmInfCfg); return false;
    }
    rm_join(path, sizeof path, data, real);
    if (!rt_meg_open(&g_rmInfMeg, path)) { rt_meg_close(&g_rmInfCfg); return false; }
    g_rmInfOpen = true;
    return true;
}

/* THE TYPE'S SCALE, measured once from its STAND action and used for every action of it.
   Deriving it per action matched each remastered union box to the DOS cell for the same
   action, and the two are built differently enough that the ratio wobbles -- on E1, STAND
   and FIRE agree at 4.76 and 4.69 but WALK comes out 3.72, so a walking man drew about a
   fifth larger than a standing one. The 1995 art has one texels-per-unit for every strip
   and lets the art carry the relative sizes; this does the same. */
RmInfRef rm_inf_ref(const std::string& ty, const RiZip* z, const DosInfType& dosT)
{
    std::map<std::string, RmInfRef>::iterator it = g_rmInfRef.find(ty);
    if (it != g_rmInfRef.end()) return it->second;
    {
        const short (*rows)[3] = di_do_rows(ty.c_str());
        char low[32];
        int dosfw = 0, box[4];
        RmInfRef r;
        r.tpu = 0.0f; r.ax = 0; r.ay = 0;
        snprintf(low, sizeof low, "%s", ty.c_str());
        for (char* q = low; *q; q++) *q = (char)tolower((unsigned char)*q);
        if (rows && dosT.strip[0][DA_STAND] >= 0
            && dosT.strip[0][DA_STAND] < (int)g_dosStrips.size())
            dosfw = g_dosStrips[dosT.strip[0][DA_STAND]].fw;
        /* ONE READ OF THE STAND BOX serves both answers, so the scale and the anchor can
           never disagree about which action they were measured from. */
        if (rows && dosfw > 0 && ri_action_box(z, low, rows[DA_STAND], box)) {
            r.tpu = (float)(box[2] - box[0]) * 24.0f / (float)dosfw / RI_SIZE;
            r.ax  = (box[0] + box[2]) / 2;
            r.ay  = box[3];
        }
        g_rmInfRef[ty] = r;
        return r;
    }
}

/* One (type, action, livery) -> an index into g_dosStrips, or RM_NOART. */
int rm_inf_strip(const std::string& ty, int anim, int lv, const DosInfType& dosT)
{
    char key[64];
    snprintf(key, sizeof key, "%s#%d", ty.c_str(), lv);
    std::map<std::string, DosInfType>::iterator it = g_rmInf.find(key);
    if (it == g_rmInf.end()) {
        DosInfType blank;
        for (int r = 0; r < 2; r++)
            for (int a = 0; a < DA_COUNT; a++) blank.strip[r][a] = RM_UNBUILT;
        it = g_rmInf.insert(std::make_pair(std::string(key), blank)).first;
    }
    int& slot = it->second.strip[0][anim];
    if (slot != RM_UNBUILT) return slot;
    slot = RM_NOART;                            /* one attempt, whatever happens */

    if (!rm_inf_open()) return RM_NOART;
    {
        const short (*rows)[3] = di_do_rows(ty.c_str());
        char zn[256], low[32];
        unsigned char* blob;
        unsigned int len = 0;
        RiZip z;
        RiSheet sh;
        int dosfw = 0;
        size_t i;
        if (!rows) { fprintf(stderr, "remaster-inf: no DO rows for %s\n", ty.c_str()); return RM_NOART; }
        /* The DOS strip for the same action sets the world size; without it there is
           nothing to match and the man would draw at the art's own scale. */
        if (dosT.strip[0][anim] >= 0 && dosT.strip[0][anim] < (int)g_dosStrips.size())
            dosfw = g_dosStrips[dosT.strip[0][anim]].fw;
        if (dosfw <= 0) { fprintf(stderr, "remaster-inf: %s slot %d has no DOS strip to scale from\n", ty.c_str(), anim); return RM_NOART; }

        snprintf(low, sizeof low, "%s", ty.c_str());
        for (char* q = low; *q; q++) *q = (char)tolower((unsigned char)*q);
        snprintf(zn, sizeof zn,
                 "DATA\\ART\\TEXTURES\\SRGB\\TIBERIAN_DAWN\\UNITS\\%s.ZIP", ty.c_str());
        blob = rt_meg_read(&g_rmInfMeg, rt_meg_find(&g_rmInfMeg, zn), &len);
        if (!blob) { fprintf(stderr, "remaster-inf: %s not in the archive\n", zn); return RM_NOART; }
        if (!ri_zip_open(&z, blob, len)) { fprintf(stderr, "remaster-inf: %s is not a readable zip\n", zn); free(blob); return RM_NOART; }
        {
            const RmInfRef ref = rm_inf_ref(ty, &z, dosT);
            if (ref.tpu <= 0.0f) { ri_zip_close(&z); free(blob); return RM_NOART; }
            if (!ri_build_strip(&z, low, rows[anim], dosfw, &g_rmInfBand,
                                LIVERY_BAND[lv < 0 || lv >= LIVERY_COUNT ? 0 : lv],
                                ref.tpu, ref.ax, ref.ay, &sh)) {
            fprintf(stderr, "remaster-inf: %s slot %d built nothing (row %d,%d,%d)\n",
                    ty.c_str(), anim, rows[anim][0], rows[anim][1], rows[anim][2]);
            ri_zip_close(&z); free(blob); return RM_NOART;
            }
        }
        ri_zip_close(&z); free(blob);

        {
            DosStrip st;
            memset(&st, 0, sizeof st);
            snprintf(st.name, sizeof st.name, "%s", ty.c_str());
            st.frames = sh.frames; st.facings = sh.facings; st.stages = sh.stages;
            st.src_stages = sh.stages;      /* nothing is subsampled at desktop sizes */
            st.fw = sh.fw; st.fh = sh.fh; st.cols = sh.cols;
            st.texw = sh.texw; st.texh = sh.texh;
            st.tpu = sh.tpu; st.ox = sh.ox; st.drop = sh.drop;
            /* THE ONE LINE THAT SAYS WHERE THIS STRIP THINKS THE GROUND IS. Printed once
               per strip built, which is once per (type, action, seat) in a whole run, so
               it costs nothing and G202 can read the derivation off a real install
               instead of trusting it. */
            fprintf(stderr, "RMINF|strip|%s|%s|fw=%d|fh=%d|tpu=%.3f|ox=%.0f|drop=%.0f\n",
                    ty.c_str(), anim >= 0 && anim < DI_SLOT_COUNT ? DI_SLOT_NAME[anim] : "?",
                    st.fw, st.fh, st.tpu, st.ox, st.drop);
            glGenTextures(1, &st.gl);
            glBindTexture(GL_TEXTURE_2D, st.gl);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
            fx_filter_note(st.gl, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, st.texw, st.texh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, sh.rgba);
            glBindTexture(GL_TEXTURE_2D, 0);
            ri_sheet_free(&sh);
            g_dosStrips.push_back(st);
            slot = (int)g_dosStrips.size() - 1;
            i = 0; (void)i;
        }
    }
    return slot;
}

/* Infantry from the 1995 MS-DOS art (dosinfantry.pack). Same billboard, same walk
   phase state and same house pick as the N64 path below; what changes is the frame
   math, which is InfantryClass::Draw_It's own (infantry.cpp:574):
     frame = facenum * stages + stage,  facenum = HumanShape[Facing32[dir]]
   All 8 facings are stored (counter-clockwise from N), so there is NO mirroring --
   sprite_pick_facing and its west-half fold do not apply here. Deaths pick their
   strip from the engine's own death Do (o.doing) and step on o.dostage.
   Scale: DOS art is 24 px per cell and the terrain atlas was measured at exactly
   24 texels per cell, so fw/fh over sprite_texels_per_unit() puts the art at
   native world scale (an E1 stands ~11 px = 0.46 cells, vs the N64 strip's 12). */
/* ONE SPRITE'S SHADOW CASTER, emitted in place of its camera-facing card while the sun
   re-draws the world. the project owner, 20 Aug: "In Enhanced Visual mode, Sprites don't cast any
   shadow (Infantry), but all other objects do." They did not, because fx_draw_shadow_casters
   re-runs the MESH passes and infantry are billboards, in neither.

   FOUR THINGS DECIDE THE GEOMETRY, and each is here because the obvious version is wrong:

   (a) THE CARD FACES THE SUN, NOT THE CAMERA. A ground shadow is the caster projected
       along the light, and a purely horizontal displacement survives that projection
       unchanged -- so a camera-facing card's ground parallelogram COLLAPSES TO A LINE
       whenever its width axis lies along the sun's bearing, and is skewed at every other
       azimuth. The right axis is perpendicular to the sun's horizontal bearing:
       right = normalize(cross(up, sunDir)) = normalize((S.z, 0, -S.x)), which degenerates
       only with the sun exactly overhead.

   (b) HANDEDNESS. The sign of that axis is flipped to agree with the camera's own right
       vector, or the shadow is mirrored east-west against the man the player sees. Two or
       three texels on a 17x12 sprite, and precisely the class of silent mirror bug this
       file has been bitten by before.

   (c) HEIGHT IS THE MAN'S OWN, NOT THE CARD'S LEAN. This used to be hgt * g_bbUp[1], on
       the reasoning that the drawn card leans toward the camera and only reaches that far
       above the ground. That is true of the CARD and false of the MAN: the lean is a
       billboard artifact of facing the camera, and the art is a man standing upright. A
       shadow that shortens because the camera moved is a shadow that is wrong, and since
       g_bbUp[1] is the cosine of a pitch that is itself a function of zoom distance, that
       one factor was the ENTIRE camera-distance dependence of an infantry shadow. It is
       why they all but vanished at full zoom out, which is where the factor is smallest.

       The scale dial multiplies from there, about the man's ground line so his boots stay
       on it: see spr_shadow_scale, and the note there about the chain's fixed world costs
       being sized against a cliff rather than a rifleman.

   (d) SELF-SHADOW, the part most likely to be got wrong. The lighting pass reads the scene
       depth buffer, where the man's pixels sit on the LEANING card -- displaced away from
       this upright one -- so untreated every rifleman stands in his own shadow and goes
       blue-grey. Pushing a caster vertex ALONG the light changes only its sun-space depth
       and never its sun-space x or y, so the ground silhouette is bit-identical: the push
       is free. The bottom pair clears the card's half-width and the top pair also clears
       its lean, because one uniform push big enough for the lean would lift the contact
       shadow off his boots. */
/* (e) THE BASE POINT IS HANDED IN, not derived. The caster stands in for the card that
       WOULD have been drawn, so it has to start where that card starts -- and a
       Remastered strip's card is offset from the man's own position by the strip's ox,
       and raised along its plane when its cell stops short of his ground line
       (dosinf_mod.h). Deriving the base here would put the shadow where the man is not.
       The height is the STANDING part of the card only: a strip whose cell carries rows
       below the ground line has those rows folded flat onto the terrain by the draw, and
       a thing lying on the ground casts nothing worth drawing. v1 is likewise the crease
       row, not the cell's bottom. The pack's own strips and the cartridge billboards
       pass exactly what this used to compute. */
void fx_emit_sprite_shadow(const SimObject& o, GLuint tex,
                                  float ua, float ub, float v0, float v1,
                                  float wid, float hgt,
                                  float bx, float by, float bz)
{
    const float* S = g_fxSunDir;
    float rx = S[2], rz = -S[0];
    float rl = sqrtf(rx * rx + rz * rz);
    if (rl < 1e-4f) { rx = 1.0f; rz = 0.0f; rl = 1.0f; }
    rx /= rl; rz /= rl;
    if (rx * g_bbRight[0] + rz * g_bbRight[2] < 0.0f) { rx = -rx; rz = -rz; }
    {
        const float sc = (g_fx.spr_shadow_scale > 0.1f) ? g_fx.spr_shadow_scale : 1.0f;
        wid *= sc;
        hgt *= sc;
    }
    rx *= wid * 0.5f; rz *= wid * 0.5f;

    const float h  = hgt;
    (void)o;

    const float side = 0.5f * wid * fabsf(g_bbRight[0] * S[0] + g_bbRight[2] * S[2]);
    float lean = hgt * (g_bbUp[0] * S[0] + g_bbUp[2] * S[2]);
    if (lean < 0.0f) lean = 0.0f;
    /* THE BASE PUSH IS ZERO, and that is the fix to (d) above rather than an exception to
       it. Pushing along the light does leave the ground silhouette
       bit-identical, exactly as that note says -- but it also puts the caster that much
       DEEPER in the shadow map, so a receiver has to be dB + bias deeper still before the
       compare fires. On flat ground that is a dead zone measured outward from the man's
       BOOTS, and inside it there is no shadow at all: the contact shadow, the part that
       makes a shadow read as belonging to him, was the part being paid to the
       self-shadow. Measured on SCG01EC, the four-man GDI squad at cell 56,55 with a hard
       black shadow and the minimum bias, darkened pixels in a 180x150 window against a
       shadow_on 0 baseline: el 52  268 -> 604, el 33  619 -> 1165, el 14  1613 -> 2054.
       dT keeps its push: the top of the card also has to clear the LEAN, which costs
       nothing visible because it moves the far end of the shadow, not the contact end.
       If the man goes blue-grey standing in his own shadow, the answer is to exclude the
       caster's own footprint rather than to reinstate this displacement. */
    const float dB = 0.0f, dT = side + lean + 0.02f;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);   /* MODULATE: the cutout needs vertex alpha 1 */
    glBegin(GL_QUADS);
    glTexCoord2f(ua, v1); glVertex3f(bx - rx + S[0]*dB, by     + S[1]*dB, bz - rz + S[2]*dB);
    glTexCoord2f(ub, v1); glVertex3f(bx + rx + S[0]*dB, by     + S[1]*dB, bz + rz + S[2]*dB);
    glTexCoord2f(ub, v0); glVertex3f(bx + rx + S[0]*dT, by + h + S[1]*dT, bz + rz + S[2]*dT);
    glTexCoord2f(ua, v0); glVertex3f(bx - rx + S[0]*dT, by + h + S[1]*dT, bz - rz + S[2]*dT);
    glEnd();
}

void rollfall_billboard_begin(const SimObject& o, float x, float y, float z)
{
    const float heading = (float)o.face * (float)M_PI / 128.0f;
    const float screen_x = sinf(heading) * g_bbRight[0] - cosf(heading) * g_bbRight[2];
    const float degrees = rollfall_angle(o.roll) * (180.0f / (float)M_PI);
    glPushMatrix();
    glTranslatef(x, y + 0.18f, z);
    glRotatef(screen_x >= 0 ? -degrees : degrees,
              g_bbRight[1] * g_bbUp[2] - g_bbRight[2] * g_bbUp[1],
              g_bbRight[2] * g_bbUp[0] - g_bbRight[0] * g_bbUp[2],
              g_bbRight[0] * g_bbUp[1] - g_bbRight[1] * g_bbUp[0]);
    glTranslatef(-x, -y - 0.18f, -z);
}
