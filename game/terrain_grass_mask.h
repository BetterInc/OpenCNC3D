#ifndef OPENCNC3D_TERRAIN_GRASS_MASK_H
#define OPENCNC3D_TERRAIN_GRASS_MASK_H
#include <map>
#include "ground_mem.h"   /* the read's measured peak and its restore switch */

/* Explicit ground coverage from the Remaster Lab's saved Outline Checks.
   No surface is classified from RGB at runtime. The two-channel pack has:
   C3DGRAS\0, LE u32 version=1, cell, count; count 24-byte keys (name[16],
   u16 template, u16 icon, u8 variant, u8 game (0 TD/1 RA), u16 reserved),
   then count cell*cell LA8 images. L is grass coverage; A is baked ground
   shade in units of 1/128. Slot zero is neutral white for ordinary CLEAR1. */
struct TerrainGrassMasks {
    bool tried=false;
    std::string theater;
    GLuint texture=0;
    int cell=1,pitch=1,columns=1,width=1,height=1,gutter=0;
    std::vector<unsigned char> coverage; // authored mask downsampled to 24x24, about 1.2 MiB
    std::map<unsigned,int> td,td3d;
    std::map<unsigned,bool> softBoundary; // authored shore/river faces can meet ordinary ground
    std::map<std::string,int> ra;
};
extern TerrainGrassMasks g_terrainGrassMasks;

static std::string terrain_grass_ra_key(const char* name,int icon,int variant)
{ char end[40];snprintf(end,sizeof end,"/%d/%d",icon,variant);return std::string(name)+end; }

bool terrain_grass_mask_key(TerrainGrassMasks& M,const unsigned char* key,unsigned slot);

bool terrain_grass_masks_read_whole(FILE* f,TerrainGrassMasks& M,std::vector<unsigned char>& pixels,
                                           unsigned* countOut,bool* had);

bool terrain_grass_masks_read_slots(FILE* f,TerrainGrassMasks& M,std::vector<unsigned char>& pixels,
                                           unsigned* countOut,bool* had);

void terrain_grass_masks_ensure(void);

int terrain_grass_mask_td(unsigned tid,unsigned icon,int variant);
static int terrain_grass_mask_ra(const char* name,int icon,int variant)
{
    terrain_grass_masks_ensure();
    const std::map<std::string,int>& m=g_terrainGrassMasks.ra;
    std::map<std::string,int>::const_iterator it=m.find(terrain_grass_ra_key(name,icon,variant));
    return it==m.end()?-1:it->second;
}
static void terrain_grass_mask_uv(int slot,float x,float y,float* out)
{
    const TerrainGrassMasks& M=g_terrainGrassMasks;
    if(slot<0)slot=0;
    out[0]=((slot%M.columns)*M.pitch+M.gutter+x*M.cell)/(float)M.width;
    out[1]=((slot/M.columns)*M.pitch+M.gutter+y*M.cell)/(float)M.height;
}
#endif
