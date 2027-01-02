#pragma once
// ============================================================
//  src/model/GltfImages.h (ライブラリの中だけで使う)
//
//  glTF / GLB に埋め込まれた画像 (data URI、buffer view) を取り出す。
// ============================================================

#include "sunset/asset/Importer.h"

#include <cgltf.h>

#include <vector>

namespace Sunset::Asset::Detail
{
	// d->images と同じ並び。別のファイルの画像と、読めない画像は name が空 (読めないものは diag に警告)。
	// バッファは読み込み済みであること
	std::vector<EmbeddedFile> gltfEmbeddedImages(const cgltf_data& d, Diagnostics& diag);

	// テクスチャが使う画像。PNG / JPEG の代わりに WebP / KTX2 だけを持つテクスチャでは、その画像。なければ nullptr
	const cgltf_image* gltfTextureImage(const cgltf_texture_view& view);
} // namespace Sunset::Asset::Detail
