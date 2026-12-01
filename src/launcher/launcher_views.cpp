#include "launcher_views.h"
#include "extractor.h"
#include "key_binding.h"
#include "launcher_system.h"
#include "launcher_theme.h"
#include "gpu_detect.h"
#include "common/languages.h"

#include <SDL2/SDL.h>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

ViewState g_view = VIEW_MAIN;
int g_settings_tab = TAB_GRAPHICS;
bool g_open_reset_confirm = false;
bool g_launcher_debug = false;
static uint32_t g_reset_toast_ticks = 0;

// Settings text sits in a column on the picture and wraps at its right edge
static const float SETTINGS_X = 132.0f;
static const float SETTINGS_Y = 118.0f;
static const float SETTINGS_RIGHT = 626.0f;

static void wrapped_hint(const char *text) {
    ImGui::PushTextWrapPos(sf(SETTINGS_RIGHT));
    ImGui::TextDisabled("%s", text);
    ImGui::PopTextWrapPos();
}

// ------------------------------------------------------------------------------------------------
// Main page
// ------------------------------------------------------------------------------------------------

// Returns false when the launcher should close
bool draw_main_view(GameConfig &temp_cfg) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImU32 clear = IM_COL32(0, 0, 0, 0);

    // The artwork, darkened a little at the top and strongly at the bottom (status line, buttons)
    draw_hero(dl, 0, 0, LAYOUT_W, LAYOUT_H);
    dl->AddRectFilledMultiColor(sv(0, 0), sv(LAYOUT_W, 130), IM_COL32(0, 0, 0, 70), IM_COL32(0, 0, 0, 70), clear, clear);
    dl->AddRectFilledMultiColor(sv(0, 230), sv(LAYOUT_W, LAYOUT_H), clear, clear, IM_COL32(0, 0, 0, 235), IM_COL32(0, 0, 0, 235));
    // Below the face of the Prince
    draw_logo(dl, 150, 165, 450);

    const bool extracting = extraction_running();
    const bool installed = is_game_installed(app_dir().c_str());

    std::string status;
    if (extracting) {
        status = extraction_status();
    } else if (!extraction_result().empty()) {
        status = extraction_result();
    } else if (installed) {
        status = "Game data found. Ready to play.";
    } else {
        status = "Game data not found: use \"Extract Game Assets\" with your .apk.";
    }
    shadow_text_centered(dl, LAYOUT_W * 0.5f, 384, status.c_str());

    if (extracting) {
        const float p = extraction_progress();
        dl->AddRectFilled(sv(170, 404), sv(577, 414), IM_COL32(10, 10, 10, 255));
        dl->AddRect(sv(170, 404), sv(577, 414), IM_COL32(128, 128, 128, 255));
        dl->AddRectFilled(sv(171, 405), sv(171 + 405 * p, 413), IM_COL32(90, 170, 220, 255));
    }

    if (flat_button("Extract Game Assets", 275, 427, 200, 22, !extracting)) {
        std::string apk = open_apk_dialog();
        if (!apk.empty()) start_extraction(apk);
    }
    if (flat_button("Launch the game!", 170, 460, 125, 24, !extracting)) {
        if (installed) {
            launch_game(g_launcher_debug);
        } else {
            std::string apk = open_apk_dialog();
            if (!apk.empty()) start_extraction(apk);
        }
    }
    if (flat_button("Settings", 314, 460, 123, 24, !extracting)) {
        temp_cfg = g_config;
        clear_undo_history();
        g_settings_tab = TAB_GRAPHICS;
        g_view = VIEW_SETTINGS;
    }
    return !flat_button("Quit", 456, 460, 121, 24, !extracting);
}

// ------------------------------------------------------------------------------------------------
// Settings pages
// ------------------------------------------------------------------------------------------------

