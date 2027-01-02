/* eyes_fx_state.cpp -- the visual settings.
   One part of the game view; eyes_internal.h declares what the parts share. */
#ifndef FX_STATE_HEADER_ONLY
#include "eyes_internal.h"
#endif

FxState g_fx;

/* The shipped settings of each mode. Classic is the DOS 2D scene, N64 uses the
   cartridge-style terrain and infantry settings, and Enhanced retains the live defaults. */
FX_STATE_MAYBE_UNUSED void fx_mode_defaults(FxState* s)
{
    int r;
    for (r = 0; r < FXR_COUNT; r++) {
        const float v = fx_mode_live(s, r);
        s->mode_row[FX_MODE_ENHANCED][r] = v;
        s->mode_row[FX_MODE_N64][r]     = 0.0f;
        s->mode_row[FX_MODE_CLASSIC][r]  = 0.0f;
    }
    s->mode_row[FX_MODE_CLASSIC][FXR_TEXSET] = (float)FX_TEX_DOS;
    s->mode_row[FX_MODE_CLASSIC][FXR_INFSET] = (float)FX_INF_DOS;
    s->mode_row[FX_MODE_CLASSIC][FXR_SS]     = 1.0f;              /* no supersampling */
    s->mode_row[FX_MODE_N64][FXR_UISCALE] = 0.0f;                 /* 1x: the largest */
    s->mode_row[FX_MODE_N64][FXR_PERSP]   = (float)FX_PERSP_CLASSIC;
    s->mode_row[FX_MODE_N64][FXR_TEXSET]  = (float)FX_TEX_N64;
    s->mode_row[FX_MODE_N64][FXR_INFSET]  = (float)FX_INF_DOS;
    s->mode_row[FX_MODE_N64][FXR_SS]      = 1.0f;                 /* no supersampling */
}

int fx_texset_on = FX_TEX_N64;
int fx_grass_before_cart = -1;

FX_STATE_MAYBE_UNUSED void fx_grass_follow_texset(void)
{
    if (fx_texset_get() == FX_TEX_N64) {
        if (fx_grass_before_cart < 0) fx_grass_before_cart = g_fx.grass ? 1 : 0;
        if (g_fx.grass) {
            g_fx.grass = 0;
            fprintf(stderr, "FX|grass|off with the cartridge terrain art, which it is "
                            "not tuned against; the 1995 art brings it back\n");
        }
    } else {
        if (fx_grass_before_cart > 0 && !g_fx.grass) {
            g_fx.grass = 1;
            fprintf(stderr, "FX|grass|back on with the 1995 terrain art\n");
        }
        fx_grass_before_cart = -1;
    }
}

int fx_infset_on = FX_INF_DOS;
int g_fxRedAlert = 0;

