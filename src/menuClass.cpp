#ifdef ENABLE_SCREEN

#include "shared_debug.h"

#include "menu.h"
#include "menuitems.h"
#if ENABLE_MENU_FLASH
    #include "menu_flash_renderer.h"
#endif

#include <profiling.h>

#include <string>

bool debug_flag = false;

#define MAX_KNOB 1024

#ifndef CORE_TEENSY
    // if no FLASHMEM then we're probably not running on Teensy platform, so define it empty
    #ifndef FLASHMEM
        #define FLASHMEM
    #endif
    //#define F(x) { x }
#endif


#if ENABLE_MENU_CONTEXT_HELP
    // Note that something was drawn down to `bottom_y`; past tft->height() means it spilled
    // into the footer strip, so the footer must be repainted on top this frame.
    #define MENU_HELP_NOTE_BOTTOM(bottom_y) do { if ((bottom_y) > tft->height()) this->help_overdrawn = true; } while (0)

    // Monochrome primitive glyphs, one per physical input, sized to a textsize-0 row.
    // Drawn in a cell `cell_w` wide (one character plus a 1px gap).
    static void menu_help_draw_glyph(DisplayTranslator *tft, MenuHelpKey key, int x, int y, int row_h, uint16_t colour) {
        const int cy = y + (row_h / 2) - 1;    // vertical centre of the row
        switch (key) {
            case HELP_TURN:         // knob: ring with a pointer
                tft->drawRoundRect(x, cy - 3, 7, 7, 3, colour);
                tft->drawFastVLine(x + 3, cy - 3, 3, colour);
                break;
            case HELP_PUSH:         // pressed knob: solid dot
                tft->fillCircle(x + 3, cy, 3, colour);
                break;
            case HELP_BACK:         // left-pointing triangle
                for (int i = 0; i < 4; i++)
                    tft->drawFastVLine(x + 1 + i, cy - i, 2 * i + 1, colour);
                break;
            case HELP_BACK_HOLD:    // left triangle with a 'held' bar underneath
                for (int i = 0; i < 3; i++)
                    tft->drawFastVLine(x + 2 + i, cy - 1 - i, 2 * i + 1, colour);
                tft->drawFastHLine(x, cy + 3, 7, colour);
                break;
            case HELP_SELECT:       // right-pointing triangle
                for (int i = 0; i < 4; i++)
                    tft->drawFastVLine(x + 5 - i, cy - i, 2 * i + 1, colour);
                break;
            default:
                break;
        }
    }

    // print at most `max_chars` of `text` (no wrapping, no padding)
    static void menu_help_print_clipped(DisplayTranslator *tft, const char *text, int max_chars) {
        if (text == nullptr || max_chars <= 0) return;
        char buffer[MENU_HELP_NAME_MAX + MENU_HELP_CONTEXT_MAX + 4];
        const int limit = max_chars < (int)sizeof(buffer) - 1 ? max_chars : (int)sizeof(buffer) - 1;
        snprintf(buffer, (size_t)limit + 1, "%s", text);
        tft->print(buffer);
    }

    void Menu::draw_help_footer() {
        const int top = tft->height();          // usable bottom == footer top
        const int bottom = tft->full_height();
        const int width = tft->width();
        if (bottom <= top || width <= 0) return;

        // save drawing state that items rely on
        const int saved_x = tft->getCursorX(), saved_y = tft->getCursorY();
        const bool saved_wrap = tft->isTextWrap();
        const int saved_size = tft->getTextSize() - (int)tft->get_default_textsize();

        tft->setTextWrap(false);
        tft->setTextSize(0);    // footer is always textsize 0, whatever the last control used
        const int row_h = tft->getSingleRowHeight();
        const int char_w = tft->currentCharacterWidth() > 0 ? tft->currentCharacterWidth() : 6;
        const uint16_t dim = tft->halfbright_565(C_WHITE);

        tft->fillRect(0, top, width, bottom - top, BLACK);
        tft->drawFastHLine(0, top + 1, width, dim);

        // row 1: focused name (priority), then optional context in dim text
        const int row1_y = top + 3;
        const int columns = width / char_w;
        const MenuHelpSnapshot &snap = this->help_snapshot;
        const int name_len = (int)strlen(snap.name);   // builder always NUL-terminates
        const int name_chars = name_len < columns ? name_len : columns;
        tft->setTextColor(C_WHITE, BLACK);
        tft->setCursor(0, row1_y);
        menu_help_print_clipped(tft, snap.name, name_chars);
        const int context_room = columns - name_chars - 1;
        if (snap.context[0] != '\0' && context_room >= 3) {
            tft->setTextColor(dim, BLACK);
            tft->setCursor((name_chars + 1) * char_w, row1_y);
            menu_help_print_clipped(tft, snap.context, context_room);
        }

        // row 2: one group per physical input, at its configured anchor
        const int row2_y = row1_y + row_h + 1;
        const int glyph_w = 8;  // 7px glyph + 1px gap
        const int action_gap = 2;   // between two actions in the same group
        static const MenuHelpKey groups[3][2] = {
            { HELP_TURN,   HELP_PUSH },
            { HELP_BACK,   HELP_BACK_HOLD },
            { HELP_SELECT, HELP_KEY_COUNT },
        };
        bool group_shown[3] = { false, false, false };
        for (int g = 0; g < 3; g++)
            for (int k = 0; k < 2; k++)
                if (groups[g][k] != HELP_KEY_COUNT && snap.actions[groups[g][k]].shown)
                    group_shown[g] = help_anchor[g] >= 0;
        for (int g = 0; g < 3; g++) {
            if (!group_shown[g]) continue;
            const int x_start = (help_anchor[g] * width) / 100;
            // a group may run on into the next one when that has nothing to show
            int x_end = width;
            for (int n = g + 1; n < 3; n++) {
                if (group_shown[n]) { x_end = (help_anchor[n] * width) / 100; break; }
            }
            // lay actions out by their real verb lengths; only if the whole group doesn't
            // fit, trim the longest verb one character at a time
            int count = 0;
            int chars[2] = { 0, 0 };
            for (int k = 0; k < 2; k++) {
                const MenuHelpKey key = groups[g][k];
                if (key == HELP_KEY_COUNT || !snap.actions[key].shown) continue;
                chars[k] = (int)strlen(snap.actions[key].verb);
                count++;
            }
            const int room = (x_end - x_start - glyph_w * count - action_gap * (count - 1)) / char_w;
            while (chars[0] + chars[1] > room && (chars[0] > 1 || chars[1] > 1)) {
                if (chars[0] >= chars[1]) chars[0]--; else chars[1]--;
            }
            if (room < count) continue;     // not even one character each: skip the group
            int x = x_start;
            for (int k = 0; k < 2; k++) {
                const MenuHelpKey key = groups[g][k];
                if (key == HELP_KEY_COUNT || !snap.actions[key].shown) continue;
                menu_help_draw_glyph(tft, key, x, row2_y, row_h, dim);
                tft->setTextColor(C_WHITE, BLACK);
                tft->setCursor(x + glyph_w, row2_y);
                menu_help_print_clipped(tft, snap.actions[key].verb, chars[k]);
                x += glyph_w + chars[k] * char_w + action_gap;
            }
        }

        IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(top, bottom);)

        // restore
        tft->setTextColor(C_WHITE, BLACK);
        tft->setTextSize(saved_size > 0 ? saved_size : 0);
        tft->setTextWrap(saved_wrap);
        tft->setCursor(saved_x, saved_y);
    }
