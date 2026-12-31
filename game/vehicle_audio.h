#ifndef OPENCNC3D_VEHICLE_AUDIO_H
#define OPENCNC3D_VEHICLE_AUDIO_H
#include "vehicle_audio_math.h"
struct VehicleAudioEmitter {
    int clip, voice, gain, pan;
    bool seen, driving;
    long offset;
};
extern std::map<int, VehicleAudioEmitter> g_vehicleAudio;
extern int g_vehicleAudioFrame;
extern std::vector<int> g_vehicleAudioTails;
extern unsigned g_vehicleAudioRng;
/* The private audio RNGs' first state. The renderer clock, so two players never hear the
   same phase; OPENCNC3D_AUDIO_SEED=<n> fixes it, so two recordings of one script are the
   same samples and a sound's own level can be read as the difference between them. */
static unsigned vehicle_audio_seed(void)
{
    const char* fixed = getenv("OPENCNC3D_AUDIO_SEED");
    if (fixed && *fixed) { const unsigned s = (unsigned)strtoul(fixed, NULL, 0); return s ? s : 1u; }
    const Uint64 clock = SDL_GetPerformanceCounter();
    return (unsigned)clock ^ (unsigned)(clock >> 32) ^ SDL_GetTicks();
}

void vehicle_audio_dump(void);
#endif
