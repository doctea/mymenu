#pragma once

#include "menuitems.h"

struct SelectorTakeoverOverlaySpec {
    const char *title = nullptr;
    const char *subtitle = nullptr;
    const char *value = nullptr;
    const char *left_hint = nullptr;
    const char *right_hint = nullptr;

    uint16_t frame_colour = C_WHITE;
    uint16_t title_fg = BLACK;
    uint16_t value_fg = C_WHITE;
    uint16_t subtitle_fg = C_WHITE;
    uint16_t left_hint_fg = C_WHITE;
    uint16_t right_hint_fg = C_WHITE;

    int box_padding = 2;            // vertical gap between sections (at least 3px)
    int min_box_h = 26;
    int subtitle_top_gap = 3;       // gap between the title bar and the subtitle
    // text sizes scale the font: 0 and 1 are both 1x, 2 is 2x, 3 is 3x
    int max_title_text_size = 2;
    int max_value_text_size = 3;
    int max_subtitle_text_size = 2;

    bool has_extra = false;
    int extra_height = 0;
    // Raw function pointer + userdata: zero heap allocation per frame (unlike vl::Func which heap-allocates the invoker on every assignment).
    void (*draw_extra_fn)(void *userdata, DisplayTranslator *tft, int x, int y, int max_width, int max_height) = nullptr;
    void *draw_extra_userdata = nullptr;

    // Output fields — written by menu_draw_selector_takeover_overlay() so the caller can
    // cheaply obtain the precise box bounds for a minimal dirty-region DMA push.
    int out_box_y = 0;
    int out_box_bottom = 0;
};

// Text measuring for popups, from the classic 6x8 font cell that every display translator uses.
// Not getSingleRowHeight(): some translators leave it at the base class's 1.
// The font draws sizes 0 and 1 both at 1x, 2 at 2x, and so on.
inline int menu_text_scale(DisplayTranslator *tft, int text_size) {
    const int scale = text_size + (int)tft->default_textsize;
    if (scale < 1) return 1;

    return scale;
}

inline int menu_text_pixel_height(DisplayTranslator *tft, int text_size) {
    const int cell_h = tft->characterWidth() * 8 / 6;
    return cell_h * menu_text_scale(tft, text_size);
}

inline int menu_text_pixel_width(DisplayTranslator *tft, const char *txt, int text_size) {
    return strlen(txt) * tft->characterWidth() * menu_text_scale(tft, text_size);
}

// the largest text size, up to max_text_size, at which txt fits in pixel_width
inline uint8_t menu_fit_text_size(DisplayTranslator *tft, const char *txt, int pixel_width, uint8_t max_text_size) {
    if (txt==nullptr || txt[0]=='\0') return 0;

    uint8_t text_size = tft->get_textsize_for_width(txt, pixel_width);
    if (text_size > max_text_size)
        text_size = max_text_size;
    return text_size;
}

// draws txt at text_size, centred horizontally on center_x, with its top at top_y
inline void menu_draw_text_centered_x(
    DisplayTranslator *tft,
    const char *txt,
    int center_x,
    int top_y,
    uint8_t text_size,
    uint16_t fg,
    uint16_t bg
) {
    if (tft==nullptr || txt==nullptr || txt[0]=='\0')
        return;

    tft->setTextSize(text_size);
    tft->setCursor(center_x - (menu_text_pixel_width(tft, txt, text_size) / 2), top_y);
    tft->setTextColor(fg, bg);
    tft->print(txt);

    tft->setCursor(0, top_y + menu_text_pixel_height(tft, text_size));
}

inline void menu_draw_centered_text(
    DisplayTranslator *tft,
    const char *txt,
    int center_x,
    int center_y,
    int pixel_width,
    uint16_t fg,
    uint16_t bg,
    uint8_t max_text_size
) {
    if (tft==nullptr || txt==nullptr || txt[0]=='\0')
        return;

    const uint8_t text_size = menu_fit_text_size(tft, txt, pixel_width, max_text_size);
    const int top_y = center_y - (menu_text_pixel_height(tft, text_size) / 2);
    menu_draw_text_centered_x(tft, txt, center_x, top_y, text_size, fg, bg);
}

