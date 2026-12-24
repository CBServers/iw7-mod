#pragma once
#include "game/game.hpp"

namespace party
{
	struct connection_state
	{
		game::netadr_s host;
		std::string challenge;
		bool hostDefined;
		bool answered;
		std::string motd;
		int max_clients;
		std::string base_url;
		std::string hostname;
	};

	struct discord_information
	{
		std::string image;
		std::string image_text;
	};

	struct fake_member_info_t
	{
		std::string xuid;
		std::string name;
		std::string clanTag;
	};

	extern fake_member_info_t g_memberInfo[18];
	extern bool g_memberInfoValid[18];

	extern fake_member_info_t g_clientMemberInfo[18];
	extern bool g_clientMemberInfoValid[18];

	//void user_download_response(bool response);

	void info_response_error(const std::string& error);

	void reset_server_connection_state();

	// Asks the server first, and switches the game to its mode when needed; start_over then runs instead of connecting again.
	void connect(const game::netadr_s& target, std::function<void()> start_over = {});
	void cancel_connect();

	void start_map(const std::string& mapname, bool dev = false);

	void clear_sv_motd();
	connection_state* get_server_connection_state();
	std::optional<discord_information> get_server_discord_info();

	int get_client_num_by_name(const std::string& name);

	unsigned int get_client_count();
	unsigned int get_bot_count();

	// The connected server's host name, only when it's a public dedicated server; empty otherwise.
	std::string get_public_server_name();
}