#include <std_include.hpp>
#include "loader/component_loader.hpp"

#include "command.hpp"
#include "console/console.hpp"
#include "mode_switch.hpp"
#include "scheduler.hpp"
#include "toast.hpp"

#include "game/game.hpp"

#include <utils/string.hpp>

namespace mode_switch
{
	namespace
	{
		using steady_clock = std::chrono::steady_clock;

		constexpr auto TICK = 250ms;
		constexpr auto TIME_LIMIT = 3min;
		constexpr auto FRONTEND_SETTLE = 1s;

		constexpr auto KEYCATCH_UI = 0x40;
		constexpr auto UIMENU_MAIN = 1;

		struct request
		{
			game::GameModeType mode{game::GAME_MODE_NONE};
			std::function<void()> on_ready;

			steady_clock::time_point deadline{};
			steady_clock::time_point last_tick{};
			std::optional<steady_clock::time_point> frontend_since;

			bool left_match{};
			bool left_mode{};
			bool entering{};
			bool mode_entered{};
		};

		std::optional<request> current;
		game::GameModeType ready_mode{game::GAME_MODE_NONE};

		bool has_ui_input()
		{
			return (*game::keyCatchers & KEYCATCH_UI) != 0;
		}

		bool is_ingame()
		{
			return game::CL_IsGameClientActive(0) && !game::Com_FrontEndScene_IsActive();
		}

		const char* get_mode_menu(const game::GameModeType mode)
		{
			return mode == game::GAME_MODE_CP ? "CPMainMenu" : "MPMainMenu";
		}

		void abandon(const char* reason, const std::string& hint)
		{
			console::info("[mode] switch dropped: %s\n", reason);
			current.reset();
			toast::show("JOIN CANCELLED", hint);
		}

		// What the main menu's Multiplayer and Zombies buttons do; the menu's fences select the mode and sign in.
		void press_mode_button(const game::GameModeType mode)
		{
			for (const auto* name : {"onlinegame", "systemlink", "splitscreen", "xblive_privatematch", "ui_opensummary"})
			{
				// Some don't exist before their mode starts, and creating them here makes that a fatal error.
				if (auto* dvar = game::Dvar_FindVar(name))
				{
					game::Dvar_SetBool(dvar, false);
				}
			}

			console::info("[mode] opening %s\n", get_mode_menu(mode));
			game::LUI_OpenMenu(0, get_mode_menu(mode), 0, 0, 0);
		}

		void tick_leaving()
		{
			if (!is_frontend_idle())
			{
				if (is_ingame() && !current->left_match)
				{
					current->left_match = true;
					console::info("[mode] leaving the match\n");
					command::execute("disconnect");
				}
				return;
			}

			if (!current->frontend_since || steady_clock::now() - *current->frontend_since < FRONTEND_SETTLE)
			{
				return;
			}

			const auto mode = game::Com_GameMode_GetActiveGameMode();
			if (mode == current->mode)
			{
				current->entering = true;
			}
			else if (mode != game::GAME_MODE_NONE)
			{
				if (!current->left_mode)
				{
					// Back to the mode select screen, the way the engine does it when it leaves a mode itself.
					current->left_mode = true;
					console::info("[mode] leaving the current mode\n");
					game::UI_SetActiveMenu(0, UIMENU_MAIN);
				}
			}
			else if (are_menus_ready())
			{
				current->entering = true;
				press_mode_button(current->mode);
			}
		}

		void tick_entering()
		{
			const auto mode = game::Com_GameMode_GetActiveGameMode();
			if (mode != current->mode)
			{
				if (current->mode_entered || mode != game::GAME_MODE_NONE)
				{
					// The game already showed why when signing in failed.
					abandon("the mode was left again", "Join again to retry");
				}
				return;
			}

			current->mode_entered = true;

			if (ready_mode == mode && game::Live_SyncOnlineDataFlags(0) == 0)
			{
				console::info("[mode] ready\n");
				const auto on_ready = std::move(current->on_ready);
				current.reset();
				on_ready();
			}
		}

		// A mode's main menu opens only after every fence passed, so everything a click sets up is in place.
		void update_ready_mode()
		{
			const auto mode = game::Com_GameMode_GetActiveGameMode();
			if (mode != game::GAME_MODE_MP && mode != game::GAME_MODE_CP)
			{
				ready_mode = game::GAME_MODE_NONE;
			}
			else if (ready_mode != mode)
			{
				ready_mode = is_menu_open(get_mode_menu(mode)) ? mode : game::GAME_MODE_NONE;
			}
		}

		void tick()
		{
			update_ready_mode();

			if (!current)
			{
				return;
			}

			if (is_in_campaign_level())
			{
				abandon("the campaign is running", "Quit to the main menu and join again");
				return;
			}

			const auto now = steady_clock::now();
			if (is_startup_screen_open())
			{
				current->deadline += now - current->last_tick;
			}
			current->last_tick = now;

			if (now >= current->deadline)
			{
				current.reset();
				show_error("Could not join: the game took too long to switch modes.");
				return;
			}

			if (!is_frontend_idle())
			{
				current->frontend_since.reset();
			}
			else if (!current->frontend_since)
			{
				current->frontend_since = now;
			}

			if (game::Com_GameMode_HasPendingChange())
			{
				return;
			}

			if (current->entering)
			{
				tick_entering();
			}
			else
			{
				tick_leaving();
			}
		}
	}

	void start(const game::GameModeType mode, std::function<void()> on_ready)
	{
		current.emplace();
		current->mode = mode;
		current->on_ready = std::move(on_ready);
		current->last_tick = steady_clock::now();
		current->deadline = current->last_tick + TIME_LIMIT;

		const auto* name = game::G_GAME_MODE_STRINGS_FORMATTED[mode];
		console::info("[mode] switching to %s\n", name);
		toast::show("JOINING", utils::string::va("Opening %s", name));
	}

	void cancel()
	{
		current.reset();
	}

	game::GameModeType get_ready_mode()
	{
		return ready_mode;
	}

	bool is_in_campaign_level()
	{
		return game::Com_GameMode_GetActiveGameMode() == game::GAME_MODE_SP && !game::Com_FrontEnd_IsInFrontEnd();
	}

	bool is_frontend_idle()
	{
		return game::Com_FrontEnd_IsInFrontEnd() && !game::Com_GameStart_IsActive() && !is_ingame();
	}

	// A menu is up and takes input; false while the game boots or plays the intro videos.
	bool are_menus_ready()
	{
		return has_ui_input() && !is_menu_open("splash_screens");
	}

	// First-run and shader screens wait for the player or the disk, so they don't count as time lost.
	bool is_startup_screen_open()
	{
		if (!game::Com_FrontEnd_IsInFrontEnd())
		{
			return false;
		}

		for (const auto* name : {"ShaderUploadDialog", "CancelShaderUploadDialog", "BadDisplayDriverPopup",
			"EULAPopup", "boot_brightness", "boot_screen_margins"})
		{
			if (is_menu_open(name))
			{
				return true;
			}
		}

		return false;
	}

	// Without the input check this can index a UI root that isn't there yet.
	bool is_menu_open(const char* name)
	{
		return has_ui_input() && game::Menu_IsMenuOpenAndVisible(0, name);
	}

	void show_error(const std::string& message)
	{
		if (is_in_campaign_level())
		{
			toast::show("JOIN CANCELLED", message);
		}
		else
		{
			game::shared::menu_error(message);
		}
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			if (!game::environment::is_dedi())
			{
				scheduler::loop(tick, scheduler::pipeline::main, TICK);
			}
		}
	};
}

REGISTER_COMPONENT(mode_switch::component)
