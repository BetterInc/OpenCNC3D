#ifndef OPENCNC3D_TD_ROAD_JOIN_H
#define OPENCNC3D_TD_ROAD_JOIN_H
GLuint td_road_join_program();
struct TdRoadCell { int index=-1,slot=-1,mask=-1,variant=0; unsigned edge[4]={0,0,0,0}; };
static bool td_road_contact(const TdRoadCell& a,const TdRoadCell& b,int side)
{
    unsigned shared=a.edge[side]&b.edge[side^1];int count=0;
    for(;shared;shared&=shared-1)++count;
    return a.index>=0 && b.index>=0 && count>=3;
}
#endif
