#pragma once

#include <string>

namespace launcher_join
{
	// Queue a launcher or Discord join from any thread; a newer one replaces the older one.
	void queue(const std::string& token, const std::string& address);
}
