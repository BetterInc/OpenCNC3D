/* eyes_ebld_load.cpp -- enhanced buildings: reading and loading.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool g_ebldLoaded = false;
bool g_ebldOn = true;
bool g_ebldNrmOn = true;
int64_t g_ebldResidentBytes = 0;
int g_ebldWallModel[6] = { -1, -1, -1, -1, -1, -1 };
int g_ebldWallPack = -1;
int g_ebldPackSerial = 0;
unsigned g_ebldResolveGen = 0;
unsigned long g_ebldPassEarlyOuts = 0;
unsigned g_ebldPrepareGeneration = 0;
EbldPrepareMetrics g_ebldPrepareMetrics;
long long g_ebldOrphan = 0;
int g_ebldLastTick = -1;

/* ================================================================================
 * THE STANDING BUILDING AS GROUND (the REST flag). The lab's physics lets a falling piece
 * land on what is still standing: a roof plate settles on the floor under it, a dish on
 * the roof, a chip on a ledge. Here the upward faces of the pieces that never move once
 * damaged (fixed, not a chip, not turning, looping or bending, not a liquid) go into a
 * grid over their plan, and a point asks for the highest of them at or just below it: the
 * question the viewer's own fallback solver asks with a ray straight down. A face steeper
 * than about 72 degrees is a wall and holds nothing up.
 * ============================================================================== */
void ebld_support_build(EbldModel& m)
{
    EbldSupport& G = m.sup;
    G.on = false;
    G.tri.clear(); G.start.clear(); G.list.clear();
    if (!(m.flags & EBX_REST) || m.nset < 2) return;
    const EbldSet& S = m.set[EBS_CUT];
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    for (size_t k = 0; k < S.piece.size(); k++) {
        const EbldPiece& P = S.piece[k];
        const EbldPX& X = m.px[k];
        if (!(P.flags & EBF_FIXED) || (P.flags & EBF_CHIP) || X.spin >= 0
            || (X.flags & (EBQ_LOOP | EBQ_BEND)) || m.liqOf[k] >= 0)
            continue;
        for (int t = P.tri0; t < P.tri0 + P.ntri; t++) {
            const EbldTri& T = S.tri[t];
            if (T.mode == MODE_XLU) continue;
            const float e1[3] = { T.v[1].x - T.v[0].x, T.v[1].y - T.v[0].y, T.v[1].z - T.v[0].z };
            const float e2[3] = { T.v[2].x - T.v[0].x, T.v[2].y - T.v[0].y, T.v[2].z - T.v[0].z };
            float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                           e1[0] * e2[1] - e1[1] * e2[0] };
            const float L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (L < 1e-6f) continue;
            for (int c = 0; c < 3; c++) n[c] /= L;
            if (n[1] < 0.3f) continue;
            EbldSupTri st;
            for (int q = 0; q < 3; q++) { st.x[q] = T.v[q].x; st.z[q] = T.v[q].z; }
            /* its plane as y = a x + b z + c */
            st.a = -n[0] / n[1];
            st.b = -n[2] / n[1];
            st.c = T.v[0].y - st.a * T.v[0].x - st.b * T.v[0].z;
            for (int c = 0; c < 3; c++) st.n[c] = n[c];
            G.tri.push_back(st);
            for (int q = 0; q < 3; q++) {
                if (st.x[q] < lo[0]) lo[0] = st.x[q];
                if (st.x[q] > hi[0]) hi[0] = st.x[q];
                if (st.z[q] < lo[1]) lo[1] = st.z[q];
                if (st.z[q] > hi[1]) hi[1] = st.z[q];
            }
        }
    }
    if (G.tri.empty()) return;
    G.cell = 128.0f;                          /* an eighth of a map cell */
    G.x0 = lo[0] - 1.0f; G.z0 = lo[1] - 1.0f;
    G.nx = (int)((hi[0] + 1.0f - G.x0) / G.cell) + 1;
    G.nz = (int)((hi[1] + 1.0f - G.z0) / G.cell) + 1;
    if (G.nx > 256) G.nx = 256;
    if (G.nz > 256) G.nz = 256;
    std::vector<std::vector<int> > cells((size_t)G.nx * G.nz);
    for (size_t t = 0; t < G.tri.size(); t++) {
        const EbldSupTri& st = G.tri[t];
        float mnx = st.x[0], mxx = st.x[0], mnz = st.z[0], mxz = st.z[0];
        for (int q = 1; q < 3; q++) {
            if (st.x[q] < mnx) mnx = st.x[q];
            if (st.x[q] > mxx) mxx = st.x[q];
            if (st.z[q] < mnz) mnz = st.z[q];
            if (st.z[q] > mxz) mxz = st.z[q];
        }
        int i0 = (int)((mnx - G.x0) / G.cell), i1 = (int)((mxx - G.x0) / G.cell);
        int j0 = (int)((mnz - G.z0) / G.cell), j1 = (int)((mxz - G.z0) / G.cell);
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 >= G.nx) i1 = G.nx - 1;
        if (j1 >= G.nz) j1 = G.nz - 1;
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) cells[(size_t)j * G.nx + i].push_back((int)t);
    }
    G.start.assign(cells.size() + 1, 0);
    for (size_t i = 0; i < cells.size(); i++) {
        G.start[i + 1] = G.start[i] + (int)cells[i].size();
        G.list.insert(G.list.end(), cells[i].begin(), cells[i].end());
    }
    G.on = true;
}

/* The highest standing face at or below yMax over the point (pack units), and its normal;
   false when there is none. */
bool ebld_support_at(const EbldSupport& G, float x, float z, float yMax, float* y,
                            float* n)
{
    if (!G.on) return false;
    const int i = (int)floorf((x - G.x0) / G.cell), j = (int)floorf((z - G.z0) / G.cell);
    if (i < 0 || j < 0 || i >= G.nx || j >= G.nz) return false;
    const size_t c = (size_t)j * G.nx + i;
    bool hit = false;
    float best = -1e30f;
    for (int k = G.start[c]; k < G.start[c + 1]; k++) {
        const EbldSupTri& st = G.tri[G.list[k]];
        /* inside the triangle as seen from above, either winding, a hair of slack */
        float s[3];
        for (int q = 0; q < 3; q++) {
            const int r = (q + 1) % 3;
            s[q] = (st.x[r] - st.x[q]) * (z - st.z[q]) - (st.z[r] - st.z[q]) * (x - st.x[q]);
        }
        const float eps = 1e-3f * (fabsf(s[0]) + fabsf(s[1]) + fabsf(s[2]));
        const bool in = (s[0] >= -eps && s[1] >= -eps && s[2] >= -eps)
                     || (s[0] <= eps && s[1] <= eps && s[2] <= eps);
        if (!in) continue;
        const float yy = st.a * x + st.b * z + st.c;
        if (yy > yMax || yy <= best) continue;
        best = yy;
        n[0] = st.n[0]; n[1] = st.n[1]; n[2] = st.n[2];
        hit = true;
    }
    if (hit) *y = best;
    return hit;
}

/* THE TEXTURES AND THE SETS, the part of the file the remastered vehicles' file
   (evhc_mod.h) shares byte for byte. `setOf` maps the file's set order onto EBS_* (NULL:
   the file's own order); `maxRole` is the highest texture role the caller's format knows.
   `recVer` is the version of the piece and triangle records when it is not `ver` (0: the
   same): the vehicles' version 2 keeps version 3's textures and takes version 5's pieces
   and triangles, the smooth normals with them. */
void ebld_read_body(EbldIn& in, const std::vector<unsigned char>& b, EbldModel& m,
                           uint32_t ver, uint32_t ntex, uint32_t nset, int maxRole,
                           const int* setOf, uint32_t recVer)
{
    const uint32_t rv = recVer ? recVer : ver;
    char msg[200];
    m.tex.resize(in.bad ? 0 : ntex);
    for (uint32_t t = 0; t < ntex && !in.bad; t++) {
        EbldTex& T = m.tex[t];
        T.w = in.u16(); T.h = in.u16();
        T.grid = in.u8(); T.frames = in.u8(); T.fps = in.u8(); T.role = in.u8();
        int house = 0, fpsdiv = 1;
        if (ver >= 2) {
            unsigned char pad[3];
            house = in.u8();
            in.take(pad, 3);
            /* version 3's divisor; version 2 wrote 0 there, read as 1 */
            if (ver >= 3 && pad[0] > 1) fpsdiv = pad[0];
            /* version 5's texture flags: bit0 the alpha bleed is done; version 6's bit1,
               the coverage-held mip chain */
            T.bled = (ver >= 5 && (pad[1] & 1));
            T.cover = (ver >= 6 && (pad[1] & 2));
            if (ver >= 5 && (pad[1] & ~(ver >= 6 ? 3 : 1))) { in.fail("a texture has flags this build does not know"); break; }
        } else {
            T.bled = false;
            T.cover = false;
        }
        T.fpsf = (float)T.fps / (float)fpsdiv;
        if (in.bad) break;
        /* bit0 a Nod decode follows, bit1 a mask follows; a mask alone would give the
           other colours with no Nod look to stand beside them, so it is refused. Only the
           base (0), damaged (2) and overlay (6) textures carry house paint. */
        if (house > 3 || house == 2
            || (house && T.role != 0 && T.role != 2 && T.role != 6)) {
            snprintf(msg, sizeof msg, "texture %u has an impossible house byte %d", t, house);
            in.fail(msg);
            break;
        }
        /* VERSION 5 takes the hand-painted method's 2048 atlases; 1024 before */
        const int maxw = ver >= 5 ? 2048 : 1024;
        if (T.w == 0 || T.h == 0 || T.w > maxw || T.h > maxw
            || (T.w & (T.w - 1)) || (T.h & (T.h - 1))) {
            snprintf(msg, sizeof msg, "texture %u is %dx%d, not a power of two up to %d",
                     t, T.w, T.h, maxw);
            in.fail(msg);
            break;
        }
        if (T.grid < 1 || T.frames < 1 || T.frames > T.grid * T.grid
            || T.role > maxRole) {
            snprintf(msg, sizeof msg, "texture %u has an impossible flipbook or role", t);
            in.fail(msg);
            break;
        }
        const size_t sz = (size_t)T.w * T.h * 4;
        T.house = house;
        T.csize = 0;
        if (ver >= 5) {
            /* one zlib stream: the pixels, the Nod decode, the mask */
            const uint32_t cs = in.u32();
            if (in.bad) break;
            if (cs == 0 || in.o + cs > b.size()) {
                in.fail("a texture's stream runs past the end of the file");
                break;
            }
            T.off = (long)in.o;
            T.csize = (long)cs;
            in.o += cs;
            continue;
        }
        if (in.o + sz > b.size()) { in.fail("a texture runs past the end of the file"); break; }
        T.off = (long)in.o;
        in.o += sz;
        if (house & 1) {
            if (in.o + sz > b.size()) { in.fail("a Nod decode runs past the end of the file"); break; }
            in.o += sz;
        }
        if (house & 2) {
            const size_t msz = (size_t)T.w * T.h;
            if (in.o + msz > b.size()) { in.fail("a house mask runs past the end of the file"); break; }
            in.o += msz;
        }
    }

    for (int s = 0; s < EBS_N; s++) {
        m.set[s].piece.clear();
        m.set[s].tri.clear();
    }
    for (int fs = 0; fs < (int)nset && !in.bad; fs++) {
        const int s = setOf ? setOf[fs] : fs;
        EbldSet& S = m.set[s];
        const uint32_t np = in.u32(), nt = in.u32();
        if (in.bad) break;
        if (np == 0 || np > 4096 || nt == 0 || nt > 200000) {
            snprintf(msg, sizeof msg, "set %d has %u pieces and %u triangles", s, np, nt);
            in.fail(msg);
            break;
        }
        if (!in.available(np, ver >= 5 ? 76 : 60)) break;
        S.piece.resize(np);
        uint32_t run = 0;
        for (uint32_t k = 0; k < np && !in.bad; k++) {
            EbldPiece& P = S.piece[k];
            memset(P.name, 0, sizeof P.name);
            in.take(P.name, rv >= 5 ? 32 : 16);
            P.parent = in.i16();
            P.zone = in.u8();
            P.flags = in.u8();
            for (int c = 0; c < 3; c++) P.c[c] = in.f32();
            for (int c = 0; c < 3; c++) P.push[c] = in.f32();
            P.size = in.f32();
            const uint32_t t0 = in.u32(), tn = in.u32();
            P.nhull = in.u8();
            unsigned char pad[3];
            in.take(pad, 3);
            if (in.bad) break;
            /* THE RUNS TILE THE SET: each piece's triangles start where the last piece's
               ended. That is what lets a piece be drawn as one draw_mesh range. */
            if (t0 != run || tn > nt || t0 + tn > nt) {
                snprintf(msg, sizeof msg, "set %d piece %u (%s) does not continue the "
                         "triangle list", s, k, P.name);
                in.fail(msg);
                break;
            }
            run = t0 + tn;
            P.tri0 = (int)t0; P.ntri = (int)tn;
            if (P.nhull > 16) { in.fail("a piece has more than sixteen hull points"); break; }
            for (int hI = 0; hI < P.nhull; hI++)
                for (int c = 0; c < 3; c++) P.hull[hI][c] = in.f32();
            if (in.bad) break;
            const bool chip = (P.flags & EBF_CHIP) != 0;
            if ((P.flags & ~63) || (chip && (s != EBS_CUT || P.zone > 7))
                || (!chip && P.zone != 255 && P.zone > 7)) {
                snprintf(msg, sizeof msg, "set %d piece %u (%s) has bad flags or zone",
                         s, k, P.name);
                in.fail(msg);
                break;
            }
            if (s == EBS_DESTROYED ? (P.parent < -1 || P.parent >= 4096) : (P.parent != -1)) {
                snprintf(msg, sizeof msg, "set %d piece %u (%s) has a bad parent", s, k, P.name);
                in.fail(msg);
                break;
            }
            if (P.size < 0.0f) { in.fail("a piece has a negative size"); break; }
        }
        if (in.bad) break;
        if (run != nt) {
            snprintf(msg, sizeof msg, "set %d's pieces cover %u of its %u triangles", s, run, nt);
            in.fail(msg);
            break;
        }
        if (!in.available(nt, ver >= 5 ? 144 : 108)) break;
        S.tri.resize(nt);
        for (uint32_t t = 0; t < nt && !in.bad; t++) {
            EbldTri& T = S.tri[t];
            T.tex = in.i16(); T.texDmg = in.i16(); T.texGlow = in.i16(); T.texOver = in.i16();
            T.mode = in.u8(); T.kind = in.u8(); T.wrap = in.u8();
            T.tflags = in.u8();
            if (rv < 4) T.tflags = 0;         /* padding before version 4 */
            for (int k = 0; k < 3 && !in.bad; k++) {
                EbldVert& V = T.v[k];
                V.x = in.f32(); V.y = in.f32(); V.z = in.f32();
                V.u = in.f32(); V.v = in.f32(); V.ud = in.f32(); V.vd = in.f32();
                V.r = in.u8(); V.g = in.u8(); V.b = in.u8(); V.a = in.u8();
                if (rv >= 5) { V.nx = in.f32(); V.ny = in.f32(); V.nz = in.f32(); }
            }
            if (in.bad) break;
            if (rv < 5) {
                /* no normals before version 5: each corner takes its face's */
                const float e1[3] = { T.v[1].x - T.v[0].x, T.v[1].y - T.v[0].y, T.v[1].z - T.v[0].z };
                const float e2[3] = { T.v[2].x - T.v[0].x, T.v[2].y - T.v[0].y, T.v[2].z - T.v[0].z };
                float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                               e1[0] * e2[1] - e1[1] * e2[0] };
                const float L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (L > 1e-12f) { n[0] /= L; n[1] /= L; n[2] /= L; }
                else { n[0] = 0.0f; n[1] = 1.0f; n[2] = 0.0f; }
                for (int k = 0; k < 3; k++) { T.v[k].nx = n[0]; T.v[k].ny = n[1]; T.v[k].nz = n[2]; }
            }
            const int nt16 = (int)ntex;
            if (T.tex < -1 || T.tex >= nt16 || T.texDmg < -1 || T.texDmg >= nt16
                || T.texGlow < -1 || T.texGlow >= nt16 || T.texOver < -1 || T.texOver >= nt16
                || (T.mode != MODE_OPAQUE && T.mode != MODE_CUTOUT && T.mode != MODE_XLU)
                || T.kind > 2 || (T.wrap & 0xF0)
                || (T.tflags & ~(rv >= 5 ? (EBT_TWO | EBT_EMIT | EBT_WAVE) : EBT_TWO))) {
                snprintf(msg, sizeof msg, "set %d triangle %u has a bad texture, mode, kind "
                         "or wrap", s, t);
                in.fail(msg);
                break;
            }
        }
    }
    /* The DESTROYED pieces' parents index the CUT set, which is only complete now. */
    if (!in.bad && nset == EBS_N)
        for (size_t k = 0; k < m.set[EBS_DESTROYED].piece.size(); k++)
            if (m.set[EBS_DESTROYED].piece[k].parent >= (int)m.set[EBS_CUT].piece.size()) {
                in.fail("a destroyed piece names a cut piece that does not exist");
                break;
            }

}

