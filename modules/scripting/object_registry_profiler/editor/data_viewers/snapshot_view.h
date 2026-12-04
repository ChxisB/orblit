/**************************************************************************/
/*  snapshot_view.h                                                       */

#pragma once

#include "../snapshot_data.h"

#include "scene/ui/control.h"

class Tree;
class TreeItem;

class SnapshotView : public Control {
	ORBLIT_CLASS(SnapshotView, Control);

protected:
	GameStateSnapshot *snapshot_data = nullptr;
	GameStateSnapshot *diff_data = nullptr;

	Vector<TreeItem *> _get_children_recursive(Tree *in_tree_arg);

public:
	String view_name;

	virtual void show_snapshot(GameStateSnapshot *in_data_arg, GameStateSnapshot *in_diff_data = nullptr);
	virtual void clear_snapshot();
	bool is_showing_snapshot(GameStateSnapshot *in_data_arg, GameStateSnapshot *in_diff_data);
};
