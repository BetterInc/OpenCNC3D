/* Approved RA Ant, 956 body + 2 transient fluid triangles. Source and packing:
   game/ant_ra/material.json. No gameplay changes; native ANTDIE owns retirement. */
#ifndef CNC_ANT3D_MOD_H
#define CNC_ANT3D_MOD_H
namespace ant3d {
struct V {
    float x,y,z;
    V(float X=0,float Y=0,float Z=0):x(X),y(Y),z(Z){}
    V operator+(V b)const{return V(x+b.x,y+b.y,z+b.z);}
    V operator-(V b)const{return V(x-b.x,y-b.y,z-b.z);}
    V operator*(float s)const{return V(x*s,y*s,z*s);}
};
static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V cross(V a,V b){return V(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);}
static float length(V a){return sqrtf(dot(a,a));}
static V norm(V a){return a*(1.0f/std::max(length(a),1e-8f));}
struct Q {float x,y,z,w;Q(float X=0,float Y=0,float Z=0,float W=1):x(X),y(Y),z(Z),w(W){} };
static Q unit(Q q){float s=1/sqrtf(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);return Q(q.x*s,q.y*s,q.z*s,q.w*s);}
static Q inv(Q q){return Q(-q.x,-q.y,-q.z,q.w);}
static Q mul(Q a,Q b){return Q(a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z);}
static V rot(Q q,V p){V t=cross(V(q.x,q.y,q.z),p)*2;return p+t*q.w+cross(V(q.x,q.y,q.z),t);}
static Q between(V a,V b){a=norm(a);b=norm(b);float d=dot(a,b);if(d<-.9999f){V v=norm(cross(a,fabsf(a.y)<.9f?V(0,1,0):V(1,0,0)));return Q(v.x,v.y,v.z,0);}V v=cross(a,b);return unit(Q(v.x,v.y,v.z,1+d));}
static Q blend(Q a,Q b,float t){float s=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w<0?-1:1;return unit(Q(a.x+(s*b.x-a.x)*t,a.y+(s*b.y-a.y)*t,a.z+(s*b.z-a.z)*t,a.w+(s*b.w-a.w)*t));}
static Q quat(const float* p){return unit(Q(p[0],p[1],p[2],p[3]));}
static V pos(const float* p){return V(p[4],p[5],p[6]);}
static void put(float* p,Q q,V v){q=unit(q);p[0]=q.x;p[1]=q.y;p[2]=q.z;p[3]=q.w;p[4]=v.x;p[5]=v.y;p[6]=v.z;p[7]=1;}
static V yaw(V p,float a){float c=cosf(a),s=sinf(a);return V(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);}
struct Leg {char name[8];unsigned bone[4];float point[15],offset,l1,l2;};
static_assert(sizeof(Leg)==96,"Ant rig record layout");
extern Leg legs[6];extern int parents[32];extern float rest[256];
extern int model,fluid,lastTick;extern float cycle,stance,lift,turnRate;
struct Foot {V anchor,from,target;float phase;bool swing;Foot():phase(0),swing(false){} };
struct Actor {SimObject o;float yaw,phase;int tick,combat;float pose[256],previous[256];Foot feet[6],previousFeet[6];Actor():yaw(0),phase(0),tick(-1),combat(0){memset(pose,0,sizeof pose);} };
struct Dead {Actor actor;int anim,stage,stages,stageTick,delay;float phase;};
extern std::map<int,Actor> live;extern std::map<int,Dead> dead;
static bool type(const char* s){return !strcmp(s,"ANT1")||!strcmp(s,"ANT2")||!strcmp(s,"ANT3");}
static bool enabled(){return g_raModule && evhc_rule_now() && !g_fx.dos_classic && model>=0 && fluid>=0 && fx_gl_ready && m3_prog()!=0;}
static int clip(const char* n){for(size_t i=0;i<g_m3[model].clip.size();i++)if(g_m3[model].clip[i].name==n)return (int)i;return 0;}
static V point(const Leg& l,int i){return V(l.point[i*3],l.point[i*3+1],l.point[i*3+2]);}
static float angle(const SimObject& o){float s,c;facing_rot(draw_heading(o),&s,&c);return atan2f(s,c);}
/* Physics samples engine facing only; render interpolation must not feed the gait. */
static float tickAngle(const SimObject& o){float s,c;facing_rot((float)o.face,&s,&c);return atan2f(s,c);}
static float delta(float a,float b){float d=a-b;while(d>M_PI)d-=2*M_PI;while(d<-M_PI)d+=2*M_PI;return d;}
static V world(V p,const SimObject& o,float a){p=yaw(p*(1.0f/1024),a);return p+V(o.wx,terrain_y(o.wx,o.wz),o.wz);}
static V local(V p,const SimObject& o,float a){return yaw(p-V(o.wx,terrain_y(o.wx,o.wz),o.wz),-a)*1024;}
static V ground(V p){p.y=terrain_y(p.x,p.z);return p;}
void solve(float* pose,const SimObject& o,float a,const Foot* feet);
static void sample(Actor& a,const char* name,float frame){m3_sample(g_m3[model],clip(name),frame,a.pose);}
static void init(Actor& a,const SimObject& o,int tick){a.o=o;a.yaw=tickAngle(o);a.tick=tick;a.phase=0;sample(a,"rest",0);for(int j=0;j<6;j++){a.feet[j].anchor=ground(world(point(legs[j],4),o,a.yaw));a.feet[j].from=a.feet[j].target=a.feet[j].anchor;a.feet[j].phase=legs[j].offset;}memcpy(a.previous,a.pose,sizeof a.pose);for(int j=0;j<6;j++)a.previousFeet[j]=a.feet[j];}
void tick(int frame);
void deathPose(const Dead& d,float* out);
void draw(const Actor& a,const SimObject& o,const float* pose);
bool object(const SimObject& o,int pass);
static void corpses(int pass){if(!enabled()||pass!=MODE_OPAQUE||!g_vShowUnits)return;for(std::map<int,Dead>::const_iterator i=dead.begin();i!=dead.end();++i){float pose[256];deathPose(i->second,pose);if(visible(i->second.actor.o))draw(i->second.actor,i->second.actor.o,pose);}}
void fluids();
}
static void ant3d_step(int frame){ant3d::tick(frame);}
static bool ant3d_ready(const SimObject& o){return ant3d::enabled()&&o.kind==K_UNIT&&ant3d::type(o.type)&&ant3d::live.count(o.id);}
static bool ant3d_draw_object(const SimObject& o,int pass){return ant3d::object(o,pass);}
static bool ant3d_card(const CNCObjectStruct& o){if(!ant3d::enabled())return false;if(ant3d::type(o.AssetName)){int id=o.SubObject?o.BaseObjectID:o.ID;return ant3d::live.count(id)!=0;}return !strncmp(o.AssetName,"ANTDIE",6)&&ant3d::dead.count(o.ID);}
void ant3d_load(const char*);
static void ant3d_normals(){if(!ant3d::enabled())return;int save=g_m3NormalPass;g_m3NormalPass=1;for(size_t i=0;i<g_objects.size();i++)if(visible(g_objects[i]))ant3d_draw_object(g_objects[i],MODE_OPAQUE);ant3d::corpses(MODE_OPAQUE);g_m3NormalPass=save;}
void ant3d_probe();
#endif
