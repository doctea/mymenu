const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const displaySource = fs.readFileSync(path.resolve(__dirname, '..', 'src', 'menuClass.cpp'), 'utf8');
const start = displaySource.indexOf('        // find number of panels to offset');
const end = displaySource.indexOf('        #ifdef DEBUG_MENU_SCROLL', start);
if (start < 0 || end < 0) throw new Error('Cannot locate menu scroll positioning');
const menuHeader = fs.readFileSync(path.resolve(__dirname, '..', 'include', 'menu.h'), 'utf8');
const submenuHeader = fs.readFileSync(path.resolve(__dirname, '..', 'include', 'submenuitem.h'), 'utf8');
function between(text, begin, finish) {
    const first = text.indexOf(begin);
    const last = text.indexOf(finish, first);
    if (first < 0 || last < 0) throw new Error(`Cannot locate ${begin}`);
    return text.slice(first, last);
}
const pageTransfer = between(menuHeader, '        bool transfer_opened_item(MenuItem *from, MenuItem *to)', '        page_t *get_next_page()');
const submenuTransfer = between(submenuHeader, '        virtual bool transfer_opened_item(MenuItem *from, MenuItem *to)', '        virtual bool button_select()');
const submenuHidden = between(submenuHeader, '        virtual void on_hidden() override', '        int get_visible_start(');
const submenuVisibleStart = between(submenuHeader, '        int get_visible_start(', '        //bool needs_redraw');
const pageUnwind = between(menuHeader, '    void unwind_page_opened_state(page_t *page)', '    /// Post REDRAW_ON_OWN_INPUT');
const pageSelect = between(menuHeader, '        void select_page(unsigned int p, bool unwind = true)', '        void open_page(');
const submenuBack = between(submenuHeader, '        virtual bool button_back() override', '        virtual bool button_right_unopened() override');

const source = `
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using std::max;
static int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, std::min(value, maximum));
}
struct Item {
    bool separator = false;
    bool is_separator() const { return separator; }
};
struct Items {
    std::vector<Item> entries;
    size_t size() const { return entries.size(); }
    Item *get(int index) { return &entries.at(index); }
};
struct Page {
    bool scrollable = true;
    bool anchor_to_separator = true;
    int16_t *item_height = nullptr;
    int16_t visible_start_panel = 0;
    int16_t visible_section_start = -1;
};
struct Display {
    int height() const { return 120; }
    int getSingleRowHeight() const { return 10; }
};
struct Menu {
    Page *selected_page;
    Display *tft;
    int list_area_start_y = 20;
    int screen_height_cutoff = 100;
    int scroll_start(Items *items, int currently_selected, int16_t *panel_bottom) {
        const bool bottoms_computed = true;
${displaySource.slice(start, end)}
        return start_panel;
    }
};
int main() {
    Items items;
    items.entries.resize(9);
    items.entries[1].separator = true;
    items.entries[6].separator = true;
    std::vector<int16_t> heights = {70, 10, 20, 20, 20, 20, 10, 70, 70};
    std::vector<int16_t> bottoms(heights.size());
    int bottom = 20;
    for (size_t index = 0; index < heights.size(); ++index) {
        bottom += heights[index];
        bottoms[index] = bottom;
    }
    Page page;
    page.item_height = heights.data();
    Display display;
    Menu menu;
    menu.selected_page = &page;
    menu.tft = &display;
    for (int selected = 2; selected <= 5; ++selected)
        assert(menu.scroll_start(&items, selected, bottoms.data()) == 1);
    heights[8] = 0;
    assert(menu.scroll_start(&items, 5, bottoms.data()) == 1);
    heights[8] = 70;
    heights[5] = 30;
    assert(menu.scroll_start(&items, 5, bottoms.data()) == 1);
    heights[5] = 40;
    assert(menu.scroll_start(&items, 4, bottoms.data()) == 1);
    assert(menu.scroll_start(&items, 5, bottoms.data()) == 2);
    page.anchor_to_separator = false;
    assert(menu.scroll_start(&items, 5, bottoms.data()) >= 2);
    page.anchor_to_separator = true;
    heights.assign(9, 5);
    page.item_height = heights.data();
    for (size_t index = 0; index < bottoms.size(); ++index)
        bottoms[index] = 20 + (index + 1) * 5;
    assert(menu.scroll_start(&items, 5, bottoms.data()) == 0);
    heights = {70, 10, 20, 20, 0, 20, 10, 70, 70};
    bottom = 20;
    for (size_t index = 0; index < heights.size(); ++index) {
        bottom += heights[index] > 0 ? heights[index] : 20;
        bottoms[index] = bottom;
    }
    assert(menu.scroll_start(&items, 2, bottoms.data()) == 1);
    assert(menu.scroll_start(&items, 3, bottoms.data()) == 1);
    items.entries.resize(11);
    items.entries[6].separator = false;
    items.entries[8].separator = true;
    heights = {70, 10, 15, 15, 15, 15, 15, 80, 10, 70, 70};
    bottoms.resize(heights.size());
    page.item_height = heights.data();
    bottom = 20;
    for (size_t index = 0; index < heights.size(); ++index) {
        bottom += heights[index];
        bottoms[index] = bottom;
    }
    assert(menu.scroll_start(&items, 6, bottoms.data()) == 1);
    const int shifted = menu.scroll_start(&items, 7, bottoms.data());
    assert(shifted > 1);
    assert(menu.scroll_start(&items, 6, bottoms.data()) == shifted);
    assert(menu.scroll_start(&items, 7, bottoms.data()) == shifted);
    std::cout << "Menu section scrolling checks passed\\n";
}
`;

