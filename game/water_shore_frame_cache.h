#ifndef CNC3D_WATER_SHORE_FRAME_CACHE_H
#define CNC3D_WATER_SHORE_FRAME_CACHE_H
/* Exact whole-film reuse. The key contains the ordered visible cells, source UVs,
   atlas ratios, current corner light/fog, coarse/fine choice and the existing
   geometry-generation key. Camera matrices and shader time stay live. A reference
   mode rebuilds the original complete CPU array before comparing a predicted hit.
   A refused underlying GPU store cannot accept a new metadata key. */
struct ShoreFrameInput {
    int x,z,coarse,painted;
    float uv[4],light[4],visible[4],ratio[2];
};
extern std::vector<ShoreFrameInput> g_shoreFrameInputs;
extern WaterShoreCacheKey g_shoreFrameGeometry;
extern bool g_shoreFrameValid;
extern unsigned long long g_shoreFrameOffers,g_shoreFrameHits,g_shoreFrameVerified,g_shoreFrameBad,g_shoreFrameFallbacks;
int shore_frame_mode();
static bool water_array_snapshot(int,const float*&,size_t&,GLuint&,bool);
bool shore_frame_inputs(std::vector<ShoreFrameInput>& inputs,bool painted,bool ra,bool oneSun,bool forceFine);
static bool shore_frame_matches(const std::vector<ShoreFrameInput>& inputs)
{
    return g_shoreFrameValid&&g_waterShoreCacheValid&&g_shoreFrameGeometry==g_waterShoreCacheKey
        &&inputs.size()==g_shoreFrameInputs.size()
        &&(inputs.empty()||!memcmp(inputs.data(),g_shoreFrameInputs.data(),inputs.size()*sizeof(ShoreFrameInput)));
}
void shore_frame_remember(std::vector<ShoreFrameInput>& inputs);
static void shore_frame_dump()
{
    printf("SHOREFRAMECACHE|offers=%llu|hits=%llu|verified=%llu|bad=%llu|fallbacks=%llu|bytes=%zu\n",g_shoreFrameOffers,g_shoreFrameHits,g_shoreFrameVerified,g_shoreFrameBad,g_shoreFrameFallbacks,g_shoreFrameInputs.capacity()*sizeof(ShoreFrameInput));
}

#endif
