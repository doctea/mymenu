#pragma once

#include "menu_messages.h"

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
		char lines[2][MENU_FLASH_TEXT_MAX]
	) {
		lines[0][0] = '\0';
		lines[1][0] = '\0';
		if (width < 1 || max_lines < 1)
			return text[0] != '\0';
		if (width >= MENU_FLASH_TEXT_MAX)
			width = MENU_FLASH_TEXT_MAX - 1;
		const char *remaining = text;
		for (int line = 0; line < max_lines && *remaining != '\0'; ++line) {
			while (*remaining == ' ')
				++remaining;
			int length = 0;
			int last_space = -1;
			while (length < width && remaining[length] != '\0') {
				if (remaining[length] == ' ')
					last_space = length;
				++length;
			}
			if (remaining[length] != '\0' && last_space > 0)
				length = last_space;
			for (int index = 0; index < length; ++index) {
				const unsigned char character = (unsigned char)remaining[index];
				lines[line][index] = character < 32 || character == 127 ? ' ' : remaining[index];
			}
			lines[line][length] = '\0';
			remaining += length;
			while (*remaining == ' ')
				++remaining;
			if (line == max_lines - 1 && *remaining != '\0') {
				if (length > 0)
					lines[line][length - 1] = '.';
				if (length > 1)
					lines[line][length - 2] = '.';
				if (length > 2)
					lines[line][length - 3] = '.';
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
		const int count = queue.size();
		if (count == 0)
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
		int box_height = (available - (count - 1) * 4) / count;
		if (box_height > 96)
			box_height = 96;
		const int total_height = box_height * count + (count - 1) * 4;
		const int start_y = top + (available - total_height) / 2;
		for (int index = 0; index < count; ++index) {
			const MenuFlashMessage &message = queue.get(index).message;
			const int box_y = start_y + index * (box_height + 4);
			display->setTextSize(0);
			const int heading_height = display->getRowHeight() + 4;
			const int brightness = ((message.colour >> 11) & 31) * 299
				+ ((message.colour >> 5) & 63) * 293
				+ (message.colour & 31) * 114;
			const uint16_t heading_text = brightness > 16000 ? BLACK : C_WHITE;
			display->fillRect(4, box_y, width, box_height, BLACK);
			display->drawRect(4, box_y, width, box_height, message.colour);
			display->fillRect(5, box_y + 1, width - 2, heading_height, message.colour);
			char heading[2][MENU_FLASH_TEXT_MAX];
			int heading_width = (width - 10) / display->currentCharacterWidth();
			menu_flash_split_text(message.source, heading_width, 1, heading);
			display->setTextColor(heading_text, message.colour);
			display->setCursor(9, box_y + 3);
			display->print(heading[0]);

			char lines[2][MENU_FLASH_TEXT_MAX];
			int line_height = 0;
			int line_count = 0;
			for (int size = 2; size >= 0; --size) {
				display->setTextSize(size);
				line_height = display->getRowHeight();
				line_count = (box_height - heading_height - 6) / line_height;
				if (line_count > 2)
					line_count = 2;
				const int char_width = display->currentCharacterWidth();
				if (char_width <= 0 || line_count <= 0)
					continue;
				if (!menu_flash_split_text(message.text, (width - 10) / char_width, line_count, lines) || size == 0)
					break;
			}
			display->setTextColor(C_WHITE, BLACK);
			const int used_lines = lines[1][0] != '\0' ? 2 : 1;
			const int body_top = box_y + heading_height + 2;
			const int body_height = box_height - heading_height - 4;
			int text_y = body_top + (body_height - used_lines * line_height) / 2;
			for (int line = 0; line < used_lines; ++line) {
				const int text_width = strlen(lines[line]) * display->currentCharacterWidth();
				display->setCursor(4 + (width - text_width) / 2, text_y);
				display->print(lines[line]);
				text_y += line_height;
			}
			queue.mark_shown(index, now);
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