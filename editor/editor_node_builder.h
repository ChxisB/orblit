/**************************************************************************/
/*  editor_node_builder.h                                                 */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/stage/entity.h"

class DockSplitContainer;
class Control;
class DockTabContainer;
class EditorAudioBuses;
class EditorNode;
class EditorPanelMenu;
class FileSystemDock;
class HBoxContainer;
class Panel;
class Shortcut;
class VBoxContainer;

// Adds a child and hands it back, so a member can be set in the same statement.
template <typename T>
T *make_child(Entity *in_parent, T *in_child) {
	in_parent->add_child(in_child);
	return in_child;
}

// Builds the widgets and services of the editor in the order the editor needs them. The steps share a few
// widgets that only exist during start up, so they live here and not in the node. Nothing here runs after
// the node is built.
class EditorNodeBuilder final {
	static constexpr int PANEL_BUTTON_SIZE = 36;
	static constexpr int SIDE_PANEL_WIDTH = 340;
	static constexpr int SIDE_DOCK_WIDTH = 280;

	EditorNode &node;

	Control *view_layer = nullptr;
	Panel *screen_ring = nullptr;
	HBoxContainer *content_row = nullptr;
	VBoxContainer *scene_column = nullptr;
	DockSplitContainer *main_vsplit = nullptr;
	DockSplitContainer *bottom_hsplit = nullptr;
	LocalVector<DockTabContainer *> dock_slots;
	FileSystemDock *filesystem_dock = nullptr;
	EditorAudioBuses *audio_bus_editor = nullptr;
	EditorPanelMenu *panel_menu = nullptr;
	bool can_expand_into_title = false;

	void configure_engine();
	void connect_core_signals();
	void register_selection_shortcuts();
	void apply_editor_settings();
	void register_importers();
	void register_inspector_plugins();
	void create_core_services();

	void create_root_panels();
	void create_content_area();
	void create_dock_slots();
	void create_dock_manager();
	void create_timers();
	void create_center_island();
	void create_main_screen();
	void create_tool_dialogs();
	void register_menu_shortcuts();

	void create_menu_bar();
	void create_project_button();
	void create_title_bar_controls();
	void create_renderer_selector();
	void fill_renderer_selector();
	void create_header_controls();
	void create_header_widgets();
	void create_bottom_panel();
	void create_docks();
	void create_bottom_docks();
	void create_side_islands();
	void add_side_island(Control *in_content, const String &in_name, const Ref<Shortcut> &in_shortcut);
	void create_confirmation_dialogs();
	void create_android_dialogs();
	void create_file_dialogs();
	void create_background_services();
	void create_disk_changed_dialog();
	void create_editor_plugins();
	void create_registered_plugins();
	void create_preview_generators();
	void create_conversion_plugins();
	void create_plugin_lists();
	void create_export_plugins();
	void activate_editing();
	void create_late_dialogs();
	void connect_filesystem_signals();
	void create_project_prompts();
	void finish_startup();
	void create_default_layout();

public:
	explicit EditorNodeBuilder(EditorNode &in_node) :
			node(in_node) {}

	void build();
};
