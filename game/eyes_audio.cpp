/* eyes_audio.cpp -- ambience and unit sounds.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- rain_audio.h ---------- */

short* g_rainAudPcm = NULL;
int    g_rainAudVoice = -1;
int    g_rainAudGain = -1;
int    g_rainAudSaid = 0;
unsigned g_rainAudLcg = 0x13579BDFu;

void rain_audio_build(void)
{
    float* hiss;
    float* low;
    float* env;
    int i, d;
    float peak = 0.0f;

    if (g_rainAudPcm) return;
    g_rainAudPcm = (short*)malloc(sizeof(short) * RAIN_AUD_LEN);
    hiss = (float*)malloc(sizeof(float) * RAIN_AUD_LEN);
    low  = (float*)malloc(sizeof(float) * RAIN_AUD_LEN);
    env  = (float*)malloc(sizeof(float) * RAIN_AUD_LEN);
    if (!g_rainAudPcm || !hiss || !low || !env) {
        free(hiss); free(low); free(env);
        free(g_rainAudPcm); g_rainAudPcm = NULL;
        fprintf(stderr, "RAIN|sound|could not allocate the loop; the rain stays silent\n");
        return;
    }

    g_rainAudLcg = 0x13579BDFu;
    for (i = 0; i < RAIN_AUD_LEN; i++) hiss[i] = rain_aud_noise();
    /* THE BAND, AND IT IS DARKER THAN THE FIRST ONE WAS. Rain heard outdoors, falling
       on soil and grass and a few metres of air, is a wash with body in it. The first
       cut of this ran the top out to about 3.4 kHz on a single pole, which leaves a
       fifth of the energy above 8 kHz, and that reads as rain on a ROOF: hard, bright,
       close, hitting something that rings. Two poles now instead of one, so the top
       comes down steeply rather than trailing to Nyquist, and the low corner is dropped
       so there is more of the 300 Hz to 1.5 kHz that makes it a wash and not a hiss. */
    memcpy(low, hiss, sizeof(float) * RAIN_AUD_LEN);
    rain_aud_lowpass(hiss, RAIN_AUD_LEN, 0.60f);
    rain_aud_lowpass(hiss, RAIN_AUD_LEN, 0.60f);
    rain_aud_lowpass(low,  RAIN_AUD_LEN, 0.045f);
    for (i = 0; i < RAIN_AUD_LEN; i++) hiss[i] -= low[i];

    /* the breath: a very slow envelope, so the hiss swells and eases instead of sitting
       at one level, which is what gives a synthetic loop away in the first ten seconds */
    for (i = 0; i < RAIN_AUD_LEN; i++) env[i] = rain_aud_noise();
    rain_aud_lowpass(env, RAIN_AUD_LEN, 0.0009f);
    {
        float lo = env[0], hi = env[0];
        for (i = 1; i < RAIN_AUD_LEN; i++) {
            if (env[i] < lo) lo = env[i];
            if (env[i] > hi) hi = env[i];
        }
        for (i = 0; i < RAIN_AUD_LEN; i++)
            env[i] = 0.88f + 0.12f * ((hi > lo) ? (env[i] - lo) / (hi - lo) : 0.5f);
    }
    for (i = 0; i < RAIN_AUD_LEN; i++) hiss[i] *= env[i];

    /* THE NEAR DROPS, AND THEY ARE THUDS RATHER THAN TICKS. A drop landing on soil or
       on a leaf is a soft, short knock; a drop landing on a tin roof is a click, and a
       few hundred clicks a second is exactly what a roof sounds like, which is what the
       first cut of this was. So there are half as many, they are a third as loud, they
       last two to three times longer, and each one rises over a few milliseconds rather
       than starting at full height. One that begins near the end of the loop WRAPS into
       the beginning, or the join would be audible as a hole in them. */
    for (d = 0; d < RAIN_AUD_DROPS; d++) {
        const int   at  = (int)((rain_aud_noise() * 0.5f + 0.5f) * (float)RAIN_AUD_LEN);
        const int   len = 420 + (int)((rain_aud_noise() * 0.5f + 0.5f) * 900.0f);
        const float amp = 0.045f + 0.115f * (rain_aud_noise() * 0.5f + 0.5f);
        const float dk  = 3.2f / (float)len;
        const int   ris = len / 8;
        float a = amp;
        for (i = 0; i < len; i++) {
            const float rise = (i < ris) ? ((float)i / (float)ris) : 1.0f;
            hiss[(at + i) % RAIN_AUD_LEN] += rain_aud_noise() * a * rise;
            a -= a * dk;
        }
    }
    /* one more pass over the lot, which rounds the drops' own edges as well as the
       hiss: what is wanted is rain a few metres off, not rain on the microphone. Gentle,
       because three poles took it too far the other way and left a rumble with no rain
       in it: measured, 60% of the energy under 1.5 kHz and 6% above 4 kHz. */
    rain_aud_lowpass(hiss, RAIN_AUD_LEN, 0.75f);

    /* NORMALISE TO THE STEADY LEVEL, NOT TO THE LOUDEST TRANSIENT, and that is what
       makes this a rain rather than a squall. Scaling so the single biggest drop lands at
       full scale pushes the HISS down by however far that drop happened to overshoot, so
       the bed goes quiet and the drops stand proud of it: the ear hears spatter, not
       rain. Scaling on the root mean square instead keeps the wash at a known level and
       lets the drops sit where they fall, and the few that would clip are rounded off by
       a soft knee rather than a hard edge, which would put a click on each one. */
    {
        double sum = 0.0;
        float rms, sc;
        for (i = 0; i < RAIN_AUD_LEN; i++) sum += (double)hiss[i] * (double)hiss[i];
        rms = (float)sqrt(sum / (double)RAIN_AUD_LEN);
        sc = (rms > 1e-6f) ? (4200.0f / rms) : 0.0f;
        for (i = 0; i < RAIN_AUD_LEN; i++) {
            float v = hiss[i] * sc;
            const float a = v < 0.0f ? -v : v;
            if (a > 12000.0f) {                  /* the soft knee */
                const float over = (a - 12000.0f) / 20000.0f;
                const float k = 12000.0f + 20000.0f * (over / (1.0f + over));
                v = (v < 0.0f) ? -k : k;
            }
            if (v >  32767.0f) v =  32767.0f;
            if (v < -32768.0f) v = -32768.0f;
            g_rainAudPcm[i] = (short)v;
        }
        if (peak < 0.0f) peak = 0.0f;            /* kept: the loudest raw sample, unused */
    }
    free(hiss); free(low); free(env);

    /* THE JOIN, MEASURED AND PRINTED, because "it loops seamlessly" is the kind of claim
       that is only ever checked by ear and only by whoever wrote it. What is printed is
       the step across the wrap, the average step inside the loop, and the NUMBER of steps
       inside that are at least as big. The mean alone is the wrong question for a noise
       bed: adjacent samples of broadband noise are nearly independent, so any single step
       runs several times the mean and the join is not special for being one of them. What
       would make it a click is being an OUTLIER, and that is what the rank says. A loop
       filtered straight down the buffer instead of round it puts the join at the top. */
    {
        long step = 0;
        int k, over = 0;
        const int seam = abs((int)g_rainAudPcm[0] - (int)g_rainAudPcm[RAIN_AUD_LEN - 1]);
        for (k = 1; k < RAIN_AUD_LEN; k++) {
            const int s2 = abs((int)g_rainAudPcm[k] - (int)g_rainAudPcm[k - 1]);
            step += s2;
            if (s2 >= seam) over++;
        }
        fprintf(stderr,
                "RAIN|sound|loop|samples=%d|rate=%d|drops=%d|seam=%d|meanstep=%ld|over=%d\n",
                RAIN_AUD_LEN, MIX_RATE, RAIN_AUD_DROPS,
                seam, step / (RAIN_AUD_LEN - 1), over);
    }
}

