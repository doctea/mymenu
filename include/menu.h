#pragma once

#if (defined __GNUC__) && (__GNUC__ >= 5) && (__GNUC_MINOR__ >= 3) && (__GNUC_PATCHLEVEL__ >= 1)
    #pragma GCC diagnostic ignored "-Wpragmas"
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    #pragma GCC diagnostic ignored "-Wstringop-truncation"
#endif

// Uncomment to log scroll/anchor decisions to Serial every frame (bottoms_computed frames only).
// #define DEBUG_MENU_SCROLL

#define LONGPRESS_MILLIS 250    // how long is considered to be a 'long press' of button

#define MENU_MESSAGE_MAX (MENU_C_MAX*2)

#define MAX_MESSAGE_LOG 20

#ifndef CORE_TEENSY
    // if no FLASHMEM then we're probably not running on Teensy platform, so define it empty
    #ifndef FLASHMEM
        #define FLASHMEM
    #endif

    //#define F(x) { x }
#endif

#ifndef CALLOC_FUNC
    #define CALLOC_FUNC calloc
#endif
#ifndef MALLOC_FUNC
    #define MALLOC_FUNC malloc
#endif

#include "shared_debug.h"
#include "debug.h"

#include "bpm.h"       // PPQN, TICKS_PER_STEP, TICKS_PER_BAR, BPM_PHASE_TICKS

#include "GenericList.h"
#include "mymenu.h"
#include "menu_io.h"

#include <LinkedList.h>
#include "menuitems.h"
#include "colours.h"

#include "menu_messages.h"
//#include "menuitems_pinned.h"

//FLASHMEM // causes a section type conflict with 'void Menu::add(LinkedList<MenuItem*>*, uint16_t)'
//void setup_menu(bool button_pressed_state = HIGH);

#if defined(__arm__) && defined(CORE_TEENSY)
    extern unsigned long _heap_start;
    extern unsigned long _heap_end;
    extern char *__brkval;
#endif

#define MAX_PAGE_TITLE 10

#ifdef ENABLE_BUTTON_MATRIX
    #include <functional-vlpp.h>
    using button_matrix_event_callback_func = vl::Func<void(int, int, bool)>;
#endif

// todo: add some kind of page grouping system to allow for like 'Output' pages and 'Pattern' pages and 'CV' pages etc, and then show the group name in the header of each page; maybe also add a 'grouped page index' menu item that shows all pages grouped by their group, to make it easier to find things when there are lots of pages
// eg a page_group_t struct 

// Lightweight flat-array list for MenuItem pointers.
// Replaces LinkedList<MenuItem*> for page and SubMenuItem item storage.
// Saves ~12 bytes per item (vs 8-byte ListNode + 8-byte malloc overhead for a 4-byte pointer).
class MenuItemList {
    MenuItem** _items = nullptr;
    uint16_t _count = 0;
    uint16_t _capacity = 0;
    uint16_t _openable_count = 0;
    uint16_t _selectable_count = 0;

    bool resize(uint16_t capacity) {
        MenuItem** new_items = nullptr;
        if (capacity > 0) {
            new_items = new (std::nothrow) MenuItem*[capacity];
            if (new_items == nullptr) return false;
            for (uint16_t index = 0; index < _count; ++index)
                new_items[index] = _items[index];
        }
        delete[] _items;
        _items = new_items;
        _capacity = capacity;
        return true;
    }

    void grow() {
        resize((_capacity == 0) ? 8 : (_capacity + 8));
    }

public:
    MenuItemList() = default;
    ~MenuItemList() { delete[] _items; }

    MenuItemList(const MenuItemList&) = delete;
    MenuItemList& operator=(const MenuItemList&) = delete;

    void add(MenuItem* m) {
        if (_count >= _capacity) grow();
        if (_count >= _capacity) return;
        _items[_count++] = m;
        if (m != nullptr && m->is_openable()) {
            _openable_count++;  // increment cached count of openable items
        }
        if (m != nullptr && m->is_selectable()) {
            _selectable_count++;  // increment cached count of selectable items
        }
    }

    MenuItem* get(int idx) const {
        if (idx < 0 || idx >= (int)_count) return nullptr;
        return _items[idx];
    }

    uint16_t size() const { return _count; }
    bool empty() const { return _count == 0; }

    void clear() { 
        _count = 0; 
        _openable_count = 0;  // reset cached count of openable items
        _selectable_count = 0;  // reset cached count of selectable items
    }

    // Release unused capacity after all items have been added
    void shrink_to_fit() {
        if (_capacity > _count)
            resize(_count);
    }

    void remove(int idx) {
        if (idx < 0 || idx >= (int)_count) return;
        if (_items[idx] != nullptr && _items[idx]->is_openable()) {
            _openable_count--;  // decrement cached count of openable items
        }
        if (_items[idx] != nullptr && _items[idx]->is_selectable()) {
            _selectable_count--;  // decrement cached count of selectable items
        }
        for (int i = idx; i < (int)_count - 1; ++i) {
            _items[i] = _items[i + 1];
        }
        --_count;
    }
    MenuItem *get_and_remove_by_label(const char* label) {
        for (int i = 0; i < (int)_count; ++i) {
            if (_items[i] != nullptr && strcmp(_items[i]->get_label(), label) == 0) {
                MenuItem* item = _items[i];
                remove(i);
                return item;
            }
        }
        return nullptr;
    }

    uint16_t openable_count() const {
        return _openable_count;
    }

    uint16_t selectable_count() const {
        return _selectable_count;
    }

    // Iterator support — begin()/end() return MenuItem** so range-based for yields MenuItem*
    MenuItem** begin() { return _items; }
    MenuItem** end()   { return _items + _count; }
    const MenuItem** begin() const { return (const MenuItem**)_items; }
    const MenuItem** end()   const { return (const MenuItem**)_items + _count; }
};

struct MenuViewportResult {
    int16_t start = 0;
    int16_t section_start = -1;
    bool has_visible_start = false;
};

// item_height[] entries: >0 is a measured height and 0 means not measured yet (the fallback
// height is assumed).  This marks an item that has been measured and draws nothing.
static const int16_t MENU_ITEM_HEIGHT_NOTHING = -1;