/* What the file implies and the engine asks of it often, and the attachment reset: worked
   out once a model's records are read (or a wall's mask is split off), never from a draw. */
void ebld_derive(EbldModel& m)
{
    ebld_derive_texture_masks(m);
    const int ncut = (int)m.set[EBS_CUT].piece.size();
    m.nmotion = 0;
    m.motion0.assign((size_t)ncut, 0);
    for (int k = 0; k < ncut; k++) {
        m.motion0[k] = m.nmotion;
        m.nmotion += (int)m.px[k].mo.size();
    }
    m.hasTwo = false;
    for (size_t t = 0; t < m.set[EBS_CUT].tri.size(); t++)
        if (m.set[EBS_CUT].tri[t].tflags & EBT_TWO) m.hasTwo = true;
    /* the slab's top, which the falling pieces rest on, and how many chips there are */
    m.nchip = 0;
    for (int s = 0; s < EBS_N; s++) {
        EbldSet& S = m.set[s];
        S.hasSlab = false;
        S.slabTop = 0.0f;
        for (size_t k = 0; k < S.piece.size(); k++) {
            const EbldPiece& P = S.piece[k];
            if (s == EBS_CUT && (P.flags & EBF_CHIP)) m.nchip++;
            if (!(P.flags & EBF_SLAB)) continue;
            float top = P.c[1];
            for (int hI = 0; hI < P.nhull; hI++)
                if (P.c[1] + P.hull[hI][1] > top) top = P.c[1] + P.hull[hI][1];
            if (!S.hasSlab || top > S.slabTop) S.slabTop = top;
            S.hasSlab = true;
        }
    }
    ebld_support_build(m);
    m.moveOf.assign(m.set[EBS_INTACT].piece.size(), -1);
    for (size_t k = 0; k < m.move.size(); k++) m.moveOf[m.move[k].piece] = (int)k;
    m.emitState[0] = m.emitState[1] = m.emitState[2] = false;
    for (size_t e = 0; e < m.emit.size(); e++) m.emitState[m.emit[e].state % 3] = true;
    m.attached = false;
    m.tex0 = -1;
    for (int i = 0; i < EBM_N; i++) m.mesh[i] = -1;
    m.shadow0 = m.shadow1 = 0;
    m.drawn = 0;
    m.resident = m.residentAll = m.cutBuilt = false;
    /* which textures the whole model draws with: the rest wait for the first hit */
    m.texIntact.assign(m.tex.size(), m.nset == 1 ? 1 : 0);
    for (size_t t = 0; t < m.set[EBS_INTACT].tri.size(); t++) {
        const int x = m.set[EBS_INTACT].tri[t].tex;
        if (x >= 0 && x < (int)m.tex.size()) m.texIntact[x] = 1;
    }
    /* THE WAVED TRIANGLES at rest, in the model frame the wave is written in */
    for (int q = 0; q < 2; q++) {
        const EbldSet& S = m.set[q ? EBS_CUT : EBS_INTACT];
        m.waveOf[q].assign(S.tri.size(), -1);
        m.waveT[q].clear();
        m.waveCache[q].clear();
        if (m.wave.empty()) continue;
        for (size_t t = 0; t < S.tri.size(); t++) {
            const EbldTri& T = S.tri[t];
            if (!(T.tflags & EBT_WAVE)) continue;
            /* which wave's box holds it (the first; the baker marked it for one) */
            int wi = -1;
            for (size_t w = 0; w < m.wave.size() && wi < 0; w++) {
                const float* a = m.wave[w].a;
                bool in = true;
                for (int k = 0; k < 3 && in; k++) {
                    const float X = T.v[k].x / 1024.0f, Y = -T.v[k].z / 1024.0f, Z = T.v[k].y / 1024.0f;
                    const float sa = (X - a[0]) * a[2] + (Y - a[1]) * a[3] - a[6];
                    const float qa = (X - a[0]) * a[4] + (Y - a[1]) * a[5];
                    in = sa >= a[10] - 1e-4f && sa <= a[11] + 1e-4f && fabsf(qa) <= a[12] + 1e-4f
                      && Z >= a[13] - 1e-4f && Z <= a[14] + 1e-4f;
                }
                if (in) wi = (int)w;
            }
            if (wi < 0) wi = 0;
            const float* a = m.wave[wi].a;
            EbldWaveT W;
            W.w = wi;
            for (int k = 0; k < 3; k++) {
                const EbldVert& V = T.v[k];
                EbldWaveV& o = W.v[k];
                o.p[0] = V.x; o.p[1] = V.y; o.p[2] = V.z;
                o.n[0] = V.nx; o.n[1] = V.ny; o.n[2] = V.nz;
                const float X = V.x / 1024.0f, Y = -V.z / 1024.0f;
                o.s = (X - a[0]) * a[2] + (Y - a[1]) * a[3] - a[6];
                o.z = V.y / 1024.0f;
                o.c[0] = V.r; o.c[1] = V.g; o.c[2] = V.b;
                /* across the cloth in the pack frame is (across x, 0, -across y) */
                const float d = V.nx * a[4] - V.nz * a[5];
                o.side = d > 0.5f ? 1 : d < -0.5f ? -1 : 0;
            }
            m.waveOf[q][t] = (int)m.waveT[q].size();
            m.waveT[q].push_back(W);
        }
        if (mesh_perf_switch("OPENCNC3D_EBLD_WAVE_CACHE")) {
            try {
                if (!mesh_perf_switch("OPENCNC3D_EBLD_WAVE_CACHE_ALLOC_OK")) throw std::bad_alloc();
                m.waveCache[q].resize(std::min(m.waveT[q].size(), (size_t)2048));
            } catch (const std::bad_alloc&) {
                m.waveCache[q].clear();
            }
        }
    }
    for (int i = 0; i < EBM_N; i++) { m.waveMesh[i].clear(); m.wavePosed[i] = -1.0e30f; }
}

