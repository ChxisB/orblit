/**************************************************************************/
/*  template_generator.cpp                                                */

#include "template_generator.h"

#include "core/config/project_settings.h"
#include "editor/translations/editor_translation.h"
#include "editor/translations/editor_translation_parser.h"

TranslationTemplateGenerator::MessageMap TranslationTemplateGenerator::parse(const Vector<String> &in_sources, bool in_add_builtin, bool in_add_title) const {
	Vector<Vector<String>> raw;

	for (const String &path : in_sources) {
		Vector<Vector<String>> parsed_from_file;

		const String &extension = path.get_extension();
		CONTINUE_IF_MSG(!EditorTranslationParser::get_singleton()->can_parse(extension), vformat("Cannot parse file '%s': unrecognized file extension. Skipping.", path));

		EditorTranslationParser::get_singleton()->get_parser(extension)->parse_file(path, &parsed_from_file);

		for (const Vector<String> &entry : parsed_from_file) {
			CONTINUE_IF(entry.is_empty());
			if (entry[0].is_empty()) {
				continue;
			}

			const String &msgctxt = (entry.size() > 1) ? entry[1] : String();
			const String &msgid_plural = (entry.size() > 2) ? entry[2] : String();
			const String &comment = (entry.size() > 3) ? entry[3] : String();
			const int source_line = (entry.size() > 4) ? entry[4].to_int() : 0;
			const String &location = source_line > 0 ? vformat("%s:%d", path, source_line) : path;

			raw.push_back({ entry[0], msgctxt, msgid_plural, comment, location });
		}
	}

	if (in_add_builtin) {
		for (const Vector<String> &extractable_msgids : get_extractable_message_list()) {
			raw.push_back({ extractable_msgids[0], extractable_msgids[1], extractable_msgids[2], String(), String() });
		}
	}

	if (in_add_title && GET_PROJECT_SETTING("application/config/name_localized").operator Dictionary().is_empty()) {
		const String &project_name = GET_PROJECT_SETTING("application/config/name");
		if (!project_name.is_empty()) {
			raw.push_back({ project_name, String(), String(), String(), String() });
		}
	}

	EditorTranslationParser::get_singleton()->customize_strings(raw);

	MessageMap result;
	for (Vector<String> &entry : raw) {
		entry.resize(5); // Ensure size, in case the strings were customized.

		const String &msgid = entry[0];
		const String &msgctxt = entry[1];
		const String &plural = entry[2];
		const String &comment = entry[3];
		const String &location = entry[4];

		const Translation::MessageKey key = { msgctxt, msgid };
		MessageData &mdata = result[key];
		if (!mdata.plural.is_empty() && !plural.is_empty() && mdata.plural != plural) {
			PRINT_WARNING(vformat(R"(Skipping different plural definitions for msgid "%s" msgctxt "%s": "%s" and "%s")", msgid, msgctxt, mdata.plural, plural));
			continue;
		}
		mdata.plural = plural;
		if (!location.is_empty()) {
			mdata.locations.insert(location);
		}
		if (!comment.is_empty()) {
			mdata.comments.insert(comment);
		}
	}
	return result;
}

void TranslationTemplateGenerator::generate(const String &in_file) {
	const Vector<String> files = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	const bool add_builtin = GET_PROJECT_SETTING("internationalization/locale/translation_add_builtin_strings_to_pot");
	const bool add_title = GET_PROJECT_SETTING("internationalization/locale/translation_add_project_title_to_translation_template");

	const MessageMap &map = parse(files, add_builtin, add_title);
	if (map.is_empty()) {
		PRINT_EDITOR_WARNING(TTR("No translatable strings found."));
		return;
	}

	Error err;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
	RETURN_IF_MSG(err != OK, "Failed to open " + in_file);

	const String ext = in_file.get_extension().to_lower();
	if (ext == "pot") {
		_write_to_pot(file, map);
	} else if (ext == "csv") {
		_write_to_csv(file, map);
	} else {
		RETURN_AFTER_ERROR_MSG("Unrecognized translation template file extension: " + ext);
	}
}

static void _write_pot_field(Ref<FileAccess> in_file, const String &in_name_arg, const String &in_value) {
	in_file->store_string(in_name_arg + " ");

	if (in_value.is_empty()) {
		in_file->store_line("\"\"");
		return;
	}

	const Vector<String> lines = in_value.split("\n");
	ASSERT_IN_DEV_BUILD(lines.size() > 0);

	const String &last_line = lines[lines.size() - 1];
	const int pot_line_count = last_line.is_empty() ? lines.size() - 1 : lines.size();

	if (pot_line_count > 1) {
		in_file->store_line("\"\"");
	}

	for (int i = 0; i < lines.size() - 1; i++) {
		in_file->store_line((lines[i] + "\n").json_escape().quote());
	}
	if (!last_line.is_empty()) {
		in_file->store_line(last_line.json_escape().quote());
	}
}

