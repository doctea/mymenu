#pragma once

#include "menu_flash.h"

#if ENABLE_MENU_FLASH
	#include "display_abstract.h"

	inline int menu_flash_visible_limit(DisplayTranslator *display, int top) {
		if (display->width() < 24)
			return 0;
		if (top < 0)
			top = 0;
		const int row_height = display->getSingleRowHeight() * (display->default_textsize + 1);
		const int minimum_height = row_height * 2 + 12;
		const int available = display->height() - top - 4;
		if (available < minimum_height)
			return 0;
		int count = (available + 4) / (minimum_height + 4);
		if (count > MENU_FLASH_MAX_VISIBLE)
			count = MENU_FLASH_MAX_VISIBLE;
		return count;
	}

	inline bool menu_flash_split_text(
		const char *text,
		int width,
		int max_lines,
		char lines[4][MENU_FLASH_TEXT_MAX]
	) {
		for (int line = 0; line < 4; ++line)
			lines[line][0] = '\0';
		if (width < 1 || max_lines < 1)
			return text[0] != '\0';
		if (width >= MENU_FLASH_TEXT_MAX)
			width = MENU_FLASH_TEXT_MAX - 1;
		if (max_lines > 4)
			max_lines = 4;

		const char *remaining = text;
		while (*remaining == ' ')
			++remaining;
		for (int line = 0; line < max_lines && *remaining != '\0'; ++line) {
			while (*remaining == ' ')
				++remaining;
			int length = 0;
			while (length < width && remaining[length] != '\0' && remaining[length] != '\n')
				++length;

			// '\n' forces a line break, e.g. for a grid of labels
			const bool forced_break = remaining[length] == '\n';
			int copy_length = length;
			if (!forced_break && remaining[length] != '\0') {
				int last_space = -1;
				for (int index = 0; index < length; ++index) {
					if (remaining[index] == ' ')
						last_space = index;
				}
				if (last_space > 0)
					copy_length = last_space;
			}

			for (int index = 0; index < copy_length; ++index) {
				const unsigned char character = (unsigned char)remaining[index];
				lines[line][index] = character < 32 || character == 127 ? ' ' : remaining[index];
			}
			lines[line][copy_length] = '\0';
			remaining += copy_length;
			if (forced_break)
				++remaining;
			while (*remaining == ' ')
				++remaining;

			if (line == max_lines - 1 && *remaining != '\0') {
				const int len = (int)strlen(lines[line]);
				if (len > 0)
					lines[line][len - 1] = '.';
				if (len > 1)
					lines[line][len - 2] = '.';
				if (len > 2)
					lines[line][len - 3] = '.';
				return true;
			}
		}
		return *remaining != '\0';
	}

	constexpr int menu_flash_box_gap = 4;
	constexpr int menu_flash_box_margin = 4;			// from the screen's left and right edges
	constexpr int menu_flash_wide_box_margin = 1;		// for MenuFlashMessage::wide
	// text starts this far inside the box, each side
	constexpr int menu_flash_text_padding = 5;
	constexpr int menu_flash_box_max_height = 96;
	constexpr int menu_flash_indicator_bar_height = 6;
	constexpr int menu_flash_title_text_size = 2;		// MenuFlashMessage::title: double size
	// the bar, the centre mark poking out above it, and a margin to the box's bottom edge
	constexpr int menu_flash_indicator_height = menu_flash_indicator_bar_height + 5;

	// How one box will be drawn: only as tall as its message needs.
	struct MenuFlashBoxLayout {
		int height = 0;
		int heading_height = 0;		// the coloured band: the heading, and the title if there is one
		int title_height = 0;
		int text_size = 0;
		int line_height = 0;
		int used_lines = 1;
		int indicator_height = 0;
		char lines[4][MENU_FLASH_TEXT_MAX] = {};
	};

	// Fits the message text at the largest size (up to message.max_text_size) that needs no more
	// than 4 lines within max_height (the space this box may have; it is also capped at
	// menu_flash_box_max_height, plus the title if there is one); at the smallest size, overlong text
	// is truncated with "...".
	inline void menu_flash_layout(
		DisplayTranslator *display,
		const MenuFlashMessage &message,
		int width,
		int max_height,
		MenuFlashBoxLayout &layout
	) {
		display->setTextSize(0);
		layout.heading_height = display->getRowHeight() + 4;
		layout.title_height = 0;
		if (message.title[0] != '\0') {
			// the glyphs' own height (the classic 6x8 font, scaled), plus a pixel; getRowHeight()
			// leaves a spare row's worth of space at larger sizes
			display->setTextSize(menu_flash_title_text_size);
			layout.title_height = display->currentCharacterWidth() * 8 / 6 + 1;
			layout.heading_height += layout.title_height;
			display->setTextSize(0);
		}
		// the title adds to the box rather than taking from the message's space
		const int height_cap = menu_flash_box_max_height + layout.title_height;
		if (max_height > height_cap)
			max_height = height_cap;
		layout.indicator_height = 0;
		if (message.has_value_indicator)
			layout.indicator_height = menu_flash_indicator_height;
		layout.text_size = 0;
		layout.line_height = display->getRowHeight();
		layout.used_lines = 1;
		for (int line = 0; line < 4; ++line)
			layout.lines[line][0] = '\0';

		int largest_size = message.max_text_size;
		if (largest_size > 2)
			largest_size = 2;
		const int text_space = max_height - layout.heading_height - 6 - layout.indicator_height;
		const int text_width = width - 2 * menu_flash_text_padding;
		for (int size = largest_size; size >= 0; --size) {
			display->setTextSize(size);
			const int line_height = display->getRowHeight();
			const int char_width = display->currentCharacterWidth();
			if (line_height <= 0 || char_width <= 0)
				continue;
			int max_lines = text_space / line_height;
			if (max_lines > 4)
				max_lines = 4;
			if (max_lines < 1)
				continue;
			const bool overflow = menu_flash_split_text(message.text, text_width / char_width, max_lines, layout.lines);
			int used_lines = 0;
			for (int line = 0; line < max_lines; ++line) {
				if (layout.lines[line][0] != '\0')
					used_lines++;
			}
			if (used_lines < 1)
				used_lines = 1;
			layout.text_size = size;
			layout.line_height = line_height;
			layout.used_lines = used_lines;
			if (!overflow)
				break;
		}

		layout.height = layout.heading_height + 6 + layout.used_lines * layout.line_height + layout.indicator_height;
		if (layout.height > max_height)
			layout.height = max_height;
	}

	// A white track with the value filled in: from the left (0..1), or from a centre mark (-1..1).
	inline void menu_flash_draw_indicator(
		DisplayTranslator *display,
		const MenuFlashMessage &message,
		int bar_left,
		int bar_width,
		int bar_top
	) {
		const int bar_height = menu_flash_indicator_bar_height;
		display->drawFastHLine(bar_left, bar_top + bar_height / 2, bar_width, C_WHITE);
		if (message.value_indicator_centered) {
			float value = message.value_indicator;
			if (value < -1.0f)
				value = -1.0f;
			else if (value > 1.0f)
				value = 1.0f;
			float magnitude = value;
			if (value < 0.0f)
				magnitude = -value;
			const int center = bar_left + bar_width / 2;
			display->drawFastVLine(center, bar_top - 2, bar_height + 4, message.colour);
			const int half_width = (bar_width / 2) * (int)(magnitude * 1000.0f) / 1000;
			if (half_width <= 0)
				return;
			if (value < 0.0f)
				display->fillRect(center - half_width, bar_top, half_width, bar_height, message.colour);
			else
				display->fillRect(center, bar_top, half_width, bar_height, message.colour);
			return;
		}
		float value = message.value_indicator;
		if (value < 0.0f)
			value = 0.0f;
		else if (value > 1.0f)
			value = 1.0f;
		const int fill_width = bar_width * (int)(value * 1000.0f) / 1000;
		if (fill_width > 0)
			display->fillRect(bar_left, bar_top, fill_width, bar_height, message.colour);
	}

	// Where a message's box goes across the screen.
	inline int menu_flash_box_left(const MenuFlashMessage &message) {
		if (message.wide)
			return menu_flash_wide_box_margin;
		return menu_flash_box_margin;
	}

	inline int menu_flash_box_width(DisplayTranslator *display, const MenuFlashMessage &message) {
		return display->width() - 2 * menu_flash_box_left(message);
	}

	// Draws the visible boxes stacked up from the bottom of the screen (keeping the top of the page,
	// e.g. a pattern display, visible), each only as tall as its message needs.
	// Returns the top of the painted area, or -1 if nothing was drawn.
	inline int menu_flash_draw(
		DisplayTranslator *display,
		MenuFlashQueue &queue,
		int top,
		uint32_t now
	) {
		const int slot_count = queue.slot_limit();
		if (slot_count == 0)
			return -1;
		if (top < 0)
			top = 0;
		const int old_x = display->getCursorX();
		const int old_y = display->getCursorY();
		const int old_size = display->getTextSize() - (int)display->default_textsize;
		const bool old_wrap = display->isTextWrap();
		display->setTextWrap(false);

		const int bottom = display->height() - 2;
		// each box's share of the space; menu_flash_layout() also caps it
		const int max_height = (bottom - top - (slot_count - 1) * menu_flash_box_gap) / slot_count;

		// lay out bottom-up: the last slot sits at the bottom of the screen
		static MenuFlashBoxLayout layouts[MENU_FLASH_MAX_VISIBLE];
		int box_y[MENU_FLASH_MAX_VISIBLE];
		int painted_top = -1;
		int y = bottom;
		for (int slot = slot_count - 1; slot >= 0; --slot) {
			box_y[slot] = -1;
			const MenuFlashEntry *entry = queue.get_slot(slot);
			if (entry == nullptr)
				continue;
			menu_flash_layout(
				display,
				entry->message,
				menu_flash_box_width(display, entry->message),
				max_height,
				layouts[slot]
			);
			y -= layouts[slot].height;
			box_y[slot] = y;
			painted_top = y;
			y -= menu_flash_box_gap;
		}

		for (int slot = 0; slot < slot_count; ++slot) {
			const MenuFlashEntry *entry = queue.get_slot(slot);
			if (entry == nullptr || box_y[slot] < 0)
				continue;
			const MenuFlashMessage &message = entry->message;
			const MenuFlashBoxLayout &layout = layouts[slot];
			const int box_top = box_y[slot];
			const int box_left = menu_flash_box_left(message);
			const int width = menu_flash_box_width(display, message);
			const int text_left = box_left + menu_flash_text_padding;
			const int text_width = width - 2 * menu_flash_text_padding;

			const int brightness = 
				((message.colour >> 11) & 31) * 299
				+ ((message.colour >> 5) & 63) * 293
				+ (message.colour & 31) * 114;
			uint16_t heading_text = C_WHITE;
			if (brightness > 16000)
				heading_text = BLACK;

			display->fillRect(box_left, box_top, width, layout.height, BLACK);
			display->drawRect(box_left, box_top, width, layout.height, message.colour);
			display->fillRect(box_left + 1, box_top + 1, width - 2, layout.heading_height, message.colour);

			display->setTextSize(0);
			char heading[4][MENU_FLASH_TEXT_MAX];
			int heading_width = text_width / display->currentCharacterWidth();
			const int corner_length = strlen(message.corner);
			if (corner_length > 0)
				heading_width -= corner_length + 1;
			menu_flash_split_text(message.source, heading_width, 1, heading);
			display->setTextColor(heading_text, message.colour);
			display->setCursor(text_left, box_top + 3);
			display->print(heading[0]);
			if (corner_length > 0) {
				// right-aligned on the heading row
				display->setCursor(
					text_left + text_width - corner_length * display->currentCharacterWidth(),
					box_top + 3
				);
				display->print(message.corner);
			}
			if (layout.title_height > 0) {
				const int title_top = box_top + 3 + display->getRowHeight() + 1;
				display->setTextSize(menu_flash_title_text_size);
				menu_flash_split_text(
					message.title,
					text_width / display->currentCharacterWidth(),
					1,
					heading
				);
				display->setCursor(text_left, title_top);
				display->print(heading[0]);
			}

			display->setTextSize(layout.text_size);
			display->setTextColor(C_WHITE, BLACK);
			const int body_top = box_top + layout.heading_height + 2;
			const int body_height = layout.height - layout.heading_height - 4 - layout.indicator_height;
			int text_y = body_top + (body_height - layout.used_lines * layout.line_height) / 2;
			for (int line = 0; line < layout.used_lines; ++line) {
				const int line_width = strlen(layout.lines[line]) * display->currentCharacterWidth();
				display->setCursor(box_left + (width - line_width) / 2, text_y);
				display->print(layout.lines[line]);
				text_y += layout.line_height;
			}

			if (layout.indicator_height > 0) {
				// the bar's bottom row sits 4 pixels above the box's bottom edge
				const int bar_top = box_top + layout.height - 4 - menu_flash_indicator_bar_height;
				menu_flash_draw_indicator(display, message, text_left, text_width, bar_top);
			}

			queue.mark_shown_slot(slot, now);
		}

		display->setTextSize(old_size < 0 ? 0 : old_size);
		display->setTextColor(C_WHITE, BLACK);
		display->setTextWrap(old_wrap);
		display->setCursor(old_x, old_y);
		#if MENU_PERF_PARTIAL_UPDATES
			if (painted_top >= 0)
				display->set_dirty_region(painted_top, bottom);
		#endif
		return painted_top;
	}
#endif