inline MenuViewportResult calculate_menu_viewport(
    MenuItemList *items,
    const int16_t *item_height,
    const int16_t *item_bottom,
    int currently_selected,
    int available_height,
    int list_start_y,
    int fallback_height,
    bool scrollable,
    bool anchor_to_separator,
    bool heights_are_valid,
    int previous_start,
    int previous_section_start,
    bool has_previous_start,
    int scroll_cutoff = -1,
    int start_adjustment = 0
) {
    MenuViewportResult result;
    const int item_count = items != nullptr ? (int)items->size() : 0;
    if (!scrollable || item_count == 0 || currently_selected < 0 ||
        currently_selected >= item_count) {
        result.has_visible_start = true;
        return result;
    }

    auto height_of = [=](int index) -> int {
        if (item_height != nullptr && item_height[index] > 0)
            return item_height[index];
        if (item_height != nullptr && item_height[index] == MENU_ITEM_HEIGHT_NOTHING)
            return 0;
        if (item_bottom != nullptr && item_bottom[index] > 0) {
            const int top = index > 0 ? item_bottom[index - 1] : list_start_y;
            return max(fallback_height, (int)item_bottom[index] - top);
        }
        return fallback_height;
    };

    int total_height = 0;
    for (int index = 0; index < item_count; ++index)
        total_height += height_of(index);

    if (total_height <= available_height) {
        result.has_visible_start = true;
        return result;
    }

    int start = 0;
    if (heights_are_valid && item_bottom != nullptr && scroll_cutoff >= 0) {
        if (item_bottom[currently_selected] >= scroll_cutoff) {
            start = max(0, currently_selected - 1);
            int count_y = item_bottom[currently_selected];
            for (int index = currently_selected; index > 0; --index) {
                count_y -= item_bottom[index];
                if (count_y + item_bottom[currently_selected] < available_height / 2) {
                    start = index;
                    break;
                }
            }
        }
    } else {
        start = max(0, currently_selected - 2);
    }
    start = constrain(start - start_adjustment, 0, item_count - 1);

    int section_start = -1;
    bool section_fits = false;
    if (anchor_to_separator && currently_selected > 0 && heights_are_valid) {
        for (int index = currently_selected - 1; index >= 0; --index) {
            if (items->get(index)->is_separator()) {
                section_start = index;
                break;
            }
        }
        if (section_start >= 0) {
            int section_height = 0;
            for (int index = section_start; index <= currently_selected; ++index)
                section_height += height_of(index);
            if (section_height <= available_height) {
                start = section_start;
                section_fits = true;
            }
        }
    }

    if (!section_fits && item_height != nullptr && heights_are_valid) {
        int suffix_height = 0;
        int scroll_ceiling = -1;
        for (int index = item_count - 1; index >= 0; --index) {
            if (item_height[index] == 0)
                break;
            suffix_height += height_of(index);
            if (suffix_height > available_height)
                break;
            scroll_ceiling = index;
        }
        if (scroll_ceiling >= 0)
            start = min(start, scroll_ceiling);
    }

    if (!section_fits && scrollable) {
        int needed = 0;
        for (int index = start; index <= currently_selected; ++index)
            needed += height_of(index);
        while (start < currently_selected && needed > available_height) {
            needed -= height_of(start);
            ++start;
        }
    }

    if (section_start >= 0 && has_previous_start &&
        previous_section_start == section_start &&
        previous_start >= section_start && previous_start <= currently_selected) {
        int previous_height = 0;
        for (int index = previous_start; index <= currently_selected; ++index)
            previous_height += height_of(index);
        if (previous_height <= available_height)
            start = previous_start;
    }

    result.start = constrain(start, 0, item_count - 1);
    result.section_start = section_start;
    result.has_visible_start = true;
    return result;
}

struct page_group_t; // forward declaration for page_t
struct page_t {
    page_group_t *group = nullptr;
    const char *title = "Default"; //[MAX_PAGE_TITLE];
    uint8_t title_len = 7;
    uint16_t colour = C_WHITE;
    volatile int16_t currently_selected = -1;
    int16_t currently_opened = -1;
    int16_t *panel_bottom = nullptr;  // abs Y of each item's bottom; used by backward scan (tolerates estimates)
    int16_t *item_height  = nullptr;  // measured height of each item; 0 = not yet seen on-screen
    int16_t visible_start_panel = 0;
    int16_t visible_section_start = -1;
    int16_t num_panels = 0;
    MenuItemList *items = nullptr;
    bool scrollable = true;
    bool anchor_to_separator = true;  // anchor scroll so the last SeparatorMenuItem before currently_selected stays at top
    const char *header_text = nullptr;  // pinned column-header line shown below the tab bar
    uint16_t header_text_size = 2;           // size of the header text

    uint16_t openable_count() {
        return items->openable_count();
    }
    uint16_t selectable_count() {
        return items->selectable_count();
    }
};

// ... pages were getting ridiculous, so now we have groups of pages (lol)
struct page_group_t {
    const char *group_name = "Default";
    uint16_t colour = C_WHITE;
    bool open = false;
    GenericList<page_t*> pages;  // flat-array list to save RAM and avoid malloc overhead

    void add_page(page_t* page) {
        page->group = this;
        pages.add(page);
    }
};


class Menu {
    int opened_page_index = -1;
    int selected_page_index = 0;
    int before_quickjump_page_index = -1;
    page_t *selected_page = nullptr;

    public:
    GenericList<page_t*> *pages = nullptr;           // flat-array list to save RAM and avoid malloc overhead
    GenericList<page_group_t*> *groups = nullptr;    // flat-array list to save RAM and avoid malloc overhead

    private:

    PinnedPanelMenuItem *pinned_panel = nullptr;
    CircularMessageLog *messages_log = nullptr;

    #if ENABLE_MENU_FLASH
        MenuFlashQueue flash_messages;
        int flash_content_top = 0;
        int flash_painted_top = -1;
        int flash_box_area_top = -1;    // highest pixel row the boxes covered last time (-1 = none)
    #endif

    int last_knob_position = -1;
    int button_count = 0;

    int pending_knob_steps = 0;
    /// Pending timing/transport event bits to be delivered to the current page at the next display() call.
    /// External callers set bits via on_step() / on_beat() / on_bar() / on_bpm_clock_change();
    /// display() drains them into selected_page items and clears the field.
    MenuItem_RedrawPolicy pending_page_events = REDRAW_NEVER;

    bool pending_select_press = false;
    bool pending_select_release = false;
    bool pending_back_short = false;
    bool pending_back_long = false;
    bool pending_right_press = false;

    uint16_t screen_height_cutoff = 100;
    float screen_height_cutoff_ratio = -1.0f;   // >=0 when set via the float overload, so it can be rescaled
    bool screen_height_cutoff_is_default = true; // still the constructor's 0.75*height default
    int list_area_start_y = 0;  // Y pixel where the item list starts, cached from previous frame for start_panel calculations

    int8_t tab_textsize = 1;

    bool profile_enable = false;
    char profile_string[MENU_C_MAX] = "profiler output";

    bool button_mode_rise_on_click = true;

    void cycle_top_level_page(int direction) {
        const int page_count = (this->pages==nullptr) ? 0 : (int)this->pages->size();
        if (page_count <= 0)
            return;

        const int previous_index = this->selected_page_index;
        int next_index = previous_index + direction;
        if (next_index < 0)
            next_index = page_count - 1;
        else if (next_index >= page_count)
            next_index = 0;

        this->select_page(next_index);

        // Defensive fallback: if selection didn't move despite available pages,
        // force one extra step so each detent changes tab at top level.
        if (page_count > 1 && this->selected_page_index == previous_index) {
            next_index += direction;
            if (next_index < 0)
                next_index = page_count - 1;
            else if (next_index >= page_count)
                next_index = 0;

            this->select_page(next_index);
        }
    }

    void unwind_page_opened_state(page_t *page) {
        if (page==nullptr || page->items==nullptr)
            return;

        int guard = 0;
        while (page->currently_opened!=-1 && guard++ < 32) {
            const int opened_index = page->currently_opened;
            if (opened_index<0 || opened_index >= (int)page->items->size()) {
                page->currently_opened = -1;
                break;
            }

            MenuItem *opened_item = page->items->get(opened_index);
            if (opened_item==nullptr || !opened_item->button_back()) {
                page->currently_selected = opened_index;
                page->currently_opened = -1;
            }
        }
    }

    /// Post REDRAW_ON_OWN_INPUT to a specific item (if non-null) and queue
    /// REDRAW_ON_ANY_INPUT for the whole current page via pending_page_events.
    /// Called automatically from every input-routing path. No-op when MENU_PERF_PARTIAL_UPDATES is off.
    inline void post_input_received(MenuItem* item = nullptr) {
        IF_MENU_PERF_PARTIAL_UPDATES(
            if (item != nullptr) item->post_event(REDRAW_ON_OWN_INPUT);
            pending_page_events |= REDRAW_ON_ANY_INPUT;
        )
    }

    public:
        bool debug = false;
        bool debug_times = false;

        #ifdef ENABLE_BUTTON_MATRIX
            bool pending_button_matrix[4][4] = {0}; 
            bool last_button_matrix_state[4][4] = {0}; // store the last state of each button in the matrix to detect changes
            bool pending_button_matrix_changed[4][4] = {0};
            bool keypad_enabled = false;
        #endif

        // Deferred overlay state — bar controls draw their full-screen popout at the END of
        // Menu::display() so it appears on top of all page items.

        /// Snapshot of active_overlay_item taken at the START of display() (before the items
        /// loop) so the post-loop close-transition check can detect that the overlay just closed.
        MenuItem *prev_overlay_item_tracking = nullptr;

