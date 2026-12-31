/* eyes_shadow.cpp -- shadows and lights.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void fx_draw_mesh_bake(void)
{
    GlsAuxScope aux;   /* repeated uniform sets and array switches skipped (gl_state_cache.h) */
    MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_AUX_ARRAY_SCOPE"));
    g_meshBakePass = 1;
    glDisable(GL_TEXTURE_2D);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    const bool unified=fx_unified_lighting();const GLuint program=unified?light_bake_program():0;
    for(int pi=0;pi<(program?2:1);pi++) {
        const int pass=pi?MODE_CUTOUT:MODE_OPAQUE;g_meshBakeCutout=pi!=0;
        if(program){fx_glUseProgram(program);fx_set1i(program,"uTex",0);fx_set1i(program,"uCut",pi);}
        for (size_t i=0;i<g_objects.size();i++) {
            const SimObject& o=g_objects[i];if(!visible(o)||object_model3d(o)>=0||dosmake_strip_for(o)>=0)continue;
            /* RED ALERT'S VEHICLES AND BUILDINGS have no cartridge mesh to be reached through
               (world_mesh_for answers -1 for every one of them): they are drawn by their
               remastered models directly, as the colour pass and the sun's map draw them.
               Missing here, none of their pixels was a lit body to the light pass, so no
               material, no reflection and no lamp glint ever reached one. Only those two:
               its trees, props and creatures keep the light they had. */
            if(g_raModule){
                if(evhc_kind(o.kind))evhc_draw_object(o,pass);
                else if(o.kind==K_BUILDING)ebld_draw_object(-1,o,pass);
                continue;
            }
            const int mi=world_mesh_for(o);if(mi>=0)draw_object_mesh(mi,o,pass);
            else if(g_clumpTrees&&o.kind==K_TERRAIN) {
                if(clump_draw_whole(o,pass))continue;
                const ClumpDef* cd=clump_def(o.type);
                for(int k=0;cd&&k<clump_def_count(cd);k++){const SimObject part=clump_part_n(o,cd,k);if(clump_cell_drawn(part.cx,part.cy))eterr_tree_draw(part,pass);}
            }
        }
        ebld_draw(pass,false);evhc_draw_wrecks(pass,false);draw_walls(pi?WALLPASS_CUTOUT:WALLPASS_OPAQUE);
        if(!pi){draw_fields(MODE_OPAQUE);eterr_draw_aux(MODE_OPAQUE,1);ra3d_interior_draw(MODE_OPAQUE,1);}
    }
    g_meshBakeCutout=false;g_meshBakePass=0;fx_glUseProgram(0);
    if(unified){m3_draw_object_normals(true);foliage3d_draw(FOL_LIGHT_SPLIT,0,0,0,0,0);}
}

void ground_key_now(GroundKey* k, unsigned shade, int relief, float us, float vs)
{
    memset(k, 0, sizeof *k);          /* padding included, so the whole key compares */
    k->gen = g_groundGen; k->pad = g_padEpoch; k->shade = shade;
    k->surface = terrain_surface_on() && g_terrainSurface.ready ? g_terrainSurface.epoch : 0;
    k->cells = (unsigned)g_pack.cell.size();
    k->gridW = g_gridW; k->gridH = g_gridH;
    k->mapX = g_mapX; k->mapY = g_mapY; k->mapW = g_mapW; k->mapH = g_mapH;
    k->margin = g_terrainMargin; k->clip = g_clip_to_map ? 1 : 0; k->relief = relief;
    k->base = g_terrainBase; k->us = us; k->vs = vs;
}

/* Two blocks back to back in one store. The size is read back, the way grass_store_made
   does, because a driver short of memory may make an empty store and say nothing; that
   key then takes the per-frame path instead, and says so once. Unbound before returning:
   a bound ARRAY_BUFFER turns every later client pointer into an offset. */
void ground_vbo_upload(GroundVbo& b, const GroundKey& k, GLsizei verts,
                              const void* a, size_t aBytes, const void* c, size_t cBytes)
{
    const size_t want = aBytes + cBytes;
    /* A BUILDING CHANGES A FEW CELLS OF THESE ARRAYS, and every pad change used to hand
       the driver a new store for all of them, about 2 MB on Red Alert's maps, which it
       could have to wait for while the old one was still being read. When the layout is
       the one the store already holds, only the span of bytes that differs is sent over
       it, so the store ends up holding exactly what a new one would. */
    static const bool diffOn = mesh_perf_switch("OPENCNC3D_GROUND_VBO_DIFF");
    if (diffOn && b.state == 1 && b.vbo && want && b.held.size() == want && b.split == aBytes) {
        const unsigned char* parts[2] = { (const unsigned char*)a, (const unsigned char*)c };
        const size_t bytes[2] = { aBytes, cBytes }, at[2] = { 0, aBytes };
        size_t lo = want, hi = 0;
        for (int p = 0; p < 2; p++) {
            if (!bytes[p]) continue;
            const unsigned char* was = &b.held[at[p]];
            size_t i = 0;
            while (i < bytes[p] && was[i] == parts[p][i]) i++;
            if (i == bytes[p]) continue;
            size_t j = bytes[p];
            while (j > i && was[j - 1] == parts[p][j - 1]) j--;
            memcpy(&b.held[at[p] + i], parts[p] + i, j - i);
            if (at[p] + i < lo) lo = at[p] + i;
            if (at[p] + j > hi) hi = at[p] + j;
        }
        if (lo < hi) {
            gr_glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
            gr_glBufferSubData(GL_ARRAY_BUFFER, (FxGLsizeiptr)lo, (FxGLsizeiptr)(hi - lo), &b.held[lo]);
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        b.key = k;
        b.verts = verts;
        if (ground_patch_verify()) {
            std::vector<unsigned char> gpu(want);
            const bool read = ground_read_buffer(GL_ARRAY_BUFFER, b.vbo, want, gpu.data());
            fprintf(stderr, "GROUNDPATCH|verify|ground store|%s|sent=%zu of %zu\n",
                    !read ? "unread" : gpu == b.held ? "ok" : "MISMATCH", hi > lo ? hi - lo : 0, want);
        }
        return;
    }
    b.key = k;
    b.verts = verts;
    b.state = 1;
    b.held.clear();
    b.split = 0;
    if (want == 0) return;
    if (!b.vbo) gr_glGenBuffers(1, &b.vbo);
    gr_glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)want, NULL, GL_STATIC_DRAW);
    if (aBytes) gr_glBufferSubData(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)aBytes, a);
    if (cBytes) gr_glBufferSubData(GL_ARRAY_BUFFER, (FxGLsizeiptr)aBytes, (FxGLsizeiptr)cBytes, c);
    GLint got = -1;
    gr_glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &got);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (got < 0 || (size_t)got != want) {
        b.state = 2;
        fprintf(stderr, "GROUND|refused|the driver made %ld B of a %lu B ground store; "
                        "that pass draws from client memory until the ground changes\n",
                (long)got, (unsigned long)want);
    } else if (diffOn) {
        b.held.resize(want);
        if (aBytes) memcpy(&b.held[0], a, aBytes);
        if (cBytes) memcpy(&b.held[aBytes], c, cBytes);
        b.split = aBytes;
    }
}

void ground_static_free(void)
{
    if (g_grassBufReady) {
        if (g_groundDepthVbo.vbo) gr_glDeleteBuffers(1, &g_groundDepthVbo.vbo);
        if (g_groundNrmVbo.vbo) gr_glDeleteBuffers(1, &g_groundNrmVbo.vbo);
    }
    g_groundDepthVbo.vbo = g_groundNrmVbo.vbo = 0;
    g_groundDepthVbo.state = g_groundNrmVbo.state = 0;
}

