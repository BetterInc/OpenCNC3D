/* eyes_mesh.cpp -- drawing one model.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

bool g_meshGroundPerVertex = false;
float g_meshAnchorX = 0.0f, g_meshAnchorZ = 0.0f, g_meshAnchorY = 0.0f;
int   g_meshFace  = -1;
float g_meshYawS  = 0.0f, g_meshYawC = 1.0f;
float g_meshWobX  = 0.0f, g_meshWobZ = 0.0f;
int   g_fanTex = -1;
float g_fanAngle = 0.0f;

/* HOW MANY TRIANGLES OF A BUILDING EXIST YET, from the engine's buildup fraction.
   Lifted out of draw_mesh so the renderer and the `stagepos` probe compute
   it from ONE implementation. Measuring this by counting pixels does not work: the
   building shares its screen space with terrain, scaffolding, the yard's own crane and
   whatever infantry walks past, and every one of those moves every frame. */
size_t build_tri_limit(const PackMesh& mesh, size_t ntris, float frac)
{
    size_t tri_limit = ntris;
    if (frac < 1.0f) {
        const int ns = (int)mesh.sections.size();
        if (ns > 1 && g_smoothMove) {
            /* SUB-SECTION REVEAL, and it is a DEVIATION, switched by "Smooth animations".
               The cartridge pops whole display-list sections in, which is what the branch
               below does and what this project shipped. the project owner reported
               it twice: "when certain buildings are being placed (like Power plants,
               Barracks etc), the animations are still not smooth but very choppy."
               A power plant has few enough sections that each pop is a visible lurch, and
               no amount of smoothing the STAGE fixes that -- it only moves when the lurch
               happens. This reveals partway INTO the next section instead, at triangle
               granularity, so the building assembles continuously in the display list's
               own order. Unticking the box restores the console's popping exactly. */
            const float kf = frac * (float)ns;
            int kw = (int)floorf(kf);
            if (kw < 1) kw = 1;              /* a placed building shows its first piece */
            if (kw >= ns) {
                tri_limit = ntris;
            } else {
                const float within = kf - (float)kw;
                const int lo = mesh.sections[kw];
                const int hi = (kw + 1 < ns) ? mesh.sections[kw + 1] : (int)ntris;
                float t = within;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                tri_limit = (size_t)((float)lo + t * (float)(hi - lo));
                if (tri_limit < 1) tri_limit = 1;
            }
        } else if (ns > 1) {
            int k = (int)ceilf(frac * (float)ns);
            if (k < 1) k = 1;
            if (k < ns)
                tri_limit = (size_t)mesh.sections[k];
        } else {
            /* no section data at all: a raw triangle prefix, still DL order */
            tri_limit = (size_t)ceilf(frac * (float)ntris);
            if (tri_limit < 1) tri_limit = 1;
        }
    }
    return tri_limit;
}

/* THE OBJECT SHROUD, ASKED ONCE FOR A WHOLE MESH WHEN THE ANSWER IS "NONE".
   draw_mesh darkens each vertex by shroud_env_at at that vertex's own ground position,
   and the map-edge rim keeps that lookup live even with the fog off, so a bilinear read
   per vertex per pass was being spent to subtract zero from almost every object. Every
   sample point is the RAW vertex turned by the facing and scaled, never the animated,
   tumbled or leaning one, so it lies within the mesh's own XZ reach of the anchor. When
   every shroud corner under that square is exactly 0, each lookup returns 1 to within a
   few ulp, the env byte rounds to 0 and the subtraction changes nothing, so skipping it
   is exact. Any nonzero corner, and anything this cannot bound, keeps the per-vertex
   path. */
float mesh_xz_reach(const PackMesh& m)
{
    if (m.xzReach < 0.0f) {
        float r2 = 0.0f;
        for (size_t i = 0; i < m.tris.size(); i++)
            for (int k = 0; k < 3; k++) {
                const PackVert& v = m.tris[i].v[k];
                const float d = v.x * v.x + v.z * v.z;
                if (d > r2) r2 = d;
            }
        m.xzReach = sqrtf(r2);
    }
    return m.xzReach;
}

bool mesh_shroud_clear(const PackMesh& m, float cx, float cz)
{
    /* shroud_vis_at's own answers of full visibility, which it gives before it reads
       a single corner */
    if (g_shroudEditorOff)
        return true;
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed))
        return true;
    /* A hundredth of a cell of slack is far more than the rounding in the turn, the
       scale and the add can move a sample point. */
    const float r = mesh_xz_reach(m) * fabsf(MODEL_SCALE) + 0.01f;
    const float x0f = cx - r, x1f = cx + r, z0f = cz - r, z1f = cz + r;
    if (!(x0f > -4096.0f && x1f < 4096.0f && z0f > -4096.0f && z1f < 4096.0f))
        return false;                              /* also refuses a NaN anchor */
    /* shroud_vis_at reads corners floor(x) and floor(x)+1 for a sample at x, clamped to
       the grid; clamping is monotone, so the clamped ends bound every corner it can read. */
    int x0 = (int)floorf(x0f), x1 = (int)floorf(x1f) + 1;
    int z0 = (int)floorf(z0f), z1 = (int)floorf(z1f) + 1;
    const int cw = g_shroudCornW - 1, ch = g_shroudCornH - 1;
    if (x0 < 0) x0 = 0; else if (x0 > cw) x0 = cw;
    if (x1 < 0) x1 = 0; else if (x1 > cw) x1 = cw;
    if (z0 < 0) z0 = 0; else if (z0 > ch) z0 = ch;
    if (z1 < 0) z1 = 0; else if (z1 > ch) z1 = ch;
    if ((x1 - x0 + 1) * (z1 - z0 + 1) > 256)
        return false;                              /* a mesh this wide samples per vertex */
    shroud_corners_sync();
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++)
            if (shroud_corner_a(x, z) != 0.0f)
                return false;
    return true;
}

/* THE SHROUD UNDER A MESH, AS A PART OF ITS BATCH KEY. A mesh the shroud touches is darkened
   vertex by vertex, and that darkening reads only the corners mesh_shroud_clear scans (the
   square its reach covers). It used to make the mesh uncacheable outright, so every piece of
   a building standing near unexplored ground (early in a mission, every building), or near
   the always-shrouded rim, was walked triangle by triangle in every pass of every frame: the
   sun's depth, the reflection, the normal target and the picture. Instead the corner values
   in that square are hashed into the key: the finished vertices are kept until the shroud
   under the mesh changes, and they are the same vertices, because the darkening reads
   nothing else. False when the square is too wide to sample this way, which is the old
   answer for such a mesh. The answer for a square is kept for the frame: every piece of a
   building asks about the same one in every pass. */
bool mesh_shroud_sig(const PackMesh& m, float cx, float cz, uint64_t* sig)
{
    *sig = 0;
    if (g_shroudEditorOff)
        return true;
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed))
        return true;
    const float r = mesh_xz_reach(m) * fabsf(MODEL_SCALE) + 0.01f;
    const float x0f = cx - r, x1f = cx + r, z0f = cz - r, z1f = cz + r;
    if (!(x0f > -4096.0f && x1f < 4096.0f && z0f > -4096.0f && z1f < 4096.0f))
        return false;
    int x0 = (int)floorf(x0f), x1 = (int)floorf(x1f) + 1;
    int z0 = (int)floorf(z0f), z1 = (int)floorf(z1f) + 1;
    const int cw = g_shroudCornW - 1, ch = g_shroudCornH - 1;
    if (x0 < 0) x0 = 0; else if (x0 > cw) x0 = cw;
    if (x1 < 0) x1 = 0; else if (x1 > cw) x1 = cw;
    if (z0 < 0) z0 = 0; else if (z0 > ch) z0 = ch;
    if (z1 < 0) z1 = 0; else if (z1 > ch) z1 = ch;
    if ((x1 - x0 + 1) * (z1 - z0 + 1) > 256)
        return false;
    /* The answer for a square holds until the corner field moves, so the memo is kept
       across frames and emptied when g_shroudFieldGen does (or, under
       OPENCNC3D_SHROUD_CACHE=0, every frame as before). The size cap only bounds a long
       game in which units wander over many squares while the shroud stands still. */
    static std::unordered_map<uint64_t, uint64_t> s_memo;
    static unsigned s_memoFrame = ~0u, s_memoField = 0;
    static int s_memoW = 0, s_memoH = 0;
    const int cache = shroud_cache_mode();
    if (cache == 0) {
        if (s_memoFrame != g_drawFrameSerial) { s_memo.clear(); s_memoFrame = g_drawFrameSerial; }
    } else {
        shroud_corners_sync();
        if (s_memoField != g_shroudFieldGen || s_memoW != g_shroudCornW || s_memoH != g_shroudCornH
            || s_memo.size() > 65536) {
            s_memo.clear();
            s_memoField = g_shroudFieldGen; s_memoW = g_shroudCornW; s_memoH = g_shroudCornH;
            g_shroudCache.sigReset++;
        }
    }
    const uint64_t square = ((uint64_t)(unsigned)x0 << 48) ^ ((uint64_t)(unsigned)z0 << 32)
                          ^ ((uint64_t)(unsigned)x1 << 16) ^ (uint64_t)(unsigned)z1;
    const auto known = s_memo.find(square);
    if (known != s_memo.end() && cache != 2) { *sig = known->second; return true; }
    shroud_corners_sync();
    uint64_t h = 1469598103934665603ull ^ square;         /* FNV-1a over the corners */
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            const float a = shroud_corner_a(x, z);
            uint32_t bits; memcpy(&bits, &a, 4);
            for (int b = 0; b < 4; b++) { h ^= (bits >> (8 * b)) & 0xffu; h *= 1099511628211ull; }
        }
    if (known != s_memo.end()) {          /* verify: the kept answer against this one */
        g_shroudCache.checks++;
        if (known->second != h) shroud_cache_mismatch("mesh shroud key", 1);
        *sig = known->second;
        return true;
    }
    s_memo[square] = h;
    *sig = h;
    return true;
}

