/* eyes_ra_effects.cpp -- Red Alert ore and effects.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- ra3d_ore_mod.h ---------- */

bool g_ra3dOreOn = true;
int g_ra3dOreHave = -1;
int g_ra3dOreTried = -2;

void ra3d_ore_free(void)
{
    for (int s = 0; s < 2; s++) {
        if (g_ra3dOreSet[s].tex) glDeleteTextures(1, &g_ra3dOreSet[s].tex);
        if (g_ra3dOreSet[s].spec) glDeleteTextures(1, &g_ra3dOreSet[s].spec);
        g_ra3dOreSet[s] = Ra3dOreSet();
    }
    g_ra3dOreHave = -1;
}

/* The sheet with its mip chain (box filtered), so a field seen from the game camera does
   not shimmer; the earth's fade is a broad gradient, many texels wide even at this size. */
GLuint ra3d_ore_upload(const std::vector<unsigned char>& px, int side)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    std::vector<unsigned char> cur = px, nxt;
    int s = side, level = 0;
    for (;;) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, s, s, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cur[0]);
        if (s == 1) break;
        const int h = s / 2;
        nxt.assign((size_t)h * h * 4, 0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < h; x++)
            {
                /* the colour weighted by alpha, so a faded texel does not pull its
                   neighbours' colour toward its own */
                const unsigned char* q[4] = {
                    &cur[((size_t)(2 * y) * s + 2 * x) * 4], &cur[((size_t)(2 * y) * s + 2 * x + 1) * 4],
                    &cur[((size_t)(2 * y + 1) * s + 2 * x) * 4], &cur[((size_t)(2 * y + 1) * s + 2 * x + 1) * 4] };
                int wa = 0, sum[3] = { 0, 0, 0 }, plain[3] = { 0, 0, 0 };
                for (int k = 0; k < 4; k++) {
                    wa += q[k][3];
                    for (int c = 0; c < 3; c++) { sum[c] += q[k][c] * q[k][3]; plain[c] += q[k][c]; }
                }
                unsigned char* o = &nxt[((size_t)y * h + x) * 4];
                for (int c = 0; c < 3; c++)
                    o[c] = (unsigned char)(wa > 0 ? (sum[c] + wa / 2) / wa : (plain[c] + 2) / 4);
                o[3] = (unsigned char)((wa + 2) / 4);
            }
        cur.swap(nxt);
        s = h;
        level++;
    }
    return t;
}

/* One pack (both minerals), read whole; false and nothing kept when it cannot be read. */
bool ra3d_ore_read(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> d;
    {
        unsigned char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + n);
    }
    fclose(f);
    size_t o = 0;
    bool ok = true;
    auto u32 = [&](void) -> unsigned {
        if (o + 4 > d.size()) { ok = false; return 0; }
        unsigned v; memcpy(&v, &d[o], 4); o += 4; return v;
    };
    auto f32 = [&](void) -> float {
        if (o + 4 > d.size()) { ok = false; return 0.0f; }
        float v; memcpy(&v, &d[o], 4); o += 4; return v;
    };
    if (d.size() < 16 || memcmp(&d[0], "RAORE1", 6) != 0) return false;
    o = 8;
    const unsigned ver = u32(), nsets = u32();
    if ((ver != 1 && ver != 2) || nsets != 2) return false;
    Ra3dOreSet sets[2];
    std::vector<unsigned char> sheets[2], specs[2];
    int sides[2] = { 0, 0 }, ssides[2] = { 0, 0 };
    for (unsigned s = 0; s < nsets && ok; s++) {
        Ra3dOreSet& S = sets[s];
        S.kind = (int)u32(); S.narr = (int)u32(); S.nf = (int)u32();
        S.tex = 0; S.spec = 0;
        if (!ok || S.kind != (int)s || S.narr != 4 || S.nf < 1 || S.nf > 12) return false;
        const unsigned side = u32();
        if (!ok || side < 1 || side > 2048 || (side & (side - 1))
            || o + (size_t)side * side * 4 > d.size()) return false;
        sheets[s].assign(d.begin() + o, d.begin() + o + (size_t)side * side * 4);
        sides[s] = (int)side;
        o += (size_t)side * side * 4;
        if (ver >= 2) {
            /* THE SPECULAR MAP: red how strongly a texel reflects the sun, green how tight
               its highlight is (the remastered models' maps); the earth's texels none */
            const unsigned ss = u32();
            if (!ok || ss < 1 || ss > 2048 || (ss & (ss - 1))
                || o + (size_t)ss * ss * 4 > d.size()) return false;
            specs[s].assign(d.begin() + o, d.begin() + o + (size_t)ss * ss * 4);
            ssides[s] = (int)ss;
            o += (size_t)ss * ss * 4;
        }
        const unsigned nc = u32();
        if (!ok || nc < 1 || nc > 4096) return false;
        S.clumps.resize(nc);
        for (unsigned c = 0; c < nc && ok; c++) {
            Ra3dOreClump& C = S.clumps[c];
            C.role = (int)u32();
            const unsigned nv = u32(), nt = u32();
            C.ax = f32(); C.ay = f32(); C.top = f32();
            if (!ok || nv > 65535 || nt > 200000 || o + (size_t)nv * 32 + (size_t)nt * 6 > d.size())
                return false;
            C.v.resize(nv);
            if (nv) memcpy(&C.v[0], &d[o], (size_t)nv * 32);
            o += (size_t)nv * 32;
            C.idx.resize((size_t)nt * 3);
            if (nt) memcpy(&C.idx[0], &d[o], (size_t)nt * 6);
            o += (size_t)nt * 6;
            for (size_t k = 0; k < C.idx.size(); k++)
                if (C.idx[k] >= nv) return false;
            if (C.role == 1) S.nugShape.push_back((int)c);
        }
        S.earth.resize((size_t)S.narr * S.nf);
        for (size_t k = 0; k < S.earth.size() && ok; k++) {
            S.earth[k] = (int)u32();
            if (S.earth[k] < -1 || S.earth[k] >= (int)nc) return false;
        }
        for (int a = 0; a < S.narr && ok; a++) {
            const unsigned nn = u32();
            if (!ok || nn > 256) return false;
            for (unsigned k = 0; k < nn && ok; k++) {
                Ra3dOreNug n;
                n.x = f32(); n.y = f32(); n.a = f32(); n.b = f32(); n.h = f32(); n.ang = f32();
                n.born = (int)u32();
                for (int fr = 0; fr < 12; fr++) n.size[fr] = fr < S.nf ? f32() : 0.0f;
                S.nug[a].push_back(n);
            }
            const unsigned ns = u32();
            if (!ok || ns > 256) return false;
            for (unsigned k = 0; k < ns && ok; k++) {
                Ra3dOreStone st;
                st.clump = (int)u32(); st.x = f32(); st.y = f32();
                memset(st.shown, 0, sizeof st.shown);
                if (o + (size_t)S.nf + ((4 - S.nf % 4) % 4) > d.size()) return false;
                for (int fr = 0; fr < S.nf; fr++) st.shown[fr] = d[o + fr];
                o += (size_t)S.nf + ((4 - S.nf % 4) % 4);
                if (st.clump < 0 || st.clump >= (int)nc) return false;
                S.stone[a].push_back(st);
            }
        }
        if (S.kind == 0 && S.nugShape.empty()) return false;
    }
    if (!ok || o != d.size()) return false;
    ra3d_ore_free();
    for (int s = 0; s < 2; s++) {
        g_ra3dOreSet[s] = sets[s];
        g_ra3dOreSet[s].tex = ra3d_ore_upload(sheets[s], sides[s]);
        if (ssides[s]) g_ra3dOreSet[s].spec = ra3d_ore_upload(specs[s], ssides[s]);
    }
    return true;
}

/* The current theater's pack, loaded the first time a frame needs it (a live GL context). */
bool ra3d_ore_ready(void)
{
    const int th = ra3d_ore_theater();
    if (th < 0) return false;
    if (g_ra3dOreHave == th) return true;
    if (g_ra3dOreTried == th) return false;
    g_ra3dOreTried = th;
    char path[512];
    snprintf(path, sizeof path, "%sra3d/ore/ore3d_%s.pack", g_ra3dOreDir.c_str(), th == 2 ? "WIN" : "TEM");
    if (!ra3d_ore_read(path)) {
        fprintf(stderr, "RA3D|ore|%s not read: the ore and gems keep their 1996 decals\n", path);
        ra3d_ore_free();
        return false;
    }
    g_ra3dOreHave = th;
    size_t tris[2] = { 0, 0 };
    for (int s = 0; s < 2; s++)
        for (size_t c = 0; c < g_ra3dOreSet[s].clumps.size(); c++)
            tris[s] += g_ra3dOreSet[s].clumps[c].idx.size() / 3;
    fprintf(stderr, "RA3D|ore|%s|ore clumps=%zu tris=%zu|gem clumps=%zu tris=%zu\n", path,
            g_ra3dOreSet[0].clumps.size(), tris[0], g_ra3dOreSet[1].clumps.size(), tris[1]);
    return true;
}

int g_ra3dOreLastFrame = -1;
bool g_ra3dOreSeen = false;
int g_ra3dOreCellsDrawn = 0, g_ra3dOrePiecesDrawn = 0, g_ra3dOreBuilt = 0;
int g_ra3dOreFrames[12];
int g_ra3dOreCast = 0;
long g_ra3dOreTrisDrawn = 0;
long g_ra3dOreNrmDrawn = 0, g_ra3dOreSpecDrawn = 0;
double g_ra3dOreMs = 0.0;

/* Where the parse's cells meet the states: a new cell grows in (none on a mission's first
   parse), a cell whose frame moved starts a transition from what it showed, a cell gone
   shrinks out. Called on every draw, cheap when nothing moved. */
void ra3d_ore_track(void)
{
    if (g_ra3dOreScen != g_pack.scen || g_engineFrame < g_ra3dOreLastFrame) {
        for (std::map<int, Ra3dOreState>::iterator it = g_ra3dOreState.begin(); it != g_ra3dOreState.end(); ++it)
            ra3d_ore_drop(it->second);
        g_ra3dOreState.clear();
        g_ra3dOreScen = g_pack.scen;
        g_ra3dOreSeen = false;
    }
    g_ra3dOreLastFrame = g_engineFrame;
    const float now = ra3d_ore_now();
    const float T = g_fx.tib3d_growtime;
    for (std::map<int, Ra3dOreState>::iterator it = g_ra3dOreState.begin(); it != g_ra3dOreState.end(); ++it)
        it->second.live = false;
    for (size_t i = 0; i < g_ra3dOreCells.size(); i++) {
        const Ra3dOreCell& c = g_ra3dOreCells[i];
        const int key = c.y * 512 + c.x;
        const int nf = c.kind < 4 ? 12 : 3;
        const int fr = c.frame < nf ? c.frame : nf - 1;
        std::map<int, Ra3dOreState>::iterator it = g_ra3dOreState.find(key);
        if (it == g_ra3dOreState.end() || it->second.kind != c.kind) {
            if (it != g_ra3dOreState.end()) ra3d_ore_drop(it->second);
            Ra3dOreState s;
            s.x = c.x; s.y = c.y; s.kind = c.kind;
            s.from = (g_ra3dOreSeen && T > 0.001f && it == g_ra3dOreState.end()) ? -1 : fr;
            s.to = fr;
            s.t0 = s.from == s.to ? -1.0f : now;
            s.bFrom = s.bTo = -2; s.bU = -1.0f; s.bSun = 0; s.bGround = 0;
            s.vbo = s.ibo = 0; s.pieces = 0;
            s.live = true;
            g_ra3dOreState[key] = s;
            continue;
        }
        Ra3dOreState& s = it->second;
        s.live = true;
        if (s.to != fr) {
            /* (a step that comes while the last is still under way goes on from whichever
               of its two frames the cell looks more like now) */
            const bool mid = s.t0 >= 0.0f && T > 0.001f && (now - s.t0) < 0.5f * T;
            s.from = (T > 0.001f) ? (mid ? s.from : s.to) : fr;
            s.to = fr;
            s.t0 = s.from == s.to ? -1.0f : now;
        }
    }
    for (std::map<int, Ra3dOreState>::iterator it = g_ra3dOreState.begin(); it != g_ra3dOreState.end();) {
        Ra3dOreState& s = it->second;
        if (!s.live && s.to >= 0 && g_ra3dOreSeen && T > 0.001f) {
            s.from = s.to; s.to = -1; s.t0 = now;          /* harvested away: shrinks out */
        }
        const bool done = s.t0 < 0.0f || now - s.t0 >= T;
        if (done && s.t0 >= 0.0f) { s.from = s.to; s.t0 = -1.0f; }
        if (!s.live && (s.to < 0 || !g_ra3dOreSeen || T <= 0.001f) && s.t0 < 0.0f) {
            ra3d_ore_drop(s);
            g_ra3dOreState.erase(it++);
            continue;
        }
        ++it;
    }
    g_ra3dOreSeen = true;
}