        /// Persistent active overlay pointer.  Set by the bar when a child opens, explicitly
        /// cleared by the bar when it closes, and cleared on page/selection change.
        /// Survives frames where the bar skips so the overlay keeps drawing without re-running.
        MenuItem *active_overlay_item = nullptr;
        int active_overlay_y = 0;

        /// Bounding box of the last-drawn overlay, used to constrain dirty-region DMA push
        /// to only the overlay pixels instead of everything below the anchor row.
        int active_overlay_box_y = 0;
        int active_overlay_box_bottom = 0;

        /// Set by the post-loop close-transition check to trigger a full tft->clear() + repaint
        /// at the START of the NEXT frame, avoiding a visible one-frame black flash.
        bool deferred_full_clear = false;
        
        bool auto_update = true;    // whether to send update to tft at end of every display() call, or to allow host app to decide
    
        bool recalculate_bottoms = false;

        bool send_frame = false;    // flag to send a frame over serial at the end of the current display() call
        bool send_frame_live = false;
    
        Menu(DisplayTranslator *dt, bool button_mode_rise_on_click = false) {
            this->tft = dt;
            this->pages = new GenericList<page_t*>();
            this->groups = new GenericList<page_group_t*>();
            this->select_page(this->add_page("Main"));
            this->remember_opened_page(-1, true);
            this->screen_height_cutoff = (int)(0.75f*(float)tft->height());

            //this->button_mode_rise_on_click = button_mode_rise_on_click;
            // TODO: this below might have been fucking with us -- check !!
            // #ifdef PIN_BUTTON_A
            //     pushButtonA.setPressedState(button_mode_rise_on_click);
            // #endif
            // #ifdef PIN_BUTTON_B
            //     pushButtonB.setPressedState(button_mode_rise_on_click);
            // #endif
            // #ifdef PIN_BUTTON_C
            //     pushButtonC.setPressedState(button_mode_rise_on_click);
            // #endif
        }

        void setDebugTimes(bool value) {
            this->debug_times = value;
        }
        bool isDebugTimes() {
            return this->debug_times;
        }
        void setProfileEnable(bool value) {
            this->profile_enable = value;
        }
        bool isProfileEnable() {
            return this->profile_enable;
        }

        void set_default_textsize(int textSize) {
            tft->set_default_textsize(textSize);
            this->recalculate_bottoms = true;
        }
        int get_default_textsize() {
            return tft->getTextSize();
        }

        bool hide_pinned = false;
        int expand_pinned_level() {
            if (hide_pinned)
                return 0;
            if (!this->get_selected_page()->scrollable)
                return 1;
            return 2;
        }
        void set_hide_pinned(bool value) {
            this->hide_pinned = value;
        }
        bool get_hide_pinned() {
            return this->hide_pinned;
        }

        enum {
            NORMAL = 0,
            DISPLAY_ONE = 1
        };

        int mode = NORMAL;

        char last_message[MENU_MESSAGE_MAX] = ""; //...started up...";
        uint32_t message_colour = C_WHITE;
        #if MENU_PERF_PARTIAL_UPDATES
            bool message_dirty = true;
            int cached_message_height = -1;
            void mark_message_dirty() {
                message_dirty = true;
            }
            bool should_redraw_message_row() const {
                return message_dirty;
            }
            int get_cached_message_row_height() const {
                return cached_message_height;
            }
            void set_cached_message_row_height(int h) {
                cached_message_height = h;
                message_dirty = false;
            }
            void mark_message_dirty_if_changed(const char *msg, uint16_t colour) {
                if (strncmp(last_message, msg, MENU_MESSAGE_MAX) != 0 || message_colour != colour)
                    message_dirty = true;
            }
        #endif
        DisplayTranslator *tft;

        bool is_item_selected() {
            return this->selected_page->currently_selected!=-1;
        }
        bool is_item_opened() {
            return this->selected_page->currently_opened!=-1;
        }
        bool is_page_opened() {
            return this->opened_page_index!=-1;
        }

        // input-handling stuff
        void knob_turned(int knob_position) {
            Debug_printf("knob_turned %i\n", knob_position);
            //tft->setCursor(0,0);
            //tft->printf("knob %i", knob_position);
            if (knob_position < last_knob_position) {
                //set_bpm(bpm_current-1);
                knob_left();
            } else if (knob_position > last_knob_position) {
                //set_bpm(bpm_current+1);
                knob_right();
            }
            last_knob_position = knob_position;
            // do some action when knob is turned
        }
        bool knob_left() {
            Debug_println("knob_left()");
            if (!is_page_opened()) {
                this->cycle_top_level_page(-1);
            } else if (is_item_opened()) {
                MenuItem* item = selected_page->items->get(selected_page->currently_opened);
                item->knob_left();
                post_input_received(item);
            } else {
                select_previous_selectable_item();
                post_input_received();  // REDRAW_ON_ANY_INPUT only — SELECTION/DESELECTION handled in display()
            }
            /*if (debug) {
                char msg[MENU_MESSAGE_MAX] = "";
                sprintf(msg, "knob_left to %i", selected_page->currently_selected);
                set_last_message(msg);
            }*/
            return true;
        }
        bool knob_right() {
            Debug_println("knob_right()");
            if (!is_page_opened()) {
                this->cycle_top_level_page(1);
            } else if (is_item_opened()) {
                MenuItem* item = selected_page->items->get(selected_page->currently_opened);
                item->knob_right();
                post_input_received(item);
            } else {
                select_next_selectable_item();
                post_input_received();  // REDRAW_ON_ANY_INPUT only
            }
            /*if (debug) {
                char msg[MENU_MESSAGE_MAX] = "";
                sprintf(msg, "knob_left to %i", selected_page->currently_selected);
                set_last_message(msg);
            }*/
            return true;
        }

        void select_first_selectable_item() {
            this->selected_page->currently_selected = -1;
            if (this->selected_page==nullptr || this->selected_page->items==nullptr)
                return;
            //this->select_next_selectable_item();
            if (this->selected_page->items->size()==0)
                return;
            int idx = 0;
            // Serial.printf("select_first_selectable_item on page %s with %i items - selectable_count=%i\n", selected_page->title, selected_page->items->size(), selected_page->items->selectable_count());
            for (auto* item : *selected_page->items) {
                // Serial.printf("select_first_selectable_item on page %s checking item %i (%s) selectable=%i\n", selected_page->title, idx, item->label, item->is_selectable());
                if (item->is_selectable()) {
                    //if (Serial) Serial.printf("select_first_selectable_item on page %s found a selectable item at %i!\n", selected_page->title, idx);
                    selected_page->currently_selected = idx;
                    if (this->selected_page->selectable_count() == 1) {
                        Serial_printf("found only one openable item, so opening it too!\n", selected_page->title, idx);
                        //selected_page->currently_opened = selected_page->currently_selected;
                        if (item->is_openable()) {
                            button_select(); button_select_released();
                        }
                    }
                    return;
                }
                ++idx;
            }
            //if (Serial) Serial.println("select_first_selectable_item didn't find anything to select!");
        }
        void select_next_selectable_item() {
            int found = this->find_next_selectable_item();
            //Serial.printf("select_next_selectable_item found %i\n", found); Serial_flush();
            this->selected_page->currently_selected = found;
        }
        int find_next_selectable_item() {
            if (this->selected_page==nullptr || this->selected_page->items==nullptr)
                return -1;

            int current = this->selected_page->currently_selected;
            const int size = this->selected_page->items->size();
            if (size<=0)
                return -1;

            if (current < -1 || current >= size)
                current = -1;

            //Serial.printf("find_next_selectable_item on page %i, starting with current=%i and size=%i..\n", this->opened_page_index, current, size);
            for (int step = 1 ; step <= size ; step++) {
                const int idx = (current + step + size) % size;
                if (this->selected_page->items->get(idx)->is_selectable())
                    return idx;
            }

            // nothing found selectable - but if currently selected is selectable then just use that
            if (current>=0 && this->selected_page->items->get(current)->is_selectable())
                return current;

            //Serial.println("nothing selectable found, returning -1!");
            return -1;
        }
        void select_previous_selectable_item() {
            int found = this->find_previous_selectable_item();
            this->selected_page->currently_selected = found;
        }
        int find_previous_selectable_item() {
            if (this->selected_page==nullptr || this->selected_page->items==nullptr)
                return -1;

            int current = this->selected_page->currently_selected;
            const int size = this->selected_page->items->size();
            if (size<=0)
                return -1;

            if (current < 0 || current >= size)
                current = 0;

            for (int step = 1 ; step <= size ; step++) {
                const int idx = (current - step + size) % size;
                if (this->selected_page->items->get(idx)->is_selectable()) {
                    return idx;
                }
            }

            // nothing found selectable - but if currently selected is selectable then just use that
            if (current>=0 && this->selected_page->items->get(current)->is_selectable())
                return current;

            //Serial.println("not found, returning -1");
            return -1;
        }

