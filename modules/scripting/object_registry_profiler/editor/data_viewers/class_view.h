/**************************************************************************/
/*  class_view.h                                                          */

#pragma once

#include "../snapshot_data.h"
#include "snapshot_view.h"

class Tree;
class TreeItem;

struct ClassData {
	ClassData() {}
	ClassData(const String &in_name_arg, const String &in_parent) :
			class_name(in_name_arg), parent_class_name(in_parent) {}
	String class_name;
	String parent_class_name;
	HashSet<String> child_classes;
	LocalVector<SnapshotDataObject *> instances;
	TreeItem *tree_node = nullptr;
	HashMap<GameStateSnapshot *, int> recursive_instance_count_cache;

	int instance_count(GameStateSnapshot *in_snapshot = nullptr);
	int get_recursive_instance_count(HashMap<String, ClassData> &in_all_classes, GameStateSnapshot *in_snapshot = nullptr);
};

class SnapshotClassView : public SnapshotView {
	ORBLIT_CLASS(SnapshotClassView, SnapshotView);

protected:
	Tree *class_tree = nullptr;
	Tree *object_list = nullptr;
	Tree *diff_object_list = nullptr;

	void _object_selected(Tree *in_tree_arg);
	void _class_selected();
	void _add_objects_to_class_map(HashMap<String, ClassData> &in_class_map, GameStateSnapshot *in_objects);
	void _notification(int in_what);

	Tree *_make_object_list_tree(const String &in_column_name);
	void _populate_object_list(GameStateSnapshot *in_snapshot, Tree *in_list_arg, const String &in_name_base);
	void _update_lists();

public:
	SnapshotClassView();
	virtual void show_snapshot(GameStateSnapshot *in_data_arg, GameStateSnapshot *in_diff_data) override;
};