void fx_defaults(FxState* s)
{
    /* The include is generated from docs/tuning/opencnc3d-fx-2026-10-22-1351.cfg;
       machine/display controls and per-mode rows remain outside the shared defaults. */
    /* HISTORICAL NOTE (superseded): the earlier C&C-only tuning block was a COPY of
       docs/tuning/opencnc3d-fx.cfg rather than a set of taste judgements made here.
       Until that evening the compiled defaults were the pre-tuning set (sun 315/52,
       gamma 0.62, bloom 0.55, supersampling 2x) and the tuned picture existed only in a
       cfg file that shipped on neither platform, which is why Windows and the Mac did
       not agree, and why the Windows shadows fell in the wrong place.

       THE WHOLE PICTURE COMES FROM A TUNING SESSION, not from this file. The settings a
       tuned session was left sitting on were taken back dial for dial, which is what
       docs/tuning/opencnc3d-fx.cfg now holds: 248 rows, and re-checked mechanically rather
       than trusted, the saved file and this block agree on 246 of them. EXACTLY TWO ARE
       NOT COPIED, and each is marked again where it is set:

         enabled      the file says 1 because it was saved from a running Enhanced
                      session. It stays 0 here because fx_defaults is what every gate in
                      the project renders from, and the suite must measure the SHIPPED
                      picture; the game turns the chain on for a player at boot, in
                      game_visuals_default_enhanced. Baking 1 would switch the chain on
                      inside every measuring instrument here.
         smooth_anim  the file says 0. That is one machine's preference for how
                      animation reads, not a decision about what the game ships as, and
                      a preference belongs in a player's own settings file where it
                      already is. It stays ON here, which is what a new player gets.

       Anything else that ever stands off this block is drift, not a decision. If these
       change again, change them HERE and re-copy the file; the two must not drift.

       THE SAVED FILE CANNOT TELL YOU WHICH TWO THOSE ARE, so do not go looking there for
       the list. fx_save writes its own header and that header explains one thing only:
       that a trailing comment marks a row standing off the default it shipped with. Both
       rows above carry such a marker, and so would any row somebody had simply nudged on
       the panel before saving, which is the whole difficulty. The list is the two named
       here, and each is marked again at the line that sets it. */
    /* Visual defaults updated from the director's F5 save.
       Display size/mode, VSync, statistics and the boot master switch stay as shipped. */
    memset(s, 0, sizeof *s);
    /* THE INPUT DEFAULTS are the shipped binding: the Classic scheme and the middle button
       are the zeros the memset leaves, and the keys are FX_KEYS' own. */
    for (int k = 0; k < FXK_COUNT; k++) s->keybind[k] = FX_KEYS[k].code;
    s->fow_smooth=1; s->fow_falloff=1.0f; s->fow_darkness=0.45f;
    s->fow_final=1.0f; s->fow_noise=0.5f;
    s->ns_bright=s->ns_contrast=s->ns_gamma=s->ns_sat=1.0f;
    s->experimental_height = 0.42321f;
    s->experimental_relief_mode  = 0.0f;
    s->experimental_relief_steps = 15.78571f;

    /* 1. BILINEAR IS ON, on both platforms, and it is one default rather than two.
          it belongs in Enhanced mode, and a PER-PLATFORM default is what caused
          the divergence in the first place, so there is exactly one answer here.
          Note this does not filter anything by itself: fx_filter_on starts at 0 and
          only fx_filter_set moves it, so the bare renderer still samples point-wise
          and the pixel gates measure what they always did. */
    s->bilinear = 1;
    /* VERTICAL SYNC OFF BY DEFAULT. On, a frame that misses one refresh of a 60 Hz screen
       waits for the next whole one, so a frame of 18 ms shows as 30 FPS; measured on
       Windows players' machines, that cliff turned frames of 17 to 20 ms into a steady 28
       to 30 FPS, which they reported as the game being slow. Off, the counter shows the
       real rate and the picture may tear. On and adaptive (on while fast enough, off when
       a frame is late) stay one click away in Options, Advanced. */
    s->vsync = 0.0f;
    s->hdr_look = 1.0f; s->hdr_white = 203.0f; s->hdr_peak = 1000.0f;

    /* ON, deliberately. Note this is a DEFAULT and not a contract with
       the measuring instruments: the smoothing it enables is still gated behind the live
       loop turning it on, so --shot and --script are unaffected whatever this says.

       NOT COPIED FROM THE FILE (1 of 2). The tuned file carries smooth_anim 0, and that
       is the one row in it that must NOT be baked: it is a preference about how
       animation reads on one machine, held in that machine's own settings file, and not
       a statement about what the game ships as. A new player gets it on. */
    s->smooth_anim = 1;

    /* ON, by project decision, and harmless to the gates for the same reason the two above are: the
       value is only ever pushed into the sidebar by the Enhanced path or the Visuals
       dialog, and a bare cnc_eyes run reaches neither. */
    s->new_hud = 1;

    /* THE ENHANCED TEXTURES by project decision: Enhanced Visuals draws the 1995 tile
       art remastered at 30 texels a cell (it drew the 1995 art itself before). A theater
       with no pack falls back to the 1995 art at draw time. Harmless to the gates for
       exactly the reason bilinear's note above gives -- the value is a preference and
       fx_texset_on is the switch, and only the Enhanced path and the Visuals dialog move
       it. Classic keeps the 1995 art. */
    s->texset = (float)FX_TEX_ENH;
    s->clear_saturation = 0.42857f;
    s->sand_brightness = s->sand_contrast = 1.0f;
    s->unified_lighting = 1;
    s->sun_energy = s->sky_energy = 1.0f;
    s->st_second_sun_on=s->vh_second_sun_on=s->inf_second_sun_on=0;
    s->st_second_sun_power=s->vh_second_sun_power=s->inf_second_sun_power=1.0f;
    s->second_sun_on=0; s->second_sun_az=225.0f; s->second_sun_energy=1.0f;
    s->terrain_ambient = 0.55f;
    s->shadow_black_limit = 0.035f;
    s->object_shadow_fill = 0.30f;
    s->etree_shadow_fill = 0.25f;
    s->grass_terrain_red = s->grass_terrain_green = s->grass_terrain_blue = 1.0f;
    s->desert_terrain_red = s->desert_terrain_green = s->desert_terrain_blue = 1.0f;
    s->sand_terrain_red = s->sand_terrain_green = s->sand_terrain_blue = 1.0f;
    s->snow_terrain_red = s->snow_terrain_green = s->snow_terrain_blue = 1.0f;

    s->terrain_relief = 1;
    s->terrain_relief_height = 0.32f;
    s->sand_saturation = 0.84375f;
    s->snow_brightness = s->snow_contrast = s->snow_saturation = 1.0f;

    /* The 1995 sprites, which is what this project has drawn since dosinfantry.pack
       landed. Changing the default would change every existing screenshot. */
    s->infset = (float)FX_INF_DOS;

    /* The tabbed Enhanced HUD uses the largest whole-number zoom that fits. The old
       half-size default reduced its eight-row housing to native size even at 1440p.
       Players can still choose the smaller setting in Visuals. This preference reaches
       the sidebar through Enhanced and Visuals; bare measurement runs are unchanged. */
    s->ui_scale = 0.0f;
    s->display_mode = 1.0f;
    s->res_w = 0.0f;
    s->res_h = 0.0f;
    s->perspective = (float)FX_PERSP_CLASSIC;
    /* THE ISOMETRIC DEFAULTS are the director's own, tuned on the F5 panel and sent
       back: a 16-degree turn to the left, a fixed 53-degree tilt, a
       48-degree field and 1.1x the distance. The first picture was -45 / 0 / 50 / 1. */
    s->structure_fresnel_on=1;s->structure_fresnel_strength=.18f;s->structure_fresnel_width=.6f;s->structure_fresnel_power=2.5f;s->structure_fresnel_softness=.85f;s->structure_fresnel_blend=0;s->structure_fresnel_r=s->structure_fresnel_g=s->structure_fresnel_b=1.f;
    s->unit_fresnel_on=1;s->unit_fresnel_strength=.18f;s->unit_fresnel_width=.6f;s->unit_fresnel_power=2.5f;s->unit_fresnel_softness=.85f;s->unit_fresnel_blend=0;s->unit_fresnel_r=s->unit_fresnel_g=s->unit_fresnel_b=1.f;
    s->iso_yaw = 16.0f; s->iso_pitch = 53.0f; s->iso_fov = 48.0f; s->iso_dist = 1.10f;
    s->cursor_scale = 0.4f;
    s->debug = 0.0f;            /* a workshop control: never on unless asked for */
    s->overlay_arrays = 0;      /* likewise; see overlay_arrays.h for why it is off */
    s->inf_scale_exp = 1.09821f;
    s->inf_scale = 0.76786f;      /* a quarter smaller, by request */

    /* The softening is wanted, so it is on. Not 1.0: a full blur of a 24x24 frame
       loses the crater's shape as well as its edge. 0.6 takes the staircase off without
       turning a scorch mark into a smudge of the wrong kind. A panel dial, so it stays
       open to tuning. */
    s->decal_soft = 0.60f;

    /* ON, by decision: the gesture was asked for and a player should not have to go
       looking for it. Harmless to the gates because it arms only from a real
       right-button press that has travelled past the click threshold. */
    s->right_drag_scroll = 1;

    /* ON: it is what both source games did. Harmless to the picture gates, which are
       silent runs; the sound gates that measure a silent stretch turn it off by name. */
    s->cash_tick = 1;

    /* OFF: S, A and D keep their orders for anyone who does not ask otherwise. */
    s->wasd_scroll = 0;

    s->pic_bright = s->pic_contrast = s->pic_colour = FX_PIC_MID;
    s->quiet_queue = 1;
    s->classic_large = 1;
    s->hover_help = 1;
    s->fps_limit = 0.0f;

    /* 2. NOT COPIED FROM THE FILE (2 of 2). The saved preset says enabled 1 because it
          was saved from a running Enhanced session. The compiled default stays OFF: the
          gates must see the shipped picture, and the GAME turns the chain on for itself
          in game_visuals_default_enhanced(). Baking 1 here would switch the chain on
          inside every measuring instrument in the project. */
    s->enabled = 0;

    /* THE VI GAMMA IS OFF DELIBERATELY, and it is the only decoded number in this file
       (VI_CTRL = 0x0000320E sets GAMMA_ON in all four of the cartridge's mode structs).
       It was 1/0.62 here before tuning; off is where it landed. Recorded as a
       deliberate deviation rather than quietly reinstated: this is the one dial where
       the console has an opinion and it has been overruled. */
    s->gamma_on = 0;    s->gamma = 1.00000f;

    /* 1x, AND THE TUNED FILE AGREES. An earlier preset carried ss_scale 2, saved from a
       session with the Visuals SUPERSAMPLE box ticked, and was deliberately not copied:
       fx_defaults reaches every gate, so baking 2 would quietly make the whole measuring
       suite render at twice the resolution. Supersampling is already a checkbox, and the
       box reads its own state back off this dial, so a player who wants it still gets
       it. Kept as a note because it is the trap a future re-copy would walk into. */
    s->ss_scale = 1.00000f;

    /* TEMPORAL ANTI-ALIASING ON. 0.90 keeps about the last ten frames in the blend, the
       usual balance between a settled edge and a moving unit that does not smear; the
       sharpen is light enough that a still edge reads no harder than the supersampled
       one. */
    s->aa_mode = 1.0f;
    s->taa_feedback = 0.90f;
    s->taa_sharpen = 0.25f;
    s->taa_reactive = 0.85f;
    /* FULL RETINA RESOLUTION IS OFF. It puts four times the pixels behind the whole
       chain, and no other single setting costs as much frame time. A borderless window
       on a 3008x1692-point display is drawn at 6016x3384 with it on. Measured there with
       every master on, in scripted runs that wait for the blend to finish (so these read
       low): Tiberian Dawn's base 15 fps on against 29 off, Red Alert's snow mission 18
       against 45, a Red Alert skirmish 23 against 55; with the blend off, 18 against 68,
       22 against 89 and 28 against 112.
       One setting for both games: Red Alert reads it from Tiberian Dawn's file whenever
       that file exists (game_visuals_default_ra). The panel row turns it on; it applies at
       the next start. */
    s->hidpi = FX_HIDPI_DEFAULT;

    /* THE SUN. Tuned on the panel and kept, not the cartridge's, and knowingly so: the
       ROM's own light is 45.0 / 35.264 and this is 20.12 degrees off it. Registered as a
       deliberate deviation as a known gap; do not "correct" it back. */
    s->shadow_on = 1;
    s->sun_az = 67.50000f; s->sun_el = 27.28572f;
    s->shadow_strength = 0.86607f;
    s->shadow_soft = 1.35714f;
    s->shadow_bias = 0.002f;
    s->shadow_span = 1.45714f;
    s->shadow_ox = 11.57143f; s->shadow_oz = 7.71428f;
    s->shadow_res = 4096.0f;
    s->shadow_r = 0.49107f; s->shadow_g = 0.58000f; s->shadow_b = 0.68750f;
    s->shadow_terrain = 1;
    s->terrain_shadow_strength = 0.6875f;
    s->terrain_brightness = 0.91071f; s->terrain_contrast = 1.03571f;
    /* THE SMOOTH GROUND, on: the per-corner normal, a 1.5-texel normal
       offset, a penumbra of 0.08 cells (about five texels at the default box), every
       cell still casting. Tuned on the SCB05EA cliff; docs/CHANGELOG.md has the why. */
    s->terrain_normals = 1;
    s->sun_lambert = 1;
    s->sun_floor = 0.23214f;
    /* 0.30 of a cell is roughly the clearance under a tracked hull, which is the gap
       this exists to darken. Eight steps over that is a sample every four centimetres
       of world at the shipped cell size. The thickness is twice the reach, which is
       loose on purpose: too tight and a blocker seen at a grazing angle is missed. */
    s->contact_on       = 1;
    s->contact_len      = 0.13705f;
    s->contact_steps    = 3.0f;
    s->contact_thick    = 0.33973f;
    s->contact_bias     = 0.01786f;
    s->contact_strength = 0.60714f;
    s->veh_slope = 1.0f;
    s->veh_slope_span = 0.40f;
    s->veh_slope_max = 32.0f;
    s->spr_shadow_scale = 1.7f;
    s->shadow_noff = 1.5f; s->shadow_pen = 0.08f; s->shadow_terrain_rise = 0.0f;
    s->ssao_foliage = 0.79464f;
    /* GROUND BOUNCE (bounce_mod.h). On. A strength of 0.75 because the light pass still
       lights gamma-encoded colour, where a ratio reads stronger than on linear light:
       0.75 gives a shaded wall over snow or sand the lift linear light would. */
    s->bounce_on = 1;
    s->bounce_strength = 0.75f;
    /* Three quarters of a cell: the light pass reads the ground a cell out in front of
       each face, so this only has to soften the cells' edges. Wider, and a two-cell pit
       indoors took the floor's colour from the cells around it. */
    s->bounce_spread = 0.75f;

    /* CLOUD SHADOWS. TUNED THROUGH THE PANEL 4 Sep 2026 and ON from here, which is a
       reversal of the day before: they shipped off, on the argument that the cartridge
       has no weather and a bare run should draw the picture this project has always
       drawn. That argument is answered by WHERE the switch sits rather than by its
       value. The chain does not run at all in CLASSIC -- fx_world_begin returns on
       !enabled before anything is drawn -- so a cloud cannot reach the classic picture
       whatever this says, and ENHANCED is the mode that already carries the sun, the
       occlusion and the bloom, none of which the cartridge has either. On here means
       on in ENHANCED and nowhere else, and that is the whole of it.

       THE STRENGTH IS THE TUNED PANEL'S 0.473 (docs/tuning/opencnc3d-fx.cfg), chosen by
       eye in play. It is the stronger of the two settings tried: at 0.473 the cloud
       takes about 28 levels out of the shore and can read as rectangular joins between
       templates where it crosses one, which is why it once stood at 0.16, where it
       stays visible without disguising the ground material. cloud_scale is 20, which
       is the BOTTOM OF ITS RANGE -- one mass is then about two and a half cells, so
       this is fine tonal variation and not the drifting slabs the first draft aimed
       at. If it is ever wanted finer still, the range is what has to move, not this
       number; see the row in FX_PARAMS. */
    s->cloud_on = 1;
    s->cloud_strength = 0.30357f;
    s->cloud_cover = 0.34800f;
    s->cloud_sharp = 0.03600f;
    s->cloud_scale = 20.00000f;
    s->cloud_speed = 0.57100f;
    s->cloud_rot = 67.50000f;
    s->cloud_height = 12.00000f;
    s->fog_fx = 0; s->sand_fx = 1;
    s->fog_density = 0.05357f; s->fog_height = 1.46964f; s->fog_scale = 2.00000f;
    s->fog_speed = 0.57143f; s->fog_wind = 64.28571f; s->fog_light = 4.50000f;
    s->sand_density = 0.20536f; s->sand_height = 0.8f; s->sand_scale = 10.0f;
    s->sand_speed = 1.85714f; s->sand_wind = 80.35714f; s->sand_light = 5.50000f;
    /* LIGHT SHAFTS: on. One value for every theater, because a settings file that
       predates these rows seeds all four LIGHTING banks from the live value; what
       differs by theater (the haze's density and height) is atmosphere_mod.h's. */
    s->shafts_on = 1; s->shafts_strength = 0.80f; s->shafts_haze = 1.0f; s->shafts_phase = 0.20f;
    s->shafts_clouds = 0.25f;


    /* The sea, tuned through the panel in play: deeper and darker open water, a wider
       shore fade and rippled refraction. On in Enhanced the way the clouds are.
       Water reflections are retired; old preset values cannot restore them. */
    s->water_fx = 1;
    s->water_swash = 1;
    s->water_swash_hold = 0.0f;
    s->water_swash_opacity = 1.0f;
    s->water_align_length = 0.35f;
    s->water_align_blend = 2.15f;
    s->water_flow = 0.35000f;
    s->water_flow_rate = 0.25000f;
    s->water_current = 67.50000f;
    s->water_foam = 0.00000f;
    s->water_foam_width = 0.35714f;
    s->water_wave_len = 0.50000f;
    s->water_wave_speed = 0.35000f;
    s->water_shallow = 0.47321f;
    s->water_deep = 0.39286f;
    s->water_edge = 0.53571f;
    s->water_fade = 0.28571f;
    s->water_fade_width = 0.85268f;
    s->water_foam_cross = 0.13393f;
    s->water_pan = 0.35000f;
    s->water_river_width = 3.00000f;
    s->water_river_speed = 1.50000f;
    s->water_bump = 0.26786f;
    s->water_spec = 1.04464f;
    s->water_reflection_yaw = 0.0f;
    s->water_refract = 0.02036f;
    s->water_natural = 0.84821f;
    s->water_dark = 0.29464f;
    s->water_wake = 0.03571f;
    s->water_wake_width = 1.28214f;
    s->water_wake_sim = 1;
    s->water_wake_bump = 1.20000f;
    s->water_wake_ring = 0.12000f;
    s->water_wake_speed = 0.02000f;

    s->bloom_on = 1;
    s->bloom_threshold = 0.68000f; s->bloom_knee = 0.15000f;
    s->bloom_intensity = 0.92857f;
    s->explosion_bloom = 0.30f;
    s->muzzle_bloom = 0.25f; s->muzzle_flash_gain = 0.60f; s->muzzle_light_gain = 0.35f; s->bloom_radius = 1.93750f; s->bloom_passes = 4.0f;

    s->ssao_on = 1;
    s->ssao_radius = 0.20670f; s->ssao_intensity = 0.60714f;
    s->ssao_bias = 0.01384f;   s->ssao_power = 1.31250f; s->ssao_samples = 18.0f;
    s->ssao_ground = 0.5f;
    /* THE AUTHORED HULLS' OWN OCCLUSION STRENGTH, AND IT IS 1 BECAUSE THAT IS WHAT A
       HULL ALREADY HAD. Before the object class existed a vehicle fell into the "no
       normal" case, which takes the occlusion at full strength; anything else here
       would be a change to how vehicles are shaded smuggled in beside a change to
       which normal is used, and those are two different decisions. Measured on four
       Mammoths: at the foliage figure the occlusion moved the hull 11.2 levels against
       14.6 before, which is the pass quietly getting weaker for no stated reason. */
    s->ssao_object = 1.0f;
    /* GTAO, on by default. TUNED CLASS BY CLASS, NOT ON THE WHOLE FRAME: the ground fills
       most of any picture, so a frame's mean brightness can match the hemisphere method
       while every hull in it is a fifth darker. Measured against no occlusion at all over
       the before/after scene set, the median darkening of each class with these values
       and the theaters' own saved dials is, hemisphere method first and GTAO second:
       vehicles 5.5% and 6.2%, structures 2.2% and 2.5%, canopies 1.5% and 1.9%, props
       and soldiers 1.5% and 2.0%, ground 0.1% and 0.6%. The ground is where the contact
       shading is wanted: within eight pixels of a modelled object it darkens 1.3% to 5.2%
       where the hemisphere method managed 0.1% to 1.3%. A share of the sun (gtao_direct 0.3) is in for the contact
       shading the eye expects at a wall's foot even in sunlight; on the structures of a
       theater whose structure shade dial leaves them almost no sky, occlusion of the sky
       alone would never show. */
    s->ao_mode = 1.0f;
    s->gtao_radius = 0.60f; s->gtao_strength = 2.25f;
    s->gtao_slices = 3.0f;  s->gtao_steps = 4.0f;
    s->gtao_falloff = 0.615f; s->gtao_blur = 2.0f;
    s->gtao_bounce = 1.0f;  s->gtao_direct = 0.30f;
    s->gtao_sky = 1.0f;
    s->gtao_vehicle = 0.37f; s->gtao_structure = 0.67f; s->gtao_foliage = 0.23f;
    s->gtao_props = 0.33f;

    /* ON BY DEFAULT again: the panel saved in play switched it back on once the
       Tiberium field's light was rebuilt as a map-wide glow, at the dials below. */
    s->lights_on = 1;
    s->light_intensity = 0.96429f; s->light_radius = 2.87500f;
    s->light_falloff = 1.88393f;
    s->light_fade = 0.26786f;   /* 19 Aug: a real light does not stop, it fades */
    /* And a gun is not a fireball. the same evening: the muzzle lights 'linger a
       bit too long before fading away'. A shot is two ticks of emission, so its
       afterglow should be a blink; a burning wreck's can hang about. Separate dials
       rather than one scaled by a hidden constant, because these are two things
       judged separately, by eye. */
    s->light_fade_muzzle = 0.15000f;
    s->light_r = 1.00000f; s->light_g = 0.72000f; s->light_b = 0.36000f;
    s->light_explosions = 1; s->light_muzzle = 1; s->light_fire = 1;
    s->light_tiberium = 1;   /* on, as the panel saved in play has it */
    s->tib_light = 0.21429f; s->tib_light_spread = 2.25223f; s->tib_light_height = 0.80f;
    s->vlight_on = 1; s->vlight_shadows = 1;
    /* THE LAMPS AS THE LAB DRAWS THEM: every dial at 1, the strength, colour and reach
       being each lamp's own in its export (the lab's gain of 2.5 is carried in full). The
       lamps were retuned in the lab for the game's light, so nothing is scaled again here;
       the dials are for a player's taste. */
    s->vlight_head = 1.0f; s->vlight_tail = 1.0f; s->vlight_cone = 1.0f; s->vlight_range = 1.0f;
    s->vlight_glow = 1.0f;
    /* the specular maps as tuned in play over the remastered vehicles and buildings */
    s->vspec_on = 1; s->vspec_sun = 1.0f; s->vspec_sky = 1.0f; s->vspec_gloss = 1.0f;
    /* the materials, at the value pass that keeps every theater's brightness and its
       house colours: the sky's colour at an eighth, the satin highlight at seven tenths of
       its physical strength (about the light the old highlight added over a base) */
    s->pbr_on = 1; s->pbr_rough_scale = 1.0f; s->pbr_metal_scale = 1.0f; s->pbr_ibl_strength = 1.0f;
    s->pbr_sky_tint = 0.12f; s->pbr_sun_strength = 0.7f;
    /* flash glints and blast shadows (glint_glsl.h) */
    s->light_spec = 1; s->light_spec_strength = 1.0f;
    s->blast_shadows = 3.0f; s->blast_shadow_strength = 0.75f;
    s->light_spec_works = 0; s->light_spec_paint = 0.25f; s->light_spec_size = 0.1f;
    s->blast_shadow_steps = 12.0f; s->blast_shadow_near = 1.0f;
    s->blast_shadow_thick = 0.2f; s->blast_shadow_wall = 0.5f;
    /* LIT SOFT SMOKE: on; the values the before and after scenes were judged at */
    s->smoke_lit = 1; s->smoke_soft = 1.0f; s->smoke_light_strength = 1.5f;

    s->grade_on = 1;
    s->exposure = -0.10714f; s->contrast = 1.22321f; s->saturation = 1.12500f;
    s->temperature = 0.08929f; s->tint = 0.0f; s->lift = -0.03571f; s->gain = 1.55804f;

    /* OFF, AND THE TUNED FILE AGREES, which makes the tube's own dials below whatever
       the panel last showed rather than a chosen look. They are copied anyway so the
       file and this block agree dial for dial. */
    s->crt_on = 0;
    s->crt_scanline = 0.10714f; s->crt_mask = 0.71429f; s->crt_curve = 0.00536f;
    s->crt_bleed = 0.48214f; s->crt_vignette = 0.32143f; s->crt_hud = 1;
    /* 3. BUILDING SHATTER AND CAMERA SHAKE ARE A TUNED SET, taken off the panel dial for
       dial and replacing the first cut's guesses. What the tuning settled on: a harder
       outward blast (0.85 -> 1.098) with much LESS tumble (1.0 -> 0.295), pieces that
       roll a little less far (1.0 -> 0.688), a short linger at the slider's floor
       (3.0 -> 0.5, so the ground clears quickly), and a much heavier jolt (1.0 -> 2.518).

       CENTRE PULSE IS THE ONE DIAL NOT TAKEN FROM THAT SET. It was on there and shipped
       that way at first, then went back OFF once the reason was understood: the SHOCK
       texture is still baked through a misaligned window and draws about half a
       sprite-height BELOW the blast, which is registered as a defect of the bake. Turning
       it on shows that defect rather than the effect. It stays off until the sequences
       change and the effects pack is rebaked, and then it can be switched on as a fix
       rather than as a preference. */
    s->shatter_on = 1; s->shatter_pulse = 0; s->shake_on = 1;
    s->shake_amount = 2.518f;
    s->shatter_force = 1.098f; s->shatter_spin = 0.295f;
    s->shatter_roll = 0.688f; s->shatter_linger = 0.5f;

    /* 12. SELECTED ONLY, which is what the vanilla engine itself defaults to:
           Special.HealthBarDisplayMode = HB_SELECTED (tiberiandawn/special.h:76). This
           renderer shipped on the OTHER position, selected-or-damaged, and it was wrong
           in the way an always-on debug overlay is wrong -- every damaged buggy on the
           field wore a bar nobody had asked to see. The literal is HB_MODE_SELECTED,
           which cannot be named here: game/shroud_mod.h declares it and is included well
           below this header. The pip row reads the same rule and moves with it, which is
           also what the engine does. A cfg written before this dial existed carries no
           hb_mode line and now inherits selected-only. */
    s->hb_mode = 1.0f;

    /* 12b. SOLID TIBERIUM, ON under Enhanced. It is the whole reason the group exists,
            and Classic never reads any of it, so the shipped picture and every gate --
            none of which passes --gfx -- are untouched. The size is judged by eye
            against a unit: a full clump stands about half a medium tank's height. */
    s->tib3d = 1;
    s->tib3d_size = 0.27036f;
    s->tib3d_density = 1.56250f;
    s->tib3d_pod = 0.85f;
    s->tib3d_seat = 1.0f;
    s->tib3d_sink = 0.02143f;
    s->tib3d_glow = 0.37500f;
    /* The crystals turned from the art's own 105.1 degrees toward yellow-green and a
       little richer, as tuned in the panel; 105.1 and 1 give the art untouched. */
    s->tib_hue = 73.92857f; s->tib_sat = 1.16071f;
    s->tibfog_on = 1;
    s->tibfog_density = 0.26786f; s->tibfog_height = 0.85089f; s->tibfog_spread = 2.91964f;
    s->tibfog_glow = 1.23214f; s->tibfog_ambient = 0.02679f;
    s->tibfog_wisps = 0.75f; s->tibfog_drift = 0.37500f; s->tibfog_steps = 16.0f;
    s->tib3d_ground = 0.17411f;
    s->tib3d_pulse = 0.63393f;
    s->tib3d_growtime = 0.8f;
    s->tib3d_decal = 0;

    /* 12c. LEAFY TREES, OFF in the saved Enhanced tuning. The height is judged against a unit,
            the way the crystals are. The wind is deliberately gentle: a tree that waves
            is a tree nobody stops noticing. */
    s->tree3d = 1; /* accepted Enhanced tree models; imported tree pack retired */
    s->etree_height=1.28929f;s->etree_width=1.13839f;s->etree_vary=0.09643f;s->etree_lean=0.0f;s->etree_gain=0.84821f;
    /* 12d. REMASTERED EFFECTS, ON under Enhanced, graded as painted. */
    s->efx_enh = 1;
    s->efx_bright = 1.0f; s->efx_contrast = 1.0f; s->efx_sat = 1.0f;
    s->efx_gamma = s->efx_red = s->efx_green = s->efx_blue = 1.0f;
    s->inf_bright = s->inf_contrast = s->inf_gamma = s->inf_sat = 1.0f;
    s->inf_red = s->inf_green = s->inf_blue = 1.0f;
    /* 12d. REMASTERED BUILDING APRONS, ON under Enhanced. */
    s->bib_enh = 1;
    s->bib_enh_strength = 0.65f;
    s->bib_enh_cover = 0.35f;
    s->decal_enh = 1;
    s->tree3d_size = 1.73125f;
    s->tree3d_wind = 0.04107f;
    s->tree3d_wind_speed = 0.12902f;
    s->tree3d_wind_dir = 183.21429f;
    s->tree3d_vary = 0.22f;
    s->tree3d_burn = 1.0f;
    s->tree3d_lean = 0.23929f;
    s->tree3d_ao = 0.82143f;
    s->tree3d_trans = 0.62946f;
    s->tree3d_sheen = 0.75893f;
    s->tree3d_ambient = 1.27232f;
    s->tree3d_flutter = 0.07143f;
    s->tree3d_wrap = 1.23214f;
    s->tree3d_ao_floor = 0.63393f;
    s->tree3d_ao_gamma = 0.70982f;
    s->tree3d_ao_direct = 0.90179f;
    s->tree3d_gain = 0.36071f;

    /* THE RAIN, TUNED THROUGH THE PANEL and no longer the first set by eye. The numbers
       below are what the tuning panel's Rain switch turns on. There is no row for it on
       the Advanced page: rain ships off under ENHANCED as well as CLASSIC and stays a
       panel-only feature until its look is settled, so a release build, whose panel is
       compiled out, cannot reach it. */
    /* OFF by decision, and the tuned file agrees. The gates need it off as well: every
       --gfx gate reaches fx_defaults, and the inland arm of the camera gate requires two
       sub-tick phases of one tick to agree within fifty pixels, which falling rain
       cannot do. An earlier preset carried rain_fx 1 and was not copied. */
    s->rain_fx = 0;
    s->rain_amount = 0.76786f;
    s->rain_streaks = 0.84821f;
    s->rain_speed = 17.25000f;
    s->rain_len = 0.45f;
    s->rain_width = 0.020f;
    s->rain_height = 6.99107f;
    s->rain_slant = 0.25f;
    s->rain_wind = 154.28572f;
    s->rain_wet = 0.74107f;
    s->rain_dark = 0.49107f;
    s->rain_gloss = 26.50000f;
    s->rain_spec = 0.48214f;
    s->rain_ripple = 0.53571f;
    s->rain_ripple_scale = 6.99107f;
    s->rain_ripple_rate = 1.2f;
    /* THE PUDDLES ARE BACK ON, small. What made the first one a grey stain was a soft
       mask and a mid-grey fill; with a crisp outline, the sky held inside it and the
       rings breaking that up, a patch of standing water reads as standing water. */
    /* SMALL, and it has to be: on the first desert map every cell is level, so a tenth
       of the noise field became a rash of pale patches over the whole board. */
    s->rain_puddle = 0.37500f;
    s->rain_haze = 0.00000f;
    s->rain_overcast = 0.38393f;
    s->rain_drops = 0.00000f;
    s->rain_drop_force = 0.00000f;
    s->rain_water_ripple = 0.00000f;
    /* The second set, after the first was seen: the rings were far too large and too
       many and read as puddles everywhere, so they are a third the size, sparse and
       quieter; the puddles are a few patches rather than a quarter of the ground; the
       wet look leans on a glossy sky sheen instead; and a low fog drifts on the wind. */
    s->rain_ripple_density = 0.07143f;
    s->rain_ripple_shade = 0.00000f;
    s->rain_sheen = 0.07143f;
    s->rain_puddle_size = 34.91071f;
    s->rain_fog = 0.07143f;
    s->rain_fog_height = 1.08036f;
    s->rain_fog_scale = 21.16071f;
    s->rain_fog_speed = 1.00000f;
    s->rain_fog_detail = 1.00000f;
    /* THE RELIEF, and it is the answer to "this needs proper normals for everything":
       there are none in the data, so it is derived from the art. Ground carries more
       of it than a rolled steel plate does. */
    s->rain_relief = 0.06250f;
    s->rain_relief_body = 0.08036f;
    s->rain_puddle_mirror = 0.24107f;
    s->rain_puddle_edge = 0.26049f;
    s->rain_puddle_flat = 0.80355f;
    s->rain_sound = 0.45f;
    s->rain_splash = 0.00000f;
    s->rain_splash_size = 0.05000f;
    s->rain_splash_rate = 0.50000f;
    s->rain_sea = 0.69643f;
    s->rain_puddle_ssr = 0.62500f;
    /* THE SNOW: on, and only where it can show (Red Alert's snow maps). Clearly
       snowing and not a blizzard: flakes of a few pixels, falling slowly with a
       gentle flutter and a light wind. */
    s->snow_fx = 1;
    s->snow_amount = 0.75f;
    s->snow_size = 0.09f;
    s->snow_speed = 1.4f;
    s->snow_sway = 0.18f;
    s->snow_flutter = 1.0f;
    s->snow_wind = 120.0f;
    s->snow_drift = 0.35f;
    s->snow_height = 6.0f;
    s->snow_opacity = 0.85f;
    s->snow_settle = 3.0f;
    /* THE DISTANCE FOG: on, as tuned in the F5 panel. Temperate is a thin soft
       grey-green, the damp air over grass (a bluer grey read as frost), starting two
       cells past the middle of the view and thickening slowly; Desert a thicker warm
       pale sand, the dust over a dry plain. */
    s->dfog_on = 1;
    s->dfog_t_amount = 0.33036f; s->dfog_t_start = 2.0f; s->dfog_t_depth = 22.24107f;
    s->dfog_t_r = 0.70f; s->dfog_t_g = 0.74107f; s->dfog_t_b = 0.77f;
    s->dfog_d_amount = 0.31250f; s->dfog_d_start = 1.14286f; s->dfog_d_depth = 20.84822f;
    s->dfog_d_r = 0.83036f; s->dfog_d_g = 0.76f; s->dfog_d_b = 0.62f;
    s->tree3d_anim = 2.09821f;
    s->tree3d_anim_wind = 0.50000f;
    /* 12d. GRASS, OFF by default under ENHANCED too, and reachable only through the
            tuning panel, like the rain: no Advanced row until the look is settled.

            THE HEIGHT IS A PICTURE DECISION AND IT HAS BEEN MADE: 0.184 cells. It is
            not a measurement and it is not the botanically honest number, which is
            0.068 cells and comes out at 1.9 screen pixels on a 720p frame, well under
            what can read as anything but noise. 0.184 is 5.3 to 10.8 px depending on
            the zoom and reads as grass at a glance. The cost is a taller silhouette
            clearance, and it is paid: the draw asks for height*(1+vary)*1.35/tan(pitch),
            which at 0.184 is 0.28 cells at the shipped camera and 1.03 at the flattest
            the isometric row reaches, against the 1.216 the load measures and bakes. So
            it fits at both ends without the draw's clamp ever biting. */
    /* OFF by decision, and the tuned file agrees. An earlier preset said grass 1,
       saved from a session with the row ticked, and was not copied. It ships OFF so the
       ground a player meets first is the cartridge's; the tuning panel turns it on. Two
       legs of the grass gate set it by hand for the same reason. */
    s->grass = 1; /* On by default for Enhanced (the tuned file's); Classic/N64 mode rows remain off. */
    s->grass_density = 121.14286f;
    s->grass_density_max = 83.0f;
    s->grass_height = 0.13607f;
    s->grass_width = 0.03286f;
    s->grass_taper = 0.33929f;
    s->grass_vary = 0.36562f;
    s->grass_lean = 0.20536f;
    s->grass_wind = 0.28f;
    s->grass_wind_rate = 1.00f;
    s->grass_gust_len = 9.2f;
    s->grass_arc = 0.90f;
    s->grass_shiver = 0.35f;
    s->grass_tint = 0.57143f;
    s->grass_r = 0.42f; s->grass_g = 0.52f; s->grass_b = 0.24f;
    s->grass_patch = 0.49286f;
    s->grass_patch_len = 14.89286f;
    s->grass_root_fade = 0.22f;
    s->grass_root_alpha = 0.06f;
    s->grass_edge = 0.30f;
    s->grass_ao = 0.55f;
    s->grass_tip = 0.40714f;
    s->grass_gain = 0.99821f;
    s->grass_fade = 11.30357f;
    /* THE THEATRE GATE ADMITS TEMPERATE AND WINTER AND NOTHING ELSE, which is a
       decision about what the game should look like rather than a threshold. Measured
       green excess of each bank's CLEAR1 mean over neutral: TEMPERAT +0.1723, WINTER
       +0.0513, SAND +0.0187, SNOW -0.0111, DESERT -0.0182. A gate at 0.035 sits between
       winter and sand with room on both sides: it clears winter by a factor of 1.5 and
       turns sand away by 1.9. Desert stays bare on purpose. Its blades would take the
       sand's own colour, because a blade is mostly the ground it grows out of, so
       admitting it draws a quarter of a million cards that change the picture by an
       average of six levels a pixel and read as texture rather than as grass. */
    s->grass_theater_cut = 0.03929f;
    s->grass_colour_sd = 1.0f;
    /* A NUDGE, NOT A BOW WAVE. The pointer is a hand passing over a field, so the tip
       moves about half the blade's height and the circle is a little under two cells,
       a shade wider than the 3D cursor's own footprint on the ground. */
    s->grass_touch = 0.54643f;
    s->grass_touch_r = 1.85714f;

    /* 12e. The two life dials land on a whole number of the field's own quantisation
            step, which is what makes the decay exact in half floats: 60 s asks for two
            ulps a tick and achieves 68.3, and 18 s asks for eight and achieves 17.1. The
            achieved value is printed rather than the asked-for one. */
    s->crush_tread_life = 60.0f;
    s->crush_cover_life = 18.0f;
    s->crush_gauge = 0.47143f;
    s->crush_band = 0.05893f;
    s->crush_press = 0.30357f;
    s->crush_skirt = 1.00f;
    /* The two clocks of a vehicle driving over grass: bent flat in under a third of a
       second, then faded out over four, so the swath behind a moving tank reads as
       trampled grass going away rather than grass that was never there. */
    s->crush_flatten = 0.30f;
    s->crush_fade = 4.00f;
    /* A structure going up clears three cells round itself, on the same two clocks. */
    s->crush_bld_ring = 3.00f;

    /* 12f. THE GROUND TRACKS, on by default because they are part of what Enhanced
       looks like rather than weather somebody switches on. Note this block is reached
       only through the Enhanced tier switch, so every gate that renders from these
       defaults still renders the shipped picture: `enabled` is 0 here and the feature
       asks that question first.

       THE TWO WIDTHS ARE NOT THE CRUSH FIELD'S NUMBERS, and the difference is real
       rather than drift. crush_band is 0.059 of the beam, which is a hair over a
       millimetre of ground: it is that small because the field stamp has a one-texel
       floor under it and the floor is what actually sets the width there. A decal has
       no such floor, so it has to be told the width it wants. These are a tank's own
       proportions instead: the tracks sit near the outside of the hull and each one is
       about a quarter of the beam. */
    s->tmark_on    = 1;
    s->tmark_life  = 40.0f;
    s->tmark_dist  = 12.0f;
    s->tmark_dark  = 0.80f;
    s->tmark_gauge = 0.75f;
    s->tmark_band  = 0.26f;
    s->tmark_cleat = 0.22f;
    /* A MULTIPLY, so these are fractions of the ground rather than a paint: under a
       full cleat print at full strength the ground keeps 1 - 0.8*(1 - 0.45) = 0.56 of
       its red and 0.52 of its blue. Just over half, and a shade warmer than it was. */
    s->tmark_r     = 0.45f;
    s->tmark_g     = 0.41f;
    s->tmark_b     = 0.35f;
    s->tmark_blood = 10.0f;
    /* THE AUTHORED MODELS. On, because a .c3m has to be installed before any of this
       draws anything at all -- the switch decides what happens when one IS there, and
       an art set the player has gone to the trouble of installing should appear.
       The light is aimed at the sun the ground already uses rather than at a number
       that makes one render look good. The values below are the tuned panel's
       (docs/tuning/opencnc3d-fx.cfg): a slightly softer sun with a strong sky fill, gentler
       normals and ambient occlusion, as set by eye in play against the remastered
       buildings, vehicles and soldiers. The soldiers stand at 1.05 of the model's own
       height. */
    s->m3_on       = 1;
    s->m3inf_on    = 1;
    s->einf_on     = 1;
    s->einf_scale  = 0.96429f;
    s->einf_corpse_keep = 1;
    s->einf_corpse_max  = 200.00000f;
    s->einf_corpse_dark = 0.5f;
    s->einf_ragdoll = 1;
    s->einf_blood   = 1;
    s->einf_flash   = 1;
    s->einf_casings = 1;
    s->einf_gibs    = 1;
    s->einf_spray   = 1;
    /* SOLDIER_LIGHT_DEFAULTS: see the measurement at m3inf_sun. */
    s->m3inf_sun    = 0.30357f;
    s->m3inf_fill   = 0.16071f;
    s->m3inf_paint  = 0.55f;
    s->m3inf_shadow = 1;
    s->m3inf_runrate = 1.0f;     /* the gait blend as measured; see the field */
    s->freeinf_on  = 1;
    s->uvfx_on      = 1;
    s->uvfx_scale   = 0.33f;
    s->uvfx_sun     = 1.0f;
    s->uvfx_scatter = 0.5f;
    s->uvfx_gunsize = 3.0f;
    s->uvfx_gamesun = 1;
    s->curgreen_on    = 1;
    s->curgreen_scale = 0.7f;
    s->ecur_on        = 1;
    s->ecur_scale     = 0.75f;
    /* THE SCATTERED FOLIAGE. First guesses, made to be tuned on the panel; the block
       between the two FOLIAGE DEFAULTS markers is what tools/fol_defaults.py rewrites
       from a saved preset, so keep one assignment per line and nothing else in it. */
    /* FOLIAGE DEFAULTS BEGIN */
    s->fol_on          = 1;
    s->fol_shadows     = 0;
    s->fol_grass_shadows = 0;
    s->fol_bush_amt    = 0.0f;
    s->fol_grass_amt   = 0.35714f;
    s->fol_bush_size   = 0.325f;
    s->fol_grass_size  = 0.245f;
    s->fol_vary        = 0.22857f;
    s->fol_cluster     = 0.78571f;
    s->fol_cluster_len = 12.34821f;
    s->fol_margin      = 0.0f;
    s->fol_bush_mix    = 0.0f;
    s->fol_g1          = 1.0f;
    s->fol_g2          = 0.32143f;
    s->fol_g3          = 0.44643f;
    s->fol_tilt        = 0.08f;
    s->fol_wind        = 0.17679f;
    s->fol_flutter     = 0.00357f;
    s->fol_gain        = 0.1f;
    s->fol_grass_gain  = 0.38839f;
    s->fol_seed        = 11.0f;
    s->fol_bush_detail = 1.0f;
    s->fol_crush       = 1;
    s->fol_crush_r     = 0.25f;
    s->fol_flat_time   = 0.3f;
    s->fol_fade_time   = 4.0f;
    /* FOLIAGE DEFAULTS END */
    /* THE ROCKS. First guesses, to be tuned on the panel. */
    s->rock_on       = 1;
    s->rock_shadows  = 1;
    s->rock_physics  = 1;
    s->rock_amt      = 0.66964f;
    s->rock_spread   = 1.5f;
    s->rock_falloff  = 2.13393f;
    s->rock_size     = 0.30f;
    s->rock_vary     = 0.45f;
    s->rock_shrink   = 0.5f;
    s->rock_detail   = 0.61607f;
    s->rock_c1       = 0.625f;
    s->rock_c2       = 0.07143f;
    s->rock_c3       = 1.0f;
    s->rock_sink     = 0.40625f;
    s->rock_margin   = 0.15f;
    s->rock_gain     = 0.25268f;
    s->rock_seed     = 39.0f;
    s->rock_push     = 1.4f;
    s->rock_mass     = 1.2f;
    s->rock_friction = 0.6f;
    s->rock_bounce   = 0.2f;
    s->rock_gravity  = 12.0f;
    s->rock_pulse    = 3.0f;
    s->rock_pulse_r  = 3.0f;
    s->mottle_on         = 1;
    s->mottle_strength   = 0.09821f;
    /* Low, because a patch now covers up to sixteen cells rather than one and patches
       overlap on purpose. This is the share of cells that ANCHOR one, not the share of
       ground that ends up carrying any. */
    s->mottle_density    = 0.05357f;
    /* ON, and it does nothing at all without a sky pack installed: with none the shader
       takes the hemisphere branch, which is the picture this had before. */
    s->m3_env      = 1;
    /* ON, and it does nothing at all without a sky pack installed: with none the shader
       takes the hemisphere branch, which is the picture this had before. */
    s->m3_env      = 1;
    s->m3_sun      = 0.69643f;
    s->m3_ambient  = 3.00000f;
    s->m3_normal   = 0.76786f;
    s->m3_ao       = 0.51786f;
    s->m3_roughmin = 0.11607f;
    s->m3_specamb  = 0.76786f;
    /* ON, because the chain it replaces could not represent the light the authored
       models already produce: their shader computes values well past 1 and then had
       nowhere to put them. A driver with no float target falls back on its own and the
       picture is the old one. */
    /* OFF BY DEFAULT, and that is a deliberate difference from the other three. The
       other three change how the existing picture is presented; this one changes what
       the art IS, replacing the console's own lighting on every vehicle and building in
       the game. That is a decision about the project, not a rendering improvement, and
       it should be taken by switching it on rather than by not noticing it. */
    s->relight_on    = 0;
    /* CALIBRATED SO THE DEFAULT MOVES THE LIGHT AND NOT THE EXPOSURE. The console's
       baked shade on a surface facing up is around 0.75, and at the shipped sun
       elevation that surface sees N.L of 0.48; 0.95 x 0.48 + 0.28 lands at 0.74. So
       switching this on re-aims the light without re-grading the game, and the dials
       are there for anyone who wants it to do more than that. */
    s->relight_rough = 0.62f;
    s->relight_sun   = 0.95f;
    s->relight_amb   = 0.28f;
    s->relight_floor = 0.16f;
    s->relight_spec  = 0.35f;
    s->relight_clamp = 2.5f;
    s->hdr_on      = 0;
    s->tonemap     = 1.0f;
    /* 0.85, which leaves six sevenths of the range untouched. Measured on the test map:
       at this knee a frame whose brightest pixel is white comes out within one level of
       the eight bit chain's, so the switch buys headroom without buying a new look. */
    s->tone_knee   = 0.85f;
    s->bloom_clamp = 8.875f;
    /* LINEAR LIGHT (12q). On, with the curve that leaves the tuned look alone below its
       shoulder and the conversion that keeps every tuned light factor meaning what it
       meant. linear_exposure is a per-theater trim, kept in each theater's bank. Every
       bank starts at 0.06 stops: with all the modern features on, the occlusion, the
       shadowed haze of the light shafts and the anti-aliasing blend together took 1 to 5
       percent off the mean of the standard views, and this trim puts every one of them
       back within 3 percent of the eight bit chain (most within 2). */
    s->linear_on       = 1;
    s->tone_curve      = 1.0f;
    s->linear_exposure = 0.06f;
    s->linear_light_k  = 2.2f;
    s->emissive_hdr    = 1.0f;
    s->neutral_toe     = 0.0f;
    s->tone_hue        = 0.0f;
    s->emissive_floor  = 0.35f;
    s->bloom_hot_ceiling = 1.0f;
    /* 0.88 rather than the Khronos 0.76: graded RA snow sits at about 0.8 linear, and a
       shoulder starting under it squeezed a headlight pool and the snow round it into
       the same few levels (measured: the pool stood 24 levels above the snow, where the
       eight bit chain's clipped disc stood 31). At 0.88 the snow is untouched and only
       what used to clip is bent. */
    s->tone_start      = 0.88f;
    s->lamp_core       = 1.5f;
    /* THE STRUCTURES AND VEHICLES GROUPS, as tuned in the panel: structures a little
       brighter, less saturated and less glowing, much deeper in shade and occlusion;
       vehicles darker in the mid-tones, desaturated, less sunlit, more occluded. Neutral
       (every dial at 1) is the old path: see fx_struct_active below. Gates that test a
       group's mechanism set all eight to 1 first. */
    /* F5 tuning accepted 19 Oct 2026: exact saved visual dials; display/debug
       preferences remain per user. See docs/verification/2026-10-19-smooth-turns. */
    s->st_gamma    = 0.94375f;
    s->st_bright   = 0.92857f;
    s->st_contrast = 1.0f;
    s->st_sat      = 0.92857f;
    s->st_shade    = 1.32143f;
    s->st_sun      = 0.60714f;
    s->st_glow     = 0.75f;
    s->st_ao       = 1.60714f;
    s->vh_gamma    = 0.85f;
    s->vh_bright   = 0.76786f;
    s->vh_contrast = 0.89286f;
    s->vh_sat      = 0.83929f;
    s->vh_shade    = 0.875f;
    s->vh_sun      = 0.67857f;
    s->vh_glow     = 0.83036f;
    s->vh_ao       = 1.42857f;
    /* GROUND MATERIALS: first values, set so each theater keeps its mean brightness. */
    s->ground_mat_on    = 1;
    /* Half strength. At 1 the snow's cool sky turned the shade of every Red Alert snow
       map from its warm grey to lilac (the snow's own colour is pink-warm, and a blue
       sky over it gives lilac rather than cold blue), and the wrap lifted the shaded
       grooves enough to take about two fifths off the relief between lit snow and a
       groove. Half keeps a cooler shade and a softer terminator without moving the
       theater's main surface that far. */
    s->ground_snow      = 0.5f;
    s->ground_sparkle   = 1.0f;
    s->ground_wet       = 1.0f;
    s->ground_wet_width = 1.0f;
    s->ground_sand      = 1.0f;
    s->ground_grass     = 1.0f;

    /* The shared Enhanced visual defaults; user display and mode rows stay local. */
    #include "enhanced_defaults_20261022.inc"
    #include "enhanced_defaults_20261025.inc"
    #include "enhanced_defaults_20261026.inc"
    #include "enhanced_defaults_20261027.inc"
    #include "enhanced_defaults_20261027_v02.inc"
    #include "enhanced_defaults_20261027_v03.inc"
    #include "enhanced_defaults_20261027_v04.inc"

    /* Requested Enhanced defaults, including when importing an older tuning save. */
    s->tree3d = s->tib3d = s->fol_on = s->rock_on = s->mottle_on = 1;

    /* Red Alert feature toggles over the shared Enhanced picture. */
    if (g_fxRedAlert) fx_red_alert_layer(s);


    /* LAST, because it copies the live fields set above into the modes' own entries. */
    fx_mode_defaults(s);
    fx_lighting_defaults(s);
}

