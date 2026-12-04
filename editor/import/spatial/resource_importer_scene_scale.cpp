/**************************************************************************/
/*  resource_importer_scene_scale.cpp                                     */

#include "resource_importer_scene_scale.h"

#include "core/containers/hash_set.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/animation.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

struct ScaleTargets {
	HashSet<Entity3D *> spatials;
	HashSet<Ref<ImporterMesh>> meshes;
	HashSet<Ref<Skin>> skins;
	HashSet<Ref<Animation>> animations;
};

// One surface of a mesh, read out before the mesh is cleared and rebuilt.
struct ScaledSurface {
	Mesh::PrimitiveType primitive = {};
	uint64_t format = 0;
	Array arrays;
	Array blend_shapes;
	String name;
	Ref<Material> material;
};

void scale_vertices(Array &io_arrays, const Vector3 &in_scale) {
	Vector<Vector3> vertices = io_arrays[ArrayMesh::ARRAY_VERTEX];
	for (int i = 0; i < vertices.size(); i++) {
		vertices.write[i] = vertices[i] * in_scale;
	}
	io_arrays[ArrayMesh::ARRAY_VERTEX] = vertices;
}

ScaledSurface scale_read_surface(const Ref<ImporterMesh> &in_mesh, int in_surface, const Vector3 &in_scale) {
	ScaledSurface surface;
	surface.primitive = in_mesh->get_surface_primitive_type(in_surface);
	surface.format = in_mesh->get_surface_format(in_surface);
	surface.arrays = in_mesh->get_surface_arrays(in_surface);
	surface.name = in_mesh->get_surface_name(in_surface);
	surface.material = in_mesh->get_surface_material(in_surface);
	scale_vertices(surface.arrays, in_scale);

	for (int shape = 0; shape < in_mesh->get_blend_shape_count(); shape++) {
		Array shape_arrays = in_mesh->get_surface_blend_shape_arrays(in_surface, shape);
		scale_vertices(shape_arrays, in_scale);
		surface.blend_shapes.push_back(shape_arrays);
	}
	return surface;
}

void scale_mesh(const Ref<ImporterMesh> &in_mesh, const Vector3 &in_scale, bool in_is_shadow) {
	Vector<String> shape_names;
	for (int i = 0; i < in_mesh->get_blend_shape_count(); i++) {
		shape_names.append(in_mesh->get_blend_shape_name(i));
	}
	Vector<ScaledSurface> surfaces;
	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		surfaces.push_back(scale_read_surface(in_mesh, i, in_scale));
	}

	in_mesh->clear();
	for (const String &shape_name : shape_names) {
		in_mesh->add_blend_shape(shape_name);
	}
	for (const ScaledSurface &surface : surfaces) {
		in_mesh->add_surface(surface.primitive, surface.arrays, surface.blend_shapes, Dictionary(), surface.material, surface.name, surface.format);
	}

	const Ref<ImporterMesh> shadow = in_mesh->get_shadow_mesh();
	if (!in_is_shadow && shadow != in_mesh && shadow.is_valid()) {
		scale_mesh(shadow, in_scale, true);
	}
}

void scale_skin(const Ref<Skin> &in_skin, const Vector3 &in_scale) {
	for (int i = 0; i < in_skin->get_bind_count(); i++) {
		const Transform3D bind = in_skin->get_bind_pose(i);
		in_skin->set_bind_pose(i, Transform3D(bind.basis, in_scale * bind.origin));
	}
}

void scale_animation(const Ref<Animation> &in_animation, const Vector3 &in_scale) {
	for (int track = 0; track < in_animation->get_track_count(); track++) {
		if (in_animation->track_get_type(track) != Animation::TYPE_POSITION_3D) {
			continue;
		}
		for (int key = 0; key < in_animation->track_get_key_count(track); key++) {
			const Vector3 position = in_animation->track_get_key_value(track, key);
			in_animation->track_set_key_value(track, key, in_scale * position);
		}
	}
}

void scale_skeleton_bones(Skeleton3D *in_skeleton, const Vector3 &in_scale) {
	for (int bone = 0; bone < in_skeleton->get_bone_count(); bone++) {
		const Transform3D rest = in_skeleton->get_bone_rest(bone);
		const Vector3 pose_position = in_skeleton->get_bone_pose_position(bone);
		in_skeleton->set_bone_rest(bone, Transform3D(rest.basis, in_scale * rest.origin));
		in_skeleton->set_bone_pose_position(bone, in_scale * pose_position);
	}
}

void scale_collect(Entity *in_node, ScaleTargets &out_targets) {
	if (!in_node) {
		return;
	}
	if (Entity3D *spatial = Object::cast_to<Entity3D>(in_node)) {
		out_targets.spatials.insert(spatial);
		if (const ImporterMeshInstance3D *instance = Object::cast_to<ImporterMeshInstance3D>(in_node)) {
			if (instance->get_mesh().is_valid()) {
				out_targets.meshes.insert(instance->get_mesh());
			}
			if (instance->get_skin().is_valid()) {
				out_targets.skins.insert(instance->get_skin());
			}
		}
	}
	if (AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node)) {
		LocalVector<StringName> names;
		player->get_animation_list(&names);
		for (const StringName &name : names) {
			out_targets.animations.insert(player->get_animation(name));
		}
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		scale_collect(in_node->get_child(i), out_targets);
	}
}

void scale_apply(const ScaleTargets &in_targets, const Vector3 &in_scale) {
	for (Entity3D *spatial : in_targets.spatials) {
		spatial->set_position(in_scale * spatial->get_position());
		if (Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(spatial)) {
			scale_skeleton_bones(skeleton, in_scale);
		}
	}
	for (const Ref<ImporterMesh> &mesh : in_targets.meshes) {
		scale_mesh(mesh, in_scale, false);
	}
	for (const Ref<Skin> &skin : in_targets.skins) {
		scale_skin(skin, in_scale);
	}
	for (const Ref<Animation> &animation : in_targets.animations) {
		scale_animation(animation, in_scale);
	}
}

} //namespace

void SceneImportScale::apply_to_descendants(Entity *in_root, const Vector3 &in_scale) {
	ScaleTargets targets;
	scale_collect(in_root, targets);
	scale_apply(targets, in_scale);
}
