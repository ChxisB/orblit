/**************************************************************************/
/*  connections_dock_tree.cpp                                             */

#include "core/containers/hash_set.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/connection_rules.h"
#include "editor/scene/connections_dock.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"

struct ConnectionsDock::SignalSection {
	String class_name;
	String doc_class_name;
	Ref<Texture2D> class_icon;
	List<MethodInfo> signals;
};

struct ConnectionsDock::ListState {
	Object *object = nullptr;
	String reselect; // Row text of the selection to restore, cleared once found.
	Ref<Font> symbol_font; // Null for the default font.
};

// A class without a documentation page gets no tooltip target.
static String _connections_doc_name(const String &in_name) {
	return EditorHelp::get_doc_data()->class_list.find(in_name) ? in_name : String();
}

// The signals a script declares itself, without those of the scripts it extends.
static List<MethodInfo> _own_script_signals(const Ref<Script> &in_script) {
	List<MethodInfo> all;
	in_script->get_script_signal_list(&all);
	const Ref<Script> base = in_script->get_base_script();
	if (base.is_null()) {
		return all;
	}

	List<MethodInfo> inherited;
	base->get_script_signal_list(&inherited);
	HashSet<String> inherited_names;
	for (const MethodInfo &signal : inherited) {
		inherited_names.insert(signal.name);
	}
	List<MethodInfo> own;
	for (const MethodInfo &signal : all) {
		if (!inherited_names.has(signal.name)) {
			own.push_back(signal);
		}
	}
	return own;
}

// Underscored native signals are private, so they stay out of the list.
static List<MethodInfo> _public_native_signals(const StringName &in_class) {
	List<MethodInfo> declared;
	ClassRegistry::get_signal_list(in_class, &declared, true);
	List<MethodInfo> shown;
	for (const MethodInfo &signal : declared) {
		if (!signal.name.is_empty() && signal.name[0] != '_') {
			shown.push_back(signal);
		}
	}
	return shown;
}

ConnectionsDock::SignalSection ConnectionsDock::_script_section(const Ref<Script> &in_script, const StringName &in_native_class) const {
	const String path = in_script->get_path();
	const String global_name = in_script->get_global_name();

	SignalSection section;
	section.class_name = global_name.is_empty() ? path.get_file() : global_name;
	section.doc_class_name = _connections_doc_name(global_name.is_empty() ? path.trim_prefix("res://").quote() : global_name);
	section.class_icon = EditorNode::get_editor_data().get_script_icon(path);
	if (section.class_icon.is_null() && has_theme_icon(in_native_class, EditorStringName(EditorIcons))) {
		section.class_icon = get_editor_theme_icon(in_native_class);
	}
	section.signals = _own_script_signals(in_script);
	return section;
}

ConnectionsDock::SignalSection ConnectionsDock::_native_section(const StringName &in_native_class) const {
	SignalSection section;
	section.class_name = in_native_class;
	section.doc_class_name = _connections_doc_name(in_native_class);
	if (has_theme_icon(in_native_class, EditorStringName(EditorIcons))) {
		section.class_icon = get_editor_theme_icon(in_native_class);
	}
	section.signals = _public_native_signals(in_native_class);
	return section;
}

TreeItem *ConnectionsDock::_add_section(TreeItem *in_root, const SignalSection &in_section) {
	TreeItem *item = tree->create_item(in_root);
	item->set_text(0, in_section.class_name);
	// `EditorHelpBit` reads tooltips split by `|`.
	item->set_tooltip_text(0, "class|" + in_section.doc_class_name + "|");
	item->set_icon(0, in_section.class_icon.is_valid() ? in_section.class_icon : get_editor_theme_icon(CACHED_NAME("Object")));
	item->set_selectable(0, false);
	item->set_editable(0, false);
	item->set_custom_bg_color(0, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));
	item->set_custom_stylebox(0, get_theme_stylebox(CACHED_NAME("prop_subsection_stylebox"), EditorStringName(Editor)));
	item->set_metadata(0, in_section.doc_class_name);
	return item;
}

