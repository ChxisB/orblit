/**************************************************************************/
/*  graph_script_sidebar.cpp                                              */

#include "graph_script_sidebar.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/script/graph_name_list.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"
#include "scene/ui/tree.h"

namespace {

// The types a variable can have, in the order of Variant::Type, so the common ones come first.
PackedStringArray _get_type_choices() {
	PackedStringArray names;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		names.push_back(Variant::get_type_name(Variant::Type(i)));
	}
	return names;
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

bool _is_class_hint(int p_hint) {
	return p_hint == PROPERTY_HINT_ENTITY_TYPE || p_hint == PROPERTY_HINT_RESOURCE_TYPE;
}

} // namespace

// An empty filter shows every row, and findn of an empty string finds nothing.
bool GraphScriptSidebar::_is_shown(const String &p_name) const {
	return filter->get_text().is_empty() || p_name.containsn(filter->get_text());
}

GraphScriptSidebar::Group GraphScriptSidebar::_get_group(const TreeItem *p_item) const {
	while (p_item->get_parent() != tree->get_root()) {
		p_item = p_item->get_parent();
	}
	return Group(int(p_item->get_metadata(NAME)));
}

String GraphScriptSidebar::_get_fold_key(const TreeItem *p_item) const {
	return p_item->get_parent()->get_text(NAME) + "/" + p_item->get_text(NAME);
}

// The tree is built again on every change, so a fold is kept by its section and name. A row the filter
// hides keeps its fold too, so the map is never cleared.
void GraphScriptSidebar::_remember_folds() {
	if (tree->get_root() == nullptr) {
		return;
	}
	for (TreeItem *group = tree->get_root()->get_first_child(); group; group = group->get_next()) {
		folds[_get_fold_key(group)] = group->is_collapsed();
		for (TreeItem *row = group->get_first_child(); row; row = row->get_next()) {
			if (row->get_first_child()) {
				folds[_get_fold_key(row)] = row->is_collapsed();
			}
		}
	}
}

void GraphScriptSidebar::_apply_fold(TreeItem *p_item, bool p_default) {
	const bool *folded = folds.getptr(_get_fold_key(p_item));
	p_item->set_collapsed(folded ? *folded : p_default);
}

TreeItem *GraphScriptSidebar::_add_group(const String &p_title, Group p_group) {
	TreeItem *heading = tree->create_item(tree->get_root());
	heading->set_text(NAME, p_title.to_upper());
	heading->set_metadata(NAME, int(p_group));
	heading->set_expand_right(NAME, true);
	heading->set_custom_font(NAME, get_theme_font(SNAME("bold"), EditorStringName(EditorFonts)));
	heading->set_custom_color(NAME, get_theme_color(SceneStringName(font_color), SNAME("EditorInspectorSection")));
	// The bar takes the color of an Inspector category, so the two panels read as one.
	const Ref<StyleBoxFlat> bar = get_theme_stylebox(SNAME("bg"), SNAME("EditorInspectorCategory"));
	for (int column = 0; column < COLUMN_COUNT; column++) {
		heading->set_selectable(column, false);
		if (bar.is_valid()) {
			heading->set_custom_bg_color(column, bar->get_bg_color());
		}
	}
	// Every button sits in the last column, so the name column never grows to hold one and the
	// add and remove buttons line up at the right edge.
	heading->add_button(ACTIONS, get_editor_theme_icon(SNAME("Add")), ADD, false, TTR("Add"));
	_apply_fold(heading, false);
	return heading;
}

// The name is edited in place. A function or signal name runs on over the empty value cell.
TreeItem *GraphScriptSidebar::_add_row(TreeItem *p_group, const String &p_name, const Ref<Texture2D> &p_icon) {
	TreeItem *item = tree->create_item(p_group);
	item->set_text(NAME, p_name);
	item->set_metadata(NAME, p_name);
	item->set_icon(NAME, p_icon);
	item->set_editable(NAME, true);
	item->set_expand_right(NAME, true);
	return item;
}