bool ebld_read_one(const char* path, EbldModel& m, size_t maxSourceBytes,
                          bool boundedStages)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> b;
    try {
        /* THE WHOLE FILE IN ONE BLOCK. Grown by insert, the buffer doubled its way up to
           the file's size, so a 38 MB file ended in a 64 MB block taken while the 32 MB
           one before it was still held: the largest requests a mission start makes, and
           the first to be refused when memory runs short. */
        if (fseek(f, 0, SEEK_END) == 0) {
            const long size = ftell(f);
            if (size > 0 && (!maxSourceBytes || (size_t)size <= maxSourceBytes))
                b.reserve((size_t)size);
        }
        rewind(f);
        unsigned char chunk[65536];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) {
            if (maxSourceBytes && (b.size() > maxSourceBytes || n > maxSourceBytes - b.size())) {
                fclose(f);
                return false;
            }
            b.insert(b.end(), chunk, chunk + n);
        }
    } catch (...) {
        fclose(f);
        throw;
    }
    fclose(f);
    EbldIn in;
    in.b = &b; in.o = 0; in.bad = false; in.why[0] = 0;
    in.bounded = maxSourceBytes != 0;
    char msg[200];
    char magic[4] = { 0, 0, 0, 0 }, type[9];
    in.take(magic, 4);
    if (!in.bad && memcmp(magic, "EBLD", 4) != 0) in.fail("it is not an EBLD file");
    /* VERSION 2 adds house paint to a texture (a house byte in its header, then a Nod
       decode and a mask after its pixels). A version 1 file is still read: its textures
       simply carry none, and the building wears the GDI look for every house.
       VERSION 3 adds a building with the INTACT set alone (nset 1), a flipbook rate that
       is not a whole number (a divisor byte in the texture header), the animated-texture
       role, and a tail after the emitters: the moving parts and the wall flag. A version
       2 file reads exactly as it did.
       VERSION 4 adds a building with INTACT and CUT and no DESTROYED set (nset 2), a flag
       byte per triangle, the emitters' spark fields and gates, and after the moving parts
       a record per CUT piece (its turn, shove, bend and looping motions) and the liquids.
       VERSION 5 adds textures up to 2048 a side stored as zlib streams, piece names up to
       31 characters, a smooth normal per corner, a triangle's SELF-LIT and WAVE flags in
       every set, the destroyed state's emitters, the waves (the Barracks' flag), and a
       wall's damaged and destroyed stages per connection mask.
       VERSION 6 adds an emitter's sync to the idle clock, a moving part of kind CLIP and
       the clips after the wall ranges (per-frame part animation: the Oil Pump's nodding,
       the Blossom Trees' idle loop), a drain with no floor (SHIFT), and the death's centre
       as two more parameters. */
    const uint32_t ver = in.u32();
    if (!in.bad && (ver < 1 || ver > 6)) {
        snprintf(msg, sizeof msg, "it is format version %u and this build reads 1 to 6",
                 ver);
        in.fail(msg);
    }
    m.version = (int)ver;
    memset(type, 0, sizeof type);
    in.take(type, 8);
    type[8] = 0;
    const uint32_t ntex = in.u32(), nset = in.u32(), nemit = in.u32(), nparam = in.u32();
    if (!in.bad && (ntex == 0 || ntex > 64)) in.fail("its texture count is out of range");
    if (!in.bad && nset != EBS_N && !(ver >= 3 && nset == 1) && !(ver >= 4 && nset == 2))
        in.fail("it carries neither three sets, nor the intact and cut sets, nor the intact "
                "set alone");
    m.nset = (int)nset;
    if (!in.bad && maxSourceBytes && !boundedStages && nset != 1)
        in.fail("bounded preparation requires an intact-only source");
    /* (a staged wall carries its sixteen masks' emitters: version 5 allows more) */
    if (!in.bad && nemit > (ver >= 5 ? 1024u : 64u)) in.fail("its emitter count is out of range");
    if (!in.bad && (nparam < EBP_N || nparam > 256))
        in.fail("its parameter table is too short or too long");
    m.type = type;
    m.param.clear();
    for (uint32_t i = 0; i < nparam && !in.bad; i++) m.param.push_back(in.f32());
    /* (a file older than version 6 has no blast centre: the footprint's centre) */
    if (m.param.size() < (size_t)EBP_N6) m.param.resize((size_t)EBP_N6, 0.0f);
    m.sea = m.param.size() >= (size_t)EBP_SEA_N;

    ebld_read_body(in, b, m, ver, ntex, nset, ver >= 3 ? 9 : 8, NULL);

    m.emit.resize(in.bad ? 0 : nemit);
    for (uint32_t e = 0; e < nemit && !in.bad; e++) {
        EbldEmit& E = m.emit[e];
        E.state = in.u8(); E.src = in.u8(); E.piece = in.i16();
        const uint32_t npt = in.u32();
        if (in.bad) break;
        if (E.state > (ver >= 5 ? 2 : 1) || E.src > (ver >= 4 ? 6u : 3u) || E.piece < -1
            || (nset == 1 && E.piece >= 0) || (E.state == 2 && E.piece >= 0)
            || E.piece >= (int)m.set[EBS_CUT].piece.size() || npt == 0 || npt > 65536) {
            snprintf(msg, sizeof msg, "emitter %u has a bad state, source, piece or point "
                     "count", e);
            in.fail(msg);
            break;
        }
        E.npoint = (int)npt;
        if (!in.available(npt, 16)) break;
        E.pt.resize((size_t)npt * 4);
        E.wsum = 0.0f;
        for (uint32_t p = 0; p < npt * 4 && !in.bad; p++) E.pt[p] = in.f32();
        for (uint32_t p = 0; p < npt; p++) {
            if (E.pt[p * 4 + 3] < 0.0f) E.pt[p * 4 + 3] = 0.0f;
            E.wsum += E.pt[p * 4 + 3];
        }
        E.rate = in.f32();
        E.life[0] = in.f32(); E.life[1] = in.f32();
        E.size[0] = in.f32(); E.size[1] = in.f32();
        for (int c = 0; c < 3; c++) E.vel[c] = in.f32();
        for (int c = 0; c < 3; c++) E.dir[c] = in.f32();
        E.speed = in.f32(); E.jitter = in.f32(); E.drag = in.f32(); E.rise = in.f32();
        in.take(E.rgba, 4);
        E.fade = in.f32(); E.delay = in.f32(); E.ramp = in.f32(); E.disc = in.f32();
        if (!in.bad && (E.rate < 0.0f || E.life[0] <= 0.0f || E.life[1] < E.life[0])) {
            snprintf(msg, sizeof msg, "emitter %u has a bad rate or life", e);
            in.fail(msg);
        }
        /* VERSION 4: the spark fields and the gates, 72 bytes after the disc */
        E.eflags = 0;
        E.burstEvery[0] = E.burstEvery[1] = E.burstCount[0] = E.burstCount[1] = 0.0f;
        E.gravity = E.until = E.untilFade = 0.0f;
        E.onPiece = -1;
        E.onAbove = E.onCount[0] = E.onCount[1] = E.fill = 0.0f;
        for (int c = 0; c < 5; c++) E.light[c] = 0.0f;
        if (ver >= 4 && !in.bad) {
            E.eflags = (int)in.u32();
            E.burstEvery[0] = in.f32(); E.burstEvery[1] = in.f32();
            E.burstCount[0] = in.f32(); E.burstCount[1] = in.f32();
            E.gravity = in.f32();
            E.until = in.f32(); E.untilFade = in.f32();
            E.onPiece = in.i16();
            (void)in.u16();
            E.onAbove = in.f32(); E.onCount[0] = in.f32(); E.onCount[1] = in.f32();
            E.fill = in.f32();
            for (int c = 0; c < 5; c++) E.light[c] = in.f32();
            if (!in.bad && ((E.eflags & ~(ver >= 6 ? 127 : 63))
                            || ((E.eflags & EBE_BURST) && (E.burstEvery[0] < 0.0f
                                || E.burstEvery[1] < E.burstEvery[0]
                                || E.burstCount[1] < E.burstCount[0]))
                            || ((E.eflags & EBE_BURSTON) && (E.onPiece < 0
                                || E.onPiece >= (int)m.set[EBS_CUT].piece.size()))
                            || (!(E.eflags & EBE_BURSTON) && E.onPiece != -1))) {
                snprintf(msg, sizeof msg, "emitter %u has impossible spark fields or gates", e);
                in.fail(msg);
            }
        }
        /* VERSION 6: the sync, 16 bytes after the gates */
        E.syncAt = E.syncPeriod = E.syncCount[0] = E.syncCount[1] = 0.0f;
        if (ver >= 6 && !in.bad) {
            E.syncAt = in.f32(); E.syncPeriod = in.f32();
            E.syncCount[0] = in.f32(); E.syncCount[1] = in.f32();
            if (!in.bad && (E.eflags & EBE_SYNC)
                && (!(E.syncPeriod > 0.0f) || E.syncAt < 0.0f || E.syncCount[1] < E.syncCount[0])) {
                snprintf(msg, sizeof msg, "emitter %u has an impossible sync", e);
                in.fail(msg);
            }
        }
    }
    /* THE VERSION 3 TAIL: the flags, and the moving parts in INTACT piece order */
    m.flags = 0;
    m.move.clear();
    if (!in.bad && ver >= 3) {
        m.flags = (int)in.u32();
        const uint32_t nmove = in.u32();
        const int nip = (int)m.set[EBS_INTACT].piece.size();
        const int known = (ver >= 4) ? (EBX_WALL | EBX_REST | EBX_SCORCHCELL) : EBX_WALL;
        /* (version 5 gives a staged wall the REST flag: its pieces land on its base) */
        if (!in.bad && (m.flags & ~known)) in.fail("it has flags this build does not know");
        if (!in.bad && nmove > (uint32_t)nip) in.fail("it has more moving parts than pieces");
        int last = -1;
        for (uint32_t k = 0; k < nmove && !in.bad; k++) {
            EbldMove mv;
            mv.piece = in.u16();
            mv.kind = in.u8();
            (void)in.u8();
            for (int c = 0; c < 9; c++) mv.a[c] = in.f32();
            if (in.bad) break;
            if (mv.piece <= last || mv.piece >= nip || mv.kind > (ver >= 6 ? EBV_CLIP : EBV_FILL)
                || (mv.kind == EBV_SPIN && mv.a[6] <= 0.0f)
                || (mv.kind == EBV_FILL && !(mv.a[0] < mv.a[1]))) {
                snprintf(msg, sizeof msg, "moving part %u is out of order or impossible", k);
                in.fail(msg);
                break;
            }
            last = mv.piece;
            m.move.push_back(mv);
        }
        /* A WALL is exactly its sixteen connection pieces, nothing moving: the draw indexes
           the pieces by the cell's connection nibble. Version 5 may give it its stages. */
        if (!in.bad && (m.flags & EBX_WALL)
            && (nip != 16 || !m.move.empty()
                || !(nset == 1 ? nemit == 0 : (ver >= 5 && nset == EBS_N))))
            in.fail("a wall that is not sixteen still pieces");
    }
    /* THE VERSION 4 TAIL: a record per CUT piece, then the liquids. */
    const int ncut = (int)m.set[EBS_CUT].piece.size();
    m.px.clear();
    m.liquid.clear();
    if (!in.bad && ver >= 4) {
        const uint32_t npx = in.u32();
        if (!in.bad && (int)npx != ncut) in.fail("its piece table does not match its cut set");
        for (uint32_t k = 0; k < npx && !in.bad; k++) {
            EbldPX X;
            X.spin = in.i16();
            X.parent = in.i16();
            X.flags = in.u16();
            const int nmo = in.u16();
            for (int c = 0; c < 3; c++) X.v[c] = in.f32();
            for (int c = 0; c < 3; c++) X.w[c] = in.f32();
            X.ghost = in.f32();
            for (int c = 0; c < 3; c++) X.ball[c] = in.f32();
            for (int c = 0; c < 8; c++) X.bend[c] = in.f32();
            X.seed = in.f32();
            if (in.bad) break;
            if (X.spin < -1 || X.spin >= (int)m.move.size()
                || (X.spin >= 0 && m.move[X.spin].kind >= EBV_FILL)
                || X.parent < -1 || X.parent >= ncut || X.parent == (int)k
                || (X.flags & ~127) || nmo > 16 || X.ghost < 0.0f
                || ((X.flags & EBQ_BALL) && X.ball[0] <= 0.0f)
                || ((X.flags & EBQ_BEND) && X.bend[7] <= 0.0f)
                || (nmo > 0) != ((X.flags & EBQ_LOOP) != 0)) {
                snprintf(msg, sizeof msg, "cut piece %u's record is impossible", k);
                in.fail(msg);
                break;
            }
            for (int q = 0; q < nmo && !in.bad; q++) {
                EbldMotion mo;
                mo.type = in.u8();
                const int ntry = in.u8();
                (void)in.u16();
                for (int c = 0; c < 3; c++) mo.pivot[c] = in.f32();
                for (int c = 0; c < 3; c++) mo.axis[c] = in.f32();
                mo.rest = in.f32(); mo.settle = in.f32();
                mo.stroke[0] = in.f32(); mo.stroke[1] = in.f32();
                mo.period[0] = in.f32(); mo.period[1] = in.f32();
                mo.shudder[0] = in.f32(); mo.shudder[1] = in.f32();
                if (in.bad) break;
                if (mo.type > 1 || mo.settle <= 0.0f) {
                    snprintf(msg, sizeof msg, "cut piece %u has an impossible motion", k);
                    in.fail(msg);
                    break;
                }
                for (int tI = 0; tI < ntry && !in.bad; tI++) {
                    const int nkey = in.u16();
                    (void)in.u16();
                    if (in.bad || nkey < 1 || nkey > 64) {
                        in.fail("a motion's try has no keys or too many");
                        break;
                    }
                    std::vector<float> keys((size_t)nkey * 3);
                    for (int c = 0; c < nkey * 3; c++) keys[c] = in.f32();
                    mo.tries.push_back(keys);
                }
                X.mo.push_back(mo);
            }
            m.px.push_back(X);
        }
        const uint32_t nliq = in.u32();
        if (!in.bad && nliq > (uint32_t)ncut) in.fail("it has more liquids than pieces");
        for (uint32_t k = 0; k < nliq && !in.bad; k++) {
            EbldLiquid L;
            L.piece = in.u16();
            L.kind = in.u8();
            L.flags = in.u8();
            L.a = in.f32(); L.b = in.f32(); L.c = in.f32();
            L.seconds = in.f32(); L.speed = in.f32(); L.gate = in.f32(); L.rest = in.f32();
            if (in.bad) break;
            if (L.piece >= ncut || L.kind > EBL_FILL
                || (L.flags & ~(EBL_GATE | (ver >= 6 ? EBL_SHIFT : 0)))
                || (L.kind == EBL_DRAIN && !(m.set[EBS_CUT].piece[L.piece].flags & EBF_WATER))
                || (L.kind == EBL_FALL
                    && !(m.set[EBS_CUT].piece[L.piece].flags & EBF_WATERFALL))
                || (L.kind == EBL_FILL && !(L.a < L.b))) {
                snprintf(msg, sizeof msg, "liquid %u is impossible", k);
                in.fail(msg);
                break;
            }
            m.liquid.push_back(L);
        }
    }
    /* THE VERSION 5 TAIL: the waves, then a staged wall's ranges per connection mask */
    m.wave.clear();
    m.wallStaged = false;
    m.wallMask = m.texOwner = -1;
    for (int k = 0; k < 16; k++) {
        m.wallSub[k] = -1;
        for (int c = 0; c < 6; c++) m.wallRange[k][c] = 0;
    }
    if (!in.bad && ver >= 5) {
        const uint32_t nw = in.u32();
        if (!in.bad && nw > 4) in.fail("it has more than four waves");
        for (uint32_t w = 0; w < nw && !in.bad; w++) {
            EbldWave W;
            for (int c = 0; c < 33; c++) W.a[c] = in.f32();
            const uint32_t nm = in.u32();
            if (in.bad) break;
            if (nm < 1 || nm > 16 || !(W.a[7] > 0.0f) || !(W.a[16] > 0.0f)) {
                in.fail("a wave is impossible");
                break;
            }
            if (!in.available(nm, 28)) break;
            W.mode.resize((size_t)nm * 7);
            for (uint32_t c = 0; c < nm * 7; c++) W.mode[c] = in.f32();
            for (uint32_t q = 0; q < nm; q++)
                if (!(W.mode[q * 7 + 1] > 0.0f)) in.fail("a wave's mode has no wavelength");
            m.wave.push_back(W);
        }
        if (!in.bad && (m.flags & EBX_WALL) && nset == EBS_N) {
            const int nc = (int)m.set[EBS_CUT].piece.size();
            const int nd = (int)m.set[EBS_DESTROYED].piece.size();
            int cc = 0, dc = 0, ec = 0;
            for (int k = 0; k < 16 && !in.bad; k++) {
                for (int c = 0; c < 6; c++) m.wallRange[k][c] = in.u16();
                const int* r = m.wallRange[k];
                if (in.bad) break;
                if (r[0] != cc || r[2] != dc || r[4] != ec || r[1] < 1) {
                    in.fail("a wall's mask ranges do not tile its sets");
                    break;
                }
                cc += r[1]; dc += r[3]; ec += r[5];
                for (int d = r[2]; d < r[2] + r[3]; d++) {
                    const int par = m.set[EBS_DESTROYED].piece[d].parent;
                    if (par >= 0 && (par < r[0] || par >= r[0] + r[1]))
                        in.fail("a wall's shard breaks from another mask's piece");
                }
                for (int e = r[4]; e < r[4] + r[5]; e++) {
                    const int pc = m.emit[e].piece;
                    if (pc >= 0 && (pc < r[0] || pc >= r[0] + r[1]))
                        in.fail("a wall's emitter rides another mask's piece");
                }
            }
            if (!in.bad && (cc != nc || dc != nd || ec != (int)nemit))
                in.fail("a wall's mask ranges do not tile its sets");
            m.wallStaged = !in.bad;
        }
    }
    /* THE VERSION 6 TAIL: the clips. Every index is checked here so the draw can trust
       them: a CLIP move names an INTACT clip and one of its parts, a CUT clip's map names a
       CUT piece, one of its own parts and one of the INTACT clip's. */
    m.clip.clear();
    m.clipIntact = m.clipCut = -1;
    m.clipPart.assign(m.set[EBS_CUT].piece.size(), -1);
    m.clipIPart.assign(m.set[EBS_CUT].piece.size(), -1);
    if (!in.bad && ver >= 6) {
        const uint32_t nc = in.u32();
        if (!in.bad && nc > 8) in.fail("it has more than eight clips");
        for (uint32_t c = 0; c < nc && !in.bad; c++) {
            EbldClip C;
            C.set = in.u8();
            const int fl = in.u8();
            C.nparts = in.u16();
            C.frames = (int)in.u32();
            C.fps = in.f32();
            const uint32_t nseq = in.u32();
            if (in.bad) break;
            C.idle = (fl & 1) != 0;
            if (C.set > 1 || (fl & ~1) || (C.idle && C.set != 0) || C.nparts < 1
                || C.nparts > 256 || C.frames < 1 || C.frames > 20000 || !(C.fps > 0.0f)
                || nseq > 100000 || (size_t)C.frames * C.nparts * 12 > 8000000) {
                in.fail("a clip is impossible");
                break;
            }
            if (!in.available(nseq, 4)) break;
            C.seq.resize(nseq);
            for (uint32_t q = 0; q < nseq && !in.bad; q++) {
                C.seq[q] = (int)in.u32();
                if (C.seq[q] >= C.frames) in.fail("a clip's order names a frame it has not");
            }
            const size_t nm = (size_t)C.frames * C.nparts * 12;
            if (!in.available(nm, 4)) break;
            C.mat.resize(nm);
            for (size_t q = 0; q < nm && !in.bad; q++) C.mat[q] = in.f32();
            C.turn = 0;
            if (C.set == 1 && !in.bad) {
                if (m.clipIntact < 0 || m.clipCut >= 0 || m.nset < 2) {
                    in.fail("a cut clip without the intact clip, or a second one");
                    break;
                }
                C.turn = (int)in.u32();
                if (!in.available((size_t)C.frames, 4)) break;
                C.phase.resize((size_t)C.frames);
                for (int q = 0; q < C.frames && !in.bad; q++) C.phase[q] = in.f32();
                const uint32_t nmap = in.u32();
                if (!in.bad && (C.turn < 1 || nmap > (uint32_t)m.clipPart.size()))
                    in.fail("a cut clip's turn or map is impossible");
                for (uint32_t q = 0; q < nmap && !in.bad; q++) {
                    const int pc = in.u16(), part = in.u16(), ip = in.u16();
                    (void)in.u16();
                    if (in.bad) break;
                    if (pc >= (int)m.clipPart.size() || part >= C.nparts
                        || ip >= m.clip[m.clipIntact].nparts || m.clipPart[pc] >= 0) {
                        in.fail("a cut clip's map names a piece or part it has not");
                        break;
                    }
                    m.clipPart[pc] = part;
                    m.clipIPart[pc] = ip;
                }
                m.clipCut = (int)m.clip.size();
            } else if (!in.bad) {
                if (m.clipIntact >= 0) { in.fail("a second intact clip"); break; }
                m.clipIntact = (int)m.clip.size();
            }
            m.clip.push_back(C);
        }
        for (size_t k = 0; k < m.move.size() && !in.bad; k++) {
            const EbldMove& mv = m.move[k];
            if (mv.kind != EBV_CLIP) continue;
            if ((int)mv.a[0] != m.clipIntact || m.clipIntact < 0 || mv.a[1] < 0.0f
                || (int)mv.a[1] >= m.clip[m.clipIntact].nparts)
                in.fail("a moving part names a clip or part the file has not");
        }
    }
    /* (under Red Alert, a structure whose clip its engine's state plays: RA_DRIVE) */
    m.raDrive = -1;
    if (!in.bad && g_raModule) ebld_ra_drive_prepare(m);
    if (!in.bad) {
        const float st = m.param[EBP_SCORCH_TEX];
        const bool none = (st == -1.0f && ((m.flags & EBX_WALL) || m.nset == 1));
        if (!none && (st < 0.0f || (int)st >= (int)ntex || (float)(int)st != st))
            in.fail("the scorch texture index is out of range");
        else if (m.param[EBP_CHIP_STEP] <= 0.0f || m.param[EBP_CHIP_STEP] > 1.0f)
            in.fail("the chip step is not a fraction of strength");
    }
    /* THE EXPLOSION, an optional trailer in a file of any version (bake_ebld.py's layout):
       the lab's recipe, slot by slot. A file without it plays the engine's own FRAG3 table
       at the death's centre, which is the same recipe as the lab's today. */
    m.boom.clear();
    m.boomDur = m.boomUntil = 0;
    m.boomShake = 0.0f;
    if (!in.bad && in.o + 4 <= b.size() && !memcmp(&b[in.o], "BOOM", 4)) {
        in.o += 4;
        const uint32_t ns = in.u32(), dur = in.u32(), until = in.u32();
        in.f32();                             /* the lab's trail scale: the engine's own dial */
        const float cells = in.f32();         /* the lab's jolt, in footprint cells */
        if (!in.bad && !(cells > 0.0f && cells <= 8.0f)) in.fail("its explosion's jolt is impossible");
        m.boomShake = cells;
        if (!in.bad && (ns < 1 || ns > 64 || dur < 1 || until < dur || until > 4096))
            in.fail("its explosion's header is impossible");
        if (!in.bad && (m.flags & EBX_WALL)) in.fail("a wall carries an explosion");
        for (uint32_t i = 0; i < ns && !in.bad; i++) {
            EbldBoomSlot S;
            memset(&S, 0, sizeof S);
            in.take(S.name, 24);
            in.take(S.sheet, 12);
            S.name[23] = S.sheet[11] = 0;
            S.src.sys = in.u8();
            S.src.nvar = in.u8();
            S.stage = in.u8();
            S.flags = in.u8();
            S.src.burst = in.i16();
            S.hold = in.i16();
            S.every = in.i16();
            S.src.life = in.i16();
            S.src.lifeR = in.i16();
            S.dx = in.i16(); S.dy = in.i16(); S.dz = in.i16();
            S.src.ppt = in.f32(); S.src.mult = in.f32();
            S.src.spd = in.f32(); S.src.spdR = in.f32();
            S.src.size = in.f32(); S.src.sizeR = in.f32();
            S.src.aMin = in.f32(); S.src.aMax = in.f32();
            S.src.bMin = in.f32(); S.src.bMax = in.f32();
            S.src.yacc = in.f32(); S.src.grow = in.f32();
            S.src.a = in.u8(); S.src.r = in.u8(); S.src.g = in.u8(); S.src.b = in.u8();
            S.src.arate = in.u8();
            unsigned char pad[3];
            in.take(pad, 3);
            S.src.name = NULL;
            if (!in.bad && (!S.name[0] || S.src.sys >= 10 || S.src.nvar < 1 || S.src.nvar > 2
                            || (S.flags & ~(EBB_FLAT | EBB_REP)) || S.src.burst < 0
                            || S.hold < 0 || S.every < 1 || S.src.life < 0))
                in.fail("an explosion slot is impossible");
            m.boom.push_back(S);
        }
        m.boomDur = (int)dur;
        m.boomUntil = (int)until;
    }
    /* THE WIND, a tree's optional trailer after that (bake_ebld.py's layout) */
    m.sway.clear();
    if (!in.bad && in.o + 4 <= b.size() && !memcmp(&b[in.o], "SWAY", 4)) {
        in.o += 4;
        const uint32_t n = in.u32();
        if (!in.bad && n != m.set[EBS_INTACT].tri.size())
            in.fail("its wind weights do not cover its intact triangles");
        if (!in.bad) {
            if (!in.available(n, 6)) return false;
            m.sway.resize((size_t)n * 6);
            in.take(&m.sway[0], m.sway.size());
        }
    }
    if (!in.bad && in.o != b.size()) {
        snprintf(msg, sizeof msg, "%lu bytes follow the last emitter",
                 (unsigned long)(b.size() - in.o));
        in.fail(msg);
    }
    /* A FILE OLDER THAN VERSION 4 speaks of one water and one waterfall through its PARAM
       table, and its pieces do nothing but fall: the same records are made from that, so
       one code path plays every version. */
    if (!in.bad && ver < 4) {
        EbldPX X;
        X.spin = X.parent = -1;
        X.flags = 0;
        for (int c = 0; c < 3; c++) X.v[c] = X.w[c] = X.ball[c] = 0.0f;
        for (int c = 0; c < 8; c++) X.bend[c] = 0.0f;
        X.ghost = X.seed = 0.0f;
        m.px.assign((size_t)ncut, X);
        for (int k = 0; k < ncut; k++) {
            const int fl = m.set[EBS_CUT].piece[k].flags;
            if (!(fl & (EBF_WATER | EBF_WATERFALL))) continue;
            EbldLiquid L;
            L.piece = k;
            L.kind = (fl & EBF_WATER) ? EBL_DRAIN : EBL_FALL;
            L.flags = 0;
            L.a = m.param[EBP_WATER_LEVEL]; L.b = m.param[EBP_WATER_DROP];
            L.c = m.param[EBP_WATER_FLOOR];
            L.seconds = m.param[EBP_WATER_SECONDS];
            L.speed = m.param[EBP_FALL_SPEED];
            L.gate = L.rest = 0.0f;
            m.liquid.push_back(L);
        }
    }
    /* every draining or pouring piece has its record, and no piece has two */
    m.liqOf.assign((size_t)ncut, -1);
    for (size_t k = 0; k < m.liquid.size() && !in.bad; k++) {
        if (m.liqOf[m.liquid[k].piece] >= 0) in.fail("a piece has two liquids");
        m.liqOf[m.liquid[k].piece] = (int)k;
    }
    for (int k = 0; k < ncut && !in.bad; k++)
        if ((m.set[EBS_CUT].piece[k].flags & (EBF_WATER | EBF_WATERFALL)) && m.liqOf[k] < 0)
            in.fail("a draining or pouring piece has no liquid record");
    if (in.bad) {
        fprintf(stderr, "ebld: %s refused: %s\n", path, in.why);
        return false;
    }
    m.path = path;
    m.fileSize = (long)b.size();
    ebld_derive(m);
    return true;
}