/* The earth's height over a model point (0 off it), as ore_cells.py's height_on. */
float ra3d_ore_height_on(const Ra3dOreClump* e, float x, float y)
{
    if (!e) return 0.0f;
    for (size_t t = 0; t + 2 < e->idx.size(); t += 3) {
        const Ra3dOreVert& a = e->v[e->idx[t]];
        const Ra3dOreVert& b = e->v[e->idx[t + 1]];
        const Ra3dOreVert& c = e->v[e->idx[t + 2]];
        const float d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
        if (fabsf(d) < 1e-12f) continue;
        const float w0 = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / d;
        const float w1 = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / d;
        const float w2 = 1.0f - w0 - w1;
        if (w0 >= -1e-6f && w1 >= -1e-6f && w2 >= -1e-6f)
            return w0 * a.z + w1 * b.z + w2 * c.z;
    }
    return 0.0f;
}

/* The cell's progress through its transition, eased at both ends; 1 when none. */
float ra3d_ore_u(const Ra3dOreState& s)
{
    if (s.t0 < 0.0f) return 1.0f;
    const float T = g_fx.tib3d_growtime;
    float u = T > 0.001f ? (ra3d_ore_now() - s.t0) / T : 1.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    return u * u * (3.0f - 2.0f * u);
}

/* A piece (a nugget or a stone) laid as ore_cells.py's place: scaled on its own axes,
   turned by yaw, at the model point (x, y), lifted; rigid, on the ground under its point. */
void ra3d_ore_place(Ra3dOreBuild& B, const Ra3dOreClump& C, float x, float y, float yaw,
                           float sx, float sy, float sz, float lift)
{
    if (!(sx > 0.0f) || !(sy > 0.0f) || !(sz > 0.0f) || C.v.empty()) return;
    Ra3dOreState& s = *B.s;
    const size_t base = s.v.size();
    if (base + C.v.size() > 65535) return;
    const float cy_ = cosf(yaw), sy_ = sinf(yaw);
    const float wx0 = B.cx + x, wz0 = B.cz - y;
    const float gy = terrain_y(wx0, wz0) + lift;
    for (size_t k = 0; k < C.v.size(); k++) {
        const Ra3dOreVert& q = C.v[k];
        const float px = q.x * sx, py = q.y * sy;
        const float mx = px * cy_ - py * sy_, my = px * sy_ + py * cy_;
        /* the normal through the inverse transpose: scaled by the inverse, then turned */
        float nx = q.nx / sx, ny = q.ny / sy, nz = q.nz / sz;
        const float tx = nx * cy_ - ny * sy_, ty = nx * sy_ + ny * cy_;
        nx = tx; ny = ty;
        const float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-9f) { nx /= nl; ny /= nl; nz /= nl; }
        /* model (east, north, up) to the world (x east, y up, z south) */
        float dd = nx * B.lx + nz * B.ly - ny * B.lz;
        if (dd < 0.0f) dd = 0.0f;
        float sh = RA3D_ORE_FLOOR + RA3D_ORE_RANGE * dd;
        if (sh > 1.0f) sh = 1.0f;
        Ra3dOreGpuV o;
        o.p[0] = wx0 + mx; o.p[1] = gy + q.z * sz; o.p[2] = wz0 - my;
        o.uv[0] = q.u; o.uv[1] = q.v;
        o.c[0] = o.c[1] = o.c[2] = (unsigned char)(sh * 255.0f + 0.5f);
        o.c[3] = 255;
        o.n[0] = nx; o.n[1] = nz; o.n[2] = -ny;
        s.v.push_back(o);
    }
    for (size_t k = 0; k < C.idx.size(); k++) s.is.push_back((unsigned short)(base + C.idx[k]));
    B.pieces++;
}

/* An earth draped on the ground under every corner, at this alpha. */
void ra3d_ore_earth(Ra3dOreBuild& B, const Ra3dOreClump* e, float alpha)
{
    if (!e || alpha <= 0.001f || e->v.empty()) return;
    Ra3dOreState& s = *B.s;
    const size_t base = s.v.size();
    if (base + e->v.size() > 65535) return;
    const unsigned char a = (unsigned char)(alpha * 255.0f + 0.5f);
    for (size_t k = 0; k < e->v.size(); k++) {
        const Ra3dOreVert& q = e->v[k];
        Ra3dOreGpuV o;
        o.p[0] = B.cx + q.x; o.p[2] = B.cz - q.y;
        o.p[1] = terrain_y(o.p[0], o.p[2]) + q.z + RA3D_ORE_EARTH_LIFT;
        o.uv[0] = q.u; o.uv[1] = q.v;
        o.c[0] = o.c[1] = o.c[2] = 255; o.c[3] = a;
        o.n[0] = 0.0f; o.n[1] = 1.0f; o.n[2] = 0.0f;
        s.v.push_back(o);
    }
    for (size_t k = 0; k < e->idx.size(); k++) s.ie.push_back((unsigned short)(base + e->idx[k]));
}

void ra3d_ore_build(Ra3dOreState& s, float u, float lx, float ly, float lz)
{
    s.v.clear(); s.ie.clear(); s.is.clear();
    const Ra3dOreSet& S = g_ra3dOreSet[s.kind < 4 ? 0 : 1];
    const int arr = s.kind & 3;
    Ra3dOreBuild B;
    B.s = &s; B.cx = (float)s.x + 0.5f; B.cz = (float)s.y + 0.5f;
    B.lx = lx; B.ly = ly; B.lz = lz; B.pieces = 0;
    const int f0 = s.t0 < 0.0f ? s.to : s.from, f1 = s.to;
    const Ra3dOreClump* e0 = (f0 >= 0 && f0 < S.nf && S.earth[(size_t)arr * S.nf + f0] >= 0)
                           ? &S.clumps[(size_t)S.earth[(size_t)arr * S.nf + f0]] : NULL;
    const Ra3dOreClump* e1 = (f1 >= 0 && f1 < S.nf && S.earth[(size_t)arr * S.nf + f1] >= 0)
                           ? &S.clumps[(size_t)S.earth[(size_t)arr * S.nf + f1]] : NULL;
    if (f0 == f1) { e0 = e1; u = 1.0f; }
    /* the earths: the old fading out under the new fading in */
    if (e0 != e1) ra3d_ore_earth(B, e0, 1.0f - u);
    ra3d_ore_earth(B, e1, f0 == f1 ? 1.0f : u);
    if (S.kind == 0) {
        const std::vector<Ra3dOreNug>& nugs = S.nug[arr];
        const int nshapes = (int)S.nugShape.size();
        for (size_t k = 0; k < nugs.size(); k++) {
            const Ra3dOreNug& n = nugs[k];
            const float sz0 = f0 >= 0 ? n.size[f0] : 0.0f, sz1 = f1 >= 0 ? n.size[f1] : 0.0f;
            const float sz = sz0 + (sz1 - sz0) * u;
            if (sz <= 0.0f) continue;
            const unsigned h1 = tib3d_hash(s.x, s.y, (unsigned)k * 3u + 0x7101u);
            const unsigned h2 = tib3d_hash(s.x, s.y, (unsigned)k * 3u + 0x7102u);
            const Ra3dOreClump& v = S.clumps[(size_t)S.nugShape[(h1 >> 8) % (unsigned)nshapes]];
            const float kk = RA3D_ORE_NUG_SCALE * sz;
            const float yaw = n.ang + 0.5f * ((float)(h2 & 1023u) / 1023.0f - 0.5f);
            const float a_ = n.a > n.b ? n.a : n.b;
            const float b_ = n.b > a_ / RA3D_ORE_ROUND ? n.b : a_ / RA3D_ORE_ROUND;
            const float h_ = n.h > RA3D_ORE_NUG_H * b_ ? n.h : RA3D_ORE_NUG_H * b_;
            const float z = ra3d_ore_height_on(e0, n.x, n.y) * (1.0f - u) + ra3d_ore_height_on(e1, n.x, n.y) * u;
            ra3d_ore_place(B, v, n.x, n.y, yaw, a_ * kk / v.ax, b_ * kk / v.ay, h_ * kk / v.top, z);
            /* its companion, where the earth is under it, growing in with the frame that has it */
            const float ang = 6.2831853f * (float)((h2 >> 12) & 1023u) / 1023.0f;
            const float dist = (a_ + 0.6f * b_) * kk * 1.25f;
            const float cx = n.x + dist * cosf(ang), cy = n.y + dist * sinf(ang);
            const float z0 = ra3d_ore_height_on(e0, cx, cy), z1 = ra3d_ore_height_on(e1, cx, cy);
            const float p0 = (ra3d_ore_companion(n, f0) && z0 > 0.0f) ? 1.0f : 0.0f;
            const float p1 = (ra3d_ore_companion(n, f1) && z1 > 0.0f) ? 1.0f : 0.0f;
            const float pc = p0 + (p1 - p0) * u;
            if (pc <= 0.0f) continue;
            const Ra3dOreClump& w = (h1 & 1u) ? v
                : S.clumps[(size_t)S.nugShape[(h1 >> 12) % (unsigned)nshapes]];
            const float k2 = kk * 0.45f * pc;
            ra3d_ore_place(B, w, cx, cy, ang, b_ * k2 / w.ax, b_ * k2 / w.ay, h_ * k2 / w.top,
                           z0 * (1.0f - u) + z1 * u);
        }
    } else {
        const std::vector<Ra3dOreStone>& st = S.stone[arr];
        for (size_t k = 0; k < st.size(); k++) {
            const Ra3dOreStone& q = st[k];
            const float p0 = (f0 >= 0 && q.shown[f0]) ? 1.0f : 0.0f;
            const float p1 = (f1 >= 0 && q.shown[f1]) ? 1.0f : 0.0f;
            const float sc = p0 + (p1 - p0) * u;
            if (sc <= 0.0f) continue;
            const float z = ra3d_ore_height_on(e0, q.x, q.y) * (1.0f - u) + ra3d_ore_height_on(e1, q.x, q.y) * u;
            ra3d_ore_place(B, S.clumps[(size_t)q.clump], q.x, q.y, 0.0f, sc, sc, sc, z);
        }
    }
    s.pieces = B.pieces;
}

/* One cell's buffers on the card, written when its geometry was rebuilt. */
void ra3d_ore_upload_cell(Ra3dOreState& s)
{
    if (!grass_buf_load() || s.v.empty()) return;
    if (!s.vbo) gr_glGenBuffers(1, &s.vbo);
    if (!s.ibo) gr_glGenBuffers(1, &s.ibo);
    gr_glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(s.v.size() * sizeof(Ra3dOreGpuV)), &s.v[0], GL_STATIC_DRAW);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    std::vector<unsigned short> all(s.ie);
    all.insert(all.end(), s.is.begin(), s.is.end());
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo);
    gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(all.size() * sizeof(unsigned short)),
                    all.empty() ? NULL : &all[0], GL_STATIC_DRAW);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

