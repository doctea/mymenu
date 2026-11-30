#pragma once

// Context-sensitive help footer: semantic types shared by Menu, MenuItem and controls.
//
// Build with -DENABLE_MENU_CONTEXT_HELP=1 to enable.  When disabled (default) nothing in
// this file is compiled and MenuItem/Menu layouts are unchanged.
//
// How a footer is produced each frame (foreground display context only):
//   1. Menu fills navigation defaults for where the user is (root / page / opened item).
//   2. The focused item's describe_help() adds what its own inputs do.
//   3. The item's optional set_help() callback runs last, for app-specific wording.
// Each step only touches the keys it sets.  ctx.item_state tells a control whether it is
// merely SELECTED (highlighted; Menu owns Turn/Back) or OPENED (it receives the input).
//
// Contract for describe_help()/callbacks: cheap, read-only, bounded and non-allocating.
// Never call input handlers to "find out" what they do; describe from flags/state.

#ifndef ENABLE_MENU_CONTEXT_HELP
    #define ENABLE_MENU_CONTEXT_HELP 0
#endif

#if ENABLE_MENU_CONTEXT_HELP

#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Physical inputs, in the order the footer groups them (encoder | Back | Select).
enum MenuHelpKey : uint8_t {
    HELP_TURN = 0,      // encoder rotation
    HELP_PUSH,          // encoder push (button_select)
    HELP_BACK,          // Back, short press (released within LONGPRESS_MILLIS)
    HELP_BACK_HOLD,     // Back, held past LONGPRESS_MILLIS
    HELP_SELECT,        // the auxiliary 'Select' button (button_right in code)
    HELP_KEY_COUNT
};

enum MenuHelpPhase : uint8_t {
    HELP_PHASE_ROOT = 0,    // no page opened: encoder cycles pages
    HELP_PHASE_PAGE,        // page opened, nothing opened on it
    HELP_PHASE_ITEM         // an item on the page is opened
};

enum MenuHelpItemState : uint8_t {
    HELP_ITEM_NONE = 0,     // describing navigation only (no focused item)
    HELP_ITEM_SELECTED,     // highlighted but not opened: Menu/parent owns Turn and Back
    HELP_ITEM_OPENED        // opened: the item receives all input
};

struct MenuHelpContext {
    MenuHelpPhase phase = HELP_PHASE_ROOT;
    MenuHelpItemState item_state = HELP_ITEM_NONE;
    uint8_t depth = 0;                  // 0 = item directly on the page, 1+ = inside submenus
    bool quickjump_available = false;   // holding Back does something
    bool quickjump_returns = false;     // ...and it returns to the previous page
};

#ifndef MENU_HELP_NAME_MAX
    #define MENU_HELP_NAME_MAX 28
#endif
#ifndef MENU_HELP_CONTEXT_MAX
    #define MENU_HELP_CONTEXT_MAX 24
#endif
#ifndef MENU_HELP_VERB_MAX
    #define MENU_HELP_VERB_MAX 12
#endif

struct MenuHelpAction {
    bool shown;
    char verb[MENU_HELP_VERB_MAX];
};

// Fixed-size, zero-padded so hashing the whole struct is deterministic.
struct MenuHelpSnapshot {
    char name[MENU_HELP_NAME_MAX];
    char context[MENU_HELP_CONTEXT_MAX];
    MenuHelpAction actions[HELP_KEY_COUNT];

    void clear() { memset(this, 0, sizeof(*this)); }

    // FNV-1a over the bytes: one integer compare per frame decides whether to repaint.
    uint32_t hash() const {
        const uint8_t *bytes = (const uint8_t*)this;
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < sizeof(*this); i++) {
            h ^= bytes[i];
            h *= 16777619u;
        }
        return h;
    }
};

// Copies text immediately (never keeps caller pointers: labels and static format
// buffers mutate in place).  Keys can be locked so a SELECTED child can't overwrite
// what its parent actually does with that input.
class MenuHelpBuilder {
    MenuHelpSnapshot &snapshot;
    uint8_t locked = 0;

    static void copy(char *dest, size_t size, const char *src) {
        memset(dest, 0, size);
        if (src != nullptr)
            strncpy(dest, src, size - 1);
    }
    bool is_locked(MenuHelpKey key) const { return (locked >> key) & 1; }

    public:
    explicit MenuHelpBuilder(MenuHelpSnapshot &target) : snapshot(target) {}

    void reset() { snapshot.clear(); locked = 0; }

    void set_name(const char *name) { copy(snapshot.name, sizeof(snapshot.name), name); }
    void set_context(const char *format, ...) __attribute__((format(printf, 2, 3))) {
        char buffer[MENU_HELP_CONTEXT_MAX];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        copy(snapshot.context, sizeof(snapshot.context), buffer);
    }
    void clear_context() { copy(snapshot.context, sizeof(snapshot.context), nullptr); }

    // Show `verb` for `key`.  Ignored if the key is locked by a parent.
    void set(MenuHelpKey key, const char *verb) {
        if (key >= HELP_KEY_COUNT || is_locked(key)) return;
        snapshot.actions[key].shown = true;
        copy(snapshot.actions[key].verb, sizeof(snapshot.actions[key].verb), verb);
    }
    // Hide `key` (input does nothing here).  Ignored if locked.
    void hide(MenuHelpKey key) {
        if (key >= HELP_KEY_COUNT || is_locked(key)) return;
        memset(&snapshot.actions[key], 0, sizeof(snapshot.actions[key]));
    }

