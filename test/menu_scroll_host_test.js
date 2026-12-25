const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const { removeTree } = require('./host_test_util');

const menuHeader = fs.readFileSync(path.resolve(__dirname, '..', 'include', 'menu.h'), 'utf8');
const submenuHeader = fs.readFileSync(path.resolve(__dirname, '..', 'include', 'submenuitem.h'), 'utf8');
function between(text, begin, finish) {
    const first = text.indexOf(begin);
    const last = text.indexOf(finish, first);
    if (first < 0 || last < 0) throw new Error(`Cannot locate ${begin}`);
    return text.slice(first, last);
}
// viewport maths lives in calculate_menu_viewport() (menu.h); Menu::display() feeds it
// available_height = tft->height() - list_area_start_y, where height() excludes any bottom inset.
const viewportSource = between(menuHeader, 'struct MenuViewportResult {', 'struct page_group_t; // forward declaration for page_t');
const pageTransfer = between(menuHeader, '        bool transfer_opened_item(MenuItem *from, MenuItem *to)', '        page_t *get_next_page()');
const submenuTransfer = between(submenuHeader, '        virtual bool transfer_opened_item(MenuItem *from, MenuItem *to)', '        virtual bool button_select()');
const submenuHidden = between(submenuHeader, '        virtual void on_hidden() override', '        int get_visible_start(');
const submenuVisibleStart = between(submenuHeader, '        int get_visible_start(', '        //bool needs_redraw');
// get_visible_start() plus the real display(), which is what measures the children
const submenuLayout = between(submenuHeader, '        int get_visible_start(', '        virtual void set_overlay_display(');
const pageUnwind = between(menuHeader, '    void unwind_page_opened_state(page_t *page)', '    /// Post REDRAW_ON_OWN_INPUT');
const pageSelect = between(menuHeader, '        void select_page(unsigned int p, bool unwind = true)', '        void open_page(');
const submenuBack = between(submenuHeader, '        virtual bool button_back() override', '        virtual bool button_right_unopened() override');

const source = `
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>
using std::max;
using std::min;
static int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, std::min(value, maximum));
}
struct MenuItem {
    bool separator = false;
    bool is_separator() const { return separator; }
};
struct MenuItemList {
    std::vector<MenuItem> entries;
    size_t size() const { return entries.size(); }
    MenuItem *get(int index) { return &entries.at(index); }
};
${viewportSource}
// mirrors how Menu::display() calls the viewport
static int scroll_start(MenuItemList &items, std::vector<int16_t> &heights, std::vector<int16_t> &bottoms,
                        int selected, int screen_height, int list_start_y = 20) {
    return calculate_menu_viewport(&items, heights.data(), bottoms.data(), selected,
        screen_height - list_start_y, list_start_y, 20, true, true, true, 0, -1, false,
        (int)(0.75f * screen_height), 2).start;
}
static int visible_needed(std::vector<int16_t> &heights, int start, int selected) {
    int needed = 0;
    for (int i = start; i <= selected; ++i) needed += heights[i];
    return needed;
}
int main() {
    MenuItemList items;
    items.entries.resize(12);
    items.entries[4].separator = true;
    items.entries[8].separator = true;
    std::vector<int16_t> heights = {20, 20, 20, 20, 10, 20, 30, 20, 10, 20, 40, 20};
    std::vector<int16_t> bottoms(heights.size());
    int bottom = 20;
    for (size_t i = 0; i < heights.size(); ++i) { bottom += heights[i]; bottoms[i] = bottom; }
    // everything fits => no scroll
    assert(scroll_start(items, heights, bottoms, 11, 400) == 0);
    // selected item always fully visible in the usable area, for full height and with a footer inset
    const int full = 240;
    for (int inset = 0; inset <= 48; inset += 24) {
        const int usable = full - inset;
        for (int selected = 0; selected < (int)heights.size(); ++selected) {
            const int start = scroll_start(items, heights, bottoms, selected, usable);
            assert(start >= 0 && start <= selected);
            assert(visible_needed(heights, start, selected) <= usable - 20);
        }
    }
    std::cout << "Menu viewport checks passed\\n";
}
`;

