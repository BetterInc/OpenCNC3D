/* eyes_ground_art.cpp -- tiberium, crate, smudge and tree art.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- dostib_mod.h ---------- */

int  g_dostibTexW = 0, g_dostibTexH = 0;
int  g_dostibFW = 24, g_dostibFH = 24;
int  g_dostibTypes = 0, g_dostibFrames = 0;
bool g_dostibHave = false;

/* Call with a live GL context (it uploads textures). Only set 0 is read: the N64
   bake carries exactly one set ("ANY"); a DOS-theater bake's first set is a valid
   stand-in until per-theater selection is wanted. */
bool dostib_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "tiberium: no art pack at %s (run bake_dostiberium.py); "
                        "drawing procedural crystals\n", path);
        return false;
    }
    char magic[8];
    unsigned ver = 0, source = 0, sets = 0, fw = 0, fh = 0, types = 0, frames = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "DOSTIB1", 7) != 0) {
        fprintf(stderr, "tiberium: %s is not a dostib pack\n", path);
        fclose(f);
        return false;
    }
    if (fread(&ver, 4, 1, f) != 1 || ver != 1 ||
        fread(&source, 4, 1, f) != 1 || fread(&sets, 4, 1, f) != 1 ||
        fread(&fw, 4, 1, f) != 1 || fread(&fh, 4, 1, f) != 1 ||
        fread(&types, 4, 1, f) != 1 || fread(&frames, 4, 1, f) != 1 ||
        sets < 1 || types < 1 || frames < 1 || types * frames > 4096) {
        fprintf(stderr, "tiberium: %s header unreadable\n", path);
        fclose(f);
        return false;
    }
    char setname[13]; memset(setname, 0, sizeof setname);
    unsigned sheets = 0, texw = 0, texh = 0, cols = 0, rows = 0;
    if (fread(setname, 1, 12, f) != 12 ||
        fread(&sheets, 4, 1, f) != 1 || fread(&texw, 4, 1, f) != 1 ||
        fread(&texh, 4, 1, f) != 1 || fread(&cols, 4, 1, f) != 1 ||
        fread(&rows, 4, 1, f) != 1 ||
        sheets < 1 || sheets > 16 || texw < 1 || texw > 1024 || texh < 1 || texh > 1024) {
        fprintf(stderr, "tiberium: %s set header unreadable\n", path);
        fclose(f);
        return false;
    }
    g_dostibSlot.resize((size_t)types * frames);
    for (size_t i = 0; i < g_dostibSlot.size(); i++) {
        unsigned short d[3];
        if (fread(d, 2, 3, f) != 3) {
            fprintf(stderr, "tiberium: %s slot table truncated\n", path);
            fclose(f);
            g_dostibSlot.clear();
            return false;
        }
        g_dostibSlot[i].sheet = d[0];
        g_dostibSlot[i].x0 = d[1];
        g_dostibSlot[i].y0 = d[2];
    }
    std::vector<unsigned char> px((size_t)texw * texh * 4);
    for (unsigned s = 0; s < sheets; s++) {
        if (fread(&px[0], 1, px.size(), f) != px.size()) {
            fprintf(stderr, "tiberium: %s sheet %u truncated\n", path, s);
            fclose(f);
            for (size_t k = 0; k < g_dostibTex.size(); k++)
                glDeleteTextures(1, &g_dostibTex[k]);
            g_dostibTex.clear();
            g_dostibSlot.clear();
            return false;
        }
        /* Bleed the artwork's colour into the transparent texels before it goes
           up, so bilinear has something to average that is not a key colour.
           No-op for the nearest path. See fx_bleed_rgba. */
        fx_bleed_rgba(&px[0], (int)texw, (int)texh, 4);
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        /* GL_NEAREST, and NOT through fx_filter_mode: tiberium is the one ground
           texture the bilinear switch must never reach, in either visual mode.
           Reported: "In enhanced mode and classic mode, bilinear filtering
           should not be applied to tiberium."
           WHY IT IS WORSE HERE than on the terrain it sits on. A tiberium cell is an
           alpha-tested CUTOUT, not an opaque tile: the field's shape comes out of the
           alpha channel at a hard 0.5 threshold. Filtering the alpha ramps it across
           the boundary texels, so the threshold lands somewhere different on every
           edge pixel and the crystal outlines crawl and shimmer as the camera moves.
           The terrain underneath has no such edge and is only softened by it.
           Note it is NOT handed to fx_filter_note either: the register is what the F5
           switch walks, so staying out of it is what makes this stick rather than
           being re-applied on the next toggle (fx_filter.h says so in as many words). */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (int)texw, (int)texh, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        g_dostibTex.push_back(id);
    }
    fclose(f);
    g_dostibTexW = (int)texw; g_dostibTexH = (int)texh;
    g_dostibFW = (int)fw;     g_dostibFH = (int)fh;
    g_dostibTypes = (int)types; g_dostibFrames = (int)frames;
    g_dostibHave = true;
    fprintf(stderr, "tiberium: %s: set %s, %u sheets %ux%u, %u types x %u frames "
                    "(the cartridge's own ANY_TI art)\n",
            path, setname, sheets, texw, texh, types, frames);
    return true;
}

void dostib_free(void)
{
    for (size_t i = 0; i < g_dostibTex.size(); i++)
        if (g_dostibTex[i])
            glDeleteTextures(1, &g_dostibTex[i]);
    g_dostibTex.clear();
    g_dostibSlot.clear();
    g_dostibHave = false;
}

/* ---------- tib3d_mod.h ---------- */

GLuint g_tib3dTex    = 0;
GLuint g_tib3dGround = 0;
bool   g_tib3dHave   = false;
bool   g_tib3dHaveGround = false;
bool   g_tib3dRings = false;
GLuint g_tib3dContactTex = 0, g_tib3dFlowTex = 0;
unsigned g_tib3dSheetW = 0, g_tib3dSheetH = 0, g_tib3dGroundSide = 0;

