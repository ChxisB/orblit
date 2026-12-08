/**************************************************************************/
/*  component_registry.h                                                  */

#pragma once

#include "component_set.h"

#include "core/containers/hash_map.h"
#include "core/string/string_name.h"

#include <type_traits>

// The types a component field can hold. Each one has a fixed size and alignment taken from the build, so a
// double precision build lays its vectors out wider and nothing else has to know.
enum SwarmFieldType : uint8_t {
	FIELD_BOOL,
	FIELD_INT,
	FIELD_FLOAT,
	FIELD_VECTOR2,
	FIELD_VECTOR3,
	FIELD_COLOR,
	FIELD_QUATERNION,
	FIELD_TRANSFORM3D,
	FIELD_MOTE,
	FIELD_TYPE_COUNT,
};

struct SwarmField {
	StringName name;
	SwarmFieldType type = FIELD_FLOAT;
	// Where the field sits in a native struct. A schema lays its fields out in order and ignores this.
	uint32_t offset = 0;
};

// One kind of component. `size` is the bytes of one value, and zero for a tag, which has no fields and no
// storage. A mote that has a tag is found by it, and nothing more.
struct SwarmComponent {
	StringName name;
	LocalVector<SwarmField> fields;
	uint32_t size = 0;
	uint32_t align = 1;
	// What a new value holds. `size` bytes, and empty for a tag.
	LocalVector<uint8_t> defaults;

	[[nodiscard]] bool is_tag() const { return size == 0; }
	// The field with this name, or nullptr.
	[[nodiscard]] const SwarmField *find_field(const StringName &in_name_arg) const {
		for (const SwarmField &field : fields) {
			if (field.name == in_name_arg) {
				return &field;
			}
		}
		return nullptr;
	}
};

// Every component a world knows. A component is a named schema of typed fields, or a native struct that
// describes its fields with offsets. Registering a name again with the same layout returns the first id,
// so a kit and a script can both ask for the same component.
class ComponentRegistry final {
public:
	static constexpr uint32_t MAX_COMPONENTS = 4096;
	static constexpr uint32_t MAX_FIELDS = 64;
	// A column is allocated to this alignment, so no field type may ask for more.
	static constexpr uint32_t MAX_ALIGN = 16;

private:
	LocalVector<SwarmComponent> components;
	HashMap<StringName, ComponentId> by_name;

	[[nodiscard]] static bool _has_valid_fields(const LocalVector<SwarmField> &in_fields);
	[[nodiscard]] static bool _has_valid_offsets(const LocalVector<SwarmField> &in_fields, uint32_t in_size_arg);
	[[nodiscard]] static bool _has_same_layout(const SwarmComponent &in_a_arg, const SwarmComponent &in_b_arg);
	[[nodiscard]] ComponentId _add(SwarmComponent &&in_component);
	[[nodiscard]] ComponentId _add_native(SwarmComponent &&in_component);

public:
	[[nodiscard]] static uint32_t get_field_size(SwarmFieldType in_type_arg);
	[[nodiscard]] static uint32_t get_field_align(SwarmFieldType in_type_arg);

	// Fields are laid out in order, each at its natural alignment. A schema with no fields is a tag.
	// Returns INVALID_COMPONENT and prints why when the name or a field is wrong.
	[[nodiscard]] ComponentId add_schema(const StringName &in_name_arg, const LocalVector<SwarmField> &in_fields);

	// A struct that holds nothing but memory and is made by `T{}`. Each field gives its offset.
	template <class T>
	[[nodiscard]] ComponentId add_native(const StringName &in_name_arg, const LocalVector<SwarmField> &in_fields) {
		static_assert(std::is_trivially_copyable_v<T>, "A native component is moved as bytes.");
		static_assert(std::is_default_constructible_v<T>, "A native component needs a default value.");
		static_assert(alignof(T) <= MAX_ALIGN, "A native component is aligned to at most 16.");
		static_assert(sizeof(T) > 0, "A native component has a size.");
		const T value{};
		SwarmComponent component;
		component.name = in_name_arg;
		component.fields = in_fields;
		component.size = sizeof(T);
		component.align = alignof(T);
		component.defaults.resize_uninitialized(sizeof(T));
		memcpy(component.defaults.ptr(), &value, sizeof(T));
		return _add_native(std::move(component));
	}

	[[nodiscard]] ComponentId find(const StringName &in_name_arg) const;
	[[nodiscard]] const SwarmComponent &get(ComponentId in_component) const { return components[in_component]; }
	[[nodiscard]] bool has(ComponentId in_component) const { return in_component < components.size(); }
	[[nodiscard]] uint32_t get_count() const { return components.size(); }
};
