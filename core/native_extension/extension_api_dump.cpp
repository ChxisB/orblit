/**************************************************************************/
/*  extension_api_dump.cpp                                                */

#include "extension_api_dump.h"

#include "core/config/engine.h"
#include "core/core_constants.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "core/version.h"

#ifdef TOOLS_ENABLED
#include "editor/doc/editor_help.h"

namespace {

// Dictionary keys are written in the order they are added, and the JSON file
// keeps that order. Bindings generators and the validator both depend on it,
// so every section below adds its keys in a fixed order.

constexpr bool REAL_IS_DOUBLE = sizeof(real_t) == sizeof(double);

// Variants of type NIL stand for "any value" in argument and return slots.
String type_name_or_variant(Variant::Type in_type) {
	return in_type == Variant::NIL ? String("Variant") : Variant::get_type_name(in_type);
}

// The size tables use VARIANT_MAX as the row for Variant itself.
String type_name_in_size_table(Variant::Type in_type) {
	return in_type == Variant::VARIANT_MAX ? String("Variant") : Variant::get_type_name(in_type);
}

// Describes the type a property, argument or return value is bound as.
// The rules run from the most specific hint to the plain type name.
String bound_type_name(const PropertyInfo &in_info) {
	const bool is_int = in_info.type == Variant::INT;
	if (is_int && in_info.hint == PROPERTY_HINT_INT_IS_POINTER) {
		return in_info.hint_string.is_empty() ? String("void*") : in_info.hint_string + "*";
	}
	if (in_info.type == Variant::ARRAY && in_info.hint == PROPERTY_HINT_ARRAY_TYPE) {
		return "typedarray::" + in_info.hint_string;
	}
	if (in_info.type == Variant::DICTIONARY && in_info.hint == PROPERTY_HINT_DICTIONARY_TYPE) {
		return "typeddictionary::" + in_info.hint_string;
	}
	if (is_int && (in_info.usage & PROPERTY_USAGE_CLASS_IS_ENUM)) {
		return "enum::" + String(in_info.class_name);
	}
	if (is_int && (in_info.usage & PROPERTY_USAGE_CLASS_IS_BITFIELD)) {
		return "bitfield::" + String(in_info.class_name);
	}
	if (is_int && (in_info.usage & PROPERTY_USAGE_ARRAY)) {
		return "int";
	}
	if (in_info.class_name != StringName()) {
		return in_info.class_name;
	}
	if (in_info.hint == PROPERTY_HINT_RESOURCE_TYPE) {
		return in_info.hint_string;
	}
	if (in_info.type == Variant::NIL) {
		return (in_info.usage & PROPERTY_USAGE_NIL_IS_VARIANT) ? "Variant" : "void";
	}
	return type_name_or_variant(in_info.type);
}

// Names for OrblitTypeInfo::Metadata values, in enum order.
const char *metadata_name(int in_metadata) {
	static const char *const NAMES[] = { "none", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "float", "double", "char16", "char32", "required" };
	return NAMES[in_metadata];
}

// Adds "type" and, when the binding needs a precise C type, "meta".
void put_type(Dictionary &io_entry, const PropertyInfo &in_info, int in_metadata) {
	io_entry["type"] = bound_type_name(in_info);
	if (in_metadata > 0) {
		io_entry["meta"] = metadata_name(in_metadata);
	}
}

// Optional sections are left out of the dump when they are empty.
void put_if_any(Dictionary &io_entry, const char *in_key, const Array &in_values) {
	if (!in_values.is_empty()) {
		io_entry[in_key] = in_values;
	}
}

// A null ClassDoc pointer means the dump was asked for without docs.

String clean_doc_text(const String &in_bbcode) {
	return in_bbcode.dedent().remove_chars("\r").strip_edges();
}

const DocData::ClassDoc *require_class_doc(const String &in_name) {
	const DocData::ClassDoc *doc = EditorHelp::get_doc_data()->class_list.getptr(in_name);
	CRASH_IF_MSG(!doc, vformat("Could not find '%s' in DocData.", in_name));
	return doc;
}

// Copies the text of the first entry called `in_name` out of `in_list`,
// which is one of the lists in ClassDoc such as `&ClassDoc::methods`.
template <typename DocList, typename Name>
void attach_description(Dictionary &io_entry, const DocData::ClassDoc *in_doc, DocList DocData::ClassDoc::*in_list, const Name &in_name) {
	if (in_doc == nullptr) {
		return;
	}
	for (const auto &documented : in_doc->*in_list) {
		if (documented.name == in_name) {
			io_entry["description"] = clean_doc_text(documented.description);
			return;
		}
	}
}

void attach_enum_description(Dictionary &io_entry, const DocData::ClassDoc *in_doc, const String &in_enum_name) {
	if (in_doc == nullptr) {
		return;
	}
	const DocData::EnumDoc *enum_doc = in_doc->enums.getptr(in_enum_name);
	if (enum_doc) {
		io_entry["description"] = clean_doc_text(enum_doc->description);
	}
}

void attach_class_descriptions(Dictionary &io_entry, const DocData::ClassDoc *in_doc) {
	if (in_doc == nullptr) {
		return;
	}
	io_entry["brief_description"] = clean_doc_text(in_doc->brief_description);
	io_entry["description"] = clean_doc_text(in_doc->description);
}

// An operator is documented under "operator <symbol>". Binary operators
// are told apart by the type on the right. `in_right_type` is null for unary ones.
void attach_operator_description(Dictionary &io_entry, const DocData::ClassDoc *in_doc, const String &in_symbol, const String *in_right_type) {
	if (in_doc == nullptr) {
		return;
	}
	for (const DocData::MethodDoc &operator_doc : in_doc->operators) {
		const bool same_symbol = operator_doc.name == "operator " + in_symbol;
		if (same_symbol && (in_right_type == nullptr || operator_doc.arguments[0].type == *in_right_type)) {
			io_entry["description"] = clean_doc_text(operator_doc.description);
			return;
		}
	}
}

bool has_argument_types(const DocData::MethodDoc &in_doc, const Vector<String> &in_types) {
	if (in_doc.arguments.size() != in_types.size()) {
		return false;
	}
	for (int i = 0; i < in_types.size(); i++) {
		if (in_doc.arguments[i].type != in_types[i]) {
			return false;
		}
	}
	return true;
}

// Constructors share a name, so the argument types pick the right entry.
void attach_constructor_description(Dictionary &io_entry, const DocData::ClassDoc *in_doc, const Vector<String> &in_argument_types) {
	if (in_doc == nullptr) {
		return;
	}
	for (const DocData::MethodDoc &constructor_doc : in_doc->constructors) {
		if (has_argument_types(constructor_doc, in_argument_types)) {
			io_entry["description"] = clean_doc_text(constructor_doc.description);
		}
	}
}

Dictionary describe_header() {
	Dictionary header;
	header["version_major"] = ORBLIT_VERSION_MAJOR;
	header["version_minor"] = ORBLIT_VERSION_MINOR;
	header["version_patch"] = ORBLIT_VERSION_PATCH;
	header["version_status"] = ORBLIT_VERSION_STATUS;
	header["version_build"] = ORBLIT_VERSION_BUILD;
	header["version_full_name"] = ORBLIT_VERSION_FULL_NAME;
	header["precision"] = REAL_IS_DOUBLE ? "double" : "single";
	return header;
}

// Bindings are generated for every pointer width and real precision, so the
// dump describes all four layouts even though only one of them is built.
struct BuildConfiguration {
	const char *name;
	uint32_t pointer_bytes;
	uint32_t real_bytes;
};

constexpr BuildConfiguration BUILD_CONFIGURATIONS[] = {
	{ "float_32", 4, sizeof(float) },
	{ "float_64", 8, sizeof(float) },
	{ "double_32", 4, sizeof(double) },
	{ "double_64", 8, sizeof(double) },
};

constexpr const BuildConfiguration &HOST_CONFIGURATION = BUILD_CONFIGURATIONS[(REAL_IS_DOUBLE ? 2 : 0) + (sizeof(void *) == 8 ? 1 : 0)];

// A builtin type is stored as `count` units plus `extra_bytes`.
enum class SizeUnit {
	BYTES,
	REAL,
	POINTER,
	INT32,
};

struct TypeSize {
	Variant::Type type;
	SizeUnit unit;
	uint32_t count;
	uint32_t extra_bytes;
};

constexpr uint32_t size_in(const TypeSize &in_row, const BuildConfiguration &in_config) {
	uint32_t unit_bytes = 1;
	switch (in_row.unit) {
		case SizeUnit::BYTES:
			unit_bytes = 1;
			break;
		case SizeUnit::REAL:
			unit_bytes = in_config.real_bytes;
			break;
		case SizeUnit::POINTER:
			unit_bytes = in_config.pointer_bytes;
			break;
		case SizeUnit::INT32:
			unit_bytes = sizeof(int32_t);
			break;
	}
	return in_row.count * unit_bytes + in_row.extra_bytes;
}

// One row per Variant type, in enum order, with VARIANT_MAX standing for Variant.
constexpr TypeSize TYPE_SIZES[] = {
	{ Variant::NIL, SizeUnit::BYTES, 0, 0 },
	{ Variant::BOOL, SizeUnit::BYTES, sizeof(uint8_t), 0 },
	{ Variant::INT, SizeUnit::BYTES, sizeof(int64_t), 0 },
	{ Variant::FLOAT, SizeUnit::BYTES, sizeof(double), 0 },
	{ Variant::STRING, SizeUnit::POINTER, 1, 0 },
	{ Variant::VECTOR2, SizeUnit::REAL, 2, 0 },
	{ Variant::VECTOR2I, SizeUnit::INT32, 2, 0 },
	{ Variant::RECT2, SizeUnit::REAL, 4, 0 },
	{ Variant::RECT2I, SizeUnit::INT32, 4, 0 },
	{ Variant::VECTOR3, SizeUnit::REAL, 3, 0 },
	{ Variant::VECTOR3I, SizeUnit::INT32, 3, 0 },
	{ Variant::TRANSFORM2D, SizeUnit::REAL, 6, 0 },
	{ Variant::VECTOR4, SizeUnit::REAL, 4, 0 },
	{ Variant::VECTOR4I, SizeUnit::INT32, 4, 0 },
	{ Variant::PLANE, SizeUnit::REAL, 4, 0 },
	{ Variant::QUATERNION, SizeUnit::REAL, 4, 0 },
	{ Variant::AABB, SizeUnit::REAL, 6, 0 },
	{ Variant::BASIS, SizeUnit::REAL, 9, 0 },
	{ Variant::TRANSFORM3D, SizeUnit::REAL, 12, 0 },
	{ Variant::PROJECTION, SizeUnit::REAL, 16, 0 },
	{ Variant::COLOR, SizeUnit::BYTES, 4 * sizeof(float), 0 }, // Always four 32-bit floats.
	{ Variant::STRING_NAME, SizeUnit::POINTER, 1, 0 },
	{ Variant::ENTITY_PATH, SizeUnit::POINTER, 1, 0 },
	{ Variant::RID, SizeUnit::BYTES, sizeof(uint64_t), 0 },
	{ Variant::OBJECT, SizeUnit::POINTER, 1, 0 },
	{ Variant::CALLABLE, SizeUnit::BYTES, sizeof(Callable), 0 }, // Same size in every configuration.
	{ Variant::SIGNAL, SizeUnit::BYTES, sizeof(Signal), 0 }, // Same size in every configuration.
	{ Variant::DICTIONARY, SizeUnit::POINTER, 1, 0 },
	{ Variant::ARRAY, SizeUnit::POINTER, 1, 0 },
	{ Variant::PACKED_BYTE_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_INT32_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_INT64_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_FLOAT32_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_FLOAT64_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_STRING_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_VECTOR2_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_VECTOR3_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_COLOR_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::PACKED_VECTOR4_ARRAY, SizeUnit::POINTER, 2, 0 },
	{ Variant::VARIANT_MAX, SizeUnit::REAL, 4, sizeof(uint64_t) }, // The type tag plus four reals.
};

struct HostSize {
	Variant::Type type;
	size_t bytes;
};

// What the compiler says for the configuration being built. The table above
// must agree, or the dump would hand out wrong layouts.
constexpr HostSize HOST_SIZES[] = {
	{ Variant::BOOL, sizeof(NativeExtensionBool) },
	{ Variant::INT, sizeof(NativeExtensionInt) },
	{ Variant::FLOAT, sizeof(double) },
	{ Variant::STRING, sizeof(String) },
	{ Variant::VECTOR2, sizeof(Vector2) },
	{ Variant::VECTOR2I, sizeof(Vector2i) },
	{ Variant::RECT2, sizeof(Rect2) },
	{ Variant::RECT2I, sizeof(Rect2i) },
	{ Variant::VECTOR3, sizeof(Vector3) },
	{ Variant::VECTOR3I, sizeof(Vector3i) },
	{ Variant::TRANSFORM2D, sizeof(Transform2D) },
	{ Variant::VECTOR4, sizeof(Vector4) },
	{ Variant::VECTOR4I, sizeof(Vector4i) },
	{ Variant::PLANE, sizeof(Plane) },
	{ Variant::QUATERNION, sizeof(Quaternion) },
	{ Variant::AABB, sizeof(AABB) },
	{ Variant::BASIS, sizeof(Basis) },
	{ Variant::TRANSFORM3D, sizeof(Transform3D) },
	{ Variant::PROJECTION, sizeof(Projection) },
	{ Variant::COLOR, sizeof(Color) },
	{ Variant::STRING_NAME, sizeof(StringName) },
	{ Variant::ENTITY_PATH, sizeof(EntityPath) },
	{ Variant::RID, sizeof(RID) },
	{ Variant::OBJECT, sizeof(Object *) },
	{ Variant::CALLABLE, sizeof(Callable) },
	{ Variant::SIGNAL, sizeof(Signal) },
	{ Variant::DICTIONARY, sizeof(Dictionary) },
	{ Variant::ARRAY, sizeof(Array) },
	{ Variant::PACKED_BYTE_ARRAY, sizeof(PackedByteArray) },
	{ Variant::PACKED_INT32_ARRAY, sizeof(PackedInt32Array) },
	{ Variant::PACKED_INT64_ARRAY, sizeof(PackedInt64Array) },
	{ Variant::PACKED_FLOAT32_ARRAY, sizeof(PackedFloat32Array) },
	{ Variant::PACKED_FLOAT64_ARRAY, sizeof(PackedFloat64Array) },
	{ Variant::PACKED_STRING_ARRAY, sizeof(PackedStringArray) },
	{ Variant::PACKED_VECTOR2_ARRAY, sizeof(PackedVector2Array) },
	{ Variant::PACKED_VECTOR3_ARRAY, sizeof(PackedVector3Array) },
	{ Variant::PACKED_COLOR_ARRAY, sizeof(PackedColorArray) },
	{ Variant::PACKED_VECTOR4_ARRAY, sizeof(PackedVector4Array) },
	{ Variant::VARIANT_MAX, sizeof(Variant) },
};

constexpr bool size_table_is_in_type_order() {
	for (int i = 0; i <= Variant::VARIANT_MAX; i++) {
		if (int(TYPE_SIZES[i].type) != i) {
			return false;
		}
	}
	return true;
}

constexpr bool size_table_matches_host() {
	for (const HostSize &host : HOST_SIZES) {
		if (size_in(TYPE_SIZES[host.type], HOST_CONFIGURATION) != host.bytes) {
			return false;
		}
	}
	return true;
}

static_assert(size_table_is_in_type_order(), "TYPE_SIZES must list the Variant types in enum order.");
static_assert(size_table_matches_host(), "TYPE_SIZES disagrees with sizeof for this build. Compare it with HOST_SIZES.");

Array describe_builtin_sizes() {
	Array per_configuration;
	for (const BuildConfiguration &config : BUILD_CONFIGURATIONS) {
		Array sizes;
		for (const TypeSize &row : TYPE_SIZES) {
			Dictionary entry;
			entry["name"] = type_name_in_size_table(row.type);
			entry["size"] = size_in(row, config);
			sizes.push_back(entry);
		}
		Dictionary configuration;
		configuration["build_configuration"] = config.name;
		configuration["sizes"] = sizes;
		per_configuration.push_back(configuration);
	}
	return per_configuration;
}

// How a member is stored: as one real, as a fixed 32-bit value, or as a
// smaller builtin made of `elements` of them.
enum class MemberKind {
	REAL,
	INT32,
	FLOAT32,
	REAL_COMPOSITE,
	INT32_COMPOSITE,
};

struct MemberRow {
	Variant::Type owner;
	const char *member;
	MemberKind kind;
	const char *composite_type;
	uint32_t elements;
};

// Members are laid out in the order listed, so each owner's rows stay together.
constexpr MemberRow MEMBER_ROWS[] = {
	{ Variant::VECTOR2, "x", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR2, "y", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR2I, "x", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR2I, "y", MemberKind::INT32, nullptr, 1 },
	{ Variant::RECT2, "position", MemberKind::REAL_COMPOSITE, "Vector2", 2 },
	{ Variant::RECT2, "size", MemberKind::REAL_COMPOSITE, "Vector2", 2 },
	{ Variant::RECT2I, "position", MemberKind::INT32_COMPOSITE, "Vector2i", 2 },
	{ Variant::RECT2I, "size", MemberKind::INT32_COMPOSITE, "Vector2i", 2 },
	{ Variant::VECTOR3, "x", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR3, "y", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR3, "z", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR3I, "x", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR3I, "y", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR3I, "z", MemberKind::INT32, nullptr, 1 },
	{ Variant::TRANSFORM2D, "x", MemberKind::REAL_COMPOSITE, "Vector2", 2 },
	{ Variant::TRANSFORM2D, "y", MemberKind::REAL_COMPOSITE, "Vector2", 2 },
	{ Variant::TRANSFORM2D, "origin", MemberKind::REAL_COMPOSITE, "Vector2", 2 },
	{ Variant::VECTOR4, "x", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR4, "y", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR4, "z", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR4, "w", MemberKind::REAL, nullptr, 1 },
	{ Variant::VECTOR4I, "x", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR4I, "y", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR4I, "z", MemberKind::INT32, nullptr, 1 },
	{ Variant::VECTOR4I, "w", MemberKind::INT32, nullptr, 1 },
	{ Variant::PLANE, "normal", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::PLANE, "d", MemberKind::REAL, nullptr, 1 },
	{ Variant::QUATERNION, "x", MemberKind::REAL, nullptr, 1 },
	{ Variant::QUATERNION, "y", MemberKind::REAL, nullptr, 1 },
	{ Variant::QUATERNION, "z", MemberKind::REAL, nullptr, 1 },
	{ Variant::QUATERNION, "w", MemberKind::REAL, nullptr, 1 },
	{ Variant::AABB, "position", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::AABB, "size", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::BASIS, "x", MemberKind::REAL_COMPOSITE, "Vector3", 3 }, // Basis vectors are stored as rows.
	{ Variant::BASIS, "y", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::BASIS, "z", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::TRANSFORM3D, "basis", MemberKind::REAL_COMPOSITE, "Basis", 9 },
	{ Variant::TRANSFORM3D, "origin", MemberKind::REAL_COMPOSITE, "Vector3", 3 },
	{ Variant::PROJECTION, "x", MemberKind::REAL_COMPOSITE, "Vector4", 4 },
	{ Variant::PROJECTION, "y", MemberKind::REAL_COMPOSITE, "Vector4", 4 },
	{ Variant::PROJECTION, "z", MemberKind::REAL_COMPOSITE, "Vector4", 4 },
	{ Variant::PROJECTION, "w", MemberKind::REAL_COMPOSITE, "Vector4", 4 },
	{ Variant::COLOR, "r", MemberKind::FLOAT32, nullptr, 1 },
	{ Variant::COLOR, "g", MemberKind::FLOAT32, nullptr, 1 },
	{ Variant::COLOR, "b", MemberKind::FLOAT32, nullptr, 1 },
	{ Variant::COLOR, "a", MemberKind::FLOAT32, nullptr, 1 },
};

struct MemberLayout {
	const char *meta;
	uint32_t bytes;
};

MemberLayout layout_of(const MemberRow &in_row, const BuildConfiguration &in_config) {
	switch (in_row.kind) {
		case MemberKind::REAL:
			return { in_config.real_bytes == sizeof(double) ? "double" : "float", in_config.real_bytes };
		case MemberKind::INT32:
			return { "int32", sizeof(int32_t) };
		case MemberKind::FLOAT32:
			return { "float", sizeof(float) };
		case MemberKind::REAL_COMPOSITE:
			return { in_row.composite_type, in_row.elements * in_config.real_bytes };
		case MemberKind::INT32_COMPOSITE:
			return { in_row.composite_type, in_row.elements * uint32_t(sizeof(int32_t)) };
	}
	return { nullptr, 0 };
}

// Offsets restart at zero for each owning type.
Array describe_member_offsets_for(const BuildConfiguration &in_config) {
	constexpr size_t ROW_COUNT = sizeof(MEMBER_ROWS) / sizeof(MEMBER_ROWS[0]);
	Array owners;
	size_t row = 0;
	while (row < ROW_COUNT) {
		const Variant::Type owner = MEMBER_ROWS[row].owner;
		Array members;
		uint32_t offset = 0;
		for (; row < ROW_COUNT && MEMBER_ROWS[row].owner == owner; row++) {
			const MemberLayout layout = layout_of(MEMBER_ROWS[row], in_config);
			Dictionary member;
			member["member"] = MEMBER_ROWS[row].member;
			member["offset"] = offset;
			member["meta"] = layout.meta;
			members.push_back(member);
			offset += layout.bytes;
		}
		Dictionary owner_entry;
		owner_entry["name"] = type_name_in_size_table(owner);
		owner_entry["members"] = members;
		owners.push_back(owner_entry);
	}
	return owners;
}

Array describe_builtin_member_offsets() {
	Array per_configuration;
	for (const BuildConfiguration &config : BUILD_CONFIGURATIONS) {
		Dictionary configuration;
		configuration["build_configuration"] = config.name;
		configuration["classes"] = describe_member_offsets_for(config);
		per_configuration.push_back(configuration);
	}
	return per_configuration;
}

struct GlobalEnumValue {
	String name;
	int64_t value;
};

struct GlobalEnum {
	bool is_bitfield = false;
	Vector<GlobalEnumValue> values;
};

// Constants without an enum name are listed on their own. The rest are
// grouped by `describe_global_enums`.
Array describe_global_constants(const DocData::ClassDoc *in_doc) {
	Array constants;
	for (int i = 0; i < CoreConstants::get_global_constant_count(); i++) {
		if (!CoreConstants::get_global_constant_enum(i).is_empty()) {
			continue;
		}
		const String name = CoreConstants::get_global_constant_name(i);
		Dictionary constant;
		constant["name"] = name;
		constant["value"] = CoreConstants::get_global_constant_value(i);
		constant["is_bitfield"] = CoreConstants::is_global_constant_bitfield(i);
		attach_description(constant, in_doc, &DocData::ClassDoc::constants, name);
		constants.push_back(constant);
	}
	return constants;
}

// Enums keep the order in which their first constant was registered.
Array describe_global_enums(const DocData::ClassDoc *in_doc) {
	HashMap<String, GlobalEnum> enums_by_name;
	for (int i = 0; i < CoreConstants::get_global_constant_count(); i++) {
		const String enum_name = CoreConstants::get_global_constant_enum(i);
		if (enum_name.is_empty()) {
			continue;
		}
		GlobalEnum &entry = enums_by_name[enum_name];
		entry.is_bitfield = CoreConstants::is_global_constant_bitfield(i);
		entry.values.push_back({ CoreConstants::get_global_constant_name(i), CoreConstants::get_global_constant_value(i) });
	}

	Array enums;
	for (const KeyValue<String, GlobalEnum> &entry : enums_by_name) {
		Dictionary global_enum;
		global_enum["name"] = entry.key;
		global_enum["is_bitfield"] = entry.value.is_bitfield;
		attach_enum_description(global_enum, in_doc, entry.key);
		Array values;
		for (const GlobalEnumValue &member : entry.value.values) {
			Dictionary value;
			value["name"] = member.name;
			value["value"] = member.value;
			attach_description(value, in_doc, &DocData::ClassDoc::constants, member.name);
			values.push_back(value);
		}
		global_enum["values"] = values;
		enums.push_back(global_enum);
	}
	return enums;
}

const char *utility_category_name(Variant::UtilityFunctionType in_type) {
	switch (in_type) {
		case Variant::UTILITY_FUNC_TYPE_MATH:
			return "math";
		case Variant::UTILITY_FUNC_TYPE_RANDOM:
			return "random";
		case Variant::UTILITY_FUNC_TYPE_GENERAL:
			return "general";
	}
	return "";
}

// Utility functions have no default arguments, so there is no default_value.
Dictionary describe_utility_function(const StringName &in_name, const DocData::ClassDoc *in_doc) {
	Dictionary function;
	function["name"] = String(in_name);
	if (Variant::has_utility_function_return_value(in_name)) {
		function["return_type"] = type_name_or_variant(Variant::get_utility_function_return_type(in_name));
	}
	function["category"] = utility_category_name(Variant::get_utility_function_type(in_name));
	const bool is_vararg = Variant::is_utility_function_vararg(in_name);
	function["is_vararg"] = is_vararg;
	function["hash"] = Variant::get_utility_function_hash(in_name);

	Array arguments;
	const int argument_count = Variant::get_utility_function_argument_count(in_name);
	for (int i = 0; i < argument_count; i++) {
		Dictionary argument;
		argument["name"] = is_vararg ? "arg" + itos(i + 1) : Variant::get_utility_function_argument_name(in_name, i);
		argument["type"] = type_name_or_variant(Variant::get_utility_function_argument_type(in_name, i));
		arguments.push_back(argument);
	}
	put_if_any(function, "arguments", arguments);
	attach_description(function, in_doc, &DocData::ClassDoc::methods, in_name);
	return function;
}

Array describe_utility_functions(const DocData::ClassDoc *in_doc) {
	List<StringName> names;
	Variant::get_utility_function_list(&names);
	Array functions;
	for (const StringName &name : names) {
		functions.push_back(describe_utility_function(name, in_doc));
	}
	return functions;
}

Array describe_builtin_members(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	List<StringName> names;
	Variant::get_member_list(in_type, &names);
	Array members;
	for (const StringName &name : names) {
		Dictionary member;
		member["name"] = String(name);
		member["type"] = type_name_or_variant(Variant::get_member_type(in_type, name));
		attach_description(member, in_doc, &DocData::ClassDoc::properties, name);
		members.push_back(member);
	}
	return members;
}

Array describe_builtin_constants(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	List<StringName> names;
	Variant::get_constants_for_type(in_type, &names);
	Array constants;
	for (const StringName &name : names) {
		const Variant value = Variant::get_constant_value(in_type, name);
		Dictionary constant;
		constant["name"] = String(name);
		constant["type"] = type_name_or_variant(value.get_type());
		constant["value"] = value.get_construct_string();
		attach_description(constant, in_doc, &DocData::ClassDoc::constants, name);
		constants.push_back(constant);
	}
	return constants;
}

Array describe_builtin_enums(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	List<StringName> enum_names;
	Variant::get_enums_for_type(in_type, &enum_names);
	Array enums;
	for (const StringName &enum_name : enum_names) {
		Dictionary entry;
		entry["name"] = String(enum_name);
		attach_enum_description(entry, in_doc, String(enum_name));

		List<StringName> member_names;
		Variant::get_enumerations_for_enum(in_type, enum_name, &member_names);
		Array values;
		for (const StringName &member_name : member_names) {
			Dictionary value;
			value["name"] = String(member_name);
			value["value"] = Variant::get_enum_value(in_type, enum_name, member_name);
			attach_description(value, in_doc, &DocData::ClassDoc::constants, member_name);
			values.push_back(value);
		}
		put_if_any(entry, "values", values);
		enums.push_back(entry);
	}
	return enums;
}

bool is_unary_operator(int in_operator) {
	return in_operator == Variant::OP_NEGATE || in_operator == Variant::OP_POSITIVE || in_operator == Variant::OP_NOT || in_operator == Variant::OP_BIT_NEGATE;
}

// Lists every operator the type supports, once per type on the right.
Array describe_builtin_operators(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	Array operators;
	for (int right = 0; right < Variant::VARIANT_MAX; right++) {
		for (int op = 0; op < Variant::OP_MAX; op++) {
			const Variant::Type result = Variant::get_operator_return_type(Variant::Operator(op), in_type, Variant::Type(right));
			if (result == Variant::NIL) {
				continue;
			}
			const String symbol = Variant::get_operator_name(Variant::Operator(op));
			const String right_name = type_name_or_variant(Variant::Type(right));
			const bool is_unary = is_unary_operator(op);

			Dictionary entry;
			entry["name"] = symbol;
			if (!is_unary) {
				entry["right_type"] = right_name;
			}
			entry["return_type"] = type_name_or_variant(result);
			attach_operator_description(entry, in_doc, symbol, is_unary ? nullptr : &right_name);
			operators.push_back(entry);
		}
	}
	return operators;
}

Array describe_builtin_methods(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	List<StringName> names;
	Variant::get_builtin_method_list(in_type, &names);
	Array methods;
	for (const StringName &name : names) {
		Dictionary method;
		method["name"] = String(name);
		if (Variant::has_builtin_method_return_value(in_type, name)) {
			method["return_type"] = type_name_or_variant(Variant::get_builtin_method_return_type(in_type, name));
		}
		method["is_vararg"] = Variant::is_builtin_method_vararg(in_type, name);
		method["is_const"] = Variant::is_builtin_method_const(in_type, name);
		method["is_static"] = Variant::is_builtin_method_static(in_type, name);
		method["hash"] = Variant::get_builtin_method_hash(in_type, name);

		// Default values belong to the last arguments.
		const Vector<Variant> defaults = Variant::get_builtin_method_default_arguments(in_type, name);
		const int argument_count = Variant::get_builtin_method_argument_count(in_type, name);
		const int first_default = argument_count - defaults.size();
		Array arguments;
		for (int i = 0; i < argument_count; i++) {
			Dictionary argument;
			argument["name"] = Variant::get_builtin_method_argument_name(in_type, name, i);
			argument["type"] = type_name_or_variant(Variant::get_builtin_method_argument_type(in_type, name, i));
			if (i >= first_default) {
				argument["default_value"] = defaults[i - first_default].get_construct_string();
			}
			arguments.push_back(argument);
		}
		put_if_any(method, "arguments", arguments);
		attach_description(method, in_doc, &DocData::ClassDoc::methods, name);
		methods.push_back(method);
	}
	return methods;
}

Array describe_builtin_constructors(Variant::Type in_type, const DocData::ClassDoc *in_doc) {
	Array constructors;
	for (int index = 0; index < Variant::get_constructor_count(in_type); index++) {
		Array arguments;
		Vector<String> argument_types;
		const int argument_count = Variant::get_constructor_argument_count(in_type, index);
		for (int i = 0; i < argument_count; i++) {
			const String type_name = type_name_or_variant(Variant::get_constructor_argument_type(in_type, index, i));
			Dictionary argument;
			argument["name"] = Variant::get_constructor_argument_name(in_type, index, i);
			argument["type"] = type_name;
			argument_types.push_back(type_name);
			arguments.push_back(argument);
		}

		Dictionary constructor;
		constructor["index"] = index;
		put_if_any(constructor, "arguments", arguments);
		attach_constructor_description(constructor, in_doc, argument_types);
		constructors.push_back(constructor);
	}
	return constructors;
}

Dictionary describe_builtin_class(Variant::Type in_type, bool in_include_docs) {
	const String name = Variant::get_type_name(in_type);
	Dictionary entry;
	entry["name"] = name;
	if (Variant::has_indexing(in_type)) {
		entry["indexing_return_type"] = type_name_or_variant(Variant::get_indexed_element_type(in_type));
	}
	entry["is_keyed"] = Variant::is_keyed(in_type);

	// Nil is not a documented class.
	const DocData::ClassDoc *doc = in_include_docs && name != "Nil" ? require_class_doc(name) : nullptr;
	put_if_any(entry, "members", describe_builtin_members(in_type, doc));
	put_if_any(entry, "constants", describe_builtin_constants(in_type, doc));
	put_if_any(entry, "enums", describe_builtin_enums(in_type, doc));
	put_if_any(entry, "operators", describe_builtin_operators(in_type, doc));
	put_if_any(entry, "methods", describe_builtin_methods(in_type, doc));
	put_if_any(entry, "constructors", describe_builtin_constructors(in_type, doc));
	entry["has_destructor"] = Variant::has_destructor(in_type);
	attach_class_descriptions(entry, doc);
	return entry;
}

// Object is described with the other engine classes, not here.
Array describe_builtin_classes(bool in_include_docs) {
	Array classes;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		if (i != Variant::OBJECT) {
			classes.push_back(describe_builtin_class(Variant::Type(i), in_include_docs));
		}
	}
	return classes;
}