const transferSource = `
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>
#define IF_MENU_PERF_PARTIAL_UPDATES(statement)
struct MenuItem {
    int hidden = 0;
    int backed = 0;
    virtual ~MenuItem() = default;
    virtual bool transfer_opened_item(MenuItem *, MenuItem *) { return false; }
    virtual void on_hidden() { ++hidden; }
    virtual bool button_back() { ++backed; return false; }
};
struct Items {
    std::vector<MenuItem *> entries;
    size_t size() const { return entries.size(); }
    size_t selectable_count() const { return entries.size(); }
    MenuItem *get(int index) {
        return index >= 0 && index < (int)entries.size() ? entries[index] : nullptr;
    }
    std::vector<MenuItem *>::iterator begin() { return entries.begin(); }
    std::vector<MenuItem *>::iterator end() { return entries.end(); }
};
struct SubMenuItem : MenuItem {
    Items *items = nullptr;
    int currently_opened = -1;
    int currently_selected = -1;
    bool is_opened() const { return currently_opened >= 0; }
${submenuTransfer}
${submenuHidden}
${submenuBack}
};
struct page_t {
    Items *items = nullptr;
    int16_t currently_opened = -1;
    volatile int16_t currently_selected = -1;
};
struct Pages {
    std::vector<page_t *> entries;
    size_t size() const { return entries.size(); }
    page_t *get(int index) { return entries.at(index); }
};
struct Menu {
    page_t *selected_page = nullptr;
    Pages *pages = nullptr;
    int selected_page_index = 0;
    int opened_page_index = 0;
${pageTransfer}
${pageUnwind}
${pageSelect}
};
int main() {
    MenuItem first, second, unrelated;
    Items rows;
    rows.entries = { &first, &second };
    page_t page;
    page.items = &rows;
    page.currently_opened = page.currently_selected = 0;
    Menu menu;
    menu.selected_page = &page;
    assert(!menu.transfer_opened_item(&first, &unrelated));
    assert(page.currently_opened == 0);
    assert(menu.transfer_opened_item(&first, &second));
    assert(page.currently_opened == 1 && page.currently_selected == 1);
    SubMenuItem inner;
    inner.items = &rows;
    inner.currently_opened = inner.currently_selected = 0;
    Items nested;
    nested.entries = { &inner };
    SubMenuItem outer;
    outer.items = &nested;
    outer.currently_opened = outer.currently_selected = 0;
    Items root;
    root.entries = { &outer };
    page.items = &root;
    page.currently_opened = page.currently_selected = 0;
    assert(menu.transfer_opened_item(&first, &second));
    assert(inner.currently_opened == 1 && inner.currently_selected == 1);
    outer.on_hidden();
    assert(first.hidden == 1 && second.hidden == 1 && unrelated.hidden == 0);
    page_t session;
    Pages pages;
    pages.entries = { &page, &session };
    menu.pages = &pages;
    menu.select_page(1);
    assert(menu.selected_page == &session && menu.selected_page_index == 1);
    assert(menu.opened_page_index == -1);
    assert(page.currently_opened == -1 && page.currently_selected == -1);
    assert(inner.currently_opened == -1 && outer.currently_opened == -1);
    assert(first.hidden == 2 && second.hidden == 2 && second.backed == 1);
}
`;

