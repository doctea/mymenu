# Contextual "Go to" jumps

Some controls choose between things that have their own menu page, such as an output, a parameter input, a pattern or a Session target. On those controls, the **Select** button (`button_right` in code) can open the page of the chosen thing.

| control state | Select goes to |
|---|---|
| highlighted (not opened) | the page of the **current** value |
| opened | the page of the **highlighted candidate**. It is *not* applied: the pending choice is dropped, the same as Back |
| value has no page (eg "None") | nothing happens, and the footer shows nothing for Select |
| target page is the page you're on | nothing happens, and the message line says "Already on that page" |

After a jump the message line shows "Go to <page title>", and the page you came from stays in QuickJump recents. Long-press Back takes you back from there.

The jumps use the existing Select button, so every input that already sends Select works the same way: the panel, the remote viewer (`n`), the USB keyboard and the ALI controller.

This is different from the other navigation features:
- **QuickJump pages and long-press Back** go to pages you choose from a list or your history.
- **"Go to"** depends on what's under the cursor. It works like the "Go to" rows in the MIDI routing panels.

## Overview

There are two parts:

1. **The target object remembers its page.** The object gets a `page_t *menu_page`, set when its page is built.
2. **The control reports a link.** It overrides `MenuItem::get_jump_link(bool opened)` and returns `MenuJumpLink(thing->menu_page)`.

Everything else is shared:

- `MenuJumpLink` and `menu_jump_to()` are in [include/menu_jump.h](include/menu_jump.h).
- The default `MenuItem::button_right()` / `button_right_unopened()` ([src/menuitems.cpp](src/menuitems.cpp)) call `menu_jump_to(get_jump_link(...))`. When there's no link they return `false`, which is the old behaviour.
- `Menu::request_jump()` only *records* the jump. `Menu::perform_pending_jump()` does it at the end of `Menu::button_right()`. The delay matters: switching pages closes the open items, and that must not happen while the control's own handler is still running.
- `MenuItem::describe_help_with_callback()` shows `HELP_VERB_GOTO` ("Go to") for Select whenever the link isn't empty. You don't need to write any help code.
- `SubMenuItem` / `SubMenuItemBar` already pass Select on to the highlighted or opened child. Controls inside bars, such as modulation slot rows and `EuclidianPatternControl`, work without extra code.

## Adding "Go to" to a control

### 1. Give the target object a page pointer

```cpp
#ifdef ENABLE_SCREEN
    // the page holding this object's controls, for "Go to" jumps (menu_jump.h)
    page_t *menu_page = nullptr;
#endif
```

`page_t` comes from `menu.h`. If you can't include that, forward-declare `struct page_t;`. Keep the field inside `#ifdef ENABLE_SCREEN`, because the same libraries are built without a screen too.

### 2. Set it when the page is built

`add_page()` makes the new page the selected one, so record it straight away:

```cpp
menu->add_page(label, colour, false, group_name);
this->menu_page = menu->get_selected_page();
```

If pages are built by several subclasses, set it in the loop that calls them by counting pages before and after. This way subclasses that add no page are handled too:

```cpp
const int pages_before = menu->get_number_pages();
thing->make_menu_items(menu, ...);
if (menu->get_number_pages() > pages_before)
    thing->menu_page = menu->get_page(pages_before);   // its first page
```

### 3. Override `get_jump_link()` on the control

```cpp
// Select: go to the page of the highlighted thing (opened) or the current one
virtual MenuJumpLink get_jump_link(bool opened) override {
    Thing *thing = opened ? thing_for_index(this->selected_value_index)
                          : current_thing();      // read the live value
    return MenuJumpLink(thing != nullptr ? thing->menu_page : nullptr);
}
```

- **Read the live value when not opened** (call the getter on the target) rather than a cached index. The value may have been changed somewhere else, for example by loading a project.
- **Always read `menu_page` here**, in `get_jump_link()`, not in the control's constructor. Controls are often built *before* the page they point at exists.
- **Don't override `button_right()` / `button_right_unopened()`** just to add the jump. The base class already does it.

### Controls that already use Select

If a control overrides `button_right*()` for something else, its own behaviour wins and no jump happens. Examples are `ParameterMapPercentageControl`, which cycles the amount, and `MidiMatrixSelectorControl`, which opens its context panel. If you want the jump as well in some state, call it from your handler:

```cpp
virtual bool button_right() override {
    if (doing_my_own_thing) { ...; return true; }
    return menu_jump_to(this->get_jump_link(true));
}
```

You then need to describe Select in the footer yourself. See [README-ADDING-HELP.md](README-ADDING-HELP.md).

### Multi-toggle options

`ObjectMultiToggleControl` options are not `MenuItem`s. The control already implements `get_jump_link()` for its focused option. It only does this while opened, and never for the "all" option. To give an option a page, subclass it and override `get_jump_page()`:

```cpp
class MyToggleItem : public MultiToggleItemClass<Thing> {
    public:
        using MultiToggleItemClass<Thing>::MultiToggleItemClass;
        virtual page_t *get_jump_page() override { return this->target->menu_page; }
};
```