void ground_normals_arrays(int cw, int relief, std::vector<GroundNrmVert>& V,
                                  std::vector<int>& xy)
{
    V.clear(); xy.clear();
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (!cell_shown(c.x, c.y)) continue;
        if ((relief && cliff_relief_slot_for(c) >= 0) || terrain_surface_has_cell(c.x,c.y)) continue;
        const float x = (float)c.x, z = (float)c.y;
        const float y00 = terrain_cell_corner_y(c.x,c.y,c.x, c.y);
        const float y10 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y);
        const float y11 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y + 1);
        const float y01 = terrain_cell_corner_y(c.x,c.y,c.x, c.y + 1);
        const unsigned char* n00 = terrain_cell_normal(c.x,c.y,c.x,c.y);
        const unsigned char* n10 = terrain_cell_normal(c.x,c.y,c.x+1,c.y);
        const unsigned char* n11 = terrain_cell_normal(c.x,c.y,c.x+1,c.y+1);
        const unsigned char* n01 = terrain_cell_normal(c.x,c.y,c.x,c.y+1);
        /* NW, SW, NE then NE, SW, SE: the console's own diagonal, as draw_terrain. */
        const float P[6][3] = { { x, y00, z }, { x, y01, z + 1.0f }, { x + 1.0f, y10, z },
                                { x + 1.0f, y10, z }, { x, y01, z + 1.0f },
                                { x + 1.0f, y11, z + 1.0f } };
        const unsigned char* N[6] = { n00, n01, n10, n10, n01, n11 };
        for (int v = 0; v < 6; v++) {
            GroundNrmVert g;
            g.p[0] = P[v][0]; g.p[1] = P[v][1]; g.p[2] = P[v][2];
            for (int q = 0; q < 3; q++) g.c[q] = (float)N[v][q] * (1.0f / 255.0f);
            V.push_back(g);
        }
        xy.push_back(c.x); xy.push_back(c.y);
    }
}

bool ground_normals_static(int cw)
{
    if (g_editOn || !grass_buf_load()) return false;
    const int relief = cliff_relief_on() ? 1 : 0;
    GroundKey k;
    ground_key_now(&k, g_shadeGen, relief, 0.0f, 0.0f);
    static std::vector<int> xy;     /* each buffered cell's grid position, in buffer order */
    if (!ground_vbo_current(g_groundNrmVbo, k)) {
        std::vector<GroundNrmVert> V;
        ground_normals_arrays(cw, relief, V, xy);
        ground_vbo_upload(g_groundNrmVbo, k, (GLsizei)V.size(),
                          V.empty() ? 0 : &V[0], V.size() * sizeof(GroundNrmVert), 0, 0);
    }
    if (g_groundNrmVbo.state != 1) return false;
    const int n = g_groundNrmVbo.verts / 6;
    if (n == 0) return true;
    const GLboolean hadVertexArr = glIsEnabled(GL_VERTEX_ARRAY);
    const GLboolean hadColorArr  = glIsEnabled(GL_COLOR_ARRAY);
    gr_glBindBuffer(GL_ARRAY_BUFFER, g_groundNrmVbo.vbo);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    const GLsizei st = (GLsizei)sizeof(GroundNrmVert);
    glVertexPointer(3, GL_FLOAT, st, (const void*)offsetof(GroundNrmVert, p));
    glColorPointer(3, GL_FLOAT, st, (const void*)offsetof(GroundNrmVert, c));
    int first = -1, last = -1;
    for (int i = 0; i < n; i++) {
        if (cell_in_view(xy[i * 2], xy[i * 2 + 1])) {
            if (first < 0) first = i;
            last = i;
            continue;
        }
        if (first >= 0) glDrawArrays(GL_TRIANGLES, first * 6, (i - first) * 6);
        first = -1;
    }
    if (first >= 0) glDrawArrays(GL_TRIANGLES, first * 6, (n - first) * 6);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (!hadColorArr) glDisableClientState(GL_COLOR_ARRAY);
    if (!hadVertexArr) glDisableClientState(GL_VERTEX_ARRAY);
    /* A draw with the colour array on leaves the current colour undefined; immediate mode
       left it at the last vertex sent, the SE corner of the last cell drawn. Put that back. */
    if (last >= 0) {
        const int lx = xy[last * 2], ly = xy[last * 2 + 1];
        glColor3ubv(g_normGrid[(ly + 1) * cw + lx + 1]);
    }
    return true;
}

void fx_draw_terrain_normals(void)
{
    GlsAuxScope aux;   /* repeated uniform sets and array switches skipped (gl_state_cache.h) */
    // Closed cliff sides above the water need their own physical normals too.
    water_bed_draw(true);
    /* RED ALERT: its own flat ground's normal (ra3d_terrain.h) and then what stands on it,
       as below; nothing of the placeholder pack's ground */
    if (g_raModule) {
        ra3d_ground_normals();
        water_plane_draw_normals();
        m3_draw_object_normals();
        str_draw_class();
        ra3d_tree_card_classes();
        ebld_draw_normals();
        ant3d_normals();
        evhc_draw_normals();           /* its units and aircraft drawn by their models */
        eterr_draw_normals();
        ra3d_ore_draw_normals();       /* its ore's and gems' pieces (ra3d_ore_mod.h) */
        return;
    }
    const PackTex& atlas = g_pack.tex[terrain_atlas_index()];
    const float us = (float)atlas.uw / (float)atlas.w;
    const float vs = (float)atlas.uh / (float)atlas.h;
    if (g_pack.corner.empty()) {
        draw_cliff_relief(true, false, us, vs);
        m3_draw_object_normals();
        str_draw_class();              /* every structure's class, for the STRUCTURES group */
        ebld_draw_normals();           /* the remastered buildings' own (ebld_mod.h) */
        evhc_draw_normals();           /* the remastered vehicles' and wrecks' (evhc_mod.h) */
        eterr_draw_normals();          /* and the remastered cell decorations' */
        return;
    }
    if (!g_shadeReady) terrain_shade_build();
    const int cw = g_gridW + 1;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    if (!ground_normals_static(cw)) {
        /* the editor, or a driver without buffers: the same cells, immediate */
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& c = g_pack.cell[i];
            if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
            if (cliff_relief_slot(c) >= 0 || terrain_surface_has_cell(c.x,c.y)) continue;
            const float x = (float)c.x, z = (float)c.y;
            const float y00 = terrain_cell_corner_y(c.x,c.y,c.x, c.y);
            const float y10 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y);
            const float y11 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y + 1);
            const float y01 = terrain_cell_corner_y(c.x,c.y,c.x, c.y + 1);
            const unsigned char* n00 = terrain_cell_normal(c.x,c.y,c.x,c.y);
            const unsigned char* n10 = terrain_cell_normal(c.x,c.y,c.x+1,c.y);
            const unsigned char* n11 = terrain_cell_normal(c.x,c.y,c.x+1,c.y+1);
            const unsigned char* n01 = terrain_cell_normal(c.x,c.y,c.x,c.y+1);
            /* NW, SW, NE then NE, SW, SE: the console's own diagonal, as draw_terrain. */
            glColor3ubv(n00); glVertex3f(x,        y00, z);
            glColor3ubv(n01); glVertex3f(x,        y01, z + 1.0f);
            glColor3ubv(n10); glVertex3f(x + 1.0f, y10, z);
            glColor3ubv(n10); glVertex3f(x + 1.0f, y10, z);
            glColor3ubv(n01); glVertex3f(x,        y01, z + 1.0f);
            glColor3ubv(n11); glVertex3f(x + 1.0f, y11, z + 1.0f);
        }
        glEnd();
    }
    draw_cliff_relief(true, false, 1, 1);
    terrain_surface_draw(1,0);
    foundation_steps_draw(1);
    water_plane_draw_normals();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    /* AND THE TREES, into the same buffer with the foliage state in their alpha. */
    /* AND THE SCATTERED BUSHES AND CLUMPS, the same way (foliage3d_mod.h). */
    foliage3d_draw(FOL_NRM, 0, 0.0f, 0.0f, 0.0f, 0.0f);
    /* AND THE AUTHORED HULLS, with theirs. */
    m3_draw_object_normals();
    /* AND EVERY STRUCTURE'S CLASS, while the F5 panel's STRUCTURES group is in use, so
       the cartridge's buildings and walls can be told apart; the remasters then draw
       theirs over it */
    str_draw_class();
    /* AND THE REMASTERED BUILDINGS AND WALLS, with theirs and a class of their own
       (ebld_mod.h), self-lit surfaces marked */
    ebld_draw_normals();
    /* AND THE REMASTERED VEHICLES, AIRCRAFT AND THEIR WRECKS, with theirs and an authored
       hull's class (evhc_mod.h) */
    evhc_draw_normals();
    /* AND THE REMASTERED CRATES, FIELD OVERLAYS AND WRECK (ebld_terr.h) */
    eterr_draw_normals();
    /* AND THE OBELISK'S BEAM, last: the self-lit class over whatever its core crosses
       (laser_mod.h), so the light pass leaves the beam as bright as it was drawn. */
    laser_draw_normals();
}

