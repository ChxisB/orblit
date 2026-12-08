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

	void _assign(const Dictionary &p_columns, const Dictionary &p_rows);

protected:
	static void register_members();

public:
	void set_columns(const Dictionary &p_columns) { _assign(p_columns, rows); }
	Dictionary get_columns() const { return columns.duplicate(true); }
	void set_rows(const Dictionary &p_rows) { _assign(columns, p_rows); }
	Dictionary get_rows() const { return rows.duplicate(true); }

	Error add_column(const String &p_name, int p_type);
	void remove_column(const String &p_name);
	bool has_column(const String &p_name) const { return columns.has(p_name); }
	PackedStringArray get_column_names() const;
	int get_column_type(const String &p_name) const;

	Error add_row(const String &p_id);
	void remove_row(const String &p_id);
	Error rename_row(const String &p_id, const String &p_new_id);
	bool has_row(const String &p_id) const { return rows.has(p_id); }
	PackedStringArray get_row_ids() const;
	int get_row_count() const { return rows.size(); }
	Dictionary get_row(const String &p_id) const;
	Variant get_value(const String &p_id, const String &p_column) const;
	Error set_value(const String &p_id, const String &p_column, const Variant &p_value);

	Error load_csv(const String &p_text);
	String to_csv() const;
	Error load_json(const String &p_text);
	String to_json() const;
};
