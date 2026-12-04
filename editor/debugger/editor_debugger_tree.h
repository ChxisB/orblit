/**************************************************************************/
/*  editor_debugger_tree.h                                                */

#pragma once

#include "scene/ui/tree.h"

class AcceptDialog;
class SceneDebuggerTree;
class EditorFileDialog;

class EditorDebuggerTree : public Tree {
	ORBLIT_CLASS(EditorDebuggerTree, Tree);

private:
	struct ParentItem {
		TreeItem *tree_item;
		int child_count;
		bool matches_filter;

		ParentItem(TreeItem *in_tree_item = nullptr, int in_child_count = 0, bool in_matches_filter = false) {
			tree_item = in_tree_item;
			child_count = in_child_count;
			matches_filter = in_matches_filter;
		}
	};

	enum ItemMenu {
		ITEM_MENU_SAVE_REMOTE_NODE,
		ITEM_MENU_COPY_ENTITY_PATH,
		ITEM_MENU_EXPAND_COLLAPSE,
	};

	TypedArray<uint64_t> inspected_object_ids;
	int debugger_id = 0;
	bool new_session = false;
	bool updating_scene_tree = false;
	bool scrolling_to_item = false;
	bool notify_selection_queued = false;
	bool selection_surpassed_limit = false;
	HashSet<ObjectID> unfold_cache;
	HashSet<ObjectID> selection_cache;
	PopupMenu *item_menu = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	AcceptDialog *accept = nullptr;
	String last_filter;

	void _scene_tree_folded(Object *in_obj);
	void _scene_tree_selected();
	void _scene_tree_selection_changed(TreeItem *in_item, int in_column, bool in_selected);
	void _scene_tree_nothing_selected();
	void _notify_selection_changed();
	void _scene_tree_rmb_selected(const Vector2 &in_position, MouseButton in_button);
	void _item_menu_id_pressed(int in_option);
	void _file_selected(const String &in_file);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	enum Button {
		BUTTON_SUBSCENE = 0,
		BUTTON_VISIBILITY = 1,
	};

	virtual Variant get_drag_data(const Point2 &in_point) override;

	void set_new_session();
	void update_icon_max_width();
	String get_selected_path();
	ObjectID get_selected_object();
	int get_current_debugger() { return debugger_id; }
	inline TypedArray<uint64_t> get_selection() const { return inspected_object_ids.duplicate(); }
	void update_scene_tree(const SceneDebuggerTree *in_tree_arg, int in_debugger);
	void select_nodes(const TypedArray<int64_t> &in_ids);
	void clear_selection();

	EditorDebuggerTree();
};
