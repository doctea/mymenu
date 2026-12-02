#ifdef ENABLE_SCREEN

#include "menu.h"

#if ENABLE_MENU_CONTEXT_HELP
	static void menu_help_draw_glyph(DisplayTranslator *tft, MenuHelpKey key, int x, int y, int row_h, uint16_t colour) {
		const int cy = y + (row_h / 2) - 1;
		switch (key) {
			case HELP_TURN:
				tft->drawRoundRect(x, cy - 3, 7, 7, 3, colour);
				tft->drawFastVLine(x + 3, cy - 3, 3, colour);
				break;
			case HELP_PUSH:
				tft->fillCircle(x + 3, cy, 3, colour);
				break;
			case HELP_BACK:
				for (int i = 0; i < 4; i++)
					tft->drawFastVLine(x + 1 + i, cy - i, 2 * i + 1, colour);
				break;
			case HELP_BACK_HOLD:
				for (int i = 0; i < 3; i++)
					tft->drawFastVLine(x + 2 + i, cy - 1 - i, 2 * i + 1, colour);
				tft->drawFastHLine(x, cy + 3, 7, colour);
				break;
			case HELP_SELECT:
				for (int i = 0; i < 4; i++)
					tft->drawFastVLine(x + 5 - i, cy - i, 2 * i + 1, colour);
				break;
			default:
				break;
		}
	}

	static void menu_help_print_clipped(DisplayTranslator *tft, const char *text, int max_chars) {
		if (text == nullptr || max_chars <= 0) return;
		char buffer[MENU_HELP_NAME_MAX + MENU_HELP_CONTEXT_MAX + 4];
		const int limit = max_chars < (int)sizeof(buffer) - 1 ? max_chars : (int)sizeof(buffer) - 1;
		snprintf(buffer, (size_t)limit + 1, "%s", text);
		tft->print(buffer);
	}

	void Menu::draw_help_footer() {
		const int top = tft->height();
		const int bottom = tft->full_height();
		const int width = tft->width();
		if (bottom <= top || width <= 0) return;

		const int saved_x = tft->getCursorX(), saved_y = tft->getCursorY();
		const bool saved_wrap = tft->isTextWrap();
		const int saved_size = tft->getTextSize() - (int)tft->get_default_textsize();

		tft->setTextWrap(false);
		tft->setTextSize(0);
		const int row_h = tft->getSingleRowHeight();
		const int char_w = tft->currentCharacterWidth() > 0 ? tft->currentCharacterWidth() : 6;
		const uint16_t dim = tft->halfbright_565(C_WHITE);

		tft->fillRect(0, top, width, bottom - top, BLACK);
		tft->drawFastHLine(0, top + 1, width, dim);

		const int row1_y = top + 3;
		const int columns = width / char_w;
		const MenuHelpSnapshot &snap = this->help_snapshot;
		const int name_len = (int)strlen(snap.name);
		const int name_chars = name_len < columns ? name_len : columns;
		tft->setTextColor(C_WHITE, BLACK);
		tft->setCursor(0, row1_y);
		menu_help_print_clipped(tft, snap.name, name_chars);
		const int context_room = columns - name_chars - 1;
		if (snap.context[0] != '\0' && context_room >= 3) {
			tft->setTextColor(dim, BLACK);
			tft->setCursor((name_chars + 1) * char_w, row1_y);
			menu_help_print_clipped(tft, snap.context, context_room);
		}

		const int row2_y = row1_y + row_h + 1;
		const int glyph_w = 8;
		const int action_gap = 2;
		static const MenuHelpKey groups[3][2] = {
			{ HELP_TURN, HELP_PUSH },
			{ HELP_BACK, HELP_BACK_HOLD },
			{ HELP_SELECT, HELP_KEY_COUNT },
		};
		bool group_shown[3] = { false, false, false };
		for (int g = 0; g < 3; g++)
			for (int k = 0; k < 2; k++)
				if (groups[g][k] != HELP_KEY_COUNT && snap.actions[groups[g][k]].shown)
					group_shown[g] = help_anchor[g] >= 0;
		for (int g = 0; g < 3; g++) {
			if (!group_shown[g]) continue;
			const int x_start = (help_anchor[g] * width) / 100;
			int x_end = width;
			for (int n = g + 1; n < 3; n++) {
				if (group_shown[n]) { x_end = (help_anchor[n] * width) / 100; break; }
			}
			int count = 0;
			int chars[2] = { 0, 0 };
			for (int k = 0; k < 2; k++) {
				const MenuHelpKey key = groups[g][k];
				if (key == HELP_KEY_COUNT || !snap.actions[key].shown) continue;
				chars[k] = (int)strlen(snap.actions[key].verb);
				count++;
			}
			const int room = (x_end - x_start - glyph_w * count - action_gap * (count - 1)) / char_w;
			while (chars[0] + chars[1] > room && (chars[0] > 1 || chars[1] > 1)) {
				if (chars[0] >= chars[1]) chars[0]--; else chars[1]--;
			}
			if (room < count) continue;
			int x = x_start;
			for (int k = 0; k < 2; k++) {
				const MenuHelpKey key = groups[g][k];
				if (key == HELP_KEY_COUNT || !snap.actions[key].shown) continue;
				menu_help_draw_glyph(tft, key, x, row2_y, row_h, dim);
				tft->setTextColor(C_WHITE, BLACK);
				tft->setCursor(x + glyph_w, row2_y);
				menu_help_print_clipped(tft, snap.actions[key].verb, chars[k]);
				x += glyph_w + chars[k] * char_w + action_gap;
			}
		}

		IF_MENU_PERF_PARTIAL_UPDATES(tft->set_dirty_region(top, bottom);)

		tft->setTextColor(C_WHITE, BLACK);
		tft->setTextSize(saved_size > 0 ? saved_size : 0);
		tft->setTextWrap(saved_wrap);
		tft->setCursor(saved_x, saved_y);
	}
#endif

#endif