## Where it's wired up today

| control | target | `menu_page` is set in |
|---|---|---|
| `OutputSelectorControl` (seqlib) | `BaseOutput` | `MIDIOutputProcessor::create_menu_items()`, page-count trick |
| "Enable outputs" toggles, `OutputMultiToggleItem` (seqlib `output_processor.cpp`) | `BaseOutput` | as above |
| "Pattern locks" toggles, `PatternMultiToggleItem` (seqlib `Patterns.h`) | `BasePattern` | `BaseSequencer::make_menu_items()` / `EuclidianSequencer::make_menu_items()`, page-count trick |
| `ParameterInputSelectorControl` and `ParameterSlotInputSelectorControl` (parameters) | `BaseParameterInput` | `ParameterManager::addAllParameterInputMenuItems()`, set to the input's *group* page |
| `SessionTargetControl` (usb_teensy_clocker `menu_session.cpp`) | `SessionController::Target` | a `menu_page(context)` callback passed to `add_target()` in `session_controller.cpp` |

The Session target uses a callback instead of a stored pointer for two reasons. It keeps `session_controller.h` free of display code, and it means setup order doesn't matter. Targets are registered before or after the menu is built, so the page is looked up only when Select is pressed. The Euclid behaviour target resolves its `routing_page_index`. In usb_teensy_clocker, `DeviceBehaviourManager::create_single_behaviour_menu_items()` sets this to the behaviour's *first* page, unless the behaviour has already set it itself in `make_menu_items()`. A behaviour's own page (the routing panel, returned items and parameters) is created before `make_menu_items()` whenever it's known to be needed, so it comes ahead of the behaviour's custom pages.

## Pitfalls

- **Objects without a page of their own.** For example, `MIDIDrumOutput` has no `make_menu_items()`. When an output processor is built with `combine_pages = true`, it gets no "Modx" page either, so its `menu_page` would stay `nullptr` and Select would do nothing. Either give such objects a sensible fallback page, or accept that there's no jump. For outputs this is done: `MIDIOutputProcessor::create_menu_items()` falls back to the enable-toggle page, set right after it is added:

  ```cpp
  menu->add_page(page_name, C_WHITE, false, group_name);
  for (auto* output : *this->nodes)
      if (output->menu_page == nullptr)
          output->menu_page = menu->get_selected_page();
  ```

- **Objects with several pages.** Outputs have a settings page and a "Modx" page. Parameter inputs have a group page and an Overview page. Patterns have a pattern page and a "mod" page. Use the main one, which is normally the first page added. If the user ever needs to choose between them, a small "Go to ▸" pop-up would be the next step. It doesn't exist yet.

- **Shared group pages.** A parameter input's page holds its whole group, so the jump lands on the group page, not on that input's row. Landing on a specific item would need an item field in `MenuJumpLink` and a select-after-open in `Menu::perform_pending_jump()`.

- **Pointers, not a lookup table.** Each object stores its own typed `menu_page`, rather than one table mapping `void*` to pages. With multiple or virtual inheritance, one object can have different addresses depending on which base class pointer you hold, such as `BasePattern*` vs `ISaveableSettingHost*`, so a `void*`-keyed table can miss. RTTI is off on some targets, so a control can't `dynamic_cast` its way to a page either. Keep the lookup typed.

- **Pointers, not indices.** `menu_page` is a `page_t*`. Testing whether a jump exists is then just a null check, which is cheap enough for the footer every frame. It is turned into an index with `get_index_for_page()` only when Select is pressed, and it doesn't depend on pages only ever being appended.

- **Parents that keep Select for themselves.** A bar with a single selectable child locks `HELP_SELECT`, because Select goes to the bar there, not to the child. The footer correctly shows no "Go to" in that case.

## Debugging a control that doesn't jump

Turn on context help (`ENABLE_MENU_CONTEXT_HELP=1`), highlight the control and look at the Select column of the footer:

| footer | likely cause |
|---|---|
| no "Go to" | the link is empty: `menu_page` was never set (see "Objects without a page" above), or the control doesn't override `get_jump_link()` |
| "Go to" shown, but Select does nothing | something gets Select first: the control's own `button_right*()`, or a parent that overrides it |
| "Already on that page" | the link points at the page you're on, which is expected for eg an enable-toggle page used as the fallback |

It can also help to `Serial_printf` the page pointer inside `get_jump_link()`.

## Tests

`test/menu_context_help_host_test.js` builds the real `Menu::button_right()`, the default `MenuItem` Select handlers, the jump code and `ObjectMultiToggleControl` from the headers. It checks:
- jumping from a highlighted control and from an opened one
- that a value with no page does nothing
- the "Already on that page" message
- that the opened item is closed after the jump
- multi-toggle options inside a bar
- the "Go to" footer verb

`usb_teensy_clocker/test/session_host_test.js` checks the Session lane-target links.

Both tests need Node and g++. On this machine, run them from WSL:

```sh
wsl -e sh -c 'node test/menu_context_help_host_test.js'
```
