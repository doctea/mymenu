#pragma once

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "display_abstract.h"

#ifndef MAX_MESSAGES_LOG
	#define MAX_MESSAGES_LOG 50
#endif
#define MAX_MESSAGE_LENGTH 96

#ifndef ENABLE_MENU_FLASH
    #define ENABLE_MENU_FLASH 0
#endif
#ifndef MENU_FLASH_SOURCE_MAX
    #define MENU_FLASH_SOURCE_MAX 24
#endif
#ifndef MENU_FLASH_TEXT_MAX
    #define MENU_FLASH_TEXT_MAX 70
#endif
#ifndef DEFAULT_FLASH_MESSAGE_MS
    #define DEFAULT_FLASH_MESSAGE_MS 1000
#endif
static_assert(MAX_MESSAGES_LOG > 0, "MAX_MESSAGES_LOG must be positive");
static_assert(MENU_FLASH_SOURCE_MAX > 1, "MENU_FLASH_SOURCE_MAX must exceed one");
static_assert(MENU_FLASH_TEXT_MAX > 1, "MENU_FLASH_TEXT_MAX must exceed one");

struct MenuFlashMessage {
    char source[MENU_FLASH_SOURCE_MAX] = {};
    char text[MENU_FLASH_TEXT_MAX] = {};
    uint32_t duration_ms = 0;
    uint16_t colour = 0;
    int page_index = -1;

    MenuFlashMessage() = default;

    MenuFlashMessage(
        const char *source,
        const char *text,
        uint32_t duration_ms,
        uint16_t colour,
        int page_index = -1
    ) : duration_ms(duration_ms), colour(colour), page_index(page_index) {
        if (source != nullptr)
            strncpy(this->source, source, sizeof(this->source) - 1);
        if (text != nullptr)
            strncpy(this->text, text, sizeof(this->text) - 1);
    }

    void format(char *buffer, size_t capacity) const {
        if (source[0] != '\0' && text[0] != '\0')
            snprintf(buffer, capacity, "%s: %s", source, text);
        else
            snprintf(buffer, capacity, "%s%s", source, text);
    }
};

// TODO: Cross-core callers need a synchronized producer queue drained by the display core.
void message_flash(const MenuFlashMessage &message);
void message_flash(
    const char *text,
    const char *source = "Anon",
    uint16_t colour = C_WHITE,
    uint32_t duration_ms = DEFAULT_FLASH_MESSAGE_MS,
    int page_index = -1
);

