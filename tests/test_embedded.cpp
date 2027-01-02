// ============================================================
//  モデルに埋め込まれた画像の単体テスト (glTF の data URI と buffer view、FBX の content)
// ============================================================
#include <doctest/doctest.h>
#include "sunset/asset/AssetDatabase.h"
#include "sunset/asset/model/ModelImporter.h"
#include "sunset/asset/texture/Texture.h"

#include <algorithm>
#include <cstring>
#include <fstream>

using namespace Sunset::Asset;
namespace fs = std::filesystem;

namespace
{
	// 1 × 1 の赤い PNG (69 バイト)
	const char* k_RedPngBase64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";

	std::string redPng()
	{
		const std::string_view table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string out;
		uint32_t bits = 0, count = 0;
		for (const char c : std::string_view(k_RedPngBase64)) {
			bits = bits << 6 | static_cast<uint32_t>(table.find(c));
			count += 6;
			if (count >= 8) {
				count -= 8;
				out.push_back(static_cast<char>(bits >> count & 0xFF));
			}
		}
		return out;
	}

	void writeBytes(const fs::path& p, const std::string& bytes)
	{
		std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	}

	// 画像 1 つにつき、それを基本色に使うマテリアルを 1 つ持つ glTF
	Json gltfWithImages(const Json& images)
	{
		Json textures = Json::array(), materials = Json::array();
		for (size_t i = 0; i < images.size(); ++i) {
			textures.push_back({ { "source", i } });
			materials.push_back({ { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", i } } } } } });
		}
		return { { "asset", { { "version", "2.0" } } }, { "images", images }, { "textures", textures }, { "materials", materials } };
	}

	std::string u32(size_t v)
	{
		std::string s;
		for (int i = 0; i < 4; ++i) { s.push_back(static_cast<char>(v >> (8 * i) & 0xFF)); }
		return s;
	}

	std::string glbContainer(const Json& gltf, const std::string& bin)
	{
		std::string json = gltf.dump();
		json.resize((json.size() + 3) / 4 * 4, ' ');
		return "glTF" + u32(2) + u32(12 + 8 + json.size() + 8 + bin.size()) + u32(json.size()) + "JSON" + json
		     + u32(bin.size()) + std::string("BIN\0", 4) + bin;
	}

	// contents を 1 つずつ buffer view に入れた GLB。images[i] に buffer view i を足す
	std::string makeGlb(Json images, const std::vector<std::string>& contents)
	{
		std::string bin;
		Json views = Json::array();
		for (size_t i = 0; i < contents.size(); ++i) {
			images[i]["bufferView"] = i;
			views.push_back({ { "buffer", 0 }, { "byteOffset", bin.size() }, { "byteLength", contents[i].size() } });
			bin += contents[i];
			bin.resize((bin.size() + 3) / 4 * 4, '\0');
		}
		Json gltf = gltfWithImages(images);
		gltf["buffers"]     = Json::array({ { { "byteLength", bin.size() } } });
		gltf["bufferViews"] = views;
		return glbContainer(gltf, bin);
	}

	// 手書きの ASCII FBX。画像 1 つにつき、それを使うテクスチャとマテリアルを 1 つずつ作る
	struct FbxImage { std::string path, base64; };   // base64 が空なら埋め込まない

	std::string fbxWithImages(const std::vector<FbxImage>& images)
	{
		std::string objects, connections;
		for (size_t i = 0; i < images.size(); ++i) {
			const std::string n = std::to_string(i), names = "\t\tFileName: \"C:\\work\\" + images[i].path + "\"\n\t\tRelativeFilename: \"" + images[i].path + "\"\n";
			objects += "\tMaterial: 300" + n + ", \"Material::M" + n + "\", \"\" {\n\t\tShadingModel: \"phong\"\n\t\tProperties70:  {\n"
			           "\t\t\tP: \"DiffuseColor\", \"Color\", \"\", \"A\",0.2,0.2,0.2\n\t\t}\n\t}\n";
			objects += "\tTexture: 400" + n + ", \"Texture::T" + n + "\", \"\" {\n" + names + "\t}\n";
			objects += "\tVideo: 500" + n + ", \"Video::V" + n + "\", \"Clip\" {\n" + names;
			if (!images[i].base64.empty()) {
				objects += "\t\tContent: , \"" + images[i].base64 + "\"\n";
			}
			objects += "\t}\n";
			connections += "\tC: \"OP\",400" + n + ",300" + n + ", \"DiffuseColor\"\n\tC: \"OO\",500" + n + ",400" + n + "\n";
		}
		return "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXVersion: 7400\n}\nObjects:  {\n" + objects + "}\nConnections:  {\n" + connections + "}\n";
	}

	struct Imported
	{
		Model                     model;
		std::vector<EmbeddedFile> files;
		std::vector<std::string>  refs;   // 別のファイル
		Diagnostics               diag;
	};

	Imported importBytes(const char* fileName, const std::string& bytes)
	{
		const fs::path root = fs::temp_directory_path() / "sasset_embedded", cache = fs::temp_directory_path() / "sasset_embedded_cache";
		fs::remove_all(root);
		fs::remove_all(cache);
		fs::create_directories(root);
		writeBytes(root / fileName, bytes);

		ImporterRegistry reg;
		reg.add(makeModelImporter());
		AssetDatabase db(reg);
		Imported out;
		db.scan(root, out.diag);
		const AssetRecord* r = db.findByPath(fileName);
		REQUIRE(r);
		fs::path artifact;
		REQUIRE(db.import(*r, cache, artifact, out.diag));
		REQUIRE(loadModel(artifact, out.model));
		Diagnostics fileDiag;
		out.files = r->importer->embeddedFiles(r->source, fileDiag);
		CHECK(fileDiag.errors.empty());
		CHECK(fileDiag.warnings.empty());
		out.refs = r->importer->referencedFiles(r->source, fileDiag);
		fs::remove_all(root);
		fs::remove_all(cache);
		return out;
	}

	bool hasWarning(const Diagnostics& d, const std::string& part)
	{
		return std::any_of(d.warnings.begin(), d.warnings.end(), [&](const std::string& w) { return w.find(part) != std::string::npos; });
	}
} // namespace

TEST_CASE("埋め込まれた画像: data URI")
{
	const Json images = Json::array({ { { "name", "albedo" }, { "uri", std::string("data:image/png;base64,") + k_RedPngBase64 } } });
	const Imported r = importBytes("plate.gltf", gltfWithImages(images).dump());
	CHECK(r.refs.empty());
	REQUIRE(r.files.size() == 1);
	CHECK(r.files[0].name == "albedo.png");
	CHECK(r.files[0].bytes == redPng());
	REQUIRE(r.model.slots.size() == 1);
	CHECK(r.model.slots[0].baseColorTexture.isEmbedded);
	CHECK(r.model.slots[0].baseColorTexture.path == "albedo.png");

	Texture t;
	REQUIRE(decodeImage(r.files[0].bytes.data(), r.files[0].bytes.size(), t));
	CHECK(t.rgba == std::vector<uint8_t>{ 255, 0, 0, 255 });
}

TEST_CASE("埋め込まれた画像: GLB の buffer view。名前はファイル名に使える形にし、重ならないようにする")
{
	const std::string jpeg = "\xFF\xD8\xFF\xE0 jpeg";
	const Json images = Json::array({
		{ { "name", "Face" }, { "mimeType", "image/png" } },
		{ { "name", "C:\\work\\face.PNG" }, { "mimeType", "image/png" } },
		{ { "mimeType", "image/png" } },   // 名前なし、mimeType の間違い
		{ { "name", "a:b?." }, { "mimeType", "image/png" } },
	});
	const Imported r = importBytes("hero.glb", makeGlb(images, { redPng(), redPng(), jpeg, redPng() }));
	CHECK(r.refs.empty());
	REQUIRE(r.files.size() == 4);
	CHECK(r.files[0].name == "Face.png");
	CHECK(r.files[1].name == "face-2.png");
	CHECK(r.files[2].name == "image2.jpg");
	CHECK(r.files[3].name == "a_b_.png");
	CHECK(r.files[0].bytes == redPng());
	CHECK(r.files[2].bytes == jpeg);
	REQUIRE(r.model.slots.size() == 4);
	for (size_t i = 0; i < 4; ++i) {
		CHECK(r.model.slots[i].baseColorTexture.isEmbedded);
		CHECK(r.model.slots[i].baseColorTexture.path == r.files[i].name);
	}
}

TEST_CASE("埋め込まれた画像: 使えない画像は警告し、テクスチャなしにする")
{
	const std::string webp = "RIFF" + u32(4) + "WEBPVP8 ";
	const Json glbImages = Json::array({ { { "name", "skin" }, { "mimeType", "image/webp" } }, { { "name", "good" }, { "mimeType", "image/png" } } });
	const Imported glb = importBytes("webp.glb", makeGlb(glbImages, { webp, redPng() }));
	REQUIRE(glb.files.size() == 1);
	CHECK(glb.files[0].name == "good.png");
	CHECK_FALSE(glb.model.slots[0].baseColorTexture.used());
	CHECK(glb.model.slots[1].baseColorTexture.path == "good.png");
	CHECK(hasWarning(glb.diag, "skin"));
	CHECK(hasWarning(glb.diag, "WebP"));
	CHECK_FALSE(hasWarning(glb.diag, "good"));

	const Json uriImages = Json::array({ { { "name", "broken" }, { "uri", "data:image/png;base64,iVBO*w0K" } },
	                                     { { "name", "plain" }, { "uri", "data:image/png,abc" } },
	                                     { { "name", "empty" }, { "uri", "data:image/png;base64," } } });
	const Imported uri = importBytes("broken.gltf", gltfWithImages(uriImages).dump());
	CHECK(uri.files.empty());
	for (const char* name : { "broken", "plain", "empty" }) {
		CHECK(hasWarning(uri.diag, std::string("画像 ") + name));
	}
	for (const MaterialSlot& s : uri.model.slots) {
		CHECK_FALSE(s.baseColorTexture.used());
	}
}

TEST_CASE("埋め込まれた画像: WebP だけを持つテクスチャ (EXT_texture_webp) も警告する")
{
	Json gltf = gltfWithImages(Json::array({ { { "name", "skin" }, { "uri", "data:image/webp;base64,UklGRgQAAABXRUJQVlA4IA==" } } }));
	gltf["extensionsUsed"] = { "EXT_texture_webp" };
	gltf["textures"] = Json::array({ { { "extensions", { { "EXT_texture_webp", { { "source", 0 } } } } } } });
	const Imported r = importBytes("ext.gltf", gltf.dump());
	CHECK(hasWarning(r.diag, "WebP"));
	CHECK_FALSE(r.model.slots[0].baseColorTexture.used());
}

TEST_CASE("GLB: メッシュをファイルの中のバイナリから読む")
{
	const float positions[9] = { 0, 0, 0, 2, 0, 0, 0, 3, 0 };
	std::string bin(sizeof(positions), '\0');
	std::memcpy(bin.data(), positions, sizeof(positions));
	const Json gltf = {
		{ "asset", { { "version", "2.0" } } },
		{ "buffers", Json::array({ { { "byteLength", bin.size() } } }) },
		{ "bufferViews", Json::array({ { { "buffer", 0 }, { "byteLength", bin.size() } } }) },
		{ "accessors", Json::array({ { { "bufferView", 0 }, { "componentType", 5126 }, { "count", 3 }, { "type", "VEC3" },
		                               { "min", { 0, 0, 0 } }, { "max", { 2, 3, 0 } } } }) },
		{ "meshes", Json::array({ { { "primitives", Json::array({ { { "attributes", { { "POSITION", 0 } } } } }) } } }) },
	};
	const Imported r = importBytes("tri.glb", glbContainer(gltf, bin));
	REQUIRE(r.model.meshes.size() == 1);
	CHECK(r.model.meshes[0].positions == std::vector<float>(positions, positions + 9));
	CHECK(r.files.empty());
}

TEST_CASE("埋め込まれた画像: FBX。同じ画像を使うマテリアルは 1 つのファイルを共有する")
{
	const std::string tga = "AAACAAAAAAAAAAAAAQABACAo/wAA/w==";   // 1 × 1 の TGA (目印がないので名前で見分ける)
	const Imported r = importBytes("hero.fbx", fbxWithImages({
		{ "tex\\Face.png", k_RedPngBase64 }, { "tex\\Face.png", k_RedPngBase64 }, { "other\\face.PNG", k_RedPngBase64 },
		{ "tex\\hair.tga", tga }, { "tex\\cloth.png", "" } }));
	REQUIRE(r.files.size() == 3);
	CHECK(r.files[0].name == "Face.png");
	CHECK(r.files[0].bytes == redPng());
	CHECK(r.files[1].name == "face-2.png");
	CHECK(r.files[2].name == "hair.tga");
	Texture t;
	REQUIRE(decodeImage(r.files[2].bytes.data(), r.files[2].bytes.size(), t));
	CHECK(t.width == 1);

	CHECK(r.refs == std::vector<std::string>{ "tex/cloth.png" });   // 埋め込みは「別のファイル」に入らない
	REQUIRE(r.model.slots.size() == 5);
	const char* expected[] = { "Face.png", "Face.png", "face-2.png", "hair.tga", "tex/cloth.png" };
	for (size_t i = 0; i < 5; ++i) {
		CHECK(r.model.slots[i].baseColorTexture.path == expected[i]);
		CHECK(r.model.slots[i].baseColorTexture.isEmbedded == (i < 4));
		CHECK(r.model.slots[i].baseColor[0] == doctest::Approx(1.0f));   // テクスチャが色の代わりになる
	}
}

TEST_CASE("埋め込まれた画像: FBX の使えない画像は警告し、テクスチャなしにする")
{
	const Imported r = importBytes("psd.fbx", fbxWithImages({ { "tex\\skin.psd", "OEJQUwABAAA=" } }));
	CHECK(r.files.empty());
	CHECK(r.refs.empty());
	CHECK_FALSE(r.model.slots[0].baseColorTexture.used());
	CHECK(hasWarning(r.diag, "skin"));
	CHECK(hasWarning(r.diag, "PSD"));
	CHECK(r.model.slots[0].baseColor[0] == doctest::Approx(0.2f));
}
