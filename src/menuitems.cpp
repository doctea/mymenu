#ifdef ENABLE_SCREEN

#include "menuitems.h"

#ifdef MENU_ITEM_ARENA
MenuItemArena *menu_item_arena = nullptr;
#endif

const char *fired_message = "Fired %s";
const char *sure_message = "Sure ???";
const char *set_message = "Set %s to %s (%i)";
const char *label_on    = "On";
const char *label_off   = "Off";

char *get_redraw_policies_description(MenuItem_RedrawPolicy policy) {
    static char description[256];
    description[0] = '\0';
    if (policy == REDRAW_NEVER) {
        strcat(description, "Never");
    } else {
        if (policy & REDRAW_ALWAYS) strcat(description, "REDRAW_ALWAYS ");
        if (policy & REDRAW_ON_SELECTION) strcat(description, "REDRAW_ON_SELECTION ");
        if (policy & REDRAW_ON_DESELECTION) strcat(description, "REDRAW_ON_DESELECTION ");
        if (policy & REDRAW_ON_OPEN) strcat(description, "REDRAW_ON_OPEN ");
        if (policy & REDRAW_ON_CLOSE) strcat(description, "REDRAW_ON_CLOSE ");
        if (policy & REDRAW_ON_BPM_CLOCK_CHANGE) strcat(description, "REDRAW_ON_BPM_CLOCK_CHANGE ");
        if (policy & REDRAW_ON_TICK) strcat(description, "REDRAW_ON_TICK ");
        if (policy & REDRAW_ON_CUSTOM) strcat(description, "REDRAW_ON_CUSTOM ");
    }
    return description;
}


// called when this menuitem is added to menu
void MenuItem::on_add() {
    //Debug_printf(F("MenuItem#on_add in %s\n"), this->label);
    menu_c_max = tft->get_c_max();
}    
void MenuItem::update_label(const char *new_label) {
    //Debug_printf("%s#update_label('%s')\n", this->label, new_label);
    strncpy(this->label, new_label, MAX_LABEL_LENGTH);
    this->label[MAX_LABEL_LENGTH - 1] = '\0';
    this->label_len = strlen(this->label);
    invalidate_render_cache();
}
void MenuItem::invalidate_render_cache() {
    cached_label_textsize = -1;
    cached_label_width_px = 0;
}
int MenuItem::get_textsize_for_label(uint16_t max_width_px) {
    if (cached_label_textsize >= 0 && cached_label_width_px == max_width_px) {
        return cached_label_textsize;
    }

    const int text_size = tft->get_textsize_for_width(label, max_width_px);
    cached_label_textsize = (int8_t)text_size;
    cached_label_width_px = max_width_px;
    return text_size;
}
MenuItem *MenuItem::set_default_colours(uint16_t fg, uint16_t bg) {
    this->default_fg = fg;
    this->default_bg = bg;
    return this;
}
int MenuItem::renderValue(bool selected, bool opened, uint16_t max_character_width) {
    //tft->printf("%s [s:%i o:%i]", label, (int)selected, (int)opened);
    colours(selected);
    //tft->setTextSize((strlen(label) < max_character_width/2) ? 2 : 1 );
    const uint16_t max_width_px = max_character_width * tft->characterWidth();
    tft->setTextSize(get_textsize_for_label(max_width_px));
    tft->println(label);
    return tft->getCursorY();
}
void MenuItem::colours(bool inverted) {
    colours(inverted, /*tft->WHITE*/this->default_fg, this->default_bg);
}
void MenuItem::colours(bool inverted, uint16_t fg) {
    colours(inverted, fg, this->default_bg);
}
void MenuItem::colours(bool inverted, uint16_t fg, uint16_t bg) {
    if (!inverted) {
        tft->setTextColor(fg, bg);
    } else {
        //Serial.printf("%s selected, setting colours %02x, %02x\n", label, bg, fg);
        tft->setTextColor(bg, fg) ;//ST77XX_BLACK, ST77XX_WHITE);
    }
}
bool MenuItem::action_opened() {
    return true;
}
bool MenuItem::button_select() {
    return flags.go_back_on_select;
}
bool MenuItem::button_select_released() {
    return false;
}
bool MenuItem::button_back() {
    return false;
}
// Select defaults to a contextual "Go to" when the item offers one (menu_jump.h)
bool MenuItem::button_right() {
    return menu_jump_to(this->get_jump_link(true));
}
bool MenuItem::button_right_unopened() {
    return menu_jump_to(this->get_jump_link(false));
}
bool MenuItem::knob_left() {
    return false;
}
bool MenuItem::knob_right() {
    return false;
}
bool MenuItem::allow_takeover() {
    return false;
}
bool MenuItem::is_selectable () {
    return this->flags.selectable;
}
int MenuItem::display(Coord pos, bool selected, bool opened) {
    //Serial.printf("MenuItem display()")
    //tft_print("hello?");
    //char state[10];
    //if (selected) sprintf(state,"Sel");
    //if (opened) sprintf(&state[3]," Open");
    //sprintf(state,"%s%s",selected?'Sel':'   ', opened?'Ope':'   ');
    // display this item however that may be
    //tft->fillRect(random(20), random(20), random(20), random(20), C_WHITE);
    //Serial.printf("MenuItem: base display for %s at (%i,%i) [s:%i o:%i]\n", label, tft->getCursorX(), tft->getCursorY(), selected, opened);
    tft->setTextSize(0);
    tft->setCursor(pos.x,pos.y);
    //tft->setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    colours(selected);
    //tft->printf("%s [s:%i o:%i]", label, (int)selected, (int)opened);
    this->renderValue(selected, opened, MENU_C_MAX);
    this->tft->println();
    //return (tft->getTextSizeY() * 8) + 2;
    return tft->getCursorY();
}
int MenuItem::header(const char *text, Coord pos, bool selected, bool opened, int textSize, unsigned int text_len) {
    if (!this->flags.show_header) return pos.y;

    tft->drawLine(pos.x, pos.y, tft->width(), pos.y, this->default_fg);
    pos.y+=2;
    tft->setCursor(pos.x, pos.y);
    colours(selected, this->default_fg, this->default_bg);
    tft->setTextSize(textSize);
    if (opened) {
        //tft->print(">>>");
        //tft->printf((char*)"%-19s",(char*)text);   // \n not needed as reaching to edge
        tft->printf((char*)tft->get_header_open_format(), (char*)text);
    } else if (selected) {
        //tft->printf((char*)"%-22s",(char*)text);   // \n not needed as reaching to edge
        tft->printf((char*)tft->get_header_selected_format(), (char*)text);
        //tft->println();
    } else {
        tft->printf((char*)tft->get_header_format(), (char*)text);
    }
    colours(false);
    //return (tft->getTextSize()+1)*6;
    /*if (tft->getCursorY() <= pos.y) {
        // we havent had enough characters to move down a line, so force one
        tft->println();
    }*/
    tft->setCursor(0, tft->getCursorY()+2);
    return tft->getCursorY(); // + 2;
}

