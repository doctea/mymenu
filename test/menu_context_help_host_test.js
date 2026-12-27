// Host test for the context-help footer (ENABLE_MENU_CONTEXT_HELP).
//
// Drives the REAL Menu / SubMenuItem / ObjectMultiToggleControl input handlers (extracted from
// the headers) together with the real help resolution, so the footer is checked against what
// the inputs actually do rather than against hand-written expectations of it.  Also checks the
// builder/hash/hint-parser and that the footer renderer stays inside the reserved strip.
//
//   node test/menu_context_help_host_test.js      (needs g++; CXX overrides)
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');
const { removeTree } = require('./host_test_util');

const include = path.resolve(__dirname, '..', 'include');
// line endings depend on the checkout
const readText = (file) => fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
const read = (name) => readText(path.join(include, name));
const menuHeader = read('menu.h');
const itemsHeader = read('menuitems.h');
const submenuHeader = read('submenuitem.h');
const multitoggleHeader = read('menuitems_object_multitoggle.h');
const numbersHeader = read('menuitems_numbers.h');
const contextHelpSource = readText(path.resolve(__dirname, '..', 'src', 'menu_context_help.cpp'));
const itemsSource = readText(path.resolve(__dirname, '..', 'src', 'menuitems.cpp'));

function between(text, begin, finish) {
    const first = text.indexOf(begin);
    const last = text.indexOf(finish, first + begin.length);
    if (first < 0 || last < 0) throw new Error(`Cannot locate ${JSON.stringify(begin.slice(0, 60))}`);
    return text.slice(first, last);
}

// --- real code under test ---
const itemHelp = between(itemsHeader, '        #if ENABLE_MENU_CONTEXT_HELP\n            // Optional app-level help callback', '\n};') ;
const menuInput = between(menuHeader, '        bool knob_left() {', '        FLASHMEM int get_num_panels() {');
const menuCycle = between(menuHeader, '    void cycle_top_level_page(int direction) {', '    /// Post REDRAW_ON_OWN_INPUT');
const menuSelectPage = between(menuHeader, '        void select_page(unsigned int p, bool unwind = true)', '        void open_page(');
const menuOpenPage = between(menuHeader, '        void open_page(unsigned int page_index', '        int get_selected_page_index() const {');
const menuQuickjump = between(menuHeader, '        void quickjump_button_pressed() {', '        void quickjump_to_previous() {');
const menuHelp = between(menuHeader, '            MenuHelpContext get_help_context() {', '            // Paint the footer into');
const menuJump = between(menuHeader, '        // ---- contextual "Go to" (see menu_jump.h) ----', '        #if ENABLE_MENU_CONTEXT_HELP\n            // ---- Context-sensitive help footer');
const itemRightDefaults = between(itemsSource, '// Select defaults to a contextual "Go to"', 'bool MenuItem::knob_left()');
const submenuOpen = between(submenuHeader, '        virtual bool action_opened() override {\n            //debug_flag', '        bool is_opened() {');
const submenuInput = between(submenuHeader, '        virtual bool knob_left() override {', '\n};');
const multitoggleInput = between(multitoggleHeader, '        bool held = false;', '\n};');
const numberHelp = between(numbersHeader, '        #if ENABLE_MENU_CONTEXT_HELP\n            // direct: turning', '        #endif') + '        #endif\n';
const formatMenuLine = between(itemsSource, 'void format_menu_line(', '\n}\n') + '\n}\n';
const footerRender = between(contextHelpSource, '#if ENABLE_MENU_CONTEXT_HELP\n\tstatic void menu_help_draw_glyph', '\n#endif');

const common = `
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#define ENABLE_MENU_CONTEXT_HELP 1
#define F(value) value
#define Debug_println(...) ((void)0)
#define Debug_printf(...) ((void)0)
#define Serial_println(...) ((void)0)
#define Serial_printf(...) ((void)0)
#define Serial_flush() ((void)0)
#define IF_MENU_PERF_PARTIAL_UPDATES(...)
#define FLASHMEM
#define MENU_C_MAX 40
#define MENU_MESSAGE_MAX 80
#define GREEN 0x07E0
#define YELLOW 0xFFE0
#include "menu_context_help.h"
#include "menu_jump.h"
`;