#else
    #define MENU_HELP_NOTE_BOTTOM(bottom_y) do { } while (0)
#endif

int Menu::display_pinned() {
    int y = tft->getCursorY();
    if (profile_enable) {
        tft->setTextSize(tft->default_textsize);
        const int row_h = tft->getRowHeight();
        const int profile_h = row_h + 3;
        tft->fillRect(0, y, tft->width(), profile_h, BLACK);
        tft->setCursor(0, y);
        Serial_println(profile_string);
        bool was_wrap = tft->isTextWrap();
        tft->setTextWrap(false);
        tft->printf(tft->get_message_format(), profile_string);
        tft->setTextWrap(was_wrap);

        int target_y = tft->getCursorY();
        if (target_y < y + row_h)
            target_y = y + row_h;
        y = target_y + 3;
    }

    if (pinned_panel!=nullptr) {
        #if MENU_PERF_PARTIAL_UPDATES
            pinned_panel->refresh_redraw_state();
            if (pinned_panel->should_redraw()) {
                //if (debug) { Serial.println("display()=> doing pinned_panel display"); Serial_flush(); }
                const int new_y = pinned_panel->display(Coord(0,y), false, false);
                pinned_panel->mark_drawn(new_y - y);
                y = new_y;
            } else {
                y += pinned_panel->get_cached_draw_height();
            }
        #else
            y = pinned_panel->display(Coord(0,y), false, false);
        #endif
    }

    return y;
}