/* IS ANY STRUCTURES DIAL OFF NEUTRAL? Only then does the light pass take its structures
   path, and only then are the cartridge structures drawn into the normal target, so at
   the neutral settings the frame is the one drawn before the group existed, byte for
   byte, rather than a recomputation that is equal only to within rounding. A dial within
   a ten-thousandth of 1 counts as neutral, which is finer than the panel shows. */
FX_STATE_MAYBE_UNUSED int fx_struct_active(const FxState* s)
{
    const float v[8] = { s->st_gamma, s->st_bright, s->st_contrast, s->st_sat,
                         s->st_shade, s->st_sun, s->st_glow, s->st_ao };
    int i;
    if (s->object_shadow_fill > 1e-4f || s->st_second_sun_on) return 1;
    for (i = 0; i < 8; i++)
        if (fabsf(v[i] - 1.0f) > 1e-4f) return 1;
    return 0;
}

/* The vehicle path, including its fallback class redraw, costs nothing at neutral. */
FX_STATE_MAYBE_UNUSED int fx_vehicle_active(const FxState* s)
{
    if (s->vh_second_sun_on) return 1;
    const float v[8] = { s->vh_gamma, s->vh_bright, s->vh_contrast, s->vh_sat,
                         s->vh_shade, s->vh_sun, s->vh_glow, s->vh_ao };
    for (int i = 0; i < 8; i++)
        if (fabsf(v[i] - 1.0f) > 1e-4f) return 1;
    return 0;
}

