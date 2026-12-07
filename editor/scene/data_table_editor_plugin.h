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
	void _record(const String &p_action, const Dictionary &p_before);
	Error _edit(const String &p_action, const StringName &p_method, const Array &p_args);
	String _next_row_id() const;
	void _fail(Error p_error);
	void _rebuild();
	void _cell_edited();
	void _column_clicked(int p_column, MouseButton p_button);
	void _add_column_pressed();
	void _import_file_selected(const String &p_path);
	void _export_file_selected(const String &p_path);

public:
	void set_table(const Ref<Resource> &p_table);

	Tree *get_grid() const { return grid; }
	String get_status() const;

	Error add_row();
	void remove_selected_row();
	Error add_column(const String &p_name, int p_type);
	void remove_selected_column();
	Error import_text(const String &p_path, const String &p_text);
	String export_text(const String &p_path) const;

	DataTableEditor();
};

class EditorInspectorPluginDataTable final : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginDataTable, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *p_object) override;
	virtual void parse_begin(Object *p_object) override;
};

class DataTableEditorPlugin final : public EditorPlugin {
	ORBLIT_CLASS(DataTableEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "DataTable"; }

	DataTableEditorPlugin();
};
