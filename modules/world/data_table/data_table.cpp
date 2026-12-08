/**************************************************************************/
/*  data_table.cpp                                                        */

#include "data_table.h"

#include "core/io/file_access_memory.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "core/variant/variant_utility.h"

// An object, a callable, a signal or a RID cannot be written as text, so no column holds one.
static bool is_cell_type(int in_type_arg) {
	return in_type_arg >= Variant::NIL && in_type_arg < Variant::VARIANT_MAX && in_type_arg != Variant::OBJECT && in_type_arg != Variant::CALLABLE && in_type_arg != Variant::SIGNAL && in_type_arg != Variant::RID;
}

static Variant default_for(int in_type_arg) {
	Variant value;
	if (in_type_arg != Variant::NIL) {
		Callable::CallError error;
		Variant::construct(Variant::Type(in_type_arg), value, nullptr, 0, error);
	}
	return value;
}

// A column name is written before a colon in a CSV header.
static bool is_column_name(const String &in_name_arg) {
	return !in_name_arg.is_empty() && !in_name_arg.contains_char(':');
}

// Converts only between types Variant converts without loss of meaning. A null never fits a typed column,
// and an any column still refuses the types no column holds.
static bool coerce(int in_type_arg, const Variant &in_value, Variant &out_out) {
	if (!is_cell_type(in_value.get_type())) {
		return false;
	}
	if (in_type_arg == Variant::NIL || in_value.get_type() == in_type_arg) {
		out_out = in_value.duplicate(true);
		return true;
	}
	if (!Variant::can_convert_strict(in_value.get_type(), Variant::Type(in_type_arg))) {
		return false;
	}
	if (in_type_arg == Variant::INT && in_value.get_type() == Variant::FLOAT) {
		const double number = in_value;
		if (!Math::is_finite(number) || Math::floor(number) != number) {
			return false;
		}
	}
	const Variant *args[1] = { &in_value };
	Callable::CallError error;
	Variant::construct(Variant::Type(in_type_arg), out_out, args, 1, error);
	return error.error == Callable::CallError::CALL_OK;
}

static Error parse_failed(const String &in_where, const String &in_what) {
	PRINT_WARNING(vformat("DataTable: %s: %s.", in_where, in_what));
	return ERR_PARSE_ERROR;
}

void DataTable::_assign(const Dictionary &in_columns, const Dictionary &in_rows) {
	Dictionary new_columns;
	for (const Variant &key : in_columns.keys()) {
		if (key.get_type() == Variant::STRING && in_columns[key].get_type() == Variant::INT && is_column_name(key) && is_cell_type(in_columns[key])) {
			new_columns[key] = in_columns[key];
		}
	}
	Dictionary new_rows;
	for (const Variant &key : in_rows.keys()) {
		const String id = key;
		if (id.is_empty()) {
			continue;
		}
		Dictionary source = in_rows[key].get_type() == Variant::DICTIONARY ? Dictionary(in_rows[key]) : Dictionary();
		Dictionary row;
		for (const Variant &column : new_columns.keys()) {
			Variant value;
			if (!source.has(column) || !coerce(new_columns[column], source[column], value)) {
				value = default_for(new_columns[column]);
			}
			row[column] = value;
		}
		new_rows[id] = row;
	}
	columns = new_columns;
	rows = new_rows;
	emit_changed();
}

Error DataTable::add_column(const String &in_name_arg, int in_type_arg) {
	if (!is_column_name(in_name_arg) || !is_cell_type(in_type_arg)) {
		return ERR_INVALID_PARAMETER;
	}
	if (columns.has(in_name_arg)) {
		return ERR_ALREADY_EXISTS;
	}
	columns[in_name_arg] = in_type_arg;
	for (const Variant &id : rows.keys()) {
		Dictionary row = rows[id];
		row[in_name_arg] = default_for(in_type_arg);
	}
	emit_changed();
	return OK;
}

void DataTable::remove_column(const String &in_name_arg) {
	if (!columns.erase(in_name_arg)) {
		return;
	}
	for (const Variant &id : rows.keys()) {
		Dictionary row = rows[id];
		row.erase(in_name_arg);
	}
	emit_changed();
}