/* Once a frame, from the same place the rain is drawn. A looping voice never retires by
   itself and holds its slot, so it is stopped the moment the rain is not live: that one
   test covers the dial, CLASSIC, a chain that failed to build and a paused game, all of
   which take rain_live() down. */
void rain_audio_update(void)
{
    const int live = rain_live() && g_fx.rain_sound > 0.0f;
    int gain;

    if (!g_au) { g_rainAudVoice = -1; return; }
    if (!live) { rain_audio_stop(); return; }

    rain_audio_build();
    if (!g_rainAudPcm) return;

    /* the master intensity carries the loudness the way it carries everything else, so a
       drizzle is quieter than a downpour without a second dial to keep in step */
    gain = (int)(1000.0f * g_fx.rain_sound * (0.35f + 0.65f * g_fx.rain_amount) + 0.5f);
    if (gain < 0) gain = 0;
    if (gain > MIX_GAIN_MAX) gain = MIX_GAIN_MAX;

    if (g_rainAudVoice < 0 || !mixer_voice_active(cnc_audio_mixer(g_au), g_rainAudVoice)) {
        /* priority 255: a bed stolen by a passing rifle shot and never coming back is
           worse than no bed, and this voice is stopped by hand on every exit anyway */
        g_rainAudVoice = mixer_play_loop(cnc_audio_mixer(g_au), MIX_BUS_AMBIENCE,
                                         g_rainAudPcm, RAIN_AUD_LEN, gain, 0, 255);
        g_rainAudGain = gain;
        if (!g_rainAudSaid) {
            g_rainAudSaid = 1;
            fprintf(stderr, "RAIN|sound|bed %s\n",
                    g_rainAudVoice >= 0 ? "playing" : "REFUSED");
        }
        return;
    }
    if (gain != g_rainAudGain) {
        mixer_voice_gain(cnc_audio_mixer(g_au), g_rainAudVoice, gain, 0);
        g_rainAudGain = gain;
    }
}

/* ---------- ambience_mod.h ---------- */

AmbienceClip g_ambClips[12] = {};

const char* const g_ambNames[12] = {
    "desert_zoomin", "desert_zoomout", "temperate_zoomin", "temperate_zoomout",
    "river_zoomin", "water_zoomin", "water_zoomout", "hud_click", "hud_mouseover",
    "tank_drive", "small_tank_drive", "vehicle_drive"
};

float g_ambZoom = 0, g_ambOcean = 0, g_ambRiver = 0;
int g_ambHover = -1;
unsigned g_ambHudPlays[2] = {0, 0};
int g_ambHudLastClip = -1;

AmbienceClip* ambience_clip(int index)
{
    AmbienceClip* c = &g_ambClips[index];
    if (c->tried) return c->pcm ? c : NULL;
    c->tried = true;
    c->voice = -1;
    const char* root = getenv("OPENCNC3D_AMBIENCE_DIR");
    const char* dirs[] = { "ambience", "data/ambience", "../data/ambience" };
    SDL_AudioSpec spec;
    for (int i = 0; i < (root && *root ? 1 : 3); ++i) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.wav", root && *root ? root : dirs[i], g_ambNames[index]);
        if (!SDL_LoadWAV(path, &spec, &c->pcm, &c->bytes)) continue;
        if (spec.freq != MIX_RATE || spec.format != AUDIO_S16LSB || spec.channels != 2 ||
            !c->bytes || c->bytes % 4) {
            SDL_FreeWAV(c->pcm); c->pcm = NULL;
            fprintf(stderr, "AMBIENCE|invalid PCM16 stereo/%d: %s\n", MIX_RATE, path);
            continue;
        }
        c->loop_start = 0;
        c->loop_end = c->bytes / 4;
        // Beds only (the first seven names); HUD and driving clips are not looped here.
        if (index < 7)
            ambience_body((const short*)c->pcm, c->bytes / 4, MIX_RATE, &c->loop_start, &c->loop_end);
        fprintf(stderr, "AMBIENCE|loaded|%s|frames=%u|body=%ld..%ld\n", g_ambNames[index],
                c->bytes / 4, c->loop_start, c->loop_end);
        return c;
    }
    fprintf(stderr, "AMBIENCE|missing|%s.wav\n", g_ambNames[index]);
    return NULL;
}

void ambience_stop(void)
{
    vehicle_audio_stop();
    infantry_audio_stop();
    cinematic_audio_stop();
    if (g_au) {
        audio_backend_lock();
        for (int i = 0; i < 12; ++i)
            if (g_ambClips[i].tried) mixer_voice_stop(cnc_audio_mixer(g_au), g_ambClips[i].voice);
        audio_backend_unlock();
    }
    for (int i = 0; i < 12; ++i) g_ambClips[i].voice = -1;
    g_ambHover = -1;
}

/* At mission teardown, stop before releasing anything the callback may still read. */
void ambience_free(void)
{
    ambience_stop();
    infantry_audio_free();
    cinematic_audio_free();
    for (int i = 0; i < 12; ++i) {
        SDL_FreeWAV(g_ambClips[i].pcm);
        g_ambClips[i] = AmbienceClip();
    }
}