// top of a popup box: just below the row it was opened from, or pushed up so it fits on screen
inline int menu_place_overlay_box_y(DisplayTranslator *tft, Coord pos, int box_h) {
    const int max_box_y = max(2, tft->height() - box_h - 2);
    const int anchor_y = pos.y + tft->getRowHeight() + 2;
    return constrain(anchor_y, 2, max_box_y);
}

inline int menu_draw_selector_takeover_overlay(
    DisplayTranslator *tft,
    Coord pos,
    SelectorTakeoverOverlaySpec &spec
) {
    if (tft==nullptr)
        return pos.y;

    const bool has_subtitle = spec.subtitle!=nullptr && spec.subtitle[0]!='\0';
    const bool has_extra = spec.has_extra && spec.draw_extra_fn!=nullptr && spec.extra_height > 0;
    const int screen_w = tft->width();
    const int screen_h = tft->height();
    const int margin_x = max(3, screen_w / 16);
    const int box_w = screen_w - (margin_x * 2);
    const int title_pad = 2;    // above and below the title text, inside the bar
    const int gap = max(3, spec.box_padding);

    // the largest size at which each text fits the box's width
    const uint8_t title_size = menu_fit_text_size(tft, spec.title, box_w - 6, spec.max_title_text_size);
    const uint8_t subtitle_size = menu_fit_text_size(tft, spec.subtitle, box_w - 6, spec.max_subtitle_text_size);
    const uint8_t value_size = menu_fit_text_size(tft, spec.value, box_w - 10, spec.max_value_text_size);

    // slots are sized for the largest allowed text, so the box keeps a steady height while
    // scrolling (a shrinking box would leave old pixels behind); smaller text is centred in its slot
    const int title_h = menu_text_pixel_height(tft, spec.max_title_text_size) + (title_pad * 2);
    int subtitle_h = 0;
    if (has_subtitle)
        subtitle_h = menu_text_pixel_height(tft, spec.max_subtitle_text_size);
    const int value_h = menu_text_pixel_height(tft, spec.max_value_text_size);
    const int hints_h = menu_text_pixel_height(tft, 0);

    // stack the sections top to bottom: title bar, subtitle, value, extra, hints
    int content_h = 1 + title_h + max(gap, spec.subtitle_top_gap);
    if (has_subtitle)
        content_h += subtitle_h + gap;
    content_h += value_h + gap;
    if (has_extra)
        content_h += spec.extra_height + gap;
    content_h += hints_h + gap + 1;

    const int box_h = constrain(content_h, spec.min_box_h, max(spec.min_box_h, screen_h - 4));
    const int box_y = menu_place_overlay_box_y(tft, pos, box_h);
    const int box_x = (screen_w - box_w) / 2;

    const int center_x = box_x + (box_w / 2);
    // hints sit on the bottom edge, so any height added by min_box_h goes above them
    const int hints_y = box_y + box_h - 1 - gap - hints_h;

    tft->fillRect(box_x, box_y, box_w, box_h, BLACK);
    tft->drawRect(box_x, box_y, box_w, box_h, spec.frame_colour);
    tft->fillRect(box_x + 1, box_y + 1, box_w - 2, title_h, spec.frame_colour);

    menu_draw_text_centered_x(
        tft,
        spec.title,
        center_x,
        box_y + 1 + ((title_h - menu_text_pixel_height(tft, title_size)) / 2),
        title_size,
        spec.title_fg,
        spec.frame_colour
    );

    int y = box_y + 1 + title_h + max(gap, spec.subtitle_top_gap);
    if (has_subtitle) {
        menu_draw_text_centered_x(
            tft,
            spec.subtitle,
            center_x,
            y + ((subtitle_h - menu_text_pixel_height(tft, subtitle_size)) / 2),
            subtitle_size,
            spec.subtitle_fg,
            BLACK
        );
        y += subtitle_h + gap;
    }

    menu_draw_text_centered_x(
        tft,
        spec.value,
        center_x,
        y + ((value_h - menu_text_pixel_height(tft, value_size)) / 2),
        value_size,
        spec.value_fg,
        BLACK
    );
    y += value_h + gap;

    if (has_extra)
        spec.draw_extra_fn(spec.draw_extra_userdata, tft, box_x + 4, y, box_w - 8, spec.extra_height);

    tft->setTextSize(0);
    tft->setTextColor(spec.left_hint_fg, BLACK);
    tft->setCursor(box_x + 4, hints_y);
    tft->print(spec.left_hint!=nullptr ? spec.left_hint : "");

    const char *right_hint = spec.right_hint!=nullptr ? spec.right_hint : "";
    const int right_text_w = strlen(right_hint) * tft->currentCharacterWidth();
    tft->setTextColor(spec.right_hint_fg, BLACK);
    tft->setCursor((box_x + box_w - 4) - right_text_w, hints_y);
    tft->print(right_hint);

    tft->setCursor(0, box_y + box_h + 1);
    // Write precise box bounds into the spec so the caller can constrain its dirty region.
    spec.out_box_y      = box_y;
    spec.out_box_bottom = box_y + box_h;
    return tft->getCursorY();
}