// draw the menu display
int Menu::display() {
    PROFILE_SLOT(p_menu_display, "menu display()");
    PROFILE_SET_SPIKE_THRESHOLD(p_menu_display, 18000);
    PROFILE_SET_SPIKE_MODULO(p_menu_display, 96);  // last known tick at time of spike
    PROFILE_SCOPE(p_menu_display);
    bool debug = this->debug;

    // Snapshot the active overlay pointer BEFORE the items loop so the post-loop
    // close-transition check can detect that the overlay just closed this frame.
    this->prev_overlay_item_tracking = this->active_overlay_item;

    // early return if display isn't ready for writing (mostly used for dma checks)
    if (!this->tft->ready()) {
	    return 0;
    }
    #if ENABLE_MENU_CONTEXT_HELP
        this->help_overdrawn = false;
    #endif

    #if ENABLE_MENU_FLASH
        const uint32_t flash_now = millis();
        flash_messages.update(flash_now, menu_flash_visible_limit(tft, flash_content_top));
        const bool flash_repaint = flash_messages.take_repaint_needed();
        #if !MENU_PERF_PARTIAL_UPDATES
            (void)flash_repaint;
        #endif
    #endif

    static int frames_drawn = 0;
    static int frames_in_last_second = 0;
    static uint32_t current_second = 0, last_second = 0;

    if (profile_enable) {
        current_second = micros()/(1000*1000);
        if (current_second!=last_second) {
            frames_in_last_second = frames_drawn;
            frames_drawn = 0;
            last_second = current_second;
        }
    }

    //Serial.printf("display !");
    int y = 0;
    
    if (debug) { Serial_println("display()=> about to setTextColor()"); Serial_flush(); }
    tft->setTextColor(C_WHITE, BLACK);

    int currently_opened = selected_page->currently_opened;
    int currently_selected = selected_page->currently_selected;
    //if (debug) { Serial.printf("display()=> about to get the selected_page items.. "); Serial_flush(); }
    MenuItemList *items = selected_page->items;
    //if (debug) { Serial.printf("currently_opened = %i/%i, currently_selected = %i/%i..\n", currently_opened+1, selected_page->items->size(), currently_selected+1, selected_page->items->size()); Serial_flush(); }

    #if MENU_PERF_PARTIAL_UPDATES
        static page_t *last_selected_page = nullptr;
        static int last_selected_page_index_rendered = -1;
        static int last_opened_page_index_rendered = -2;
        static int last_currently_selected = -2;
        static int last_currently_opened = -2;
        const bool page_changed = (last_selected_page != selected_page);
        const bool page_index_changed = (last_selected_page_index_rendered != selected_page_index);
        const bool opened_page_changed = (last_opened_page_index_rendered != opened_page_index);
        const bool selection_changed = (last_currently_selected != currently_selected);
        const bool opened_changed = (last_currently_opened != currently_opened);
        last_selected_page = selected_page;
        last_selected_page_index_rendered = selected_page_index;
        last_opened_page_index_rendered = opened_page_index;

        // Consume the deferred-full-clear flag set by the overlay close-transition check last frame.
        const bool pending_full_clear = this->deferred_full_clear;
        this->deferred_full_clear = false;

        const bool is_takeover = is_item_opened() && items->get(currently_opened)->allow_takeover();
        // opened_changed is included because an item changing height (open/close) shifts all items
        // below it — those items must repaint at their new Y positions even if their content is stale.
        // pending_full_clear: overlay just closed last frame — do a full clear to erase stale pixels.
        const bool normal_full_clear = pending_full_clear || is_takeover || mode==DISPLAY_ONE || page_changed || page_index_changed || opened_page_changed || opened_changed || recalculate_bottoms;
        #if ENABLE_MENU_FLASH
            const bool requires_full_clear = normal_full_clear || flash_repaint;
        #else
            const bool requires_full_clear = normal_full_clear;
        #endif
        if (requires_full_clear) {
            #if ENABLE_MENU_FLASH
                if (flash_repaint)
                    tft->clear(true);
                else
                    tft->clear();
            #else
                tft->clear();
            #endif
            mark_message_dirty();
            if (pinned_panel!=nullptr) {
                pinned_panel->request_redraw();
            }
            // Clear persistent overlay state so a stale active_overlay_item is never used after
            // page/selection changes that would make the pointer meaningless.
            if (normal_full_clear) {
                this->close_overlay();
                this->active_overlay_box_y = 0;
                this->active_overlay_box_bottom = 0;
            }
            // Post PAGE_ENTER to all items on the incoming page
            for (auto* item : *items) {
                item->post_event(REDRAW_ON_PAGE_ENTER);
            }
        } else {
            // Post selection/deselection/open/close events to affected items
            if (selection_changed) {
                if (last_currently_selected >= 0 && last_currently_selected < (int)items->size())
                    items->get(last_currently_selected)->post_event(REDRAW_ON_DESELECTION);
                if (currently_selected >= 0 && currently_selected < (int)items->size())
                    items->get(currently_selected)->post_event(REDRAW_ON_SELECTION);
            }
            if (opened_changed) {
                if (last_currently_opened >= 0 && last_currently_opened < (int)items->size())
                    items->get(last_currently_opened)->post_event(REDRAW_ON_CLOSE);
                if (currently_opened >= 0 && currently_opened < (int)items->size())
                    items->get(currently_opened)->post_event(REDRAW_ON_OPEN);
            }
        }
        last_currently_selected = currently_selected;
        last_currently_opened = currently_opened;

        // Drain any pending timing/transport events into the current page's items.
        // These are accumulated by on_step() / on_beat() / on_bar() / on_bpm_clock_change()
        // between display() calls and delivered here so only visible items receive them.
        if (pending_page_events != REDRAW_NEVER) {
            for (auto* item : *items)
                item->post_event(pending_page_events);
            pending_page_events = REDRAW_NEVER;
        }

        // Initialize dirty region tracking for selective Y-range DMA push
        tft->reset_dirty_region();
        // After a full clear the entire framebuffer is black; seed dirty region so
        // everything gets pushed once, including sections that skip their own redraw check.
        if (requires_full_clear) {
            tft->set_dirty_region(0, tft->height());
        }
    #else
        #if ENABLE_MENU_FLASH
            if (flash_repaint)
                tft->clear(true);
            else
                tft->clear();
        #else
            tft->clear();
        #endif
        IF_MENU_PERF_PARTIAL_UPDATES(tft->reset_dirty_region();)
    #endif

    // now draw the menu
    //if (debug) { Serial.println("display()=> about to check display mode and branch.."); Serial_flush(); }
    if (is_item_opened() && items->get(currently_opened)->allow_takeover()) {
        //if (debug) { Serial.println("display()=> takeover branch"); Serial_flush(); }
        // takeover -- focus on this menu item only
        tft->setCursor(0, y);

        y = display_pinned();
        y = draw_message();
        // let the currently opened item take care of drawing all of the display
        //Serial.println("allow_takeover!");
        //if (debug) { Serial.printf("display()=> doing display of item %i\n", currently_opened); Serial_flush(); }
        //if (debug) { Serial.printf("display()=> got item to display '%s'\n", items->get(currently_opened)->label); Serial_flush(); }
        items->get(currently_opened)->display(Coord(0,y), true, true);
        //if (debug) { Serial.println("display()=> finished display\n"); Serial_flush(); }
        
        // Mark entire screen as dirty for takeover mode
        IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(0, tft->height());)
    } else if (mode==DISPLAY_ONE) {
        //if (debug) { Serial.println("display()=> DISPLAY_ONE branch"); Serial_flush(); }
        // for screens that can only display one option at a time
        // static int last_displayed = 0;
        // if (last_displayed!=currently_selected)
        //     tft->clear();
        tft->setCursor(0, y);

        y = display_pinned();

        tft->setCursor(0, y);
        
        //if (debug) { Serial.println("display()=> about to draw_message()"); Serial_flush(); }
        y = draw_message();

        if (currently_selected>=0 && currently_selected < (int)items->size()) {
            tft->setTextSize(0);
            items->get(currently_selected)->display(Coord(0,y), true, currently_opened==currently_selected);
            // last_displayed = currently_selected;
        }

        tft->setTextColor(C_WHITE, BLACK);
        while(tft->getCursorY() < tft->height())
            tft->println("");
        tft->println("");
        
        // Mark entire screen as dirty for DISPLAY_ONE mode
        IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(0, tft->height());)

    } else {
        //if (debug) { Serial.println("display()=> default branch"); Serial_flush(); }
        //static bool first_display = true;
        //static int *panel_bottom = nullptr;
        bool bottoms_computed = false;
        if (selected_page->panel_bottom == nullptr) {
            selected_page->panel_bottom = (int16_t*)CALLOC_FUNC(this->get_num_panels(), sizeof(int16_t));
            selected_page->item_height  = (int16_t*)CALLOC_FUNC(this->get_num_panels(), sizeof(int16_t));
        } else {
            // Lazily allocate item_height for pages that existed before this member was added.
            if (selected_page->item_height == nullptr)
                selected_page->item_height = (int16_t*)CALLOC_FUNC(this->get_num_panels(), sizeof(int16_t));
            if (!this->recalculate_bottoms) {
                bottoms_computed = true;
            } else {
                this->recalculate_bottoms = false;
                // Clear item_height so heights are re-measured from fresh on-screen renders.
                if (selected_page->item_height != nullptr)
                    memset(selected_page->item_height, 0, this->get_num_panels() * sizeof(int16_t));
            }
        }

        int16_t *panel_bottom = selected_page->panel_bottom;
        if (panel_bottom == nullptr) {
            return 0;
        }

        const int available_height = tft->height() - this->list_area_start_y;
        #ifdef ALT_MENU_POSITIONING
            const int start_adjustment = 0;
        #else
            const int start_adjustment = 2;
        #endif
        MenuViewportResult viewport = calculate_menu_viewport(
            items,
            selected_page->item_height,
            panel_bottom,
            currently_selected,
            available_height,
            this->list_area_start_y,
            tft->getSingleRowHeight() * 2,
            selected_page->scrollable,
            selected_page->anchor_to_separator,
            bottoms_computed,
            selected_page->visible_start_panel,
            selected_page->visible_section_start,
            true,
            screen_height_cutoff,
            start_adjustment
        );
        int start_panel = viewport.start;
        const int page_sep_idx = viewport.section_start;
        if (bottoms_computed) {
            selected_page->visible_start_panel = viewport.start;
            selected_page->visible_section_start = viewport.section_start;
        }

        #ifdef DEBUG_MENU_SCROLL
        if (bottoms_computed) {
            const int _n = (int)items->size();
            const int _avail = tft->height() - this->list_area_start_y;
            const int _cs_clamped = (currently_selected >= 0 && currently_selected < _n) ? currently_selected : 0;
            Serial_printf(
                "[SCROLL] cs=%d sp=%d sep=%d | avail=%d lasy=%d | pb[cs]=%d pb[N-1]=%d | ih[cs]=%d ih[N-1]=%d | n=%d\n",
                currently_selected, start_panel, page_sep_idx,
                _avail, this->list_area_start_y,
                (int)panel_bottom[_cs_clamped],
                _n > 0 ? (int)panel_bottom[_n - 1] : -1,
                (selected_page->item_height != nullptr) ? (int)selected_page->item_height[_cs_clamped] : -1,
                (selected_page->item_height != nullptr && _n > 0) ? (int)selected_page->item_height[_n - 1] : -1,
                _n
            );
        }
        #endif

        tft->setCursor(0,y);

        int pinned_start_y = y;
        #if MENU_PERF_PARTIAL_UPDATES
            // Peek at should_redraw() AFTER refresh so we know if display_pinned() will actually re-render
            if (pinned_panel != nullptr) pinned_panel->refresh_redraw_state();
            const bool pinned_did_redraw = (pinned_panel == nullptr) || pinned_panel->should_redraw();
        #else
            const bool pinned_did_redraw = true;
        #endif
        y = display_pinned();
        // Only mark dirty if pinned panel actually re-rendered
        if (pinned_did_redraw && y > pinned_start_y) {
            IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(pinned_start_y, y);)
        }
        tft->setCursor(0, y);
        
        //if (debug) { Debug_println(F("display()=> about to draw_message()")); Serial_flush(); }
        int msg_start_y = y;
        #if MENU_PERF_PARTIAL_UPDATES
            const bool msg_did_redraw = should_redraw_message_row();
        #else
            const bool msg_did_redraw = true;
        #endif

        // todo: check whether this new_y stuff has any effect, remove if not
        int new_y = draw_message();
        if (new_y==y)
            tft->println(); // force dropping a line if draw_message hasn't for some reason (needed to get the tabs line to show on bodmer/rp2040?)
        y = tft->getCursorY();

        // Only mark dirty if message row actually re-rendered
        if (msg_did_redraw && y > msg_start_y) {
            IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(msg_start_y, y);)
        }
        //tft->setCursor(0, new_y);

        // draw page tab strip
        tft->setTextSize(tab_textsize);

        const int tft_width = tft->width();
        const int current_character_width = tft->currentCharacterWidth();
        
        // Track tabs section for dirty region
        IF_MENU_PERF_PARTIAL_UPDATES(int tabs_start_y = y;)

        /////// draw tabs for the pages
        // NOTE: left as index-based loop — starts at selected_page_index and wraps with modulo,
        // so requires random-access get(ci) to compute the wrapped display index each iteration.
        for (unsigned int i = selected_page_index ; i < (unsigned int)(pages->size() + selected_page_index) ; i++) {
            int ci = i;
            if (ci >= (int)pages->size())        // wrap around to start of list if we get to the end
                ci = ci % pages->size();

            page_t *page = pages->get(ci);
            if (page==nullptr) {
                Serial_printf("ERROR: page %i is nullptr!\n", ci);
                continue;
            }
            if (page->title==nullptr) {
                Serial_printf("ERROR: page %i has nullptr title!\n", ci);
                continue;
            }

            if ((int)i==selected_page_index && !is_page_opened())
                tft->setTextColor(BLACK, page->colour);
            else
                tft->setTextColor(page->colour, BLACK);

            int cursor_x = tft->getCursorX();
            //int characters_left = ((tft->width() - tft->getCursorX()) / tft->currentCharacterWidth()) - 1; // + (tft->characterWidth() * (strlen(pages->get(ci)->title)+1)));
            int characters_left = ((tft_width - cursor_x) / current_character_width) - 1;
            if (characters_left<2) {
                break;
            } else if (characters_left < (int)page->title_len + 1) {
                char title[MENU_C_MAX];
                strncpy(title, page->title, characters_left);
                title[characters_left] = '\0';
                title[characters_left-2] = '.';
                title[characters_left-1] = '.';
                //title[characters_left] = '\0';
                tft->print(title);
                break;  // break if we'd go off the screen rendering this item TODO: draw the available characters
            }

            tft->print(page->title);
            tft->setTextColor(tft->rgb(196,196,196), BLACK);
            tft->print("|");
            tft->setTextColor(C_WHITE, BLACK);
        }
        if (y == tft->getCursorY()) {
            // we havent had enough tabs to move down a line, so force one
            tft->println();
        }
        y = tft->getCursorY();
        
        // Mark tabs dirty only if page selection changed (tabs text changed)
        #if MENU_PERF_PARTIAL_UPDATES
            if (page_index_changed || opened_page_changed) {
                tft->set_dirty_region(tabs_start_y, y);
            }
        #else
            IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(tabs_start_y, y);)
        #endif
        
        tft->setTextSize(0);
        /// finished drawing tabs

        // draw pinned page header (column labels etc) if set
        int header_start_y = y;
        if (selected_page->header_text != nullptr) {
            tft->setTextColor(C_WHITE, BLACK);
            tft->setTextSize(selected_page->header_text_size);
            tft->setCursor(0, y);
            bool wasTextWrap = tft->isTextWrap();
            tft->setTextWrap(false);
            tft->println(selected_page->header_text);
            tft->setTextWrap(wasTextWrap);
            y = tft->getCursorY();
        } else {
            // Keep a consistent visual boundary before item rows on pages that
            // do not render a dedicated page header line.
            tft->drawLine(0, y, tft->width(), y, C_WHITE);
            y += 2;
        }
        
        const int list_start_y = y;
        if (list_start_y != this->list_area_start_y && selected_page->item_height != nullptr) {
            // Viewport height changed (e.g. pinned panel expanded/collapsed, or page switch with
            // a different header height).  Heights measured at the old geometry are wrong for the
            // new avail, so clear them and let them be re-measured this frame.
            memset(selected_page->item_height, 0, this->get_num_panels() * sizeof(int16_t));
        }
        this->list_area_start_y = list_start_y;  // cache for next frame's start_panel separator/fit calculations

        // Mark header dirty only if page changed
        #if MENU_PERF_PARTIAL_UPDATES
            if (page_changed || page_index_changed) {
                tft->set_dirty_region(header_start_y, y);
            }
            // When the scroll position changes, items render at different Y coordinates than last frame.
            // Clear the list area and force all items to repaint so no stale content is left behind.
            #if MENU_PERF_PARTIAL_UPDATES
                {
                    static int last_start_panel_rendered = -1;
                    if (start_panel != last_start_panel_rendered) {
                        const int clear_h = tft->height() - list_start_y;
                        if (clear_h > 0)
                            tft->fillRect(0, list_start_y, tft->width(), clear_h, BLACK);
                        tft->set_dirty_region(list_start_y, tft->height());
                        for (auto* item : *items)
                            item->request_redraw();
                        last_start_panel_rendered = start_panel;
                    }
                }
    
            #endif
        #else
            // Without selective redraw, blank the whole list area up front
            const int list_h = tft->height() - list_start_y;
            if (list_h > 0) {
                tft->fillRect(0, list_start_y, tft->width(), list_h, BLACK);
            }
        #endif

        // draw each menu item
        //if (debug) { Serial.println("display()=> about to start drawing the items.."); Serial_flush(); }
        // start_panel is the number of panels to skip from the top in order to get the selected panel on screen, so we need to get an iterator to that point in the list before we start rendering
        auto it = items->begin();
        for (int_fast16_t s = 0; s < start_panel && it != items->end(); ++s, ++it) (*it)->on_hidden();
        
        #if MENU_PERF_PARTIAL_UPDATES
            int list_bottom_y = list_start_y; // track where list actually ends
        #endif

        // Fallback height estimate for items that render entirely off-screen during the
        // first-pass panel_bottom population (bottoms_computed=false).  When pos.y is
        // already >= tft->height(), item->display() clips at the screen edge and may not
        // advance the cursor by the real item height, corrupting panel_bottom.  We keep
        // a running estimate (updated from each successfully on-screen render) and use it
        // for any off-screen item instead of the unreliable return value from display().
        int_fast16_t last_pb_height_estimate = tft->getSingleRowHeight() * 2;
        
        for (int_fast16_t i = start_panel; it != items->end(); ++it, ++i) {
            //if (debug) { Serial.printf("display()=> about to get item %i\n", i); Serial_flush(); }
            MenuItem *item = *it;
            if (y >= tft->height()) item->on_hidden();

            //int time = millis();
            //Serial.printf("Menu rendering item %i [selected #%i, opened #%i]\n", i, currently_selected, currently_opened);
            Coord pos = Coord(0,y);
            //if (debug) { Serial.printf("display()=> about to display() item %i aka %s\n", i, item->label); Serial_flush(); }

            unsigned long time_micros = 0;
            if (this->debug_times) time_micros = micros();
            tft->setTextSize(0);

            const bool item_selected = ((int)i==currently_selected);
            const bool item_opened = ((int)i==currently_opened);
            
            IF_MENU_PERF_PARTIAL_UPDATES(
                int_fast16_t item_start_y = y;
            )
            #if MENU_PERF_PARTIAL_UPDATES
                if (item->needs_redraw(item_selected, item_opened)) {
                    // Blank this item's area. For opened items use full remaining height
                    // to prevent ghost pixels from the previous (shorter) closed state.
                    const int16_t cached_h = item->get_cached_draw_height();
                    // cached_h == -1: first render, erase a default amount
                    // cached_h ==  0: zero-height item, erase nothing (avoids clobbering adjacent items)
                    // cached_h  > 0: normal item, erase its previous footprint
                    //
                    // Only use full-screen-height erase for genuine takeover items (e.g. SubMenuItem
                    // opened as a full page). Bars and inline selectors do NOT allow_takeover() and
                    // must only erase their own row; over-erasing blanks items below and wipes the
                    // screen region that overlays rely on already having content in it.
                    const int erase_h = (item_opened && item->allow_takeover())
                        ? (tft->height() - item_start_y)
                        : (cached_h > 0 ? cached_h : (cached_h < 0 ? tft->getRowHeight() * 2 : 0));
                    if (erase_h > 0)
                        tft->fillRect(0, item_start_y, tft->width(), erase_h, BLACK);
                    
                    y = item->display(pos, item_selected, item_opened) + 1;
                    MENU_HELP_NOTE_BOTTOM(y);
                    item->mark_rendered(item_selected, item_opened, y - item_start_y - 1);
                    tft->set_dirty_region(item_start_y, y);
                } else {
                    // Skip render, advance y by cached height
                    const int16_t cached_h = item->get_cached_draw_height();
                    if (cached_h >= 0) {
                        // cached_h == 0: zero-height item, advance y by just the 1-pixel spacing
                        y = item_start_y + cached_h + 1;
                    } else {
                        // cached_h == -1: never rendered yet, must render now
                        tft->fillRect(0, item_start_y, tft->width(), tft->getRowHeight() * 2, BLACK);
                        y = item->display(pos, item_selected, item_opened) + 1;
                        MENU_HELP_NOTE_BOTTOM(y);
                        item->mark_rendered(item_selected, item_opened, y - item_start_y - 1);
                        tft->set_dirty_region(item_start_y, y);
                    }
                }
            #else
                y = item->display(pos, item_selected, item_opened) + 1;
                MENU_HELP_NOTE_BOTTOM(y);
                IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(item_start_y, y);)
            #endif

            //Serial.printf("after rendering MenuItem %i, return y is %i, cursor coords are (%i,%i)\n", y, tft->getCursorX(), tft->getCursorY());
            //if (debug) { Serial.printf("display()=> just did display() item %i aka %s\n", i, item->label); Serial_flush(); }

            if (this->debug_times) {
                tft->setTextSize(1);
                tft->printf("Took: %lu\n", micros() - time_micros);
                y = y + tft->getRowHeight();
            }
            IF_MENU_PERF_PARTIAL_UPDATES(list_bottom_y = y;)

            // panel_bottom stores absolute cumulative bottoms from a full top-to-bottom
            // pass. During partial viewport renders (bottoms_computed=true), y is
            // viewport-local and would corrupt the cache, causing scroll snap-back.
            if (!bottoms_computed) {
                // pos.y is the y-coordinate BEFORE this item's display() call.
                // If the item was rendered on-screen, display() correctly advanced y and
                // the returned value is reliable.  If it was off-screen, the TFT clips
                // the drawing so the cursor may not advance by the true item height;
                // in that case we estimate using the last valid on-screen height.
                const int_fast16_t item_top_y = (int_fast16_t)pos.y;
                if (item_top_y < (int_fast16_t)this->tft->height()) {
                    // On-screen: y from display() is accurate.
                    panel_bottom[i] = y;
                    if (y > item_top_y)
                        last_pb_height_estimate = y - item_top_y;
                } else {
                    // Off-screen: estimate height from last on-screen item.
                    const int estimated = (i > 0 ? (int)panel_bottom[i-1] : (int)item_top_y)
                                         + (int)last_pb_height_estimate;
                    panel_bottom[i] = (int16_t)min(estimated, (int)INT16_MAX);
                    y = panel_bottom[i]; // keep y consistent for subsequent items
                }
            }

            // Measure per-item height every time this item renders on-screen.
            // We keep the MAXIMUM seen height because items are taller in their selected state,
            // and we ALWAYS refresh the currently-selected item so the scroll floor uses
            // its current (possibly newly-taller) height rather than a stale unselected value.
            // Done before the off-screen break so an item overflowing the bottom is still measured.
            if (selected_page->item_height != nullptr) {
                const int_fast16_t h = y - (int_fast16_t)pos.y;
                if (h > 0 && (int_fast16_t)pos.y < (int_fast16_t)this->tft->height()) {
                    if (h > selected_page->item_height[i] || (int)i == currently_selected)
                        selected_page->item_height[i] = h;
                }
            }

            if (bottoms_computed && y >= this->tft->height()) {
                for (++it; it != items->end(); ++it) (*it)->on_hidden();
                break;
            }
        }
        
        #if MENU_PERF_PARTIAL_UPDATES
            // Clear and dirty blank space only when list height actually changes.
            static int last_list_bottom_y = -1;
            if (list_bottom_y != last_list_bottom_y) {
                if (list_bottom_y < tft->height()) {
                    tft->fillRect(0, list_bottom_y, tft->width(), tft->height() - list_bottom_y, BLACK);
                    tft->set_dirty_region(list_bottom_y, tft->height());
                }
                last_list_bottom_y = list_bottom_y;
            }
        #else
            if (y < tft->height()) {
                IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(y, tft->height());)
            }
        #endif
        
        bottoms_computed = true;

        #if MENU_PERF_PARTIAL_UPDATES
            // Close-transition check: runs AFTER the items loop so active_overlay_item reflects
            // what the bar set (or cleared) during this frame's item renders.
            // prev_overlay_item_tracking was saved at the START of display() and still holds
            // the value from the previous frame.
            if (this->prev_overlay_item_tracking != nullptr && this->active_overlay_item == nullptr) {
                // Overlay just closed this frame.  Schedule a full clear + repaint for the NEXT frame
                // via deferred_full_clear, which is folded into requires_full_clear at the top of
                // display().  This avoids a visible one-frame black flash (which fillRect caused by
                // clearing AFTER items had already painted in the same frame).
                this->deferred_full_clear = true;
            }
        #endif

        // control debug output (knob positions / button presses)
        /*if (y < tft->height()) {
            tft->setCursor(0, y);
            tft->setTextColor(C_WHITE, BLACK);
            //tft->println();
            tft->setTextSize(2);
            //tft->printf("K:%2i B:%2i\n", last_knob_position, button_count);
            //tft->printf("S:%2i O:%2i\n", currently_selected, currently_opened);
            tft->printf("Mem: %i\n"), freeRam();
        }*/
        if (debug) { Debug_println("Done in main draw part"); Serial_flush(); }
    }

    // Draw deferred overlay after the page has fully rendered so it appears on top.
    // Use active_overlay_item (persistent) rather than pending_overlay_item (per-frame scratch)
    // so the overlay continues to be drawn on frames where the bar skipped its render.
    // active_overlay_item is cleared by requires_full_clear (page/selection change).
    if (this->active_overlay_item != nullptr) {
        // Always redraw the overlay when one is active.  The fps cost that motivated selective
        // redraw here was the BAR running every frame (re-rendering all its column children);
        // the overlay itself is a single cheap display() call.  Skipping it risks any item
        // underneath (e.g. a REDRAW_ON_TICK bar on the Harmony page) painting over the overlay
        // pixels and "showing through" the popup.
        this->active_overlay_item->display(Coord(0, this->active_overlay_y), true, true);
        // Approximate box bounds: active_overlay_y is the anchor row; getCursorY() is
        // left at box_y + box_h + 1 after menu_draw_selector_takeover_overlay returns.
        this->active_overlay_box_y      = this->active_overlay_y;
        this->active_overlay_box_bottom = tft->getCursorY();
        MENU_HELP_NOTE_BOTTOM(this->active_overlay_box_bottom);
        IF_MENU_PERF_PARTIAL_UPDATES(
            // Constrain DMA push to the overlay box only (not the full area below the anchor row).
            tft->set_dirty_region(this->active_overlay_box_y, this->active_overlay_box_bottom);
        )
    }

    #if ENABLE_MENU_FLASH
        const int flash_limit = menu_flash_visible_limit(tft, flash_content_top);
        if (flash_messages.size() > flash_limit
            || (flash_painted_top >= 0 && flash_painted_top != flash_content_top)) {
            flash_messages.request_repaint();
        }
        if (!flash_messages.needs_repaint() && flash_messages.size() > 0) {
            menu_flash_draw(tft, flash_messages, flash_content_top, flash_now);
            flash_painted_top = flash_content_top;
        } else if (flash_messages.size() == 0) {
            flash_painted_top = -1;
        } else if (flash_painted_top != flash_content_top) {
            flash_painted_top = -1;
        }
    #endif

    #if ENABLE_MENU_CONTEXT_HELP
        // Context help footer: drawn last (after overlays and flash boxes) into the strip below
        // tft->height().  Resolved every frame so dynamic state (clock, learn, project...) shows
        // without invalidation boilerplate; repainted only when its content hash changes or
        // something wiped or overdrew the strip.
        if (this->help_enabled) {
            MenuHelpBuilder help_builder(this->help_snapshot);
            this->describe_help(help_builder);
            const uint32_t help_hash = this->help_snapshot.hash();
            bool help_needs_paint = this->help_repaint || this->help_overdrawn || help_hash != this->help_drawn_hash;
            #if MENU_PERF_PARTIAL_UPDATES
                // full clears, takeover and DISPLAY_ONE all repaint the whole screen
                help_needs_paint = help_needs_paint || requires_full_clear || is_takeover || mode==DISPLAY_ONE;
            #else
                help_needs_paint = true;    // the whole screen is cleared every frame
            #endif
            if (help_needs_paint) {
                this->draw_help_footer();
                this->help_drawn_hash = help_hash;
                this->help_repaint = false;
            }
        }
    #endif

    //tft->updateScreenAsync(false);
    if (debug) { Debug_println("display()=> about to tft->updateDisplay()"); Serial_flush(); }
    if (auto_update)
        this->updateDisplay();

    if (profile_enable) {
        /*char * ptr = (char*)extmem_malloc(1024 << 10);
        if (!ptr)
          Serial.println("failed to allocate from extmem!");
        else
          sprintf(ptr, "hello");*/
        #ifdef ARDUINO_TEENSY41
            snprintf(
                profile_string, 
                MENU_C_MAX, 
                "%-2ifps | RAM2 %uK EXT %uK free", 
                frames_in_last_second,
                freeRam()/1024,
                freeExtRam()/1024
            );
        #else
            snprintf(
                profile_string, 
                MENU_C_MAX, 
                "%-2ifps | RAM2 %uK free", 
                frames_in_last_second,
                freeRam()/1024
            );
        #endif
        frames_drawn++;
    }

    #ifdef ENABLE_REMOTE_VIEWER
        if (send_frame) {
            bool should_send = true;
            if (send_frame_live) {
                static uint32_t last_live_frame_sent_at = 0;
                #ifndef REMOTE_VIEWER_LIVE_MAX_FPS
                    #define REMOTE_VIEWER_LIVE_MAX_FPS 8
                #endif
                const uint32_t max_fps = (REMOTE_VIEWER_LIVE_MAX_FPS > 0) ? (uint32_t)REMOTE_VIEWER_LIVE_MAX_FPS : 1u;
                const uint32_t min_interval_ms = 1000u / max_fps;
                uint32_t now_ms = millis();
                if (now_ms - last_live_frame_sent_at < min_interval_ms) {
                    should_send = false;
                } else {
                    last_live_frame_sent_at = now_ms;
                }
            }
            
            if (should_send) {
                this->tft->push_framebuffer_serial();
                if(!send_frame_live) {
                    send_frame = false;
                }
            }
        }
    #endif
        
    return y;
}