int FixedSizeMenuItem::renderValue(bool selected, bool opened, uint16_t max_character_width) {
    //tft->printf("%s [s:%i o:%i]", label, (int)selected, (int)opened);
    colours(selected);
    //tft->setTextSize((strlen(label) < max_character_width/2) ? 2 : 1 );
    //tft->setTextSize(tft->get_textsize_for_width(label, max_character_width*tft->characterWidth()));
    tft->setTextSize(this->fixed_size);
    tft->println(label);
    return tft->getCursorY();
}

int SeparatorMenuItem::header(const char *text, Coord pos, bool selected, bool opened, int textSize, unsigned int text_len) {
    if (!this->flags.show_header) return pos.y;

    tft->setTextSize(textSize);
    colours(false, this->default_fg, this->default_bg);

    int end_x = 0;  // only used if draw_lines is true
    const unsigned int label_width = (text_len != (unsigned int)-1) ? text_len : strlen(text);

    if (this->draw_lines) {
        tft->setCursor(pos.x, pos.y+1);

        end_x = (tft->width() - (tft->currentCharacterWidth() * label_width)) - 4;
        tft->drawLine(0, pos.y,   end_x, pos.y,   this->default_fg);
        tft->drawLine(0, pos.y+2, end_x, pos.y+2, this->default_fg);
        tft->drawLine(0, pos.y+4, end_x, pos.y+4, this->default_fg);

        tft->setCursor(end_x+4, pos.y);
    }
    bool wasTextWrap = tft->isTextWrap();
    tft->setTextWrap(false);
    tft->printf((char*)tft->get_header_format(), (char*)text);
    tft->println();
    tft->setTextWrap(wasTextWrap);
    // have to draw this after the text for some reason, otherwise it doesn't get drawn/gets wiped out??
    if (this->draw_lines) {
        tft->drawLine(0, pos.y+6, end_x, pos.y+6, this->default_fg);
        tft->setCursor(0, tft->getCursorY()+2);
    }
    colours(false);

    return tft->getCursorY();
}

int SeparatorMenuItem::display(Coord pos, bool selected, bool opened) {
    tft->drawLine(pos.x, pos.y, tft->width(), pos.y, this->default_fg);
    pos.y += 2;
    
    /*int old_y = pos.y;*/
    pos.y = header(label, pos, selected, opened, this->textSize, this->label_len);
    /*if (old_y==pos.y) /{
        pos.y += tft->getRowHeight(); // force display down a lne
    }*/

    return pos.y;
}

// take two strings and add them together into a formatted menu line with the second item right-justified
// todo: this really should live elsewhere, e.g., in a common menu utilities header
void format_menu_line(
    char* out, size_t out_size,
    const char* label,
    const char* button_text,
    const char* fmt_string
) {

    if (out == nullptr || out_size == 0) return;

    // Build prefix: " label: "
    char prefix[64];
    snprintf(prefix, sizeof(prefix), fmt_string, label != nullptr ? label : "");
    if (button_text == nullptr) button_text = "";

    // Line is MENU_C_MAX columns wide, but never more than the caller's buffer holds.
    // (This used to ignore out_size and always write ~MENU_C_MAX+ chars, which overran
    // any smaller buffer.)
    size_t width = MENU_C_MAX;
    if (width > out_size - 1) width = out_size - 1;

    size_t prefix_len = strlen(prefix);
    if (prefix_len >= width) {
        // no room for the button text
        memcpy(out, prefix, width);
        out[width] = '\0';
        return;
    }

    // right-justify the button text in the remaining field; truncate it if it doesn't fit
    const size_t field_width = width - prefix_len;
    size_t btn_len = strlen(button_text);
    if (btn_len > field_width) btn_len = field_width;
    const size_t pad = field_width - btn_len;

    memcpy(out, prefix, prefix_len);
    memset(out + prefix_len, ' ', pad);
    memcpy(out + prefix_len + pad, button_text, btn_len);
    out[prefix_len + pad + btn_len] = '\0';
}

#endif