/* Call with a live GL context (it uploads the sheet). */
bool tib3d_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "tiberium: no 3D pack at %s (run bake_tib3d.py); Enhanced "
                        "draws the flat decal alone\n", path);
        return false;
    }
    char magic[8];
    unsigned ver = 0, n = 0, tw = 0, th = 0, gside = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "TIB3D1", 6) != 0) {
        fprintf(stderr, "tiberium: %s is not a tib3d pack\n", path);
        fclose(f);
        return false;
    }
    /* Version 2 added the emissive mask in the sheet's alpha and the ground splat in
       the field that version 1 left reserved, so a v1 pack still reads: its alpha is a
       flat 255 and its reserved zero means no splat. Both are then simply absent. */
    if (fread(&ver, 4, 1, f) != 1 || ver < 1 || ver > 3 ||
        fread(&n, 4, 1, f) != 1 || fread(&tw, 4, 1, f) != 1 ||
        fread(&th, 4, 1, f) != 1 || fread(&gside, 4, 1, f) != 1 ||
        n < 1 || n > 64 || tw < 1 || th < 1 || tw > 4096 || th > 4096 ||
        gside > 1024) {
        fprintf(stderr, "tiberium: %s header unreadable\n", path);
        fclose(f);
        return false;
    }
    g_tib3dClump.resize(n);
    for (unsigned i = 0; i < n; i++) {
        unsigned nv = 0, nt = 0;
        float h = 0.0f, r = 0.0f;
        if (fread(&nv, 4, 1, f) != 1 || fread(&nt, 4, 1, f) != 1 ||
            fread(&h, 4, 1, f) != 1 || fread(&r, 4, 1, f) != 1 ||
            nv < 3 || nt < 1 || nv > 200000 || nt > 200000) {
            fprintf(stderr, "tiberium: %s clump %u unreadable\n", path, i);
            g_tib3dClump.clear();
            fclose(f);
            return false;
        }
        Tib3dClump& c = g_tib3dClump[i];
        c.height = h;
        c.radius = r;
        c.stage = (int)(i < 4 ? i : 3);
        if (ver >= 3) {
            unsigned st = 0;
            if (fread(&st, 4, 1, f) != 1 || st > 3) {
                fprintf(stderr, "tiberium: %s clump %u has no stage\n", path, i);
                g_tib3dClump.clear();
                fclose(f);
                return false;
            }
            c.stage = (int)st;
        }
        c.vert.resize(nv);
        c.idx.resize((size_t)nt * 3);
        if (fread(&c.vert[0], sizeof(Tib3dVert), nv, f) != nv ||
            fread(&c.idx[0], 4, c.idx.size(), f) != c.idx.size()) {
            fprintf(stderr, "tiberium: %s clump %u is short\n", path, i);
            g_tib3dClump.clear();
            fclose(f);
            return false;
        }
        /* HOW HIGH THIS CLUMP'S ROCK STANDS, as the 75th percentile of its vertex
           heights. A percentile, and not the height at the middle, because THE POD HAS
           NO MIDDLE: measured, it is a ring with no geometry at all inside 0.17 of its
           0.463 radius, an inner lip at 0.027 and a rim at 0.363. Asking for the
           surface at the axis therefore answered zero, which is the ground, which is
           the bowl -- and a crystal seated there is exactly the crystal-inside-the-pod
           this measure exists to fix. The 75th percentile lands near the rim without
           taking the single highest spike, so a crystal sits ON the rock rather than
           floating over its highest corner. */
        {
            std::vector<float> ys(c.vert.size());
            for (size_t v = 0; v < c.vert.size(); v++)
                ys[v] = c.vert[v].y;
            std::sort(ys.begin(), ys.end());
            c.seat = ys.empty() ? 0.0f : ys[(ys.size() * 3) / 4];
        }
        for (size_t k = 0; k < c.idx.size(); k++)
            if (c.idx[k] >= nv) {
                fprintf(stderr, "tiberium: %s clump %u indexes past its vertices\n",
                        path, i);
                g_tib3dClump.clear();
                fclose(f);
                return false;
            }
    }
    std::vector<unsigned char> px((size_t)tw * th * 4);
    if (fread(&px[0], 1, px.size(), f) != px.size()) {
        fprintf(stderr, "tiberium: %s carries no %ux%u sheet\n", path, tw, th);
        g_tib3dClump.clear();
        fclose(f);
        return false;
    }
    std::vector<unsigned char> gpx;
    if (gside) {
        gpx.resize((size_t)gside * gside * 4);
        if (fread(&gpx[0], 1, gpx.size(), f) != gpx.size()) {
            fprintf(stderr, "tiberium: %s carries no %ux%u ground splat\n",
                    path, gside, gside);
            gpx.clear();
            gside = 0;
        }
    }
    fclose(f);

    glGenTextures(1, &g_tib3dTex);
    glBindTexture(GL_TEXTURE_2D, g_tib3dTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)tw, (GLsizei)th, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);

    if (gside) {
        glGenTextures(1, &g_tib3dGround);
        glBindTexture(GL_TEXTURE_2D, g_tib3dGround);
        /* CLAMP, not repeat: the splat is one soft blob per cell and a wrapped edge
           would fetch the far side of it wherever the quad's own alpha has already
           gone to zero. GL_CLAMP rather than GL_CLAMP_TO_EDGE for the Voodoo 2's
           sake, and the difference is a texel of an already invisible border. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)gside, (GLsizei)gside, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &gpx[0]);
        g_tib3dHaveGround = true;
    }

    g_tib3dSheetPx = px;  g_tib3dSheetW = tw; g_tib3dSheetH = th;

    /* The stages' variant lists, and the rule a version 3 pack asks for. It needs a pod
       (stage 0 at index 0) and at least one clump at each crystal stage; a pack that
       says version 3 without them falls back to the old rule rather than drawing gaps. */
    for (int k = 0; k < 4; k++) g_tib3dVariants[k].clear();
    for (unsigned i = 0; i < n; i++)
        g_tib3dVariants[g_tib3dClump[i].stage].push_back((int)i);
    g_tib3dRings = ver >= 3 && g_tib3dClump[0].stage == 0 && !g_tib3dVariants[1].empty()
                   && !g_tib3dVariants[2].empty() && !g_tib3dVariants[3].empty();
    if (g_tib3dRings) {
        /* the contact patch: white (no change) at its rim, a dark warm brown at its middle,
           the falloff broken by a little noise so it reads as disturbed earth, not a disc */
        /* the contact patch, 128 x 128: a subtle warm disturbed-earth tone at its middle
           (the ground multiplied by a warm brown, TIB3D_RINGS_CONTACT darkest), fading
           softly out to white (no change), its falloff broken by a little noise so it reads
           as earth, not a disc; and loose crumbs and pebbles from the mound scattered on it,
           darker specks a texel or two across, thickest just outside the mound's foot */
        std::vector<unsigned char> cp(128 * 128 * 4), fp(64 * 64 * 4);
        for (int y = 0; y < 128; y++)
            for (int x = 0; x < 128; x++) {
                const float dx = (x + 0.5f) / 64.0f - 1.0f, dy = (y + 0.5f) / 64.0f - 1.0f;
                const float a = atan2f(dy, dx);
                const float rr = sqrtf(dx * dx + dy * dy);
                float r = rr * (1.0f + 0.10f * sinf(3.0f * a + 0.7f) + 0.06f * sinf(7.0f * a + 2.1f));
                float k = r >= 1.0f ? 0.0f : 1.0f - r;
                k = k * k * (3.0f - 2.0f * k);
                float m = 1.0f - (1.0f - TIB3D_RINGS_CONTACT) * k;
                float mr = m, mg = 1.0f - (1.0f - m) * 1.25f, mb = 1.0f - (1.0f - m) * 1.55f;
                /* crumbs: a hash per 2 x 2 texel cell, kept in an annulus about the foot */
                const unsigned hc = (unsigned)((x >> 1) * 73856093u) ^ (unsigned)((y >> 1) * 19349663u);
                const unsigned hh = (hc ^ (hc >> 13)) * 2654435761u;
                const float band = (rr > 0.52f && rr < 0.92f) ? 1.0f - fabsf(rr - 0.66f) / 0.26f : 0.0f;
                if (band > 0.0f && (hh >> 24) < (unsigned)(46.0f * band)) {
                    const float d = 0.62f + 0.18f * (float)((hh >> 8) & 255) / 255.0f;
                    mr *= d; mg *= d * 0.95f; mb *= d * 0.88f;
                }
                unsigned char* o = &cp[(size_t)(y * 128 + x) * 4];
                o[0] = (unsigned char)(255.0f * (mr > 1.0f ? 1.0f : mr));
                o[1] = (unsigned char)(255.0f * (mg < 0.0f ? 0.0f : mg));
                o[2] = (unsigned char)(255.0f * (mb < 0.0f ? 0.0f : mb));
                o[3] = 255;
            }
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                /* the flow: soft streaks along v (along each shard), each streak a short
                   bright pulse with a long tail, wandering a little across u */
                const float u = x / 64.0f, v = y / 64.0f;
                const float wob = 0.06f * sinf(6.2831853f * (v * 2.0f + u)) ;
                float st = 0.5f + 0.5f * sinf(6.2831853f * (u * 3.0f + wob * 4.0f));
                st = st * st * st;
                float pu = fmodf(v + 0.37f * floorf(u * 3.0f + wob * 4.0f) + 1.0f, 1.0f);
                float pulse = powf(1.0f - pu, 6.0f) + 0.35f * powf(1.0f - fmodf(pu + 0.5f, 1.0f), 10.0f);
                float f = st * pulse * TIB3D_RINGS_FLOW;
                if (f > 1.0f) f = 1.0f;
                unsigned char* q = &fp[(size_t)(y * 64 + x) * 4];
                q[0] = (unsigned char)(255.0f * f * 0.55f);
                q[1] = (unsigned char)(255.0f * f);
                q[2] = (unsigned char)(255.0f * f * 0.35f);
                q[3] = 255;
            }
        glGenTextures(1, &g_tib3dContactTex);
        glBindTexture(GL_TEXTURE_2D, g_tib3dContactTex);
        /* GL_CLAMP for the Voodoo 2's sake, as the crack tile: its rim is white, and a
           rotated sample past it multiplies by white, which is nothing */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cp[0]);
        glGenTextures(1, &g_tib3dFlowTex);
        glBindTexture(GL_TEXTURE_2D, g_tib3dFlowTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, &fp[0]);
    }
    g_tib3dGroundPx = gpx; g_tib3dGroundSide = gside;

    size_t tris = 0;
    for (size_t i = 0; i < g_tib3dClump.size(); i++)
        tris += g_tib3dClump[i].idx.size() / 3;
    fprintf(stderr, "tiberium: %s v%u -- %u clumps, %zu triangles, %ux%u sheet, "
                    "ground splat %s, pod rock stands %.3f high\n",
            path, ver, n, tris, tw, th, g_tib3dHaveGround ? "yes" : "none",
            g_tib3dClump[TIB3D_POD].seat);
    if (g_tib3dRings)
        fprintf(stderr, "tiberium: rings rule -- variants %zu sprout, %zu mid, %zu full\n",
                g_tib3dVariants[1].size(), g_tib3dVariants[2].size(), g_tib3dVariants[3].size());
    g_tib3dHave = true;
    return true;
}

void tib3d_free(void)
{
    if (g_tib3dTex)
        glDeleteTextures(1, &g_tib3dTex);
    if (g_tib3dGround)
        glDeleteTextures(1, &g_tib3dGround);
    g_tib3dTex = g_tib3dGround = 0;
    g_tib3dClump.clear();
    g_tib3dSheetPx.clear(); g_tib3dGroundPx.clear();
    g_tib3dSheetW = g_tib3dSheetH = g_tib3dGroundSide = 0;
    g_tib3dHave = g_tib3dHaveGround = false;
    g_tib3dRings = false;
    for (int k = 0; k < 4; k++) g_tib3dVariants[k].clear();
    if (g_tib3dContactTex) glDeleteTextures(1, &g_tib3dContactTex);
    if (g_tib3dFlowTex) glDeleteTextures(1, &g_tib3dFlowTex);
    g_tib3dContactTex = g_tib3dFlowTex = 0;
}