const dispatchSource = `${common}
template<typename T> static T constrain(T value, T low, T high) { return value < low ? low : (value > high ? high : value); }
static const char *label_on = "On", *label_off = "Off";
struct MessageSink { std::string last; void set_last_message(const char *text) { last = text; } } sink;
MessageSink *menu = &sink;   // the multitoggle reports via menu->set_last_message()

class MenuItem {
    public:
    char label[40];
    struct { bool show_header : 1; bool selectable : 1; bool go_back_on_select : 1; } flags = {true, true, false};
    explicit MenuItem(const char *in_label, bool selectable = true) {
        snprintf(label, sizeof(label), "%s", in_label);
        flags.selectable = selectable;
    }
    virtual ~MenuItem() {}
    virtual const char *get_label() { return label; }
    // base behaviour mirrors src/menuitems.cpp
    virtual bool action_opened() { return true; }
    virtual bool button_select() { return flags.go_back_on_select; }
    virtual bool button_select_released() { return false; }
    virtual bool button_back() { return false; }
    virtual bool button_right();
    virtual bool button_right_unopened();
    virtual MenuJumpLink get_jump_link(bool) { return MenuJumpLink(); }
    virtual bool knob_left() { return false; }
    virtual bool knob_right() { return false; }
    virtual bool allow_takeover() { return false; }
    virtual bool transfer_opened_item(MenuItem *, MenuItem *) { return false; }
    virtual bool is_selectable() { return flags.selectable; }
    virtual bool is_openable() { return is_selectable(); }
    virtual void on_hidden() {}
${itemHelp}
};

struct MenuItemList {
    std::vector<MenuItem *> entries;
    void add(MenuItem *item) { entries.push_back(item); }
    MenuItem *get(int index) { return index >= 0 && index < (int)entries.size() ? entries[index] : nullptr; }
    size_t size() const { return entries.size(); }
    unsigned selectable_count() const { unsigned n = 0; for (auto *item : entries) n += item->is_selectable() ? 1 : 0; return n; }
    MenuItem **begin() { return entries.data(); }
    MenuItem **end() { return entries.data() + entries.size(); }
};

class SubMenuItem : public MenuItem {
    public:
    bool always_show = false;
    int currently_selected = -1;
    int currently_opened = -1;
    MenuItemList *items = new MenuItemList();
    explicit SubMenuItem(const char *label) : MenuItem(label) { flags.go_back_on_select = true; }
    void add(MenuItem *item) { items->add(item); }
${submenuOpen}
    bool is_opened() { return currently_opened != -1; }
${submenuInput}
};

// --- controls, using the real help code with handlers matching the real classes ---
struct NumberItem : MenuItem {
    bool readOnly = false, direct = false;
    int value = 5, pending = 5;
    NumberItem(const char *label, bool go_back = false, bool is_direct = false) : MenuItem(label) {
        flags.go_back_on_select = go_back; direct = is_direct;
    }
    bool knob_right() override { if (!readOnly) { pending++; if (direct) value = pending; } return true; }
    bool knob_left() override { if (!readOnly) { pending--; if (direct) value = pending; } return true; }
    bool button_select() override { if (readOnly) return true; value = pending; return flags.go_back_on_select; }
    bool action_opened() override { if (!readOnly) pending = value; return !readOnly; }
${numberHelp}
};
struct ConfirmItem : MenuItem {     // ActionConfirmItem
    int fired = 0;
    explicit ConfirmItem(const char *label) : MenuItem(label) { flags.go_back_on_select = true; }
    bool action_opened() override { return true; }
    bool button_select() override { fired++; return flags.go_back_on_select; }
    void describe_help(const MenuHelpContext &ctx, MenuHelpBuilder &help) override { menu_help_describe_confirm(ctx, help, get_label()); }
};
struct LinkItem : NumberItem {      // a selector whose values have pages (eg OutputSelectorControl)
    page_t *current = nullptr, *candidate = nullptr;
    explicit LinkItem(const char *label) : NumberItem(label) {}
    MenuJumpLink get_jump_link(bool opened) override { return MenuJumpLink(opened ? candidate : current); }
};
struct ActionItem : MenuItem {      // ActionItem: fires inline
    int fired = 0;
    explicit ActionItem(const char *label) : MenuItem(label) {}
    bool action_opened() override { fired++; return false; }
    bool is_openable() override { return false; }
    void describe_help(const MenuHelpContext &ctx, MenuHelpBuilder &help) override { menu_help_describe_inline(ctx, help, get_label(), HELP_VERB_RUN); }
};

struct MultiToggleItemBase {
    const char *label; bool state = false;
    explicit MultiToggleItemBase(const char *l) : label(l) {}
    const char *get_label() { return label; }
    bool do_getter() { return state; }
    void do_setter(bool value) { state = value; }
    page_t *jump_page = nullptr;
    page_t *get_jump_page() { return jump_page; }
};
struct ToggleList {
    std::vector<MultiToggleItemBase *> entries;
    MultiToggleItemBase *get(int index) { return entries.at(index); }
    size_t size() const { return entries.size(); }
    MultiToggleItemBase **begin() { return entries.data(); }
    MultiToggleItemBase **end() { return entries.data() + entries.size(); }
};
class ObjectMultiToggleControl : public MenuItem {
    public:
    bool all_option = false, all_status = false;
    int currently_selected = 0;
    ToggleList items;
    ObjectMultiToggleControl(const char *label, bool all) : MenuItem(label) { all_option = all; }
${multitoggleInput}
};

struct page_t {
    const char *title = "Default";
    volatile int16_t currently_selected = -1;
    int16_t currently_opened = -1;
    MenuItemList *items = new MenuItemList();
    unsigned selectable_count() { return items->selectable_count(); }
};
struct Pages {
    std::vector<page_t *> entries;
    size_t size() const { return entries.size(); }
    page_t *get(int index) { return entries.at(index); }
};

struct Menu {
    Pages *pages = new Pages();
    page_t *selected_page = nullptr;
    int selected_page_index = 0, opened_page_index = -1;
    int quick_page_index = -1, before_quickjump_page_index = -1;
    int quick_page_history_generation = 0;
    MenuHelpSnapshot help_snapshot;
    void add_page(page_t *page) { pages->entries.push_back(page); if (!selected_page) selected_page = page; }
    bool is_page_opened() { return opened_page_index != -1; }
    bool is_item_opened() { return selected_page->currently_opened != -1; }
    bool is_item_selected() { return selected_page->currently_selected != -1; }
    void post_input_received(MenuItem * = nullptr) {}
    void close_overlay() {}
    void remember_opened_page(int = -1, bool = false) {}
    std::string last_message;
    void set_last_message(const char *text) { last_message = text; }
    void set_message_colour(uint16_t) {}
    const char *get_selected_page_title() const { return selected_page != nullptr ? selected_page->title : ""; }
    int get_index_for_page(page_t *page) { for (size_t i = 0; i < pages->size(); i++) if (pages->get(i) == page) return (int)i; return -1; }
    void jump_to_page_with_return(int page_index) { if (page_index >= 0 && page_index < (int)pages->size()) open_page(page_index, true); }
${menuJump}
${menuCycle}
${menuSelectPage}
${menuOpenPage}
${menuQuickjump}
${menuInput}
${menuHelp}
    // resolve into a fresh snapshot and return it
    const MenuHelpSnapshot &help() { MenuHelpBuilder b(help_snapshot); describe_help(b); return help_snapshot; }
};

static Menu m;
bool menu_jump_to(const MenuJumpLink &link) { return m.request_jump(link.page); }
${itemRightDefaults}
static bool shown(MenuHelpKey key) { return m.help_snapshot.actions[key].shown; }
static std::string verb(MenuHelpKey key) { return shown(key) ? m.help_snapshot.actions[key].verb : std::string("-"); }
static std::string name() { return m.help_snapshot.name; }
static std::string context() { return m.help_snapshot.context; }
#define EXPECT(cond) do { if (!(cond)) { fprintf(stderr, "FAILED line %d: %s\\n  name='%s' ctx='%s' turn=%s push=%s back=%s hold=%s select=%s\\n", __LINE__, #cond, \\
    name().c_str(), context().c_str(), verb(HELP_TURN).c_str(), verb(HELP_PUSH).c_str(), verb(HELP_BACK).c_str(), verb(HELP_BACK_HOLD).c_str(), verb(HELP_SELECT).c_str()); return 1; } } while (0)

// format_menu_line() must respect out_size: ActionList help reads row text into a short
// buffer, and an overrun there corrupted the stack (crash opening a behaviour's Routing panel)
void format_menu_line(char* out, size_t out_size, const char* label, const char* button_text, const char* fmt_string = " %s: ");
${formatMenuLine}
static int check_format_menu_line() {
    for (size_t size : { (size_t)1, (size_t)5, (size_t)12, (size_t)28, (size_t)MENU_C_MAX + 1, (size_t)MENU_C_MAX + 8 }) {
        char buffer[64];
        memset(buffer, '#', sizeof(buffer));
        format_menu_line(buffer, size, "Ch1 target role", "[ + Add.. ] ");
        if (strlen(buffer) > size - 1 || buffer[size] != '#') { fprintf(stderr, "format_menu_line overran %u\\n", (unsigned)size); return 1; }
    }
    char line[MENU_C_MAX + 1];
    format_menu_line(line, sizeof(line), "X", "Go");
    if (strlen(line) != MENU_C_MAX || strcmp(line + MENU_C_MAX - 2, "Go") != 0) { fprintf(stderr, "format_menu_line layout changed: '%s'\\n", line); return 1; }
    return 0;
}

static int project_number = 12;
static void project_help(MenuItem *, const MenuHelpContext &ctx, MenuHelpBuilder &help) {
    help.set_context("Project %i", project_number);
    if (ctx.item_state == HELP_ITEM_SELECTED) help.set(HELP_PUSH, "Save..");
}

int main() {
    if (check_format_menu_line()) return 1;
    page_t main_page; main_page.title = "Main";
    NumberItem number("Selected");
    ConfirmItem save("Save");
    ActionItem fire("Fire");
    SubMenuItem bar("Bar");
    NumberItem inner("Inner", true, true);
    ObjectMultiToggleControl lanes("Lanes", false);
    MultiToggleItemBase kick("Kick"), snare("Snare"), hat("Hat");
    lanes.items.entries = { &kick, &snare, &hat };
    bar.add(&inner); bar.add(&lanes);
    main_page.items->add(&number); main_page.items->add(&save); main_page.items->add(&fire); main_page.items->add(&bar);
    page_t other; other.title = "Other";
    NumberItem only("Only", false, true);   // direct: Back has no pending value to cancel
    other.items->add(&only);
    page_t quick; quick.title = "Quick";
    NumberItem q("Q");
    quick.items->add(&q);
    page_t solos; solos.title = "Solos";
    SubMenuItem rate_bar("Rate bar");
    NumberItem rate("Rate");
    rate_bar.add(&rate);
    SubMenuItem reset_bar("Reset bar");
    ActionItem reset("Reset");
    reset_bar.add(&reset);
    solos.items->add(&rate_bar); solos.items->add(&reset_bar);
    m.add_page(&main_page); m.add_page(&other); m.add_page(&quick); m.add_page(&solos);

    // root: encoder cycles pages, push/Select open; no QuickJump configured
    m.help();
    EXPECT(name() == "Main" && context() == "Page 1/4");
    EXPECT(verb(HELP_TURN) == "Pages" && verb(HELP_PUSH) == "Open" && verb(HELP_SELECT) == "Open");
    EXPECT(!shown(HELP_BACK) && !shown(HELP_BACK_HOLD));
    m.knob_right(); m.help();
    EXPECT(name() == "Other" && m.selected_page_index == 1);
    m.knob_left();

    // QuickJump: Jump from elsewhere, nothing on the quick page with no history, Return after jumping
    m.quick_page_index = 2;
    m.help(); EXPECT(verb(HELP_BACK_HOLD) == "Jump");
    m.select_page(2); m.help(); EXPECT(!shown(HELP_BACK_HOLD));
    m.select_page(0);
    m.button_back_longpress(); m.help();
    EXPECT(m.selected_page_index == 2 && verb(HELP_BACK_HOLD) == "Return");
    m.back_held = false;
    m.button_back_longpress(); m.help();
    EXPECT(m.selected_page_index == 0 && verb(HELP_BACK_HOLD) == "Jump");
    m.button_back();    // short Back at root: nothing
    m.select_page(0);

    // open the page: first item highlighted.  Menu owns Turn/Back; the item says what Push does
    m.button_select(); m.help();
    EXPECT(m.is_page_opened() && name() == "Selected");
    EXPECT(verb(HELP_TURN) == "Select" && verb(HELP_BACK) == "Pages" && verb(HELP_PUSH) == "Edit" && !shown(HELP_SELECT));

    // pending number: Adjust, Apply (stays open), Back cancels -- and that is what the handlers do
    m.button_select(); m.help();
    EXPECT(m.is_item_opened());
    EXPECT(verb(HELP_TURN) == "Adjust" && verb(HELP_PUSH) == "Apply" && verb(HELP_BACK) == "Cancel");
    m.knob_right(); EXPECT(number.value == 5 && number.pending == 6);
    m.button_select(); EXPECT(number.value == 6 && m.is_item_opened());
    m.knob_right(); m.button_back(); EXPECT(number.value == 6 && !m.is_item_opened());

    // confirm action: Run? -> Yes / Cancel -> fires and closes
    m.knob_right(); m.help();
    EXPECT(name() == "Save" && verb(HELP_PUSH) == "Run?");
    m.button_select(); m.help();
    EXPECT(m.is_item_opened() && !shown(HELP_TURN) && verb(HELP_PUSH) == "Yes" && verb(HELP_BACK) == "Cancel");
    m.button_select();
    EXPECT(save.fired == 1 && !m.is_item_opened());

    // app callback layers on top: dynamic context + SELECTED-only push wording
    save.set_help(project_help);
    m.help(); EXPECT(context() == "Project 12" && verb(HELP_PUSH) == "Save..");
    project_number = 13;
    m.help(); EXPECT(context() == "Project 13");
    m.button_select(); m.help();
    EXPECT(verb(HELP_PUSH) == "Yes" && context() == "Project 13");
    m.button_back();

    // inline action fires without opening
    m.knob_right(); m.help();
    EXPECT(name() == "Fire" && verb(HELP_PUSH) == "Run");
    m.button_select(); EXPECT(fire.fired == 1 && !m.is_item_opened());

    // submenu: highlighted -> Open; opened -> help follows the child it routes to
    m.knob_right(); m.help();
    EXPECT(name() == "Bar" && verb(HELP_PUSH) == "Open");
    m.button_select(); m.help();
    EXPECT(m.is_item_opened() && name() == "Inner");
    EXPECT(verb(HELP_TURN) == "Select" && verb(HELP_PUSH) == "Edit" && verb(HELP_BACK) == "Close");
    m.button_select(); m.help();                    // open the direct number inside the bar
    EXPECT(verb(HELP_TURN) == "Change" && verb(HELP_PUSH) == "Done" && verb(HELP_BACK) == "Close");
    m.knob_right(); EXPECT(inner.value == 6);       // direct: live
    m.button_select(); m.help();                    // Done closes the child, bar stays open
    EXPECT(bar.currently_opened == -1 && m.is_item_opened() && name() == "Inner");

    // multitoggle inside the bar: name follows the internal option; hold+turn paints
    m.knob_right(); m.help();
    EXPECT(name() == "Lanes" && verb(HELP_PUSH) == "Open");
    m.button_select(); m.button_select_released(); m.help();
    EXPECT(bar.currently_opened == 1 && name() == "Kick" && context() == "hold+turn paints");
    EXPECT(verb(HELP_TURN) == "Select" && verb(HELP_PUSH) == "Toggle");
    m.button_select(); m.help();                    // press and keep holding
    EXPECT(kick.state && lanes.held && verb(HELP_TURN) == "Paint" && context() == "Painting");
    m.knob_right(); m.help();
    EXPECT(snare.state && name() == "Snare");
    m.button_select_released(); m.help();           // release must reach the child through the bar
    EXPECT(!lanes.held && verb(HELP_TURN) == "Select");
    m.knob_right();
    EXPECT(!hat.state);                             // released: turning no longer paints
    m.button_back(); m.help();                      // closes the multitoggle, back in the bar
    EXPECT(bar.currently_opened == -1 && name() == "Lanes");
    m.button_back(); m.help();                      // closes the bar
    EXPECT(!m.is_item_opened() && name() == "Bar" && verb(HELP_BACK) == "Pages");
    m.button_back(); m.help();
    EXPECT(!m.is_page_opened() && verb(HELP_TURN) == "Pages");

    // sole-item page: opening auto-opens the item; Back closes item AND page
    m.select_page(1);
    m.button_select(); m.help();
    EXPECT(m.is_item_opened() && name() == "Only" && verb(HELP_BACK) == "Pages");
    m.button_back();
    EXPECT(!m.is_page_opened());

    // a bar with a single selectable item describes that item while highlighted...
    m.select_page(3);
    m.button_select(); m.help();
    EXPECT(name() == "Rate" && verb(HELP_PUSH) == "Edit" && verb(HELP_TURN) == "Select" && verb(HELP_BACK) == "Pages");
    EXPECT(!shown(HELP_SELECT));
    m.button_select(); m.help();                    // ...and push really does open the number
    EXPECT(rate_bar.currently_opened == 0 && verb(HELP_TURN) == "Adjust" && verb(HELP_PUSH) == "Apply");
    m.button_back(); m.help();                      // one Back closes the number AND its sole-child bar
    EXPECT(m.is_page_opened() && !m.is_item_opened() && name() == "Rate");
    // a lone non-openable child is only highlighted by the push, not fired: Push stays "Open"
    m.knob_right(); m.help();
    EXPECT(name() == "Reset" && verb(HELP_PUSH) == "Open");
    m.button_select();
    EXPECT(reset.fired == 0 && m.is_item_opened());
    m.button_back(); m.button_back();
    m.select_page(0);

    // read-only number refuses to open
    m.select_page(0); m.button_select();
    number.readOnly = true; m.help();
    EXPECT(name() == "Selected" && !shown(HELP_PUSH));
    m.button_select(); EXPECT(!m.is_item_opened());
    number.readOnly = false;

    // contextual "Go to": Select opens the page of the current value (highlighted) or of the
    // highlighted candidate (opened); nothing when there's no page, a message when already there
    page_t links; links.title = "Links";
    LinkItem output("Output");
    SubMenuItem toggles_bar("Toggles bar");
    ObjectMultiToggleControl outputs("Outputs", true);
    MultiToggleItemBase out_a("A"), out_b("B");
    out_b.jump_page = &quick;
    outputs.items.entries = { &out_a, &out_b };
    toggles_bar.add(&outputs); toggles_bar.add(new NumberItem("Spare"));
    links.items->add(&output); links.items->add(&toggles_bar);
    m.add_page(&links);
    m.select_page(4); m.button_select(); m.help();
    EXPECT(name() == "Output" && !shown(HELP_SELECT));
    m.button_right(); EXPECT(m.selected_page_index == 4);          // no page: Select does nothing
    output.current = &other; m.help();
    EXPECT(verb(HELP_SELECT) == "Go to");
    m.button_right();
    EXPECT(m.selected_page_index == 1 && m.is_page_opened() && m.last_message == "Go to Other");
    m.select_page(4); m.button_select();
    m.button_select(); m.help();                                    // open: the candidate's page
    EXPECT(m.is_item_opened() && !shown(HELP_SELECT));
    output.candidate = &quick; m.help();
    EXPECT(verb(HELP_SELECT) == "Go to");
    m.button_right();
    EXPECT(m.selected_page_index == 2 && links.currently_opened == -1);      // opened item unwound
    m.select_page(4); m.button_select();
    output.current = &links; m.button_right();                     // already here
    EXPECT(m.selected_page_index == 4 && m.last_message == "Already on that page");
    // multitoggle inside a bar: only while opened, for the focused option (not 'all')
    m.knob_right(); m.button_select(); m.help();                   // bar opened, multitoggle highlighted
    EXPECT(name() == "Outputs" && !shown(HELP_SELECT));
    m.button_select(); m.button_select_released(); m.help();       // multitoggle opened on 'all'
    EXPECT(!shown(HELP_SELECT));
    m.knob_right(); m.knob_right(); m.help();                      // focus B
    EXPECT(name() == "B" && verb(HELP_SELECT) == "Go to");
    m.button_right();
    EXPECT(m.selected_page_index == 2 && links.currently_opened == -1 && toggles_bar.currently_opened == -1);

    // builder: locks, hash, hint parsing
    MenuHelpSnapshot a, b;
    MenuHelpBuilder ba(a), bb(b);
    ba.reset(); bb.reset();
    ba.set_name("X"); bb.set_name("X");
    EXPECT(a.hash() == b.hash());
    bb.set_context("%d", 1);
    EXPECT(a.hash() != b.hash());
    ba.lock(HELP_TURN); ba.set(HELP_TURN, "Nope"); ba.hide(HELP_TURN);
    EXPECT(!a.actions[HELP_TURN].shown);
    ba.unlock(HELP_TURN); ba.set(HELP_TURN, "Yes");
    EXPECT(a.actions[HELP_TURN].shown && std::string(a.actions[HELP_TURN].verb) == "Yes");
    ba.set(HELP_PUSH, "a-very-long-verb-that-overflows");
    EXPECT(strlen(a.actions[HELP_PUSH].verb) == MENU_HELP_VERB_MAX - 1);
    ba.reset();
    menu_help_apply_hint_string(ba, "[sel]=toggle [>]=go to [back]=up [zz]=ignored");
    EXPECT(std::string(a.actions[HELP_PUSH].verb) == "toggle" && std::string(a.actions[HELP_SELECT].verb) == "go to");
    EXPECT(std::string(a.actions[HELP_BACK].verb) == "up" && !a.actions[HELP_TURN].shown);
    ba.reset();
    menu_help_apply_hint_string(ba, "[>]=step back");
    EXPECT(std::string(a.actions[HELP_SELECT].verb) == "step back" && !a.actions[HELP_PUSH].shown);
    menu_help_apply_hint_string(ba, nullptr);
    menu_help_apply_hint_string(ba, "no tags [broken");

    printf("Context help dispatch checks passed\\n");
    return 0;
}
`;