const char *api_type_name(ClassRegistry::APIType in_api) {
	static const char *const NAMES[] = { "core", "editor", "extension", "editor_extension", "" };
	return NAMES[in_api];
}

// Enum members are listed under their enum, so plain constants skip them.
Array describe_class_constants(const StringName &in_class, const DocData::ClassDoc *in_doc) {
	List<String> names;
	ClassRegistry::get_integer_constant_list(in_class, &names, true);
	Array constants;
	for (const String &name : names) {
		if (ClassRegistry::get_integer_constant_enum(in_class, name) != StringName()) {
			continue;
		}
		Dictionary constant;
		constant["name"] = name;
		constant["value"] = ClassRegistry::get_integer_constant(in_class, name);
		attach_description(constant, in_doc, &DocData::ClassDoc::constants, name);
		constants.push_back(constant);
	}
	return constants;
}

Array describe_class_enums(const StringName &in_class, const DocData::ClassDoc *in_doc) {
	List<StringName> enum_names;
	ClassRegistry::get_enum_list(in_class, &enum_names, true);
	Array enums;
	for (const StringName &enum_name : enum_names) {
		List<StringName> member_names;
		ClassRegistry::get_enum_constants(in_class, enum_name, &member_names, true);
		Array values;
		for (const StringName &member_name : member_names) {
			Dictionary value;
			value["name"] = String(member_name);
			value["value"] = ClassRegistry::get_integer_constant(in_class, member_name);
			attach_description(value, in_doc, &DocData::ClassDoc::constants, member_name);
			values.push_back(value);
		}

		Dictionary entry;
		entry["name"] = String(enum_name);
		entry["is_bitfield"] = ClassRegistry::is_enum_bitfield(in_class, enum_name);
		entry["values"] = values;
		attach_enum_description(entry, in_doc, String(enum_name));
		enums.push_back(entry);
	}
	return enums;
}

