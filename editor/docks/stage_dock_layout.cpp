/**************************************************************************/
/*  stage_dock_layout.cpp                                                 */

#include "core/object/callable_mp.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/rename_dialog.h"
#include "editor/scene/reparent_dialog.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"

namespace {

struct LayoutShortcut {
	const char *id;
	const char *title;
	Key key;
};

const LayoutShortcut layout_shortcuts[] = {
	{ "scene_tree/add_child_node", TTRC("Add Child Node..."), KeyModifierMask::CMD_OR_CTRL | Key::A },
	{ "scene_tree/instantiate_scene", TTRC("Instantiate Child Scene..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::A },
	{ "scene_tree/expand_collapse_all", TTRC("Expand/Collapse Branch"), Key::NONE },
	{ "scene_tree/cut_node", TTRC("Cut"), KeyModifierMask::CMD_OR_CTRL | Key::X },
	{ "scene_tree/copy_node", TTRC("Copy"), KeyModifierMask::CMD_OR_CTRL | Key::C },
	{ "scene_tree/paste_node", TTRC("Paste (as Child)"), KeyModifierMask::CMD_OR_CTRL | Key::V },
	{ "scene_tree/paste_node_as_sibling", TTRC("Paste as Sibling"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::V },
	{ "scene_tree/paste_node_as_replacement", TTRC("Paste as Replacement"), KeyModifierMask::ALT | Key::V },
	{ "scene_tree/change_node_type", TTRC("Change Type..."), Key::NONE },
	{ "scene_tree/attach_script", TTRC("Attach Script..."), Key::NONE },
	{ "scene_tree/extend_script", TTRC("Extend Script..."), Key::NONE },
	{ "scene_tree/detach_script", TTRC("Detach Script"), Key::NONE },
	{ "scene_tree/move_up", TTRC("Move Up"), KeyModifierMask::CMD_OR_CTRL | Key::UP },
	{ "scene_tree/move_down", TTRC("Move Down"), KeyModifierMask::CMD_OR_CTRL | Key::DOWN },
	{ "scene_tree/duplicate", TTRC("Duplicate"), KeyModifierMask::CMD_OR_CTRL | Key::D },
	{ "scene_tree/reparent", TTRC("Reparent..."), Key::NONE },
	{ "scene_tree/reparent_to_new_node", TTRC("Reparent to New Node..."), Key::NONE },
	{ "scene_tree/make_root", TTRC("Make Scene Root"), Key::NONE },
	{ "scene_tree/save_branch_as_scene", TTRC("Save Branch as Scene..."), Key::NONE },
	{ "scene_tree/copy_node_path", TTRC("Copy Node Path"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::C },
	{ "scene_tree/show_in_file_system", TTRC("Show in FileSystem"), Key::NONE },
	{ "scene_tree/toggle_unique_name", TTRC("Toggle Access as Unique Name"), Key::NONE },
	{ "scene_tree/toggle_editable_children", TTRC("Toggle Editable Children"), Key::NONE },
};

const LayoutShortcut layout_delete_shortcuts[] = {
	{ "scene_tree/delete_no_confirm", TTRC("Delete (No Confirm)"), KeyModifierMask::SHIFT | Key::KEY_DELETE },
	{ "scene_tree/delete", TTRC("Delete"), Key::KEY_DELETE },
};

template <size_t N>
void layout_register(const LayoutShortcut (&in_table)[N]) {
	for (const LayoutShortcut &entry : in_table) {
		ED_SHORTCUT(entry.id, entry.title, entry.key);
	}
}

} //namespace

void StageDock::_register_shortcuts() {
	// Enter renames on macOS, because F2 is not on every keyboard there.
	ED_SHORTCUT("scene_tree/rename", TTRC("Rename"), Key::F2);
	ED_SHORTCUT("scene_tree/batch_rename", TTRC("Batch Rename..."), KeyModifierMask::SHIFT | Key::F2);
	ED_SHORTCUT_OVERRIDE("scene_tree/rename", "macos", Key::ENTER);
	ED_SHORTCUT_OVERRIDE("scene_tree/batch_rename", "macos", KeyModifierMask::SHIFT | Key::ENTER);

	layout_register(layout_shortcuts);
	ED_SHORTCUT_ARRAY("scene_tree/open_scene_in_editor", TTRC("Open Scene in Editor"), { int32_t(Key::SLASH), int32_t(KeyModifierMask::SHIFT | Key::COLON) });
	layout_register(layout_delete_shortcuts);
}

Button *StageDock::_make_toolbar_button(HBoxContainer *in_row, int in_tool, const String &in_tooltip, const String &in_shortcut) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation("FlatMenuButton");
	button->connect(SCENE_NAME(pressed), member_callable(this, &StageDock::_tool_selected).bind(in_tool, false));
	button->set_tooltip_text(in_tooltip);
	button->set_shortcut(ED_GET_SHORTCUT(in_shortcut));
	in_row->add_child(button);
	return button;
}

HBoxContainer *StageDock::_build_toolbar() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separate", 0);

	button_add = _make_toolbar_button(row, TOOL_NEW, TTRC("Add/Create a New Node."), "scene_tree/add_child_node");
	button_add->set_theme_type_variation("AccentRoundButton");
	// A button stretched to the height of the row would not be a circle.
	button_add->set_v_size_flags(SIZE_SHRINK_CENTER);
	button_instance = _make_toolbar_button(row, TOOL_INSTANTIATE, TTRC("Instantiate a scene file as a Node. Creates an inherited scene if no root node exists."), "scene_tree/instantiate_scene");

	// The text input above the tree. A middle click on it opens the filter menu.
	filter = heap_new(LineEdit);
	filter->set_h_size_flags(SIZE_EXPAND_FILL);
	filter->set_placeholder(TTRC("Filter Entities"));
	filter->set_accessibility_name(TTRC("Filter Entities"));
	filter->set_tooltip_text(TTRC("Filter nodes by entering a part of their name, type (if prefixed with \"type:\" or \"t:\")\nor group (if prefixed with \"group:\" or \"g:\"). Filtering is case-insensitive."));
	row->add_child(filter);
	filter->add_theme_constant_override("minimum_character_width", 0);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &StageDock::_filter_changed));
	filter->connect(SCENE_NAME(gui_input), member_callable(this, &StageDock::_filter_gui_input));
	filter->get_menu()->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_filter_option_selected));
	_append_filter_options_to(filter->get_menu());

	button_create_script = _make_toolbar_button(row, TOOL_ATTACH_SCRIPT, TTRC("Attach a new or existing script to the selected node."), "scene_tree/attach_script");
	button_detach_script = _make_toolbar_button(row, TOOL_DETACH_SCRIPT, TTRC("Detach the script from the selected node."), "scene_tree/detach_script");
	button_extend_script = _make_toolbar_button(row, TOOL_EXTEND_SCRIPT, TTRC("Extend the script of the selected node."), "scene_tree/extend_script");
	for (Button *script_button : { button_create_script, button_detach_script, button_extend_script }) {
		script_button->hide();
	}

	button_tree_menu = heap_new(MenuButton);
	button_tree_menu->set_tooltip_text(TTRC("Extra scene options."));
	button_tree_menu->set_theme_type_variation("FlatMenuButton");
	button_tree_menu->set_flat(false);
	_setup_tree_menu();
	button_tree_menu->connect("about_to_popup", member_callable(this, &StageDock::_update_tree_menu));
	row->add_child(button_tree_menu);
	button_tree_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_tool_selected).bind(false));
	return row;
}