/* THE GROUND AS A CASTER, STEEP CELLS ONLY: a cell whose corners rise less than
   `minRise` (in cells) cannot shadow its neighbour by anything a shadow texel can
   resolve, and a flat cell in the map is exactly the geometry that fights its own
   depth. Colour is masked in this pass, so nothing but the two triangles matters. */
void draw_terrain_casters(float minRise)
{
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (!cell_shown(c.x, c.y)) continue;
        const float x = (float)c.x, z = (float)c.y;
        const float y00 = terrain_cell_corner_y(c.x,c.y,c.x, c.y);
        const float y10 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y);
        const float y11 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y + 1);
        const float y01 = terrain_cell_corner_y(c.x,c.y,c.x, c.y + 1);
        float lo = y00, hi = y00;
        if (y10 < lo) lo = y10; if (y10 > hi) hi = y10;
        if (y11 < lo) lo = y11; if (y11 > hi) hi = y11;
        if (y01 < lo) lo = y01; if (y01 > hi) hi = y01;
        if (hi - lo < minRise) continue;
        glVertex3f(x,        y00, z);
        glVertex3f(x,        y01, z + 1.0f);
        glVertex3f(x + 1.0f, y10, z);
        glVertex3f(x + 1.0f, y10, z);
        glVertex3f(x,        y01, z + 1.0f);
        glVertex3f(x + 1.0f, y11, z + 1.0f);
    }
    glEnd();
    /* Rock relief is genuine geometry in the light's depth pass too, on the lattice path;
       the parallax path has no shape to cast and draws nothing here. */
    g_reliefCasterPass = true;
    draw_cliff_relief(true, false, 1, 1);
    g_reliefCasterPass = false;
    glEnable(GL_TEXTURE_2D);
}

/* THE WHOLE GROUND AS THE SUN SEES IT: depth, and nothing else. The sun map masks colour,
   so of everything draw_terrain computes per corner -- the shade, the shroud, the tint --
   none reaches it; what does is the triangles and the atlas alpha the water holes are cut
   on. This draws exactly that: every cell draw_terrain would draw, relief cells included
   (the parallax path writes no depth of its own, only the flat triangles', and discards
   the same water-hole texels), the same two triangles on the console's own diagonal, the
   same atlas and the same alpha cut, in one call.
   MEASURED: the full draw_terrain here, whole map, parallax relief and all, was the
   largest single cost of a played frame, and the reflection runs this pass again.
   It differs from draw_terrain in one place only: a relief cell's water-hole cut is taken
   at the plain texture coordinate rather than the parallax-shifted one, which moves the
   cut by the parallax offset on the few relief tiles that have holes. */
void terrain_depth_arrays(float us, float vs, std::vector<float>& pos, std::vector<float>& uv)
{
    pos.clear(); uv.clear();
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y) || terrain_surface_has_cell(c.x,c.y)) continue;
        const float x = (float)c.x, z = (float)c.y;
        const float y00 = terrain_cell_corner_y(c.x,c.y,c.x, c.y);
        const float y10 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y);
        const float y11 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y + 1);
        const float y01 = terrain_cell_corner_y(c.x,c.y,c.x, c.y + 1);
        const float u0 = c.u0 * us, u1 = c.u1 * us, v0 = c.v0 * vs, v1 = c.v1 * vs;
        /* NW, SW, NE then NE, SW, SE, as draw_terrain */
        const float P[18] = { x, y00, z,  x, y01, z + 1.0f,  x + 1.0f, y10, z,
                              x + 1.0f, y10, z,  x, y01, z + 1.0f,  x + 1.0f, y11, z + 1.0f };
        const float T[12] = { u0, v0,  u0, v1,  u1, v0,  u1, v0,  u0, v1,  u1, v1 };
        pos.insert(pos.end(), P, P + 18);
        uv.insert(uv.end(), T, T + 12);
    }
}

void draw_terrain_depth(bool submit)
{
    if (fx_texset_get() == FX_TEX_REMASTER) terrain_remaster_ensure();
    const PackTex& at = g_pack.tex[terrain_atlas_index()];
    const float us = (float)at.uw / (float)at.w;
    const float vs = (float)at.uh / (float)at.h;
    static std::vector<float> pos, uv;
    bool filled = false;
    /* FROM THE STATIC BUFFER when it can hold the answer: outside the editor, and with the
       view cull standing down, which is how the sun pass calls this (fx_draw_shadow_casters),
       because the buffer holds every shown cell and a culled call would want fewer. The
       texture and the alpha cut below stay per frame: the soft coast swaps both. */
    bool gpu = false;
    if (!g_editOn && (!g_cullOn || !g_cullValid || !g_clip_to_map) && grass_buf_load()) {
        GroundKey k;
        ground_key_now(&k, 0, 0, us, vs);
        if (!ground_vbo_current(g_groundDepthVbo, k)) {
            terrain_depth_arrays(us, vs, pos, uv);
            filled = true;
            ground_vbo_upload(g_groundDepthVbo, k, (GLsizei)(pos.size() / 3),
                              pos.empty() ? 0 : &pos[0], pos.size() * sizeof(float),
                              uv.empty() ? 0 : &uv[0], uv.size() * sizeof(float));
        }
        gpu = g_groundDepthVbo.state == 1;
    }
    if (!gpu && !filled) terrain_depth_arrays(us, vs, pos, uv);
    const GLsizei nv = gpu ? g_groundDepthVbo.verts : (GLsizei)(pos.size() / 3);
    if (nv == 0) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, water_terrain_gl(at.gl));
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, water_terrain_soft() ? 0.02f : 0.5f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    GLboolean hadVertexArr = glIsEnabled(GL_VERTEX_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
    GLboolean hadTexArr = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    if (gpu) {
        /* positions first, then the texture coordinates, as uploaded */
        gr_glBindBuffer(GL_ARRAY_BUFFER, g_groundDepthVbo.vbo);
        glVertexPointer(3, GL_FLOAT, 0, (const void*)0);
        glTexCoordPointer(2, GL_FLOAT, 0, (const void*)((size_t)nv * 3 * sizeof(float)));
    } else {
        glVertexPointer(3, GL_FLOAT, 0, &pos[0]);
        glTexCoordPointer(2, GL_FLOAT, 0, &uv[0]);
    }
    if(submit) glDrawArrays(GL_TRIANGLES, 0, nv);
    if (gpu) gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (!hadTexArr) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    if (!hadVertexArr) glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_ALPHA_TEST);
}

bool  g_castCullOn = false;
float g_castX0 = 0.0f, g_castX1 = 0.0f, g_castZ0 = 0.0f, g_castZ1 = 0.0f;

