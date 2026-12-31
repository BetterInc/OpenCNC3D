/*
 * cursors.h -- the 1995 MS-DOS Command & Conquer mouse cursor, as a lift-and-drop
 * module for the OpenCNC3D renderer.
 *
 * WHAT IT IS. MOUSE.SHP holds the 178 cursor frames the DOS game ever shows; the
 * table that says which frames mean what (start frame, animation length, animation
 * rate, hotspot) is MouseClass::MouseControl, mouse.cpp:304, transcribed below
 * NUMBER FOR NUMBER with its source cited. The frames travel in dossidebar.pack as
 * the shape "MOUSE" (raw 8-bit palette indices, index 0 transparent, exactly like
 * every other shape in the pack; see bake_dossidebar.py).
 *
 * HOW IT DRAWS. One 32x32 RGBA texture is allocated once. Whenever the frame to
 * show changes (cursor changed, or its animation stepped), the new 30x24 frame is
 * converted CPU-side through the pack's own pal8 and glTexSubImage2D'd into that
 * texture; then one textured quad is drawn at the mouse position, hotspot applied,
 * magnified by the same whole-number scale as the DOS sidebar so the cursor's
 * pixels are the same size as every other 1995 pixel on screen. GL 1.1 only:
 * no shaders, no extensions, GL_NEAREST, GL_ALPHA_TEST for the cutout. A frame
 * is 2,880 bytes; even at the fastest animation rate (sell/repair, 30 fps) the
 * upload traffic is under 90 KB/s, nothing for AGP or for Glide's texture memory
 * (the Voodoo2 port keeps the same single 32x32 texture and refills it).
 *
 * ANIMATION TIMING. mouse.cpp AI(): when FrameRate is non-zero, Frame advances
 * (mod FrameCount) every time a countdown timer set to FrameRate expires. The
 * timer counts the 60 Hz system tick, so one FrameRate unit is 1/60 s: rate 4 is
 * 15 fps (attack, select, deploy), rate 2 is 30 fps (sell, repair, radar).
 *
 * WHAT PICKS THE CURSOR. Not this file. The host asks the SAME probe the order
 * path uses (OpenCNC3D_Probe_Object_At -> Best_Object_Action) and maps the ActionType
 * through cur_mouse_for_action(), which is DisplayClass::Mouse_Left_Up's
 * unshrouded switch (display.cpp:3676-3750) transcribed case for case. This
 * renderer draws no shroud, so the shadow branch does not apply.
 *
 * This header is written to be included from cnc_eyes.cpp after cnc_sidebar.h
 * (it needs dosbar.h's DB_Pack/DB_Shape and an OpenGL 1.1 header, nothing else).
 */

#ifndef CNC_CURSORS_H
#define CNC_CURSORS_H

/* ---- MouseType, defines.h:1778 ---------------------------------------------------- */
enum {
    MOUSE_NORMAL = 0,
    MOUSE_N, MOUSE_NE, MOUSE_E, MOUSE_SE, MOUSE_S, MOUSE_SW, MOUSE_W, MOUSE_NW,
    MOUSE_NO_N, MOUSE_NO_NE, MOUSE_NO_E, MOUSE_NO_SE, MOUSE_NO_S, MOUSE_NO_SW,
    MOUSE_NO_W, MOUSE_NO_NW,
    MOUSE_NO_MOVE, MOUSE_CAN_MOVE, MOUSE_ENTER, MOUSE_DEPLOY, MOUSE_CAN_SELECT,
    MOUSE_CAN_ATTACK, MOUSE_SELL_BACK, MOUSE_SELL_UNIT, MOUSE_REPAIR,
    MOUSE_NO_REPAIR, MOUSE_NO_SELL_BACK, MOUSE_RADAR_CURSOR, MOUSE_ION_CANNON,
    MOUSE_NUCLEAR_BOMB, MOUSE_AIR_STRIKE, MOUSE_DEMOLITIONS, MOUSE_AREA_GUARD,
    /* RED ALERT'S OWN STATES, after Tiberian Dawn's so none of those moves (Red Alert's
       defines.h:2578 orders them differently and has no ion cannon; this is the host's
       enum, and RA_CUR_CONTROL below maps each to Red Alert's own frames). Tiberian Dawn
       never sets them. */
    MOUSE_HEAL, MOUSE_DAMAGE, MOUSE_GREPAIR, MOUSE_STAY_ATTACK, MOUSE_NO_DEPLOY,
    MOUSE_NO_ENTER, MOUSE_NO_GREPAIR, MOUSE_CHRONO_SELECT, MOUSE_CHRONO_DEST,
    MOUSE_TYPE_COUNT
};

/* ---- ActionType, defines.h:546 (only the values, for the mapping below) ----------- */
enum {
    CUR_ACTION_NONE = 0, CUR_ACTION_MOVE, CUR_ACTION_NOMOVE, CUR_ACTION_ENTER,
    CUR_ACTION_SELF, CUR_ACTION_ATTACK, CUR_ACTION_HARVEST, CUR_ACTION_SELECT,
    CUR_ACTION_TOGGLE_SELECT, CUR_ACTION_CAPTURE, CUR_ACTION_REPAIR,
    CUR_ACTION_SELL, CUR_ACTION_SELL_UNIT, CUR_ACTION_NO_SELL,
    CUR_ACTION_NO_REPAIR, CUR_ACTION_SABOTAGE, CUR_ACTION_ION,
    CUR_ACTION_NUKE_BOMB, CUR_ACTION_AIR_STRIKE, CUR_ACTION_GUARD_AREA,
    CUR_ACTION_TOGGLE_PRIMARY, CUR_ACTION_NO_DEPLOY
};