        bool button_select() {
            Debug_printf("Menu#button_select() on item %i\n", selected_page->currently_selected);
            if (!is_page_opened()) {
                open_page(selected_page_index);
            } else if (!is_item_opened()) {
                Debug_printf("button_select with currently_opened menuitem -1 - opening %i\n", selected_page->currently_selected);
                MenuItem* sel = selected_page->items->get(selected_page->currently_selected);
                if (sel->action_opened()) {
                    selected_page->currently_opened = selected_page->currently_selected;
                    return false;  // REDRAW_ON_OPEN will fire in display()
                }
                // action_opened() returned false: item handled the click inline without opening
                // (e.g. direct toggle, ActionItem). Post an input event so it redraws immediately.
                post_input_received(sel);
            } else {
                Debug_printf("Menu#button_select() subselecting already-opened %i (%s)\n", selected_page->currently_opened, selected_page->items->get(selected_page->currently_opened)->label);
                MenuItem* item = selected_page->items->get(selected_page->currently_opened);
                post_input_received(item);
                if (item->button_select())
                    button_back();
            }
            return true;
        }
        bool button_select_released() {
            Debug_printf("Menu#button_select_released() on item %i\n", selected_page->currently_selected);
            if (!is_page_opened()) {
                // do nothing?
            } else if (!is_item_opened()) {
                // do nothing (opening is handled in button_select)
            } else {
                Debug_printf("Menu#button_select_released() subselecting already-opened %i (%s)\n", selected_page->currently_opened, selected_page->items->get(selected_page->currently_opened)->label);
                MenuItem* item = selected_page->items->get(selected_page->currently_opened);
                post_input_received(item);
                if (item->button_select_released())
                    button_back();
            }
            return true;
        }

        bool back_held = false; // variable for tracking whether a longpress is currently being processed, so that we don't continue to call longpress unnecessarily
        bool button_back() {
            Debug_println(F("button_back()"));
            back_held = false;
            if (!is_page_opened()) {
                // already at top level - do nothing?
            } else if (is_item_opened() && !selected_page->items->get(selected_page->currently_opened)->button_back()) {
                // an item is opened, and it responded false to button_back()
                Debug_printf("back with currently_opened menuitem %i and no subhandling, setting to -1\n", selected_page->currently_opened); 
                selected_page->currently_opened = -1;
                // mirror select_first_selectable_item(): only auto-close if entering would have auto-opened the sole item
                if (selected_page->selectable_count()==1) {
                    opened_page_index = -1;
                    selected_page->currently_selected = selected_page->currently_opened = -1;
                }
            } else if (!is_item_opened()) {
                // no item is opened
                Debug_printf("back pressed but already at top level with currently_opened menuitem %i\n", selected_page->currently_opened); //setting to -1\n", currently_opened);
                selected_page->currently_selected = -1;
                opened_page_index = -1;
            } else {
                Debug_printf("back with currently_opened menuitem %i, handled by selected\n", selected_page->currently_opened); //setting to -1\n", currently_opened);
            }
            // tft->clear(true);   // TODO: don't rely on this
            return true;
        }
        bool button_back_longpress() {
            // unwind any popup or overlay state before triggering a quickjump
            this->close_overlay();
            if (!back_held) {
                back_held = true;
                quickjump_button_pressed();
            }
            return false;
        }
        // One Back long-press from a non-panel input (remote viewer, USB keyboard...) that has
        // already done its own short/long timing and reports each hold exactly once.  The panel
        // re-arms back_held on its own button press; other sources re-arm it here.
        bool button_back_hold() {
            back_held = false;
            return button_back_longpress();
        }
        bool button_right() {
            Debug_println("button_right()");
            if (!is_page_opened()) {
                open_page(selected_page_index);
            } else {
                if (is_item_opened()) {
                    MenuItem* item = selected_page->items->get(selected_page->currently_opened);
                    if (item->button_right()) {
                        Debug_printf("right with currently_opened menuitem %i subhandled!\n", selected_page->currently_opened);
                    } else {
                        Debug_printf("right with currently_opened menuitem %i not subhandled!\n", selected_page->currently_opened);
                    }
                    post_input_received(item);
                } else if (is_item_selected()) {
                    Serial_printf("right with nothing currently_opened!\n"); //setting to -1\n", currently_opened);
                    MenuItem* item = selected_page->items->get(selected_page->currently_selected);
                    if (item->button_right_unopened()) {
                        Serial_printf("right with currently_selected menuitem %i subhandled!\n", selected_page->currently_selected);
                    } else {
                        Serial_printf("right with currently_selected menuitem %i not subhandled!\n", selected_page->currently_selected);
                    }
                    post_input_received(item);
                }
            }
            // an item may have asked for a contextual jump; do it now that it's finished
            perform_pending_jump();
            return true;
        }

        FLASHMEM int get_num_panels() {
            return this->selected_page->items->size();
        }

        FLASHMEM
        void set_screen_height_cutoff(int cutoff) {
            this->screen_height_cutoff = cutoff;
            this->screen_height_cutoff_ratio = -1.0f;   // absolute value: not rescaled on inset change
            this->screen_height_cutoff_is_default = false;
        }

        FLASHMEM
        void set_screen_height_cutoff(float cutoff) {
            this->screen_height_cutoff = (int)(cutoff * ((float)tft->height()-(3 * tft->getRowHeight())));
            this->screen_height_cutoff_ratio = cutoff;
            this->screen_height_cutoff_is_default = false;
        }

        // Reserve a strip at the bottom of the physical screen (e.g. the context-help footer).
        // tft->height() then reports the usable height, so all layout follows automatically;
        // this also rescales the scroll cutoff and forces re-measurement + a full repaint.
        void set_bottom_inset(int pixels) {
            if (tft->get_bottom_inset() == pixels) return;
            tft->set_bottom_inset(pixels);
            if (this->screen_height_cutoff_ratio >= 0.0f)
                this->set_screen_height_cutoff(this->screen_height_cutoff_ratio);
            else if (this->screen_height_cutoff_is_default)
                this->screen_height_cutoff = (int)(0.75f*(float)tft->height());
            this->recalculate_bottoms = true;
            this->deferred_full_clear = true;
        }

        // FLASHMEM // void setup_menu() causes a section type conflict with int Menu::add_page(const char*, uint16_t)
        void set_page_header(const char *text, int header_text_size = 2) {
            if (selected_page) {
                selected_page->header_text = text;
                selected_page->header_text_size = header_text_size;
            }
        }

