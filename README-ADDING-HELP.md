# Adding context help to controls

The context-help footer is the two-line strip at the bottom of the screen. It shows
which control has focus and what each physical input does right now: turn and push
the encoder, Back (short press and hold), and Select.

This guide covers how to make your controls describe themselves.

Build with `-DENABLE_MENU_CONTEXT_HELP=1` and call `menu->set_context_help(true)` after creating
the `Menu`. With the flag off, none of this is compiled. The API lives in
[include/menu_context_help.h](include/menu_context_help.h).

```
CraftSynth 2.0  Page 121/141          <- row 1: focused name + optional grey context
◎Pages ●Open    ◁Back ◁̲Jump   ▷Open   <- row 2: encoder | Back | Select, in panel order
```

## How the footer is built

Every frame, for the focused item only:

1. **Menu defaults**: where you are, eg Turn "Pages" at the top level, Back "Pages" on a page.
2. **The item's `describe_help()`**: what this control's inputs do.
3. **The item's optional `set_help()` callback**: app-specific wording or live context.

Each step changes only the keys it sets, so you override one action without rewriting
the rest. Because it runs every frame, live state such as "Sensing", "Project 12" or
"Painting" shows up without any invalidation calls.

`ctx.item_state` tells you which state you're describing:

| state | meaning | what you describe |
|---|---|---|
| `HELP_ITEM_SELECTED` | highlighted, not opened | Push and Select. Menu owns Turn (moves highlight) and Back; those are locked |
| `HELP_ITEM_OPENED` | opened, gets all input | everything |

Other fields of `MenuHelpContext`: `phase`, `depth` (0 = directly on the page, 1+ = inside
submenus), `quickjump_available`, `quickjump_returns`.

## The builder