/* The cell's earth (part 0) or its pieces (part 1). */
long ra3d_ore_draw_cell(const Ra3dOreState& s, int part)
{
    const std::vector<unsigned short>& ix = part ? s.is : s.ie;
    if (ix.empty() || s.v.empty()) return 0;
    const GLsizei stride = (GLsizei)sizeof(Ra3dOreGpuV);
    if (s.vbo && s.ibo) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo);
        glVertexPointer(3, GL_FLOAT, stride, (const void*)0);
        glTexCoordPointer(2, GL_FLOAT, stride, (const void*)(sizeof(float) * 3));
        glColorPointer(4, GL_UNSIGNED_BYTE, stride, (const void*)(sizeof(float) * 5));
        glDrawElements(GL_TRIANGLES, (GLsizei)ix.size(), GL_UNSIGNED_SHORT,
                       (const void*)(part ? s.ie.size() * sizeof(unsigned short) : 0));
    } else {
        const unsigned char* b = (const unsigned char*)&s.v[0];
        glVertexPointer(3, GL_FLOAT, stride, b);
        glTexCoordPointer(2, GL_FLOAT, stride, b + sizeof(float) * 3);
        glColorPointer(4, GL_UNSIGNED_BYTE, stride, b + sizeof(float) * 5);
        glDrawElements(GL_TRIANGLES, (GLsizei)ix.size(), GL_UNSIGNED_SHORT, &ix[0]);
    }
    return (long)ix.size() / 3;
}

unsigned g_ra3dOrePrepared = 0;
double g_ra3dOrePrepMs = 0.0;

void ra3d_ore_prepare(void)
{
    if (g_ra3dOrePrepared == g_drawFrameSerial + 1u) return;
    g_ra3dOrePrepared = g_drawFrameSerial + 1u;
    g_ra3dOreView.clear();
    g_ra3dOreBuilt = 0;
    memset(g_ra3dOreFrames, 0, sizeof g_ra3dOreFrames);
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ra3d_ore_track();
    fx_sun_dir();
    const float lx = -g_fxSunDir[0], ly = -g_fxSunDir[1], lz = -g_fxSunDir[2];
    unsigned sun = 2166136261u;
    {
        const float q[3] = { lx, ly, lz };
        for (int k = 0; k < 3; k++) sun = (sun ^ (unsigned)(int)(q[k] * 4096.0f)) * 16777619u;
    }
    for (std::map<int, Ra3dOreState>::iterator it = g_ra3dOreState.begin(); it != g_ra3dOreState.end(); ++it) {
        Ra3dOreState& s = it->second;
        if (!g_viewValid || !cell_in_view(s.x, s.y) || !cell_shown(s.x, s.y) || shroud_cell_hidden(s.x, s.y))
            continue;
        const float u = ra3d_ore_u(s);
        const int f0 = s.t0 < 0.0f ? s.to : s.from;
        if (s.bFrom != f0 || s.bTo != s.to || s.bU != u || s.bSun != sun || s.bGround != g_groundGen) {
            ra3d_ore_build(s, u, lx, ly, lz);
            s.bFrom = f0; s.bTo = s.to; s.bU = u; s.bSun = sun; s.bGround = g_groundGen;
            ra3d_ore_upload_cell(s);
            g_ra3dOreBuilt++;
        }
        if (s.v.empty()) continue;
        if (s.to >= 0 && s.to < 12) g_ra3dOreFrames[s.to]++;
        g_ra3dOreView.push_back(&s);
    }
    g_ra3dOrePrepMs = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

/* THE PASS, after the ground's decals (cnc_eyes.cpp). */
void ra3d_ore_draw(void)
{
    g_ra3dOreCellsDrawn = g_ra3dOrePiecesDrawn = 0;
    g_ra3dOreTrisDrawn = 0;
    g_ra3dOreNrmDrawn = g_ra3dOreSpecDrawn = 0;   /* (the light pass's two, later this frame) */
    if (!ra3d_ore_drawn()) {
        g_ra3dOreBuilt = 0;
        memset(g_ra3dOreFrames, 0, sizeof g_ra3dOreFrames);
        return;
    }
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ra3d_ore_prepare();
    const std::vector<Ra3dOreState*>& draw = g_ra3dOreView;
    if (!draw.empty()) {
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POLYGON_BIT
                     | GL_TEXTURE_BIT | GL_CURRENT_BIT);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_LIGHTING);
        glDisable(GL_CULL_FACE);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_DEPTH_TEST);
        /* THE EARTHS, blended by the sheet's alpha (their faded edges), over the ground */
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        for (int set = 0; set < 2; set++) {
            glBindTexture(GL_TEXTURE_2D, g_ra3dOreSet[set].tex);
            for (size_t i = 0; i < draw.size(); i++)
                if ((draw[i]->kind < 4 ? 0 : 1) == set) g_ra3dOreTrisDrawn += ra3d_ore_draw_cell(*draw[i], 0);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        /* THE NUGGETS AND THE STONES, solid */
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        for (int set = 0; set < 2; set++) {
            glBindTexture(GL_TEXTURE_2D, g_ra3dOreSet[set].tex);
            for (size_t i = 0; i < draw.size(); i++)
                if ((draw[i]->kind < 4 ? 0 : 1) == set) {
                    g_ra3dOreTrisDrawn += ra3d_ore_draw_cell(*draw[i], 1);
                    g_ra3dOrePiecesDrawn += draw[i]->pieces;
                }
        }
        if (grass_buf_load()) {
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        glPopClientAttrib();
        glPopAttrib();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    g_ra3dOreCellsDrawn = (int)draw.size();
    g_ra3dOreMs = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
    if (g_ra3dOrePrepMs > g_ra3dOreMs) g_ra3dOreMs = g_ra3dOrePrepMs;
}

/* THE NUGGETS AND THE STONES CAST into the sun's shadow map, as the models standing round
   them do (fx_draw_shadow_casters, its opaque half): the pieces of every cell in the view
   (its margin round it), depth only; the earths, which lie on the ground, cast nothing. */
void ra3d_ore_cast(void)
{
    g_ra3dOreCast = 0;
    if (!ra3d_ore_drawn()) return;
    ra3d_ore_prepare();
    if (g_ra3dOreView.empty()) return;
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    const GLsizei stride = (GLsizei)sizeof(Ra3dOreGpuV);
    for (size_t i = 0; i < g_ra3dOreView.size(); i++) {
        const Ra3dOreState& s = *g_ra3dOreView[i];
        if (s.is.empty()) continue;
        if (s.vbo && s.ibo) {
            gr_glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo);
            glVertexPointer(3, GL_FLOAT, stride, (const void*)0);
            glDrawElements(GL_TRIANGLES, (GLsizei)s.is.size(), GL_UNSIGNED_SHORT,
                           (const void*)(s.ie.size() * sizeof(unsigned short)));
        } else {
            glVertexPointer(3, GL_FLOAT, stride, &s.v[0]);
            glDrawElements(GL_TRIANGLES, (GLsizei)s.is.size(), GL_UNSIGNED_SHORT, &s.is[0]);
        }
        g_ra3dOreCast++;
    }
    if (grass_buf_load()) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }
    glPopClientAttrib();
}

/* The pieces of every cell in the view, with their normals and texture coordinates, under
   whatever program and texture the caller set; the colour array off (the programs read
   gl_Color.a as "self-lit", which no piece is). */
long ra3d_ore_draw_pieces(GLuint* texOf)
{
    long tris = 0;
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 0.0f);
    const GLsizei stride = (GLsizei)sizeof(Ra3dOreGpuV);
    for (int set = 0; set < 2; set++) {
        if (texOf && !texOf[set]) continue;
        if (texOf) glBindTexture(GL_TEXTURE_2D, texOf[set]);
        for (size_t i = 0; i < g_ra3dOreView.size(); i++) {
            const Ra3dOreState& s = *g_ra3dOreView[i];
            if ((s.kind < 4 ? 0 : 1) != set || s.is.empty()) continue;
            if (s.vbo && s.ibo) {
                gr_glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
                gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo);
                glVertexPointer(3, GL_FLOAT, stride, (const void*)0);
                glTexCoordPointer(2, GL_FLOAT, stride, (const void*)(sizeof(float) * 3));
                glNormalPointer(GL_FLOAT, stride, (const void*)(sizeof(float) * 5 + 4));
                glDrawElements(GL_TRIANGLES, (GLsizei)s.is.size(), GL_UNSIGNED_SHORT,
                               (const void*)(s.ie.size() * sizeof(unsigned short)));
            } else {
                const unsigned char* b = (const unsigned char*)&s.v[0];
                glVertexPointer(3, GL_FLOAT, stride, b);
                glTexCoordPointer(2, GL_FLOAT, stride, b + sizeof(float) * 3);
                glNormalPointer(GL_FLOAT, stride, b + sizeof(float) * 5 + 4);
                glDrawElements(GL_TRIANGLES, (GLsizei)s.is.size(), GL_UNSIGNED_SHORT, &s.is[0]);
            }
            tris += (long)s.is.size() / 3;
        }
    }
    if (grass_buf_load()) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }
    glPopClientAttrib();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    return tris;
}

/* Into the normal target (fx_draw_terrain_normals, Red Alert's branch). */
void ra3d_ore_draw_normals(void)
{
    g_ra3dOreNrmDrawn = 0;
    if (!ra3d_ore_drawn()) return;
    ra3d_ore_prepare();
    if (g_ra3dOreView.empty()) return;
    const GLuint prog = ebld_nrm_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1i(prog, "uCut", 0);
    fx_set1f(prog, "uClass", RA3D_ORE_NORMAL_CLASS);
    fx_set1f(prog, "uEmitClass", RA3D_ORE_NORMAL_CLASS);
    GLuint tex[2] = { g_ra3dOreSet[0].tex, g_ra3dOreSet[1].tex };
    g_ra3dOreNrmDrawn = ra3d_ore_draw_pieces(tex);
    fx_glUseProgram((GLuint)was);
}

/* THE GRASS DOES NOT GROW THROUGH THE ORE. Enhanced's grass blades (grass_field.h) stand on
   every grassy cell, and they stood up through the dirt beds and the gold; a cell drawn
   here claims its ground for the tick as a building's footprint does (one rectangle a run
   of cells along a row), so the blades are cleared under the field and its edge. Called on
   every parse, before the grass records the tick. */
void ra3d_ore_grass_claims(void)
{
    if (!g_raModule || g_fx.dos_classic || !g_ra3dOreOn || ra3d_ore_off() || !g_fx.enabled || !g_fx.tib3d
        || g_ra3dOreCells.empty() || !ra3d_ore_ready()) return;
    std::vector<int> keys;
    keys.reserve(g_ra3dOreCells.size());
    for (size_t i = 0; i < g_ra3dOreCells.size(); i++)
        keys.push_back(g_ra3dOreCells[i].y * 512 + g_ra3dOreCells[i].x);
    std::sort(keys.begin(), keys.end());
    for (size_t i = 0; i < keys.size();) {
        size_t j = i + 1;
        while (j < keys.size() && keys[j] == keys[j - 1] + 1) j++;
        const int y = keys[i] / 512, x0 = keys[i] % 512, x1 = keys[j - 1] % 512 + 1;
        grass_crush_note_rect((float)x0, (float)y, (float)x1, (float)(y + 1));
        i = j;
    }
}

/* `raore`: a line per cell the engine's map holds (its arrangement, the frame the engine
   draws, what is shown and whether this frame drew it), a line per ore mine, and the
   totals. */
