#pragma once

// Remote viewer serial protocol — shared between all mymenu-based projects.
//
// Include this in exactly ONE translation unit per project (your main .cpp).
// Requires: extern Menu *menu  (provided by all ENABLE_SCREEN projects).
// Activate by defining ENABLE_REMOTE_VIEWER in build flags.
//
// Wire protocol (device → host):
//   ==VIEWER-HELLO==\nwidth:W\nheight:H\nprefix:1\ncontrols:...\n==END-VIEWER-HELLO==
//   ==START-FRAME== [w:2][h:2][enc:1][size:4][payload] ==END-FRAME==
//
// Wire protocol (host → device):
//   '^'            (bare, no prefix) — request capability announcement
//   '\x01' + cmd   — command byte:
//      d / f   knob left / right
//      b / B   encoder push down / up (hold-and-turn gestures work like the panel)
//      a / A   Back short / Back long.  The VIEWER times the press (threshold from the
//              hello's longpress_ms) and sends exactly one of these per press, so serial
//              lag can't turn a short press into a long one.
//      n       Select (button_right) press
//      e / L / X / [ / ] / ?   frame request / toggle live / stop live / page prev/next / summary
//   Input events are dispatched in arrival order.

#ifdef ENABLE_REMOTE_VIEWER

#include "menu.h"
#include "serial_output.h"

extern Menu *menu;

#ifndef ARDUINO_BOARD
    #define ARDUINO_BOARD "unknown"
#endif

#define VIEWER_PREFIX_BYTE  ((char)0x01)
#define VIEWER_INPUT_QUEUE_SIZE 48      // ordered input events awaiting dispatch

#ifndef REMOTE_VIEWER_HELLO_RESEND_MS
    #define REMOTE_VIEWER_HELLO_RESEND_MS 2000
#endif
#ifndef REMOTE_VIEWER_HELLO_MAX_AUTO_SENDS
    #define REMOTE_VIEWER_HELLO_MAX_AUTO_SENDS 1
#endif

#define RV_STRINGIFY_HELPER(x) #x
#define RV_STRINGIFY(x) RV_STRINGIFY_HELPER(x)

static const char *remote_viewer_feature_flags() {
    return
            "MENU_PERF_PARTIAL_UPDATES="
        #if defined(MENU_PERF_PARTIAL_UPDATES)
            "1;"
        #else
            "0;"
        #endif
        "REMOTE_VIEWER_LIVE_MAX_FPS="
        #ifdef REMOTE_VIEWER_LIVE_MAX_FPS
            "1;"
        #else
            "0;"
        #endif
        "ENABLE_SERIAL_OUTPUT_QUEUE="
        #ifdef ENABLE_SERIAL_OUTPUT_QUEUE
            "1;"
        #else
            "0;"
        #endif
        ;
}

static const char *remote_viewer_build_flags() {
    return
        "ENABLE_REMOTE_VIEWER=1;"
        "ENABLE_SCREEN=1;"
        "TFT_BODMER=1;"
        "BODMER_SPRITE=1;"
        "MENU_PERF_PARTIAL_UPDATES="
        #if defined(MENU_PERF_PARTIAL_UPDATES)
            RV_STRINGIFY(MENU_PERF_PARTIAL_UPDATES) ";"
        #else
            "0;"
        #endif
        "REMOTE_VIEWER_LIVE_MAX_FPS="
        #ifdef REMOTE_VIEWER_LIVE_MAX_FPS
            RV_STRINGIFY(REMOTE_VIEWER_LIVE_MAX_FPS) ";"
        #else
            "default(8);"
        #endif
        ;
}

// Panel inputs from the viewer, kept in arrival order: a fast "push down, turn, turn,
// push up" must reach the menu in that order for hold-and-turn gestures to work.
enum _ViewerInputEvent : uint8_t {
    VIEWER_IN_KNOB_LEFT = 0,
    VIEWER_IN_KNOB_RIGHT,
    VIEWER_IN_SELECT_DOWN,
    VIEWER_IN_SELECT_UP,
    VIEWER_IN_BACK,
    VIEWER_IN_BACK_LONG,
    VIEWER_IN_RIGHT,
};