/* ---------- tib3d_layout.h ---------- */

const Tib3dLayRing TIB3D_LAY_RING[72] = {
    /* TI1 */
    { 0.5190f, 0.2609f, 0.1629f, { 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.7349f, 0.6859f, 0.1806f, { 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.2697f, 0.2824f, 0.1410f, { 0, 0, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.7945f, 0.1744f, 0.1679f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 3 } },
    { 0.1705f, 0.5394f, 0.1759f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 } },
    { 0.2258f, 0.8159f, 0.1711f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 3 } },
    { 0.4556f, 0.7917f, 0.1288f, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 3 } },
    /* TI2 */
    { 0.7675f, 0.2625f, 0.1523f, { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 } },
    { 0.2070f, 0.8293f, 0.1851f, { 1, 1, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6280f, 0.2351f, 0.1077f, { 0, 0, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.9021f, 0.3167f, 0.1051f, { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } },
    { 0.2108f, 0.1501f, 0.1806f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3 } },
    { 0.7109f, 0.6389f, 0.1679f, { 0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 3, 3 } },
    { 0.4394f, 0.6962f, 0.1542f, { 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 3, 3 } },
    /* TI3 */
    { 0.3073f, 0.4167f, 0.1523f, { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 } },
    { 0.7625f, 0.8523f, 0.1629f, { 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.1742f, 0.3561f, 0.1103f, { 0, 0, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.4657f, 0.3690f, 0.1309f, { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 } },
    { 0.5170f, 0.8554f, 0.1350f, { 0, 0, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6690f, 0.2662f, 0.1695f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3 } },
    /* TI4 */
    { 0.3246f, 0.2920f, 0.1851f, { 1, 1, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6136f, 0.7130f, 0.1695f, { 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.8097f, 0.7417f, 0.1288f, { 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6156f, 0.1998f, 0.1679f, { 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 3, 3 } },
    { 0.2701f, 0.5536f, 0.1775f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 3 } },
    /* TI5 */
    { 0.5858f, 0.1917f, 0.1806f, { 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.7625f, 0.6440f, 0.1629f, { 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.5170f, 0.6471f, 0.1371f, { 0, 0, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.1774f, 0.4411f, 0.1790f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 } },
    { 0.2675f, 0.8458f, 0.1523f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2 } },
    { 0.1280f, 0.8185f, 0.1077f, { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 3, 3 } },
    { 0.4021f, 0.9000f, 0.1051f, { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1 } },
    /* TI6 */
    { 0.4358f, 0.4001f, 0.1695f, { 1, 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6910f, 0.6343f, 0.1806f, { 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 4 } },
    { 0.8211f, 0.2227f, 0.1790f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 4 } },
    { 0.4713f, 0.6571f, 0.1559f, { 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2 } },
    { 0.8889f, 0.6569f, 0.1288f, { 0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 3, 3 } },
    { 0.2039f, 0.8603f, 0.1836f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 } },
    /* TI7 */
    { 0.7764f, 0.1979f, 0.1695f, { 1, 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.2369f, 0.7755f, 0.1806f, { 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.3110f, 0.4630f, 0.1727f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 3 } },
    { 0.5358f, 0.6592f, 0.1679f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 3 } },
    /* TI8 */
    { 0.5726f, 0.2645f, 0.1695f, { 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 4, 4 } },
    { 0.3599f, 0.5639f, 0.1523f, { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 } },
    { 0.2113f, 0.5268f, 0.1077f, { 0, 0, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.5424f, 0.5884f, 0.1266f, { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2 } },
    { 0.7664f, 0.2753f, 0.1266f, { 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 4, 4 } },
    { 0.8254f, 0.5050f, 0.1679f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 3 } },
    { 0.4080f, 0.8678f, 0.1806f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 } },
    /* TI9 */
    { 0.3638f, 0.4802f, 0.1612f, { 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.5264f, 0.8646f, 0.1695f, { 1, 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.1278f, 0.4758f, 0.1430f, { 0, 0, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.7764f, 0.3229f, 0.1695f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 3 } },
    /* TI10 */
    { 0.2343f, 0.2182f, 0.1775f, { 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6115f, 0.6688f, 0.1523f, { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 } },
    { 0.4332f, 0.5912f, 0.1266f, { 0, 0, 1, 1, 3, 3, 3, 3, 3, 3, 4, 4 } },
    { 0.8104f, 0.7458f, 0.1711f, { 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 3 } },
    { 0.6215f, 0.3438f, 0.1727f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 3 } },
    { 0.1793f, 0.8170f, 0.1759f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3 } },
    { 0.8187f, 0.3727f, 0.1222f, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3 } },
    /* TI11 */
    { 0.1615f, 0.3659f, 0.1695f, { 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.4010f, 0.7599f, 0.1775f, { 1, 1, 1, 2, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.3379f, 0.4502f, 0.1222f, { 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.4343f, 0.2580f, 0.1468f, { 0, 0, 0, 0, 0, 0, 2, 3, 3, 3, 3, 4 } },
    { 0.7941f, 0.4417f, 0.1806f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3 } },
    /* TI12 */
    { 0.7675f, 0.2208f, 0.1523f, { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2 } },
    { 0.1883f, 0.5049f, 0.1775f, { 1, 1, 1, 1, 3, 4, 4, 4, 4, 4, 4, 4 } },
    { 0.4792f, 0.6705f, 0.1806f, { 1, 1, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.6280f, 0.1935f, 0.1077f, { 0, 0, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3 } },
    { 0.9021f, 0.2750f, 0.1051f, { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } },
    { 0.5565f, 0.4401f, 0.1695f, { 0, 0, 0, 0, 0, 0, 2, 3, 3, 3, 4, 4 } },
    { 0.7572f, 0.8578f, 0.1836f, { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3 } },
};

/* ---------- foliage_mesh_pack.h ---------- */

/* One sheet: a mip chain, each level deflated. Uploaded level by level rather than left
   to the driver, because the levels are not box filters of one another: the foliage
   colour's alpha is rescaled per level to hold its coverage, and glGenerateMipmap would
   throw that away. */
bool tree3d_read_sheet(FILE* f, GLuint tex, bool repeat, const char* what)
{
    unsigned int nlev = 0;
    if (fread(&nlev, 4, 1, f) != 1 || !nlev || nlev > 16) {
        fprintf(stderr, "trees: %s has an impossible mip count\n", what);
        return false;
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    std::vector<unsigned char> comp, raw;
    for (unsigned int l = 0; l < nlev; l++) {
        unsigned int hdr[4];
        if (fread(hdr, 4, 4, f) != 4)
            return false;
        const unsigned int w = hdr[0], h = hdr[1], rawn = hdr[2], compn = hdr[3];
        if (!w || !h || w > 4096 || h > 4096 || rawn != w * h * 4u || !compn ||
            compn > 64u * 1024u * 1024u) {
            fprintf(stderr, "trees: %s level %u is malformed\n", what, l);
            return false;
        }
        comp.resize(compn);
        raw.resize(rawn);
        if (fread(&comp[0], 1, compn, f) != compn)
            return false;
        uLongf got = rawn;
        if (uncompress(&raw[0], &got, &comp[0], (uLong)compn) != Z_OK || got != rawn) {
            fprintf(stderr, "trees: %s level %u would not inflate\n", what, l);
            return false;
        }
        glTexImage2D(GL_TEXTURE_2D, (GLint)l, GL_RGBA, (GLsizei)w, (GLsizei)h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &raw[0]);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(nlev - 1));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    /* THE FOLIAGE ATLAS MUST CLAMP AND THE BARK MUST REPEAT. Sixteen sprays share the
       atlas, so a wrapped sample there reads a neighbouring spray and draws a seam
       through a leaf; the bark is one tile swept round a cylindrical unwrap and has to
       tile or the trunk shows a band. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

/* The reader refuses rather than guesses: a short file, a bad magic or a count that does
   not fit leaves the feature off and the cartridge model drawing, which is the safe
   direction to fail in. */
bool tree3d_load_into(const char* path, std::vector<Tree3dModel>& models,
                             std::vector<Tree3dSet>& sets, std::vector<Tree3dCode>& codes,
                             const char* who)
{
    FILE* f = fopen(path, "rb");
    if (!f)
        return false;
    char magic[8];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "TREE3D4", 7) != 0) {
        fclose(f);
        fprintf(stderr, "trees: %s is not a TREE3D4 pack (rebake with bake_tree3d.py)\n",
                path);
        return false;
    }
    unsigned int hdr[3];
    if (fread(hdr, 4, 3, f) != 3) { fclose(f); return false; }
    const unsigned int nmodel = hdr[1], nset = hdr[2];
    if (hdr[0] != 4 || !nmodel || nmodel > 256 || !nset || nset > 64) {
        fclose(f);
        fprintf(stderr, "trees: %s has an impossible header\n", path);
        return false;
    }

    models.clear();
    for (unsigned int m = 0; m < nmodel; m++) {
        unsigned int nv = 0, nt = 0, set = 0;
        float hr[2] = { 1.0f, 0.5f };
        if (fread(&nv, 4, 1, f) != 1 || fread(&nt, 4, 1, f) != 1 ||
            fread(&set, 4, 1, f) != 1 || fread(hr, 4, 2, f) != 2 ||
            !nv || !nt || nv > 400000 || nt > 400000 || set >= nset) {
            fclose(f); models.clear();
            fprintf(stderr, "trees: %s model %u is malformed\n", path, m);
            return false;
        }
        Tree3dModel t;
        t.vbo = t.ibo = 0;
        t.height = hr[0];
        t.radius = hr[1];
        t.set = (int)set;
        std::vector<float> rec((size_t)nv * 12);
        if (fread(&rec[0], 4, rec.size(), f) != rec.size()) {
            fclose(f); models.clear(); return false;
        }
        t.pos.resize((size_t)nv * 3); t.nrm.resize((size_t)nv * 3);
        t.uv.resize((size_t)nv * 2);  t.col.resize((size_t)nv * 4);
        for (unsigned int i = 0; i < nv; i++) {
            const float* r = &rec[(size_t)i * 12];
            t.pos[i*3+0] = r[0]; t.pos[i*3+1] = r[1]; t.pos[i*3+2] = r[2];
            t.nrm[i*3+0] = r[3]; t.nrm[i*3+1] = r[4]; t.nrm[i*3+2] = r[5];
            t.uv [i*2+0] = r[6]; t.uv [i*2+1] = r[7];
            for (int k = 0; k < 4; k++) {
                float v = r[8 + k];
                if (v < 0.0f) v = 0.0f;
                if (v > 1.0f) v = 1.0f;
                t.col[i*4+k] = (unsigned char)(v * 255.0f + 0.5f);
            }
        }
        t.idx.resize((size_t)nt * 3);
        if (fread(&t.idx[0], 4, (size_t)nt * 3, f) != (size_t)nt * 3) {
            fclose(f); models.clear(); return false;
        }
        for (size_t i = 0; i < t.idx.size(); i++)
            if (t.idx[i] >= nv) {
                fclose(f); models.clear();
                fprintf(stderr, "trees: %s model %u indexes past its own vertices\n",
                        path, m);
                return false;
            }
        unsigned int rig[2] = { 0, 0 };
        if (fread(rig, 4, 2, f) != 2) {
            fclose(f); models.clear(); return false;
        }
        t.nbones  = (int)rig[0];
        t.nframes = (int)rig[1];
        if (t.nbones > 0 && t.nframes > 0) {
            if (t.nbones > TREE3D_MAXBONES || t.nframes > 256) {
                fclose(f); models.clear();
                fprintf(stderr, "trees: %s model %u has a rig this shader cannot hold "
                                "(%d bones, %d frames)\n", path, m, t.nbones, t.nframes);
                return false;
            }
            t.skin.resize((size_t)nv * 3);
            t.frames.resize((size_t)t.nframes * (size_t)t.nbones * 12);
            if (fread(&t.skin[0], 2, t.skin.size(), f) != t.skin.size() ||
                fread(&t.frames[0], 4, t.frames.size(), f) != t.frames.size()) {
                fclose(f); models.clear(); return false;
            }
            for (size_t i = 0; i < t.skin.size(); i += 3)
                if (t.skin[i] < 0 || t.skin[i] >= t.nbones ||
                    t.skin[i+1] < 0 || t.skin[i+1] >= t.nbones) {
                    fclose(f); models.clear();
                    fprintf(stderr, "trees: %s model %u binds a vertex to a bone it does "
                                    "not have\n", path, m);
                    return false;
                }
        } else {
            t.nbones = t.nframes = 0;
        }
        models.push_back(t);
    }

    unsigned int nmap = 0;
    if (fread(&nmap, 4, 1, f) != 1 || nmap > 256) { fclose(f); models.clear(); return false; }
    codes.clear();
    for (unsigned int i = 0; i < nmap; i++) {
        Tree3dCode c;
        unsigned int mi = 0;
        if (fread(c.code, 1, 8, f) != 8 || fread(&mi, 4, 1, f) != 1 || mi >= nmodel) {
            fclose(f); models.clear(); codes.clear();
            fprintf(stderr, "trees: %s has a bad name map\n", path);
            return false;
        }
        c.code[7] = 0;
        c.model = (int)mi;
        codes.push_back(c);
    }

    for (size_t i = 0; i < sets.size(); i++)
        glDeleteTextures(4, sets[i].tex);
    sets.clear();
    static const char* WHAT[4] = { "the foliage atlas", "the foliage normals",
                                   "the bark", "the bark normals" };
    static const bool REPEAT[4] = { false, false, true, true };
    for (unsigned int si = 0; si < nset; si++) {
        unsigned int dims[4];
        if (fread(dims, 4, 4, f) != 4) { fclose(f); models.clear(); return false; }
        Tree3dSet st;
        glGenTextures(4, st.tex);
        for (int i = 0; i < 4; i++) {
            if (!tree3d_read_sheet(f, st.tex[i], REPEAT[i], WHAT[i])) {
                glDeleteTextures(4, st.tex);
                fclose(f);
                models.clear();
                return false;
            }
        }
        sets.push_back(st);
    }
    fclose(f);

    size_t tris = 0;
    for (size_t i = 0; i < models.size(); i++)
        tris += models[i].idx.size() / 3;
    fprintf(stderr, "%s v4 -- %u model(s), %zu triangles, %u texture "
                    "set(s), %u cartridge name(s) mapped\n",
            who, nmodel, tris, nset, nmap);
    return true;
}

/* ---------- doscrate_mod.h ---------- */

GLuint g_doscrateTex[DOSCRATE_SLOTS];
int    g_doscrateW[DOSCRATE_SLOTS], g_doscrateH[DOSCRATE_SLOTS];
bool   g_doscrateHave = false;
bool   g_doswrenchHave = false;

bool doscrate_load(const char* path)
{
    FILE* f = path && *path ? fopen(path, "rb") : NULL;
    char magic[8];
    unsigned int ver = 0, count = 0;
    int i;

    g_doscrateHave = false;
    if (!f) {
        fprintf(stderr, "crates: %s: not installed -- crates will be invisible "
                        "(python3 game/bake_doscrate.py makes it)\n",
                path ? path : "(none)");
        return false;
    }
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "DOSCRT1", 7) != 0) {
        fprintf(stderr, "crates: %s: bad magic; not a crate pack\n", path);
        fclose(f);
        return false;
    }
    if (fread(&ver, 4, 1, f) != 1 || ver != 1 || fread(&count, 4, 1, f) != 1
        || count < 2 || count > (unsigned int)DOSCRATE_SLOTS) {
        fprintf(stderr, "crates: %s: version %u with %u entries, expected 1 and 2 or 3\n",
                path, ver, count);
        fclose(f);
        return false;
    }
    /* The VERSION did not move with the wrench, deliberately: the record layout is
       unchanged and the count already describes the file, so a pack with two entries and
       a pack with three are both honest version 1. Bumping it would turn the one case
       this tolerance exists for -- an older pack -- into a refusal that takes the crates
       down with the wrench. */
    for (i = 0; i < (int)count; i++) {
        char name[12];
        unsigned int w = 0, h = 0;
        std::vector<unsigned char> px;
        if (fread(name, 1, 12, f) != 12 || fread(&w, 4, 1, f) != 1
            || fread(&h, 4, 1, f) != 1 || w == 0 || h == 0 || w > 64 || h > 64) {
            fprintf(stderr, "crates: %s: entry %d has a silly size %ux%u\n", path, i, w, h);
            fclose(f);
            return false;
        }
        px.resize((size_t)w * h * 4);
        if (fread(&px[0], 1, px.size(), f) != px.size()) {
            fprintf(stderr, "crates: %s: entry %d is truncated\n", path, i);
            fclose(f);
            return false;
        }
        glGenTextures(1, &g_doscrateTex[i]);
        glBindTexture(GL_TEXTURE_2D, g_doscrateTex[i]);
        /* NEAREST both ways: this is 1995 pixel art on a decal and any filtering fringes
           the cutout, which is the same call the tiberium and smudge passes make. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)w, (GLsizei)h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        g_doscrateW[i] = (int)w;
        g_doscrateH[i] = (int)h;
    }
    fclose(f);
    g_doscrateHave = true;
    g_doswrenchHave = (count > (unsigned int)DOSCRATE_WRENCH);
    if (g_doswrenchHave)
        fprintf(stderr, "crates: %s: wood %dx%d, steel %dx%d, wrench %dx%d\n", path,
                g_doscrateW[0], g_doscrateH[0], g_doscrateW[1], g_doscrateH[1],
                g_doscrateW[DOSCRATE_WRENCH], g_doscrateH[DOSCRATE_WRENCH]);
    else
        fprintf(stderr, "crates: %s: wood %dx%d, steel %dx%d, NO WRENCH -- this pack was "
                        "baked before it existed, so a repairing building will show "
                        "nothing (python3 game/bake_doscrate.py re-makes it)\n", path,
                g_doscrateW[0], g_doscrateH[0], g_doscrateW[1], g_doscrateH[1]);
    return true;
}

void doscrate_free(void)
{
    /* DOSCRATE_SLOTS names, not count: an unfilled slot is still zero here, and
       glDeleteTextures ignores a zero name, so this is correct for a two-entry pack. */
    if (g_doscrateHave)
        glDeleteTextures(DOSCRATE_SLOTS, g_doscrateTex);
    g_doscrateHave = false;
    g_doswrenchHave = false;
}

/* ---------- smudge_mod.h ---------- */

int  g_smFW = 24, g_smFH = 24, g_smTypes = 0, g_smMax = 0;
bool g_smHave = false;
bool g_smOn = true;

/* SOFTEN THE EDGE OF EVERY DECAL, by blurring the ALPHA channel only.
 *
 * Reported: ground decals cut hard against the terrain, and the edges should blend
 * into the ground below. They are hard because the
 * cartridge's art carries a strict 1-bit alpha key -- bake_smudges.py asserts that and
 * refuses to bake anything else -- and the renderer draws them with a 0.5 alpha TEST,
 * which is exactly equivalent to what the console does and costs Tier 1 nothing.
 *
 * So the softness has to be manufactured, and it is: a small box blur of the alpha, which
 * turns the 1-bit key into a ramp a few texels wide. The RGB is left alone because
 * fx_bleed_rgba has already pushed the artwork's colour outwards into the transparent
 * texels, so the new partially-transparent edge has real colour to show rather than a key.
 *
 * PER FRAME, NEVER ACROSS THE SHEET. The frames are packed in a grid, so a blur that ran
 * over the whole atlas would bleed each crater into its neighbour and every frame would
 * grow a ghost of the one beside it. The loop is bounded to one fw x fh cell at a time.
 *
 * TIER 1: this is a load-time CPU pass and one blend state, both of which the Voodoo 2 has.
 * The DEVIATION is not the technique, it is that the console draws these hard; `decal_soft`
 * at 0 restores that exactly, which is why the raw sheet is kept. */
void smudge_feather(unsigned char* dst, const unsigned char* src,
                           int w, int h, int fw, int fh, float amount)
{
    memcpy(dst, src, (size_t)w * h * 4);
    if (amount <= 0.0f)
        return;                     /* 0 = the cartridge's own hard key, byte for byte */
    if (amount > 1.0f) amount = 1.0f;
    const int cols = (fw > 0) ? w / fw : 1;
    const int rows = (fh > 0) ? h / fh : 1;
    for (int cy = 0; cy < rows; cy++) {
        for (int cx = 0; cx < cols; cx++) {
            const int x0 = cx * fw, y0 = cy * fh;
            for (int y = 0; y < fh; y++) {
                for (int x = 0; x < fw; x++) {
                    int sum = 0, n = 0;
                    for (int dy = -1; dy <= 1; dy++) {
                        for (int dx = -1; dx <= 1; dx++) {
                            const int sx = x + dx, sy = y + dy;
                            if (sx < 0 || sx >= fw || sy < 0 || sy >= fh)
                                continue;   /* clamped to the CELL, not the sheet */
                            sum += src[(((size_t)(y0 + sy) * w) + (x0 + sx)) * 4 + 3];
                            n++;
                        }
                    }
                    if (!n) continue;
                    const size_t o = (((size_t)(y0 + y) * w) + (x0 + x)) * 4 + 3;
                    const float hard = (float)src[o];
                    const float soft = (float)sum / (float)n;
                    dst[o] = (unsigned char)(hard + (soft - hard) * amount + 0.5f);
                }
            }
        }
    }
}

void smudge_gutter(const SmudgeSet& s, const unsigned char* src,
                          std::vector<unsigned char>& out)
{
    const int fw = g_smFW, fh = g_smFH, g = s.gut;
    out.assign((size_t)s.texw * s.texh * 4, 0);
    const int cols = s.rawW / fw, rows = s.rawH / fh;
    for (int row = 0; row < rows && row < g_smTypes; row++) {
        /* The picture this row's frames are cut from: an apron's own grid, or 1x1. */
        int pw = 1, ph = 1;
        if (row < 3 && SMUDGE_BIB_W[row] * SMUDGE_BIB_H[row] == s.nframes[row]) {
            pw = SMUDGE_BIB_W[row];
            ph = SMUDGE_BIB_H[row];
        }
        for (int f = 0; f < cols; f++) {
            /* A frame past the strip is never drawn (draw_smudges skips it); copy it
               clamped all the same so the sheet holds no uninitialised slot. */
            const bool inPic = (pw > 1 || ph > 1) && f < s.nframes[row];
            const int cx = inPic ? f % pw : 0, cy = inPic ? f / pw : 0;
            const int picW = inPic ? pw * fw : fw, picH = inPic ? ph * fh : fh;
            for (int y = -g; y < fh + g; y++) {
                for (int x = -g; x < fw + g; x++) {
                    int gx = cx * fw + x, gy = cy * fh + y;      /* in the picture */
                    if (gx < 0) gx = 0; else if (gx >= picW) gx = picW - 1;
                    if (gy < 0) gy = 0; else if (gy >= picH) gy = picH - 1;
                    const int sf = inPic ? (gy / fh) * pw + (gx / fw) : f;
                    const int sx = sf * fw + (gx % fw), sy = row * fh + (gy % fh);
                    const int dx = f * s.slotW + g + x, dy = row * s.slotH + g + y;
                    memcpy(&out[((size_t)dy * s.texw + dx) * 4],
                           &src[((size_t)sy * s.rawW + sx) * 4], 4);
                }
            }
        }
    }
}

float g_smSoftApplied = -1.0f;
float g_smSoftLive = 0.0f;

void smudge_apply_soft(float amount)
{
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    if (amount == g_smSoftApplied)
        return;
    g_smSoftApplied = amount;
    std::vector<unsigned char> tmp, card;
    for (size_t i = 0; i < g_smSet.size(); i++) {
        SmudgeSet& s = g_smSet[i];
        if (s.raw.empty() || !s.tex)
            continue;
        tmp.resize(s.raw.size());
        /* Feathered on the pack's own grid, per frame, then given its gutter, so the
           gutter carries the feathered alpha of the texels it copies. */
        smudge_feather(&tmp[0], &s.raw[0], s.rawW, s.rawH, g_smFW, g_smFH, amount);
        const unsigned char* up = &tmp[0];
        if (s.gut) {
            smudge_gutter(s, &tmp[0], card);
            up = &card[0];
        }
        glBindTexture(GL_TEXTURE_2D, s.tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s.texw, s.texh,
                        GL_RGBA, GL_UNSIGNED_BYTE, up);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    fprintf(stderr, "smudges: edge softness %.2f applied to %d sheet(s)\n",
            amount, (int)g_smSet.size());
}

bool smudge_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "smudges: no art pack at %s (run game/bake_smudges.py); "
                        "no scorch marks, craters or building aprons will be drawn\n",
                path);
        return false;
    }
    char magic[8];
    unsigned ver = 0, nth = 0, fw = 0, fh = 0, types = 0, maxf = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "SMUDGE1", 7) != 0
        || fread(&ver, 4, 1, f) != 1 || ver != 1
        || fread(&nth, 4, 1, f) != 1 || fread(&fw, 4, 1, f) != 1
        || fread(&fh, 4, 1, f) != 1 || fread(&types, 4, 1, f) != 1
        || fread(&maxf, 4, 1, f) != 1
        || nth < 1 || nth > 8 || types < 1 || types > 16 || maxf < 1 || maxf > 16
        || fw < 1 || fw > 256 || fh < 1 || fh > 256) {
        fprintf(stderr, "smudges: %s is not a readable smudge pack\n", path);
        fclose(f);
        return false;
    }
    g_smFW = (int)fw; g_smFH = (int)fh; g_smTypes = (int)types; g_smMax = (int)maxf;
    for (unsigned t = 0; t < nth; t++) {
        char nm[13]; memset(nm, 0, sizeof nm);
        SmudgeSet s = SmudgeSet();  /* value-initialised: every number 0, raw empty */
        unsigned texw = 0, texh = 0;
        if (fread(nm, 1, 12, f) != 12 || fread(&s.theaterId, 4, 1, f) != 1
            || fread(&texw, 4, 1, f) != 1 || fread(&texh, 4, 1, f) != 1
            || texw < fw || texw > 2048 || texh < fh || texh > 2048
            /* A whole number of frames each way: the card's layout (and, with no
               gutter, the upload stride) is counted in frames, so a remainder
               column would shear every row of the sheet on upload. */
            || texw % fw != 0 || texh % fh != 0) {
            fprintf(stderr, "smudges: %s theater %u header unreadable\n", path, t);
            fclose(f);
            return false;
        }
        s.rawW = (int)texw; s.rawH = (int)texh;
        /* The card's layout; see smudge_gutter. --nobilfix keeps the pack's own grid. */
        s.gut = fx_bilfix_on ? 1 : 0;
        s.slotW = g_smFW + 2 * s.gut;
        s.slotH = g_smFH + 2 * s.gut;
        s.texw = (s.rawW / g_smFW) * s.slotW;
        s.texh = (s.rawH / g_smFH) * s.slotH;
        for (int i = 0; i < g_smTypes; i++) {
            unsigned c = 0;
            if (fread(&c, 4, 1, f) != 1) {
                fprintf(stderr, "smudges: %s frame counts truncated\n", path);
                fclose(f);
                return false;
            }
            s.nframes[i] = (int)c;
        }
        std::vector<unsigned char> px((size_t)texw * texh * 4);
        if (fread(&px[0], 1, px.size(), f) != px.size()) {
            fprintf(stderr, "smudges: %s sheet for %s truncated\n", path, nm);
            fclose(f);
            return false;
        }
        /* Bleed the artwork's colour into the transparent texels before it goes
           up, so bilinear has something to average that is not a key colour.
           No-op for the nearest path. See fx_bleed_rgba. */
        fx_bleed_rgba(&px[0], s.rawW, s.rawH, 4);
        s.raw = px;                 /* kept so the feather dial can be moved either way */
        std::vector<unsigned char> card;
        if (s.gut) {
            smudge_gutter(s, &px[0], card);
            px.swap(card);
        }
        glGenTextures(1, &s.tex);
        glBindTexture(GL_TEXTURE_2D, s.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
        fx_filter_note(s.tex, GL_NEAREST);   /* the F5 bilinear toggle reaches it */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.texw, s.texh, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        g_smSet.push_back(s);
        fprintf(stderr, "smudges: %s %dx%d, %d strips, %d-texel gutter (%dx%d on the card)\n",
                nm, s.rawW, s.rawH, g_smTypes, s.gut, s.texw, s.texh);
    }
    fclose(f);
    g_smHave = !g_smSet.empty();
    return g_smHave;
}

/* GIVE THE SHEETS BACK. smudge_load APPENDS to g_smSet and has no clear of its own, so
   without this every boot/shutdown round trip in one process left the previous mission's
   two theaters in the vector and two more textures on the card: measured at 576 KB of
   heap and two 192x360 RGBA textures (about 540 KB) per cycle, climbing with no ceiling.
   smudge_set_for walks the vector and returns the FIRST match, so the stale copies were
   also the ones being drawn from.

   g_smSoftApplied is the "the dial is already baked into these texels" latch, and it has
   to go back to its impossible value here: the next mission's sheets come off disk hard,
   and a latch left holding the old amount would skip the re-feather and draw them hard
   with the dial saying otherwise. */
void smudge_free(void)
{
    for (size_t i = 0; i < g_smSet.size(); i++)
        if (g_smSet[i].tex)
            glDeleteTextures(1, &g_smSet[i].tex);
    g_smSet.clear();
    g_smHave = false;
    g_smSoftApplied = -1.0f;
}

/* ---------- bibenh_mod.h ---------- */

int   g_beCell = 36;
bool  g_beHave = false;
bool  g_beOn   = true;
bool  g_beHue  = true;
float g_beStrBuilt = -1.0f, g_beCoverBuilt = -1.0f;

GLuint bibenh_newtex(void)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    fx_filter_note(t, GL_NEAREST);      /* the F5 bilinear toggle reaches it */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

void bibenh_free(void)
{
    for (size_t i = 0; i < g_beTh.size(); i++)
        for (int b = 0; b < 3; b++) {
            if (g_beTh[i].ap[b].cover) glDeleteTextures(1, &g_beTh[i].ap[b].cover);
            if (g_beTh[i].ap[b].mult)  glDeleteTextures(1, &g_beTh[i].ap[b].mult);
        }
    g_beTh.clear();
    g_beHave = false;
    g_beStrBuilt = g_beCoverBuilt = -1.0f;
}

bool bibenh_read_apron(FILE* f, const char* path, const char* nm, int b, BibEnhApron& A)
{
    unsigned wc = 0, hc = 0;
    if (fread(&wc, 4, 1, f) != 1 || fread(&hc, 4, 1, f) != 1
        || wc < 1 || wc > 4 || hc < 1 || hc > 4) {
        fprintf(stderr, "bibenh: %s %s apron %d header unreadable\n", path, nm, b + 1);
        return false;
    }
    A.wcells = (int)wc; A.hcells = (int)hc;
    A.w = A.wcells * g_beCell; A.h = A.hcells * g_beCell;
    A.texw = bibenh_pot(A.w); A.texh = bibenh_pot(A.h);
    A.rgba.resize((size_t)A.w * A.h * 4);
    if (fread(&A.rgba[0], 1, A.rgba.size(), f) != A.rgba.size()) {
        fprintf(stderr, "bibenh: %s %s apron %d truncated\n", path, nm, b + 1);
        return false;
    }
    double s[3] = {0, 0, 0}, sa = 0;
    for (size_t k = 0; k < A.rgba.size(); k += 4) {
        const double a = A.rgba[k + 3] / 255.0;
        for (int c = 0; c < 3; c++) s[c] += a * A.rgba[k + c] / 255.0;
        sa += a;
    }
    for (int c = 0; c < 3; c++)
        A.mean[c] = (sa > 0 && s[c] > 0) ? (float)(s[c] / sa) : 0.5f;
    A.cover = bibenh_newtex();
    A.mult = bibenh_newtex();
    return true;
}

bool bibenh_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "bibenh: no pack at %s; Enhanced draws the cartridge's "
                        "building aprons\n", path);
        return false;
    }
    /* Version 4 adds the calibration ground after K. A version 3 pack (an older play
       folder) still loads; its aprons are drawn by the three passes alone. */
    char magic[8];
    unsigned ver = 0, nth = 0, cell = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "BIBENH", 6) != 0
        || (magic[6] != '3' && magic[6] != '4')
        || fread(&ver, 4, 1, f) != 1 || ver != (unsigned)(magic[6] - '0')
        || fread(&nth, 4, 1, f) != 1 || fread(&cell, 4, 1, f) != 1
        || nth < 1 || nth > 8 || cell < 8 || cell > 256) {
        fprintf(stderr, "bibenh: %s is not a readable apron pack\n", path);
        fclose(f);
        return false;
    }
    g_beCell = (int)cell;
    for (unsigned t = 0; t < nth; t++) {
        g_beTh.push_back(BibEnhTheater());
        BibEnhTheater& T = g_beTh.back();
        char nm[13]; memset(nm, 0, sizeof nm);
        bool ok = fread(nm, 1, 12, f) == 12 && fread(&T.theaterId, 4, 1, f) == 1
               && fread(T.k, 4, 3, f) == 3;
        T.hasGround = 0;
        if (ok && ver >= 4) {
            ok = fread(T.ground, 4, 3, f) == 3;
            T.hasGround = ok && T.ground[0] > 0.0f && T.ground[1] > 0.0f
                       && T.ground[2] > 0.0f;
            if (T.hasGround) {          /* the shader wants its colour at luminance 1 */
                const float l = 0.299f * T.ground[0] + 0.587f * T.ground[1]
                              + 0.114f * T.ground[2];
                for (int c = 0; c < 3; c++) T.ground[c] /= l;
            }
        }
        if (!ok)
            fprintf(stderr, "bibenh: %s theater %u unreadable\n", path, t);
        for (int b = 0; ok && b < 3; b++)
            ok = bibenh_read_apron(f, path, nm, b, T.ap[b]);
        if (!ok) {
            fclose(f);
            bibenh_free();
            return false;
        }
        if (T.hasGround)
            fprintf(stderr, "bibenh: %s, multiply %.2f %.2f %.2f, calibrated on %.3f %.3f %.3f\n",
                    nm, T.k[0], T.k[1], T.k[2], T.ground[0], T.ground[1], T.ground[2]);
        else
            fprintf(stderr, "bibenh: %s, multiply %.2f %.2f %.2f, no calibration ground "
                            "(version %u pack): the multiply alone, which tints ground "
                            "that is not that colour\n", nm, T.k[0], T.k[1], T.k[2], ver);
    }
    fclose(f);
    fprintf(stderr, "bibenh: three aprons a theater at %d texels a cell\n", g_beCell);
    g_beHave = !g_beTh.empty();
    return g_beHave;
}

