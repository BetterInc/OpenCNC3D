#ifndef OPENCNC3D_CINEMATIC_AUDIO_H
#define OPENCNC3D_CINEMATIC_AUDIO_H
#include "cinematic_audio_math.h"
struct CinematicClip { Uint8* pcm; Uint32 bytes; bool tried; };
struct CinematicEvent { int kind; float x,z,mass; bool splash; };
struct CinematicVoice { int handle,kind,gain,pan; float x,z; };
extern CinematicClip g_cinematicClips[CIN_COUNT];
extern std::vector<CinematicEvent> g_cinematicEvents;
extern std::vector<CinematicVoice> g_cinematicVoices;
extern unsigned g_cinematicPlays[CIN_COUNT];
extern unsigned g_cinematicSplashes;   /* placement impacts played as the water splash */
extern int g_cinematicLast[CIN_COUNT];
extern int g_cinematicRumble, g_cinematicGain;
extern long g_cinematicAt[CIN_COUNT];  /* output frame each kind last started */
/* Under a placement's impact the rest of the mix drops 8 dB for a quarter second and
   comes back over 1.1 s; under its rumble, 4.4 dB while it sounds. EVA is never ducked. */
#define CIN_IMPACT_DUCK .60f
#define CIN_RUMBLE_DUCK .40f
#define CIN_RUMBLE_GAIN 1200
extern const char* g_cinematicNames[CIN_COUNT];
CinematicClip* cinematic_audio_clip(int kind);
/* Every clip read before it is first needed: a big blast's first collapse and first
   vehicle impact used to read their files from disk on the frame they sounded, the frame
   that already draws everything the blast threw. Called once a tick; a clip is read once
   a mission (tried), so after the first tick this is a few compares. Under the rule of
   the events that play them, or while another mode is in a run that can switch to Enhanced
   (enh_ahead_on, as the buildings' preparation), so a run that can never play one reads
   none and a switch's first tick reads none either. */
static void cinematic_audio_preload(void)
{
    if (!g_au || !(g_fx.enabled || enh_ahead_on()) || g_editOn) return;
    for(int i=0;i<CIN_COUNT;++i) cinematic_audio_clip(i);
}
static void cinematic_audio_note(int kind,float x,float z,float mass)
{
    cinematic_audio_note_as(kind,x,z,mass,false);
}
static void cinematic_audio_free(void)
{
    cinematic_audio_stop();
    for(int i=0;i<CIN_COUNT;++i) { SDL_FreeWAV(g_cinematicClips[i].pcm);g_cinematicClips[i]=CinematicClip(); }
}
static float cinematic_audio_place(float x,float z,int fbw,int fbh,float x0,float x1,float z0,float z1,int* pan)
{
    if (!cell_shown((int)x,(int)z) || shroud_cell_hidden((int)x,(int)z)) return 0;
    const float dx=x<x0?x0-x:x>x1?x-x1:0, dz=z<z0?z0-z:z>z1?z-z1:0;
    float col,row;*pan=0;
    if (project_point(x,terrain_y(x,z),z,fbw,fbh,&col,&row)) *pan=vehicle_audio_screen_pan(col,(float)fbw);
    return cinematic_audio_distance(sqrtf(dx*dx+dz*dz));
}
void cinematic_audio_dump(void);
#endif
