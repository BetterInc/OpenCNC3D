/* eyes_evhc.cpp -- enhanced vehicles.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool g_evhcLoaded = false;
bool g_evhcOn = true;
bool g_evhcHarvLiftOn = true;
bool g_evhcHarvSuspOn = true;
bool g_evhcNrmPass = false;
long g_evhcNrmObjs = 0, g_evhcNrmRigs = 0, g_evhcNrmWrecks = 0;
bool g_evhcSpecOn = true;
long g_evhcSpecObjs = 0, g_evhcSpecRigs = 0, g_ebldSpecObjs = 0;
int  g_evhcSpecFrames = 0;
int  g_evhcPackSerial = 0;
int g_evhcLastTick = -1;
long long g_evhcWreckSerial = 0;

/* Test the actual posed piece family, with both interpolation endpoints. The
   local camera helper never uses a sun/reflection pass or the whole map. */
bool evhc_wreck_in_local_view(const EvhcWreck& e,const EvhcModel& model) {
    float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};bool have=false;
    const auto& pieces=model.m.set[EBS_DESTROYED].piece;
    for(size_t i=0;i<e.body.size()&&i<pieces.size();++i)if(e.body[i].live) {
        const auto& body=e.body[i];const float radius=std::max(0.05f,pieces[i].size*MODEL_SCALE);have=true;
        for(int axis=0;axis<3;++axis) {
            lo[axis]=std::min(lo[axis],std::min(body.p[axis],body.pp[axis])-radius);
            hi[axis]=std::max(hi[axis],std::max(body.p[axis],body.pp[axis])+radius);
        }
    }
    return have&&local_viewport_box(lo,hi);
}

void evhc_view_prune() {
    if(!vehicle_budget_enabled())return;
    for(auto it=g_evhcWreck.begin();it!=g_evhcWreck.end();) {
        const auto& e=it->second;
        if(!e.physicsTicket){++it;continue;}
        if(e.model>=0&&(size_t)e.model<g_evhc.size()&&evhc_wreck_in_local_view(e,g_evhc[e.model])){++it;continue;}
        vehicle_budget_end(e.physicsTicket);
        printf("VEHICLEDESTRUCTIONCAP|viewport-retire|owner=evhc|key=%lld\n",it->first);
        it=g_evhcWreck.erase(it);
    }
}

/* WATER IS THE MAP'S OWN: a cell with holes in its ground is one the sea shows through
   (the radar paints those blue). A wreck that comes to rest on one goes down at once,
   whatever it was: a boat, a hovercraft off the beach, an aircraft shot down over the sea.
   A hovercraft killed on dry sand stays on the sand like any vehicle. */
bool evhc_cell_wet(float wx, float wz)
{
    const int cx = (int)floorf(wx), cz = (int)floorf(wz);
    /* RED ALERT'S OWN GROUND keeps its sea in the water's own source (water_mod.h), cell by
       cell, not in the scene pack's holes: a ship sunk there goes down too */
    if (water_src_ra()) {
        for (size_t i = 0; i < g_waterRa.cell.size(); i++)
            if (g_waterRa.cell[i].x == cx && g_waterRa.cell[i].y == cz)
                return g_waterRa.cell[i].holes != 0;
        return false;
    }
    return cx >= 0 && cx < g_gridW && cz >= 0 && cz < g_gridH
        && g_cellHoles[cz * g_gridW + cx] != 0;
}

/* ================================================================================
 * THE FILE. Read whole, checked completely, refused whole on any inconsistency.
 * ============================================================================== */
/* THE ATTACK HELICOPTER'S FILE CARRIES NO HOUSE MASK, alone among the vehicles: in a
   skirmish every player's flew in the same grey, whatever colour its owner wore. Its fin,
   its tailplane, its engines' housings and its stub wings take the owner's colour here,
   the texels their triangles cover, and Nod's in the campaign keeps the look it has. */
static void evhc_own_paint(EvhcModel& V)
{
    const EbldModel& M = V.m;
    V.paintW = V.paintH = 0;
    V.paint.clear();
    if (M.type != "HELI" || M.tex.empty() || M.set[EBS_INTACT].piece.empty()) return;
    for (size_t t = 0; t < M.tex.size(); t++) if (M.tex[t].house) return;
    /* |x| from, to; y from, to; z from, to, in the model's own units */
    static const int BOXES = 4;
    static const float BOX[BOXES][6] = {
        {  0.0f,   8.0f, 146.0f, 372.0f, -723.0f, -551.0f },    /* the fin */
        {  0.0f, 169.0f, 120.0f, 131.0f, -651.0f, -587.0f },    /* the tailplane */
        { 66.0f, 212.0f, 138.0f, 154.0f,   72.0f,  183.0f },    /* the stub wings */
        { 49.0f, 129.0f, 202.0f, 272.0f, -108.0f,   98.0f },    /* the engines' housings */
    };
    const EbldSet& S = M.set[EBS_INTACT];
    const EbldPiece& hull = S.piece[0];
    const int W = M.tex[0].w, H = M.tex[0].h;
    std::vector<unsigned char> mask((size_t)W * H, 0);
    int painted = 0;
    for (int t = hull.tri0; t < hull.tri0 + hull.ntri; t++) {
        const EbldTri& T = S.tri[(size_t)t];
        if (T.tex != 0) continue;
        bool in = false;
        for (int b = 0; b < BOXES && !in; b++) {
            in = true;
            for (int k = 0; k < 3; k++) {
                const EbldVert& v = T.v[k];
                const float ax = fabsf(v.x);
                in = in && ax >= BOX[b][0] && ax <= BOX[b][1] && v.y >= BOX[b][2] && v.y <= BOX[b][3]
                     && v.z >= BOX[b][4] && v.z <= BOX[b][5];
            }
        }
        if (!in) continue;
        painted++;
        /* the texels under the triangle, and the ring round it the filter reads */
        float u[3], v[3];
        for (int k = 0; k < 3; k++) { u[k] = T.v[k].u * W - 0.5f; v[k] = T.v[k].v * H - 0.5f; }
        const float area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
        const int x0 = (int)floorf(std::min(u[0], std::min(u[1], u[2]))) - 1;
        const int x1 = (int)ceilf(std::max(u[0], std::max(u[1], u[2]))) + 1;
        const int y0 = (int)floorf(std::min(v[0], std::min(v[1], v[2]))) - 1;
        const int y1 = (int)ceilf(std::max(v[0], std::max(v[1], v[2]))) + 1;
        if (x1 - x0 > W || y1 - y0 > H) continue;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                bool on = true;
                for (int k = 0; k < 3 && on; k++) {
                    const int n = (k + 1) % 3;
                    const float ex = u[n] - u[k], ey = v[n] - v[k];
                    const float d = (ex * (y - v[k]) - ey * (x - u[k])) * (area < 0.0f ? -1.0f : 1.0f);
                    on = d >= -1.0f * sqrtf(ex * ex + ey * ey);
                }
                if (on && x >= 0 && y >= 0 && x < W && y < H) mask[(size_t)y * W + x] = 255;
            }
    }
    if (!painted) return;
    V.paintW = W; V.paintH = H;
    V.paint.swap(mask);
}

bool evhc_read_one(const char* path, EvhcModel& V)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> b;
    {
        unsigned char chunk[65536];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0)
            b.insert(b.end(), chunk, chunk + n);
    }
    fclose(f);
    EbldModel& m = V.m;
    EbldIn in;
    in.b = &b; in.o = 0; in.bad = false; in.why[0] = 0;
    char msg[200];
    char magic[4] = { 0, 0, 0, 0 }, type[9];
    in.take(magic, 4);
    if (!in.bad && memcmp(magic, "EVHC", 4) != 0) in.fail("it is not an EVHC file");
    const uint32_t ver = in.u32();
    if (!in.bad && ver != 1 && ver != 2) {
        snprintf(msg, sizeof msg, "it is format version %u and this build reads 1 and 2", ver);
        in.fail(msg);
    }
    memset(type, 0, sizeof type);
    in.take(type, 8);
    type[8] = 0;
    const uint32_t ntex = in.u32(), nset = in.u32(), npart = in.u32(), nparam = in.u32();
    if (!in.bad && (ntex == 0 || ntex > 64)) in.fail("its texture count is out of range");
    if (!in.bad && nset != 1 && nset != 2) in.fail("it carries neither one set nor two");
    if (!in.bad && npart > 64) in.fail("its part count is out of range");
    if (!in.bad && (nparam < EVQ_N_MIN || nparam > 256))
        in.fail("its parameter table is too short or too long");
    m.type = type;
    m.tag = "evhc";
    m.version = 3;
    m.param.clear();
    for (uint32_t i = 0; i < nparam && !in.bad; i++) m.param.push_back(in.f32());
    /* the textures and the sets are the buildings' records; the wreck is the buildings'
       DESTROYED set, its parents the INTACT pieces. Version 2's pieces and triangles are
       the buildings' version 5 records, each corner with its smooth normal; version 1's
       are version 3's, and each corner takes its face's normal. */
    static const int SETOF[2] = { EBS_INTACT, EBS_DESTROYED };
    ebld_read_body(in, b, m, 3, ntex, nset, 11, SETOF, ver >= 2 ? 5 : 3);
    m.nset = (int)nset;
    const int nip = (int)m.set[EBS_INTACT].piece.size();
    if (!in.bad)
        for (size_t k = 0; k < m.set[EBS_DESTROYED].piece.size(); k++)
            if (m.set[EBS_DESTROYED].piece[k].parent < 0
                || m.set[EBS_DESTROYED].piece[k].parent >= nip) {
                in.fail("a wreck piece names an intact piece that does not exist");
                break;
            }
    V.part.clear();
    int last = 0;
    for (uint32_t k = 0; k < npart && !in.bad; k++) {
        EvhcPart p;
        p.piece = in.u16();
        p.kind = in.u8();
        p.parent = (signed char)in.u8();
        p.driver = in.u8();
        p.side = in.u8();
        p.flags = in.u8();
        (void)in.u8();
        for (int c = 0; c < 12; c++) p.a[c] = in.f32();
        if (in.bad) break;
        if (p.piece <= last || p.piece >= nip || p.kind >= EVP_N || p.parent >= (int)k
            || p.parent < -1 || p.driver >= EVD_N || p.side > 2) {
            snprintf(msg, sizeof msg, "part %u is out of order or impossible", k);
            in.fail(msg);
            break;
        }
        last = p.piece;
        V.part.push_back(p);
    }
    V.liftPart = -1;
    V.rigLift = -1.0f;
    V.hoopPart = -1;
    V.rigHoop = V.rigTank = -1.0f;
    V.rigHoopMid = V.rigHoopFull = V.rigHoopBad = 0;
    V.gear = false;
    for (size_t k = 0; k < V.part.size(); k++) {
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_HARV_LIFT)
            V.liftPart = (int)k;
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_GEAR) V.gear = true;
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_HARV_HOOP)
            V.hoopPart = (int)k;
    }
    V.blast.clear();
    if (!in.bad) {
        const uint32_t nb = in.u32();
        if (!in.bad && nb != (uint32_t)m.set[EBS_DESTROYED].piece.size())
            in.fail("its blast table does not match the wreck's pieces");
        for (uint32_t k = 0; k < nb * 5 && !in.bad; k++) V.blast.push_back(in.f32());
    }
    /* VERSION 2: the lights, after everything */
    V.light.clear();
    if (!in.bad && ver >= 2) {
        const uint32_t nl = in.u32();
        if (!in.bad && nl > 64) in.fail("its light count is out of range");
        for (uint32_t k = 0; k < nl && !in.bad; k++) {
            EvhcLight L;
            memset(&L, 0, sizeof L);
            in.take(L.name, 16);
            L.name[16] = 0;
            L.piece = in.u16();
            L.kind = in.u8();
            L.flags = in.u8();
            for (int c = 0; c < 3; c++) L.pos[c] = in.f32();
            for (int c = 0; c < 3; c++) L.dir[c] = in.f32();
            for (int c = 0; c < 3; c++) L.col[c] = in.f32();
            L.cone[0] = in.f32(); L.cone[1] = in.f32();
            L.range = in.f32();
            L.intensity = in.f32();
            for (int c = 0; c < 3; c++) L.lensN[c] = in.f32();
            L.lensR = in.f32();
            L.lensUV[0] = in.f32(); L.lensUV[1] = in.f32();
            if (in.bad) break;
            bool fin = evhc_finite(L.lensR);
            for (int c = 0; c < 3; c++)
                fin = fin && evhc_finite(L.pos[c]) && evhc_finite(L.dir[c]) && evhc_finite(L.col[c])
                      && evhc_finite(L.lensN[c]);
            if (!fin || L.piece >= nip || L.kind >= EVL_N || (L.flags & ~3)
                || !(L.cone[0] >= 0.0f && L.cone[0] <= L.cone[1] && L.cone[1] <= 90.0f)
                || !(L.range > 0.0f) || !(L.intensity >= 0.0f) || !(L.lensR > 0.0f)) {
                snprintf(msg, sizeof msg, "light %u is impossible", k);
                in.fail(msg);
                break;
            }
            V.light.push_back(L);
        }
    }
    if (!in.bad && in.o != b.size()) {
        snprintf(msg, sizeof msg, "%lu bytes follow the %s table",
                 (unsigned long)(b.size() - in.o), ver >= 2 ? "light" : "blast");
        in.fail(msg);
    }
    if (!in.bad && (int)V.part.size() != nip - 1)
        in.fail("an intact piece moves with no part record, or the hull does");
    if (in.bad) {
        fprintf(stderr, "evhc: %s refused: %s\n", path, in.why);
        return false;
    }
    V.fileVer = (int)ver;
    evhc_own_paint(V);
    m.path = path;
    m.fileSize = (long)b.size();
    m.flags = 0;
    m.emit.clear();
    m.move.clear();
    m.moveOf.assign(nip, -1);
    m.emitState[0] = m.emitState[1] = false;
    m.nchip = 0;
    m.attached = false;
    m.tex0 = -1;
    for (int i = 0; i < EBM_N; i++) m.mesh[i] = -1;
    m.shadow0 = m.shadow1 = 0;
    m.drawn = 0;
    m.resident = false;
    for (int s = 0; s < EBS_N; s++) { m.set[s].hasSlab = false; m.set[s].slabTop = 0.0f; }
    V.partOf.assign(nip, -1);
    V.turret = V.rotors = V.discs = false;
    V.nbarrel = 0;
    for (size_t k = 0; k < V.part.size(); k++) {
        const EvhcPart& p = V.part[k];
        V.partOf[p.piece] = (int)k;
        if (p.kind == EVP_TURRET) V.turret = true;
        if (p.kind == EVP_ROTOR) { V.rotors = true; if (p.flags & EVF_DISC) V.discs = true; }
        if (p.kind == EVP_RECOIL) V.nbarrel++;
    }
    V.loadPart = -1;
    V.loadFloor = 0.0f;
    for (size_t k = 0; k < V.part.size(); k++) {
        const EvhcPart& p = V.part[k];
        if (p.kind != EVP_HINGE || p.driver != EVD_ORE_LOAD) continue;
        const EbldPiece& q = m.set[EBS_INTACT].piece[p.piece];
        float lo = 3.0e38f;
        for (int t = q.tri0; t < q.tri0 + q.ntri && t < (int)m.set[EBS_INTACT].tri.size(); t++)
            for (int c = 0; c < 3; c++)
                if (m.set[EBS_INTACT].tri[t].v[c].y < lo) lo = m.set[EBS_INTACT].tri[t].v[c].y;
        if (lo < 3.0e38f) { V.loadPart = (int)k; V.loadFloor = lo; }
    }
    V.cls = (int)m.param[EVQ_CLASS];
    V.gauge = m.param[EVQ_GAUGE];
    V.rigOk = false;
    V.rigYaw = V.rigX = V.rigZ = V.rigErr = 0.0f;
    V.drawn = 0;
    V.rigDrawn = 0;
    return true;
}