/* One semantic policy shared by the F5 layout and theater persistence. Geometry,
   animation, weather density and input preferences never enter a lighting profile. */
int fx_lighting_param(const FxParam* p, const FxParam* group)
{
    if (!group || p->kind == FXP_GROUP || p->kind == FXP_END) return 0;
    const char* g = group->label; const char* k = p->key;
    /* THE MODERN LIGHTING'S MASTER SWITCHES are one choice for every theater, as
       linear_on, ao_mode, ground_mat_on and aa_mode already are by their groups: a
       feature switched off in the panel stays off on the next map, and a script's
       `gfx smoke_lit 0` is not undone by a theater's bank. Their tuning dials stay per
       theater with the rest of their groups. */
    {
        const char* masters[] = {"shafts_on","bounce_on","pbr_on","light_spec","smoke_lit",0};
        for (int i = 0; masters[i]; i++) if (!strcmp(k, masters[i])) return 0;
    }
    if (strstr(g,"SUN AND SHADOWS")) return strncmp(k,"veh_slope",9) != 0;
    /* The occlusion METHOD is one choice for all theaters (see ao_mode); its dials are
       per theater like the rest of the group. */
    if (strstr(g,"AMBIENT OCCLUSION")) return strcmp(k,"ao_mode") != 0;
    if (strstr(g,"CLOUD SHADOWS") || strstr(g,"BLOOM") ||
        strstr(g,"DYNAMIC LIGHT") || strstr(g,"COLOUR GRADE") || strstr(g,"LIGHT SHAFTS")) return 1;
    if (strstr(g,"VEHICLE LIGHTS") || strstr(g,"VEHICLE SPECULAR")) return 1;
    if (strstr(g,"VEHICLE MATERIALS")) return 1;   /* pbr_glsl.h */
    if (strstr(g,"GROUND BOUNCE")) return 1;   /* bounce_mod.h, per theater */
    const char* exact[] = {"clear_saturation","terrain_shadow_strength","terrain_brightness","terrain_contrast",
        "etree_gain","etree_shadow_fill","fol_gain","fol_grass_gain","fol_shadows","fol_grass_shadows",
        "rock_gain","rock_shadows","water_bump","water_spec","water_reflection_yaw","water_refract",
        "water_natural","water_dark","water_shallow","water_deep","fog_light","sand_light",
        "tib3d_glow","tib_hue","tib_sat","grass_tint","grass_r","grass_g","grass_b","grass_ao",
        "grass_tip","grass_gain","grass_colour_sd","uvfx_sun","uvfx_gamesun","uvfx_scatter",
        "linear_exposure",0};
    for (int i=0;exact[i];i++) if (!strcmp(k,exact[i])) return 1;
    return strstr(g,"TERRAIN") && !strstr(g,"TIBERIUM") && strcmp(k,"terrain_relief") && strcmp(k,"terrain_relief_height") ||
        !strncmp(k,"efx_",4) && strcmp(k,"efx_enh") || !strncmp(k,"inf_",4) && strcmp(k,"inf_scale") && strcmp(k,"inf_scale_exp") ||
        !strncmp(k,"st_",3) || !strncmp(k,"vh_",3) || !strncmp(k,"ns_",3) ||
        !strncmp(k,"m3inf_",6) && (strstr(k,"sun") || strstr(k,"fill") || strstr(k,"paint") || strstr(k,"shadow")) ||
        !strncmp(k,"m3_",3) && strcmp(k,"m3_on");
}

