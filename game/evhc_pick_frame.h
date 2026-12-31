#ifndef CNC3D_EVHC_PICK_FRAME_H
#define CNC3D_EVHC_PICK_FRAME_H
/* Picking calls evhc_lamp_world four times per part to build its affine frame.
   Facing, lean, altitude and ground are identical for every one of those points.
   Resolve those pure inputs once per object, preserving the original operation
   order for each point. No cross-frame cache or pose/selection policy changes. */
struct EvhcPickFrame {
    float x,z,rs,rc,scale,lift,ground,wsx,wcx,wsz,wcz;
};
EvhcPickFrame evhc_pick_frame(const SimObject& o);
void evhc_pick_frame_point(const EvhcPickFrame& F,const float* M,const float* v,float* out);
inline int evhc_pick_frame_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_EVHC_PICK_FRAME");
        if(!p)return 1; // Qualified native bundle; camera/pose arithmetic unchanged.
        return p&&!strcmp(p,"verify")?2:p&&strcmp(p,"0")?1:0;}();return mode;
}
extern unsigned long long g_evhcPickFrameObjects,g_evhcPickFramePoints,
    g_evhcPickFrameChecks,g_evhcPickFrameBad;
static bool evhc_pick_poly_equal(const ScreenPoly& a,const ScreenPoly& b) {
    if(a.ok!=b.ok||memcmp(a.d,b.d,sizeof a.d))return false;
    if(!a.ok)return true; // The original leaves the unused rectangle unwritten.
    return !memcmp(&a.c0,&b.c0,sizeof(float))&&!memcmp(&a.r0,&b.r0,sizeof(float))
        &&!memcmp(&a.c1,&b.c1,sizeof(float))&&!memcmp(&a.r1,&b.r1,sizeof(float));
}
static void evhc_pick_frame_dump() {
    printf("EVHCPICKFRAME|mode=%d|objects=%llu|points=%llu|verified=%llu|bad=%llu\n",
        evhc_pick_frame_mode(),g_evhcPickFrameObjects,g_evhcPickFramePoints,g_evhcPickFrameChecks,g_evhcPickFrameBad);
}
#endif