// --- footer renderer stays inside the strip below height() ---
const renderSource = `${common}
#define constrain(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))
#include <algorithm>
#include "display_abstract.h"
void DisplayTranslator::printf(const char *, ...) {}
void DisplayTranslator::println() {}
void DisplayTranslator::println(const char *) {}
void DisplayTranslator::printc(char) {}
bool DisplayTranslator::will_x_rows_fit_to_height(int, int) { return true; }
uint16_t DisplayTranslator::halfbright_565(uint16_t colour) { return colour >> 1; }
struct Rect { int x, y, w, h; };
struct RecordingDisplay : DisplayTranslator {
    int screen_w = 240, screen_h = 320;
    int cx = 0, cy = 0; bool wrap = true;
    std::vector<Rect> drawn;
    std::vector<std::string> texts;
    int full_height() override { return screen_h; }
    int width() override { return screen_w; }
    int getSingleRowHeight() override { return 8; }
    int characterWidth() override { return 6; }
    int currentCharacterWidth() override { return 6 * (size > 0 ? size : 1); }
    void setTextSize(int value) override { size = value + default_textsize; }
    void setTextWrap(bool value) override { wrap = value; }
    bool isTextWrap() override { return wrap; }
    void setCursor(int x, int y) override { cx = x; cy = y; }
    int getCursorX() override { return cx; }
    int getCursorY() override { return cy; }
    void print(const char *text) override {
        assert(!wrap);
        const int w = (int)strlen(text) * currentCharacterWidth();
        drawn.push_back({cx, cy, w, getRowHeight()});
        texts.push_back(text);
        cx += w;
    }
    void drawLine(int x0, int y0, int x1, int y1, uint16_t) override { drawn.push_back({std::min(x0,x1), std::min(y0,y1), std::abs(x1-x0)+1, std::abs(y1-y0)+1}); }
    void drawFastVLine(int x, int y, int h, uint16_t) override { drawn.push_back({x, y, 1, h}); }
    void drawFastHLine(int x, int y, int w, uint16_t) override { drawn.push_back({x, y, w, 1}); }
    void fillRect(int x, int y, int w, int h, uint16_t) override { drawn.push_back({x, y, w, h}); }
    void drawRect(int x, int y, int w, int h, uint16_t) override { drawn.push_back({x, y, w, h}); }
    void drawRoundRect(int x, int y, int w, int h, int, int) override { drawn.push_back({x, y, w, h}); }
    void fillRoundRect(int x, int y, int w, int h, int, int) override { drawn.push_back({x, y, w, h}); }
    void fillCircle(int x, int y, int r, uint16_t) override { drawn.push_back({x - r, y - r, 2 * r + 1, 2 * r + 1}); }
};
struct Menu {
    DisplayTranslator *tft = nullptr;
    MenuHelpSnapshot help_snapshot;
    int8_t help_anchor[3] = { 0, 38, 76 };
    bool help_overdrawn = false;
    void draw_help_footer();
};
${footerRender}
#endif
static int check(RecordingDisplay &d, Menu &menu, const char *label) {
    d.drawn.clear(); d.texts.clear();
    d.setTextSize(3); d.setCursor(17, 23); d.setTextWrap(true);
    menu.draw_help_footer();
    const int top = d.height(), bottom = d.full_height();
    for (const Rect &r : d.drawn) {
        if (r.x < 0 || r.y < top || r.x + r.w > d.width() || r.y + r.h > bottom) {
            fprintf(stderr, "%s: drew outside footer: %d,%d %dx%d (strip y %d..%d, w %d)\\n", label, r.x, r.y, r.w, r.h, top, bottom, d.width());
            return 1;
        }
    }
    // drawing state restored for whatever renders next
    assert(d.getTextSize() == 3 && d.getCursorX() == 17 && d.getCursorY() == 23 && d.isTextWrap());
    return 0;
}
int main() {
    RecordingDisplay d;
    assert(d.height() == d.full_height());      // no inset: unchanged layout
    d.set_bottom_inset(8 * 2 + 5);
    assert(d.height() == 320 - 21 && d.full_height() == 320);
    Menu menu; menu.tft = &d;
    MenuHelpBuilder help(menu.help_snapshot);
    help.reset();
    help.set_name("A very long control name that cannot fit");
    help.set_context("and some context too");
    help.set(HELP_TURN, "Adjust"); help.set(HELP_PUSH, "Apply"); help.set(HELP_BACK, "Cancel");
    help.set(HELP_BACK_HOLD, "Return"); help.set(HELP_SELECT, "Select");
    if (check(d, menu, "portrait")) return 1;
    // every verb is shown in full at 240px wide
    for (const char *v : { "Adjust", "Apply", "Cancel", "Return", "Select" })
        assert(std::find(d.texts.begin(), d.texts.end(), std::string(v)) != d.texts.end());
    // groups are laid out by real verb length: a lone 8-letter Back verb and an 8-letter
    // Select verb fit in full at 240px
    help.hide(HELP_BACK_HOLD);
    help.set(HELP_BACK, "Previous"); help.set(HELP_SELECT, "Settings");
    if (check(d, menu, "long single verbs")) return 1;
    for (const char *v : { "Previous", "Settings" })
        assert(std::find(d.texts.begin(), d.texts.end(), std::string(v)) != d.texts.end());
    // an empty Select group lends its space to Back
    help.hide(HELP_SELECT);
    help.set(HELP_BACK, "Previous"); help.set(HELP_BACK_HOLD, "QuickJmp");
    if (check(d, menu, "borrowed space")) return 1;
    for (const char *v : { "Previous", "QuickJmp" })
        assert(std::find(d.texts.begin(), d.texts.end(), std::string(v)) != d.texts.end());
    // too long for the group: trimmed, but still inside the footer
    help.set(HELP_SELECT, "Somethinglong");
    if (check(d, menu, "trimmed")) return 1;
    d.screen_w = 320; d.screen_h = 240;
    if (check(d, menu, "landscape")) return 1;
    d.screen_w = 128; d.screen_h = 64;
    if (check(d, menu, "compact")) return 1;
    menu.help_anchor[2] = -1;                   // device without a Select button
    if (check(d, menu, "no select")) return 1;
    for (const std::string &t : d.texts) assert(t != "Select");
    printf("Context help footer render checks passed\\n");
    return 0;
}
`;

