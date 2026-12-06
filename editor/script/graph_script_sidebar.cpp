/**************************************************************************/
/*  graph_script_sidebar.cpp                                              */

#include "graph_script_sidebar.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/tree.h"

namespace {

// The type choices of a variable, in the order of Variant::Type.
String _get_type_choices() {
	PackedStringArray names;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		names.push_back(Variant::get_type_name(Variant::Type(i)));
	}
	return String(",").join(names);
}

} // namespace

TreeItem *GraphScriptSidebar::_add_group(const String &in_title, Group in_group_arg) {
	TreeItem *heading = tree->create_item(tree->get_root());
	heading->set_text(NAME, in_title);
	heading->set_metadata(NAME, int(in_group_arg));
	heading->set_selectable(NAME, false);
	heading->add_button(NAME, get_editor_theme_icon(CACHED_NAME("Add")), ADD, false, TTR("Add"));
	return heading;
}

void GraphScriptSidebar::_add_function_items(TreeItem *in_group_arg) {
	const Array functions = document["functions"];
	for (const Variant &entry : functions) {
		const String name = Dictionary(entry).get("name", String());
		TreeItem *item = tree->create_item(in_group_arg);
		item->set_text(NAME, name);
		item->set_metadata(NAME, name);
		item->set_editable(NAME, true);
		item->add_button(NAME, get_editor_theme_icon(CACHED_NAME("Remove")), REMOVE, false, TTR("Remove"));
		if (name == picked_function) {
			item->select(NAME);
		}
	}
}

void GraphScriptSidebar::_add_variable_items(TreeItem *in_group_arg) {
	const Array variables = document["variables"];
	for (const Variant &entry : variables) {
		const Dictionary variable = entry;
		const String name = variable["name"];
		TreeItem *item = tree->create_item(in_group_arg);
		item->set_text(NAME, name);
		item->set_metadata(NAME, name);
		item->set_cell_mode(TYPE, TreeItem::CELL_MODE_RANGE);
		item->set_text(TYPE, _get_type_choices());
		item->set_range(TYPE, variable["type"]);
		item->set_text(DEFAULT, variable["default"]);
		item->set_cell_mode(EXPORT, TreeItem::CELL_MODE_CHECK);
		item->set_checked(EXPORT, variable["exported"]);
		item->set_tooltip_text(EXPORT, TTR("Show in the Inspector"));
		for (int column = 0; column < COLUMN_COUNT; column++) {
			item->set_editable(column, true);
		}
		item->add_button(NAME, get_editor_theme_icon(CACHED_NAME("Remove")), REMOVE, false, TTR("Remove"));
	}
}

void GraphScriptSidebar::_add_signal_items(TreeItem *in_group_arg) {
	const Array signals = document["signals"];
	for (const Variant &entry : signals) {
		const String name = Dictionary(entry).get("name", String());
		TreeItem *item = tree->create_item(in_group_arg);
		item->set_text(NAME, name);
		item->set_metadata(NAME, name);
		item->set_editable(NAME, true);
		item->add_button(NAME, get_editor_theme_icon(CACHED_NAME("Remove")), REMOVE, false, TTR("Remove"));
	}
}

void GraphScriptSidebar::_fill() {
	tree->clear();
	tree->create_item();
	_add_function_items(_add_group(TTR("Functions"), FUNCTIONS));
	_add_variable_items(_add_group(TTR("Variables"), VARIABLES));
	_add_signal_items(_add_group(TTR("Signals"), SIGNALS));
}

String GraphScriptSidebar::_make_unique_name(const TreeItem *in_group_arg, const String &in_base) const {
	HashSet<String> taken;
	for (const TreeItem *child = in_group_arg->get_first_child(); child; child = child->get_next()) {
		taken.insert(child->get_text(NAME));
	}
	String name = in_base;
	for (int number = 2; taken.has(name); number++) {
		name = vformat("%s%d", in_base, number);
	}
	return name;
}