| call | effect |
|---|---|
| `help.set(key, "Verb")` | show this input with a verb |
| `help.hide(key)` | this input does nothing here |
| *(don't touch the key)* | keep the earlier default |
| `help.set_name("...")` | row 1 main text (defaults to the item label) |
| `help.set_context("fmt %i", ...)` | row 1 grey text, printf-style |

Keys: `HELP_TURN`, `HELP_PUSH`, `HELP_BACK`, `HELP_BACK_HOLD`, `HELP_SELECT`.

Text is copied immediately, so temporary buffers and `static` format buffers are fine.

## Recipe 1: adjust an existing control (callback)

Use this when a standard control needs app-specific wording or live context.

```cpp
#if ENABLE_MENU_CONTEXT_HELP
    save_item->set_help([](MenuItem *, const MenuHelpContext &ctx, MenuHelpBuilder &help) {
        help.set_context("Project %i", project->getSelectedProjectNumber());
        if (ctx.item_state == HELP_ITEM_OPENED)
            help.set(HELP_PUSH, "Save!");
    });
#endif
```

- The callback is a plain function pointer (4 bytes per item), so the lambda must have
  **no captures**. Reach shared state through globals, or use `item` (the first argument)
  and cast it.
- Keep the `#if` guard in code shared with projects that build without the flag.

## Recipe 2: a custom control class

Override `describe_help()`. Start from the base class when it already does most of the work.

```cpp
#if ENABLE_MENU_CONTEXT_HELP
    virtual void describe_help(const MenuHelpContext &ctx, MenuHelpBuilder &help) override {
        help.set_name(this->get_label());           // or: BaseClass::describe_help(ctx, help);
        if (ctx.item_state == HELP_ITEM_SELECTED) {
            help.set(HELP_PUSH, HELP_VERB_EDIT);
            return;
        }
        if (ctx.item_state != HELP_ITEM_OPENED) return;
        help.set(HELP_TURN, HELP_VERB_CHOOSE);
        help.set(HELP_PUSH, this->flags.go_back_on_select ? HELP_VERB_SET : HELP_VERB_APPLY);
        help.set(HELP_BACK, HELP_VERB_CANCEL);
    }
#endif
```

The base `MenuItem` default is name = label. When opened, it adds Turn "Adjust" and Push
"Done", or hides Push if `go_back_on_select` is false. Standard controls already override
it: numbers, selectors, toggles, actions, confirm items, multi-toggles, ActionList and
TapTempo.

## Special cases

| situation | do this |
|---|---|
| Acts on push without opening (`action_opened()` returns false) | `menu_help_describe_inline(ctx, help, get_label(), HELP_VERB_RUN)` |
| "Sure?" confirmation, then acts on the next push | `menu_help_describe_confirm(ctx, help, get_label())` |
| Refuses to open (read-only, nothing to edit) | SELECTED: `help.hide(HELP_PUSH)` |
| Handles Back itself (`button_back()` returns true) | OPENED: `help.set(HELP_BACK, ...)` with what it really does |
| Uses Select while opened (`button_right()`) | OPENED: `help.set(HELP_SELECT, "Tap")` |
| Uses Select while only highlighted (`button_right_unopened()`) | SELECTED: `help.set(HELP_SELECT, ...)` |
| Its values are things with their own page (outputs, inputs, patterns...) | Override `get_jump_link(opened)` (see `menu_jump.h`); Select then jumps there and shows "Go to" automatically. Don't override `button_right*()` too. See [README-go-to-jumps.md](README-go-to-jumps.md) |
| Pending value vs live value | pending: Turn "Adjust", Push "Apply"/"Set", Back "Cancel"; live: Turn "Change", Push "Done" |
| Internal sub-focus (options, slots, steps that aren't `MenuItem` children) | `set_name()` to the focused sub-item, `set_context()` to its mode, like the multi-toggle's "Kick", "Painting" |
| Modes that change what the knob does (held push, learn, grab) | Read the mode flag and change the verbs, eg Turn "Paint" while held |
| Containers (`SubMenuItem`, bars) | Nothing: they pass to whichever child gets the input; the child's help shows |
| A bar/submenu with only one selectable child | Nothing: while highlighted, it already shows that child's help, because Push goes straight to the child. If the child isn't openable (eg an `ActionItem`), Push stays "Open": the push only highlights it |
| ActionList sources | Return `"[sel]=toggle [>]=go to [back]=up"` from `hint()`. `[sel]` is Push, `[>]` is Select, `[back]` is Back. The cursor row becomes the name |

## Wording and space

Use the shared verbs where they fit, so the same word always means the same thing:
`HELP_VERB_PAGES`, `OPEN`, `SELECT`, `CLOSE`, `EDIT`, `DONE`, `APPLY`, `SET`, `CANCEL`, `ADJUST`,
`CHANGE`, `CHOOSE`, `TOGGLE`, `RUN`, `RUN_ASK`, `YES`, `PAINT`, `JUMP`, `RETURN`.

Each input group shares its own width, and verbs are laid out at their real length. Only
if a group's verbs don't fit together is the longest one trimmed. At 240px wide, roughly:

| group | room |
|---|---|
| encoder (Turn + Push) | ~12 characters between the two |
| Back (short + hold) | ~12 characters between the two; more when Select shows nothing |
| Select | ~9 characters |

So a lone 8-letter Back verb fits fine next to a short hold verb like "Jump".

- Name: about 28 characters; it takes priority over context.
- Context: about 20 characters.
- Prefer verbs over icons-only or abbreviations nobody will guess.

## Rules

- **Describe, don't probe.** Work it out from flags and state. Never call input handlers,
  setters, file I/O or anything slow; this runs every frame on the display path.
- **Don't allocate.** Fixed buffers only.
- **Size buffers for what you call.** If you pass a buffer to code written for display lines
  (eg `ActionListSource::row_text()`), make it at least `MENU_C_MAX + 1`.
  `format_menu_line()` once overran a short buffer here and crashed the menu.
- **The footer describes the physical panel.** The remote viewer and USB keyboards act like
  the panel too, holds and long-presses included, so the same words apply.

## Checking your work

- `node test/menu_context_help_host_test.js` drives the real menu input code and checks
  the footer against what the inputs actually do. Add your control to it if it has unusual
  behaviour.
- On the device or in the remote viewer, try each state: highlighted, opened, mid-gesture.
  Make sure each verb matches what the button really does.
