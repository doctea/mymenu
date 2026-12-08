#ifndef SUBMENUITEM__INCLUDED
#define SUBMENUITEM__INCLUDED

#include "shared_debug.h"
#include "Arduino.h"

#include "menu.h"
#include "colours.h"

#include "menuitems.h"

//#include "debug.h"

class SubMenuItem : public MenuItem {
    public:
        bool always_show = false;       // whether to hide items until menu is opened or not
        bool scrollable = true;           // whether to scroll to keep currently_selected in view
        bool anchor_to_separator = true; // whether to anchor scroll so the last SeparatorMenuItem before currently_selected stays at the top
        int currently_selected = -1;
        int currently_opened = -1;
        int visible_start_item = 0;
        bool has_visible_start_item = false;
        int visible_section_start = -1;
        int16_t *item_height = nullptr;
        MenuItemList *items = nullptr;

        SubMenuItem(const char *label, bool show_header = true, bool scrollable = true) : MenuItem(label) {
            this->items = new MenuItemList();
            this->flags.go_back_on_select = true;
            this->flags.show_header = show_header;
            this->scrollable = scrollable;
        }
        // always_show argument determines whether to show items even when menu isn't opened
        /*SubMenuItem(const char *label, bool show_sub_headers = true) : SubMenuItem(label, show_sub_headers) {
            this->always_show = always_show;            
        }*/

        virtual bool allow_takeover() override {
            return this->always_show==false;
        }

        virtual bool action_opened() override {
            //debug_flag = true;
            //this->debug = true;
            Debug_println("submenuitem#action_opened"); Serial_flush();
            //if (this->allow_takeover())
            //    tft->clear();
            this->currently_selected = 0;
            
            // find first selectable item
            while ((unsigned int)currently_selected < items->size() && !items->get(currently_selected)->is_selectable()) {
                currently_selected++;
            }
            // if (items->size()==1 && items->get(0)->is_openable())   // if there's only one item, open it
            if (items->selectable_count()==1 && items->get(currently_selected)->is_openable()) {
                MenuItem *only_item = items->get(currently_selected);
                if (!only_item->action_opened())
                    return false;
                currently_opened = currently_selected;
                IF_MENU_PERF_PARTIAL_UPDATES(only_item->post_event(REDRAW_ON_OPEN);)
            }

            // if (!always_show) 
            //     this->needs_redraw = true;

            Debug_println("calling MenuItem::action_opened"); Serial_flush();
            return MenuItem::action_opened();
        }

        bool is_opened() {
            return this->currently_opened!=-1;
        }

        virtual void add(MenuItem *item) {
            if (item!=nullptr) {
                item->tft = this->tft;
                const int old_count = (int)this->items->size();
                this->items->add(item);
                if ((int)this->items->size() == old_count)
                    return;
                int16_t *new_heights = new (std::nothrow) int16_t[this->items->size()];
                if (new_heights != nullptr) {
                    for (int index = 0; index < old_count; ++index)
                        new_heights[index] = this->item_height != nullptr ? this->item_height[index] : 0;
                    new_heights[old_count] = 0;
                    delete[] this->item_height;
                    this->item_height = new_heights;
                } else {
                    delete[] this->item_height;
                    this->item_height = nullptr;
                }
                item->set_default_colours(this->default_fg, this->default_bg);  // do it here so that we can override it after being added, but this still isnt foolproof
            } else {
                //Serial.println("WARNING: SubMenuItem#add passed a nullptr!");
            }
        }
        virtual void add(MenuItemList *items) {
            for (auto* item : *items) {
                this->add(item);
            }
            items->clear();
            delete items;
        }

        virtual void on_add() override {
            for (auto* item : *this->items) {
                item->set_tft(this->tft);
                item->on_add();
                item->set_default_colours(this->default_fg, this->default_bg); // inherit colours .. but breaks when we set custom colours eg in ParameterAmountControls..
            }
        }

        virtual void update_ticks(unsigned long ticks) override {
            for (auto* item : *items) {
                item->update_ticks(ticks);
            }
        }

