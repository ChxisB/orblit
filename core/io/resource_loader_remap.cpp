/**************************************************************************/
/*  resource_loader_remap.cpp                                             */

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/string/print_string.h"
#include "core/string/translation_system.h"
#include "core/variant/variant_parser.h"

HashMap<String, Vector<String>> ResourceLoader::translation_remaps;
SelfList<Resource>::List ResourceLoader::remapped_list;

namespace {

constexpr const char *TRANSLATION_REMAPS_SETTING = "internationalization/locale/translation_remaps";

// Entries read like "res://path-de.png:de". The closest locale wins, and the later one on a tie.
String pick_translation(const Vector<String> &in_entries, const String &in_locale, const String &in_fallback) {
	String picked = in_fallback;
	int best_score = 0;
	for (const String &entry : in_entries) {
		const int split = entry.rfind_char(':');
		if (split == -1) {
			continue;
		}
		const int score = TranslationSystem::get_singleton()->compare_locales(in_locale, entry.substr(split + 1).strip_edges());
		if (score <= 0 || score < best_score) {
			continue;
		}
		picked = entry.left(split);
		best_score = score;
		if (score == 10) {
			break; // Nothing beats an exact match.
		}
	}
	return picked;
}

// A .remap file sends readers elsewhere, as exports do for text resources turned binary.
String follow_remap_file(const String &in_path, const String &in_requested) {
	// There is usually no such file, and asking is cheaper than failing to open one.
	if (!FileAccess::exists(in_path + ".remap")) {
		return in_path;
	}
	Error err;
	const Ref<FileAccess> file = FileAccess::open(in_path + ".remap", FileAccess::READ, &err);
	if (file.is_null()) {
		return in_path;
	}

	VariantParser::StreamFile stream;
	stream.f = file;
	int lines = 0;
	String error_text;
	while (true) {
		String assign;
		Variant value;
		VariantParser::Tag next_tag;
		err = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			return in_path;
		}
		if (err != OK) {
			PRINT_ERROR(vformat("Parse error: %s.remap:%d error: %s.", in_requested, lines, error_text));
			return in_path;
		}
		if (assign == "path") {
			return value;
		}
		if (next_tag.name != "remap") {
			return in_path;
		}
	}
}

} // namespace

String ResourceLoader::_path_remap(const String &in_path, bool *out_translation_remapped) {
	String new_path = in_path;
	if (translation_remaps.has(in_path)) {
		const String locale = TranslationSystem::get_singleton()->get_locale();
		RETURN_VALUE_IF_MSG(locale.length() < 2, in_path, vformat("Could not remap path '%s' for translation as configured locale '%s' is invalid.", in_path, locale));

		new_path = pick_translation(translation_remaps[in_path], locale, in_path);
		if (out_translation_remapped) {
			*out_translation_remapped = true;
		}

		const bool present = FileAccess::exists(new_path + ".import") || FileAccess::exists(new_path + ".remap") || FileAccess::exists(new_path);
		if (!present) {
			PRINT_WARNING(vformat("Translation remap '%s' does not exist. Falling back to '%s'.", new_path, in_path));
			new_path = in_path;
		}
	}

	// A translated file can have a stand-in of its own, so this comes second.
	return follow_remap_file(ResourceUID::ensure_path(new_path), in_path);
}

String ResourceLoader::path_remap(const String &in_path) {
	return _path_remap(in_path);
}

String ResourceLoader::import_remap(const String &in_path) {
	ResourceFormatImporter *importer = ResourceFormatImporter::get_singleton();
	return importer->recognize_path(in_path) ? importer->get_internal_resource_path(in_path) : in_path;
}

void ResourceLoader::load_translation_remaps() {
	if (!ProjectSettings::get_singleton()->has_setting(TRANSLATION_REMAPS_SETTING)) {
		return;
	}

	const Dictionary remaps = GET_PROJECT_SETTING(TRANSLATION_REMAPS_SETTING);
	for (const KeyValue<Variant, Variant> &entry : remaps) {
		const Array languages = entry.value;
		Vector<String> paths;
		paths.resize(languages.size());
		for (int i = 0; i < languages.size(); i++) {
			paths.write[i] = languages[i];
		}
		translation_remaps[String(entry.key)] = paths;
	}
}

void ResourceLoader::reload_translation_remaps() {
	// Collected first, because reloading takes the cache lock itself.
	LocalVector<Resource *> remapped;
	{
		MutexLock lock(ResourceCache::lock);
		for (Resource &resource : remapped_list) {
			remapped.push_back(&resource);
		}
	}
	for (Resource *resource : remapped) {
		resource->reload_from_file();
	}
}

void ResourceLoader::clear_translation_remaps() {
	translation_remaps.clear();
	while (SelfList<Resource> *first = remapped_list.first()) {
		remapped_list.remove(first);
	}
}