/* ---- Red Alert's ActionType, redalert/defines.h:1019. The same as Tiberian Dawn's up to
   SABOTAGE (15), then its own: the probe answers in these when the Red Alert brain is
   loaded, and Tiberian Dawn's numbers past 15 would read them as other actions. ------ */
enum {
    RA_ACTION_SABOTAGE = 15, RA_ACTION_PARA_BOMB, RA_ACTION_PARA_INFANTRY,
    RA_ACTION_PARA_SABOTEUR, RA_ACTION_NUKE_BOMB, RA_ACTION_AIR_STRIKE,
    RA_ACTION_CHRONOSPHERE, RA_ACTION_CHRONO2, RA_ACTION_IRON_CURTAIN,
    RA_ACTION_SPY_MISSION, RA_ACTION_GUARD_AREA, RA_ACTION_HEAL, RA_ACTION_DAMAGE,
    RA_ACTION_GREPAIR, RA_ACTION_NO_DEPLOY, RA_ACTION_NO_ENTER, RA_ACTION_NO_GREPAIR,
    RA_ACTION_TOGGLE_PRIMARY
};

/* ---- MouseClass::MouseControl, mouse.cpp:304, transcribed number for number ------- *
 * {StartFrame, FrameCount, FrameRate, SmallFrame, HotspotX, HotspotY}.
 * SmallFrame is the radar-mode miniature; this renderer never enters that mode but
 * the column is kept so the table stays diffable against the engine's. */
typedef struct {
    int start, count, rate, small_, hx, hy;
    const char* name;
} CurControl;

extern const CurControl CUR_CONTROL[MOUSE_TYPE_COUNT];

extern const CurControl RA_CUR_CONTROL[MOUSE_TYPE_COUNT];

extern DB_Pack* g_raCurPack;
extern bool g_curRa;
static const CurControl* cur_control(int type)
{
    return &(g_curRa ? RA_CUR_CONTROL : CUR_CONTROL)[type];
}

int cur_mouse_for_action(int action);

int cur_mouse_for_action_ra(int action);

int cur_mouse_for_special_ra(int spc);

/* ---- state ------------------------------------------------------------------------ */

#define CUR_TEX_POT 32   /* one 30x24 frame lives in a 32x32 POT texture */

extern const DB_Shape*      g_curShape;   /* "MOUSE" in dossidebar.pack */
extern const unsigned char* g_curPal8;    /* the pack's widened palette */
extern GLuint g_curTex;
extern int    g_curType;  /* which cursor (MouseType)            */
extern int    g_curFrame;            /* animation frame within that cursor  */
extern int    g_curUploaded;        /* absolute MOUSE frame in the texture */
extern double g_curStepMs;         /* when the animation last stepped     */

/* THE OVERRIDE LATCH: mouse.cpp:137 Override_Mouse_Shape and mouse.cpp:90
   Revert_Mouse_Shape, which is how 1995 pins the plain arrow over a modal dialog
   (conquer.cpp:216-220 brackets Options.Process() with the pair). It has to live HERE and
   not as an `if` at the caller, because the map's cursor logic is reached from the frame
   loop AND from the script verbs (cursor, cursorcell, cursorobj), so a guard on the frame
   loop alone fixes the game and leaves the gate reading the wrong thing.
   ONE OWNER ONLY -- the pause dialog. It deliberately does not nest: if the F5 panel or
   the verdict screen ever wants an override too, give it its own mechanism rather than
   turning this into a stack, or a missed unlock leaves the arrow stuck for the rest of
   the mission. */
extern bool   g_curLocked;
extern int    g_curPrevType;  /* what to revert to */

/* One DOS system-timer tick, mouse.cpp's animation unit. */
#define CUR_TICK_MS (1000.0 / 60.0)

bool cur_init(const DB_Pack* pack, char* err, int errlen, int ra_theater = 0);

void cur_free(void);

static const char* cur_name(int t)
{
    return (t >= 0 && t < MOUSE_TYPE_COUNT) ? cur_control(t)->name : "?";
}

static int cur_type(void) { return g_curType; }
static int cur_anim_frame(void) { return g_curFrame; }

void cur_set_now(int mousetype);

static void cur_set(int mousetype)
{
    if (g_curLocked) return;             /* an override is up; the map does not get a say */
    cur_set_now(mousetype);
}

/* Override_Mouse_Shape(shape, false): show this shape and hold it until reverted. */
static void cur_lock(int mousetype)
{
    if (!g_curLocked) {
        g_curPrevType = g_curType;
        g_curLocked = true;
    }
    cur_set_now(mousetype);
}

/* Revert_Mouse_Shape: back to whatever was showing when the override went up. The next
   update_cursor would re-pick it anyway in the live loop, but restoring it here is what
   1995 does and it is also what lets a script assert the pointer immediately after the
   dialog closes, without a frame having been drawn. */
static void cur_unlock(void)
{
    if (!g_curLocked) return;
    g_curLocked = false;
    cur_set_now(g_curPrevType);
}

void cur_animate(double now_ms);

void cur_draw(float col, float row, float scale, double now_ms);

#endif /* CNC_CURSORS_H */
