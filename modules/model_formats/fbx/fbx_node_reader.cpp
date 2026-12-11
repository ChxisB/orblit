/**************************************************************************/
/*  fbx_node_reader.cpp                                                   */

// FBXDocument: the file's node tree, rest poses and node names.

#include "fbx_convert.h"
#include "fbx_document.h"
#include "fbx_math.h"
#include "fbx_names.h"

namespace {

// One skin cluster that binds vertices to a bone, with the deformer it is part of.
struct BoneBinding {
	const ufbx_skin_cluster *cluster = nullptr;
	const ufbx_skin_deformer *deformer = nullptr;
};

const ufbx_skin_deformer *deformer_of(const ufbx_skin_cluster &in_cluster) {
	for (const ufbx_connection &connection : in_cluster.element.connections_src) {
		if (const ufbx_skin_deformer *deformer = ufbx_as_skin_deformer(connection.dst)) {
			return deformer;
		}
	}
	return nullptr;
}

LocalVector<BoneBinding> bindings_of(const ufbx_node &in_bone) {
	LocalVector<BoneBinding> bindings;
	for (const ufbx_connection &connection : in_bone.element.connections_src) {
		const ufbx_skin_cluster *cluster = ufbx_as_skin_cluster(connection.dst);
		if (!cluster) {
			continue;
		}
		if (const ufbx_skin_deformer *deformer = deformer_of(*cluster)) {
			bindings.push_back({ cluster, deformer });
		}
	}
	return bindings;
}

// Where the child sat inside its parent when one skin was bound to both.
Transform3D local_bind_pose(const ufbx_skin_cluster &in_child, const ufbx_skin_cluster &in_parent) {
	const ufbx_matrix world_to_parent = ufbx_matrix_invert(&in_parent.bind_to_world);
	const ufbx_matrix child_to_parent = ufbx_matrix_mul(&world_to_parent, &in_child.bind_to_world);
	return FBXConvert::to_transform(ufbx_matrix_to_transform(&child_to_parent));
}

struct RestPose {
	Transform3D pose;
	bool ambiguous = false;
};

// A bone's rest pose comes from its first bind pose. Skins that disagree about
// it, or a bone no skin shares with its parent, leave the initial pose.
RestPose find_rest_pose(const ufbx_node &in_node, const Transform3D &in_initial) {
	RestPose rest = { in_initial };
	if (!in_node.parent) {
		return rest;
	}
	const LocalVector<BoneBinding> children = bindings_of(in_node);
	if (children.is_empty()) {
		return rest;
	}
	const LocalVector<BoneBinding> parents = bindings_of(*in_node.parent);
	bool found = false;
	for (const BoneBinding &child : children) {
		for (const BoneBinding &parent : parents) {
			if (parent.deformer != child.deformer) {
				continue;
			}
			const Transform3D pose = local_bind_pose(*child.cluster, *parent.cluster);
			if (!found) {
				found = true;
				rest.pose = pose;
			} else if (FBXMath::rest_pose_difference(rest.pose, pose) >= 0.01f) {
				return { in_initial, true };
			}
		}
	}
	return rest;
}

} // namespace

Error FBXDocument::_parse_scenes(Ref<FBXState> in_state_arg) {
	// The skeleton node takes this name later.
	in_state_arg->unique_names.insert("Skeleton3D");
	// An FBX file holds one scene and it has no name.
	in_state_arg->scene_name = "";
	for (const ufbx_node *top_node : in_state_arg->scene->root_node->children) {
		in_state_arg->root_nodes.push_back(int(top_node->typed_id));
	}
	return OK;
}

Ref<GLTFNode> FBXDocument::_read_node(const ufbx_node &in_source) {
	Ref<GLTFNode> node;
	node.instantiate();
	node->height = int(in_source.node_depth);
	if (in_source.name.length > 0) {
		node->set_name(FBXConvert::to_string(in_source.name));
		node->set_original_name(node->get_name());
	} else if (in_source.is_root) {
		node->set_name("RootNode");
	}
	node->camera = in_source.camera ? int(in_source.camera->typed_id) : -1;
	node->light = in_source.light ? int(in_source.light->typed_id) : -1;
	node->mesh = in_source.mesh ? int(in_source.mesh->typed_id) : -1;
	node->transform = FBXConvert::to_transform(in_source.local_transform);
	for (const ufbx_node *child : in_source.children) {
		node->children.push_back(child->typed_id);
	}
	return node;
}

Error FBXDocument::_parse_nodes(Ref<FBXState> in_state_arg) {
	for (const ufbx_node *source : in_state_arg->scene->nodes) {
		Ref<GLTFNode> node = _read_node(*source);
		const RestPose rest = find_rest_pose(*source, node->transform);
		if (rest.ambiguous) {
			PRINT_WARNING(vformat("FBX: Entity '%s' has multiple bind poses, using initial pose as rest pose.", node->get_name()));
		}
		node->set_additional_data("ORBLIT_rest_transform", rest.pose);
		in_state_arg->nodes.push_back(node);
	}

	// Parents follow from the child lists. The first parent to claim a node keeps it.
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); node_i++) {
		for (const GLTFNodeIndex child_i : in_state_arg->nodes[node_i]->children) {
			RETURN_VALUE_IF_BAD_INDEX(child_i, in_state_arg->nodes.size(), ERR_FILE_CORRUPT);
			CONTINUE_IF(in_state_arg->nodes[child_i]->parent != -1);
			in_state_arg->nodes.write[child_i]->parent = node_i;
		}
	}
	return OK;
}

void FBXDocument::_assign_node_names(Ref<FBXState> in_state_arg) {
	HashSet<String> &used = in_state_arg->unique_names;
	for (const Ref<GLTFNode> &node : in_state_arg->nodes) {
		// The skeleton names its own joints.
		if (node->skeleton >= 0) {
			continue;
		}
		if (node->get_name().is_empty()) {
			const char *stem = "Entity";
			if (node->mesh >= 0) {
				stem = "Mesh";
			} else if (node->camera >= 0) {
				stem = "Camera3D";
			}
			node->set_name(FBXNames::claim_entity_name(used, stem));
		}
		// An unnamed node claims its stem twice, so it ends up with a number.
		// Saved scenes refer to these names.
		node->set_name(FBXNames::claim_entity_name(used, node->get_name()));
	}
}
