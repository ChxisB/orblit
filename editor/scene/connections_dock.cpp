/**************************************************************************/
/*  connections_dock.cpp                                                  */

#include "connections_dock.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/popup_menu.h"

Control *ConnectionsDockTree::make_custom_tooltip(const String &in_text) const {
	// Text holding " :: " is a connection row, which gets the plain tooltip.
	if (in_text.is_empty() || in_text.contains(" :: ")) {
		return nullptr;
	}
	return EditorHelpBitTooltip::make_tooltip(const_cast<ConnectionsDockTree *>(this), in_text);
}

void ConnectionsDock::_filter_changed(const String &) {
	update_tree();
}

void ConnectionsDock::_changed_callback() {
	if (_get_selected_object()) {
		update_tree();
	}
}

Object *ConnectionsDock::_get_selected_object() const {
	return ObjectRegistry::get_instance(selected_object_id);
}

void ConnectionsDock::set_object(Object *in_object) {
	select_an_object->set_visible(!in_object);
	holder->set_visible(in_object != nullptr);

	const Callable on_change = member_callable(this, &ConnectionsDock::_changed_callback);
	Object *previous = _get_selected_object();
	if (previous) {
		previous->disconnect(CoreStringName(property_list_changed), on_change);
	}

	selected_object_id = in_object ? in_object->get_instance_id() : ObjectID();
	is_editing_resource = Object::cast_to<Resource>(in_object) != nullptr;

	if (in_object) {
		in_object->connect(CoreStringName(property_list_changed), on_change);
	}
	update_tree();
}

void ConnectionsDock::_apply_menu_icons() {
	const struct {
		PopupMenu *menu;
		int option;
		const char *icon;
	} entries[] = {
		{ class_menu, CLASS_MENU_OPEN_DOCS, "Help" },
		{ signal_menu, SIGNAL_MENU_CONNECT, "Instance" },
		{ signal_menu, SIGNAL_MENU_DISCONNECT_ALL, "Unlinked" },
		{ signal_menu, SIGNAL_MENU_COPY_NAME, "ActionCopy" },
		{ signal_menu, SIGNAL_MENU_OPEN_DOCS, "Help" },
		{ slot_menu, SLOT_MENU_EDIT, "Edit" },
		{ slot_menu, SLOT_MENU_GO_TO_METHOD, "ArrowRight" },
		{ slot_menu, SLOT_MENU_DISCONNECT, "Unlinked" },
	};
	for (const auto &entry : entries) {
		entry.menu->set_item_icon(entry.menu->get_item_index(entry.option), get_editor_theme_icon(StringName(entry.icon)));
	}
}

void ConnectionsDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			search_box->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
			_apply_menu_icons();
			tree->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
			update_tree();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editors")) {
				update_tree();
			}
		} break;
	}
}

void ConnectionsDock::register_members() {
	ClassRegistry::bind_method("update_tree", &ConnectionsDock::update_tree);
}

void ConnectionsDock::_build_search() {
	search_box = heap_new(LineEdit);
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search_box->set_placeholder(TTR("Filter Signals"));
	search_box->set_accessibility_name(TTRC("Filter Signals"));
	search_box->set_clear_button_enabled(true);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &ConnectionsDock::_filter_changed));
	holder->add_child(search_box);
}

void ConnectionsDock::_build_tree() {
	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_theme_type_variation("NoBorderPanel");
	frame->set_v_size_flags(SIZE_EXPAND_FILL);
	holder->add_child(frame);

	tree = heap_new(ConnectionsDockTree);
	tree->set_accessibility_name(TTRC("Connections"));
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_columns(1);
	tree->set_select_mode(Tree::SELECT_ROW);
	tree->set_hide_root(true);
	tree->set_allow_rmb_select(true);
	tree->set_column_clip_content(0, true);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	frame->add_child(tree);
}

void ConnectionsDock::_build_connect_row() {
	connect_button = heap_new(Button);
	connect_button->set_accessibility_name(TTRC("Connect"));
	HBoxContainer *row = heap_new(HBoxContainer);
	holder->add_child(row);
	row->add_spacer();
	row->add_child(connect_button);
	connect_button->connect(SCENE_NAME(pressed), member_callable(this, &ConnectionsDock::_connect_pressed));
}

