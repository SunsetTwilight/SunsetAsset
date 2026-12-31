// ============================================================
//  src/Meta.cpp
// ============================================================
#include "sunset/asset/Meta.h"
#include "sunset/asset/Text.h"

namespace Sunset::Asset
{
	namespace fs = std::filesystem;

	fs::path metaPathFor(const fs::path& asset)
	{
		fs::path p = asset;
		p += ".meta";
		return p;
	}

	bool isMetaFile(const fs::path& p)
	{
		return p.extension() == ".meta";
	}

	fs::path assetPathForMeta(const fs::path& meta)
	{
		fs::path p = meta;
		if (isMetaFile(p)) {
			p.replace_extension();
		}
		return p;
	}

	Json metaToJson(const AssetMeta& m)
	{
		Json j = { { "version", m.version }, { "id", m.id.toString() }, { "importer", m.importer },
		           { "settings", m.settings.is_object() ? m.settings : Json::object() } };
		if (m.external()) {
			j["source"] = m.source;
		}
		return j;
	}

	bool metaFromJson(const Json& json, AssetMeta& out, Diagnostics& diag)
	{
		const size_t before = diag.errors.size();
		if (!json.is_object()) {
			return diag.error("(root): " + assetText(Msg::ObjectRequired)), false;
		}
		AssetMeta m;
		bool hasId = false;
		for (const auto& [key, v] : json.items()) {
			if (key == "version") {
				if (!v.is_number_integer()) {
					diag.error("version: " + assetText(Msg::IntegerRequired));
				} else if ((m.version = v.get<int>()) > k_MetaVersion) {
					diag.warn("version: " + assetText(Msg::NewerMeta));
				}
			} else if (key == "id") {
				const auto g = v.is_string() ? Guid::parse(v.get<std::string>()) : std::nullopt;
				if (!g || g->isNull()) {
					diag.error("id: " + assetText(Msg::GuidRequired));
				} else {
					m.id = *g;
					hasId = true;
				}
			} else if (key == "importer") {
				if (v.is_string() && !v.get<std::string>().empty()) {
					m.importer = v.get<std::string>();
				} else {
					diag.error("importer: " + assetText(Msg::ImporterRequired));
				}
			} else if (key == "settings") {
				if (v.is_object()) {
					m.settings = v;
				} else {
					diag.error("settings: " + assetText(Msg::ObjectRequired));
				}
			} else if (key == "source") {
				if (v.is_string()) {
					m.source = v.get<std::string>();
				} else if (!v.is_null()) {
					diag.error("source: " + assetText(Msg::StringRequired));
				}
			} else {
				diag.warn(key + ": " + assetText(Msg::UnknownKey));
			}
		}
		if (!hasId && diag.errors.size() == before) {
			diag.error("id: " + assetText(Msg::NotPresent));
		}
		if (m.importer.empty() && diag.errors.size() == before) {
			diag.error("importer: " + assetText(Msg::NotPresent));
		}
		if (diag.errors.size() != before) {
			return false;
		}
		out = std::move(m);
		return true;
	}

	bool readMeta(const fs::path& metaFile, AssetMeta& out, Diagnostics& diag)
	{
		std::string text;
		if (!readFile(metaFile, text)) {
			return diag.error(assetText(Msg::ReadFailedPath, pathToUtf8(metaFile))), false;
		}
		Json json;
		try {
			json = Json::parse(text);
		} catch (const std::exception& e) {
			diag.error(pathToUtf8(metaFile) + ": JSON: " + e.what());
			return false;
		}
		Diagnostics local;
		const bool ok = metaFromJson(json, out, local);
		for (auto& e : local.errors)   { diag.error(pathToUtf8(metaFile) + ": " + e); }
		for (auto& w : local.warnings) { diag.warn(pathToUtf8(metaFile) + ": " + w); }
		return ok;
	}

	bool writeMeta(const fs::path& metaFile, const AssetMeta& meta, std::string* error)
	{
		return writeFileAtomic(metaFile, metaToJson(meta).dump(2) + "\n", error);
	}
} // namespace Sunset::Asset
