#pragma once
/*
 * The look shared with the other Prince of Persia port launchers: a 750x510 window, one artwork, flat dark buttons
 * with thin grey frames. All coordinates are layout coordinates, scaled by the Windows display scaling.
 */
#include <SDL2/SDL.h>
#include "imgui.h"

constexpr float LAYOUT_W = 750.0f;
constexpr float LAYOUT_H = 510.0f;

void ui_set_scale(float scale);
float sf(float v);                     /* layout units to pixels */
ImVec2 sv(float x, float y);

/* Style, colours and font. Call after ImGui::CreateContext(). */
void apply_launcher_theme(void);

/* The embedded artwork and logo */
void load_launcher_textures(void);
void free_launcher_textures(void);
void set_app_icon(SDL_Window *window);

/* The picture fills the rectangle, cropped evenly left and right (or at the bottom) */
void draw_hero(ImDrawList *dl, float x, float y, float w, float h);
/* The logo (2:1) with a drop shadow */
void draw_logo(ImDrawList *dl, float x, float y, float w);
/* Text with the drop shadow the artwork needs, centred on cx */
void shadow_text_centered(ImDrawList *dl, float cx, float y, const char *text);
/* A flat button at a fixed place of the window */
bool flat_button(const char *label, float x, float y, float w, float h, bool enabled = true);
/* Settings tabs: grey buttons, only the active one dark with a lighter frame */
bool tab_button(const char *label, float x, float y, float w, float h, bool active);

/* Saves the window contents as a BMP (screenshot command line options) */
void save_window_screenshot(const char *filename, int w, int h);
