#include "launcher_theme.h"
#include "common/bmp_writer.h"
#include "common/resources.h"

#include <windows.h>
#include <GL/gl.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191
#endif

static float s_ui_scale = 1.0f;
void ui_set_scale(float scale) { s_ui_scale = scale; }
float sf(float v) { return v * s_ui_scale; }
ImVec2 sv(float x, float y) { return ImVec2(sf(x), sf(y)); }

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
};
static Texture s_hero;
static Texture s_logo;

static Texture load_texture_resource(int resource_id) {
    Texture texture;
    size_t size = 0;
    const unsigned char *bytes = resource_load(resource_id, &size);
    if (!bytes) return texture;
    int channels = 0;
    unsigned char *pixels = stbi_load_from_memory(bytes, (int)size, &texture.w, &texture.h, &channels, 4);
    if (!pixels) return texture;

    glGenTextures(1, &texture.id);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    // Both pictures are drawn well below their size: mipmaps keep them clean
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texture.w, texture.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(pixels);
    return texture;
}

void load_launcher_textures(void) {
    s_hero = load_texture_resource(IDR_LAUNCHER_HERO);
    s_logo = load_texture_resource(IDR_LAUNCHER_LOGO);
}

void free_launcher_textures(void) {
    if (s_hero.id) glDeleteTextures(1, &s_hero.id);
    if (s_logo.id) glDeleteTextures(1, &s_logo.id);
    s_hero = Texture();
    s_logo = Texture();
}

void set_app_icon(SDL_Window *window) {
    size_t size = 0;
    const unsigned char *bytes = resource_load(IDR_APP_ICON_PNG, &size);
    if (!bytes) return;
    int w = 0, h = 0, channels = 0;
    unsigned char *pixels = stbi_load_from_memory(bytes, (int)size, &w, &h, &channels, 4);
    if (!pixels) return;
    SDL_Surface *surface = SDL_CreateRGBSurfaceFrom(pixels, w, h, 32, 4 * w, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000);
    if (surface) {
        SDL_SetWindowIcon(window, surface);
        SDL_FreeSurface(surface);
    }
    stbi_image_free(pixels);
}

void save_window_screenshot(const char *filename, int w, int h) {
    std::vector<uint8_t> rgba((size_t)w * (size_t)h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    if (bmp_write_rgba(filename, w, h, rgba.data())) printf("[+] Launcher screenshot saved: %s\n", filename);
}

// Flat dark buttons with a thin grey frame on the artwork, like the launcher of the original Prince of Persia (2008)
static void apply_style() {
    ImGuiStyle &style = ImGui::GetStyle();
    ImVec4 *colors = style.Colors;

    style.WindowRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.WindowPadding = ImVec2(10, 8);
    style.FramePadding = ImVec2(8, 3);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 4);
    style.CellPadding = ImVec2(4, 1);
    style.ScaleAllSizes(s_ui_scale);
    style.WindowBorderSize = style.PopupBorderSize;

    colors[ImGuiCol_Text]                  = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_TextDisabled]          = ImVec4(0.72f, 0.70f, 0.68f, 1.00f);
    colors[ImGuiCol_WindowBg]              = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ChildBg]               = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_PopupBg]               = ImVec4(0.08f, 0.08f, 0.08f, 0.98f);
    colors[ImGuiCol_Border]                = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]               = ImVec4(0.08f, 0.08f, 0.08f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBgActive]         = ImVec4(0.24f, 0.24f, 0.24f, 1.00f);
    colors[ImGuiCol_TitleBg]               = ImVec4(0.07f, 0.07f, 0.07f, 1.00f);
    colors[ImGuiCol_TitleBgActive]         = ImVec4(0.16f, 0.16f, 0.16f, 1.00f);
    colors[ImGuiCol_CheckboxSelectedBg]    = ImVec4(0.08f, 0.08f, 0.08f, 1.00f);
    colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.00f, 0.00f, 0.00f, 0.65f);
    colors[ImGuiCol_CheckMark]             = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_Button]                = ImVec4(0.094f, 0.094f, 0.094f, 1.00f);
    colors[ImGuiCol_ButtonHovered]         = ImVec4(0.176f, 0.176f, 0.176f, 1.00f);
    colors[ImGuiCol_ButtonActive]          = ImVec4(0.235f, 0.235f, 0.235f, 1.00f);
    colors[ImGuiCol_Header]                = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.28f, 0.28f, 0.28f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = ImVec4(0.34f, 0.34f, 0.34f, 1.00f);
    colors[ImGuiCol_Separator]             = ImVec4(0.31f, 0.31f, 0.31f, 0.65f);
    colors[ImGuiCol_PlotHistogram]         = ImVec4(0.35f, 0.67f, 0.86f, 1.00f);
    colors[ImGuiCol_TableHeaderBg]         = ImVec4(0.09f, 0.09f, 0.09f, 0.95f);
    colors[ImGuiCol_TableBorderStrong]     = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
    colors[ImGuiCol_TableBorderLight]      = ImVec4(0.31f, 0.31f, 0.31f, 0.65f);
    colors[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.45f);
    colors[ImGuiCol_TableRowBgAlt]         = ImVec4(0.00f, 0.00f, 0.00f, 0.60f);
}

