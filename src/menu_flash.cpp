#ifdef ENABLE_SCREEN

#include "menu.h"

void message_flash(const MenuFlashMessage &message) {
	char formatted[MAX_MESSAGE_LENGTH];
	message.format(formatted, sizeof(formatted));
	if (menu != nullptr) {
		menu->set_last_message(
			formatted,
			message.colour,
			message.page_index,
			message.log_to_history
		);
		if (message.log_to_history && !menu->has_messages_log())
			message_log.add(formatted, message.page_index);
		#if ENABLE_MENU_FLASH
			menu->queue_flash_message(message, millis());
		#endif
	} else if (message.log_to_history) {
		message_log.add(formatted, message.page_index);
	}
}

void message_flash_clear_group(uint32_t group_id) {
	#if ENABLE_MENU_FLASH
		if (menu != nullptr)
			menu->clear_flash_group(group_id);
	#else
		(void)group_id;
	#endif
}

void message_flash_shorten_group(uint32_t group_id, uint32_t remaining_ms) {
	#if ENABLE_MENU_FLASH
		if (menu != nullptr)
			menu->shorten_flash_group(group_id, millis(), remaining_ms);
	#else
		(void)group_id;
		(void)remaining_ms;
	#endif
}

void message_flash(
	const char *text,
	const char *source,
	uint16_t colour,
	uint32_t duration_ms,
	int page_index
) {
	message_flash(MenuFlashMessage(source, text, duration_ms, colour, page_index));
}

#endif