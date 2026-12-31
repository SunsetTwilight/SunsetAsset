#pragma once
// ============================================================
//  sunset/asset/Text.h
//
//  言語で変わるメッセージ。文は Messages.def のテーブルに書き、コードは ID と値で作る:
//    diag.error(path + ": " + assetText(Msg::UnknownImporter, name));
//
//  結果は std::string。どの形にするかは setTextMode で決める:
//    Japanese / English   その言語の文 (既定は Japanese)
//    Encoded              "\x02" "asset.ID" ("\x1f" 値)* "\x03" の形。ほかの文字列とつなげてもよく、値の中にも入る。
//                         出したあとに言語を切り替えたいアプリが、Messages.def を自分のテーブルに取り込んで文に戻す
//                         (SunsetGraphicsEngine の GfxText.h と同じ形で、ID に "asset." が付く)
// ============================================================

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Sunset::Asset
{
	enum class TextMode { Japanese, English, Encoded };

	// プロセス全体に効く。どのスレッドからでもよい
	void setTextMode(TextMode mode);

	template<int ArgCount>
	struct MessageKey
	{
		int index;   // テーブルの何行目か
	};

	namespace Detail
	{
		// 文に入る値の数 (一番大きい番号 + 1)。書き方の間違いは throw で、コンパイル時ならエラーになる
		constexpr int messageArgCount(std::string_view s)
		{
			int count = 0, next = 0;
			for (size_t i = 0; i < s.size(); ++i) {
				if (s[i] != '{' && s[i] != '}') {
					continue;
				}
				if (i + 1 < s.size() && s[i + 1] == s[i]) {   // {{ と }}
					++i;
					continue;
				}
				if (s[i] == '}') { throw "対になる { がない"; }
				int index = 0, digits = 0;
				for (++i; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i, ++digits) {
					index = index * 10 + (s[i] - '0');
				}
				if (i >= s.size() || s[i] != '}') { throw "{} の中は番号だけ"; }
				if (digits == 0) { index = next++; }
				count = index + 1 > count ? index + 1 : count;
			}
			return count;
		}

		enum class MessageIndex
		{
#define SASSET_MESSAGE(id, ja, en) id,
#include "sunset/asset/Messages.def"
#undef SASSET_MESSAGE
		};

		std::string makeText(int index, const std::vector<std::string>& args);

		template<class T>
		std::string textArgument(const T& v)
		{
			if constexpr (std::is_arithmetic_v<T>) {
				return std::to_string(v);
			} else {
				return std::string(v);
			}
		}
	} // namespace Detail

	namespace Msg
	{
#define SASSET_MESSAGE(id, ja, en)                                                                                   \
	static_assert(Detail::messageArgCount(ja) == Detail::messageArgCount(en), #id ": 値の数が言語どうしで違います"); \
	inline constexpr MessageKey<Detail::messageArgCount(ja)> id { static_cast<int>(Detail::MessageIndex::id) };
#include "sunset/asset/Messages.def"
#undef SASSET_MESSAGE
	} // namespace Msg

	template<int ArgCount, class... Args>
	std::string assetText(MessageKey<ArgCount> key, const Args&... args)
	{
		static_assert(sizeof...(Args) == ArgCount, "文の {} の数と、渡した値の数が違います");
		return Detail::makeText(key.index, { Detail::textArgument(args)... });
	}
} // namespace Sunset::Asset