struct _ViewerInputQueue {
    uint8_t events[VIEWER_INPUT_QUEUE_SIZE];
    uint8_t head = 0;
    uint8_t count = 0;
    // false (event dropped) when full; a release is never dropped for a queued press
    bool push(_ViewerInputEvent event) {
        if (count >= VIEWER_INPUT_QUEUE_SIZE) {
            if (event != VIEWER_IN_SELECT_UP) return false;
            // keep the release: overwrite the newest event so a held push can't get stuck
            events[(head + count - 1) % VIEWER_INPUT_QUEUE_SIZE] = event;
            return true;
        }
        events[(head + count) % VIEWER_INPUT_QUEUE_SIZE] = event;
        count++;
        return true;
    }
    bool pop(_ViewerInputEvent &event) {
        if (count == 0) return false;
        event = (_ViewerInputEvent)events[head];
        head = (head + 1) % VIEWER_INPUT_QUEUE_SIZE;
        count--;
        return true;
    }
};

struct _ViewerPendingState {
    _ViewerInputQueue inputs;
    bool     send_frame      = false;
    bool     toggle_live     = false;
    bool     hello_sent      = false;
    uint32_t last_hello_sent_at = 0;
    uint8_t  hello_auto_send_count = 0;
};

static _ViewerPendingState _viewer_state;

// Send the capability announcement to the host over Serial.
// Called automatically on first serial connection and whenever '^' is received.
static void send_viewer_hello() {
    foundling::SerialPacket hello;
    if (!hello) return;
    const foundling::SerialOutputStats stats = foundling::serial_output().stats();
    hello.println("==VIEWER-HELLO==");
    hello.printf("width:%d\n",  menu->tft->width());
    hello.printf("height:%d\n", menu->tft->full_height());   // physical: frames are full framebuffer
    hello.println("prefix:1");
    hello.printf("pixel_format:%s\n", menu->tft->viewer_pixel_format());
    hello.printf("board:%s\n", ARDUINO_BOARD);
    hello.printf("cpu_mhz:%lu\n", (unsigned long)(F_CPU / 1000000UL));
    hello.printf("pages:%d\n", menu->get_number_pages());
    hello.printf("page_index:%d\n", menu->get_selected_page_index());
    hello.printf("page_title:%s\n", menu->get_selected_page_title());
    hello.printf("profile:%s\n", menu->get_profile_string());
    hello.printf("flags:%s\n", remote_viewer_feature_flags());
    hello.printf("build_flags:%s\n", remote_viewer_build_flags());
    hello.printf("serial_output:queued=%u,dropped=%lu,short_writes=%lu,packets_ok=%lu,packets_failed=%lu\n",
        (unsigned int)stats.queued_bytes, (unsigned long)stats.dropped_bytes,
        (unsigned long)stats.short_writes, (unsigned long)stats.packets_completed,
        (unsigned long)stats.packets_failed);
    hello.printf("longpress_ms:%u\n", (unsigned int)LONGPRESS_MILLIS);
    hello.print("controls:d=knob_left,f=knob_right,a=button_back,A=button_back_long,"
                "b=button_select_down,B=button_select_up");
    #ifdef PIN_BUTTON_C
    hello.print(",n=button_right");
    #endif
    hello.print(",[]=page_prev_next,?=summary");
    hello.println();
    hello.println("==END-VIEWER-HELLO==");
    hello.finish();
}

static void _handle_viewer_command(char cmd) {
    switch (cmd) {
        case 'd': _viewer_state.inputs.push(VIEWER_IN_KNOB_LEFT);   _viewer_state.send_frame = true; break;
        case 'f': _viewer_state.inputs.push(VIEWER_IN_KNOB_RIGHT);  _viewer_state.send_frame = true; break;
        case 'b': _viewer_state.inputs.push(VIEWER_IN_SELECT_DOWN); _viewer_state.send_frame = true; break;
        case 'B': _viewer_state.inputs.push(VIEWER_IN_SELECT_UP);   _viewer_state.send_frame = true; break;
        case 'a': _viewer_state.inputs.push(VIEWER_IN_BACK);        _viewer_state.send_frame = true; break;
        case 'A': _viewer_state.inputs.push(VIEWER_IN_BACK_LONG);   _viewer_state.send_frame = true; break;
        case 'n': _viewer_state.inputs.push(VIEWER_IN_RIGHT);       _viewer_state.send_frame = true; break;
        case 'e':
            _viewer_state.send_frame = true;
            break;
        case 'L':
            _viewer_state.toggle_live = !_viewer_state.toggle_live;
            _viewer_state.send_frame = true;
            break;
        case '[':
            if (menu) menu->select_previous_page();
            send_viewer_hello();
            _viewer_state.send_frame = true;
            break;
        case ']':
            if (menu) menu->select_next_page();
            send_viewer_hello();
            _viewer_state.send_frame = true;
            break;
        case '?':
            send_viewer_hello();
            break;
        case 'X':
            _viewer_state.toggle_live = false;
            if (menu) menu->send_frame_live = false;
            break;
        default:
            break;
    }
}

