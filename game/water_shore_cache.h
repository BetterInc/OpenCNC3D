#ifndef CNC3D_WATER_SHORE_CACHE_H
#define CNC3D_WATER_SHORE_CACHE_H

#include <array>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

/* Static shoreline geometry only. The caller still supplies this frame's light
   and shroud at the four cell corners. Eight subdivisions match the terrain's
   relief lattice; shared triangle vertices reuse the same 81 height samples. */
struct WaterShoreNode {
    float wx, wz, y, lift, coast, contactLift;
};

struct WaterShoreCacheKey {
    unsigned ground, pad, surface, water;
    int width, height;
    float base;
    bool flatGround;
    std::string scene;

    bool operator==(const WaterShoreCacheKey& other) const
    {
        return ground == other.ground && pad == other.pad
            && surface == other.surface && water == other.water && width == other.width
            && height == other.height && base == other.base
            && flatGround == other.flatGround && scene == other.scene;
    }
};

struct WaterShoreCellNodes {
    std::array<WaterShoreNode,81> nodes;
    bool coarse=false;
    std::vector<float> film;
    std::array<float,14> filmKey{};
    bool filmPainted=false,filmCoarse=false;
    WaterShoreNode& operator[](size_t i){return nodes[i];}
    const WaterShoreNode& operator[](size_t i)const{return nodes[i];}
};

bool water_shore_flat_film(const WaterShoreCellNodes& cell);
static bool water_shore_linear_weights(const float values[4])
{ return fabsf(values[0]-values[1]-values[2]+values[3])<1e-7f; }

extern std::map<std::pair<int, int>, WaterShoreCellNodes> g_waterShoreNodes;
extern WaterShoreCacheKey g_waterShoreCacheKey;
extern bool g_waterShoreCacheValid;
extern WaterShoreCellNodes* g_waterShoreLastCell;
extern int g_waterShoreLastX, g_waterShoreLastZ;
extern size_t g_waterShoreFilmBytes;
extern unsigned long long g_waterShoreFilmOffers,g_waterShoreFilmHits;
extern unsigned long long g_waterShoreFilmVerified,g_waterShoreFilmBad,g_waterShoreFilmFallbacks;
int water_shore_film_mode();
static void water_shore_film_dump()
{
    printf("SHOREFILMCACHE|offers=%llu|hits=%llu|verified=%llu|bad=%llu|fallbacks=%llu|bytes=%zu\n",
        g_waterShoreFilmOffers,g_waterShoreFilmHits,g_waterShoreFilmVerified,g_waterShoreFilmBad,
        g_waterShoreFilmFallbacks,g_waterShoreFilmBytes);
}
static void water_shore_cache_forget()
{
    g_waterShoreNodes.clear();g_waterShoreFilmBytes=0;
    g_waterShoreLastCell=NULL;g_waterShoreCacheValid=false;
}

void water_shore_cache_prepare(void);

const WaterShoreNode& water_shore_node(int cx, int cz, int nx, int nz);

#endif
