/* ======================================================================================
 *  enhanced_mod.h -- Enhanced scripting: conditions Tiberian Dawn cannot express.
 *
 *  WHY THIS EXISTS
 *
 *  A Tiberian Dawn trigger is one event paired with one action. There is no AND, no OR,
 *  no NOT, no counter and no variable (trigger.h:41-108). Every compound condition in
 *  the shipped campaign is faked -- with the Cancel-trigger latch, or with a chain of
 *  timers that only works if nothing runs late. The mission designer's real intent
 *  ("once the Hand of Nod is up AND five minutes have passed AND the convoy has not
 *  already been ambushed") is not in the file anywhere; only its approximation is.
 *
 *  Rather than pretend, or offer an AND node that quietly compiles to a latch, OpenCNC3D
 *  adds a second tier. A map may use it, and a map that does is TAGGED, because the
 *  1995 engine cannot run it and would run the rest of the mission while silently
 *  dropping these rules -- which is worse than refusing.
 *
 *  HOW IT WORKS, and why it is small
 *
 *  The engine keeps its actions. An Enhanced rule compiles to two halves:
 *
 *    - a CARRIER: an ordinary [Triggers] line whose event is None, carrying the action,
 *      the house, the team and the persistence. Nothing in the engine springs an
 *      EVENT_NONE trigger, so it is inert on its own.
 *    - a RULE in [EnhancedScript]: the rich condition, naming its carrier.
 *
 *  This host evaluates the condition each tick and, when it is satisfied, calls
 *  OpenCNC3D_Spring_Trigger. The engine then runs its OWN action body -- Create Team with
 *  its ScenarioInit bracket, Reinforce with Do_Reinforcements' edge resolution, Allow
 *  Win with its Blockage accounting, and every quirk intact. Not one of the eighteen
 *  actions is reimplemented here, which is the whole point: an Enhanced mission's
 *  effects are bit-for-bit the effects a native mission gets.
 *
 *  WHAT A NATIVE ENGINE SEES
 *
 *  A carrier with event None. It loads, it occupies a trigger slot, and it never fires.
 *  So an Enhanced map opened in the 1995 game is a mission with holes, not a crash --
 *  and that is exactly why the tag in [Basic] matters and why this host says so at load
 *  when it cannot run them.
 *
 *  THE FILE
 *
 *      [Basic]
 *      Enhanced=1                        ; this map needs an Enhanced-capable engine
 *
 *      [EnhancedScript]
 *      ambush=fire:amb1|when:ALL|if:TIME 300|if:TYPE BadGuy HAND 1|if:!COUNTER done 1
 *             |do:ADD done 1|repeat:0
 *
 *      [EnhancedZones]
 *      1234=ambush                       ; cell -> rule, as [CellTriggers] does
 *
 *  Pipe-separated key:value pairs, keys repeatable, order irrelevant. A reader that
 *  does not know a key ignores it, so the format can grow without a version number.
 * ==================================================================================== */

#ifndef ENHANCED_MOD_H
#define ENHANCED_MOD_H

#include <stdarg.h>

/* ---- the clause vocabulary -------------------------------------------------------- */

enum EnhClauseKind {
    ENH_TIME = 0,     /* mission elapsed >= arg, in tenths of a minute        */
    ENH_CREDITS,      /* house credits >= arg                                 */
    ENH_UNITS,        /* house owns >= arg units                              */
    ENH_BUILDINGS,    /* house owns >= arg buildings                          */
    ENH_TYPE,         /* house owns >= arg of one type                        */
    ENH_ZONE,         /* >= arg of house's things stand in this rule's zone   */
    ENH_COUNTER,      /* counter >= arg                                       */
    ENH_FIRED,        /* a native trigger is gone, i.e. it fired and was volatile */
    ENH_CLAUSE_N
};

extern const char* const ENH_CLAUSE[ENH_CLAUSE_N];

/* Which of the three argument slots each clause uses: house, name, number. Kept as a
   table because the parser, the writer, the editor and the validator all need the same
   answer and three copies of it would drift. */
struct EnhClauseShape { unsigned char house, name, num; const char* human; };
extern const EnhClauseShape ENH_SHAPE[ENH_CLAUSE_N];

enum EnhEffectKind { ENH_SET = 0, ENH_ADD, ENH_EFFECT_N };
static const char* const ENH_EFFECT[ENH_EFFECT_N] = { "SET", "ADD" };

#define ENH_CLAUSE_MAX  8
#define ENH_EFFECT_MAX  4
#define ENH_LINE_MAX  240      /* Read_Line truncates at 255; stay clear of the edge */

struct EnhClause {
    unsigned char kind;
    unsigned char negate;
    char house[16];
    char name[16];
    int  num;
};

struct EnhEffect {
    unsigned char kind;
    char name[16];
    int  num;
};

