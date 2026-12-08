/**************************************************************************/
/*  data_table.h                                                          */

#pragma once

#include "core/io/resource.h"
#include "core/variant/dictionary.h"

// Rows of typed values, found by id. A game keeps its items, enemies or levels here instead of in a JSON
// file. Every row has every column, and every cell holds the type of its column. Text goes in and out
// as CSV or JSON, so the table does no file IO.
class DataTable final : public Resource {
	ORBLIT_CLASS(DataTable, Resource);

	Dictionary columns; // Column name to Variant::Type, in column order.
	Dictionary rows; // Row id to a Dictionary of column name to value, in row order.

	void _assign(const Dictionary &in_columns, const Dictionary &in_rows);

protected:
	static void register_members();

public:
	void set_columns(const Dictionary &in_columns) { _assign(in_columns, rows); }
	Dictionary get_columns() const { return columns.duplicate(true); }
	void set_rows(const Dictionary &in_rows) { _assign(columns, in_rows); }
	Dictionary get_rows() const { return rows.duplicate(true); }

	Error add_column(const String &in_name_arg, int in_type_arg);
	void remove_column(const String &in_name_arg);
	bool has_column(const String &in_name_arg) const { return columns.has(in_name_arg); }
	PackedStringArray get_column_names() const;
	int get_column_type(const String &in_name_arg) const;

	Error add_row(const String &in_id_arg);
	void remove_row(const String &in_id_arg);
	Error rename_row(const String &in_id_arg, const String &in_new_id);
	bool has_row(const String &in_id_arg) const { return rows.has(in_id_arg); }
	PackedStringArray get_row_ids() const;
	int get_row_count() const { return rows.size(); }
	Dictionary get_row(const String &in_id_arg) const;
	Variant get_value(const String &in_id_arg, const String &in_column) const;
	Error set_value(const String &in_id_arg, const String &in_column, const Variant &in_value);

	Error load_csv(const String &in_text);
	String to_csv() const;
	Error load_json(const String &in_text);
	String to_json() const;
};
