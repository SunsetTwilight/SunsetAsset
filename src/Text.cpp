#include "sunset/asset/Text.h"

#include <atomic>

namespace Sunset::Asset
{
	namespace
	{
		struct Row
		{
			const char* id;
			const char* text[2];   // Japanese, English
		};

		constexpr Row k_Rows[] = {
#define SASSET_MESSAGE(id, ja, en) { "asset." #id, { ja, en } },
#include "sunset/asset/Messages.def"
#undef SASSET_MESSAGE
		};

		std::atomic<TextMode> g_mode{ TextMode::Japanese };

		// {} に値を入れる。書き方と値の数は、コンパイル時に確かめてある
		std::string format(std::string_view s, const std::vector<std::string>& args)
		{
			std::string out;
			size_t      next = 0;
			for (size_t i = 0; i < s.size(); ++i) {
				if (s[i] != '{' && s[i] != '}') {
					out += s[i];
					continue;
				}
				if (i + 1 < s.size() && s[i + 1] == s[i]) {
					out += s[i++];
					continue;
				}
				size_t index = 0, digits = 0;
				for (++i; i < s.size() && s[i] != '}'; ++i, ++digits) {
					index = index * 10 + static_cast<size_t>(s[i] - '0');
				}
				if (digits == 0) { index = next++; }
				if (index < args.size()) { out += args[index]; }
			}
			return out;
		}
	} // namespace

	void setTextMode(TextMode mode)
	{
		g_mode.store(mode, std::memory_order_relaxed);
	}

	std::string Detail::makeText(int index, const std::vector<std::string>& args)
	{
		const Row&     row  = k_Rows[index];
		const TextMode mode = g_mode.load(std::memory_order_relaxed);
		if (mode != TextMode::Encoded) {
			return format(row.text[mode == TextMode::English ? 1 : 0], args);
		}
		std::string out = '\x02' + std::string(row.id);
		for (const auto& a : args) { (out += '\x1f') += a; }
		return out += '\x03';
	}
} // namespace Sunset::Asset