void ambience_bed(int index, float level, int pan)
{
    AmbienceClip* c = &g_ambClips[index];
    // Inactive theaters are not loaded. Active pairs stay clocked while inaudible.
    if (!c->pcm && level <= 0) return;
    c = ambience_clip(index);
    if (!c) return;
    Mixer* mix = cnc_audio_mixer(g_au);
    const int gain = (int)(ambience_clamp(level) * MIX_UNITY + 0.5f);
    audio_backend_lock();
    if (!mixer_voice_active(mix, c->voice) && gain > 0) {
        c->voice = mixer_play_stereo(mix, MIX_BUS_AMBIENCE, (short*)c->pcm,
                                    c->bytes / 4, 0, 0, 255, 1);
        // Each pass overlaps the next instead of ending into it. A body too short for
        // two crossfades is refused by the mixer and loops plainly, as before.
        mixer_voice_loop_xfade(mix, c->voice, c->loop_start, c->loop_end,
                               (long)(AMBIENCE_XFADE_SECONDS * MIX_RATE));
    }
    mixer_voice_fade(mix, c->voice, gain, pan, 180);
    audio_backend_unlock();
}

void ambience_hud_sound(bool click)
{
    if (!g_fx.enabled || !g_au || g_editOn) return;
    /* Crossed on purpose: a hover plays hud_click and a press plays hud_mouseover.
       The files keep the names they were imported under, and their levels. */
    const int clip = click ? 8 : 7;
    AmbienceClip* c = ambience_clip(clip);
    if (!c) return;
    audio_backend_lock();
    // One hover or click of each kind at a time; moving across controls cannot pile up.
    mixer_voice_stop(cnc_audio_mixer(g_au), c->voice);
    c->voice = mixer_play_stereo(cnc_audio_mixer(g_au), MIX_BUS_FX, (short*)c->pcm,
                               c->bytes / 4, MIX_UNITY, 0, 255, 0);
    if (c->voice >= 0) { ++g_ambHudPlays[click ? 1 : 0]; g_ambHudLastClip = clip; }
    audio_backend_unlock();
}

AmbienceSampleKey g_ambSampleKey;
bool g_ambSampleValid = false;
int  g_ambSampleOcean = 0;
unsigned long long g_ambSampleHits = 0, g_ambSampleCounts = 0, g_ambSampleMismatches = 0;

int ambience_ocean_samples(int fbw, int fbh)
{
    const int w = g_waterFieldW, h = g_waterFieldH, res = g_waterFieldRes;
    int ocean = 0;
    // Uniform screen samples measure screen coverage, not a world-space bounding box.
    for (int row = 0; row < 14; ++row) for (int col = 0; col < 24; ++col) {
        float x, z;
        if (!screen_to_world((col + 0.5f) * fbw / 24, (row + 0.5f) * fbh / 14,
                             fbw, fbh, &x, &z)) continue;
        int ix = (int)floorf(x * res), iz = (int)floorf(z * res);
        if (ix >= 0 && iz >= 0 && ix < w && iz < h &&
            g_waterAudioClass[(size_t)iz * w + ix] == 1) ++ocean;
    }
    return ocean;
}

int ambience_ocean_coverage(int fbw, int fbh)
{
    static int cacheOn = -1, verify = -1;
    if (cacheOn < 0) cacheOn = mesh_perf_switch("OPENCNC3D_AMBIENCE_SAMPLE_CACHE") ? 1 : 0;
    if (verify < 0) {
        const char* v = getenv("OPENCNC3D_AMBIENCE_SAMPLE_VERIFY");
        verify = v && *v && strcmp(v, "0") ? 1 : 0;
    }
    if (!cacheOn) { g_ambSampleCounts++; return ambience_ocean_samples(fbw, fbh); }
    AmbienceSampleKey k;
    memset(&k, 0, sizeof k);             /* the padding too: the key is compared bytewise */
    k.fbw = fbw; k.fbh = fbh; k.camMode = (int)g_camMode; k.dosClassic = g_fx.dos_classic ? 1 : 0;
    k.raModule = g_raModule ? 1 : 0; k.flat = g_pack.corner.empty() ? 1 : 0;
    k.zoom = g_zoom; k.camX = g_camX; k.camZ = g_camZ; k.yaw = g_camYaw;
    k.pitch = n64_pitch(); k.dist = n64_dist_cells(); k.aspect = cam_aspect(fbw, fbh);
    k.focal = (float)cam_f(); k.atY = cam_at_y(); k.hTop = g_terrainHTop; k.hBot = g_terrainHBot;
    k.groundGen = g_groundGen; k.padEpoch = g_padEpoch; k.surfaceGen = terrain_surface_generation();
    k.planeEpoch = water_plane_epoch(); k.holesGen = g_cellHolesGen; k.fieldBuilds = g_waterFieldBuilds;
    k.fieldW = g_waterFieldW; k.fieldH = g_waterFieldH; k.fieldRes = g_waterFieldRes;
    k.classSize = g_waterAudioClass.size();
    if (g_ambSampleValid && !memcmp(&k, &g_ambSampleKey, sizeof k)) {
        g_ambSampleHits++;
        if (verify && ambience_ocean_samples(fbw, fbh) != g_ambSampleOcean) g_ambSampleMismatches++;
        return g_ambSampleOcean;
    }
    g_ambSampleCounts++;
    g_ambSampleOcean = ambience_ocean_samples(fbw, fbh);
    g_ambSampleKey = k;
    g_ambSampleValid = true;
    return g_ambSampleOcean;
}

AmbienceLevels ambience_levels(int fbw, int fbh)
{
    AmbienceLevels levels = {};
    levels.zoom = g_camMode == CAM_N64
        ? ambience_zoom_fraction(g_dist, dist_min_now(), DIST_MAX_OURS)
        : ambience_zoom_fraction(g_zoom, zoom_max_now(), ZOOM_MIN);
    bool hasWater = false;
    for (size_t i = 0; i < water_cells().size(); ++i)
        if (water_cells()[i].holes) { hasWater = true; break; }
    if (hasWater && water_field_sync() && !g_waterAudioClass.empty()) {
        const int ocean = ambience_ocean_coverage(fbw, fbh);
        float seaD = 1e6f, riverD = 1e6f, rx = g_camX, rz = g_camZ;
        for (size_t i = 0; i < g_waterAudioSources.size(); ++i) {
            const WaterAudioSource& s = g_waterAudioSources[i];
            const float dx = s.x - g_camX, dz = s.z - g_camZ;
            const float d = sqrtf(dx * dx + dz * dz);
            if (s.river) {
                if (d < riverD) { riverD = d; rx = s.x; rz = s.z; }
            } else if (d < seaD) seaD = d;
        }
        // A quiet approach begins near shore; coverage takes over as the camera crosses it.
        levels.ocean = fmaxf(ocean / (24.0f * 14.0f), 0.20f * ambience_attenuation(seaD));
        levels.river = ambience_attenuation(riverD) * ambience_river_mix(levels.zoom);
        const float yaw = g_camMode == CAM_N64 ? g_camYaw : YAW_DEG * (float)M_PI / 180;
        const float side = (rx - g_camX) * cosf(yaw) + (rz - g_camZ) * sinf(yaw);
        levels.riverPan = (int)(fmaxf(-0.75f, fminf(0.75f, side / 8)) * 1000);
    }
    // Near and far are two unrelated recordings, so the zoom blend between them is
    // equal-power: a straight linear blend sags about 3 dB at mid zoom.
    const float nearMix = ambience_near_mix(levels.zoom);
    const float nearG = sinf(nearMix * (float)M_PI * 0.5f), farG = cosf(nearMix * (float)M_PI * 0.5f);
    // Red Alert's snow plays the desert bed, and its temperate Tiberian Dawn's temperate one.
    bool desert = !strcmp(g_pack.theater, "DESERT") || !strcmp(g_pack.theater, "RASNOW");
    bool temperate = !strcmp(g_pack.theater, "TEMPERAT") || !strcmp(g_pack.theater, "RATEMP");
    levels.gains[0] = desert ? nearG * (1 - levels.ocean) : 0;
    levels.gains[1] = desert ? farG * (1 - levels.ocean) : 0;
    levels.gains[2] = temperate ? nearG * (1 - levels.ocean) : 0;
    levels.gains[3] = temperate ? farG * (1 - levels.ocean) : 0;
    levels.gains[4] = levels.river;
    levels.gains[5] = nearG * levels.ocean;
    levels.gains[6] = farG * levels.ocean;
    return levels;
}