void fx_lighting_capture(FxState* s,int theater) {
    int slot=0;const FxParam* group=0;
    for(const FxParam* p=FX_PARAMS;p->kind!=FXP_END;p++) {
        if(p->kind==FXP_GROUP)group=p;
        else if(fx_lighting_param(p,group) && slot<FX_LIGHT_SLOTS) {
            if(!(s->lighting_ready && fx_mode_of(s)!=FX_MODE_ENHANCED && p->kind==FXP_BOOL))
                s->lighting[theater][slot]=fx_lighting_get(s,p);
            slot++;
        }
    }
}

/* The public Visuals dialog edits mode rows. Commit only its changed Enhanced
   lighting switches to the selected theater before that bank is reapplied. This
   also works while editing the Enhanced tab from Classic, without copying
   Classic's forced-off live switches over any saved theater. */
void fx_lighting_mode_edits(FxState* s,const float* previous) {
    if(!s->lighting_ready || s->lighting_active<0 || s->lighting_active>=FX_LIGHT_THEATERS)return;
    int slot=0;const FxParam* group=0;
    for(const FxParam* p=FX_PARAMS;p->kind!=FXP_END;p++) {
        if(p->kind==FXP_GROUP)group=p;
        else if(fx_lighting_param(p,group) && slot<FX_LIGHT_SLOTS) {
            if(p->kind==FXP_BOOL)for(int r=0;r<FXR_COUNT;r++)
                if(FX_MODE_ROWS[r].off==p->off && previous[r]!=s->mode_row[FX_MODE_ENHANCED][r])
                    s->lighting[s->lighting_active][slot]=s->mode_row[FX_MODE_ENHANCED][r];
            slot++;
        }
    }
}

