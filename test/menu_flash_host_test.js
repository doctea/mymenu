const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');
const { removeTree } = require('./host_test_util');

const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'menu-flash-'));
const include = path.resolve(__dirname, '..', 'include');
const menuHeader = fs.readFileSync(path.join(include, 'menu.h'), 'utf8');
const menuSource = fs.readFileSync(path.join(include, '..', 'src', 'menuClass.cpp'), 'utf8');
function extract(text, start, end) {
    const first = text.indexOf(start);
    const last = text.indexOf(end, first);
    if (first < 0 || last < 0) throw new Error(`Cannot locate ${start}`);
    return text.slice(first, last);
}
const messageMethods = extract(menuHeader, '        bool has_messages_log() const', '        // render the last message');
const messageFunctions = extract(menuSource, 'void message_flash(const MenuFlashMessage &message)', 'void menu_set_last_message(');
const flashBegin = extract(menuSource, '    #if ENABLE_MENU_FLASH\n        const uint32_t flash_now', '    static int frames_drawn');
const partialClear = extract(menuSource, '        const bool normal_full_clear =', '        } else {\n            // Post selection');
const overlayAndFlash = extract(menuSource, '    // Draw deferred overlay after the page', '    //tft->updateScreenAsync(false);');
const source = `
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include "display_abstract.h"
#include "menu_messages.h"
#if ENABLE_MENU_FLASH
#include "menu_flash_renderer.h"
#endif
void DisplayTranslator::printf(const char *, ...) {}
void DisplayTranslator::println() {}
void DisplayTranslator::println(const char *) {}
void DisplayTranslator::printc(char) {}
bool DisplayTranslator::will_x_rows_fit_to_height(int, int) { return true; }
#if ENABLE_MENU_FLASH
struct FakeDisplay : DisplayTranslator {
    int screen_width = 320;
    int screen_height = 240;
    int cursor_x = 0;
    int cursor_y = 0;
    bool wrap = true;
    bool available = true;
    int clears = 0;
    int dirty_start = 99999;
    int dirty_end = 0;
    struct Box { int x, y, width, height; };
    std::vector<Box> frames;
    std::vector<Box> text_bounds;
    std::vector<int> text_sizes;
    int width() override { return screen_width; }
    int full_height() override { return screen_height; }
    bool ready() override { return available; }
    void clear(bool = false) override { ++clears; }
#if MENU_PERF_PARTIAL_UPDATES
    void set_dirty_region(int start, int end) override {
        if (start < dirty_start) dirty_start = start;
        if (end > dirty_end) dirty_end = end;
    }
#endif
    int getSingleRowHeight() override { return 8; }
    int characterWidth() override { return 6; }
    int currentCharacterWidth() override { return 6 * (size > 0 ? size : 1); }
    void setTextSize(int value) override { size = value + default_textsize; }
    void setTextWrap(bool value) override { wrap = value; }
    bool isTextWrap() override { return wrap; }
    void setCursor(int x, int y) override { cursor_x = x; cursor_y = y; }
    int getCursorX() override { return cursor_x; }
    int getCursorY() override { return cursor_y; }
    void print(const char *text) override {
        assert(std::strchr(text, '\\n') == nullptr && std::strchr(text, '\\r') == nullptr);
        text_bounds.push_back({cursor_x, cursor_y, int(std::strlen(text)) * currentCharacterWidth(), getRowHeight()});
        text_sizes.push_back(getTextSize());
    }
    void drawRect(int x, int y, int width, int height, uint16_t) override { frames.push_back({x, y, width, height}); }
    void drawLine(int, int, int, int, uint16_t) override {}
    void drawFastVLine(int, int, int, uint16_t) override {}
    void drawFastHLine(int, int, int, uint16_t) override {}
    void fillRect(int, int, int, int, uint16_t) override {}
    void drawRoundRect(int, int, int, int, int, int) override {}
    void fillRoundRect(int, int, int, int, int, int) override {}
    void fillCircle(int, int, int, uint16_t) override {}
};
#endif

#define MENU_MESSAGE_MAX 80
#define MENU_HELP_NOTE_BOTTOM(bottom_y) do { } while (0)   // context-help footer hook (see menuClass.cpp)
#if MENU_PERF_PARTIAL_UPDATES
#define IF_MENU_PERF_PARTIAL_UPDATES(code) code
#else
#define IF_MENU_PERF_PARTIAL_UPDATES(code)
#endif
struct Menu {
    CircularMessageLog *messages_log = nullptr;
    char last_message[MENU_MESSAGE_MAX] = {};
    uint16_t message_colour = C_WHITE;
    bool dirty = false;
    void mark_message_dirty() { dirty = true; }
    void mark_message_dirty_if_changed(const char *, uint16_t) { dirty = true; }
#if ENABLE_MENU_FLASH
    MenuFlashQueue flash_messages;
#endif
${messageMethods}
};
Menu *menu = nullptr;
CircularMessageLog message_log;
${messageFunctions}

#if ENABLE_MENU_FLASH
static uint32_t fake_now = 0;
uint32_t millis() { return fake_now; }
struct Coord { Coord(int, int) {} };
struct FakeItem {
    int draws = 0;
    void post_event(int) {}
    void display(Coord, bool, bool) { ++draws; }
};
struct FakePinned { void request_redraw() {} };
static const int REDRAW_ON_PAGE_ENTER = 1;
struct FakeFrame {
    FakeDisplay *tft;
    MenuFlashQueue flash_messages;
    int flash_content_top = 20;
    int flash_painted_top = -1;
    FakeItem *active_overlay_item = nullptr;
    int active_overlay_y = 10;
    int active_overlay_box_y = 0;
    int active_overlay_box_bottom = 0;
    FakePinned *pinned_panel = nullptr;
    int close_count = 0;
    int mode = 0;
    enum { DISPLAY_ONE = 1 };
    bool recalculate_bottoms = false;
    bool pending_full_clear = false;
    bool is_takeover = false;
    bool page_changed = false;
    bool page_index_changed = false;
    bool opened_page_changed = false;
    bool opened_changed = false;
    std::vector<FakeItem*> item_storage;
    std::vector<FakeItem*> *items = &item_storage;
    void mark_message_dirty() {}
    void close_overlay() { ++close_count; active_overlay_item = nullptr; }
    void render() {
        if (!tft->ready()) return;
${flashBegin}
#if MENU_PERF_PARTIAL_UPDATES
${partialClear}
        }
#else
        tft->clear();
#endif
${overlayAndFlash}
    }
};
#endif

int main() {
    char source[] = "Session";
    char text[] = "In edit mode";
    MenuFlashMessage flash(source, text, 1000, 0x1234, 9);
    source[0] = 'X';
    text[0] = 'X';
    char formatted[MAX_MESSAGE_LENGTH];
    flash.format(formatted, sizeof(formatted));
    assert(std::strcmp(formatted, "Session: In edit mode") == 0);
    assert(flash.duration_ms == 1000 && flash.colour == 0x1234 && flash.page_index == 9);
    MenuFlashMessage empty(nullptr, nullptr, 0, 0);
    empty.format(formatted, sizeof(formatted));
    assert(formatted[0] == '\\0' && empty.page_index == -1);
    CircularMessageLog log;
    log.add("first", 7);
    log.add("ordinary");
    assert(log.size() == 2);
    assert(std::strcmp(log.get(0), "first") == 0);
    assert(log.get_page_index(0) == 7);
    assert(log.get_page_index(1) == -1);
    assert(log.get_page_index(-1) == -1);
    assert(log.get_page_index(2) == -1);
    for (int index = 0; index < MAX_MESSAGES_LOG; ++index)
        log.add("replacement", index);
    assert(log.size() == MAX_MESSAGES_LOG);
    assert(log.get_page_index(0) == 0);
    assert(log.get_page_index(MAX_MESSAGES_LOG - 1) == MAX_MESSAGES_LOG - 1);
    log.clear();
    assert(log.size() == 0);
    assert(log.get_page_index(0) == -1);
    log.add("after clear");
    assert(log.get_page_index(0) == -1);
    message_flash("Before menu", "Startup", 17, 1000, 4);
    assert(message_log.size() == 1 && message_log.get_page_index(0) == 4);
    assert(std::strcmp(message_log.get(0), "Startup: Before menu") == 0);
    Menu test_menu;
    menu = &test_menu;
    message_flash("Fallback", "Session", 18, 1000, 5);
    assert(message_log.size() == 2 && message_log.get_page_index(1) == 5);
    assert(std::strcmp(test_menu.last_message, "Session: Fallback") == 0);
    assert(test_menu.message_colour == 18);
    test_menu.messages_log = &log;
    message_flash("Registered", "Session", 19, 1000, 6);
    assert(message_log.size() == 2 && log.size() == 2 && log.get_page_index(1) == 6);
    assert(std::strcmp(log.get(1), "Session: Registered") == 0);
    message_flash("No page", "Session", 20, 0);
    assert(log.size() == 3 && log.get_page_index(2) == -1);
#if MENU_PERF_PARTIAL_UPDATES
    assert(test_menu.dirty);
#endif
#if ENABLE_MENU_FLASH
    assert(test_menu.flash_messages.size() == 2);
#endif
    message_flash("Default text");
    assert(message_log.size() == 2);
    assert(log.size() == 4);
    assert(std::strcmp(log.get(3), "Anon: Default text") == 0);
    assert(log.get_page_index(3) == -1);
    assert(std::strcmp(test_menu.last_message, "Anon: Default text") == 0);
    assert(test_menu.message_colour == C_WHITE);
#if ENABLE_MENU_FLASH
    assert(test_menu.flash_messages.get(1).message.page_index == 6);
    MenuFlashQueue queue;
    queue.submit(MenuFlashMessage("one", "one", 100, 1, 1));
    queue.submit(MenuFlashMessage("two", "two", 200, 2, 2));
    queue.submit(MenuFlashMessage("three", "three", 50, 3, 3));
    assert(queue.size() == 2 && queue.waiting() == 1);
    queue.update(500, 2);
    assert(queue.size() == 2);
    queue.mark_shown(0, 0xfffffff0u);
    queue.mark_shown(1, 0xfffffff0u);
    queue.update(84, 2);
    assert(queue.size() == 2 && queue.waiting() == 0);
    assert(queue.get(0).message.page_index == 2);
    assert(queue.get(1).message.page_index == 3 && !queue.get(1).shown);
    queue.mark_shown(1, 84);
    queue.update(134, 2);
    assert(queue.size() == 1 && queue.get(0).message.page_index == 2);
    queue.update(184, 2);
    assert(queue.size() == 0);
#if ENABLE_MENU_FLASH
    queue.update(0, 2);
    queue.submit(MenuFlashMessage("Top", "Top notification", 100, 1, 10));
    queue.submit(MenuFlashMessage("Bottom", "Bottom notification", 500, 2, 11));
    queue.mark_shown_slot(0, 0);
    queue.mark_shown_slot(1, 0);
    queue.update(101, 2);
    assert(queue.size() == 1);
    assert(queue.get_slot(0) == nullptr);
    assert(queue.get_slot(1) != nullptr && queue.get_slot(1)->message.page_index == 11);
    queue.submit(MenuFlashMessage("Replacement", "Replacement notification", 100, 3, 12));
    assert(queue.get_slot(0) != nullptr && queue.get_slot(0)->message.page_index == 12);
    assert(queue.get_slot(1) != nullptr && queue.get_slot(1)->message.page_index == 11);
#endif
    for (int index = 0; index < 2 + MENU_FLASH_QUEUE_CAPACITY; ++index)
        queue.submit(MenuFlashMessage("burst", "burst", 100, 0, index));
    queue.submit(MenuFlashMessage("new", "new", 100, 0, 99));
    assert(queue.size() == 2 && queue.waiting() == MENU_FLASH_QUEUE_CAPACITY);
    assert(queue.get(0).message.page_index == 1);
    assert(queue.get(1).message.page_index == 2);
    queue.update(0, 1);
    assert(queue.size() == 1 && queue.waiting() == MENU_FLASH_QUEUE_CAPACITY);
    queue.update(0, 0);
    assert(queue.size() == 0 && queue.waiting() == 0);
    FakeDisplay display;
    assert(menu_flash_visible_limit(&display, 20) == 2);
    queue.update(0, 2);
    queue.submit(MenuFlashMessage("Session", "In edit mode", 1000, 0xf0, 1));
    queue.submit(MenuFlashMessage("Other", "A fairly long message that should wrap safely across two lines", 1000, 0xf0, 2));
    menu_flash_draw(&display, queue, 20, 42);
    assert(display.frames.size() == 2 && queue.get(0).shown && queue.get(0).shown_at == 42);
    assert(display.frames[0].y + display.frames[0].height <= display.frames[1].y);
    for (const auto &box : display.frames)
        assert(box.x >= 0 && box.y >= 20 && box.x + box.width <= display.width() && box.y + box.height <= display.height());
    for (const auto &text_box : display.text_bounds)
        assert(text_box.x >= 0 && text_box.y >= 20 && text_box.x + text_box.width <= display.width() && text_box.y + text_box.height <= display.height());
    assert(display.wrap && display.cursor_x == 0 && display.cursor_y == 0);
#if ENABLE_MENU_FLASH
    display.frames.clear();
    display.text_bounds.clear();
    display.text_sizes.clear();
    MenuFlashQueue wrapped_queue;
    wrapped_queue.update(0, 2);
    wrapped_queue.submit(MenuFlashMessage("Source", "This message should wrap across whitespace boundaries without losing any words", 1000, 0xf0, 1));
    menu_flash_draw(&display, wrapped_queue, 20, 42);
    assert(display.text_sizes.size() >= 2);
    bool largest_body_size_used = false;
    for (int text_size : display.text_sizes)
        if (text_size >= 1)
            largest_body_size_used = true;
    assert(largest_body_size_used);
    assert(display.text_bounds.size() >= 2);
#endif
    display.screen_height = 25;
    assert(menu_flash_visible_limit(&display, 20) == 0);
    for (int width : {24, 48, 128, 240, 320}) {
        for (int height : {40, 64, 128, 240}) {
            for (int default_size : {0, 1, 2}) {
                FakeDisplay small_display;
                small_display.screen_width = width;
                small_display.screen_height = height;
                small_display.default_textsize = default_size;
                MenuFlashQueue small_queue;
                const int limit = menu_flash_visible_limit(&small_display, 10);
                small_queue.update(0, limit);
                for (int index = 0; index < limit; ++index)
                    small_queue.submit(MenuFlashMessage("A long source name", "A very long message\\nthat requires wrapping or truncation", 100, 0xffff, index));
                menu_flash_draw(&small_display, small_queue, 10, 0);
                assert(int(small_display.frames.size()) == limit);
                for (const auto &box : small_display.frames) {
                    assert(box.x >= 0 && box.y >= 10);
                    assert(box.x + box.width <= width && box.y + box.height <= height);
                }
                for (const auto &text_box : small_display.text_bounds) {
                    bool contained = false;
                    for (const auto &box : small_display.frames) {
                        if (text_box.x >= box.x && text_box.y >= box.y
                            && text_box.x + text_box.width <= box.x + box.width
                            && text_box.y + text_box.height <= box.y + box.height)
                            contained = true;
                    }
                    assert(contained);
                }
            }
        }
    }
    FakeDisplay frame_display;
    FakeItem selector;
    FakeFrame frame;
    frame.tft = &frame_display;
    frame.active_overlay_item = &selector;
    frame.flash_messages.submit(MenuFlashMessage("Session", "Test", 1000, 0xf0, 4));
    fake_now = 100;
    frame.render();
    assert(frame.flash_messages.get(0).shown && frame.flash_messages.get(0).shown_at == 100);
    assert(frame.active_overlay_item == &selector && selector.draws == 1 && frame.close_count == 0);
    assert(frame_display.frames.size() == 1);
#if MENU_PERF_PARTIAL_UPDATES
    assert(frame_display.clears == 1 && frame_display.dirty_end >= frame_display.frames[0].y + frame_display.frames[0].height);
#endif
    frame.flash_content_top = 30;
    fake_now = 200;
    frame.render();
    assert(frame.flash_messages.needs_repaint());
    frame.render();
    assert(!frame.flash_messages.needs_repaint() && frame.flash_messages.get(0).shown_at == 100);
    fake_now = 1200;
    frame_display.available = false;
    frame.render();
    assert(frame.flash_messages.size() == 1);
    frame_display.available = true;
    const int clears_before_expiry = frame_display.clears;
    frame.render();
    assert(frame.flash_messages.size() == 0 && frame_display.clears == clears_before_expiry + 1);
    assert(frame.active_overlay_item == &selector && frame.close_count == 0 && selector.draws == 4);
#endif
}
`;

try {
    fs.writeFileSync(path.join(directory, 'Arduino.h'), '#pragma once\n#include <cstdint>\n#include <cstring>\nclass String {};\n#define constrain(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))\n');
    fs.writeFileSync(path.join(directory, 'test.cpp'), source);
    const executable = path.join(directory, 'test');
    for (const [enabled, partial] of [[0, 0], [0, 1], [1, 0], [1, 1]]) {
        const compile = spawnSync(process.env.CXX || 'g++', [
            '-std=c++11', '-fsanitize=undefined', '-fno-sanitize-recover=all',
            `-DENABLE_MENU_FLASH=${enabled}`, `-DMENU_PERF_PARTIAL_UPDATES=${partial}`,
            '-I', directory, '-I', include,
            path.join(directory, 'test.cpp'), '-o', executable,
        ], { encoding: 'utf8' });
        if (compile.status !== 0) throw new Error(compile.stderr || compile.error);
        const run = spawnSync(executable, [], { encoding: 'utf8' });
        if (run.status !== 0) throw new Error(run.stderr || run.error);
    }
    console.log('Flash message history checks passed');
} finally {
    removeTree(directory);
}