// A detail sits under its variable like a property in the Inspector: a label, then the value.
TreeItem *GraphScriptSidebar::_add_detail(TreeItem *p_variable, const String &p_label, Detail p_detail) {
	TreeItem *row = tree->create_item(p_variable);
	row->set_text(NAME, p_label);
	row->set_metadata(NAME, p_variable->get_metadata(NAME));
	row->set_metadata(VALUE, int(p_detail));
	row->set_selectable(NAME, false);
	row->set_custom_color(NAME, get_theme_color(SceneStringName(font_color), SNAME("EditorInspectorSection")));
	row->set_editable(VALUE, true);
	// A detail row has no buttons of its own, so its value runs on over the buttons' column.
	row->set_expand_right(VALUE, true);
	return row;
}

void GraphScriptSidebar::_add_function_items(TreeItem *p_group) {
	const Array functions = document["functions"];
	for (const Variant &entry : functions) {
		const String name = Dictionary(entry).get("name", String());
		if (!_is_shown(name)) {
			continue;
		}
		TreeItem *item = _add_row(p_group, name, get_editor_theme_icon(SNAME("MemberMethod")));
		item->add_button(ACTIONS, get_editor_theme_icon(SNAME("Remove")), REMOVE, false, TTR("Remove"));
		if (name == picked_function) {
			item->select(NAME);
		}
	}
}

void GraphScriptSidebar::_add_variable_items(TreeItem *p_group) {
	const Array variables = document["variables"];
	for (const Variant &entry : variables) {
		const Dictionary variable = entry;
		const String name = variable["name"];
		if (!_is_shown(name)) {
			continue;
		}
		const Variant::Type type = Variant::Type(int(variable["type"]));
		// The type icon on the right marks the row, so the name has no icon of its own and keeps the room.
		TreeItem *item = _add_row(p_group, name, Ref<Texture2D>());
		// The type shows as its icon alone, like a pin's color. A click opens the type list, as the class
		// below it opens the class list.
		item->set_cell_mode(VALUE, TreeItem::CELL_MODE_CUSTOM);
		item->set_icon(VALUE, get_editor_theme_icon(Variant::get_type_name(type)));
		item->set_tooltip_text(VALUE, vformat(TTR("Type: %s. Click to change it."), Variant::get_type_name(type)));
		item->set_metadata(VALUE, Variant::get_type_name(type));
		item->set_editable(VALUE, true);
		const bool exported = variable["exported"];
		item->set_metadata(ACTIONS, exported);
		item->add_button(ACTIONS, get_editor_theme_icon(exported ? SNAME("GuiVisibilityVisible") : SNAME("GuiVisibilityHidden")), TOGGLE_EXPORT, false, exported ? TTR("Shown in the Inspector") : TTR("Hidden from the Inspector"));
		item->add_button(ACTIONS, get_editor_theme_icon(SNAME("Remove")), REMOVE, false, TTR("Remove"));
		TreeItem *fallback = _add_detail(item, TTR("Default"), DEFAULT);
		fallback->set_text(VALUE, variable["default"]);
		fallback->set_tooltip_text(VALUE, variable["default"]);
		_add_class_row(item, variable);
		_apply_fold(item, true);
	}
}

// Only an Object variable has a class. A click on the cell opens the list, and the button clears it.
void GraphScriptSidebar::_add_class_row(TreeItem *p_item, const Dictionary &p_variable) {
	if (int(p_variable["type"]) != Variant::OBJECT) {
		return;
	}
	const bool has_class = _is_class_hint(int(p_variable.get("hint", int(PROPERTY_HINT_NONE))));
	TreeItem *row = _add_detail(p_item, TTR("Class"), CLASS);
	row->set_cell_mode(VALUE, TreeItem::CELL_MODE_CUSTOM);
	row->set_text(VALUE, has_class ? String(p_variable.get("hint_string", String())) : TTR("Any"));
	row->set_tooltip_text(VALUE, TTR("Pick a class"));
	if (has_class) {
		row->add_button(VALUE, get_editor_theme_icon(SNAME("Clear")), CLEAR_CLASS, false, TTR("Clear the class"));
	}
}