Button *StageDock::_make_switch_button(HBoxContainer *in_row, const String &in_text, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_h_size_flags(SIZE_EXPAND_FILL);
	button->set_text(in_text);
	button->set_toggle_mode(true);
	in_row->add_child(button);
	button->connect(SCENE_NAME(pressed), in_pressed);
	return button;
}

void StageDock::_build_tree_switch(VBoxContainer *in_column) {
	button_panel = heap_new(PanelContainer);
	button_panel->set_theme_type_variation("PanelContainerButtonGroup");
	in_column->add_child(button_panel);

	HBoxContainer *row = heap_new(HBoxContainer);
	button_panel->add_child(row);

	edit_remote = _make_switch_button(row, TTRC("Remote"), member_callable(this, &StageDock::_remote_tree_selected));
	edit_remote->set_tooltip_text(TTRC("If selected, the Remote scene tree dock will cause the project to stutter every time it updates.\nSwitch back to the Local scene tree dock to improve performance."));
	edit_local = _make_switch_button(row, TTRC("Local"), member_callable(this, &StageDock::_local_tree_selected));
	edit_local->set_pressed(true);

	remote_tree = nullptr;
	button_panel->hide();
}

void StageDock::_build_thing_count(VBoxContainer *in_column) {
	thing_count = heap_new(Label);
	thing_count->set_theme_type_variation("StageCount");
	thing_count->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	in_column->add_child(thing_count);
	scene_tree->connect("rows_changed", member_callable(this, &StageDock::_update_thing_count));
	scene_tree->connect(SCENE_NAME(visibility_changed), member_callable(this, &StageDock::_update_thing_count));
}

