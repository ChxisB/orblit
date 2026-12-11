/**************************************************************************/
/*  collada_import.h                                                      */

#pragma once

#include "editor/import/spatial/collada.h"
#include "scene/resources/animation.h"
#include "scene/resources/curve.h"
#include "scene/resources/material.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/texture.h"

class Entity3D;
class ImporterMeshInstance3D;
class Path3D;
class Skeleton3D;

// The bone influences of each position of a skinned mesh.
using ColladaSkinWeights = Vector<Vector<Collada::Vertex::Weight>>;

// Whether vectors must be turned from the file's Z-up to the engine's Y-up.
inline bool collada_is_z_up([[maybe_unused]] const Collada &in_collada) {
#ifndef NO_UP_AXIS_SWAP
	return in_collada.state.up_axis == Vector3::AXIS_Z;
#else
	return false;
#endif
}

inline Vector3 collada_z_up_to_y_up(const Vector3 &in_vector) {
	return Vector3(in_vector.x, in_vector.z, -in_vector.y);
}

// What one ImporterMesh is built from.
struct ColladaMeshRequest {
	const Collada::MeshData *data = nullptr;
	const HashMap<String, Collada::NodeGeometry::Material> *materials = nullptr;
	Transform3D xform; // Moves skinned vertices into the skeleton's space.
	Vector<int> bone_remap; // Joint index in the skin to bone index in the skeleton.
	const Collada::SkinControllerData *skin = nullptr;
	const Collada::MorphControllerData *morph = nullptr;
	Vector<Ref<ImporterMesh>> morph_meshes;
	bool optimize = false;
	bool compress = false;
	bool keep_materials = false;
};

// Everything one primitive list is read from.
struct ColladaPrimitiveSource {
	const Collada &collada;
	const Collada::MeshData &meshdata;
	const Collada::MeshData::Primitives &p;
	const ColladaSkinWeights &weights;
	bool weld = false; // Equal corners share a vertex. Morph shapes need every corner kept.
	bool mirrored = false;
};

// The vertices of one primitive list, the triangles over them and what each vertex carries.
struct ColladaSurface {
	Vector<Collada::Vertex> vertices;
	Vector<int> indices;
	bool has_normal = false;
	bool has_tangent = false;
	bool has_uv = false;
	bool has_uv2 = false;
	bool has_color = false;
};

[[nodiscard]] Error collada_read_skin_weights(const Collada::SkinControllerData &in_skin, const Vector<int> &in_bone_remap, ColladaSkinWeights &r_weights);
[[nodiscard]] Error collada_read_surface(const ColladaPrimitiveSource &in_source, ColladaSurface &r_surface);

// One run of the importer: the parsed document and the engine objects made from it.
struct ColladaImport final {
	Collada collada;
	Entity3D *scene = nullptr;
	Vector<Ref<Animation>> animations;
	Vector<String> missing_textures;
	bool use_mesh_builtin_materials = false;
	float bake_fps = 30;

	Error load(const String &in_path, int in_flags_arg, bool in_force_make_tangents, bool in_use_compression);
	void create_animations(bool in_import_value_tracks);

private:
	struct NodeMap {
		Entity3D *node = nullptr;
		int bone = -1; // Set when the collada node became a bone of `node`.
		List<int> anim_tracks{};
	};
	struct MeshBuild;
	struct NodeTracks;
	struct TrackChoice;

	bool found_directional = false;
	bool force_make_tangents = false;

	HashMap<String, NodeMap> node_map; // Collada node id to engine node.
	HashMap<String, String> node_name_map; // Node name to collada node id.
	HashMap<String, Ref<ImporterMesh>> mesh_cache;
	HashMap<String, Ref<Curve3D>> curve_cache;
	HashMap<String, Ref<Material>> material_cache;
	HashMap<Collada::Node *, Skeleton3D *> skeleton_map;
	HashMap<Skeleton3D *, HashMap<String, int>> skeleton_bone_map; // Joint sid to bone.

