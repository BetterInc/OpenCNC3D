#ifndef CNC3D_TERRAIN_SURFACE_H
#define CNC3D_TERRAIN_SURFACE_H
#include "ground_mem.h"   /* the material read's measured peak and its restore switch */

/* Enhanced terrain detail is real bounded displacement over the native heightfield.
   A saved physical-rock matte supplies height. Every pass uses this one cached mesh;
   there is no shadow-only cliff proxy. Missing packs leave the native surface intact.
   C3DSURF\0, LE u32 version, cell, count; keys name[16],tid/u16,icon/u16,
   variant/u8,game/u8,reserved/u16; then one L8 height tile per key. */
struct TerrainSurfaceCell {
    int x=0,z=0,tile=-1;
    float uv[4]={0,0,0,0};
};
struct TerrainSurfaceVert { float p[3],uv[2],n[4],mu[2]; };
struct TerrainSurfaceRecord { int x,z,first,count; float light[4]; bool known,active; };
/* THE HALF OF A BUILD THAT NO BUILDING PAD CAN CHANGE. A placement, sale or loss
   anywhere on the map moves g_padEpoch, and with it the surface key; what follows
   from the pads is the lift's pad test and everything after it. The coast cut (one
   readback of the whole terrain atlas), the distance transform and its taper, and
   each node's raw template height are all functions of the cells, the atlas texels
   and the relief height alone, so they are kept here and reused while those match.
   The atlas texels are covered by the GL state cache's write watch: any upload,
   copy or delete that reaches the atlas name moves g_glsWatchGen. */
struct TerrainSurfaceBase {
    bool valid=false;
    std::string key;                       // the surface key without the pad epoch
    GLuint atlas=0;unsigned coastGen=0;
    int steps=0,gridW=0,gridH=0;
    std::vector<TerrainSurfaceCell> cells; // compared whole
    std::vector<float> height;             // land ? template height*relief : 0, per node of each templated cell, build order
    std::vector<unsigned char> water;      // the coast cut per lattice node; empty without an atlas
    std::vector<float> taper;              // the land-side taper per lattice node, beside water
    float width=0;
};
struct TerrainSurfaceState {
    std::string theater,key;
    int cell=0,steps=8,fw=0,fh=0;
    unsigned epoch=0,gen=0,pad=0;
    bool tried=false,ready=false,failed=false;
    std::vector<unsigned char> tiles;
    std::map<unsigned,int> td;
    std::map<std::string,int> ra;
    std::vector<float> lift;
    std::vector<TerrainSurfaceCell> source;
    std::vector<TerrainSurfaceVert> vertices;
    std::vector<float> colour;
    std::vector<TerrainSurfaceRecord> records;
    GLuint geo=0,col=0,cb=0,material=0;
    int materialCell=0,materialCols=0,materialRows=0;
    std::vector<float> cbCoordinates;
    std::vector<int> recordAt,cbMasks;
    std::vector<float> cbEdges;
    long triangles=0;
    TerrainSurfaceBase base;
    /* SLOTS (OPENCNC3D_SURFACE_SLOTS). A full build gives every cell that is raised
       with the pads left out a record of its own, in cell order, whether or not it is
       raised now; an inactive record is never drawn, so the triangles drawn and their
       order are the full build's. A pad can only take lift away, so no pad can raise a
       cell without a record, and a pad change re-lays only the records whose inputs
       moved. slotAt is each cell's record or -1; emitCorners the padded corners the
       records were laid from. */
    bool slotted=false;
    std::vector<int> slotAt;
    std::vector<unsigned char> emitCorners;
    /* For the local lift (terrain_surface_tail_local): each cell's place in the build's
       cell order and its first node in base.height (-1 without a template), and which
       cells had a padded corner when the lift was last computed. */
    std::vector<int> cellOrder,cellHeight;
    std::vector<unsigned char> padCells;
    bool orderOk=false;
    /* The lift nodes the last patch changed, and the epochs it moved the surface from
       and to, so ground_rev_sync need not compare the whole lattice again. */
    std::vector<int> liftMoved;
    unsigned liftFrom=0,liftTo=0;
};
extern TerrainSurfaceState g_terrainSurface;
static bool terrain_surface_on(void)
{ return fx_unified_lighting() && g_fx.terrain_relief && fx_texset_get()==FX_TEX_ENH && g_fx.terrain_relief_height>0.0f; }
static bool terrain_surface_bed_bias(void)
{ return terrain_surface_on() && g_terrainSurface.ready; }
// A successfully uploaded cell owns the visible surface in every pass. The
// native two-triangle slab is a fallback, never a second layer underneath it.
static bool terrain_surface_has_cell(int x,int z)
{
    const auto& S=g_terrainSurface;
    return terrain_surface_on() && S.ready && S.geo && S.col && x>=0 && z>=0
        && x<g_gridW && z<g_gridH && S.recordAt.size()==(size_t)g_gridW*g_gridH
        && S.recordAt[(size_t)z*g_gridW+x]>=0;
}
static std::string terrain_surface_theater(void)
{
    if(g_raModule) return !strcmp(g_pack.theater,"RASNOW")?"RA_SNOW":!strcmp(g_pack.theater,"RATEMP")?"RA_TEMPERAT":"RA_INTERIOR";
    return g_pack.theater;
}
void terrain_surface_release_geometry(void);
static void terrain_surface_free(void)
{ terrain_surface_release_geometry();if(g_terrainSurface.material)glDeleteTextures(1,&g_terrainSurface.material);g_terrainSurface=TerrainSurfaceState(); }
void terrain_surface_material_place(std::vector<unsigned char>& atlas,int width,int pitch,int cols,
                                           unsigned cell,unsigned i,const unsigned char* tile);