void StageDock::_build_tree_page(VBoxContainer *in_column) {
	main_mc = heap_new(MarginContainer);
	in_column->add_child(main_mc);
	main_mc->set_theme_type_variation("NoBorderHorizontalBottom");
	main_mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	create_root_dialog = heap_new(VBoxContainer);
	create_root_dialog->set_v_size_flags(SIZE_EXPAND_FILL);
	main_mc->add_child(create_root_dialog);
	create_root_dialog->hide();

	scene_tree = heap_new(StageEditor(false, true, true));
	main_mc->add_child(scene_tree);
	scene_tree->get_scene_tree()->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);

	// Signals of the editor that this dock owns.
	scene_tree->connect("rmb_pressed", member_callable(this, &StageDock::_tree_rmb));
	scene_tree->connect("node_selected", member_callable(this, &StageDock::_node_selected), CONNECT_DEFERRED);
	scene_tree->connect("entity_renamed", member_callable(this, &StageDock::_node_renamed), CONNECT_DEFERRED);
	scene_tree->connect("node_prerename", member_callable(this, &StageDock::_node_prerenamed));
	scene_tree->connect("open", member_callable(this, &StageDock::_load_request));
	scene_tree->connect("open_script", member_callable(this, &StageDock::_script_open_request));
	scene_tree->connect("nodes_rearranged", member_callable(this, &StageDock::_nodes_dragged));
	scene_tree->connect("files_dropped", member_callable(this, &StageDock::_files_dropped));
	scene_tree->connect("script_dropped", member_callable(this, &StageDock::_script_dropped));
	_build_thing_count(in_column);
	scene_tree->connect("nodes_dragged", member_callable(this, &StageDock::_nodes_drag_begin));

	// Signals of the tree control inside it.
	Tree *tree = scene_tree->get_scene_tree();
	tree->get_vscroll_bar()->connect(SCENE_NAME(value_changed), member_callable(this, &StageDock::_reset_hovering_timer).unbind(1));
	tree->get_vscroll_bar()->connect(SCENE_NAME(value_changed), member_callable(this, &StageDock::_cancel_highlight).unbind(1));
	tree->connect(SCENE_NAME(gui_input), member_callable(this, &StageDock::_scene_tree_gui_input));
	tree->connect(SCENE_NAME(draw), member_callable(this, &StageDock::_scene_tree_draw));
	tree->connect("cell_selected", member_callable(this, &StageDock::_scene_tree_item_selected));
	tree->connect("item_icon_double_clicked", member_callable(this, &StageDock::_focus_node));

	editor_selection->connect("selection_changed", member_callable(this, &StageDock::_selection_changed));
	scene_tree->set_as_scene_tree_dock();
	scene_tree->set_editor_selection(editor_selection);
}