/* Build both passes' textures for the dials as they stand, when either has moved. */
void bibenh_build(float str, float cover)
{
    if (str < 0.0f) str = 0.0f;
    if (str > 1.0f) str = 1.0f;
    if (cover < 0.0f) cover = 0.0f;
    if (cover > 1.0f) cover = 1.0f;
    if (str == g_beStrBuilt && cover == g_beCoverBuilt)
        return;
    g_beStrBuilt = str; g_beCoverBuilt = cover;
    std::vector<unsigned char> px;
    for (size_t t = 0; t < g_beTh.size(); t++) {
        const BibEnhTheater& T = g_beTh[t];
        float h[3];
        for (int c = 0; c < 3; c++)
            h[c] = T.k[c] / ((1.0f - cover) + cover * T.k[c]);
        for (int b = 0; b < 3; b++) {
            const BibEnhApron& A = T.ap[b];
            const size_t n = (size_t)A.texw * A.texh * 4;

            /* COVER: the dirt at a * c * strength; the padding is (0,0,0,0). */
            px.assign(n, 0);
            for (int y = 0; y < A.h; y++)
                for (int x = 0; x < A.w; x++) {
                    const unsigned char* s = &A.rgba[((size_t)y * A.w + x) * 4];
                    unsigned char* d = &px[((size_t)y * A.texw + x) * 4];
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
                    d[3] = (unsigned char)(s[3] * cover * str + 0.5f);
                }
            glBindTexture(GL_TEXTURE_2D, A.cover);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, A.texw, A.texh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);

            /* MULTIPLY: 0.5 + a s (sqrt(M)/2 - 0.5); the padding is 128. */
            px.assign(n, 128);
            for (int y = 0; y < A.h; y++)
                for (int x = 0; x < A.w; x++) {
                    const unsigned char* s = &A.rgba[((size_t)y * A.w + x) * 4];
                    unsigned char* d = &px[((size_t)y * A.texw + x) * 4];
                    const float a = s[3] / 255.0f * str;
                    for (int c = 0; c < 3; c++) {
                        const float det = 1.0f + (1.0f - cover) * (s[c] / 255.0f / A.mean[c] - 1.0f);
                        float m = det * h[c];
                        if (m < 0.0f) m = 0.0f;
                        if (m > 4.0f) m = 4.0f;
                        const float v = 0.5f + a * (sqrtf(m) * 0.5f - 0.5f);
                        d[c] = (unsigned char)(v * 255.0f + 0.5f);
                    }
                    d[3] = s[3];
                }
            glBindTexture(GL_TEXTURE_2D, A.mult);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, A.texw, A.texh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
        }
    }
}