// Virtual methods and signals describe their arguments with a MethodInfo.
Array describe_info_arguments(const MethodInfo &in_info) {
	Array arguments;
	for (int i = 0; i < in_info.arguments.size(); i++) {
		Dictionary argument;
		argument["name"] = in_info.arguments[i].name;
		put_type(argument, in_info.arguments[i], in_info.get_argument_meta(i));
		arguments.push_back(argument);
	}
	return arguments;
}

Dictionary describe_virtual_method(const MethodInfo &in_info, const DocData::ClassDoc *in_doc) {
	Dictionary method;
	method["name"] = String(in_info.name);
	method["is_const"] = (in_info.flags & METHOD_FLAG_CONST) != 0;
	method["is_static"] = (in_info.flags & METHOD_FLAG_STATIC) != 0;
	method["is_required"] = (in_info.flags & METHOD_FLAG_VIRTUAL_REQUIRED) != 0;
	method["is_vararg"] = false;
	method["is_virtual"] = true;
	method["hash"] = in_info.get_method_hash();

	const PropertyInfo &result = in_info.return_val;
	if (result.type != Variant::NIL || (result.usage & PROPERTY_USAGE_NIL_IS_VARIANT)) {
		Dictionary return_value;
		put_type(return_value, result, in_info.get_argument_meta(-1));
		method["return_value"] = return_value;
	}
	put_if_any(method, "arguments", describe_info_arguments(in_info));
	attach_description(method, in_doc, &DocData::ClassDoc::methods, in_info.name);
	return method;
}

