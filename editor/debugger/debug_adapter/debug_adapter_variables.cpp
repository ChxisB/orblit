/**************************************************************************/
/*  debug_adapter_variables.cpp                                           */

#include "debug_adapter_variables.h"

namespace DebugAdapterVariables {

namespace {

// How a type splits into rows.
enum class Layout {
	NONE,
	COMPONENTS,
	PARTS,
	ENTRIES,
	ELEMENTS,
};

Layout layout_of(Variant::Type p_type) {
	switch (p_type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::QUATERNION:
		case Variant::COLOR:
			return Layout::COMPONENTS;
		case Variant::TRANSFORM2D:
		case Variant::PLANE:
		case Variant::AABB:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
			return Layout::PARTS;
		case Variant::DICTIONARY:
			return Layout::ENTRIES;
		case Variant::ARRAY:
			return Layout::ELEMENTS;
		default:
			// The packed arrays are the last types in the list.
			return p_type >= Variant::PACKED_BYTE_ARRAY && p_type < Variant::VARIANT_MAX ? Layout::ELEMENTS : Layout::NONE;
	}
}

struct Number {
	const char *name;
	double value;
};

Row number_row(const Number &p_number, Variant::Type p_type) {
	return { p_number.name, Variant::get_type_name(p_type), rtos(p_number.value), Variant() };
}

Vector<Row> number_rows(Variant::Type p_type, std::initializer_list<Number> p_numbers) {
	Vector<Row> rows;
	for (const Number &number : p_numbers) {
		rows.push_back(number_row(number, p_type));
	}
	return rows;
}

Row value_row(const String &p_name, const Variant &p_value) {
	return { p_name, Variant::get_type_name(p_value.get_type()), p_value.operator String(), p_value };
}

// Types made of plain numbers, listed one component to a row.
Vector<Row> component_rows(const Variant &p_value) {
	const Variant::Type type = p_value.get_type();
	switch (type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I: {
			const Vector2 vector = p_value;
			const Variant::Type scalar = type == Variant::VECTOR2 ? Variant::FLOAT : Variant::INT;
			return number_rows(scalar, { { "x", vector.x }, { "y", vector.y } });
		}
		case Variant::RECT2:
		case Variant::RECT2I: {
			const Rect2 rect = p_value;
			const Variant::Type scalar = type == Variant::RECT2 ? Variant::FLOAT : Variant::INT;
			return number_rows(scalar, { { "x", rect.position.x }, { "y", rect.position.y }, { "w", rect.size.x }, { "h", rect.size.y } });
		}
		case Variant::VECTOR3:
		case Variant::VECTOR3I: {
			const Vector3 vector = p_value;
			const Variant::Type scalar = type == Variant::VECTOR3 ? Variant::FLOAT : Variant::INT;
			return number_rows(scalar, { { "x", vector.x }, { "y", vector.y }, { "z", vector.z } });
		}
		case Variant::QUATERNION: {
			const Quaternion quaternion = p_value;
			return number_rows(Variant::FLOAT, { { "x", quaternion.x }, { "y", quaternion.y }, { "z", quaternion.z }, { "w", quaternion.w } });
		}
		default: {
			const Color color = p_value;
			return number_rows(Variant::FLOAT, { { "r", color.r }, { "g", color.g }, { "b", color.b }, { "a", color.a } });
		}
	}
}

// Types made of other values, which can be opened in turn.
Vector<Row> part_rows(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::TRANSFORM2D: {
			const Transform2D transform = p_value;
			return { value_row("x", transform.columns[0]), value_row("y", transform.columns[1]), value_row("origin", transform.columns[2]) };
		}
		case Variant::PLANE: {
			const Plane plane = p_value;
			return { number_row({ "d", plane.d }, Variant::FLOAT), value_row("normal", plane.normal) };
		}
		case Variant::AABB: {
			const AABB box = p_value;
			return { value_row("position", box.position), value_row("size", box.size) };
		}
		case Variant::BASIS: {
			const Basis basis = p_value;
			return { value_row("x", basis.rows[0]), value_row("y", basis.rows[1]), value_row("z", basis.rows[2]) };
		}
		default: {
			const Transform3D transform = p_value;
			return { value_row("basis", transform.basis), value_row("origin", transform.origin) };
		}
	}
}

Vector<Row> entry_rows(const Dictionary &p_dictionary) {
	Vector<Row> rows;
	for (const KeyValue<Variant, Variant> &entry : p_dictionary) {
		rows.push_back(value_row(entry.key, entry.value));
	}
	return rows;
}

// Packed numbers are named after their storage, not after the script type.
const char *storage_name(Variant::Type p_array_type) {
	switch (p_array_type) {
		case Variant::PACKED_BYTE_ARRAY:
			return "byte";
		case Variant::PACKED_INT32_ARRAY:
			return "int";
		case Variant::PACKED_INT64_ARRAY:
			return "long";
		case Variant::PACKED_FLOAT32_ARRAY:
			return "float";
		case Variant::PACKED_FLOAT64_ARRAY:
			return "double";
		default:
			return nullptr;
	}
}

// The size first, then one row for each element.
Vector<Row> element_rows(const Variant &p_value) {
	const Array items = p_value;
	const char *storage = storage_name(p_value.get_type());

	Vector<Row> rows = { { "size", Variant::get_type_name(Variant::INT), itos(items.size()), Variant() } };
	for (int i = 0; i < items.size(); i++) {
		Row row = value_row(itos(i), items[i]);
		if (storage) {
			row.type = storage;
			// Packed floats print shorter than a float on its own does.
			if (items[i].get_type() == Variant::FLOAT) {
				row.text = rtos(items[i]);
			}
		}
		rows.push_back(row);
	}
	return rows;
}

} // namespace

bool has_rows(Variant::Type p_type) {
	return layout_of(p_type) != Layout::NONE;
}

Vector<Row> list_rows(const Variant &p_value) {
	switch (layout_of(p_value.get_type())) {
		case Layout::COMPONENTS:
			return component_rows(p_value);
		case Layout::PARTS:
			return part_rows(p_value);
		case Layout::ENTRIES:
			return entry_rows(p_value);
		default:
			return element_rows(p_value);
	}
}

} // namespace DebugAdapterVariables