/* ---- TIER 2: one pass that reads the ground (see "WHY THE MULTIPLY ALONE" above) ----
   The cover and multiply textures are the ones bibenh_build makes for the three passes,
   so the dials shape both paths the same way. The vertex colour is the ground's corner
   shade and shroud, which only the cover's dirt takes, as in the cover pass. ftransform
   keeps the cell on exactly the vertices the fixed pipeline would give it, so the
   polygon offset resolves against the ground as it does for the passes. */
const char* BIBENH_VS =
    "#version 120\n"
    "varying vec2 uv;\n"
    "varying vec3 shade;\n"
    "void main() {\n"
    "    uv = gl_MultiTexCoord0.xy;\n"
    "    shade = gl_Color.rgb;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

const char* BIBENH_FS =
    "#version 120\n"
    "uniform sampler2D uCover;\n"   /* rgb the dirt, a = alpha * cover * strength */
    "uniform sampler2D uMult;\n"    /* rgb the doubled-multiply texel t, a the art's alpha */
    "uniform sampler2D uScene;\n"   /* the ground, as drawn before the aprons */
    "uniform vec4 uVp;\n"           /* the viewport the copy was taken in */
    "uniform vec3 uGround;\n"       /* the calibration ground, luminance 1 */
    "uniform vec3 uDirt;\n"         /* the dirt's own mean colour, luminance 1 */
    "varying vec2 uv;\n"
    "varying vec3 shade;\n"
    "const vec3 W = vec3(0.299, 0.587, 0.114);\n"
    "void main() {\n"
    "    vec4 mt = texture2D(uMult, uv);\n"
    "    if (mt.a <= 0.0) discard;\n"           /* outside the outline: the ground as it is */
    "    vec4 cv = texture2D(uCover, uv);\n"
    "    vec3 g = texture2D(uScene, (gl_FragCoord.xy - uVp.xy) / uVp.zw).rgb;\n"
    "    vec3 m = 2.0 * mt.rgb;\n"
    "    m = m * m;\n"                          /* the two doubled multiplies: (2t)^2 */
    "    float L = dot(g, W);\n"
    "    vec3 gc = uGround * L;\n"
    "    vec3 g1c = mix(gc, cv.rgb * shade, cv.a);\n"
    "    vec3 oc = g1c * m;\n"
    "    float L1 = max(dot(g1c, W), 1e-5), Lo = max(dot(oc, W), 1e-5);\n"
    "    vec3 h1 = g1c / L1, ho = oc / Lo, v = uDirt - h1;\n"
    "    float f = clamp(dot(ho - h1, v) / max(dot(v, v), 1e-6), 0.0, 1.0);\n"
    "    vec3 o = oc + (1.0 - cv.a) * (1.0 - f) * (Lo / L1) * (g - gc);\n"
    "    gl_FragColor = vec4(max(o, 0.0), 1.0);\n"
    "}\n";