Dictionary describe_bound_method(const StringName &in_name, const MethodBind &in_bind, const DocData::ClassDoc *in_doc) {
	Dictionary method;
	method["name"] = String(in_name);
	method["is_const"] = in_bind.is_const();
	method["is_vararg"] = in_bind.is_vararg();
	method["is_static"] = in_bind.is_static();
	method["is_virtual"] = false;
	method["hash"] = in_bind.get_hash();

	if (in_bind.has_return()) {
		Dictionary return_value;
		put_type(return_value, in_bind.get_return_info(), in_bind.get_argument_meta(-1));
		method["return_value"] = return_value;
	}

	// Default values belong to the last arguments.
	const Vector<Variant> defaults = in_bind.get_default_arguments();
	const int argument_count = in_bind.get_argument_count();
	const int first_default = argument_count - defaults.size();
	Array arguments;
	for (int i = 0; i < argument_count; i++) {
		const PropertyInfo info = in_bind.get_argument_info(i);
		Dictionary argument;
		argument["name"] = info.name;
		put_type(argument, info, in_bind.get_argument_meta(i));
		if (i >= first_default) {
			argument["default_value"] = defaults[i - first_default].get_construct_string();
		}
		arguments.push_back(argument);
	}
	put_if_any(method, "arguments", arguments);
	attach_description(method, in_doc, &DocData::ClassDoc::methods, in_name);
	return method;
}

