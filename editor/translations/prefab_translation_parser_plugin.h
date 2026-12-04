/**************************************************************************/
/*  prefab_translation_parser_plugin.h                                    */

#pragma once

#include "editor/translations/editor_translation_parser.h"

class PrefabEditorTranslationParserPlugin : public EditorTranslationParserPlugin {
	ORBLIT_CLASS(PrefabEditorTranslationParserPlugin, EditorTranslationParserPlugin);

	// Scene Entity's properties that contain translation strings.
	HashSet<String> lookup_properties;
	// Properties from specific Nodes that should be ignored.
	HashMap<String, Vector<String>> exception_list;

public:
	virtual Error parse_file(const String &in_path, Vector<Vector<String>> *out_translations) override;
	bool match_property(const String &in_property_name, const String &in_node_type);
	virtual void get_recognized_extensions(List<String> *out_extensions) const override;

	PrefabEditorTranslationParserPlugin();
};