	HashSet<String> valid_animated_nodes;
	Vector<int> valid_animated_properties;

	HashSet<String> mesh_unique_names;
	HashSet<String> material_unique_names;

	static String _take_unique_name(HashSet<String> &r_taken, const String &in_base);

	void _pre_process_lights(const Collada::Node *in_node);
	void _create_scene_skeletons(Collada::Node *in_node);
	void _populate_skeleton(Skeleton3D *in_skeleton, Collada::Node *in_node, int &r_next_bone, int in_parent);
	Error _create_scene(Collada::Node *in_node_arg, Entity3D *in_parent);
	bool _is_unused_ambient_light(const Collada::Node &in_node) const;
	Entity3D *_new_entity(const Collada::Node &in_node) const;
	void _attach_node(Entity3D *in_entity, const Collada::Node &in_node, Entity3D *in_parent);

	Error _create_material(const String &in_target);
	void _set_channels(StandardMaterial3D &r_material, const Collada::Effect &in_effect);
	Ref<Material> _bound_material(const String &in_symbol, const HashMap<String, Collada::NodeGeometry::Material> &in_bindings);
	String _texture_file(const Collada::Effect &in_effect, const Collada::Effect::Channel &in_channel);
	Ref<Texture2D> _load_texture(const Collada::Effect &in_effect, const Collada::Effect::Channel &in_channel);

	Error _create_mesh_surfaces(const ColladaMeshRequest &in_request, const Ref<ImporterMesh> &in_mesh);
	Error _add_blend_shapes(const Collada::MorphControllerData *in_morph_data, const Ref<ImporterMesh> &in_mesh);
	Error _create_surface(const MeshBuild &in_build, const Collada::MeshData::Primitives &in_primitives, int in_surface);

	Error _create_resources(Collada::Node *in_node_arg, bool in_use_compression);
	Error _fill_path(Path3D &in_path, const String &in_source);
	Error _build_curve(const Collada::CurveData &cd, Ref<Curve3D> &r_curve) const;
	Vector3 _curve_vector(const Collada::CurveData::Source &in_source, int in_point) const;
	Error _fill_mesh_instance(ImporterMeshInstance3D &in_instance, const Collada::NodeGeometry &in_node, bool in_use_compression);
	Error _follow_controllers(const Collada::NodeGeometry &in_node, ImporterMeshInstance3D &in_instance, ColladaMeshRequest &r_request, String &r_mesh_id);
	Error _bind_skin(const Collada::NodeGeometry &in_node, ImporterMeshInstance3D &in_instance, ColladaMeshRequest &r_request);
	Error _build_morph_meshes(const Collada::MorphControllerData &in_morph, ColladaMeshRequest &r_request);
	Error _find_or_build_mesh(const String &meshid, ColladaMeshRequest &r_request, Ref<ImporterMesh> &r_mesh);
	void _set_instance_materials(ImporterMeshInstance3D &in_instance, const Collada::NodeGeometry &in_node, const Collada::MeshData &in_data);

	void _fix_param_animation_tracks();
	const Collada::MorphControllerData *_next_morph(String &r_source, HashSet<String> &r_seen) const;
	void _retarget_tracks(const String &in_track_name, const String &in_mesh_name, const String &in_node_id);
	void _file_track(int in_track);
	void create_animation(int in_clip, bool in_import_value_tracks);
	TrackChoice _choose_tracks(int in_clip) const;
	bool _animate_node(Animation &r_animation, const String &in_node_id, const TrackChoice &in_choice, const Vector<real_t> &in_times);
	bool _animate_property(Animation &r_animation, const Collada::AnimationTrack &in_track);
	void _pose_node(Collada::Node &r_node, const Vector<int> &in_tracks, real_t in_time);
	void _insert_pose_keys(Animation &r_animation, const NodeTracks &in_tracks, const Collada::Node &in_node, real_t in_time);
};
