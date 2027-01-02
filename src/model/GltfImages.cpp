// ============================================================
//  src/model/GltfImages.cpp
// ============================================================
#include "GltfImages.h"

#include "sunset/asset/Text.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string_view>

namespace Sunset::Asset::Detail
{
	namespace
	{
		bool isDataUri(const char* uri) { return uri && std::strncmp(uri, "data:", 5) == 0; }

		std::string lowerAscii(std::string s)
		{
			for (char& c : s) {
				if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); }
			}
			return s;
		}

		// data:<種類>;base64,<中身>。base64 でない、壊れているときは空
		std::string decodeDataUri(const char* uri)
		{
			const char* comma = std::strchr(uri, ',');
			constexpr std::string_view k_Base64 = ";base64";
			if (!comma || !std::string_view(uri, static_cast<size_t>(comma - uri)).ends_with(k_Base64)) {
				return {};
			}
			std::string_view body(comma + 1);
			while (!body.empty() && body.back() == '=') { body.remove_suffix(1); }
			const size_t size = body.size() / 4 * 3 + (body.size() % 4) * 3 / 4;
			if (size == 0) {
				return {};
			}
			const cgltf_options options = {};
			void* data = nullptr;
			if (cgltf_load_buffer_base64(&options, size, body.data(), &data) != cgltf_result_success) {
				return {};
			}
			std::string out(static_cast<const char*>(data), size);
			std::free(data);   // options でメモリの関数を渡していないので malloc で作られている
			return out;
		}

		std::string imageBytes(const cgltf_image& image)
		{
			if (image.buffer_view) {
				const auto* data = cgltf_buffer_view_data(image.buffer_view);
				return data ? std::string(reinterpret_cast<const char*>(data), image.buffer_view->size) : std::string();
			}
			return isDataUri(image.uri) ? decodeDataUri(image.uri) : std::string();
		}

		// 先頭のバイトで見分けた拡張子 (mimeType は間違っていることがあるので使わない)。取り込めない種類なら空
		std::string extensionOf(std::string_view bytes)
		{
			if (bytes.starts_with("\x89PNG\r\n\x1a\n")) { return ".png"; }
			if (bytes.starts_with("\xFF\xD8\xFF"))      { return ".jpg"; }
			return {};
		}

		std::string unreadableReason(const cgltf_image& image, std::string_view bytes)
		{
			if (bytes.empty()) {
				return assetText(Msg::EmbeddedImageBroken);
			}
			const bool        isWebp = bytes.starts_with("RIFF") && bytes.substr(std::min<size_t>(8, bytes.size())).starts_with("WEBP");
			const bool        isKtx2 = bytes.starts_with("\xABKTX 20\xBB");
			const std::string type   = isWebp ? "WebP" : isKtx2 ? "KTX2" : image.mime_type ? image.mime_type : assetText(Msg::UnknownReason);
			return assetText(Msg::EmbeddedImageType, type);
		}

		// ファイル名に使える形 (拡張子なし)。書き出すソフトによっては、名前が元のファイルのパスになっている
		std::string fileStem(const cgltf_image& image, size_t index)
		{
			std::string name = image.name ? image.name : "";
			if (const size_t slash = name.find_last_of("/\\"); slash != std::string::npos) {
				name.erase(0, slash + 1);
			}
			const std::string lower = lowerAscii(name);
			for (const std::string_view ext : { ".png", ".jpg", ".jpeg", ".webp", ".ktx2", ".tga", ".bmp" }) {
				if (lower.ends_with(ext)) {
					name.resize(name.size() - ext.size());
					break;
				}
			}
			for (char& c : name) {
				if (static_cast<unsigned char>(c) < 0x20 || std::strchr("<>:\"|?*", c)) { c = '_'; }
			}
			while (!name.empty() && (name.back() == '.' || name.back() == ' ')) { name.pop_back(); }
			return name.empty() ? "image" + std::to_string(index) : name;
		}
	} // namespace

	std::vector<EmbeddedFile> gltfEmbeddedImages(const cgltf_data& d, Diagnostics& diag)
	{
		std::vector<EmbeddedFile> out(d.images_count);
		std::set<std::string> used;   // 大文字と小文字を区別しないファイルシステムでも重ならないように、小文字で比べる
		for (size_t i = 0; i < d.images_count; ++i) {
			const cgltf_image& image = d.images[i];
			if (!image.buffer_view && image.uri && !isDataUri(image.uri)) {
				continue;   // 別のファイル
			}
			const std::string stem  = fileStem(image, i);
			std::string       bytes = imageBytes(image);
			const std::string ext   = extensionOf(bytes);
			if (ext.empty()) {
				diag.warn(assetText(Msg::EmbeddedImageSkipped, stem, unreadableReason(image, bytes)));
				continue;
			}
			std::string name = stem + ext;
			for (int n = 2; !used.insert(lowerAscii(name)).second; ++n) {
				name = stem + "-" + std::to_string(n) + ext;
			}
			out[i].name  = std::move(name);
			out[i].bytes = std::move(bytes);
		}
		return out;
	}

	const cgltf_image* gltfTextureImage(const cgltf_texture_view& view)
	{
		const cgltf_texture* t = view.texture;
		if (!t) {
			return nullptr;
		}
		return t->image ? t->image : t->webp_image ? t->webp_image : t->basisu_image;
	}
} // namespace Sunset::Asset::Detail
