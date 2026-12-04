/**************************************************************************/
/*  replication_editor.h                                                  */

#pragma once

#include "../scene_replication_config.h"

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class ConfirmationDialog;
class MultiplayerSynchronizer;
class AcceptDialog;
class LineEdit;
class Tree;
class TreeItem;
class PropertySelector;
class StageDialog;

class ReplicationEditor : public EditorDock {
	ORBLIT_CLASS(ReplicationEditor, EditorDock);

private:
	MultiplayerSynchronizer *current = nullptr;

	ConfirmationDialog *delete_dialog = nullptr;
	Button *add_pick_button = nullptr;
	Button *add_from_path_button = nullptr;
	LineEdit *np_line_edit = nullptr;

	Label *drop_label = nullptr;

	Ref<SceneReplicationConfig> config;
	EntityPath deleting;

	MarginContainer *tree_mc = nullptr;
	Tree *tree = nullptr;

	PropertySelector *prop_selector = nullptr;
	StageDialog *pick_node = nullptr;
	EntityPath adding_node_path;

	Button *pin = nullptr;

	Ref<Texture2D> _get_class_icon(const Entity *in_node_arg);

	void _add_pressed();
	void _np_text_submitted(const String &in_newtext);
	void _tree_item_edited();
	void _tree_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _update_value(const EntityPath &in_prop, int in_column, int in_checked);
	void _update_config();
	void _dialog_closed(bool in_confirmed);
	void _add_property(const EntityPath &in_property, bool in_spawn, SceneReplicationConfig::ReplicationMode in_mode);

	void _pick_node_filter_text_changed(const String &in_newtext);
	void _pick_node_select_recursive(TreeItem *in_item, const String &in_filter, Vector<Entity *> &in_select_candidates);
	void _pick_node_selected(EntityPath in_path);

	void _pick_new_property();
	void _pick_node_property_selected(String in_name_arg);

	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void _add_sync_property(String in_path);

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	void edit(MultiplayerSynchronizer *in_object);
	MultiplayerSynchronizer *get_current() const { return current; }

	Button *get_pin() { return pin; }
	ReplicationEditor();
};
