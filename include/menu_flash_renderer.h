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
			while (length < width && remaining[length] != '\0')
				++length;

			int copy_length = length;
			if (remaining[length] != '\0') {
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

	inline void menu_flash_draw(
		DisplayTranslator *display,
		MenuFlashQueue &queue,
		int top,
		uint32_t now
	) {
		const int slot_count = queue.slot_limit();
		if (slot_count == 0)
			return;
		if (top < 0)
			top = 0;
		const int old_x = display->getCursorX();
		const int old_y = display->getCursorY();
		const int old_size = display->getTextSize() - (int)display->default_textsize;
		const bool old_wrap = display->isTextWrap();
		display->setTextWrap(false);
		const int width = display->width() - 8;
		const int available = display->height() - top - 4;
		int box_height = (available - (slot_count - 1) * 4) / slot_count;
		if (box_height > 96)
			box_height = 96;
		const int total_height = box_height * slot_count + (slot_count - 1) * 4;
		const int start_y = top;
		for (int slot = 0; slot < slot_count; ++slot) {
			const MenuFlashEntry *entry = queue.get_slot(slot);
			if (entry == nullptr)
				continue;
			const MenuFlashMessage &message = entry->message;
			const int box_y = start_y + slot * (box_height + 4);
			display->setTextSize(0);
			const int heading_height = display->getRowHeight() + 4;
			const int brightness = ((message.colour >> 11) & 31) * 299
				+ ((message.colour >> 5) & 63) * 293
				+ (message.colour & 31) * 114;
			const uint16_t heading_text = brightness > 16000 ? BLACK : C_WHITE;
			const int indicator_height = message.has_value_indicator
				&& box_height >= heading_height + 6 + 8 + display->getRowHeight() ? 8 : 0;
			display->fillRect(4, box_y, width, box_height, BLACK);
			display->drawRect(4, box_y, width, box_height, message.colour);
			display->fillRect(5, box_y + 1, width - 2, heading_height, message.colour);
			char heading[4][MENU_FLASH_TEXT_MAX];
			int heading_width = (width - 10) / display->currentCharacterWidth();
			menu_flash_split_text(message.source, heading_width, 1, heading);
			display->setTextColor(heading_text, message.colour);
			display->setCursor(9, box_y + 3);
			display->print(heading[0]);

			char lines[4][MENU_FLASH_TEXT_MAX];
			int line_height = 0;
			int line_count = 0;
			int used_lines = 1;
			bool fits = false;
			for (int size = 2; size >= 0; --size) {
				display->setTextSize(size);
				line_height = display->getRowHeight();
				line_count = (box_height - heading_height - 6 - indicator_height) / line_height;
				if (line_count > 4)
					line_count = 4;
				if (line_count < 1)
					continue;
				const int char_width = display->currentCharacterWidth();
				if (char_width <= 0)
					continue;
				const bool overflow = menu_flash_split_text(message.text, (width - 10) / char_width, line_count, lines);
				used_lines = 0;
				for (int line = 0; line < line_count; ++line) {
					if (lines[line][0] != '\0')
						used_lines++;
				}
				if (used_lines < 1)
					used_lines = 1;
				if (!overflow) {
					fits = true;
					break;
				}
				if (size == 0)
					break;
			}
			if (!fits && used_lines < 1)
				used_lines = 1;
			display->setTextColor(C_WHITE, BLACK);
			const int body_top = box_y + heading_height + 2;
			const int body_height = box_height - heading_height - 4 - indicator_height;
			int text_y = body_top + (body_height - used_lines * line_height) / 2;
			for (int line = 0; line < used_lines; ++line) {
				const int text_width = strlen(lines[line]) * display->currentCharacterWidth();
				display->setCursor(4 + (width - text_width) / 2, text_y);
				display->print(lines[line]);
				text_y += line_height;
			}
			if (indicator_height > 0) {
				const int bar_left = 9;
				const int bar_width = width - 10;
				const int bar_y = box_y + box_height - 6;
				display->drawFastHLine(bar_left, bar_y, bar_width, C_WHITE);
				if (message.value_indicator_centered) {
					float value = message.value_indicator;
					if (value < -1.0f)
						value = -1.0f;
					else if (value > 1.0f)
						value = 1.0f;
					const int center = bar_left + bar_width / 2;
					display->drawFastVLine(center, bar_y - 2, 5, message.colour);
					const int half_width = (bar_width / 2) * (int)(value < 0.0f ? -value * 1000.0f : value * 1000.0f) / 1000;
					if (half_width > 0) {
						if (value < 0.0f)
							display->fillRect(center - half_width, bar_y - 1, half_width, 3, message.colour);
						else
							display->fillRect(center, bar_y - 1, half_width, 3, message.colour);
					}
				} else {
					float value = message.value_indicator;
					if (value < 0.0f)
						value = 0.0f;
					else if (value > 1.0f)
						value = 1.0f;
					const int fill_width = bar_width * (int)(value * 1000.0f) / 1000;
					if (fill_width > 0)
						display->fillRect(bar_left, bar_y - 1, fill_width, 3, message.colour);
				}
			}
			queue.mark_shown_slot(slot, now);
		}
		display->setTextSize(old_size < 0 ? 0 : old_size);
		display->setTextColor(C_WHITE, BLACK);
		display->setTextWrap(old_wrap);
		display->setCursor(old_x, old_y);
		#if MENU_PERF_PARTIAL_UPDATES
			display->set_dirty_region(start_y, start_y + total_height);
		#endif
	}
#endif