PackedStringArray DataTable::get_column_names() const {
	PackedStringArray names;
	for (const Variant &key : columns.keys()) {
		names.push_back(key);
	}
	return names;
}

int DataTable::get_column_type(const String &in_name_arg) const {
	return columns.get(in_name_arg, -1);
}

Error DataTable::add_row(const String &in_id_arg) {
	if (in_id_arg.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	if (rows.has(in_id_arg)) {
		return ERR_ALREADY_EXISTS;
	}
	Dictionary row;
	for (const Variant &column : columns.keys()) {
		row[column] = default_for(columns[column]);
	}
	rows[in_id_arg] = row;
	emit_changed();
	return OK;
}

void DataTable::remove_row(const String &in_id_arg) {
	if (rows.erase(in_id_arg)) {
		emit_changed();
	}
}

Error DataTable::rename_row(const String &in_id_arg, const String &in_new_id) {
	if (!rows.has(in_id_arg)) {
		return ERR_DOES_NOT_EXIST;
	}
	if (in_new_id.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	if (in_id_arg == in_new_id) {
		return OK;
	}
	if (rows.has(in_new_id)) {
		return ERR_ALREADY_EXISTS;
	}
	// Dictionary keeps insertion order, so the row keeps its place by rebuilding the dictionary.
	Dictionary renamed;
	for (const Variant &id : rows.keys()) {
		renamed[String(id) == in_id_arg ? Variant(in_new_id) : id] = rows[id];
	}
	rows = renamed;
	emit_changed();
	return OK;
}

PackedStringArray DataTable::get_row_ids() const {
	PackedStringArray ids;
	for (const Variant &key : rows.keys()) {
		ids.push_back(key);
	}
	return ids;
}

Dictionary DataTable::get_row(const String &in_id_arg) const {
	return rows.has(in_id_arg) ? Dictionary(rows[in_id_arg]).duplicate(true) : Dictionary();
}

Variant DataTable::get_value(const String &in_id_arg, const String &in_column) const {
	if (!rows.has(in_id_arg)) {
		return Variant();
	}
	return Dictionary(rows[in_id_arg]).get(in_column, Variant()).duplicate(true);
}

Error DataTable::set_value(const String &in_id_arg, const String &in_column, const Variant &in_value) {
	if (!rows.has(in_id_arg) || !columns.has(in_column)) {
		return ERR_DOES_NOT_EXIST;
	}
	Variant value;
	if (!coerce(columns[in_column], in_value, value)) {
		return ERR_INVALID_PARAMETER;
	}
	Dictionary row = rows[in_id_arg];
	row[in_column] = value;
	emit_changed();
	return OK;
}

static bool parse_cell(int in_type_arg, const String &in_text, Variant &out_value_arg) {
	if (in_type_arg == Variant::STRING) {
		out_value_arg = in_text;
		return true;
	}
	if (in_text.is_empty()) {
		out_value_arg = default_for(in_type_arg);
		return true;
	}
	// str_to_var would build the object that Object(...) describes, from a file that may not be trusted.
	if (in_text.contains("Object(")) {
		return false;
	}
	return coerce(in_type_arg, VariantUtilityFunctions::str_to_var(in_text), out_value_arg);
}

// A header cell is a column name, or a name and a Variant type name after a colon, such as "damage:int".
static Error parse_csv_header(const Vector<String> &in_header, Dictionary &out_columns) {
	for (int i = 1; i < in_header.size(); i++) {
		const String name = in_header[i].get_slice(":", 0).strip_edges();
		const int type = in_header[i].contains(":") ? int(Variant::get_type_by_name(in_header[i].get_slice(":", 1).strip_edges())) : int(Variant::STRING);
		if (name.is_empty() || out_columns.has(name) || !is_cell_type(type)) {
			return parse_failed("header", vformat("column %d is empty, repeated or has an unknown type", i));
		}
		out_columns[name] = type;
	}
	return OK;
}

Error DataTable::load_csv(const String &in_text) {
	if (in_text.strip_edges().is_empty()) {
		return parse_failed("CSV", "the text is empty");
	}
	const CharString utf8 = in_text.utf8();
	Ref<FileAccessMemory> file;
	file.instantiate();
	file->open_custom(reinterpret_cast<const uint8_t *>(utf8.get_data()), utf8.length());

	Dictionary new_columns;
	const Error header_error = parse_csv_header(file->get_csv_line(), new_columns);
	if (header_error != OK) {
		return header_error;
	}
	Dictionary new_rows;
	int row_number = 0;
	while (!file->eof_reached()) {
		const Vector<String> line = file->get_csv_line();
		if (line.size() == 1 && line[0].is_empty()) {
			continue;
		}
		row_number++;
		const String where = vformat("row %d", row_number);
		if (line[0].is_empty() || new_rows.has(line[0])) {
			return parse_failed(where, "the id is empty or repeated");
		}
		Dictionary row;
		int cell = 1;
		for (const Variant &column : new_columns.keys()) {
			Variant value;
			if (!parse_cell(new_columns[column], cell < line.size() ? line[cell] : String(), value)) {
				return parse_failed(where, vformat("the text in column \"%s\" is not a %s", column, Variant::get_type_name(Variant::Type(int(new_columns[column])))));
			}
			row[column] = value;
			cell++;
		}
		new_rows[line[0]] = row;
	}
	_assign(new_columns, new_rows);
	return OK;
}

static String csv_cell(const String &in_text) {
	if (!in_text.contains(",") && !in_text.contains("\"") && !in_text.contains("\n") && !in_text.contains("\r")) {
		return in_text;
	}
	return "\"" + in_text.replace("\"", "\"\"") + "\"";
}

static String cell_text(int in_type_arg, const Variant &in_value) {
	return in_type_arg == Variant::STRING ? String(in_value) : VariantUtilityFunctions::var_to_str(in_value);
}

String DataTable::to_csv() const {
	String csv = "id";
	for (const Variant &column : columns.keys()) {
		csv += "," + csv_cell(vformat("%s:%s", column, Variant::get_type_name(Variant::Type(int(columns[column])))));
	}
	for (const Variant &id : rows.keys()) {
		const Dictionary row = rows[id];
		csv += "\n" + csv_cell(id);
		for (const Variant &column : columns.keys()) {
			csv += "," + csv_cell(cell_text(columns[column], row[column]));
		}
	}
	return csv + "\n";
}

// The type a JSON value suggests for its column. Whole numbers become int, since JSON has one number type.
static int json_kind(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::BOOL:
		case Variant::STRING:
		case Variant::INT:
			return in_value.get_type();
		case Variant::FLOAT: {
			const double number = in_value;
			return number == Math::floor(number) && Math::abs(number) < 1e15 ? int(Variant::INT) : int(Variant::FLOAT);
		}
		default:
			return Variant::NIL;
	}
}

// Values of one kind keep it. An int and a float make a float. Anything else makes a column of any value.
static int merge_kind(int in_have, int in_kind) {
	if (in_have < 0 || in_have == in_kind) {
		return in_kind;
	}
	const bool numbers = (in_have == Variant::INT || in_have == Variant::FLOAT) && (in_kind == Variant::INT || in_kind == Variant::FLOAT);
	return numbers ? int(Variant::FLOAT) : int(Variant::NIL);
}

// Reads either {"id": {...}, ...} or [{"id": "name", ...}, ...] into ids and row dictionaries.
static Error read_json_rows(const Variant &in_data_arg, Array &out_ids, Array &out_sources) {
	if (in_data_arg.get_type() == Variant::DICTIONARY) {
		const Dictionary object = in_data_arg;
		for (const Variant &key : object.keys()) {
			if (object[key].get_type() != Variant::DICTIONARY) {
				return parse_failed("JSON", vformat("row \"%s\" is not an object", key));
			}
			out_ids.push_back(String(key));
			out_sources.push_back(object[key]);
		}
		return OK;
	}
	if (in_data_arg.get_type() != Variant::ARRAY) {
		return parse_failed("JSON", "the top level is neither an object nor an array");
	}
	for (const Variant &item : Array(in_data_arg)) {
		if (item.get_type() != Variant::DICTIONARY || !Dictionary(item).has("id")) {
			return parse_failed("JSON", "every item in the array needs to be an object with an \"id\"");
		}
		Dictionary source = Dictionary(item).duplicate();
		out_ids.push_back(String(source["id"]));
		source.erase("id");
		out_sources.push_back(source);
	}
	return OK;
}

Error DataTable::load_json(const String &in_text) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(in_text) != OK) {
		return parse_failed(vformat("JSON line %d", json->get_error_line()), json->get_error_message());
	}
	Array ids;
	Array sources;
	const Error shape_error = read_json_rows(json->get_data(), ids, sources);
	if (shape_error != OK) {
		return shape_error;
	}
	Dictionary kinds;
	Dictionary new_rows;
	for (int i = 0; i < ids.size(); i++) {
		if (String(ids[i]).is_empty() || new_rows.has(ids[i])) {
			return parse_failed("JSON", "an id is empty or repeated");
		}
		new_rows[ids[i]] = sources[i];
		const Dictionary source = sources[i];
		for (const Variant &column : source.keys()) {
			const Variant &value = source[column];
			const int have = kinds.get(column, -1);
			kinds[column] = value.get_type() == Variant::NIL ? have : merge_kind(have, json_kind(value));
		}
	}
	Dictionary new_columns;
	for (const Variant &column : kinds.keys()) {
		new_columns[column] = int(kinds[column]) < 0 ? int(Variant::NIL) : int(kinds[column]);
	}
	_assign(new_columns, new_rows);
	return OK;
}