static void draw_graphics_tab(GameConfig &temp_cfg) {
    ImGui::PushItemWidth(sf(340));

    // Game Language Dropdown
    std::vector<const char*> lang_names;
    for (int i = 0; i < g_supported_language_count; ++i) lang_names.push_back(g_supported_languages[i].label);
    int cur_lang_idx = language_index(temp_cfg.language);
    if (cur_lang_idx < 0) cur_lang_idx = 0;
    if (ImGui::Combo("Language", &cur_lang_idx, lang_names.data(), (int)lang_names.size())) {
        snprintf(temp_cfg.language, sizeof(temp_cfg.language), "%s", g_supported_languages[cur_lang_idx].code);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Selects the in-game display language for menus, subtitles, HUD, and achievements.");
    }

    // Screen Resolution Dropdown
    const char *resolutions[] = {
        "1280 x 720  (16:9 720p - Native)",
        "1600 x 900  (16:9)",
        "1920 x 1080 (16:9 1080p - Full HD)",
        "2560 x 1440 (16:9 1440p - 2K QHD)",
        "3840 x 2160 (16:9 4K UHD)"
    };
    const int res_w[] = { 1280, 1600, 1920, 2560, 3840 };
    const int res_h[] = { 720,  900,  1080, 1440, 2160 };
    int cur_res_idx = 0;
    for (int i = 0; i < 5; ++i) {
        if (temp_cfg.width == res_w[i] && temp_cfg.height == res_h[i]) {
            cur_res_idx = i;
            break;
        }
    }
    if (ImGui::Combo("Resolution", &cur_res_idx, resolutions, 5)) {
        temp_cfg.width = res_w[cur_res_idx];
        temp_cfg.height = res_h[cur_res_idx];
    }

    // Graphics Adapter (GPU)
    const SystemGpuTopology &topo = get_system_gpu_topology();
    if (topo.adapters.size() > 1) {
        std::vector<std::string> gpu_labels;
        std::vector<const char*> gpu_opts;
        std::vector<int> gpu_vals;
        gpu_labels.push_back("Windows Default / Auto-Detect");
        gpu_vals.push_back(0);

        if (topo.integrated_index != -1) {
            gpu_labels.push_back(topo.adapters[topo.integrated_index].name + " [Recommended]");
            gpu_vals.push_back(1);
        }

        if (topo.discrete_index != -1) {
            gpu_labels.push_back(topo.adapters[topo.discrete_index].name + " (Discrete High Performance)");
            gpu_vals.push_back(2);
        }

        for (size_t i = 0; i < gpu_labels.size(); ++i) {
            gpu_opts.push_back(gpu_labels[i].c_str());
        }

        int effective_pref = (temp_cfg.gpu_preference == -1) ? topo.recommended_preference : temp_cfg.gpu_preference;
        int cur_gpu_idx = 0;
        for (size_t i = 0; i < gpu_vals.size(); ++i) {
            if (effective_pref == gpu_vals[i]) {
                cur_gpu_idx = (int)i;
                break;
            }
        }

        if (ImGui::Combo("Graphics adapter", &cur_gpu_idx, gpu_opts.data(), (int)gpu_opts.size())) {
            temp_cfg.gpu_preference = gpu_vals[cur_gpu_idx];
        }
        if (ImGui::IsItemHovered()) {
            if (topo.integrated_index != -1) {
                std::string tip = "Selects which GPU runs the game on multi-GPU systems.\n" +
                                  topo.adapters[topo.integrated_index].name +
                                  " is directly wired to your display panel, guaranteeing tear-free VSync.";
                ImGui::SetTooltip("%s", tip.c_str());
            } else {
                ImGui::SetTooltip("Selects which GPU runs the game on multi-GPU systems.");
            }
        }
    } else if (topo.adapters.size() == 1) {
        ImGui::TextDisabled("Graphics adapter: %s (System Default)", topo.adapters[0].name.c_str());
    }

    ImGui::Spacing();
    ImGui::Checkbox("Fullscreen (Borderless Desktop)", &temp_cfg.fullscreen);
    ImGui::Checkbox("VSync (Match Refresh Rate)", &temp_cfg.vsync);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Synchronizes frame rate with monitor refresh to eliminate screen tearing.");
    }
    ImGui::Spacing();

    // Frame Rate Limit
    ImGui::BeginDisabled(temp_cfg.vsync);
    const char *fps_opts[] = {
        "30 FPS",
        "60 FPS (Default / Recommended)",
        "120 FPS",
        "144 FPS",
        "165 FPS",
        "240 FPS",
        "Unlimited / Off"
    };
    const int fps_vals[] = { 30, 60, 120, 144, 165, 240, 0 };
    int cur_fps_idx = 1; // default to 60 FPS
    bool found_fps = false;
    for (int i = 0; i < 7; ++i) {
        if (temp_cfg.fps_limit == fps_vals[i]) {
            cur_fps_idx = i;
            found_fps = true;
            break;
        }
    }
    char custom_fps_buf[64];
    if (!found_fps) {
        snprintf(custom_fps_buf, sizeof(custom_fps_buf), "Custom (%d FPS)", temp_cfg.fps_limit);
    }
    const char *fps_preview = temp_cfg.vsync ? "Locked by VSync" : (found_fps ? fps_opts[cur_fps_idx] : custom_fps_buf);
    if (ImGui::BeginCombo("Frame rate limit", fps_preview)) {
        for (int i = 0; i < 7; ++i) {
            const bool is_selected = (cur_fps_idx == i && found_fps);
            if (ImGui::Selectable(fps_opts[i], is_selected)) {
                temp_cfg.fps_limit = fps_vals[i];
            }
            if (is_selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (temp_cfg.vsync) {
            ImGui::SetTooltip("Frame rate limit is inactive because VSync is enabled.\nThe game presentation is synchronized directly with your display's refresh rate.");
        } else {
            ImGui::SetTooltip("Sets maximum engine frame rate. 60 FPS is recommended for standard gameplay pacing.");
        }
    }
    ImGui::EndDisabled();

    // Antialiasing (MSAA)
    const char *msaa_opts[] = { "Off", "2x MSAA", "4x MSAA", "8x MSAA (High Quality)" };
    const int msaa_vals[] = { 0, 2, 4, 8 };
    int cur_msaa_idx = 0;
    for (int i = 0; i < 4; ++i) {
        if (temp_cfg.msaa == msaa_vals[i]) cur_msaa_idx = i;
    }
    if (ImGui::Combo("Anti-aliasing", &cur_msaa_idx, msaa_opts, 4)) {
        temp_cfg.msaa = msaa_vals[cur_msaa_idx];
    }

    // Anisotropic Filtering
    const char *af_opts[] = { "Off (1x)", "2x AF", "4x AF", "8x AF", "16x AF (Crisp Textures)" };
    const int af_vals[] = { 1, 2, 4, 8, 16 };
    int cur_af_idx = 4;
    for (int i = 0; i < 5; ++i) {
        if (temp_cfg.anisotropic == af_vals[i]) cur_af_idx = i;
    }
    if (ImGui::Combo("Anisotropic filtering", &cur_af_idx, af_opts, 5)) {
        temp_cfg.anisotropic = af_vals[cur_af_idx];
    }

    ImGui::PopItemWidth();
}

static void draw_controls_tab(GameConfig &temp_cfg) {
    // A strip above the table: the hint with Undo / Redo, replaced by the prompt while a bind is being captured
    const float strip_y = ImGui::GetCursorPosY();
    if (g_rebind.action >= 0) {
        auto actions = get_action_defs(temp_cfg);
        if (g_rebind.escape_held) {
            float prog = (float)(SDL_GetTicks() - g_rebind.escape_hold_start) / (float)ESCAPE_HOLD_DURATION_MS;
            if (prog > 1.0f) prog = 1.0f;
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Holding ESC to bind Escape... (release to cancel)");
            ImGui::ProgressBar(prog, sv(320, 15), "");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.4f, 1.0f),
                "Press input for [%s%s]...",
                actions[g_rebind.action].name,
                g_rebind.secondary ? " (Secondary)" : ""
            );
            ImGui::TextDisabled(g_rebind.gamepad ? "Press a button or trigger. ESC or Cancel aborts."
                                                    : "Hold or double-tap ESC to bind it. Tap to cancel.");
        }

        ImGui::SetCursorPos(ImVec2(sf(SETTINGS_RIGHT - 140), strip_y + sf(7)));
        ImGui::Button("Clear", sv(65, 24));
        g_rebind.clear_min = ImGui::GetItemRectMin();
        g_rebind.clear_max = ImGui::GetItemRectMax();

        ImGui::SetCursorPos(ImVec2(sf(SETTINGS_RIGHT - 70), strip_y + sf(7)));
        ImGui::Button("Cancel", sv(70, 24));
        g_rebind.cancel_min = ImGui::GetItemRectMin();
        g_rebind.cancel_max = ImGui::GetItemRectMax();
    } else {
        g_rebind.clear_min = g_rebind.clear_max = ImVec2(0, 0);
        g_rebind.cancel_min = g_rebind.cancel_max = ImVec2(0, 0);

        ImGui::SetCursorPos(ImVec2(sf(SETTINGS_X), strip_y + sf(10)));
        ImGui::TextDisabled("Click a key, then press the new one.");

        ImGui::SetCursorPos(ImVec2(sf(SETTINGS_RIGHT - 210), strip_y + sf(7)));
        ImGui::BeginDisabled(!can_undo());
        if (ImGui::Button("Undo (Ctrl+Z)", sv(100, 24))) {
            perform_undo(temp_cfg);
        }
        ImGui::EndDisabled();

        ImGui::SetCursorPos(ImVec2(sf(SETTINGS_RIGHT - 100), strip_y + sf(7)));
        ImGui::BeginDisabled(!can_redo());
        if (ImGui::Button("Redo (Ctrl+Y)", sv(100, 24))) {
            perform_redo(temp_cfg);
        }
        ImGui::EndDisabled();
    }
    ImGui::SetCursorPos(ImVec2(sf(SETTINGS_X), strip_y + sf(42)));

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, sv(4, 1));
    const ImVec2 table_size(sf(SETTINGS_RIGHT - SETTINGS_X), 0);
    if (ImGui::BeginTable("KeybindTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg, table_size)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, sf(165));
        ImGui::TableSetupColumn("Primary Key", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Secondary Key", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Gamepad", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        auto actions = get_action_defs(temp_cfg);
        const ImVec2 cell_btn(-FLT_MIN, 0);
        for (size_t i = 0; i < actions.size(); ++i) {
            ImGui::TableNextRow();

            // Action Name
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s", actions[i].name);

            // Primary Key
            ImGui::TableSetColumnIndex(1);
            char btn_label[64];
            snprintf(btn_label, sizeof(btn_label), "%s##pri%zu",
                get_bind_name(*actions[i].primary_key), i);
            if (ImGui::Button(btn_label, cell_btn)) {
                begin_rebinding((int)i, false, false);
            }

            // Secondary Key
            ImGui::TableSetColumnIndex(2);
            const char *sec_name = actions[i].sec_key && *actions[i].sec_key > 0
                ? get_bind_name(*actions[i].sec_key)
                : "None";
            snprintf(btn_label, sizeof(btn_label), "%s##sec%zu", sec_name, i);
            if (ImGui::Button(btn_label, cell_btn)) {
                begin_rebinding((int)i, false, true);
            }

            // Gamepad
            ImGui::TableSetColumnIndex(3);
            if (actions[i].pad_btn) {
                const char *pad_name = get_pad_name(*actions[i].pad_btn);
                snprintf(btn_label, sizeof(btn_label), "%s##pad%zu", pad_name, i);
                if (ImGui::Button(btn_label, cell_btn)) {
                    begin_rebinding((int)i, true, false);
                }
            } else {
                ImGui::TextDisabled("N/A");
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

static void mod_option(const char *label, bool *value, const char *summary, const char *tooltip) {
    ImGui::Checkbox(label, value);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", tooltip);
    }
    wrapped_hint(summary);
    ImGui::Spacing();
}

static void draw_mods_tab(GameConfig &temp_cfg) {
    wrapped_hint("Optional non-destructive changes to the presentation and menus for PC displays.");
    ImGui::Spacing();

    mod_option("Clean Main Menu (Hide mobile promo buttons)", &temp_cfg.mod_clean_main_menu,
        "Removes \"Get More Coins\" and \"Get More Games\" buttons from the main menu.",
        "Removes mobile freemium buttons (\"Get More Coins\" and \"Get More Games\") from the bottom of the main menu for a clean PC title experience.");
    mod_option("Clean Shop (Remove \"+\" coin button & freemium popups)", &temp_cfg.mod_clean_shop,
        "Hides \"+\" coin button, suppresses \"Need more coins\" popup, and blocks ads.",
        "Removes the \"+\" button beside the coin counter and suppresses \"Need more coins\" and offerwall promo popups for an unobtrusive store experience.");
    mod_option("Clean Social & Level Complete (Remove Facebook & share UI)", &temp_cfg.mod_clean_level_complete,
        "Hides Facebook links, Friends menu, and social share buttons across all menus.",
        "Removes Facebook social buttons, level end share cards, the Friends menu in Extras, and Achievement share icons for an authentic PC experience.");
    mod_option("Clean Touch Controls (Hide on-screen touch buttons)", &temp_cfg.mod_clean_touch_hud,
        "Hides all on-screen touch buttons (joystick, action, potion, stealth walk) during gameplay.",
        "Removes all floating on-screen mobile touch controls during gameplay for an uncluttered PC display. The potion count moves under the coin counter. Keyboard and gamepad controls remain fully functional.");
}

static void draw_save_tab() {
    ImGui::PushTextWrapPos(sf(SETTINGS_RIGHT));
    const bool save_exists = has_save_file();
    if (save_exists) {
        ImGui::Text("Active save file detected.");
        ImGui::Spacing();
        std::string info = save_file_info();
        ImGui::TextUnformatted(info.c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("Location: %s", save_file_path().c_str());
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextUnformatted("Resetting progress will permanently erase your current campaign save file. The game will create a fresh new save on next launch and start over from Chapter 1.");
    } else {
        ImGui::Text("No save data found (fresh game state).");
        ImGui::Spacing();
        ImGui::TextDisabled("When you play the game, save files will be stored in:\n%s",
                            (app_dir() + "\\Saves").c_str());
    }
    ImGui::Spacing();
    ImGui::Spacing();

    ImGui::BeginDisabled(!save_exists);
    if (ImGui::Button("Reset progress", sv(150, 26))) {
        g_open_reset_confirm = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(save_exists ? "Permanently delete your current save file (POP2SaveData.sts) to restart the game from Chapter 1."
                                      : "No active save file exists to delete.");
    }

    if (g_reset_toast_ticks > 0 && (SDL_GetTicks() - g_reset_toast_ticks < 5000)) {
        ImGui::Spacing();
        ImGui::TextUnformatted("Save file deleted. Progress has been reset successfully.");
    }
    ImGui::PopTextWrapPos();
}

void draw_settings_view(GameConfig &temp_cfg) {
    ImDrawList *dl = ImGui::GetWindowDrawList();

    // The artwork under a translucent black layer, the logo on top of it
    const float art_x = 8, art_y = 36, art_w = 630, art_h = 450;
    draw_hero(dl, art_x, art_y, art_w, art_h);
    dl->AddRectFilled(sv(art_x, art_y), sv(art_x + art_w, art_y + art_h), IM_COL32(0, 0, 0, 175));
    draw_logo(dl, art_x + 12, art_y - 4, 170);

    static const char *const tab_names[TAB_COUNT] = { "Graphics", "Controls", "Mods", "Save Data" };
    for (int t = 0; t < TAB_COUNT; ++t) {
        if (tab_button(tab_names[t], 6.0f + t * 76.0f, 6, 72, 24, t == g_settings_tab)) {
            g_settings_tab = t;
            cancel_rebinding();
        }
    }

    if (flat_button("Default", 650, 36, 92, 26)) {
        push_undo_state(temp_cfg);
        temp_cfg.reset_to_defaults();
        cancel_rebinding();
    }
    if (flat_button("OK", 650, 68, 92, 26)) {
        g_config = temp_cfg;
        g_config.save("config.ini");
        apply_game_display_settings(g_config.gpu_preference);
        cancel_rebinding();
        g_view = VIEW_MAIN;
    }
    if (flat_button("Cancel", 650, 100, 92, 26)) {
        cancel_rebinding();
        g_view = VIEW_MAIN;
    }

    // The settings sit on the picture, below the logo (indented, so every new line starts at the column)
    ImGui::SetCursorPos(sv(0, SETTINGS_Y));
    ImGui::Indent(sf(SETTINGS_X));
    switch (g_settings_tab) {
        case TAB_GRAPHICS: draw_graphics_tab(temp_cfg); break;
        case TAB_CONTROLS: draw_controls_tab(temp_cfg); break;
        case TAB_MODS:     draw_mods_tab(temp_cfg); break;
        default:           draw_save_tab(); break;
    }
    ImGui::Unindent(sf(SETTINGS_X));
}

void draw_reset_popup(void) {
    if (g_open_reset_confirm) {
        ImGui::OpenPopup("Reset Progress?");
        g_open_reset_confirm = false;
    }

    ImVec2 center = sv(LAYOUT_W * 0.5f, LAYOUT_H * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Reset Progress?", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.40f, 0.40f, 1.0f));
        ImGui::Text("WARNING: This action cannot be undone!");
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::Text("Are you sure you want to reset all game progress?\n\nThis will permanently delete 'POP2SaveData.sts'.\nAll story progression and unlocked chapters will restart from Chapter 1.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.20f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.25f, 0.25f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.55f, 0.15f, 0.15f, 1.0f));
        if (ImGui::Button("Yes, Delete Save File", sv(175, 28))) {
            delete_save_data();
            g_reset_toast_ticks = SDL_GetTicks();
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine(0, sf(15));
        if (ImGui::Button("Cancel", sv(100, 28))) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}
