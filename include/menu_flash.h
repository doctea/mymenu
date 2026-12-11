#pragma once

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "display_abstract.h"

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

enum MenuFlashPriority : uint8_t {
    MENU_FLASH_PRIORITY_NORMAL = 0,
    MENU_FLASH_PRIORITY_HIGH = 1
};

static_assert(MENU_FLASH_SOURCE_MAX > 1, "MENU_FLASH_SOURCE_MAX must exceed one");
static_assert(MENU_FLASH_TEXT_MAX > 1, "MENU_FLASH_TEXT_MAX must exceed one");

struct MenuFlashMessage {
    char source[MENU_FLASH_SOURCE_MAX] = {};
    char text[MENU_FLASH_TEXT_MAX] = {};
    uint32_t duration_ms = 0;
    uint16_t colour = 0;
    int page_index = -1;
    uint32_t update_key = 0;
    uint32_t group_id = 0;
    uint8_t priority = MENU_FLASH_PRIORITY_NORMAL;
    bool log_to_history = true;
    bool has_value_indicator = false;
    bool value_indicator_centered = false;
    float value_indicator = 0.0f;
    // Largest text size (0-2) the body may use; boxes are sized to their content, so a lower
    // value keeps frequent messages (e.g. knob turns) small.
    uint8_t max_text_size = 2;
    // Draw the box nearly the full screen width (1-pixel margins instead of 4), for a few more
    // characters per line, e.g. a grid of labels in large text.
    bool wide = false;
    // Optional, both empty by default (drawn as before): a title in large text under the heading,
    // e.g. the name of what the message is about, and a short note at the heading's right end,
    // e.g. "1/3". See set_title().
    char title[MENU_FLASH_SOURCE_MAX] = {};
    char corner[8] = {};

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

    void set_title(const char *title_text, const char *corner_text = nullptr) {
        title[0] = '\0';
        corner[0] = '\0';
        if (title_text != nullptr)
            strncpy(title, title_text, sizeof(title) - 1);
        if (corner_text != nullptr)
            strncpy(corner, corner_text, sizeof(corner) - 1);
    }

    void format(char *buffer, size_t capacity) const {
        if (title[0] != '\0') {
            snprintf(buffer, capacity, "%s %s: %s", source, title, text);
            return;
        }
        if (source[0] != '\0' && text[0] != '\0')
            snprintf(buffer, capacity, "%s: %s", source, text);
        else
            snprintf(buffer, capacity, "%s%s", source, text);
    }
};

