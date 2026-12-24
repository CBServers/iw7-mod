#include <std_include.hpp>
#include "loader/component_loader.hpp"
#include "localization.hpp"

#include "game/game.hpp"

#include <utils/hook.hpp>
#include <utils/io.hpp>
#include <utils/string.hpp>

namespace localization
{
	namespace
	{
		utils::hook::detour sys_system_language_hook;
		utils::hook::detour seh_register_dvars_hook;
		utils::hook::detour gamer_profile_get_preferred_language_hook;

		std::string read_language_file()
		{
			std::string data;
			if (!utils::io::read_file("localization.txt", &data))
			{
				return {};
			}

			if (utils::string::starts_with(data, "\xEF\xBB\xBF"))
			{
				data.erase(0, 3);
			}

			auto line = data.substr(0, data.find_first_of("\r\n"));
			line.erase(line.find_last_not_of(" \t") + 1);
			line.erase(0, line.find_first_not_of(" \t"));
			return line;
		}

		std::optional<int> resolve_language(const std::string& name)
		{
			int index{};
			if (name.empty() || !game::SEH_GetLanguageIndexForName(name.data(), &index))
			{
				return {};
			}

			return index;
		}

		// stock order is the language saved by the options menu, then steam, then windows
		int sys_system_language_stub()
		{
			const auto language = get_language_index();
			return language ? *language : sys_system_language_hook.invoke<int>();
		}

		void seh_register_dvars_stub()
		{
			const auto language = get_language_index();
			if (language)
			{
				*game::loc_defaultLanguage = *language;
			}

			seh_register_dvars_hook.invoke<void>();
		}

		// a different language in the profile makes the main menu offer to restart in it
		int gamer_profile_get_preferred_language_stub(const int controller_index)
		{
			if (get_language_index())
			{
				return game::SEH_GetCurrentLanguage();
			}

			return gamer_profile_get_preferred_language_hook.invoke<int>(controller_index);
		}
	}

	std::optional<int> get_language_index()
	{
		static const auto index = resolve_language(read_language_file());
		return index;
	}

	const char* get_language_name()
	{
		const auto index = get_language_index();
		return index ? game::SEH_GetLanguageName(*index) : "english";
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			sys_system_language_hook.create(0x140D343A0, sys_system_language_stub);
			seh_register_dvars_hook.create(0x140CBB340, seh_register_dvars_stub);
			gamer_profile_get_preferred_language_hook.create(0x1409C1710, gamer_profile_get_preferred_language_stub);
		}
	};
}

REGISTER_COMPONENT(localization::component)
