/**************************************************************************/
/*  data_table_editor_plugin.cpp                                          */

#include "data_table_editor_plugin.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/variant/variant_utility.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/tree.h"

// The types a column can be created with. Nil is a column that takes any value.
static const Variant::Type COLUMN_TYPES[] = {
	Variant::STRING, Variant::INT, Variant::FLOAT, Variant::BOOL, Variant::VECTOR2,
	Variant::VECTOR3, Variant::COLOR, Variant::ARRAY, Variant::DICTIONARY, Variant::NIL
};

static String type_name(int in_type_arg) {
	return in_type_arg == Variant::NIL ? String("any") : Variant::get_type_name(Variant::Type(in_type_arg));
}

static void fill_cell(TreeItem *in_item, int in_column, int in_type_arg, const Variant &in_value) {
	in_item->set_editable(in_column, true);
	if (in_type_arg == Variant::BOOL) {
		in_item->set_cell_mode(in_column, TreeItem::CELL_MODE_CHECK);
		in_item->set_checked(in_column, in_value);
	} else {
		in_item->set_text(in_column, in_type_arg == Variant::STRING ? String(in_value) : VariantUtilityFunctions::var_to_str(in_value));
	}
}

// Text that is not valid variant text stays a string in an any column.
static Variant read_cell(TreeItem *in_item, int in_column, int in_type_arg) {
	if (in_type_arg == Variant::BOOL) {
		return in_item->is_checked(in_column);
	}
	const String text = in_item->get_text(in_column);
	if (in_type_arg == Variant::STRING) {
		return text;
	}
	const Variant parsed = VariantUtilityFunctions::str_to_var(text);
	if (in_type_arg == Variant::NIL && parsed.get_type() == Variant::NIL) {
		return text;
	}
	return parsed;
}

Dictionary DataTableEditor::_snapshot() const {
	Dictionary snapshot;
	snapshot["columns"] = table->get("columns");
	snapshot["rows"] = table->get("rows");
	return snapshot;
}

void DataTableEditor::_record(const String &in_action_arg, const Dictionary &in_before) {
	status->set_text(String());
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (!undo_redo) {
		return;
	}
	const Dictionary after = _snapshot();
	if (after.recursive_equal(in_before, 0)) {
		return;
	}
	undo_redo->create_action(in_action_arg, UndoRedo::MERGE_DISABLE, table.ptr());
	undo_redo->add_do_property(table.ptr(), "columns", after["columns"]);
	undo_redo->add_do_property(table.ptr(), "rows", after["rows"]);
	undo_redo->add_undo_property(table.ptr(), "columns", in_before["columns"]);
	undo_redo->add_undo_property(table.ptr(), "rows", in_before["rows"]);
	undo_redo->commit_action(false);
}

// The table leaves itself unchanged when an edit fails, so an undo step is recorded only on success.
Error DataTableEditor::_edit(const String &in_action_arg, const StringName &in_method, const Array &in_args) {
	RETURN_VALUE_IF(table.is_null(), ERR_UNCONFIGURED);
	const Dictionary before = _snapshot();
	const Error err = Error(int(table->callv(in_method, in_args)));
	if (err == OK) {
		_record(in_action_arg, before);
	} else {
		_fail(err);
	}
	return err;
}

String DataTableEditor::_next_row_id() const {
	int number = int(table->call("get_row_count")) + 1;
	while (table->call("has_row", vformat("row_%d", number))) {
		number++;
	}
	return vformat("row_%d", number);
}

void DataTableEditor::_fail(Error in_error_arg) {
	switch (in_error_arg) {
		case ERR_ALREADY_EXISTS:
			status->set_text(TTR("That name is already used."));
			break;
		case ERR_PARSE_ERROR:
			status->set_text(TTR("That text is not a table. The Output panel says why."));
			break;
		default:
			status->set_text(TTR("That is not allowed."));
	}
	// The grid still shows the rejected text. Rebuilding inside the edit signal would free the cell being edited.
	member_callable(this, &DataTableEditor::_rebuild).call_deferred();
}

