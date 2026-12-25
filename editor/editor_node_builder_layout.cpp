/**************************************************************************/
/*  editor_node_builder_layout.cpp                                        */

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/ai/ai_chat_dock.h"
#include "editor/ai/ai_editor_host.h"
#include "editor/ai/ai_link_panel.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/history_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/docks/todo_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_log.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_node_builder.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/particle_process_material_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_panel_menu.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/editor_title_bar.h"
#include "scene/stage/timer.h"
#include "scene/ui/control.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/split_container.h"

namespace {
DockSplitContainer *make_split(Entity *in_parent, const char *in_name, bool in_vertical) {
	DockSplitContainer *split = heap_new(DockSplitContainer);
	split->set_name(in_name);
	split->set_vertical(in_vertical);
	return make_child(in_parent, split);
}

struct DropTarget {
	int side;
	int slot; // A negative slot ends the list.
};

struct SlotSpec {
	const char *name;
	EditorDock::DockSlot slot;
	Rect2i cell;
	bool at_bottom;
	DropTarget drops[3];
};

// The order is the order the slots register in. Each row sits in the split at the same index of the
// parent list in create_dock_slots.
const SlotSpec SLOT_SPECS[] = {
	{ "DockSlotLeftUL", EditorDock::DOCK_SLOT_LEFT_UL, Rect2i(0, 0, 1, 3), false, { { SIDE_RIGHT, EditorDock::DOCK_SLOT_LEFT_UR }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_LEFT_BL }, { SIDE_LEFT, -1 } } },
	{ "DockSlotLeftBL", EditorDock::DOCK_SLOT_LEFT_BL, Rect2i(0, 3, 1, 3), false, { { SIDE_TOP, EditorDock::DOCK_SLOT_LEFT_UL }, { SIDE_RIGHT, EditorDock::DOCK_SLOT_LEFT_BR }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_BOTTOM_L } } },
	{ "DockSlotLeftUR", EditorDock::DOCK_SLOT_LEFT_UR, Rect2i(1, 0, 1, 3), false, { { SIDE_LEFT, EditorDock::DOCK_SLOT_LEFT_UL }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_LEFT_BR }, { SIDE_LEFT, -1 } } },
	{ "DockSlotLeftBR", EditorDock::DOCK_SLOT_LEFT_BR, Rect2i(1, 3, 1, 3), false, { { SIDE_TOP, EditorDock::DOCK_SLOT_LEFT_UR }, { SIDE_LEFT, EditorDock::DOCK_SLOT_LEFT_BL }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_BOTTOM_L } } },
	{ "DockSlotRightUL", EditorDock::DOCK_SLOT_RIGHT_UL, Rect2i(6, 0, 1, 3), false, { { SIDE_RIGHT, EditorDock::DOCK_SLOT_RIGHT_UR }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_RIGHT_BL }, { SIDE_LEFT, -1 } } },
	{ "DockSlotRightBL", EditorDock::DOCK_SLOT_RIGHT_BL, Rect2i(6, 3, 1, 3), false, { { SIDE_TOP, EditorDock::DOCK_SLOT_RIGHT_UL }, { SIDE_RIGHT, EditorDock::DOCK_SLOT_RIGHT_BR }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_BOTTOM_R } } },
	{ "DockSlotRightUR", EditorDock::DOCK_SLOT_RIGHT_UR, Rect2i(7, 0, 1, 3), false, { { SIDE_LEFT, EditorDock::DOCK_SLOT_RIGHT_UL }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_RIGHT_BR }, { SIDE_LEFT, -1 } } },
	{ "DockSlotRightBR", EditorDock::DOCK_SLOT_RIGHT_BR, Rect2i(7, 3, 1, 3), false, { { SIDE_TOP, EditorDock::DOCK_SLOT_RIGHT_UR }, { SIDE_LEFT, EditorDock::DOCK_SLOT_RIGHT_BL }, { SIDE_BOTTOM, EditorDock::DOCK_SLOT_BOTTOM_R } } },
	{ "DockSlotBottomL", EditorDock::DOCK_SLOT_BOTTOM_L, Rect2i(0, 6, 4, 2), true, { { SIDE_TOP, EditorDock::DOCK_SLOT_LEFT_BL }, { SIDE_RIGHT, EditorDock::DOCK_SLOT_BOTTOM_R }, { SIDE_LEFT, -1 } } },
	{ "DockSlotBottomR", EditorDock::DOCK_SLOT_BOTTOM_R, Rect2i(4, 6, 4, 2), true, { { SIDE_TOP, EditorDock::DOCK_SLOT_RIGHT_BR }, { SIDE_LEFT, EditorDock::DOCK_SLOT_BOTTOM_L }, { SIDE_LEFT, -1 } } },
};

