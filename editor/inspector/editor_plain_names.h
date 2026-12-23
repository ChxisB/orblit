/**************************************************************************/
/*  editor_plain_names.h                                                  */

#pragma once

#include "core/containers/span.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

// Plain words for settings and headings whose engine names do not say what they
// do. Only the editor shows them. Scripts keep the engine's names.
class EditorPlainNames final {
public:
	struct PropertyRow {
		const char *class_name;
		const char *property;
		const char *name;
		// One line under the control, for a setting a name cannot explain.
		const char *note = "";
	};

	struct GroupRow {
		const char *class_name;
		const char *group;
		const char *name;
	};

	// All are empty when the engine's name is clear as it is. The class is the
	// one that declares the setting or heading.
	static String get_property_name(const StringName &in_class, const String &in_property);
	static String get_property_note(const StringName &in_class, const String &in_property);
	static Span<PropertyRow> get_property_rows();
	static String get_group_name(const StringName &in_class, const String &in_group);
	static Span<GroupRow> get_group_rows();

	// For one whole part of a settings path, such as "spatial_render". The path
	// is the whole setting, or empty.
	static String get_segment_name(const String &in_segment, const String &in_path);
};