void GraphScriptSidebar::_add_to(const TreeItem *in_group_arg) {
	switch (Group(int(in_group_arg->get_metadata(NAME)))) {
		case FUNCTIONS:
			on_edit.call("add_function", Array{ _make_unique_name(in_group_arg, "function") });
			break;
		case VARIABLES:
			on_edit.call("add_variable", Array{ _make_unique_name(in_group_arg, "variable"), int(Variant::INT) });
			break;
		case SIGNALS:
			on_edit.call("add_signal", Array{ _make_unique_name(in_group_arg, "signal") });
			break;
	}
}

void GraphScriptSidebar::_on_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, int in_mouse_button) {
	if (in_id_arg == ADD) {
		_add_to(in_item);
		return;
	}
	static const char *const REMOVERS[] = { "remove_function", "remove_variable", "remove_signal" };
	on_edit.call(REMOVERS[int(in_item->get_parent()->get_metadata(NAME))], Array{ in_item->get_metadata(NAME) });
}

void GraphScriptSidebar::_on_variable_edited(const TreeItem *in_item, const String &in_name_arg) {
	switch (tree->get_edited_column()) {
		case NAME:
			on_edit.call("rename_variable", Array{ in_name_arg, in_item->get_text(NAME) });
			break;
		case TYPE:
			on_edit.call("set_variable_type", Array{ in_name_arg, int(in_item->get_range(TYPE)) });
			break;
		case DEFAULT:
			on_edit.call("set_variable_default", Array{ in_name_arg, in_item->get_text(DEFAULT) });
			break;
		case EXPORT:
			on_edit.call("set_variable_exported", Array{ in_name_arg, in_item->is_checked(EXPORT) });
			break;
	}
}

void GraphScriptSidebar::_on_item_edited() {
	const TreeItem *item = tree->get_edited();
	const String name = item->get_metadata(NAME);
	switch (Group(int(item->get_parent()->get_metadata(NAME)))) {
		case FUNCTIONS:
			on_edit.call("rename_function", Array{ name, item->get_text(NAME) });
			break;
		case VARIABLES:
			_on_variable_edited(item, name);
			break;
		case SIGNALS:
			on_edit.call("rename_signal", Array{ name, item->get_text(NAME) });
			break;
	}
}

void GraphScriptSidebar::_on_item_selected() {
	const TreeItem *item = tree->get_selected();
	if (item && Group(int(item->get_parent()->get_metadata(NAME))) == FUNCTIONS) {
		on_function_picked.call(item->get_metadata(NAME));
	}
}

void GraphScriptSidebar::_notification(int in_what) {
	// The icons come from the editor theme, which a sidebar outside the tree does not have yet.
	if (in_what == NOTIFICATION_THEME_CHANGED && !document.is_empty()) {
		_fill();
	}
}

void GraphScriptSidebar::show_document(const Dictionary &in_document, const String &in_function) {
	document = in_document;
	picked_function = in_function;
	_fill();
}

GraphScriptSidebar::GraphScriptSidebar(const Callable &in_on_edit, const Callable &in_on_function_picked) {
	on_edit = in_on_edit;
	on_function_picked = in_on_function_picked;

	tree = heap_new(Tree);
	tree->set_columns(COLUMN_COUNT);
	tree->set_hide_root(true);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->set_column_expand(NAME, true);
	// The name takes what the other columns leave, so a long name is cut and the value columns stay whole.
	const int widths[COLUMN_COUNT] = { 0, 60, 44, 28 };
	for (const Column column : { TYPE, DEFAULT, EXPORT }) {
		tree->set_column_expand(column, false);
		tree->set_column_custom_minimum_width(column, widths[column] * EDSCALE);
	}
	tree->connect(CACHED_NAME("button_clicked"), member_callable(this, &GraphScriptSidebar::_on_button_clicked));
	tree->connect(CACHED_NAME("item_edited"), member_callable(this, &GraphScriptSidebar::_on_item_edited));
	tree->connect(CACHED_NAME("item_selected"), member_callable(this, &GraphScriptSidebar::_on_item_selected));
	add_child(tree);
}
