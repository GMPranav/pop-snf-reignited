/*
 * PoPSnF_Launcher.exe: extracts the game assets from the user's APK, edits config.ini and starts the game.
 * Dear ImGui on SDL2 + OpenGL 2.
 */
#include <windows.h>
#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <GL/gl.h>

#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_opengl2.h"
#include "imgui_impl_sdl2.h"

#include "config.h"
#include "extractor.h"
#include "key_binding.h"
#include "launcher_system.h"
#include "launcher_theme.h"
#include "launcher_views.h"

struct Options {
    const char *screenshot_path = nullptr;
    const char *extract_apk = nullptr;
    bool allow_unknown_engine = false;
};

/* --<name>-screenshot <file>: open that page, save a picture of it and quit */
static bool parse_screenshot_option(const char *arg, Options &options) {
    struct Page {
        const char *option;
        ViewState view;
        int tab;
    };
    static const Page pages[] = {
        { "--screenshot",                 VIEW_MAIN,     TAB_GRAPHICS },
        { "--settings-screenshot",        VIEW_SETTINGS, TAB_GRAPHICS },
        { "--controls-screenshot",        VIEW_SETTINGS, TAB_CONTROLS },
        { "--controls-rebind-screenshot", VIEW_SETTINGS, TAB_CONTROLS },
        { "--mods-screenshot",            VIEW_SETTINGS, TAB_MODS },
        { "--enhancements-screenshot",    VIEW_SETTINGS, TAB_MODS },
        { "--savedata-screenshot",        VIEW_SETTINGS, TAB_SAVE },
        { "--screenshot-reset-confirm",   VIEW_SETTINGS, TAB_SAVE },
    };
    (void)options;
    for (const Page &page : pages) {
        if (strcmp(arg, page.option) != 0) continue;
        g_view = page.view;
        g_settings_tab = page.tab;
        if (strstr(arg, "rebind")) g_rebind.action = 4; // Attack
        if (strstr(arg, "reset-confirm")) g_open_reset_confirm = true;
        return true;
    }
    return false;
}

static Options parse_command_line(int argc, char **argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "--extract") == 0 && has_value) {
            options.extract_apk = argv[++i];
        } else if (strcmp(argv[i], "--allow-unknown-engine") == 0) {
            options.allow_unknown_engine = true;
        } else if (strcmp(argv[i], "--debug") == 0) {
            g_launcher_debug = true;
        } else if (has_value && parse_screenshot_option(argv[i], options)) {
            options.screenshot_path = argv[++i];
        }
    }
    return options;
}

/* --extract <apk>: headless extraction into the launcher's folder */
static int extract_from_command_line(const Options &options) {
    printf("[Launcher CLI] Extracting APK '%s' into %s...\n", options.extract_apk, app_dir().c_str());
    const bool ok = extract_apk_to_dir(options.extract_apk, app_dir().c_str(), [](float p, const char *msg) {
        printf("[Extraction %3.0f%%] %s\n", p * 100.0f, msg);
    }, options.allow_unknown_engine);
    if (ok) {
        printf("[Launcher CLI] Extraction successful! All game assets populated.\n");
        return 0;
    }
    fprintf(stderr, "[-] Extraction failed!\n");
    return 1;
}

static void open_first_controller(void) {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            SDL_GameControllerOpen(i); // for gamepad binding
            break;
        }
    }
}

static void handle_event(GameConfig &edited, const SDL_Event &event) {
    if (event.type == SDL_CONTROLLERDEVICEADDED) {
        SDL_GameControllerOpen(event.cdevice.which);
    } else if (g_rebind.action >= 0) {
        rebinding_handle_event(edited, event);
    } else if (event.type == SDL_KEYDOWN && g_view == VIEW_SETTINGS && g_settings_tab == TAB_CONTROLS) {
        // Undo / redo shortcuts: the history only covers key binds
        const SDL_Scancode sc = event.key.keysym.scancode;
        const SDL_Keymod mod = SDL_GetModState();
        const bool ctrl = (mod & KMOD_CTRL) != 0;
        const bool shift = (mod & KMOD_SHIFT) != 0;
        if (ctrl && !shift && sc == SDL_SCANCODE_Z) {
            perform_undo(edited);
        } else if ((ctrl && sc == SDL_SCANCODE_Y) || (ctrl && shift && sc == SDL_SCANCODE_Z)) {
            perform_redo(edited);
        }
    }
}

static void draw_frame(GameConfig &edited, bool &running) {
    ImGui_ImplOpenGL2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(sv(LAYOUT_W, LAYOUT_H));
    // The artwork runs to the window edges; popups and tooltips keep the normal padding
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("LauncherRoot", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();

    poll_extraction();
    if (g_view == VIEW_MAIN) {
        if (!draw_main_view(edited)) running = false;
    } else {
        draw_settings_view(edited);
    }
    draw_reset_popup();

    ImGui::End();
    ImGui::Render();
}

int main(int argc, char *argv[]) {
    init_app_dir();

    const Options options = parse_command_line(argc, argv);
    if (options.extract_apk) return extract_from_command_line(options);

    // Prevent DPI blur on Windows
    SetProcessDPIAware();

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) < 0) {
        fprintf(stderr, "[-] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    open_first_controller();

    // The layout is the 750x510 of the other Prince of Persia port launchers, enlarged by the Windows display scaling
    // (the process is DPI aware, so text stays sharp instead of being stretched by the system)
    HDC screen_dc = GetDC(NULL);
    if (screen_dc) {
        ui_set_scale((float)GetDeviceCaps(screen_dc, LOGPIXELSX) / 96.0f);
        ReleaseDC(NULL, screen_dc);
    }
    const int win_w = (int)(sf(LAYOUT_W) + 0.5f);
    const int win_h = (int)(sf(LAYOUT_H) + 0.5f);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_Window *window = SDL_CreateWindow("Prince of Persia: Shadow and the Flame - Reignited - Launcher",
                                          SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, win_w, win_h,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
    if (!window) {
        fprintf(stderr, "[-] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    set_app_icon(window);

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = NULL; // Do not create imgui.ini
    apply_launcher_theme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_ctx);
    ImGui_ImplOpenGL2_Init();
    load_launcher_textures();

    g_config.load("config.ini");
    GameConfig edited = g_config; // the settings being edited, kept apart until OK

    bool running = true;
    int rendered_frames = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) running = false;
            else handle_event(edited, event);
        }
        rebinding_update(edited);

        draw_frame(edited, running);
        glViewport(0, 0, win_w, win_h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);

        if (options.screenshot_path && ++rendered_frames >= 10) {
            save_window_screenshot(options.screenshot_path, win_w, win_h);
            running = false;
        }
        SDL_Delay(16);
    }

    wait_for_extraction();
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    free_launcher_textures();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return main(__argc, __argv);
}
