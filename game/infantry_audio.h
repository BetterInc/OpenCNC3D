#ifndef OPENCNC3D_INFANTRY_AUDIO_H
#define OPENCNC3D_INFANTRY_AUDIO_H
#include "infantry_audio_math.h"
struct InfantryAudioClip { Uint8* pcm; Uint32 bytes; bool tried; };
struct InfantryAudioStep { int beat; float phase; };
struct InfantryAudioVoice { int handle, id, gain, pan, variant, pitch, volume; float x, z; };
extern InfantryAudioClip g_infantryClips[INFANTRY_AUDIO_VARIANTS];
extern std::map<int, InfantryAudioStep> g_infantrySteps;
extern std::vector<InfantryAudioVoice> g_infantryVoices;
extern unsigned g_infantryRng, g_infantryPlays;
/* The crowd limit's account (infantry_audio_math.h): steps it held back since boot, and
   this tick's walkers in earshot, their level and how many steps it started. */
extern unsigned g_infantryHeld;
extern int g_infantryWalkers, g_infantryStarted;
extern float g_infantryCrowd;
extern int g_infantryFrame;
extern float g_infantryZoom;

InfantryAudioClip* infantry_audio_clip(int n);
static void infantry_audio_free(void)
{
    infantry_audio_stop();
    for (int i=0;i<INFANTRY_AUDIO_VARIANTS;++i) { SDL_FreeWAV(g_infantryClips[i].pcm); g_infantryClips[i]=InfantryAudioClip(); }
}
void infantry_audio_dump(void);
#endif
