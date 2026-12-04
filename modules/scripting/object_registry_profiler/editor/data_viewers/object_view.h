/**************************************************************************/
/*  object_view.h                                                         */

#pragma once

#include "../snapshot_data.h"
#include "shared_controls.h"
#include "snapshot_view.h"

class Tree;
class HSplitContainer;

class SnapshotObjectView : public SnapshotView {
	ORBLIT_CLASS(SnapshotObjectView, SnapshotView);

protected:
	Tree *object_list = nullptr;
	Tree *inbound_tree = nullptr;
	Tree *outbound_tree = nullptr;
	VBoxContainer *object_details = nullptr;
	TreeSortAndFilterBar *filter_bar = nullptr;
	HSplitContainer *objects_view = nullptr;

	HashMap<TreeItem *, SnapshotDataObject *> item_data_map;
	HashMap<SnapshotDataObject *, TreeItem *> data_item_map;
	HashMap<TreeItem *, TreeItem *> reference_item_map;

	void _object_selected();
	void _insert_data(GameStateSnapshot *in_snapshot, const String &in_name_arg);
	Tree *_make_references_list(Control *in_container_arg, const String &in_name_arg, const String &in_col_1, const String &in_col_1_tooltip, const String &in_col_2, const String &in_col_2_tooltip);
	void _reference_selected(Tree *in_source_tree);

public:
	SnapshotObjectView();
	virtual void show_snapshot(GameStateSnapshot *in_data_arg, GameStateSnapshot *in_diff_data) override;
};