ConfirmationDialog *StageDock::_make_fixed_confirm(const Callable &in_confirmed) {
	ConfirmationDialog *dialog = heap_new(ConfirmationDialog);
	dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(dialog);
	if (in_confirmed.is_valid()) {
		dialog->connect(SCENE_NAME(confirmed), in_confirmed);
	}
	return dialog;
}

void StageDock::_build_delete_dialog() {
	delete_dialog = heap_new(ConfirmationDialog);
	delete_dialog->set_ok_button_text(TTRC("Delete"));
	add_child(delete_dialog);
	delete_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_delete_confirm).bind(false));

	VBoxContainer *content = heap_new(VBoxContainer);
	delete_dialog->add_child(content);

	delete_dialog_label = heap_new(Label);
	delete_dialog_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	content->add_child(delete_dialog_label);

	delete_tracks_checkbox = heap_new(CheckBox(TTRC("Delete Related Animation Tracks")));
	delete_tracks_checkbox->set_pressed(true);
	content->add_child(delete_tracks_checkbox);
}

void StageDock::_build_dialogs() {
	inspect_hovered_node_delay = heap_new(Timer);
	inspect_hovered_node_delay->connect("timeout", member_callable(this, &StageDock::_inspect_hovered_node));
	inspect_hovered_node_delay->set_one_shot(true);
	add_child(inspect_hovered_node_delay);

	create_dialog = heap_new(CreateDialog);
	create_dialog->set_base_type("Entity");
	add_child(create_dialog);
	create_dialog->connect("create", member_callable(this, &StageDock::_create));
	create_dialog->connect("favorites_updated", member_callable(this, &StageDock::_update_create_root_dialog).bind(false));

	rename_dialog = heap_new(RenameDialog(scene_tree));
	add_child(rename_dialog);

	script_create_dialog = heap_new(ScriptCreateDialog);
	script_create_dialog->set_inheritance_base_type("Entity");
	add_child(script_create_dialog);

	shader_create_dialog = heap_new(ShaderCreateDialog);
	add_child(shader_create_dialog);

	reparent_dialog = heap_new(ReparentDialog);
	add_child(reparent_dialog);
	reparent_dialog->connect("reparent_requested", member_callable(this, &StageDock::_node_reparent));

	accept = heap_new(AcceptDialog);
	add_child(accept);
	set_shortcut_input_enabled(true);

	_build_delete_dialog();
	editable_instance_remove_dialog = _make_fixed_confirm(member_callable(this, &StageDock::_toggle_editable_children_from_selection));
	placeholder_editable_instance_remove_dialog = _make_fixed_confirm(member_callable(this, &StageDock::_toggle_placeholder_from_selection));

	new_scene_from_dialog = heap_new(EditorFileDialog);
	new_scene_from_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	new_scene_from_dialog->set_title(TTRC("Save New Scene As..."));
	// _new_scene_from reads the options back by these labels.
	struct ResetOption {
		const char *label;
		bool enabled;
	};
	static const ResetOption reset_options[] = {
		{ TTRC("Reset Position"), true },
		{ TTRC("Reset Rotation"), false },
		{ TTRC("Reset Scale"), false },
	};
	for (const ResetOption &option : reset_options) {
		new_scene_from_dialog->add_option(option.label, Vector<String>(), option.enabled);
	}
	add_child(new_scene_from_dialog);
	new_scene_from_dialog->connect("file_selected", member_callable(this, &StageDock::_new_scene_from));
}

void StageDock::_build_popup_menus() {
	menu = heap_new(PopupMenu);
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_tool_selected).bind(false));

	menu_subresources = heap_new(PopupMenu);
	menu_subresources->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_tool_selected).bind(false));
	menu->add_child(menu_subresources);

	menu_properties = heap_new(PopupMenu);
	add_child(menu_properties);
	menu_properties->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_property_selected));

	clear_inherit_confirm = _make_fixed_confirm(Callable());
	clear_inherit_confirm->set_text(TTRC("Clear Inheritance? (No Undo!)"));
	clear_inherit_confirm->set_ok_button_text(TTRC("Clear"));
}