const submenuScrollSource = `
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>
using std::max;
using std::min;
#define MENU_PERF_PARTIAL_UPDATES 1
static int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, std::min(value, maximum));
}
struct MenuItem {
    bool separator = false;
    int16_t cached_height = 0;
    bool is_separator() { return separator; }
};
struct MenuItemList {
    std::vector<MenuItem *> entries;
    size_t size() { return entries.size(); }
    MenuItem *get(int index) { return entries[index]; }
};
${viewportSource}
struct SubMenuItem {
    MenuItemList *items = nullptr;
    bool scrollable = true;
    bool anchor_to_separator = true;
    int currently_selected = -1;
    int visible_start_item = 0;
    bool has_visible_start_item = false;
    int visible_section_start = -1;
    int16_t *item_height = nullptr;
    std::vector<int16_t> heights;
${submenuVisibleStart}
    // the real SubMenuItem measures item_height[] as children render; mirror that from the fixtures
    int visible_start(int available_height, int min_item_h) {
        heights.resize(items->size());
        for (size_t i = 0; i < items->size(); ++i) heights[i] = items->get(i)->cached_height;
        item_height = heights.data();
        return get_visible_start(available_height, min_item_h);
    }
};
int main() {
    MenuItem before, separator, first, second, third, next_separator, after;
    before.cached_height = 30;
    separator.separator = true; separator.cached_height = 10;
    first.cached_height = 20; second.cached_height = 0; third.cached_height = 20;
    next_separator.separator = true; next_separator.cached_height = 10;
    after.cached_height = 30;
    MenuItemList items;
    items.entries = { &before, &separator, &first, &second, &third, &next_separator, &after };
    SubMenuItem submenu; submenu.items = &items;
    for (int selected = 2; selected <= 4; ++selected) {
        submenu.currently_selected = selected;
        assert(submenu.visible_start(100, 20) == 1);
    }
    MenuItem trailing;
    trailing.cached_height = 80;
    items.entries.insert(items.entries.begin() + 5, &trailing);
    submenu.has_visible_start_item = false;
    submenu.currently_selected = 4;
    assert(submenu.visible_start(100, 20) == 1);
    items.entries.erase(items.entries.begin() + 5);
    submenu.has_visible_start_item = false;
    third.cached_height = 80;
    submenu.currently_selected = 2;
    assert(submenu.visible_start(100, 20) == 1);
    submenu.currently_selected = 3;
    assert(submenu.visible_start(100, 20) == 1);
    submenu.currently_selected = 4;
    assert(submenu.visible_start(100, 20) == 3);
    submenu.currently_selected = 3;
    assert(submenu.visible_start(100, 20) == 3);
    submenu.currently_selected = 4;
    assert(submenu.visible_start(100, 20) == 3);
    submenu.currently_selected = 2;
    assert(submenu.visible_start(100, 20) == 1);
    submenu.scrollable = false;
    assert(submenu.visible_start(100, 20) == 0);
}
`;