String DataTable::to_json() const {
	Dictionary out;
	for (const Variant &id : rows.keys()) {
		const Dictionary row = rows[id];
		Dictionary object;
		for (const Variant &column : columns.keys()) {
			const Variant &value = row[column];
			const bool native = value.get_type() <= Variant::STRING || value.get_type() == Variant::ARRAY || value.get_type() == Variant::DICTIONARY;
			object[column] = native ? value : Variant(VariantUtilityFunctions::var_to_str(value));
		}
		out[id] = object;
	}
	return JSON::stringify(out, "\t", false);
}

void DataTable::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_columns", "columns"), &DataTable::set_columns);
	ClassRegistry::bind_method(D_METHOD("get_columns"), &DataTable::get_columns);
	ClassRegistry::bind_method(D_METHOD("set_rows", "rows"), &DataTable::set_rows);
	ClassRegistry::bind_method(D_METHOD("get_rows"), &DataTable::get_rows);

	ClassRegistry::bind_method(D_METHOD("add_column", "name", "type"), &DataTable::add_column);
	ClassRegistry::bind_method(D_METHOD("remove_column", "name"), &DataTable::remove_column);
	ClassRegistry::bind_method(D_METHOD("has_column", "name"), &DataTable::has_column);
	ClassRegistry::bind_method(D_METHOD("get_column_names"), &DataTable::get_column_names);
	ClassRegistry::bind_method(D_METHOD("get_column_type", "name"), &DataTable::get_column_type);

	ClassRegistry::bind_method(D_METHOD("add_row", "id"), &DataTable::add_row);
	ClassRegistry::bind_method(D_METHOD("remove_row", "id"), &DataTable::remove_row);
	ClassRegistry::bind_method(D_METHOD("rename_row", "id", "new_id"), &DataTable::rename_row);
	ClassRegistry::bind_method(D_METHOD("has_row", "id"), &DataTable::has_row);
	ClassRegistry::bind_method(D_METHOD("get_row_ids"), &DataTable::get_row_ids);
	ClassRegistry::bind_method(D_METHOD("get_row_count"), &DataTable::get_row_count);
	ClassRegistry::bind_method(D_METHOD("get_row", "id"), &DataTable::get_row);
	ClassRegistry::bind_method(D_METHOD("get_value", "id", "column"), &DataTable::get_value);
	ClassRegistry::bind_method(D_METHOD("set_value", "id", "column", "value"), &DataTable::set_value);

	ClassRegistry::bind_method(D_METHOD("load_csv", "text"), &DataTable::load_csv);
	ClassRegistry::bind_method(D_METHOD("to_csv"), &DataTable::to_csv);
	ClassRegistry::bind_method(D_METHOD("load_json", "text"), &DataTable::load_json);
	ClassRegistry::bind_method(D_METHOD("to_json"), &DataTable::to_json);

	// Stored but not shown. The table editor is the way to edit them.
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "columns", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_columns", "get_columns");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "rows", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_rows", "get_rows");
}