// Names that start with an underscore are private. Methods without a
// binding are not callable from an extension.
Array describe_class_methods(const StringName &in_class, const DocData::ClassDoc *in_doc) {
	List<MethodInfo> infos;
	ClassRegistry::get_method_list(in_class, &infos, true);
	Array methods;
	for (const MethodInfo &info : infos) {
		const bool is_extension_virtual = (info.flags & METHOD_FLAG_VIRTUAL) && !(info.flags & METHOD_FLAG_OBJECT_CORE);
		if (is_extension_virtual) {
			methods.push_back(describe_virtual_method(info, in_doc));
			continue;
		}
		if (info.name.begins_with("_")) {
			continue;
		}
		const MethodBind *bind = ClassRegistry::get_method(in_class, info.name);
		if (bind != nullptr) {
			methods.push_back(describe_bound_method(info.name, *bind, in_doc));
		}
	}
	return methods;
}

Array describe_class_signals(const StringName &in_class, const DocData::ClassDoc *in_doc) {
	List<MethodInfo> infos;
	ClassRegistry::get_signal_list(in_class, &infos, true);
	Array signals;
	for (const MethodInfo &info : infos) {
		if (info.name.begins_with("_")) {
			continue;
		}
		Dictionary signal;
		signal["name"] = String(info.name);
		put_if_any(signal, "arguments", describe_info_arguments(info));
		attach_description(signal, in_doc, &DocData::ClassDoc::signals, info.name);
		signals.push_back(signal);
	}
	return signals;
}