/* Every vehicle and aircraft the engine knows, scanned by name, so installing a new one is
   dropping its file in. Once per process: the files do not depend on the mission. */
std::string evhc_load_types(const char* dir, const char* folder,
                                   const char* const* types, bool gunRa)
{
    std::string names;
    for (size_t i = 0; types[i]; i++) {
        char path[512];
        snprintf(path, sizeof path, "%s%s/%s.evhc", dir && *dir ? dir : "", folder, types[i]);
        EvhcModel V;
        if (!evhc_read_one(path, V)) continue;
        if (V.m.type != types[i]) {
            fprintf(stderr, "evhc: %s says it is %s -- refused\n", path, V.m.type.c_str());
            continue;
        }
        V.gunRa = gunRa;
        ebld_spec_read(path, V.m);
        if (V.m.hasSpec) {
            int k = 0;
            for (size_t t = 0; t < V.m.spec.size(); t++) if (V.m.spec[t].from >= 0) k++;
            fprintf(stderr, "evhc: %s carries %d specular map%s\n", V.m.type.c_str(), k, k == 1 ? "" : "s");
        }
        names += (names.empty() ? "" : " ") + V.m.type;
        g_evhc.push_back(std::move(V));
    }
    return names;
}

void evhc_load_gun_ra(const char* dir)
{
    static bool loaded = false;
    if (loaded || !evhc_gun_ra_match()) return;
    loaded = true;
    /* tools/ra3d/stage-gun-game.py reads this list to stage evhc/gunra/: keep it one
       line of quoted type names */
    static const char* const types[] = {"3TNK", "V2RL", "CTNK", "HIND", "YAK", "MIG", NULL};
    /* evhc/gunra/, a folder every module installer accepts; gunra-evhc/ is where a
       package staged them before that */
    std::string names = evhc_load_types(dir, "evhc/gunra", types, true);
    if (names.empty()) names = evhc_load_types(dir, "gunra-evhc", types, true);
    fprintf(stderr, "evhc: Gun Game Red Alert models: %s\n", names.c_str());
}

void evhc_load(const char* dir)
{
    if (g_evhcLoaded) return;
    g_evhcLoaded = true;
    static const char* const TYPES_TD[] = {
        "HTNK", "MTNK", "LTNK", "FTNK", "STNK", "APC", "ARTY", "MSAM", "HARV", "JEEP",
        "BGGY", "BIKE", "MCV", "MHQ", "BOAT", "LST", "HELI", "ORCA", "TRAN", "A10", "C17",
        "MLRS", NULL
    };
    /* RED ALERT'S MODULE reads its own folder, ra3d/evhc, named by Red Alert's types: every
       unit and aircraft its engine knows. A file is either a Red Alert remaster baked under
       its own name or an OpenCNC3D remaster the Red Alert lab approved as reuse, staged under
       the Red Alert type with its header renamed (tools/ra3d/stage-vehicles.py), so the type
       check below holds for both. A type with no file keeps its 1996 sprite card. */
    /* Its vessels are read too (the brain's VESSEL heap: the Gun Boat, the submarines, the
       Destroyer, the Cruiser, the Transport, the expansions' Missile Submarine and
       Carrier), drawn at sea by the same rule as its units (evhc_for). */
    static const char* const TYPES_RA[] = {
        "1TNK", "2TNK", "3TNK", "4TNK", "V2RL", "ARTY", "HARV", "MCV", "JEEP", "APC",
        "MNLY", "TRUK", "MRJ", "MGG", "STNK", "CTNK", "TTNK", "QTNK", "DTRK",
        "TRAN", "BADR", "U2", "MIG", "YAK", "HELI", "HIND",
        "PT", "SS", "DD", "CA", "LST", "MSUB", "CARR", NULL
    };
    const std::string names = evhc_load_types(dir, g_raModule ? "ra3d/evhc" : "evhc",
                                             g_raModule ? TYPES_RA : TYPES_TD, false);
    fprintf(stderr, "evhc: %d remastered vehicle%s and aircraft for Enhanced%s%s\n",
            (int)g_evhc.size(), g_evhc.size() == 1 ? "" : "s",
            names.empty() ? "" : ": ", names.c_str());
}

/* R = A * B: B first, then A */
void ev_mul(const float* A, const float* B, float* R)
{
    float o[12];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            o[i * 4 + j] = A[i * 4] * B[j] + A[i * 4 + 1] * B[4 + j] + A[i * 4 + 2] * B[8 + j];
        o[i * 4 + 3] = A[i * 4] * B[3] + A[i * 4 + 1] * B[7] + A[i * 4 + 2] * B[11] + A[i * 4 + 3];
    }
    memcpy(R, o, sizeof o);
}

/* THE CARTRIDGE'S CLIP, for one part at one time: the same lerp between two baked frames
   draw_mesh makes for its own animated parts, handed out as the matrix instead of spent on
   the cartridge's triangles. False (identity) when the mesh or part carries none. `vis`
   takes whether the node is drawn on that frame. */
bool evhc_anim_mat(int mi, int part, float animT, float* M, bool* vis)
{
    ev_ident(M);
    if (vis) *vis = true;
    if (mi < 0 || mi >= (int)g_pack.mesh.size() || animT < 0.0f) return false;
    const PackMesh& mesh = g_pack.mesh[mi];
    const size_t np = mesh.parts.size();
    if (mesh.animFrames <= 0 || part < 0 || part >= (int)np
        || mesh.animMat.size() < (size_t)mesh.animFrames * np * 12)
        return false;
    const int nf = mesh.animFrames;
    int f0 = (int)animT;
    float mix = animT - (float)f0;
    if (f0 >= nf) { f0 = nf - 1; mix = 0.0f; }
    int f1 = f0 + 1;
    if (f1 >= nf) f1 = nf - 1;
    if (vis && !mesh.animVis.empty()) *vis = mesh.animVis[(size_t)f0 * np + part] != 0;
    const float* m0 = &mesh.animMat[((size_t)f0 * np + part) * 12];
    const float* m1 = &mesh.animMat[((size_t)f1 * np + part) * 12];
    for (int q = 0; q < 12; q++) M[q] = m0[q] + (m1[q] - m0[q]) * mix;
    return true;
}

/* The centre of a rig part's triangles, pack units, at its rest (frame 0 of its clip). */
bool evhc_rig_centre(int rmi, int part, float* c)
{
    if (rmi < 0 || rmi >= (int)g_pack.mesh.size()) return false;
    const PackMesh& rm = g_pack.mesh[rmi];
    if (part < 0 || part >= (int)rm.parts.size() || rm.parts[part].ntris <= 0) return false;
    double s[3] = { 0, 0, 0 };
    int n = 0;
    float A[12];
    bool vis = true;
    evhc_anim_mat(rmi, part, 0.0f, A, &vis);
    for (int t = rm.parts[part].tri0; t < rm.parts[part].tri0 + rm.parts[part].ntris; t++)
        for (int k = 0; k < 3; k++) {
            const float v[3] = { rm.tris[t].v[k].x, rm.tris[t].v[k].y, rm.tris[t].v[k].z };
            float w[3];
            ev_apply(A, v, w);
            for (int q = 0; q < 3; q++) s[q] += w[q];
            n++;
        }
    if (!n) return false;
    for (int q = 0; q < 3; q++) c[q] = (float)(s[q] / n);
    return true;
}

/* THE HARVESTER'S PLACE IN THE REFINERY'S DOCK, from the file (build_HARV.py's fit of the
   remaster onto the rig's own harvester): a turn and a shift in the refinery's frame. */
void evhc_dock_matrix(const EvhcModel& V, float* M)
{
    const float yaw = V.m.param.size() > EVQ_DOCK_YAW ? V.m.param[EVQ_DOCK_YAW] : 0.0f;
    const float dx = V.m.param.size() > EVQ_DOCK_X ? V.m.param[EVQ_DOCK_X] : 0.0f;
    const float dz = V.m.param.size() > EVQ_DOCK_Z ? V.m.param[EVQ_DOCK_Z] : 0.0f;
    const float c = cosf(yaw), s = sinf(yaw);
    const float R[12] = { c, 0, s, dx,  0, 1, 0, 0,  -s, 0, c, dz };
    memcpy(M, R, sizeof R);
}

void evhc_attach(void)
{
    g_evhcPackSerial++;
    if (g_evhc.empty()) return;
    int attached = 0;
    for (size_t i = 0; i < g_evhc.size(); i++) {
        EvhcModel& V = g_evhc[i];
        EbldModel& M = V.m;
        M.attached = false;
        V.rigOk = false;
        V.rigPart.assign(M.set[EBS_INTACT].piece.size(), -1);
        for (int k = 0; k < EBM_N; k++) { M.mesh[k] = -1; M.rng[k].clear(); }
        /* (Red Alert's scene packs carry no cartridge types: every staged file attaches, as
           its remastered buildings do) */
        std::map<std::string, PackType>::const_iterator it = g_pack.type.find(M.type);
        if (V.gunRa && !evhc_gun_ra_match()) continue;
        // The SSML and the Gun Game imports have no Dawn cartridge mesh.
        if (!g_raModule && !V.gunRa && M.type != "MLRS" && it == g_pack.type.end()) continue;
        M.tex0 = (int)g_pack.tex.size();
        M.resident = false;
        V.texUp.assign(M.tex.size(), 0);
        V.texIntact.assign(M.tex.size(), 0);
        V.intactUp = V.allUp = false;
        for (size_t t = 0; t < M.set[EBS_INTACT].tri.size(); t++) {
            const int ti = M.set[EBS_INTACT].tri[t].tex;
            if (ti >= 0 && ti < (int)M.tex.size()) V.texIntact[ti] = 1;
        }
        for (size_t t = 0; t < M.tex.size(); t++) {
            PackTex pt;
            pt.w = pt.uw = M.tex[t].w;
            pt.h = pt.uh = M.tex[t].h;
            pt.gl = pt.gl_gdi = 0;
            for (int e = 0; e < 7; e++) pt.gl_extra[e] = 0;
            g_pack.tex.push_back(pt);
        }
        const char* ty = M.type.c_str();
        {
            PackMesh pm;
            memset(pm.name, 0, sizeof pm.name);
            snprintf(pm.name, sizeof pm.name, "evhc:%s:intact", ty);
            ebld_fill_mesh(pm, M, M.set[EBS_INTACT], EBT_TEX, -1, M.rng[EBM_INTACT]);
            M.shadow0 = M.shadow1 = (int)pm.tris.size();
            M.mesh[EBM_INTACT] = ebld_mesh_end(pm);
        }
        if (M.nset == 2) {
            PackMesh pm;
            memset(pm.name, 0, sizeof pm.name);
            snprintf(pm.name, sizeof pm.name, "evhc:%s:wreck", ty);
            ebld_fill_mesh(pm, M, M.set[EBS_DESTROYED], EBT_TEX, -1, M.rng[EBM_WRECK]);
            M.mesh[EBM_WRECK] = ebld_mesh_end(pm);
            /* and its glow: the triangles with an emit map, drawn additively over it */
            PackMesh pg;
            memset(pg.name, 0, sizeof pg.name);
            snprintf(pg.name, sizeof pg.name, "evhc:%s:glowx", ty);
            ebld_fill_mesh(pg, M, M.set[EBS_DESTROYED], EBT_GLOW, -1, M.rng[EBM_GLOWX]);
            M.mesh[EBM_GLOWX] = ebld_mesh_end(pg);
        }
        M.attached = true;
        attached++;
        /* THE RIGS. The refinery's dock rig moves the harvester's hull as its part 0 and
           its hopper as part 2 (the file's hinge record names it); its collector arms
           ride whichever rig part lies nearest their own centre once the harvester is in
           the dock. The MCV's deploy groups name their rig part in the file. */
        const EbldSet& S = M.set[EBS_INTACT];
        if (M.type == "HARV") {
            const int rmi = procrig_mesh();
            if (rmi >= 0 && rmi < (int)g_pack.mesh.size()) {
                float D[12];
                evhc_dock_matrix(V, D);
                const int nrp = (int)g_pack.mesh[rmi].parts.size();
                for (size_t k = 0; k < S.piece.size(); k++) {
                    const int pi = V.partOf[k];
                    int rp = 0;
                    if (pi >= 0 && V.part[pi].kind == EVP_HINGE
                        && V.part[pi].driver == EVD_HARV_HOPPER)
                        rp = (int)V.part[pi].a[9];
                    /* (arms on the claws' lift ride it, and so the hull's rig part, as
                       the booms they are pinned to do) */
                    else if (pi >= 0 && V.part[pi].kind == EVP_CLIP && V.part[pi].parent < 0) {
                        float c[3], w[3];
                        evhc_piece_centre(V, (int)k, c);
                        ev_apply(D, c, w);
                        float best = 1e30f;
                        for (int p = 1; p < nrp; p++) {
                            if (p == 2) continue;
                            float rc[3];
                            if (!evhc_rig_centre(rmi, p, rc)) continue;
                            const float d = (rc[0] - w[0]) * (rc[0] - w[0])
                                          + (rc[2] - w[2]) * (rc[2] - w[2]);
                            if (d < best) { best = d; rp = p; }
                        }
                    }
                    if (rp < 0 || rp >= nrp) rp = 0;
                    V.rigPart[k] = rp;
                }
                V.rigOk = true;
            }
        }
        if (M.type == "MCV") {
            /* THE DEPLOY RIG'S FRAME, fitted: the rig holds the MCV turned and shifted from
               the way it drives. The best turn and shift in the plane that puts the five
               deploy groups' centres onto their rig parts' centres at the rig's first
               frame (a two-dimensional Procrustes fit, closed form). */
            const int rmi = mcvrig_mesh();
            std::vector<float> A, B;
            for (size_t k = 0; k < S.piece.size(); k++) {
                const int pi = V.partOf[k];
                if (pi < 0 || V.part[pi].kind != EVP_DEPLOY) continue;
                const int rp = (int)V.part[pi].a[9];
                float rc[3], c[3];
                if (!evhc_rig_centre(rmi, rp, rc)) continue;
                evhc_piece_centre(V, (int)k, c);
                A.push_back(c[0]); A.push_back(c[2]);
                B.push_back(rc[0]); B.push_back(rc[2]);
                V.rigPart[k] = rp;
            }
            const int n = (int)A.size() / 2;
            if (n >= 2) {
                double ax = 0, az = 0, bx = 0, bz = 0;
                for (int j = 0; j < n; j++) { ax += A[2*j]; az += A[2*j+1]; bx += B[2*j]; bz += B[2*j+1]; }
                ax /= n; az /= n; bx /= n; bz /= n;
                double sc = 0, ss = 0;
                for (int j = 0; j < n; j++) {
                    const double x = A[2*j] - ax, z = A[2*j+1] - az;
                    const double X = B[2*j] - bx, Z = B[2*j+1] - bz;
                    /* the angle in ev_yaw_about's sense: X = x c + z s, Z = -x s + z c */
                    sc += x * X + z * Z;
                    ss += z * X - x * Z;
                }
                const double ang = atan2(ss, sc);
                const double c = cos(ang), s = sin(ang);
                V.rigYaw = (float)ang;
                V.rigX = (float)(bx - (ax * c + az * s));
                V.rigZ = (float)(bz - (-ax * s + az * c));
                double err = 0;
                for (int j = 0; j < n; j++) {
                    const double x = A[2*j] * c + A[2*j+1] * s + V.rigX - B[2*j];
                    const double z = -A[2*j] * s + A[2*j+1] * c + V.rigZ - B[2*j+1];
                    err += sqrt(x * x + z * z);
                }
                V.rigErr = (float)(err / n);
                V.rigOk = true;
                /* the running gear rides its group: the same rig part as its parent */
                for (size_t k = 0; k < S.piece.size(); k++) {
                    int pi = V.partOf[k];
                    while (pi >= 0 && V.part[pi].kind != EVP_DEPLOY) pi = V.part[pi].parent;
                    if (pi >= 0) V.rigPart[k] = (int)V.part[pi].a[9];
                }
                fprintf(stderr, "evhc: MCV deploy rig fitted: turned %.1f degrees, shifted "
                        "%.3f, %.3f cells, %.3f cells off on average over %d groups\n",
                        V.rigYaw * 180.0f / 3.14159265f, V.rigX * MODEL_SCALE,
                        V.rigZ * MODEL_SCALE, V.rigErr * MODEL_SCALE, n);
            }
        }
    }
    fprintf(stderr, "evhc: %d of %d remastered vehicles and aircraft attached to %s\n",
            attached, (int)g_evhc.size(), g_pack.scen);
}