void DataTableEditor::_rebuild() {
	String selected_id;
	if (grid->get_selected()) {
		selected_id = grid->get_selected()->get_metadata(0);
	}
	grid->clear();
	if (table.is_null()) {
		return;
	}
	const Dictionary columns = table->call("get_columns");
	const Dictionary rows = table->call("get_rows");
	if (!columns.has(selected_column)) {
		selected_column = String();
	}

	grid->set_columns(1 + columns.size());
	grid->set_column_titles_visible(true);
	grid->set_column_title(0, TTR("id"));
	const Array names = columns.keys();
	for (int i = 0; i < names.size(); i++) {
		grid->set_column_title(i + 1, vformat("%s : %s", names[i], type_name(columns[names[i]])));
	}

	TreeItem *root = grid->create_item();
	for (const Variant &id : rows.keys()) {
		TreeItem *item = grid->create_item(root);
		item->set_metadata(0, id);
		item->set_text(0, id);
		item->set_editable(0, true);
		const Dictionary row = rows[id];
		for (int i = 0; i < names.size(); i++) {
			fill_cell(item, i + 1, columns[names[i]], row[names[i]]);
		}
		if (String(id) == selected_id) {
			item->select(0);
		}
	}
}

void DataTableEditor::_cell_edited() {
	TreeItem *item = grid->get_edited();
	int column = grid->get_edited_column();
	if (!item) {
		item = grid->get_selected();
		column = grid->get_selected_column();
	}
	if (!item || table.is_null()) {
		return;
	}
	const String id = item->get_metadata(0);
	if (column == 0) {
		_edit(TTR("Rename Row"), "rename_row", { id, item->get_text(0) });
		return;
	}
	const Dictionary columns = table->call("get_columns");
	const Variant name = columns.keys()[column - 1];
	_edit(TTR("Edit Cell"), "set_value", { id, name, read_cell(item, column, columns[name]) });
}

void DataTableEditor::_column_clicked(int in_column, MouseButton in_button) {
	if (table.is_null() || in_column == 0) {
		selected_column = String();
		return;
	}
	const Dictionary columns = table->call("get_columns");
	selected_column = columns.keys()[in_column - 1];
	status->set_text(vformat(TTR("Column %s is selected."), selected_column));
}

void DataTableEditor::_add_column_pressed() {
	add_column(column_name->get_text().strip_edges(), column_type->get_selected_id());
}

void DataTableEditor::_import_file_selected(const String &in_path) {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	if (err != OK) {
		status->set_text(vformat(TTR("Could not read %s."), in_path));
		return;
	}
	import_text(in_path, file->get_as_text());
}

void DataTableEditor::_export_file_selected(const String &in_path) {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	if (err != OK) {
		status->set_text(vformat(TTR("Could not write %s."), in_path));
		return;
	}
	file->store_string(export_text(in_path));
}

void DataTableEditor::set_table(const Ref<Resource> &in_table_arg) {
	if (table.is_valid()) {
		table->disconnect_changed(member_callable(this, &DataTableEditor::_rebuild));
	}
	table = in_table_arg;
	selected_column = String();
	if (table.is_valid()) {
		table->connect_changed(member_callable(this, &DataTableEditor::_rebuild), CONNECT_DEFERRED);
	}
	_rebuild();
}

String DataTableEditor::get_status() const {
	return status->get_text();
}

Error DataTableEditor::add_row() {
	RETURN_VALUE_IF(table.is_null(), ERR_UNCONFIGURED);
	return _edit(TTR("Add Row"), "add_row", { _next_row_id() });
}

void DataTableEditor::remove_selected_row() {
	TreeItem *item = grid->get_selected();
	if (item) {
		_edit(TTR("Remove Row"), "remove_row", { item->get_metadata(0) });
	}
}

Error DataTableEditor::add_column(const String &in_name_arg, int in_type_arg) {
	return _edit(TTR("Add Column"), "add_column", { in_name_arg, in_type_arg });
}

void DataTableEditor::remove_selected_column() {
	if (!selected_column.is_empty()) {
		_edit(TTR("Remove Column"), "remove_column", { selected_column });
		selected_column = String();
	}
}

Error DataTableEditor::import_text(const String &in_path, const String &in_text) {
	return _edit(TTR("Import Table"), in_path.get_extension().to_lower() == "json" ? "load_json" : "load_csv", { in_text });
}

String DataTableEditor::export_text(const String &in_path) const {
	RETURN_VALUE_IF(table.is_null(), String());
	return table->call(in_path.get_extension().to_lower() == "json" ? "to_json" : "to_csv");
}

