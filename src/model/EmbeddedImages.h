#pragma once
// ============================================================
//  src/model/EmbeddedImages.h (ライブラリの中だけで使う)
//
//  モデルに埋め込まれた画像に、種類に合う拡張子と、重ならないファイル名を付ける (glTF と FBX で共通)。
// ============================================================

#include "sunset/asset/Importer.h"

#include <set>
#include <string>

namespace Sunset::Asset::Detail
{
	// 1 つのモデルにつき 1 つ作り、画像を順に渡す
	class EmbeddedImageNamer
	{
	public:
		// name は元の名前かパス (空なら fallback を使う)、type は分からない種類のときに警告に出す名前 (mimeType など。空でもよい)。
		// 取り込めない画像なら name が空のものを返す (diag に警告)
		EmbeddedFile add(const std::string& name, const std::string& fallback, const std::string& type, std::string bytes, Diagnostics& diag);

	private:
		std::set<std::string> m_used;   // 大文字と小文字を区別しないファイルシステムでも重ならないように、小文字で比べる
	};
} // namespace Sunset::Asset::Detail
