#ifndef CNC3D_DESERT_DETAILS_H
#define CNC3D_DESERT_DETAILS_H

// Saved source-template placements, using the two shipped bush mesh families.
// The model pack, alternate ground matte and placement table are one capability:
// an unavailable family leaves the original source painting as the fallback.
struct DesertDetail { unsigned tid,icon,var,model;float x,z,scale,yaw; };
extern std::map<unsigned,std::vector<DesertDetail> > g_desertDetails;
extern std::map<unsigned,unsigned> g_desertDetailNeeds;
extern bool g_desertDetailHave;
static unsigned desert_detail_state(void)
{
    if(!g_desertDetailHave || g_raModule || !g_fx.enabled || g_fx.dos_classic || fx_texset_get()!=FX_TEX_ENH
       || (strcmp(g_pack.theater,"DESERT") && strcmp(g_pack.theater,"SAND")))return 0;
    return g_folHave && g_fx.fol_on?1u:0u;
}
static bool desert_detail_replaces(unsigned tid)
{
    auto it=g_desertDetailNeeds.find(tid);const unsigned s=desert_detail_state();
    return it!=g_desertDetailNeeds.end() && it->second && (s&it->second)==it->second;
}
void desert_details_load(void);
struct DesertDetailCell { int x,z;unsigned tid,key; };
extern std::vector<DesertDetailCell> g_desertDetailCells;
void desert_details_prepare(void);
void desert_details_place_chunk(int cx,int cy,std::vector<FolInst>& list,FolChunk& ch);
#endif
