#include "potion_counter.h"

#include <cstring>
#include <initializer_list>

/* The potion button already carries the count as its text; the stealth walk button becomes the flask beside it */
static const char *const COUNT_TAG = "Controls.Potion";
static const char *const ICON_TAG = "Controls.RS_RT";

/* HUDElement fields (see also hud_tree.h) */
static constexpr uint32_t EL_FLAGS = 0x04;
static constexpr uint32_t EL_RECT = 0x08;        // float x, y, width, height
static constexpr uint32_t EL_ANCHOR = 0x1C;      // uint8 horizontal, vertical
static constexpr uint32_t EL_TEXT_BYTES = 0x30;  // length of the text including its terminator
static constexpr uint32_t EL_TEXT = 0x34;        // char *
static constexpr uint32_t EL_IMAGE_COLOR = 0x58; // alpha in the low byte, 0x7F is neutral for the other channels
static constexpr uint32_t EL_TEXT_COLOR = 0x5C;
static constexpr uint32_t EL_IMAGE_UV = 0x68;    // float u, v, width, height
static constexpr uint32_t EL_TEXT_ALIGN = 0x7C;
static constexpr uint32_t EL_TEXT_LAYOUT = 0x88; // float height (relative to the element), x offset, y offset
static constexpr uint32_t EL_SIZE = 0x94;

static constexpr uint8_t ANCHOR_FAR = 2; // right edge horizontally, centre vertically
static constexpr uint32_t ALIGN_RIGHT = 2;
static constexpr uint32_t COLOR_OPAQUE = 0x7F7F7FFFu;
static constexpr uint32_t COLOR_INVISIBLE = 0x7F7F7F00u;

/*
 * Layout. Positions run from -1 to 1 across the screen (y upwards) and sizes are in half screen heights. The coin
 * counter's row is centred 0.058 screen heights below the top edge and is 0.1 high; this row sits directly under it.
 */
static constexpr float ROW_Y = 0.684f;
static constexpr float ICON_MARGIN = 0.0365f;   // from the right edge, in screen heights: centred under the coin
static constexpr float ICON_WIDTH = 0.0957f, ICON_HEIGHT = 0.1667f;
static constexpr float COUNT_MARGIN = 0.125f;   // the number ends where the coin total ends
static constexpr float COUNT_WIDTH = 0.75f, COUNT_HEIGHT = 0.2f, COUNT_TEXT_HEIGHT = 0.9f;

/* The red flask in UI_mainmenu_store_hud (1024x1024), the sprite sheet both buttons already draw from */
static constexpr float FLASK_UV[4] = { 611 / 1024.0f, 861 / 1024.0f, 27 / 1024.0f, 47 / 1024.0f };

bool potion_counter_owns(const char *tag) {
    return strcmp(tag, COUNT_TAG) == 0 || strcmp(tag, ICON_TAG) == 0;
}

template <typename T>
static void write_field(elf32_image_t *img, uint32_t element, uint32_t offset, const T &value) {
    memcpy(img->mem + element + offset, &value, sizeof(value));
}

static void place(elf32_image_t *img, uint32_t element, float right_margin, float width, float height, float aspect) {
    const float rect[4] = { 1.0f - 2.0f * right_margin / aspect, ROW_Y, width, height };
    write_field(img, element, EL_RECT, rect);
    img->mem[element + EL_ANCHOR] = ANCHOR_FAR;
    img->mem[element + EL_ANCHOR + 1] = ANCHOR_FAR;
}

/* The button's text is "\n\nX5", laid out to sit under the touch button: keep just the number, like the coin total */
static void keep_only_the_number(elf32_image_t *img, uint32_t element) {
    const uint32_t text = guest_u32(img, element + EL_TEXT);
    const uint32_t bytes = guest_u32(img, element + EL_TEXT_BYTES);
    if (!text || bytes < 2 || bytes > 64 || (uint64_t)text + bytes > img->mem_size) return;

    char *s = (char*)img->mem + text;
    uint32_t skip = 0;
    while (skip < bytes - 1 && (s[skip] < '0' || s[skip] > '9')) ++skip;
    if (skip == 0 || skip == bytes - 1) return; // already a bare number, or no number at all

    const uint32_t remaining = bytes - skip;
    memmove(s, s + skip, remaining);
    write_field(img, element, EL_TEXT_BYTES, remaining);
}

void potion_counter_apply(elf32_image_t *img, const HudTree &tree, float screen_aspect) {
    static HudTree s_seen;
    static uint32_t s_count = 0, s_icon = 0;
    static uint32_t s_retry_frames = 0;

    // The controls are added to the HUD after the level starts, so keep looking (not on every frame)
    const bool changed = tree != s_seen;
    const bool retry = (!s_count || !s_icon) && (++s_retry_frames % 30) == 0;
    if (changed || retry) {
        s_seen = tree;
        s_count = s_icon = 0;
        hud_tree_for_each(img, tree, [img](const char *tag, uint32_t element) {
            if (!hud_element_valid(img, element, EL_SIZE)) return true;
            if (strcmp(tag, COUNT_TAG) == 0) s_count = element;
            else if (strcmp(tag, ICON_TAG) == 0) s_icon = element;
            return !s_count || !s_icon;
        });
    }

    if (!s_count || !s_icon || screen_aspect <= 0.0f) {
        // Without both there is no counter: hide whichever exists, like the other touch buttons
        for (uint32_t element : { s_count, s_icon }) {
            if (!element) continue;
            const uint32_t flags = guest_u32(img, element + EL_FLAGS) & ~(HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE);
            write_field(img, element, EL_FLAGS, flags);
        }
        return;
    }

    // Neither can be clicked. The game decides whether the potion button is visible; the flask follows it.
    const uint32_t count_flags = guest_u32(img, s_count + EL_FLAGS) & ~HUD_FLAG_ACTIVE;
    const uint32_t icon_flags = (guest_u32(img, s_icon + EL_FLAGS) & ~(HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE)) |
                                (count_flags & HUD_FLAG_VISIBLE);
    write_field(img, s_count, EL_FLAGS, count_flags);
    write_field(img, s_icon, EL_FLAGS, icon_flags);

    // Written every frame: the game's button animations change the images and colours
    const float text_layout[3] = { COUNT_TEXT_HEIGHT, 0.0f, 0.0f };
    place(img, s_count, COUNT_MARGIN, COUNT_WIDTH, COUNT_HEIGHT, screen_aspect);
    write_field(img, s_count, EL_IMAGE_COLOR, COLOR_INVISIBLE);
    write_field(img, s_count, EL_TEXT_COLOR, COLOR_OPAQUE);
    write_field(img, s_count, EL_TEXT_ALIGN, ALIGN_RIGHT);
    write_field(img, s_count, EL_TEXT_LAYOUT, text_layout);
    keep_only_the_number(img, s_count);

    place(img, s_icon, ICON_MARGIN, ICON_WIDTH, ICON_HEIGHT, screen_aspect);
    write_field(img, s_icon, EL_IMAGE_COLOR, COLOR_OPAQUE);
    write_field(img, s_icon, EL_IMAGE_UV, FLASK_UV);
}