/* THE UPLOAD, the buildings' (ebld_resident) done for a subset: the standing model's
   textures, or every one. Read back out of the file, which must still be the one checked;
   bled, filtered and wrapped as a remastered building's; its liveries painted if the pack's
   are already built. A file that cannot be read back detaches the model, and the cartridge
   draws its type. With a limit, at most that many textures go up in this call and the
   model stays short of "all up" while any is left (the wrecks' spread, evhc_prepare_frame),
   with nothing printed: the caller prints its own line. */
bool evhc_resident_some(EvhcModel& V, bool all, int limit)
{
    EbldModel& M = V.m;
    if (all ? V.allUp : V.intactUp) return true;
    if (!M.attached) return false;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    FILE* tf = fopen(M.path.c_str(), "rb");
    if (tf) {
        fseek(tf, 0, SEEK_END);
        if (ftell(tf) != M.fileSize) { fclose(tf); tf = NULL; }
    }
    bool readOk = (tf != NULL);
    long bytes = 0;
    int n = 0;
    const size_t tex0 = (size_t)M.tex0;
    bool partial = false;
    for (size_t t = 0; t < M.tex.size() && readOk; t++) {
        if (V.texUp[t] || (!all && !V.texIntact[t])) continue;
        if (limit > 0 && n >= limit) { partial = true; break; }
        const EbldTex& T = M.tex[t];
        const size_t sz = (size_t)T.w * T.h * 4;
        std::vector<unsigned char> rgba(sz), nod, mask;
        fseek(tf, T.off, SEEK_SET);
        readOk = fread(&rgba[0], 1, sz, tf) == sz;
        if (readOk && (T.house & 1)) { nod.resize(sz); readOk = fread(&nod[0], 1, sz, tf) == sz; }
        if (readOk && (T.house & 2)) {
            mask.resize(sz / 4);
            readOk = fread(&mask[0], 1, sz / 4, tf) == sz / 4;
        }
        if (!readOk || tex0 + t >= g_pack.tex.size()) { readOk = false; break; }
        /* a painted model (evhc_own_paint), the standing one and its charred twin alike: the
           file's look is the campaign's, and the painted parts in gold, the first colour,
           are what every other is made from */
        if (nod.empty() && !V.paint.empty() && T.w == V.paintW && T.h == V.paintH
            && (T.role == 0 || T.role == 2)) {
            nod = rgba;
            mask = V.paint;
            for (size_t q = 0; q < mask.size(); q++) {
                if (!mask[q]) continue;
                /* (the grey under the paint is darker than a painted part's own art) */
                unsigned char px[4];
                for (int c = 0; c < 3; c++) px[c] = (unsigned char)std::min(255, nod[q * 4 + c] * 8 / 5);
                px[3] = nod[q * 4 + 3];
                livery_recolour(px, mask[q], 0, &rgba[q * 4]);
            }
        }
        PackTex& pt = g_pack.tex[tex0 + t];
        /* RED ALERT'S SIDES ARE NOT TIBERIAN DAWN'S: the base slot is the Allies' light
           blue (livery_slot), so it takes the GDI look recoloured through the house mask
           on Red Alert's light blue ramp, as the remastered buildings' textures do under
           Red Alert (ebld_mod.h), and not the Nod decode; the gold slot keeps the GDI look
           and every other colour, the Soviets' red among them, is painted from it by the
           liveries */
        if (g_raModule && !nod.empty()) {
            nod = rgba;
            for (size_t q = 0; q < mask.size(); q++)
                if (mask[q]) livery_recolour(&rgba[q * 4], mask[q], 1, &nod[q * 4]);
        }
        /* its specular map, the same size and filtering as the texture (alpha the
           texture's own, so the cut-out pass cuts the same holes) */
        if (!pt.gl_spec) {
            std::vector<unsigned char> sp;
            if (ebld_spec_pixels(M, t, rgba, sp)) pt.gl_spec = n64fix_upload(sp, T.w, T.h);
        }
        if (nod.empty()) {
            pt.gl = n64fix_upload(rgba, T.w, T.h);
            bytes += (long)sz;
        } else {
            pt.gl = n64fix_upload(nod, T.w, T.h);
            pt.gl_gdi = n64fix_upload(rgba, T.w, T.h);
            pt.gdi.swap(rgba);
            pt.mask.swap(mask);
            bytes += 2 * (long)sz;
        }
        V.texUp[t] = 1;
        livery_build_range(tex0 + t, tex0 + t + 1);
        livery_copies_release(pt);          /* (ebld_mod.h: once nothing can read them) */
        n++;
    }
    if (tf) fclose(tf);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (!readOk) {
        fprintf(stderr, "evhc: %s changed, went away or could not be read back -- %s is drawn "
                        "by the cartridge from here on\n", M.path.c_str(), M.type.c_str());
        M.attached = false;
        return false;
    }
    if (partial) {
        /* (short of all: the standing set is up only if every one of its textures is) */
        bool intact = true;
        for (size_t t = 0; t < M.tex.size(); t++)
            if (!V.texUp[t] && V.texIntact[t]) intact = false;
        if (intact) V.intactUp = true;
    } else {
        V.intactUp = true;
        if (all) V.allUp = true;
    }
    M.resident = V.allUp;
    g_ebldResidentBytes += bytes;
    if (limit > 0) return true;
    fprintf(stderr, "evhc: %s %s textures on the card, %d textures, %.1f MB (%.1f MB of "
            "remastered textures in all), %.1f ms\n", M.type.c_str(),
            all ? "wreck" : "standing", n, (double)bytes / 1048576.0,
            (double)g_ebldResidentBytes / 1048576.0,
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                / (double)SDL_GetPerformanceFrequency());
    return true;
}

bool evhc_meshes_ok(const EvhcModel& V)
{
    const EbldModel& M = V.m;
    if (!M.attached) return false;
    if (M.mesh[EBM_INTACT] < 0 || M.mesh[EBM_INTACT] >= (int)g_pack.mesh.size()) return false;
    if (M.nset == 2 && (M.mesh[EBM_WRECK] < 0 || M.mesh[EBM_WRECK] >= (int)g_pack.mesh.size()))
        return false;
    return true;
}

/* Whether this system draws this object: a unit or aircraft (or a Red Alert vessel) of a
   type with a model, under the rule, where the authored art set has none. */
int evhc_for(const SimObject& o)
{
    if (!evhc_kind(o.kind) || g_evhc.empty() || !evhc_rule_now())
        return -1;
    const int m = evhc_model_of(o.type);
    if (m < 0) return -1;
    if (object_model3d(o) >= 0) return -1;
    return m;
}

bool evhc_ahead_step(void)
{
    static std::string scen;
    static std::set<int> tried;               /* (each type once a mission, uploaded or not) */
    if (scen != g_pack.scen) { scen = g_pack.scen; tried.clear(); }
    if (g_evhc.empty() || !g_evhcOn) return false;
    for (const SimObject& o : g_objects) {
        if (!evhc_kind(o.kind) || o.limbo) continue;
        const int m = evhc_model_of(o.type);
        if (m < 0 || g_evhc[m].intactUp || !g_evhc[m].m.attached || object_model3d(o) >= 0
            || !tried.insert(m).second)
            continue;
        evhc_resident(g_evhc[m], false);
        return true;
    }
    return false;
}

/* One model's missing textures, priced as the buildings' preparation prices them and
   admitted under the vehicles' own caps and the shared memory test. The refusal is
   counted and named; nothing is charged until the caller does. */
const char* evhc_prepare_price(int m, EbldPrepareCost& sum, unsigned& n)
{
    EvhcModel& V = g_evhc[(size_t)m];
    sum = EbldPrepareCost();
    n = 0;
    for (size_t t = 0; t < V.m.tex.size(); t++) {
        if (t < V.texUp.size() && V.texUp[t]) continue;
        const EbldPrepareCost c = ebld_prepare_texture_cost(V.m, t);
        if (!ebld_prepare_add_checked(sum.cpu, c.cpu) || !ebld_prepare_add_checked(sum.gpu, c.gpu)) {
            g_evhcPrepare.rejectedCap++; return "cap";
        }
        sum.transient = std::max(sum.transient, c.transient);
        n++;
    }
    if (sum.transient > EBLD_PREPARE_TRANSIENT) { g_evhcPrepare.rejectedTransient++; return "transient"; }
    if (sum.cpu > ebld_prepare_remaining(EVHC_PREPARE_CPU, g_evhcPrepare.cpu)
        || sum.gpu > ebld_prepare_remaining(EVHC_PREPARE_GPU, g_evhcPrepare.gpu)) {
        g_evhcPrepare.rejectedCap++; return "cap";
    }
    if (!ebld_prepare_headroom(sum, true)) { g_evhcPrepare.rejectedHeadroom++; return "headroom"; }
    return NULL;
}

/* Before play: one model's wreck, every missing texture at once, through the ordinary
   upload. */
bool evhc_prepare_model(int m)
{
    EvhcModel& V = g_evhc[(size_t)m];
    if (V.allUp || !V.m.attached) return false;
    EbldPrepareCost sum;
    unsigned n = 0;
    if (evhc_prepare_price(m, sum, n)) return false;
    const int64_t before = g_ebldResidentBytes;
    if (!evhc_resident(V, true)) return false;
    evhc_prepare_charge(sum);
    g_evhcPrepare.types++;
    g_evhcPrepare.textures += n;
    if (g_ebldResidentBytes > before) g_evhcPrepare.bytes += (uint64_t)(g_ebldResidentBytes - before);
    return true;
}

/* Called once a tick (after ebld_prepare_ra), and at the end of Tiberian Dawn's loading
   walk. The first call after the buildings' claim loads every type on the map; later
   calls only queue a type first seen, for evhc_prepare_frame. */