        int add_page(const char *title, uint16_t colour = C_WHITE, bool scrollable = true, const char *group_name = "Default") {
            //Serial.printf("add_page(%s) has current size of %i\n", title, this->pages->size());
            return insert_page(title, this->pages->size()>0 ? this->pages->size() : 0, colour, scrollable, group_name);
        }
        //FLASHMEM //causes a section type conflict with 'virtual void DeviceBehaviour_Keystep::setup_callbacks()'
        int insert_page(const char *title, unsigned int position, uint16_t colour = C_WHITE, bool scrollable = true, const char *group_name = "Default") {
            //Serial.printf("insert_page() passed position %i\n", position);
            if (position > this->pages->size()) 
                position = this->pages->size();

            page_t *p = new page_t;
            size_t title_len = strlen(title);
            char *title_copy = (char *)malloc(title_len + 1);
            if (title_copy != nullptr) {
                strncpy(title_copy, title, title_len);
                title_copy[title_len] = '\0';
                p->title = title_copy;
            } else {
                p->title = title;
            }
            p->title_len = (uint8_t)((title_len > 255) ? 255 : title_len);
            p->colour = colour;
            p->scrollable = scrollable;

            const uint16_t previous_size = this->pages->size();
            this->pages->add(position, p);
            if (this->pages->size() == previous_size) {
                free(title_copy);
                delete p;
                return -1;
            }

            this->add_page_to_group(p, group_name);
            p->items = new MenuItemList();
            this->select_page(position);
            return position;
        }

        void add_page_to_group(page_t* page, const char* group_name) {
            // find the group with the given name, or create it if it doesn't exist
            page_group_t* group = nullptr;
            for (unsigned int i = 0; i < this->groups->size(); i++) {
                if (strcmp(this->groups->get(i)->group_name, group_name) == 0) {
                    group = this->groups->get(i);
                    break;
                }
            }
            if (group == nullptr) {
                group = new page_group_t;
                group->group_name = group_name;
                this->groups->add(group);
            }
            group->add_page(page);
        }

        FLASHMEM void setup_display() {
            Debug_println("setup_display about to do tft->setup().."); Serial_flush();
            tft->setup();
            Debug_println("tft->setup() done!"); Serial_flush();
        }
        #ifndef GDB_DEBUG
        FLASHMEM 
        #endif
        void start() {
            tft->start();
        }

        void close_overlay() {
            if (active_overlay_item != nullptr) {
                //active_overlay_item->close_overlay(); // todo: mebbe we want to do something here to notify the item that its overlay is closing?
                active_overlay_item = nullptr;
                active_overlay_y = 0;
            }
        }

        static const int NUM_QUICK_PAGE_HISTORY = 20;
        int16_t recent_quick_pages[NUM_QUICK_PAGE_HISTORY] = {};
        int16_t pinned_quick_pages[NUM_QUICK_PAGE_HISTORY] = {};
        int recent_quick_page_count = 0;
        int pinned_quick_page_count = 0;
        int quick_page_history_total = 0;
        int quick_page_history_generation = 0;
        int quick_page_index = -1;
        int all_page_index = -1;

        void update_quick_page_history_total() {
            quick_page_history_total = recent_quick_page_count;
            for (int i = 0; i < pinned_quick_page_count; i++) {
                bool already_recent = false;
                for (int j = 0; j < recent_quick_page_count; j++) {
                    if (pinned_quick_pages[i] == recent_quick_pages[j]) {
                        already_recent = true;
                        break;
                    }
                }
                if (!already_recent)
                    quick_page_history_total++;
            }
        }

        // Record permanent shortcuts separately from most-recently-used pages.
        void remember_opened_page(int page_index = -1, bool permanently = false) {
            if (page_index==-1)
                page_index = selected_page_index;
            if (page_index < 0 || page_index >= (int)pages->size()) {
                Debug_printf("QuickJump cannot remember invalid page index %i\n", page_index);
                return;
            }
            if (page_index == quick_page_index)
                return;

            if (permanently) {
                for (int i = 0; i < pinned_quick_page_count; i++) {
                    if (pinned_quick_pages[i] == page_index)
                        return;
                }
                if (pinned_quick_page_count >= NUM_QUICK_PAGE_HISTORY) {
                    Debug_printf("QuickJump pinned page list is full; cannot pin page %i\n", page_index);
                    return;
                }
                pinned_quick_pages[pinned_quick_page_count++] = page_index;
                update_quick_page_history_total();
                return;
            }

            int existing_index = recent_quick_page_count;
            for (int i = 0; i < recent_quick_page_count; i++) {
                if (recent_quick_pages[i] == page_index) {
                    existing_index = i;
                    break;
                }
            }

            if (existing_index == recent_quick_page_count &&
                recent_quick_page_count < NUM_QUICK_PAGE_HISTORY)
                recent_quick_page_count++;

            int last_index = recent_quick_page_count - 1;
            if (last_index >= NUM_QUICK_PAGE_HISTORY)
                last_index = NUM_QUICK_PAGE_HISTORY - 1;
            int shift_from = existing_index < last_index ? existing_index : last_index;
            for (int i = shift_from; i > 0; i--)
                recent_quick_pages[i] = recent_quick_pages[i - 1];
            recent_quick_pages[0] = page_index;
            update_quick_page_history_total();
        }
        page_t *get_page(unsigned int page_index) {
            if (page_index < 0 || page_index >= pages->size())
                return nullptr;
            return pages->get(page_index);
        }

        page_t *get_quick_page(unsigned int page_index) {
            update_quick_page_history_total();
            if (page_index >= (unsigned int)quick_page_history_total)
                return nullptr;

            int stored_page_index = -1;
            if (page_index < (unsigned int)recent_quick_page_count) {
                stored_page_index = recent_quick_pages[page_index];
            } else {
                unsigned int pinned_index = page_index - recent_quick_page_count;
                for (int i = 0; i < pinned_quick_page_count; i++) {
                    bool already_recent = false;
                    for (int j = 0; j < recent_quick_page_count; j++) {
                        if (pinned_quick_pages[i] == recent_quick_pages[j]) {
                            already_recent = true;
                            break;
                        }
                    }
                    if (!already_recent) {
                        if (pinned_index == 0) {
                            stored_page_index = pinned_quick_pages[i];
                            break;
                        }
                        pinned_index--;
                    }
                }
            }
            return stored_page_index >= 0 ? get_page(stored_page_index) : nullptr;
        }
        void setup_quickjump();
        // Toggle between the current page and QuickJump history.
        void quickjump_button_pressed() {
            if (quick_page_index < 0)
                return;

            this->unwind_page_opened_state(this->selected_page);
            if (selected_page_index == quick_page_index) {
                int return_to = before_quickjump_page_index;
                before_quickjump_page_index = -1;
                if (return_to >= 0 && return_to < (int)pages->size())
                    this->open_page(return_to);
                return;
            }

            before_quickjump_page_index = selected_page_index;
            remember_opened_page(selected_page_index);
            quick_page_history_generation++;
            this->open_page(quick_page_index);
        }
        void quickjump_to_previous() {
            if (before_quickjump_page_index >= 0 && before_quickjump_page_index < (int)pages->size()) {
                this->open_page(before_quickjump_page_index);
                before_quickjump_page_index = -1;
            }
        }
        void quickjump_to_page(int page_index) {
            if (page_index < 0 || page_index >= (int)pages->size())
                return;
            this->open_page(page_index, false);
        }
        // Open a related page; the caller remains in the recent-page history.
        void jump_to_page_with_return(int page_index) {
            if (page_index < 0 || page_index >= (int)pages->size()) return;
            this->open_page(page_index, true);
        }

        // ---- contextual "Go to" (see menu_jump.h) ----
        // Items call menu_jump_to() from inside their input handlers; the page switch is
        // deferred to the end of button_right() so the item isn't unwound while it's running.
        int16_t pending_jump_page_index = -1;
        bool request_jump(page_t *page) {
            const int index = page != nullptr ? get_index_for_page(page) : -1;
            if (index < 0)
                return false;
            if (index == selected_page_index) {
                this->set_last_message("Already on that page");
                this->set_message_colour(YELLOW);
                return true;
            }
            pending_jump_page_index = (int16_t)index;
            return true;
        }
        void perform_pending_jump() {
            const int index = pending_jump_page_index;
            pending_jump_page_index = -1;
            if (index < 0 || index >= (int)pages->size())
                return;
            this->close_overlay();
            this->jump_to_page_with_return(index);
            char message[MENU_MESSAGE_MAX];
            snprintf(message, sizeof(message), "Go to %s", get_selected_page_title());
            this->set_last_message(message);
            this->set_message_colour(GREEN);
        }

