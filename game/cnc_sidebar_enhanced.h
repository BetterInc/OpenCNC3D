/* Approved Lab pixels, composited over the actual tactical view. */
extern unsigned char g_ehBar[EH_WIDTH*EH_MAX_H*4];
extern unsigned char g_ehHeader[EH_MAIN_W*H6_TAB_H*4];
struct EH_Progress {float from,to,at;};
extern std::map<std::string,EH_Progress> g_ehProgress;
float eh_smooth_progress(const SbEntry& e,float time);
void eh_cameo(unsigned char *dst,const char *name,const SbEntry *entry);
/* ---- THE PRODUCTION QUEUE STRIP ----------------------------------------------------
   A column of small cards down the left edge of the panel, beside the power meter: one
   per thing being built or queued, its cameo at half size, the build clock over it, the
   percentage in the middle and, when more than one of it is in hand, how many in the
   corner. Ten Minigunners (one building, nine queued) are one card reading 10.

   ORDER. By category in the order of the category buttons (structures, infantry,
   vehicles, aircraft and, in Red Alert, ships), so a card never jumps between columns of
   meaning. Within a category the item the factory is working on comes first, then the
   waiting items in the order the queue pump will start them, which is the order the
   player clicked, one card per unbroken run of one unit type.

   WHERE THE NUMBERS COME FROM. The engine builds one item per category at a time and has
   no queue (see BUILD QUEUEING above), so "in hand" is the engine's constructing or held
   entry plus the renderer's own queue count for the same buildable. A start the pump has
   sent and the factory has already taken, but which the pump has not yet counted down,
   is subtracted once so the figure never reads one high for a frame.

   MOTION, on a clock of its own. A card slides out leftwards from under the panel when
   its item enters production, slides back under the panel when it finishes or is
   cancelled, and the cards below a departed one then rise to close the gap. Every move is
   a smoothstep ease over a fixed duration in SECONDS of presentation time, so the motion
   is the same at any game speed. In play that time is the real time between drawn
   frames; in an automated run it is a fixed step per drawn frame plus the engine time
   that passed since the last one, which keeps every scripted picture reproducible.
   Positions snap to whole native units, as the drawer does.

   The strip is drawn BEFORE the panel, so a card entering or leaving is covered by the
   panel's edge rather than drawn over it. It takes no input: a click on a card reaches
   the battlefield underneath, as it did before the strip existed. */
#define EHQ_X 21                 /* settled left edge, bar units: two units clear of the panel */
#define EHQ_HIDE 40              /* travel to the right that puts a card wholly under the panel */
#define EHQ_TOP 275              /* first card level with the top of the meter and the grid */
#define EHQ_PITCH 32             /* card height plus a two-unit gap */
#define EHQ_STRIP_W 104          /* bar columns the strip texture covers */
#define EHQ_OUT_S .32f           /* sliding out */
#define EHQ_IN_S .28f            /* sliding back under */
#define EHQ_MOVE_S .30f          /* rising to close a gap */
struct EHQ_Item { std::pair<int,int> key; char name[16]; float progress; int count, state; };
struct EHQ_Card {
    std::pair<int,int> key; char name[16]; float progress; int count, state;
    float progFrom, progAt;               /* the figure glides to each new engine reading */
    bool leaving;
    float outFrom, outTo, outAt, outDur;  /* 0 under the panel .. 1 in its place */
    float slotFrom, slotTo, slotAt;       /* slot index, eased */
    int index;                            /* where it was last laid out */
};
extern std::vector<EHQ_Card> g_ehqCards;
extern float g_ehqNow;               /* presentation seconds, see above */
extern float g_ehqStep;             /* >= 0: automated, seconds per drawn frame */
extern float g_ehqLastEffect;
extern Uint64 g_ehqLastCounter;
extern bool g_ehqLog;            /* hudqlog: one HUDQ line per drawn frame */
extern std::string g_ehqLine;            /* the last frame's line, for hudqdump */
extern unsigned char g_ehqStrip[EHQ_STRIP_W*EH_MAX_H*4];
extern unsigned char g_ehqCard[EHQ_W*EHQ_H*4];
extern unsigned char g_ehqCameo[64*48*4];
extern GLuint g_ehqTex;

static float ehq_ease(float from,float to,float at,float dur)
{
    float u=dur>0?(g_ehqNow-at)/dur:1;if(u<0)u=0;if(u>1)u=1;
    return from+(to-from)*u*u*(3-2*u);
}
static float ehq_out(const EHQ_Card& c){return ehq_ease(c.outFrom,c.outTo,c.outAt,c.outDur);}
#define EHQ_PROGRESS_S (1.0f/15)  /* one engine tick */
static float ehq_progress(const EHQ_Card& c)
{
    float u=(g_ehqNow-c.progAt)/EHQ_PROGRESS_S;if(u<0)u=0;if(u>1)u=1;
    return c.progFrom+(c.progress-c.progFrom)*u;
}
static float ehq_slot(const EHQ_Card& c){return ehq_ease(c.slotFrom,c.slotTo,c.slotAt,EHQ_MOVE_S);}

void ehq_clock_step(void);

/* Things a factory builds. A superweapon's recharge also reads as "constructing" in the
   sidebar export, but nothing is being built, so it has no card. */
static bool ehq_built(const SbEntry& e)
{
    return e.type==BUILDING_TYPE||e.type==INFANTRY_TYPE||e.type==UNIT_TYPE||e.type==AIRCRAFT_TYPE||(g_sbRa&&e.type==VESSEL_TYPE);
}

/* What should be on the strip this frame, in order: per category, the item in the
   factory, then the waiting items in the order they will be built, one card per unbroken
   run of one unit type. Minigunner, Minigunner, Grenadier, Minigunner reads Minigunner 2,
   Grenadier 1, Minigunner 1. A card is keyed on its run (ehq_card_key), not on the unit
   type, so the Minigunner card counts down in place as its run comes out of the barracks
   and the second Minigunner card is a card of its own. */
static std::pair<int,int> ehq_card_key(std::pair<int,int> key,int run)
{
    return std::make_pair(key.first|(run<<8),key.second);
}
void ehq_wanted(std::vector<EHQ_Item>& out);

/* How many cards fit between the top of the meter and the foot of the panel. */
static int ehq_capacity(int fbh)
{
    int bottom=hud_enhanced_height(g_h6Rows)-30;
    const int screen=(int)(fbh/g_h6Scale)-4;
    if(screen<bottom)bottom=screen;
    int n=(bottom-EHQ_TOP+(EHQ_PITCH-EHQ_H))/EHQ_PITCH;
    return n<1?1:n;
}

void ehq_update(int fbh);

/* ---- COMPOSED ONLY ON CHANGE (hud_compose.h) ----------------------------------------
   The bar, the queue strip and the four header plates each keep the key their texture was
   last composed from. The radar is compared as pixels, beside the bar's key. */
extern HudSurface g_ehBarSurf,g_ehqSurf,g_ehHeadSurf[4];
extern HudKey g_ehKey,g_ehqKey,g_ehHeadKey;
extern unsigned char g_ehVerify[EH_WIDTH*EH_MAX_H*4];
extern unsigned char g_ehRadarShown[EH_RADAR_W*EH_RADAR_H*4];

void eh_cameo_key(HudKey& key,const char *name,const SbEntry *entry);

void ehq_compose(int h);

void ehq_draw(float barX,float barY,float sc,int fbh);

void eh_bar_compose(EH_State& state);
void eh_bar_covers(int fbw,int fbh);

void eh_draw_panel(const H6_State& original,int fbw,int fbh);