void evhc_prepare_tick(void)
{
    if (!evhc_prepare_on()) return;
    evhc_prepare_sync();
    if (!g_evhcPrepare.loaded && !evhc_prepare_after_buildings()) return;
    const bool first = !g_evhcPrepare.loaded;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    for (const SimObject& o : g_objects) {
        if (!evhc_kind(o.kind) || o.limbo) continue;
        /* (a steady tick: every type on the map is settled, one set lookup an object) */
        if (g_evhcPrepare.settled.count(o.type)) continue;
        const int m = evhc_model_of(o.type);
        if (m < 0 || g_evhc[(size_t)m].allUp) { g_evhcPrepare.settled.insert(o.type); continue; }
        if (object_model3d(o) >= 0) continue;  /* (drawn by the authored art set today) */
        g_evhcPrepare.settled.insert(o.type);
        if (!g_evhcPrepare.tried.insert(m).second) continue;
        if (first) evhc_prepare_model(m);
        else g_evhcPrepare.spread.push_back(EvhcPrepareSpread{m, 0u, false});
    }
    if (!first) return;
    g_evhcPrepare.loaded = true;
    /* (the uploads finished here, at loading, and not deferred by the driver to the first
       frame that draws a wreck) */
    if (g_evhcPrepare.textures) glFinish();
    fprintf(stderr, "EVHCPREPARE|loading|types=%u|textures=%u|bytes=%llu|ms=%.3f\n",
            g_evhcPrepare.types, g_evhcPrepare.textures, (unsigned long long)g_evhcPrepare.bytes,
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    fprintf(stderr, "EVHCPREPARE|rejected|cap=%u|headroom=%u|transient=%u\n",
            g_evhcPrepare.rejectedCap, g_evhcPrepare.rejectedHeadroom, g_evhcPrepare.rejectedTransient);
}

/* Once a frame, before anything is drawn (draw_frame): one wreck texture of a type first
   seen in play, once that type's standing textures were seen on the card on an earlier
   frame. */
void evhc_prepare_frame(void)
{
    if (g_evhcPrepare.spread.empty() || g_editOn) return;
    if (!evhc_prepare_on() || g_evhcPrepare.generation != g_ebldPrepareGeneration) {
        g_evhcPrepare.spread.clear();
        return;
    }
    std::vector<EvhcPrepareSpread>& Q = g_evhcPrepare.spread;
    for (size_t i = 0; i < Q.size(); i++) {
        EvhcModel& V = g_evhc[(size_t)Q[i].model];
        if (V.allUp || !V.m.attached) { Q.erase(Q.begin() + (long)i); i--; continue; }
        if (!V.intactUp) continue;             /* (not drawn yet: it waits) */
        if (!Q[i].seenUp) { Q[i].seenUp = g_drawFrameSerial; continue; }
        if (g_drawFrameSerial <= Q[i].seenUp) continue;
        if (!Q[i].admitted) {
            EbldPrepareCost sum;
            unsigned n = 0;
            if (const char* why = evhc_prepare_price(Q[i].model, sum, n)) {
                fprintf(stderr, "EVHCPREPARE|spread-rejected|type=%s|why=%s\n", V.m.type.c_str(), why);
                Q.erase(Q.begin() + (long)i); i--;
                continue;
            }
            evhc_prepare_charge(sum);
            Q[i].admitted = true;
        }
        const Uint64 t0 = SDL_GetPerformanceCounter();
        const int64_t before = g_ebldResidentBytes;
        if (!evhc_resident_some(V, true, 1)) { Q.erase(Q.begin() + (long)i); return; }
        g_evhcPrepare.spreadTextures++;
        if (g_ebldResidentBytes > before) g_evhcPrepare.bytes += (uint64_t)(g_ebldResidentBytes - before);
        unsigned left = 0;
        for (size_t t = 0; t < V.texUp.size(); t++) left += V.texUp[t] ? 0u : 1u;
        fprintf(stderr, "EVHCPREPARE|spread|type=%s|frame=%u|standing_seen=%u|left=%u|bytes=%lld|ms=%.3f\n",
                V.m.type.c_str(), g_drawFrameSerial, Q[i].seenUp, left,
                (long long)(g_ebldResidentBytes - before),
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
        if (V.allUp) { g_evhcPrepare.spreadTypes++; Q.erase(Q.begin() + (long)i); }
        return;                                /* (one texture a frame) */
    }
}

/* The deck the hovercraft's riders stand on: the remaster's, where the hovercraft is
   drawn remastered; the cartridge's otherwise. */
float evhc_deck_y(const char* type, float cart)
{
    if (!evhc_rule_now()) return cart;
    const int m = evhc_model_of(type);
    if (m < 0) return cart;
    const EvhcModel& V = g_evhc[m];
    if ((int)V.m.param.size() <= EVQ_DECK || V.m.param[EVQ_DECK] <= 0.0f) return cart;
    return V.m.param[EVQ_DECK];
}

/* Whether this system draws `o` in Red Alert's 3D pass now: its model attached and its
   standing textures on the card, so the card can stand down. Asked inside a frame (it may
   upload the textures, as the remastered buildings' readiness does). */
bool evhc_ra_ready(const SimObject& o)
{
    if (!g_raModule || g_fx.dos_classic) return false;
    const int m = evhc_for(o);
    if (m < 0 || !evhc_resident(g_evhc[m], false)) return false;
    /* a side's colour first seen after the textures went up is painted now (cheap once
       painted: livery_build_one answers at once for a colour it already has) */
    livery_build_range((size_t)g_evhc[m].m.tex0,
                       (size_t)g_evhc[m].m.tex0 + g_evhc[m].m.tex.size());
    return true;
}

EvhcUnit* evhc_unit(const SimObject& o, int m)
{
    const int key = smooth_key(o);
    std::map<int, EvhcUnit>::iterator it = g_evhcUnit.find(key);
    if (it != g_evhcUnit.end() && it->second.model == m && !strcmp(it->second.type, o.type))
        return &it->second;
    EvhcUnit U;
    memset(&U, 0, sizeof U);
    U.model = m;
    U.id = o.id;
    U.kind = (int)o.kind;
    snprintf(U.type, sizeof U.type, "%s", o.type);
    U.tick = -1;
    for (int b = 0; b < 4; b++) U.fire[b] = -100000;
    /* A craft first seen in the air is already flying: its rotor at speed, its disc up. */
    if (o.kind == K_AIRCRAFT && o.alt > 0) { U.rate = 1.0f; U.disc = o.alt >= 8 ? 1.0f : o.alt / 8.0f; }
    else U.rate = 0.35f;
    U.elev = U.elevP = 18.7f;
    U.lstDoor = -1;
    /* and its gear already where its altitude puts it */
    U.gear = U.gearP = evhc_gear_want(o);
    U.gearAlt = o.alt;
    g_evhcUnit[key] = U;
    return &g_evhcUnit[key];
}

/* THE DOOR'S TARGET, 0 shut .. 1 open, from what the unit itself says. */
float evhc_door_want(const EvhcModel& V, const SimObject& o, int driver)
{
    switch (driver) {
    case EVD_APC_DOOR:
    case EVD_TRAN_RAMP:
        /* The engine's own door: for a unit or an aircraft the brain exports -1 while it
           is shut, 0 while it closes, 1 + Door_Stage() while it opens or stands open
           (dllinterface.cpp). An older brain says -1 always, and the door stays shut. */
        return o.doorstage >= 1 ? 1.0f : 0.0f;
    case EVD_LST_BOW:
        /* NOTHING IN THE ENGINE OPENS A HOVERCRAFT'S RAMP; the renderer decides from its
           unload: a hovercraft on its unload run that has stopped (no destination, not
           driving) is at the beach putting its cargo ashore, and raises the ramp as it
           drives off again. */
        return (!strcmp(o.mission, "Unload") && !o.navset && !o.driving) ? 1.0f : 0.0f;
    default:
        (void)V;
        return 0.0f;
    }
}

void evhc_step(int frame)
{
    if (g_evhc.empty()) return;
    if (frame == g_evhcLastTick) return;
    if (frame < g_evhcLastTick) { g_evhcUnit.clear();for(const auto& e:g_evhcWreck)vehicle_budget_end(e.second.physicsTicket);g_evhcWreck.clear(); }
    g_evhcLastTick = frame;
    const bool rule = evhc_rule_now();
    for (std::map<int, EvhcUnit>::iterator it = g_evhcUnit.begin(); it != g_evhcUnit.end(); ++it)
        it->second.seen = false;
    for (size_t i = 0; rule && i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!evhc_kind(o.kind) || o.id < 0) continue;
        const int m = evhc_model_of(o.type);
        if (m < 0) continue;
        const EvhcModel& V = g_evhc[m];
        EvhcUnit* U = evhc_unit(o, m);
        U->seen = true;
        for (int s = 0; s < 2; s++) U->travP[s] = U->trav[s];
        U->turnP = U->turn;
        U->spinP = U->spin;
        U->ductP = U->duct;
        U->elevP = U->elev;
        U->doorP = U->door;
        U->gearP = U->gear;
        if (o.limbo) { U->suspension.initialized = false; U->have = false; U->tick = frame; continue; }
        /* TRAVEL, from the engine's own position: the forward distance along the hull's
           heading this tick, and the turn from the facing's change. Each side's travel is
           v - w g / 2 (left) and v + w g / 2 (right), w positive in a left turn, so turning
           on the spot runs the two sides opposite and reversing runs both backward. A jump
           of more than a cell is not travel (a unit put down somewhere new). */
        float v = 0.0f, w = 0.0f;
        if (U->have && o.face >= 0 && U->face >= 0) {
            const float dx = o.ex - U->ex, dz = o.ez - U->ez;
            if (dx * dx + dz * dz <= 1.0f) {
                const float a = (float)o.face * (2.0f * 3.14159265f / 256.0f);
                v = dx * sinf(a) - dz * cosf(a);      /* heading: sin a east, -cos a south */
                const int df = ((o.face - U->face + 128) & 255) - 128;
                w = -(float)df * (2.0f * 3.14159265f / 256.0f);
            }
        }
        if (!g_raModule && V.m.type == "HARV") {
            /* Read the axle locations from this installed model, not an older
               Harvester design or a guessed generic wheelbase. */
            float sn, cs; facing_rot((float)evhc_face(o), &sn, &cs);
            float mean = 0.0f; int contacts = 0;
            for (size_t k = 0; k < V.part.size(); k++) if (V.part[k].kind == EVP_WHEEL) {
                const float x = V.part[k].a[0] * MODEL_SCALE, z = V.part[k].a[2] * MODEL_SCALE;
                mean += terrain_y(o.ex + x * cs + z * sn, o.ez - x * sn + z * cs);
                contacts++;
            }
            mean = contacts ? mean / (float)contacts : terrain_y(o.ex, o.ez);
            const float dx = o.ex - U->ex, dz = o.ez - U->ez;
            const bool reset = !U->have || dx * dx + dz * dz > 1.0f;
            vehicle_suspension_step(U->suspension, v, w,
                (U->trav[0] + U->trav[1]) * 0.5f, mean - terrain_y(o.ex, o.ez), reset);
        }
        U->v = v;
        U->w = w;
        const float g = V.gauge;
        U->trav[1] += v - w * g * 0.5f;
        U->trav[0] += v + w * g * 0.5f;
        /* THE STEER, as the viewer's: (right - left) / 2v of full lock, eased so a one-tick
           facing step does not flick the wheels */
        float want = 0.0f;
        if (fabsf(w) > 1e-6f) {
            want = (fabsf(v) > 1e-4f) ? (w * g) / (2.0f * fabsf(v)) : (w > 0 ? 1.0f : -1.0f);
            if (want > 1.0f) want = 1.0f;
            if (want < -1.0f) want = -1.0f;
        }
        U->turn += (want - U->turn) * 0.35f;
        U->ex = o.ex; U->ez = o.ez;
        U->face = o.face;
        U->td = evhc_turret_delta(V, o);
        U->have = true;
        /* THE ROTORS: idling on the ground at the cartridge's landed rate (half, and a
           little under: the blades are seen there), up to speed as the craft lifts, over
           about a second each way; the blur disc comes up over the first third of the
           climb and goes as the craft settles. */
        if (V.rotors) {
            const float rw = (o.kind == K_AIRCRAFT && o.alt > 0) ? 1.0f : 0.35f;
            U->rate = ev_ease(U->rate, rw, 0.045f);
            U->spin += U->rate / 15.0f;
            float dw = o.kind == K_AIRCRAFT ? (float)o.alt / 8.0f : 0.0f;
            if (dw > 1.0f) dw = 1.0f;
            U->disc = ev_ease(U->disc, dw, 0.08f);
        } else {
            U->spin += 1.0f / 15.0f;
        }
        /* THE ORCA'S DUCTS: tilted forward with its speed at flight level (90 degrees at
           the engine's fast speed, 0.156 cells a tick), upright while it hovers, lands or
           takes off, eased at 90 degrees a second */
        {
            float want = 0.0f;
            if (o.kind == K_AIRCRAFT && o.alt >= 24) {
                const float sp = sqrtf(U->v * U->v) / 0.15625f;
                want = 90.0f * (sp > 1.0f ? 1.0f : sp);
            }
            U->duct = ev_ease(U->duct, want, 6.0f);
        }
        /* THE LAUNCHER: lowered to drive, raised to fire, at its modelled rest otherwise */
        {
            float want = 18.7f;
            if (o.driving || o.navset) want = 0.0f;
            else if (o.tar >= 0) want = 40.0f;
            U->elev = ev_ease(U->elev, want, 2.5f);
        }
        /* DOORS AND RAMPS */
        for (size_t k = 0; k < V.part.size(); k++) {
            const EvhcPart& p = V.part[k];
            if (p.kind != EVP_HINGE) continue;
            if (p.driver == EVD_APC_DOOR || p.driver == EVD_TRAN_RAMP || p.driver == EVD_LST_BOW) {
                const float step = p.driver == EVD_APC_DOOR ? 0.1f
                                 : p.driver == EVD_TRAN_RAMP ? 1.0f / 15.0f : 1.0f / 20.0f;
                U->door = ev_ease(U->door, evhc_door_want(V, o, p.driver), step);
                break;
            }
        }
        /* THE LANDING GEAR (Red Alert's aircraft that land): it follows the altitude,
           eased so that no step of the engine's moves it more than a sixth of its swing
           (a craft put down somewhere new swings its gear rather than snapping it) */
        if (V.gear && (g_raModule || V.gunRa)) {
            U->gear = ev_ease(U->gear, evhc_gear_want(o), 1.0f / 6.0f);
            U->gearAlt = o.alt;
        }
        /* THE HARVESTER'S CLAWS: raised whenever it is not harvesting, lowered while it
           harvests, by the four tests the cartridge's own arm clip opens on (harvesting,
           the facing settled, no NavCom, not driving: object_anim_t's harvester gate), so
           the claws come down exactly when the clip starts to sweep them. One phase, 0
           lowered .. 1 raised, runs linearly over the change's seconds (the lift part's
           a7) and turns back wherever it stands if the harvest stops or starts again
           part way; the lift, the rams and the lower jaw are each a function of it
           (evhc_claw_lift, evhc_claw_jaw). A harvester first seen takes its pose at once.
           Docked, it is in limbo and keeps the pose it arrived in (raised). */
        if (V.liftPart >= 0) {
            const EvhcPart& lp = V.part[V.liftPart];
            const bool harv = o.harv && !o.rotating && !o.navset && !o.driving;
            const float want = harv ? 0.0f : 1.0f;
            if (!U->clawSet) { U->claw = want; U->clawSet = true; }
            U->clawP = U->claw;
            U->clawHarv = harv;
            const float sec = lp.a[7] > 0.05f ? lp.a[7] : 0.8f;
            U->claw = ev_ease(U->claw, want, 1.0f / (sec * 15.0f));
        }
        /* RED ALERT'S ORE TRUCK: the scoop and the dump body follow the frame of the 1996
           animation the engine is showing (the brain's doing= 1 while it lifts ore, 2 while
           it dumps, dostage= that animation's frame), each eased on the tick so a frame's
           step is a swing and not a jump. The part's own numbers (the baker's, from the
           export's frames) say which frames raise the scoop and lower it, and over which
           the body rises and then tips. Red Alert only: a Tiberian Dawn file carries none
           of these drivers and none is driven outside the module. */
        U->scoopP = U->scoop; U->liftP = U->lift; U->tipP = U->tip;
        U->erectP = U->erect;
        U->oreDoing = g_raModule ? o.doing : -1;
        U->oreFrame = g_raModule ? o.dostage : -1;
        for (size_t k = 0; g_raModule && k < V.part.size(); k++) {
            const EvhcPart& p = V.part[k];
            if (p.kind != EVP_HINGE) continue;
            const float f = (float)o.dostage;
            if (p.driver == EVD_ORE_SCOOP) {
                /* a8..a9 the frames it rises over, a10..a11 those it comes down over */
                float want = 0.0f;
                if (o.doing == 1) {
                    if (f <= p.a[9])
                        want = p.a[9] > p.a[8] ? (f - p.a[8]) / (p.a[9] - p.a[8]) : 1.0f;
                    else
                        want = p.a[11] > p.a[10] ? (p.a[11] - f) / (p.a[11] - p.a[10]) : 0.0f;
                    want = want < 0.0f ? 0.0f : want > 1.0f ? 1.0f : want;
                }
                U->scoop = ev_ease(U->scoop, want, 0.34f);
            } else if (p.driver == EVD_ORE_DUMP) {
                /* a8 the frame the rams are up by, a9..a10 the frames it tips over */
                float wl = 0.0f, wt = 0.0f;
                if (o.doing == 2) {
                    wl = p.a[8] > 0.0f ? f / p.a[8] : 1.0f;
                    wt = p.a[10] > p.a[9] ? (f - p.a[9]) / (p.a[10] - p.a[9]) : 0.0f;
                    wl = wl < 0.0f ? 0.0f : wl > 1.0f ? 1.0f : wl;
                    wt = wt < 0.0f ? 0.0f : wt > 1.0f ? 1.0f : wt;
                }
                U->lift = ev_ease(U->lift, wl, 0.25f);
                U->tip = ev_ease(U->tip, wt, 0.2f);
            } else if (p.driver == EVD_V2_ERECTOR) {
                /* RED ALERT'S V2 ROCKET, its firing: the launch section (the erector with the
                   rocket, the rams extending) pivots up to its firing lift while the engine
                   says the launcher stands to fire with a rocket on the rail (doing= 3, ammo=
                   not 0), the rocket leaves when the engine fires, and the empty section
                   pivots back down to rest while it reloads; the rocket is back on the rail
                   when the engine's reload puts it there (ammo= 1), not before.
                   THE RAISE IS DONE BY THE SHOT, and the shot never waits for it: dostage=
                   is the ticks before the engine will fire (its turn onto the target, or
                   with the rail empty the reload still to run), so the section rises over
                   eight ticks, faster when the engine will fire sooner, and is at the top on
                   the last tick before the shot. A V2 that keeps its target through the
                   reload raises the empty section in the reload's last eight ticks, so the
                   rocket is back on a raised rail and leaves at once, as the engine fires it
                   the moment it is loaded. Down over a second. Each move is drawn eased (the
                   pose). */
                const int shotIn = (o.doing == 3 && o.dostage > 0) ? o.dostage : 0;
                const bool loaded = o.ammo != 0;
                const float want = (o.doing == 3 && (loaded || shotIn <= EVHC_V2_RAISE))
                                   ? 1.0f : 0.0f;
                float rate = 1.0f / 15.0f;
                if (want > U->erect) {
                    const float need = (1.0f - U->erect) / (float)(shotIn > 0 ? shotIn : 1);
                    rate = need > 1.0f / (float)EVHC_V2_RAISE ? need : 1.0f / (float)EVHC_V2_RAISE;
                }
                U->erect = ev_ease(U->erect, want, rate);
                U->v2FireIn = o.doing == 3 ? o.dostage : -1;
            }
        }
        /* THE ORE TRUCK'S LOAD fills its bed as the engine's pips rise (7 pips, one per four
           bales: Pip_Count), eased so each pip is a heap growing over half a second, not a
           step; while it dumps the load pours out as the body tips, and the engine's pips
           go to 0 at the end of the dump. A brain or unit without pips says -1: full. */
        if (V.loadPart >= 0 && g_raModule) {
            float want = (o.maxpips > 0 && o.pips >= 0)
                       ? (float)(o.pips < o.maxpips ? o.pips : o.maxpips) / (float)o.maxpips : 1.0f;
            if (o.doing == 2) want *= 1.0f - U->tip;
            U->fillWant = want;
            if (!U->fillSet) { U->fill = want; U->fillSet = true; }
            U->fillP = U->fill;
            U->fill = ev_ease(U->fill, want, want < U->fill ? 1.0f / 12.0f : 1.0f / 45.0f);
        }
        if (g_raModule) evhc_lst_step(o, V, U, frame);
        /* THE LAUNCH, the tick the engine says the rail is empty (evhc_v2_launch) */
        if (g_raModule && U->v2Ammo > 0 && o.ammo == 0)
            evhc_v2_launch(o, m, U, frame);
        U->v2Doing = g_raModule ? o.doing : -1;
        U->v2Ammo = g_raModule ? o.ammo : -1;
        U->tick = frame;
    }
    /* units no longer in the dump: their entries go (a death has already taken what it
       needed from them, in the vanish sweep) */
    for (std::map<int, EvhcUnit>::iterator it = g_evhcUnit.begin(); it != g_evhcUnit.end(); ) {
        if (!it->second.seen) g_evhcUnit.erase(it++);
        else ++it;
    }
    /* THE SHOTS: a muzzle anim born this tick on a unit this system draws */
    static std::set<int> raShotsPrev;
    std::set<int> raShotsNow;
    for (size_t a = 0; rule && a < g_efxAnims.size(); a++) {
        const EfxAnim& an = g_efxAnims[a];
        if (an.attref < 0) continue;
        if (g_raModule) {
            /* RED ALERT numbers its anims its own way, so the recipe table (Tiberian Dawn's
               AnimType order), and the effects' bookkeeping keyed on it, cannot name them.
               Its two muzzle anims are known by name instead, the cannon's GUNFIRE
               (ANIM_MUZZLE_FLASH) and the machine gun's MINIGUN (ANIM_GUN_N..NE), the
               weapons' Anim= in its RULES.INI, and one is newborn when the last tick
               stepped here did not have it */
            const int gun = !strcmp(an.name, "GUNFIRE") ? 1 : !strcmp(an.name, "MINIGUN") ? 2 : 0;
            if (!gun) continue;
            const int key = (gun << 16) | (an.id & 0xFFFF);
            raShotsNow.insert(key);
            if (raShotsPrev.count(key)) continue;
        } else {
            const int r = efx_recipe_index(an.type);
            if (r < 0) continue;
            const char* nm = EFX_RECIPE[r].name;
            if (!nm || (strcmp(nm, "MUZZLE_FLASH") != 0 && strncmp(nm, "GUN_", 4) != 0)) continue;
            std::map<int, EfxLiveAnim>::const_iterator la =
                g_efxAnimLive.find((an.type << 16) | (an.id & 0xFFFF));
            if (la == g_efxAnimLive.end() || la->second.bornFrame != frame) continue;
        }
        const ObjKind k = efx_att_objkind(an.attkind);
        if (!evhc_kind(k)) continue;
        evhc_note_fire((int)k * 1000000 + an.attref, frame);
    }
    if (g_raModule) raShotsPrev.swap(raShotsNow);
    evhc_v2_launch_step(frame);
    evhc_ssml_step(frame);
    evhc_wreck_step(frame);
    fflush(stdout);
}

/* A shot: the next barrel in turn kicks (a twin gun fires its barrels alternately, as the
   engine's two-shooters do, one shot and one muzzle anim each). */
void evhc_note_fire(int key, int frame)
{
    std::map<int, EvhcUnit>::iterator it = g_evhcUnit.find(key);
    if (it == g_evhcUnit.end()) return;
    EvhcUnit& U = it->second;
    const EvhcModel& V = g_evhc[U.model];
    const int nb = V.nbarrel > 0 ? (V.nbarrel > 4 ? 4 : V.nbarrel) : 1;
    /* A TWIN GUN'S BARRELS TAKE TURNS, the left first. The engine does pick a side per
       shot (its second-shot flag, techno.cpp Fire_At), but the Mammoth's missiles flip the
       same flag in the same tick as the cannon, so the flag the tick leaves behind names no
       barrel: measured, it read the same after every cannon shot of a force-fire. The
       barrel that kicks is therefore ours, alternating per muzzle flash. */
    const int b = U.shots % nb;
    U.fire[b] = frame;
    U.shots++;
    printf("EVHC|fire|key=%d|type=%s|barrel=%d|frame=%d\n", key, U.type, b, frame);
}

float evhc_recoil(const EvhcUnit* U, const EvhcPart& p, float now)
{
    if (!U) return 0.0f;
    const int b = (int)p.a[8];
    if (b < 0 || b > 3) return 0.0f;
    const float t = (now - (float)U->fire[b]) / 15.0f;
    const int count = p.driver > 0 ? p.driver : 1;
    float off = 0.0f;
    for (int n = 0; n < count; n++) {
        const float k = evhc_kick_curve(t - (float)n * p.a[11], p.a[6], p.a[10], p.a[7]);
        if (k > off) off = k;
    }
    return off;
}

/* A TRANSPORT'S RAMP RESTS WHERE IT MEETS THE GROUND. Off a beach the surface a ramp swings
   down onto rises (the shallows and the sand, terrain_y), and the ramp's full swing would
   put its far end into it; it stops instead where its far edge first meets the surface,
   lying on the beach. The far edge is the ramp piece's corners farthest from its hinge
   line (the farthest one and the two ends of that edge along the hinge), swung in steps
   of two degrees; the raft as it will lie (the facing it is turning to, `face`), without
   its swell, so the rest does not tremble with the waves. At open sea the full swing
   clears the water and is kept. */
float evhc_lst_rest(const SimObject& o, const EvhcModel& V, int pi, int face)
{
    const EvhcPart& p = V.part[pi];
    const float full = p.a[6];
    const EbldSet& S = V.m.set[EBS_INTACT];
    if (p.piece < 0 || p.piece >= (int)S.piece.size()) return full;
    const EbldPiece& Pc = S.piece[p.piece];
    const float* c = p.a;
    const float* k = p.a + 3;
    /* the far edge: the farthest corner from the hinge line, and of the corners nearly as
       far, the two lying farthest each way along the hinge */
    float rmax = 0.0f, far3[3][3];
    int have = 0;
    for (int pass = 0; pass < 2; pass++) {
        float lo = 1e9f, hi = -1e9f;
        for (int t = Pc.tri0; t < Pc.tri0 + Pc.ntri && t < (int)S.tri.size(); t++)
            for (int j = 0; j < 3; j++) {
                const EbldVert& v = S.tri[t].v[j];
                const float d[3] = { v.x - c[0], v.y - c[1], v.z - c[2] };
                const float al = d[0] * k[0] + d[1] * k[1] + d[2] * k[2];
                const float q[3] = { d[0] - al * k[0], d[1] - al * k[1], d[2] - al * k[2] };
                const float r = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
                if (pass == 0) {
                    if (r > rmax) {
                        rmax = r;
                        far3[0][0] = v.x; far3[0][1] = v.y; far3[0][2] = v.z;
                        have = 1;
                    }
                } else if (r >= 0.95f * rmax) {
                    if (al < lo) { lo = al; far3[1][0] = v.x; far3[1][1] = v.y; far3[1][2] = v.z; }
                    if (al > hi) { hi = al; far3[2][0] = v.x; far3[2][1] = v.y; far3[2][2] = v.z; }
                    have = 3;
                }
            }
    }
    if (!have) return full;
    float rs, rc;
    SimObject at = o;
    at.face = face;
    facing_rot(evhc_face(at), &rs, &rc);
    const float base = terrain_y(o.wx, o.wz) + alt_lift(o) + o.ylift;
    float rest = full;
    for (float ang = 60.0f; ang <= full; ang += 2.0f) {
        float M[12];
        ebld_pivot_matrix(c, k, ang * (3.14159265f / 180.0f), M);
        bool touch = false;
        for (int j = 0; j < have && !touch; j++) {
            const float* v = far3[j];
            const float lx = M[0] * v[0] + M[1] * v[1] + M[2] * v[2] + M[3];
            const float ly = M[4] * v[0] + M[5] * v[1] + M[6] * v[2] + M[7];
            const float lz = M[8] * v[0] + M[9] * v[1] + M[10] * v[2] + M[11];
            const float wx = o.wx + (lx * rc + lz * rs) * MODEL_SCALE;
            const float wz = o.wz + (-lx * rs + lz * rc) * MODEL_SCALE;
            const float wy = base + ly * MODEL_SCALE;
            if (wy < terrain_y(wx, wz)) touch = true;
        }
        if (touch) { rest = ang - 2.0f; break; }
    }
    return rest < full ? rest : full;
}

/* RED ALERT'S TRANSPORT, ITS RAMPS. The engine opens its door to take passengers aboard and
   to put them ashore (VesselClass::LST_Open_Door, Open_Door(5, 6): the door's stages 0 to
   4 five ticks apart, standing open at 4, the frame the 1996 art draws fully open) and
   closes it after; the brain's door= is -1 shut, 0 closing, 1 + the stage while it opens
   or stands open. The four ramps follow the 1996 frames 1 to 4 of that door, each ramp's
   angle fitted to each frame's outline: the far ramp first (the one facing away from the
   camera, north, when the door began to open), the two side ramps next, the near one
   last; standing open all four lie on the water. The ramps move through each stage over
   its five ticks rather than jumping at its start, and closing plays the table backwards
   on the engine's own five ticks a stage. Each ramp eases toward its angle at up to 24
   degrees a tick, and goes no farther than where it rests on the ground (evhc_lst_rest). */
void evhc_lst_step(const SimObject& o, const EvhcModel& V, EvhcUnit* U, int frame)
{
    int idx[4], n = 0;
    for (size_t k = 0; k < V.part.size() && n < 4; k++)
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_RA_RAMP) idx[n++] = (int)k;
    for (int r = 0; r < 4; r++) U->rampP[r] = U->ramp[r];
    U->lstFace = evhc_face(o);
    if (!n) return;
    /* the 1996 frames 0 to 4, degrees open: far, sides, near (-1: the ramp's full swing,
       lying on the water) */
    static const float TABLE[5][3] = { { 0, 0, 0 }, { 50, 0, 0 }, { 100, 119, 0 },
                                       { 160, 167, 0 }, { -1, -1, -1 } };
    const int door = o.doorstage;
    if (door >= 1 && U->lstDoor < 1) {
        /* the far ramp: the one whose hinge will face most nearly north once the raft lies
           where it is turning to. The engine opens the door while the hull is still turning
           to the shore; for a vessel with no turret the brain's tface= is the facing its
           hull is turning to. */
        float best = -2.0f;
        int bi = 0;
        float rs, rc;
        SimObject at = o;
        if (o.tface >= 0) at.face = o.tface;
        facing_rot(evhc_face(at), &rs, &rc);
        for (int r = 0; r < n; r++) {
            const float* c = V.part[idx[r]].a;
            const float wz = -c[0] * rs + c[2] * rc;
            const float l = sqrtf(c[0] * c[0] + c[2] * c[2]);
            const float north = l > 1e-6f ? -wz / l : 0.0f;
            if (north > best) { best = north; bi = r; }
        }
        U->lstFar = bi;
    }
    if (door == 0 && U->lstDoor != 0) U->lstClose = frame;
    if (door >= 1 && door != U->lstDoor) U->lstStageAt = frame;
    U->lstDoor = door;
    float stage = 0.0f;
    if (door >= 1) {
        stage = (float)(door - 1);
        if (door < 5) stage += fminf(1.0f, (float)(frame - U->lstStageAt) / 5.0f);
    } else if (door == 0)
        stage = 4.0f - (float)(frame - U->lstClose) / 5.0f;
    if (stage < 0.0f) stage = 0.0f;
    if (stage > 4.0f) stage = 4.0f;
    const int s0 = (int)floorf(stage), s1 = s0 < 4 ? s0 + 1 : 4;
    const float f = stage - (float)s0;
    /* the near ramp is the one opposite the far one: the ramp whose hinge is farthest
       from the far one's */
    const float* fc = V.part[idx[U->lstFar]].a;
    int nearR = U->lstFar;
    float most = -1.0f;
    for (int r = 0; r < n; r++) {
        const float* c = V.part[idx[r]].a;
        const float d2 = (c[0] - fc[0]) * (c[0] - fc[0]) + (c[2] - fc[2]) * (c[2] - fc[2]);
        if (d2 > most) { most = d2; nearR = r; }
    }
    for (int r = 0; r < n; r++) {
        const float full = door == -1 ? 0.0f
                         : evhc_lst_rest(o, V, idx[r], o.tface >= 0 ? o.tface : o.face);
        const int col = r == U->lstFar ? 0 : r == nearR ? 2 : 1;
        const float a0 = TABLE[s0][col] < 0.0f ? full : fminf(TABLE[s0][col], full);
        const float a1 = TABLE[s1][col] < 0.0f ? full : fminf(TABLE[s1][col], full);
        float want = a0 + (a1 - a0) * f;
        if (door == -1) want = 0.0f;
        /* closing, a ramp only rises: the raft turning away as it closes moves where each
           ramp would rest, and a ramp opening farther while the door shuts reads wrong */
        if (door == 0 && want > U->ramp[r]) want = U->ramp[r];
        U->ramp[r] = ev_ease(U->ramp[r], want, 24.0f);
    }
}