void caster_cull_bounds(void)
{
    float reachXZ = 0.0f, reachY = 0.0f;
    tree3d_reach(&reachXZ, &reachY);
    const float ylo = g_terrainHBot - 0.02f;
    const float yhi = g_terrainHTop + reachY;
    g_castCullOn = false;
    if (!g_clip_to_map) return;

    if (g_fxCasterPass == FXCAST_REFLECT) {
        /* the mirror of the slab that stands above the sea, seen by the real camera */
        const float p = g_fxCasterPlaneY;
        g_castCullOn = view_plane_box(g_fbW, g_fbH, 2.0f * p - yhi, p + 0.02f,
                                      &g_castX0, &g_castX1, &g_castZ0, &g_castZ1);
        g_castBoxReflOn = g_castCullOn ? 1 : 0;
        g_castBoxRefl[0] = g_castX0; g_castBoxRefl[1] = g_castX1;
        g_castBoxRefl[2] = g_castZ0; g_castBoxRefl[3] = g_castZ1;
        return;
    }

    /* THE SUN BOX, clipped to the slab. Corner c(i) takes its s sign from bit 0, its u
       sign from bit 1 and near/far from bit 2, so two corners share an edge exactly when
       their indices differ in one bit -- which is the twelve edges, written once. */
    const float R = g_fxSunR;
    float cx[8], cy[8], cz[8];
    for (int i = 0; i < 8; i++) {
        const float a = (i & 1) ? R : -R;
        const float b = (i & 2) ? R : -R;
        const float c = (i & 4) ? g_fxSunFar : g_fxSunNear;
        cx[i] = g_fxSunEye[0] + g_fxSunS[0]*a + g_fxSunU[0]*b + g_fxSunDir[0]*c;
        cy[i] = g_fxSunEye[1] + g_fxSunS[1]*a + g_fxSunU[1]*b + g_fxSunDir[1]*c;
        cz[i] = g_fxSunEye[2] + g_fxSunS[2]*a + g_fxSunU[2]*b + g_fxSunDir[2]*c;
    }
    float bx0 = 1e30f, bx1 = -1e30f, bz0 = 1e30f, bz1 = -1e30f;
    int hits = 0;
    for (int i = 0; i < 8; i++) {
        if (cy[i] < ylo || cy[i] > yhi) continue;
        if (cx[i] < bx0) bx0 = cx[i];
        if (cx[i] > bx1) bx1 = cx[i];
        if (cz[i] < bz0) bz0 = cz[i];
        if (cz[i] > bz1) bz1 = cz[i];
        hits++;
    }
    for (int i = 0; i < 8; i++)
        for (int bit = 1; bit <= 4; bit <<= 1) {
            const int j = i ^ bit;
            if (j < i) continue;                  /* each edge once */
            for (int k = 0; k < 2; k++) {
                const float h = k ? yhi : ylo;
                const float d = cy[j] - cy[i];
                if (d == 0.0f) continue;
                const float t = (h - cy[i]) / d;
                if (t < 0.0f || t > 1.0f) continue;
                const float px = cx[i] + t * (cx[j] - cx[i]);
                const float pz = cz[i] + t * (cz[j] - cz[i]);
                if (px < bx0) bx0 = px;
                if (px > bx1) bx1 = px;
                if (pz < bz0) bz0 = pz;
                if (pz > bz1) bz1 = pz;
                hits++;
            }
        }
    /* No intersection at all means the sun box misses the world entirely, which is a
       camera this pass cannot have been fitted to. Say nothing rather than cull
       everything: a wrong empty box is a frame with no shadows in it. */
    if (hits == 0) return;
    g_castX0 = bx0; g_castX1 = bx1; g_castZ0 = bz0; g_castZ1 = bz1;
    g_castCullOn = true;
    g_castBoxSunOn = 1;
    g_castBoxSun[0] = bx0; g_castBoxSun[1] = bx1;
    g_castBoxSun[2] = bz0; g_castBoxSun[3] = bz1;
}

unsigned long g_terrainShadowHits=0,g_terrainShadowMisses=0;

bool terrain_shadow_cached() {
    GroundKey ground;ground_key_now(&ground,0,0,0,0);
    const PackTex& at=g_pack.tex[terrain_atlas_index()];
    const GLuint texture=water_terrain_gl(at.gl);
    std::string key((const char*)&ground,sizeof ground);
    key.append((const char*)g_fxSunVP,sizeof g_fxSunVP);
    key.append((const char*)&g_fx,sizeof g_fx);
    key.append((const char*)&g_fxTerrainShadow.depth,sizeof g_fxTerrainShadow.depth);
    key.append((const char*)&texture,sizeof texture);
    /* hardened when Red Alert's ground became cacheable at every rise setting: the
       relief surface's own atlas, and the target's allocation, so a made-again target
       never passes as drawn */
    if(mesh_perf_switch("OPENCNC3D_RA_TERRAIN_SHADOW_CACHE")) {
        key.append((const char*)&g_terrainSurfaceAtlas,sizeof g_terrainSurfaceAtlas);
        key.append((const char*)&g_fxTerrainShadowSerial,sizeof g_fxTerrainShadowSerial);
    }
    const int dimensions[]={at.w,at.h,at.uw,at.uh};key.append((const char*)dimensions,sizeof dimensions);
    const bool hit=key==g_terrainShadowKey;g_terrainShadowKey=std::move(key);
    if(hit)g_terrainShadowHits++;else g_terrainShadowMisses++;return hit;
}

/* THE RECEIVER FLOOR (fx_post.h, the receiver window): no pixel the light pass lights
   can stand lower than the lowest ground drawn with depth, so the frustum the window is
   built from is clipped there. Taken from the data that ground is drawn from: the
   heightmap's lowest corner (which Red Alert's own ground shares), the relief surface's
   deepest dip below it, and the water's bed. Then a whole cell lower, which is room for
   what stands in the ground rather than on it (a crater's bowl, a hull at its waterline)
   and costs a sliver of window. The verify mode (OPENCNC3D_SUN_RECV_VERIFY) checks every
   lit pixel of a frame against it. The editor reshapes the ground under the camera, so
   there it is not vouched for and the window stays open. */
void sun_recv_floor(void)
{
    g_fxRecvFloorOk = 0;
    if (g_editOn || !fx_recv_on()) return;
    float lo = g_terrainHBot;
    /* the relief's lift is added to the heightmap's own height, and its array is large,
       so its lowest value is kept until the surface is rebuilt */
    static const float* liftData = 0;
    static size_t liftSize = 0;
    static unsigned liftEpoch = 0, liftGen = 0;
    static float liftMin = 0.0f;
    const TerrainSurfaceState& S = g_terrainSurface;
    if (S.ready && !S.lift.empty()) {
        if (S.lift.data() != liftData || S.lift.size() != liftSize || S.epoch != liftEpoch
            || S.gen != liftGen) {
            liftData = S.lift.data(); liftSize = S.lift.size(); liftEpoch = S.epoch; liftGen = S.gen;
            liftMin = 0.0f;
            for (size_t i = 0; i < S.lift.size(); i++) if (S.lift[i] < liftMin) liftMin = S.lift[i];
        }
        lo += liftMin;
    }
    for (size_t i = 0; i < g_waterPlane.floor.size(); i++)
        if (g_waterPlane.floor[i] < lo) lo = g_waterPlane.floor[i];
    if (!std::isfinite(lo)) return;
    g_fxRecvFloor = lo - 1.0f;
    g_fxRecvFloorOk = 1;
}

unsigned long long g_sunPreTested = 0, g_sunPreCulled = 0;

bool sun_caster_outside(const SimObject& o)
{
    if (g_fxCasterPass != FXCAST_SUN || !g_fxRecvArmed || !g_fxRecvArmed->on || !g_raModule)
        return false;
    if (o.kind != K_BUILDING && o.kind != K_TERRAIN) return false;
    if (!mesh_perf_switch("OPENCNC3D_SUN_CASTER_PRECULL")) return false;
    if (o.kind == K_BUILDING) {
        if (o.str <= 0 || o.limbo || building_constructing(o) || construction_frac(o) < 1.0f
            || eplc_owns(o))
            return false;
    } else {
        if (eterr_preparation_cull_enabled() || ra3d_prop_claims(o) || ra3d_ore_mine_claims(o))
            return false;
    }
    g_sunPreTested++;
    const float r = (float)(o.fw > o.fh ? o.fw : o.fh) + 4.0f;
    const float lo[3] = { o.wx - r, g_terrainHBot - 2.0f, o.wz - r };
    const float hi[3] = { o.wx + r, g_terrainHTop + 12.0f, o.wz + r };
    if (!fx_recv_box_outside(lo, hi, gls_clip())) return false;
    g_sunPreCulled++;
    return true;
}

