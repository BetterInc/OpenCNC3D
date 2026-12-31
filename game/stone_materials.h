#ifndef CNC3D_STONE_MATERIALS_H
#define CNC3D_STONE_MATERIALS_H
/* Mineral data is linear, UV-paired and independent of albedo/lighting. The
   runtime payload is normal.xyz + perceptual roughness.a. */
struct StoneMapRecord { unsigned w,h,crc,off,size; };
extern bool g_stoneMapsTried;
extern std::vector<unsigned char> g_stoneMapsBytes;
extern std::map<unsigned long long,StoneMapRecord> g_stoneMaps;
extern GLuint g_stoneMeshNormalProgram;
static unsigned stone_u32(const unsigned char* p)
{ return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24); }
static bool stone_maps_enabled(void)
{ const char* p=getenv("OPENCNC3D_STONE_MAPS");return !p || strcmp(p,"0"); }
static unsigned long long stone_map_key(unsigned crc,unsigned w,unsigned h)
{return ((unsigned long long)crc<<32)|((unsigned long long)w<<16)|h;}
GLuint stone_data_upload(const unsigned char* pixels,int w,int h);
void stone_maps_load(void);
GLuint stone_map_for_rgba(const std::vector<unsigned char>& rgba,int w,int h);
void stone_mesh_normal_bind(GLuint tex);
/* Derivative TBN follows the existing UVs, including mirrored islands. Keep the
   geometric normal when a triangle has a degenerate UV Jacobian. */
extern const char* STONE_TBN_GLSL;
#endif