void evhc_v2_ram(const EvhcModel& V, const EvhcPart& p, const EvhcPose& P, float* L)
{
    ev_ident(L);
    const EvhcPart* er = NULL;
    for (size_t k = 0; k < V.part.size(); k++)
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_V2_ERECTOR) er = &V.part[k];
    if (!er) return;
    const float lift = (er->a[6] * P.erect - er->a[7]) * (3.14159265f / 180.0f);
    evhc_ram_follow(p, *er, lift, p.driver == EVD_V2_ROD, L);
}

/* A RAM THAT FOLLOWS A LIFT: the V2's erector rams and the Harvester's lift rams. `er` is
   the hinge it follows, `lift` its angle (radians); p's a8..a10 the point its eye is pinned
   to on the lifted part at rest, a0..a2 its own fixed pin, a3..a5 the axis it turns about.
   The cylinder (the barrel) turns about its pin onto where the point has gone; the rod,
   riding it, slides out along it by how much farther the point now is from the pin. */
void evhc_ram_follow(const EvhcPart& p, const EvhcPart& er, float lift, bool rod,
                            float* L)
{
    ev_ident(L);
    float E[12];
    ebld_pivot_matrix(er.a, er.a + 3, lift, E);
    const float* eye0 = p.a + 8;
    float eye[3];
    ev_apply(E, eye0, eye);
    const float* pin = p.a;
    const float* k = p.a + 3;
    float d0[3], d1[3];
    for (int i = 0; i < 3; i++) { d0[i] = eye0[i] - pin[i]; d1[i] = eye[i] - pin[i]; }
    /* across the ram's axis: the turn is about it */
    const float k0 = d0[0] * k[0] + d0[1] * k[1] + d0[2] * k[2];
    const float k1 = d1[0] * k[0] + d1[1] * k[1] + d1[2] * k[2];
    float a0[3], a1[3];
    for (int i = 0; i < 3; i++) { a0[i] = d0[i] - k0 * k[i]; a1[i] = d1[i] - k1 * k[i]; }
    const float cx = a0[1] * a1[2] - a0[2] * a1[1];
    const float cy = a0[2] * a1[0] - a0[0] * a1[2];
    const float cz = a0[0] * a1[1] - a0[1] * a1[0];
    const float turn = atan2f(cx * k[0] + cy * k[1] + cz * k[2],
                              a0[0] * a1[0] + a0[1] * a1[1] + a0[2] * a1[2]);
    if (!rod) {
        ebld_pivot_matrix(pin, k, turn, L);
        return;
    }
    const float l0 = sqrtf(d0[0] * d0[0] + d0[1] * d0[1] + d0[2] * d0[2]);
    const float l1 = sqrtf(d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2]);
    if (l0 < 1e-6f) return;
    const float slide = (l1 - l0) / l0;
    L[3] = d0[0] * slide; L[7] = d0[1] * slide; L[11] = d0[2] * slide;
}