StageDock::StageDock(Entity *in_scene_root, EditorSelection *in_editor_selection, EditorData &in_editor_data) {
	set_name(TTRC("Scene"));
	set_icon_name("Prefab");
	set_default_slot(EditorDock::DOCK_SLOT_LEFT_UR);
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("docks/open_scene", TTRC("Open Scene Dock")));

	singleton = this;
	editor_data = &in_editor_data;
	editor_selection = in_editor_selection;
	scene_root = in_scene_root;

	VBoxContainer *main_vbox = heap_new(VBoxContainer);
	add_child(main_vbox);

	_register_shortcuts();
	main_vbox->add_child(_build_toolbar());
	_build_tree_switch(main_vbox);
	_build_tree_page(main_vbox);
	_build_dialogs();
	_build_popup_menus();

	set_input_enabled(true);
	DEFINE_EDITOR_SETTING("_use_favorites_root_selection", false);
	Resource::_update_configuration_warning = _update_configuration_warning;
}

StageDock::~StageDock() {
	singleton = nullptr;
	_clear_clipboard();
}

Button *StageDock::_make_root_button(VBoxContainer *in_column, const String &in_text, const StringName &in_icon, int in_tool) {
	Button *button = heap_new(Button);
	in_column->add_child(button);
	button->set_text(in_text);
	button->set_button_icon(get_editor_theme_icon(in_icon));
	button->connect(SCENE_NAME(pressed), member_callable(this, &StageDock::_tool_selected).bind(in_tool, false));
	return button;
}

void StageDock::_build_create_root_page() {
	HBoxContainer *top_row = heap_new(HBoxContainer);
	top_row->set_h_size_flags(SIZE_EXPAND_FILL);
	Label *title_label = heap_new(Label(TTRC("Create Root Node:")));
	title_label->set_theme_type_variation("HeaderSmall");
	top_row->add_child(title_label);
	top_row->add_spacer();

	node_shortcuts_toggle = heap_new(Button);
	node_shortcuts_toggle->set_flat(true);
	node_shortcuts_toggle->set_accessibility_name(TTRC("Favorite Nodes"));
	node_shortcuts_toggle->set_button_icon(get_editor_theme_icon(CACHED_NAME("Favorites")));
	node_shortcuts_toggle->set_toggle_mode(true);
	node_shortcuts_toggle->set_tooltip_text(TTRC("Toggle the display of favorite nodes."));
	node_shortcuts_toggle->set_pressed(GET_EDITOR_SETTING("_use_favorites_root_selection"));
	node_shortcuts_toggle->set_anchors_and_offsets_preset(Control::PRESET_CENTER_RIGHT);
	node_shortcuts_toggle->connect(SCENE_NAME(pressed), member_callable(this, &StageDock::_update_create_root_dialog).bind(false));
	top_row->add_child(node_shortcuts_toggle);
	create_root_dialog->add_child(top_row);

	ScrollContainer *scroll = heap_new(ScrollContainer);
	create_root_dialog->add_child(scroll);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);

	VBoxContainer *shortcuts = heap_new(VBoxContainer);
	scroll->add_child(shortcuts);
	shortcuts->set_h_size_flags(SIZE_EXPAND_FILL);

	beginner_node_shortcuts = heap_new(VBoxContainer);
	shortcuts->add_child(beginner_node_shortcuts);
	button_2d = _make_root_button(beginner_node_shortcuts, TTRC("2D Scene"), CACHED_NAME("Entity2D"), TOOL_CREATE_2D_SCENE);
	button_3d = _make_root_button(beginner_node_shortcuts, TTRC("3D Scene"), CACHED_NAME("Entity3D"), TOOL_CREATE_3D_SCENE);
	button_ui = _make_root_button(beginner_node_shortcuts, TTRC("User Interface"), CACHED_NAME("Control"), TOOL_CREATE_USER_INTERFACE);

	favorite_node_shortcuts = heap_new(VBoxContainer);
	favorite_node_shortcuts->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	shortcuts->add_child(favorite_node_shortcuts);

	button_custom = _make_root_button(shortcuts, TTRC("Other Node"), CACHED_NAME("Add"), TOOL_NEW);
	button_clipboard = _make_root_button(shortcuts, TTRC("Paste From Clipboard"), CACHED_NAME("ActionPaste"), TOOL_PASTE);

	_update_create_root_dialog(true);
	_update_create_root_dialog_visibility();
}