        #if ENABLE_MENU_CONTEXT_HELP
            // ---- Context-sensitive help footer (see menu_context_help.h) ----
            bool help_enabled = false;
            // Left edge of each input group as % of screen width, in physical order:
            // [0] encoder (turn+push), [1] Back (short+hold), [2] Select.  -1 = input not fitted.
            int8_t help_anchor[3] = { 0, 38, 76 };  // fits 6-letter verbs per action at 240px
            MenuHelpSnapshot help_snapshot;
            uint32_t help_drawn_hash = 0;
            bool help_repaint = true;       // force a repaint next frame
            bool help_overdrawn = false;    // something drew past tft->height() this frame

            // two textsize-0 rows + divider + padding
            int get_help_footer_height() {
                return tft->getSingleRowHeight() * 2 + 5;
            }
            void set_context_help(bool enabled) {
                this->help_enabled = enabled;
                this->set_bottom_inset(enabled ? get_help_footer_height() : 0);
                this->help_repaint = true;
            }
            bool is_context_help_enabled() const { return help_enabled; }
            // Configure where each physical input's group is drawn (percent of width), so the
            // footer mirrors the hardware layout.  Pass -1 for an input the device doesn't have.
            void set_context_help_anchors(int8_t encoder, int8_t back, int8_t select) {
                help_anchor[0] = encoder;
                help_anchor[1] = back;
                help_anchor[2] = select;
                help_repaint = true;
            }

            MenuHelpContext get_help_context() {
                MenuHelpContext ctx;
                ctx.quickjump_available = quick_page_index >= 0 &&
                    (selected_page_index != quick_page_index || before_quickjump_page_index >= 0);
                ctx.quickjump_returns = quick_page_index >= 0 && selected_page_index == quick_page_index;
                if (!is_page_opened())
                    ctx.phase = HELP_PHASE_ROOT;
                else if (!is_item_opened())
                    ctx.phase = HELP_PHASE_PAGE;
                else
                    ctx.phase = HELP_PHASE_ITEM;
                return ctx;
            }

            // Resolve what each input does right now, following the same dispatch path as
            // knob_left/right, button_select, button_back(+longpress) and button_right above.
            void describe_help(MenuHelpBuilder &help) {
                help.reset();
                MenuHelpContext ctx = get_help_context();
                if (ctx.quickjump_available)
                    help.set(HELP_BACK_HOLD, ctx.quickjump_returns ? HELP_VERB_RETURN : HELP_VERB_JUMP);
                if (selected_page == nullptr)
                    return;
                help.set_name(selected_page->title);

                if (ctx.phase == HELP_PHASE_ROOT) {
                    // knob cycles pages; push and Select both open_page(); short Back does nothing
                    help.set_context("Page %i/%i", selected_page_index + 1, (int)pages->size());
                    help.set(HELP_TURN, HELP_VERB_PAGES);
                    help.set(HELP_PUSH, HELP_VERB_OPEN);
                    help.set(HELP_SELECT, HELP_VERB_OPEN);
                    return;
                }

                MenuItemList *items = selected_page->items;
                const int count = items != nullptr ? (int)items->size() : 0;
                // button_back(): closing the only selectable item also closes the page
                const bool sole_item = selected_page->selectable_count() == 1;

                if (ctx.phase == HELP_PHASE_PAGE) {
                    help.set(HELP_TURN, HELP_VERB_SELECT);
                    help.set(HELP_BACK, HELP_VERB_PAGES);
                    const int selected = selected_page->currently_selected;
                    if (selected < 0 || selected >= count)
                        return;
                    // push -> action_opened(); Select -> button_right_unopened() (no-op unless the item says)
                    MenuItem *item = items->get(selected);
                    ctx.item_state = HELP_ITEM_SELECTED;
                    help.set(HELP_PUSH, HELP_VERB_OPEN);
                    help.lock(HELP_TURN);
                    help.lock(HELP_BACK);
                    help.lock(HELP_BACK_HOLD);
                    item->describe_help_with_callback(ctx, help);
                    help.set_locks(0);
                    return;
                }

                // an item is opened: it receives everything
                const int opened = selected_page->currently_opened;
                if (opened < 0 || opened >= count)
                    return;
                ctx.item_state = HELP_ITEM_OPENED;
                help.set(HELP_BACK, sole_item ? HELP_VERB_PAGES : HELP_VERB_CLOSE);
                items->get(opened)->describe_help_with_callback(ctx, help);
            }

            // Paint the footer into [tft->height(), tft->full_height()).  Defined in menuClass.cpp.
            void draw_help_footer();
        #endif

        // get the index of a page based on title string; returns -1 if not found
        // todo: its plausible that we could have multiple pages with the same title.. so we might want to rework this a bit.
        int get_page_index_for_name(const char *title) {
            int idx = 0;
            for (auto* page : *pages) {
                if (strcmp(page->title, title)==0)
                    return idx;
                ++idx;
            }
            return -1;
        }
        int get_number_pages() {
            return pages->size();
        }
        int get_index_for_page(page_t *page) {
            int idx = 0;
            for (auto* p : *pages) {
                if (p==page)
                    return idx;
                ++idx;
            }
            return -1;
        }

        page_t *get_previous_page() {
            if (pages->size()==0)
                return nullptr;
            int previous_page_index = selected_page_index - 1;
            if (previous_page_index < 0)
                previous_page_index = pages->size() - 1;
            return pages->get(previous_page_index);
        }
        page_t *get_selected_page() {
            return this->selected_page;
        }
        bool transfer_opened_item(MenuItem *from, MenuItem *to) {
            if (from == nullptr || to == nullptr || from == to || selected_page == nullptr ||
                selected_page->items == nullptr || selected_page->currently_opened < 0)
                return false;
            MenuItem *opened = selected_page->items->get(selected_page->currently_opened);
            if (opened != from)
                return opened != nullptr && opened->transfer_opened_item(from, to);
            for (int index = 0; index < (int)selected_page->items->size(); ++index) {
                if (selected_page->items->get(index) == to) {
                    selected_page->currently_selected = selected_page->currently_opened = index;
                    IF_MENU_PERF_PARTIAL_UPDATES(from->post_event(REDRAW_ON_CLOSE | REDRAW_ON_DESELECTION | REDRAW_ON_INVALIDATE);)
                    IF_MENU_PERF_PARTIAL_UPDATES(to->post_event(REDRAW_ON_OPEN | REDRAW_ON_SELECTION | REDRAW_ON_INVALIDATE);)
                    return true;
                }
            }
            return false;
        }
        page_t *get_next_page() {
            if (pages->size()==0)
                return nullptr;
            int next_page_index = selected_page_index + 1;
            if (next_page_index >= (int)pages->size())
                next_page_index = 0;
            return pages->get(next_page_index);
        }

        void select_next_page() {
            this->opened_page_index = -1;
            if (this->selected_page!=nullptr) 
                this->selected_page->currently_opened = -1;
            //Serial.printf("select_next_page currently on %i\n", this->selected_page_index);
            this->select_page(++this->selected_page_index);
        }
        void select_previous_page() {
            this->opened_page_index = -1;
            if (this->selected_page!=nullptr) 
                this->selected_page->currently_opened = -1;
            //Serial.printf("select_previous_page currently on %i\n", this->selected_page_index);
            this->select_page(this->selected_page_index - 1);
        }