// Categories, groups and array markers only shape the inspector. Names with
// a slash are inspector paths, and underscored names are private.
bool is_listed_property(const PropertyInfo &in_info) {
	const uint32_t layout_usage = PROPERTY_USAGE_CATEGORY | PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP;
	if (in_info.usage & layout_usage) {
		return false;
	}
	if (in_info.type == Variant::NIL && (in_info.usage & PROPERTY_USAGE_ARRAY)) {
		return false;
	}
	return !in_info.name.begins_with("_") && !in_info.name.contains_char('/');
}

Dictionary describe_property(const StringName &in_class, const PropertyInfo &in_info, const DocData::ClassDoc *in_doc) {
	Dictionary property;
	property["type"] = bound_type_name(in_info);
	property["name"] = in_info.name;
	const StringName setter = ClassRegistry::get_property_setter(in_class, in_info.name);
	if (!setter.is_empty()) {
		property["setter"] = setter;
	}
	const StringName getter = ClassRegistry::get_property_getter(in_class, in_info.name);
	if (!getter.is_empty()) {
		property["getter"] = getter;
	}
	const int index = ClassRegistry::get_property_index(in_class, in_info.name);
	if (index != -1) {
		property["index"] = index;
	}
	attach_description(property, in_doc, &DocData::ClassDoc::properties, in_info.name);
	return property;
}

Array describe_class_properties(const StringName &in_class, const DocData::ClassDoc *in_doc) {
	List<PropertyInfo> infos;
	ClassRegistry::get_property_list(in_class, &infos, true);
	Array properties;
	for (const PropertyInfo &info : infos) {
		if (is_listed_property(info)) {
			properties.push_back(describe_property(in_class, info, in_doc));
		}
	}
	return properties;
}

Dictionary describe_class(const StringName &in_class, bool in_include_docs) {
	Dictionary entry;
	entry["name"] = String(in_class);
	entry["is_refcounted"] = ClassRegistry::is_parent_class(in_class, "RefCounted");
	entry["is_instantiable"] = ClassRegistry::can_instantiate(in_class);
	const StringName parent = ClassRegistry::get_parent_class(in_class);
	if (parent != StringName()) {
		entry["inherits"] = String(parent);
	}

	const DocData::ClassDoc *doc = in_include_docs ? require_class_doc(String(in_class)) : nullptr;
	entry["api_type"] = api_type_name(ClassRegistry::get_api_type(in_class));
	put_if_any(entry, "constants", describe_class_constants(in_class, doc));
	put_if_any(entry, "enums", describe_class_enums(in_class, doc));
	put_if_any(entry, "methods", describe_class_methods(in_class, doc));
	put_if_any(entry, "signals", describe_class_signals(in_class, doc));
	put_if_any(entry, "properties", describe_class_properties(in_class, doc));
	attach_class_descriptions(entry, doc);
	return entry;
}

Array describe_classes(bool in_include_docs) {
	LocalVector<StringName> names;
	ClassRegistry::get_class_list(names);
	Array classes;
	for (const StringName &name : names) {
		if (ClassRegistry::is_class_exposed(name)) {
			classes.push_back(describe_class(name, in_include_docs));
		}
	}
	return classes;
}

Array describe_singletons() {
	List<Engine::Singleton> singletons;
	Engine::get_singleton()->get_singletons(&singletons);
	Array described;
	for (const Engine::Singleton &singleton : singletons) {
		// The unit test run registers Input and InputMap without an object.
		if (singleton.class_name == StringName() && singleton.ptr == nullptr) {
			continue;
		}
		Dictionary entry;
		entry["name"] = singleton.name;
		entry["type"] = singleton.class_name != StringName() ? String(singleton.class_name) : String(singleton.ptr->get_class());
		described.push_back(entry);
	}
	return described;
}

Array describe_native_structures() {
	List<StringName> names;
	ClassRegistry::get_native_struct_list(&names);
	names.sort_custom<StringName::AlphCompare>();
	Array structures;
	for (const StringName &name : names) {
		Dictionary entry;
		entry["name"] = String(name);
		entry["format"] = ClassRegistry::get_native_struct_code(name);
		structures.push_back(entry);
	}
	return structures;
}

// The validator reports where an old dump and the current API disagree.
// It checks that nothing an extension could rely on has gone or changed.

// Compares the same field in two dumps. Nested arrays and dictionaries are
// walked entry by entry. When `name_may_change` is set, the "name" key of a
// dictionary is allowed to differ, because argument names are not part of
// the contract.
class ValueComparer {
public:
	explicit ValueComparer(bool in_name_may_change) :
			name_may_change(in_name_may_change) {}

	// `in_parent_path` names the entry that owns the field.
	bool matches(const String &in_parent_path, const String &in_field, const Variant &in_old, const Variant &in_new) const {
		const String path = in_parent_path + "/" + in_field;
		if (in_old.get_type() == Variant::ARRAY && in_new.get_type() == Variant::ARRAY) {
			return arrays_match(path, in_old, in_new);
		}
		if (in_old.get_type() == Variant::DICTIONARY && in_new.get_type() == Variant::DICTIONARY) {
			return dictionaries_match(in_parent_path, path, in_old, in_new);
		}
		return scalars_match(in_parent_path, in_field, in_old, in_new);
	}

private:
	bool arrays_match(const String &in_path, const Array &in_old, const Array &in_new) const {
		bool ok = matches(in_path, "size", in_old.size(), in_new.size());
		for (int i = 0; i < in_old.size() && i < in_new.size(); i++) {
			ok = matches(in_path, itos(i), in_old[i], in_new[i]) && ok;
		}
		return ok;
	}

	// Keys that only exist in the new dictionary are additions, and those
	// never break an extension. A removal is reported against the entry that
	// owns the dictionary, while the values inside are reported against the
	// dictionary itself.
	bool dictionaries_match(const String &in_owner_path, const String &in_own_path, const Dictionary &in_old, const Dictionary &in_new) const {
		bool ok = true;
		for (const KeyValue<Variant, Variant> &old_entry : in_old) {
			if (!in_new.has(old_entry.key)) {
				ok = false;
				print_error(vformat("Validate extension JSON: Error: Field '%s': %s was removed.", in_owner_path, old_entry.key));
				continue;
			}
			if (name_may_change && old_entry.key == "name") {
				continue;
			}
			ok = matches(in_own_path, old_entry.key, old_entry.value, in_new[old_entry.key]) && ok;
		}
		return ok;
	}

