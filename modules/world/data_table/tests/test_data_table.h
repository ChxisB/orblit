/**************************************************************************/
/*  test_data_table.h                                                     */

#pragma once

#include "../data_table.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestDataTable {

static Ref<DataTable> make_items() {
	Ref<DataTable> table;
	table.instantiate();
	CHECK(table->add_column("name", Variant::STRING) == OK);
	CHECK(table->add_column("damage", Variant::INT) == OK);
	CHECK(table->add_column("weight", Variant::FLOAT) == OK);
	CHECK(table->add_column("tint", Variant::COLOR) == OK);
	CHECK(table->add_row("sword") == OK);
	CHECK(table->add_row("bow") == OK);
	return table;
}

TEST_CASE("[DataTable] A new row holds the default of each column") {
	Ref<DataTable> table = make_items();
	CHECK(table->get_row_count() == 2);
	CHECK(table->get_value("sword", "name") == Variant(""));
	CHECK(table->get_value("sword", "damage") == Variant(0));
	CHECK(table->get_value("sword", "tint") == Variant(Color()));
	// A column added later fills the rows that are already there.
	CHECK(table->add_column("rare", Variant::BOOL) == OK);
	CHECK(table->get_value("bow", "rare") == Variant(false));
}

TEST_CASE("[DataTable] Bad ids, columns and types are refused") {
	Ref<DataTable> table = make_items();
	CHECK(table->add_row("") == ERR_INVALID_PARAMETER);
	CHECK(table->add_row("sword") == ERR_ALREADY_EXISTS);
	CHECK(table->add_column("", Variant::INT) == ERR_INVALID_PARAMETER);
	CHECK(table->add_column("damage", Variant::INT) == ERR_ALREADY_EXISTS);
	CHECK(table->add_column("owner", Variant::OBJECT) == ERR_INVALID_PARAMETER);
	CHECK(table->add_column("owner", 999) == ERR_INVALID_PARAMETER);
	CHECK(table->get_column_names().size() == 4);
}

TEST_CASE("[DataTable] A value is converted to its column or refused") {
	Ref<DataTable> table = make_items();
	CHECK(table->set_value("sword", "damage", 12) == OK);
	CHECK(table->get_value("sword", "damage") == Variant(12));
	CHECK(table->set_value("sword", "weight", 3) == OK);
	CHECK(table->get_value("sword", "weight").get_type() == Variant::FLOAT);
	CHECK(table->set_value("sword", "damage", "twelve") == ERR_INVALID_PARAMETER);
	CHECK(table->set_value("sword", "damage", Variant()) == ERR_INVALID_PARAMETER);
	CHECK(table->get_value("sword", "damage") == Variant(12));
	CHECK(table->set_value("axe", "damage", 1) == ERR_DOES_NOT_EXIST);
	CHECK(table->set_value("sword", "reach", 1) == ERR_DOES_NOT_EXIST);
}

TEST_CASE("[DataTable] A copy of a row does not write back") {
	Ref<DataTable> table = make_items();
	Dictionary row = table->get_row("sword");
	row["damage"] = 99;
	CHECK(table->get_value("sword", "damage") == Variant(0));
	CHECK(table->get_row("axe").is_empty());
}

TEST_CASE("[DataTable] Removing a column and renaming a row keep the rest in order") {
	Ref<DataTable> table = make_items();
	CHECK(table->add_row("axe") == OK);
	table->remove_column("weight");
	CHECK(table->get_column_names() == PackedStringArray({ "name", "damage", "tint" }));
	CHECK(!table->get_row("sword").has("weight"));
	CHECK(table->rename_row("bow", "longbow") == OK);
	CHECK(table->get_row_ids() == PackedStringArray({ "sword", "longbow", "axe" }));
	CHECK(table->rename_row("longbow", "axe") == ERR_ALREADY_EXISTS);
	CHECK(table->rename_row("longbow", "") == ERR_INVALID_PARAMETER);
	CHECK(table->rename_row("spear", "pike") == ERR_DOES_NOT_EXIST);
	table->remove_row("sword");
	CHECK(table->get_row_ids() == PackedStringArray({ "longbow", "axe" }));
}

TEST_CASE("[DataTable] Stored columns and rows are made consistent on load") {
	Ref<DataTable> table;
	table.instantiate();
	Dictionary columns;
	columns["name"] = Variant::STRING;
	columns["damage"] = Variant::INT;
	columns[""] = Variant::INT;
	columns["owner"] = Variant::OBJECT;
	Dictionary sword;
	sword["name"] = "Sword";
	sword["damage"] = "not a number";
	sword["stray"] = 1;
	Dictionary rows;
	rows["sword"] = sword;
	rows["empty"] = 5;
	rows[""] = Dictionary();
	table->set_columns(columns);
	table->set_rows(rows);
	CHECK(table->get_column_names() == PackedStringArray({ "name", "damage" }));
	CHECK(table->get_row_ids() == PackedStringArray({ "sword", "empty" }));
	CHECK(table->get_value("sword", "name") == Variant("Sword"));
	CHECK(table->get_value("sword", "damage") == Variant(0));
	CHECK(!table->get_row("sword").has("stray"));
	CHECK(table->get_value("empty", "name") == Variant(""));
}