void StageDock::_connect_editor_plugins() {
	EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &StageDock::_feature_profile_changed));

	const Callable refresh = member_callable(scene_tree, &StageEditor::_update_tree).bind(false);
	CanvasItemEditorPlugin *canvas_plugin = Object::cast_to<CanvasItemEditorPlugin>(editor_data->get_editor_by_name("2D"));
	if (canvas_plugin) {
		CanvasItemEditor *canvas_editor = canvas_plugin->get_canvas_item_editor();
		canvas_editor->connect("item_lock_status_changed", refresh);
		canvas_editor->connect("item_group_status_changed", refresh);
		scene_tree->connect("node_changed", member_callable((CanvasItem *)canvas_editor->get_viewport_control(), &CanvasItem::queue_redraw));
	}

	Entity3DEditorPlugin *spatial_plugin = Object::cast_to<Entity3DEditorPlugin>(editor_data->get_editor_by_name("3D"));
	spatial_plugin->get_spatial_editor()->connect("item_lock_status_changed", refresh);
	spatial_plugin->get_spatial_editor()->connect("item_group_status_changed", refresh);
}

void StageDock::_apply_tree_settings() {
	scene_tree->set_auto_expand_selected(GET_EDITOR_SETTING("docks/scene_tree/auto_expand_to_selected"), false);
	scene_tree->set_hide_filtered_out_parents(GET_EDITOR_SETTING("docks/scene_tree/hide_filtered_out_parents"), false);
	scene_tree->set_accessibility_warnings(GET_EDITOR_SETTING("docks/scene_tree/accessibility_warnings"), false);
}

void StageDock::_apply_theme_icons() {
	button_add->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	button_instance->set_button_icon(get_editor_theme_icon(CACHED_NAME("Instance")));
	button_create_script->set_button_icon(get_editor_theme_icon(CACHED_NAME("ScriptCreate")));
	button_detach_script->set_button_icon(get_editor_theme_icon(CACHED_NAME("ScriptRemove")));
	button_extend_script->set_button_icon(get_editor_theme_icon(CACHED_NAME("ScriptExtend")));
	button_tree_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	// The root page is built on the first start, so its buttons can still be missing here.
	const Pair<Button *, StringName> root_icons[] = {
		{ button_2d, CACHED_NAME("Entity2D") },
		{ button_3d, CACHED_NAME("Entity3D") },
		{ button_ui, CACHED_NAME("Control") },
		{ button_custom, CACHED_NAME("Add") },
		{ button_clipboard, CACHED_NAME("ActionPaste") },
	};
	for (const Pair<Button *, StringName> &entry : root_icons) {
		if (entry.first) {
			entry.first->set_button_icon(get_editor_theme_icon(entry.second));
		}
	}

	menu_subresources->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));

	Ref<StyleBoxFlat> &highlight = theme_cache.item_highlight;
	if (highlight.is_null()) {
		highlight.instantiate();
		highlight->set_border_width_all(EDSCALE_RND(2));
		highlight->set_corner_radius_all(8);
		highlight->set_draw_center(false);
	}
	highlight->set_border_color(get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
}

void StageDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (first_enter) {
				first_enter = false;
				_connect_editor_plugins();
				filter->set_clear_button_enabled(true);
				_build_create_root_page();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			clear_inherit_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_tool_selected).bind(TOOL_SCENE_CLEAR_INHERITANCE_CONFIRM, false));
			_apply_tree_settings();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			clear_inherit_confirm->disconnect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_tool_selected));
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("docks/scene_tree")) {
				_apply_tree_settings();
			}
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editor/timers")) {
				inspect_hovered_node_delay->set_wait_time(GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds"));
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme_icons();
		} break;

		case NOTIFICATION_DRAG_END: {
			_end_drag();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_advance_highlight();
		} break;
	}
}