// Drives the real SubMenuItem::display(), so the heights are the ones it measures itself
// rather than ones handed to it.
const submenuMeasureSource = `
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>
using std::max;
using std::min;
#define BLACK 0
#define Serial_printf(...)
#define Serial_flush()
static int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, std::min(value, maximum));
}
struct Coord {
    int x, y;
    Coord(int in_x, int in_y) : x(in_x), y(in_y) {}
};
struct Display {
    int screen_height = 200;
    int cursor_y = 0;
    int height() { return screen_height; }
    int getSingleRowHeight() { return 8; }
    int getCursorY() { return cursor_y; }
    void setCursor(int, int y) { cursor_y = y; }
    void setTextColor(int, int) {}
    void drawRect(int, int, int, int, int) {}
    void printf(const char *, ...) {}
};
struct MenuItem {
    Display *tft = nullptr;
    bool debug = false;
    int default_fg = 0, default_bg = 0;
    const char *label = "";
    bool separator = false;
    int draws = 0;          // pixels this item draws; 0 = nothing, like LowMemorySwitcherMenuItem
    bool shown = false;
    int bottom = 0;
    virtual ~MenuItem() = default;
    bool is_separator() { return separator; }
    virtual bool allow_takeover() { return false; }
    virtual void on_hidden() {}
    void colours(bool, int, int) {}
    int header(const char *, Coord pos, bool, bool) {
        tft->setCursor(0, pos.y + 12);
        return tft->getCursorY();
    }
    virtual int display(Coord pos, bool, bool) {
        if (draws > 0) tft->setCursor(0, pos.y + draws);    // drawing nothing leaves the cursor alone
        shown = true;
        bottom = tft->getCursorY();
        return bottom;
    }
};
struct MenuItemList {
    std::vector<MenuItem *> entries;
    size_t size() { return entries.size(); }
    MenuItem *get(int index) { return entries[index]; }
    std::vector<MenuItem *>::iterator begin() { return entries.begin(); }
    std::vector<MenuItem *>::iterator end() { return entries.end(); }
};
${viewportSource}
struct SubMenuItem : MenuItem {
    MenuItemList *items = nullptr;
    bool always_show = false;
    bool scrollable = true;
    bool anchor_to_separator = true;
    int currently_selected = -1;
    int currently_opened = -1;
    int visible_start_item = 0;
    bool has_visible_start_item = false;
    int visible_section_start = -1;
    int16_t *item_height = nullptr;
    bool is_opened() { return currently_opened != -1; }
${submenuLayout}
};
// one frame of the opened submenu, drawn below whatever is pinned above it; returns the first item drawn
static int frame(SubMenuItem &submenu, int pinned_height) {
    for (auto *item : *submenu.items) item->shown = false;
    submenu.tft->setCursor(0, pinned_height);
    submenu.display(Coord(0, pinned_height), true, true);
    return submenu.visible_start_item;
}
int main() {
    // shaped like a CV Output channel page: bars, separators, and a switcher that draws nothing
    const int draws[] = { 30, 20, 30, 10, 20, 10, 20, 0, 20, 10 };
    const int count = sizeof(draws) / sizeof(draws[0]);
    const int switcher = 7;
    std::vector<MenuItem> rows(count);
    std::vector<int16_t> heights(count, 0);
    Display display;
    MenuItemList items;
    for (int i = 0; i < count; ++i) {
        rows[i].tft = &display;
        rows[i].draws = draws[i];
        items.entries.push_back(&rows[i]);
    }
    rows[3].separator = rows[5].separator = true;
    SubMenuItem submenu;
    submenu.tft = &display;
    submenu.items = &items;
    submenu.item_height = heights.data();
    submenu.currently_selected = 0;

    // 200px screen, 12px submenu header, 170px of rows
    const int pinned_shown = 60;    // 128px left: has to scroll
    const int pinned_hidden = 8;    // 180px left: everything fits, with 10px to spare

    // too little room: scrolls, and the selected row is always fully on screen
    bool scrolled = false;
    for (int selected = 0; selected < count; ++selected) {
        if (rows[selected].separator || selected == switcher) continue;
        submenu.currently_selected = selected;
        frame(submenu, pinned_shown);
        scrolled = scrolled || frame(submenu, pinned_shown) > 0;
        assert(rows[selected].shown && rows[selected].bottom <= display.screen_height);
    }
    assert(scrolled);

    // pinned panel hidden while scrolled to the last row: it all fits now, so back to the top...
    frame(submenu, pinned_hidden);
    assert(frame(submenu, pinned_hidden) == 0);
    // ...and it stays there whichever row is selected
    for (int selected = count - 1; selected >= 0; --selected) {
        if (rows[selected].separator || selected == switcher) continue;
        submenu.currently_selected = selected;
        assert(frame(submenu, pinned_hidden) == 0);
        for (int i = 0; i < count; ++i) assert(rows[i].shown);
    }

    // a row that grows past the spare room unlocks the viewport; shrinking back locks it again,
    // even though that row is never the selected one
    submenu.currently_selected = count - 1;
    rows[8].draws = 40;
    frame(submenu, pinned_hidden);
    assert(frame(submenu, pinned_hidden) > 0);
    assert(rows[count - 1].shown && rows[count - 1].bottom <= display.screen_height);
    rows[8].draws = 20;
    frame(submenu, pinned_hidden);
    assert(frame(submenu, pinned_hidden) == 0);
}
`;

const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'menu-scroll-test-'));
try {
    const sourceFile = path.join(temporary, 'test.cpp');
    const executable = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    for (const testSource of [source, transferSource, submenuScrollSource, submenuMeasureSource]) {
        fs.writeFileSync(sourceFile, testSource);
        const compile = spawnSync(process.env.CXX || 'g++', [
            '-std=c++11', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined',
            '-fno-sanitize-recover=all', sourceFile, '-o', executable,
        ], { encoding: 'utf8' });
        if (compile.error) throw compile.error;
        process.stdout.write(compile.stdout || '');
        process.stderr.write(compile.stderr || '');
        if (compile.status !== 0) throw new Error('Compilation failed');
        const run = spawnSync(executable, [], { encoding: 'utf8' });
        if (run.error) throw run.error;
        process.stdout.write(run.stdout || '');
        process.stderr.write(run.stderr || '');
        if (run.status !== 0) throw new Error('Menu test failed');
    }
} finally {
    removeTree(temporary);
}