TEST_CASE("[DataTable] CSV round trips every cell, quotes and typed values included") {
	Ref<DataTable> table = make_items();
	CHECK(table->add_column("tags", Variant::ARRAY) == OK);
	CHECK(table->set_value("sword", "name", "Sword, \"long\"\nedge") == OK);
	CHECK(table->set_value("sword", "damage", 12) == OK);
	CHECK(table->set_value("sword", "weight", 2.5) == OK);
	CHECK(table->set_value("sword", "tint", Color(1, 0, 0, 1)) == OK);
	CHECK(table->set_value("bow", "tags", Array({ "ranged", 2 })) == OK);

	const String csv = table->to_csv();
	CHECK(csv.begins_with("id,name:String,damage:int,weight:float,tint:Color,tags:Array\n"));

	Ref<DataTable> loaded;
	loaded.instantiate();
	CHECK(loaded->load_csv(csv) == OK);
	CHECK(loaded->get_column_names() == table->get_column_names());
	CHECK(loaded->get_row_ids() == table->get_row_ids());
	CHECK(loaded->get_value("sword", "name") == Variant("Sword, \"long\"\nedge"));
	CHECK(loaded->get_value("sword", "damage") == Variant(12));
	CHECK(loaded->get_value("sword", "weight") == Variant(2.5));
	CHECK(loaded->get_value("sword", "tint") == Variant(Color(1, 0, 0, 1)));
	CHECK(loaded->get_value("bow", "tags") == Variant(Array({ "ranged", 2 })));
	CHECK(loaded->to_csv() == csv);
}

TEST_CASE("[DataTable] CSV from a spreadsheet reads plain headers as text") {
	Ref<DataTable> table;
	table.instantiate();
	CHECK(table->load_csv("id,name,damage:int\r\nsword,Sword,12\r\nbow,Bow,\r\n") == OK);
	CHECK(table->get_column_type("name") == Variant::STRING);
	CHECK(table->get_column_type("damage") == Variant::INT);
	CHECK(table->get_value("sword", "damage") == Variant(12));
	CHECK(table->get_value("bow", "damage") == Variant(0));
	// A short row takes defaults for the cells it lacks.
	CHECK(table->load_csv("id,name,damage:int\nsword,Sword") == OK);
	CHECK(table->get_value("sword", "damage") == Variant(0));
}

TEST_CASE("[DataTable] A bad CSV is refused and leaves the table as it was") {
	Ref<DataTable> table = make_items();
	MUTE_ERROR_PRINTING
	CHECK(table->load_csv("") == ERR_PARSE_ERROR);
	CHECK(table->load_csv("id,name:Wat\nsword,Sword") == ERR_PARSE_ERROR);
	CHECK(table->load_csv("id,name,name\nsword,a,b") == ERR_PARSE_ERROR);
	CHECK(table->load_csv("id,damage:int\nsword,12\nsword,13") == ERR_PARSE_ERROR);
	CHECK(table->load_csv("id,damage:int\nsword,lots") == ERR_PARSE_ERROR);
	CHECK(table->load_csv("id,damage:int\n,12") == ERR_PARSE_ERROR);
	UNMUTE_ERROR_PRINTING
	CHECK(table->get_row_count() == 2);
	CHECK(table->get_column_names().size() == 4);
}

TEST_CASE("[DataTable] JSON keyed by id gives typed columns") {
	Ref<DataTable> table;
	table.instantiate();
	CHECK(table->load_json(R"({
		"sword": {"name": "Sword", "damage": 12, "weight": 2.5, "rare": false, "tags": ["sharp"]},
		"bow": {"name": "Bow", "damage": 8, "weight": 1, "rare": true}
	})") == OK);
	CHECK(table->get_row_ids() == PackedStringArray({ "sword", "bow" }));
	CHECK(table->get_column_type("name") == Variant::STRING);
	CHECK(table->get_column_type("damage") == Variant::INT);
	CHECK(table->get_column_type("weight") == Variant::FLOAT);
	CHECK(table->get_column_type("rare") == Variant::BOOL);
	CHECK(table->get_column_type("tags") == Variant::NIL);
	CHECK(table->get_value("sword", "damage") == Variant(12));
	CHECK(table->get_value("bow", "weight") == Variant(1.0));
	CHECK(table->get_value("sword", "tags") == Variant(Array({ "sharp" })));
}

TEST_CASE("[DataTable] JSON as a list of objects takes the id from each") {
	Ref<DataTable> table;
	table.instantiate();
	CHECK(table->load_json(R"([{"id": "sword", "damage": 12}, {"id": "bow", "damage": null}, {"id": "axe"}])") == OK);
	CHECK(table->get_row_ids() == PackedStringArray({ "sword", "bow", "axe" }));
	CHECK(table->get_column_names() == PackedStringArray({ "damage" }));
	CHECK(table->get_column_type("damage") == Variant::INT);
	CHECK(table->get_value("bow", "damage") == Variant(0));
}

