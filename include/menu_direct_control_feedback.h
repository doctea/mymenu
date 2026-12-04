#pragma once

// Shows external-controller activity on screen as flash messages.
// Input handlers may run with interrupts disabled, so report_*() only records what happened;
// call flush() from the main loop to format and display it. Not safe for concurrent producers.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "direct_controls.h"
#include "menu_flash.h"

#ifndef DIRECT_CONTROL_FEEDBACK_MAX_CHANGES
    #define DIRECT_CONTROL_FEEDBACK_MAX_CHANGES 4
#endif
#ifndef DIRECT_CONTROL_FEEDBACK_MAX_SLOTS
    #define DIRECT_CONTROL_FEEDBACK_MAX_SLOTS 16
#endif

// One physical control's current target; an empty slot leaves the control unmapped.
struct DirectControlSlot {
    DirectControlHost *host = nullptr;
    const DirectControl *control = nullptr;

    DirectControlSlot() = default;
    DirectControlSlot(DirectControlHost *host, const DirectControl *control) : host(host), control(control) {}
};

class DirectControlFeedback {
public:
    // Colour of the flash boxes, e.g. the colour of whatever the controls are currently editing.
    uint16_t colour = C_WHITE;

    explicit DirectControlFeedback(const char *source) : source(source) {}

    // A mapped control was changed from the external device; repeats before flush() are merged.
    void report_change(DirectControlHost &host, const DirectControl &control) {
        for (size_t index = 0; index < change_count; ++index) {
            if (changes[index].host == &host && changes[index].control == &control)
                return;
        }
        if (change_count == DIRECT_CONTROL_FEEDBACK_MAX_CHANGES)
            return;
        changes[change_count].host = &host;
        changes[change_count].control = &control;
        ++change_count;
    }

    // The device's controls now map to these slots, in physical order (slot 0 is shown as 1).
    void report_mapping(const char *mapping_label, const DirectControlSlot *slots, size_t count) {
        if (count > DIRECT_CONTROL_FEEDBACK_MAX_SLOTS)
            count = DIRECT_CONTROL_FEEDBACK_MAX_SLOTS;
        snprintf(this->mapping_label, sizeof(this->mapping_label), "%s", mapping_label ? mapping_label : "");
        for (size_t index = 0; index < count; ++index)
            mapping[index] = slots[index];
        mapping_count = count;
        mapping_pending = true;
    }

    void flush() {
        #ifdef ENABLE_SCREEN
            if (mapping_pending)
                flash_mapping();
            for (size_t index = 0; index < change_count; ++index)
                flash_change(*changes[index].host, *changes[index].control);
        #endif
        mapping_pending = false;
        change_count = 0;
    }

    // e.g. "Kick 1-4, Snare 5-8": consecutive slots sharing a host are shown as one range; entries that don't fit are dropped whole.
    void format_mapping(char *buffer, size_t capacity) const {
        if (buffer == nullptr || capacity == 0)
            return;
        buffer[0] = '\0';
        size_t used = 0;
        for (size_t first = 0; first < mapping_count;) {
            if (mapping[first].host == nullptr || mapping[first].control == nullptr) {
                ++first;
                continue;
            }
            size_t last = first;
            while (last + 1 < mapping_count && mapping[last + 1].host == mapping[first].host)
                ++last;
            const char *name = mapping[first].host->get_direct_control_host_label();
            if (name == nullptr || name[0] == '\0')
                name = mapping[first].control->label;
            const char *separator = used > 0 ? ", " : "";
            int written;
            if (first == last)
                written = snprintf(buffer + used, capacity - used, "%s%s %u", separator, name, (unsigned)(first + 1));
            else
                written = snprintf(buffer + used, capacity - used, "%s%s %u-%u", separator, name, (unsigned)(first + 1), (unsigned)(last + 1));
            if (written < 0 || (size_t)written >= capacity - used) {
                buffer[used] = '\0';
                return;
            }
            used += (size_t)written;
            first = last + 1;
        }
    }

    // e.g. "Steps 12"; the host label is used as the message source, giving "Kick: Steps 12".
    static void format_change(DirectControlHost &host, const DirectControl &control, char *buffer, size_t capacity) {
        if (buffer == nullptr || capacity == 0)
            return;
        char value[24];
        control.format_value(host, control.get(host), value, sizeof(value));
        snprintf(buffer, capacity, "%s %s", control.label, value);
    }

    // Position within the control's range: 0..1, or -1..1 for ranges spanning zero.
    static float value_indicator(const DirectControlHost &host, const DirectControl &control, bool &centered) {
        const double minimum = control.minimum(host);
        const double maximum = control.maximum(host);
        const double value = control.get(host);
        centered = minimum < 0.0 && maximum > 0.0;
        if (centered)
            return (float)(value >= 0.0 ? value / maximum : value / -minimum);
        if (!(maximum > minimum))
            return 0.0f;
        return (float)((value - minimum) / (maximum - minimum));
    }

private:
    const char *source;
    DirectControlSlot changes[DIRECT_CONTROL_FEEDBACK_MAX_CHANGES];
    size_t change_count = 0;
    DirectControlSlot mapping[DIRECT_CONTROL_FEEDBACK_MAX_SLOTS];
    size_t mapping_count = 0;
    char mapping_label[MENU_FLASH_SOURCE_MAX] = {};
    bool mapping_pending = false;

    // Nonzero keys let a newer message replace the visible one instead of queueing behind it.
    static uint32_t change_key(const DirectControlHost &host, const DirectControl &control) {
        const uint32_t key = (uint32_t)(uintptr_t)&host * 31u + (uint32_t)(uintptr_t)&control;
        return key != 0 ? key : 1;
    }

    uint32_t mapping_key() const {
        const uint32_t key = (uint32_t)(uintptr_t)this ^ 0x4d415050u;
        return key != 0 ? key : 1;
    }

    #ifdef ENABLE_SCREEN
        void flash_change(DirectControlHost &host, const DirectControl &control) {
            char text[MENU_FLASH_TEXT_MAX];
            format_change(host, control, text, sizeof(text));
            const char *host_label = host.get_direct_control_host_label();
            const char *message_source = host_label != nullptr && host_label[0] != '\0' ? host_label : source;
            MenuFlashMessage message(message_source, text, DEFAULT_FLASH_MESSAGE_MS, this->colour);
            message.update_key = change_key(host, control);
            message.log_to_history = false;
            message.has_value_indicator = true;
            message.value_indicator = value_indicator(host, control, message.value_indicator_centered);
            message_flash(message);
        }

        void flash_mapping() {
            char text[MENU_FLASH_TEXT_MAX];
            format_mapping(text, sizeof(text));
            char message_source[MENU_FLASH_SOURCE_MAX] = {};
            strncat(message_source, source, sizeof(message_source) - 1);
            if (mapping_label[0] != '\0') {
                strncat(message_source, " ", sizeof(message_source) - 1 - strlen(message_source));
                strncat(message_source, mapping_label, sizeof(message_source) - 1 - strlen(message_source));
            }
            MenuFlashMessage message(message_source, text[0] ? text : "Nothing mapped", DEFAULT_FLASH_MESSAGE_MS, this->colour);
            message.update_key = mapping_key();
            message_flash(message);
        }
    #endif
};
