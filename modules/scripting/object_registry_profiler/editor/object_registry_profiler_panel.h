/**************************************************************************/
/*  object_registry_profiler_panel.h                                      */

#pragma once

#include "data_viewers/snapshot_view.h"
#include "snapshot_data.h"

#include "core/containers/lru.h"
#include "core/io/dir_access.h"

class TabContainer;
class Tree;

// UI loaded by the debugger.
class ObjectRegistryProfilerPanel : public Control {
	ORBLIT_CLASS(ObjectRegistryProfilerPanel, Control);

protected:
	static constexpr int SNAPSHOT_CACHE_MAX_SIZE = 10;

	enum OdbProfilerMenuOptions {
		ODB_MENU_RENAME,
		ODB_MENU_SHOW_IN_FOLDER,
		ODB_MENU_DELETE,
	};

	struct PartialSnapshot {
		int total_size;
		Vector<uint8_t> data;
	};

	int next_request_id = 0;
	bool awaiting_debug_break = false;
	bool requested_break_for_snapshot = false;

	Tree *snapshot_list = nullptr;
	Button *take_snapshot = nullptr;
	TabContainer *view_tabs = nullptr;
	PopupMenu *rmb_menu = nullptr;
	OptionButton *diff_button = nullptr;
	HashMap<int, PartialSnapshot> partial_snapshots;

	LocalVector<SnapshotView *> views;
	Ref<GameStateSnapshot> current_snapshot;
	Ref<GameStateSnapshot> diff_snapshot;
	LRUCache<String, Ref<GameStateSnapshot>> snapshot_cache;

	void _request_object_snapshot();
	void _begin_object_snapshot();
	void _on_debug_breaked(bool in_reallydid, bool in_can_debug, const String &in_reason, bool in_has_stackdump);
	void _show_selected_snapshot();
	void _on_snapshot_deselected();
	Ref<DirAccess> _get_and_create_snapshot_storage_dir();
	TreeItem *_add_snapshot_button(const String &in_snapshot_file_name, const String &in_full_file_path);
	void _snapshot_rmb(const Vector2 &in_pos_arg, MouseButton in_button);
	void _rmb_menu_pressed(int in_tool, bool in_confirm_override);
	void _update_view_tabs();
	void _update_diff_items();
	void _update_enabled_diff_items();
	void _edit_snapshot_name();
	void _view_tab_changed(int in_tab_idx);
	String _to_mb(int in_x_arg);

public:
	ObjectRegistryProfilerPanel();

	void receive_snapshot(int in_request_id);
	void show_snapshot(const String &in_snapshot_file_name, const String &in_snapshot_diff_file_name);
	void clear_snapshot(bool in_update_view_tabs = true);
	Ref<GameStateSnapshot> get_snapshot(const String &in_snapshot_file_name);
	void set_enabled(bool in_enabled);
	void add_view(SnapshotView *in_to_add);

	bool handle_debug_message(const String &in_message, const Array &in_data_arg, int in_index);
};