void ambience_prepare_loading(int fbw, int fbh)
{
    if (!g_au || !g_fx.enabled || g_editOn || !mesh_perf_switch("OPENCNC3D_AMBIENCE_PREPARE")) return;
    GLint active = GL_TEXTURE0, binding = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
    const Uint64 started = SDL_GetPerformanceCounter();
    Uint64 fieldReady = started;
    int pendingClip = -1, preparedClips = 0;
    bool complete = false;
    try {
        const AmbienceLevels levels = ambience_levels(fbw, fbh);
        fieldReady = SDL_GetPerformanceCounter();
        for (int clipIndex = 0; clipIndex < 7; clipIndex++) {
            if (levels.gains[clipIndex] <= 0 || g_ambClips[clipIndex].tried) continue;
            pendingClip = clipIndex;
            if (ambience_clip(clipIndex)) preparedClips++;
            pendingClip = -1;
        }
        complete = true;
    } catch (const std::bad_alloc&) {
        if (pendingClip >= 0) {
            SDL_FreeWAV(g_ambClips[pendingClip].pcm);
            g_ambClips[pendingClip] = AmbienceClip();
        } else {
            water_field_free();
            g_waterFieldNone.valid = false;
        }
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)binding);
    glActiveTexture((GLenum)active);
    const Uint64 finished = SDL_GetPerformanceCounter();
    const double milliseconds = 1000.0 / SDL_GetPerformanceFrequency();
    fprintf(stderr, "AMBIENCEPREPARE|ready=%d|field_ms=%.3f|clips_ms=%.3f|clips=%d|voices_started=0\n",
            complete ? 1 : 0, (fieldReady - started) * milliseconds,
            (finished - fieldReady) * milliseconds, preparedClips);
}

void ambience_update(int fbw, int fbh)
{
    if (!g_au || !g_fx.enabled || g_editOn) {
        ambience_stop(); g_ambOcean = g_ambRiver = 0; return;
    }
    const AmbienceLevels levels = ambience_levels(fbw, fbh);
    g_ambZoom = levels.zoom;
    g_ambOcean = levels.ocean;
    g_ambRiver = levels.river;
    for (int clipIndex = 0; clipIndex < 7; clipIndex++)
        ambience_bed(clipIndex, levels.gains[clipIndex], clipIndex == 4 ? levels.riverPan : 0);
}

/* ---------- vehicle_audio.h ---------- */

int g_vehicleAudioFrame = -1;
unsigned g_vehicleAudioRng = 0;

void vehicle_audio_stop(void)
{
    if (g_au) {
        audio_backend_lock();
        for (std::map<int, VehicleAudioEmitter>::iterator it = g_vehicleAudio.begin();
             it != g_vehicleAudio.end(); ++it)
            mixer_voice_stop(cnc_audio_mixer(g_au), it->second.voice);
        for (size_t i = 0; i < g_vehicleAudioTails.size(); ++i)
            mixer_voice_stop(cnc_audio_mixer(g_au), g_vehicleAudioTails[i]);
        audio_backend_unlock();
    }
    g_vehicleAudioTails.clear();
    g_vehicleAudio.clear();
    g_vehicleAudioFrame = -1;
}

