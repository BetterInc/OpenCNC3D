#ifndef OPENCNC3D_COAST_MASK_H
#define OPENCNC3D_COAST_MASK_H
/* Authored land coverage from complete native coast images, before cell slicing.
   C3DCOAS\0, LE version/cell/count, 24-byte keys matching the grass-mask contract,
   then A8 images. A missing/invalid pack keeps the original cut, never guesses RGB.
   One pack per Tiberian Dawn bank: TEMPERAT (which also carries Red Alert's coasts,
   looked up by template name), DESERT, SAND, and WINTER and SNOW, whose 1995 tiles paint
   their water and so have no cut of their own at all (tools/bakery/pack_coast_masks.py). */
struct CoastMasks {
    bool tried=false; int cell=0;
    std::string theater;
    std::vector<unsigned char> alpha;
    std::vector<unsigned char> wet;
    std::map<unsigned,int> td;
    std::map<std::string,int> ra;
};
extern CoastMasks g_coastMasks;
static std::string coast_ra_key(const char* name,int icon,int var)
{ char b[48];snprintf(b,sizeof b,"/%d/%d",icon,var);return std::string(name)+b; }
void coast_masks_ensure(void);
static bool coast_mask_tile_wet(int tid,int icon,int var)
{
    coast_masks_ensure();const auto& M=g_coastMasks;
    auto i=M.td.find(((unsigned)tid<<16)|((unsigned)icon<<2)|(unsigned)var);
    return i!=M.td.end() && M.wet[i->second];
}
bool coast_mask_apply(unsigned char* rgba,int w,int h,size_t row,int tid,const char* name,int icon,int var);
#endif