/* A STAGED WALL'S MASK AS A MODEL OF ITS OWN: the piece the intact wall draws for that
   connection mask, and the mask's own cut, wreck, emitters and piece records, every index
   re-based to the mask's ranges. It shares the wall's file and textures (texOwner); a
   damaged or destroyed wall cell is a small building played by it. */
void ebld_wall_split(const EbldModel& W, int owner, int k, EbldModel& S)
{
    const int* r = W.wallRange[k];
    const int c0 = r[0], cn = r[1], d0 = r[2], dn = r[3], e0 = r[4], en = r[5];
    S.type = W.type;
    S.tag = W.tag;
    S.path = W.path;
    S.fileSize = W.fileSize;
    S.version = W.version;
    S.nset = EBS_N;
    S.flags = W.flags & ~EBX_WALL;
    S.param = W.param;
    S.tex = W.tex;
    /* the sets: the wall's piece k alone, then the mask's cut and wreck */
    {
        const EbldSet& I = W.set[EBS_INTACT];
        EbldSet& O = S.set[EBS_INTACT];
        O.piece.assign(1, I.piece[k]);
        O.piece[0].tri0 = 0;
        O.tri.assign(I.tri.begin() + I.piece[k].tri0,
                     I.tri.begin() + I.piece[k].tri0 + I.piece[k].ntri);
    }
    const int lo[2] = { c0, d0 }, n[2] = { cn, dn };
    for (int q = 0; q < 2; q++) {
        const int s = q ? EBS_DESTROYED : EBS_CUT;
        const EbldSet& I = W.set[s];
        EbldSet& O = S.set[s];
        O.piece.assign(I.piece.begin() + lo[q], I.piece.begin() + lo[q] + n[q]);
        O.tri.clear();
        for (size_t i = 0; i < O.piece.size(); i++) {
            EbldPiece& P = O.piece[i];
            const int t0 = P.tri0;
            P.tri0 = (int)O.tri.size();
            O.tri.insert(O.tri.end(), I.tri.begin() + t0, I.tri.begin() + t0 + P.ntri);
            if (s == EBS_DESTROYED && P.parent >= 0) P.parent -= c0;
        }
    }
    S.emit.assign(W.emit.begin() + e0, W.emit.begin() + e0 + en);
    for (size_t e = 0; e < S.emit.size(); e++) {
        if (S.emit[e].piece >= 0) S.emit[e].piece -= c0;
        if (S.emit[e].onPiece >= 0) S.emit[e].onPiece -= c0;
    }
    S.move.clear();
    S.px.assign(W.px.begin() + c0, W.px.begin() + c0 + cn);
    for (size_t i = 0; i < S.px.size(); i++) {
        if (S.px[i].parent >= 0) S.px[i].parent -= c0;
        S.px[i].spin = -1;
    }
    S.liquid.clear();
    for (size_t i = 0; i < W.liquid.size(); i++)
        if (W.liquid[i].piece >= c0 && W.liquid[i].piece < c0 + cn) {
            EbldLiquid L = W.liquid[i];
            L.piece -= c0;
            S.liquid.push_back(L);
        }
    S.liqOf.assign((size_t)cn, -1);
    for (size_t i = 0; i < S.liquid.size(); i++) S.liqOf[S.liquid[i].piece] = (int)i;
    S.wave.clear();
    S.clip.clear();
    S.clipIntact = S.clipCut = -1;
    S.clipPart.assign((size_t)cn, -1);
    S.clipIPart.assign((size_t)cn, -1);
    S.theater = W.theater;
    S.wallStaged = false;
    S.wallMask = k;
    S.texOwner = owner;
    for (int q = 0; q < 16; q++) S.wallSub[q] = -1;
    ebld_derive(S);
}

const char* const EBLD_WALLS[EBLD_NWALL] = { "SBAG", "CYCL", "BRIK", "BARB", "WOOD", "FENC" };

void ebld_wall_models(void)
{
    /* the barbed wire and the wooden fence are read at first sight: the first time a cell
       of theirs is asked for (ebld_wall_step, ebld_wall_draw) */
    if (g_ebldWallPack == g_ebldPackSerial) return;
    for (int k = 0; k < EBLD_NWALL; k++) g_ebldWallModel[k] = -1;
    for (size_t i = 0; i < g_ebld.size(); i++) {
        const EbldModel& M = g_ebld[i];
        const int wk = ebld_wall_kind(M.type.c_str());
        if (wk >= 0 && (M.flags & EBX_WALL) && M.wallMask < 0 && ebld_meshes_ok(M))
            g_ebldWallModel[wk] = (int)i;
    }
    g_ebldWallPack = g_ebldPackSerial;
}

/* THE TYPES WITH A REMASTER that the loader looks for: every structure the engine knows,
   the civilian buildings (V01 to V37: houses, farms, churches, the fields and haystacks in
   their structure form, the oil pump, the desert town), and the five walls. Each name is
   also tried with a theater's suffix (EBLD_THEATERS): a type whose look differs per
   theater has a file per theater, and the mission's own is drawn. */
const char* const EBLD_TYPES[] = {
    "AFLD", "ATWR", "BIO", "EYE", "FACT", "FIX", "GTWR", "GUN", "HAND", "HOSP",
    "HPAD", "HQ", "MISS", "NUK2", "NUKE", "OBLI", "PROC", "PYLE", "SAM", "SILO",
    "TMPL", "WEAP", "ARCO",
    /* Red Alert files live in ra3d/ebld, independent of the C&C names above. */
    "POWR", "APWR", "BARR", "TENT", "DOME", "ATEK", "STEK", "PBOX", "HBOX",
    "KENN", "GAP", "IRON", "PDOX", "MSLO", "FCOM", "SYRD", "SPEN", "TSLA", "FTUR", "AGUN",
    "V01", "V02", "V03", "V04", "V05", "V06", "V07", "V08", "V09", "V10", "V11", "V12",
    "V13", "V14", "V15", "V16", "V17", "V18", "V19", "V20", "V21", "V22", "V23", "V24",
    "V25", "V26", "V27", "V28", "V29", "V30", "V31", "V32", "V33", "V34", "V35", "V36",
    "V37",
    "SBAG", "CYCL", "BRIK", "BARB", "WOOD", "FENC",
    /* RED ALERT'S PROPS (ra3d_props_mod.h), in ra3d/ebld only: the explosive barrels and the
       mines (one-cell buildings), the interior's crate stacks and the ice floes (terrain
       objects), the water crate and the flag location (cell decorations) */
    "BARL", "BRL3", "MINV", "MINP",
    "BOXES01", "BOXES02", "BOXES03", "BOXES04", "BOXES05", "BOXES06", "BOXES07", "BOXES08",
    "BOXES09", "ICE01", "ICE02", "ICE03", "ICE04", "ICE05", "WWCRATE", "FPLS",
    /* the terrain objects (rocks, blossom trees) and the cell decorations ebld_terr.h
       draws (the crashed Orca on rock patch P04, the bonus crates; the field overlays draw
       V13 to V18 above) */
    "ROCK1", "ROCK2", "ROCK3", "ROCK4", "ROCK5", "ROCK6", "ROCK7", "SPLIT2", "SPLIT3",
    "P04", "SCRATE", "WCRATE",
    /* the remastered trees (tools/art/remaster/foliage), each file its theater's look: the
       temperate conifers T01, T02, T05, T06, T07 and T16 (its own spruce; drawn from T01's
       file where the play folder has no T16 file, EBLD_ALIAS); the desert cacti T04 and
       T09; the temperate broadleaf trees and saplings T03, T10 to T15, T17; T08 (its
       temperate look, a young conifer and a seedling; its desert look, an acacia) and the
       desert acacia T18; and the tree clumps TC01 to TC05, each one model composed of the
       approved trees (ebld_terr.h draws it whole at the clump's centre coordinate) */
    "T01", "T02", "T05", "T06", "T07", "T04", "T09",
    "T03", "T10", "T11", "T12", "T13", "T14", "T15", "T17", "T08", "T18", "T16",
    "TC01", "TC02", "TC03", "TC04", "TC05",
    /* Red Alert's ore mine, a terrain object, its theater's look (ra3d_ore_mod.h) */
    "MINE"
};

const char* ebld_alias(const char* t)
{
    if (g_raModule && t) {
        static const char* const decoy[][2] = {
            {"FACF", "FACT"}, {"WEAF", "WEAP"}, {"DOMF", "DOME"},
            {"SYRF", "SYRD"}, {"SPEF", "SPEN"}
        };
        for (size_t i = 0; i < sizeof decoy / sizeof decoy[0]; i++)
            if (!strcmp(t, decoy[i][0])) return decoy[i][1];
        return t;
    }
    for (size_t i = 0; t && i < sizeof EBLD_ALIAS / sizeof EBLD_ALIAS[0]; i++)
        if (!strcmp(t, EBLD_ALIAS[i][0]) && !ebld_type_has_file(t)) return EBLD_ALIAS[i][1];
    return t;
}

const char* const EBLD_THEATERS[3] = { "TEM", "DES", "WIN" };

int ebld_pack_theater(void)
{
    const char* t = g_pack.theater;
    /* RED ALERT'S SCENES (RATEMP, RASNOW, RAINT): its temperate is Tiberian Dawn's, so the
       trees reused from OpenCNC3D (their files are the temperate look, <TYPE>_TEM) stand on
       it. Its snow is the winter look, which no reused tree has: a snow map keeps its 1996
       trees, frosted as the engine paints them, unless OPENCNC3D_RA3DSNOWTREES=temperate
       stands the green temperate models on the snow (the comparison it was decided on).
       The interior has no theater look. Every file without a suffix, the civilian
       buildings and the Red Alert structures among them, is drawn in every theater. */
    if (g_raModule) {
        if (!strcmp(t, "RATEMP")) return 0;
        if (!strcmp(t, "RASNOW")) return ebld_ra_snow_temperate() ? 0 : 2;
        return -1;
    }
    if (!strcmp(t, "TEMPERAT") || !strcmp(t, "TEMPERATE")) return 0;
    if (!strcmp(t, "DESERT") || !strcmp(t, "SAND")) return 1;
    if (!strcmp(t, "WINTER") || !strcmp(t, "SNOW")) return 2;
    return -1;
}

bool ebld_ra_snow_temperate(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("OPENCNC3D_RA3DSNOWTREES");
        on = (e && !strcmp(e, "temperate")) ? 1 : 0;
    }
    return on != 0;
}