const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'menu-context-help-'));
try {
    fs.writeFileSync(path.join(temporary, 'Arduino.h'), '#pragma once\n#include <cstdint>\n#include <cstring>\n#include <cstdlib>\nclass String {};\n');
    const executable = path.join(temporary, process.platform === 'win32' ? 'test.exe' : 'test');
    for (const [label, source] of [['dispatch', dispatchSource], ['render', renderSource]]) {
        const sourceFile = path.join(temporary, `${label}.cpp`);
        fs.writeFileSync(sourceFile, source);
        const compile = spawnSync(process.env.CXX || 'g++', [
            '-std=c++11', '-Wall', '-Wno-unused-function', '-Wno-unused-parameter', '-Wno-format-truncation', '-fsanitize=undefined',
            '-fno-sanitize-recover=all', '-I', temporary, '-I', include, sourceFile, '-o', executable,
        ], { encoding: 'utf8' });
        if (compile.error) throw compile.error;
        if (compile.status !== 0) throw new Error(`${label} compilation failed:\n${compile.stderr}`);
        const run = spawnSync(executable, [], { encoding: 'utf8' });
        process.stdout.write(run.stdout || '');
        process.stderr.write(run.stderr || '');
        if (run.status !== 0) throw new Error(`${label} checks failed`);
    }
} finally {
    removeTree(temporary);
}