        virtual void on_hidden() override {
            for (auto* item : *items) {
                item->on_hidden();
            }
        }

        int get_visible_start(int available_height, int min_item_h) {
            MenuViewportResult viewport = calculate_menu_viewport(
                items,
                item_height,
                nullptr,
                currently_selected,
                available_height,
                0,
                min_item_h,
                scrollable,
                anchor_to_separator,
                true,
                visible_start_item,
                visible_section_start,
                has_visible_start_item
            );
            visible_start_item = viewport.start;
            visible_section_start = viewport.section_start;
            has_visible_start_item = viewport.has_visible_start;
            return visible_start_item;
        }

        //bool needs_redraw = true;
        int previously_selected = -2;
        virtual int display(Coord pos, bool selected, bool opened) override {
            previously_selected = currently_selected;

            int y = header(this->label, pos, selected, opened);
            colours(false,this->default_fg,this->default_bg);

            if (is_opened() && this->items->get(currently_opened)->allow_takeover()) {
                for (auto* item : *items)
                    if (item != this->items->get(currently_opened)) item->on_hidden();
                return this->items->get(currently_selected)->display(Coord(0,y), true, true);
            }

            const int available_height = tft->height() - y;
            const int min_item_h = tft->getSingleRowHeight() * 3;
            const int start_item = get_visible_start(available_height, min_item_h);

            if (opened || this->always_show) {
                auto it = items->begin();
                for (int s = 0; s < start_item && it != items->end(); ++s, ++it) (*it)->on_hidden();
                for (int i = start_item; it != items->end(); ++it, ++i) {
                    if (this->debug) { Serial_printf("submenuitem#display rendering item %i..\n", i); Serial_flush(); }
                    y = tft->getCursorY();
                    tft->setTextColor(this->default_fg, this->default_bg);
                    pos.x = 0;
                    pos.y = tft->getCursorY();
                    MenuItem *item = *it;
                    const int item_start_y = pos.y;
                    y = item->display(pos, i == this->currently_selected, i == this->currently_opened);
                    tft->setTextColor(this->default_fg, this->default_bg);
                    y = tft->getCursorY();
                    if (item_height != nullptr && i >= 0 && i < (int)items->size()) {
                        const int measured_height = max(0, y - item_start_y);
                        // An item drawn entirely on screen shows its true height, so take it even
                        // if that is shorter than before, or nothing at all.  One cut off by the
                        // bottom edge may have stopped short, so it can only raise the estimate.
                        if (y <= tft->height() || i == currently_selected || measured_height > item_height[i])
                            item_height[i] = measured_height > 0 ? measured_height : MENU_ITEM_HEIGHT_NOTHING;
                    }
                    if (y >= tft->height()) {
                        for (++it; it != items->end(); ++it) (*it)->on_hidden();
                        break;
                    }
                }
                if (!always_show && y < tft->height())
                    tft->drawRect(0, y, 0, tft->height(), BLACK);
            } else {
                this->on_hidden();
                tft->printf("[%i sub-items...]\n", this->items->size());
                y = tft->getCursorY();
            }

            return y;
        }


        virtual void set_overlay_display(bool opened, Coord pos) override {
            if (menu==nullptr) return;

            // Match SubMenuItemBar behavior: defer opened overlay draw until end of frame.
            // pending_overlay_item, for the deferred draw so the overlay survives skip frames.
            if (opened && this->currently_opened>=0 && this->currently_opened < (int)this->items->size()) {
                MenuItem *opened_item = this->items->get(this->currently_opened);
                if (opened_item!=nullptr && opened_item->wants_fullscreen_overlay_when_opened_in_bar()) {
                    menu->active_overlay_item  = opened_item;
                    menu->active_overlay_y     = pos.y;
                } else {
                    menu->close_overlay();
                }
            } else {
                menu->close_overlay();
            }
        }

