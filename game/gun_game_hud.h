#pragma once

struct GunStanding {
    int seat, level;
    unsigned kills;
    const char* unit;
    bool alive;
};

static void gun_hud_fit(char* text, int width)
{
    const int limit = std::max(0, width / g_sbFontCellW);
    const int len = (int)strlen(text);
    if (len <= limit) return;
    text[limit] = 0;
    for (int i = std::max(0, limit - 3); i < limit; ++i) text[i] = '.';
}

static const char* gun_hud_name(int seat)
{
    const char* name = gun_seat_name(seat);
    return *name ? name : "PLAYER";
}

static const char* gun_hud_unit_name(const char* code)
{
    if (const char* title = gun_ra_name(code)) return title;
    if (!strcmp(code, "HELI")) return "Apache";
    const char* title = sb_title_for(code);
    return title ? title : code;
}

static void gun_hud_swatch(int seat, int x, int y, int size)
{
    const unsigned rgb = net_seat_rgb(seat);
    sb_rect(x, y, x + size, y + size,
            ((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, 1);
}

void gun_game_draw_hover(int fbw, int fbh);

bool gun_game_draw_winner(int fbw, int fbh);

static const SbEntry* gun_game_charge()
{
    if (!g_sb.GunPlayers) return nullptr;
    for (const SbEntry& e : g_sbState.entry)
        if (e.type == SPECIAL && e.progress >= 1.0f) return &e;
    return nullptr;
}

static void gun_game_arm_crate()
{
    if (sb_super_armed()) sb_super_disarm("cancelled");
    else if (const SbEntry* charge = gun_game_charge()) sb_super_arm(*charge);
}

struct GunRewardButton {
    int x, y, scale;
    enum { Width = 74, Height = 72 };

    bool contains(float col, float row) const
    {
        return col >= x && col < x + Width * scale && row >= y && row < y + Height * scale;
    }
};

/* Two fixed slots under the minimap, so neither cameo moves when the other comes or
   goes: the superweapon on the left, the ability (gun_game_ability_hud.h) on the right. */
static int gun_game_reward_slots_x(const GunHudLayout& l)
{
    const int pair = 2 * GunRewardButton::Width + 6;
    const int fbw = l.radar_x + (l.radar_w + 8) * l.scale;
    return std::min(l.radar_x + ((l.radar_w - pair) / 2) * l.scale, fbw - (pair + 8) * l.scale);
}

static GunRewardButton gun_game_reward_button(const GunHudLayout& l)
{
    return {gun_game_reward_slots_x(l), (14 + l.radar_h) * l.scale, l.scale};
}

static GunRewardButton gun_game_ability_button(const GunHudLayout& l)
{
    return {gun_game_reward_slots_x(l) + (GunRewardButton::Width + 6) * l.scale, (14 + l.radar_h) * l.scale, l.scale};
}

static int ga_held();
bool ga_try_open(int fbw, int fbh, Uint32 now);
void gun_game_draw_ability(const GunRewardButton& button);
void gun_game_draw_ability_timers(const GunHudLayout& l, int y);
void ga_draw_minimap(int fbw, int fbh);

static bool gun_game_ability_over(float col, float row, int fbw, int fbh)
{
    return !g_gameOver.valid && ga_held() != GA_NONE
        && gun_game_ability_button(sb_gun_layout(fbw, fbh)).contains(col, row);
}

/* Either cameo: the sidebar asks this so a click on one never falls through to the map. */
static bool gun_game_reward_over(float col, float row, int fbw, int fbh)
{
    return (!g_gameOver.valid && gun_game_charge()
            && gun_game_reward_button(sb_gun_layout(fbw, fbh)).contains(col, row))
        || gun_game_ability_over(col, row, fbw, fbh);
}

void gun_game_draw_reward(const GunHudLayout& l);

bool gun_game_draw_puzzle(int fbw, int fbh);