void evhc_part_local(const EvhcModel& V, const EvhcPart& p, const EvhcPose& P,
                            const EvhcUnit* U, float* L)
{
    ev_ident(L);
    const float* c = p.a;
    const float* ax = p.a + 3;
    switch (p.kind) {
    case EVP_TURRET: {
        /* (a6: the bearing a second turret's guns rest at, 256ths from the bow: turned that
           much less, so it points along the one turret facing, as the 1996 Cruiser draws
           both its turrets) */
        const float ang = -((float)P.td - p.a[6]) * (2.0f * 3.14159265f / 256.0f);
        ev_yaw_about(c[0], c[2], ang, L);
        break;
    }
    case EVP_SPIN: {
        double turns = (double)P.t / 15.0 * (double)p.a[6] / 60.0;
        turns -= floor(turns);
        const float ph = (float)(turns * 2.0 * 3.14159265358979);
        const float ang = (p.a[7] > 0.0f) ? -p.a[7] * (3.14159265f / 180.0f) * sinf(ph) : -ph;
        ebld_pivot_matrix(c, ax, ang, L);
        break;
    }
    case EVP_ROTOR: {
        double turns = (double)P.spin * (double)p.a[6] / 60.0;
        turns -= floor(turns);
        ebld_pivot_matrix(c, ax, -(float)(turns * 2.0 * 3.14159265358979), L);
        break;
    }
    case EVP_WHEEL: {
        const int side = p.side == 0 ? 0 : 1;
        const float r = p.a[6] > 1.0f ? p.a[6] * MODEL_SCALE : 0.05f;
        const float roll = P.trav[side] / r;
        float R1[12], R2[12];
        ebld_pivot_matrix(c, ax, roll, R1);
        if (p.a[7] > 0.0f) {
            const float up[3] = { 0.0f, 1.0f, 0.0f };
            ebld_pivot_matrix(c, up, p.a[7] * (3.14159265f / 180.0f) * P.turn, R2);
            ev_mul(R2, R1, L);
        } else {
            memcpy(L, R1, sizeof R1);
        }
        break;
    }
    case EVP_HINGE: {
        float ang = 0.0f;
        switch (p.driver) {
        case EVD_APC_DOOR: case EVD_TRAN_RAMP: case EVD_LST_BOW:
            ang = p.a[6] * P.door; break;
        case EVD_ELEVATION: ang = P.elev - p.a[7]; break;
        case EVD_DUCT:      ang = P.duct; break;
        case EVD_ORE_SCOOP: ang = g_raModule ? p.a[6] * P.scoop : 0.0f; break;
        case EVD_ORE_DUMP:  ang = g_raModule ? p.a[6] * P.tip : 0.0f; break;
        /* the V2's erector to its firing lift, eased (P.erect is drawn eased already) */
        case EVD_V2_ERECTOR: ang = g_raModule ? p.a[6] * P.erect - p.a[7] : 0.0f; break;
        case EVD_RA_RAMP: {
            /* the Transport's ramp, its angle by its order among the model's ramps */
            int r = 0;
            for (size_t k = 0; k < V.part.size() && &V.part[k] != &p; k++)
                if (V.part[k].driver == EVD_RA_RAMP) r++;
            ang = (g_raModule && r < 4) ? P.ramp[r] : 0.0f;
            break;
        }
        case EVD_V2_RAM: case EVD_V2_ROD:
            /* AN ERECTOR RAM FOLLOWS THE ERECTOR: its rod's eye stays on the point of the
               erector it is pinned to (a8..a10 at rest), so the cylinder turns about its
               own pin onto where that point has gone and the rod slides out by the
               distance it has grown; worked out at every lift, not interpolated */
            if (g_raModule) evhc_v2_ram(V, p, P, L);
            ang = 0.0f;
            break;
        /* RED ALERT'S LANDING GEAR: each leg and door swings its full stowing angle (a6)
           about its own hinge as the gear goes up, all together, eased at both ends */
        case EVD_GEAR: ang = (g_raModule || V.gunRa) ? p.a[6] * evhc_ease01(P.gear) : 0.0f; break;
        /* THE HARVESTER: the claws' lift (its booms; the jaws ride it), the mouth's lower
           jaw, and the lift rams following the booms' pins as the V2's follow its erector */
        case EVD_HARV_LIFT: ang = evhc_claw_lift(p, P.claw); break;
        /* the hoop and its arms about the pins on the cab's rear shoulder corners, swung
           forward over the cab in the Refinery's dock (evhc_dock_draw, THE HOOP) */
        case EVD_HARV_HOOP: ang = p.a[6] * P.hoop; break;
        case EVD_HARV_JAW:  ang = evhc_claw_jaw(p, P.claw); break;
        /* THE ORE TRUCK'S LOAD, heaped as high as the bed is full: the modelled heap
           (floor to just over the rim) squashed toward the bed's floor, so the lumps and
           rocks keep their order and nothing goes under the floor or through a wall */
        case EVD_ORE_LOAD:
            if (g_raModule && P.fill < 1.0f) {
                const float k = P.fill > 0.0f ? P.fill : 0.0f;
                L[5] = k;
                L[7] = V.loadFloor * (1.0f - k);
            }
            ang = 0.0f;
            break;
        case EVD_HARV_RAM: case EVD_HARV_ROD:
            if (V.liftPart >= 0 && P.claw >= 0.0f)
                evhc_ram_follow(p, V.part[V.liftPart],
                                evhc_claw_lift(V.part[V.liftPart], P.claw) * (3.14159265f / 180.0f),
                                p.driver == EVD_HARV_ROD, L);
            ang = 0.0f;
            break;
        default:            ang = 0.0f; break;
        }
        if (ang != 0.0f) ebld_pivot_matrix(c, ax, ang * (3.14159265f / 180.0f), L);
        /* THE DUMP BODY RISES ON ITS RAMS FIRST (a7, pack units up), then tips about the
           hinge where it stands once risen: the rise goes in before the turn */
        if (p.driver == EVD_ORE_DUMP && g_raModule && P.lift > 0.0f) {
            const float up = p.a[7] * P.lift;
            L[3] += L[1] * up; L[7] += L[5] * up; L[11] += L[9] * up;
        }
        break;
    }
    case EVP_CLIP:
        if (P.clipT >= 0.0f) evhc_anim_mat(P.cartMi, (int)p.a[9], P.clipT, L, NULL);
        break;
    case EVP_RECOIL: {
        const float k = evhc_recoil(U, p, P.t);
        L[3] = -ax[0] * k; L[7] = -ax[1] * k; L[11] = -ax[2] * k;
        break;
    }
    default:
        break;
    }
    (void)V;
}

/* Every part's matrix, parents first (the file orders them so). */
void evhc_pose_all(const EvhcModel& V, const EvhcPose& P, const EvhcUnit* U,
                          std::vector<float>& mats)
{
    mats.assign(V.part.size() * 12, 0.0f);
    for (size_t k = 0; k < V.part.size(); k++) {
        float L[12];
        evhc_part_local(V, V.part[k], P, U, L);
        const int par = V.part[k].parent;
        if (par >= 0) ev_mul(&mats[par * 12], L, &mats[k * 12]);
        else memcpy(&mats[k * 12], L, sizeof L);
    }
    if (!g_raModule && V.m.type == "HARV") {
        /* An extra matrix is the static hull's pose. Keep the file and its part
           hierarchy intact; apply the body transform only after resolving parents. */
        float body[12], pitch[12], roll[12];
        float seat[3] = { 0, 0, 0 }; int contacts = 0;
        for (size_t k = 0; k < V.part.size(); k++) if (V.part[k].kind == EVP_WHEEL) {
            for (int c = 0; c < 3; c++) seat[c] += V.part[k].a[c];
            contacts++;
        }
        if (contacts) for (int c = 0; c < 3; c++) seat[c] /= (float)contacts;
        const float ax[3] = { 1, 0, 0 }, az[3] = { 0, 0, 1 };
        ebld_pivot_matrix(seat, ax, P.suspension[1], pitch);
        ebld_pivot_matrix(seat, az, P.suspension[2], roll);
        ev_mul(roll, pitch, body); body[7] += P.suspension[0] / MODEL_SCALE;
        for (size_t k = 0; k < V.part.size(); k++)
            if (!evhc_contact_part(V, (int)k)) ev_mul(body, &mats[k * 12], &mats[k * 12]);
        mats.insert(mats.end(), body, body + 12);
    }
}