GLuint g_beProg = 0;
int    g_beProgTried = 0;

GLuint bibenh_prog(void)
{
    if (g_beProg || g_beProgTried) return g_beProg;
    g_beProgTried = 1;
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, BIBENH_VS, "bibenh");
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, BIBENH_FS, "bibenh");
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]; GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "FX|program|bibenh FAILED TO LINK\n%s\n", log);
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    if (!p)
        fprintf(stderr, "bibenh: no shader, so the aprons are the three passes, which "
                        "tint ground that is not the calibration colour\n");
    g_beProg = p;
    return p;
}

GLuint g_beScene = 0;
int    g_beSceneW = 0, g_beSceneH = 0, g_beSceneHdr = -1;

void bibenh_grab(const GLint vp[4], const int r[4], int hdr)
{
    if (!g_beScene) glGenTextures(1, &g_beScene);
    glBindTexture(GL_TEXTURE_2D, g_beScene);
    if (vp[2] != g_beSceneW || vp[3] != g_beSceneH || hdr != g_beSceneHdr) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (hdr)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, vp[2], vp[3], 0, GL_RGBA, GL_FLOAT, NULL);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vp[2], vp[3], 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, NULL);
        g_beSceneW = vp[2]; g_beSceneH = vp[3]; g_beSceneHdr = hdr;
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, r[0] - vp[0], r[1] - vp[1], r[0], r[1], r[2], r[3]);
}