        void select_page_by_name(const char *name, bool unwind = true) {
            select_page(get_page_index_for_name(name), unwind);
        }
        void select_page(unsigned int p, bool unwind = true) {
            // unselect current first
            if (this->selected_page!=nullptr) {
                if (this->selected_page->items != nullptr)
                    for (auto* item : *this->selected_page->items) item->on_hidden();
                if (unwind) {
                    this->unwind_page_opened_state(this->selected_page);
                }
                this->selected_page->currently_selected = this->selected_page->currently_opened = -1;
            }

            this->opened_page_index = -1;
            this->selected_page_index = p;
            if (selected_page_index >= (int)pages->size())
                this->selected_page_index = 0;
            else if (selected_page_index < 0 )
                this->selected_page_index = pages->size() - 1;

            selected_page = pages->get(selected_page_index);
            //Serial.printf("Selected page %i\n", selected_page_index);
        }
        void open_page(unsigned int page_index, bool unwind_current = true, bool unwind_target = true) {
            //Serial.printf("open_page %i\n", page_index);
            page_index = constrain(page_index, (unsigned int)0, (unsigned int)(pages->size() - 1));

            if ((int)page_index == quick_page_index && selected_page_index != quick_page_index)
                before_quickjump_page_index = selected_page_index;

            select_page(page_index, unwind_current);

            // Serial.printf("opening page %i, currently_selected is %i\n", page_index, selected_page->currently_selected);

            // select first selectable item 
            if (selected_page!=nullptr) {
                opened_page_index = page_index;

                if (unwind_target) {
                    select_first_selectable_item();
                    if (selected_page->currently_selected==-1) {
                        // close the page, as couldn't find a selectable item on it!
                        this->opened_page_index = -1;
                    }
                }
            }

            //if (is_page_opened())
            this->remember_opened_page(page_index);

            //Serial.printf("=> currently_selected is now %i\n", selected_page->currently_selected);
        }

        int get_selected_page_index() const {
            return this->selected_page_index;
        }

        int get_opened_page_index() const {
            return this->opened_page_index;
        }

        const char *get_selected_page_title() const {
            return (this->selected_page!=nullptr && this->selected_page->title!=nullptr) ? this->selected_page->title : "";
        }

        const char *get_profile_string() const {
            return this->profile_string;
        }

        bool is_profile_enabled() const {
            return this->profile_enable;
        }


        // add a linkedlist of menuitems; delete the LinkedList object when finished!
        FLASHMEM 
        void add(MenuItemList *items, uint16_t default_fg_colour = C_WHITE) {
            //Serial.println("starting add"); Serial.flush();
            if (items==nullptr) {
                Serial_println("WARNING: nullptr list passed to menu#add, skipping!");
                return;
            }
            for (auto* item : *items) {
                if (item==nullptr) {
                    //Serial.printf("skipping because its nullptr\n");
                    continue;
                }
                //item->set_default_colours(default_fg_colour, BLACK);
                //Serial.printf("setting default_fg_colour %04X on %s\n", default_fg_colour, item->label);
                this->add(item, default_fg_colour);
            }
            items->clear(); 
            delete items;
        }
        /*#ifndef GDB_DEBUG
        FLASHMEM 
        #endif*/
        // FLASHMEM // void setup_menu() causes a section type conflict with void Menu::add(MenuItem*, uint16_t)
        void add(MenuItem *m, uint16_t default_fg_colour = C_WHITE) {
            //Serial.printf("Menu page %i, adding item %i: %s\n", selected_page_index, selected_page->items->size(), m->label);
            if (m!=nullptr) {
                if (m->default_fg==C_WHITE)
                    m->set_default_colours(default_fg_colour, BLACK);
                m->tft = this->tft;
                m->on_add();
                selected_page->items->add(m);
            } else {
                //Serial.println(F("Passed nullptr to menu#add!"));
            }
        }
        FLASHMEM void add_pinned(PinnedPanelMenuItem *m) {
            if (pinned_panel==nullptr) {
                // first pinned panel, just add it 
                if (m!=nullptr) {
                    m->tft = this->tft;
                    m->on_add();
                }
                pinned_panel = m;
            } else {
                // second pinned panel, jump through some hoops to add both
                DoublePinnedPanelMenuItem *dpp = new DoublePinnedPanelMenuItem(pinned_panel, m);
                if (m!=nullptr) {
                    m->tft = this->tft;
                    m->on_add();
                }
                this->pinned_panel = dpp;
            }
        }

        // set the CircularMessageLog where to store the messages
        FLASHMEM void set_messages_log(CircularMessageLog *messages_log) {
            this->messages_log = messages_log;
        }

        bool has_messages_log() const {
			return messages_log != nullptr;
        }

        #if ENABLE_MENU_FLASH
            void queue_flash_message(const MenuFlashMessage &message, uint32_t now = 0) {
                flash_messages.submit(message, now);
            }

            void clear_flash_group(uint32_t group_id) {
                flash_messages.clear_group(group_id);
            }

            void shorten_flash_group(uint32_t group_id, uint32_t now, uint32_t remaining_ms) {
                flash_messages.shorten_group(group_id, now, remaining_ms);
            }
        #endif

        // add message to the message history
        void add_message(const char *msg, int page_index = -1) {
            if (this->messages_log!=nullptr) {
                this->messages_log->add(msg, page_index);
            }
        }

        // set the colour of the message (ie red / green for error / success)
        void set_message_colour(uint16_t colour) {
            IF_MENU_PERF_PARTIAL_UPDATES(if (message_colour != colour) mark_message_dirty();)
            message_colour = colour;
        }
        // set the message to display at top of display
        void set_last_message(
            const char *msg,
            uint16_t colour = C_WHITE,
            int page_index = -1,
            bool log_to_history = true
        ) {
            IF_MENU_PERF_PARTIAL_UPDATES(mark_message_dirty_if_changed(msg, colour);)
            strncpy(last_message, msg, MENU_MESSAGE_MAX);
            last_message[MENU_MESSAGE_MAX - 1] = '\0';
            this->set_message_colour(colour);
            if (log_to_history)
                this->add_message(msg, page_index);
        }

        // render the last message to screen in the correct colours etc
        int draw_message() {
            tft->setTextSize(tft->default_textsize);
            const int start_y = tft->getCursorY();
            const int row_h = tft->getRowHeight();
            #if MENU_PERF_PARTIAL_UPDATES
                const int min_reserved_h = row_h + 3;
                if (!should_redraw_message_row() && get_cached_message_row_height() > 0) {
                    const int cached_h = get_cached_message_row_height();
                    const int advance_h = (cached_h > min_reserved_h) ? cached_h : min_reserved_h;
                    tft->setCursor(0, start_y + advance_h);
                    #if ENABLE_MENU_FLASH
                        flash_content_top = tft->getCursorY();
                    #endif
                    return tft->getCursorY();
                }
            #endif

            //tft.setCursor(0,0);
            // draw the last status message
            tft->setCursor(0, start_y);
            tft->setTextColor(message_colour,BLACK);
            bool was_wrap = tft->isTextWrap();
            tft->setTextWrap(false);
            tft->printf(tft->get_message_format(), last_message);
            tft->setTextWrap(was_wrap);

            int target_y = tft->getCursorY();
            if (target_y < start_y + row_h)
                target_y = start_y + row_h;
            target_y += 3;
            tft->setCursor(0, target_y);  // keep spacing below status line stable

            #if ENABLE_MENU_FLASH
                flash_content_top = tft->getCursorY();
            #endif
            IF_MENU_PERF_PARTIAL_UPDATES(set_cached_message_row_height(target_y - start_y);)

            return tft->getCursorY();
        }

        // draw the menu display
        int display();

        // display the 'pinned' controls
        int display_pinned();
        