DockTabContainer *make_slot(const SlotSpec &in_spec, DockSplitContainer *in_parent) {
	DockTabContainer *container = nullptr;
	if (in_spec.at_bottom) {
		container = heap_new(BottomSideDockTabContainer(in_spec.slot, in_spec.cell));
	} else {
		container = heap_new(SideDockTabContainer(in_spec.slot, in_spec.cell));
	}
	container->set_name(in_spec.name);
	for (const DropTarget &drop : in_spec.drops) {
		if (drop.slot >= 0) {
			container->add_margin_valid_drop(drop.side, drop.slot);
		}
	}
	in_parent->add_child(container);
	return container;
}

Timer *make_timer(Entity *in_owner, double in_wait, bool in_one_shot) {
	Timer *timer = heap_new(Timer);
	timer->set_wait_time(in_wait);
	timer->set_one_shot(in_one_shot);
	return make_child(in_owner, timer);
}

template <typename T>
T *add_dock_of(EditorDockManager *in_manager, T *in_dock) {
	in_manager->add_dock(in_dock);
	return in_dock;
}
} // namespace

void EditorNodeBuilder::create_root_panels() {
	node.gui_base = make_child(&node, heap_new(Panel));
	node.icon_manager = make_child(node.gui_base, heap_new(EditorIconManager));

	// The panel covers the whole window.
	node.gui_base->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	node.gui_base->set_anchor(SIDE_RIGHT, Control::ANCHOR_END);
	node.gui_base->set_anchor(SIDE_BOTTOM, Control::ANCHOR_END);
	node.gui_base->set_end(Point2(0, 0));

	node.main_vbox = heap_new(VBoxContainer);

	// One row of the panel colour holds the menus and the controls.
	PanelContainer *header_chrome = heap_new(PanelContainer);
	header_chrome->set_theme_type_variation("HeaderRow");
	node.title_bar = make_child(header_chrome, heap_new(EditorTitleBar));
	node.title_bar->connect(SCENE_NAME(minimum_size_changed), member_callable(&node, &EditorNode::_update_window_minimum_size));

#ifdef ANDROID_ENABLED
	node.base_vbox = make_child(node.gui_base, heap_new(VBoxContainer));
	node.base_vbox->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, node.theme->get_constant(CACHED_NAME("window_border_margin"), EditorStringName(Editor)));
	node.base_vbox->add_child(header_chrome);

	node.main_box = heap_new(BoxContainer);
	node.main_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	node.main_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	node.main_vbox->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	node.main_vbox->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	node.main_box->add_child(node.main_vbox);
	node.base_vbox->add_child(node.main_box);

	node._touch_actions_panel_mode_changed();
	node.vk_spacer = make_child(node.base_vbox, heap_new(Control));
#else
	node.gui_base->add_child(node.main_vbox);
	node.main_vbox->add_child(header_chrome);
#endif
}

void EditorNodeBuilder::create_content_area() {
	// The header colour backs the sheet, so it shows in the sheet's rounded corners.
	PanelContainer *backing = make_child(node.main_vbox, heap_new(PanelContainer));
	backing->set_theme_type_variation("HeaderChrome");
	backing->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	PanelContainer *sheet = make_child(backing, heap_new(PanelContainer));
	sheet->set_theme_type_variation("ContentSheet");
	content_row = make_child(sheet, heap_new(HBoxContainer));

	main_vsplit = heap_new(DockSplitContainer);
	main_vsplit->set_name("DockVSplitMain");
	main_vsplit->set_vertical(true);
	main_vsplit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	main_vsplit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	content_row->add_child(main_vsplit);
}

void EditorNodeBuilder::create_dock_slots() {
	node.main_hsplit = heap_new(DockSplitContainer);
	node.main_hsplit->set_name("DockHSplitMain");
	node.main_hsplit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_vsplit->add_child(node.main_hsplit);

	node.left_l_vsplit = make_split(node.main_hsplit, "DockVSplitLeftL", true);
	node.left_r_vsplit = make_split(node.main_hsplit, "DockVSplitLeftR", true);

	VBoxContainer *center_column = make_child(node.main_hsplit, heap_new(VBoxContainer));
	center_column->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	node.center_split = make_split(center_column, "DockVSplitCenter", true);
	node.center_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	node.center_split->set_collapsed(true);
	node.center_split->connect("drag_ended", member_callable(&node, &EditorNode::_bottom_panel_resized));

	node.right_l_vsplit = make_split(node.main_hsplit, "DockVSplitRightL", true);
	node.right_r_vsplit = make_split(node.main_hsplit, "DockVSplitRightR", true);
	bottom_hsplit = make_split(main_vsplit, "DockHSplitBottom", false);

	DockSplitContainer *const parents[] = {
		node.left_l_vsplit, node.left_l_vsplit, node.left_r_vsplit, node.left_r_vsplit,
		node.right_l_vsplit, node.right_l_vsplit, node.right_r_vsplit, node.right_r_vsplit,
		bottom_hsplit, bottom_hsplit
	};
	for (size_t i = 0; i < std_size(SLOT_SPECS); i++) {
		dock_slots.push_back(make_slot(SLOT_SPECS[i], parents[i]));
	}
}