struct EnhRule {
    char name[16];
    char carrier[8];        /* the [Triggers] line whose action this runs; may be empty */
    unsigned char all;      /* 1 = every clause must hold, 0 = any one of them          */
    unsigned char repeat;   /* 0 = fire once, 1 = every time it becomes true            */
    int nclause;  EnhClause clause[ENH_CLAUSE_MAX];
    int neffect;  EnhEffect effect[ENH_EFFECT_MAX];

    /* runtime, not written to the file */
    unsigned char was;      /* was the condition true last tick (edge detection)        */
    unsigned char spent;    /* a once-only rule that has fired                          */
    int firedAt;            /* tick it last fired, -1 for never; the trace reads this   */
};

extern std::vector<EnhRule> g_enh;
/* Editor selection. Lives here rather than in edit_mod.h so the rule model and the thing
   pointing at it cannot drift apart. */
extern int  g_enhSel;
extern int  g_enhClause;
extern bool g_enhPaint;
extern int  g_enhBrush;         /* radius in cells: 1, 2, 3 */
extern bool g_enhDirty;        /* the editor changed them                      */
extern bool g_enhTagged;       /* [Basic] Enhanced=1 was present on load       */

/* Cell -> rule index, the Enhanced answer to [CellTriggers]. Separate from the native
   table on purpose: a native cell may carry only ONE trigger (display.cpp:1359-1391),
   and that limit is the engine's, not ours. */
/* Sized at the renderer's C3D_MAP_MAX ceiling and indexed by the INI's own flat
   cell number (y*64+x legacy, y*128+x when [MAP] Version=1). Storage is stride-free
   on purpose: this table is filled from the INI before the pack has committed the
   world grid, so a reader here must not depend on g_gridW. Only the CONSUMERS
   stride -- enh_w_inzone (cnc_eyes.cpp) by the live grid, the editor's zone painter
   by the map's INI stride. */
extern short g_enhCell[C3D_MAP_MAX * C3D_MAP_MAX];

/* Counters. Created on first use, all starting at zero. */
struct EnhCounter { char name[16]; int value; };
extern std::vector<EnhCounter> g_enhCounter;

int enh_counter_index(const char* nm, bool make);

static int enh_rule_by_name(const char* nm)
{
    if (!nm || !*nm) return -1;
    for (size_t i = 0; i < g_enh.size(); i++)
        if (!strcasecmp(g_enh[i].name, nm)) return (int)i;
    return -1;
}

void enh_clear(void);

/* ---- reading --------------------------------------------------------------------- */

static int enh_name_index(const char* s, const char* const* tab, int n)
{
    for (int i = 0; i < n; i++) if (!strcasecmp(tab[i], s)) return i;
    return -1;
}

bool enh_parse_clause(const char* text, EnhClause* out);

bool enh_parse_effect(const char* text, EnhEffect* out);

void enh_read(const char* path);

/* ---- writing --------------------------------------------------------------------- */

int enh_clause_text(const EnhClause& c, char* out, int cap);

int enh_append(char* out, int cap, int n, const char* fmt, ...);

int enh_rule_line(const EnhRule& r, char* out, int cap);

void enh_emit(FILE* out);

static int enh_zone_cells(int rule)
{
    int n = 0;
    for (int c = 0; c < C3D_MAP_MAX * C3D_MAP_MAX; c++) if (g_enhCell[c] == rule) n++;
    return n;
}

/* ======================================================================================
 *  The evaluator
 *
 *  Runs once per game tick, alongside the brain rather than inside it. Every clause is
 *  answered from state the host already has: the per-house line the brain prints each
 *  frame, and the object list it draws from. Nothing here reaches into the engine, and
 *  nothing here changes the world except by springing a carrier -- so a bug in this file
 *  cannot desync the simulation, it can only fail to fire a rule.
 *
 *  EDGE-TRIGGERED, always. A rule fires on the tick its condition becomes true, not on
 *  every tick it stays true. "Repeat" means it may fire again after going false and true
 *  again; without it the rule is spent. This matches how a designer reads the sentence
 *  and, more practically, stops "credits >= 1000" from creating a team fifteen times a
 *  second.
 * ==================================================================================== */

/* Filled in by the host each frame, before enh_tick. Kept as plain function pointers so
   this header does not need to know the renderer's types. */
struct EnhWorld {
    int  tick;                                  /* ticks since the mission started     */
    int  (*credits)(const char* house);
    int  (*units)(const char* house);
    int  (*buildings)(const char* house);
    int  (*typecount)(const char* house, const char* code);
    int  (*inzone)(const char* house, const short* cells, int rule);
    bool (*fired)(const char* trigname);        /* the native trigger is gone           */
    bool (*spring)(const char* trigname);
};

bool enh_clause_true(const EnhClause& c, const EnhWorld& w);

bool enh_rule_true(const EnhRule& r, const EnhWorld& w, int ruleIndex);

/* What happened this tick, for the toast and the trace. */
struct EnhFireLog { int rule; int tick; bool sprang; };
extern std::vector<EnhFireLog> g_enhFired;

void enh_tick(const EnhWorld& w);

void enh_reset_runtime(void);

#endif /* ENHANCED_MOD_H */
