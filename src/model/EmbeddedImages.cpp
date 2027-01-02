// ============================================================
//  src/model/EmbeddedImages.cpp
// ============================================================
#include "EmbeddedImages.h"

#include "sunset/asset/Text.h"

#include <cstring>
#include <string_view>

namespace Sunset::Asset::Detail
{
	namespace
	{
		using namespace std::string_view_literals;

		std::string lowerAscii(std::string s)
		{
			for (char& c : s) {
				if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); }
			}
			return s;
		}

		struct ImageType
		{
			std::string extension;   // 取り込めない種類なら空
			std::string label;       // 取り込めない種類の名前 (分からなければ空)
		};

		// 先頭のバイトで見分ける (ファイルに書かれた種類や拡張子は間違っていることがある)。TGA だけは目印がないので名前を見る
		ImageType imageType(std::string_view bytes, std::string_view lowerName)
		{
			if (bytes.starts_with("\x89PNG\r\n\x1a\n"sv)) { return { ".png", {} }; }
			if (bytes.starts_with("\xFF\xD8\xFF"sv))      { return { ".jpg", {} }; }
			if (bytes.starts_with("BM"sv))                { return { ".bmp", {} }; }
			if (bytes.starts_with("RIFF"sv) && bytes.size() >= 12 && bytes.substr(8).starts_with("WEBP"sv)) { return { {}, "WebP" }; }
			if (bytes.starts_with("\xABKTX 20\xBB"sv))    { return { {}, "KTX2" }; }
			if (bytes.starts_with("DDS "sv))              { return { {}, "DDS" }; }
			if (bytes.starts_with("8BPS"sv))              { return { {}, "PSD" }; }
			if (bytes.starts_with("II*\0"sv) || bytes.starts_with("MM\0*"sv)) { return { {}, "TIFF" }; }
			if (lowerName.ends_with(".tga"sv))            { return { ".tga", {} }; }
			return {};
		}

		// ファイル名に使える形 (拡張子なし)。名前が元のファイルのパスになっていることもある
		std::string fileStem(std::string name, const std::string& fallback)
		{
			if (const size_t slash = name.find_last_of("/\\"); slash != std::string::npos) {
				name.erase(0, slash + 1);
			}
			const std::string lower = lowerAscii(name);
			for (const std::string_view ext : { ".png", ".jpg", ".jpeg", ".webp", ".ktx2", ".tga", ".bmp", ".dds", ".psd", ".tif", ".tiff" }) {
				if (lower.ends_with(ext)) {
					name.resize(name.size() - ext.size());
					break;
				}
			}
			for (char& c : name) {
				if (static_cast<unsigned char>(c) < 0x20 || std::strchr("<>:\"|?*", c)) { c = '_'; }
			}
			while (!name.empty() && (name.back() == '.' || name.back() == ' ')) { name.pop_back(); }
			return name.empty() ? fallback : name;
		}
	} // namespace

	EmbeddedFile EmbeddedImageNamer::add(const std::string& name, const std::string& fallback, const std::string& type, std::string bytes,
	                                     Diagnostics& diag)
	{
		const std::string stem  = fileStem(name, fallback);
		const ImageType   image = imageType(bytes, lowerAscii(name));
		if (bytes.empty() || image.extension.empty()) {
			const std::string label  = !image.label.empty() ? image.label : !type.empty() ? type : assetText(Msg::UnknownReason);
			const std::string reason = bytes.empty() ? assetText(Msg::EmbeddedImageBroken) : assetText(Msg::EmbeddedImageType, label);
			diag.warn(assetText(Msg::EmbeddedImageSkipped, stem, reason));
			return {};
		}
		EmbeddedFile out;
		out.name = stem + image.extension;
		for (int n = 2; !m_used.insert(lowerAscii(out.name)).second; ++n) {
			out.name = stem + "-" + std::to_string(n) + image.extension;
		}
		out.bytes = std::move(bytes);
		return out;
	}
} // namespace Sunset::Asset::Detail
