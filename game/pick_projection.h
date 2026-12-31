#ifndef CNC3D_PICK_PROJECTION_H
#define CNC3D_PICK_PROJECTION_H
/* A picking traversal has one camera. Reuse its original resolved constants,
   not a different matrix or approximation. The scope never survives a query;
   nested object bounds reuse the same camera. Classic/ortho keep their path. */
struct PickProjectionFrame {
    int width,height;double x,z,y,sp,cp,sy,cy,distance,aspect,f;
};
extern const PickProjectionFrame* g_pickProjection;
extern unsigned long long g_pickProjectionScopes,g_pickProjectionReused,
    g_pickProjectionPoints,g_pickProjectionChecks,g_pickProjectionBad;
inline int pick_projection_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_PICK_PROJECTION");
        if(!p)return 1; // Qualified native bundle; camera/pose arithmetic unchanged.
        return p&&!strcmp(p,"verify")?2:p&&strcmp(p,"0")?1:0;}();return mode;
}
static PickProjectionFrame pick_projection_frame(int width,int height) {
    PickProjectionFrame F;F.width=width;F.height=height;F.x=g_camX;F.z=g_camZ;
    const double p=n64_pitch();F.sp=sin(p);F.cp=cos(p);
    F.sy=sin((double)g_camYaw);F.cy=cos((double)g_camYaw);
    F.y=cam_at_y();F.distance=n64_dist_cells();F.aspect=cam_aspect(width,height);F.f=cam_f();return F;
}
struct PickProjectionScope {
    const PickProjectionFrame* previous;PickProjectionFrame frame;
    PickProjectionScope(int width,int height):previous(g_pickProjection) {
        if(!pick_projection_mode()||g_fx.dos_classic||g_camMode!=CAM_N64)return;
        if(previous&&previous->width==width&&previous->height==height){++g_pickProjectionReused;return;}
        frame=pick_projection_frame(width,height);g_pickProjection=&frame;++g_pickProjectionScopes;
    }
    ~PickProjectionScope(){g_pickProjection=previous;}
};
bool pick_projection_point(const PickProjectionFrame& F,float wx,float wy,float wz,float* col,float* row);
bool project_point(float wx,float wy,float wz,int fbw,int fbh,float* col,float* row);
static void pick_projection_dump() {
    printf("PICKPROJECTION|mode=%d|scopes=%llu|reused=%llu|points=%llu|verified=%llu|bad=%llu\n",
        pick_projection_mode(),g_pickProjectionScopes,g_pickProjectionReused,g_pickProjectionPoints,g_pickProjectionChecks,g_pickProjectionBad);
}
#endif
