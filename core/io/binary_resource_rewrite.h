/**************************************************************************/
/*  binary_resource_rewrite.h                                             */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/resource_uid.h"
#include "core/string/ustring.h"

// Patches a binary resource file in place without loading it. Each function
// writes a copy beside the file and swaps the copy in once it is complete, so
// a failure leaves the original untouched.
namespace BinaryResourceRewrite {

// Stores a new UID in the header.
[[nodiscard]] Error set_uid(const String &in_path, ResourceUID::ID in_uid);

// Replaces the stored paths of external resources. The map is keyed by the
// full "res://" path. A path stored relative to the file stays relative.
[[nodiscard]] Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map);

} // namespace BinaryResourceRewrite