/* Whether the play folder has a file of this type for the pack's theater (its own look or
   a plain file): EBLD_ALIAS draws another type's file only where it has none. */
bool ebld_type_has_file(const char* t)
{
    const int th = ebld_pack_theater();
    for (size_t i = 0; t && i < g_ebldFiles.size(); i++)
        if (!strcmp(EBLD_TYPES[g_ebldFiles[i].ti], t)
            && (g_ebldFiles[i].th < 0 || g_ebldFiles[i].th == th))
            return true;
    return false;
}

/* WHICH ARE READ AT FIRST SIGHT rather than with the pack: every mission's pack carries
   every type of the game, civilian buildings of all three theaters included, so reading
   with the pack would read them all. The structures and the three buildable walls are
   read with the pack (a structure going up needs its model before it is first seen: its
   placement is matched against it at the pack load, ebld_place.h); the civilian buildings,
   the barbed wire and the wooden fence, which are never built, are read the first time
   the game asks for their type (ebld_ensure), which is the mission's first tick for every
   one the map places. */
bool ebld_type_lazy(const char* t)
{
    if (g_raModule) return true;
    if (t[0] == 'V' && t[1] >= '0' && t[1] <= '9' && t[2] >= '0' && t[2] <= '9' && !t[3])
        return true;
    /* and the terrain objects and cell decorations (ebld_terr.h): a mission shows a few */
    if (!strncmp(t, "ROCK", 4) || !strncmp(t, "SPLIT", 5)) return true;
    /* and the trees, T01 to T18, and the tree clumps, TC01 to TC05 */
    if (t[0] == 'T' && t[1] >= '0' && t[1] <= '9' && t[2] >= '0' && t[2] <= '9' && !t[3])
        return true;
    if (ebld_packless_type(t)) return true;
    return !strcmp(t, "BARB") || !strcmp(t, "WOOD") || !strcmp(t, "P04")
        || !strcmp(t, "SCRATE") || !strcmp(t, "WCRATE");
}

/* A TREE STAGE'S FILE: <file>_<BURN|SNAG>.ebld beside the tree's file, unless the folder's
   shared-stages.txt says otherwise. Several winter burnt trees are the same model as their
   temperate look, and a package keeps one copy of such a pair to stay inside its size
   limit; that file lists each winter stage ("<T>_WIN_BURN.ebld <T>_TEM_BURN.ebld" a line)
   whose temperate file is read instead. The list decides, not which files are present: a
   module update writes its own files but does not delete the ones an earlier version
   installed, so a stale winter copy can still be on disk. A folder without the list
   (every Tiberian Dawn folder) reads each stage's own file, as before. */
std::string ebld_stage_path(const std::string& file, const char* stage)
{
    if (file.size() < 5) return std::string();
    const std::string own = file.substr(0, file.size() - 5) + "_" + stage + ".ebld";
    const size_t slash = own.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : own.substr(0, slash + 1);
    const std::string name = own.substr(dir.size());
    static std::map<std::string, std::map<std::string, std::string> > lists;
    auto it = lists.find(dir);
    if (it == lists.end()) {
        std::map<std::string, std::string> pairs;
        if (FILE* f = fopen((dir + "shared-stages.txt").c_str(), "rb")) {
            char a[128], b[128];
            while (fscanf(f, "%127s %127s", a, b) == 2) pairs[a] = b;
            fclose(f);
        }
        it = lists.emplace(dir, pairs).first;
    }
    const auto shared = it->second.find(name);
    return shared == it->second.end() ? own : dir + shared->second;
}

bool ebld_read_file(const EbldFile& F, size_t maxSourceBytes,
                           bool boundedStages)
{
    EbldModel m;
    const char* path = F.path.c_str();
    if (!ebld_read_one(path, m, maxSourceBytes, boundedStages))
        return false;
    const char* want = EBLD_TYPES[F.ti];
    if (m.type != want) {
        fprintf(stderr, "ebld: %s says it is %s -- refused\n", path, m.type.c_str());
        return false;
    }
    m.theater = F.th;
    /* a wall file for a building's name, or the reverse, would be drawn by the wrong
       path: the wall flag and the name have to agree */
    if (((m.flags & EBX_WALL) != 0) != (ebld_wall_kind(want) >= 0)) {
        fprintf(stderr, "ebld: %s is %s a wall -- refused\n", path,
                (m.flags & EBX_WALL) ? "" : "not");
        return false;
    }
    /* WHETHER IT WEARS ITS OWNER'S COLOUR: a file without house paint (version 1, or
       baked from an export without masks, every civilian building's) draws the GDI look
       for every house. */
    {
        int painted = 0;
        for (size_t t = 0; t < m.tex.size(); t++)
            if (m.tex[t].house & 1) painted++;
        if (painted)
            fprintf(stderr, "ebld: %s: house paint on %d of %d textures\n",
                    m.type.c_str(), painted, (int)m.tex.size());
        else
            fprintf(stderr, "ebld: %s: no house paint, every house wears the GDI look\n",
                    m.type.c_str());
    }
    /* its specular maps, beside it (walls carry none) */
    if (!(m.flags & EBX_WALL)) {
        ebld_spec_read(path, m);
        if (m.hasSpec) {
            int k = 0;
            for (size_t t = 0; t < m.spec.size(); t++) if (m.spec[t].from >= 0) k++;
            fprintf(stderr, "ebld: %s carries %d specular map%s\n", m.type.c_str(), k, k == 1 ? "" : "s");
        }
    }
    g_ebld.push_back(m);
    const int w = (int)g_ebld.size() - 1;
    /* A STAGED WALL'S SIXTEEN MASKS become models of their own, right after it */
    if (g_ebld[w].wallStaged) {
        for (int k = 0; k < 16; k++) {
            EbldModel S;
            ebld_wall_split(g_ebld[w], w, k, S);
            g_ebld.push_back(S);
            g_ebld[w].wallSub[k] = (int)g_ebld.size() - 1;
        }
        fprintf(stderr, "ebld: %s: its damaged and destroyed stages for all sixteen "
                        "connection masks\n", g_ebld[w].type.c_str());
    }
    /* A TREE'S BURNING STAGE AND ITS SNAG, files of their own beside its file
       (<file>_BURN.ebld, <file>_SNAG.ebld), read with it and kept right after it. Each
       names the tree's own type in its header and must be intact-only; in memory its type
       takes a suffix (~BURN, ~SNAG) so that no lookup by type ever answers it. */
    if (want[0] == 'T' && want[1] >= '0' && want[1] <= '9' && F.path.size() > 5) {
        static const char* const SUF[3] = { "", "BURN", "SNAG" };
        for (int k = 1; k <= 2; k++) {
            const std::string sp = ebld_stage_path(F.path, SUF[k]);
            FILE* f = fopen(sp.c_str(), "rb");
            if (!f) continue;
            fclose(f);
            EbldModel S;
            if (!ebld_read_one(sp.c_str(), S, maxSourceBytes)) {
                if (maxSourceBytes) return false;
                continue;
            }
            if (S.type != want || S.nset != 1 || (S.flags & EBX_WALL)) {
                fprintf(stderr, "ebld: %s is not an intact-only stage of %s -- refused\n",
                        sp.c_str(), want);
                if (maxSourceBytes) return false;
                continue;
            }
            S.type = std::string(want) + "~" + SUF[k];
            S.theater = F.th;
            S.stageOf = w;
            S.stageKind = k;
            g_ebld.push_back(S);
            g_ebld[w].stageModel[k] = (int)g_ebld.size() - 1;
            fprintf(stderr, "ebld: %s: its %s stage read (%d triangles, %d emitters)\n",
                    want, k == 1 ? "burning" : "snag",
                    (int)g_ebld.back().set[EBS_INTACT].tri.size(),
                    (int)g_ebld.back().emit.size());
        }
    }
    return true;
}

/* Once per process: which files there are, scanned by name over EBLD_TYPES, each plain
   and with every theater's suffix, so installing a new type is dropping its file in (and
   naming it there). Nothing is read yet. */
void ebld_load(const char* dir)
{
    if (g_ebldLoaded) return;
    g_ebldLoaded = true;
    for (size_t i = 0; i < sizeof EBLD_TYPES / sizeof EBLD_TYPES[0]; i++)
        for (int th = -1; th < 3; th++) {
            char path[512];
            if (th < 0)
                snprintf(path, sizeof path, "%s%s/%s.ebld", dir && *dir ? dir : "",
                         g_raModule ? "ra3d/ebld" : "ebld", EBLD_TYPES[i]);
            else
                snprintf(path, sizeof path, "%s%s/%s_%s.ebld", dir && *dir ? dir : "",
                         g_raModule ? "ra3d/ebld" : "ebld", EBLD_TYPES[i], EBLD_THEATERS[th]);
            FILE* f = fopen(path, "rb");
            if (!f) continue;
            fclose(f);
            EbldFile F;
            F.path = path; F.ti = (int)i; F.th = th; F.tried = false;
            F.lazy = ebld_type_lazy(EBLD_TYPES[i]);
            g_ebldFiles.push_back(F);
        }
    fprintf(stderr, "ebld: %d remastered building and wall files found; each is read the "
                    "first time a mission's pack carries its type\n", (int)g_ebldFiles.size());
}

/* Before an attach: read every file whose type the pack just loaded carries (in its own
   theater, for a theater's look) and that has not been read. */
void ebld_load_needed(void)
{
    const int th = ebld_pack_theater();
    std::string names;
    int n = 0;
    for (size_t i = 0; i < g_ebldFiles.size(); i++) {
        EbldFile& F = g_ebldFiles[i];
        if (F.tried || F.lazy) continue;
        if (F.th >= 0 && F.th != th) continue;
        if (!g_raModule && g_pack.type.find(EBLD_TYPES[F.ti]) == g_pack.type.end()) continue;
        F.tried = true;
        if (!ebld_read_file(F)) continue;
        names += (names.empty() ? "" : " ") + std::string(EBLD_TYPES[F.ti])
               + (F.th >= 0 ? std::string("_") + EBLD_THEATERS[F.th] : std::string());
        n++;
    }
    if (n)
        fprintf(stderr, "ebld: %d remastered building%s read for %s: %s\n", n,
                n == 1 ? "" : "s", g_pack.scen, names.c_str());
}

int ebld_mesh_end(PackMesh& pm)
{
    /* Generated meshes need the same exact pass census as pack_load. Their
       default all-modes mask otherwise defeats draw_mesh's empty-pass exit. */
    if(mesh_perf_switch("OPENCNC3D_GENERATED_MODE_MASK")) {
        pm.modeMask=0;
        for(const auto& tri:pm.tris)if(tri.mode<32)pm.modeMask|=1u<<tri.mode;
    }

    PackPart part;
    part.tri0 = 0;
    part.ntris = (int)pm.tris.size();
    part.role = ROLE_STATIC;
    part.px = part.py = part.pz = 0.0f;
    pm.parts.assign(1, part);
    if(mesh_perf_switch("OPENCNC3D_EBLD_MESH_MOVE"))g_pack.mesh.push_back(std::move(pm));
    else g_pack.mesh.push_back(pm);
    return (int)g_pack.mesh.size() - 1;
}

void ebld_push_tri(PackMesh& pm, const EbldModel& M, const EbldTri& t, int which,
                          const unsigned char* alpha)
{
    int tex = t.tex;
    if (which == EBT_DMG)  tex = t.texDmg;
    if (which == EBT_GLOW) tex = t.texGlow;
    if (which == EBT_OVER) tex = t.texOver;
    PackTri pt;
    pt.tex = tex < 0 ? -1 : M.tex0 + tex;
    pt.mode = (which == EBT_GLOW) ? (unsigned char)MODE_OPAQUE
            : (which == EBT_OVER) ? (unsigned char)MODE_CUTOUT : t.mode;
    pt.wrap = t.wrap;
    for (int k = 0; k < 3; k++) {
        const EbldVert& s = t.v[k];
        PackVert& d = pt.v[k];
        d.x = s.x; d.y = s.y; d.z = s.z;
        const bool dmgUV = (which != EBT_TEX);
        d.u = dmgUV ? s.ud : s.u;
        d.v = dmgUV ? s.vd : s.v;
        if (which == EBT_GLOW) {
            d.r = d.g = d.b = d.a = 255;      /* white: the baked shade would darken it */
        } else {
            d.r = s.r; d.g = s.g; d.b = s.b;
            d.a = alpha ? alpha[k] : s.a;
        }
        /* its smooth normal, for the normal target (draw_mesh's g_meshNrmOut) */
        pm.nrm.push_back(s.nx); pm.nrm.push_back(s.ny); pm.nrm.push_back(s.nz);
    }
    pm.tfl.push_back((t.tflags & EBT_EMIT) ? 1 : 0);
    pm.tris.push_back(pt);
}

/* THE ZONE A VERTEX BELONGS TO, as a weight: 1 on the zone's own bearing, falling to 0
   a whole zone away, so neighbouring zones blend. Bearings are 0 east, counting
   counter-clockwise seen from above (2 north, 4 west, 6 south), about the footprint
   centre, which is the pack origin. */
unsigned char ebld_zone_alpha_angle(float ang, int zone)
{
    float d = ang - 45.0f * (float)zone;
    while (d > 180.0f)  d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    float w = 1.0f - fabsf(d) / 45.0f;
    if (w < 0.0f) w = 0.0f;
    return (unsigned char)(255.0f * w + 0.5f);
}

/* The eight overlays use the same source vertex bearing. Keep its original
   float calculation once per eligible corner for this build only. */
std::vector<float> ebld_overlay_angles(const EbldSet& S)
{
    std::vector<float> angles(S.tri.size()*3,0.0f);
    for(size_t t=0;t<S.tri.size();t++) {
        const EbldTri& T=S.tri[t];
        if(T.kind!=0 || T.texOver<0 || T.mode==MODE_XLU)continue;
        for(int q=0;q<3;q++)
            angles[t*3+q]=atan2f(-T.v[q].z,T.v[q].x)*(180.0f/EBLD_PI);
    }
    return angles;
}

/* ONE SET INTO ONE PACK MESH, as `which` draws it (the plain look, the damaged look, the
   glow, or zone `zone`'s overlay), in the two blocks the draw expects: every piece's
   surfaces in piece order, then every piece's broken faces in piece order, each run
   recorded in rng (EBR ints per piece). A triangle the look does not use is left out.
   WITHIN A PIECE'S SURFACES the flipbook triangles go last (a glowing pool or a signal
   lamp on a piece that is otherwise plain), so the plain part is one run and the part
   that needs its frame chosen is another: [A, FA) and [FA, B). A piece that is all one
   or the other keeps its triangles in the file's order. */
/* One original piece/block, with identical triangle order, arithmetic and ranges.
   The wrapper retains the existing all-at-once API; preparation can yield at a piece. */