BibEnhStat g_beStat;

int bibenh_pink(double r, double g, double b)
{
    const double mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const double mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (mx < 0.10 || mx <= 0.0 || (mx - mn) / mx < 0.12) return 0;
    double h;
    if (mx == r)      h = 60.0 * fmod((g - b) / (mx - mn), 6.0);
    else if (mx == g) h = 60.0 * ((b - r) / (mx - mn) + 2.0);
    else              h = 60.0 * ((r - g) / (mx - mn) + 4.0);
    if (h < 0.0) h += 360.0;
    return (h < 22.0 || h >= 330.0) ? 1 : 0;
}

/* ---------- boot_art.h ---------- */

bool boot_art_switch(const char* name, int* cache)
{
    if (*cache < 0) {
        const char* v = getenv(name);
        *cache = (v && *v && *v != '0') ? 1 : 0;
        if (*cache) {
            printf("BOOTART|switch|%s=1\n", name);
            fflush(stdout);
        }
    }
    return *cache != 0;
}

/* The Unity explosions and the experimental models' textures loaded at the start. */
bool boot_art_retired_at_start(void)
{
    static int on = -1;
    return boot_art_switch("OPENCNC3D_RETIRED_ART", &on);
}

/* Every theater's mottle and decal sheets loaded, whatever the mission's theater. */
bool boot_art_all_theaters(void)
{
    static int on = -1;
    return boot_art_switch("OPENCNC3D_THEATER_ART_ALL", &on);
}

/* ---------- decalenh_mod.h ---------- */

int  g_deCell = 144, g_deGutter = 8;
int  g_deSootCell = 96, g_deSootSpan = 3, g_deSootGutter = 8;
bool g_deHave = false;
bool g_deOn   = true;
g_deStat_t g_deStat;

void decalenh_free(void)
{
    for (size_t i = 0; i < g_deTh.size(); i++) {
        if (g_deTh[i].tex)  glDeleteTextures(1, &g_deTh[i].tex);
        if (g_deTh[i].soot) glDeleteTextures(1, &g_deTh[i].soot);
        if (g_deTh[i].sootSnow) glDeleteTextures(1, &g_deTh[i].sootSnow);
    }
    g_deTh.clear();
    g_deHave = false;
}

/* Upload a sheet with its whole mip chain: the body's straight RGBA premultiplied (nc 4),
   the soot's RGB as it is (nc 3, mid-grey the untouched ground, which every level keeps). */