void evhc_pose_of(const EvhcModel& V, const SimObject& o, const EvhcUnit* U,
                         EvhcPose& P)
{
    const float a = g_tickAlpha;
    memset(&P, 0, sizeof P);
    if (U && evhc_suspension_vehicle(o) && g_evhcHarvSuspOn && o.ylift <= 0.0f)
        for (int k = 0; k < 3; k++) P.suspension[k] = U->suspension.previous[k]
            + (U->suspension.value[k] - U->suspension.previous[k]) * a;
    /* Limit chassis compression at the model's actual axle mounts. This is a
       conservative .012-cell animation stop, not a change to authored geometry. */
    float longitudinal = 0.0f, lateral = 0.0f;
    for (size_t k = 0; k < V.part.size(); k++) if (V.part[k].kind == EVP_WHEEL) {
        longitudinal = fmaxf(longitudinal, fabsf(V.part[k].a[2]) * MODEL_SCALE);
        lateral = fmaxf(lateral, fabsf(V.part[k].a[0]) * MODEL_SCALE);
    }
    const float compression = -P.suspension[0] + fabsf(P.suspension[1]) * longitudinal
                               + fabsf(P.suspension[2]) * lateral;
    if (compression > 0.012f)
        for (int k = 0; k < 3; k++) P.suspension[k] *= 0.012f / compression;
    P.td = evhc_draw_turret_delta(V, o);
    P.t = engine_time();
    P.cartMi = mesh_for(o);
    P.clipT = (P.cartMi >= 0) ? object_anim_t(P.cartMi, o) : -1.0f;
    P.air = o.kind == K_AIRCRAFT && o.alt > 0;
    /* the ore load shows while the truck carries ore: the engine's pips are its load (a
       brain or a unit without them says -1, and the load shows) */
    P.load = !(g_raModule && o.maxpips > 0 && o.pips == 0);
    /* and the bed is drawn as full as it is (the tick's fill, eased; full without one) */
    P.fill = 1.0f;
    if (U && U->fillSet && V.loadPart >= 0 && g_raModule) {
        P.fill = U->fillP + (U->fill - U->fillP) * a;
        P.load = P.fill > 0.004f;
    }
    /* the V2's rocket is on the rail unless the engine says it carries none (ammo= 0, from
       the launch until it reloads; a brain without the field says -1, and it shows) */
    P.ammo = o.ammo < 0 ? 2 : o.ammo;
    P.rocket = !((g_raModule || V.gunRa) && o.ammo == 0);
    P.claw = -1.0f;
    if (U && V.liftPart >= 0 && g_evhcHarvLiftOn)
        P.claw = U->clawP + (U->claw - U->clawP) * a;
    if (U) {
        for (int s = 0; s < 2; s++) P.trav[s] = U->travP[s] + (U->trav[s] - U->travP[s]) * a;
        P.turn = U->turnP + (U->turn - U->turnP) * a;
        P.spin = U->spinP + (U->spin - U->spinP) * a;
        P.disc = U->disc;
        P.duct = U->ductP + (U->duct - U->ductP) * a;
        P.elev = U->elevP + (U->elev - U->elevP) * a;
        P.door = U->doorP + (U->door - U->doorP) * a;
        P.scoop = U->scoopP + (U->scoop - U->scoopP) * a;
        P.lift = U->liftP + (U->lift - U->liftP) * a;
        P.tip = U->tipP + (U->tip - U->tipP) * a;
        for (int r = 0; r < 4; r++) P.ramp[r] = U->rampP[r] + (U->ramp[r] - U->rampP[r]) * a;
        /* eased: each move of the launch section starts and ends slowly */
        const float e = U->erectP + (U->erect - U->erectP) * a;
        P.erect = e * e * (3.0f - 2.0f * e);
        P.gear = U->gearP + (U->gear - U->gearP) * a;
    } else {
        P.gear = evhc_gear_want(o);
        P.elev = 18.7f;
        P.spin = P.t / 15.0f * 0.35f;
        P.disc = (o.kind == K_AIRCRAFT && o.alt > 0) ? 1.0f : 0.0f;
    }
}

/* ================================================================================
 * THE DRAW
 * ============================================================================== */
/* THE UV HOOK for one piece: a belt's scroll and a wheel flipbook's frame, both from the
   side's travel. The scroll is -(travel / pitch) mod 1 on the pack's v-down coordinate
   (the viewer adds +(travel / pitch) to its v-up one); the frame is floor(travel / loop *
   frames) mod frames of the grid x grid sheet, row-major from the top, as the remastered
   buildings' flipbooks are addressed. `frame` takes the frame for the dump. */
void evhc_uv(const EvhcModel& V, const EvhcPart& p, int texIdx, const EvhcPose& P,
                    int* frame)
{
    const int side = p.side == 0 ? 0 : 1;
    const float trav = P.trav[side];
    if (p.kind == EVP_BELT) {
        const float pitch = p.a[6] * MODEL_SCALE;
        float s = pitch > 1e-5f ? trav / pitch : 0.0f;
        s -= floorf(s);
        g_meshUVScaleU = g_meshUVScaleV = 1.0f;
        g_meshUVOffU = 0.0f;
        g_meshUVOffV = -s;
        return;
    }
    if (p.kind == EVP_WFLIP && texIdx >= 0 && texIdx < (int)V.m.tex.size()) {
        const EbldTex& T = V.m.tex[texIdx];
        const float loop = p.a[6] * MODEL_SCALE;
        const int n = T.frames > 0 ? T.frames : 1;
        int f = loop > 1e-5f ? (int)floorf(trav / loop * (float)n) : 0;
        f %= n;
        if (f < 0) f += n;
        if (frame) *frame = f;
        const int grid = T.grid > 0 ? T.grid : 1;
        g_meshUVScaleU = g_meshUVScaleV = 1.0f / (float)grid;
        g_meshUVOffU = (float)(f % grid) / (float)grid;
        g_meshUVOffV = (float)(f / grid) / (float)grid;
    }
}

/* Whether a piece shows now: an aircraft's blades on the ground and its blur disc in the
   air (the disc's opacity is set by the caller). */
bool evhc_piece_shows(const EvhcModel& V, int pi, const EvhcPose& P)
{
    if (pi < 0) return true;
    const EvhcPart& p = V.part[pi];
    /* the Ore Truck's load, shown only while it carries ore (Red Alert's pips) */
    if (p.kind == EVP_HINGE && p.driver == EVD_ORE_LOAD) return P.load;
    /* the V2's rocket, shown while it is loaded (Red Alert's ammo) */
    if (p.kind == EVP_HINGE && p.driver == EVD_V2_ROCKET) return P.rocket;
    if (p.kind == EVP_HINGE && p.driver == EVD_SSML_ROUND) return P.ammo > p.side;
    if (p.kind != EVP_ROTOR) return true;
    if (p.flags & EVF_DISC) return P.disc > 0.01f;
    /* The authored Orca adds a translucent streak disc OVER its fan assembly.
       Its texture leaves the spinner clear, and the part also contains that hub.
       Removing the part makes both the hub and the blade underlay disappear.
       Keep the authored underlay; the larger helicopter rotors retain their
       existing blades-to-disc transition. No texture or geometry changes. */
    if (V.m.type == "ORCA") return true;
    return !(V.discs && P.disc >= 0.5f);
}

long g_evhcGhosts = 0;

float evhc_dive(const EvhcModel& V, const SimObject& o)
{
    if (V.m.param.size() < (size_t)EVQ_N_DIVE || o.cloak == 0) return 0.0f;
    const float* q = &V.m.param[EVQ_DIVE_AWASH];
    float u = (float)o.cstage / 38.0f;
    u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
    if (o.cloak == 2) u = 1.0f;
    else if (o.cloak == 3) u = 1.0f - u;           /* (the stage counts back toward seen) */
    const float x = u * 3.0f;
    if (x <= 1.0f) return q[0] * x;
    if (x <= 2.0f) return q[0] + (q[1] - q[0]) * (x - 1.0f);
    return q[1] + (q[2] - q[1]) * (x - 2.0f);
}

/* Opaque sun depth: conservative bounds of the current vehicle pose. Union the current articulated local
   boxes, then turn that conservative union into the current pass, never the camera.
   The full CPU draw remains the independent rejection witness. */
int actor_depth_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_ACTOR_DEPTH_CULL");
        if(p)return !strcmp(p,"verify")?2:!strcmp(p,"1")?1:0;
#if defined(__APPLE__) || defined(_WIN32)
        return 1; /* Native paired late battles improve on both supported platforms. */
#else
        return 0;
#endif
    }();return mode;
}

unsigned long long g_actorDepthOffers=0,g_actorDepthRejected=0,g_actorDepthRefused=0;

bool actor_depth_outside(const EvhcModel& V,int model,const EvhcPose& P,
        const std::vector<float>& mats,const EvhcDraw& D) {
    if(!actor_depth_mode() || !g_meshSunDepth || !g_m3CasterDepth || D.pass!=MODE_OPAQUE
        || g_meshBakePass || g_meshShadowPass || g_meshNrmOut || g_meshFragmentCollect
        || g_meshGroundPerVertex || g_meshFillY<1.0e38f || debug_meshes_on()
        || g_meshFlash || g_meshAlphaScale!=255 || g_meshUVScaleU!=1.0f || g_meshUVScaleV!=1.0f
        || g_meshUVOffU!=0.0f || g_meshUVOffV!=0.0f
        || !g_fx.enabled || g_meshBatchEditor || !mesh_perf_switch("OPENCNC3D_MESH_GPU")
        || !grass_buf_load())return false;
    g_actorDepthOffers++;
    if(D.mi<0 || D.mi>=(int)g_pack.mesh.size())return false;
    const PackMesh& mesh=g_pack.mesh[D.mi];const EbldSet& S=V.m.set[EBS_INTACT];
    const auto& ranges=V.m.rng[EBM_INTACT];
    if(mesh.gpuDeformed || !mesh.sway.empty() || mesh.animFrames>0 || V.m.type=="BARL"
        || ranges.size()!=S.piece.size()*EBR || V.partOf.size()!=S.piece.size()
        || S.piece.size()>4096 || !mesh_perf_switch("OPENCNC3D_ACTOR_DEPTH_SOURCE_OK")) {
        g_actorDepthRefused++;return false;
    }
    ActorDepthSource* source=NULL;
    try {
        auto found=g_actorDepthSources.find(model);
        if(found==g_actorDepthSources.end()) {
            if(g_actorDepthSources.size()>=256 || !mesh_perf_switch("OPENCNC3D_ACTOR_DEPTH_ALLOC_OK")) {
                g_actorDepthRefused++;return false;
            }
            found=g_actorDepthSources.emplace(model,ActorDepthSource()).first;
        }
        ActorDepthSource& B=found->second;
        if(B.pack!=g_evhcPackSerial || B.data!=mesh.tris.data() || B.count!=mesh.tris.size()
            || B.pieces.size()!=S.piece.size()) {
            B.pack=-1;
            /* Dispose obsolete metadata before replacement; charge retained capacities,
               not only logical size. Refusal leaves the original drawing path active. */
            std::vector<ActorDepthBox>().swap(B.pieces);
            const size_t cap=4u*1024u*1024u;
            size_t used=0;
            for(const auto& item:g_actorDepthSources)
                used+=item.second.pieces.capacity()*sizeof(ActorDepthBox);
            if(used>cap || S.piece.size()>(cap-used)/sizeof(ActorDepthBox)
                || !mesh_perf_switch("OPENCNC3D_ACTOR_DEPTH_BUDGET_OK")) {
                g_actorDepthRefused++;return false;
            }
            std::vector<ActorDepthBox> replacement(S.piece.size());
            if(replacement.capacity()>(cap-used)/sizeof(ActorDepthBox)) {
                g_actorDepthRefused++;return false;
            }
            B.pieces.swap(replacement);
            for(size_t k=0;k<S.piece.size();k++) {
                const int first=ranges[k*EBR+EBR_A],last=ranges[k*EBR+EBR_B];
                if(first<0 || last<first || (size_t)last>mesh.tris.size())return false;
                ActorDepthBox& b=B.pieces[k];
                for(int t=first;t<last;t++)if(mesh.tris[t].mode==MODE_OPAQUE)
                    for(int c=0;c<3;c++) {
                        const PackVert& v=mesh.tris[t].v[c];const float p[3]={v.x,v.y,v.z};
                        for(int a=0;a<3;a++) {
                            if(!(p[a]>=-1.0e8f && p[a]<=1.0e8f))return false;
                            if(!b.valid)b.lo[a]=b.hi[a]=p[a];
                            else{b.lo[a]=std::min(b.lo[a],p[a]);b.hi[a]=std::max(b.hi[a],p[a]);}
                        }
                        b.valid=true;
                    }
            }
            B.data=mesh.tris.data();B.count=mesh.tris.size();B.pack=g_evhcPackSerial;
        }
        source=&B;
    }catch(const std::bad_alloc&){g_actorDepthRefused++;return false;}
    ActorDepthBox local;float magnitude=1.0f;
    for(size_t k=0;k<source->pieces.size();k++) {
        const ActorDepthBox& b=source->pieces[k];
        if(!b.valid || !evhc_piece_shows(V,V.partOf[k],P))continue;
        const float* M=evhc_piece_pose(V,mats,(int)k);
        if(M && ev_is_ident(M))M=NULL;
        float c[3],e[3];
        for(int a=0;a<3;a++){c[a]=(b.lo[a]+b.hi[a])*0.5f;e[a]=(b.hi[a]-b.lo[a])*0.5f;}
        for(int a=0;a<3;a++) {
            const float centre=M?M[a*4]*c[0]+M[a*4+1]*c[1]+M[a*4+2]*c[2]+M[a*4+3]:c[a];
            const float extent=M?fabsf(M[a*4])*e[0]+fabsf(M[a*4+1])*e[1]+fabsf(M[a*4+2])*e[2]:e[a];
            const float lo=centre-extent,hi=centre+extent;
            if(!(lo>=-1.0e12f && hi<=1.0e12f))return false;
            if(!local.valid){local.lo[a]=lo;local.hi[a]=hi;}
            else{local.lo[a]=std::min(local.lo[a],lo);local.hi[a]=std::max(local.hi[a],hi);}
            float errorScale=0.0f;
            for(int j=0;j<3;j++) {
                const float radius=std::max(fabsf(b.lo[j]),fabsf(b.hi[j]));
                errorScale+=radius*(M?fabsf(M[a*4+j]):(j==a?1.0f:0.0f));
            }
            if(M)errorScale+=fabsf(M[a*4+3]);
            magnitude=std::max(magnitude,errorScale*fabsf(MODEL_SCALE));
        }
        local.valid=true;
    }
    if(!local.valid)return false;
    float ground=terrain_y(D.x,D.z),lift=D.lift;float rs,rc,wax,waz;
    /* a racer's lift and anchor height, as draw_mesh takes them (rally_mod.h) */
    if(g_rlyDraw&&D.wob!=WOBBLE_NONE)rly_draw_at(D.x,D.z,&lift,&ground);
    facing_rot(D.face,&rs,&rc);mesh_wobble(D.wob,D.x,D.z,&wax,&waz);
    const float wsx=sinf(wax),wcx=cosf(wax),wsz=sinf(waz),wcz=cosf(waz);
    ActorDepthBox world;
    for(int corner=0;corner<8;corner++) {
        const float vx=corner&1?local.hi[0]:local.lo[0],vy=corner&2?local.hi[1]:local.lo[1],vz=corner&4?local.hi[2]:local.lo[2];
        const float mx=vx*rc+vz*rs,mz=-vx*rs+vz*rc;
        float p[3];
        if(D.wob!=WOBBLE_NONE) {
            const float lx=mx*MODEL_SCALE,ly=vy*MODEL_SCALE+lift,lz=mz*MODEL_SCALE;
            const float y1=ly*wcx-lz*wsx,z1=ly*wsx+lz*wcx;
            const float x2=lx*wcz-y1*wsz,y2=lx*wsz+y1*wcz;
            p[0]=D.x+x2;p[1]=y2+ground;p[2]=D.z+z1;
        }else{p[0]=D.x+mx*MODEL_SCALE;p[1]=vy*MODEL_SCALE+lift+ground;p[2]=D.z+mz*MODEL_SCALE;}
        for(int a=0;a<3;a++) {
            if(!(p[a]>=-1.0e12f && p[a]<=1.0e12f))return false;
            magnitude=std::max(magnitude,fabsf(p[a]));
            if(!world.valid)world.lo[a]=world.hi[a]=p[a];
            else{world.lo[a]=std::min(world.lo[a],p[a]);world.hi[a]=std::max(world.hi[a],p[a]);}
        }
        world.valid=true;
    }
    /* Outward arithmetic margin includes cancellation in source/posed boxes. */
    const float pad=std::max(0.01f,magnitude*1.0e-5f);
    for(int a=0;a<3;a++){world.lo[a]-=pad;world.hi[a]+=pad;}
    return mesh_box_outside(world.lo,world.hi)||fx_recv_object_outside(world.lo,world.hi);
}

