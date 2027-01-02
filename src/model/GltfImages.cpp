// ============================================================
//  src/model/GltfImages.cpp
// ============================================================
#include "GltfImages.h"
#include "EmbeddedImages.h"

#include <cstdlib>
#include <cstring>
#include <string_view>

namespace Sunset::Asset::Detail
{
	namespace
	{
		bool isDataUri(const char* uri) { return uri && std::strncmp(uri, "data:", 5) == 0; }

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
	} // namespace

	std::vector<EmbeddedFile> gltfEmbeddedImages(const cgltf_data& d, Diagnostics& diag)
	{
		std::vector<EmbeddedFile> out(d.images_count);
		EmbeddedImageNamer namer;
		for (size_t i = 0; i < d.images_count; ++i) {
			const cgltf_image& image = d.images[i];
			if (!image.buffer_view && image.uri && !isDataUri(image.uri)) {
				continue;   // 別のファイル
			}
			out[i] = namer.add(image.name ? image.name : "", "image" + std::to_string(i), image.mime_type ? image.mime_type : "",
			                   imageBytes(image), diag);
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