// TODO: Cross-core callers need a synchronized producer queue drained by the display core.
void message_flash(const MenuFlashMessage &message);
void message_flash_clear_group(uint32_t group_id);
void message_flash_shorten_group(uint32_t group_id, uint32_t remaining_ms);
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
        uint32_t activity_order = 0;
    };

    class MenuFlashQueue {
        MenuFlashEntry visible[MENU_FLASH_MAX_VISIBLE];
        MenuFlashEntry pending[MENU_FLASH_QUEUE_CAPACITY];
        int visible_count = 0;
        int pending_count = 0;
        int visible_limit = MENU_FLASH_MAX_VISIBLE;
        bool repaint_needed = false;
        uint32_t activity_order = 0;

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

        bool entry_is_older(const MenuFlashEntry &left, const MenuFlashEntry &right) const {
            return static_cast<int32_t>(left.activity_order - right.activity_order) < 0;
        }

        int least_recent_eligible(uint8_t priority) const {
            int oldest_index = -1;
            for (int index = 0; index < visible_count; ++index) {
                if (visible[index].message.priority > priority)
                    continue;
                if (oldest_index < 0 || entry_is_older(visible[index], visible[oldest_index]))
                    oldest_index = index;
            }
            return oldest_index;
        }

        int find_visible_key(uint32_t key) const {
            if (key == 0)
                return -1;
            for (int index = 0; index < visible_count; ++index)
                if (visible[index].message.update_key == key)
                    return index;
            return -1;
        }

        int find_pending_key(uint32_t key) const {
            if (key == 0)
                return -1;
            for (int index = 0; index < pending_count; ++index)
                if (pending[index].message.update_key == key)
                    return index;
            return -1;
        }

        bool insert_pending(const MenuFlashEntry &entry) {
            if (pending_count == MENU_FLASH_QUEUE_CAPACITY)
                return false;
            int insert_at = pending_count;
            while (insert_at > 0
                && pending[insert_at - 1].message.priority < entry.message.priority) {
                pending[insert_at] = pending[insert_at - 1];
                --insert_at;
            }
            pending[insert_at] = entry;
            ++pending_count;
            return true;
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
                visible[visible_count].activity_order = ++activity_order;
                ++visible_count;
                for (int index = 1; index < pending_count; ++index)
                    pending[index - 1] = pending[index];
                --pending_count;
                repaint_needed = true;
            }
        }

    public:
        void submit(const MenuFlashMessage &message, uint32_t now = 0) {
            if (message.duration_ms == 0 || visible_limit == 0)
                return;

            const int visible_match = find_visible_key(message.update_key);
            if (visible_match >= 0) {
                const int slot = visible[visible_match].slot;
                const bool has_been_shown = visible[visible_match].shown;
                visible[visible_match].message = message;
                visible[visible_match].slot = slot;
                visible[visible_match].shown = has_been_shown;
                visible[visible_match].shown_at = now;
                visible[visible_match].activity_order = ++activity_order;
                repaint_needed = true;
                return;
            }

            const int pending_match = find_pending_key(message.update_key);
            if (pending_match >= 0) {
                MenuFlashEntry entry = pending[pending_match];
                entry.message = message;
                entry.activity_order = ++activity_order;
                for (int index = pending_match + 1; index < pending_count; ++index)
                    pending[index - 1] = pending[index];
                --pending_count;
                insert_pending(entry);
                repaint_needed = true;
                return;
            }

            MenuFlashEntry entry;
            entry.message = message;
            entry.activity_order = ++activity_order;
            if (pending_count == 0 && visible_count < visible_limit) {
                entry.slot = first_free_slot();
                if (entry.slot >= 0) {
                    visible[visible_count++] = entry;
                    repaint_needed = true;
                    return;
                }
            }

            const bool can_preempt = message.update_key != 0
                || message.priority > MENU_FLASH_PRIORITY_NORMAL;
            if (can_preempt) {
                const int replace_index = least_recent_eligible(message.priority);
                if (replace_index >= 0) {
                    entry.slot = visible[replace_index].slot;
                    entry.shown = true;
                    entry.shown_at = now;
                    visible[replace_index] = entry;
                    repaint_needed = true;
                    return;
                }
            }

            if (!insert_pending(entry) && !can_preempt) {
                const int replace_index = least_recent_eligible(message.priority);
                if (replace_index >= 0) {
                    const int freed_slot = remove_visible(replace_index);
                    promote(freed_slot);
                    insert_pending(entry);
                }
            }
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

        void clear_group(uint32_t group_id) {
            if (group_id == 0)
                return;
            for (int index = 0; index < visible_count;) {
                if (visible[index].message.group_id == group_id)
                    remove_visible(index);
                else
                    ++index;
            }
            for (int index = 0; index < pending_count;) {
                if (pending[index].message.group_id == group_id) {
                    for (int next = index + 1; next < pending_count; ++next)
                        pending[next - 1] = pending[next];
                    --pending_count;
                } else {
                    ++index;
                }
            }
            promote();
        }

        void shorten_group(uint32_t group_id, uint32_t now, uint32_t remaining_ms) {
            if (group_id == 0)
                return;
            for (int index = 0; index < visible_count; ++index) {
                MenuFlashEntry &entry = visible[index];
                if (entry.message.group_id != group_id || !entry.shown)
                    continue;
                const uint32_t elapsed = now - entry.shown_at;
                const uint32_t remaining = elapsed >= entry.message.duration_ms
                    ? 0 : entry.message.duration_ms - elapsed;
                if (remaining_ms < remaining) {
                    entry.message.duration_ms = elapsed + remaining_ms;
                    repaint_needed = true;
                }
            }
            for (int index = 0; index < pending_count; ++index) {
                MenuFlashEntry &entry = pending[index];
                if (entry.message.group_id == group_id && remaining_ms < entry.message.duration_ms)
                    entry.message.duration_ms = remaining_ms;
            }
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