    void lock(MenuHelpKey key)   { if (key < HELP_KEY_COUNT) locked |= (uint8_t)(1 << key); }
    void unlock(MenuHelpKey key) { if (key < HELP_KEY_COUNT) locked &= (uint8_t)~(1 << key); }
    uint8_t get_locks() const { return locked; }
    void set_locks(uint8_t mask) { locked = mask; }

    const MenuHelpSnapshot &get() const { return snapshot; }
    bool is_shown(MenuHelpKey key) const { return key < HELP_KEY_COUNT && snapshot.actions[key].shown; }
    const char *verb(MenuHelpKey key) const { return key < HELP_KEY_COUNT ? snapshot.actions[key].verb : ""; }
};

class MenuItem;
// App-level help callback, attached with MenuItem::set_help().  Runs after the item's own
// describe_help(), so it can refine or override.  `item` is the item being described.
typedef void (*MenuHelpFn)(MenuItem *item, const MenuHelpContext &ctx, MenuHelpBuilder &help);

// Common vocabulary, so wording stays consistent across controls.
// Verbs in the same group share its width (laid out by real length, longest trimmed only if
// needed).  At 240px wide: encoder Turn+Push ~12 chars together, Back+Back-hold ~12 together
// (more when Select shows nothing), Select ~9.  See README-ADDING-HELP.md.
#define HELP_VERB_PAGES     "Pages"     // Turn at root / Back from a page
#define HELP_VERB_OPEN      "Open"
#define HELP_VERB_SELECT    "Select"    // Turn moves the highlight
#define HELP_VERB_CLOSE     "Close"
#define HELP_VERB_EDIT      "Edit"      // Push opens a value for editing
#define HELP_VERB_DONE      "Done"      // Push closes; changes already took effect
#define HELP_VERB_APPLY     "Apply"     // Push commits a pending change, stays open
#define HELP_VERB_SET       "Set"       // Push commits a pending change and closes
#define HELP_VERB_CANCEL    "Cancel"    // Back discards a pending change
#define HELP_VERB_ADJUST    "Adjust"    // Turn changes a pending value (needs Apply/Set)
#define HELP_VERB_CHANGE    "Change"    // Turn changes the value live
#define HELP_VERB_CHOOSE    "Choose"    // Turn picks from a list
#define HELP_VERB_TOGGLE    "Toggle"
#define HELP_VERB_RUN       "Run"       // Push fires an action immediately
#define HELP_VERB_RUN_ASK   "Run?"      // Push asks for confirmation first
#define HELP_VERB_YES       "Yes"       // Push confirms
#define HELP_VERB_PAINT     "Paint"     // Turn while push is held applies to each step
#define HELP_VERB_JUMP      "Jump"      // Back-hold: QuickJump
#define HELP_VERB_RETURN    "Return"    // Back-hold: back from QuickJump
#define HELP_VERB_GOTO      "Go to"     // Select: open the page of the chosen thing (menu_jump.h)

// ---- helpers for the common control shapes ----

// Acts on push without opening (ActionItem, toggles): only the SELECTED state matters.
inline void menu_help_describe_inline(const MenuHelpContext &ctx, MenuHelpBuilder &help,
                                      const char *label, const char *push_verb) {
    help.set_name(label);
    if (ctx.item_state == HELP_ITEM_SELECTED)
        help.set(HELP_PUSH, push_verb);
}

// Push opens an "are you sure" state; the next push acts, Back cancels.
inline void menu_help_describe_confirm(const MenuHelpContext &ctx, MenuHelpBuilder &help, const char *label) {
    help.set_name(label);
    if (ctx.item_state == HELP_ITEM_SELECTED) {
        help.set(HELP_PUSH, HELP_VERB_RUN_ASK);
    } else if (ctx.item_state == HELP_ITEM_OPENED) {
        help.hide(HELP_TURN);
        help.set(HELP_PUSH, HELP_VERB_YES);
        help.set(HELP_BACK, HELP_VERB_CANCEL);
    }
}

// Apply an existing in-body hint string of the form "[sel]=toggle [>]=go to [back]=up"
// (as used by ActionListSource::hint()).  [sel] = encoder push, [>] = Select, [back] = Back.
// Unknown tags are ignored.  A value runs until the next " [" or the end of the string.
inline void menu_help_apply_hint_string(MenuHelpBuilder &help, const char *hint) {
    if (hint == nullptr) return;
    const char *p = hint;
    while ((p = strchr(p, '[')) != nullptr) {
        const char *close = strstr(p, "]=");
        if (close == nullptr) break;
        const size_t tag_len = (size_t)(close - p - 1);
        const char *value = close + 2;
        const char *value_end = strstr(value, " [");
        if (value_end == nullptr) value_end = value + strlen(value);
        char verb[MENU_HELP_VERB_MAX];
        size_t value_len = (size_t)(value_end - value);
        if (value_len >= sizeof(verb)) value_len = sizeof(verb) - 1;
        memcpy(verb, value, value_len);
        verb[value_len] = '\0';
        if (tag_len == 3 && strncmp(p + 1, "sel", 3) == 0)        help.set(HELP_PUSH, verb);
        else if (tag_len == 1 && p[1] == '>')                      help.set(HELP_SELECT, verb);
        else if (tag_len == 4 && strncmp(p + 1, "back", 4) == 0)  help.set(HELP_BACK, verb);
        p = value_end;
    }
}

#endif // ENABLE_MENU_CONTEXT_HELP