        virtual bool knob_left() override {
            if (!is_opened()) {
                currently_selected--;
                if (currently_selected<0)
                    currently_selected = items->size()-1;
                if (!items->get(currently_selected)->is_selectable())
                    return this->knob_left();
                return true;
            } else {
                return this->items->get(currently_opened)->knob_left();
            }
        }
        virtual bool knob_right() override {
            if (!is_opened()) {
                currently_selected++;
                if (currently_selected>=(int)items->size())
                    currently_selected = 0;
                if (!items->get(currently_selected)->is_selectable())
                    return this->knob_right();
                return true;
            } else {
                return this->items->get(currently_opened)->knob_right();
            }
        }

        virtual bool transfer_opened_item(MenuItem *from, MenuItem *to) override {
            if (from == nullptr || to == nullptr || from == to || items == nullptr || currently_opened < 0)
                return false;
            MenuItem *opened = items->get(currently_opened);
            if (opened != from)
                return opened != nullptr && opened->transfer_opened_item(from, to);
            for (int index = 0; index < (int)items->size(); ++index) {
                if (items->get(index) == to) {
                    currently_selected = currently_opened = index;
                    IF_MENU_PERF_PARTIAL_UPDATES(from->post_event(REDRAW_ON_CLOSE | REDRAW_ON_DESELECTION | REDRAW_ON_INVALIDATE);)
                    IF_MENU_PERF_PARTIAL_UPDATES(to->post_event(REDRAW_ON_OPEN | REDRAW_ON_SELECTION | REDRAW_ON_INVALIDATE);)
                    return true;
                }
            }
            return false;
        }

        virtual bool button_select() override {
            //Serial.printf("SubMenuItem#button_select(), currently_opened is %i\n", currently_opened);
            if (!is_opened()) {
                if (currently_selected>=0) {
                    if (items->get(currently_selected)->action_opened()) {
                        currently_opened = currently_selected;
                        IF_MENU_PERF_PARTIAL_UPDATES(items->get(currently_opened)->post_event(REDRAW_ON_OPEN);)
                        return false;
                    } else {
                        IF_MENU_PERF_PARTIAL_UPDATES(items->get(currently_selected)->post_event(REDRAW_ON_OWN_INPUT);)
                        return false;
                    }
                }
            } else {
                //Serial.printf("in submenuitem(%s)#button_select() on currently_opened=%i (%s)\n", this->get_label(), currently_opened, items->get(currently_opened)->get_label());
                // an item is currently opened, so call select on that item
                IF_MENU_PERF_PARTIAL_UPDATES(items->get(currently_opened)->post_event(REDRAW_ON_OWN_INPUT);)
                if (items->get(currently_opened)->button_select()) {
                    IF_MENU_PERF_PARTIAL_UPDATES(items->get(currently_opened)->post_event(REDRAW_ON_CLOSE | REDRAW_ON_DESELECTION);)
                    currently_selected = currently_opened;
                    currently_opened = -1;
                    return false;
                } else {
                    return false;
                }
            }
            return this->flags.go_back_on_select;
        }

        // Forward the push release to the opened child.  Without this, a child that tracks
        // press/release (e.g. ObjectMultiToggleControl's hold-and-turn painting) never sees the
        // release when it lives inside a submenu/bar, and stays in its held mode.
        virtual bool button_select_released() override {
            if (is_opened()) {
                MenuItem *item = items->get(currently_opened);
                IF_MENU_PERF_PARTIAL_UPDATES(item->post_event(REDRAW_ON_OWN_INPUT);)
                if (item->button_select_released()) {
                    IF_MENU_PERF_PARTIAL_UPDATES(item->post_event(REDRAW_ON_CLOSE | REDRAW_ON_DESELECTION);)
                    currently_selected = currently_opened;
                    currently_opened = -1;
                }
            }
            return false;
        }

