#ifndef OPENCNC3D_RA3D_ROAD_JOIN_H
#define OPENCNC3D_RA3D_ROAD_JOIN_H
#include "ra3d_road_exits.h"
/* Register road exits at adjoining placements and evaluate a single continuous
   blend on either side of the shared edge. The original atlas supplies every
   pixel; map topology, heights, depth, shroud and gameplay remain unchanged. */
extern GLuint g_raRoadProgram;
extern bool g_raRoadTried;
static bool ra3d_road_slot(int slot)
{
    if(slot<0 || slot>=(int)g_ra3d.slot.size())return false;
    const std::string& n=g_ra3d.names[g_ra3d.slot[slot].name];
    return n.size()>1 && n[0]=='D' && n[1]>='0' && n[1]<='9';
}
bool ra3d_roads_ready();
void ra3d_draw_road_joins();
#endif
