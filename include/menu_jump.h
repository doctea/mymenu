#pragma once

// Contextual "Go to" jumps.
//
// A control whose options are objects with their own menu page (an output, a parameter
// input, a pattern...) overrides MenuItem::get_jump_link() to name that page.  Pressing
// Select (button_right) then opens it: on a highlighted control the link is for the
// current value, on an opened control for the highlighted candidate.  Controls that
// already use Select override button_right()/button_right_unopened() and are unaffected.
//
// Objects keep a `page_t *menu_page` set right after their primary add_page(), and the
// link is resolved when Select is pressed, so it doesn't matter whether the control or
// the target page was created first.

struct page_t;

struct MenuJumpLink {
    page_t *page = nullptr;

    MenuJumpLink() = default;
    explicit MenuJumpLink(page_t *page) : page(page) {}
    bool valid() const { return page != nullptr; }
};

// Queue a jump to link.page; Menu performs it once the current input has been handled
// (the origin page stays in QuickJump recents).  Returns false if there is nowhere to go.
// Defined in menuClass.cpp.
bool menu_jump_to(const MenuJumpLink &link);
