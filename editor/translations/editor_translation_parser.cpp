/**************************************************************************/
/*  editor_translation_parser.cpp                                         */

#include "editor_translation_parser.h"

#include "core/containers/hash_set.h"
#include "core/error/error_macros.h"
#include "core/object/class_registry.h" // IWYU pragma: keep. `ORBLIT_VIRTUAL_BIND` macro.
#include "core/object/script_language.h"

EditorTranslationParser *EditorTranslationParser::singleton = nullptr;

Error EditorTranslationParserPlugin::parse_file(const String &in_path, Vector<Vector<String>> *out_translations) {
	TypedArray<PackedStringArray> ret;

	if (ORBLIT_VIRTUAL_CALL(_parse_file, in_path, ret)) {
		// Copy over entries directly.
		for (const PackedStringArray translation : ret) {
			out_translations->push_back(translation);
		}

		return OK;
	}

	PRINT_ERROR("Custom translation parser plugin's \"_parse_file\" is undefined.");
	return ERR_UNAVAILABLE;
}

void EditorTranslationParserPlugin::get_recognized_extensions(List<String> *out_extensions) const {
	Vector<String> extensions;
	if (ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, extensions)) {
		for (int i = 0; i < extensions.size(); i++) {
			out_extensions->push_back(extensions[i]);
		}
	} else if (!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_customize_strings)) {
		PRINT_ERROR("Custom translation parser plugin's \"func get_recognized_extensions()\" is undefined.");
	}
}

void EditorTranslationParserPlugin::customize_strings(Vector<Vector<String>> &out_strings) const {
	if (!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_customize_strings)) {
		return;
	}

	TypedArray<PackedStringArray> new_strings;
	new_strings.resize(out_strings.size());
	int i = 0;
	for (const PackedStringArray &translation : out_strings) {
		new_strings[i] = translation;
		i++;
	}

	ORBLIT_VIRTUAL_CALL(_customize_strings, new_strings, new_strings);

	out_strings.resize(new_strings.size());
	PackedStringArray *translation_write = out_strings.ptrw();
	i = 0;
	for (const Variant &translation : new_strings) {
		translation_write[i] = translation;
		i++;
	}
}

void EditorTranslationParserPlugin::register_members() {
	ORBLIT_VIRTUAL_BIND(_parse_file, "path");
	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions);
	ORBLIT_VIRTUAL_BIND(_customize_strings, "strings");
}

/////////////////////////

void EditorTranslationParser::get_recognized_extensions(List<String> *out_extensions) const {
	HashSet<String> extensions;
	List<String> temp;
	for (int i = 0; i < standard_parsers.size(); i++) {
		standard_parsers[i]->get_recognized_extensions(&temp);
	}
	for (int i = 0; i < custom_parsers.size(); i++) {
		custom_parsers[i]->get_recognized_extensions(&temp);
	}
	// Remove duplicates.
	for (const String &E : temp) {
		extensions.insert(E);
	}
	for (const String &E : extensions) {
		out_extensions->push_back(E);
	}
}

bool EditorTranslationParser::can_parse(const String &in_extension) const {
	List<String> extensions;
	get_recognized_extensions(&extensions);
	for (const String &extension : extensions) {
		if (in_extension == extension) {
			return true;
		}
	}
	return false;
}

Ref<EditorTranslationParserPlugin> EditorTranslationParser::get_parser(const String &in_extension) const {
	// Consider user-defined parsers first.
	for (int i = 0; i < custom_parsers.size(); i++) {
		List<String> temp;
		custom_parsers[i]->get_recognized_extensions(&temp);
		for (const String &E : temp) {
			if (E == in_extension) {
				return custom_parsers[i];
			}
		}
	}

	for (int i = 0; i < standard_parsers.size(); i++) {
		List<String> temp;
		standard_parsers[i]->get_recognized_extensions(&temp);
		for (const String &E : temp) {
			if (E == in_extension) {
				return standard_parsers[i];
			}
		}
	}

	PRINT_WARNING("No translation parser available for \"" + in_extension + "\" extension.");

	return nullptr;
}

void EditorTranslationParser::customize_strings(Vector<Vector<String>> &out_strings) const {
	for (const Ref<EditorTranslationParserPlugin> &parser : custom_parsers) {
		parser->customize_strings(out_strings);
	}
}

void EditorTranslationParser::add_parser(const Ref<EditorTranslationParserPlugin> &in_parser, ParserType in_type_arg) {
	if (in_type_arg == ParserType::STANDARD) {
		standard_parsers.push_back(in_parser);
	} else if (in_type_arg == ParserType::CUSTOM) {
		custom_parsers.push_back(in_parser);
	}
}

void EditorTranslationParser::remove_parser(const Ref<EditorTranslationParserPlugin> &in_parser, ParserType in_type_arg) {
	if (in_type_arg == ParserType::STANDARD) {
		standard_parsers.erase(in_parser);
	} else if (in_type_arg == ParserType::CUSTOM) {
		custom_parsers.erase(in_parser);
	}
}

void EditorTranslationParser::clean_parsers() {
	standard_parsers.clear();
	custom_parsers.clear();
}

EditorTranslationParser *EditorTranslationParser::get_singleton() {
	if (!singleton) {
		singleton = heap_new(EditorTranslationParser);
	}
	return singleton;
}

EditorTranslationParser::~EditorTranslationParser() {
	heap_delete(singleton);
	singleton = nullptr;
}
