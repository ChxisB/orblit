/**************************************************************************/
/*  data_table_editor_plugin.h                                            */

#pragma once

#include "core/io/resource.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/box_container.h"

class EditorFileDialog;
class Label;
class LineEdit;
class OptionButton;
class Tree;
class TreeItem;

// A grid for a DataTable in the inspector. Column 0 is the row id and the rest are the table's columns.
// The module is not linked into the editor, so the table is reached through its script-facing methods.
class DataTableEditor final : public VBoxContainer {
	ORBLIT_CLASS(DataTableEditor, VBoxContainer);

	Ref<Resource> table;
	String selected_column;

	Tree *grid = nullptr;
	LineEdit *column_name = nullptr;
	OptionButton *column_type = nullptr;
	Label *status = nullptr;
	EditorFileDialog *import_dialog = nullptr;
	EditorFileDialog *export_dialog = nullptr;

	Dictionary _snapshot() const;
	void _record(const String &in_action_arg, const Dictionary &in_before);
	Error _edit(const String &in_action_arg, const StringName &in_method, const Array &in_args);
	String _next_row_id() const;
	void _fail(Error in_error_arg);
	void _rebuild();
	void _cell_edited();
	void _column_clicked(int in_column, MouseButton in_button);
	void _add_column_pressed();
	void _import_file_selected(const String &in_path);
	void _export_file_selected(const String &in_path);

public:
	void set_table(const Ref<Resource> &in_table_arg);

	Tree *get_grid() const { return grid; }
	String get_status() const;

	Error add_row();
	void remove_selected_row();
	Error add_column(const String &in_name_arg, int in_type_arg);
	void remove_selected_column();
	Error import_text(const String &in_path, const String &in_text);
	String export_text(const String &in_path) const;

	DataTableEditor();
};

class EditorInspectorPluginDataTable final : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginDataTable, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};

class DataTableEditorPlugin final : public EditorPlugin {
	ORBLIT_CLASS(DataTableEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "DataTable"; }

	DataTableEditorPlugin();
};