void fx_lighting_save(FILE* f,const FxState* state) {
    FxState s=*state;fx_lighting_ensure(&s);
    if(s.lighting_active>=0)fx_lighting_capture(&s,s.lighting_active);
    fprintf(f,"\n# ---- LIGHTING BY THEATER\n");
    for(int t=0;t<FX_LIGHT_THEATERS;t++) {
        int slot=0;const FxParam* group=0;
        for(const FxParam* p=FX_PARAMS;p->kind!=FXP_END;p++) {
            if(p->kind==FXP_GROUP)group=p;
            else if(fx_lighting_param(p,group) && slot<FX_LIGHT_SLOTS)
                fprintf(f,"lighting.%s.%s %.7g\n",FX_LIGHT_KEY[t],p->key,s.lighting[t][slot++]);
        }
    }
}

void fx_lighting_load(FxState* s,const char* path) {
    /* Seed after legacy migrations, then read named overrides. Row order is immaterial. */
    s->lighting_ready=0;fx_lighting_ensure(s);
    FILE* f=fopen(path,"r");if(!f)return;
    char line[512],key[128];float v;
    while(fgets(line,sizeof line,f))if(sscanf(line,"%127s %f",key,&v)==2 && !strncmp(key,"lighting.",9)) {
        for(int t=0;t<FX_LIGHT_THEATERS;t++) {
            char prefix[40];snprintf(prefix,sizeof prefix,"lighting.%s.",FX_LIGHT_KEY[t]);
            if(strncmp(key,prefix,strlen(prefix)))continue;
            int slot=0;const FxParam* group=0;
            for(const FxParam* p=FX_PARAMS;p->kind!=FXP_END;p++) {
                if(p->kind==FXP_GROUP)group=p;
                else if(fx_lighting_param(p,group) && slot<FX_LIGHT_SLOTS) {
                    if(!strcmp(key+strlen(prefix),p->key))s->lighting[t][slot]=fx_quant(p,v);
                    slot++;
                }
            }
        }
    }
    fclose(f);
}

FX_STATE_MAYBE_UNUSED void (*fx_saved_hook)(const FxState* s, const char* path) = 0;
FX_STATE_MAYBE_UNUSED const char* (*fx_keyname_hook)(int code) = 0;
FX_STATE_MAYBE_UNUSED int (*fx_keycode_hook)(const char* name) = 0;

