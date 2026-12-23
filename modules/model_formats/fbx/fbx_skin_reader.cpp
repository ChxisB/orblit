/**************************************************************************/
/*  fbx_skin_reader.cpp                                                   */

// FBXDocument: skins and the joints they bind.

#include "fbx_convert.h"
#include "fbx_document.h"

#include "modules/model_formats/gltf/skin_tool.h"

void FBXDocument::_add_joint(Ref<FBXState> in_state_arg, Ref<GLTFSkin> in_skin, GLTFNodeIndex in_node_index) {
	in_skin->joints.push_back(in_node_index);
	in_skin->joints_original.push_back(in_node_index);
	in_state_arg->nodes.write[in_node_index]->joint = true;
}

void FBXDocument::_add_skin(Ref<FBXState> in_state_arg, Ref<GLTFSkin> in_skin) {
	in_state_arg->skin_indices.push_back(in_state_arg->skins.size());
	in_state_arg->skins.push_back(in_skin);
}

void FBXDocument::_read_skin(Ref<FBXState> in_state_arg, const ufbx_skin_deformer &in_deformer) {
	// A deformer that binds nothing gets no skin. It keeps its slot, so the
	// slots still line up with the file's deformers.
	if (in_deformer.clusters.count == 0 || in_deformer.weights.count == 0) {
		in_state_arg->skin_indices.push_back(-1);
		return;
	}

	Ref<GLTFSkin> skin;
	skin.instantiate();
	skin->inverse_binds.resize(in_deformer.clusters.count);
	for (int joint_i = 0; joint_i < int(in_deformer.clusters.count); joint_i++) {
		const ufbx_skin_cluster *cluster = in_deformer.clusters[joint_i];
		skin->inverse_binds.write[joint_i] = FBXConvert::to_transform(cluster->geometry_to_bone);
		_add_joint(in_state_arg, skin, cluster->bone_node->typed_id);
	}
	skin->set_name(in_deformer.name.length > 0 ? FBXConvert::to_string(in_deformer.name) : vformat("skin_%s", itos(in_deformer.typed_id)));
	_add_skin(in_state_arg, skin);
}

// A bone no deformer binds is still a joint. The first bone of each such chain
// gets a skin of its own, so that a skeleton is built for it.
void FBXDocument::_read_unbound_bones(Ref<FBXState> in_state_arg) {
	for (const ufbx_bone *bone : in_state_arg->scene->bones) {
		for (const ufbx_node *instance : bone->instances) {
			const GLTFNodeIndex node_index = instance->typed_id;
			Ref<GLTFNode> node = in_state_arg->nodes.write[node_index];
			if (node->joint) {
				continue;
			}
			node->joint = true;
			if (instance->parent && instance->parent->attrib_type == UFBX_ELEMENT_BONE) {
				continue;
			}
			Ref<GLTFSkin> skin;
			skin.instantiate();
			_add_joint(in_state_arg, skin, node_index);
			skin->set_name(vformat("skin_%s", itos(in_state_arg->skins.size())));
			_add_skin(in_state_arg, skin);
		}
	}
}

Error FBXDocument::_parse_skins(Ref<FBXState> in_state_arg) {
	for (const ufbx_skin_deformer *deformer : in_state_arg->scene->skin_deformers) {
		_read_skin(in_state_arg, *deformer);
	}
	_read_unbound_bones(in_state_arg);
	// The mesh reader looks a skin up by its deformer, so this copy keeps the
	// empty slots.
	in_state_arg->original_skin_indices = in_state_arg->skin_indices.duplicate();

	// The shared skin pass drops the empty slots and lists every bound node.
	HashMap<GLTFNodeIndex, bool> joint_mapping;
	const Error err = SkinTool::_asset_parse_skins(in_state_arg->original_skin_indices, in_state_arg->skins.duplicate(), in_state_arg->nodes.duplicate(), in_state_arg->skin_indices, in_state_arg->skins, joint_mapping);
	if (err != OK) {
		return err;
	}
	for (int i = 0; i < in_state_arg->skins.size(); i++) {
		Ref<GLTFSkin> skin = in_state_arg->skins.write[i];
		RETURN_VALUE_IF(skin.is_null(), ERR_PARSE_ERROR);
		// Expand and verify the skin
		RETURN_VALUE_IF(SkinTool::_expand_skin(in_state_arg->nodes, skin), ERR_PARSE_ERROR);
		RETURN_VALUE_IF(SkinTool::_verify_skin(in_state_arg->nodes, skin), ERR_PARSE_ERROR);
	}
	print_verbose("FBX: Total skins: " + itos(in_state_arg->skins.size()));

	for (const KeyValue<GLTFNodeIndex, bool> &bound : joint_mapping) {
		if (bound.value && bound.key < in_state_arg->nodes.size()) {
			in_state_arg->nodes.write[bound.key]->joint = true;
		}
	}
	return OK;
}