	static bool scalars_match(const String &in_parent_path, const String &in_field, const Variant &in_old, const Variant &in_new) {
		const bool equal = Variant::evaluate(Variant::OP_EQUAL, in_old, in_new);
		if (!equal) {
			print_error(vformat("Validate extension JSON: Error: Field '%s': %s changed value in new API, from %s to %s.", in_parent_path, in_field, in_old.get_construct_string(), in_new.get_construct_string()));
		}
		return equal;
	}

	bool name_may_change;
};

// Flags that change how a list of entries is compared.
enum ListFlag : uint32_t {
	LIST_HASHED = 1 << 0, // Entries carry a hash that must stay the same.
	LIST_RIGHT_TYPE_IN_NAME = 1 << 1, // Operators share a name, so the right type is part of it.
	LIST_IGNORE_MAX_GROWTH = 1 << 2, // An enum's *_MAX value may grow.
};

// One list of entries to compare, such as "methods". Field names carry
// markers. "*" means the field is optional, but must exist on both sides
// when it exists on one. "$" means the field lists enum values. "@" means
// the "name" key inside the field's value may change.
struct ListCheck {
	String key;
	Vector<String> fields;
	uint32_t flags;
	String name_field;
	String path_prefix;

	ListCheck(const char *in_key, const Vector<String> &in_fields, uint32_t in_flags = 0, const char *in_name_field = "name") :
			key(in_key), fields(in_fields), flags(in_flags), name_field(in_name_field) {}

	bool has_flag(ListFlag in_flag) const { return (flags & in_flag) != 0; }
};

struct FieldRule {
	String field;
	bool optional = false;
	bool is_enum_values = false;
	bool name_may_change = false;
};

FieldRule parse_field_rule(const String &in_spec) {
	const struct {
		const char *marker;
		bool FieldRule::*flag;
	} MARKERS[] = {
		{ "*", &FieldRule::optional },
		{ "$", &FieldRule::is_enum_values },
		{ "@", &FieldRule::name_may_change },
	};
	FieldRule rule;
	rule.field = in_spec;
	// Markers always appear in the order of the table above.
	for (const auto &marker : MARKERS) {
		if (rule.field.begins_with(marker.marker)) {
			rule.*(marker.flag) = true;
			rule.field = rule.field.substr(1);
		}
	}
	return rule;
}

// The old and new version of one named entry.
struct EntryPair {
	const Dictionary &old_entry;
	const Dictionary &new_entry;
	String list_path;
	String name;

	String path() const { return list_path + "/" + name; }
};

// JSON stores numbers as floats, so a name like "0" may come back as "0.0".
String entry_name(const Dictionary &in_entry, const ListCheck &in_check) {
	String name = in_entry[in_check.name_field];
	if (name.is_valid_float()) {
		name = name.trim_suffix(".0");
	}
	if (in_check.has_flag(LIST_RIGHT_TYPE_IN_NAME) && in_entry.has("right_type")) {
		name += " " + String(in_entry["right_type"]);
	}
	return name;
}

class ApiValidator {
public:
	// Compares one list that sits directly in the given scope.
	bool compare_list(const Dictionary &in_old_scope, const Dictionary &in_new_scope, const ListCheck &in_check) {
		if (!in_old_scope.has(in_check.key)) {
			return true; // The old dump may predate this list.
		}
		RETURN_VALUE_IF_MSG(!in_new_scope.has(in_check.key), false, vformat("New API lacks base array: %s", in_check.key));

		const String list_path = in_check.path_prefix + in_check.key;
		HashMap<String, Dictionary> new_entries;
		const Array new_list = in_new_scope[in_check.key];
		for (const Variant &item : new_list) {
			const Dictionary entry = item;
			RETURN_VALUE_IF_MSG(!entry.has(in_check.name_field), false, vformat("Validate extension JSON: Element of base_array '%s' is missing field '%s'. This is a bug.", list_path, in_check.name_field));
			new_entries.insert(entry_name(entry, in_check), entry);
		}

		bool ok = true;
		const Array old_list = in_old_scope[in_check.key];
		for (const Variant &item : old_list) {
			ok = compare_entry(item, new_entries, in_check, list_path) && ok;
		}
		return ok;
	}

	// Compares a list found inside every builtin class or class.
	bool compare_list_in_each(const char *in_owner_key, const Dictionary &in_old_api, const Dictionary &in_new_api, const ListCheck &in_check) {
		if (!in_old_api.has(in_owner_key)) {
			return true; // The old dump may predate this list.
		}
		RETURN_VALUE_IF_MSG(!in_new_api.has(in_owner_key), false, vformat("New API lacks base array: %s", in_owner_key));

		HashMap<String, Dictionary> new_owners;
		const Array new_list = in_new_api[in_owner_key];
		for (const Variant &item : new_list) {
			const Dictionary owner = item;
			RETURN_VALUE_IF_MSG(!owner.has("name"), false, vformat("Validate extension JSON: Element of base_array '%s' is missing field 'name'. This is a bug.", in_owner_key));
			new_owners.insert(owner["name"], owner);
		}

		bool ok = true;
		const Array old_list = in_old_api[in_owner_key];
		for (const Variant &item : old_list) {
			const Dictionary old_owner = item;
			if (!old_owner.has("name")) {
				ok = false;
				print_error(vformat("Validate extension JSON: JSON file: element of base array '%s' is missing the field: 'name'.", in_owner_key));
				continue;
			}
			const String owner_name = old_owner["name"];
			const Dictionary *new_owner = new_owners.getptr(owner_name);
			if (new_owner == nullptr) {
				ok = false;
				report_removed_owner(in_owner_key, owner_name);
				continue;
			}
			ListCheck inner = in_check;
			inner.path_prefix = String(in_owner_key) + "/" + owner_name + "/";
			ok = compare_list(old_owner, *new_owner, inner) && ok;
		}
		return ok;
	}

private:
	// Every list inside a removed class would repeat the same message.
	void report_removed_owner(const char *in_owner_key, const String &in_owner_name) {
		if (removed_owners.has(in_owner_name)) {
			return;
		}
		print_error(vformat("Validate extension JSON: API was removed: %s/%s", in_owner_key, in_owner_name));
		removed_owners.insert(in_owner_name);
	}

	bool compare_entry(const Dictionary &in_old_entry, const HashMap<String, Dictionary> &in_new_entries, const ListCheck &in_check, const String &in_list_path) {
		if (!in_old_entry.has(in_check.name_field)) {
			print_error(vformat("Validate extension JSON: JSON file: element of base array '%s' is missing the field: '%s'.", in_list_path, in_check.name_field));
			return false;
		}
		const String name = entry_name(in_old_entry, in_check);
		const Dictionary *new_entry = in_new_entries.getptr(name);
		if (new_entry == nullptr) {
			print_error(vformat("Validate extension JSON: API was removed: %s/%s", in_list_path, name));
			return false;
		}

		const EntryPair pair = { in_old_entry, *new_entry, in_list_path, name };
		bool ok = true;
		for (const String &spec : in_check.fields) {
			ok = compare_field(pair, parse_field_rule(spec), in_check) && ok;
		}
		if (in_check.has_flag(LIST_HASHED)) {
			ok = hash_matches(pair) && ok;
		}
		return ok;
	}