FX_STATE_MAYBE_UNUSED void fx_keybind_write(FILE* f, const FxState* s, const FxState* d)
{
    fprintf(f, "\n# ---- COMMAND KEYS (the Key Bindings page; fx_input.h lists them)\n");
    for (int k = 0; k < FXK_COUNT; k++) {
        char key[48], val[64];
        const char* name = fx_keyname_hook ? fx_keyname_hook(s->keybind[k]) : 0;
        snprintf(key, sizeof key, "key.%s", FX_KEYS[k].key);
        /* a name with '#' in it would be cut at the comment mark, so it goes as a number */
        if (name && *name && !strchr(name, '#')) {
            size_t i;
            snprintf(val, sizeof val, "%s", name);
            for (i = 0; val[i]; i++) if (val[i] == ' ') val[i] = '_';
        } else {
            snprintf(val, sizeof val, "code:%d", s->keybind[k]);
        }
        fprintf(f, "%-18s %s%s\n", key, val, s->keybind[k] != d->keybind[k] ? "    # moved" : "");
    }
}

/* One `key.<command> <name>` line, or 0 when the key is not one. A name nobody knows
   leaves the binding as it was and says so, the way an unknown key does. */
FX_STATE_MAYBE_UNUSED int fx_keybind_read(FxState* s, const char* key, const char* val)
{
    char name[64];
    size_t i;
    int k, code = 0;
    if (strncmp(key, "key.", 4) != 0) return 0;
    for (k = 0; k < FXK_COUNT; k++) if (!strcmp(key + 4, FX_KEYS[k].key)) break;
    if (k == FXK_COUNT) {
        fprintf(stderr, "FX|preset|unknown command key '%s' ignored\n", key);
        return 1;
    }
    if (!strncmp(val, "code:", 5)) code = atoi(val + 5);
    else {
        snprintf(name, sizeof name, "%s", val);
        for (i = 0; name[i]; i++) if (name[i] == '_') name[i] = ' ';
        code = fx_keycode_hook ? fx_keycode_hook(name) : 0;
    }
    if (code) s->keybind[k] = code;
    else fprintf(stderr, "FX|preset|%s names no key ('%s'), kept as it was\n", key, val);
    return 1;
}

/* ---- Save ------------------------------------------------------------------------
   THIS IS THE FILE THE PANEL WRITES OUT. Written so it can be read on its own: every line
   that has been moved off its default carries the default in a trailing comment, so
   the diff between "what was tuned" and "what shipped" is in the file itself and
   does not need the game to work it out. */
int fx_save(const FxState* s, const char* path)
{
    /* The defaults the marks are written against are worked out BEFORE the file is opened:
       fx_defaults takes a noticeable fraction of a second, and opening for writing empties
       the file, so the other way round left it empty for that long, where another process
       reading it would find no settings at all. */
    FxState d; fx_defaults(&d);
    if(s->lighting_active>=0 && s->lighting_active<FX_LIGHT_THEATERS) {
        const int enabled=d.enabled,classic=d.dos_classic;
        d.enabled=s->enabled;d.dos_classic=s->dos_classic;fx_lighting_select(&d,s->lighting_active);
        d.enabled=enabled;d.dos_classic=classic;
    }
    FILE* f = fopen(path, "w");
    if (!f) return 0;

    fprintf(f, "# OpenCNC3D Tier 2 post chain -- tuned values\n"
               "#\n"
               "# Written by the F5 panel. Load with:  opencnc3d --gfx <this file>\n"
               "# Send this file back and the numbers in it become the new defaults in\n"
               "# game/fx_state.h (fx_defaults). A trailing comment marks anything that\n"
               "# has been moved off the default it shipped with.\n"
               "#\n");
    /* Written by every build that has the Enhanced textures: its absence marks a file
       saved when Enhanced's default terrain was the 1995 art (see fx_load). */
    fprintf(f, "enh_textures       1\nenh_tree_toggle    1\nenh_world_detail   1\n");
    if (g_fxRedAlert) fprintf(f, "ra_enhanced_features 1\n");

    for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++) {
        if (p->kind == FXP_GROUP) { fprintf(f, "\n# ---- %s\n", p->label); continue; }
        if (p->kind == FXP_BOOL) {
            const int v = *(const int*)((const char*)s + p->off);
            const int dv = *(const int*)((const char*)&d + p->off);
            fprintf(f, "%-18s %d%s\n", p->key, v, v != dv ? "    # moved" : "");
        } else {
            const float v = *(const float*)((const char*)s + p->off);
            const float dv = *(const float*)((const char*)&d + p->off);
            if (fabsf(v - dv) > 1e-6f)
                fprintf(f, "%-18s %-10.5f  # was %.5f\n", p->key, v, dv);
            else
                fprintf(f, "%-18s %.5f\n", p->key, v);
        }
    }

    /* THE GRAPHICS MODES, each one's own settings, under its own name. The mode in use is
       brought up to date from the live fields first, so the three blocks always describe
       what choosing that mode would give. Written as numbers whatever the row's kind, and
       marked against the shipped mode settings the same way the rows above are. */
    {
        FxState t = *s;
        int m, r;
        fx_mode_stash_live(&t);
        fprintf(f, "\n# ---- GRAPHICS MODES (each mode's own Advanced settings)\n");
        for (m = 0; m < FX_MODE_COUNT; m++)
            for (r = 0; r < FXR_COUNT; r++) {
                char key[64];
                const float v = t.mode_row[m][r], dv = d.mode_row[m][r];
                snprintf(key, sizeof key, "mode.%s.%s", FX_MODE_NAME[m], FX_MODE_ROWS[r].key);
                if (fabsf(v - dv) > 1e-6f)
                    fprintf(f, "%-32s %-10.5f  # was %.5f\n", key, v, dv);
                else
                    fprintf(f, "%-32s %.5f\n", key, v);
            }
    }
    fx_keybind_write(f, s, &d);
    fprintf(f,"lighting.context %d\n",s->lighting_active);
    fx_lighting_save(f,s);
    fclose(f);
    if (fx_saved_hook) fx_saved_hook(s, path);
    return 1;
}

int fx_mode_rows_loaded = 0;

/* One `mode.<name>.<row>` key, or 0 when the key is not one. */
int fx_mode_load_key(FxState* s, const char* key, const char* val)
{
    int m, r;
    if (strncmp(key, "mode.", 5) != 0) return 0;
    for (m = 0; m < FX_MODE_COUNT; m++) {
        const size_t n = strlen(FX_MODE_NAME[m]);
        if (strncmp(key + 5, FX_MODE_NAME[m], n) != 0 || key[5 + n] != '.') continue;
        for (r = 0; r < FXR_COUNT; r++)
            if (!strcmp(key + 6 + n, FX_MODE_ROWS[r].key)) {
                float v = (float)atof(val);
                if (FX_MODE_ROWS[r].is_bool) v = (v >= 0.5f) ? 1.0f : 0.0f;
                s->mode_row[m][r] = v;
                fx_mode_rows_loaded++;
                return 1;
            }
    }
    return 0;
}

/* A PRESET WRITTEN BEFORE THE GRAPHICS MODES. Its rows are one set, and what they meant
   depends on the switch it was saved under:
     - saved under ENHANCED they are that mode's own, and nothing moves:
       the live fields are already its truth.
     - saved under the former CLASSIC they are not DOS Classic's. The old Classic arm switched the chain
       off and left every tick standing so that choosing Enhanced again gave it back, so
       those rows are the player's ENHANCED settings. They become Enhanced's entry, and
       the live rows take Classic's own, which is what the old build drew.
   Called by the host after a load that carried no `mode.` lines at all. */
FX_STATE_MAYBE_UNUSED void fx_mode_migrate(FxState* s)
{
    int r;
    if (fx_mode_of(s) != FX_MODE_N64) return;
    for (r = 0; r < FXR_COUNT; r++) {
        s->mode_row[FX_MODE_ENHANCED][r] = fx_mode_live(s, r);
        fx_mode_set_live(s, r, s->mode_row[FX_MODE_N64][r]);
    }
}

/* THE REMASTERED COLLECTION ART IS NO LONGER OFFERED. FX_TEX_REMASTER and FX_INF_REMASTER
   keep their numbers, so FX_TEX_ENH is still 3 in every saved file, but a row that holds
   one is read as its mode's shipped choice: a file saved while the choice was on the
   Advanced page loads as that mode's default, never as art no menu can select or a drop
   list showing a blank. `row` is FXR_COUNT long, a mode_row or the live fields copied out. */
FX_STATE_MAYBE_UNUSED void fx_art_withdraw(float* row, int mode)
{
    FxState d;
    const int tex = (int)(row[FXR_TEXSET] + 0.5f) == FX_TEX_REMASTER;
    const int inf = (int)(row[FXR_INFSET] + 0.5f) == FX_INF_REMASTER;
    if (!tex && !inf) return;
    if (mode < 0 || mode >= FX_MODE_COUNT) mode = FX_MODE_ENHANCED;
    fx_defaults(&d);
    if (tex) row[FXR_TEXSET] = d.mode_row[mode][FXR_TEXSET];
    if (inf) row[FXR_INFSET] = d.mode_row[mode][FXR_INFSET];
}

/* Saved presets and script probes can still name the retired water controls.
   Accept plain names and mode.<name>.<key> aliases, but never map them to a field. */
int fx_retired_water_key(const char* key)
{
    if (!strncmp(key, "mode.", 5)) {
        const char* dot = strchr(key + 5, '.');
        if (!dot || dot == key + 5) return 0;
        key = dot + 1;
    }
    return !strcmp(key, "water_reflect") || !strcmp(key, "water_fresnel") ||
           !strcmp(key, "water_reflect_scene");
}

/* ---- Load ------------------------------------------------------------------------
   Unknown keys are REPORTED, not skipped in silence. A preset written against an older
   build and quietly half-applied is the same trap as a test that passes because
   nothing objected. */