void fx_draw_shadow_casters(void)
{
    /* First, because the object loop below asks it once per tree. */
    caster_cull_bounds();
    g_fxRecvArmed = 0;
    /* THE AUTHORED MODELS DRAW DEPTH ONLY INTO THE SUN'S BOX. The reflection pass is
       the other caller and it IS looking at colour, so the flag is the pass and not
       the function. Cleared at the end, never left on for the frame's own draw. */
    g_m3CasterDepth = (g_fxCasterPass == FXCAST_SUN) ? 1 : 0;
    g_m3Mirrored    = (g_fxCasterPass == FXCAST_REFLECT) ? 1 : 0;
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    /* The ground casting into itself is a switch because it is the one caster that can
       fight its own depth: a hillside lit at a grazing angle is exactly the geometry
       shadow acne comes from, and turning it off costs only hill-on-hill shadow. */
    if (g_fx.shadow_terrain && (g_fxCasterPass != FXCAST_SUN || fx_terrain_shadow_strength() > 0.0f)) {
        const bool separateTerrain = g_fxCasterPass == FXCAST_SUN && g_fxTerrainShadowLive;
        /* Red Alert never draws the rise path (below), so its ground is the cacheable
           one whatever the rise dial says */
        const bool cacheEligible=separateTerrain && !g_editOn
            && (g_fx.shadow_terrain_rise<=0.0f
                || (g_raModule && mesh_perf_switch("OPENCNC3D_RA_TERRAIN_SHADOW_CACHE")))
            && (!cliff_relief_on()||(int)(g_fx.experimental_relief_mode+0.5f)==0)
            && mesh_perf_switch("OPENCNC3D_TERRAIN_SHADOW_CACHE");
        if(!cacheEligible && separateTerrain)g_terrainShadowKey.clear();
        const bool cachedTerrain=cacheEligible && terrain_shadow_cached();
        if (separateTerrain) {
            fx_rt_bind(&g_fxTerrainShadow);
            if(!cachedTerrain)glClear(GL_DEPTH_BUFFER_BIT);
        }
        /* The SUN'S view, not the player's: a plateau outside the player's cull box
           still casts into it, so the per-frame view cull stands down for this pass. */
        g_cullOn = false;
        if (g_fx.shadow_terrain_rise > 0.0f && !g_raModule) { draw_terrain_casters(g_fx.shadow_terrain_rise); terrain_surface_draw(2,g_terrainSurfaceAtlas); }
        else if (g_fxCasterPass == FXCAST_SUN) {
            /* The lattice relief (experimental_relief_mode 1) is real displaced geometry
               and casts its own shape, which the depth-only ground does not draw; that
               mode keeps the whole draw_terrain here. The parallax relief, the default,
               writes only its flat triangles' depth, which draw_terrain_depth matches. */
            if (cliff_relief_on() && (int)(g_fx.experimental_relief_mode + 0.5f) != 0) draw_terrain();
            else draw_terrain_depth(!cachedTerrain);
            if(!cachedTerrain)terrain_surface_draw(2,g_terrainSurfaceAtlas);
        }
        else {
            /* THE REFLECTION'S GROUND, IN THE REFLECTION'S OWN BOX. This pass is looking
               at colour, so it is the whole draw_terrain, but a cell outside the box
               caster_cull_bounds fitted to the mirrored slab cannot land in the mirror,
               and it used to be drawn for the whole map regardless. The view cull's box
               is lent to it for the one call and put back. */
            const bool hadOn = g_cullOn, hadValid = g_cullValid;
            const float hx0 = g_cullX0, hx1 = g_cullX1, hz0 = g_cullZ0, hz1 = g_cullZ1;
            if (g_castCullOn) {
                g_cullOn = true; g_cullValid = true;
                g_cullX0 = g_castX0; g_cullX1 = g_castX1; g_cullZ0 = g_castZ0; g_cullZ1 = g_castZ1;
            }
            /* Red Alert mirrors its own ground, not the scene pack's terrain under it */
            if (g_raModule) ra3d_reflect_ground(); else draw_terrain();
            g_cullOn = hadOn; g_cullValid = hadValid;
            g_cullX0 = hx0; g_cullX1 = hx1; g_cullZ0 = hz0; g_cullZ1 = hz1;
        }
        g_cullOn = true;
        if(!cachedTerrain&&g_fxCasterPass==FXCAST_SUN)foundation_steps_draw(2);
        if (separateTerrain) fx_rt_bind(&g_fxShadow);
    }

    /* THE RECEIVER WINDOW (fx_post.h), armed from here to the end of the sun's pass:
       after the ground, which is never windowed, and never for the reflection. */
    g_fxRecvArmed = (g_fxCasterPass == FXCAST_SUN && g_fxRecvSun.on) ? &g_fxRecvSun : 0;

    /* the sun map and the reflection are a pass each, so the first tree drawn in either
       sets the tree program's constants afresh (tree3d_pass_reset) */
    tree3d_pass_reset();
    for (int pass = 0; pass < 2; pass++) {
        MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_AUX_ARRAY_SCOPE"));
        const int mode = pass ? MODE_CUTOUT : MODE_OPAQUE;
        if (pass) { glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f); }
        /* The cartridge meshes' positions-only path (g_meshSunDepth): the SUN's opaque
           half only, which is the one stretch of this function that runs with the alpha
           test off and colour unseen. Not the reflection, which is looking at colour, and
           not the cutout half or the cards below, whose alpha test reads texture and
           vertex alpha. Cleared again straight after this loop. */
        g_meshSunDepth = (g_fxCasterPass == FXCAST_SUN && pass == 0) ? 1 : 0;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!visible(o))
                continue;
            /* the player's own cloaked racer is see-through and casts no shadow and no
               reflection (rally_mod.h, rly_draw_ghosts) */
            if (defer_ghost(o))
                continue;
            /* (Red Alert: its reused buildings and trees, and its units and aircraft drawn
               by their remastered models, which cast and reflect as Tiberian Dawn's do) */
            if (g_raModule) {
                if (!ant3d_draw_object(o, mode) && !evhc_draw_object(o, mode)
                    && !sun_caster_outside(o))
                    ebld_draw_object(-1, o, mode);
                continue;
            }
            if (dosmake_strip_for(o) >= 0)
                continue;
            float rigT = -1.0f;
            const int rig = mcvrig_for(o, &rigT);
            if (rig >= 0) { draw_object_rig(rig, o, mode, rigT); continue; }

            const int mi = world_mesh_for(o);
            if (mi >= 0) {
                draw_object_mesh(mi, o, mode);
            } else if (g_clumpTrees && o.kind == K_TERRAIN) {
                if (clump_draw_whole(o, mode)) continue;   /* its own model, whole */
                const ClumpDef* cd = clump_def(o.type);
                for (int c = 0; cd && c < cd->n; c++) {
                    const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
                    if (!clump_cell_drawn(px, py)) continue;
                    const SimObject part = clump_part(o, px, py);
                    if (eterr_tree_draw(part, mode)) continue;   /* a remastered tree */

                    const int tm = clump_tree_mesh(px, py);
                    if (tm >= 0)
                        draw_mesh(tm, (float)px + 0.5f, (float)py + 0.5f, -1, mode);
                }
            }
        }
        for (size_t k = 0; g_ridersDraw && k < g_riders.size(); k++) {
            const SimObject& r = g_riders[k];
            if (!visible(r)) continue;
            if (evhc_draw_object(r, mode)) continue;   /* a remastered rider */
            const int rmi = mesh_for(r);
            if (rmi >= 0)
                draw_mesh(rmi, r.wx, r.wz, draw_heading(r), mode,
                          turret_delta(r), rotor_spin(r), mesh_house(r), 1.0f, r.ylift);
        }
        /* THE REMASTERED BUILDINGS' PIECES cast and reflect too (ebld_mod.h): the old
           shatter's pieces never reached this loop, which is why they cast nothing. */
        ebld_draw(mode, false);
        evhc_draw_wrecks(mode, false);
        ant3d::corpses(mode);
        draw_walls(pass ? WALLPASS_CUTOUT : WALLPASS_OPAQUE);
        if (!pass) {
            draw_fields(MODE_OPAQUE);   /* no cutout faces in any field mesh */
            eterr_draw_aux(MODE_OPAQUE, 0);   /* the remastered crates and wreck */
            ra3d_interior_draw(MODE_OPAQUE, 1);   /* (Red Alert's indoor walls) */
            /* (Red Alert's gold nuggets and gem stones, into the sun's map: ra3d_ore_mod.h) */
            if (g_raModule && g_fxCasterPass == FXCAST_SUN) ra3d_ore_cast();
        }
        /* THE SCATTERED BUSHES AND CLUMPS cast like the trees, alpha-cut, and only
           within the box this pass draws into (foliage3d_mod.h). */
        if (pass)
            foliage3d_draw(FOL_CAST, g_castCullOn ? 1 : 0,
                           g_castX0, g_castX1, g_castZ0, g_castZ1);
    }
    tree3d_pass_reset();
    g_meshSunDepth = 0;

    /* INFANTRY, and anything else drawn as a billboard. They are not meshes, so neither
       pass above reaches them, which is why they cast nothing until now. The flag makes
       the same two draw functions emit a sun-turned card instead of a camera-facing one,
       so the shadow is guaranteed to be the frame the player is looking at. Alpha test on:
       the cutout is what makes the shadow man-shaped instead of a rectangle. */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    g_spriteShadowPass = g_spriteShadowOn;
    for (size_t i = 0; g_infantryDraw && i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY || !visible(o))
            continue;
        draw_sprite(o, i);
    }
    for (size_t k = 0; g_ridersDraw && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (r.kind == K_INFANTRY && visible(r))
            draw_sprite(r, k);
    }
    if (g_infantryDraw) m3inf_draw_corpses();
    g_spriteShadowPass = false;

    glDisable(GL_ALPHA_TEST);
    g_m3CasterDepth = 0;
    g_m3Mirrored    = 0;
    g_fxRecvArmed = 0;
}

