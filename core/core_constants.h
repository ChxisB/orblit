/**************************************************************************/
/*  core_constants.h                                                      */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/string/string_name.h"

class CoreConstants {
public:
	static int get_global_constant_count();
	static StringName get_global_constant_enum(int in_idx_arg);
	static bool is_global_constant_bitfield(int in_idx_arg);
	static bool get_ignore_value_in_docs(int in_idx_arg);
	static const char *get_global_constant_name(int in_idx_arg);
	static int64_t get_global_constant_value(int in_idx_arg);
	static bool is_global_constant(const StringName &in_name_arg);
	static int get_global_constant_index(const StringName &in_name_arg);
	static bool is_global_enum(const StringName &in_enum);
	static void get_enum_values(const StringName &in_enum, HashMap<StringName, int64_t> *out_values);
#ifdef TOOLS_ENABLED
	static void get_global_enums(List<StringName> *out_values);
#endif
};