void EditorNodeBuilder::create_dock_manager() {
	EditorDockManager *manager = heap_new(EditorDockManager);
	node.editor_dock_manager = manager;

	for (DockSplitContainer *split : { node.left_l_vsplit, node.left_r_vsplit, node.right_l_vsplit, node.right_r_vsplit }) {
		manager->add_vsplit(split);
	}
	manager->set_main_vsplit(main_vsplit);
	manager->set_main_hsplit(node.main_hsplit);
	manager->set_bottom_hsplit(bottom_hsplit);
	for (DockTabContainer *slot : dock_slots) {
		manager->register_dock_slot(slot);
	}
}

void EditorNodeBuilder::create_timers() {
	node.editor_layout_save_delay_timer = make_timer(&node, 0.5, true);
	node.editor_layout_save_delay_timer->connect("timeout", member_callable(&node, &EditorNode::_save_editor_layout));

	node.scan_changes_timer = heap_new(Timer);
	node.scan_changes_timer->set_wait_time(0.5);
	node.scan_changes_timer->set_autostart(GET_EDITOR_SETTING("interface/editor/behavior/import_resources_when_unfocused"));
	node.scan_changes_timer->connect("timeout", member_callable(EditorFileSystem::get_singleton(), &EditorFileSystem::scan_changes));
	node.add_child(node.scan_changes_timer);
}

void EditorNodeBuilder::create_center_island() {
	node.top_split = make_child(node.center_split, heap_new(VSplitContainer));
	node.top_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	node.top_split->set_collapsed(true);

	PanelContainer *island = make_child(node.top_split, heap_new(PanelContainer));
	island->set_theme_type_variation("CenterIsland");
	island->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	scene_column = make_child(island, heap_new(VBoxContainer));
	scene_column->add_theme_constant_override("separation", 0);

	// The tabs join the title bar once the menus are in it.
	node.scene_tabs = heap_new(EditorSceneTabs);
	node.scene_tabs->connect("tab_changed", member_callable(&node, &EditorNode::_set_current_scene));
	node.scene_tabs->connect("tab_closed", member_callable(&node, &EditorNode::_scene_tab_closed));

	ED_SHORTCUT_AND_COMMAND("editor/distraction_free_mode", TTRC("Distraction Free Mode"), KeyModifierMask::CTRL | KeyModifierMask::SHIFT | Key::F11);
	ED_SHORTCUT_OVERRIDE("editor/distraction_free_mode", "macos", KeyModifierMask::META | KeyModifierMask::SHIFT | Key::D);
	ED_SHORTCUT_AND_COMMAND("editor/toggle_last_opened_bottom_panel", TTRC("Toggle Last Opened Bottom Panel"), KeyModifierMask::CMD_OR_CTRL | Key::J);

	Button *distraction_free = heap_new(Button);
	node.distraction_free = distraction_free;
	distraction_free->set_theme_type_variation("FlatMenuButton");
	distraction_free->set_shortcut(ED_GET_SHORTCUT("editor/distraction_free_mode"));
	distraction_free->set_tooltip_text(TTRC("Toggle distraction-free mode."));
	distraction_free->set_toggle_mode(true);
	node.scene_tabs->add_extra_button(distraction_free);
	distraction_free->connect(SCENE_NAME(pressed), member_callable(&node, &EditorNode::_toggle_distraction_free_mode));
}

void EditorNodeBuilder::create_main_screen() {
	// The ring lies over the main screen and rounds its square corners.
	MarginContainer *screen_frame = make_child(scene_column, heap_new(MarginContainer));
	screen_frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	node.editor_main_screen = make_child(screen_frame, heap_new(EditorMainScreen));
	Panel *screen_ring = make_child(screen_frame, heap_new(Panel));
	screen_ring->set_theme_type_variation("IslandRing");
	screen_ring->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	node.editor_main_screen->get_internal_container()->reparent(node.title_bar);
	node.editor_dock_manager->register_dock_slot(node.editor_main_screen);

	// The scene root only holds the edited scene, so it takes no input and no spatial queries.
	node.scene_root = heap_new(SubViewport);
	node.scene_root->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	node.scene_root->set_translation_domain(StringName());
	node.scene_root->set_embedding_subwindows(true);
	node.scene_root->set_disable_spatial(true);
	node.scene_root->set_disable_input(true);
	node.scene_root->set_as_audio_listener_2d(true);
}

