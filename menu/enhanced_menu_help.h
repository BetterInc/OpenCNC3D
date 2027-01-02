/* enhanced_menu_help.h -- what a setting or a match rule does, shown beside it once the
 * pointer has rested on it for a moment (help_box, enhanced_menu.cpp).
 *
 * Found by the words on the control, so a row moved to another page keeps its line. The
 * countries' bonuses are the engine's (RULES.INI [England] and on, house.cpp
 * Assign_Handicap), which apply in every match and in no mission. */
#ifndef ENHANCED_MENU_HELP_H
#define ENHANCED_MENU_HELP_H

struct MenuHelp { const char *label, *text; };

/* The Settings screen. */
static const MenuHelp SETTINGS_HELP[] = {
 {"Fullscreen","The game takes the whole screen."},
 {"Windowed","The game runs in a window you can move."},
 {"Borderless","A window without a frame, as large as the screen. Switching to other programs is quick."},
 {"Vertical sync","Shows each picture in step with your screen, so the image does not tear. Press again for Adaptive sync."},
 {"Adaptive sync","Vertical sync that lets go when the game is too slow for your screen."},
 {"FPS counter","Shows how many pictures a second the game draws."},
 {"Frame limit","The most pictures a second in battle. A lower number keeps your computer cooler and quieter."},
 {"Classic","The flat pictures of 1995, seen from above."},
 {"N64","The 3D graphics of the Nintendo 64 version."},
 {"Enhanced","The new 3D graphics with light and shadows. Needs the fastest computer."},
 {"Brightness","Makes the whole picture lighter or darker."},
 {"Contrast","Makes the difference between light and dark larger or smaller."},
 {"Colour","Makes the colours stronger or weaker. All the way left is black and white."},
 {"Water Shader","Moving water with reflections."},
 {"Bilinear filtering","Makes the ground look smooth instead of made of blocks."},
 {"3D Trees","Trees with depth instead of flat pictures."},
 {"3D Grass","Grass that stands up from the ground. Slower on older computers."},
 {"3D Tiberium","Tiberium crystals with depth instead of flat pictures."},
 {"3D Ore","Ore and gems with depth instead of flat pictures."},
 {"Sun shadows","Units and buildings throw a shadow. Slower on older computers."},
 {"Ambient occlusion","Soft dark edges where things touch the ground. Slower on older computers."},
 {"Dynamic light","Explosions and weapons light up what is around them."},
 {"Bloom","Bright things glow."},
 {"Colour grade","Gives each kind of landscape its own colours."},
 {"CRT","Makes the picture look like an old television."},
 {"Console output gamma","The lighter picture a Nintendo 64 gives on a television."},
 {"New HUD","The new sidebar, with tabs for each kind of unit."},
 {"Smooth animations","Units move smoothly instead of in small steps."},
 {"Explanations","Shows texts like this one, and what each unit and building does in the sidebar."},
 {"Larger view in Classic","Shows as much of the map in Classic as in the other modes. Off is the small view of 1995."},
 {"Health bars","Which units and buildings show how much health they have left."},
 {"Bushes","Small plants on the ground."},
 {"Rocks","Small stones on the ground."},
 {"Ground patches","More variation in the ground."},
 {"Game speed","How fast everything in the game happens."},
 {"Screen edge and arrow keys","How fast the map moves when the pointer is at the edge of the screen, or with the arrow keys."},
 {"Right-button drag","How fast the map moves while you hold the right mouse button."},
 {"Middle-button drag","How fast the map moves while you hold the middle mouse button."},
 {"Left hand","The classic buttons, with left and right exchanged."},
 {"Modern","The left button selects, the right button gives orders."},
 {"Right button scrolls","Hold the right mouse button and push to move the map."},
 {"Credit tick sound","The ticking sound while your credits go up or down."},
 {"WASD scrolls map","W, A, S and D move the map. The orders on those keys move to other keys."},
 {"Silent waypoints","Units answer only your first order when you give them a route."},
 {"Music","How loud the music is."},
 {"Sound effects","How loud shots, explosions and the answers of units are."},
 {"Voices","The announcer: building ready, base under attack."},
 {"Ambience","The sounds of the world around you, such as wind and water."},
};

/* Skirmish and the multiplayer lobby. */
static const MenuHelp LOBBY_HELP[] = {
 {"Tech Level","How advanced the units and buildings are that everybody can make. The highest number allows everything."},
 {"Credits","The money every player starts with."},
 {"Unit Count","How many extra units every player starts with."},
 {"Bases","Every player starts with a vehicle that unfolds into a base."},
 {"Tiberium Regrowth Rate","How fast Tiberium grows back. Off means that what is gone stays gone."},
 {"Ore Regrowth Rate","How fast ore grows back. Off means that what is gone stays gone."},
 {"Superweapons","Allows the strongest weapons, such as the Nuclear Strike."},
 {"Crates","Boxes lie on the map. Drive over one for a surprise, good or bad."},
 {"AI Takeover","When a player leaves, the computer plays on for them."},
 {"Short Game","On: you lose when only walls and defences are left of your base. Off: any defence still standing keeps you in."},
 {"Shroud Regrows","The map goes dark again where you have no units or buildings."},
 {"Capture The Flag","Bring the flag of the enemy to your own base."},
 {"New AI default","How well a computer player that you add will play."},
 {"Game Speed","How fast everything in the match happens."},
 {"Laps","How many times you drive around the course."},
 {"England","Bonus: units and buildings are about 10% tougher."},
 {"Germany","Bonus: all weapons do 10% more damage."},
 {"France","Bonus: all weapons fire about 10% faster."},
 {"USSR","Bonus: everything costs 10% less."},
 {"Ukraine","Bonus: ground units move 10% faster."},
 {"Spain","No bonus."},
 {"Greece","No bonus."},
 {"Turkey","No bonus."},
 {"Free for All","The normal game: destroy the others. Players with the same team number play together."},
 {"Gun Game","You control one unit, and get a stronger one each time you win a fight."},
 {"Rally","A race over the course of the map."},
};

/* label starts with the words: a rate or a state may stand after them */
static const char *menu_help(const MenuHelp *t, int n, const std::string &label) {
 for (int i = 0; i < n; i++) {
  const size_t k = strlen(t[i].label);
  if (!label.compare(0, k, t[i].label) && (label.size() == k || label[k] == ' ')) return t[i].text;
 }
 return nullptr;
}
#endif