bool terrain_surface_material_read_whole(FILE* f,const std::vector<unsigned char>& surface,
                                                std::vector<unsigned char>& atlas,unsigned* cellOut,unsigned* countOut,
                                                int* colsOut,int* rowsOut,int* widthOut,int* heightOut);
bool terrain_surface_material_read_tiles(FILE* f,const std::vector<unsigned char>& surface,
                                                std::vector<unsigned char>& atlas,unsigned* cellOut,unsigned* countOut,
                                                int* colsOut,int* rowsOut,int* widthOut,int* heightOut);
void terrain_surface_material_load(const std::vector<unsigned char>& surface);
GLuint terrain_surface_normal_program(void);
bool terrain_surface_load(void);
static int terrain_surface_td_tile(unsigned tid,unsigned icon,int var)
{
    const auto& m=g_terrainSurface.td;auto i=m.find((tid<<16)|(icon<<2)|(unsigned)var);return i==m.end()?-1:i->second;
}
static int terrain_surface_ra_tile(const char* name,int icon,int var)
{
    const auto& m=g_terrainSurface.ra;auto i=m.find(terrain_grass_ra_key(name,icon,var));return i==m.end()?-1:i->second;
}
float terrain_surface_tile_height(int tile,float x,float z);
/* ---- the ground revision grid's producer (g_groundRev, declared with g_padEpoch) ----
   The lift the rest of the frame sees is terrain_surface_height's: the surface's lattice
   while it is on, ready and of this ground generation, and zero otherwise. */