void vehicle_audio_update(int fbw, int fbh, bool running)
{
    if (!g_au || !g_fx.enabled || g_editOn) { vehicle_audio_stop(); return; }
    // Save/restart time discontinuities must not carry the previous journey's emitters.
    if (g_vehicleAudioFrame > g_engineFrame) vehicle_audio_stop();
    g_vehicleAudioFrame = g_engineFrame;
    const float zoom = g_camMode == CAM_N64
        ? ambience_zoom_fraction(g_dist, dist_min_now(), DIST_MAX_OURS)
        : ambience_zoom_fraction(g_zoom, zoom_max_now(), ZOOM_MIN);
    float vx0, vx1, vz0, vz1;
    view_ground_bounds(fbw, fbh, &vx0, &vx1, &vz0, &vz1);
    for (std::map<int, VehicleAudioEmitter>::iterator it = g_vehicleAudio.begin();
         it != g_vehicleAudio.end(); ++it) it->second.seen = false;
    if (running) for (size_t i = 0; i < g_objects.size(); ++i) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_UNIT || o.id < 0 || o.str <= 0 || o.limbo || !visible(o)) continue;
        const int clipIndex = g_raModule ? vehicle_audio_clip_index_ra(o.type)
                                         : vehicle_audio_clip_index(o.type);
        if (clipIndex < 0 || unit_is_still(o.id)) continue;
        float x = o.ex, z = o.ez;
        if (g_smoothMove) {
            std::map<int, SmoothPos>::const_iterator p = g_smoothPos.find(smooth_key(o));
            if (p != g_smoothPos.end()) smooth_at(p->second, g_tickAlpha, &x, &z);
        }
        float col, row;
        if (!project_point(x, terrain_y(x,z), z, fbw, fbh, &col, &row)) continue;
        // On-screen vehicles retain the requested zoom gain. Outside the view, fade
        // to silence over eight ground cells so a distant army cannot fill the mix.
        float dx = x < vx0 ? vx0-x : x > vx1 ? x-vx1 : 0;
        float dz = z < vz0 ? vz0-z : z > vz1 ? z-vz1 : 0;
        float placement = ambience_attenuation(sqrtf(dx*dx + dz*dz));
        const int gain = (int)(MIX_UNITY * vehicle_audio_zoom_gain(zoom) * placement + 0.5f);
        if (gain <= 0) continue;
        const int pan = vehicle_audio_screen_pan(col, (float)fbw);
        AmbienceClip* clip = ambience_clip(clipIndex);
        if (!clip) continue;
        std::map<int, VehicleAudioEmitter>::iterator found = g_vehicleAudio.find(o.id);
        if (found == g_vehicleAudio.end()) {
            VehicleAudioEmitter emitter = {clipIndex, -1, gain, pan, true, false, 0};
            found = g_vehicleAudio.insert(std::make_pair(o.id, emitter)).first;
        }
        VehicleAudioEmitter& emitter = found->second;
        emitter.seen = true; emitter.gain = gain; emitter.pan = pan;
        audio_backend_lock();
        Mixer* mix = cnc_audio_mixer(g_au);
        if (emitter.clip != clipIndex) {
            mixer_voice_stop(mix, emitter.voice); emitter.voice = -1; emitter.clip = clipIndex;
        }
        if (!emitter.driving && mixer_voice_active(mix, emitter.voice)) {
            // A quick restart gets a fresh random start too. Let the previous journey's
            // tail finish its fade instead of cutting audible PCM at the restart.
            mixer_voice_fade_stop(mix, emitter.voice, 320);
            g_vehicleAudioTails.push_back(emitter.voice);
            emitter.voice = -1;
        }
        if (!mixer_voice_active(mix, emitter.voice)) {
            if (!g_vehicleAudioRng) g_vehicleAudioRng = vehicle_audio_seed();
            emitter.offset = vehicle_audio_random_offset(g_vehicleAudioRng, clip->bytes / 4);
            emitter.voice = mixer_play_vehicle_loop(mix, (short*)clip->pcm, clip->bytes/4,
                                                     pan, emitter.offset);
        }
        emitter.driving = emitter.voice >= 0;
        mixer_voice_fade(mix, emitter.voice, gain, pan, 220);
        audio_backend_unlock();
    }
    audio_backend_lock();
    Mixer* mix = cnc_audio_mixer(g_au);
    for (size_t i = 0; i < g_vehicleAudioTails.size();) {
        if (!mixer_voice_active(mix, g_vehicleAudioTails[i]))
            g_vehicleAudioTails.erase(g_vehicleAudioTails.begin() + i);
        else ++i;
    }
    for (std::map<int, VehicleAudioEmitter>::iterator it = g_vehicleAudio.begin();
         it != g_vehicleAudio.end();) {
        if (!it->second.seen) {
            it->second.driving = false;
            it->second.gain = 0;
            mixer_voice_fade_stop(mix, it->second.voice, 320);
        }
        if (!mixer_voice_active(mix, it->second.voice)) g_vehicleAudio.erase(it++);
        else ++it;
    }
    audio_backend_unlock();
}

void vehicle_audio_dump(void)
{
    const float zoom = g_camMode == CAM_N64
        ? ambience_zoom_fraction(g_dist, dist_min_now(), DIST_MAX_OURS)
        : ambience_zoom_fraction(g_zoom, zoom_max_now(), ZOOM_MIN);
    printf("VEHICLEAUDIO|state|zoom=%.4f|zoomgain=%.4f|emitters=%zu\n",
           zoom, vehicle_audio_zoom_gain(zoom), g_vehicleAudio.size());
    for (std::map<int, VehicleAudioEmitter>::const_iterator it = g_vehicleAudio.begin();
         it != g_vehicleAudio.end(); ++it)
        printf("VEHICLEAUDIO|emitter|id=%d|clip=%s|gain=%d|pan=%d|moving=%d|offset=%ld\n",
               it->first, g_ambNames[it->second.clip], it->second.gain,
               it->second.pan, it->second.seen ? 1 : 0, it->second.offset);
}

/* ---------- infantry_audio.h ---------- */

InfantryAudioClip g_infantryClips[INFANTRY_AUDIO_VARIANTS] = {};
unsigned g_infantryRng = 0, g_infantryPlays = 0;
unsigned g_infantryHeld = 0;
int g_infantryWalkers = 0, g_infantryStarted = 0;
float g_infantryCrowd = 1.0f;
int g_infantryFrame = -1;
float g_infantryZoom = 0;

InfantryAudioClip* infantry_audio_clip(int n)
{
    InfantryAudioClip& c = g_infantryClips[n];
    if (c.tried) return c.pcm ? &c : NULL;
    c.tried = true;
    const char* custom = getenv("OPENCNC3D_FOLEY_DIR");
    const char* dirs[] = {"foley", "data/foley", "../data/foley"};
    for (int i=0;i<(custom && *custom ? 1:3);++i) {
        char path[1024]; SDL_AudioSpec spec;
        snprintf(path,sizeof path,"%s/infantry_step_%02d.wav",custom && *custom ? custom:dirs[i],n+1);
        if (!SDL_LoadWAV(path,&spec,&c.pcm,&c.bytes)) continue;
        if (spec.freq==MIX_RATE && spec.channels==2 && spec.format==AUDIO_S16LSB && c.bytes && c.bytes%4==0) {
            fprintf(stderr,"INFANTRYAUDIO|loaded|variant=%d|frames=%u\n",n+1,c.bytes/4);
            return &c;
        }
        SDL_FreeWAV(c.pcm); c.pcm=NULL;
    }
    fprintf(stderr,"INFANTRYAUDIO|missing/invalid|variant=%d\n",n+1); return NULL;
}

void infantry_audio_stop(void)
{
    if (g_au) {
        audio_backend_lock();
        for (size_t i=0;i<g_infantryVoices.size();++i)
            mixer_voice_stop(cnc_audio_mixer(g_au),g_infantryVoices[i].handle);
        audio_backend_unlock();
    }
    g_infantryVoices.clear(); g_infantrySteps.clear(); g_infantryFrame=-1;
}

