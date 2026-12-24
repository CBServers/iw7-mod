#pragma once

#include <functional>
#include "game/game.hpp"

// Main thread only.
namespace mode_switch
{
	// Bring the game into a mode the way its menu button does, then call on_ready once it is signed in.
	void start(game::GameModeType mode, std::function<void()> on_ready);
	void cancel();

	// The active mode once its main menu has opened, so signing in is done; none before that.
	game::GameModeType get_ready_mode();

	bool is_in_campaign_level();
	bool is_frontend_idle();
	bool are_menus_ready();
	bool is_startup_screen_open();
	bool is_menu_open(const char* name);

	void show_error(const std::string& message);
}
