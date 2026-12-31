/* Wheel disturbance in a Tiberium field. Host-only Enhanced VFX; no gameplay RNG,
   harvested quantity, field geometry, or model assets are changed. Include after
   the scene helpers and before draw_frame. The crystal facets and UVs are copied
   verbatim from disconnected shards of the CURRENT loaded tib3d pack. */
#ifndef CNC3D_HARVESTER_FX_MOD_H
#define CNC3D_HARVESTER_FX_MOD_H

enum { HFX_CRYSTAL, HFX_DUST, HFX_GRASS, HFX_SNOW, HFX_DIRT, HFX_KINDS, HFX_LIMIT = 768 };
/* Lighter rear-wheel spray: half the original birth rate, smaller fragments. */
static const float HFX_TRAVEL_STEP = 0.13f;
static const float HFX_REAR_CONTACT_Z = -0.34f;
struct HarvestFxShard { std::vector<Tib3dVert> v; float extent; };
struct HarvestFxParticle {
    float x,y,z,vx,vy,vz,age,life,size,angle,spin;
    unsigned seed;
    int kind, shard;
};
struct HarvestFxTrack { float x,z,travel; int frame, axle; };
extern std::vector<HarvestFxShard> g_hfxShards;
extern std::vector<HarvestFxParticle> g_hfxParticles;
extern std::map<int, HarvestFxTrack> g_hfxTracks;
extern int g_hfxFrame, g_hfxEmitters;
extern unsigned g_hfxBirths[HFX_KINDS];
extern bool g_hfxOn;
/* Draw-only diagnostic: stable bits crystal/dust/grass/snow/dirt = 1/2/4/8/16. */
extern unsigned g_hfxDrawMask;
extern GLuint g_hfxDustTex, g_hfxSourceTex;
extern const Tib3dClump* g_hfxSourceClumps;

static bool harvestfx_enhanced(void)
{
    return g_fx.enabled && !g_fx.dos_classic && g_fx.tib3d && g_tib3dHave
        && !(g_pack.theater[0]=='R' && g_pack.theater[1]=='A');
}
static void harvestfx_reset(void)
{
    g_hfxParticles.clear(); g_hfxTracks.clear(); g_hfxShards.clear(); g_hfxFrame=-1;
    g_hfxSourceTex=0; g_hfxSourceClumps=NULL;
    g_hfxEmitters=0;
    g_hfxDrawMask=(1u<<HFX_KINDS)-1u;
    for (int i=0;i<HFX_KINDS;i++) g_hfxBirths[i]=0;
}
static float hfx_random(unsigned h) { return (h & 65535u) / 65535.0f; }

/* Position-weld only to discover connected pieces: the art has split normals/UVs
   at its facets, so index connectivity alone would yield individual triangles.
   Keep the original per-corner data, including the current atlas UVs. */
struct HarvestFxPoint {
    int x,y,z;
    bool operator<(const HarvestFxPoint& b) const {
        if (x!=b.x) return x<b.x; if (y!=b.y) return y<b.y; return z<b.z;
    }
};
static int hfx_root(std::vector<int>& p, int n)
{
    while (p[n]!=n) { p[n]=p[p[n]]; n=p[n]; } return n;
}

void hfx_spawn(int kind,float x,float z,float dx,float dz,float side,unsigned seed);

static float hfx_visibility(float x,float z)
{
    const int cx=(int)floorf(x),cy=(int)floorf(z);
    if(!cell_shown(cx,cy) || shroud_cell_hidden(cx,cy)) return 0;
    return shroud_vis_at(x,z);
}
void hfx_dust_texture(void);
static void hfx_rotation(float a,float b,float* m)
{
    const float ca=cosf(a),sa=sinf(a),cb=cosf(b),sb=sinf(b);
    m[0]=cb; m[1]=sa*sb; m[2]=ca*sb;
    m[3]=0; m[4]=ca; m[5]=-sa;
    m[6]=-sb; m[7]=sa*cb; m[8]=ca*cb;
}
static void hfx_transform(float x,float y,float z,const float* m,float& ox,float& oy,float& oz)
{
    ox=m[0]*x+m[1]*y+m[2]*z;
    oy=m[3]*x+m[4]*y+m[5]*z;
    oz=m[6]*x+m[7]*y+m[8]*z;
}
void harvestfx_draw(const float* R,const float* U);
void harvestfx_dump(void);
#endif
