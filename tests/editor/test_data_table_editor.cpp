/**************************************************************************/
/*  test_data_table_editor.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_data_table_editor)

#ifdef TOOLS_ENABLED

#include "core/object/class_registry.h"
#include "editor/scene/data_table_editor_plugin.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/tree.h"

namespace TestDataTableEditor {

static Ref<Resource> make_table() {
	return Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("DataTable")));
}

// The module can be left out of a build. Editor tests then have no table to show.
#define REQUIRE_DATA_TABLE_MODULE \
	if (!ClassRegistry::can_instantiate("DataTable")) { \
		return; \
	}

static void select_cell(Tree *in_grid, int in_row_arg, int in_column) {
	in_grid->get_root()->get_child(in_row_arg)->select(in_column);
}

TEST_CASE("[Stage][Editor] The data table grid shows ids, typed columns and cells") {
	REQUIRE_DATA_TABLE_MODULE
	Ref<Resource> table = make_table();
	table->call("add_column", "name", Variant::STRING);
	table->call("add_column", "damage", Variant::INT);
	table->call("add_column", "alive", Variant::BOOL);
	table->call("add_row", "sword");
	table->call("set_value", "sword", "damage", 12);

	DataTableEditor *editor = heap_new(DataTableEditor);
	Stage::get_singleton()->get_root()->add_child(editor);
	editor->set_table(table);
	Tree *grid = editor->get_grid();

	CHECK(grid->get_columns() == 4);
	CHECK(grid->get_column_title(0) == "id");
	CHECK(grid->get_column_title(2) == "damage : int");
	TreeItem *row = grid->get_root()->get_child(0);
	CHECK(row->get_text(0) == "sword");
	CHECK(row->get_text(2) == "12");
	CHECK(row->get_cell_mode(3) == TreeItem::CELL_MODE_CHECK);
	CHECK_FALSE(row->is_checked(3));

	heap_delete(editor);
}

TEST_CASE("[Stage][Editor] Editing a cell changes the table, and a bad value is refused") {
	REQUIRE_DATA_TABLE_MODULE
	Ref<Resource> table = make_table();
	table->call("add_column", "damage", Variant::INT);
	table->call("add_column", "alive", Variant::BOOL);
	DataTableEditor *editor = heap_new(DataTableEditor);
	Stage::get_singleton()->get_root()->add_child(editor);
	editor->set_table(table);
	CHECK(editor->add_row() == OK);
	CHECK(editor->add_row() == OK);
	MessageQueue::get_singleton()->flush();
	Tree *grid = editor->get_grid();
	CHECK(grid->get_root()->get_child_count() == 2);

	SUBCASE("a number cell takes a number") {
		select_cell(grid, 0, 1);
		grid->get_root()->get_child(0)->set_text(1, "12");
		grid->emit_signal("item_edited");
		CHECK(int(table->call("get_value", "row_1", "damage")) == 12);
	}

	SUBCASE("a bool cell follows its check box") {
		select_cell(grid, 0, 2);
		grid->get_root()->get_child(0)->set_checked(2, true);
		grid->emit_signal("item_edited");
		CHECK(bool(table->call("get_value", "row_1", "alive")));
	}

	SUBCASE("text in a number cell is refused and the grid shows the old value again") {
		select_cell(grid, 0, 1);
		grid->get_root()->get_child(0)->set_text(1, "many");
		grid->emit_signal("item_edited");
		CHECK(int(table->call("get_value", "row_1", "damage")) == 0);
		CHECK_FALSE(editor->get_status().is_empty());
		MessageQueue::get_singleton()->flush();
		CHECK(grid->get_root()->get_child(0)->get_text(1) == "0");
	}

	SUBCASE("renaming a row to an id in use is refused") {
		select_cell(grid, 1, 0);
		grid->get_root()->get_child(1)->set_text(0, "row_1");
		grid->emit_signal("item_edited");
		CHECK(table->call("has_row", "row_2"));
		CHECK_FALSE(editor->get_status().is_empty());
	}

	SUBCASE("renaming a row to a new id keeps it") {
		select_cell(grid, 1, 0);
		grid->get_root()->get_child(1)->set_text(0, "shield");
		grid->emit_signal("item_edited");
		CHECK(table->call("has_row", "shield"));
		CHECK_FALSE(table->call("has_row", "row_2"));
		CHECK(editor->get_status().is_empty());
	}

	heap_delete(editor);
}

TEST_CASE("[Stage][Editor] The toolbar adds and removes rows and columns") {
	REQUIRE_DATA_TABLE_MODULE
	Ref<Resource> table = make_table();
	DataTableEditor *editor = heap_new(DataTableEditor);
	Stage::get_singleton()->get_root()->add_child(editor);
	editor->set_table(table);

	CHECK(editor->add_column("name", Variant::STRING) == OK);
	CHECK(editor->add_column("name", Variant::STRING) == ERR_ALREADY_EXISTS);
	CHECK(editor->add_column("", Variant::STRING) == ERR_INVALID_PARAMETER);
	CHECK(editor->add_column("tag", Variant::NIL) == OK);
	CHECK(editor->add_row() == OK);
	MessageQueue::get_singleton()->flush();
	Tree *grid = editor->get_grid();
	CHECK(grid->get_columns() == 3);
	CHECK(grid->get_column_title(2) == "tag : any");

	SUBCASE("a selected row is removed") {
		select_cell(grid, 0, 0);
		editor->remove_selected_row();
		CHECK(int(table->call("get_row_count")) == 0);
	}

	SUBCASE("a clicked column title selects the column for removal") {
		grid->emit_signal("column_title_clicked", 1, int(MouseButton::LEFT));
		editor->remove_selected_column();
		CHECK_FALSE(table->call("has_column", "name"));
		CHECK(table->call("has_column", "tag"));
	}

	SUBCASE("removing a column with none selected does nothing") {
		editor->remove_selected_column();
		CHECK(int(table->call("get_column_names").operator PackedStringArray().size()) == 2);
	}

	heap_delete(editor);
}

TEST_CASE("[Stage][Editor] The grid imports and exports CSV and JSON by file extension") {
	REQUIRE_DATA_TABLE_MODULE
	Ref<Resource> table = make_table();
	DataTableEditor *editor = heap_new(DataTableEditor);
	Stage::get_singleton()->get_root()->add_child(editor);
	editor->set_table(table);

	CHECK(editor->import_text("items.csv", "id,name,damage:int\nsword,Sword,12\n") == OK);
	MessageQueue::get_singleton()->flush();
	CHECK(editor->get_grid()->get_root()->get_child(0)->get_text(2) == "12");
	CHECK(editor->export_text("items.csv").begins_with("id,name:String,damage:int"));
	CHECK(editor->export_text("items.json").begins_with("{"));

	CHECK(editor->import_text("items.json", "[{\"id\":\"axe\",\"damage\":7}]") == OK);
	CHECK(table->call("has_row", "axe"));
	CHECK_FALSE(table->call("has_row", "sword"));

	MUTE_ERROR_PRINTING
	CHECK(editor->import_text("items.csv", "id,a,a\nx,1,2") != OK);
	UNMUTE_ERROR_PRINTING
	CHECK(table->call("has_row", "axe"));

	heap_delete(editor);
}

} // namespace TestDataTableEditor

#endif // TOOLS_ENABLED