        #if ENABLE_MENU_CONTEXT_HELP
            // Follows the same dispatch path as the input handlers above.
            virtual void describe_help(const MenuHelpContext &ctx, MenuHelpBuilder &help) override {
                help.set_name(this->get_label());
                if (ctx.item_state != HELP_ITEM_OPENED) {
                    // highlighted only: Push -> action_opened(); Select -> button_right_unopened()
                    // does nothing.
                    help.set(HELP_PUSH, HELP_VERB_OPEN);
                    // A single selectable child is what the user really acts on: action_opened()
                    // hands the push straight to it (opening it, or eg toggling it in place), so
                    // describe the child instead.  A non-openable child (eg an ActionItem) is only
                    // highlighted by that push, not fired, so Push stays "Open".
                    if (items->selectable_count() == 1) {
                        for (int index = 0; index < (int)items->size(); ++index) {
                            MenuItem *only = items->get(index);
                            if (only == nullptr || !only->is_selectable()) continue;
                            MenuHelpContext child_ctx = ctx;
                            child_ctx.depth = ctx.depth + 1;
                            // Select still goes to *our* button_right_unopened(), not the child's
                            const uint8_t locks = help.get_locks();
                            help.hide(HELP_SELECT);
                            help.lock(HELP_SELECT);
                            only->describe_help_with_callback(child_ctx, help);
                            help.set_locks(locks);
                            if (!only->is_openable())
                                help.set(HELP_PUSH, HELP_VERB_OPEN);
                            break;
                        }
                    }
                    return;
                }
                MenuHelpContext child_ctx = ctx;
                child_ctx.depth = ctx.depth + 1;
                if (is_opened()) {
                    // everything except Back-to-close goes to the opened child
                    MenuItem *child = items->get(currently_opened);
                    child_ctx.item_state = HELP_ITEM_OPENED;
                    help.hide(HELP_TURN);
                    help.hide(HELP_PUSH);
                    help.hide(HELP_SELECT);
                    help.set(HELP_BACK, HELP_VERB_CLOSE);   // child->button_back() false => closes child
                    if (child != nullptr)
                        child->describe_help_with_callback(child_ctx, help);
                } else if (currently_selected >= 0 && currently_selected < (int)items->size()) {
                    // Turn moves between children; Back keeps whatever the parent set (closes us).
                    MenuItem *child = items->get(currently_selected);
                    child_ctx.item_state = HELP_ITEM_SELECTED;
                    help.set(HELP_TURN, HELP_VERB_SELECT);
                    help.set(HELP_PUSH, HELP_VERB_OPEN);    // child->action_opened(); inline actions override
                    help.hide(HELP_SELECT);                 // child->button_right_unopened(); child may set
                    const uint8_t locks = help.get_locks();
                    help.lock(HELP_TURN);
                    help.lock(HELP_BACK);
                    help.lock(HELP_BACK_HOLD);
                    child->describe_help_with_callback(child_ctx, help);
                    help.set_locks(locks);
                } else {
                    help.set(HELP_TURN, HELP_VERB_SELECT);
                    help.hide(HELP_PUSH);
                    help.hide(HELP_SELECT);
                }
            }
        #endif

        virtual bool button_back() override {
            //needs_redraw = true;    // force a redraw if we've selected
            if (is_opened() && !items->get(currently_opened)->button_back()) {
                //Serial.println("submenuitem#button_back() got a false back from the selected item's button_back, setting currently_opened etc then returning true");
                #if MENU_PERF_PARTIAL_UPDATES
                    // Post close+deselection so the item redraws out of its highlighted/opened visual state.
                    const int just_closed = currently_opened;
                    items->get(just_closed)->post_event(REDRAW_ON_CLOSE | REDRAW_ON_DESELECTION | REDRAW_ON_OWN_INPUT);
                #endif
                currently_selected = currently_opened;
                currently_opened = -1;
                // mirror action_opened(): only auto-exit if entering would have auto-opened the sole item
                if (items->selectable_count()==1)
                    return button_back();   // todo: recursive?! maybe we meant to call parent?
            } else if (!is_opened()) {
                //Serial.println("submenuitem#button_back() nothing selected so settiong currently_selected then returning false");
                //currently_opened = 0;
                currently_selected = -1;
                return false;
            }
            return true;
        }