void ra3d_ore_dump(void)
{
    const bool on = ra3d_ore_drawn();
    for (size_t i = 0; i < g_ra3dOreCells.size(); i++) {
        const Ra3dOreCell& c = g_ra3dOreCells[i];
        std::map<int, Ra3dOreState>::const_iterator it = g_ra3dOreState.find(c.y * 512 + c.x);
        const Ra3dOreState* s = it == g_ra3dOreState.end() ? NULL : &it->second;
        printf("RA3DORE|cell|%s|cell=%d,%d|frame=%d|shown=%d|from=%d|u=%.2f|pieces=%d|tris=%zu|built=%d|view=%d\n",
               RA3D_ORE_NAMES[c.kind & 7], c.x, c.y, c.frame, s ? s->to : -1, s ? s->from : -1,
               s ? ra3d_ore_u(*s) : 0.0f, s ? s->pieces : 0, s ? (s->ie.size() + s->is.size()) / 3 : 0,
               s && s->bTo >= 0 ? 1 : 0, cell_in_view(c.x, c.y) ? 1 : 0);
    }
    int mines = 0, minesDrawn = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_TERRAIN || strcmp(o.type, "MINE")) continue;
        const int m = ebld_model_of(o.type);
        const bool ready = ebld_ra_ready(o);
        mines++;
        if (ready) minesDrawn++;
        printf("RA3DORE|mine|cell=%d,%d|at=%.3f,%.3f|model=%d|theater=%d|ready=%d|drawn=%ld\n",
               o.cx, o.cy, o.wx, o.wz, m, m >= 0 ? g_ebld[(size_t)m].theater : -9, ready ? 1 : 0,
               m >= 0 ? (long)g_ebld[(size_t)m].drawn : 0L);
    }
    std::string fr;
    for (int k = 0; k < 12; k++) {
        char b[16];
        snprintf(b, sizeof b, "%s%d", k ? "," : "", g_ra3dOreFrames[k]);
        fr += b;
    }
    printf("RA3DORE|end|on=%d|theater=%s|loaded=%d|cells=%zu|states=%zu|drawn=%d|pieces=%d|tris=%ld|built=%d|ms=%.3f|frames=%s|cast=%d|mines=%d|minesdrawn=%d|minecards=%d|oredecals=%d|specmaps=%d|nrmtris=%ld|spectris=%ld\n",
           on ? 1 : 0, g_pack.theater, g_ra3dOreHave, g_ra3dOreCells.size(), g_ra3dOreState.size(),
           g_ra3dOreCellsDrawn, g_ra3dOrePiecesDrawn, g_ra3dOreTrisDrawn, g_ra3dOreBuilt, g_ra3dOreMs,
           fr.c_str(), g_ra3dOreCast, mines, minesDrawn, g_ra3dMineCards, g_ra3dOreDecals,
           (g_ra3dOreSet[0].spec ? 1 : 0) + (g_ra3dOreSet[1].spec ? 1 : 0), g_ra3dOreNrmDrawn, g_ra3dOreSpecDrawn);
    fflush(stdout);
}

/* ---------- ra3d_effects_mod.h ---------- */

const Ra3dAnimMap RA3D_ANIM_MAP[] = {
    {  0, "FBALL1",   0 },   /* the large fireball; a building's death becomes FRAG3 */
    {  1, "FB2",     33 },   /* the flame thrower's fading puff: the tiny flame, FIRE_TINY */
    {  2, "FRAG1",    2 },
    {  3, "VEH-HIT1", 4 },
    {  4, "VEH-HIT2", 5 },
    {  5, "VEH-HIT3", 6 },
    {  6, "ART-EXP1", 7 },
    {  7, "NAPALM1",  8 },
    {  8, "NAPALM2",  9 },
    {  9, "NAPALM3", 10 },
    { 10, "SMOKEY",  11 },   /* a rocket's trail puff, SMOKE_PUFF */
    { 11, "PIFF",    12 },
    { 12, "PIFFPIFF",13 },
    { 13, "FIRE3",   30 },   /* FIRE_SMALL */
    { 14, "FIRE2",   31 },   /* FIRE_MED */
    { 15, "FIRE1",   32 },   /* FIRE_MED2 */
    { 16, "FIRE4",   33 },   /* FIRE_TINY */
    { 17, "GUNFIRE", 34 },   /* the cannon flash, MUZZLE_FLASH */
    { 18, "SMOKE_M", 35 },   /* empty on the cartridge, as in Tiberian Dawn */
    { 19, "BURN-S",  36 }, { 20, "BURN-M", 37 }, { 21, "BURN-L", 38 },
    { 22, "BURN-S",  39 }, { 23, "BURN-M", 40 }, { 24, "BURN-L", 41 },   /* ON_FIRE_* */
    { 25, "SAMFIRE", 42 }, { 26, "SAMFIRE", 43 }, { 27, "SAMFIRE", 44 }, { 28, "SAMFIRE", 45 },
    { 29, "SAMFIRE", 46 }, { 30, "SAMFIRE", 47 }, { 31, "SAMFIRE", 48 }, { 32, "SAMFIRE", 49 },
    { 33, "MINIGUN", 50 }, { 34, "MINIGUN", 51 }, { 35, "MINIGUN", 52 }, { 36, "MINIGUN", 53 },
    { 37, "MINIGUN", 54 }, { 38, "MINIGUN", 55 }, { 39, "MINIGUN", 56 }, { 40, "MINIGUN", 57 },
    { 41, "SMOKLAND",58 },   /* LZ_SMOKE */
    { 52, "FLMSPT",  72 },   /* the oil pump's flame spout: empty, as in Tiberian Dawn */
    { 60, "ATOMSFX", 60 },   /* the atom bomb */
    { 69, "FLAK",     4 },   /* a flak burst against aircraft: the small fireball, VEH_HIT1 */
    { 78, "VEH-HIT2", 5 },   /* a mine going off, drawn by Red Alert with VEH-HIT2's art */
    /* the remaster's invisible companions (FIRE3, FIRE2, FIRE1, FIRE4 and the beacon),
       which no recipe answers in either game */
    { 84, "FIRE3",   80 }, { 85, "FIRE2", 81 }, { 86, "FIRE1", 82 }, { 87, "FIRE4", 83 },
    { 88, "BEACON",  84 },
};

bool ra3d_anim_card(const EfxAnim& a)
{
    if (ra3d_anim_companion(a)) return false;
    /* (an anim a structure's model plays as its own clip: the Allied Tech Center's doors) */
    if (ebld_ra_anim_played(a)) return false;
    /* (and an electrocution, and a corpse with no 3D body under it, keep theirs under
       their own effects: ra3d_efxm_mod.h) */
    return !g_efxEnhOn || a.type == EFX_TYPE_HOST || ra3d_efxm_keeps_card(a);
}

/* Red Alert's RTTI (redalert/defines.h) as the object list's kind and the layer export's
   record type, for the objects an anim can ride. */
bool ra3d_rtti_kind(int rtti, ObjKind* kind, int* layer)
{
    switch (rtti) {
    case 13: *kind = K_INFANTRY; *layer = INFANTRY; return true;
    case 28: *kind = K_UNIT;     *layer = UNIT;     return true;
    case 1:  *kind = K_AIRCRAFT; *layer = AIRCRAFT; return true;
    case 5:  *kind = K_BUILDING; *layer = BUILDING; return true;
    case 30: *kind = K_VESSEL;   *layer = VESSEL;   return true;
    case 24: *kind = K_TERRAIN;  *layer = TERRAIN;  return true;
    default: return false;
    }
}

/* THE TOP OF A MODEL OVER A POINT, in world cells: the highest solid face (neither the
   shadow plate nor glass) whose plan holds (px, pz), the model standing at (cx, cz) with
   no turn, as the sprite pass and draw_mesh stand a building. The ground there when no
   face covers the point. Remembered per model and point, which do not move. */
float ra3d_model_top(int mi, float cx, float cz, float px, float pz)
{
    const float ground = terrain_y(cx, cz);
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return terrain_y(px, pz);
    static std::map<long long, float> memo;
    const long long key = ((long long)mi << 40)
                        ^ ((long long)(unsigned)(int)floorf((px - cx) * 64.0f) & 0xFFFFF) << 20
                        ^ ((long long)(unsigned)(int)floorf((pz - cz) * 64.0f) & 0xFFFFF);
    std::map<long long, float>::const_iterator m = memo.find(key);
    if (m != memo.end()) return ground + m->second;
    const float x = (px - cx) / MODEL_SCALE, z = (pz - cz) / MODEL_SCALE;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    float best = -1e9f;
    for (size_t i = 0; i < tris.size(); i++) {
        const PackTri& t = tris[i];
        if (t.mode == MODE_SHADOW || t.mode == MODE_XLU) continue;
        const float x0 = t.v[0].x, z0 = t.v[0].z, x1 = t.v[1].x, z1 = t.v[1].z;
        const float x2 = t.v[2].x, z2 = t.v[2].z;
        const float d = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2);
        if (fabsf(d) < 1e-6f) continue;                          /* edge on */
        const float a = ((z1 - z2) * (x - x2) + (x2 - x1) * (z - z2)) / d;
        const float b = ((z2 - z0) * (x - x2) + (x0 - x2) * (z - z2)) / d;
        const float c = 1.0f - a - b;
        if (a < 0.0f || b < 0.0f || c < 0.0f) continue;
        const float y = a * t.v[0].y + b * t.v[1].y + c * t.v[2].y;
        if (y > best) best = y;
    }
    const float lift = best > -1e8f ? best * MODEL_SCALE : terrain_y(px, pz) - ground;
    if (memo.size() > 4096) memo.clear();
    memo[key] = lift;
    return ground + lift;
}

/* A DEAD BUILDING'S PLOT, as effects_mod.h asks it (g_efxDeadFootprint) to turn the
   engine's fireballs into one building blast: only while the building on it is dying,
   and never a barrel's. Red Alert raises the large fireball for heavy hits
   too (Combat_Anim: a V2's warhead, a tank's shell at full damage), and on a standing
   building each of those took a whole building's death; its explosive barrels (BARL,
   BRL3) are structures of one cell, and a row of them going up took a building's blast
   each, which whited the screen out. Both go up as the large fireball off a building's
   plot does (FRAG2). A dying building is still in the dump, at no strength, on the tick its
   fireballs are raised (each delayed one is listed from that tick on); a plot whose
   building has already left the dump is a fireball landing where one stood, a barrel's
   in a chain of them going up. */
int ra3d_dead_footprint(int cx, int cy)
{
    const int k = dead_footprint_at(cx, cy);
    if (k < 0) return k;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING || o.limbo || o.cy * g_gridW + o.cx != k) continue;
        if (!strcmp(o.type, "BARL") || !strcmp(o.type, "BRL3")) return -1;
        return o.str <= 0 ? k : -1;
    }
    return -1;
}

int g_ra3dEfxCard = 0, g_ra3dEfxRoof = 0, g_ra3dEfxPlot = 0, g_ra3dEfxTrail = 0;

