#include <std_include.hpp>
#include "loader/component_loader.hpp"

#include "console/console.hpp"
#include "launcher_join.hpp"
#include "mode_switch.hpp"
#include "nat.hpp"
#include "network.hpp"
#include "party.hpp"
#include "scheduler.hpp"
#include "toast.hpp"

#include "game/game.hpp"

namespace launcher_join
{
	namespace
	{
		using steady_clock = std::chrono::steady_clock;

		constexpr auto TICK = 250ms;
		constexpr auto TIME_LIMIT = 3min;
		constexpr auto MENU_SETTLE = 1s;

		struct request
		{
			std::string token;
			std::string address;

			std::optional<steady_clock::time_point> deadline;
			std::optional<steady_clock::time_point> menus_since;
			steady_clock::time_point last_tick{};
			bool campaign_notice{};
		};

		std::mutex queued_mutex;
		std::optional<request> queued;

		// Main thread only.
		std::optional<request> waiting;

		void take_queued()
		{
			std::optional<request> next;
			{
				std::lock_guard<std::mutex> lock(queued_mutex);
				next.swap(queued);
			}

			if (next)
			{
				nat::cancel_join();
				party::cancel_connect();
				waiting = std::move(next);
			}
		}

		void route(const request& join)
		{
			if (!join.token.empty() && join.token != "-")
			{
				// Hole-punch toward the host; falls back to the address (port-forward/VPN).
				nat::begin_join(join.token, join.address);
				return;
			}

			// party::connect directly; the "connect" command refuses while ingame.
			const auto target = network::address_from_string(join.address);
			if (network::is_connectable_address(target))
			{
				party::connect(target);
			}
		}

		// Connecting before the menus or the online data are up crashes or gets lost.
		bool can_route(const steady_clock::time_point now)
		{
			if (game::Com_GameMode_HasPendingChange())
			{
				return false;
			}

			if (mode_switch::is_in_campaign_level())
			{
				if (!waiting->campaign_notice)
				{
					waiting->campaign_notice = true;
					toast::show("JOIN WAITING", "Quit to the main menu to join", "Your campaign keeps running until you do");
				}
				return false;
			}

			const auto mode = game::Com_GameMode_GetActiveGameMode();
			if (mode == game::GAME_MODE_MP || mode == game::GAME_MODE_CP)
			{
				return game::Live_SyncOnlineDataFlags(0) == 0
					&& (!game::Com_FrontEnd_IsInFrontEnd() || mode_switch::get_ready_mode() == mode);
			}

			return waiting->menus_since && now - *waiting->menus_since >= MENU_SETTLE;
		}

		void tick()
		{
			take_queued();

			if (!waiting)
			{
				return;
			}

			const auto now = steady_clock::now();
			if (!mode_switch::is_frontend_idle() || !mode_switch::are_menus_ready())
			{
				waiting->menus_since.reset();
			}
			else if (!waiting->menus_since)
			{
				waiting->menus_since = now;
			}

			// A cold start can sit in the intro for a while; the time limit starts at the first menu.
			if (!waiting->deadline)
			{
				if (game::Com_GameMode_GetActiveGameMode() == game::GAME_MODE_NONE && !waiting->menus_since)
				{
					return;
				}
				waiting->deadline = now + TIME_LIMIT;
			}
			else if (mode_switch::is_startup_screen_open())
			{
				*waiting->deadline += now - waiting->last_tick;
			}
			waiting->last_tick = now;

			if (now >= *waiting->deadline)
			{
				waiting.reset();
				mode_switch::show_error("Could not join: the game took too long to get ready.");
				return;
			}

			if (can_route(now))
			{
				const auto join = std::move(*waiting);
				waiting.reset();
				console::info("[join] game ready, joining\n");
				route(join);
			}
		}
	}

	void queue(const std::string& token, const std::string& address)
	{
		request join{};
		join.token = token;
		join.address = address;

		std::lock_guard<std::mutex> lock(queued_mutex);
		queued = std::move(join);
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

REGISTER_COMPONENT(launcher_join::component)