void ebld_fill_mesh_piece(PackMesh& pm, const EbldModel& M, const EbldSet& S,
                                 int which, int zone, std::vector<int>& rng,
                                 std::vector<std::pair<int, int> >* waved,
                                 const std::vector<float>* overlayAngles, int block, size_t k)
{
    const int wq = (&S == &M.set[EBS_INTACT]) ? 0 : (&S == &M.set[EBS_CUT]) ? 1 : -1;
    const bool wv = waved && wq >= 0 && !M.waveT[wq].empty();
    const EbldPiece& P = S.piece[k];
    const int a = (int)pm.tris.size();
    int first = -1, fa = -1;
    for (int sub = 0; sub < (block ? 1 : 2); sub++) {
        if (sub == 1) fa = (int)pm.tris.size();
        for (int t = P.tri0; t < P.tri0 + P.ntri; t++) {
            const EbldTri& T = S.tri[t];
            if ((T.kind != 0) != (block != 0)) continue;
            const int look = (which == EBT_TEX) ? T.tex : (which == EBT_DMG) ? T.texDmg
                           : (which == EBT_GLOW) ? T.texGlow : T.texOver;
            if (block == 0 && ebld_flipbook(M, look) != (sub == 1)) continue;
            unsigned char al[3] = { 255, 255, 255 };
            if (which == EBT_GLOW && T.texGlow < 0) continue;
            if (which == EBT_OVER) {
                /* glass keeps its transparency: the overlay is a redraw of the surface
                   in the cutout pass, and a pane is drawn translucent in its own */
                if (T.kind != 0 || T.texOver < 0 || T.mode == MODE_XLU) continue;
                for (int q = 0; q < 3; q++)
                    al[q] = overlayAngles && overlayAngles->size()==S.tri.size()*3
                          ? ebld_zone_alpha_angle((*overlayAngles)[(size_t)t*3+q],zone)
                          : ebld_zone_alpha(T.v[q].x, T.v[q].z, zone);
                if (!al[0] && !al[1] && !al[2]) continue;
            }
            if (first < 0) first = look;
            if (wv && M.waveOf[wq][t] >= 0)
                waved->push_back(std::make_pair((int)pm.tris.size(), M.waveOf[wq][t]));
            ebld_push_tri(pm, M, T, which, which == EBT_OVER ? al : NULL);
            /* a tree's wind weights ride along, triangle for triangle */
            if (!M.sway.empty() && &S == &M.set[EBS_INTACT] && which == EBT_TEX)
            {
                pm.sway.insert(pm.sway.end(), &M.sway[(size_t)t * 6],
                               &M.sway[(size_t)t * 6] + 6);
                for (int q = 0; q < 3; q++) {
                    const float ph = (9.0f * T.v[q].x + 4.0f * T.v[q].y
                                      + 6.0f * T.v[q].z) * (1.0f / 1024.0f);
                    pm.swayPh.push_back(sinf(ph));
                    pm.swayPh.push_back(cosf(ph));
                    pm.swayPh.push_back(sinf(1.7f * ph));
                    pm.swayPh.push_back(cosf(1.7f * ph));
                }
            }
        }
    }
    int* r = &rng[k * EBR];
    if (block == 0) {
        r[EBR_A] = a; r[EBR_B] = (int)pm.tris.size(); r[EBR_TEX] = first;
        r[EBR_FA] = fa;
    } else {
        r[EBR_RA] = a; r[EBR_RB] = (int)pm.tris.size();
        if (r[EBR_TEX] < 0) r[EBR_TEX] = first;
    }
}

void ebld_fill_mesh(PackMesh& pm, const EbldModel& M, const EbldSet& S, int which,
                           int zone, std::vector<int>& rng,
                           std::vector<std::pair<int, int> >* waved,
                           const std::vector<float>* overlayAngles)
{
    rng.assign(S.piece.size() * EBR, -1);
    if (waved) waved->clear();
    for (int block = 0; block < 2; block++)
        for (size_t k = 0; k < S.piece.size(); k++)
            ebld_fill_mesh_piece(pm, M, S, which, zone, rng, waved, overlayAngles, block, k);
}

/* THE CUT AND THE WRECK AS PACK MESHES, made the first time a building of the type is
   hit (from the tick edge, ebld_step), not at the pack load: they are ten meshes of up to
   sixteen thousand triangles, a hundred megabytes over the whole set, and in a mission
   most buildings are never touched. cut, cutdmg, glowc, over0..7: the CUT set five ways;
   wreck and glowx: the DESTROYED set, where there is one. An intact-only model has none
   of these, and a model without a DESTROYED set none of the wreck's: their mesh slots
   stay -1. */
/* One original cut/wreck mesh at a time. Demand uses the same function until ready;
   loading/construction preparation can stop between kinds without exposing half-built
   geometry to a draw. Pack attachment resets every index and the progress together. */
bool ebld_build_cut_step(EbldModel& M)
{
    if (M.cutBuilt || !M.attached || M.nset < 2) return false;
    const int total = 11 + (M.nset == EBS_N ? 2 : 0);
    if (M.cutNext < 0 || M.cutNext >= total) M.cutNext = 0;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (M.cutNext == 0 && M.cutBlock == 0 && M.cutPiece == 0) {
        M.cutPrepareMs = 0.0;
        if (mesh_perf_switch("OPENCNC3D_EBLD_CUT_ANGLES"))
            M.cutAngles = ebld_overlay_angles(M.set[EBS_CUT]);
    }
    const int kind = M.cutNext;
    const char* ty = M.type.c_str();
    const int mk = kind < 11 ? ((kind < 3) ? EBM_CUT + kind : EBM_OVER0 + kind - 3)
                            : (kind == 11 ? EBM_WRECK : EBM_GLOWX);
    const int which = kind == 0 || kind == 11 ? EBT_TEX : kind == 1 ? EBT_DMG
                    : kind == 2 || kind == 12 ? EBT_GLOW : EBT_OVER;
    const int zone = kind < 11 ? kind - 3 : -1;
    const EbldSet& S = M.set[kind < 11 ? EBS_CUT : EBS_DESTROYED];
    if (M.cutBlock == 0 && M.cutPiece == 0) {
        char what[12];
        if (kind == 0) snprintf(what, sizeof what, "cut");
        else if (kind == 1) snprintf(what, sizeof what, "cutdmg");
        else if (kind == 2) snprintf(what, sizeof what, "glowc");
        else if (kind == 11) snprintf(what, sizeof what, "wreck");
        else if (kind == 12) snprintf(what, sizeof what, "glowx");
        else snprintf(what, sizeof what, "over%d", zone);
        ebld_mesh_begin(M.cutTemp, ty, what);
        M.rng[mk].assign(S.piece.size() * EBR, -1);
        M.waveMesh[mk].clear();
    }
    size_t triangles = 0;
    do {
        if (M.cutPiece >= S.piece.size()) {
            M.cutPiece = 0; M.cutBlock++;
            if (M.cutBlock == 2) break;
        }
        if (S.piece.empty()) { M.cutBlock = 2; break; }
        const size_t piece = M.cutPiece++;
        ebld_fill_mesh_piece(M.cutTemp, M, S, which, zone, M.rng[mk],
                             kind < 11 ? &M.waveMesh[mk] : NULL,
                             M.cutAngles.empty() ? NULL : &M.cutAngles, M.cutBlock, piece);
        triangles += (size_t)S.piece[piece].ntri;
    } while (triangles < 512);
    if (M.cutBlock == 2) {
        M.mesh[mk] = ebld_mesh_end(M.cutTemp);
        M.cutTemp = PackMesh();
        if (mk == EBM_CUT || mk == EBM_CUTDMG) bservice_mesh(M, M.mesh[mk]);
        M.cutBlock = 0; M.cutPiece = 0; M.cutNext++;
    }
    const Uint64 elapsed = SDL_GetPerformanceCounter() - t0;
    M.cutPrepareMs += (double)elapsed * 1000.0 / (double)SDL_GetPerformanceFrequency();
    if (perf_trace_frame_active())
        g_destructTrace[19] += elapsed * 1000000u / SDL_GetPerformanceFrequency();
    if (M.cutNext == total) {
        M.cutBuilt = true;
        std::vector<float>().swap(M.cutAngles);
        if (perf_trace_frame_active()) g_destructTrace[16]++;
        long tris = 0;
        for (int mk = EBM_CUT; mk <= EBM_GLOWX; mk++)
            if (M.mesh[mk] >= 0) tris += (long)g_pack.mesh[M.mesh[mk]].tris.size();
        fprintf(stderr, "ebld: %s cut meshes built, %d meshes, %ld triangles, %.1f ms\n",
                ty, total, tris, M.cutPrepareMs);
    }
    return true;
}

void ebld_build_cut(EbldModel& M)
{
    if (M.cutBuilt || !M.attached || M.nset < 2) return;
    const Uint64 start = SDL_GetPerformanceCounter();
    while (ebld_build_cut_step(M)) {}
    g_ebldPrepareMetrics.demandCuts++;
    g_ebldPrepareMetrics.demandCutUs += (SDL_GetPerformanceCounter() - start)
                                       * 1000000u / SDL_GetPerformanceFrequency();
}

void ebld_gauge_prepare(EbldModel& M, PackMesh& pm)
{
    M.gaugePiece = -1; M.gaugeN = 0;
    if (g_raModule || M.type != "PROC" || !pm.sway.empty() || !M.waveMesh[EBM_INTACT].empty())
        return;
    const std::vector<int>& rg = M.rng[EBM_INTACT];
    const EbldSet& S = M.set[EBS_INTACT];
    if (pm.tfl.size() != pm.tris.size() || pm.nrm.size() != pm.tris.size() * 9) return;
    for (size_t k = 0; k < S.piece.size() && (k + 1) * EBR <= rg.size(); k++) {
        if (k < M.moveOf.size() && M.moveOf[k] >= 0) continue;
        if (S.piece[k].flags & (EBF_WATER | EBF_WATERFALL)) continue;
        const int a = rg[k * EBR + EBR_A];
        const int e = rg[k * EBR + EBR_FA] >= 0 ? rg[k * EBR + EBR_FA] : rg[k * EBR + EBR_B];
        if (a < 0 || e <= a || e > (int)pm.tris.size()) continue;
        /* the self-lit triangles of the plain run, by their centre's height */
        std::vector<std::pair<float, int> > lit;
        for (int t = a; t < e; t++) {
            if (!(pm.tfl[t] & 1)) continue;
            const PackTri& T = pm.tris[t];
            lit.push_back(std::make_pair((T.v[0].y + T.v[1].y + T.v[2].y) / 3.0f, t));
        }
        if (lit.size() < 8) continue;
        std::sort(lit.begin(), lit.end());
        /* A new block wherever the heights part by more than a sixteenth of a cell (64
           pack units): a block's own faces span far less, the tower's gaps far more. */
        std::vector<int> blockOf(lit.size(), 0);
        int nb = 1;
        for (size_t i = 1; i < lit.size(); i++) {
            if (lit[i].first - lit[i - 1].first > 64.0f) nb++;
            blockOf[i] = nb - 1;
        }
        if (nb < 3 || nb > 8) {
            fprintf(stderr, "ebld: %s gauge not found in piece %d: %d self-lit triangles in %d "
                    "height groups\n", M.type.c_str(), (int)k, (int)lit.size(), nb);
            continue;
        }
        /* the run rebuilt: everything else in its own order, then block 0, 1, ... */
        std::vector<char> isLit((size_t)(e - a), 0);
        for (size_t i = 0; i < lit.size(); i++) isLit[(size_t)(lit[i].second - a)] = 1;
        std::vector<int> order;
        order.reserve((size_t)(e - a));
        for (int t = a; t < e; t++) if (!isLit[(size_t)(t - a)]) order.push_back(t);
        const int g0 = a + (int)order.size();
        int at[9];
        for (int b = 0; b < nb; b++) {
            at[b] = a + (int)order.size();
            for (size_t i = 0; i < lit.size(); i++)
                if (blockOf[i] == b) order.push_back(lit[i].second);
        }
        at[nb] = e;
        std::vector<PackTri> tris(order.size());
        std::vector<float> nrm(order.size() * 9);
        std::vector<unsigned char> tfl(order.size());
        for (size_t i = 0; i < order.size(); i++) {
            tris[i] = pm.tris[(size_t)order[i]];
            memcpy(&nrm[i * 9], &pm.nrm[(size_t)order[i] * 9], 9 * sizeof(float));
            tfl[i] = pm.tfl[(size_t)order[i]];
        }
        for (size_t i = 0; i < order.size(); i++) {
            pm.tris[(size_t)a + i] = tris[i];
            memcpy(&pm.nrm[((size_t)a + i) * 9], &nrm[i * 9], 9 * sizeof(float));
            pm.tfl[(size_t)a + i] = tfl[i];
        }
        M.gaugePiece = (int)k; M.gaugeN = nb;
        for (int b = 0; b <= nb; b++) M.gaugeAt[b] = at[b];
        fprintf(stderr, "ebld: %s gauge: piece %d, %d blocks, %d triangles from %d (y %.0f..%.0f)\n",
                M.type.c_str(), (int)k, nb, e - g0, g0, lit.front().first, lit.back().first);
        return;
    }
}

/* HOW MANY OF THE GAUGE'S n BLOCKS ARE LIT, bottom up, from the refinery's own animation
   stage: none while it idles, docks, flashes or lets the harvester go, and while siphoning
   (stages 19 to 23, folded by 30 as the cartridge's arm folds them) a share that grows
   from one block to all of them, as the 1995 column grows from one band to five. -1: the
   engine has not said (a brain without the stage export), and the model's own look, every
   block lit, stands. */
int ebld_gauge_lit(const SimObject& o, int n)
{
    int s = o.dostage;
    if (s < 0 || n <= 0) return -1;
    if (s >= 60) return -1;
    if (s >= 30) s -= 30;
    if (s < 19 || s >= 24) return 0;
    const int k = ((s - 18) * n * 2 + 5) / 10;          /* (s - 18) / 5 of n, rounded */
    return k < 1 ? 1 : (k > n ? n : k);
}

/* After every load of the mission pack, beside n64fix_attach and in the same place:
   append each model's textures and meshes, if the pack has the cartridge type it stands
   in for. pack_free deletes them with the rest of the pack, because they ARE pack
   textures and meshes. */
/* ONE MODEL ONTO THE PACK NOW LOADED: its texture slots, its intact mesh and its scorch.
   False: not attached (the pack has no such type, another theater's look, or a wall
   mask whose wall is not attached), or it is a wall mask. */