/* THE HOST'S ANSWER to effects_mod.h's g_efxBaseOf, under Red Alert. */
bool ra3d_efx_base(const EfxAnim& an, float out[3])
{
    if (!g_raModule || g_fx.dos_classic) return false;
    /* a building's death blast: at the middle of its plot */
    if (an.type == 0 && an.attref < 0 && g_efxDeadFootprint) {
        const int k = efx_fb_footprint(an, g_efxStepFrame);
        if (k < 0) return false;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || o.cy * g_gridW + o.cx != k) continue;
            out[0] = o.ex; out[1] = efx_ground(o.ex, o.ez); out[2] = o.ez;
            g_ra3dEfxPlot++;
            return true;
        }
        return false;
    }
    /* A ROCKET'S TRAIL PUFF AT THE ROCKET'S HEIGHT. BulletClass lays its smoke (and a
       flame ball its fading puffs) at its own ground point, which is where the 2D game
       draws it too, under the rocket it draws that far up the screen; in 3D the rocket
       flies at its height (ra3d_sprites_mod.h), so a puff is laid as high as the nearest
       rocket in the air was when the puff was first seen, and keeps that height; a V2's
       rocket drawn on its own arc (evhc_mod.h) lays it at the arc's height there. A rocket
       fired from the air is drawn off the engine's point (efx_air_shots): it is matched by
       the engine's point, and the puff moved with it as it was when the puff was seen. */
    if (an.attref < 0 && (an.etype == 10 || an.etype == 1)) {
        struct Trail { int seen; float y, dx, dz; };
        static std::map<int, Trail> trails;
        const int key = (an.etype << 16) | (an.id & 0xFFFF);
        std::map<int, Trail>::iterator t = trails.find(key);
        if (t == trails.end() || g_efxStepFrame - t->second.seen > 2) {
            Trail n = { g_efxStepFrame, -1e9f, 0.0f, 0.0f };
            float best = 0.75f * 0.75f;
            for (size_t i = 0; i < g_efxBullets.size(); i++) {
                const EfxBullet& b = g_efxBullets[i];
                if (b.alt <= 0) continue;
                const float dx = b.ewx - an.wx, dz = b.ewz - an.wz, d2 = dx * dx + dz * dz;
                if (d2 < best) {
                    best = d2;
                    float arc;
                    n.dx = b.wx - b.ewx; n.dz = b.wz - b.ewz;
                    n.y = evhc_v2_trail_y(b.id, an.wx, an.wz, &arc)
                        ? arc : efx_ground(an.wx + n.dx, an.wz + n.dz) + efx_bullet_lift(b);
                }
            }
            if (trails.size() > 512) trails.clear();
            t = trails.insert(std::make_pair(key, n)).first;
            t->second = n;
        }
        t->second.seen = g_efxStepFrame;
        if (t->second.y < -1e8f) return false;
        out[0] = an.wx + t->second.dx; out[1] = t->second.y; out[2] = an.wz + t->second.dz;
        g_ra3dEfxTrail++;
        return true;
    }
    ObjKind kind; int layer;
    if (!ra3d_rtti_kind(an.attkind, &kind, &layer)) return false;
    /* A TREE'S FIRE. The dump names the terrain an anim rides by its RTTI alone, with no
       heap id (Catch_Fire's flames on a tree), so the tree is the terrain card nearest the
       flames: they sit on its crown, within a cell of the picture's centre. */
    if (an.attref < 0 && kind == K_TERRAIN) {
        const Ra3dBodyCard* best = NULL;
        float bd = 1.5f * 1.5f;
        for (std::map<long long, Ra3dBodyCard>::const_iterator b = g_ra3dBodyCards.begin();
             b != g_ra3dBodyCards.end(); ++b) {
            if ((int)(b->first >> 32) != layer) continue;
            const float dx = an.wx - b->second.cx, dz = an.wz - b->second.cz;
            if (dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; best = &b->second; }
        }
        if (!best) return false;
        const float dx = an.wx - best->cx, dz = an.wz - best->cz;
        for (int k = 0; k < 3; k++)
            out[k] = best->c[k] + g_ra3dBodyR[k] * dx - g_ra3dBodyU[k] * dz;
        g_ra3dEfxCard++;
        return true;
    }
    if (an.attref < 0) return false;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id != an.attref || o.kind != kind) continue;
        /* a building its model draws: on the roof over the anim's point */
        if (kind == K_BUILDING && ebld_ra_ready(o)) {
            out[0] = an.wx; out[2] = an.wz;
            out[1] = ra3d_model_top(ebld_ra_pick_mesh(o), o.ex, o.ez, an.wx, an.wz) + 0.02f;
            g_ra3dEfxRoof++;
            return true;
        }
        break;
    }
    /* an object drawn as its card: the point of the 2D picture, on the card */
    const std::map<long long, Ra3dBodyCard>::const_iterator b =
        g_ra3dBodyCards.find(((long long)layer << 32) | (unsigned)an.attref);
    if (b == g_ra3dBodyCards.end()) return false;
    const float dx = an.wx - b->second.cx, dz = an.wz - b->second.cz;
    for (int k = 0; k < 3; k++)
        out[k] = b->second.c[k] + g_ra3dBodyR[k] * dx - g_ra3dBodyU[k] * dz;
    g_ra3dEfxCard++;
    return true;
}

long g_ra3dSmokeSpawned = 0;

void ra3d_damage_smoke(int frame)
{
    if (!g_raModule || !g_efxEnhOn || ((unsigned)frame & 3u)) return;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING || o.limbo || o.id < 0 || o.str <= 0) continue;
        if (!cart_is_damaged(o) || building_constructing(o) || ebld_ra_civil(o.type)) continue;
        /* (a structure with its stages burns and smokes from its own damaged model) */
        if (ebld_ra_stages(o)) continue;
        if (!ebld_ra_ready(o) || shroud_cell_hidden(o.cx, o.cy)) continue;
        const int mi = ebld_ra_pick_mesh(o);
        const int fw = o.fw > 0 ? o.fw : 1;
        const int n = fw > 2 ? 2 : 1;
        for (int p = 0; p < n; p++) {
            const float px = o.ex + (n == 2 ? (p ? 0.25f : -0.25f) * (float)fw : 0.0f), pz = o.ez;
            const unsigned h = efx_hash(0x52414453u, (unsigned)o.id, (unsigned)p, (unsigned)frame);
            const float j0 = ((float)(int)( h        & 0xFFu) - 127.0f) * 0.004f;
            const float j2 = ((float)(int)((h >> 16) & 0xFFu) - 127.0f) * 0.004f;
            EfxPart q;
            memset(&q, 0, sizeof q);
            q.x = px; q.z = pz;
            q.y = ra3d_model_top(mi, o.ex, o.ez, px, pz) + 0.05f;
            q.sx = q.x; q.sy = q.y; q.sz = q.z;
            q.vx = j0 * EFX_U;
            q.vy = 8.1f * EFX_U;
            q.vz = j2 * EFX_U;
            q.ay = 0.5f * EFX_U;
            q.az = -0.1f * EFX_U;
            q.hw = 31.0f * EFX_U;
            q.grow = 3.1f * EFX_U;
            q.life = 25;
            q.arate = 8;
            q.a = 255; q.r = 0; q.g = 0; q.b = 0;
            q.seed = h;
            q.sys = 0;                     /* the cartridge's plume: GLOW, tinted black */
            efx_push(q);
            g_ra3dSmokeSpawned++;
        }
    }
}

int g_ra3dBoltGlows = 0;

void ra3d_bolt_glow(void)
{
    g_ra3dBoltGlows = 0;
    if (!g_ra3dSprites || !g_efxEnhOn || g_ra3dBolts.empty()) return;
    const EfxSeq* s = efx_seq("IONSPARK");
    if (!s || s->frames <= 0) return;
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    GLint gradeWas=0; if(fx_gl_ready)glGetIntegerv(GL_CURRENT_PROGRAM,&gradeWas);
    const bool graded=efx_grade_begin(true);
    for (size_t i = 0; i < g_ra3dBolts.size(); i++) {
        const Ra3dBolt& b = g_ra3dBolts[i];
        if (shroud_cell_hidden((int)floorf(b.cx), (int)floorf(b.cz))) continue;
        const int f = (g_engineFrame + (int)i) % s->frames;
        efx_quad_tex(s, f, g_bbRight, g_bbUp, b.cx, b.cy + 0.05f, b.cz, 0.45f, 0.45f, 0.9f);
        const float ty = terrain_y(b.tx, b.tz) + 0.25f;
        efx_quad_tex(s, (f + 1) % s->frames, g_bbRight, g_bbUp, b.tx, ty, b.tz, 0.35f, 0.35f, 0.85f);
        g_ra3dBoltGlows += 2;
    }
    if(graded)fx_glUseProgram((GLuint)gradeWas);
    glPopAttrib();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* What the last frame's Red Alert effects were, for ra3dprobe. */
void ra3d_efx_probe(void)
{
    int host = 0, particles = 0, companions = 0;
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (ra3d_anim_companion(a)) companions++;
        else if (a.type == EFX_TYPE_HOST) host++;
        else particles++;
    }
    printf("RA3DPROBE|efx|enh=%d|anims=%zu|particleanims=%d|hostanims=%d|companions=%d"
           "|animcards=%d|bullets=%zu|bulletslifted=%d|pool=%d|drawn=%d|cardbases=%d"
           "|roofbases=%d|plotbases=%d|trailbases=%d|smoke=%ld|fires=%d|boltglows=%d"
           "|blasts=%ld|irflash=%d\n",
           g_efxEnhOn ? 1 : 0, g_efxAnims.size(), particles, host, companions,
           g_ra3dAnimCards, g_efxBullets.size(), g_ra3dBulletsLifted, g_efxNPart, g_efxDrawn,
           g_ra3dEfxCard, g_ra3dEfxRoof, g_ra3dEfxPlot, g_ra3dEfxTrail, g_ra3dSmokeSpawned,
           g_efxFiresSeen, g_ra3dBoltGlows, g_efxFootBlasts, g_irFlashes);
}

/* ---------- ra3d_efxm_mod.h ---------- */

/* Read an EFXM file (layout in tools/art/remaster/ra/fxra.py's write_efxm). False, and
   E untouched, for a missing or damaged one. */
bool ra3d_efxm_read(const char* path, Ra3dEfxm& E, bool* missing)
{
    if (missing) *missing = false;
    FILE* f = fopen(path, "rb");
    if (!f) { if (missing) *missing = true; return false; }
    bool ok = true;
    char magic[4];
    unsigned hdr[4];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "EFXM", 4)
        || fread(hdr, 4, 4, f) != 4 || hdr[0] != 1 || hdr[1] < 2 || hdr[1] > 1000
        || hdr[2] > 32 || hdr[3] == 0 || hdr[3] > 64)
        ok = false;
    const int frames = ok ? (int)hdr[1] : 0, ntex = ok ? (int)hdr[2] : 0;
    const int nparts = ok ? (int)hdr[3] : 0;
    std::vector<Ra3dEfxmTex> texs;
    for (int t = 0; ok && t < ntex; t++) {
        char name[8];
        unsigned wh[2];
        if (fread(name, 1, 8, f) != 8 || fread(wh, 4, 2, f) != 2 || !wh[0] || !wh[1]
            || wh[0] > 2048 || wh[1] > 2048) {
            ok = false;
            break;
        }
        Ra3dEfxmTex T;
        T.w = (int)wh[0]; T.h = (int)wh[1];
        T.rgba.resize((size_t)T.w * T.h * 4);
        if (fread(&T.rgba[0], 1, T.rgba.size(), f) != T.rgba.size()) { ok = false; break; }
        texs.push_back(T);
    }
    std::vector<Ra3dEfxmPart> parts;
    std::vector<Ra3dEfxmCorner> corners;
    for (int p = 0; ok && p < nparts; p++) {
        unsigned char rec[32];
        if (fread(rec, 1, 32, f) != 32) { ok = false; break; }
        Ra3dEfxmPart P;
        memset(&P, 0, sizeof P);
        memcpy(P.name, rec, 16);
        unsigned tex, order, ntris;
        memcpy(&tex, rec + 16, 4);
        P.blend = rec[20]; P.depth = rec[21]; P.cutout = rec[22]; P.twosided = rec[23];
        memcpy(&order, rec + 24, 4);
        memcpy(&ntris, rec + 28, 4);
        if ((int)tex >= ntex || ntris == 0 || ntris > 200000) { ok = false; break; }
        P.tex = (int)tex; P.order = order;
        P.tri0 = (int)(corners.size() / 3);
        P.ntris = (int)ntris;
        const size_t n0 = corners.size();
        corners.resize(n0 + (size_t)ntris * 3);
        for (size_t c = 0; c < (size_t)ntris * 3; c++) {
            unsigned char v[24];
            if (fread(v, 1, 24, f) != 24) { ok = false; break; }
            Ra3dEfxmCorner& C = corners[n0 + c];
            memcpy(&C.x, v, 4); memcpy(&C.y, v + 4, 4); memcpy(&C.z, v + 8, 4);
            memcpy(&C.u, v + 12, 4); memcpy(&C.v, v + 16, 4);
            C.r = v[20]; C.g = v[21]; C.b = v[22]; C.a = v[23];
        }
        parts.push_back(P);
    }
    std::vector<float> mats;
    std::vector<Ra3dEfxmKey> keys;
    if (ok) {
        mats.resize((size_t)frames * nparts * 12);
        keys.resize((size_t)frames * nparts);
        for (int fr = 0; ok && fr < frames; fr++)
            for (int p = 0; p < nparts; p++) {
                unsigned char rec[48 + 4 + 16];
                if (fread(rec, 1, sizeof rec, f) != sizeof rec) { ok = false; break; }
                memcpy(&mats[((size_t)fr * nparts + p) * 12], rec, 48);
                Ra3dEfxmKey& K = keys[(size_t)fr * nparts + p];
                K.vis = rec[48]; K.r = rec[49]; K.g = rec[50]; K.b = rec[51];
                memcpy(&K.a, rec + 52, 4); memcpy(&K.u, rec + 56, 4);
                memcpy(&K.v, rec + 60, 4); memcpy(&K.cut, rec + 64, 4);
            }
    }
    fclose(f);
    if (!ok) return false;
    E.tex.swap(texs);
    E.parts.swap(parts);
    E.corners.swap(corners);
    E.mats.swap(mats);
    E.keys.swap(keys);
    E.frames = frames;
    E.mesh = -1;
    return true;
}