bool evhc_draw_object(const SimObject& o, int pass)
{
    const int m = evhc_for(o);
    if (m < 0) return false;
    EvhcModel& V = g_evhc[m];
    /* no ground-shadow triangles: a vehicle's plate is the cartridge's own quad, drawn by
       type elsewhere, whatever model stands over it */
    if (pass == MODE_SHADOW) return true;
    /* a cloaking vehicle under the light pass, on its share of the pixels (CloakScreen,
       cnc_eyes.cpp), and marked see-through in the normal target (EvhcGhostClass) */
    const CloakScreen cloakScreen(o, pass);
    const EvhcGhostClass ghostClass(cloakScreen.on && g_evhcNrmPass);
    if (!evhc_resident(V, false)) return false;
    /* off this pass's view in a pass that only draws (aux_object_outside); room above for
       an aircraft's flight and a rider's lift */
    if (aux_object_outside(o.wx, o.wz, 4.0f, 16.0f)) return true;
    /* A PASS THE MODEL HAS NO TRIANGLE OF (most have no cut-out, many nothing
       translucent): answered with nothing, before the pose is worked out, which every
       piece's draw would then only have thrown away */
    if (pass != MODE_OPAQUE && pass >= 0 && pass < 32
        && !(g_pack.mesh[V.m.mesh[EBM_INTACT]].modeMask & (1u << pass)))
        return true;
    const EbldModel& M = V.m;
    const EbldSet& S = M.set[EBS_INTACT];
    const std::vector<int>& rg = M.rng[EBM_INTACT];
    std::map<int, EvhcUnit>::iterator ui = g_evhcUnit.find(smooth_key(o));
    EvhcUnit* U = (ui != g_evhcUnit.end() && ui->second.model == m) ? &ui->second : NULL;
    if (o.ylift > 0.0f) U = NULL;               /* a rider's copy: posed at rest */
    EvhcPose P;
    evhc_pose_of(V, o, U, P);
    std::vector<float> mats;
    evhc_pose_all(V, P, U, mats);
    EvhcDraw D;
    D.mi = M.mesh[EBM_INTACT]; D.face = evhc_draw_face(o); D.pass = pass; D.house = mesh_house(o);
    D.wob = wobble_of(o); D.x = o.wx; D.z = o.wz; D.lift = alt_lift(o) + o.ylift;
    /* (a submarine diving or surfacing: lowered through the sea) */
    const float dive = evhc_dive(V, o);
    D.lift -= dive;
    const bool depthOutside=actor_depth_outside(V,m,P,mats,D);
    if(depthOutside){g_actorDepthRejected++;if(actor_depth_mode()==1)return true;}
    ActorDepthWitness witness(depthOutside);
    ShipWaterCut waterCut(o);
    MeshArrayScope arrays(evhc_array_scope_enabled());
    const bool colour = (pass == MODE_OPAQUE || pass == MODE_CUTOUT || pass == MODE_XLU)
                        && !ebld_aux_pass();
    if (pass == MODE_OPAQUE && colour) {
        V.drawn++;
        if (U) { U->drawnNow = true; U->dDive = dive; U->dCloak = o.cloak; U->dCstage = o.cstage; }
    }
    if (pass == MODE_OPAQUE && colour) g_meshWobX = g_meshWobZ = -9.0f;
    g_meshFlash = g_flashOn && o.blush != 0;
    int dframe[2] = { -1, -1 };
    /* THE NORMAL TARGET'S OPAQUE PASS reads no texture and no alpha, so the pieces that
       stand where the model put them (no matrix: the hull, a turret at rest, the belts and
       wheel flipbooks, whose motion is only in their texture) go down as one draw where
       their runs meet; each draw costs more than its triangles here. */
    const bool merge = g_evhcNrmPass && pass == MODE_OPAQUE;
    /* a caller's alpha for the whole model (a cloaking vehicle's see-through translucent
       parts, cloak_draw_ghosts), under each piece's own */
    const unsigned char baseAlpha = g_meshAlphaScale;
    int ma = -1, mb = -1;
    for (size_t k = 0; k < S.piece.size(); k++) {
        const int* r = &rg[k * EBR];
        const int r0 = r[EBR_A], r1 = r[EBR_B];
        if (r1 <= r0) continue;
        const int pi = V.partOf[k];
        if (!evhc_piece_shows(V, pi, P)) continue;
        const float* Mx = evhc_piece_pose(V, mats, (int)k);
        if (Mx && ev_is_ident(Mx)) Mx = NULL;
        if (merge && !Mx) {
            if (ma >= 0 && r0 == mb) { mb = r1; continue; }
            if (ma >= 0) D.run(ma, mb, NULL);
            ma = r0; mb = r1;
            continue;
        }
        bool hook = false;
        unsigned char alpha = baseAlpha;
        if (pi >= 0) {
            const EvhcPart& p = V.part[pi];
            if (p.kind == EVP_BELT || p.kind == EVP_WFLIP) {
                int f = -1;
                evhc_uv(V, p, r[EBR_TEX], P, &f);
                if (f >= 0) dframe[p.side == 0 ? 0 : 1] = f;
                hook = true;
            }
            if (p.kind == EVP_ROTOR && (p.flags & EVF_DISC)) {
                float d = P.disc;
                if (d > 1.0f) d = 1.0f;
                alpha = (unsigned char)((float)baseAlpha * d + 0.5f);
                if (!colour && alpha < 128) continue;
            }
        }
        g_meshAlphaScale = alpha;
        D.run(r0, r1, Mx);
        g_meshAlphaScale = baseAlpha;
        if (hook) ebld_uv_clear();
    }
    if (ma >= 0) D.run(ma, mb, NULL);
    g_meshFlash = false;
    if (U && pass == MODE_OPAQUE && colour) {
        memcpy(U->dSuspension, P.suspension, sizeof U->dSuspension);
        U->dTur = P.td;
        U->dWob[0] = g_meshWobX; U->dWob[1] = g_meshWobZ;
        U->dTrav[0] = P.trav[0]; U->dTrav[1] = P.trav[1];
        U->dFrame[0] = dframe[0]; U->dFrame[1] = dframe[1];
        U->dTurn = P.turn;
        U->dRotor = P.spin;
        U->dDisc = P.disc;
        U->dDuct = P.duct; U->dElev = P.elev; U->dDoor = P.door;
        U->dClip = P.clipT;
        U->dErect = P.erect; U->dRocket = P.rocket;
        U->dClaw = P.claw;
        U->dGear = P.gear;
        float kick = 0.0f;
        for (size_t k = 0; k < V.part.size(); k++) {
            if (V.part[k].kind != EVP_RECOIL || V.part[k].a[6] <= 0.0f) continue;
            const float f = evhc_recoil(U, V.part[k], P.t) / V.part[k].a[6];
            if (f > kick) kick = f;
        }
        U->dKick = kick;
    }
    return true;
}

EVHCPFNBLENDCOLOR evhc_glBlendColor(void)
{
    static int tried = 0;
    static EVHCPFNBLENDCOLOR fn = 0;
    if (!tried) {
        tried = 1;
        void* q = SDL_GL_GetProcAddress("glBlendColor");
        if (!q) q = SDL_GL_GetProcAddress("glBlendColorEXT");
        fn = (EVHCPFNBLENDCOLOR)q;
        if (!fn)
            fprintf(stderr, "EVHC|dive|glBlendColor is not exported by this driver; a dived "
                            "submarine of the player's is not drawn faint through the sea\n");
    }
    return fn;
}

void evhc_draw_dived_ghosts(void)
{
    bool any = false;
    for (size_t i = 0; i < g_objects.size() && !any; i++) {
        const SimObject& o = g_objects[i];
        if (o.cloak != 2 || !g_playerHouse[0] || strcmp(o.house, g_playerHouse)) continue;
        const int m = evhc_for(o);
        any = m >= 0 && g_evhc[m].m.param.size() >= (size_t)EVQ_N_DIVE;
    }
    EVHCPFNBLENDCOLOR blendColor = any ? evhc_glBlendColor() : 0;
    if (!any || !blendColor) return;
    struct Each {
        void operator()(int pass) const
        {
            for (size_t i = 0; i < g_objects.size(); i++) {
                const SimObject& o = g_objects[i];
                if (o.cloak != 2 || !g_playerHouse[0] || strcmp(o.house, g_playerHouse)
                    || o.limbo || !evhc_ra_ready(o)) continue;
                const int m = evhc_for(o);
                if (m < 0 || g_evhc[m].m.param.size() < (size_t)EVQ_N_DIVE) continue;
                evhc_draw_object(o, pass);
                if (pass == MODE_OPAQUE) g_evhcGhosts++;
            }
        }
    } each;
    /* (no depth of its own: the frame's later passes read the depth the sea left, and a
       submarine's depth written there would shade the water over it; drawn over the sea
       whatever its depth, it shows through it) */
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    /* (a constant share of the model over the sea, whatever alpha the draw's own path
       writes: the model's pixels at 18%) */
    blendColor(0.0f, 0.0f, 0.0f, 0.18f);
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    g_meshTintR = 150; g_meshTintG = 195; g_meshTintB = 220;
    glEnable(GL_TEXTURE_2D);
    each(MODE_OPAQUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    g_meshTintR = g_meshTintG = g_meshTintB = 255;
    glDepthFunc(GL_LEQUAL);
    /* (back to the fading micro-pass's own state: blended, depth tested, no depth written) */
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* The docked harvester, drawn for the refinery `o` while its dock rig plays. True: drawn
   here, and the rig's own harvester must not be. */
bool evhc_dock_draw(const SimObject& o, int pass)
{
    if (o.kind != K_BUILDING || strcmp(o.type, "PROC") != 0 || !evhc_rule_now()) return false;
    const int m = evhc_model_of("HARV");
    if (m < 0) return false;
    EvhcModel& V = g_evhc[m];
    if (!V.rigOk) return false;
    float rigT = -1.0f;
    const int rig = procrig_for(o, &rigT);
    if (rig < 0) return false;
    if (pass == MODE_SHADOW) return true;
    if (!evhc_resident(V, false)) return false;
    const EbldSet& S = V.m.set[EBS_INTACT];
    const std::vector<int>& rg = V.m.rng[EBM_INTACT];
    float Dk[12];
    evhc_dock_matrix(V, Dk);
    EvhcPose P;
    memset(&P, 0, sizeof P);
    P.t = engine_time();
    P.clipT = -1.0f;
    P.cartMi = -1;
    /* THE CLAWS STAY AS THEY ARRIVE: raised (a harvester drives in, it does not harvest
       there), with the rams drawn in and the mouth's lower jaw shut */
    P.claw = (V.liftPart >= 0 && g_evhcHarvLiftOn) ? 1.0f : -1.0f;
    /* THE HOOP SWINGS BEFORE THE TANK TIPS, as in the 1995 Refinery's docking frames (12 and
       13: the hoop over the cab, then the tank up into the hall). The arm starts the rig at
       frame 10 (the refinery's stage 12, the first of the docking) and walks it to 80 by
       stage 19; it walks it back down on the way out (stage 24 at frame 50 to stage 28 at
       0). Over frames 10 to 20 the hoop swings forward (eased) with the tank held at its
       rest; over 20 to 80 the tank plays the cartridge's whole unload, its 0 to 80. On the
       way out the same frames run backward: the tank is down by frame 20 and the hoop swings
       back over 20 to 10. A model with no hoop plays the rig as it always did. */
    float tankT = rigT;
    if (V.hoopPart >= 0) {
        P.hoop = evhc_ease01((rigT - 10.0f) / 10.0f);
        tankT = rigT <= 20.0f ? 0.0f : (rigT - 20.0f) * (80.0f / 60.0f);
    }
    std::vector<float> mats;
    evhc_pose_all(V, P, NULL, mats);
    if (pass == MODE_OPAQUE && !ebld_aux_pass()) {
        V.rigDrawn++;
        V.rigLift = V.liftPart >= 0 ? evhc_claw_lift(V.part[V.liftPart], P.claw) : -1.0f;
        if (V.hoopPart >= 0) {
            V.rigHoop = P.hoop;
            V.rigTank = tankT;
            if (P.hoop > 0.0f && P.hoop < 1.0f) V.rigHoopMid++;
            if (tankT > 0.0f) { if (P.hoop >= 1.0f) V.rigHoopFull++; else V.rigHoopBad++; }
        }
    }
    for (size_t k = 0; k < S.piece.size(); k++) {
        const int* r = &rg[k * EBR];
        if (r[EBR_B] <= r[EBR_A]) continue;
        const int pi = V.partOf[k];
        const int rp = (k < V.rigPart.size() && V.rigPart[k] >= 0) ? V.rigPart[k] : 0;
        float A[12], T1[12], T2[12];
        bool vis = true;
        const bool tank = pi >= 0 && V.part[pi].kind == EVP_HINGE && V.part[pi].driver == EVD_HARV_HOPPER;
        evhc_anim_mat(rig, rp, tank ? tankT : rigT, A, &vis);
        if (!vis) continue;
        ev_mul(A, Dk, T1);
        /* the rig moves the hopper itself (its own part) and the arms that have no lift to
           ride (the rig's arm parts); every other part takes its pose inside the hull, the
           claws' lift and its rams and jaws included, and the hoop's swing */
        const bool rigs = pi >= 0 && ((V.part[pi].kind == EVP_CLIP && V.part[pi].parent < 0) || tank);
        if (pi >= 0 && !rigs)
            ev_mul(T1, &mats[pi * 12], T2);
        else
            memcpy(T2, T1, sizeof T1);
        draw_mesh(V.m.mesh[EBM_INTACT], o.wx, o.wz, -1, pass, 0, 0.0f, mesh_house(o), 1.0f,
                  0.0f, false, WOBBLE_NONE, -1.0f, T2, (size_t)r[EBR_A], (size_t)r[EBR_B]);
    }
    return true;
}
