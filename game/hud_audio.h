#ifndef OPENCNC3D_HUD_AUDIO_H
#define OPENCNC3D_HUD_AUDIO_H
int hud_audio_hit(float x, float y, int w, int h);

void hud_audio_event(const SDL_Event& e, int w, int h, float sx, float sy);
#endif