void infantry_audio_update(int fbw,int fbh,bool running)
{
    if (!g_au || !g_fx.enabled || g_editOn) { infantry_audio_stop(); return; }
    if (g_infantryFrame>g_engineFrame) infantry_audio_stop();
    g_infantryZoom = g_camMode==CAM_N64
        ? ambience_zoom_fraction(g_dist,dist_min_now(),DIST_MAX_OURS)
        : ambience_zoom_fraction(g_zoom,zoom_max_now(),ZOOM_MIN);
    Mixer* mix=cnc_audio_mixer(g_au);
    float vx0,vx1,vz0,vz1; view_ground_bounds(fbw,fbh,&vx0,&vx1,&vz0,&vz1);
    audio_backend_lock();
    for (size_t i=0;i<g_infantryVoices.size();) {
        InfantryAudioVoice& v=g_infantryVoices[i];
        if (!mixer_voice_active(mix,v.handle)) {g_infantryVoices.erase(g_infantryVoices.begin()+i);continue;}
        float col,row;
        const float dx=v.x<vx0?vx0-v.x:v.x>vx1?v.x-vx1:0;
        const float dz=v.z<vz0?vz0-v.z:v.z>vz1?v.z-vz1:0;
        v.gain=infantry_audio_gain(g_infantryZoom,ambience_attenuation(sqrtf(dx*dx+dz*dz)),v.volume);
        if (project_point(v.x,terrain_y(v.x,v.z),v.z,fbw,fbh,&col,&row)) v.pan=vehicle_audio_screen_pan(col,(float)fbw);
        if (running) mixer_voice_fade(mix,v.handle,v.gain,v.pan,12);
        else mixer_voice_fade_stop(mix,v.handle,25);
        ++i;
    }
    audio_backend_unlock();
    if (!running) {g_infantrySteps.clear();g_infantryFrame=g_engineFrame;return;}
    if (g_infantryFrame==g_engineFrame) return;  // render/probe calls never duplicate steps
    g_infantryFrame=g_engineFrame;
    std::map<int,InfantryAudioStep> next;
    struct Candidate { int id, variant, pitch, volume, pan; float distance, x, z; };
    std::vector<Candidate> due;
    int walkers=0;
    for (size_t i=0;i<g_objects.size();++i) {
        const SimObject& o=g_objects[i];
        if (o.kind!=K_INFANTRY || o.id<0 || o.str<=0 || o.limbo || !visible(o) || !infantry_audio_walks(o.type, g_raModule)) continue;
        std::map<int,AnimState>::const_iterator anim=g_anim.find(o.id);
        if (anim==g_anim.end()) continue;
        const AnimState& a=anim->second;
        // Two contacts per authored gait cycle. Sprite-only soldiers use distance,
        // with a 0.6-cell stride, rather than a timer that runs while blocked.
        const float phase=m3inf_gait_stride(o,a.spd)>1e-4f ? a.gph : a.dist/0.6f;
        const int beat=(int)floorf(phase*2);
        next[o.id]=InfantryAudioStep{beat,phase};
        /* Red Alert's dog gallops on its CRAWL clip (DO_CRAWL is how its brain moves it);
           a crawling soldier still makes no step */
        const bool striding=a.slot==M3INF_RUN || (a.slot==M3INF_CRAWL && infantry_audio_is_paw(o.type));
        if (!striding || a.step<=0 || a.step>1.5f) continue;
        float col,row;
        if (!project_point(o.ex,terrain_y(o.ex,o.ez),o.ez,fbw,fbh,&col,&row)) continue;
        const float dx=o.ex<vx0?vx0-o.ex:o.ex>vx1?o.ex-vx1:0;
        const float dz=o.ez<vz0?vz0-o.ez:o.ez>vz1?o.ez-vz1:0;
        const float distance=ambience_attenuation(sqrtf(dx*dx+dz*dz));
        if (distance<=0) continue;
        ++walkers;   // in earshot and walking, whether or not his foot lands this tick
        std::map<int,InfantryAudioStep>::const_iterator previous=g_infantrySteps.find(o.id);
        if (previous!=g_infantrySteps.end() && (beat<=previous->second.beat || phase-previous->second.phase>2)) continue;
        if (!g_infantryRng) g_infantryRng=vehicle_audio_seed()^0x9e3779b9u;
        Candidate c;
        c.id=o.id;
        c.variant=(int)vehicle_audio_random_offset(g_infantryRng,INFANTRY_AUDIO_VARIANTS);
        c.pitch=900+(int)vehicle_audio_random_offset(g_infantryRng,201);
        c.volume=900+(int)vehicle_audio_random_offset(g_infantryRng,201);
        /* the dog: the mixer's highest pitch (it allows ten per cent either way) at 60% */
        if (infantry_audio_is_paw(o.type)) { c.pitch=1100; c.volume=c.volume*6/10; }
        c.pan=vehicle_audio_screen_pan(col,(float)fbw);
        c.distance=distance; c.x=o.ex; c.z=o.ez;
        due.push_back(c);
    }
    // THE CROWD LIMIT (infantry_audio_math.h): the crowd sets every step's level, the
    // steps still ringing set how many may start, and the loudest of this tick's go first.
    g_infantryWalkers=walkers;
    g_infantryCrowd=infantry_audio_crowd_gain(walkers);
    std::vector<int> gains(due.size()), ids(due.size()), order(due.size());
    for (size_t i=0;i<due.size();++i) {
        due[i].volume=(int)(due[i].volume*g_infantryCrowd+0.5f);
        gains[i]=infantry_audio_gain(g_infantryZoom,due[i].distance,due[i].volume);
        ids[i]=due[i].id;
    }
    const int chosen=due.empty() ? 0 :
        infantry_audio_pick(&gains[0],&ids[0],(int)due.size(),
                            infantry_audio_budget((int)g_infantryVoices.size()),&order[0]);
    g_infantryHeld+=(unsigned)(due.size()-chosen);
    g_infantryStarted=0;
    for (int k=0;k<chosen;++k) {
        const Candidate& c=due[order[k]];
        InfantryAudioClip* clip=infantry_audio_clip(c.variant);
        if (!clip) continue;
        audio_backend_lock();
        const int handle=mixer_play_foley_pitched(mix,(short*)clip->pcm,clip->bytes/4,c.pan,c.pitch);
        if (handle>=0) {
            mixer_voice_fade(mix,handle,gains[order[k]],c.pan,6);
            g_infantryVoices.push_back(InfantryAudioVoice{handle,c.id,gains[order[k]],c.pan,c.variant,c.pitch,c.volume,c.x,c.z});
            ++g_infantryPlays;
            ++g_infantryStarted;
        }
        audio_backend_unlock();
    }
    g_infantrySteps.swap(next);
}

void infantry_audio_dump(void)
{
    printf("INFANTRYAUDIO|state|zoom=%.4f|zoomgain=%.4f|plays=%u|voices=%zu\n",
        g_infantryZoom,infantry_audio_zoom_gain(g_infantryZoom),g_infantryPlays,g_infantryVoices.size());
    printf("INFANTRYAUDIO|limit|walkers=%d|crowd=%.4f|started=%d|held=%u|maxvoices=%d|pertick=%d\n",
        g_infantryWalkers,g_infantryCrowd,g_infantryStarted,g_infantryHeld,
        (int)INFANTRY_AUDIO_MAX_VOICES,(int)INFANTRY_AUDIO_STARTS_PER_TICK);
    for (size_t i=0;i<g_infantryVoices.size();++i) {
        const InfantryAudioVoice& v=g_infantryVoices[i];
        printf("INFANTRYAUDIO|voice|id=%d|gain=%d|pan=%d|variant=%d|pitch=%d|volume=%d\n",v.id,v.gain,v.pan,v.variant+1,v.pitch,v.volume);
    }
}