void apply_launcher_theme(void) {
    ImGuiIO &io = ImGui::GetIO();
    // Tahoma, like the original launcher (the built-in pixel font where the system has none)
    const char *windir = getenv("WINDIR");
    const std::string fonts = std::string(windir ? windir : "C:/Windows") + "/Fonts/";
    auto exists = [](const std::string &path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; };
    if (exists(fonts + "tahoma.ttf")) {
        io.Fonts->AddFontFromFileTTF((fonts + "tahoma.ttf").c_str(), sf(15.0f));
        // Folder and file names in other scripts: glyphs Tahoma lacks come from the system CJK fonts (loaded on demand)
        ImFontConfig merge;
        merge.MergeMode = true;
        for (const char *name : { "msyh.ttc", "msgothic.ttc", "malgun.ttf" }) {
            if (exists(fonts + name)) io.Fonts->AddFontFromFileTTF((fonts + name).c_str(), sf(15.0f), &merge);
        }
    } else {
        io.FontGlobalScale = s_ui_scale;
    }
    apply_style();
}

// ------------------------------------------------------------------------------------------------
// Artwork: one picture and the logo serve every page; each page crops, darkens and places them
// ------------------------------------------------------------------------------------------------

// The picture fills the rectangle (layout coordinates), cropped evenly left and right (or at the bottom)
void draw_hero(ImDrawList *dl, float x, float y, float w, float h) {
    if (!s_hero.id) return;
    const float aspect = w / h;
    ImVec2 uv0(0, 0), uv1(1, 1);
    const float hero_aspect = (float)s_hero.w / (float)s_hero.h;
    if (hero_aspect > aspect) {
        const float cut = (1.0f - aspect / hero_aspect) * 0.5f;
        uv0.x = cut;
        uv1.x = 1.0f - cut;
    } else {
        uv1.y = hero_aspect / aspect;
    }
    dl->AddImage((ImTextureID)(intptr_t)s_hero.id, sv(x, y), sv(x + w, y + h), uv0, uv1);
}

// The logo (2:1) with a drop shadow
void draw_logo(ImDrawList *dl, float x, float y, float w) {
    if (!s_logo.id) return;
    const ImTextureID tex = (ImTextureID)(intptr_t)s_logo.id;
    const float h = w * 0.5f;
    for (int i = 1; i <= 3; ++i) {
        dl->AddImage(tex, sv(x + i, y + i * 1.5f), sv(x + w + i, y + h + i * 1.5f),
                     ImVec2(0, 0), ImVec2(1, 1), IM_COL32(0, 0, 0, 90));
    }
    dl->AddImage(tex, sv(x, y), sv(x + w, y + h));
}

// Text with the drop shadow the artwork needs, centred on cx (layout coordinates)
void shadow_text_centered(ImDrawList *dl, float cx, float y, const char *text) {
    const ImVec2 sz = ImGui::CalcTextSize(text);
    const ImVec2 pos((float)(int)(sf(cx) - sz.x * 0.5f), (float)(int)sf(y));
    const float off = sf(1.0f);
    dl->AddText(ImVec2(pos.x + off, pos.y + off), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(pos, IM_COL32(255, 255, 255, 255), text);
}

// A flat button at a fixed place of the window
bool flat_button(const char *label, float x, float y, float w, float h, bool enabled) {
    ImGui::SetCursorPos(sv(x, y));
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::Button(label, sv(w, h));
    ImGui::EndDisabled();
    return pressed && enabled;
}

// Settings tabs: grey buttons, only the active one dark with a lighter frame
bool tab_button(const char *label, float x, float y, float w, float h, bool active) {
    ImGui::SetCursorPos(sv(x, y));
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(0.07f, 0.07f, 0.07f, 1) : ImVec4(0.243f, 0.243f, 0.243f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(0.07f, 0.07f, 0.07f, 1) : ImVec4(0.29f, 0.29f, 0.29f, 1));
    ImGui::PushStyleColor(ImGuiCol_Border, active ? ImVec4(0.47f, 0.47f, 0.47f, 1) : ImVec4(0.36f, 0.36f, 0.36f, 1));
    const bool pressed = ImGui::Button(label, sv(w, h));
    ImGui::PopStyleColor(3);
    return pressed;
}