/* One texture, mipmapped, repeating. Uploaded bottom row first: the file's rows run top to
   bottom as the lab's PNGs do, and the lab's viewer (three.js) reads a texture with v up
   from its bottom row, so this keeps every v and every scroll exactly as the lab plays
   them. */
GLuint ra3d_efxm_upload(const Ra3dEfxmTex& T)
{
    GLuint gl = 0;
    glGenTextures(1, &gl);
    glBindTexture(GL_TEXTURE_2D, gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    /* a side that is not a power of two (a corpse's stain is the 1996 frame's own shape,
       eight times over) is resampled up to the next one, bilinear, so the chain of halvings
       below holds; texture coordinates are fractions and do not change */
    int w = 1, h = 1, level = 0;
    while (w < T.w) w *= 2;
    while (h < T.h) h *= 2;
    std::vector<unsigned char> cur((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        const float sy = ((float)y + 0.5f) * (float)T.h / (float)h - 0.5f;
        const int y0 = sy < 0.0f ? 0 : (int)sy, y1 = y0 + 1 < T.h ? y0 + 1 : y0;
        const float fy = sy < 0.0f ? 0.0f : sy - (float)y0;
        for (int x = 0; x < w; x++) {
            const float sx = ((float)x + 0.5f) * (float)T.w / (float)w - 0.5f;
            const int x0 = sx < 0.0f ? 0 : (int)sx, x1 = x0 + 1 < T.w ? x0 + 1 : x0;
            const float fx = sx < 0.0f ? 0.0f : sx - (float)x0;
            /* (rows bottom first: the file's row h - 1 - y) */
            const unsigned char* r0 = &T.rgba[(size_t)(T.h - 1 - y0) * T.w * 4];
            const unsigned char* r1 = &T.rgba[(size_t)(T.h - 1 - y1) * T.w * 4];
            for (int c = 0; c < 4; c++) {
                const float a = r0[x0 * 4 + c] + (r0[x1 * 4 + c] - (float)r0[x0 * 4 + c]) * fx;
                const float b = r1[x0 * 4 + c] + (r1[x1 * 4 + c] - (float)r1[x0 * 4 + c]) * fx;
                cur[((size_t)y * w + x) * 4 + c] = (unsigned char)(a + (b - a) * fy + 0.5f);
            }
        }
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cur[0]);
    while (w > 1 || h > 1) {
        const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
        std::vector<unsigned char> next((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++) {
                const int sx = x * 2, sy = y * 2;
                const int sx1 = w > 1 ? sx + 1 : sx, sy1 = h > 1 ? sy + 1 : sy;
                for (int c = 0; c < 4; c++)
                    next[((size_t)y * nw + x) * 4 + c] = (unsigned char)((
                        cur[((size_t)sy * w + sx) * 4 + c] + cur[((size_t)sy * w + sx1) * 4 + c] +
                        cur[((size_t)sy1 * w + sx) * 4 + c] + cur[((size_t)sy1 * w + sx1) * 4 + c] + 2) / 4);
            }
        cur.swap(next);
        w = nw; h = nh; level++;
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &cur[0]);
    }
    return gl;
}

/* Into the pack just loaded, beside the remastered buildings: the textures, and one mesh
   whose parts are the file's parts and whose node animation is the file's matrices. The
   file's matrices place each part in cells (rest pose identity: a part's vertices are its
   own, unposed); the pack's are in mesh units, so a vertex and a translation are divided
   by MODEL_SCALE and the turn and scale are kept. pack_free takes all of it away. */
void ra3d_efxm_attach(Ra3dEfxm& E, const char* label)
{
    E.mesh = -1;
    if (E.parts.empty()) return;
    const int tex0 = (int)g_pack.tex.size();
    for (size_t t = 0; t < E.tex.size(); t++) {
        PackTex pt;
        pt.w = pt.uw = E.tex[t].w;
        pt.h = pt.uh = E.tex[t].h;
        pt.gl = ra3d_efxm_upload(E.tex[t]);
        pt.gl_gdi = 0;
        for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
        g_pack.tex.push_back(pt);
    }
    const float inv = 1.0f / MODEL_SCALE;
    const int np = (int)E.parts.size();
    PackMesh pm;
    memset(pm.name, 0, sizeof pm.name);
    snprintf(pm.name, sizeof pm.name, "efxm:%s", label);
    pm.tris.resize(E.corners.size() / 3);
    unsigned mask = 0;
    for (int p = 0; p < np; p++) {
        const Ra3dEfxmPart& P = E.parts[p];
        /* a cut cloud is the cutout pass's; a soft one the translucent pass's */
        const unsigned char mode = P.cutout ? MODE_CUTOUT : MODE_XLU;
        mask |= 1u << mode;
        for (int t = P.tri0; t < P.tri0 + P.ntris; t++) {
            PackTri& T = pm.tris[(size_t)t];
            T.tex = tex0 + P.tex;
            T.mode = mode;
            T.wrap = 0;                                   /* repeat both ways */
            for (int k = 0; k < 3; k++) {
                const Ra3dEfxmCorner& C = E.corners[(size_t)t * 3 + k];
                PackVert& V = T.v[k];
                V.x = C.x * inv; V.y = C.y * inv; V.z = C.z * inv;
                V.u = C.u; V.v = C.v;
                V.r = C.r; V.g = C.g; V.b = C.b; V.a = C.a;
            }
        }
        PackPart pp;
        pp.tri0 = P.tri0; pp.ntris = P.ntris; pp.role = ROLE_STATIC;
        pp.px = pp.py = pp.pz = 0.0f;
        pm.parts.push_back(pp);
    }
    pm.modeMask = mask;
    pm.animFrames = E.frames;
    pm.animTicksPerFrame = 1;
    pm.animMat = E.mats;
    pm.animVis.resize((size_t)E.frames * np);
    for (size_t i = 0; i < E.keys.size(); i++) {
        float* m = &pm.animMat[i * 12];
        m[3] *= inv; m[7] *= inv; m[11] *= inv;
        pm.animVis[i] = E.keys[i].vis;
    }
    g_pack.mesh.push_back(pm);
    E.mesh = (int)g_pack.mesh.size() - 1;
}

/* One part at clock t (frames, fractional), at (x, z) and ylift cells over the ground, with
   the part's tracks lerped between the two frames either side, as the lab's viewer plays
   them. */
void ra3d_efxm_draw_part(Ra3dEfxm& E, int p, float x, float z, float ylift, float t)
{
    const int np = (int)E.parts.size();
    const Ra3dEfxmPart& P = E.parts[p];
    int f0 = (int)floorf(t);
    if (f0 < 0) f0 = 0;
    if (f0 > E.frames - 1) f0 = E.frames - 1;
    const int f1 = f0 + 1 < E.frames ? f0 + 1 : f0;
    float k = t - (float)f0;
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    const Ra3dEfxmKey& K0 = E.keys[(size_t)f0 * np + p];
    const Ra3dEfxmKey& K1 = E.keys[(size_t)f1 * np + p];
    if (!K0.vis) return;
    const float a = K0.a + (K1.a - K0.a) * k;
    if (a <= 0.002f) return;
    g_meshTintR = (unsigned char)(K0.r + ((float)K1.r - K0.r) * k + 0.5f);
    g_meshTintG = (unsigned char)(K0.g + ((float)K1.g - K0.g) * k + 0.5f);
    g_meshTintB = (unsigned char)(K0.b + ((float)K1.b - K0.b) * k + 0.5f);
    g_meshAlphaScale = (unsigned char)(a >= 1.0f ? 255 : (int)(a * 255.0f + 0.5f));
    g_meshUVOffU = K0.u + (K1.u - K0.u) * k;
    g_meshUVOffV = K0.v + (K1.v - K0.v) * k;
    if (P.cutout) {
        /* drawn as the cutout mode draws a model: opaque, its texture's alpha for the test
           alone, at the part's own level; blended only while the part itself fades */
        const float cut = K0.cut + (K1.cut - K0.cut) * k;
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GEQUAL, cut > 0.01f ? cut : 0.01f);
        if (a < 0.999f) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
        else glDisable(GL_BLEND);
    } else {
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, P.blend ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    }
    glDepthMask(P.depth ? GL_TRUE : GL_FALSE);
    if (P.twosided) glDisable(GL_CULL_FACE);
    else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
    glEnable(GL_TEXTURE_2D);
    draw_mesh(E.mesh, x, z, -1, P.cutout ? MODE_CUTOUT : MODE_XLU, 0, 0.0f, 0, 1.0f,
              ylift, false, WOBBLE_NONE, t, NULL, (size_t)P.tri0, (size_t)(P.tri0 + P.ntris));
    E.partDraws++;
    E.triDraws += P.ntris;
}

/* The parts of one phase in their drawing order: phase 0 is every part ordered below 10,
   drawn before the particles, phase 1 the rest, after them (the lab's renderOrder); in
   each, the cut parts first, writing depth, then the soft ones by their order. */
int ra3d_efxm_sequence(const Ra3dEfxm& E, int phase, int* seq, int max)
{
    const int np = (int)E.parts.size();
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (unsigned o = 0; o < 256; o++)
            for (int p = 0; p < np && n < max; p++) {
                const Ra3dEfxmPart& P = E.parts[p];
                if (P.order != o || ((P.order < 10) != (phase == 0))) continue;
                if ((pass == 0) != (P.cutout != 0)) continue;
                seq[n++] = p;
            }
    return n;
}

/* The state every draw of parts sets and hands back. */
void ra3d_efxm_begin(bool noShroud)
{
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT
                 | GL_POLYGON_BIT | GL_TEXTURE_BIT);
    glEnable(GL_DEPTH_TEST);
    glFrontFace(GL_CCW);
    g_meshNoShroud = noShroud;
    g_meshTransientColor = true;
}