bool mesh_wind_direct_positions(const PackMesh& mesh,size_t first,size_t last,int pass,
        size_t count,float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high)
{
    const size_t cap=16u*1024u*1024u/(3*sizeof(float));
    if(!count || count>cap || !mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT_ALLOC_OK"))return false;
    try {
        if(g_meshGeometryUpload.capacity()<count*3)std::vector<float>(count*3).swap(g_meshGeometryUpload);
        else g_meshGeometryUpload.resize(count*3);
    } catch(const std::bad_alloc&) {return false;}
    /* These frame settings stay fixed during a draw. Snapshot their exact original
       expressions once: writing position/bounds floats otherwise stops the compiler
       from proving that the global settings cannot alias the per-vertex outputs. */
    const float windX=1024.0f*sinf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
    const float windZ=-1024.0f*cosf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
    const float flutterScale=0.007f*g_fx.tree3d_flutter/0.07143f;
    float* const positions=g_meshGeometryUpload.data();
    const float fillY=g_meshFillY;
    float lowX=0,lowY=0,lowZ=0,highX=0,highY=0,highZ=0;
    size_t emitted=0;
    const auto publishBounds=[&]() {
        if(emitted) {
            low[0]=lowX;low[1]=lowY;low[2]=lowZ;
            high[0]=highX;high[1]=highY;high[2]=highZ;
        }
    };
    for(size_t triangle=first;triangle<last;triangle++) {
        const PackTri& tri=mesh.tris[triangle];
        if((int)tri.mode!=pass)continue;
        const float ybias=0.0f,snx=0.0f,snz=0.0f;
        for(size_t corner=0;corner<3;corner++) {
            if(emitted==count){publishBounds();return false;}
            const PackVert& vertex=tri.v[corner];
            float vx=vertex.x,vy=vertex.y,vz=vertex.z;
            if(swayLean>-1.0e30f && triangle*6<mesh.sway.size()) {
                const unsigned char* weights=&mesh.sway[triangle*6+corner*2];
                const float amount=swayLean*(float)weights[0]*(1.0f/255.0f);
                float up=-0.6f*amount*amount;
                if(weights[1] && mesh.swayPh.size()==mesh.sway.size()*2) {
                    const float* phase=&mesh.swayPh[triangle*12+corner*4];
                    up+=flutterScale*(float)weights[1]*(1.0f/255.0f)
                        *(swayA1*phase[1]+swayB1*phase[0]
                          +0.55f*(swayA2*phase[3]+swayB2*phase[2]));
                }
                vx+=windX*amount;
                vy+=1024.0f*up;
                vz+=windZ*amount;
            }
            if(vy>fillY)vy=fillY;
            /* The tree's fitted size/lean is the same immutable 3x4 transform the
               full path applies AFTER wind and fill, before model facing. Keep its
               exact expression order; every matrix float already belongs to both
               the attribute key and the geometric-pose key. */
            if (extraMat) {
                const float bx = extraMat[0] * vx + extraMat[1] * vy + extraMat[2]  * vz + extraMat[3];
                const float by = extraMat[4] * vx + extraMat[5] * vy + extraMat[6]  * vz + extraMat[7];
                const float bz = extraMat[8] * vx + extraMat[9] * vy + extraMat[10] * vz + extraMat[11];
                vx = bx; vy = by; vz = bz;
            }
            const float mx=vx*rc+vz*rs;
            const float mz=-vx*rs+vz*rc;
            const float wx=cx+mx*MODEL_SCALE+snx;
            const float wz=cz+mz*MODEL_SCALE+snz;
            float* position=&positions[emitted*3];
            position[0]=wx;position[1]=vy*MODEL_SCALE+ybias+ylift+ground;position[2]=wz;
            if(!emitted) {
                lowX=highX=position[0];lowY=highY=position[1];lowZ=highZ=position[2];
            } else {
                lowX=std::min(lowX,position[0]);highX=std::max(highX,position[0]);
                lowY=std::min(lowY,position[1]);highY=std::max(highY,position[1]);
                lowZ=std::min(lowZ,position[2]);highZ=std::max(highZ,position[2]);
            }
            emitted++;
        }
    }
    publishBounds();
    return emitted==count;
}

size_t mesh_wind_unique_hash(const MeshWindUniqueInput& input)
{
    uint32_t bits[8];memcpy(bits,&input,sizeof bits);
    uint64_t hash=1469598103934665603ull;
    for(uint32_t word:bits)hash=(hash^word)*1099511628211ull;
    hash^=hash>>33;hash*=0xff51afd7ed558ccdull;
    hash^=hash>>33;hash*=0xc4ceb9fe1a85ec53ull;
    hash^=hash>>33;
    return (size_t)hash;
}

bool mesh_wind_unique_prepare(const PackMesh& mesh,size_t first,size_t last,int pass,
                                     size_t count,MeshWindUniquePrepared& output)
{
    /* At most 8 MiB retained capacity plus a <=2 MiB transient index table.
       36 bytes/corner reserves both worst-case unique input and output index.
       Every count multiplication below is therefore bounded on 32-bit hosts. */
    const size_t cap=8u*1024u*1024u;
    if(!mesh_perf_switch("OPENCNC3D_MESH_WIND_UNIQUE_ALLOC_OK") || !count || count>cap/36u
        || first>last || last>mesh.tris.size() || mesh.sway.size()%6u)return false;
    size_t actual=0;
    for(size_t triangle=first;triangle<last;triangle++)
        if((int)mesh.tris[triangle].mode==pass)actual+=3;
    if(actual!=count)return false;
    try {
        MeshWindUniquePrepared prepared;
        prepared.unique.reserve(count);prepared.corners.reserve(count);
        size_t slots=1;while(slots<count*2u)slots*=2u;
        std::vector<uint32_t> table(slots,UINT32_MAX);
        for(size_t triangle=first;triangle<last;triangle++) {
            const PackTri& tri=mesh.tris[triangle];
            if((int)tri.mode!=pass)continue;
            for(size_t corner=0;corner<3;corner++) {
                MeshWindUniqueInput input={};
                const PackVert& vertex=tri.v[corner];
                input.position[0]=vertex.x;input.position[1]=vertex.y;input.position[2]=vertex.z;
                if(triangle*6<mesh.sway.size()) {
                    input.weighted=1;
                    const unsigned char* weights=&mesh.sway[triangle*6+corner*2];
                    input.weights[0]=weights[0];input.weights[1]=weights[1];
                    if(mesh.swayPh.size()==mesh.sway.size()*2) {
                        input.phased=1;
                        memcpy(input.phase,&mesh.swayPh[triangle*12+corner*4],sizeof input.phase);
                    }
                }
                size_t slot=mesh_wind_unique_hash(input)&(slots-1);
                while(table[slot]!=UINT32_MAX
                      && memcmp(&prepared.unique[table[slot]],&input,sizeof input))
                    slot=(slot+1)&(slots-1);
                if(table[slot]==UINT32_MAX) {
                    table[slot]=(uint32_t)prepared.unique.size();
                    prepared.unique.push_back(input);
                }
                prepared.corners.push_back(table[slot]);
            }
        }
        output.unique.swap(prepared.unique);output.corners.swap(prepared.corners);
        return true;
    } catch(const std::bad_alloc&) {return false;}
}

#include "mesh_wind_avx.h"
bool mesh_wind_unique_positions(const MeshWindUniquePrepared& prepared,size_t count,
        float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high)
{
    const size_t cap=16u*1024u*1024u/(3*sizeof(float));
    if(!count || count>cap || prepared.corners.size()!=count || prepared.unique.empty()
       || prepared.unique.size()>count
       || !mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT_ALLOC_OK"))return false;
    try {
        if(g_meshGeometryUpload.capacity()<count*3)std::vector<float>(count*3).swap(g_meshGeometryUpload);
        else g_meshGeometryUpload.resize(count*3);
        const size_t uniqueFloats=(prepared.unique.size()+7)/8*32;   /* four a corner, in eights: mesh_wind_avx */
        if(g_meshWindUniqueUpload.capacity()<uniqueFloats)
            std::vector<float>(uniqueFloats).swap(g_meshWindUniqueUpload);
        else g_meshWindUniqueUpload.resize(uniqueFloats);
    } catch(const std::bad_alloc&) {return false;}
    const float windX=1024.0f*sinf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
    const float windZ=-1024.0f*cosf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
    const float flutterScale=0.007f*g_fx.tree3d_flutter/0.07143f;
    const float fillY=g_meshFillY;
    float* const uniquePositions=g_meshWindUniqueUpload.data();
#if defined(__x86_64__) && defined(__GNUC__)
    if(mesh_wind_avx_on()) {
        const MeshWindAvxArgs args={cx,cz,rc,rs,ground,ylift,swayLean,swayA1,swayB1,swayA2,swayB2,
                                    windX,windZ,flutterScale,fillY,extraMat};
        mesh_wind_avx(prepared.unique.data(),prepared.unique.size(),args,uniquePositions,low,high);
        mesh_wind_avx_gather(uniquePositions,prepared.corners.data(),count,g_meshGeometryUpload.data());
        return true;
    }
#endif
    for(size_t i=0;i<prepared.unique.size();i++) {
        const MeshWindUniqueInput& input=prepared.unique[i];
        const float ybias=0.0f,snx=0.0f,snz=0.0f;
        float vx=input.position[0],vy=input.position[1],vz=input.position[2];
        if(swayLean>-1.0e30f && input.weighted) {
            const unsigned char* weights=input.weights;
            const float amount=swayLean*(float)weights[0]*(1.0f/255.0f);
            float up=-0.6f*amount*amount;
            if(weights[1] && input.phased) {
                const float* phase=input.phase;
                up+=flutterScale*(float)weights[1]*(1.0f/255.0f)
                    *(swayA1*phase[1]+swayB1*phase[0]
                      +0.55f*(swayA2*phase[3]+swayB2*phase[2]));
            }
            vx+=windX*amount;
            vy+=1024.0f*up;
            vz+=windZ*amount;
        }
        if(vy>fillY)vy=fillY;
        if(extraMat) {
            const float bx = extraMat[0] * vx + extraMat[1] * vy + extraMat[2]  * vz + extraMat[3];
            const float by = extraMat[4] * vx + extraMat[5] * vy + extraMat[6]  * vz + extraMat[7];
            const float bz = extraMat[8] * vx + extraMat[9] * vy + extraMat[10] * vz + extraMat[11];
            vx = bx; vy = by; vz = bz;
        }
        const float mx=vx*rc+vz*rs;
        const float mz=-vx*rs+vz*rc;
        const float wx=cx+mx*MODEL_SCALE+snx;
        const float wz=cz+mz*MODEL_SCALE+snz;
        float* position=&uniquePositions[i*3];
        position[0]=wx;position[1]=vy*MODEL_SCALE+ybias+ylift+ground;position[2]=wz;
    }
    float* const positions=g_meshGeometryUpload.data();
    float lowX=0,lowY=0,lowZ=0,highX=0,highY=0,highZ=0;
    /* THE BOX FROM THE UNIQUE CORNERS, THE SAME BITS. The unique inputs are kept in the
       order the corner walk first meets them, and a corner's position is a function of
       its input alone, so every corner repeats a value already met at its input's first
       occurrence. A running std::min/std::max keeps the earliest of equal values (+0 and
       -0 included) and never lets a later NaN in; the earliest corner holding the
       extreme is therefore a first occurrence, and the walk over the unique positions
       in that order ends on exactly the box the walk over every corner ends on. The
       copy out to the corners is then a plain gather, about two and a half corners for
       every unique one on the remastered trees. OPENCNC3D_MESH_WIND_UNIQUE_BOUNDS=0
       measures the box over every corner again. */
    if(mesh_perf_switch("OPENCNC3D_MESH_WIND_UNIQUE_BOUNDS")) {
        const size_t unique=prepared.unique.size();
        for(size_t i=0;i<unique;i++) {
            const float* position=&uniquePositions[i*3];
            if(!i) {
                lowX=highX=position[0];lowY=highY=position[1];lowZ=highZ=position[2];
            } else {
                lowX=std::min(lowX,position[0]);highX=std::max(highX,position[0]);
                lowY=std::min(lowY,position[1]);highY=std::max(highY,position[1]);
                lowZ=std::min(lowZ,position[2]);highZ=std::max(highZ,position[2]);
            }
        }
        const uint32_t* const corner=prepared.corners.data();
        for(size_t emitted=0;emitted<count;emitted++)
            memcpy(&positions[emitted*3],&uniquePositions[(size_t)corner[emitted]*3],3*sizeof(float));
    } else
    for(size_t emitted=0;emitted<count;emitted++) {
        float* position=&positions[emitted*3];
        const float* source=&uniquePositions[(size_t)prepared.corners[emitted]*3];
        memcpy(position,source,3*sizeof(float));
        if(!emitted) {
            lowX=highX=position[0];lowY=highY=position[1];lowZ=highZ=position[2];
        } else {
            lowX=std::min(lowX,position[0]);highX=std::max(highX,position[0]);
            lowY=std::min(lowY,position[1]);highY=std::max(highY,position[1]);
            lowZ=std::min(lowZ,position[2]);highZ=std::max(highZ,position[2]);
        }
    }
    low[0]=lowX;low[1]=lowY;low[2]=lowZ;
    high[0]=highX;high[1]=highY;high[2]=highZ;
    return true;
}

size_t g_meshWindUniqueBytes=0,g_meshWindUniqueEntries=0;
unsigned g_meshWindUniqueGeneration=0;
uint64_t g_meshWindUniqueClock=0;
int g_meshWindUniqueActive=-1;

unsigned long long g_meshWindUniqueCalls=0,g_meshWindUniqueOff=0,
    g_meshWindUniqueLinearCalls=0,g_meshWindUniqueFastCalls=0,
    g_meshWindUniqueDraws=0,g_meshWindUniqueCorners=0,g_meshWindUniqueInputs=0,
    g_meshWindUniqueHits=0,g_meshWindUniqueMisses=0,g_meshWindUniqueBuilds=0,g_meshWindUniqueFallbacks=0,
    g_meshWindUniqueVerified=0,g_meshWindUniqueMismatches=0,g_meshWindUniqueEvictions=0,
    g_meshWindUniqueClears=0;

void mesh_wind_unique_clear()
{
    if(g_meshWindUniqueEntries || g_meshWindUniqueUpload.capacity())++g_meshWindUniqueClears;
    mesh_wind_gpu_release();
    for(auto& entry:g_meshWindUniqueCache)entry=MeshWindUniqueEntry();
    std::vector<float>().swap(g_meshWindUniqueUpload);
    g_meshWindUniqueBytes=0;g_meshWindUniqueEntries=0;g_meshWindUniqueClock=0;
    g_meshWindUniqueGeneration=g_groundGen;
}

const MeshWindUniquePrepared* mesh_wind_unique_source(const PackMesh& mesh,
        size_t first,size_t last,int pass,size_t count)
{
    const size_t entryCap=8u*1024u*1024u,cacheCap=16u*1024u*1024u;
    const size_t tableBytes=sizeof g_meshWindUniqueCache;
    if(!count || count>entryCap/36u || first>last || last>mesh.tris.size())return NULL;
    if(g_meshWindUniqueGeneration!=g_groundGen)mesh_wind_unique_clear();
    const MeshWindUniqueKey key={{
        (uint64_t)(uintptr_t)&mesh,(uint64_t)(uintptr_t)mesh.tris.data(),mesh.tris.size(),
        (uint64_t)(uintptr_t)mesh.sway.data(),mesh.sway.size(),
        (uint64_t)(uintptr_t)mesh.swayPh.data(),mesh.swayPh.size(),
        first,last,(uint64_t)(unsigned)pass,count,mesh.gpuPoseRevision,g_groundGen,0}};
    uint64_t hash=1469598103934665603ull;
    for(uint64_t value:key.value)hash=(hash^value)*1099511628211ull;
    hash^=hash>>33;hash*=0xff51afd7ed558ccdull;
    hash^=hash>>33;hash*=0xc4ceb9fe1a85ec53ull;hash^=hash>>33;
    const size_t firstSlot=(size_t)(hash&31u)*4u;
    MeshWindUniqueEntry* target=&g_meshWindUniqueCache[firstSlot];
    for(size_t i=firstSlot;i<firstSlot+4;i++) {
        MeshWindUniqueEntry& entry=g_meshWindUniqueCache[i];
        if(entry.valid && !memcmp(&entry.key,&key,sizeof key)) {
            entry.used=++g_meshWindUniqueClock;++g_meshWindUniqueHits;
            return &entry.prepared;
        }
        if(!entry.valid || (target->valid && entry.used<target->used))target=&entry;
    }
    ++g_meshWindUniqueMisses;
    if(!mesh_perf_switch("OPENCNC3D_MESH_WIND_UNIQUE_ALLOC_OK"))return NULL;
    /* Reserve the worst retained capacity before allocating the new preparation.
       The transient hash is additionally bounded to 2 MiB, and draw scratch to
       12*(8 MiB/36) bytes. The existing shared output has its own 16 MiB cap. */
    const size_t wanted=count*36u;
    mesh_wind_unique_evict(*target);
    while(g_meshWindUniqueBytes+tableBytes+wanted>cacheCap) {
        MeshWindUniqueEntry* oldest=NULL;
        for(auto& entry:g_meshWindUniqueCache)
            if(entry.valid && (!oldest || entry.used<oldest->used))oldest=&entry;
        if(!oldest)return NULL;
        mesh_wind_unique_evict(*oldest);
    }
    MeshWindUniquePrepared prepared;
    if(!mesh_wind_unique_prepare(mesh,first,last,pass,count,prepared))return NULL;
    const size_t bytes=prepared.unique.capacity()*sizeof(MeshWindUniqueInput)
                      +prepared.corners.capacity()*sizeof(uint32_t);
    if(bytes>entryCap || g_meshWindUniqueBytes+tableBytes+bytes>cacheCap)return NULL;
    target->prepared.unique.swap(prepared.unique);target->prepared.corners.swap(prepared.corners);
    target->key=key;target->bytes=bytes;target->used=++g_meshWindUniqueClock;target->valid=true;
    g_meshWindUniqueBytes+=bytes;++g_meshWindUniqueEntries;++g_meshWindUniqueBuilds;
    return &target->prepared;
}

bool mesh_wind_positions_prepared(const PackMesh& mesh,size_t first,size_t last,int pass,
        size_t count,float cx,float cz,float rc,float rs,float ground,float ylift,
        float swayLean,float swayA1,float swayB1,float swayA2,float swayB2,
        const float* extraMat,float* low,float* high)
{
    ++g_meshWindUniqueCalls;
    const auto linear=[&]() {
        ++g_meshWindUniqueLinearCalls;
        return mesh_wind_direct_positions(mesh,first,last,pass,count,cx,cz,rc,rs,ground,ylift,
            swayLean,swayA1,swayB1,swayA2,swayB2,extraMat,low,high);
    };
    if(!mesh_wind_unique_enabled()) {++g_meshWindUniqueOff;return linear();}
    /* Preserve the old allocation-refusal and partial-count behavior through its
       original helper. Optional preparation cannot make a rejected draw vanish. */
    if(!mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT_ALLOC_OK")) {
        ++g_meshWindUniqueFallbacks;return linear();
    }
    const MeshWindUniquePrepared* prepared=mesh_wind_unique_source(mesh,first,last,pass,count);
    if(!prepared || !mesh_perf_switch("OPENCNC3D_MESH_WIND_UNIQUE_SCRATCH_OK")
       || !mesh_wind_unique_positions(*prepared,count,cx,cz,rc,rs,ground,ylift,
            swayLean,swayA1,swayB1,swayA2,swayB2,extraMat,low,high)) {
        ++g_meshWindUniqueFallbacks;return linear();
    }
    ++g_meshWindUniqueFastCalls;
    if(mesh_wind_unique_verify_enabled()) {
        try {
            const std::vector<float> expected=g_meshGeometryUpload;
            float expectedLow[3],expectedHigh[3];
            memcpy(expectedLow,low,sizeof expectedLow);memcpy(expectedHigh,high,sizeof expectedHigh);
            const bool accepted=linear();
            ++g_meshWindUniqueVerified;
            if(!accepted || expected.size()!=g_meshGeometryUpload.size()
                || memcmp(expected.data(),g_meshGeometryUpload.data(),expected.size()*sizeof(float))
                || memcmp(expectedLow,low,sizeof expectedLow)||memcmp(expectedHigh,high,sizeof expectedHigh)) {
                ++g_meshWindUniqueMismatches;
                fprintf(stderr,"MESHWINDUNIQUE|mismatch|pass=%d|count=%zu\n",pass,count);
                return accepted; /* The authoritative linear result is already installed. */
            }
        } catch(const std::bad_alloc&) {++g_meshWindUniqueFallbacks;return linear();}
    }
    ++g_meshWindUniqueDraws;g_meshWindUniqueCorners+=(unsigned long long)count;
    g_meshWindUniqueInputs+=(unsigned long long)prepared->unique.size();
    return true;
}

void mesh_wind_unique_dump()
{
    printf("MESHWINDUNIQUE|enabled=%d|calls=%llu|off=%llu|calls_linear=%llu|calls_unique=%llu"
           "|draws=%llu|corners=%llu|unique_inputs=%llu"
           "|hits=%llu|misses=%llu|builds=%llu|fallbacks=%llu|verified=%llu|mismatches=%llu|evictions=%llu"
           "|cache_bytes=%zu|cache_entries=%zu|scratch_bytes=%zu|clears=%llu\n",
           mesh_wind_unique_enabled()?1:0,g_meshWindUniqueCalls,g_meshWindUniqueOff,
           g_meshWindUniqueLinearCalls,g_meshWindUniqueFastCalls,
           g_meshWindUniqueDraws,g_meshWindUniqueCorners,g_meshWindUniqueInputs,g_meshWindUniqueHits,
           g_meshWindUniqueMisses,g_meshWindUniqueBuilds,g_meshWindUniqueFallbacks,g_meshWindUniqueVerified,g_meshWindUniqueMismatches,
           g_meshWindUniqueEvictions,g_meshWindUniqueBytes+sizeof g_meshWindUniqueCache,g_meshWindUniqueEntries,
           g_meshWindUniqueUpload.capacity()*sizeof(float),g_meshWindUniqueClears);
    fflush(stdout);
}

bool mesh_wind_direct_verify(const MeshBatch& output,const MeshBatchEntry& attributes,
                                    const float* low,const float* high)
{
    if(output.vertices.size()*3!=g_meshGeometryUpload.size()
        || output.entry.uv!=attributes.uv || output.entry.runs.size()!=attributes.runs.size()
        || memcmp(output.entry.lo,low,sizeof output.entry.lo)
        || memcmp(output.entry.hi,high,sizeof output.entry.hi))return false;
    for(size_t vertex=0;vertex<output.vertices.size();vertex++)
        if(memcmp(output.vertices[vertex].p,&g_meshGeometryUpload[vertex*3],3*sizeof(float)))return false;
    if(memcmp(output.current.uv,attributes.last.uv,sizeof output.current.uv)
        || memcmp(output.current.n,attributes.last.n,sizeof output.current.n)
        || memcmp(output.current.c,attributes.last.c,sizeof output.current.c))return false;
    for(size_t run=0;run<output.entry.runs.size();run++) {
        const MeshBatchRun& actual=output.entry.runs[run];
        const MeshBatchRun& cached=attributes.runs[run];
        if(actual.tex!=cached.tex || actual.wrap!=cached.wrap || actual.x2!=cached.x2
            || actual.first!=cached.first || actual.count!=cached.count)return false;
    }
    return true;
}

/* The bake drawn over the frame's shared pose: compare the full loop's own output with
   the positions the card holds for the pose and the colour/UV the kept store holds,
   byte for byte, together with the runs, the bounds and the last corner's attributes
   (which the draw leaves current). */
bool mesh_bake_share_verify(const MeshBatch& output,const MeshBatchEntry& attributes,
                                   const MeshGeometryPose& geometry)
{
    const size_t count=output.vertices.size();
    if(count!=geometry.gpuCount || count!=attributes.bytes/sizeof(MeshBatchAttributes)
        || output.entry.uv!=attributes.uv || output.entry.runs.size()!=attributes.runs.size()
        || !geometry.boundsValid
        || memcmp(output.entry.lo,geometry.lo,sizeof output.entry.lo)
        || memcmp(output.entry.hi,geometry.hi,sizeof output.entry.hi))return false;
    if(memcmp(output.current.uv,attributes.last.uv,sizeof output.current.uv)
        || memcmp(output.current.n,attributes.last.n,sizeof output.current.n)
        || memcmp(output.current.c,attributes.last.c,sizeof output.current.c))return false;
    for(size_t run=0;run<output.entry.runs.size();run++) {
        const MeshBatchRun& actual=output.entry.runs[run];
        const MeshBatchRun& cached=attributes.runs[run];
        if(actual.tex!=cached.tex || actual.wrap!=cached.wrap || actual.x2!=cached.x2
            || actual.first!=cached.first || actual.count!=cached.count)return false;
    }
    std::vector<float> positions(count*3);
    std::vector<MeshBatchAttributes> stored(count);
    if(!mesh_buffer_read(geometry.gpu,positions.size()*sizeof(float),positions.data())
        || !mesh_buffer_read(attributes.vbo,stored.size()*sizeof(MeshBatchAttributes),stored.data()))return false;
    for(size_t vertex=0;vertex<count;vertex++) {
        const MeshBatchVertex& v=output.vertices[vertex];
        if(memcmp(v.p,&positions[vertex*3],sizeof v.p) || memcmp(v.uv,stored[vertex].uv,sizeof v.uv)
            || memcmp(v.n,stored[vertex].n,sizeof v.n) || memcmp(v.c,stored[vertex].c,sizeof v.c))return false;
    }
    return true;
}

/* The opaque sun path emits exactly one untextured depth run. This verifier
   compares the direct positions to the original full loop before it uploads. */
bool mesh_wind_depth_verify(const MeshBatch& output,const float* low,const float* high)
{
    if(output.vertices.size()*3!=g_meshGeometryUpload.size() || output.entry.uv
        || output.entry.runs.size()!=1
        || memcmp(output.entry.lo,low,sizeof output.entry.lo)
        || memcmp(output.entry.hi,high,sizeof output.entry.hi))return false;
    const MeshBatchRun& run=output.entry.runs[0];
    if(run.tex!=-2 || run.wrap!=-1 || run.x2 || run.first!=0
        || run.count!=output.vertices.size())return false;
    for(size_t vertex=0;vertex<output.vertices.size();vertex++)
        if(memcmp(output.vertices[vertex].p,&g_meshGeometryUpload[vertex*3],3*sizeof(float)))return false;
    return true;
}

/* WHETHER A DRAW HOLDS A TRIANGLE THE WIND MOVES. The weights cover the first
   ceil(sway.size()/6) triangles (a tree's own); the cartridge shadow plate a remastered
   tree borrows is appended after them and carries none. A draw whose range starts past
   the weighted triangles, or whose pass is a mode none of them is drawn in, has every
   corner skipped by the per-corner weight test anyway, so it is drawn as the still piece
   it is: the same corners, kept instead of rebuilt with the wind's terms in its key
   every frame. */
bool mesh_sway_draw(const PackMesh& mesh, size_t triFirst, int pass)
{
    const size_t weighted = (mesh.sway.size() + 5) / 6;
    if (triFirst >= weighted) return false;
    if (pass < 0 || pass >= 31) return true;
    if (mesh.swayModes < 0) {
        int modes = 0;
        for (size_t i = 0; i < weighted && i < mesh.tris.size(); i++) {
            const int m = (int)mesh.tris[i].mode;
            modes |= (m >= 0 && m < 31) ? (1 << m) : 0x7fffffff;
        }
        mesh.swayModes = modes;
    }
    return ((mesh.swayModes >> pass) & 1) != 0;
}

/* Conservative whole-source box. Only immutable, unanimated source geometry
   reaches this helper; the caller retains material/current-attribute replay. */
bool mesh_source_outside(const PackMesh& mesh,float cx,float cz,
        float ground,float ylift,float rc,float rs,const float* extra,
        bool wob,float wsx,float wcx,float wsz,float wcz,float* lo,float* hi,
        const float* sourceLo,const float* sourceHi) {
    if(!sourceLo) {
    if(!mesh.rigidBoundsReady || mesh.rigidBoundsData!=mesh.tris.data()
        || mesh.rigidBoundsCount!=mesh.tris.size() || mesh.rigidBoundsRevision!=mesh.gpuPoseRevision) {
        mesh.rigidBoundsReady=true;mesh.rigidBoundsFinite=!mesh.tris.empty();
        mesh.rigidBoundsData=mesh.tris.data();mesh.rigidBoundsCount=mesh.tris.size();mesh.rigidBoundsRevision=mesh.gpuPoseRevision;
        bool first=true;
        for(const auto& tri:mesh.tris)for(const auto& v:tri.v) {
            const float p[3]={v.x,v.y,v.z};
            for(int k=0;k<3;k++) {
                if(!std::isfinite(p[k]))mesh.rigidBoundsFinite=false;
                if(first)mesh.rigidBoundsLo[k]=mesh.rigidBoundsHi[k]=p[k];
                else{mesh.rigidBoundsLo[k]=std::min(mesh.rigidBoundsLo[k],p[k]);mesh.rigidBoundsHi[k]=std::max(mesh.rigidBoundsHi[k],p[k]);}
            }
            first=false;
        }
    }
    if(!mesh.rigidBoundsFinite)return false;
    sourceLo=mesh.rigidBoundsLo;sourceHi=mesh.rigidBoundsHi;
    }
    for(int corner=0;corner<8;corner++) {
        float vx=corner&1?sourceHi[0]:sourceLo[0];
        float vy=corner&2?sourceHi[1]:sourceLo[1];
        float vz=corner&4?sourceHi[2]:sourceLo[2];
        if(vy>g_meshFillY)vy=g_meshFillY;
        if(extra) {
            const float bx=extra[0]*vx+extra[1]*vy+extra[2]*vz+extra[3];
            const float by=extra[4]*vx+extra[5]*vy+extra[6]*vz+extra[7];
            const float bz=extra[8]*vx+extra[9]*vy+extra[10]*vz+extra[11];
            vx=bx;vy=by;vz=bz;
        }
        const float mx=vx*rc+vz*rs,mz=-vx*rs+vz*rc;
        float p[3];
        if(wob) {
            const float lx=mx*MODEL_SCALE,ly=vy*MODEL_SCALE+ylift,lz=mz*MODEL_SCALE;
            const float y1=ly*wcx-lz*wsx,z1=ly*wsx+lz*wcx;
            const float x2=lx*wcz-y1*wsz,y2=lx*wsz+y1*wcz;
            p[0]=cx+x2;p[1]=y2+ground;p[2]=cz+z1;
        } else {p[0]=cx+mx*MODEL_SCALE;p[1]=vy*MODEL_SCALE+ylift+ground;p[2]=cz+mz*MODEL_SCALE;}
        for(int k=0;k<3;k++) {
            if(!std::isfinite(p[k]))return false;
            if(!corner)lo[k]=hi[k]=p[k];
            else{lo[k]=std::min(lo[k],p[k]);hi[k]=std::max(hi[k],p[k]);}
        }
    }
    return mesh_box_outside(lo,hi) || (g_fxRecvArmed && g_fxRecvArmed->on
        && fx_recv_box_outside(lo,hi,gls_clip()));
}

GLuint g_cloakDoorProg = 0;
bool   g_cloakDoorTried = false;
bool   g_cloakDoorMesh = false;

GLuint cloak_door_prog(void)
{
    if (g_cloakDoorTried || !fx_gl_ready) return g_cloakDoorProg;
    g_cloakDoorTried = true;
    static const char* VS =
        "#version 120\n"
        "varying vec4 vCol;\n"
        "void main() {\n"
        "    gl_Position = ftransform();\n"
        "    gl_ClipVertex = gl_ModelViewMatrix * gl_Vertex;\n"
        "    gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;\n"
        "    vCol = gl_Color;\n"
        "}\n";
    static const char* FS =
        "#version 120\n"
        "uniform sampler2D uTex;\n"
        "uniform int uTextured;\n"
        "uniform float uTextureScale;\n"
        "varying vec4 vCol;\n"
        CLOAK_DOOR_GLSL
        "void main() {\n"
        "    if (cloakDoorShut()) discard;\n"
        "    vec4 t = uTextured == 1 ? texture2D(uTex, gl_TexCoord[0].xy) : vec4(1.0);\n"
        "    gl_FragColor = vec4(t.rgb * vCol.rgb * uTextureScale, t.a * vCol.a);\n"
        "}\n";
    const GLuint vs = fx_compile(GL_VERTEX_SHADER, VS, "cloak door");
    const GLuint fs = vs ? fx_compile(GL_FRAGMENT_SHADER, FS, "cloak door") : 0;
    /* OPENCNC3D_CLOAK_DOOR=0 refuses the program as a driver that cannot build it would,
       so the fallback below (cloak_screen_now) can be run on any machine */
    const char* env = getenv("OPENCNC3D_CLOAK_DOOR");
    if (vs && fs && !(env && !strcmp(env, "0"))) {
        const GLuint p = fx_glCreateProgram();
        fx_glAttachShader(p, vs); fx_glAttachShader(p, fs); fx_glLinkProgram(p);
        GLint ok = 0; fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (ok) g_cloakDoorProg = p; else fx_glDeleteProgram(p);
    }
    if (vs) fx_glDeleteShader(vs);
    if (fs) fx_glDeleteShader(fs);
    if (!g_cloakDoorProg)
        fprintf(stderr, "cloak: the screen door's program did not build; a cloaking vehicle "
                        "is blended over the picture instead (cloak_draw_ghosts)\n");
    return g_cloakDoorProg;
}

unsigned long long g_meshNormalUnshadedLoops=0, g_meshNormalUnshadedPrepared=0;
int g_meshMissLog = -1;
std::map<std::string, MeshMissRow>* g_meshMissCounts = NULL;

void mesh_miss_note(const char* name, int pass, bool stable, bool placedStill,
                           bool frameCache, bool glowKeep, bool batch, const MeshKey& key,
                           const float* extraMat)
{
    if (g_meshMissLog < 0) g_meshMissLog = getenv("OPENCNC3D_MESH_MISSLOG") ? 1 : 0;
    if (!g_meshMissLog) return;
    if (!g_meshMissCounts) g_meshMissCounts = new std::map<std::string, MeshMissRow>();
    char label[96];
    snprintf(label, sizeof label, "%s|pass=%d|route=%s", name, pass,
             !batch ? "unbatched" : stable ? "stable" : placedStill ? "placed"
             : glowKeep ? "glow" : frameCache ? "frame" : "none");
    MeshMissRow& row = (*g_meshMissCounts)[label];
    row.n++;
    /* how many different keys, flipbook offsets and alphas the misses came with: a
       count that keeps climbing names a value that changes every frame */
    if (!key.empty() && row.keys.size() < 4096) row.keys.insert(key.hash());
    if (row.uv.size() < 4096) row.uv.insert(std::make_pair(g_meshUVOffU, g_meshUVOffV));
    if (row.alpha.size() < 256) row.alpha.insert((int)g_meshAlphaScale);
    if (row.fill.size() < 4096) row.fill.insert(g_meshFillY);
    if (extraMat && row.mat.size() < 4096) {
        MeshKey m; m.append((const char*)extraMat, 12 * sizeof(float)); row.mat.insert(m.hash());
    }
}

void mesh_miss_dump(void)
{
    if (!g_meshMissCounts || g_meshMissCounts->empty()) return;
    std::vector<std::pair<unsigned long long, std::string> > rows;
    unsigned long long total = 0;
    for (const auto& row : *g_meshMissCounts) { rows.push_back({row.second.n, row.first}); total += row.second.n; }
    std::sort(rows.rbegin(), rows.rend());
    printf("MESHMISS|total=%llu|keys=%zu\n", total, rows.size());
    for (size_t i = 0; i < rows.size() && i < 40; i++) {
        const MeshMissRow& row = (*g_meshMissCounts)[rows[i].second];
        printf("MESHMISS|%llu|%s|distinct_keys=%zu|uv_offsets=%zu|alphas=%zu|fill_levels=%zu|matrices=%zu\n",
               rows[i].first, rows[i].second.c_str(), row.keys.size(), row.uv.size(), row.alpha.size(),
               row.fill.size(), row.mat.size());
    }
    g_meshMissCounts->clear();
}

void draw_mesh(int mi, float cx, float cz, float face, int pass,
                      float turyaw, float rotor, int house,
                      float build_frac, float ylift,
                      bool whiten_packed, int wobble,
                      float animT, const float* extraMat,
                      size_t triFirst, size_t triLast, bool propScaleApplied)
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return;
    if (build_frac <= 0.0f)
        return;   /* a sold building past its last piece: nothing left to draw */
    /* THE DEBUG PACK'S VERSION OF THIS MESH, when the panel asks for it. The whole draw
       reads geometry AND textures from `src`, because a mesh's texture indices are
       indices into its OWN pack's bank and mean nothing in another. The pivots, roles,
       sections and animation come from the same place for the same reason. */
    const Pack* src = &g_pack;
    if (debug_meshes_on()) {
        std::map<int, int>::const_iterator dm = g_debugMeshOf.find(mi);
        if (dm != g_debugMeshOf.end() && dm->second < (int)g_packDebug.mesh.size()) {
            src = &g_packDebug;
            mi = dm->second;
        }
    }
    /* The model stands ON the terrain: its whole local frame lifts by the ground
       height under its anchor (PK9 heightfield; 0 on a flat pack). */
    float ground = terrain_y(cx, cz);
    /* A RACER turns about its own middle and stands at the race's height (rally_mod.h):
       its lift and its anchor's height are the race's, the same two numbers in every
       path that poses it. */
    if (g_rlyDraw && wobble != WOBBLE_NONE) rly_draw_at(cx, cz, &ylift, &ground);
    /* The anchor witness, above. Written here rather than at the top of the function
       so it records the RESOLVED ground as well as the caller's lift; a caller that
       passes a wrong cell moves x and z, and one that passes a wrong lift moves y. */
    g_meshAnchorX = cx;
    g_meshAnchorZ = cz;
    g_meshAnchorY = ground + ylift;
    float rs, rc;
    facing_rot(face, &rs, &rc);
    /* The yaw witness, above: what this draw was told and what it made of it. */
    g_meshFace = face;
    g_meshYawS = rs;
    g_meshYawC = rc;
    const PackMesh& mesh = src->mesh[mi];
    /* A PASS THIS MESH HAS NO TRIANGLE OF DRAWS NOTHING, and every GL call below sits
       behind the per-triangle mode test, so returning here emits exactly the nothing the
       loop would have. Most meshes have no cutout or translucent triangle and every object
       is walked in every pass, so this is most of the walks. After both witnesses, which
       are still written for every call; before the lean, which is pure arithmetic and
       feeds nothing but the vertices. */
    if (pass >= 0 && pass < 32 && !(mesh.modeMask & (1u << pass)))
        return;
    /* One transform reaches the same barrel surfaces in colour, normals, sun depth,
       reflection, damage and debris. Unrelated meshes retain their original pointer
       and arithmetic. Recursive range draws reuse this composed transform once. */
    float barrelMatrix[12];
    if (ra_barrel_visual_matrix(g_raModule,g_fx.enabled!=0,g_fx.dos_classic!=0,
            mesh.name,pass==MODE_SHADOW,propScaleApplied,extraMat,barrelMatrix))
        extraMat=barrelMatrix;
    /* the wind's lean for this draw (g_meshSwayT), the same for every corner */
    float swayLean = -1.0e31f, swayA1 = 0.0f, swayB1 = 1.0f, swayA2 = 0.0f, swayB2 = 1.0f;
    float swayWindX = 0.0f, swayWindZ = 0.0f, swayFlutterScale = 0.0f;
    if (g_meshSwayT >= 0.0f && g_meshSwayOn && !mesh.sway.empty()
        && mesh.sway.size() <= mesh.tris.size() * 6 && mesh_sway_draw(mesh, triFirst, pass)) {
        const float t = g_meshSwayT * (g_fx.tree3d_wind_speed / 0.12902f), T = 6.2831853f;
        swayLean = (g_fx.tree3d_wind / 0.04107f) * (0.012f + 0.040f * (0.55f * sinf(T * 0.16f * t)
                                      + 0.30f * sinf(T * 0.27f * t + 1.3f)
                                      + 0.15f * sinf(T * 0.53f * t + 2.1f)));
        swayA1 = sinf(T * 1.6f * t); swayB1 = cosf(T * 1.6f * t);
        swayA2 = sinf(T * 2.9f * t); swayB2 = cosf(T * 2.9f * t);
        /* Fixed for this draw, including its depth-only shadow pass. Preserve the
           per-vertex expressions and multiplication order while evaluating once. */
        swayWindX = 1024.0f * sinf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
        swayWindZ = -1024.0f * cosf((114.086f+g_fx.tree3d_wind_dir-183.21429f)*0.0174532925f);
        swayFlutterScale = 0.007f*g_fx.tree3d_flutter/0.07143f;
    }
    /* The cartridge's washboard lean; see mesh_wobble above. Identity when wobble is
       WOBBLE_NONE, which is every building, tree, wall, cursor and bullet. */
    float wax, waz;
    mesh_wobble(wobble, cx, cz, &wax, &waz);
    g_meshWobX = wax;
    g_meshWobZ = waz;
    const float wsx = sinf(wax), wcx = cosf(wax);
    const float wsz = sinf(waz), wcz = cosf(waz);
    const bool  wob = (wobble != WOBBLE_NONE);
    const std::vector<PackTri>& tris = mesh.tris;
    /* the normal target's draw takes only a mesh with normals of its own */
    const bool nrmOut = g_meshNrmOut && mesh.nrm.size() == tris.size() * 9;
    if (g_meshNrmOut && !nrmOut)
        return;
    /* per-part extra rotation about the part's own pivot; identity when unused */
    const float tura = -((float)turyaw) * (2.0f * (float)M_PI / 256.0f);
    const float tsn = sinf(tura), tcs = cosf(tura);
    const float rsn = sinf(-rotor), rcs = cosf(-rotor);
    int curtex = -2;
    int curwrap = -1;
    bool began = false;
    const size_t nparts = mesh.parts.size();
    size_t pi = 0;

    /* Which two baked frames this draw sits between, resolved ONCE for the whole mesh.
       animT < 0 means "not animating", which is every mesh without PKB data and every
       caller that has not opted in, so the cost for them is one compare. */
    const bool anim = (animT >= 0.0f && mesh.animFrames > 0 && nparts > 0
                       && mesh.animMat.size() >= (size_t)mesh.animFrames * nparts * 12);
    int af0 = 0, af1 = 0;
    float afMix = 0.0f;
    if (anim) {
        const int nf = mesh.animFrames;
        float t = animT;
        if (t < 0.0f) t = 0.0f;
        af0 = (int)t;
        afMix = t - (float)af0;
        if (af0 >= nf) { af0 = nf - 1; afMix = 0.0f; }
        af1 = af0 + 1;
        if (af1 >= nf) af1 = nf - 1;     /* clamp at the end; the CLIP decides looping */
    }

    /* Construction: draw only the first K of the mesh's sections (the display
       list's own G_VTX pieces), K from the engine's stage fraction, never less
       than one so a just-placed building shows its first piece immediately --
       both facts read off the project owner's console footage. */
    size_t tri_limit = build_tri_limit(mesh, tris.size(), build_frac);

    /* A RANGE, not a second draw path. The shatter draws one PIECE of a mesh -- a
       contiguous run of the display list's own triangles -- and it does it by walking
       the SAME loop between two bounds rather than growing a parallel vertex pipeline.
       triLast == 0 means "to tri_limit", which is every other caller in the file, so
       their picture is unchanged by construction. The part cursor `pi` below is
       monotone and advances correctly from any starting i. */
    if (triLast > 0 && triLast < tri_limit) tri_limit = triLast;
    if (triFirst > tri_limit)               triFirst = tri_limit;
    /* The caller's UV hook (see g_meshUVScaleU), resolved once per draw. */
    const bool uvHook = (g_meshUVScaleU != 1.0f || g_meshUVScaleV != 1.0f
                         || g_meshUVOffU != 0.0f || g_meshUVOffV != 0.0f);
    /* A TRIANGLE WHOSE COLOUR GOES ABOVE WHITE (PackMesh::tfl bit 2: a remastered flag's
       fold light, ebld_mod.h) stores half its colour and is drawn with the texture
       environment's colour scale at 2. Only a mesh that carries such a flag takes the
       branch; the environment is handed back at the end. */
    const bool treeBoost=g_meshTreeGain>1.0f&&!g_meshBakePass&&!nrmOut&&!g_meshShadowPass;
    const bool hasX2 = (mesh.tfl.size()==tris.size()||treeBoost) && !g_meshBakePass && !nrmOut && !g_meshShadowPass;
    bool curX2 = false;
    GLint envWas = GL_MODULATE;

    /* The sun map's opaque half: positions only, one run per call (see g_meshSunDepth).
       One run per CALL and not per frame, because the texture books switch the polygon
       offset between two calls for the same building, and each triangle has to keep the
       offset it was drawn under. */
    const bool depthOnly = g_meshSunDepth && pass == MODE_OPAQUE
                           && !g_meshBakePass && !g_meshShadowPass && !nrmOut;
    /* The normal target always emits white RGB, with the mesh's self-lit bit
       in alpha. Neither the transformed normals nor the positions read fog. */
    static const int normalShroudOverride = []() {
        const char* value = getenv("OPENCNC3D_MESH_NORMAL_SHROUD");
        if (!value) return -1;
        if (!strcmp(value, "2")) return 2;
        return !strcmp(value, "1") ? 1 : 0;
    }();
#if defined(__APPLE__) && defined(__aarch64__)
    const int normalShroudDefault = g_raModule ? 0 : 2;
#else
    const int normalShroudDefault = 0;
#endif
    const int normalShroudMode = normalShroudOverride < 0
        ? normalShroudDefault : normalShroudOverride;
    const bool omitNormalRgb = nrmOut && normalShroudMode!=0;
    const bool normalPreparedWithoutFog = nrmOut && normalShroudMode==2;
    /* Whether this draw needs the per-vertex shroud: -1 not asked yet, 0 the mesh's
       whole footprint is clear (see mesh_shroud_clear), 1 sample every vertex. Asked at
       the first vertex that would have sampled it, so a walk that emits nothing pays
       nothing. */
    /* The class-only redraw is redundant only for remasters whose complete
       normal stream will be drawn by the enabled, linked building normal pass. */
    if (g_meshClassSkip && !strncmp(mesh.name, "ebld:", 5)
        && mesh.nrm.size() == tris.size() * 9) {
        g_meshClassSkipped++; return;
    }
    /* EVERY MODEL, NOT ONLY THE REMASTERED BUILDINGS. The batch began with the buildings
       and stayed there, so the walls, the vehicles, the cartridge's own models and the rest
       were still sent a vertex at a time (glVertex, glColor, glTexCoord for each one) in
       every pass: about 43,000 vertices a frame on a base with sandbag walls, some 170,000
       GL calls. Apple's driver takes those almost for free; a Windows driver pays for every
       one. The vertices are the ones the immediate path computes, sent as arrays instead,
       cached where they do not change. OPENCNC3D_MESH_ALL=0 puts the buildings-only rule
       back. */
    const bool isEbld = !strncmp(mesh.name, "ebld:", 5);
    if (g_efxMeshGrade) efx_grade_scale(1.0f);
    cloak_door_scale(1.0f);
    /* Rare graded effect meshes use the immediate path so each textured/untextured
       run can select its source correctly; neutral effects retain normal batching. So
       does a cloaking vehicle drawn through the screen door's stand-in program. */
    const bool batch = g_fx.enabled && !g_meshBatchEditor && !g_efxMeshGrade
        && !g_cloakDoorMesh
        && (isEbld || mesh_perf_switch("OPENCNC3D_MESH_ALL"))
        && mesh_perf_switch("OPENCNC3D_MESH_GPU") && grass_buf_load();
    /* A diagnostic/debug path can decline array collection. Drain its ordered
       prefix and materialize logical polygon state before any immediate draw. */
    if(!batch&&g_meshFragmentCollect)mesh_fragment_polygon_drain();
    MeshEarlyCullWitness earlyCullWitness;
    MeshBatchEntry earlyReplay;
    const int rangeCullMode=mesh_range_cull_mode();
    const bool transientCull=rangeCullMode>=2 && g_meshTransientColor;
    if(batch && (pass==MODE_OPAQUE || pass==MODE_CUTOUT || (transientCull&&pass==MODE_XLU)) && !g_meshFragmentCollect && !mesh.gpuDeformed
        && !anim && turyaw==0 && rotor==0 && swayLean<=-1.0e30f
        && !g_meshGroundPerVertex && (!uvHook || (actor_depth_mode() && !g_meshBakePass && !g_meshShadowPass)) && !whiten_packed && (!g_meshTransientColor || transientCull) && !g_meshNeutralStone && g_fanTex<0
        && g_meshFillY>=1.0e38f && g_meshTreeGain==1.0f
        && g_meshTintR==255 && g_meshTintG==255 && g_meshTintB==255
        && mesh_perf_switch("OPENCNC3D_MESH_EARLY_CULL")
        && (!g_objShroud || g_meshNoShroud || mesh_shroud_clear(mesh,cx,cz))) {
        g_meshEarlyCullTests++;
        const bool earlyFast=rangeCullMode!=3 && !mesh_early_cull_verify() && !(uvHook && actor_depth_mode()==2);
        if(uvHook)g_actorUvOffers++;
        float lo[3],hi[3];
        const MeshPreparedEntry* rangeSource=NULL;
        const MeshCullPlan* cullPlan=NULL;
        if(rangeCullMode && (triFirst>0 || tri_limit<tris.size())) {
            g_meshRangeCullOffers++;
            cullPlan=mesh_cull_plan_source(*src,mesh,triFirst,tri_limit,pass,depthOnly,nrmOut,hasX2);
            const auto* prepared=cullPlan?NULL:mesh_prepared_source(*src,mesh,triFirst,tri_limit,pass,depthOnly,nrmOut,hasX2);
            if(cullPlan || (prepared && prepared->compatible && prepared->boundsReady && prepared->boundsFinite)) {
                rangeSource=prepared;g_meshRangeCullBounds++;
                if(transientCull)g_meshRangeCullTransient++;
            }
        }
        if(mesh_source_outside(mesh,cx,cz,ground,ylift,rc,rs,extraMat,wob,wsx,wcx,wsz,wcz,lo,hi,
                cullPlan?cullPlan->lo:rangeSource?rangeSource->lo:NULL,cullPlan?cullPlan->hi:rangeSource?rangeSource->hi:NULL)
            && mesh_early_replay(earlyReplay,*src,mesh,triFirst,tri_limit,pass,depthOnly,nrmOut,
                hasX2,extraMat,rc,rs,wob,wsx,wcx,wsz,wcz,lo,hi,rangeSource,cullPlan,!(cullPlan&&earlyFast&&mesh_cull_plan_borrow_enabled()))) {
            if(rangeSource||cullPlan)g_meshRangeCullRejected++;
            g_meshEarlyCullRejected++;
            if(uvHook)g_actorUvRejected++;
            if(earlyFast) {
                if(cullPlan&&mesh_cull_plan_borrow_enabled()) {
                    ++g_meshCullPlanBorrows;
                    mesh_batch_draw_ranges(earlyReplay,cullPlan->runs.data(),cullPlan->runCount,*src,house,pass,depthOnly,nrmOut);
                } else mesh_batch_draw(earlyReplay,*src,house,pass,depthOnly,nrmOut);
                return;
            }
            /* Diagnostic mode retains every old path and checks its actual final
               emitted box, including cache hits, at mesh_batch_draw. */
            if(uvHook)g_actorUvVerified++;
            g_meshEarlyCullWitness=true;
            g_meshEarlyCullReplay=&earlyReplay;
        }
    }
    MeshBatch output;
    bool rigidAttributes=false;
    MeshKey batchKey;
    /* The key below runs to a few hundred bytes in about fifty appends; one allocation up
       front instead of a doubling chain of them, on every model drawn. */
    if (batch) batchKey.reserve(512);
    if (batch && mesh.gpuHasTread < 0) {
        mesh.gpuHasTread=0;
        for(const auto& part : mesh.parts)
            mesh.gpuSpinRoles |= (part.role==ROLE_ROTOR ? 1u : part.role==ROLE_TURRET ? 2u : 0u);
        for (const auto& t : tris) if (t.wrap >> 4) { mesh.gpuHasTread=1; break; }
    }
    /* DEFORMED IS A PROPERTY OF TRIANGLES, NOT OF THE MESH. A remastered building with a
       waving flag or awning has those triangles moved in place every frame (ebld_wave), and
       the flag used to make the whole building count as deformed: every one of its pieces,
       walls and roof included, was walked triangle by triangle in every pass of every
       frame. Only a draw whose range holds a waved triangle is deformed now; the rest of
       the building is the same vertices as before and caches like any still piece. */
    bool deformed = mesh.gpuDeformed;
    if (deformed && !mesh.gpuWaveTris.empty()) {
        deformed = false;
        for (auto w = std::lower_bound(mesh.gpuWaveTris.begin(), mesh.gpuWaveTris.end(), (int)triFirst);
             w != mesh.gpuWaveTris.end() && *w < (int)tri_limit; ++w)
            if ((int)tris[(size_t)*w].mode == pass) { deformed = true; break; }
        /* Preserve triangle order while giving still spans their own cache entry.
           The recursive calls have no interior boundary and take the normal path.
           Fragment collection already owns its range/ordering and is left intact. */
        if (batch && deformed && !g_meshFragmentCollect
            && mesh_perf_switch("OPENCNC3D_MESH_CLOTH_SPLIT")) {
            std::vector<std::pair<size_t, size_t> > bands;
            for (auto w = std::lower_bound(mesh.gpuWaveTris.begin(), mesh.gpuWaveTris.end(), (int)triFirst);
                 w != mesh.gpuWaveTris.end() && *w < (int)tri_limit; ++w) {
                const size_t j = (size_t)*w;
                if ((int)tris[j].mode != pass) continue;
                if (!bands.empty() && bands.back().second == j) bands.back().second++;
                else bands.push_back({j, j + 1});
            }
            if (bands.size() != 1 || bands[0].first != triFirst || bands[0].second != tri_limit) {
                size_t start = triFirst;
                for (const auto& band : bands) {
                    if (start < band.first)
                        draw_mesh(mi, cx, cz, face, pass, turyaw, rotor, house, build_frac, ylift,
                                  whiten_packed, wobble, animT, extraMat, start, band.first, true);
                    draw_mesh(mi, cx, cz, face, pass, turyaw, rotor, house, build_frac, ylift,
                              whiten_packed, wobble, animT, extraMat, band.first, band.second, true);
                    start = band.second;
                }
                if (start < tri_limit)
                    draw_mesh(mi, cx, cz, face, pass, turyaw, rotor, house, build_frac, ylift,
                              whiten_packed, wobble, animT, extraMat, start, tri_limit, true);
                return;
            }
        }
    }
    MeshDirectGlowWitness directGlowWitness;
    if(mesh_direct_glow_mode() && batch && g_meshTransientColor && !g_meshGeometrySharing
        && !g_meshFragmentCollect && !nrmOut && !depthOnly && !g_meshBakePass && !g_meshShadowPass
        && !deformed && !anim && !wob && turyaw==0 && rotor==0 && swayLean<=-1.0e30f
        && !g_meshGroundPerVertex && !uvHook && !whiten_packed && !g_meshNeutralStone
        && !g_meshFlash && g_fanTex<0 && g_meshFillY>=1e38f && g_meshTreeGain==1.0f
        && g_meshTintR==255 && g_meshTintG==255 && g_meshTintB==255 && pass==MODE_OPAQUE
        && (!g_objShroud || g_meshNoShroud || mesh_shroud_clear(mesh,cx,cz))
        && mesh_direct_glow_draw(*src,mesh,triFirst,tri_limit,pass,house,hasX2,
            cx,cz,rc,rs,ground,ylift,extraMat,directGlowWitness))return;
    uint64_t shroudSig = 0;
    const bool shroudKeyed = batch && (normalPreparedWithoutFog ||
        !g_objShroud || g_meshNoShroud || mesh_shroud_sig(mesh, cx, cz, &shroudSig));
    /* A REMASTERED PIECE STANDING STILL: nothing in this draw moves it from one frame to
       the next. Both kept paths below start from this one list, so an input that starts
       to change from frame to frame is added here once and turns off both. */
    const bool stillPiece = batch && !directGlowWitness.active && isEbld && !g_meshFragmentCollect && !deformed && (!extraMat || g_meshBatchRestPose)
        && !mesh.gpuHasTread && !anim && !wob
        && (!(mesh.gpuSpinRoles & 1) || rotor == 0)
        && swayLean <= -1.0e30f && g_fanTex < 0
        && shroudKeyed;
    const bool stable = stillPiece && !g_meshTransientColor;
    /* THE EMBER GLOW'S STANDING PIECES: a still piece whose only input that changes from
       frame to frame is the opacity, which mesh_glow_keep applies to a kept copy of the
       piece instead of rebuilding it. The flash, which writes the opacity in place of a
       corner's alpha, keeps the per-frame path, and so does every pass but the colour. */
    const bool glowKeep = stillPiece && g_meshTransientColor
        && !g_meshFlash && !depthOnly && !nrmOut && !g_meshBakePass && !g_meshShadowPass
        && mesh_perf_switch("OPENCNC3D_MESH_GLOW_KEEP");
    /* A PLACED PART STANDING STILL. Everything that makes a draw stable except that it
       carries its own matrix (a remastered building's pieces all do). Such a part used to
       be treated as moving and rebuilt on the CPU every frame, about 900 a frame on a big
       base; most never move. Its matrix is in the key, so when the whole key comes back
       the next frame the part did not move and its finished vertices go into the
       persistent cache; a part that really moves has a new key every frame and keeps the
       per-frame path (mesh_batch_placed_seen).
       EVERY OTHER MODEL IS KEPT THE SAME WAY, matrix or not. A remastered building's
       still parts are known to stay still; a projectile, the turning repair wrench or a
       vehicle on the move is not, and has a new key every frame, so kept at once each
       of those would fill the cache with entries never asked for again. Their tracks'
       phase and their washboard tilt (mesh_wobble) go into the key below, so a vehicle
       parked with its tracks part way through a cycle, leaning with the ground under
       it, is kept too. */
    const bool placedStill = batch && !stable && !g_meshFragmentCollect && !g_meshTransientColor && !deformed
        && ((extraMat && !g_meshBatchRestPose) || !isEbld)
        && (!mesh.gpuHasTread || !isEbld) && !anim && (!wob || !isEbld)
        && (!(mesh.gpuSpinRoles & 1) || rotor == 0)
        && swayLean <= -1.0e30f && g_fanTex < 0
        && shroudKeyed
        && mesh_perf_switch("OPENCNC3D_MESH_PLACED");
    const bool frameCache = batch && !directGlowWitness.active && !g_meshFragmentCollect && !stable && !glowKeep
        && mesh_perf_switch("OPENCNC3D_MESH_POSE");
    const bool fragmentCache=batch && g_meshFragmentCollect && g_meshFragmentStore && shroudKeyed;
    bool promote = false;
    if (stable || frameCache || fragmentCache || glowKeep) {
        const PackTri* geometry = tris.data();
        mesh_batch_key(batchKey, geometry); mesh_batch_key(batchKey, tris.size());
        mesh_batch_key(batchKey, mi); mesh_batch_key(batchKey, cx); mesh_batch_key(batchKey, cz);
        if (mesh.gpuSpinRoles & 2) mesh_batch_key(batchKey,turyaw);
        mesh_batch_key(batchKey, face); mesh_batch_key(batchKey, ground); mesh_batch_key(batchKey, pass);
        mesh_batch_key(batchKey, triFirst); mesh_batch_key(batchKey, tri_limit); mesh_batch_key(batchKey, ylift);
        mesh_batch_key(batchKey, whiten_packed); mesh_batch_key(batchKey, nrmOut); mesh_batch_key(batchKey, depthOnly);
        mesh_batch_key(batchKey, g_meshBakePass); mesh_batch_key(batchKey, g_meshShadowPass); mesh_batch_key(batchKey,g_meshBakeCutout);
        mesh_batch_key(batchKey, g_meshShadowAlpha); mesh_batch_key(batchKey, g_meshFlash);
        mesh_batch_key(batchKey,g_meshTreeGain);
        mesh_batch_key(batchKey,g_meshNeutralStone);
        if(g_meshNeutralStone)mesh_batch_key(batchKey,g_fx.rock_gain);
        if (!glowKeep) mesh_batch_key(batchKey, g_meshAlphaScale);
        mesh_batch_key(batchKey, g_meshTintR);
        mesh_batch_key(batchKey, g_meshTintG); mesh_batch_key(batchKey, g_meshTintB);
        mesh_batch_key(batchKey, g_meshFillY); mesh_batch_key(batchKey, g_meshGroundPerVertex);
        mesh_batch_key(batchKey, g_meshUVScaleU); mesh_batch_key(batchKey, g_meshUVScaleV);
        mesh_batch_key(batchKey, g_meshUVOffU); mesh_batch_key(batchKey, g_meshUVOffV);
        mesh_batch_key(batchKey, MODEL_SCALE);
        mesh_batch_key(batchKey, g_groundGen);
        /* Anchor-only geometry already keys its exact resolved ground height.
           Conforming meshes still depend on the complete pad field. */
        if (g_meshGroundPerVertex || !mesh_perf_switch("OPENCNC3D_MESH_LOCAL_PADS"))
            mesh_batch_key(batchKey, g_padEpoch);
        mesh_batch_key(batchKey, g_terrainBase); mesh_batch_key(batchKey, g_terrainMargin);
        mesh_batch_key(batchKey, g_clip_to_map);
        /* the shroud under the mesh (mesh_shroud_sig) and whether it is applied at all */
        mesh_batch_key(batchKey, shroudSig);
        mesh_batch_key(batchKey, g_objShroud); mesh_batch_key(batchKey, g_meshNoShroud);
        const float sx=shadow_nudge_x(), sz=shadow_nudge_z();
        if (pass == MODE_SHADOW) { mesh_batch_key(batchKey,sx); mesh_batch_key(batchKey,sz); }
        const bool extra=extraMat!=NULL; mesh_batch_key(batchKey,extra);
        if(extra) batchKey.append((const char*)extraMat,12*sizeof(float));
        /* Wind moves positions, while these trees' UV/colour/normal bytes keep
           their exact existing values. The fitted tree matrix also transforms the
           normals, but is already in this key: changing size/lean creates another
           exact attribute store. OPENCNC3D_MESH_WIND_MATRIX=0 restores the original
           matrix exclusion for a paired control.
           The lighting bake keys its own store the same way (the key above already
           holds the bake and cutout flags, so it can never meet a lit store): its
           colour is the unswayed vertex's shade and its UV the rest pose's, so the
           wind changes none of those bytes either, provided the shroud the colour was
           made under is in the key, so the bake shares only shroud-keyed draws.
           OPENCNC3D_BAKE_SHARED_POSE=0 sends every bake draw back through the full
           per-corner loop. */
        if(frameCache && !deformed && !anim && !wob
            && (!extraMat || mesh_perf_switch("OPENCNC3D_MESH_WIND_MATRIX")) && !depthOnly
            && !mesh.sway.empty() && swayLean>-1.0e30f && !mesh.gpuHasTread
            && !mesh.gpuSpinRoles && g_fanTex<0 && !g_meshTransientColor
            && (!g_meshBakePass || (shroudKeyed && mesh_perf_switch("OPENCNC3D_BAKE_SHARED_POSE")))
            && mesh_perf_switch("OPENCNC3D_MESH_WIND_ATTRIBUTES")) {
            output.attributesKey=batchKey;const uint64_t schema=0x57494e4441545452ull;
            mesh_batch_key(output.attributesKey,schema);
        }
        /* Ordinary rigid colour draws change their positions, not their UV/RGBA.
           Share the exact kept attribute store across placements and facings;
           the frame's original CPU-generated position buffer stays unchanged.
           World normals and every varying source effect keep their old paths. */
        if(output.attributesKey.empty() && mesh_rigid_attributes_mode() && frameCache
            && !deformed && !anim && !depthOnly && !nrmOut && !g_meshBakePass
            && !g_meshFragmentCollect && !g_meshTransientColor && !g_meshNeutralStone
            && (pass==MODE_OPAQUE || pass==MODE_CUTOUT) && swayLean<=-1.0e30f
            && g_fanTex<0 && !uvHook && !whiten_packed && g_meshFillY>=1.0e38f
            && g_meshTreeGain==1.0f && g_meshTintR==255 && g_meshTintG==255 && g_meshTintB==255
            && (!g_objShroud || g_meshNoShroud || mesh_shroud_clear(mesh,cx,cz))) {
            if(mesh_alpha_attributes_stream_enabled() && g_meshAlphaScale<255)++g_meshAlphaAttributesSkipped;
            else {
            const auto* prepared=mesh_prepared_source(*src,mesh,triFirst,tri_limit,pass,false,false,hasX2);
            if(prepared && prepared->compatible) {
                const uint64_t schema=0x5249474944415454ull;
                mesh_batch_key(output.attributesKey,schema);mesh_batch_key(output.attributesKey,src);
                mesh_batch_key(output.attributesKey,geometry);mesh_batch_key(output.attributesKey,tris.size());
                mesh_batch_key(output.attributesKey,mi);mesh_batch_key(output.attributesKey,triFirst);
                mesh_batch_key(output.attributesKey,tri_limit);mesh_batch_key(output.attributesKey,pass);
                mesh_batch_key(output.attributesKey,house);mesh_batch_key(output.attributesKey,g_groundGen);
                mesh_batch_key(output.attributesKey,g_meshFlash);mesh_batch_key(output.attributesKey,hasX2);
                mesh_batch_key(output.attributesKey,g_meshShadowPass);mesh_batch_key(output.attributesKey,g_meshShadowAlpha);
                mesh_batch_key(output.attributesKey,g_meshAlphaScale);
                rigidAttributes=true;g_meshRigidAttributeOffers++;
            }
            }
        }
        if(fragmentCache) {
            /* Every resolved varying input; latest-slot replacement bounds time/alpha. */
            mesh_batch_key(batchKey,src);mesh_batch_key(batchKey,house);
            if(deformed)mesh_batch_key(batchKey,mesh.gpuPoseRevision);
            mesh_batch_key(batchKey,hasX2);
            mesh_batch_key(batchKey,anim);mesh_batch_key(batchKey,af0);mesh_batch_key(batchKey,af1);
            mesh_batch_key(batchKey,afMix);mesh_batch_key(batchKey,rotor);mesh_batch_key(batchKey,wobble);
            mesh_batch_key(batchKey,wax);mesh_batch_key(batchKey,waz);
            mesh_batch_key(batchKey,g_fx.tree3d_wind_dir);mesh_batch_key(batchKey,g_fx.tree3d_flutter);mesh_batch_key(batchKey,swayLean);mesh_batch_key(batchKey,swayA1);mesh_batch_key(batchKey,swayB1);
            mesh_batch_key(batchKey,swayA2);mesh_batch_key(batchKey,swayB2);
            if(mesh.gpuHasTread)mesh_batch_key(batchKey,g_treadNow);
            mesh_batch_key(batchKey,g_fanTex);if(g_fanTex>=0)mesh_batch_key(batchKey,g_fanAngle);
            mesh_batch_key(batchKey,g_shroudEditorOff);mesh_batch_key(batchKey,g_shroudRimOn);
            mesh_batch_key(batchKey,g_shroudOn);mesh_batch_key(batchKey,g_shroudValid);
            mesh_batch_key(batchKey,g_shroudRevealed);
            if(mesh_fragment_input_reuse(batchKey,*src,house,pass,depthOnly,nrmOut))return;
        }
        if (placedStill) {
            if (deformed) mesh_batch_key(batchKey, mesh.gpuPoseRevision);
            if (!isEbld) {
                if (mesh.gpuHasTread) mesh_batch_key(batchKey, g_treadNow);
                mesh_batch_key(batchKey, wax); mesh_batch_key(batchKey, waz);
            }
            const MeshBatchEntry* kept = mesh_batch_kept_find(batchKey);
            if (kept) {
                mesh_batch_draw(*kept,*src,house,pass,depthOnly,nrmOut); return;
            }
            promote = mesh_batch_placed_seen(batchKey);
            if (!promote) {
                const MeshBatchEntry* found = mesh_batch_frame_find(batchKey);
                if (found) { g_meshFrameHits++; mesh_batch_draw(*found,*src,house,pass,depthOnly,nrmOut); return; }
            }
        } else if (frameCache) {
            /* All changing pose/attribute inputs, scoped to this draw_frame. */
            if (deformed) mesh_batch_key(batchKey,mesh.gpuPoseRevision);
            mesh_batch_key(batchKey,anim); mesh_batch_key(batchKey,af0);
            mesh_batch_key(batchKey,af1); mesh_batch_key(batchKey,afMix);
            mesh_batch_key(batchKey,rotor); mesh_batch_key(batchKey,wobble);
            mesh_batch_key(batchKey,wax); mesh_batch_key(batchKey,waz);
            mesh_batch_key(batchKey,g_fx.tree3d_wind_dir);mesh_batch_key(batchKey,g_fx.tree3d_flutter);mesh_batch_key(batchKey,swayLean); mesh_batch_key(batchKey,swayA1);
            mesh_batch_key(batchKey,swayB1); mesh_batch_key(batchKey,swayA2);
            mesh_batch_key(batchKey,swayB2); mesh_batch_key(batchKey,g_treadNow);
            mesh_batch_key(batchKey,g_fanTex); mesh_batch_key(batchKey,g_fanAngle);
            mesh_batch_key(batchKey,g_objShroud); mesh_batch_key(batchKey,g_meshNoShroud);
            const MeshBatchEntry* found=mesh_batch_frame_find(batchKey);
            if(found) { g_meshFrameHits++; mesh_batch_draw(*found,*src,house,pass,depthOnly,nrmOut); return; }
        }
        if (glowKeep) {
            MeshGlowEntry* kept = mesh_glow_find(batchKey);
            if (kept) { mesh_glow_draw(*kept,*src,house,pass,depthOnly,nrmOut); return; }
        } else {
            const MeshBatchEntry* found=fragmentCache ? NULL : mesh_batch_kept_find(batchKey);
            if(found) {
                mesh_batch_draw(*found,*src,house,pass,depthOnly,nrmOut); return;
            }
        }
    }
    mesh_miss_note(mesh.name, pass, stable, placedStill, frameCache, glowKeep, batch, batchKey, extraMat);
    const MeshBatchEntry* windVerifyAttributes=NULL;
    const MeshBatchEntry* bakeVerifyAttributes=NULL;
    const MeshBatchEntry* rigidVerifyAttributes=NULL;
    bool windVerifyDepth=false;
    float windLow[3],windHigh[3];
    MeshGeometryPose* geometry = NULL;
    const bool geometryWanted = batch && !stable && !glowKeep && !promote
        && mesh_perf_switch("OPENCNC3D_MESH_GEOMETRY");
    if (geometryWanted && !g_meshGeometrySharing) g_meshSinglePassSkipped++;
    if (geometryWanted && g_meshGeometrySharing) {
        MeshKey key;
        const PackTri* source = tris.data();
        mesh_batch_key(key, source); mesh_batch_key(key, tris.size());
        mesh_batch_key(key, triFirst); mesh_batch_key(key, tri_limit); mesh_batch_key(key, pass);
        mesh_batch_key(key, cx); mesh_batch_key(key, cz); mesh_batch_key(key, ground);
        mesh_batch_key(key, face); mesh_batch_key(key, turyaw); mesh_batch_key(key, rotor);
        mesh_batch_key(key, MODEL_SCALE); mesh_batch_key(key, ylift); mesh_batch_key(key, g_meshFillY);
        mesh_batch_key(key, g_meshGroundPerVertex); mesh_batch_key(key, g_groundGen);
        mesh_batch_key(key, g_terrainBase); mesh_batch_key(key, g_terrainMargin);
        mesh_batch_key(key, g_clip_to_map);
        if (g_meshGroundPerVertex) mesh_batch_key(key, g_padEpoch);
        mesh_batch_key(key, anim); mesh_batch_key(key, af0); mesh_batch_key(key, af1); mesh_batch_key(key, afMix);
        mesh_batch_key(key, wax); mesh_batch_key(key, waz); mesh_batch_key(key, wobble);
        mesh_batch_key(key,g_fx.tree3d_wind_dir);mesh_batch_key(key,g_fx.tree3d_flutter);mesh_batch_key(key, swayLean); mesh_batch_key(key, swayA1); mesh_batch_key(key, swayB1);
        mesh_batch_key(key, swayA2); mesh_batch_key(key, swayB2);
        const bool extra = extraMat != NULL; mesh_batch_key(key, extra);
        if (extra) key.append((const char*)extraMat, 12*sizeof(float));
        if (deformed) mesh_batch_key(key, mesh.gpuPoseRevision);
        if (pass == MODE_SHADOW) {
            const float nx=shadow_nudge_x(), nz=shadow_nudge_z();
            mesh_batch_key(key,nx); mesh_batch_key(key,nz);
        }
        geometry=g_meshBatchRestPose && mesh_perf_switch("OPENCNC3D_MESH_SETTLED")
            ? mesh_geometry_settled(key,(tri_limit-triFirst)*3)
            : mesh_geometry_find(key,(tri_limit-triFirst)*3);
        output.geometry=geometry;
        /* Wind-driven opaque sun casters need positions only. Keep their exact
           full-loop vertex order, shared pose buffer and normal mesh draw state. */
        if(geometry && frameCache && depthOnly && !geometry->gpu && shroudKeyed
            && !deformed && !anim && !wob && !mesh.sway.empty() && swayLean>-1.0e30f
            && (!extraMat || mesh_perf_switch("OPENCNC3D_MESH_WIND_MATRIX"))
            && !mesh.gpuSpinRoles && turyaw==0 && !mesh.gpuHasTread && g_fanTex<0
            && !g_meshTransientColor && !g_meshBakePass && !g_meshShadowPass && !nrmOut
            && !g_meshFragmentCollect && !g_meshGroundPerVertex && pass==MODE_OPAQUE
            && mesh_perf_switch("OPENCNC3D_MESH_SHARED_POSITIONS")
            && mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT")
            && mesh_perf_switch("OPENCNC3D_MESH_WIND_DEPTH")) {
            size_t count=0;
            for(size_t triangle=triFirst;triangle<tri_limit;triangle++)
                if((int)tris[triangle].mode==MODE_OPAQUE)count+=3;
            /* Posed by the card when it can (mesh_wind_gpu.h), by the CPU below when not.
               The last corner's position is not kept: a depth run restores no current
               attribute from it. */
            if(count && mesh_wind_gpu_pose(*geometry,mesh,triFirst,tri_limit,pass,count,cx,cz,rc,rs,ground,ylift,
                    swayLean,swayA1,swayB1,swayA2,swayB2,extraMat)) {
                MeshBatchEntry draw;
                bool ready=false;
                try {draw.runs.push_back({-2,-1,false,0,count});ready=true;}
                catch(const std::bad_alloc&) {}
                if(ready) {
                    draw.positionVbo=draw.vbo=geometry->gpu;draw.bytes=count*3*sizeof(float);
                    draw.last={};
                    memcpy(draw.lo,geometry->lo,sizeof draw.lo);memcpy(draw.hi,geometry->hi,sizeof draw.hi);
                    mesh_batch_draw(draw,*src,house,pass,true,false);
                    mesh_batch_frame_keep(batchKey,draw);return;
                }
            }
            if(count && mesh_wind_positions_prepared(mesh,triFirst,tri_limit,pass,count,cx,cz,rc,rs,ground,ylift,
                    swayLean,swayA1,swayB1,swayA2,swayB2,extraMat,windLow,windHigh)) {
                if(mesh_wind_direct_verify_enabled())windVerifyDepth=true;
                else if(mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT_UPLOAD_OK")) {
                    MeshBatchEntry draw;
                    bool ready=false;
                    try {draw.runs.push_back({-2,-1,false,0,count});ready=true;}
                    catch(const std::bad_alloc&) {}
                    if(ready) {
                        draw.positionVbo=mesh_geometry_upload(*geometry,g_meshGeometryUpload.data(),count);
                        if(draw.positionVbo) {
                            draw.vbo=draw.positionVbo;draw.bytes=count*3*sizeof(float);
                            draw.last={};
                            memcpy(draw.last.p,&g_meshGeometryUpload[(count-1)*3],sizeof draw.last.p);
                            memcpy(geometry->lo,windLow,sizeof geometry->lo);
                            memcpy(geometry->hi,windHigh,sizeof geometry->hi);geometry->boundsValid=true;
                            memcpy(draw.lo,windLow,sizeof draw.lo);memcpy(draw.hi,windHigh,sizeof draw.hi);
                            g_meshWindDepthDraws++;g_meshWindDepthVertices+=count;
                            mesh_batch_draw(draw,*src,house,pass,true,false);
                            mesh_batch_frame_keep(batchKey,draw);return;
                        }
                    }
                }
            }
            if(count && !windVerifyDepth)g_meshWindDepthFallbacks++;
        }
        if(geometry && !output.attributesKey.empty()
            && (geometry->gpu || mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT"))) {
            const MeshBatchEntry* attributes=mesh_batch_kept_find(output.attributesKey);
            if(attributes && attributes->compact
                && geometry->gpu && geometry->gpuCount==attributes->bytes/sizeof(MeshBatchAttributes)) {
                /* The bake under the verifier walks the full loop instead and compares
                   what it made with the shared pose and the kept store (below). */
                if(rigidAttributes && mesh_rigid_attributes_mode()==2)rigidVerifyAttributes=attributes;
                else if(g_meshBakePass && mesh_wind_direct_verify_enabled())bakeVerifyAttributes=attributes;
                else {
                    MeshBatchEntry draw=*attributes;draw.positionVbo=geometry->gpu;
                    memcpy(draw.lo,geometry->lo,sizeof draw.lo);memcpy(draw.hi,geometry->hi,sizeof draw.hi);
                    if(g_meshBakePass){g_meshBakeShareDraws++;g_meshBakeShareVertices+=geometry->gpuCount;}
                    if(rigidAttributes)g_meshRigidAttributeHits++;
                    mesh_batch_draw(draw,*src,house,pass,depthOnly,nrmOut);return;
                }
            }
            if(!rigidAttributes && attributes && attributes->compact && !geometry->gpu && shroudKeyed
                && !deformed && !anim && !wob
                && (!extraMat || mesh_perf_switch("OPENCNC3D_MESH_WIND_MATRIX")) && !mesh.gpuSpinRoles
                && turyaw==0 && !mesh.gpuHasTread && g_fanTex<0
                && !g_meshTransientColor && !g_meshBakePass && !depthOnly && !g_meshFragmentCollect
                && !g_meshGroundPerVertex && (pass==MODE_OPAQUE || pass==MODE_CUTOUT)
                && mesh_perf_switch("OPENCNC3D_MESH_SHARED_POSITIONS")
                && mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT")) {
                const size_t count=attributes->bytes/sizeof(MeshBatchAttributes);
                if(mesh_wind_gpu_pose(*geometry,mesh,triFirst,tri_limit,pass,count,cx,cz,rc,rs,ground,ylift,
                                      swayLean,swayA1,swayB1,swayA2,swayB2,extraMat)) {
                    MeshBatchEntry draw;
                    bool copied=false;
                    try {draw=*attributes;copied=true;} catch(const std::bad_alloc&) {}
                    if(copied) {
                        draw.positionVbo=geometry->gpu;
                        memcpy(draw.lo,geometry->lo,sizeof draw.lo);memcpy(draw.hi,geometry->hi,sizeof draw.hi);
                        mesh_batch_draw(draw,*src,house,pass,depthOnly,nrmOut);return;
                    }
                }
                if(mesh_wind_positions_prepared(mesh,triFirst,tri_limit,pass,count,cx,cz,rc,rs,ground,ylift,
                                              swayLean,swayA1,swayB1,swayA2,swayB2,extraMat,windLow,windHigh)) {
                    if(mesh_wind_direct_verify_enabled())windVerifyAttributes=attributes;
                    else if(mesh_perf_switch("OPENCNC3D_MESH_WIND_DIRECT_UPLOAD_OK")) {
                        MeshBatchEntry draw;
                        bool copied=false;
                        try {
                            draw=*attributes;copied=true;
                        } catch(const std::bad_alloc&) {}
                        if(copied) {
                            draw.positionVbo=mesh_geometry_upload(*geometry,g_meshGeometryUpload.data(),count);
                            if(draw.positionVbo) {
                                memcpy(geometry->lo,windLow,sizeof geometry->lo);
                                memcpy(geometry->hi,windHigh,sizeof geometry->hi);geometry->boundsValid=true;
                                memcpy(draw.lo,windLow,sizeof draw.lo);memcpy(draw.hi,windHigh,sizeof draw.hi);
                                g_meshWindDirectDraws++;g_meshWindDirectVertices+=count;
                                mesh_batch_draw(draw,*src,house,pass,depthOnly,nrmOut);return;
                            }
                        }
                    }
                }
                if(!windVerifyAttributes)g_meshWindDirectFallbacks++;
            }
        }
    }
    /* The fast wind paths above need only the shared GPU positions and bounds.
       Allocate the CPU corners only for a draw that actually walks them. A
       refused allocation retains the original vertex path for this draw. */
    if (geometry && !mesh_geometry_materialize(*geometry)) {
        geometry = NULL;
        output.geometry = NULL;
        bakeVerifyAttributes = NULL;
        rigidVerifyAttributes = NULL;
    }
    bool compareDepthDirect=false;
    float depthLow[3],depthHigh[3];
    if(mesh_depth_direct_mode() && geometry && frameCache && !promote && depthOnly && !geometry->gpu
        && !g_meshFragmentCollect && !deformed && !anim && turyaw==0 && rotor==0
        && swayLean<=-1.0e30f && !g_meshGroundPerVertex && g_meshFillY>=1.0e38f
        && !g_meshNeutralStone && g_fanTex<0 && !whiten_packed) {
        const bool check=mesh_depth_direct_mode()==2;
        const bool store=mesh_perf_switch("OPENCNC3D_MESH_DEPTH_DIRECT_STORE_OK");
        if(mesh_depth_direct_prepare(*src,mesh,*geometry,triFirst,tri_limit,extraMat,cx,cz,ground,ylift,
                rc,rs,wob,wsx,wcx,wsz,wcz,check||!store,depthLow,depthHigh)) {
            if(check)compareDepthDirect=true;
            else if(store) {
                try {
                    MeshBatchEntry draw;const size_t count=g_meshGeometryUpload.size()/3;
                    draw.runs.push_back({-2,-1,false,0,count});
                    draw.positionVbo=mesh_geometry_upload(*geometry,g_meshGeometryUpload.data(),count);
                    if(draw.positionVbo) {
                        draw.vbo=draw.positionVbo;draw.bytes=count*3*sizeof(float);draw.last={};
                        memcpy(draw.lo,depthLow,sizeof draw.lo);memcpy(draw.hi,depthHigh,sizeof draw.hi);
                        memcpy(geometry->lo,depthLow,sizeof geometry->lo);memcpy(geometry->hi,depthHigh,sizeof geometry->hi);geometry->boundsValid=true;
                        g_meshDepthDraws++;mesh_batch_draw(draw,*src,house,pass,true,false);
                        mesh_batch_frame_keep(batchKey,draw);return;
                    }
                } catch(const std::bad_alloc&) {}
            }
        }
        if(!compareDepthDirect)g_meshDepthFallbacks++;
    }
    /* Active fragments reuse exact resolved positions and immutable source
       preparation across passes. Every excluded varying effect keeps this loop. */
    if(geometry && !g_meshNeutralStone && g_meshFragmentCollect && isEbld
        && mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PREPARE")
        && !deformed && !anim && !wob && !mesh.gpuHasTread && !mesh.gpuSpinRoles
        && swayLean<=-1.0e30f && g_fanTex<0 && !uvHook && !whiten_packed
        && g_meshFillY>=1.0e38f && !g_meshGroundPerVertex
        && g_meshTreeGain==1.0f && g_meshTintR==255 && g_meshTintG==255 && g_meshTintB==255
        && (normalPreparedWithoutFog || !g_objShroud || g_meshNoShroud || mesh_shroud_clear(mesh,cx,cz))
        && mesh_prepare_fragment(output,*src,mesh,*geometry,triFirst,tri_limit,pass,
                                 depthOnly,nrmOut,hasX2,extraMat,rc,rs,house)) {
        if(normalPreparedWithoutFog)++g_meshNormalUnshadedPrepared;
        if(!output.fragmentQueued)output.finish(batchKey,*src,house,pass,depthOnly,nrmOut,frameCache&&!promote);
        return;
    }
    MeshBatch preparedDraw;
    bool comparePrepared=false;
    const int preparedMode=(compareDepthDirect||directGlowWitness.active)?0:mesh_prepared_draw_mode();
    if(preparedMode && batch && !glowKeep && !deformed && !anim && swayLean<=-1.0e30f
        && !g_meshGroundPerVertex && !uvHook && !whiten_packed && g_fanTex<0
        && g_meshFillY>=1.0e38f && !g_meshNeutralStone && g_meshTreeGain==1.0f
        && g_meshTintR==255 && g_meshTintG==255 && g_meshTintB==255
        && pass!=MODE_SHADOW
        && (normalPreparedWithoutFog || !g_objShroud || g_meshNoShroud || mesh_shroud_clear(mesh,cx,cz))
        && mesh_prepared_draw(preparedDraw,*src,mesh,geometry,triFirst,tri_limit,pass,depthOnly,nrmOut,
            hasX2,extraMat,cx,cz,ground,ylift,rc,rs,wob,wsx,wcx,wsz,wcz,turyaw,rotor,preparedMode==2)) {
        if(normalPreparedWithoutFog)++g_meshNormalUnshadedPrepared;
        if(preparedMode==2) comparePrepared=true;
        else {
            output.vertices.swap(preparedDraw.vertices);output.entry=std::move(preparedDraw.entry);
            output.current=preparedDraw.current;
            if(glowKeep)mesh_glow_keep(batchKey,output,*src,house,pass,depthOnly,nrmOut);
            else output.finish(batchKey,*src,house,pass,depthOnly,nrmOut,frameCache&&!promote);
            return;
        }
    }
    if (batch) output.prepare((tri_limit-triFirst)*3);
    if(omitNormalRgb)++g_meshNormalUnshadedLoops;
    int shroudPerVertex = -1;
    /* The node's animation delta, lerped once per PART rather than once per triangle:
       every triangle of a part reads the same two baked frames with the same mix. */
    float am[12];
    size_t amPart = (size_t)-1;

    for (size_t i = triFirst; i < tri_limit; i++) {
        while (pi + 1 < nparts && (int)i >= mesh.parts[pi].tri0 + mesh.parts[pi].ntris)
            pi++;
        /* The pass test first: everything between here and the vertices is per-part
           arithmetic with no side effect, so a triangle of another pass skips all of it. */
        const PackTri& t = tris[i];
        if ((int)t.mode != pass)
            continue;
        const PackPart* part = nparts ? &mesh.parts[pi] : NULL;
        float psn = 0.0f, pcs = 1.0f;
        bool spin = false;
        /* The node's animation delta for this frame, lerped between the two baked
           frames. Lerping a matrix elementwise is only valid because the baker resampled
           densely enough that consecutive frames are close; that is the baker's contract
           and the reason the interpolation lives there and not here. */
        bool amOn = false;
        if (anim) {
            if (!mesh.animVis.empty()
                && !mesh.animVis[(size_t)af0 * nparts + pi])
                continue;                       /* node absent on this frame */
            if (pi != amPart) {
                const float* m0 = &mesh.animMat[((size_t)af0 * nparts + pi) * 12];
                const float* m1 = &mesh.animMat[((size_t)af1 * nparts + pi) * 12];
                for (int q = 0; q < 12; q++)
                    am[q] = m0[q] + (m1[q] - m0[q]) * afMix;
                amPart = pi;
            }
            amOn = true;
        }
        if (part && part->role == ROLE_TURRET && turyaw != 0) {
            psn = tsn; pcs = tcs; spin = true;
        } else if (part && part->role == ROLE_ROTOR && rotor != 0.0f) {
            psn = rsn; pcs = rcs; spin = true;
        }
        /* TEST PROBE (fan spin). If g_fanTex >= 0 and this triangle uses it, spin its
           three verts about their own XZ centroid by g_fanAngle. Removed once judged. */
        bool fanOn = false; float fanS = 0.0f, fanC = 1.0f;
        if (!depthOnly && g_fanTex >= 0 && t.tex == g_fanTex) {
            fanS = sinf(g_fanAngle); fanC = cosf(g_fanAngle); fanOn = true;
        }
        /* RUNNING TRACK, from the wrap byte's top nibble (see g_treadPhase). One frame
           means a strip scrolled continuously; more means a flipbook whose v was
           squeezed into the first frame's band at import, so stepping frames is adding
           whole multiples of 1/frames. The offset goes on v, which the importer aimed
           ALONG the vehicle, and the strip wraps because these triangles carry the
           repeat wrap mode. A texture-coordinate offset is all it is, so the fixed
           function pipeline draws it unchanged and no shader is involved. */
        const int treadFrames = depthOnly ? 0 : (int)(t.wrap >> 4);
        float treadV = 0.0f;
        if (treadFrames == 1) {
            treadV = g_treadNow;
        } else if (treadFrames > 1) {
            const float ph = g_treadNow - floorf(g_treadNow);
            treadV = floorf(ph * (float)treadFrames) / (float)treadFrames;
        }
        /* THE BAKE PASS WANTS THE CONSOLE'S LIGHTING AND NOTHING ELSE. Textures off,
           so what reaches the target is the vertex colour alone: the shade the
           cartridge baked into this model, which is the thing the relight has to
           divide out to get back to an albedo.
           A TRIANGLE WITH NO TEXTURE IS SKIPPED, and that is the difference between
           this working and it ruining the Jeep. The baker folds the display list's
           PRIMITIVE colour into the vertex colour for the untextured combiner, so for
           those faces the vertex colour IS the whole colour rather than a shade over
           one; dividing it out would leave white. Not writing them leaves them exactly
           as they are, lit by the console as before. 1,282 triangles in a mission pack
           are of this kind. */
        if (g_meshBakePass && t.tex < 0) continue;
        if (g_meshBakePass && !g_meshBakeCutout) {
            if (t.tex < 0)
                continue;
            if (curtex != -3) { if (began) { if (batch) output.end(); else glEnd(); began = false; }
                                if (!batch) glDisable(GL_TEXTURE_2D);
                                cloak_door_textured(false);
                                curtex = -3; }
        } else if (!depthOnly
                   && (t.tex != curtex || (t.tex >= 0 && (int)t.wrap != curwrap))) {
            /* depthOnly never gets here, so curtex stays -2 for the whole call: no bind,
               no run break, and no texture coordinate below. */
            if (began) { if (batch) output.end(); else glEnd(); began = false; }
            curtex = t.tex;
            /* THE FLASH ONLY REACHES THE SOLID PASSES. A TLUT swap on the console
               recolours the CI texels of the building's own faces; it does not turn its
               SHADOW into a black slab, and the shadow's texture is exactly what carries
               its alpha -- dropping the bind there drew an opaque black diamond on the
               ground, which is what the first attempt did. The translucent pass is left
               alone for the same reason: its texture is its transparency. */
            const bool flashThis = g_meshFlash && t.mode != MODE_SHADOW
                                               && t.mode != MODE_XLU;
            if (curtex >= 0 && !flashThis) {
                /* Collected runs apply this state during their single replay. */
                if (!batch) {
                    const PackTex& tx = src->tex[curtex];
                    glEnable(GL_TEXTURE_2D);
                    glBindTexture(GL_TEXTURE_2D, livery_texture(tx, house));
                    set_wrap(t.wrap);
                }
                curwrap = (int)t.wrap;
            } else {
                if (!batch) glDisable(GL_TEXTURE_2D);
                curwrap = -1;
            }
            if (g_efxMeshGrade) efx_grade_textured(curtex>=0 && !flashThis);
            cloak_door_textured(curtex>=0 && !flashThis);
        }
        if (hasX2) {
            const bool x2=curtex>=0 && (treeBoost || (i<mesh.tfl.size() && (mesh.tfl[i]&2)!=0));
            if (x2 != curX2) {
                if (began) { if (batch) output.end(); else glEnd(); began = false; }
                if (!batch) {
                if (x2) {
                    glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &envWas);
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
                    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0f);
                } else {
                    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.0f);
                    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, envWas);
                }
                }
                if (g_efxMeshGrade) efx_grade_scale(x2 ? 2.0f : 1.0f);
                cloak_door_scale(x2 ? 2.0f : 1.0f);
                curX2 = x2;
            }
        }
        if (!began) { if (batch) output.begin(curtex,curwrap,curX2); else glBegin(GL_TRIANGLES); began = true; }
        /* Shadow quads are modelled at exactly y=0, which is the terrain plane, so they
           z-fight it and come out speckled. Lift them a hair. (A y bias rather than
           glPolygonOffset because Glide has no polygon offset.) */
        const float ybias = (t.mode == MODE_SHADOW) ? 0.012f : 0.0f;
        /* The global nudge, world space, shadow faces only. See g_shadowNudge. */
        const float snx = (t.mode == MODE_SHADOW) ? shadow_nudge_x() : 0.0f;
        const float snz = (t.mode == MODE_SHADOW) ? shadow_nudge_z() : 0.0f;
        for (int k = 0; k < 3; k++) {
            const PackVert& v = t.v[k];
            if (curtex >= 0) {
                const PackTex& tx = src->tex[curtex];
                float uu = v.u, vv = v.v;
                if (fanOn) {   /* spin the grille under a fixed triangle: rotate UV about (0.5,0.5) */
                    const float du = uu - 0.5f, dv = vv - 0.5f;
                    uu = 0.5f + du * fanC - dv * fanS;
                    vv = 0.5f + du * fanS + dv * fanC;
                }
                if (treadFrames) vv += treadV;
                if (uvHook) {
                    uu = uu * g_meshUVScaleU + g_meshUVOffU;
                    vv = vv * g_meshUVScaleV + g_meshUVOffV;
                }
                if (batch) output.uv(uu * (float)tx.uw / (float)tx.w,
                             vv * (float)tx.uh / (float)tx.h);
                else glTexCoord2f(uu * (float)tx.uw / (float)tx.w,
                             vv * (float)tx.uh / (float)tx.h);
            }
            /* THE SHROUD ON THIS OBJECT. The console computes (SHADE - ENV) * TEXEL0
               with ENV set once per node from Shroud_Vis_At; GL_MODULATE against a
               per-vertex colour is the same equation, so the env term is subtracted
               from the vertex colour here.
               DEVIATION, deliberate and registered in known-gap notes: we sample PER
               VERTEX, at that vertex's own world position, where the cartridge samples
               once per node. Per-node cannot make a tree whose canopy straddles the
               shroud boundary read half-dark, and that half-lit tree is precisely what
               the requirement asked for. Per-vertex costs one bilinear lookup per vertex and gives
               a Gouraud gradient across the object for free.
               The subtraction must come AFTER the whiten_packed substitution, or a
               whitened part would never darken.
               None of the colour work below reaches the sun map's opaque half, which
               stores depth alone; depthOnly skips all of it. */
            if (!depthOnly) {
                unsigned char cr=0, cg=0, cb=0;
                if (!omitNormalRgb) {
                    if (whiten_packed && packed_normal_colour(v.r, v.g, v.b)) {
                        cr = cg = cb = 255;
                    } else {
                        cr = v.r; cg = v.g; cb = v.b;
                    }
                    if(g_meshNeutralStone && !g_meshNrmOut && !g_meshBakePass && !g_meshShadowPass) {
                        const float reference=160.0f*g_fx.rock_gain*1.70f/.43f;
                        cr=cg=cb=(unsigned char)std::min(255.0f,reference/(curX2?2.0f:1.0f)+.5f);
                    }
                    if(g_meshTreeGain!=1.0f&&!g_meshNrmOut&&!g_meshBakePass&&!g_meshShadowPass) {
                        cr=(unsigned char)std::min(255.0f,cr*g_meshTreeGain*(treeBoost && !(i<mesh.tfl.size()&&(mesh.tfl[i]&2))?0.5f:1.0f));
                        cg=(unsigned char)std::min(255.0f,cg*g_meshTreeGain*(treeBoost && !(i<mesh.tfl.size()&&(mesh.tfl[i]&2))?0.5f:1.0f));
                        cb=(unsigned char)std::min(255.0f,cb*g_meshTreeGain*(treeBoost && !(i<mesh.tfl.size()&&(mesh.tfl[i]&2))?0.5f:1.0f));
                    }
                    if (g_objShroud && !g_meshNoShroud) {   /* the cursor opts out; see the flag */
                        if (shroudPerVertex < 0)
                            shroudPerVertex = mesh_shroud_clear(mesh, cx, cz) ? 0 : 1;
                        if (shroudPerVertex) {
                            const float vwx = cx + (v.x * rc + v.z * rs) * MODEL_SCALE;
                            const float vwz = cz + (-v.x * rs + v.z * rc) * MODEL_SCALE;
                            const int e = (int)(shroud_env_at(vwx, vwz) * 255.0f + 0.5f);
                            cr = (unsigned char)(cr > e ? cr - e : 0);
                            cg = (unsigned char)(cg > e ? cg - e : 0);
                            cb = (unsigned char)(cb > e ? cb - e : 0);
                        }
                    }
                    /* THE SHADOW PASS. When set, every vertex of this mesh emits flat black
                       at a fixed alpha instead of its own colour, which turns any model into
                       its own silhouette. That is what makes a real projected shadow possible
                       with the ordinary mesh path -- squash the model onto the ground with
                       extraMat and draw it through this. Set and cleared by the caller, never
                       left on. */
                    if (g_meshTintR != 255 || g_meshTintG != 255 || g_meshTintB != 255) {
                        cr = (unsigned char)(((int)cr * (int)g_meshTintR) / 255);
                        cg = (unsigned char)(((int)cg * (int)g_meshTintG) / 255);
                        cb = (unsigned char)(((int)cb * (int)g_meshTintB) / 255);
                    }
                    if (g_meshFillY < 1.0e38f) {
                        /* the fill's walls darken with depth under its level (see g_meshFillY) */
                        float dk = (g_meshFillY - v.y) / 102.4f;
                        if (dk < 0.0f) dk = 0.0f;
                        if (dk > 1.0f) dk = 1.0f;
                        const float k = 1.0f - 0.45f * dk;
                        cr = (unsigned char)((float)cr * k);
                        cg = (unsigned char)((float)cg * k);
                        cb = (unsigned char)((float)cb * k);
                    }
                }
                if (nrmOut) {
                    /* the corner's normal, turned as the corner is below (the extra
                       matrix's rotation, the part's spin, the facing, the lean), and the
                       self-lit flag */
                    const size_t vi=(i-triFirst)*3+(size_t)k;
                    if (geometry && (geometry->valid[vi]&2)) {
                        const float* n=geometry->corners[vi].n;
                        output.normal(n[0],n[1],n[2]);
                    } else {
                    const float* nn = &mesh.nrm[i * 9 + (size_t)k * 3];
                    float nx = nn[0], ny = nn[1], nz = nn[2];
                    if (extraMat) {
                        const float ax = extraMat[0] * nx + extraMat[1] * ny + extraMat[2] * nz;
                        const float ay = extraMat[4] * nx + extraMat[5] * ny + extraMat[6] * nz;
                        const float az = extraMat[8] * nx + extraMat[9] * ny + extraMat[10] * nz;
                        nx = ax; ny = ay; nz = az;
                    }
                    if (spin) {
                        const float dx = nx, dz = nz;
                        nx = dx * pcs + dz * psn;
                        nz = -dx * psn + dz * pcs;
                    }
                    float normal[3] = {nx * rc + nz * rs, ny, -nx * rs + nz * rc};
                    if (wob) {
                        /* the lean turns the normal as it turns the corner below: about
                           world X, then world Z */
                        const float y1 = normal[1] * wcx - normal[2] * wsx;
                        const float z1 = normal[1] * wsx + normal[2] * wcx;
                        const float x2 = normal[0] * wcz - y1 * wsz;
                        const float y2 = normal[0] * wsz + y1 * wcz;
                        normal[0] = x2; normal[1] = y2; normal[2] = z1;
                    }
                    if (geometry) {
                        memcpy(geometry->corners[vi].n,normal,sizeof normal);
                        geometry->valid[vi] |= 2;
                    }
                    if (batch) output.normal(normal[0],normal[1],normal[2]);
                    else glNormal3f(normal[0],normal[1],normal[2]);
                    }
                    if (batch) output.color(255, 255, 255,
                               (i < mesh.tfl.size() && (mesh.tfl[i] & 1)) ? 255 : 0);
                else glColor4ub(255, 255, 255,
                               (i < mesh.tfl.size() && (mesh.tfl[i] & 1)) ? 255 : 0);
                } else if (g_meshBakePass) {
                    if (batch) output.color(cr, cg, cb, 255);
                    else glColor4ub(cr, cg, cb, 255); /* shade; alpha marks the class */
                } else if (g_meshShadowPass) {
                    if (batch) output.color(0, 0, 0, g_meshShadowAlpha);
                    else glColor4ub(0, 0, 0, g_meshShadowAlpha);
                } else if (g_meshFlash && t.tex >= 0 && t.mode != MODE_SHADOW
                           && t.mode != MODE_XLU) {
                    if (batch) output.color(cr, cg, cb, g_meshAlphaScale);
                    else glColor4ub(cr, cg, cb, g_meshAlphaScale);
                } else {
                    /* a kept glow piece is walked at full opacity; mesh_glow_keep
                       applies this draw's (glowKeep excludes the flash above) */
                    const int alphaScale = glowKeep ? 255 : (int)g_meshAlphaScale;
                    const unsigned char alpha=(unsigned char)(((int)v.a * alphaScale) / 255);
                    if (batch) output.color(cr, cg, cb, alpha);
                    else glColor4ub(cr, cg, cb, alpha);
                }
            }
            const size_t vi=(i-triFirst)*3+(size_t)k;
            if (geometry && (geometry->valid[vi]&1)) {
                const float* p=geometry->corners[vi].p;
                output.vertex(p[0],p[1],p[2]);
            } else {
            float vx = v.x, vy = v.y, vz = v.z;
            /* (the weights cover the model's own triangles; the borrowed shadow plate
               after them stays put) */
            if (swayLean > -1.0e30f && i * 6 < mesh.sway.size()) {
                /* (pack units, 1024 a cell; the lab's numbers are in cells) */
                const unsigned char* w = &mesh.sway[i * 6 + (size_t)k * 2];
                const float m = swayLean * (float)w[0] * (1.0f / 255.0f);
                float up = -0.6f * m * m;
                if (w[1] && mesh.swayPh.size() == mesh.sway.size() * 2) {
                    /* sin(a + ph) and sin(b + 1.7 ph), from the phases kept per corner */
                    const float* q = &mesh.swayPh[i * 12 + (size_t)k * 4];
                    up += swayFlutterScale * (float)w[1] * (1.0f / 255.0f)
                        * (swayA1 * q[1] + swayB1 * q[0]
                           + 0.55f * (swayA2 * q[3] + swayB2 * q[2]));
                }
                vx += swayWindX * m;
                vy += 1024.0f * up;
                vz += swayWindZ * m;
            }
            if (vy > g_meshFillY) vy = g_meshFillY;
            if (extraMat) {
                /* A RUNTIME 3x4, same convention as the baked animation delta below.
                   Its one user today is a debris chunk's tumble, which the console
                   builds per particle from three eulers -- baked keyframes cannot
                   express that, and a second draw path for it would be a second place
                   for the vertex pipeline to drift. */
                const float bx = extraMat[0] * vx + extraMat[1] * vy + extraMat[2]  * vz + extraMat[3];
                const float by = extraMat[4] * vx + extraMat[5] * vy + extraMat[6]  * vz + extraMat[7];
                const float bz = extraMat[8] * vx + extraMat[9] * vy + extraMat[10] * vz + extraMat[11];
                vx = bx; vy = by; vz = bz;
            }
            if (amOn) {
                /* v' = M * v + t, in MESH units, against the ALREADY-POSED vertex.
                   See the PKB note by PackClip for why this is a delta and not the
                   node's pose. */
                const float ax = am[0] * vx + am[1] * vy + am[2]  * vz + am[3];
                const float ay = am[4] * vx + am[5] * vy + am[6]  * vz + am[7];
                const float az = am[8] * vx + am[9] * vy + am[10] * vz + am[11];
                vx = ax; vy = ay; vz = az;
            }
            if (spin) {
                /* rotate about the part's mount pivot, same sense as facing_rot */
                const float dx = vx - part->px, dz = vz - part->pz;
                vx = part->px + dx * pcs + dz * psn;
                vz = part->pz - dx * psn + dz * pcs;
            }
            /* fan UV spin handled at glTexCoord, not here */
            const float mx = vx * rc + vz * rs;
            const float mz = -vx * rs + vz * rc;
            if (wob) {
                /* World X then world Z, the console's own order. Done in CELL space,
                   after MODEL_SCALE, so the lean pivots about the object's own anchor
                   on the ground rather than about the mesh origin. */
                float lx = mx * MODEL_SCALE;
                float ly = vy * MODEL_SCALE + ybias + ylift;
                float lz = mz * MODEL_SCALE;
                const float y1 = ly * wcx - lz * wsx;      /* rotate about world X */
                const float z1 = ly * wsx + lz * wcx;
                const float x2 = lx * wcz - y1 * wsz;      /* then about world Z    */
                const float y2 = lx * wsz + y1 * wcz;
                if (batch) output.vertex(cx + x2 + snx, y2 + ground, cz + z1 + snz);
                else { glVertex3f(cx + x2 + snx, y2 + ground, cz + z1 + snz); g_meshImmVerts++; }
            } else {
                const float wx = cx + mx * MODEL_SCALE + snx;
                const float wz = cz + mz * MODEL_SCALE + snz;
                /* PER-VERTEX GROUND, for meshes that reach past their own cell. See
                   g_meshGroundPerVertex. */
                const float g = g_meshGroundPerVertex ? terrain_y(wx, wz) : ground;
                if (batch) output.vertex(wx, vy * MODEL_SCALE + ybias + ylift + g, wz);
                else { glVertex3f(wx, vy * MODEL_SCALE + ybias + ylift + g, wz); g_meshImmVerts++; }
            }
                if (geometry) {
                    memcpy(geometry->corners[vi].p,output.current.p,3*sizeof(float));
                    geometry->valid[vi] |= 1; g_meshGeometryBuilds++;
                }
            }

        }
    }
    if (began) { if (batch) output.end(); else glEnd(); }
    if (g_efxMeshGrade) { efx_grade_textured(false); efx_grade_scale(1.0f); }
    cloak_door_scale(1.0f);
    if (curX2 && !batch) {
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.0f);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, envWas);
    }
    mesh_direct_glow_compare(directGlowWitness,output);
    if(comparePrepared)mesh_prepared_draw_compare(output,preparedDraw,mesh.name,pass);
    if(compareDepthDirect)mesh_depth_direct_compare(output,depthLow,depthHigh);
    if(windVerifyDepth) {
        g_meshWindDepthVerified++;
        if(!mesh_wind_depth_verify(output,windLow,windHigh))g_meshWindDepthMismatches++;
    }
    if(windVerifyAttributes) {
        g_meshWindDirectVerified++;
        if(!mesh_wind_direct_verify(output,*windVerifyAttributes,windLow,windHigh))g_meshWindDirectMismatches++;
    }
    if(rigidVerifyAttributes) {
        g_meshRigidAttributeVerified++;
        if(!mesh_bake_share_verify(output,*rigidVerifyAttributes,*geometry)) {
            if(g_meshRigidAttributeBad<8)fprintf(stderr,"MESHRIGIDATTRIBUTES|mismatch|mesh=%s|pass=%d\n",mesh.name,pass);
            g_meshRigidAttributeBad++;
        }
        /* The diagnostic image uses the original CPU attributes it just made. */
        output.attributesKey=MeshKey();
    }
    if(bakeVerifyAttributes) {
        g_meshBakeShareVerified++;
        if(!mesh_bake_share_verify(output,*bakeVerifyAttributes,*geometry)) {
            if(g_meshBakeShareMismatches<8)
                fprintf(stderr,"MESHBAKESHARE|mismatch|mesh=%s|pass=%d|count=%zu\n",mesh.name,pass,output.vertices.size());
            g_meshBakeShareMismatches++;
        }
    }
    if (batch && glowKeep) mesh_glow_keep(batchKey,output,*src,house,pass,depthOnly,nrmOut);
    else if (batch) output.finish(batchKey,*src,house,pass,depthOnly,nrmOut,frameCache && !promote);
}