void ConnectionsDock::_build_dialogs() {
	connect_dialog = heap_new(ConnectDialog);
	connect_dialog->set_shortcut_input_enabled(true);
	holder->add_child(connect_dialog);

	disconnect_all_dialog = heap_new(ConfirmationDialog);
	disconnect_all_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	holder->add_child(disconnect_all_dialog);
	disconnect_all_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &ConnectionsDock::_disconnect_all));
	disconnect_all_dialog->set_text(TTR("Are you sure you want to remove all connections from this signal?"));
}

// The context menus differ only in their items and their two handlers.
PopupMenu *ConnectionsDock::_add_context_menu(const Callable &in_chosen, const Callable &in_about_to_popup) {
	PopupMenu *menu = heap_new(PopupMenu);
	menu->connect(SCENE_NAME(id_pressed), in_chosen);
	menu->connect("about_to_popup", in_about_to_popup);
	holder->add_child(menu);
	return menu;
}

void ConnectionsDock::_build_menus() {
	class_menu = _add_context_menu(member_callable(this, &ConnectionsDock::_handle_class_menu_option), member_callable(this, &ConnectionsDock::_class_menu_about_to_popup));
	class_menu->add_item(TTR("Open Documentation"), CLASS_MENU_OPEN_DOCS);

	signal_menu = _add_context_menu(member_callable(this, &ConnectionsDock::_handle_signal_menu_option), member_callable(this, &ConnectionsDock::_signal_menu_about_to_popup));
	signal_menu->add_item(TTR("Connect..."), SIGNAL_MENU_CONNECT);
	signal_menu->add_item(TTR("Disconnect All"), SIGNAL_MENU_DISCONNECT_ALL);
	signal_menu->add_item(TTR("Copy Name"), SIGNAL_MENU_COPY_NAME);
	signal_menu->add_separator();
	signal_menu->add_item(TTR("Open Documentation"), SIGNAL_MENU_OPEN_DOCS);

	slot_menu = _add_context_menu(member_callable(this, &ConnectionsDock::_handle_slot_menu_option), member_callable(this, &ConnectionsDock::_slot_menu_about_to_popup));
	slot_menu->add_item(TTR("Edit..."), SLOT_MENU_EDIT);
	slot_menu->add_item(TTR("Go to Method"), SLOT_MENU_GO_TO_METHOD);
	slot_menu->add_shortcut(ED_SHORTCUT("connections_editor/disconnect", TTRC("Disconnect"), Key::KEY_DELETE), SLOT_MENU_DISCONNECT);
}

void ConnectionsDock::_connect_signals() {
	connect_dialog->connect("connected", member_callable(this, &ConnectionsDock::_make_or_edit_connection));
	tree->connect(SCENE_NAME(item_selected), member_callable(this, &ConnectionsDock::_tree_item_selected));
	tree->connect("item_activated", member_callable(this, &ConnectionsDock::_tree_item_activated));
	tree->connect(SCENE_NAME(gui_input), member_callable(this, &ConnectionsDock::_tree_gui_input));
}

// Shown instead of the list while nothing that has signals is selected.
void ConnectionsDock::_build_placeholder() {
	select_an_object = heap_new(Label);
	select_an_object->set_focus_mode(FOCUS_ACCESSIBILITY);
	select_an_object->set_text(TTRC("Select a single node or resource to edit its signals."));
	select_an_object->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	select_an_object->set_v_size_flags(SIZE_EXPAND_FILL);
	select_an_object->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	select_an_object->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	select_an_object->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	add_child(select_an_object);
}

ConnectionsDock::ConnectionsDock() {
	set_name(TTR("Signals"));

	holder = heap_new(VBoxContainer);
	holder->set_v_size_flags(SIZE_EXPAND_FILL);
	holder->hide();
	add_child(holder);

	// Children appear in the order they are built.
	_build_search();
	_build_tree();
	_build_connect_row();
	_build_dialogs();
	_build_menus();
	_connect_signals();

	add_theme_constant_override("separation", 4 * EDSCALE);
	_build_placeholder();
}