	bool compare_field(const EntryPair &in_pair, const FieldRule &in_rule, const ListCheck &in_check) {
		const String &field = in_rule.field;
		if (!in_pair.old_entry.has(field)) {
			return absent_in_old_is_fine(in_pair, in_rule);
		}
		if (!in_pair.new_entry.has(field)) {
			PRINT_ERROR(vformat("Validate extension JSON: Missing field in current API '%s': %s. This is a bug.", in_pair.path(), field));
			return false;
		}

		const Variant old_value = in_pair.old_entry[field];
		const Variant new_value = in_pair.new_entry[field];
		if (in_check.has_flag(LIST_IGNORE_MAX_GROWTH) && in_pair.name.ends_with("_MAX") && static_cast<int64_t>(new_value) > static_cast<int64_t>(old_value)) {
			return true;
		}
		if (in_rule.is_enum_values) {
			ListCheck values("", { "value" }, LIST_IGNORE_MAX_GROWTH);
			values.key = field;
			values.path_prefix = in_pair.path() + "/";
			return compare_list(in_pair.old_entry, in_pair.new_entry, values);
		}
		return ValueComparer(in_rule.name_may_change).matches(in_pair.path(), field, old_value, in_pair.new_entry[field]);
	}

	// An optional field may be missing from both sides. A required field
	// the old dump lacks means the old file is malformed.
	static bool absent_in_old_is_fine(const EntryPair &in_pair, const FieldRule &in_rule) {
		if (!in_rule.optional) {
			print_error(vformat("Validate extension JSON: JSON file: Missing field in '%s': %s", in_pair.path(), in_rule.field));
			return false;
		}
		if (in_pair.new_entry.has(in_rule.field)) {
			print_error(vformat("Validate extension JSON: JSON file: Field was added in a way that breaks compatibility '%s': %s", in_pair.path(), in_rule.field));
			return false;
		}
		return true;
	}

	static bool hash_matches(const EntryPair &in_pair) {
		if (!in_pair.old_entry.has("hash")) {
			// Virtual methods did not carry hashes in older dumps.
			if (in_pair.old_entry.has("is_virtual") && bool(in_pair.old_entry["is_virtual"])) {
				return true;
			}
			print_error(vformat("Validate extension JSON: JSON file: element of base array '%s' is missing the field: 'hash'.", in_pair.list_path));
			return false;
		}
		if (!in_pair.new_entry.has("hash")) {
			print_error(vformat("Validate extension JSON: Error: Field '%s' is missing the field: 'hash'.", in_pair.list_path));
			return false;
		}
		const uint64_t old_hash = in_pair.old_entry["hash"];
		const uint64_t new_hash = in_pair.new_entry["hash"];
		if (old_hash != new_hash) {
			print_error(vformat("Validate extension JSON: Error: Hash changed for '%s', from %08X to %08X. This means that the function has changed.", in_pair.path(), old_hash, new_hash));
			return false;
		}
		return true;
	}

	HashSet<String> removed_owners;
};

struct ValidationStep {
	const char *owner_key; // Null when the list sits at the top level of the dump.
	ListCheck check;
};

// The order decides the order of the messages.
Vector<ValidationStep> validation_steps() {
	return {
		{ nullptr, ListCheck("global_constants", { "value", "is_bitfield" }) },
		{ nullptr, ListCheck("global_enums", { "$values", "is_bitfield" }) },
		{ nullptr, ListCheck("utility_functions", { "category", "is_vararg", "*return_type", "*@arguments" }, LIST_HASHED) },
		{ "builtin_classes", ListCheck("members", { "type" }) },
		{ "builtin_classes", ListCheck("constants", { "type", "value" }) },
		{ "builtin_classes", ListCheck("operators", { "return_type" }, LIST_RIGHT_TYPE_IN_NAME) },
		{ "builtin_classes", ListCheck("methods", { "is_vararg", "is_static", "is_const", "*return_type", "*@arguments" }, LIST_HASHED) },
		{ "builtin_classes", ListCheck("constructors", { "*@arguments" }, 0, "index") },
		{ "classes", ListCheck("constants", { "value" }) },
		{ "classes", ListCheck("enums", { "is_bitfield", "$values" }) },
		{ "classes", ListCheck("methods", { "is_virtual", "is_vararg", "is_static", "is_const", "*return_value", "*@arguments" }, LIST_HASHED) },
		{ "classes", ListCheck("signals", { "*@arguments" }) },
		{ "classes", ListCheck("properties", { "type", "*setter", "*getter", "*index" }) },
		{ nullptr, ListCheck("singletons", { "type" }) },
		{ nullptr, ListCheck("native_structures", { "format" }) },
	};
}

Error check_header(const Dictionary &in_old_api) {
	const Dictionary header = in_old_api.get("header", Dictionary());
	RETURN_VALUE_IF(!header.has("version_major"), ERR_INVALID_DATA);
	RETURN_VALUE_IF(!header.has("version_minor"), ERR_INVALID_DATA);
	const int major = header["version_major"];
	const int minor = header["version_minor"];
	RETURN_VALUE_IF_MSG(major != ORBLIT_VERSION_MAJOR, ERR_INVALID_DATA, vformat("JSON API dump is for a different engine version (%d) than this one (%d)", major, ORBLIT_VERSION_MAJOR));
	RETURN_VALUE_IF_MSG(minor > ORBLIT_VERSION_MINOR, ERR_INVALID_DATA, vformat("JSON API dump is for a newer version of the engine: %d.%d", major, minor));
	return OK;
}

} // namespace

Dictionary NativeExtensionAPIDump::generate_extension_api(bool in_include_docs) {
	Dictionary api;
	api["header"] = describe_header();
	api["builtin_class_sizes"] = describe_builtin_sizes();
	api["builtin_class_member_offsets"] = describe_builtin_member_offsets();

	// Utility functions and global constants are documented under "@GlobalScope".
	const DocData::ClassDoc *global_doc = nullptr;
	if (in_include_docs) {
		EditorHelp::generate_doc(false);
		global_doc = require_class_doc("@GlobalScope");
	}
	api["global_constants"] = describe_global_constants(global_doc);
	api["global_enums"] = describe_global_enums(global_doc);
	api["utility_functions"] = describe_utility_functions(global_doc);
	api["builtin_classes"] = describe_builtin_classes(in_include_docs);
	api["classes"] = describe_classes(in_include_docs);
	put_if_any(api, "singletons", describe_singletons());
	api["native_structures"] = describe_native_structures();
	return api;
}

void NativeExtensionAPIDump::generate_extension_json_file(const String &in_path, bool in_include_docs) {
	Dictionary api = generate_extension_api(in_include_docs);
	Ref<JSON> json;
	json.instantiate();

	String text = json->stringify(api, "\t", false) + "\n";
	Ref<FileAccess> fa = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_IF_MSG(fa.is_null(), vformat("Cannot open file '%s' for writing.", in_path));
	fa->store_string(text);
}

Error NativeExtensionAPIDump::validate_extension_json_file(const String &in_path) {
	Error error;
	const String text = FileAccess::get_file_as_string(in_path, &error);
	if (error != OK) {
		PRINT_ERROR(vformat("Validate extension JSON: Could not open file '%s'.", in_path));
		return error;
	}

	Ref<JSON> json;
	json.instantiate();
	error = json->parse(text);
	if (error != OK) {
		PRINT_ERROR(vformat("Validate extension JSON: Error parsing '%s' at line %d: %s", in_path, json->get_error_line(), json->get_error_message()));
		return error;
	}

	const Dictionary old_api = json->get_data();
	error = check_header(old_api);
	if (error != OK) {
		return error;
	}

	// Every step runs, so one report lists all the breaking changes.
	const Dictionary new_api = generate_extension_api();
	ApiValidator validator;
	bool ok = true;
	for (const ValidationStep &step : validation_steps()) {
		const bool step_ok = step.owner_key == nullptr
				? validator.compare_list(old_api, new_api, step.check)
				: validator.compare_list_in_each(step.owner_key, old_api, new_api, step.check);
		ok = step_ok && ok;
	}
	return ok ? OK : ERR_INVALID_DATA;
}

#endif // TOOLS_ENABLED