#include "menuitems_quickpage.h"

void Menu::setup_quickjump() {
    // all_page_index = add_page("All Pages Index");
    // menu->add(new AllPagesIndexMenuItem("All Pages Index"));
    // menu->remember_opened_page(-1, true);  // add the All Pages Index page to the all pages index by default

    all_page_index = add_page("All Pages Index", BLUE, true, "Navigation");
    menu->add(new PageGroupIndexMenuItem("All Pages Index"));
    menu->remember_opened_page(all_page_index, true);  // add the All Pages Index page to the all pages index by default

    quick_page_index = add_page("QuickJump", BLUE, true, "Navigation");
    menu->add(new QuickPagesMenuItem("QuickJump history"));
}


void message_flash(const MenuFlashMessage &message) {
    char formatted[MAX_MESSAGE_LENGTH];
    message.format(formatted, sizeof(formatted));
    if (menu != nullptr) {
        menu->set_last_message(formatted, message.colour, message.page_index);
        if (!menu->has_messages_log())
            message_log.add(formatted, message.page_index);
        #if ENABLE_MENU_FLASH
            menu->queue_flash_message(message);
        #endif
    } else {
        message_log.add(formatted, message.page_index);
    }
}

void message_flash(
    const char *text,
    const char *source,
    uint16_t colour,
    uint32_t duration_ms,
    int page_index
) {
    message_flash(MenuFlashMessage(source, text, duration_ms, colour, page_index));
}

void menu_set_last_message(const char *msg, int colour) {
    menu->set_last_message(msg);
    menu->set_message_colour(colour);
}

bool menu_jump_to(const MenuJumpLink &link) {
    return menu != nullptr && menu->request_jump(link.page);
}

#endif