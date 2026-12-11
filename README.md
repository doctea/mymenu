This work is licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

# mymenu

Still very much a WIP, as are (currently) both of the projects that rely on it.  Get in touch if you've some interest in using or contributing to this.
 
UI providing framework and menu item classes for displaying using the ST7789_t3 library, ILI9341_T3n library, and the Bodmer gfx library (atrophied/probably non-working ss_oled library code too).  With rotary encoder and a couple of buttons for input.  Should be relatively simple to support other libraries/displays by writing a thin wrapper around it (ie write a new DisplayTranslator_XYZLibrary and plumb it into the library appropriately).

Used by the [usb_midi_clocker](https://github.com/doctea/usb_midi_clocker) and [Microlidian](https://github.com/doctea/Microlidian) projects.

See those projects for example of use & extending with new controls.

Uses [midihelpers](https://github.com/doctea/midihelpers) library, which also provides controls for manipulating BPM and clock source settings.

(sidenhancy_version branch is older version that (should) work with [sidenhancy](https://github.com/doctea/sidenhancy) - but that whole project is unfinished and probably coderotting by now)

Also extended by the [parameters](https://github.com/doctea/parameters) library to implement configurable ADC inputs with mapping to configurable parameters.

# Requirements

- (on rp2040 only) [patched bodme/TFT_eSPI library](https://github.com/doctea/TFT_eSPI) needed to fix bug with wrapping not working (leading to missing headers from menus?)
- [Functional-Vlpp](https://registry.platformio.org/libraries/khoih-prog/Functional-Vlpp/installation) library for lambda support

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

## todo

- Refactor to improve inheritance and reusability of the menu item code?
- Refactor to handle different underlying datatypes better?
- Make work with sidenhancy again
- ~~Make work with the ILI9341 library~~
- ILI9341 library doesn't correctly draw separators; as if the font height doesnt get reported properly, or \n isn't obeyed, or similar?
