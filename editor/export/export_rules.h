/**************************************************************************/
/*  export_rules.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The parts of exporting that need neither an editor nor a file system.
namespace ExportRules {

// How many bytes take a position to the next multiple of the alignment.
// shortcut: int, so a position past 2 GiB wraps and may get no padding. Packs
// that large have this layout already, so widen it only with a format change.
int padding_to(int in_alignment, int in_position);

// A list the user typed, split at commas, without surrounding space or blanks.
Vector<String> split_list(const String &in_list);

// True when a wildcard filter matches the path, written with or without res://.
bool matches_any(const String &in_path, const Vector<String> &in_filters);

// Folds one value into a pack seed, so that content gets its own vector.
uint64_t mix_seed(uint64_t in_seed, uint64_t in_value);

// The element type matters: a signed one spreads its sign over the high bits.
template <typename T>
uint64_t mix_seed(uint64_t in_seed, const T *in_data, int64_t in_size) {
	for (int64_t i = 0; i < in_size; i++) {
		in_seed = ((in_seed << 5) + in_seed) ^ in_data[i];
	}
	return in_seed;
}

// The 16 byte initialization vector of a seed. The same seed gives the same
// encrypted bytes, which is what reproducible exports need.
Vector<uint8_t> iv_from_seed(uint64_t in_seed);

// The content of a .remap file, which turns a load of one path into another.
Vector<uint8_t> remap_file(const String &in_target);

// The options every ssh and scp call starts with. The two tools name the port
// flag differently.
Vector<String> ssh_options(const String &in_port_flag, const String &in_port);

} // namespace ExportRules