void EditorNodeBuilder::create_docks() {
	EditorDockManager *manager = node.editor_dock_manager;
	manager->add_dock(heap_new(StageDock(node.scene_root, node.editor_selection, node.editor_data)));
	manager->add_dock(heap_new(ImportDock));

	filesystem_dock = heap_new(FileSystemDock);
	filesystem_dock->connect("inherit", member_callable(&node, &EditorNode::_inherit_request));
	filesystem_dock->connect("instantiate", member_callable(&node, &EditorNode::_instantiate_request));
	filesystem_dock->connect("display_mode_changed", member_callable(&node, &EditorNode::_save_editor_layout));
	node.get_project_settings()->connect_filesystem_dock_signals(filesystem_dock);
	manager->add_dock(filesystem_dock);

	manager->add_dock(heap_new(InspectorDock(node.editor_data)));
	manager->add_dock(heap_new(SignalsDock));
	manager->add_dock(heap_new(GroupsDock));
	node.history_dock = add_dock_of(manager, heap_new(HistoryDock));

	// LEFT_R and RIGHT_L start wider than their minimum size. Only three docks show by default, so two offsets do.
	const int scaled_width = SIDE_DOCK_WIDTH * EDSCALE;
	node.main_hsplit->set_split_offsets({ scaled_width, -scaled_width });
}

// FileSystem and History start in the bottom panel, so it is registered before the docks.
void EditorNodeBuilder::create_bottom_panel() {
	node.bottom_panel = heap_new(EditorBottomPanel);
	node.editor_dock_manager->register_dock_slot(node.bottom_panel);
	node.center_split->add_child(node.bottom_panel);
	node.center_split->set_dragger_visibility(SplitContainer::DRAGGER_HIDDEN);
}

void EditorNodeBuilder::create_bottom_docks() {
	MenuButton *spinner = heap_new(MenuButton);
	node.update_spinner = spinner;
	spinner->set_theme_type_variation("BottomPanelButton");
	node.bottom_panel->add_status_control(spinner);
	spinner->set_button_icon(node.theme->get_icon(CACHED_NAME("Progress1"), EditorStringName(EditorIcons)));
	spinner->set_accessibility_name(TTRC("Update Mode"));
	PopupMenu *popup = spinner->get_popup();
	popup->connect(SCENE_NAME(id_pressed), member_callable(&node, &EditorNode::_menu_option));
	popup->add_radio_check_item(TTRC("Update Continuously"), EditorNode::SPINNER_UPDATE_CONTINUOUSLY);
	popup->add_radio_check_item(TTRC("Update When Changed"), EditorNode::SPINNER_UPDATE_WHEN_CHANGED);
	popup->add_separator();
	popup->add_item(TTRC("Hide Update Spinner"), EditorNode::SPINNER_UPDATE_SPINNER_HIDE);
	node._update_update_spinner();

	node.log = add_dock_of(node.editor_dock_manager, heap_new(EditorLog));
}

// Each side panel is an island at the far right, outside the dock slots, so it has no dock menu. The top bar's
// three dots show and hide it, and it starts hidden.
void EditorNodeBuilder::add_side_island(Control *in_content, const String &in_name, const Ref<Shortcut> &in_shortcut) {
	PanelContainer *island = heap_new(PanelContainer);
	island->set_theme_type_variation("SideIsland");
	island->set_custom_minimum_size(Size2(SIDE_PANEL_WIDTH * EDSCALE, 0));
	island->hide();
	island->add_child(in_content);
	content_row->add_child(island);
	panel_menu->add_panel(in_name, island, in_shortcut);
}

void EditorNodeBuilder::create_side_islands() {
	node.ai_host = heap_new(AiEditorHost);
	AiEditorHost *host = node.ai_host;
	AiLinkPanel *link_panel = heap_new(AiLinkPanel(host->get_link(), host->get_clients()));

	add_side_island(heap_new(TodoDock), TTRC("Todo"), ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_todo_bottom_panel", TTRC("Toggle Todo")));
	add_side_island(heap_new(AiChatDock(host->get_catalogue(), host->get_keys(), host->get_choice(), link_panel)), TTRC("Chat"), ED_SHORTCUT_AND_COMMAND("editor/toggle_chat", TTRC("Toggle Chat")));
	// Recovery mode builds no Movie Maker button, so it offers no menu for it.
	if (!Engine::get_singleton()->is_recovery_mode_hint()) {
		panel_menu->get_popup()->add_separator();
		panel_menu->get_popup()->add_submenu_entity_item(TTRC("Movie Maker"), node.project_run_bar->create_movie_maker_menu());
	}

	node.center_split->connect(SCENE_NAME(resized), member_callable(&node, &EditorNode::_vp_resized));
}