const transferSource = `
#include <cassert>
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
#include <cstdint>
#include <vector>
#define MENU_PERF_PARTIAL_UPDATES 1
static int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, std::min(value, maximum));
}
struct MenuItem {
    bool separator = false;
    int16_t cached_height = 0;
    bool is_separator() { return separator; }
    int16_t get_cached_draw_height() { return cached_height; }
};
struct Items {
    std::vector<MenuItem *> entries;
    size_t size() { return entries.size(); }
    MenuItem *get(int index) { return entries[index]; }
};
struct SubMenuItem {
    Items *items = nullptr;
    bool scrollable = true;
    bool anchor_to_separator = true;
    int currently_selected = -1;
    int visible_start_item = 0;
    bool has_visible_start_item = false;
${submenuVisibleStart}
};
int main() {
    MenuItem before, separator, first, second, third, next_separator, after;
    before.cached_height = 30;
    separator.separator = true; separator.cached_height = 10;
    first.cached_height = 20; second.cached_height = 0; third.cached_height = 20;
    next_separator.separator = true; next_separator.cached_height = 10;
    after.cached_height = 30;
    Items items;
    items.entries = { &before, &separator, &first, &second, &third, &next_separator, &after };
    SubMenuItem submenu; submenu.items = &items;
    for (int selected = 2; selected <= 4; ++selected) {
        submenu.currently_selected = selected;
        assert(submenu.get_visible_start(100, 20) == 1);
    }
    MenuItem trailing;
    trailing.cached_height = 80;
    items.entries.insert(items.entries.begin() + 5, &trailing);
    submenu.has_visible_start_item = false;
    submenu.currently_selected = 4;
    assert(submenu.get_visible_start(100, 20) == 1);
    items.entries.erase(items.entries.begin() + 5);
    submenu.has_visible_start_item = false;
    third.cached_height = 80;
    submenu.currently_selected = 2;
    assert(submenu.get_visible_start(100, 20) == 1);
    submenu.currently_selected = 3;
    assert(submenu.get_visible_start(100, 20) == 1);
    submenu.currently_selected = 4;
    assert(submenu.get_visible_start(100, 20) == 3);
    submenu.currently_selected = 3;
    assert(submenu.get_visible_start(100, 20) == 3);
    submenu.currently_selected = 4;
    assert(submenu.get_visible_start(100, 20) == 3);
    submenu.currently_selected = 2;
    assert(submenu.get_visible_start(100, 20) == 1);
    submenu.scrollable = false;
    assert(submenu.get_visible_start(100, 20) == 0);
}
`;

const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'menu-scroll-test-'));
try {
    const sourceFile = path.join(temporary, 'test.cpp');
    const executable = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    for (const testSource of [source, transferSource, submenuScrollSource]) {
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
    fs.rmSync(temporary, { recursive: true, force: true });
}