        virtual bool button_right_unopened() override {
            Serial_printf("submenuitem button_right_unopened\n");
            // this would be called when the right button is pressed but the submenu is not opened
            return false;
        }

        virtual bool button_right() override {
            if (is_opened()) {
                Serial_printf("submenuitem button_right: is_opened\n");
                return items->get(currently_opened)->button_right();
            } else if (currently_selected >= 0) {
                Serial_printf("submenuitem button_right: currently_selected >= 0\n");
                return items->get(currently_selected)->button_right_unopened();
            }               
            return true;
        }
};



// two options side-by-side (actually probably works for multiple items, but doesn't do any scaling)
/*class DualMenuItem : public SubMenuItem {
    public: 
        DualMenuItem(const char *label) : SubMenuItem(label, true) {
        }

        virtual void add(MenuItem *item) override {
            item->flags.show_header = false;
            SubMenuItem::add(item);
        }

        virtual bool action_opened() {
            this->currently_selected = 0;
            return SubMenuItem::action_opened();
        }

        bool needs_redraw = true;
        int previously_selected = -2;
        virtual int display(Coord pos, bool selected, bool opened) override {
            needs_redraw = false;

            //tft->setTextSize(0);
            int y = header(this->label, pos, selected, opened, 0);
            colours(false,this->default_fg,this->default_bg);

            if (currently_opened>=0 && this->items->get(currently_opened)->allow_takeover())
                return this->items->get(currently_selected)->display(Coord(0,y), true, true);

            int start_item = 0; 

            int width_per_item = tft->width() / items->size();
            int start_y = y;
            int highest_y = y;

            if (opened || this->always_show) {
                //tft->clear();
                //colours(false, C_WHITE, BLACK);
                int count = 0;
                int i = start_item;
                for (auto* sub_item : *this->items) {
                    pos.x = width_per_item * count;
                    pos.y = start_y;

                    // draw fake headers for subitem
                    tft->drawLine(pos.x, pos.y, tft->width(), pos.y, this->default_fg);
                    tft->setCursor(pos.x, pos.y+1);
                    colours((!opened && selected) || (opened && i==this->currently_selected), this->default_fg, this->default_bg);
                    //tft->setTextSize(0);
                    int textSize = tft->get_textsize_for_width(sub_item->label, tft->width()/2);
                    tft->setTextSize(textSize);
                    tft->println(sub_item->label);
                    colours(false);
                    pos.y = tft->getCursorY();  // set position to just under the fake header

                    //if (this->debug) Serial.printf("%i: Drawing %s\tat\t%i,%i\t selected=%s\t and opened=%s\n", count, sub_item->label, pos.x, pos.y, i==this->currently_selected?"true":"false", i==this->currently_opened?"true":"false");
                    y = sub_item->display(
                        pos, ((int)i)==this->currently_selected, i==this->currently_opened
                    );
                    if (y>highest_y) {
                        //if (this->debug) Serial.printf("count %i: Subitem %s\t%i has x,y of\t%i,%i, higher than previous record\t%i (with is %i)\n", count, sub_item->label, i, pos.x, y, highest_y, width_per_item);
                        highest_y = y;
                    }
                    //this->tft->setTextColor(C_WHITE, BLACK);
                    y = this->tft->getCursorY();
                    
                    count++;
                    ++i;
                }
                // blank to bottom of screen
                if (!always_show && y < tft->height()) {
                    while (y < tft->height()) {
                        for (unsigned int i = 0 ; i < tft->get_c_max() ; i++)
                            tft->print((char*)" ");
                        y = tft->getCursorY();
                    }
                }
                y = highest_y;
            } else {
                tft->printf("[%i sub-items...]\n", this->items->size());
                y = tft->getCursorY();
            }

            //if (this->debug) Serial.printf("For item\t%s, returning y\t%i\n", this->label, y);
            //if (this->debug) Serial.println("<===display doublesubmenu");

            return y;
        }
};*/

#endif