TEST_CASE("[DataTable] JSON written by the table loads back with the same values") {
	Ref<DataTable> table = make_items();
	CHECK(table->set_value("sword", "name", "Sword") == OK);
	CHECK(table->set_value("sword", "damage", 12) == OK);
	CHECK(table->set_value("sword", "weight", 2.5) == OK);
	Ref<DataTable> loaded;
	loaded.instantiate();
	CHECK(loaded->load_json(table->to_json()) == OK);
	CHECK(loaded->get_row_ids() == table->get_row_ids());
	CHECK(loaded->get_value("sword", "name") == Variant("Sword"));
	CHECK(loaded->get_value("sword", "damage") == Variant(12));
	CHECK(loaded->get_value("sword", "weight") == Variant(2.5));
	// JSON has no color, so the cell comes back as the text of one.
	CHECK(loaded->get_column_type("tint") == Variant::STRING);
}

TEST_CASE("[DataTable] A bad JSON is refused and leaves the table as it was") {
	Ref<DataTable> table = make_items();
	MUTE_ERROR_PRINTING
	CHECK(table->load_json("{") == ERR_PARSE_ERROR);
	CHECK(table->load_json("5") == ERR_PARSE_ERROR);
	CHECK(table->load_json(R"({"sword": 5})") == ERR_PARSE_ERROR);
	CHECK(table->load_json(R"([{"damage": 5}])") == ERR_PARSE_ERROR);
	CHECK(table->load_json(R"([{"id": "a"}, {"id": "a"}])") == ERR_PARSE_ERROR);
	UNMUTE_ERROR_PRINTING
	CHECK(table->get_row_count() == 2);
}

TEST_CASE("[DataTable] A change sends the changed signal") {
	Ref<DataTable> table = make_items();
	SIGNAL_WATCH(*table, CoreStringName(changed));
	CHECK(table->set_value("sword", "damage", 3) == OK);
	Array empty_args = { {} };
	SIGNAL_CHECK("changed", empty_args);
	SIGNAL_UNWATCH(*table, CoreStringName(changed));
}

TEST_CASE("[DataTable] A float with a fraction does not fit an int column") {
	Ref<DataTable> table = make_items();
	CHECK(table->set_value("sword", "damage", 2.7) == ERR_INVALID_PARAMETER);
	CHECK(table->set_value("sword", "damage", Math::INF) == ERR_INVALID_PARAMETER);
	CHECK(table->set_value("sword", "damage", 3.0) == OK);
	CHECK(table->get_value("sword", "damage") == Variant(3));
	MUTE_ERROR_PRINTING
	CHECK(table->load_csv("id,damage:int\nsword,2.7\n") == ERR_PARSE_ERROR);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[DataTable] An any column refuses what no column holds, and CSV builds no object") {
	Ref<DataTable> table;
	table.instantiate();
	CHECK(table->add_column("extra", Variant::NIL) == OK);
	CHECK(table->add_row("a") == OK);
	Ref<RefCounted> object;
	object.instantiate();
	CHECK(table->set_value("a", "extra", object) == ERR_INVALID_PARAMETER);
	CHECK(table->set_value("a", "extra", "text") == OK);
	MUTE_ERROR_PRINTING
	CHECK(table->load_csv("id,extra:Nil\na,\"Object(RefCounted)\"\n") == ERR_PARSE_ERROR);
	UNMUTE_ERROR_PRINTING
	CHECK(table->get_value("a", "extra") == Variant("text"));
}

TEST_CASE("[DataTable] What the table gives out is a copy, and a column name has no colon") {
	Ref<DataTable> table = make_items();
	Dictionary rows = table->get_rows();
	Dictionary sword = rows["sword"];
	sword["damage"] = "broken";
	table->get_columns().clear();
	table->get_row("bow")["damage"] = "broken";
	CHECK(table->get_value("sword", "damage") == Variant(0));
	CHECK(table->get_value("bow", "damage") == Variant(0));
	CHECK(table->has_column("damage"));

	CHECK(table->add_column("hp:max", Variant::INT) == ERR_INVALID_PARAMETER);
	Dictionary columns;
	columns["hp:max"] = Variant::INT;
	columns["gold"] = "int";
	table->set_columns(columns);
	CHECK(table->get_column_names().is_empty());
}

TEST_CASE("[DataTable] The stored columns and rows put a table back as it was") {
	Ref<DataTable> table = make_items();
	const Dictionary columns = table->get_columns().duplicate(true);
	const Dictionary rows = table->get_rows().duplicate(true);
	table->remove_column("damage");
	table->remove_row("bow");
	CHECK(table->add_column("rarity", Variant::INT) == OK);

	table->set("columns", columns);
	table->set("rows", rows);
	CHECK(table->get_columns().recursive_equal(columns, 0));
	CHECK(table->get_rows().recursive_equal(rows, 0));
	CHECK(table->has_row("bow"));
	CHECK_FALSE(table->has_column("rarity"));
}

} // namespace TestDataTable