        // call when ticks have updated, to notify all menuitem controls in case they need to do something
        void update_ticks(unsigned long ticks) {
            // avoid updating twice for the same tick
            static uint32_t last_updated_ticks = 0;
            if (ticks==last_updated_ticks)
                return;
            
            #if MENU_PERF_PARTIAL_UPDATES
            {
                // Auto-detect step/beat/bar boundaries using bpm.h macros.
                // BPM_PHASE_TICKS adjusts for time-signature phase offset when ENABLE_TIME_SIGNATURE is active.
                // Every tick: items with REDRAW_ON_TICK (e.g. REDRAW_LIVE) always get this.
                pending_page_events |= REDRAW_ON_TICK;
                const uint32_t cur  = BPM_PHASE_TICKS(ticks);
                const uint32_t prev = BPM_PHASE_TICKS(last_updated_ticks);
                if (TICKS_PER_STEP > 0 && (cur / TICKS_PER_STEP) != (prev / TICKS_PER_STEP))
                pending_page_events |= REDRAW_ON_STEP;
                if (PPQN > 0 && (cur / PPQN) != (prev / PPQN))
                pending_page_events |= REDRAW_ON_BEAT;
                if (TICKS_PER_BAR > 0 && (cur / TICKS_PER_BAR) != (prev / TICKS_PER_BAR))
                pending_page_events |= REDRAW_ON_BAR;
            }
            #endif

            last_updated_ticks = ticks;

            if (pinned_panel!=nullptr)
                pinned_panel->update_ticks(ticks);

            //Serial.printf("update_ticks %i...\n", ticks);
            for (auto* page : *this->pages) {
                for (auto* item : *page->items) {
                    item->update_ticks(ticks);
                }
            }
            //Serial.printf("updated_ticks %i\n", ticks);
        }

        /// Signal a clock step. The event will be delivered to the current page's items at the next display() call.
        void on_step()             { pending_page_events |= REDRAW_ON_STEP; }

        /// Signal a beat (quarter-note boundary). Delivered to current page at next display().
        void on_beat()             { pending_page_events |= REDRAW_ON_BEAT; }

        /// Signal a bar/measure boundary. Delivered to current page at next display().
        void on_bar()              { pending_page_events |= REDRAW_ON_BAR; }

        /// Signal a transport/BPM change (start/stop/continue/restart, BPM edit).
        /// Delivered to current page's items at next display().
        void on_bpm_clock_change() { pending_page_events |= REDRAW_ON_BPM_CLOCK_CHANGE; }

        // check encoder and buttons and fire off events if necessary
        void poll_inputs() {
            #ifdef ENCODER_KNOB_L
                static int last_knob_read = 0, new_knob_read;
                #ifdef ENCODER_DURING_SETUP // if knob is a pointer to an Encoder; so that we can instantiate the knob at runtime on eg RP2040 earlephilhower so that interrupts dont get trashed https://github.com/PaulStoffregen/Encoder/pull/85
                    new_knob_read = knob->read() / ENCODER_STEP_DIVISOR;
                #else
                    new_knob_read = knob.read() / ENCODER_STEP_DIVISOR;
                #endif
                if (new_knob_read!=last_knob_read) {
                    const int delta = new_knob_read - last_knob_read;
                    this->pending_knob_steps += delta;
                    last_knob_read = new_knob_read;
                }
            #endif
            #ifdef PIN_BUTTON_A
                if (pushButtonA.update()) {
                    if ( pushButtonA.pressed() ) {
                        this->pending_select_press = true;
                        pending_page_events |= REDRAW_ON_ANY_INPUT;
                    } else if ( pushButtonA.released() ) {
                        this->pending_select_release = true;
                    }
                }
            #endif
            #ifdef PIN_BUTTON_B
                if (pushButtonB.update()) {
                    if (pushButtonB.pressed()) {
                        back_held = false;
                    } else if ( pushButtonB.released() && pushButtonB.previousDuration()<=LONGPRESS_MILLIS) {
                        this->pending_back_short = true;
                        pending_page_events |= REDRAW_ON_ANY_INPUT;
                    } else if ( pushButtonB.released() && pushButtonB.previousDuration()>LONGPRESS_MILLIS && !back_held ) {
                        // The loop stalled longer than LONGPRESS_MILLIS (e.g. deferred recomputes),
                        // so the regular else-if below never fired while the button was held.
                        // Catch the long-press here on release instead.
                        this->pending_back_long = true;
                    }
                } else if ( pushButtonB.isPressed() && pushButtonB.currentDuration()>LONGPRESS_MILLIS ) {
                    this->pending_back_long = true;
                }                    
            #endif
            #ifdef PIN_BUTTON_C
                if (pushButtonC.update()) {
                    if ( pushButtonC.pressed() ) {
                        this->pending_right_press = true;
                    } /*else if (pushBufttonC.fell()) {
                        button_right_released();
                    }*/
                }
            #endif
        }

        #ifdef ENABLE_BUTTON_MATRIX
            button_matrix_event_callback_func on_button_matrix_event[4][4] = {
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },

                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },

                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },

                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); },
                [=](int x, int y, bool pressed){ Serial_printf("button_matrix_event %i,%i %s\n", x, y, pressed ? "pressed" : "released"); }
            };
            void dispatch_button_matrix_event(int x, int y, bool pressed) {
                this->on_button_matrix_event[x][y](x, y, pressed);
            }
            void register_button_matrix_event_callback(int x, int y, button_matrix_event_callback_func callback) {
                this->on_button_matrix_event[x][y] = callback;
            }
            void set_button_matrix_state(int x, int y, bool pressed) {
                if (pressed != this->last_button_matrix_state[x][y]) {
                    this->pending_button_matrix[x][y] = pressed;
                    this->pending_button_matrix_changed[x][y] = true;
                    this->last_button_matrix_state[x][y] = this->pending_button_matrix[x][y];
                }
            }
            bool is_keypad_enabled() {
                return this->keypad_enabled;
            }
            void set_keypad_enabled(bool enabled = true) {
                this->keypad_enabled = enabled;
            }
        #endif

        void dispatch_polled_inputs() {
            while (this->pending_knob_steps < 0) {
                this->knob_left();
                this->pending_knob_steps++;
            }
            while (this->pending_knob_steps > 0) {
                this->knob_right();
                this->pending_knob_steps--;
            }

            if (this->pending_select_press) {
                this->pending_select_press = false;
                button_count++;
                this->button_select();
            }
            if (this->pending_select_release) {
                this->pending_select_release = false;
                this->button_select_released();
            }
            if (this->pending_back_short) {
                this->pending_back_short = false;
                button_count++;
                this->button_back();
            }
            if (this->pending_back_long) {
                this->pending_back_long = false;
                this->button_back_longpress();
            }
            if (this->pending_right_press) {
                this->pending_right_press = false;
                button_count++;
                this->button_right();
            }
            #ifdef ENABLE_BUTTON_MATRIX
                if(this->is_keypad_enabled()) {
                    for (int x = 0 ; x < 4 ; x++) {
                        for (int y = 0 ; y < 4 ; y++) {
                            //if (this->pending_button_matrix[x * 4 + y] != this->last_button_matrix_state[x * 4 + y]) {
                            if (this->pending_button_matrix_changed[x][y]) {
                                if (this->pending_button_matrix[x][y]) {
                                    // button was already pressed, so this is a release
                                    this->dispatch_button_matrix_event(x, y, false);
                                } else {
                                    // button was not already pressed, so this is a press
                                    this->dispatch_button_matrix_event(x, y, true);
                                }
                                pending_button_matrix_changed[x][y] = false;
                            }
                        }
                    }
                }
            #endif
        }

        void update_inputs() {
            this->poll_inputs();
            this->dispatch_polled_inputs();
        }

        uint16_t get_next_colour() {
            static int index = 0;
            // https://rgbcolorpicker.com/565/table
            static const uint16_t colours[] = {
                tft->rgb(255,200,200),  // bright pastel colours
                tft->rgb(200,255,200),
                tft->rgb(200,200,255),
                tft->rgb(200,255,255),
                tft->rgb(255,200,255),
                tft->rgb(255,255,200),
                tft->rgb(255,100,100),
                tft->rgb(100,255,100),
                0x867d, // skyblue //tft->rgb(117, 117, 255),
                tft->rgb(255,100,100),
                tft->rgb(255,100,255),
                tft->rgb(100,255,255),
                tft->rgb(255,255,100)
            };
            index%=(sizeof(colours)/sizeof(uint16_t));
            return colours[index++];
        }



    // tell the DisplayTranslator to display its buffer
    void updateDisplay() {
        tft->updateDisplay();
    }

};

extern Menu *menu;