static bool ground_rev_lift_now(unsigned* surface)
{
    const TerrainSurfaceState& S=g_terrainSurface;
    const bool live=terrain_surface_on() && S.ready && S.gen==g_groundGen && S.fw>=2 && S.fh>=2;
    *surface=live?S.epoch:0;return live;
}
static bool ground_patch_on(void){ return mesh_perf_switch("OPENCNC3D_GROUND_PATCH"); }
inline bool ground_patch_verify(void)
{ static const bool on=[](){const char* v=getenv("OPENCNC3D_GROUND_PATCH_VERIFY");return v && *v && strcmp(v,"0");}();return on; }
struct GroundRevSnapshot {
    int gridW=-1,gridH=-1;unsigned gen=0,pad=0;
    std::vector<unsigned char> corners;   // corner_raw at the last sync
    std::vector<unsigned short> padCells; // independent planes can move without a shared corner moving
    bool live=false;unsigned surface=0;int fw=0,fh=0,steps=0;
    std::vector<float> lift;              // the live lift at the last sync, empty when it was not live
    bool owed=false;                      // the ground moved between pad changes: the next one is whole
};
extern GroundRevSnapshot g_groundRevSnap;
void ground_rev_sync(void);
static float terrain_surface_node(int x,int z)
{
    const TerrainSurfaceState& S=g_terrainSurface;x=std::max(0,std::min(S.fw-1,x));z=std::max(0,std::min(S.fh-1,z));
    return S.lift[(size_t)z*S.fw+x];
}
/* Milliseconds since a performance-counter stamp, for the build's own log line. */
static double terrain_surface_ms(Uint64 since)
{ return (double)(SDL_GetPerformanceCounter()-since)*1000.0/(double)SDL_GetPerformanceFrequency(); }
/* The surface key without its pad epoch (terrain_surface_key's layout: ground
   generation, pad epoch, atlas, extra, relief height, four bytes each). */
static std::string terrain_surface_key_without_pad(const std::string& key)
{ return key.size()<8?key:key.substr(0,4)+key.substr(8); }
bool terrain_surface_base_ensure(const std::vector<TerrainSurfaceCell>& cells,const std::string& key,double* msRead);
void terrain_surface_tail(const std::vector<TerrainSurfaceCell>& cells,bool pads=true);
bool terrain_surface_raised(const std::vector<float>& lift,const TerrainSurfaceCell& c);
void terrain_surface_cell_nodes(const TerrainSurfaceCell& c,std::vector<TerrainSurfaceVert>& nodes);
inline bool terrain_surface_slots_on(void)
{ static const bool on=mesh_perf_switch("OPENCNC3D_SURFACE_BASE") && mesh_perf_switch("OPENCNC3D_SURFACE_NODES") && mesh_perf_switch("OPENCNC3D_SURFACE_SLOTS");return on; }
static void terrain_surface_corners_now(std::vector<unsigned char>& out)
{
    out.resize(g_pack.corner.empty()?0:(size_t)(g_gridW+1)*(g_gridH+1));
    for(int z=0;!out.empty() && z<=g_gridH;z++)for(int x=0;x<=g_gridW;x++)out[(size_t)z*(g_gridW+1)+x]=corner_raw(x,z);
}
static void terrain_surface_pad_cells(std::vector<unsigned char>& out)
{
    const int cw=g_gridW+1;out.assign((size_t)g_gridW*g_gridH,0);
    for(int z=0;z<g_gridH;z++)for(int x=0;x<g_gridW;x++)
        out[(size_t)z*g_gridW+x]=(g_padOn[z*cw+x]||g_padOn[z*cw+x+1]||g_padOn[(z+1)*cw+x]||g_padOn[(z+1)*cw+x+1])?1:0;
}
void terrain_surface_cell_order(const std::vector<TerrainSurfaceCell>& cells);
float terrain_surface_pre_node(int gx,int gz);
/* The lift after a pad change, recomputed only where it can have moved: the lattice of
   each cell whose padded state flipped, widened by the snow blur's reach. Every node
   outside that has the same inputs it had, so it keeps its value. Each region is
   computed from the base alone, never from the lift, so overlapping regions agree.
   `moved` is told every node whose bytes changed. */