void GraphScriptSidebar::_add_signal_items(TreeItem *p_group) {
	const Array signals = document["signals"];
	for (const Variant &entry : signals) {
		const String name = Dictionary(entry).get("name", String());
		if (!_is_shown(name)) {
			continue;
		}
		TreeItem *item = _add_row(p_group, name, get_editor_theme_icon(SNAME("MemberSignal")));
		item->add_button(ACTIONS, get_editor_theme_icon(SNAME("Remove")), REMOVE, false, TTR("Remove"));
	}
}

void GraphScriptSidebar::_fill() {
	_remember_folds();
	tree->clear();
	tree->create_item();
	switch (shown) {
		case FUNCTIONS:
			_add_function_items(_add_group(TTR("Functions"), FUNCTIONS));
			break;
		case VARIABLES:
			_add_variable_items(_add_group(TTR("Variables"), VARIABLES));
			break;
		case SIGNALS:
			_add_signal_items(_add_group(TTR("Signals"), SIGNALS));
			break;
	}
}

String GraphScriptSidebar::_make_unique_name(const TreeItem *p_group, const String &p_base) const {
	HashSet<String> taken;
	for (const TreeItem *child = p_group->get_first_child(); child; child = child->get_next()) {
		taken.insert(child->get_text(NAME));
	}
	String name = p_base;
	for (int number = 2; taken.has(name); number++) {
		name = vformat("%s%d", p_base, number);
	}
	return name;
}

void GraphScriptSidebar::_add_to(const TreeItem *p_group) {
	switch (Group(int(p_group->get_metadata(NAME)))) {
		case FUNCTIONS:
			on_edit.call("add_function", Array{ _make_unique_name(p_group, "function") });
			break;
		case VARIABLES:
			on_edit.call("add_variable", Array{ _make_unique_name(p_group, "variable"), int(Variant::INT) });
			break;
		case SIGNALS:
			on_edit.call("add_signal", Array{ _make_unique_name(p_group, "signal") });
			break;
	}
}

void GraphScriptSidebar::_on_button_clicked(TreeItem *p_item, int p_column, int p_id, int p_mouse_button) {
	static const char *const REMOVERS[] = { "remove_function", "remove_variable", "remove_signal" };
	switch (ButtonId(p_id)) {
		case ADD:
			_add_to(p_item);
			break;
		case REMOVE:
			on_edit.call(REMOVERS[_get_group(p_item)], Array{ p_item->get_metadata(NAME) });
			break;
		case CLEAR_CLASS:
			on_edit.call("set_variable_hint", Array{ p_item->get_metadata(NAME), int(PROPERTY_HINT_NONE), String() });
			break;
		case TOGGLE_EXPORT:
			on_edit.call("set_variable_exported", Array{ p_item->get_metadata(NAME), !bool(p_item->get_metadata(ACTIONS)) });
			break;
	}
}

// The name is edited on the variable's own row. The default is edited on the row below it.
void GraphScriptSidebar::_on_variable_edited(const TreeItem *p_item, const String &p_name) {
	const bool is_detail = p_item->get_parent()->get_parent() != tree->get_root();
	if (tree->get_edited_column() == NAME) {
		on_edit.call("rename_variable", Array{ p_name, p_item->get_text(NAME) });
	} else if (is_detail && int(p_item->get_metadata(VALUE)) == DEFAULT) {
		on_edit.call("set_variable_default", Array{ p_name, p_item->get_text(VALUE) });
	}
}

