/**************************************************************************/
/*  collada_import_scene.cpp                                              */

#include "core/config/project_settings.h"
#include "editor/import/spatial/collada_import.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/path_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

Light3D *new_light(Collada::LightData::Mode in_mode) {
	switch (in_mode) {
		case Collada::LightData::MODE_OMNI:
			return heap_new(OmniLight3D);
		case Collada::LightData::MODE_SPOT:
			return heap_new(SpotLight3D);
		default: // Directional, and an ambient light standing in for one.
			return heap_new(DirectionalLight3D);
	}
}

// Only the size or angle is taken. The vertical one wins when the file gives both.
void set_projection(Camera3D &r_camera, const Collada::CameraData &in_data) {
	if (in_data.mode == Collada::CameraData::MODE_ORTHOGONAL) {
		const float y_mag = in_data.orthogonal.y_mag;
		const float mag = y_mag ? y_mag : in_data.orthogonal.x_mag;
		if (mag) {
			r_camera.set_keep_aspect_mode(y_mag ? Camera3D::KEEP_HEIGHT : Camera3D::KEEP_WIDTH);
			r_camera.set_orthogonal(mag * 2.0, in_data.z_near, in_data.z_far);
		}
		return;
	}
	const float y_fov = in_data.perspective.y_fov;
	const float x_fov = in_data.perspective.x_fov;
	if (y_fov || x_fov) {
		r_camera.set_perspective(y_fov ? y_fov : x_fov / in_data.aspect, in_data.z_near, in_data.z_far);
	}
}

} // namespace

void ColladaImport::_pre_process_lights(const Collada::Node *in_node) {
	if (in_node->type == Collada::Node::TYPE_LIGHT) {
		const String &id = static_cast<const Collada::NodeLight *>(in_node)->light;
		const Collada::LightData *light = collada.state.light_data_map.getptr(id);
		found_directional = found_directional || (light && light->mode == Collada::LightData::MODE_DIRECTIONAL);
	}
	for (const Collada::Node *child : in_node->children) {
		_pre_process_lights(child);
	}
}

void ColladaImport::_create_scene_skeletons(Collada::Node *in_node) {
	if (in_node->type == Collada::Node::TYPE_SKELETON) {
		Skeleton3D *skeleton = heap_new(Skeleton3D);
		int next_bone = 0;
		for (Collada::Node *child : in_node->children) {
			_populate_skeleton(skeleton, child, next_bone, -1);
		}
		// The file gives rests in model space. The skeleton wants them relative to the parent.
		skeleton->localize_rests();
		skeleton_map[in_node] = skeleton;
	}
	for (Collada::Node *child : in_node->children) {
		_create_scene_skeletons(child);
	}
}

void ColladaImport::_populate_skeleton(Skeleton3D *in_skeleton, Collada::Node *in_node, int &r_next_bone, int in_parent) {
	if (in_node->type != Collada::Node::TYPE_JOINT) {
		return;
	}
	const Collada::NodeJoint *joint = static_cast<const Collada::NodeJoint *>(in_node);
	// Counted here and not asked of the skeleton, so a refused bone still takes an index.
	const int bone = r_next_bone++;
	in_skeleton->add_bone(joint->name);
	if (in_parent >= 0) {
		in_skeleton->set_bone_parent(bone, in_parent);
	}
	node_map[joint->id] = { in_skeleton, bone };
	node_name_map[joint->name] = joint->id;
	skeleton_bone_map[in_skeleton][joint->sid] = bone;

	const Transform3D pose = collada.fix_transform(joint->compute_transform(collada)) * joint->post_transform;
	in_skeleton->set_bone_pose_position(bone, pose.origin);
	in_skeleton->set_bone_pose_rotation(bone, pose.basis.get_rotation_quaternion());
	in_skeleton->set_bone_pose_scale(bone, pose.basis.get_scale());
	if (collada.state.bone_rest_map.has(joint->sid)) {
		in_skeleton->set_bone_rest(bone, collada.fix_transform(collada.state.bone_rest_map[joint->sid]));
	} else {
		PRINT_WARNING("Collada: Joint has no rest.");
	}

	for (Collada::Node *child : joint->children) {
		_populate_skeleton(in_skeleton, child, r_next_bone, bone);
	}
}

// An ambient light becomes a sun only when the project asks and the file has no sun of its own.
bool ColladaImport::_is_unused_ambient_light(const Collada::Node &in_node) const {
	if (in_node.type != Collada::Node::TYPE_LIGHT) {
		return false;
	}
	const String &id = static_cast<const Collada::NodeLight &>(in_node).light;
	const Collada::LightData *light = collada.state.light_data_map.getptr(id);
	return light && light->mode == Collada::LightData::MODE_AMBIENT && (found_directional || !bool(GET_PROJECT_SETTING("collada/use_ambient")));
}

Entity3D *ColladaImport::_new_entity(const Collada::Node &in_node) const {
	switch (in_node.type) {
		case Collada::Node::TYPE_LIGHT: {
			const String &id = static_cast<const Collada::NodeLight &>(in_node).light;
			const Collada::LightData *light = collada.state.light_data_map.getptr(id);
			return light ? static_cast<Entity3D *>(new_light(light->mode)) : heap_new(Entity3D);
		}
		case Collada::Node::TYPE_CAMERA: {
			Camera3D *camera = heap_new(Camera3D);
			const String &id = static_cast<const Collada::NodeCamera &>(in_node).camera;
			if (const Collada::CameraData *data = collada.state.camera_data_map.getptr(id)) {
				set_projection(*camera, *data);
			}
			return camera;
		}
		case Collada::Node::TYPE_GEOMETRY: {
			if (collada.state.curve_data_map.has(static_cast<const Collada::NodeGeometry &>(in_node).source)) {
				return heap_new(Path3D);
			}
			return heap_new(ImporterMeshInstance3D);
		}
		default:
			return heap_new(Entity3D);
	}
}

void ColladaImport::_attach_node(Entity3D *in_entity, const Collada::Node &in_node, Entity3D *in_parent) {
	if (!in_node.name.is_empty()) {
		in_entity->set_name(in_node.name);
	}
	node_map[in_node.id] = { in_entity };
	// Recorded before the parent can rename the node to keep sibling names apart.
	node_name_map[in_entity->get_name()] = in_node.id;
	in_entity->set_transform(collada.fix_transform(in_node.default_transform) * in_node.post_transform);
	in_parent->add_child(in_entity, true);
	in_entity->set_owner(scene);
	if (!in_node.empty_draw_type.is_empty()) {
		in_entity->set_meta("empty_draw_type", Variant(in_node.empty_draw_type));
	}
}

Error ColladaImport::_create_scene(Collada::Node *in_node_arg, Entity3D *in_parent) {
	// Joints are bones of their skeleton by now.
	if (in_node_arg->type == Collada::Node::TYPE_JOINT || _is_unused_ambient_light(*in_node_arg)) {
		return OK;
	}
	Entity3D *node = nullptr;
	if (in_node_arg->type == Collada::Node::TYPE_SKELETON) {
		RETURN_VALUE_IF(!skeleton_map.has(in_node_arg), ERR_CANT_CREATE);
		node = skeleton_map[in_node_arg];
	} else {
		node = _new_entity(*in_node_arg);
	}
	_attach_node(node, *in_node_arg, in_parent);

	for (Collada::Node *child : in_node_arg->children) {
		RETURN_IF_ERROR(_create_scene(child, node));
	}
	return OK;
}