/* THE 3D SOLDIERS' OWN SUN MAP (fx_post.h, fx_render_inf_shadow_map): the posed
   soldiers and their bodies, depth only, through the same draw the frame uses, and
   nothing else. m3inf_draw is called directly rather than draw_sprite, so a soldier the
   model hands back to his sprite (prone, crawling) casts nothing here and keeps his
   card in the shared map. */
void fx_draw_inf_casters(void)
{
    g_m3CasterDepth = 1;
    g_m3InfOwnPass  = 1;
    g_spriteShadowPass = g_spriteShadowOn;
    /* the soldiers' own window, against their own map (fx_post.h) */
    g_fxRecvArmed = g_fxRecvInf.on ? &g_fxRecvInf : 0;
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    for (size_t i = 0; g_infantryDraw && g_spriteShadowPass && i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind == K_INFANTRY && visible(o))
            m3inf_draw(o);
    }
    for (size_t k = 0; g_ridersDraw && g_spriteShadowPass && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (r.kind == K_INFANTRY && visible(r))
            m3inf_draw(r);
    }
    if (g_infantryDraw && g_spriteShadowPass) m3inf_draw_corpses();
    g_spriteShadowPass = false;
    g_m3InfOwnPass  = 0;
    g_m3CasterDepth = 0;
    g_fxRecvArmed = 0;
}

/* THESE ARE THE ENGINE'S DATA NAMES, and most of them used to be the engine's ENUM names,
   which are a different set of strings and match nothing.

   The anim name that arrives here is AnimTypeClass's "Data name of animation" (adata.cpp),
   which is what effects_mod.h already keys its recipes off. This function was written
   against the C enum labels instead for over half its entries, so those arms could never
   fire. Read out of a running mission rather than assumed, the names really are:

       ART-EXP1  VEH-HIT1..3  FIRE1..4  SAMFIRE  FLMSPT  CHEMBALL  IONSFX  ATOMSFX

   against the ART_EXP1, VEH_HIT, FIRE_, SAM_, FLAME_, CHEM-, ION_CANNON and ATOM_BLAST this
   tested for. Hyphens, not underscores; a bare digit, not a separator; and the two
   superweapons carry their 1995 data names. So:

     - the FIRE class was entirely dead. Nothing burning has ever cast light.
     - artillery blasts and vehicle hits, the two commonest explosions in a firefight, cast
       none either.
     - an Ion Cannon or a nuclear strike lit nothing, which is half of a player report that
       firing the Ion Cannon shows nothing at all. The beam itself is a separate matter and
       is not built: the cartridge's recipe for it is unfinished, so drawing one would be
       invention.

   Five tokens are deleted rather than corrected, because they name nothing this engine ever
   sends and there is no spelling that would fix them: GRENADE, MUZZLE_FLASH, BURN_,
   ON_FIRE_ and OILFIELD_BURN are enum labels with no data name of their own. GUN_ goes for
   the same reason; the cannon flash arrives as GUNFIRE, which is tested on its own line.

   FIRE is matched on a four-character prefix on purpose. GUNFIRE and SAMFIRE contain those
   letters but do not begin with them, so they keep their own classes. */
int fx_light_class(const char* n)
{
    if (!n || !*n) return FXLC_NONE;
    if (!strncmp(n, "FRAG", 4)    || !strncmp(n, "VEH-HIT", 7) ||
        !strcmp(n, "ART-EXP1")    || !strncmp(n, "NAPALM", 6)  ||
        !strcmp(n, "ATOMSFX")     || !strcmp(n, "IONSFX")      ||
        !strcmp(n, "FBALL1"))                                    return FXLC_BLAST;
    if (!strcmp(n, "MINIGUN")     || !strcmp(n, "GUNFIRE")     ||
        !strcmp(n, "SAMFIRE")     || !strcmp(n, "FLMSPT")      ||
        !strncmp(n, "CHEM", 4))                                  return FXLC_MUZZLE;
    if (!strncmp(n, "FIRE", 4))                                  return FXLC_FIRE;
    return FXLC_NONE;
}

