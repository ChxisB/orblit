/**************************************************************************/
/*  stage_rules.h                                                         */

#pragma once

#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

class Entity;

// What the scene tree decides about an entity without any widget: its filter terms and the text of
// its row buttons.
namespace stage_rules {

// A filter word of the shape "parameter:argument". The parameter is empty for a plain word.
struct FilterTerm {
	String parameter;
	String argument;
};

[[nodiscard]] FilterTerm parse_filter_term(const String &in_term);

// The term is lower case. It can match a class of the entity or the global name of a script.
[[nodiscard]] bool matches_class_term(const Entity *in_node_arg, const String &in_term);

// The argument is lower case. An empty one matches an entity in any group that was saved.
[[nodiscard]] bool matches_group_term(const Entity *in_node_arg, const String &in_argument);

// True when the script of the entity, or one it extends, is the file at this path.
[[nodiscard]] bool has_script_path(const Entity *in_node_arg, const StringName &in_path);

[[nodiscard]] StringName warning_icon_name(int in_count);

// The warnings as a bullet list for a tooltip.
[[nodiscard]] String warning_tooltip_list(const PackedStringArray &in_warnings);

// The warnings as a wrapped bullet list for the dialog.
[[nodiscard]] String warning_dialog_text(const PackedStringArray &in_warnings);

// An editor description, wrapped, with a blank line before it.
[[nodiscard]] String wrapped_description(const String &in_description);

struct LinkSummary {
	String tooltip;
	StringName icon;
	bool opens_groups = false; // With groups only, the button leads to the groups dock.
};

// The tooltip and icon stay empty when the entity has no connection and no group.
[[nodiscard]] LinkSummary summarize_links(const Entity *in_node_arg);

} // namespace stage_rules
