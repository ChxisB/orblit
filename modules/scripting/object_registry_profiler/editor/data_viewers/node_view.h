/**************************************************************************/
/*  node_view.h                                                           */

#pragma once

#include "../snapshot_data.h"
#include "shared_controls.h"
#include "snapshot_view.h"

class Tree;

// When diffing in split view, we have two trees/filters
// so this struct is used to group their properties together.
struct NodeTreeElements {
	NodeTreeElements() {
		tree = nullptr;
		filter_bar = nullptr;
		root = nullptr;
	}
	Tree *tree = nullptr;
	TreeSortAndFilterBar *filter_bar = nullptr;
	VBoxContainer *root = nullptr;
};

class SnapshotNodeView : public SnapshotView {
	ORBLIT_CLASS(SnapshotNodeView, SnapshotView);

	enum DiffGroup {
		DIFF_GROUP_NONE,
		DIFF_GROUP_ADDED,
		DIFF_GROUP_REMOVED
	};

	NodeTreeElements main_tree;
	NodeTreeElements diff_tree;
	Tree *active_tree = nullptr;
	PopupMenu *choose_object_menu = nullptr;
	bool combined_diff_view = true;
	HashMap<TreeItem *, LocalVector<SnapshotDataObject *>> tree_item_data;

	void _node_selected(Tree *in_tree_selected_from);
	void _notification(int in_what);
	NodeTreeElements _make_node_tree(const String &in_tree_name);
	void _apply_filters();
	void _refresh_icons();
	void _toggle_diff_mode(bool in_state_arg);
	void _choose_object_pressed(int in_object_idx, bool in_confirm_override);
	void _show_choose_object_menu();

	void _add_snapshot_to_tree(Tree *in_tree_arg, GameStateSnapshot *in_snapshot, DiffGroup in_diff_group = DIFF_GROUP_NONE);
	void _add_children_to_tree(TreeItem *in_parent_item, SnapshotDataObject *in_data_arg, DiffGroup in_diff_group = DIFF_GROUP_NONE);
	TreeItem *_add_item_to_tree(Tree *in_tree_arg, TreeItem *in_parent, const String &in_item_name, DiffGroup in_diff_group = DIFF_GROUP_NONE);
	TreeItem *_add_item_to_tree(Tree *in_tree_arg, TreeItem *in_parent, SnapshotDataObject *in_data_arg, DiffGroup in_diff_group = DIFF_GROUP_NONE);

public:
	SnapshotNodeView();
	virtual void show_snapshot(GameStateSnapshot *in_data_arg, GameStateSnapshot *in_diff_data) override;
	virtual void clear_snapshot() override;
};
