/**************************************************************************/
/*  resource_importer_scene_rules.h                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"

// Rules of the scene import that read no scene and no editor state.
namespace SceneImportRules {

// The numbers of these enums are stored in import files and in the import settings,
// so a value never changes once it has shipped.
enum class LightBake : int {
	DISABLED = 0,
	STATIC = 1,
	STATIC_LIGHTMAPS = 2,
	DYNAMIC = 3,
};

enum class PhysicsMode : int {
	NONE = 0,
	MESH_AND_STATIC = 1,
	RIGID_AND_MESH = 2,
	AREA_ONLY = 4,
};

enum class NavMeshMode : int {
	DISABLED = 0,
	MESH_AND_NAVMESH = 1,
	NAVMESH_ONLY = 2,
};

enum class OccluderMode : int {
	DISABLED = 0,
	MESH_AND_OCCLUDER = 1,
	OCCLUDER_ONLY = 2,
};

enum class MeshOverride : int {
	DEFAULT = 0,
	ENABLE = 1,
	DISABLE = 2,
};

enum class BodyKind : int {
	STATIC = 0,
	DYNAMIC = 1,
	AREA = 2,
};

enum class ShapeKind : int {
	DECOMPOSE_CONVEX = 0,
	SIMPLE_CONVEX = 1,
	TRIMESH = 2,
	BOX = 3,
	SPHERE = 4,
	CYLINDER = 5,
	CAPSULE = 6,
	AUTOMATIC = 7,
};

enum class TrackMode : int {
	IF_PRESENT = 0,
	IF_PRESENT_FOR_ALL = 1,
	NEVER = 2,
};

enum TrackChannel : int {
	CHANNEL_POSITION,
	CHANNEL_ROTATION,
	CHANNEL_SCALE,
	CHANNEL_BLEND_SHAPE,
	CHANNEL_COUNT,
};

enum class NodeRole {
	OCCLUDER,
	NAVMESH,
	COLLISION_ONLY,
	RIGID_BODY,
	COLLISION,
	VEHICLE,
	WHEEL,
	MESH_DATA,
	PLAIN,
};

enum class Visibility {
	UNDECIDED,
	HIDDEN,
	SHOWN,
};

enum class RestWarning {
	NONE = 0,
	RETARGETED = 1,
	FEW_BONES = 2,
	NO_ANIMATION = 3,
};

// A name hint is a suffix such as "-col" or "_col". Copy numbers and spaces after it are ignored.
[[nodiscard]] bool has_name_hint(const String &in_name, const String &in_hint);
[[nodiscard]] String strip_name_hint(const String &in_name, const String &in_hint);
[[nodiscard]] NodeRole get_node_role(const String &in_name, bool in_is_mesh);

[[nodiscard]] Visibility get_type_visibility(const String &in_import_type, const String &in_option);

// A null pointer means the option is not set.
[[nodiscard]] ShapeKind resolve_shape_kind(const int *in_shape, const int *in_body);
[[nodiscard]] PhysicsMode get_physics_mode(bool in_generate, const int *in_body);

[[nodiscard]] RestWarning get_rest_warning(bool in_has_animation, bool in_has_unique_names, int in_found_bones, bool in_bones_left);

// The slot a new cache goes into, so that the caches stay sorted by their checksum text. It is
// the size of the list to append, and CACHE_KNOWN when the checksum is already there.
constexpr int CACHE_KNOWN = -1;
[[nodiscard]] int get_cache_slot(const Vector<String> &in_sorted_sums, const String &in_new_sum);

[[nodiscard]] String get_slice_key(int in_slice, const String &in_suffix);
// Seven values per slice: name, start, end, loop mode, save flag, save path, keep flag. The
// dictionary is a shared handle and a key that is missing is added as null, as it always was.
[[nodiscard]] Array get_animation_slices(Dictionary in_settings, float in_fps);

// The channel a track type feeds, or -1 for the types the import does not trim.
[[nodiscard]] int get_trim_channel(Animation::TrackType in_type);
// Where a track of one channel goes so that the tracks of a node stay in channel order.
[[nodiscard]] int get_track_insert_position(const Animation &in_animation, const EntityPath &in_path, Animation::TrackType in_type);
// Moves the kept tracks to the front in order and removes the rest.
void keep_tracks(Animation &out_animation, const LocalVector<int> &in_kept);

} //namespace SceneImportRules
