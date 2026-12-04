/**************************************************************************/
/*  entity_path.h                                                         */

#pragma once

#include "core/string/string_name.h"
#include "core/string/ustring.h"

#include <climits>

// Represents a path to a node or property in a hierarchy of nodes
// Note that EntityPath is (effectively) const: If you hold a EntityPath,
// you can expect it to remain unchanged, even if you make copies of
// it. This is achieved through copy-on-write (CoW).
class [[nodiscard]] _WARN_UNUSED_ EntityPath {
	struct Data {
		SafeRefCount refcount;
		Vector<StringName> path;
		Vector<StringName> subpath;
		StringName concatenated_path;
		StringName concatenated_subpath;
		bool absolute;
		// One word so a reader never sees a flag without its value. Zero means not computed.
		mutable SafeNumeric<uint32_t> hash_cache;
	};

	mutable Data *data = nullptr;
	void unref();

	uint32_t _compute_hash() const;

	// Copies the underlying data.
	// Every non-const function must call this before starting to mutate data.
	void _copy_on_write();

public:
	bool is_absolute() const;
	int get_name_count() const;
	StringName get_name(int in_idx_arg) const;
	int get_subname_count() const;
	StringName get_subname(int in_idx_arg) const;
	int get_total_name_count() const;
	Vector<StringName> get_names() const;
	Vector<StringName> get_subnames() const;
	StringName get_concatenated_names() const;
	StringName get_concatenated_subnames() const;
	EntityPath slice(int in_begin, int in_end_arg = INT_MAX) const;

	EntityPath rel_path_to(const EntityPath &in_np) const;
	EntityPath get_as_property_path() const;

	void prepend_period();

	_FORCE_INLINE_ uint32_t hash() const {
		if (!data) {
			return 0;
		}
		const uint32_t cached = data->hash_cache.get();
		return cached ? cached : _compute_hash();
	}

	explicit operator String() const;
	bool is_empty() const;

	bool operator==(const EntityPath &in_path) const;
	bool operator!=(const EntityPath &in_path) const;
	void operator=(const EntityPath &in_path);

	void simplify();
	EntityPath simplified() const;

	EntityPath(const Vector<StringName> &in_path, bool in_absolute);
	EntityPath(const Vector<StringName> &in_path, const Vector<StringName> &in_subpath, bool in_absolute);
	EntityPath(const EntityPath &in_path);
	EntityPath(const String &in_path);
	EntityPath() {}
	~EntityPath();
};

// Zero-constructing EntityPath initializes data to nullptr (and thus empty).
template <>
struct is_zero_constructible<EntityPath> : std::true_type {};