int fx_load(FxState* s, const char* path)
{
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    int applied = 0, unknown = 0;
    int lighting_context = -1;
    int saw_n64 = 0, saw_old_classic = 0, saw_dos_classic = 0, saw_enh = 0, saw_tree_toggle = 0;
    int vsync_untouched = 0, saw_einf_mode = 0, saw_swash_mode = 0, saw_ra_features = 0, saw_world_detail = 0;
    int saw_desert_shadow = 0, saw_sand_shadow = 0, saw_snow_shadow = 0, hidpi_untouched = 0;
    int legacy_swap = -1, saw_mouse_scheme = 0;
    fx_mode_rows_loaded = 0;
    while (fgets(line, sizeof line, f)) {
        char* h = strchr(line, '#'); if (h) *h = 0;
        char key[64], val[64];
        if (sscanf(line, "%63s %63s", key, val) != 2) continue;
        /* fx_save marks every value off its default with "# was"; a bare "vsync 1" is the
           old default written out unchanged, not a choice (see below) */
        if (!strcmp(key, "vsync") && !h && atof(val) == 1.0) vsync_untouched = 1;
        /* the same for full resolution: a bare "hidpi 1" is an old default (see below) */
        if (!strcmp(key, "hidpi")) hidpi_untouched = (!h && atoi(val)) ? 1 : 0;
        if (!strncmp(key, "mode.n64.", 9)) saw_n64 = 1;
        if (!strncmp(key, "mode.classic.", 13)) saw_old_classic = 1;
        if (!strcmp(key, "dos_classic")) saw_dos_classic = 1;
        if (!strcmp(key, "experimental_textures")) { s->experimental_textures = 0; continue; }
        if (!strcmp(key, "enh_textures")) { saw_enh = 1; applied++; continue; }
        if (!strcmp(key, "enh_tree_toggle")) { saw_tree_toggle = 1; applied++; continue; }
        if (!strcmp(key, "enh_world_detail")) { saw_world_detail = 1; applied++; continue; }
        if (!strcmp(key, "ra_enhanced_features")) { saw_ra_features = 1; applied++; continue; }
        /* Retired deliberately: accept older saved presets without restoring either
           a mirrored-world pass or the shader's sky reflection. New saves and the
           panel no longer offer these controls. */
        if (fx_retired_water_key(key)) {
            fprintf(stderr, "FX|preset|retired key '%s' ignored (water reflections removed)\n", key);
            continue;
        }
        if (!strcmp(key, "mode.enhanced.einf_on")) saw_einf_mode = 1;
        if (!strcmp(key, "mode.enhanced.water_swash")) saw_swash_mode = 1;
        if (!strcmp(key, "desert_shadow_strength")) saw_desert_shadow = 1;
        if (!strcmp(key, "sand_shadow_strength")) saw_sand_shadow = 1;
        if (!strcmp(key, "snow_shadow_strength")) saw_snow_shadow = 1;
        /* THE RETIRED YES/NO SWAP. It is the left-handed mouse scheme now; read after the
           whole file, so a file carrying both keys keeps the scheme it names. */
        if (!strcmp(key, "swap_buttons")) { legacy_swap = atoi(val) ? 1 : 0; continue; }
        if (!strcmp(key, "mouse_scheme")) saw_mouse_scheme = 1;
        /* Command keys are not dials: like the mode. and lighting. rows they stay out of
           the applied count, which is checked against the dial lines a save writes. */
        if (fx_keybind_read(s, key, val)) continue;
        if (!strcmp(key,"lighting.context")) { lighting_context=atoi(val); continue; }
        if (!strncmp(key,"lighting.",9)) continue;
        if (fx_mode_load_key(s, key, val)) continue;
        if (!strncmp(key, "mode.reengineered.", 18)) continue;
        const FxParam* hit = NULL;
        for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++)
            if (p->kind != FXP_GROUP && !strcmp(p->key, key)) { hit = p; break; }
        if (!hit) {
            fprintf(stderr, "FX|preset|unknown key '%s' ignored\n", key);
            unknown++;
            continue;
        }
        if (hit->kind == FXP_BOOL) *(int*)((char*)s + hit->off) = atoi(val) ? 1 : 0;
        else *(float*)((char*)s + hit->off) = fx_quant(hit, (float)atof(val));
        applied++;
    }
    fclose(f);
    /* A FILE FROM BEFORE THE MOUSE SCHEME said only whether the two buttons were swapped.
       Swapped is the left-handed scheme, so nobody's buttons change under them. */
    if (legacy_swap >= 0 && !saw_mouse_scheme) {
        s->mouse_scheme = legacy_swap ? (float)FX_MOUSE_LEFTHANDED : (float)FX_MOUSE_CLASSIC;
        fprintf(stderr, "FX|preset|swap_buttons %d read as the %s mouse scheme\n", legacy_swap,
                FX_MOUSE_NAME[legacy_swap ? FX_MOUSE_LEFTHANDED : FX_MOUSE_CLASSIC]);
    }
    /* Missing theater keys inherit the final legacy value, regardless of row order.
       Save writes all three, so subsequent tuning remains independent. */
    if (!saw_desert_shadow) s->desert_shadow_strength = s->terrain_shadow_strength;
    if (!saw_sand_shadow) s->sand_shadow_strength = s->terrain_shadow_strength;
    if (!saw_snow_shadow) s->snow_shadow_strength = s->terrain_shadow_strength;
    /* VERTICAL SYNC WAS ON BY DEFAULT and every save wrote it out, so a file that says
       "vsync 1" with no "# was" beside it holds the old default, not a choice: it takes
       the new default (off), once. A player who turned it off, or who later chooses on or
       adaptive against the new default, has the "# was" mark and keeps the choice. */
    if (vsync_untouched) {
        FxState defaults; fx_defaults(&defaults);
        s->vsync = defaults.vsync;
        fprintf(stderr, "FX|preset|%s carries the old vertical sync default: it takes the new one (off)\n", path);
    }
    /* FULL RETINA RESOLUTION WAS ON BY DEFAULT for a stretch of builds, and every save wrote
       it out, so a "hidpi 1" without fx_save's "# moved" beside it holds that old default,
       not a choice: it takes today's. A row turned on against today's default is written
       with the mark and keeps it. The renderer reads the row the same way before the window
       exists (hidpi_line_value in cnc_eyes.cpp), so the window and the live row agree. */
    if (hidpi_untouched) {
        s->hidpi = FX_HIDPI_DEFAULT;
        fprintf(stderr, "FX|preset|%s carries the old full resolution default: it takes the new one (%d)\n",
                path, (int)FX_HIDPI_DEFAULT);
    }
    /* Earlier files kept the production soldiers only as a global switch. Preserve
       that exact Enhanced choice when adding its own per-mode row. */
    if (!saw_einf_mode)
        s->mode_row[FX_MODE_ENHANCED][FXR_EINF] = s->einf_on ? 1.0f : 0.0f;
    /* An older preset has neither swash key and inherits the new on default.
       A plain explicit key is also a choice; retain it when no mode row exists. */
    if (!saw_swash_mode)
        s->mode_row[FX_MODE_ENHANCED][FXR_WATER_SWASH] = s->water_swash ? 1.0f : 0.0f;
    /* Old tree3d=0 disabled an unrelated imported pack, not the Enhanced models.
       Migrate once; subsequent saved choices apply to the actual Enhanced trees. */
    if (!saw_tree_toggle) {
        s->tree3d = 1;
        s->mode_row[FX_MODE_ENHANCED][FXR_TREES] = 1.0f;
    }
    s->ss_scale = 1.0f;
    for (int m = 0; m < FX_MODE_COUNT; m++) s->mode_row[m][FXR_SS] = 1.0f;
    /* High dynamic range is retired: a file saved while it shipped on reads, and comes
       back off. */
    s->hdr_on = 0;
    s->ecur_on = 1;
    s->efx_enh = 1;
    /* Presets from the retired fourth look may still carry its hidden switch. */
    s->experimental_textures = 0;
    if (s->dos_classic) s->enabled = 0;
    if (saw_old_classic && !saw_n64 && !saw_dos_classic) {
        memcpy(s->mode_row[FX_MODE_N64], s->mode_row[FX_MODE_CLASSIC], sizeof s->mode_row[FX_MODE_N64]);
        FxState defaults; fx_defaults(&defaults);
        memcpy(s->mode_row[FX_MODE_CLASSIC], defaults.mode_row[FX_MODE_CLASSIC], sizeof s->mode_row[FX_MODE_CLASSIC]);
    }
    /* A FILE FROM BEFORE THE ENHANCED TEXTURES. Such a file saved every row, so its
       Enhanced terrain reads "the 1995 art" whether a player chose that or it was simply
       the default then, and read as it stands it would keep the new textures off screen
       for everyone who ever saved. It was the default: Enhanced's DOS becomes Enhanced's
       new textures, once. The next save writes enh_textures, so a player who then picks
       the 1995 art keeps it. */
    if (!saw_enh) {
        if ((int)(s->mode_row[FX_MODE_ENHANCED][FXR_TEXSET] + 0.5f) == FX_TEX_DOS)
            s->mode_row[FX_MODE_ENHANCED][FXR_TEXSET] = (float)FX_TEX_ENH;
        if (fx_mode_of(s) == FX_MODE_ENHANCED && (int)(s->texset + 0.5f) == FX_TEX_DOS)
            s->texset = (float)FX_TEX_ENH;
        fprintf(stderr, "FX|preset|%s predates the Enhanced textures: Enhanced's 1995 terrain "
                        "default becomes them\n", path);
    }
    /* AND THE WITHDRAWN REMASTERED ART becomes each mode's default, in every mode's row
       and in the live fields, which are the mode in use's. */
    {
        int m, r;
        float live[FXR_COUNT];
        for (m = 0; m < FX_MODE_COUNT; m++)
            fx_art_withdraw(s->mode_row[m], m);
        for (r = 0; r < FXR_COUNT; r++) live[r] = fx_mode_live(s, r);
        fx_art_withdraw(live, fx_mode_of(s));
        fx_mode_set_live(s, FXR_TEXSET, live[FXR_TEXSET]);
        fx_mode_set_live(s, FXR_INFSET, live[FXR_INFSET]);
    }
    /* Before RA's Enhanced controls were connected, saves carried disabled features
       and grass's old off default. Adopt the new defaults once, including the inactive
       Enhanced profile. A subsequent save writes the marker and preserves opt-outs. */
    if (g_fxRedAlert && !saw_ra_features) {
        const int rows[] = { FXR_NEWHUD, FXR_TREES, FXR_GRASS };
        for (int i = 0; i < 3; i++) {
            s->mode_row[FX_MODE_ENHANCED][rows[i]] = 1.0f;
            if (fx_mode_of(s) == FX_MODE_ENHANCED) fx_mode_set_live(s, rows[i], 1.0f);
        }
        fprintf(stderr, "FX|preset|RA Enhanced HUD, trees and grass defaults adopted once\n");
    }
    /* Older RA UI greyed these rows and reported visible ore as unchecked.
       Adopt the requested defaults once. New saves preserve deliberate opt-outs. */
    if (!saw_world_detail) {
        const int rows[] = { FXR_TREES, FXR_TIB3D, FXR_FOLIAGE, FXR_ROCKS, FXR_PATCHES };
        for (int i = 0; i < 5; i++) {
            s->mode_row[FX_MODE_ENHANCED][rows[i]] = 1.0f;
            if (fx_mode_of(s) == FX_MODE_ENHANCED) fx_mode_set_live(s, rows[i], 1.0f);
        }
        fprintf(stderr, "FX|preset|Enhanced trees, resources, bushes, rocks and patches defaults adopted once\n");
    }
    fx_lighting_load(s,path);
    if(lighting_context>=0 && lighting_context<FX_LIGHT_THEATERS)fx_lighting_select(s,lighting_context);
    fprintf(stderr, "FX|preset|%s: %d applied, %d unknown\n", path, applied, unknown);
    return 1;
}
