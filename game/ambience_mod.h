#ifndef OPENCNC3D_AMBIENCE_MOD_H
#define OPENCNC3D_AMBIENCE_MOD_H
#include "ambience_math.h"

struct AmbienceClip {
    Uint8* pcm;
    Uint32 bytes;
    int voice;
    bool tried;
    long loop_start, loop_end; // the steady body a bed loops over; see ambience_body
};
extern AmbienceClip g_ambClips[12];
extern const char* const g_ambNames[12];
extern float g_ambZoom, g_ambOcean, g_ambRiver;
extern int g_ambHover;
extern unsigned g_ambHudPlays[2];
extern int g_ambHudLastClip;   /* g_ambNames index of the last HUD sound started */

AmbienceClip* ambience_clip(int index);

void vehicle_audio_stop(void);
void infantry_audio_stop(void);
static void infantry_audio_free(void);
void cinematic_audio_stop(void);
static void cinematic_audio_free(void);

void ambience_stop(void);

void ambience_bed(int index, float level, int pan = 0);

void ambience_hud_sound(bool click);

/* Uses the renderer's exact CPU wet/river classification, cached when it builds its
   water field. It remains available even when the water shader's effect is disabled. */
struct AmbienceLevels {
    float zoom, ocean, river, gains[7];
    int riverPan;
};

/* THE OCEAN COVERAGE IS KEPT WHILE NOTHING IT READS HAS CHANGED. Each of its 336 samples
   marches a screen ray down through the terrain (screen_to_world), which was about 3% of
   a late Red Alert skirmish frame on the Mac when it ran every frame. The count depends
   only on the frame size, the camera, the ground's heights and the water field, so it is
   kept with all of those and counted again only when one of them moves: a still camera
   reads it back, a scrolling one counts it every frame as before. The answer is the same
   integer either way. OPENCNC3D_AMBIENCE_SAMPLE_CACHE=0 counts every frame;
   OPENCNC3D_AMBIENCE_SAMPLE_VERIFY=1 counts every frame AND compares with the kept
   count, reported by ambience_sample_report. */
struct AmbienceSampleKey {
    int fbw, fbh, camMode, dosClassic, raModule, flat;
    float zoom, camX, camZ, yaw, pitch, dist, aspect, focal, atY, hTop, hBot;
    unsigned groundGen, padEpoch, surfaceGen, planeEpoch, holesGen, fieldBuilds;
    int fieldW, fieldH, fieldRes;
    size_t classSize;
};
extern AmbienceSampleKey g_ambSampleKey;
extern bool g_ambSampleValid;
extern int  g_ambSampleOcean;
extern unsigned long long g_ambSampleHits, g_ambSampleCounts, g_ambSampleMismatches;
int ambience_ocean_samples(int fbw, int fbh);
int ambience_ocean_coverage(int fbw, int fbh);
static void ambience_sample_report(void)
{
    printf("AMBIENCESAMPLE|hits=%llu|counted=%llu|mismatches=%llu\n",
           g_ambSampleHits, g_ambSampleCounts, g_ambSampleMismatches);
}

AmbienceLevels ambience_levels(int fbw, int fbh);

void ambience_prepare_loading(int fbw, int fbh);

#endif
