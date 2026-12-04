/**************************************************************************/
/*  object_id.h                                                           */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/typedefs.h"

// Class to store an object ID (int64)
// needs to be compatile with int64 because this is what Variant uses
// Also, need to be explicitly only castable to 64 bits integer types
// to avoid bugs due to loss of precision

class ObjectID {
	uint64_t id = 0;

public:
	_ALWAYS_INLINE_ bool is_ref_counted() const { return (id & (uint64_t(1) << 63)) != 0; }
	_ALWAYS_INLINE_ bool is_valid() const { return id != 0; }
	_ALWAYS_INLINE_ bool is_null() const { return id == 0; }
	_ALWAYS_INLINE_ operator uint64_t() const { return id; }
	_ALWAYS_INLINE_ operator int64_t() const { return (int64_t)id; }

	_ALWAYS_INLINE_ bool operator==(const ObjectID &in_id_arg) const { return id == in_id_arg.id; }
	_ALWAYS_INLINE_ bool operator!=(const ObjectID &in_id_arg) const { return id != in_id_arg.id; }
	_ALWAYS_INLINE_ bool operator<(const ObjectID &in_id_arg) const { return id < in_id_arg.id; }

	_ALWAYS_INLINE_ void operator=(int64_t in_int64) { id = in_int64; }
	_ALWAYS_INLINE_ void operator=(uint64_t in_uint64) { id = in_uint64; }

	uint32_t hash() const { return HashMapHasherDefault::hash(id); }

	_ALWAYS_INLINE_ ObjectID() {}
	_ALWAYS_INLINE_ explicit ObjectID(const uint64_t in_id_arg) { id = in_id_arg; }
	_ALWAYS_INLINE_ explicit ObjectID(const int64_t in_id_arg) { id = in_id_arg; }
};

template <>
struct is_zero_constructible<ObjectID> : std::true_type {};
