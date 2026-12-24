/**************************************************************************/
/*  stage_rules.cpp                                                       */

#include "editor/scene/stage_rules.h"

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/stage/entity.h"
#include "systems/text/text_system.h"

namespace stage_rules {

// Columns, for both wrapped texts.
static constexpr int STAGE_WRAP_WIDTH = 80;

static PackedStringArray _stage_wrap(const String &in_text) {
	const PackedInt32Array boundaries = TS->string_get_word_breaks(in_text, "", STAGE_WRAP_WIDTH);
	PackedStringArray lines;
	for (int i = 0; i < boundaries.size(); i += 2) {
		lines.append(in_text.substr(boundaries[i], boundaries[i + 1] - boundaries[i]));
	}
	return lines;
}

FilterTerm parse_filter_term(const String &in_term) {
	FilterTerm term;
	if (in_term.contains_char(':')) {
		term.parameter = in_term.get_slicec(':', 0);
		term.argument = in_term.get_slicec(':', 1);
	}
	return term;
}

bool matches_class_term(const Entity *in_node_arg, const String &in_term) {
	if (in_term.is_empty()) {
		return true;
	}

	for (Ref<Script> script = in_node_arg->get_script(); script.is_valid(); script = script->get_base_script()) {
		if (String(script->get_global_name()).to_lower().contains(in_term)) {
			return true;
		}
	}
	// Entity itself is left out, or every entity would match it.
	for (String type = in_node_arg->get_class(); type != "Entity"; type = ClassRegistry::get_parent_class(type)) {
		if (type.to_lower().contains(in_term)) {
			return true;
		}
	}
	return false;
}

bool matches_group_term(const Entity *in_node_arg, const String &in_argument) {
	if (in_argument.is_empty()) {
		return in_node_arg->get_persistent_group_count() != 0;
	}

	List<Entity::GroupInfo> groups;
	in_node_arg->get_groups(&groups);
	for (const Entity::GroupInfo &group : groups) {
		// The engine's own groups are not saved, and users do not see them.
		if (group.persistent && String(group.name).to_lower().contains(in_argument)) {
			return true;
		}
	}
	return false;
}

bool has_script_path(const Entity *in_node_arg, const StringName &in_path) {
	for (Ref<Script> script = in_node_arg->get_script(); script.is_valid(); script = script->get_base_script()) {
		if (script->get_path() == in_path) {
			return true;
		}
	}
	return false;
}

StringName warning_icon_name(int in_count) {
	if (in_count == 1) {
		return CACHED_NAME("NodeWarning");
	}
	// The theme has its own icon for two and for three, then one for any more.
	if (in_count <= 3) {
		return vformat("NodeWarnings%d", in_count);
	}
	return CACHED_NAME("NodeWarnings4Plus");
}

String warning_tooltip_list(const PackedStringArray &in_warnings) {
	const String bullet_point = U"•  ";
	String list;
	for (const String &warning : in_warnings) {
		// Later lines of one warning are indented under its bullet.
		list += "\n\n" + bullet_point + warning.replace("\n", "\n    ");
	}
	if (in_warnings.size() == 1) {
		list.remove_at(0); // One warning needs no blank line above it.
	}
	return list;
}

String warning_dialog_text(const PackedStringArray &in_warnings) {
	const String bullet_point = U"•  ";
	String list;
	for (const String &warning : in_warnings) {
		list += "\n" + bullet_point + warning;
	}
	// Every line is indented and then the bullets are pulled back out. The cut drops the two
	// newlines at the start.
	return String("\n").join(_stage_wrap(list)).indent("    ").replace(U"    •", U"\n•").substr(2);
}

String wrapped_description(const String &in_description) {
	String text = "\n";
	for (const String &line : _stage_wrap(in_description)) {
		text += "\n" + line.rstrip("\n");
	}
	return text;
}

LinkSummary summarize_links(const Entity *in_node_arg) {
	LinkSummary summary;
	const int connections = in_node_arg->get_persistent_signal_connection_count();
	const int group_count = in_node_arg->get_persistent_group_count();
	if (connections < 1 && group_count < 1) {
		return summary;
	}

	if (connections >= 1) {
		const Array count = { connections };
		summary.tooltip = TTRN("Node has one connection.", "Entity has {num} connections.", connections).format(count, "{num}");
		if (group_count >= 1) {
			summary.tooltip += "\n";
		}
	}
	if (group_count >= 1) {
		summary.tooltip += TPL(group_count, TTR("Node is in this group:"), TTR("Node is in the following groups:")) + "\n";
		List<Entity::GroupInfo> groups;
		in_node_arg->get_groups(&groups);
		for (const Entity::GroupInfo &group : groups) {
			if (group.persistent) {
				summary.tooltip += String::utf8("•  ") + String(group.name) + "\n";
			}
		}
	} else {
		summary.tooltip += "\n";
	}

	summary.opens_groups = connections < 1;
	if (summary.opens_groups) {
		summary.icon = CACHED_NAME("Groups");
		summary.tooltip += TTR("Click to show groups dock.");
		return summary;
	}
	summary.icon = group_count >= 1 ? CACHED_NAME("SignalsAndGroups") : CACHED_NAME("Signals");
	summary.tooltip += TTR("Click to show signals dock.");
	return summary;
}

} // namespace stage_rules
