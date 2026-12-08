/**************************************************************************/
/*  graph_script_sidebar.cpp                                              */

#include "graph_script_sidebar.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/script/graph_name_list.h"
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

// The classes the inspector has a picker for: entities, which a drag from the scene sets, and resources.
PackedStringArray _get_class_choices() {
	PackedStringArray names;
	for (const char *base : { "Entity", "Resource" }) {
		names.push_back(base);
		LocalVector<StringName> classes;
		ClassRegistry::get_inheriters_from_class(base, classes);
		for (const StringName &name : classes) {
			names.push_back(name);
		}
	}
	names.sort();
	return names;
}

bool _is_class_hint(int in_hint) {
	return in_hint == PROPERTY_HINT_ENTITY_TYPE || in_hint == PROPERTY_HINT_RESOURCE_TYPE;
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
		_add_class_cell(item, variable);
	}
}

// Only an Object variable has a class. A click on the cell opens the list, and the button clears it.
void GraphScriptSidebar::_add_class_cell(TreeItem *in_item, const Dictionary &in_variable) {
	if (int(in_variable["type"]) != Variant::OBJECT) {
		in_item->set_editable(CLASS, false);
		return;
	}
	const bool has_class = _is_class_hint(int(in_variable.get("hint", int(PROPERTY_HINT_NONE))));
	in_item->set_cell_mode(CLASS, TreeItem::CELL_MODE_CUSTOM);
	in_item->set_text(CLASS, has_class ? String(in_variable.get("hint_string", String())) : TTR("Any"));
	in_item->set_tooltip_text(CLASS, TTR("Pick a class"));
	if (has_class) {
		in_item->add_button(CLASS, get_editor_theme_icon(CACHED_NAME("Clear")), CLEAR_CLASS, false, TTR("Clear the class"));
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
	static const char *const REMOVERS[] = { "remove_function", "remove_variable", "remove_signal" };
	switch (ButtonId(in_id_arg)) {
		case ADD:
			_add_to(in_item);
			break;
		case REMOVE:
			on_edit.call(REMOVERS[int(in_item->get_parent()->get_metadata(NAME))], Array{ in_item->get_metadata(NAME) });
			break;
		case CLEAR_CLASS:
			on_edit.call("set_variable_hint", Array{ in_item->get_metadata(NAME), int(PROPERTY_HINT_NONE), String() });
			break;
	}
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

void GraphScriptSidebar::_on_class_cell_clicked() {
	const Rect2 cell = tree->get_custom_popup_rect();
	// The cell is placed on the canvas, and the list is placed on the screen.
	const Point2 below = tree->get_screen_position() + cell.position - tree->get_global_position() + Vector2(0, cell.size.y);
	const String variable = tree->get_edited()->get_metadata(NAME);
	class_list->show_names(_get_class_choices(), below, member_callable(this, &GraphScriptSidebar::_on_class_picked).bind(variable));
}

// An entity class lets the inspector take a drag from the scene. Any other class in the list is a resource.
void GraphScriptSidebar::_on_class_picked(const String &in_class, const String &in_variable) {
	const int hint = ClassRegistry::is_parent_class(in_class, "Entity") ? PROPERTY_HINT_ENTITY_TYPE : PROPERTY_HINT_RESOURCE_TYPE;
	on_edit.call("set_variable_hint", Array{ in_variable, hint, in_class });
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
	const int widths[COLUMN_COUNT] = { 0, 60, 60, 44, 28 };
	for (const Column column : { TYPE, CLASS, DEFAULT, EXPORT }) {
		tree->set_column_expand(column, false);
		tree->set_column_custom_minimum_width(column, widths[column] * EDSCALE);
	}
	tree->connect(CACHED_NAME("button_clicked"), member_callable(this, &GraphScriptSidebar::_on_button_clicked));
	tree->connect(CACHED_NAME("item_edited"), member_callable(this, &GraphScriptSidebar::_on_item_edited));
	tree->connect(CACHED_NAME("item_selected"), member_callable(this, &GraphScriptSidebar::_on_item_selected));
	tree->connect(CACHED_NAME("custom_popup_edited"), member_callable(this, &GraphScriptSidebar::_on_class_cell_clicked).unbind(1));
	add_child(tree);
	class_list = heap_new(GraphNameList);
	add_child(class_list);
}