/* ---------- hud_audio.h ---------- */

/* THE HUD SOUNDS PLAY ON THE SIDEBAR'S OWN BUTTONS AND NOWHERE ELSE: each production
   entry, the scroll arrows, repair, sell, power, map and the category tabs. Empty
   panel, radar and credit surfaces are not buttons. The screen-edge plates along the
   top (OPTIONS, DATABASE, SIDEBAR) are menu buttons, not part of the bar, and stay
   silent; so does the selected-unit card. Enhanced menus own their separate
   feedback route while Options or the Database is open. */
int hud_audio_hit(float x, float y, int w, int h)
{
    if (!g_fx.enabled || g_editOn || fxp_is_open() || g_optOpen || g_cxOpen) return -1;
    sb_layout(w, h);
    int col = -1, slot = -1;
    const SbHit hit = sb_hit_at(x, y, &col, &slot);
    if (hit == SBH_ITEM) {
        const EH_Display* display = eh_enabled() ? eh_display(col, slot) : NULL;
        const int idx = eh_enabled() ? (display ? display->engine : -1)
                                    : sb_col_base(col) + g_sbTop[col] + slot;
        if (idx < 0 || idx >= (int)g_sbState.entry.size() ||
            (!eh_enabled() && g_sbState.entry[idx].column != col)) return -1;
        return 1000 + idx;
    }
    if (hit == SBH_NONE || hit == SBH_RADAR || hit == SBH_CREDITS || hit == SBH_LOCKED ||
        hit == SBH_OPTIONS || hit == SBH_DATABASE || hit == SBH_SIDEBAR) return -1;
    return 100 + hit * 4 + (col >= 0 ? col : 0);
}

void hud_audio_event(const SDL_Event& e, int w, int h, float sx, float sy)
{
    if (e.type == SDL_MOUSEMOTION) {
        int hit = hud_audio_hit(e.motion.x * sx, e.motion.y * sy, w, h);
        if (hit >= 0 && hit != g_ambHover) ambience_hud_sound(false);
        g_ambHover = hit;
    } else if (e.type == SDL_MOUSEBUTTONDOWN &&
               (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT)) {
        int hit = hud_audio_hit(e.button.x * sx, e.button.y * sy, w, h);
        if (hit >= 0) ambience_hud_sound(true);
        g_ambHover = hit;
    } else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_LEAVE) {
        g_ambHover = -1;
    }
}

/* ---------- cinematic_audio.h ---------- */

CinematicClip g_cinematicClips[CIN_COUNT]={};
unsigned g_cinematicPlays[CIN_COUNT]={};
unsigned g_cinematicSplashes=0;
int g_cinematicLast[CIN_COUNT]={-1000,-1000,-1000,-1000,-1000};
int g_cinematicRumble=-1, g_cinematicGain=0;
long g_cinematicAt[CIN_COUNT]={-1,-1,-1,-1,-1};
const char* g_cinematicNames[CIN_COUNT]={"placement_impact","building_collapse","vehicle_impact","structural_damage","construction_rumble"};

CinematicClip* cinematic_audio_clip(int kind)
{
    CinematicClip& c=g_cinematicClips[kind];
    if (c.tried) return c.pcm?&c:NULL;
    c.tried=true;
    const char* custom=getenv("OPENCNC3D_CINEMATIC_DIR");
    const char* dirs[]={"cinematic","data/cinematic","../data/cinematic"};
    for(int i=0;i<(custom && *custom?1:3);++i) {
        char path[1024]; SDL_AudioSpec spec;
        snprintf(path,sizeof path,"%s/%s.wav",custom && *custom?custom:dirs[i],g_cinematicNames[kind]);
        if (!SDL_LoadWAV(path,&spec,&c.pcm,&c.bytes)) continue;
        if (spec.freq==MIX_RATE && spec.channels==2 && spec.format==AUDIO_S16LSB && c.bytes && c.bytes%4==0) {
            fprintf(stderr,"CINEMATICAUDIO|loaded|%s|frames=%u\n",g_cinematicNames[kind],c.bytes/4);return &c;
        }
        SDL_FreeWAV(c.pcm);c.pcm=NULL;
    }
    fprintf(stderr,"CINEMATICAUDIO|missing/invalid|%s\n",g_cinematicNames[kind]);return NULL;
}

// `splash`: a placement impact played as Red Alert's water splash (VOC_SPLASH, SPLASH9) in
// place of placement_impact, at the same gain and with the same duck: a building in the sea.
void cinematic_audio_note_as(int kind,float x,float z,float mass,bool splash)
{
    if (!g_au || !g_fx.enabled || g_editOn || kind<0 || kind>=CIN_RUMBLE || !cell_shown((int)x,(int)z) || shroud_cell_hidden((int)x,(int)z)) return;
    // Keep the strongest of same-kind simultaneous impacts, avoiding coherent stacking.
    for(size_t i=0;i<g_cinematicEvents.size();++i)
        if (g_cinematicEvents[i].kind==kind) {
            if (mass>g_cinematicEvents[i].mass) g_cinematicEvents[i]=CinematicEvent{kind,x,z,mass,splash};
            return;
        }
    g_cinematicEvents.push_back(CinematicEvent{kind,x,z,mass,splash});
}

void cinematic_audio_stop(void)
{
    if (g_au) {
        audio_backend_lock();Mixer* mix=cnc_audio_mixer(g_au);
        for(size_t i=0;i<g_cinematicVoices.size();++i) mixer_voice_stop(mix,g_cinematicVoices[i].handle);
        mixer_voice_stop(mix,g_cinematicRumble);mixer_duck_reset(mix);audio_backend_unlock();
    }
    g_cinematicEvents.clear();g_cinematicVoices.clear();g_cinematicRumble=-1;g_cinematicGain=0;
    for(int i=0;i<CIN_COUNT;++i) g_cinematicLast[i]=-1000;
}