// A selector popup that shows the previous, current and next choices as a short vertical list:
// the current row is framed and large, the neighbours above and below are small and dimmed.
struct SelectorCarouselOverlaySpec {
    const char *title = nullptr;
    // labels for the previous, current and next rows; a nullptr label leaves that row empty
    const char *labels[3] = { nullptr, nullptr, nullptr };
    uint16_t label_fg[3] = { C_WHITE, C_WHITE, C_WHITE };

    uint16_t frame_colour = C_WHITE;
    uint16_t title_fg = BLACK;
    uint16_t current_frame_colour = C_WHITE;

    // text sizes scale the font: 0 and 1 are both 1x, 2 is 2x, 3 is 3x
    int max_title_text_size = 2;
    int max_current_text_size = 2;
    int neighbour_preview_h = 14;
    int current_preview_h = 32;
    int gap = 3;

    // optional: draws a preview (eg a graph) for the row at offset -1, 0 or +1
    // Raw function pointer + userdata: zero heap allocation per frame.
    void (*draw_preview_fn)(
        void *userdata,
        DisplayTranslator *tft,
        int offset,
        int x,
        int y,
        int width,
        int height,
        bool dimmed
    ) = nullptr;
    void *draw_preview_userdata = nullptr;

    // Output fields: the box bounds, for a minimal dirty-region push
    int out_box_y = 0;
    int out_box_bottom = 0;
};

// prints label at size 0 from (x, y), cut short to fit pixel_width
inline void menu_print_clipped_label(DisplayTranslator *tft, const char *label, int x, int y, int pixel_width, uint16_t fg) {
    char clipped[MENU_C_MAX];
    const int max_chars = pixel_width / menu_text_pixel_width(tft, "W", 0);
    snprintf(clipped, sizeof(clipped), "%.*s", max(0, max_chars), label);

    tft->setTextSize(0);
    tft->setTextColor(fg, BLACK);
    tft->setCursor(x, y);
    tft->print(clipped);
}

// one dimmed neighbour row (offset -1 or +1): small label, then a small preview
inline void menu_draw_carousel_neighbour_row(
    DisplayTranslator *tft,
    SelectorCarouselOverlaySpec &spec,
    int offset,
    int x,
    int y,
    int width
) {
    const char *label = spec.labels[offset + 1];
    if (label==nullptr) return;

    menu_print_clipped_label(tft, label, x, y, width, spec.label_fg[offset + 1]);

    if (spec.draw_preview_fn==nullptr) return;

    spec.draw_preview_fn(
        spec.draw_preview_userdata,
        tft,
        offset,
        x,
        y + menu_text_pixel_height(tft, 0) + 1,
        width,
        spec.neighbour_preview_h,
        true
    );
}