GLuint decalenh_upload(std::vector<unsigned char>& rgba, int w, int h, int nc)
{
    if (nc == 4)
        for (size_t k = 0; k < rgba.size(); k += 4) {
            const unsigned a = rgba[k + 3];
            for (int c = 0; c < 3; c++)
                rgba[k + c] = (unsigned char)((rgba[k + c] * a + 127) / 255);
        }
    const GLenum fmt = nc == 4 ? GL_RGBA : GL_RGB;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<unsigned char> lv = rgba, nx;
    int lw = w, lh = h;
    for (int level = 0; ; level++) {
        glTexImage2D(GL_TEXTURE_2D, level, fmt, lw, lh, 0, fmt, GL_UNSIGNED_BYTE, &lv[0]);
        if (lw == 1 && lh == 1)
            break;
        const int nw = lw > 1 ? lw / 2 : 1, nh = lh > 1 ? lh / 2 : 1;
        nx.assign((size_t)nw * nh * nc, 0);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++)
                for (int c = 0; c < nc; c++) {
                    unsigned s = 0, n = 0;
                    for (int dy = 0; dy < 2; dy++)
                        for (int dx = 0; dx < 2; dx++) {
                            const int sx = x * 2 + dx, sy = y * 2 + dy;
                            if (sx < lw && sy < lh) { s += lv[((size_t)sy * lw + sx) * nc + c]; n++; }
                        }
                    nx[((size_t)y * nw + x) * nc + c] = (unsigned char)((s + n / 2) / n);
                }
        lv.swap(nx);
        lw = nw; lh = nh;
    }
    return t;
}

/* One zlib block of a sheet, inflated to exactly `bytes`. */
bool decalenh_inflate(FILE* f, std::vector<unsigned char>& out, size_t bytes)
{
    unsigned zb = 0;
    if (fread(&zb, 4, 1, f) != 1 || zb == 0 || zb > (64u << 20))
        return false;
    std::vector<unsigned char> z(zb);
    out.resize(bytes);
    uLongf got = (uLongf)bytes;
    return fread(&z[0], 1, zb, f) == zb
        && uncompress(&out[0], &got, &z[0], zb) == Z_OK && got == bytes;
}

/* snowToo: also make each theater's burn on snow (decalenh_snow_soot), for a game whose snow
   draws the temperate set (Red Alert's); Tiberian Dawn makes none. */
bool decalenh_load(const char* path, bool snowToo, DecalEnhWant want)
{
    decalenh_free();
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "decalenh: no pack at %s; Enhanced draws the cartridge's craters "
                        "and scorch marks\n", path);
        return false;
    }
    char magic[8];
    unsigned hd[9];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "DECALEN3", 8) != 0
        || fread(hd, 4, 9, f) != 9 || hd[0] != 3 || hd[1] < 1 || hd[1] > 8
        || hd[2] < 8 || hd[2] > 512 || hd[3] > 64
        || hd[4] != DECALENH_TYPES || hd[5] != DECALENH_MAXFRAMES
        || hd[6] < 8 || hd[6] > 512 || hd[7] < 1 || hd[7] > 5 || hd[8] > 64) {
        fprintf(stderr, "decalenh: %s is not a readable decal pack (version 3)\n", path);
        fclose(f);
        return false;
    }
    g_deCell = (int)hd[2];
    g_deGutter = (int)hd[3];
    g_deSootCell = (int)hd[6];
    g_deSootSpan = (int)hd[7];
    g_deSootGutter = (int)hd[8];
    int drawn = 0;
    for (unsigned t = 0; t < hd[1]; t++) {
        DecalEnhTheater T;
        memset(&T, 0, sizeof T);
        char nm[13]; memset(nm, 0, sizeof nm);
        unsigned wh[4] = {0, 0, 0, 0}, nf[DECALENH_TYPES], ly[DECALENH_TYPES];
        bool ok = fread(nm, 1, 12, f) == 12 && fread(&T.theaterId, 4, 1, f) == 1
               && fread(wh, 4, 4, f) == 4 && fread(nf, 4, DECALENH_TYPES, f) == DECALENH_TYPES
               && fread(ly, 4, DECALENH_TYPES, f) == DECALENH_TYPES
               && wh[0] > 0 && wh[1] > 0 && wh[0] <= 4096 && wh[1] <= 4096
               && wh[2] > 0 && wh[3] > 0 && wh[2] <= 4096 && wh[3] <= 4096;
        std::vector<unsigned char> body, soot;
        ok = ok && decalenh_inflate(f, body, (size_t)wh[0] * wh[1] * 4)
                && decalenh_inflate(f, soot, (size_t)wh[2] * wh[3] * 3);
        if (!ok) {
            fprintf(stderr, "decalenh: %s theater %u unreadable\n", path, t);
            fclose(f);
            decalenh_free();
            return false;
        }
        T.texw = (int)wh[0]; T.texh = (int)wh[1];
        T.sootw = (int)wh[2]; T.sooth = (int)wh[3];
        int have = 0;
        for (int k = 0; k < DECALENH_TYPES; k++) {
            T.nframes[k] = nf[k] <= DECALENH_MAXFRAMES ? (int)nf[k] : 0;
            T.layers[k] = T.nframes[k] ? (int)(ly[k] & 3u) : 0;
            have += T.layers[k] != 0;
        }
        const int w = want ? want(T.theaterId) : DECALENH_WANT_ALL;
        const bool snowSet = snowToo && T.theaterId == 2;   /* (the temperate set's, TEMPERATE 2) */
        if (want)
            printf("BOOTART|decals|set=%s|id=%u|body=%d|soot=%d|snowsoot=%d\n", nm, T.theaterId,
                   (w & DECALENH_WANT_BODY) ? 1 : 0, (w & DECALENH_WANT_SOOT) ? 1 : 0,
                   (snowSet && (w & DECALENH_WANT_SNOW)) ? 1 : 0);
        if (w) {
            /* Desert's depression/rim colours stay authored; blend their coverage and
               soot density into the real sand instead of painting an opaque black card. */
            decal_desert_blend(T.theaterId,body.data(),T.texw,T.texh,g_deCell,g_deGutter,
                               soot.data(),soot.size());
            if (w & DECALENH_WANT_BODY) T.tex = decalenh_upload(body, T.texw, T.texh, 4);
            if (w & DECALENH_WANT_SOOT) T.soot = decalenh_upload(soot, T.sootw, T.sooth, 3);
            if (snowSet && (w & DECALENH_WANT_SNOW)) {
                decalenh_snow_soot(soot);
                T.sootSnow = decalenh_upload(soot, T.sootw, T.sooth, 3);
            }
            g_deTh.push_back(T);
            drawn += have;
        }
        fprintf(stderr, "decalenh: %s, %d of %d craters and scorch marks remastered\n",
                nm, have, DECALENH_TYPES);
    }
    if (want) fflush(stdout);
    fclose(f);
    fprintf(stderr, "decalenh: the body %d texels a cell, the soot %d over %d x %d cells\n",
            g_deCell, g_deSootCell, g_deSootSpan, g_deSootSpan);
    g_deHave = drawn > 0;
    return g_deHave;
}

/* ---------- overlay_arrays.h ---------- */

GLuint g_overlayArraysBuffer = 0;

/* Points GL's client arrays at the batch, with nothing else enabled. Every draw of
   the batch goes between this and overlay_arrays_end. */
void overlay_arrays_begin(const OverlayArrays& a)
{
    typedef void (APIENTRY *BindBuffer)(GLenum, GLuint);
    static BindBuffer bindBuffer = (BindBuffer)SDL_GL_GetProcAddress("glBindBuffer");
    gls_texture_limits();
    g_overlayArraysBuffer = gls_array_binding();
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    if (g_overlayArraysBuffer && bindBuffer) bindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_INDEX_ARRAY);
    glDisableClientState(GL_EDGE_FLAG_ARRAY);
    for (int unit = 1; unit < g_glsClientLimit; ++unit) {
        glClientActiveTexture(GL_TEXTURE0 + unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, a.pos.empty() ? NULL : &a.pos[0]);
    if (a.withColour) {
        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(4, GL_FLOAT, 0, a.col.empty() ? NULL : &a.col[0]);
    } else {
        glDisableClientState(GL_COLOR_ARRAY);
    }
    if (a.withTex) {
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, 0, a.tex.empty() ? NULL : &a.tex[0]);
    } else {
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
}

/* Restores every client array, and the buffer binding, to what overlay_arrays_begin
   found. The pop already puts the binding back; it is bound again by name anyway, as
   the other array paths do, and then the state cache knows it without asking. */
void overlay_arrays_end(void)
{
    typedef void (APIENTRY *BindBuffer)(GLenum, GLuint);
    static BindBuffer bindBuffer = (BindBuffer)SDL_GL_GetProcAddress("glBindBuffer");
    glPopClientAttrib();
    if (g_overlayArraysBuffer && bindBuffer) bindBuffer(GL_ARRAY_BUFFER, g_overlayArraysBuffer);
    g_glsArray = g_overlayArraysBuffer;
    g_glsArrayKnown = true;
}
