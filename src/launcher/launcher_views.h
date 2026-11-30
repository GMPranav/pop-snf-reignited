#pragma once
/* The pages of the launcher: the main page, the settings tabs and the reset confirmation. */

#include "config.h"

enum ViewState { VIEW_MAIN, VIEW_SETTINGS };
enum SettingsTab { TAB_GRAPHICS, TAB_CONTROLS, TAB_MODS, TAB_SAVE, TAB_COUNT };

extern ViewState g_view;
extern int g_settings_tab;
extern bool g_open_reset_confirm;
extern bool g_launcher_debug;     /* --debug: start the game with --debug */

/* Returns false when the launcher should close. edited receives a copy of the settings when they are opened. */
bool draw_main_view(GameConfig &edited);
void draw_settings_view(GameConfig &edited);
void draw_reset_popup(void);