template<class F> void terrain_surface_tail_local(const std::vector<int>& flipped,F moved)
{
    TerrainSurfaceState& S=g_terrainSurface;const TerrainSurfaceBase& B=S.base;
    const int st=S.steps,fw=S.fw,fh=S.fh,cw=g_gridW+1;const bool snow=S.theater=="RA_SNOW";
    const int spacing=std::max(1,S.steps/4),reach=snow?2*spacing:0;const int kernel[5]={1,4,6,4,1};
    static std::vector<float> pre,tmp;
    for(int k:flipped) {
        const int cx=k%g_gridW,cz=k/g_gridW;
        const int x0=std::max(0,cx*st-reach),x1=std::min(fw-1,cx*st+st+reach),z0=std::max(0,cz*st-reach),z1=std::min(fh-1,cz*st+st+reach);
        const int px0=std::max(0,x0-reach),px1=std::min(fw-1,x1+reach),pz0=std::max(0,z0-reach),pz1=std::min(fh-1,z1+reach);
        const int pw=px1-px0+1;
        pre.assign((size_t)pw*(pz1-pz0+1),0);
        for(int z=pz0;z<=pz1;z++)for(int x=px0;x<=px1;x++)pre[(size_t)(z-pz0)*pw+(x-px0)]=terrain_surface_pre_node(x,z);
        if(snow) {
            const int tw=x1-x0+1;tmp.assign((size_t)tw*(pz1-pz0+1),0);
            for(int z=pz0;z<=pz1;z++)for(int x=x0;x<=x1;x++) {
                float h=0;for(int q=-2;q<=2;q++)h+=pre[(size_t)(z-pz0)*pw+(std::max(0,std::min(fw-1,x+q*spacing))-px0)]*kernel[q+2];
                tmp[(size_t)(z-pz0)*tw+(x-x0)]=h*(1.0f/16.0f);
            }
            for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++) {
                float h=0;for(int q=-2;q<=2;q++)h+=tmp[(size_t)(std::max(0,std::min(fh-1,z+q*spacing))-pz0)*tw+(x-x0)]*kernel[q+2];
                const int ccx=std::min(g_gridW-1,x/st),ccz=std::min(g_gridH-1,z/st);
                const bool pad=g_padOn[ccz*cw+ccx]||g_padOn[ccz*cw+ccx+1]||g_padOn[(ccz+1)*cw+ccx]||g_padOn[(ccz+1)*cw+ccx+1];
                float v=pad?0:h*(1.0f/16.0f);
                const size_t i=(size_t)z*fw+x;
                if(!B.water.empty())v*=B.taper[i];
                if(memcmp(&v,&S.lift[i],sizeof v)){S.lift[i]=v;moved(x,z);}
            }
        } else {
            for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++) {
                float v=pre[(size_t)(z-pz0)*pw+(x-px0)];
                const size_t i=(size_t)z*fw+x;
                if(!B.water.empty())v*=B.taper[i];
                if(memcmp(&v,&S.lift[i],sizeof v)){S.lift[i]=v;moved(x,z);}
            }
        }
    }
}
bool terrain_surface_lay_slots(const std::vector<TerrainSurfaceCell>& cells);
void terrain_surface_lift_dump(const std::vector<unsigned char>& water);
inline bool terrain_surface_verify_on(void);
void terrain_surface_lift_legacy(const std::vector<TerrainSurfaceCell>& cells,std::vector<unsigned char>& waterNodes,double* msRead,double* msLift);
void terrain_surface_cell_corners(const TerrainSurfaceCell& c,std::vector<TerrainSurfaceVert>& out);
void terrain_surface_check_slots(const std::vector<TerrainSurfaceCell>& cells,const char* what);
bool terrain_surface_patch(const std::vector<TerrainSurfaceCell>& cells,const std::string& key);
/* OPENCNC3D_SURFACE_VERIFY=1 builds every surface twice, the fast way and the full
   way, and compares the lift, the coast cut and every vertex byte for byte. */
inline bool terrain_surface_verify_on(void)
{ static const bool on=[](){const char* v=getenv("OPENCNC3D_SURFACE_VERIFY");return v && *v && strcmp(v,"0");}();return on; }
void terrain_surface_build(const std::vector<TerrainSurfaceCell>& cells,const std::string& key);
static std::string terrain_surface_key(GLuint atlas,unsigned extra)
{
    std::string s((const char*)&g_groundGen,sizeof g_groundGen);s.append((const char*)&g_padEpoch,sizeof g_padEpoch);s.append((const char*)&atlas,sizeof atlas);s.append((const char*)&extra,sizeof extra);s.append((const char*)&g_fx.terrain_relief_height,sizeof g_fx.terrain_relief_height);return s;
}

#endif
