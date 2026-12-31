#ifndef CNC3D_WATER_ARRAY_CACHE_H
#define CNC3D_WATER_ARRAY_CACHE_H

/* The film and crest still assemble their exact current CPU records. If those
   bytes have not changed, retain their GPU copy instead of resending client
   arrays. Shader time and uniforms stay live. Two slots, a shared 16 MiB CPU
   capacity ceiling and no larger GPU payload; editor/refusal uses client arrays. */
struct WaterArrayCacheEntry {
    GLuint vbo=0;
    std::vector<float> data;
};
extern WaterArrayCacheEntry g_waterArrayCache[2];
static bool water_shore_film_allowed(){return !g_editOn;}
extern size_t g_waterArrayCacheBytes;
extern unsigned long long g_waterArrayCacheOffers,g_waterArrayCacheHits;
extern unsigned long long g_waterArrayCacheVerified,g_waterArrayCacheBad,g_waterArrayCacheFallbacks;
int water_array_cache_mode();
static void water_array_cache_drop(WaterArrayCacheEntry& entry)
{
    if(entry.vbo)gr_glDeleteBuffers(1,&entry.vbo);
    entry.vbo=0;g_waterArrayCacheBytes-=entry.data.capacity()*sizeof(float);
    std::vector<float>().swap(entry.data);
}
static void water_array_cache_free()
{
    for(auto& entry:g_waterArrayCache)water_array_cache_drop(entry);
}
static void water_array_cache_dump()
{
    printf("WATERARRAYCACHE|offers=%llu|hits=%llu|verified=%llu|bad=%llu|fallbacks=%llu|bytes=%zu\n",
        g_waterArrayCacheOffers,g_waterArrayCacheHits,g_waterArrayCacheVerified,g_waterArrayCacheBad,
        g_waterArrayCacheFallbacks,g_waterArrayCacheBytes);
}

static bool water_array_snapshot_enabled()
{
    return !g_editOn&&water_array_cache_mode()!=0&&grass_buf_load()
        &&mesh_perf_switch("OPENCNC3D_WATER_ARRAY_LOAD_OK");
}
static bool water_array_snapshot(int slot,const float*& data,size_t& count,GLuint& vbo,bool direct)
{
    if(slot<0||slot>=2||(direct&&water_array_cache_mode()!=1))return false;
    const auto& entry=g_waterArrayCache[slot];
    if(!entry.vbo||entry.data.empty())return false;
    data=entry.data.data();count=entry.data.size();vbo=entry.vbo;return true;
}
#endif
