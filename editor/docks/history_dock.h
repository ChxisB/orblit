/**************************************************************************/
/*  history_dock.h                                                        */

#pragma once

#include "editor/docks/editor_dock.h"

class Button;
class ConfigFile;
class EditorUndoRedoManager;
class Tree;

// The list of everything done, oldest at the top, with a mark on where you are.
class HistoryDock : public EditorDock {
	ORBLIT_CLASS(HistoryDock, EditorDock);

	EditorUndoRedoManager *ur_manager;
	Tree *action_list = nullptr;

	Button *current_scene_chip = nullptr;
	Button *global_history_chip = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;

	bool need_refresh = true;
	// How many actions are undone. Rows are numbered newest first, so this is also the current row.
	int current_version = 0;
	int action_count = 0;

	void on_history_changed();
	void refresh_history();
	void on_version_changed();
	void refresh_version();
	void _add_row(int in_index, const String &in_text, const StringName &in_icon, double in_timestamp);
	void _style_rows();
	void _update_times();
	void _row_selected();
	bool _apply_one(bool in_undo);

protected:
	void _notification(int in_notification);

	virtual void save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const override;
	virtual void load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) override;

public:
	// The icon for an action, picked by the first word of its name.
	static StringName get_action_icon(const String &in_name_arg);
	static String get_time_text(double in_seconds_ago);

	void seek_history(int in_index);

	HistoryDock();
};