WallArt g_wallArt[5];
bool g_wallArtReady = false;
bool g_wallArtUsable = false;
const char* const WALL_NAME[5] = { "SBAG", "CYCL", "BRIK", "BARB", "WOOD" };

void wall_art_init(void)
{
    static const char* const SUF[4] = { "", "_L", "_T", "_X" };
    char key[16];
    int nbody = 0, nsha = 0;
    for (int t = 0; t < 5; t++) {
        for (int v = 0; v < 4; v++) {
            snprintf(key, sizeof key, "%s%s",  WALL_NAME[t], SUF[v]);
            g_wallArt[t].body[v] = wall_mesh_named(key);
            if (g_wallArt[t].body[v] >= 0) nbody++;
            snprintf(key, sizeof key, "%sD%s", WALL_NAME[t], SUF[v]);
            g_wallArt[t].dmgd[v] = wall_mesh_named(key);
            snprintf(key, sizeof key, "%sS%s", WALL_NAME[t], SUF[v]);
            g_wallArt[t].sha4[v] = wall_mesh_named(key);
            if (g_wallArt[t].sha4[v] >= 0) nsha++;
        }
        for (int k = 0; k < 11; k++) {
            snprintf(key, sizeof key, "%sS%d", WALL_NAME[t], k);
            g_wallArt[t].sha11[k] = wall_mesh_named(key);
            if (g_wallArt[t].sha11[k] >= 0) nsha++;
        }
    }
    /* All eight SBAG/BRIK shadow sets bake (0,0,0,89) as of the PRIM-colour fix in
       tools/bakery/bake5.py (bake_mesh_prim). They always DID share one RDP state --
       rendermode xlu, combiner prim_shade (RGB = PRIM * SHADE, A = PRIM_A), untextured,
       PRIM (0,0,0,89) on every one of them -- and the reason BRIKS_L and BRIKS_T used to
       bake OPAQUE light grey was that the baker kept only SHADE and those two carry a
       WHITE shade where their six siblings carry black. Folding PRIM back in makes
       0 * 255 = 0 and the whole set identical, which is what the console draws. The
       deliberate drop that used to live here (and its known-gap notes entry) is closed;
       the comment it left behind correctly predicted its own cause. */

    /* REFUSE TO DRAW on a stale pack. Before the wall bake landed, the pack's SBAG /
       CYCL / BRIK / BARB / WOOD type entries aliased the BULLET meshes (dl_01051A0 the
       DRAGON body, dl_0102848 the 120MM slab, dl_0100250 ATOMICUP), so a naive lookup
       drew sandbags as MISSILES STANDING ON END -- a wrong answer convincing enough to
       be reported as art. Twenty body meshes is the whole four-set of all five types;
       anything less means the pack was not re-baked and nothing may be drawn. */
    g_wallArtReady = true;
    g_wallArtUsable = (nbody == 20);
    if (g_wallArtUsable) {
        fprintf(stderr, "walls: %d of 20 wall meshes and %d shadow meshes resolved "
                        "from the pack\n", nbody, nsha);
    } else {
        fprintf(stderr, "walls: ONLY %d of 20 wall meshes resolved from the pack -- "
                        "DRAWING NOTHING. This pack predates the wall bake and its "
                        "SBAG/CYCL/BRIK/BARB/WOOD entries alias BULLET meshes; walls "
                        "would render as missiles standing on end. Re-bake with "
                        "tools/bakery/bake5.py.\n", nbody);
    }
}