inline int menu_draw_selector_carousel_overlay(
    DisplayTranslator *tft,
    Coord pos,
    SelectorCarouselOverlaySpec &spec
) {
    if (tft==nullptr)
        return pos.y;

    const int screen_w = tft->width();
    const int margin_x = max(3, screen_w / 16);
    const int box_w = screen_w - (margin_x * 2);
    const int box_x = (screen_w - box_w) / 2;
    const int center_x = box_x + (box_w / 2);
    const int content_x = box_x + 4;
    const int content_w = box_w - 8;
    const int title_pad = 2;    // above and below the title text, inside the bar
    const int inner_pad = 2;    // inside the current row's frame
    const int frame_lines = 2;  // the current row's frame, top and bottom
    const int gap = max(1, spec.gap);
    const bool has_preview = spec.draw_preview_fn!=nullptr;

    // heights depend only on the spec, never on the labels, so the box keeps
    // a steady size while scrolling (a shrinking box would leave old pixels behind)
    const int title_h = menu_text_pixel_height(tft, spec.max_title_text_size) + (title_pad * 2);
    int neighbour_h = menu_text_pixel_height(tft, 0);
    if (has_preview)
        neighbour_h += 1 + spec.neighbour_preview_h;
    const int current_label_h = menu_text_pixel_height(tft, spec.max_current_text_size);
    int current_h = frame_lines + (inner_pad * 2) + current_label_h;
    if (has_preview)
        current_h += inner_pad + spec.current_preview_h;

    const int box_h = 1 + title_h
        + gap + neighbour_h
        + gap + current_h
        + gap + neighbour_h
        + gap + 1;
    const int box_y = menu_place_overlay_box_y(tft, pos, box_h);

    tft->fillRect(box_x, box_y, box_w, box_h, BLACK);
    tft->drawRect(box_x, box_y, box_w, box_h, spec.frame_colour);
    tft->fillRect(box_x + 1, box_y + 1, box_w - 2, title_h, spec.frame_colour);

    const uint8_t title_size = menu_fit_text_size(tft, spec.title, box_w - 6, spec.max_title_text_size);
    menu_draw_text_centered_x(
        tft,
        spec.title,
        center_x,
        box_y + 1 + ((title_h - menu_text_pixel_height(tft, title_size)) / 2),
        title_size,
        spec.title_fg,
        spec.frame_colour
    );

    int y = box_y + 1 + title_h + gap;

    menu_draw_carousel_neighbour_row(tft, spec, -1, content_x, y, content_w);
    y += neighbour_h + gap;

    // current row: framed, large centred label, full-brightness preview
    tft->drawRect(box_x + 2, y, box_w - 4, current_h, spec.current_frame_colour);
    const char *current_label = spec.labels[1];
    const int label_top = y + 1 + inner_pad;
    if (current_label!=nullptr) {
        const uint8_t current_size = menu_fit_text_size(tft, current_label, content_w - 2, spec.max_current_text_size);
        if (menu_text_pixel_width(tft, current_label, current_size) > content_w) {
            // too long even at the smallest size
            menu_print_clipped_label(tft, current_label, content_x, label_top, content_w, spec.label_fg[1]);
        } else {
            menu_draw_text_centered_x(
                tft,
                current_label,
                center_x,
                label_top + ((current_label_h - menu_text_pixel_height(tft, current_size)) / 2),
                current_size,
                spec.label_fg[1],
                BLACK
            );
        }
    }
    if (has_preview) {
        spec.draw_preview_fn(
            spec.draw_preview_userdata,
            tft,
            0,
            content_x,
            label_top + current_label_h + inner_pad,
            content_w,
            spec.current_preview_h,
            false
        );
    }
    y += current_h + gap;

    menu_draw_carousel_neighbour_row(tft, spec, 1, content_x, y, content_w);

    tft->setTextSize(0);
    tft->setCursor(0, box_y + box_h + 1);
    spec.out_box_y      = box_y;
    spec.out_box_bottom = box_y + box_h;
    return tft->getCursorY();
}