bool ebld_attach_one(size_t mI, int pth, const std::set<std::string>& ownLook)
{
    g_ebldResolveGen++;
    EbldModel& M = g_ebld[mI];
    M.attached = false;
    bservice_bind(M,M.service);
    for (int i = 0; i < EBM_N; i++) {
        M.mesh[i] = -1; M.rng[i].clear();
        M.waveMesh[i].clear(); M.wavePosed[i] = -1.0e30f;
    }
    /* (a tree's stage is attached with its tree, after it, and borrows its pack type) */
    const bool stage = M.stageOf >= 0 && M.stageOf < (int)g_ebld.size();
    std::map<std::string, PackType>::const_iterator it =
        g_pack.type.find(stage ? g_ebld[M.stageOf].type : M.type);
    const bool packless = ebld_packless_type(stage ? g_ebld[M.stageOf].type.c_str()
                                                   : M.type.c_str());
    if (!g_raModule && !packless && it == g_pack.type.end()) return false;
    if (stage) {
        if (!g_ebld[M.stageOf].attached) return false;
    } else if (M.theater >= 0 ? M.theater != pth : ownLook.count(M.type) != 0) {
        return false;
    }
    int cmi = (g_raModule || it == g_pack.type.end()) ? -1 : it->second.mesh;
    M.resident = M.residentAll = false;
    if (M.texOwner >= 0) {
        /* A WALL MASK'S MODEL draws with its wall's textures, attached just before it */
        const EbldModel& O = g_ebld[M.texOwner];
        if (!O.attached) return false;
        M.tex0 = O.tex0;
        cmi = -1;
    } else {
        /* THE TEXTURES ARE PLACEHOLDERS until the model is first drawn (ebld_resident):
           the slots are reserved now so every mesh can name them, and they are filled
           from the file then. */
        M.tex0 = (int)g_pack.tex.size();
        for (size_t t = 0; t < M.tex.size(); t++) {
            PackTex pt;
            pt.w = pt.uw = M.tex[t].w;
            pt.h = pt.uh = M.tex[t].h;
            pt.gl = pt.gl_gdi = 0;
            for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
            g_pack.tex.push_back(pt);
        }
    }
    const char* ty = M.type.c_str();
    /* intact: the INTACT set, then the cartridge's own ground-shadow plate. The
       INTACT set has no broken faces, so its second block is empty and the plate
       follows the surfaces directly. */
    {
        PackMesh pm;
        ebld_mesh_begin(pm, ty, "intact");
        ebld_fill_mesh(pm, M, M.set[EBS_INTACT], EBT_TEX, -1, M.rng[EBM_INTACT],
                       &M.waveMesh[EBM_INTACT]);
        ebld_gauge_prepare(M, pm);
        M.shadow0 = (int)pm.tris.size();
        /* BORROWED, as the fixed cartridge buildings borrow it, so a Classic-style
           shadow plate still exists under the building while the Enhanced sun
           shadow is switched off. */
        if (cmi >= 0 && cmi < (int)g_pack.mesh.size()) {
            const PackMesh& cart = g_pack.mesh[cmi];
            for (size_t t = 0; t < cart.tris.size(); t++)
                if (cart.tris[t].mode == MODE_SHADOW) {
                    pm.tris.push_back(cart.tris[t]);
                    for (int q = 0; q < 3; q++) {
                        pm.nrm.push_back(0.0f); pm.nrm.push_back(1.0f); pm.nrm.push_back(0.0f);
                    }
                    pm.tfl.push_back(0);
                }
        }
        M.shadow1 = (int)pm.tris.size();
        M.mesh[EBM_INTACT] = ebld_mesh_end(pm);
        bservice_mesh(M,M.mesh[EBM_INTACT]);
    }
    M.cutBuilt = false; M.cutNext = 0; M.cutPrepareMs = 0.0;
    M.cutTemp = PackMesh(); M.cutBlock = 0; M.cutPiece = 0;
    std::vector<float>().swap(M.cutAngles);
    /* THE SCORCH, a flat square on the ground centred on the footprint. It is a GRID
       rather than two triangles because it is drawn with the ground sampled per
       vertex, and two triangles spanning three cells would cut through any rise in
       between; eight by eight lets it lie on the terrain. North (-z) is the top row
       of its image, v down, as a pack texture. An intact-only model's is the same grid
       at its size per footprint cell, stretched to the building's footprint where it
       is drawn. A wall has none. */
    if (M.param[EBP_SCORCH_TEX] >= 0.0f) {
        PackMesh pm;
        ebld_mesh_begin(pm, ty, "scorch");
        const float S = M.param[EBP_SCORCH_SIZE] / MODEL_SCALE;
        const int st = (int)M.param[EBP_SCORCH_TEX];
        const int N = 8;
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) {
                float x[4], z[4], u[4], v[4];
                const int ci[4] = { i, i + 1, i + 1, i }, cj[4] = { j, j, j + 1, j + 1 };
                for (int c = 0; c < 4; c++) {
                    u[c] = (float)ci[c] / (float)N;
                    v[c] = (float)cj[c] / (float)N;
                    x[c] = (u[c] - 0.5f) * S;
                    z[c] = (v[c] - 0.5f) * S;
                }
                static const int TRI[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
                for (int h = 0; h < 2; h++) {
                    PackTri pt;
                    pt.tex = M.tex0 + st;
                    pt.mode = MODE_XLU;
                    pt.wrap = 0;
                    for (int k = 0; k < 3; k++) {
                        const int c = TRI[h][k];
                        PackVert& d = pt.v[k];
                        d.x = x[c]; d.y = 0.0f; d.z = z[c];
                        d.u = u[c]; d.v = v[c];
                        d.r = d.g = d.b = d.a = 255;
                    }
                    pm.tris.push_back(pt);
                    for (int q = 0; q < 3; q++) {
                        pm.nrm.push_back(0.0f); pm.nrm.push_back(1.0f); pm.nrm.push_back(0.0f);
                    }
                    pm.tfl.push_back(0);
                }
            }
        M.mesh[EBM_SCORCH] = ebld_mesh_end(pm);
    }
    M.attached = true;
    /* (counted with the buildings: neither a wall's mask nor a tree's stage) */
    return M.wallMask < 0 && M.stageOf < 0;
}

void ebld_attach(void)
{
    ebld_async_drop();   /* (a texture of the last pack's, still with the worker) */
    g_ebldPrepareGeneration++;
    g_ebldPrepareMetrics = EbldPrepareMetrics();
    /* a new pack: whatever liveries were built were built for the last one, and none of
       its textures are on the card yet */
    g_liveryLive = false;
    /* (and its buildings keep their decodes until memory runs short, ebld_decodes_let_go) */
    g_ebldLetGo = ebld_decodes_let_go_switch() && ebld_decodes_may_let_go();
    g_ebldResidentBytes = 0;
    ebld_share_reset();
    ebld_load_needed();
    if (g_ebld.empty()) return;
    int attached = 0;
    /* A THEATER'S OWN LOOK of a type, where one was read for this pack's theater, stands in
       for the type; the plain file stays detached */
    const int pth = ebld_pack_theater();
    std::set<std::string> ownLook;
    for (size_t mI = 0; mI < g_ebld.size(); mI++)
        if (g_ebld[mI].theater >= 0 && g_ebld[mI].theater == pth) ownLook.insert(g_ebld[mI].type);
    for (size_t mI = 0; mI < g_ebld.size(); mI++)
        if (ebld_attach_one(mI, pth, ownLook)) attached++;
    g_ebldPackSerial++;
    int top = 0;
    for (size_t i = 0; i < g_ebld.size(); i++)
        if (g_ebld[i].wallMask < 0 && g_ebld[i].stageOf < 0) top++;
    fprintf(stderr, "ebld: %d of %d remastered buildings and walls attached to %s\n",
            attached, top, g_pack.scen);
}

bool g_ebldShareOn = true;
long g_ebldShareHits = 0;
int64_t g_ebldShareSaved = 0;

uint64_t ebld_share_key(const std::vector<unsigned char>& c, const EbldTex& T, bool mips)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < c.size(); i++) { h ^= c[i]; h *= 1099511628211ull; }
    const uint64_t meta[5] = { (uint64_t)c.size(), (uint64_t)T.w, (uint64_t)T.h,
                               (uint64_t)T.role, (uint64_t)((T.cover ? 1 : 0) | (T.bled ? 2 : 0)
                                                            | (mips ? 4 : 0)) };
    for (int i = 0; i < 5; i++) h ^= meta[i] + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}

GLuint ebld_upload_mips(const std::vector<unsigned char>& px, int w, int h, bool bled)
{
    std::vector<unsigned char> prepared;
    const unsigned char* pixels = px.data();
    if (!bled || !mesh_perf_switch("OPENCNC3D_EBLD_UPLOAD_REUSE")) {
        prepared = px;
        if (!bled) fx_bleed_rgba(prepared.data(), w, h, 4);
        pixels = prepared.data();
    }
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl_upload_mips(pixels, w, h);
    return id;
}

/* THE SAME FOR A CUT-OUT SHEET THAT MUST NOT GO BALD (EbldTex::cover, the trees' spray
   cards): every level box-filtered from the one above, then its alpha scaled until the
   share of texels that pass the cut (one half, the cutout pass's test) is level 0's, as
   the export's own chain was made (tools/art/remaster/foliage, the Tree recipe's mip
   chain; game/bake_tree3d.py's mip_chain). A plain box-filtered chain averages a spray's
   needles into a half-transparent haze that fails the test, so the crown thins to its
   limbs as it recedes. Fixed function: the levels are uploaded one by one. */
GLuint ebld_upload_cover(std::vector<unsigned char> px, int w, int h, bool bled)
{
    if (!bled) fx_bleed_rgba(&px[0], w, h, 4);
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_FALSE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    long pass0 = 0;
    for (size_t i = 3; i < px.size(); i += 4) if (px[i] > 127) pass0++;
    const double target = (double)pass0 / (double)((size_t)w * h);
    std::vector<unsigned char> cur(px);
    std::vector<float> a;
    int cw = w, ch = h;
    for (int lev = 1; cw > 1 || ch > 1; lev++) {
        const int nw = cw > 1 ? cw / 2 : 1, nh = ch > 1 ? ch / 2 : 1;
        std::vector<unsigned char> nx((size_t)nw * nh * 4);
        a.assign((size_t)nw * nh, 0.0f);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++) {
                float sum[4] = { 0, 0, 0, 0 };
                int n = 0;
                for (int dy = 0; dy < (ch > 1 ? 2 : 1); dy++)
                    for (int dx = 0; dx < (cw > 1 ? 2 : 1); dx++) {
                        const unsigned char* q = &cur[((size_t)(y * (ch > 1 ? 2 : 1) + dy) * cw
                                                       + (size_t)(x * (cw > 1 ? 2 : 1) + dx)) * 4];
                        for (int c = 0; c < 4; c++) sum[c] += q[c];
                        n++;
                    }
                unsigned char* o = &nx[((size_t)y * nw + x) * 4];
                for (int c = 0; c < 3; c++) o[c] = (unsigned char)(sum[c] / n + 0.5f);
                a[(size_t)y * nw + x] = sum[3] / n / 255.0f;
            }
        /* the scale whose share above the cut matches level 0's, by bisection */
        float lo = 0.05f, hi = 20.0f;
        if (target > 0.0)
            for (int it = 0; it < 24; it++) {
                const float mid = 0.5f * (lo + hi);
                long above = 0;
                for (size_t i = 0; i < a.size(); i++) if (a[i] * mid > 0.5f) above++;
                if ((double)above / (double)a.size() > target) hi = mid; else lo = mid;
            }
        const float sc = target > 0.0 ? 0.5f * (lo + hi) : 1.0f;
        for (size_t i = 0; i < a.size(); i++) {
            float v = a[i] * sc * 255.0f;
            if (v > 255.0f) v = 255.0f;
            nx[i * 4 + 3] = (unsigned char)(v + 0.5f);
        }
        glTexImage2D(GL_TEXTURE_2D, lev, GL_RGBA, nw, nh, 0, GL_RGBA, GL_UNSIGNED_BYTE, &nx[0]);
        cur.swap(nx);
        cw = nw; ch = nh;
    }
    return id;
}

/* Inflate directly into the three original pixel arrays. The old temporary `raw`
   duplicated up to 36 MiB for one 2048 house atlas, on top of its compressed copy.
   Output segmentation changes no byte; a one-byte overflow sink proves exact length.
   The input chunk is bounded independently of the texture/file's compressed size. */
/* THE SPECULAR MAPS: <stem>.spec beside a .ebld or .evhc (tools/art/remaster/bake_spec.py),
   "EVSP", version 2, a count, then per record the texture's index, its size, a scale and
   either the index of the texture whose map it takes (flag 1) or a zlib stream of its red
   (how strongly a texel reflects) and green (how tight its highlight is). A record that does
   not match its texture's size, or a file that cannot be read whole, is refused and the
   model draws without one. Read by the remastered buildings and vehicles alike. */
void ebld_spec_read(const char* modelPath, EbldModel& M)
{
    M.hasSpec = false;
    M.spec.assign(M.tex.size(), EbldSpecRec());
    std::string sp(modelPath);
    const size_t dot = sp.rfind('.');
    if (dot == std::string::npos) return;
    sp = sp.substr(0, dot) + ".spec";
    FILE* f = fopen(sp.c_str(), "rb");
    if (!f) return;
    char magic[4];
    unsigned int hdr[2];
    bool ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "EVSP", 4) == 0
              && fread(hdr, 4, 2, f) == 2 && hdr[0] == 2 && hdr[1] <= 64;
    int n = 0;
    for (unsigned int r = 0; ok && r < hdr[1]; r++) {
        unsigned int rec[6];              /* index, w, h, scale, flags, from or csize */
        ok = fread(rec, 4, 6, f) == 6 && rec[0] < M.tex.size()
             && (int)rec[1] == M.tex[rec[0]].w && (int)rec[2] == M.tex[rec[0]].h && rec[3] <= 255;
        if (!ok) break;
        EbldSpecRec& R = M.spec[rec[0]];
        R.scale = (int)rec[3];
        R.sheen = (int)((rec[4] >> 8) & 255u);
        if (rec[4] & 1) {
            ok = rec[5] < M.tex.size() && M.tex[rec[5]].w == (int)rec[1] && M.tex[rec[5]].h == (int)rec[2];
            R.from = (int)rec[5];
        } else {
            R.from = (int)rec[0];
            R.off = ftell(f);
            R.csize = (long)rec[5];
            ok = fseek(f, R.csize, SEEK_CUR) == 0;
        }
        n++;
    }
    if (ok) {
        fseek(f, 0, SEEK_END);
        for (size_t t = 0; t < M.spec.size() && ok; t++)
            if (M.spec[t].from >= 0 && M.spec[M.spec[t].from].csize > 0
                && M.spec[M.spec[t].from].off + M.spec[M.spec[t].from].csize > ftell(f)) ok = false;
    }
    fclose(f);
    if (!ok) {
        fprintf(stderr, "%s: %s could not be read -- %s draws without a specular map\n",
                M.tag.empty() ? "ebld" : M.tag.c_str(), sp.c_str(), M.type.c_str());
        M.spec.assign(M.tex.size(), EbldSpecRec());
        return;
    }
    M.specPath = sp;
    M.hasSpec = n > 0;
}

bool ebld_spec_pixels_rec(const EbldSpecRec& R, const EbldSpecRec& S,
                                 const std::string& specPath, int w, int h,
                                 const std::vector<unsigned char>& rgba,
                                 std::vector<unsigned char>& out)
{
    if (S.csize <= 0) return false;
    const size_t n = (size_t)w * h;
    if (rgba.size() < n * 4) return false;
    std::vector<unsigned char> z((size_t)S.csize), rg(n * 2);
    FILE* f = fopen(specPath.c_str(), "rb");
    if (!f) return false;
    bool ok = fseek(f, S.off, SEEK_SET) == 0 && fread(z.data(), 1, z.size(), f) == z.size();
    fclose(f);
    uLongf got = (uLongf)rg.size();
    if (!ok || uncompress(rg.data(), &got, z.data(), (uLong)z.size()) != Z_OK || got != rg.size())
        return false;
    out.resize(n * 4);
    for (size_t q = 0; q < n; q++) {
        out[q * 4 + 0] = (unsigned char)((rg[q * 2] * R.scale + 127) / 255);
        out[q * 4 + 1] = rg[q * 2 + 1];
        out[q * 4 + 2] = (unsigned char)((S.sheen * R.scale + 127) / 255);
        out[q * 4 + 3] = rgba[q * 4 + 3];
    }
    return true;
}

/* A texture's looks out of its stream: the colour look into rgba (sized by the caller),
   then the faction look into nod and the paint mask into mask, in that order. With
   keepNod false the faction look is still inflated, since the mask follows it in the
   stream, but through a 64 KB buffer and dropped, for a caller that has no use for it
   (ebld_redecode_into); the other two come out the same bytes either way. */