void cinematic_audio_update(int fbw,int fbh,bool running)
{
    if (!g_au || !g_fx.enabled || g_editOn) {cinematic_audio_stop();return;}
    Mixer* mix=cnc_audio_mixer(g_au);
    float x0,x1,z0,z1;view_ground_bounds(fbw,fbh,&x0,&x1,&z0,&z1);
    if (!running) {
        g_cinematicEvents.clear();audio_backend_lock();
        for(size_t i=0;i<g_cinematicVoices.size();++i) mixer_voice_fade_stop(mix,g_cinematicVoices[i].handle,40);
        mixer_voice_fade_stop(mix,g_cinematicRumble,80);audio_backend_unlock();g_cinematicGain=0;return;
    }
    audio_backend_lock();
    for(size_t i=0;i<g_cinematicVoices.size();) {
        CinematicVoice& v=g_cinematicVoices[i];
        if (!mixer_voice_active(mix,v.handle)) {g_cinematicVoices.erase(g_cinematicVoices.begin()+i);continue;}
        int pan;float distance=cinematic_audio_place(v.x,v.z,fbw,fbh,x0,x1,z0,z1,&pan);
        mixer_voice_fade(mix,v.handle,(int)(v.gain*distance),pan,25);++i;
    }
    audio_backend_unlock();
    for(size_t i=0;i<g_cinematicEvents.size();++i) {
        const CinematicEvent& e=g_cinematicEvents[i];int pan;
        const float distance=cinematic_audio_place(e.x,e.z,fbw,fbh,x0,x1,z0,z1,&pan);
        if (distance<=0 || g_engineFrame-g_cinematicLast[e.kind]<3) continue;
        const int gain=cinematic_audio_impact_gain(e.kind==CIN_PLACE,e.mass);
        if (e.splash) {
            // the 1996 clip from the sound bank, which pins it while it plays (and locks the
            // backend itself); a disc without it is silent here, as the bank's other misses are
            int h=cnc_audio_play_named(g_au,"SPLASH9.AUD",MIX_BUS_FX,0,pan,200);
            if (h<0) continue;
            audio_backend_lock();
            mixer_voice_fade(mix,h,(int)(gain*distance),pan,4);g_cinematicVoices.push_back(CinematicVoice{h,e.kind,gain,pan,e.x,e.z});
            ++g_cinematicPlays[e.kind];++g_cinematicSplashes;g_cinematicLast[e.kind]=g_engineFrame;g_cinematicAt[e.kind]=mixer_frames_rendered(mix);
            mixer_duck(mix,cinematic_audio_duck_depth(CIN_IMPACT_DUCK,gain*distance/1000.0f,mixer_bus_gain_get(mix,MIX_BUS_FX)),12,230,1100);
            audio_backend_unlock();
            continue;
        }
        CinematicClip* c=cinematic_audio_clip(e.kind);if (!c) continue;
        audio_backend_lock();int h=mixer_play_cinematic(mix,(short*)c->pcm,c->bytes/4,pan,0);
        if (h>=0) {
            mixer_voice_fade(mix,h,(int)(gain*distance),pan,4);g_cinematicVoices.push_back(CinematicVoice{h,e.kind,gain,pan,e.x,e.z});
            ++g_cinematicPlays[e.kind];g_cinematicLast[e.kind]=g_engineFrame;g_cinematicAt[e.kind]=mixer_frames_rendered(mix);
            // The placement lands in a hush: the bed steps back so the hit has headroom.
            if (e.kind==CIN_PLACE)
                mixer_duck(mix,cinematic_audio_duck_depth(CIN_IMPACT_DUCK,gain*distance/1000.0f,mixer_bus_gain_get(mix,MIX_BUS_FX)),12,230,1100);
        }
        audio_backend_unlock();
    }
    g_cinematicEvents.clear();
    // Use the actual placement rig timing and strength, including late Yard landing,
    // cut-short construction and the post-rise fade. Only owned visible placements.
    float best=0;int bestPan=0;
    for(std::map<long long,EplcBld>::const_iterator it=g_eplcBld.begin();eplc_rule_now() && it!=g_eplcBld.end();++it) {
        const EplcBld& E=it->second;
        if (E.mode!=EPS_PLACE || !E.mine || E.cut || E.model<0 || E.model>=(int)g_eplc.size()) continue;
        const EplcModel& P=g_eplc[E.model];const EplcRig& R=P.rig[0];int pan;
        const float env=cinematic_audio_rise((engine_time()-(float)E.start)/15,R.r0,R.r1,P.cam[2]);
        const float mass=(float)(E.fw>E.fh?E.fw:E.fh);
        const float gain=cinematic_audio_rumble_level(P.cam[1],mass,env)*cinematic_audio_place(E.wx,E.wz,fbw,fbh,x0,x1,z0,z1,&pan);
        if(gain>best) {best=gain;bestPan=pan;}
    }
    g_cinematicGain=(int)(best*CIN_RUMBLE_GAIN);
    if(g_cinematicGain>0 && !mixer_voice_active(mix,g_cinematicRumble)) {
        CinematicClip* c=cinematic_audio_clip(CIN_RUMBLE);
        if(c) {
            long s0,s1,xf;cinematic_audio_rumble_body(c->bytes/4,&s0,&s1,&xf);
            audio_backend_lock();g_cinematicRumble=mixer_play_cinematic(mix,(short*)c->pcm,c->bytes/4,bestPan,1);
            if(g_cinematicRumble>=0) mixer_voice_loop_xfade(mix,g_cinematicRumble,s0,s1,xf);
            audio_backend_unlock();if(g_cinematicRumble>=0) {++g_cinematicPlays[CIN_RUMBLE];g_cinematicAt[CIN_RUMBLE]=mixer_frames_rendered(mix);}}
    }
    audio_backend_lock();
    if(g_cinematicGain>0) {
        mixer_voice_fade(mix,g_cinematicRumble,g_cinematicGain,bestPan,60);
        if(mixer_voice_active(mix,g_cinematicRumble))
            mixer_duck(mix,cinematic_audio_duck_depth(CIN_RUMBLE_DUCK,g_cinematicGain/1000.0f,mixer_bus_gain_get(mix,MIX_BUS_FX)),150,150,600);
    }
    else mixer_voice_fade_stop(mix,g_cinematicRumble,100);
    audio_backend_unlock();
}

void cinematic_audio_dump(void)
{
    printf("CINEMATICAUDIO|state|place=%u|collapse=%u|vehicle=%u|damage=%u|rumble=%u|rumblegain=%d|voices=%zu|pending=%zu|duck=%d|placeat=%ld|rumbleat=%ld|splash=%u\n",g_cinematicPlays[0],g_cinematicPlays[1],g_cinematicPlays[2],g_cinematicPlays[3],g_cinematicPlays[4],g_cinematicGain,g_cinematicVoices.size(),g_cinematicEvents.size(),
           g_au?mixer_duck_get(cnc_audio_mixer(g_au)):1000,g_cinematicAt[CIN_PLACE],g_cinematicAt[CIN_RUMBLE],g_cinematicSplashes);
}