void fx_gather_lights(void)
{
    g_fxNLight = 0;
    if (!g_fx.enabled || !g_fx.lights_on) {
        g_fxLightTrack.clear();
        return;
    }

    const float R = g_fx.light_radius;
    const float I = g_fx.light_intensity;
    /* 15 Hz is the brain's tick, which is what g_engineFrame counts. A muzzle flash gets
       its own, shorter tail: a shot is two ticks of emission and its afterglow should read
       as a blink, where a burning wreck's can hang about. */
    const int fadeFrames    = (int)(g_fx.light_fade * 15.0f + 0.5f);
    const int fadeFramesMuz = (int)(g_fx.light_fade_muzzle * 15.0f + 0.5f);

    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        const int cls = fx_light_class(a.name);
        if (cls == FXLC_NONE) continue;
        /* (a Red Alert remaster companion is invisible in the 1996 game and draws nothing
           here either: every fire lit the ground twice, once for itself and once for it) */
        if (g_raModule && ra3d_anim_companion(a)) continue;
        /* (and a Red Alert building's death lights the ground once, from the fireball its
           one blast went off at, as its one blast is drawn: a fireball on every cell of the
           plot lit it four to nine times over and burned the picture out) */
        if (g_raModule && a.type == 0) {
            const std::map<int, std::pair<int, int> >::const_iterator fp =
                g_efxFbPlot.find((a.type << 16) | (a.id & 0xFFFF));
            const int k = fp == g_efxFbPlot.end() ? -1 : fp->second.first;
            const std::map<int, std::pair<int, int> >::const_iterator fb = g_efxFootBlast.find(k);
            if (k >= 0 && fb != g_efxFootBlast.end()
                && fb->second.first != ((a.type << 16) | (a.id & 0xFFFF))) continue;
        }
        if (cls == FXLC_BLAST  && !g_fx.light_explosions) continue;
        if (cls == FXLC_MUZZLE && !g_fx.light_muzzle)     continue;
        if (cls == FXLC_FIRE   && !g_fx.light_fire)       continue;
        if (efx_hidden(a.wx, a.wz)) continue;

        /* How far through its own clip the anim is, straight off the engine's stage
           counter. A blast is brightest at ignition and gone by the end; a fire burns
           at a steady level for as long as the engine keeps it alive. */
        const float t = (a.stages > 1) ? (float)a.stage / (float)(a.stages - 1) : 0.0f;
        float fade, rad, pw;
        switch (cls) {
        case FXLC_BLAST:  fade = (1.0f - t) * (1.0f - t); rad = R;        pw = 1.00f; break;
        case FXLC_MUZZLE: fade = 1.0f - t;                rad = R * 0.45f; pw = 0.70f; break;
        default:          fade = 0.75f;                   rad = R * 0.60f; pw = 0.45f; break;
        }
        if (fade <= 0.01f) continue;

        FxLightTrack& T = g_fxLightTrack[a.id];
        T.cls = cls; T.muzzleFlash = efx_is_muzzle_flash(a.name);
        T.x = a.wx; T.z = a.wz;
        T.y = terrain_y(a.wx, a.wz) + 0.25f;
        T.radius = rad;
        T.power = I * pw * fade;
        T.lastSeen = g_engineFrame;
    }

    /* Rank every candidate, live and dying together, and let the brightest have the
       slots. A live light is always at least as bright as the same light decaying. */
    struct Cand { float power; float x, z, y, radius; int id; float r, g, b; int blast; float lift, flame; };
    /* How big a flame is, for its reflection and its shadow's softness (glint_glsl.h): a
       share of its light's reach, and no bigger than a burning barrel for anything but a
       blast's fireball, whose light reaches furthest. */
    const float flameK = g_fx.light_spec_size;
    std::vector<Cand> cand;
    std::map<int, FxLightTrack>::iterator it = g_fxLightTrack.begin();
    while (it != g_fxLightTrack.end()) {
        FxLightTrack& T = it->second;
        const int age = g_engineFrame - T.lastSeen;
        const int ff = (T.cls == FXLC_MUZZLE) ? fadeFramesMuz : fadeFrames;
        float p = T.power * (T.muzzleFlash ? g_fx.muzzle_light_gain : 1.0f);
        if (age > 0) {
            if (ff <= 0 || age >= ff) {
                std::map<int, FxLightTrack>::iterator dead = it++;
                g_fxLightTrack.erase(dead);
                continue;
            }
            const float k = 1.0f - (float)age / (float)ff;
            p *= k * k;      /* squared, so it leaves quickly and lingers faintly */
        }
        if (p > 0.01f) {
            Cand c;
            c.power = p; c.x = T.x; c.z = T.z; c.y = T.y; c.radius = T.radius;
            c.id = it->first;
            c.r = g_fx.light_r; c.g = g_fx.light_g; c.b = g_fx.light_b;
            /* An engine anim has no height: its light sits a quarter cell over the
               ground, which is where the diffuse above is measured from. Its highlight
               and its shadow come from the heart of the flame instead (glint_glsl.h): a
               blast's fireball three quarters of a cell higher, a fire's flames and a
               muzzle a little. */
            c.blast = T.cls == FXLC_BLAST;
            c.lift = T.cls == FXLC_BLAST ? 0.75f : (T.cls == FXLC_MUZZLE ? 0.15f : 0.2f);
            c.flame = flameK * T.radius;
            if (!c.blast && c.flame > 0.15f) c.flame = 0.15f;
            cand.push_back(c);
        }
        ++it;
    }
    /* THE REMASTERED BUILDINGS' OWN LIGHTS (ebld_mod.h): a fire's flicker and a spark
       burst's flash, in their own colour, ranked with the rest. Gathered on the tick and
       lit here on the engine clock, so two --shot runs agree. A building fire is the
       fire class, so the fire toggle governs them. Their ids sit below every anim id. */
    if (g_fx.light_fire)
        for (size_t i = 0; i < g_ebldLights.size(); i++) {
            const EbldLight& EL = g_ebldLights[i];
            if (efx_hidden(EL.x, EL.z)) continue;
            const float p = I * 0.45f * ebld_light_power(EL, engine_time()) / 1.6f;
            if (!(p > 0.01f)) continue;
            Cand c;
            c.power = p; c.x = EL.x; c.z = EL.z; c.y = EL.y;
            c.radius = EL.range * 1.8f;
            c.id = -1000000 - (int)i;
            c.r = EL.r; c.g = EL.g; c.b = EL.b;
            c.blast = 0; c.lift = 0.0f;
            /* A STANDING BUILDING'S WORKING LIGHT IS PART OF ITS APPROVED LOOK. A
               refinery's molten pots burn beside its panels all game long, and their
               reflection turned a shaded brown panel flat khaki on every refinery at all
               times. So only the lights of a damaged or destroyed building (its fires,
               its sparks) glint unless light_spec_works asks for the rest. */
            c.flame = (EL.state > 0 || g_fx.light_spec_works) ? flameK * c.radius : 0.0f;
            if (c.flame > 0.15f) c.flame = 0.15f;
            cand.push_back(c);
        }
    /* THE OBELISK'S BEAM, red, where it lands, for its five frames and no longer
       (laser_mod.h). Ranked with the rest; its ids sit below the buildings' own. */
    for (int n = 0, nl = laser_light_count(); n < nl; n++) {
        float lx, ly, lz, lp;
        if (!laser_light(n, &lx, &ly, &lz, &lp)) break;
        Cand c;
        c.power = I * 1.6f * lp; c.x = lx; c.z = lz; c.y = ly;
        c.radius = R * 0.55f;
        c.id = -2000000 - n;
        c.r = 1.0f; c.g = 0.16f; c.b = 0.08f;
        c.blast = 0; c.lift = 0.0f;
        c.flame = flameK * c.radius;
        if (c.flame > 0.15f) c.flame = 0.15f;
        if (!efx_hidden(lx, lz) && c.power > 0.01f) cand.push_back(c);
    }
    for (size_t i = 0; i + 1 < cand.size(); i++)
        for (size_t j = i + 1; j < cand.size(); j++)
            if (cand[j].power > cand[i].power ||
                (cand[j].power == cand[i].power && cand[j].id < cand[i].id)) {
                Cand tmp = cand[i]; cand[i] = cand[j]; cand[j] = tmp;
            }
    for (size_t i = 0; i < cand.size() && g_fxNLight < FX_MAX_LIGHTS; i++) {
        FxLight& L = g_fxLight[g_fxNLight++];
        L.x = cand[i].x; L.z = cand[i].z; L.y = cand[i].y;
        L.radius = cand[i].radius;
        L.r = cand[i].r; L.g = cand[i].g; L.b = cand[i].b;
        L.power = cand[i].power;
        L.blast = cand[i].blast; L.lift = cand[i].lift; L.flame = cand[i].flame;
    }

    /* TIBERIUM TAKES NO SLOT HERE. A field used to be one light per 4x4 block of cells,
       the densest first, in the slots the explosions had left; a large field came out as
       two or three bright blobs and a small one as nothing at all. Its light is now read
       from a texture of the whole field (tibglow_mod.h), so it no longer competes with a
       battle for these 24. */
}

/* Where each object is DRAWN this frame, as opposed to where the engine says it is.
   Called once per frame at the top of draw_frame, before anything reads o.wx/o.wz.

   With smoothing off this restores o.wx = o.ex exactly, which is what refresh_objects
   used to assign and what every gate on the --shot path still measures. */
