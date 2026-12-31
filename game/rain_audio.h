/* ====================================================================================
 *  rain_audio.h -- procedural rain, on the Enhanced ambience bus.
 *                  Soundly environment/HUD clips are owned by ambience_mod.h.
 *
 *  EVERY OTHER SOUND HERE IS THE 1995 GAME'S OR THE CARTRIDGE'S. That rule is what
 *  makes the audio worth anything, and it is not being relaxed generally: it is being
 *  set aside for WEATHER, deliberately and once, on the same footing as the sun, the
 *  clouds, the sea and the rain itself, none of which are decoded from anything either.
 *  There is no rain clip on the N64 cartridge or on the 1995 CD, because neither game
 *  has weather. So the choice was between rain that falls in silence and rain that
 *  makes a sound nobody recorded, and the second was taken.
 *
 *  IT IS SYNTHESISED AT BOOT, NOT SHIPPED AS A FILE. Four seconds of mono 22050 Hz,
 *  176 KB, built the way the cloud mask and the sea's foam sheet are: from a fixed
 *  generator, in code, so there is no asset to license, no file to lose, and the same
 *  bytes on every machine. Two parts, which is what rain is:
 *
 *    THE HISS. Band-limited noise that breathes slowly. Rain over a whole map is
 *    thousands of impacts a second and the ear hears their sum as noise, not as events.
 *
 *    THE NEAR DROPS. A few hundred short decaying ticks scattered through the loop: the
 *    handful of impacts close enough to be heard one at a time. Without them the hiss is
 *    a radio between stations; with them it is rain.
 *
 *  THE LOOP HAS NO SEAM, and the join is MEASURED rather than asserted: the build prints
 *  the sample step across the wrap beside the number of steps INSIDE the loop that are at
 *  least as big, and a gate reads that line. On this loop the join is 19433 against a mean
 *  step of 4747, with 493 other steps as big or bigger: the 99.4th percentile, and 493
 *  places nobody hears are worse.
 *
 *  Every filter here runs CIRCULARLY, one warm-up lap round the buffer before the lap that
 *  counts, so the state at sample 0 is the state arriving from sample N-1, and drops that
 *  begin near the end wrap into the beginning rather than being cut. That is correct and
 *  it stays. What is NOT true, and was assumed until it was checked, is that it is what
 *  makes the loop seamless: with the warm-up lap removed the join measures 25038 with 91
 *  steps still as big, which is not a click either. The loop is seamless mostly because of
 *  what it is. Broadband noise has no phase to break across a join, the short filters
 *  settle in two samples, and the only long-memory one is a slow envelope multiplying by
 *  0.8 to 1.0. The circular passes remove a real drift; they are not load-bearing.
 *
 *  IT IS TIER 2 ONLY, like the rest of the rain, and for a reason that is not the usual
 *  one. Nothing here needs a shader: it is C, integers and a noise generator, and
 *  mixer_play_loop is plain C that a Win98 backend inherits unchanged. It is absent on
 *  Tier 1 only because the rain that would justify it is.
 * ==================================================================================== */
#ifndef OPENCNC3D_RAIN_AUDIO_H
#define OPENCNC3D_RAIN_AUDIO_H

#include "../audio/cncaudio.h"

#define RAIN_AUD_SECS  4
#define RAIN_AUD_LEN   (MIX_RATE * RAIN_AUD_SECS)   /* 88200 mono samples       */
#define RAIN_AUD_DROPS 150                          /* near impacts in the loop */

extern short* g_rainAudPcm;   /* the loop; owned here, never freed while playing */
extern int    g_rainAudVoice;   /* the looping voice, or -1                        */
extern int    g_rainAudGain;    /* last gain handed to the mixer, to avoid churn   */
extern int    g_rainAudSaid;

/* The generator. A fixed LCG, never rand(): the loop must be the same bytes in every
   run and on every build, because an audio gate compares recordings. */
extern unsigned g_rainAudLcg;
static float rain_aud_noise(void)
{
    g_rainAudLcg = g_rainAudLcg * 1664525u + 1013904223u;
    return (float)(int)(g_rainAudLcg >> 8) * (1.0f / 8388608.0f) - 1.0f;   /* -1 .. 1 */
}

/* One pole, run round the buffer twice: a warm-up lap whose output is thrown away, then
   the lap that counts. That is what makes the result exactly periodic. */
static void rain_aud_lowpass(float* b, int n, float a)
{
    float y = b[n - 1];
    int i;
    for (i = 0; i < n; i++) y += a * (b[i] - y);          /* warm-up, output discarded */
    for (i = 0; i < n; i++) { y += a * (b[i] - y); b[i] = y; }
}

void rain_audio_build(void);

static void rain_audio_stop(void)
{
    if (g_rainAudVoice >= 0 && g_au)
        mixer_voice_stop(cnc_audio_mixer(g_au), g_rainAudVoice);
    g_rainAudVoice = -1;
    g_rainAudGain = -1;
}

void rain_audio_update(void);

#endif /* OPENCNC3D_RAIN_AUDIO_H */