// Call once per loop() BEFORE any text-console serial reader (e.g. update_serial /
// debug_console).  Intercepts '^' and '\x01'+cmd sequences before they can be
// absorbed by the debug-console line-buffer.  Leaves all other bytes untouched.
static void read_viewer_serial() {
    if (!foundling::serial_host_connected()) {
        _viewer_state.hello_sent = false;
        _viewer_state.last_hello_sent_at = 0;
        _viewer_state.hello_auto_send_count = 0;
        // Stop live mode so that a reconnecting serial monitor isn't flooded
        // with binary frame data.  Live mode restarts when '^' is received.
        if (menu) menu->send_frame_live = false;
        return;
    }
    uint32_t now_ms = millis();
    if (!_viewer_state.hello_sent ||
        (_viewer_state.hello_auto_send_count < REMOTE_VIEWER_HELLO_MAX_AUTO_SENDS &&
         now_ms - _viewer_state.last_hello_sent_at > REMOTE_VIEWER_HELLO_RESEND_MS)) {
        send_viewer_hello();
        _viewer_state.hello_sent = true;
        _viewer_state.last_hello_sent_at = now_ms;
        if (_viewer_state.hello_auto_send_count < 255)
            _viewer_state.hello_auto_send_count++;
    }
    while (Serial.available() > 0) {
        char c = (char)Serial.peek();
        if (c == '^') {
            Serial.read();           // consume '^'
            send_viewer_hello();
            _viewer_state.hello_sent = true;
            _viewer_state.last_hello_sent_at = now_ms;
            _viewer_state.hello_auto_send_count = REMOTE_VIEWER_HELLO_MAX_AUTO_SENDS;
            // viewer explicitly connected — start live mode immediately
            if (menu) menu->send_frame_live = true;
            _viewer_state.send_frame = true;
        } else if (c == VIEWER_PREFIX_BYTE) {
            if (Serial.available() < 2) break;  // wait for the command byte too
            Serial.read();           // consume prefix
            char cmd = (char)Serial.read();
            _handle_viewer_command(cmd);
            _viewer_state.hello_sent = true;
            _viewer_state.last_hello_sent_at = now_ms;
            _viewer_state.hello_auto_send_count = REMOTE_VIEWER_HELLO_MAX_AUTO_SENDS;
        } else {
            break;  // leave unrecognised bytes for the debug console
        }
    }
}

// Call once per loop() AFTER read_viewer_serial() and only when safe to call
// menu methods (e.g. when the menu lock is free).
static void dispatch_viewer_commands() {
    _ViewerInputEvent event;
    while (_viewer_state.inputs.pop(event)) {
        switch (event) {
            case VIEWER_IN_KNOB_LEFT:   menu->knob_left();              break;
            case VIEWER_IN_KNOB_RIGHT:  menu->knob_right();             break;
            case VIEWER_IN_SELECT_DOWN: menu->button_select();          break;
            case VIEWER_IN_SELECT_UP:   menu->button_select_released(); break;
            case VIEWER_IN_BACK:        menu->button_back();            break;
            case VIEWER_IN_BACK_LONG:   menu->button_back_hold();       break;
            case VIEWER_IN_RIGHT:       menu->button_right();           break;
        }
    }
    if (_viewer_state.toggle_live) {
        menu->send_frame_live = !menu->send_frame_live;
        _viewer_state.toggle_live = false;
        _viewer_state.send_frame = true;
    }
    if (_viewer_state.send_frame) {
        menu->send_frame = true;
        _viewer_state.send_frame = false;
    }
}

#endif // ENABLE_REMOTE_VIEWER
