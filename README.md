# mymenu

A menu and UI framework for Arduino-platform music devices with a colour screen, a rotary
encoder and a couple of buttons. You describe pages of controls in code; mymenu draws them,
handles the encoder and buttons, and can mirror the screen to a desktop viewer over USB serial.

![Penfield screen, captured with the remote viewer](remote_viewer/screenshot_1792711471.png)

Runs on Teensy 4.x and RP2040/RP2350. Used by [Penfield](https://github.com/doctea/usb_midi_clocker)
and [Microlidian](https://github.com/doctea/Microlidian). [midihelpers](https://github.com/doctea/midihelpers),
[parameters](https://github.com/doctea/parameters) and [seqlib](https://github.com/doctea/seqlib)
add their own pages and controls (BPM and clock, scales and chords, modulation, sequencer patterns).

> **Status:** in active use in the projects above. APIs still change between versions; pin a
> version (tag) in your `platformio.ini`. Questions and contributions are welcome via issues.

## What's in it

- **Pages and groups**, with a page strip, quick-jump between recent and pinned pages, and
  go-to jumps from one control to another page ([README-go-to-jumps.md](README-go-to-jumps.md))
- **Controls:** numbers (direct, lambda, or bound to an object's getter/setter), toggles and
  multi-toggles, selectors and object selectors, actions with optional confirmation, action lists,
  separators, sub-menu bars that pack several controls on one line, pop-outs, pinned panels, and
  graphical displays
- **Viewers:** message log, file viewer, page/list viewers
- **Remote viewer:** stream the screen to [`remote_viewer/viewer.py`](remote_viewer) over USB
  serial, with full encoder and button control from the keyboard, page sweeps and frame saving
  (`ENABLE_REMOTE_VIEWER`)
- **Context help footer**, **flash messages** and **direct-control feedback** (described below)
- **Partial redraws:** only items that changed are drawn again (`MENU_PERF_PARTIAL_UPDATES`; see
  [docs/render-options.md](docs/render-options.md))

## Displays

Pick one with a build flag (and include `tft.h`, or the display's header directly). Each wraps a display library in a `DisplayTranslator`; supporting
another display means writing one more wrapper class.

| Build flag | Class | Library | Platform |
|---|---|---|---|
| `TFT_ILI9341_T3N` | `DisplayTranslator_ILI9341_T3N` | [ILI9341_t3n](https://github.com/KurtE/ILI9341_t3n) | Teensy |
| `TFT_ST7789_T3` | `DisplayTranslator_STeensy` | ST7789_t3 | Teensy |
| `TFT_ST7789_T3` + `TFT_ST7789_T3_BIG` | `DisplayTranslator_STeensy_Big` | ST7789_t3, larger panels | Teensy |
| `TFT_BODMER` | `DisplayTranslator_Bodmer` | [TFT_eSPI](https://github.com/doctea/TFT_eSPI) (doctea's patched fork on RP2040) | RP2040/RP2350 |
| `TFT_ST7789` | `DisplayTranslator_ST7789` | Adafruit ST7789 / GFX | any |
| `TFT_SSOLED` | `DisplayTranslator_SS_OLED` | ss_oled | old and probably broken |

Your project also `#define`s `DisplayTranslator_Configured` as the class it uses, and sets the
panel's pins, size and rotation (`TFT_CS`, `TFT_DC`, `TFT_RST`, `TFT_WIDTH`, `TFT_HEIGHT`,
`SCREEN_ROTATION` and so on).

## Inputs

An encoder on `ENCODER_KNOB_L`/`ENCODER_KNOB_R` (with `ENCODER_STEP_DIVISOR`), Select on
`PIN_BUTTON_A`, Back on `PIN_BUTTON_B` (long press opens quick-jump), and an optional right-hand
button on `PIN_BUTTON_C`. Your project defines the `Encoder knob` and `Button pushButtonA`/`B`/`C`
objects that mymenu reads (`ENCODER_DURING_SETUP` makes `knob` a pointer, for RP2040 cores that
need it created in `setup()`). A 4x4 button matrix (`ENABLE_BUTTON_MATRIX`) and keypads are also
supported.

## Quick example

From [`examples/hello_menu`](examples/hello_menu):

```cpp
#include "display_ili9341_t3n.h"
#define DisplayTranslator_Configured DisplayTranslator_ILI9341_T3N
#include "menu.h"
#include "menu_io.h"
#include "menuitems_numbers.h"
#include "menuitems_lambda.h"
#include "menuitems_action.h"

Encoder knob(ENCODER_KNOB_L, ENCODER_KNOB_R);
Button pushButtonA, pushButtonB;
DisplayTranslator_Configured display;
Menu *menu;
uint8_t tempo = 120;
bool running = true;

void setup() {
    // ...attach the buttons...
    display.init();
    menu = new Menu(&display, true);
    menu->add(new DirectNumberControl<uint8_t>("Tempo", &tempo, tempo, 40, 240));
    menu->add(new LambdaToggleControl("Running",
        [](bool v) { running = v; }, []() -> bool { return running; }));
    menu->add_page("Tools");
    menu->add(new ActionConfirmItem("Reset", reset_everything));
    menu->select_page(0);
    menu->start();
}

void loop() {
    menu->update_inputs();
    menu->update_ticks(millis() / 20);
    menu->display();
}
```

![The example's first page](examples/hello_menu/screenshot.png)

The example has been built and run on the desktop against the desktop-sim shim from Penfield (the
screenshot is from that run), but not yet on hardware.

## Installing

```ini
lib_deps =
    https://github.com/doctea/foundling
    https://github.com/doctea/mymenu
    https://github.com/doctea/Functional-Vlpp      ; doctea's fork
    vortigont/LinkedList
    thomasfredericks/Bounce2
    paulstoffregen/Encoder
    ; plus the library for your display, e.g.
    https://github.com/KurtE/ILI9341_t3n
```

Your project must also provide `int freeRam()` (and on Teensy 4.1 `int freeExtRam(bool)`), which
the menu uses for its memory readout.

## Context help footer

`-DENABLE_MENU_CONTEXT_HELP=1` + `menu->set_context_help(true)` adds a footer showing what the encoder, Back and Select do for the focused control. See [README-ADDING-HELP.md](README-ADDING-HELP.md) for describing your own controls.

## Rendering/Viewer Build Options

- See [docs/render-options.md](docs/render-options.md) for the current display/render/viewer flags, trade-offs, and known pitfalls.

## Flash Messages

Enable temporary message boxes with the build flag `-DENABLE_MENU_FLASH=1`.
Flash rendering is disabled by default; when disabled, the same API still
updates the status bar and message history without allocating a flash queue.

```cpp
message_flash("In edit mode");
message_flash("In edit mode", "Session");
message_flash("Capture queued", "Session", GREEN, 1000, session_page_index);

MenuFlashMessage message("Session", "Capture saved", 1000, GREEN, session_page_index);
message_flash(message);
```

The convenience overload uses `text, source, colour, duration_ms, page_index`.
Only `text` is required: `source` defaults to `"Anon"`, `colour` to `C_WHITE`,
`duration_ms` to `DEFAULT_FLASH_MESSAGE_MS` (1000 ms), and `page_index` to `-1`.
The `MenuFlashMessage` struct keeps its metadata constructor order:
`source, text, duration_ms, colour, page_index`.

The optional page index is stored with the message in the history for future
navigation, but does not currently change pages. Indices
should refer to pages whose setup is complete. `CircularMessageLog::get()`
still returns text; `get_page_index()` retrieves the corresponding index.

The default maximum is two visible boxes and eight waiting messages, adjustable
with `MENU_FLASH_MAX_VISIBLE` and `MENU_FLASH_QUEUE_CAPACITY`. Waiting message
duration begins on first rendering. If the queue fills, the least-recently-used
visible message with priority equal to or below the incoming message can be
replaced to make room. Higher-priority messages are protected. Priorities are
numeric (`MENU_FLASH_PRIORITY_NORMAL` by default and
`MENU_FLASH_PRIORITY_HIGH` for the supplied higher level); waiting messages are
ordered by priority, FIFO within the same priority.

Set a nonzero `update_key` to replace an existing message with the same key.
Visible updates keep their slot and restart the duration; waiting updates are
coalesced so stale intermediate values are not shown later. Keyless messages
retain the ordinary queue behavior. Set `group_id` to associate messages for
explicit group operations: `message_flash_clear_group(group_id)` removes all
matching visible and waiting messages, while
`message_flash_shorten_group(group_id, remaining_ms)` caps their remaining
display time. Group membership does not otherwise affect expiry or replacement.

`MenuFlashMessage::has_value_indicator` enables a compact range indicator.
Unipolar values use `value_indicator` in the range 0 to 1. Set
`value_indicator_centered` for bipolar values in the range -1 to 1. Values are
clamped when rendered. Set `log_to_history = false` for high-rate updates that
should refresh the status and flash box without adding history entries.

```cpp
MenuFlashMessage feedback("Controller", "Knob 1 [74]", 1200, C_WHITE);
feedback.update_key = 0x1001;
feedback.group_id = 0x1000;
feedback.priority = MENU_FLASH_PRIORITY_HIGH;
feedback.log_to_history = false;
feedback.has_value_indicator = true;
feedback.value_indicator = 74.0f / 127.0f;
message_flash(feedback);
```

Set `max_text_size` (0-2) to cap the body's text size; the box uses the largest
size up to that which fits. Set `wide = true` to draw the box nearly the full
screen width, for a few more characters per line.

`set_title("Euclidian Rhythms", "1/3")` adds a title in double-size text under
the small heading, and a short note at the heading's right end. Both are
optional; without them the box looks as before.

On displays too small for a box, status and history remain available. Expiry
occurs on the next ready display frame; applications that push frames separately
may show a frame later than it was rendered.

The source and message are copied into fixed buffers, configured with
`MENU_FLASH_SOURCE_MAX` and `MENU_FLASH_TEXT_MAX` (including terminators;
defaults 24 and 70). Long text is truncated or wrapped to fit. The status bar
may show fewer characters than the history. A duration of zero updates status
and history without showing a box.

The history defaults to 50 entries; `MAX_MESSAGES_LOG` may be overridden in
build flags. Its text buffers use 4,800 bytes at the default size, plus one
`int` page index per entry. Use the same feature and capacity flags across all
translation units.

Call `message_flash()` from the same execution context as `Menu::display()`;
the API is not safe for interrupts or unsynchronized cross-core calls. In
screenless builds, follow the existing `ENABLE_SCREEN` caller guards.

## Direct Control Feedback

`menu_direct_control_feedback.h` turns external-controller activity on
foundling `DirectControl`s into flash messages. Input handlers record events;
the main loop shows them:

```cpp
DirectControlFeedback feedback("APC40");

// in the input handler (may run with interrupts disabled)
if (control->set(*host, value))
    feedback.report_change(*host, *control);   // later: "Kick: Steps 12" with a range bar
feedback.report_mapping("Device 2", slots, 8);  // later: "APC40 Device 2: Kick 1-4, Snare 5-8"

// in loop()
feedback.flush();
```

Change messages replace the previous message for the same control, so turning
a knob updates one box instead of queueing. They skip the history; mapping
messages are logged. Values are formatted by the control's `format_value()`.
Without `ENABLE_SCREEN`, `flush()` only discards pending reports.

Run the focused host checks with Node.js and `g++`:

```sh
node test/direct_control_feedback_host_test.js
```

## Object Selector Controls

`ObjectSelectorControl<TargetClass, DataType>` uses `NumberControl<int>` for
option indices. Its internal/current values and numeric editing methods use
indices, while option values, target getters/setters, and change callbacks use
`DataType`. Both direct edits and selection map the index to the option value
once; callbacks receive the target values before and after the setter.

An unmatched target value or missing option list has index `-1` and displays
`N/A`. Selecting it does not write a default value to the target. With options
available, the first knob movement selects the first option. Target getters
are not called from the constructor; selection is synchronized on add/open
and when replacing the option list.

Run the focused C++11/UBSan regression with Node.js and `g++` available:

```sh
node test/object_selector_host_test.js
```

## Tests

Host tests compile parts of the library with g++ and check them with Node.js:

```sh
node test/menu_scroll_host_test.js
node test/menu_context_help_host_test.js
node test/direct_control_feedback_host_test.js
node test/object_selector_host_test.js
```

## More

- [docs/render-options.md](docs/render-options.md): display, rendering and viewer build flags
- [README-ADDING-HELP.md](README-ADDING-HELP.md): context help for your own controls
- [README-go-to-jumps.md](README-go-to-jumps.md): jumping from a control to another page
- [remote_viewer/README.md](remote_viewer/README.md): the desktop viewer
- [docs/TODO.md](docs/TODO.md): older TODO list

## Licence

Copyright (c) Tristan Rowley.

Licensed under the [Mozilla Public License 2.0](LICENSE). In short: you can use this library in
any project, open or closed, commercial or not. If you distribute a modified version of this
library's own files (for example in firmware for a product you sell), you must make those modified
files available under the same licence. Your own code that uses the library stays yours.