void apply_move_smoothing(void)
{
    for (size_t i = 0; i < g_objects.size(); i++) {
        SimObject& o = g_objects[i];
        if (g_legacy)                       /* --legacy pins meshes to cell centres */
            continue;
        if (!g_smoothMove || !smooth_kind(o)) {
            o.wx = o.ex; o.wz = o.ez;
            continue;
        }
        std::map<int, SmoothPos>::const_iterator it = g_smoothPos.find(smooth_key(o));
        if (it == g_smoothPos.end() || it->second.frame != g_engineFrame) {
            o.wx = o.ex; o.wz = o.ez;
            continue;
        }
        /* The picture trails the simulation, which is the price of drawing only along
           positions the engine actually produced. The alternative, extrapolating past the
           newest sample, invents positions and then snaps back every time a unit stops or
           turns, and stopping is the most common thing a unit does. */
        smooth_at(it->second, g_tickAlpha, &o.wx, &o.wz);
    }
    /* A soldier just trained in a Hand of Nod is drawn coming out through its gate's
       opening and eased onto the engine's position (hand_exit_pos). */
    if (!g_handExit.empty() && !g_legacy)
        for (size_t i = 0; i < g_objects.size(); i++)
            if (g_objects[i].kind == K_INFANTRY)
                hand_exit_pos(g_objects[i], &g_objects[i].wx, &g_objects[i].wz);
    /* Riders ride. The slot offset goes on the transport's DRAWN position, so a smoothed
       hovercraft carries its cargo with it rather than towing it a tick behind. Without
       this the jeep on the deck detaches every time the craft moves, which is the project owner's
       wave-3 report ("the vehicle/unit on the hovercraft is invisible") in a new costume,
       and G21 is the gate that already exists for that shape of fault. */
    for (size_t k = 0; k < g_riders.size(); k++) {
        SimObject& r = g_riders[k];
        if (r.rideKey < 0)
            continue;
        std::map<int, SmoothPos>::const_iterator it = g_smoothPos.find(r.rideKey);
        const bool live = (g_smoothMove && !g_legacy
                           && it != g_smoothPos.end()
                           && it->second.frame == g_engineFrame);
        if (!live) {
            r.wx = r.ex + r.rideDX; r.wz = r.ez + r.rideDZ;
            continue;
        }
        float tx = 0.0f, tz = 0.0f;
        smooth_at(it->second, g_tickAlpha, &tx, &tz);
        r.wx = tx + r.rideDX;
        r.wz = tz + r.rideDZ;
    }
}

/* THE GROUND'S HEIGHT RANGE, REREAD FROM THE HEIGHTS THEMSELVES EVERY FRAME.

   g_terrainHTop/HBot bound the search that turns the mouse into a ground point
   (screen_to_world), the view cull and the shadow casters' reach. load_pack sets them
   from the mission pack. But a user map is the donor pack RESKINNED with its own .HGT,
   and the reskin, the editor's resize and its flatten each set the range to zero rather
   than recompute it, so on USER92's plateau (one cell above the datum) the mouse ray
   stopped at height zero, about a cell north of the ground under it. The 3D cursor was
   drawn at that point, and a unit could only be selected by aiming well above it.

   Recomputing here rather than at each write covers the editor's sculpting tools too,
   which change heights continuously. It is a scan of the corner array, 4,225 bytes on a
   64 map. When the range moves, the pad epoch moves with it, because the relief mesh
   caches heights keyed on that epoch and would otherwise keep the pre-reskin ground. */
void terrain_range_refresh(void)
{
    if (g_pack.corner.empty())
        return;
    unsigned char lo = 255, hi = 0;
    for (size_t i = 0; i < g_pack.corner.size(); i++) {
        const unsigned char h = g_pack.corner[i];
        if (h < lo) lo = h;
        if (h > hi) hi = h;
    }
    /* Red Alert's ground is flat (ra3d_flat_ground): the placeholder's range is not its */
    const float top = ra3d_flat_ground() ? 0.0f : (float)hi * (1.0f / 64.0f) - g_terrainBase;
    const float bot = ra3d_flat_ground() ? 0.0f : (float)lo * (1.0f / 64.0f) - g_terrainBase;
    if (top != g_terrainHTop || bot != g_terrainHBot) {
        g_terrainHTop = top;
        g_terrainHBot = bot;
        g_padEpoch++;
    }
}

/* The water normal pass needs the opaque land that actually painted over water,
   at the terrain's projected height. Reuse the production prepass, with borrowed
   scene depth kept read-only; colour-only seams and clear mattes stay excluded. */
void water_opaque_land_draw(void)
{
    const bool buffers = grass_buf_load();
    GLint arrayBuffer = 0, elementBuffer = 0;
    if (buffers) {
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementBuffer);
    }
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    if (ra3d_own_ground()) ra3d_draw_ground(true, true, true, false);
    else draw_terrain_layer(true);
    glPopClientAttrib();
    if (buffers) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)arrayBuffer);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)elementBuffer);
    }
}

int ra3d_detail_cell(int x,int y,int* slot)
{
    *slot=-1;
    const int W=g_raStaticMap.MapCellWidth,H=g_raStaticMap.MapCellHeight;
    const int cx=x-g_raStaticMap.MapCellX,cy=y-g_raStaticMap.MapCellY;
    if(!g_ra3d.ok || cx<0 || cy<0 || cx>=W || cy>=H)return 0;
    const int i=cy*W+cx;
    if(i>=(int)g_ra3d.cellBase.size())return 0;
    const int s=ra3d_cell_slot(i,x,y);if(s<0 || s>=(int)g_ra3d.slot.size())return 0;
    *slot=s;const char* name=g_ra3d.names[g_ra3d.slot[s].name].c_str();
    const bool face=(name[0]=='S' && name[1]>='0' && name[1]<='9') ||
                    (name[0]=='B' && name[1]>='0' && name[1]<='9') || !strncmp(name,"WC",2) || !strncmp(name,"RC",2);
    const bool wet=g_ra3d.wet[s] || !strncmp(name,"SH",2);
    return (!strcmp(name,"CLEAR1") && !wet ? 1:0) | (face?2:0) | (wet?4:0);
}

void terrain_surface_prepare_scene(void)
{
    if(!terrain_surface_on())return;
    if(!g_raModule) {
        terrain_surface_prepare_td();
        const PackTex& a=g_pack.tex[terrain_atlas_index()];g_terrainSurfaceAtlas=water_terrain_gl(a.gl);return;
    }
    if(!ra3d_ground_ensure() || !terrain_surface_load() || g_ra3d.set!=FX_TEX_ENH)return;
    g_terrainSurfaceAtlas=g_ra3d.tex;const std::string key=terrain_surface_key(g_ra3d.tex,g_ra3dSheetGen);
    if(g_terrainSurface.ready && g_terrainSurface.key==key)return;
    const int W=g_raStaticMap.MapCellWidth,H=g_raStaticMap.MapCellHeight;
    std::vector<TerrainSurfaceCell> cells;
    /* The template lookup is a string-keyed find for each of the map's cells, redone on
       every pad change. Its answer depends only on the template name and the slot's icon
       and variant, so it is asked once per slot and name pair (OPENCNC3D_SURFACE_CELLS=0
       asks every cell, as before). */
    static const bool memoOn=mesh_perf_switch("OPENCNC3D_SURFACE_CELLS");
    struct TileMemo { char name[17]; int tile; bool known; };
    static std::vector<TileMemo> memo;memo.assign(memoOn?g_ra3d.slot.size():0,TileMemo());
    for(int i=0;i<W*H;i++) {
        TerrainSurfaceCell c;c.x=g_raStaticMap.MapCellX+i%W;c.z=g_raStaticMap.MapCellY+i/W;
        const int slot=ra3d_cell_slot(i,c.x,c.z);if(slot<0)continue;
        char name[17];ra3d_template_name(g_raStaticMap.StaticCells[i].TemplateTypeName,name);
        const Ra3dSlot& m=g_ra3d.slot[slot];
        TileMemo* t=memoOn && (size_t)slot<memo.size()?&memo[slot]:NULL;
        if(t && t->known && !strcmp(t->name,name))c.tile=t->tile;
        else {
            c.tile=terrain_surface_ra_tile(name,m.icon,m.var);
            if(t && !t->known){memcpy(t->name,name,sizeof name);t->tile=c.tile;t->known=true;}
        }
        ra3d_slot_uv(slot,&c.uv[0],&c.uv[1],&c.uv[2],&c.uv[3]);cells.push_back(c);
    }
    terrain_surface_build(cells,key);
}