DataTableEditor::DataTableEditor() {
	HFlowContainer *rows_bar = heap_new(HFlowContainer);
	add_child(rows_bar);

	Button *add_row_button = heap_new(Button);
	add_row_button->set_text(TTR("Add Row"));
	add_row_button->connect(SCENE_NAME(pressed), member_callable(this, &DataTableEditor::add_row));
	rows_bar->add_child(add_row_button);

	Button *remove_row_button = heap_new(Button);
	remove_row_button->set_text(TTR("Remove Row"));
	remove_row_button->connect(SCENE_NAME(pressed), member_callable(this, &DataTableEditor::remove_selected_row));
	rows_bar->add_child(remove_row_button);

	Button *import_button = heap_new(Button);
	import_button->set_text(TTR("Import"));
	rows_bar->add_child(import_button);

	Button *export_button = heap_new(Button);
	export_button->set_text(TTR("Export"));
	rows_bar->add_child(export_button);

	HFlowContainer *columns_bar = heap_new(HFlowContainer);
	add_child(columns_bar);

	column_name = heap_new(LineEdit);
	column_name->set_placeholder(TTR("Column name"));
	column_name->set_custom_minimum_size(Size2(120 * EDSCALE, 0));
	columns_bar->add_child(column_name);

	column_type = heap_new(OptionButton);
	for (const Variant::Type type : COLUMN_TYPES) {
		column_type->add_item(type_name(type), type);
	}
	columns_bar->add_child(column_type);

	Button *add_column_button = heap_new(Button);
	add_column_button->set_text(TTR("Add Column"));
	add_column_button->connect(SCENE_NAME(pressed), member_callable(this, &DataTableEditor::_add_column_pressed));
	columns_bar->add_child(add_column_button);

	Button *remove_column_button = heap_new(Button);
	remove_column_button->set_text(TTR("Remove Column"));
	remove_column_button->set_tooltip_text(TTR("Click a column title to select the column."));
	remove_column_button->connect(SCENE_NAME(pressed), member_callable(this, &DataTableEditor::remove_selected_column));
	columns_bar->add_child(remove_column_button);

	grid = heap_new(Tree);
	grid->set_hide_root(true);
	grid->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	grid->set_custom_minimum_size(Size2(0, 240 * EDSCALE));
	grid->connect("item_edited", member_callable(this, &DataTableEditor::_cell_edited));
	grid->connect("column_title_clicked", member_callable(this, &DataTableEditor::_column_clicked));
	add_child(grid);

	status = heap_new(Label);
	status->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	add_child(status);

	import_dialog = heap_new(EditorFileDialog);
	import_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	import_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	import_dialog->add_filter("*.csv", "CSV");
	import_dialog->add_filter("*.json", "JSON");
	import_dialog->connect("file_selected", member_callable(this, &DataTableEditor::_import_file_selected));
	add_child(import_dialog);
	import_button->connect(SCENE_NAME(pressed), member_callable(static_cast<FileDialog *>(import_dialog), &FileDialog::popup_file_dialog));

	export_dialog = heap_new(EditorFileDialog);
	export_dialog->set_file_mode(FileDialog::FILE_MODE_SAVE_FILE);
	export_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	export_dialog->add_filter("*.csv", "CSV");
	export_dialog->add_filter("*.json", "JSON");
	export_dialog->connect("file_selected", member_callable(this, &DataTableEditor::_export_file_selected));
	add_child(export_dialog);
	export_button->connect(SCENE_NAME(pressed), member_callable(static_cast<FileDialog *>(export_dialog), &FileDialog::popup_file_dialog));
}

bool EditorInspectorPluginDataTable::can_handle(Object *in_object) {
	return in_object->is_class("DataTable");
}

void EditorInspectorPluginDataTable::parse_begin(Object *in_object) {
	Resource *resource = Object::cast_to<Resource>(in_object);
	RETURN_IF_NULL(resource);

	DataTableEditor *editor = heap_new(DataTableEditor);
	editor->set_table(Ref<Resource>(resource));
	add_custom_control(editor);
}

DataTableEditorPlugin::DataTableEditorPlugin() {
	Ref<EditorInspectorPluginDataTable> plugin;
	plugin.instantiate();
	add_inspector_plugin(plugin);
}