// A variable's own row picks its type. The class row under an Object variable picks its class.
void GraphScriptSidebar::_on_value_cell_clicked() {
	const TreeItem *item = tree->get_edited();
	const String variable = item->get_metadata(NAME);
	if (item->get_parent()->get_parent() == tree->get_root()) {
		type_list->show_classes(TTR("Pick a type"), _get_type_choices(), item->get_metadata(VALUE), callable_mp(this, &GraphScriptSidebar::_on_type_picked).bind(variable));
	} else {
		type_list->show_classes(TTR("Pick a class"), _get_class_choices(), item->get_text(VALUE), callable_mp(this, &GraphScriptSidebar::_on_class_picked).bind(variable));
	}
}

void GraphScriptSidebar::_on_type_picked(const String &p_type, const String &p_variable) {
	on_edit.call("set_variable_type", Array{ p_variable, int(Variant::get_type_by_name(p_type)) });
}

// An entity class lets the inspector take a drag from the scene. Any other class in the list is a resource.
void GraphScriptSidebar::_on_class_picked(const String &p_class, const String &p_variable) {
	const int hint = ClassRegistry::is_parent_class(p_class, "Entity") ? PROPERTY_HINT_ENTITY_TYPE : PROPERTY_HINT_RESOURCE_TYPE;
	on_edit.call("set_variable_hint", Array{ p_variable, hint, p_class });
}

void GraphScriptSidebar::_on_item_edited() {
	const TreeItem *item = tree->get_edited();
	const String name = item->get_metadata(NAME);
	switch (_get_group(item)) {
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

// Headings cannot be selected, so a selected row under Functions is a function.
void GraphScriptSidebar::_on_item_selected() {
	const TreeItem *item = tree->get_selected();
	if (item && _get_group(item) == FUNCTIONS) {
		on_function_picked.call(item->get_metadata(NAME));
	}
}

void GraphScriptSidebar::_notification(int p_what) {
	// The icons and colors come from the editor theme, which a sidebar outside the tree does not have yet.
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		if (!document.is_empty()) {
			_fill();
		}
	}
}

void GraphScriptSidebar::show_document(const Dictionary &p_document, const String &p_function) {
	document = p_document;
	picked_function = p_function;
	_fill();
}

// A sidebar with no document yet fills when the document comes.
void GraphScriptSidebar::show_group(Group p_group) {
	shown = p_group;
	if (!document.is_empty()) {
		_fill();
	}
}

GraphScriptSidebar::GraphScriptSidebar(const Callable &p_on_edit, const Callable &p_on_function_picked) {
	on_edit = p_on_edit;
	on_function_picked = p_on_function_picked;

	filter = memnew(FilterLineEdit);
	filter->set_placeholder(TTRC("Filter Members"));
	filter->set_accessibility_name(TTRC("Filter Members"));
	filter->connect(SceneStringName(text_changed), callable_mp(this, &GraphScriptSidebar::_fill).unbind(1));
	add_child(filter);

	tree = memnew(Tree);
	tree->set_columns(COLUMN_COUNT);
	tree->set_hide_root(true);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	// The name takes what the type icon and buttons leave, and a long name trims before a button is lost.
	tree->set_column_expand(NAME, true);
	tree->set_column_expand(VALUE, false);
	// The buttons size their own column, so the add and remove buttons line up at the right edge.
	tree->set_column_expand(ACTIONS, false);
	tree->connect(SNAME("button_clicked"), callable_mp(this, &GraphScriptSidebar::_on_button_clicked));
	tree->connect(SNAME("item_edited"), callable_mp(this, &GraphScriptSidebar::_on_item_edited));
	tree->connect(SNAME("item_selected"), callable_mp(this, &GraphScriptSidebar::_on_item_selected));
	tree->connect(SNAME("custom_popup_edited"), callable_mp(this, &GraphScriptSidebar::_on_value_cell_clicked).unbind(1));
	add_child(tree);
	filter->set_forward_control(tree);
	type_list = memnew(GraphNameList);
	add_child(type_list);
}