void TranslationTemplateGenerator::_write_to_pot(Ref<FileAccess> in_file, const MessageMap &in_map) const {
	const String project_name = GET_PROJECT_SETTING("application/config/name").operator String().replace("\n", "\\n");
	const Vector<String> files = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	String extracted_files;
	for (const String &file : files) {
		extracted_files += "# " + file.replace("\n", "\\n") + "\n";
	}
	const String header =
			"# LANGUAGE translation for " + project_name + " for the following files:\n" +
			extracted_files +
			"#\n"
			"# FIRST AUTHOR <EMAIL@ADDRESS>, YEAR.\n"
			"#\n"
			"#, fuzzy\n"
			"msgid \"\"\n"
			"msgstr \"\"\n"
			"\"Project-Id-Version: " +
			project_name +
			"\\n\"\n"
			"\"MIME-Version: 1.0\\n\"\n"
			"\"Content-Type: text/plain; charset=UTF-8\\n\"\n"
			"\"Content-Transfer-Encoding: 8-bit\\n\"\n";
	in_file->store_string(header);

	for (const KeyValue<Translation::MessageKey, MessageData> &E : in_map) {
		// Put the blank line at the start, to avoid a double at the end when closing the file.
		in_file->store_line("");

		// Write comments.
		bool is_first_comment = true;
		for (const String &comment : E.value.comments) {
			if (is_first_comment) {
				in_file->store_line("#. TRANSLATORS: " + comment.replace("\n", "\n#. "));
			} else {
				in_file->store_line("#. " + comment.replace("\n", "\n#. "));
			}
			is_first_comment = false;
		}

		// Write file locations.
		for (const String &location : E.value.locations) {
			in_file->store_line("#: " + location.trim_prefix("res://").replace("\n", "\\n"));
		}

		// Write context.
		const String msgctxt = E.key.msgctxt;
		if (!msgctxt.is_empty()) {
			in_file->store_line("msgctxt " + msgctxt.json_escape().quote());
		}

		// Write msgid.
		_write_pot_field(in_file, "msgid", E.key.msgid);

		// Write msgid_plural.
		if (E.value.plural.is_empty()) {
			in_file->store_line("msgstr \"\"");
		} else {
			_write_pot_field(in_file, "msgid_plural", E.value.plural);
			in_file->store_line("msgstr[0] \"\"");
			in_file->store_line("msgstr[1] \"\"");
		}
	}
}

static String _join_strings(const HashSet<String> &in_strings) {
	String result;
	bool is_first = true;
	for (const String &s : in_strings) {
		if (!is_first) {
			result += '\n';
		}
		result += s;
		is_first = false;
	}
	return result;
}

void TranslationTemplateGenerator::_write_to_csv(Ref<FileAccess> in_file, const MessageMap &in_map) const {
	// Avoid adding unnecessary columns.
	bool context_used = false;
	bool plural_used = false;
	bool comments_used = false;
	bool locations_used = false;
	{
		for (const KeyValue<Translation::MessageKey, MessageData> &E : in_map) {
			if (!context_used && !E.key.msgctxt.is_empty()) {
				context_used = true;
			}
			if (!plural_used && !E.value.plural.is_empty()) {
				plural_used = true;
			}
			if (!comments_used && !E.value.comments.is_empty()) {
				comments_used = true;
			}
			if (!locations_used && !E.value.locations.is_empty()) {
				locations_used = true;
			}
		}
	}

	Vector<String> header = { "key" };
	if (context_used) {
		header.push_back("?context");
	}
	if (plural_used) {
		header.push_back("?plural");
	}
	if (comments_used) {
		header.push_back("_comments");
	}
	if (locations_used) {
		header.push_back("_locations");
	}
	in_file->store_csv_line(header);

	for (const KeyValue<Translation::MessageKey, MessageData> &E : in_map) {
		Vector<String> line = { E.key.msgid };
		if (context_used) {
			line.push_back(E.key.msgctxt);
		}
		if (plural_used) {
			line.push_back(E.value.plural);
		}
		if (comments_used) {
			line.push_back(_join_strings(E.value.comments));
		}
		if (locations_used) {
			line.push_back(_join_strings(E.value.locations));
		}
		in_file->store_csv_line(line);
	}
}

TranslationTemplateGenerator *TranslationTemplateGenerator::get_singleton() {
	if (!singleton) {
		singleton = heap_new(TranslationTemplateGenerator);
	}
	return singleton;
}

TranslationTemplateGenerator::~TranslationTemplateGenerator() {
	heap_delete(singleton);
	singleton = nullptr;
}
