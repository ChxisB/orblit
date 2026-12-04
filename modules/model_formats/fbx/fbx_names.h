/**************************************************************************/
/*  fbx_names.h                                                           */

#pragma once

#include "core/containers/hash_set.h"
#include "core/string/ustring.h"

// Nodes, bones, meshes and clips each need a name of their own in the imported
// scene. A taken name gets the first free number from 2 upwards.
namespace FBXNames {

// Returns the name as a valid node name that r_used did not hold, and adds it.
[[nodiscard]] String claim_entity_name(HashSet<String> &r_used, const String &in_name);

// The same for a clip, which an animation library also restricts.
[[nodiscard]] String claim_animation_name(HashSet<String> &r_used, const String &in_name);

// Artists mark a clip that repeats by how they name it.
[[nodiscard]] bool is_looping_clip_name(const String &in_name);

} // namespace FBXNames