void ra3d_efxm_end(void)
{
    g_meshTintR = g_meshTintG = g_meshTintB = 255;
    g_meshAlphaScale = 255;
    g_meshUVOffU = g_meshUVOffV = 0.0f;
    g_meshNoShroud = false;
    g_meshTransientColor = false;
    glPopAttrib();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

const Ra3dFormDef RA3D_FORMS[] = {
    { 42, "DEVIATOR", RA3D_FORM_ONESHOT, 2 }, { 43, "DOLLAR",   RA3D_FORM_ONESHOT, 2 },
    { 44, "EARTH",    RA3D_FORM_ONESHOT, 2 }, { 45, "EMPULSE",  RA3D_FORM_ONESHOT, 2 },
    { 46, "INVUN",    RA3D_FORM_ONESHOT, 2 }, { 47, "MINE",     RA3D_FORM_ONESHOT, 2 },
    { 48, "RAPID",    RA3D_FORM_ONESHOT, 2 }, { 49, "STEALTH2", RA3D_FORM_ONESHOT, 2 },
    { 50, "MISSILE2", RA3D_FORM_ONESHOT, 2 }, { 61, "CHRONBOX", RA3D_FORM_ONESHOT, 2 },
    { 62, "GPSBOX",   RA3D_FORM_ONESHOT, 2 }, { 63, "INVULBOX", RA3D_FORM_ONESHOT, 2 },
    { 64, "PARABOX",  RA3D_FORM_ONESHOT, 2 }, { 65, "SONARBOX", RA3D_FORM_ONESHOT, 2 },
    { 73, "ARMOR",    RA3D_FORM_ONESHOT, 2 }, { 74, "SPEED",    RA3D_FORM_ONESHOT, 2 },
    { 75, "FPOWER",   RA3D_FORM_ONESHOT, 2 }, { 76, "TQUAKE",   RA3D_FORM_ONESHOT, 2 },
    { 51, "MOVEFLSH", RA3D_FORM_ONESHOT, 1 },  /* the move order's flash */
    { 59, "SPUTDOOR", RA3D_FORM_ONESHOT, 1 },  /* the GPS launch's rocket */
    { 54, "PARACH",   RA3D_FORM_RIDER,   4 },  /* a paratrooper's or a dropped crate's */
    { 77, "PARABOMB", RA3D_FORM_RIDER,   4 },  /* a parabomb's */
    { 79, "FLAGFLY",  RA3D_FORM_LOOP,    1 },  /* capture the flag */
    { 56, "CORPSE1",  RA3D_FORM_CORPSE, 15 }, { 57, "CORPSE2", RA3D_FORM_CORPSE, 15 },
    { 58, "CORPSE3",  RA3D_FORM_CORPSE, 15 },
};

float g_ra3dFormHang[sizeof RA3D_FORMS / sizeof RA3D_FORMS[0]];
bool g_ra3dFormsLoaded = false;
long g_ra3dFormArmed = 0;

/* The forms' files and the own sheets, read once (the first Red Alert mission). */
void ra3d_efxm_load(const char* dir)
{
    if (g_ra3dFormsLoaded || !g_raModule) return;
    g_ra3dFormsLoaded = true;
    int ok = 0;
    std::string bad;
    for (int i = 0; i < RA3D_NFORMS; i++) {
        char path[512];
        snprintf(path, sizeof path, "%sra3d/efx/%s.efxm", dir && *dir ? dir : "", RA3D_FORMS[i].anim);
        bool missing = false;
        if (ra3d_efxm_read(path, g_ra3dForm[i], &missing)) { ok++; continue; }
        bad += bad.empty() ? "" : ",";
        bad += RA3D_FORMS[i].anim;
        bad += missing ? "(missing)" : "(damaged)";
    }
    printf("RA3DEFXM|loaded|forms=%d/%d|missing=%s\n", ok, RA3D_NFORMS, bad.empty() ? "none" : bad.c_str());
    if (!bad.empty())
        fprintf(stderr, "ra3d effects: %s not read from %sra3d/efx/; those anims keep their 1996 "
                        "cards under Enhanced\n", bad.c_str(), dir && *dir ? dir : "");
    fflush(stdout);
}

void ra3d_efxm_attach_all(void)
{
    g_ra3dForms.clear();
    if (!g_raModule) return;
    for (int i = 0; i < RA3D_NFORMS; i++) {
        Ra3dEfxm& E = g_ra3dForm[i];
        ra3d_efxm_attach(E, RA3D_FORMS[i].anim);
        g_ra3dFormHang[i] = 0.0f;
        if (RA3D_FORMS[i].kind != RA3D_FORM_RIDER || E.mesh < 0) continue;
        /* open on the 1996 anim's first frame of its sway (stage 7), as others3d.py times it */
        int f = 7 * RA3D_FORMS[i].delay;
        if (f > E.frames - 1) f = E.frames - 1;
        float lo = 1e9f;
        const int np = (int)E.parts.size();
        for (int p = 0; p < np; p++) {
            if (!E.keys[(size_t)f * np + p].vis) continue;
            const float* m = &E.mats[((size_t)f * np + p) * 12];
            const Ra3dEfxmPart& P = E.parts[p];
            for (int c = P.tri0 * 3; c < (P.tri0 + P.ntris) * 3; c++) {
                const Ra3dEfxmCorner& C = E.corners[(size_t)c];
                const float y = m[4] * C.x + m[5] * C.y + m[6] * C.z + m[7];
                if (y < lo) lo = y;
            }
        }
        g_ra3dFormHang[i] = lo < 1e8f ? lo : 0.0f;
    }
}

/* A 3D soldier's body at (x, z): one of the kept corpses, or a man with a model dying
   there. Within half a cell, the corpse anim being raised a few pixels off his centre. */
bool ra3d_efxm_body_at(float x, float z)
{
    const float r2 = 0.5f * 0.5f;
    for (size_t i = 0; i < g_m3Corpses.size(); i++) {
        const float dx = g_m3Corpses[i].o.ex - x, dz = g_m3Corpses[i].o.ez - z;
        if (dx * dx + dz * dz < r2) return true;
    }
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY || !o.dying || m3inf_model_any(o) < 0) continue;
        const float dx = o.ex - x, dz = o.ez - z;
        if (dx * dx + dz * dz < r2) return true;
    }
    return false;
}

void ra3d_form_rider(const EfxAnim& a, float hang, float* x, float* z, float* ylift)
{
    *x = a.wx; *z = a.wz; *ylift = 0.0f;
    const float over = 48.0f / 256.0f;           /* the 0x30 leptons over the load */
    if (a.attkind == RA3D_RTTI_BULLET) {
        /* Match the engine's ground point; an aerial shot's drawn point may already
           have moved to its model's muzzle. The canopy follows that drawn point. */
        const EfxBullet* best = NULL;
        float err = 0.35f;
        for (size_t i = 0; i < g_efxBullets.size(); i++) {
            const EfxBullet& b = g_efxBullets[i];
            const float e = fabsf(b.ewx - a.wx) + fabsf((b.ewz - a.wz) - ((float)b.alt / 256.0f + over));
            if (e < err) { err = e; best = &b; }
        }
        if (best) { *x = best->wx; *z = best->wz; *ylift = efx_bullet_lift(*best) + RA3D_RIDER_NOSE - hang; }
        return;
    }
    ObjKind kind; int layer;
    if (a.attref < 0 || !ra3d_rtti_kind(a.attkind, &kind, &layer)) return;
    for (size_t i = 0; i < g_objects.size(); i++) {
        SimObject& o = g_objects[i];
        if (o.id != a.attref || o.kind != kind) continue;
        float h = (o.ez - a.wz) - over;           /* cells */
        if (h < 0.0f) h = 0.0f;
        *x = o.wx; *z = o.wz;
        *ylift = h + RA3D_RIDER_SHOULDER - hang;
        if (g_efxEnhOn && o.ylift < h) o.ylift = h;
        return;
    }
}

/* ON THE TICK, beside efx_step: arm a form at its anim's first sighting, follow its anim's
   stage while it lives, play a one-shot out on the tick clock once it is gone, and drop
   what is done. Never from the draw, so a frame drawn twice or ticks with no frame drawn
   change nothing. */
void ra3d_efxm_track(void)
{
    if (!g_raModule) { g_ra3dForms.clear(); return; }
    for (size_t b = 0; b < g_ra3dForms.size(); b++) g_ra3dForms[b].alive = false;
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        const int d = ra3d_form_def(a);
        if (d < 0) continue;
        const Ra3dFormDef& D = RA3D_FORMS[d];
        Ra3dFormInst* F = NULL;
        for (size_t b = 0; b < g_ra3dForms.size(); b++)
            if (g_ra3dForms[b].id == a.id && g_ra3dForms[b].def == d
                && g_engineFrame - g_ra3dForms[b].seen <= 2) { F = &g_ra3dForms[b]; break; }
        const int stage = a.stage > 0 ? a.stage : 0;
        if (!F) {
            Ra3dFormInst N;
            N.def = d; N.id = a.id; N.seen = g_engineFrame;
            N.stage = stage; N.stageAt = g_engineFrame; N.stageLen = D.delay;
            N.t = (float)(stage * D.delay); N.rate = 1.0f;
            N.alive = true; N.body = false; N.said = -1; N.drawn = 0;
            N.corpseOwnerKnown=false;N.corpseOwner=0;
            N.wx = a.wx; N.wz = a.wz; N.ylift = 0.0f;
            g_ra3dForms.push_back(N);
            F = &g_ra3dForms.back();
            g_ra3dFormArmed++;
            printf("RA3DEFXM|armed|%s|id=%d|stage=%d|cell=%.2f,%.2f\n", D.anim, a.id, a.stage, a.wx, a.wz);
        } else if (stage != F->stage) {
            if(D.kind==RA3D_FORM_CORPSE && stage<F->stage)F->corpseOwnerKnown=false;
            /* a new stage: its length is the one just ended (a loop's jump back counts as a
               new stage like any other) */
            F->stageLen = g_engineFrame - F->stageAt;
            if (F->stageLen < 1) F->stageLen = 1;
            F->stage = stage;
            F->stageAt = g_engineFrame;
        }
        F->seen = g_engineFrame;
        F->alive = true;
        /* the frame: the stage's own, and the ticks into it at the pace the stage before ran */
        const float into = (float)(g_engineFrame - F->stageAt) * (float)D.delay / (float)F->stageLen;
        F->rate = (float)D.delay / (float)F->stageLen;
        F->t = (float)(stage * D.delay) + (into < (float)D.delay ? into : (float)D.delay - 0.001f);
        if (D.kind == RA3D_FORM_RIDER) ra3d_form_rider(a, g_ra3dFormHang[d], &F->wx, &F->wz, &F->ylift);
        else { F->wx = a.wx; F->wz = a.wz; }
        if (D.kind == RA3D_FORM_CORPSE && !F->body && ra3d_efxm_body_at(a.wx, a.wz)) {
            F->body = true;
            printf("RA3DEFXM|body|%s|id=%d|cell=%.2f,%.2f\n", D.anim, a.id, a.wx, a.wz);
        }
    }
    size_t w = 0;
    for (size_t b = 0; b < g_ra3dForms.size(); b++) {
        Ra3dFormInst F = g_ra3dForms[b];
        const Ra3dFormDef& D = RA3D_FORMS[F.def];
        const Ra3dEfxm& E = g_ra3dForm[F.def];
        if (!F.alive) {
            /* its anim is gone: a looping form goes with it, a one-shot plays out its file */
            if (D.kind == RA3D_FORM_RIDER || D.kind == RA3D_FORM_LOOP) continue;
            F.t += 1.0f;
            F.rate = 1.0f;
            if (F.t > (float)(E.frames - 1)) continue;
        }
        g_ra3dForms[w++] = F;
    }
    g_ra3dForms.resize(w);
    fflush(stdout);
}

bool ra3d_corpse_form_selected(Ra3dFormInst& form) {
    if(!infdeath_view_enabled())return true;
    if(!form.corpseOwnerKnown) {
        const M3Corpse* nearest=NULL;float best=0.25f;
        for(const M3Corpse& corpse:g_m3Corpses) {
            const float dx=corpse.o.ex-form.wx,dz=corpse.o.ez-form.wz,d=dx*dx+dz*dz;
            if(d<best || (nearest && d==best && corpse.a.since>nearest->a.since)) {
                nearest=&corpse;best=d;
            }
        }
        if(nearest) {
            form.corpseOwner=ir_key(nearest->o.id,nearest->a.since);form.corpseOwnerKnown=true;
        } else {
            for(const SimObject& actor:g_objects) {
                if(actor.kind!=K_INFANTRY || !actor.dying || m3inf_model_any(actor)<0)continue;
                const float dx=actor.ex-form.wx,dz=actor.ez-form.wz;
                if(dx*dx+dz*dz<0.25f)return true;
            }
            return false;
        }
    }
    return infdeath_body_shown(form.corpseOwner);
}

size_t g_ra3dCorpseFormOffers=0,g_ra3dCorpseFormAccepted=0,g_ra3dCorpseFormRejected=0;
long g_ra3dFormDraws = 0;