// A class with no signals gets no header. A filtered out one keeps it.
void ConnectionsDock::_fill_section(TreeItem *in_root, SignalSection &r_section, ListState &r_state) {
	if (r_section.signals.is_empty()) {
		return;
	}
	r_section.signals.sort();
	TreeItem *section_item = _add_section(in_root, r_section);

	const String filter = search_box->get_text();
	for (const MethodInfo &signal : r_section.signals) {
		if (filter.is_subsequence_ofn(signal.name)) {
			_add_signal(section_item, signal, r_section.doc_class_name, r_state);
		}
	}
}

void ConnectionsDock::_add_signal(TreeItem *in_section_item, const MethodInfo &in_signal, const String &in_doc_class_name, ListState &r_state) {
	const StringName signal_name = in_signal.name;
	PackedStringArray arguments;
	const String row_text = connection_rules::signature(in_signal, &arguments);

	TreeItem *item = tree->create_item(in_section_item);
	item->set_text(0, row_text);
	if (r_state.symbol_font.is_valid()) {
		item->set_custom_font(0, r_state.symbol_font);
	}
	if (row_text == r_state.reselect) {
		item->select(0);
		r_state.reselect = "";
	}

	Dictionary info;
	info["class"] = in_doc_class_name;
	info["name"] = signal_name;
	info["args"] = arguments;
	item->set_metadata(0, info);
	item->set_icon(0, get_editor_theme_icon(CACHED_NAME("Signal")));
	item->set_tooltip_text(0, "signal|" + in_doc_class_name + "|" + String(signal_name));

	_add_connections(item, signal_name, r_state);
}

// Only connections saved with the scene are listed.
void ConnectionsDock::_add_connections(TreeItem *in_signal_item, const StringName &in_signal_name, const ListState &in_state) {
	List<Object::Connection> signal_links;
	in_state.object->get_signal_connection_list(in_signal_name, &signal_links);
	for (const Object::Connection &connection : signal_links) {
		if (connection.flags & CONNECT_PERSIST) {
			_add_connection(in_signal_item, connection, in_state);
		}
	}
}

void ConnectionsDock::_add_connection(TreeItem *in_signal_item, const Object::Connection &in_connection, const ListState &in_state) {
	const SignalConnectionData connection_data = in_connection;
	const Entity *source = Object::cast_to<Entity>(in_state.object);
	const Entity *target = Object::cast_to<Entity>(connection_data.target);
	// Rows name the target by its path from the source, which a resource source does not have.
	if (!source || !target) {
		return;
	}

	TreeItem *item = tree->create_item(in_signal_item);
	item->set_text(0, connection_rules::connection_label(String(source->get_path_to(target)), connection_data));
	item->set_metadata(0, in_connection);
	item->set_icon(0, get_editor_theme_icon(CACHED_NAME("Slot")));
	if (in_state.symbol_font.is_valid()) {
		item->set_custom_font(0, in_state.symbol_font);
	}
	if (_is_inherited(in_connection)) {
		item->set_custom_color(0, get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
		item->set_meta("_inherited_connection", true);
	}
}

void ConnectionsDock::update_tree() {
	ListState state;
	if (tree->is_anything_selected()) {
		state.reselect = tree->get_selected()->get_text(0);
	}
	tree->clear();

	state.object = _get_selected_object();
	if (!state.object) {
		return;
	}
	const bool use_monospace = GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	if (use_monospace) {
		state.symbol_font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	}

	TreeItem *root = tree->create_item();
	StringName native_class = state.object->get_class();
	Ref<Script> script = state.object->get_script();
	// Scripts come first, from the most derived down, then the native classes.
	while (native_class != StringName()) {
		SignalSection section;
		if (script.is_valid()) {
			section = _script_section(script, native_class);
			script = script->get_base_script();
		} else {
			section = _native_section(native_class);
			native_class = ClassRegistry::get_parent_class(native_class);
		}
		_fill_section(root, section, state);
	}

	// Nothing is picked yet, so there is nothing to connect.
	connect_button->set_text(TTRC("Connect..."));
	connect_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Instance")));
	connect_button->set_disabled(true);
}