bool ebld_inflate_texture(FILE* file, const EbldTex& T,
                                 std::vector<unsigned char>& rgba,
                                 std::vector<unsigned char>& nod,
                                 std::vector<unsigned char>& mask,
                                 bool keepNod)
{
    const size_t size = (size_t)T.w * T.h * 4;
    if ((T.house & 1) && keepNod) nod.resize(size);
    if (T.house & 2) mask.resize(size / 4);
    const size_t dropped = (T.house & 1) && !keepNod ? size : 0;
    unsigned char input[65536], scratch[65536], overflow = 0;
    z_stream z = {};
    if (inflateInit(&z) != Z_OK) return false;
    /* the three parts in stream order; a dropped part has no place of its own (NULL) */
    unsigned char* partAt[3] = { rgba.data(), dropped ? NULL : nod.data(), mask.data() };
    const size_t partLen[3] = { rgba.size(), dropped ? dropped : nod.size(), mask.size() };
    size_t part = 0, droppedLeft = 0;
    long remaining = T.csize;
    int result = Z_OK;
    bool ok = true;
    for (;;) {
        if (!z.avail_in && remaining > 0) {
            const size_t n = (size_t)remaining > sizeof input ? sizeof input : (size_t)remaining;
            if (fread(input, 1, n, file) != n) { ok = false; break; }
            remaining -= (long)n; z.next_in = input; z.avail_in = (uInt)n;
        }
        if (!z.avail_out) {
            while (!droppedLeft && part < 3 && !partLen[part]) part++;
            if (droppedLeft || (part < 3 && !partAt[part])) {
                if (!droppedLeft) droppedLeft = partLen[part++];
                const size_t n = droppedLeft < sizeof scratch ? droppedLeft : sizeof scratch;
                z.next_out = scratch; z.avail_out = (uInt)n; droppedLeft -= n;
            } else if (part < 3) {
                z.next_out = partAt[part]; z.avail_out = (uInt)partLen[part]; part++;
            } else { z.next_out = &overflow; z.avail_out = 1; }
        }
        const uLong before = z.total_out;
        const uInt inputBefore = z.avail_in;
        result = inflate(&z, Z_NO_FLUSH);
        const size_t want = rgba.size() + nod.size() + mask.size() + dropped;
        if (z.total_out > want) { ok = false; break; }
        if (result == Z_STREAM_END) { ok = z.total_out == want; break; }
        if (result != Z_OK || (z.total_out == before && z.avail_in == inputBefore
                               && (!remaining || z.avail_in))) { ok = false; break; }
    }
    inflateEnd(&z);
    return ok;
}

void ebld_lift_paint(std::vector<unsigned char>& px, float gamma)
{
    if (gamma == 1.0f || px.empty()) return;
    unsigned char lut[256];
    for (int v = 0; v < 256; v++)
        lut[v] = (unsigned char)lroundf(255.0f * powf((float)v / 255.0f, gamma));
    for (size_t q = 0; q + 3 < px.size(); q += 4) {
        px[q] = lut[px[q]]; px[q + 1] = lut[px[q + 1]]; px[q + 2] = lut[px[q + 2]];
    }
}

void livery_copies_let_go(PackTex& pt)
{
    const size_t bytes = pt.gdi.capacity() + pt.mask.capacity()
                       + pt.faction.capacity() * sizeof(LiveryFactionTexel);
    if (!bytes) return;
    std::vector<unsigned char>().swap(pt.gdi);
    std::vector<unsigned char>().swap(pt.mask);
    std::vector<LiveryFactionTexel>().swap(pt.faction);
    pt.redecoded = false;
    memledger_add("painted_let_go", (long long)bytes);
    fprintf(stderr, "livery: a house texture's decodes let go, %.1f MB\n",
            (double)bytes / 1048576.0);
}

void livery_copies_release(PackTex& pt, const bool* want)
{
    if (g_editOn || !mesh_perf_switch("OPENCNC3D_LIVERY_COPIES_RELEASE")) return;
    if (g_raModule) {
        if (!g_ebldLetGo || !pt.redecodable || pt.gdi.empty() || ebld_redecode_check_on()) return;
        if (g_teamColours) {
            if (!g_liveryLive) return;
            bool wanted[LIVERY_COUNT];
            if (!want) { livery_wanted(wanted); want = wanted; }
            for (int c = 0; c < LIVERY_COUNT; c++) {
                const int slot = team_livery_slot(c);
                if (want[c] && slot >= 2 && slot <= 8 && !pt.gl_extra[slot - 2]) return;
            }
        }
    } else if (g_teamColours && !g_liveryOf.empty() && !g_liveryLive) return;
    livery_copies_let_go(pt);
}

/* RED ALERT'S BUILDINGS LET THEIR DECODES GO from here to the end of the mission: the
   step to take when memory is short (and the one the test switch takes at every mission
   start, ebld_attach). Every building texture whose wanted liveries are all painted lets
   go now; one still waiting for a colour lets go once that colour is painted. Nothing
   changes on screen; what changes is that a colour first seen from now on waits for each
   texture to be decoded again (measured: about 28 ms for a 2048 one, 7 for a 1024, 2 for
   a 512) before it is painted. Prints one EBLDDECODES line with the textures and bytes
   let go now. A new mission starts over with the decodes kept, unless the switch is on. */
void ebld_decodes_let_go(const char* why)
{
    if (!ebld_decodes_may_let_go()) {
        fprintf(stderr, "EBLDDECODES|kept|why=%s|reason=%s\n", why,
                !g_raModule ? "not-red-alert" : g_editOn ? "editor"
                : ebld_redecode_check_on() ? "redecode-check" : "copies-release-off");
        return;
    }
    const bool was = g_ebldLetGo;
    g_ebldLetGo = true;
    long long before = 0, after = 0;
    int held = 0, waiting = 0;
    bool want[LIVERY_COUNT];
    livery_wanted(want);
    for (size_t i = 0; i < g_pack.tex.size(); i++) {
        PackTex& pt = g_pack.tex[i];
        if (!pt.redecodable || pt.gdi.empty()) continue;
        held++;
        before += (long long)(pt.gdi.capacity() + pt.mask.capacity()
                              + pt.faction.capacity() * sizeof(LiveryFactionTexel));
        livery_copies_release(pt, want);
        if (!pt.gdi.empty()) {
            waiting++;
            after += (long long)(pt.gdi.capacity() + pt.mask.capacity()
                                 + pt.faction.capacity() * sizeof(LiveryFactionTexel));
        }
    }
    memledger_add("letgo_calls", 1, MEMLEDGER_COUNT);
    fprintf(stderr, "EBLDDECODES|let-go|why=%s|was=%d|textures=%d|mb=%.1f|waiting=%d\n", why,
            was ? 1 : 0, held - waiting, (double)(before - after) / 1048576.0, waiting);
}

/* (the same from the texture's record and its type alone, for the worker below, which never
   reads a model) */
bool ebld_decode_texture_of(const EbldTex& T, const std::string& type, FILE* file,
                                   std::vector<unsigned char>& rgba,
                                   std::vector<unsigned char>& nod,
                                   std::vector<unsigned char>& mask,
                                   bool keepNod)
{
    const size_t sz = (size_t)T.w * T.h * 4;
    bool ok;
    fseek(file, T.off, SEEK_SET);
    if (T.csize > 0) {
        ok = ebld_inflate_texture(file, T, rgba, nod, mask, keepNod);
    } else {
        ok = fread(&rgba[0], 1, sz, file) == sz;
        if (ok && (T.house & 1) && !keepNod) {
            ok = fseek(file, (long)sz, SEEK_CUR) == 0;
        } else if (ok && (T.house & 1)) {
            nod.resize(sz);
            ok = fread(&nod[0], 1, sz, file) == sz;
        }
        if (ok && (T.house & 2)) {
            mask.resize(sz / 4);
            ok = fread(&mask[0], 1, sz / 4, file) == sz / 4;
        }
    }
    if (!ok) return false;
    if (T.role != 6) {
        const float lift = ebld_ra_paint_lift(type);
        ebld_lift_paint(rgba, lift);
        ebld_lift_paint(nod, lift);
    }
    return true;
}

/* The two decodes a Red Alert building texture keeps for its liveries (the lifted colour
   look and the paint mask) made again from its file into gdi and mask; false when the
   texture is not one or its file is no longer the one its model was read from. */
bool ebld_redecode_into(const PackTex& tx, std::vector<unsigned char>& gdi,
                               std::vector<unsigned char>& mask)
{
    const int m = tx.redecodeModel, t = tx.redecodeTexture;
    if (!tx.redecodable || m < 0 || (size_t)m >= g_ebld.size()) return false;
    const EbldModel& M = g_ebld[(size_t)m];
    if (t < 0 || (size_t)t >= M.tex.size() || (M.tex[(size_t)t].house & 3) != 3) return false;
    const size_t slot = (size_t)M.tex0 + (size_t)t;
    if (slot >= g_pack.tex.size() || &g_pack.tex[slot] != &tx) return false;
    FILE* file = fopen(M.path.c_str(), "rb");
    if (!file) return false;
    struct Closer { FILE* f; ~Closer() { fclose(f); } } closer = { file };
    fseek(file, 0, SEEK_END);
    if (ftell(file) != M.fileSize) return false;
    const EbldTex& T = M.tex[(size_t)t];
    std::vector<unsigned char> rgba((size_t)T.w * T.h * 4), nod, paint;
    if (!ebld_decode_texture(M, (size_t)t, file, rgba, nod, paint, false)) return false;
    if (paint.size() * 4 != rgba.size()) return false;
    gdi.swap(rgba);
    mask.swap(paint);
    return true;
}

/* A let-go texture decoded again to paint a colour (livery_build_one): true with tx.gdi and
   tx.mask held again. A texture that cannot be decoded again is given up on: its colours
   first seen from here on wear their side's look, as a sheet with no room does, and it is
   not asked again on every frame. */
bool ebld_redecode_painted(PackTex& tx)
{
    const Uint64 t0 = SDL_GetPerformanceCounter();
    bool ok = false, room = true;
    try {
        memfail_point("ebld_redecode");
        std::vector<unsigned char> gdi, mask;
        ok = ebld_redecode_into(tx, gdi, mask);
        if (ok) { tx.gdi.swap(gdi); tx.mask.swap(mask); }
    } catch (const std::bad_alloc&) {
        room = false;
    }
    const int m = tx.redecodeModel;
    const char* type = m >= 0 && (size_t)m < g_ebld.size() ? g_ebld[(size_t)m].type.c_str() : "?";
    if (!ok) {
        fprintf(stderr, "livery: %s texture %d could not be decoded again (%s); a colour first "
                        "seen from here on wears its side's look\n", type, tx.redecodeTexture,
                room ? "its file changed or went away" : "no memory left");
        if (!room) address_space_note("livery");
        tx.redecodable = false;
        return false;
    }
    const long long us = (long long)((SDL_GetPerformanceCounter() - t0) * 1000000u
                                     / SDL_GetPerformanceFrequency());
    tx.redecoded = true;
    memledger_add("redecodes", 1, MEMLEDGER_COUNT);
    memledger_add("redecode_us", us, MEMLEDGER_COUNT);
    if (us > memledger_get("redecode_us_max")) memledger_count("redecode_us_max", us);
    fprintf(stderr, "livery: %s texture %d decoded again to paint a colour, %dx%d, %.1f MB, "
                    "%.2f ms\n", type, tx.redecodeTexture, tx.w, tx.h,
            (double)(tx.gdi.size() + tx.mask.size()) / 1048576.0, (double)us / 1000.0);
    return true;
}

unsigned g_ebldRedecodeChecked = 0, g_ebldRedecodeMismatch = 0;

void ebld_redecode_check(const PackTex& pt)
{
    if (!pt.redecodable || pt.redecodeModel < 0 || (size_t)pt.redecodeModel >= g_ebld.size()
        || pt.gdi.empty()) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    bool same = false;
    try {
        std::vector<unsigned char> gdi, mask;
        same = ebld_redecode_into(pt, gdi, mask) && gdi == pt.gdi && mask == pt.mask;
    } catch (const std::bad_alloc&) {
        same = false;
    }
    const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency();
    g_ebldRedecodeChecked++;
    if (!same) g_ebldRedecodeMismatch++;
    memledger_count("redecode_checked", g_ebldRedecodeChecked);
    memledger_count("redecode_mismatch", g_ebldRedecodeMismatch);
    fprintf(stderr, "REDECODE|textures=%u|mismatch=%u|type=%s|texture=%d|w=%d|h=%d|same=%d"
                    "|ms=%.2f\n", g_ebldRedecodeChecked, g_ebldRedecodeMismatch,
            g_ebld[(size_t)pt.redecodeModel].type.c_str(), pt.redecodeTexture, pt.w, pt.h,
            same ? 1 : 0, ms);
}

unsigned long long g_ebldTextureReadyHits=0,g_ebldTextureReadyVerified=0,g_ebldTextureReadyBad=0;
SDL_Thread* g_ebldAsyncThread = NULL;
SDL_atomic_t g_ebldAsyncDone;
EbldAsyncJob* g_ebldAsyncJob = NULL;

int SDLCALL ebld_async_run(void* data)
{
    EbldAsyncJob& J = *(EbldAsyncJob*)data;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    try {
        FILE* f = fopen(J.path.c_str(), "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            if (ftell(f) != J.fileSize) { fclose(f); f = NULL; }
        }
        if (f) {
            J.rgba.resize((size_t)J.T.w * J.T.h * 4);
            J.ok = ebld_decode_texture_of(J.T, J.type, f, J.rgba, J.nod, J.mask);
            fclose(f);
        }
        /* (ebld_resident_load's Red Alert faction look, the same loop) */
        if (J.ok && J.faction && !J.nod.empty()) {
            J.nodPainted = J.rgba;
            for (size_t q = 0; q < J.mask.size(); q++)
                if (J.mask[q]) livery_recolour(&J.rgba[q * 4], J.mask[q], 1, &J.nodPainted[q * 4]);
            J.nodDone = true;
        }
        if (J.ok && J.spec)
            J.specDone = ebld_spec_pixels_rec(J.specR, J.specS, J.specPath, J.T.w, J.T.h,
                                              J.rgba, J.specPx);
        /* (livery_build_one's masked rule from the GDI decode, then its bleed) */
        const bool masked = J.ok && !J.mask.empty() && J.mask.size() * 4 == J.rgba.size();
        for (int c = 0; masked && c < LIVERY_COUNT; c++) {
            if (!J.colours[c]) continue;
            std::vector<unsigned char>& out = J.livery[c];
            out = J.rgba;
            long n = 0;
            for (size_t p = 0, q = 0; p + 3 < out.size(); p += 4, q++) {
                const int m = J.mask[q];
                if (!m) continue;
                unsigned char paint[4]; memcpy(paint, &out[p], 4);
                livery_recolour(paint, m, c, &out[p]);
                n++;
            }
            fx_bleed_rgba(&out[0], J.T.w, J.T.h, 4);
            J.liveryPx[c] = n;
        }
    } catch (const std::bad_alloc&) {
        J.ok = false;
    }
    if (!J.ok) {
        std::vector<unsigned char>().swap(J.rgba); std::vector<unsigned char>().swap(J.nod);
        std::vector<unsigned char>().swap(J.mask); std::vector<unsigned char>().swap(J.nodPainted);
        std::vector<unsigned char>().swap(J.specPx);
        for (int c = 0; c < LIVERY_COUNT; c++) std::vector<unsigned char>().swap(J.livery[c]);
    }
    J.ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
    if (!J.ahead) SDL_AtomicSet(&g_ebldAsyncDone, 1);
    return 0;
}