void ra3d_efxm_draw_forms(int phase)
{
    if(phase==0)g_ra3dCorpseFormOffers=g_ra3dCorpseFormAccepted=g_ra3dCorpseFormRejected=0;
    if (g_ra3dForms.empty() || !g_efxEnhOn) return;
    ra3d_efxm_begin(false);
    for (size_t b = 0; b < g_ra3dForms.size(); b++) {
        Ra3dFormInst& F = g_ra3dForms[b];
        const Ra3dFormDef& D = RA3D_FORMS[F.def];
        if(phase==0)F.drawn=0;
        if (D.kind == RA3D_FORM_CORPSE && !F.body) continue;
        if(D.kind==RA3D_FORM_CORPSE) {
            const bool selected=!ra3d_corpse_form_view_on() || ra3d_corpse_form_selected(F);
            if(phase==0){g_ra3dCorpseFormOffers++;if(selected)g_ra3dCorpseFormAccepted++;else g_ra3dCorpseFormRejected++;}
            if(!selected)continue;
        }
        if (shroud_cell_hidden((int)floorf(F.wx), (int)floorf(F.wz))) continue;
        Ra3dEfxm& E = g_ra3dForm[F.def];
        int seq[64];
        const int n = ra3d_efxm_sequence(E, phase, seq, 64);
        float t = F.t + g_tickAlpha * F.rate;
        if (t > (float)(E.frames - 1)) t = (float)(E.frames - 1);
        const long before = E.partDraws;
        for (int i = 0; i < n; i++)
            ra3d_efxm_draw_part(E, seq[i], F.wx, F.wz, F.ylift, t);
        g_ra3dFormDraws += E.partDraws - before;
        F.drawn += (int)(E.partDraws - before);
        /* ONE LINE A FORM A FRAME, from the draw, so a gate reading it knows the parts
           reached draw_mesh rather than that an anim existed */
        const int fi = (int)t;
        if (phase == 1 && fi != F.said) {
            F.said = fi;
            int on = 0;
            for (int p = 0; p < (int)E.parts.size(); p++) on += ra3d_efxm_on(E, fi, p) ? 1 : 0;
            printf("RA3DEFXM|draw|%s|id=%d|frame=%d|on=%d|parts=%d|at=%.2f,%.2f,%.2f\n", D.anim, F.id,
                   fi, on, F.drawn, F.wx, F.wz, F.ylift);
        }
    }
    ra3d_efxm_end();
}

/* "efxmdump": the forms being drawn, for the gate. */
void ra3d_efxm_dump(void)
{
    printf("RA3DEFXM|dump|forms=%zu|armed=%ld|partdraws=%ld|enh=%d\n", g_ra3dForms.size(),
           g_ra3dFormArmed, g_ra3dFormDraws, g_efxEnhOn ? 1 : 0);
    printf("RACORPSEFORMVIEW|enabled=%d|offers=%zu|accepted=%zu|rejected=%zu\n",
        ra3d_corpse_form_view_on()?1:0,g_ra3dCorpseFormOffers,g_ra3dCorpseFormAccepted,g_ra3dCorpseFormRejected);
    /* the anims the last frame's sprite pass still drew as their 1996 cards */
    printf("RA3DEFXM|cards|%s\n", g_ra3dAnimCardNames.c_str());
    for (size_t b = 0; b < g_ra3dForms.size(); b++) {
        const Ra3dFormInst& F = g_ra3dForms[b];
        if(RA3D_FORMS[F.def].kind==RA3D_FORM_CORPSE)
            printf("RACORPSEFORMVIEW|id=%d|owner_known=%d|owner=%lld|drawn=%d\n",F.id,
                F.corpseOwnerKnown?1:0,F.corpseOwner,F.drawn);
        printf("RA3DEFXM|form|%s|id=%d|t=%.2f|alive=%d|body=%d|at=%.2f,%.2f,%.2f\n",
               RA3D_FORMS[F.def].anim, F.id, F.t, F.alive ? 1 : 0, F.body ? 1 : 0, F.wx, F.wz, F.ylift);
    }
    fflush(stdout);
}

/* For ra3d_anim_card: whether an anim drawn here keeps its 1996 card all the same. */
bool ra3d_efxm_keeps_card(const EfxAnim& a)
{
    /* an electrocution: the engine has deleted the soldier or the dog, and the card is his
       body, so it stays under the arcs */
    if (a.etype == 53 || a.etype == 55) return true;
    /* a corpse: where no 3D soldier's body lies, the card is the body */
    if (a.etype >= 56 && a.etype <= 58) return !ra3d_efxm_corpse_body(a);
    return false;
}

/* ---------- ra3d_atom_mod.h ---------- */

bool g_atomLoaded = false;
int g_atomMesh = -1;
int g_atomFrames = 0;
float g_atomFlashNow = 0.0f;

void ra3d_atom_load(const char* dir)
{
    if (g_atomLoaded || !g_raModule) return;
    g_atomLoaded = true;
    char path[512];
    snprintf(path, sizeof path, "%sra3d/efx/ATOMSFX.efxm", dir && *dir ? dir : "");
    bool missing = false;
    if (!ra3d_efxm_read(path, g_atomFx, &missing)) {
        fprintf(stderr, missing ? "ra3d atom: no %s; the atom bomb keeps Tiberian Dawn's nuclear "
                                  "strike under Enhanced\n"
                                : "ra3d atom: %s is damaged or of another layout; the atom bomb keeps "
                                  "Tiberian Dawn's nuclear strike under Enhanced\n", path);
        return;
    }
    g_atomFrames = g_atomFx.frames;
    printf("RA3DATOM|loaded|parts=%d|tris=%d|frames=%d|textures=%d\n", (int)g_atomFx.parts.size(),
           (int)(g_atomFx.corners.size() / 3), g_atomFx.frames, (int)g_atomFx.tex.size());
    fflush(stdout);
}

/* Arm a blast at the first sighting of its anim, and drop one past its last frame. On the
   engine's tick, beside efx_step, never from the draw: a frame drawn twice or a run of
   ticks with no frame drawn must not change what is armed or when the ground shakes. */
void ra3d_atom_track(void)
{
    if (g_atomMesh < 0) { g_atomBlasts.clear(); return; }
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (!ra3d_atom_is(a)) continue;
        const int born = g_engineFrame - (a.stage > 0 ? a.stage : 0);
        /* the same anim while it stays in the dump; an id seen again after a gap is a new
           anim in a reused slot */
        bool known = false;
        for (size_t b = 0; b < g_atomBlasts.size(); b++)
            if (g_atomBlasts[b].id == a.id && g_engineFrame - g_atomBlasts[b].seen <= 2) {
                g_atomBlasts[b].seen = g_engineFrame;
                known = true;
                break;
            }
        if (known) continue;
        Ra3dAtomBlast B;
        B.id = a.id; B.born = born; B.seen = g_engineFrame; B.wx = a.wx; B.wz = a.wz;
        B.shaken = false; B.said = -1;
        g_atomBlasts.push_back(B);
        printf("RA3DATOM|armed|id=%d|born=%d|stage=%d|cell=%.2f,%.2f\n", a.id, born, a.stage,
               a.wx, a.wz);
        fflush(stdout);
    }
    size_t w = 0;
    for (size_t b = 0; b < g_atomBlasts.size(); b++) {
        Ra3dAtomBlast& B = g_atomBlasts[b];
        const int t = g_engineFrame - B.born;
        if (t < 0 || t > g_atomFrames - 1) continue;          /* its last frame drawn */
        /* THE 1996 SHAKE, when the damage lands: Do_Atom_Damage's Shake_The_Screen(3), three
           shakes as a building worth 1,200 shakes it (Cost_Of / 400), so the jolt a
           three-cell building's death gives (0.028 a cell) */
        if (!B.shaken && t >= RA3D_ATOM_DAMAGE_TICK) {
            B.shaken = true;
            shake_note(0.028f * 3.0f);
            printf("RA3DATOM|shake|id=%d|frame=%d\n", B.id, t);
            fflush(stdout);
        }
        g_atomBlasts[w++] = B;
    }
    g_atomBlasts.resize(w);
}

/* The atom bomb's share of g_efxHostMeshes (ra3d_efxm_host_meshes): phase 0 is drawn
   before the particles (every part ordered below 10: the cut clouds first, writing depth,
   then the soft ones in their order), phase 1 after them (the condensation shell and
   collar), the order the lab's viewer draws them in. */
void ra3d_atom_draw(int phase)
{
    if (g_atomMesh < 0 || g_atomBlasts.empty() || !g_efxEnhOn) return;
    const int np = (int)g_atomFx.parts.size();
    int seq[64];
    const int n = ra3d_efxm_sequence(g_atomFx, phase, seq, 64);
    ra3d_efxm_begin(true);
    for (size_t b = 0; b < g_atomBlasts.size(); b++) {
        const Ra3dAtomBlast& B = g_atomBlasts[b];
        float t = (float)(g_engineFrame - B.born) + g_tickAlpha;
        if (t < 0.0f) t = 0.0f;
        if (t > (float)(g_atomFrames - 1)) t = (float)(g_atomFrames - 1);
        const long before = g_atomFx.partDraws;
        for (int i = 0; i < n; i++)
            ra3d_efxm_draw_part(g_atomFx, seq[i], B.wx, B.wz, 0.0f, t);
        /* ONE LINE A BLAST A FRAME, from the draw, so a gate reading it knows the parts
           reached draw_mesh rather than that an anim existed */
        const int fi = (int)t;
        if (phase == 0 && fi != B.said) {
            g_atomBlasts[b].said = fi;
            std::string on;
            for (int p = 0; p < np; p++)
                if (ra3d_efxm_on(g_atomFx, fi, p)) {
                    if (!on.empty()) on += ",";
                    on += g_atomFx.parts[p].name;
                }
            printf("RA3DATOM|draw|id=%d|frame=%d|parts=%ld|on=%s\n", B.id, fi,
                   g_atomFx.partDraws - before, on.c_str());
        }
    }
    ra3d_efxm_end();
}

void ra3d_atom_flash_draw(int fbw, int fbh)
{
    g_atomFlashNow = 0.0f;
    if (g_atomMesh < 0 || g_atomBlasts.empty() || !g_efxEnhOn) return;
    float a = 0.0f;
    for (size_t b = 0; b < g_atomBlasts.size(); b++) {
        const float t = (float)(g_engineFrame - g_atomBlasts[b].born) + g_tickAlpha;
        float v = 0.0f;
        if (t >= 0.0f && t < RA3D_ATOM_FLASH_UP) v = RA3D_ATOM_FLASH_PEAK * t / RA3D_ATOM_FLASH_UP;
        else if (t >= RA3D_ATOM_FLASH_UP && t < RA3D_ATOM_FLASH_UP + RA3D_ATOM_FLASH_DOWN)
            v = RA3D_ATOM_FLASH_PEAK * (1.0f - (t - RA3D_ATOM_FLASH_UP) / RA3D_ATOM_FLASH_DOWN);
        if (v > a) a = v;
    }
    g_atomFlashNow = a;
    if (a <= 0.0f) return;
    begin_overlay(fbw, fbh);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, a);
    glBegin(GL_QUADS);
    glVertex2f(0.0f, 0.0f); glVertex2f((float)fbw, 0.0f);
    glVertex2f((float)fbw, (float)fbh); glVertex2f(0.0f, (float)fbh);
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_BLEND);
    end_overlay();
}

/* "atomdump": the blasts being drawn and the flash, for the gate. */
void ra3d_atom_dump(void)
{
    printf("RA3DATOM|dump|mesh=%d|enh=%d|blasts=%zu|flash=%.3f|partdraws=%ld|tridraws=%ld\n",
           g_atomMesh, g_efxEnhOn ? 1 : 0, g_atomBlasts.size(), g_atomFlashNow,
           g_atomFx.partDraws, g_atomFx.triDraws);
    for (size_t b = 0; b < g_atomBlasts.size(); b++)
        printf("RA3DATOM|blast|id=%d|frame=%d|cell=%.2f,%.2f\n", g_atomBlasts[b].id,
               g_engineFrame - g_atomBlasts[b].born, g_atomBlasts[b].wx, g_atomBlasts[b].wz);
    fflush(stdout);
}