#if ENABLE_MENU_FLASH
    #ifndef MENU_FLASH_MAX_VISIBLE
        #define MENU_FLASH_MAX_VISIBLE 2
    #endif
    #ifndef MENU_FLASH_QUEUE_CAPACITY
        #define MENU_FLASH_QUEUE_CAPACITY 8
    #endif
    static_assert(MENU_FLASH_MAX_VISIBLE > 0, "MENU_FLASH_MAX_VISIBLE must be positive");
    static_assert(MENU_FLASH_QUEUE_CAPACITY > 0, "MENU_FLASH_QUEUE_CAPACITY must be positive");

    struct MenuFlashEntry {
        MenuFlashMessage message;
        uint32_t shown_at = 0;
        bool shown = false;
        int slot = -1;
    };

    class MenuFlashQueue {
        MenuFlashEntry visible[MENU_FLASH_MAX_VISIBLE];
        MenuFlashEntry pending[MENU_FLASH_QUEUE_CAPACITY];
        int visible_count = 0;
        int pending_count = 0;
        int visible_limit = MENU_FLASH_MAX_VISIBLE;
        bool repaint_needed = false;

        int remove_visible(int index) {
            const int removed_slot = visible[index].slot;
            for (int next = index + 1; next < visible_count; ++next)
                visible[next - 1] = visible[next];
            --visible_count;
            repaint_needed = true;
            return removed_slot;
        }

        int first_free_slot() const {
            for (int slot = 0; slot < visible_limit; ++slot) {
                bool occupied = false;
                for (int index = 0; index < visible_count; ++index) {
                    if (visible[index].slot == slot) {
                        occupied = true;
                        break;
                    }
                }
                if (!occupied)
                    return slot;
            }
            return -1;
        }

        void promote(int preferred_slot = -1) {
            while (visible_count < visible_limit && pending_count > 0) {
                int slot = preferred_slot >= 0 ? preferred_slot : first_free_slot();
                preferred_slot = -1;
                if (slot < 0)
                    break;
                visible[visible_count] = pending[0];
                visible[visible_count].slot = slot;
                visible[visible_count].shown = false;
                ++visible_count;
                for (int index = 1; index < pending_count; ++index)
                    pending[index - 1] = pending[index];
                --pending_count;
                repaint_needed = true;
            }
        }

    public:
        void submit(const MenuFlashMessage &message) {
            if (message.duration_ms == 0 || visible_limit == 0)
                return;
            MenuFlashEntry entry;
            entry.message = message;
            if (visible_count < visible_limit) {
                entry.slot = first_free_slot();
                if (entry.slot >= 0) {
                    visible[visible_count++] = entry;
                    repaint_needed = true;
                    return;
                }
            }
            if (pending_count == MENU_FLASH_QUEUE_CAPACITY) {
                const int freed_slot = remove_visible(0);
                promote(freed_slot);
            }
            pending[pending_count++] = entry;
        }

        void update(uint32_t now, int limit) {
            if (limit < 0)
                limit = 0;
            if (limit > MENU_FLASH_MAX_VISIBLE)
                limit = MENU_FLASH_MAX_VISIBLE;
            visible_limit = limit;
            if (limit == 0) {
                if (visible_count > 0)
                    repaint_needed = true;
                visible_count = 0;
                pending_count = 0;
                return;
            }
            for (int index = 0; index < visible_count;) {
                if (visible[index].shown && now - visible[index].shown_at >= visible[index].message.duration_ms)
                    remove_visible(index);
                else
                    ++index;
            }
            while (visible_count > visible_limit) {
                if (pending_count == MENU_FLASH_QUEUE_CAPACITY) {
                    remove_visible(0);
                } else {
                    for (int index = pending_count; index > 0; --index)
                        pending[index] = pending[index - 1];
                    pending[0] = visible[visible_count - 1];
                    pending[0].shown = false;
                    ++pending_count;
                    remove_visible(visible_count - 1);
                }
            }
            promote();
        }

        int size() const { return visible_count; }
        int waiting() const { return pending_count; }
        int slot_limit() const { return visible_limit; }
        const MenuFlashEntry &get(int index) const { return visible[index]; }
        const MenuFlashEntry *get_slot(int slot) const {
            for (int index = 0; index < visible_count; ++index)
                if (visible[index].slot == slot)
                    return &visible[index];
            return nullptr;
        }
        void mark_shown_slot(int slot, uint32_t now) {
            for (int index = 0; index < visible_count; ++index) {
                if (visible[index].slot == slot && !visible[index].shown) {
                    visible[index].shown = true;
                    visible[index].shown_at = now;
                    break;
                }
            }
        }
        void mark_shown(int index, uint32_t now) {
            if (!visible[index].shown) {
                visible[index].shown = true;
                visible[index].shown_at = now;
            }
        }
        bool take_repaint_needed() {
            bool result = repaint_needed;
            repaint_needed = false;
            return result;
        }
        bool needs_repaint() const { return repaint_needed; }
        void request_repaint() { repaint_needed = true; }
    };
#endif

struct CircularMessageLog {
    char buf[MAX_MESSAGES_LOG][MAX_MESSAGE_LENGTH];
    int page_indices[MAX_MESSAGES_LOG];
    int head = 0;   // next write slot
    int count = 0;  // number of valid entries (capped at MAX_MESSAGES_LOG)

    void add(const char* msg, int page_index = -1) {
        strncpy(buf[head], msg, MAX_MESSAGE_LENGTH - 1);
        buf[head][MAX_MESSAGE_LENGTH - 1] = '\0';
        page_indices[head] = page_index;
        head = (head + 1) % MAX_MESSAGES_LOG;
        if (count < MAX_MESSAGES_LOG) count++;
    }

    void clear() { head = 0; count = 0; }

    // i=0 is oldest, i=count-1 is newest
    const char* get(int i) const {
        int oldest = (head - count + MAX_MESSAGES_LOG * 2) % MAX_MESSAGES_LOG;
        return buf[(oldest + i) % MAX_MESSAGES_LOG];
    }

    int get_page_index(int i) const {
        if (i < 0 || i >= count)
            return -1;
        int oldest = (head - count + MAX_MESSAGES_LOG * 2) % MAX_MESSAGES_LOG;
        return page_indices[(oldest + i) % MAX_MESSAGES_LOG];
    }

    int size() const { return count; }
};

extern CircularMessageLog message_log;
void messages_log_add(const char* msg);
void messages_log_add(String msg);          // backward-compat wrapper
void messages_log_add_fmt(const char* fmt, ...);
void messages_log_clear();

void setup_messages_menu();