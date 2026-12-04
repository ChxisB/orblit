/**************************************************************************/
/*  skin_tool.h                                                           */

#pragma once

#include "gltf_defines.h"
#include "structures/gltf_node.h"
#include "structures/gltf_skeleton.h"
#include "structures/gltf_skin.h"

#include "core/containers/rb_set.h"

using SkinNodeIndex = int;
using SkinSkeletonIndex = int;

class SkinTool {
public:
	static String _sanitize_bone_name(const String &in_name_arg);
	static String _gen_unique_bone_name(HashSet<String> &out_unique_names, const String &in_name_arg);
	static SkinNodeIndex _find_highest_node(Vector<Ref<GLTFNode>> &out_nodes, const Vector<SkinNodeIndex> &in_subset);
	static bool _capture_nodes_in_skin(const Vector<Ref<GLTFNode>> &in_nodes, Ref<GLTFSkin> in_skin, const SkinNodeIndex in_node_index);
	static void _capture_nodes_for_multirooted_skin(Vector<Ref<GLTFNode>> &out_nodes, Ref<GLTFSkin> in_skin);
	static void _recurse_children(
			Vector<Ref<GLTFNode>> &out_nodes,
			const SkinNodeIndex in_node_index,
			RBSet<SkinNodeIndex> &out_all_skin_nodes,
			HashSet<SkinNodeIndex> &out_child_visited_set);
	static Error _reparent_non_joint_skeleton_subtrees(
			Vector<Ref<GLTFNode>> &out_nodes,
			Ref<GLTFSkeleton> in_skeleton,
			const Vector<SkinNodeIndex> &in_non_joints);
	static Error _determine_skeleton_roots(
			Vector<Ref<GLTFNode>> &out_nodes,
			Vector<Ref<GLTFSkeleton>> &out_skeletons,
			const SkinSkeletonIndex in_skel_i);
	static Error _map_skin_joints_indices_to_skeleton_bone_indices(
			Vector<Ref<GLTFSkin>> &out_skins,
			Vector<Ref<GLTFSkeleton>> &out_skeletons,
			Vector<Ref<GLTFNode>> &out_nodes);
	static String _gen_unique_name(HashSet<String> &unique_names, const String &in_name_arg);
	static bool _skins_are_same(const Ref<Skin> in_skin_a, const Ref<Skin> in_skin_b);
	static void _remove_duplicate_skins(Vector<Ref<GLTFSkin>> &out_skins);
	static void _check_if_parent_needs_to_become_joint(
			const Vector<Ref<GLTFNode>> &in_all_nodes,
			const Vector<GLTFNodeIndex> &in_skeleton_node_indices,
			const Ref<GLTFNode> &in_gltf_node,
			Vector<GLTFNodeIndex> &out_non_joint_indices);

public:
	static Error _expand_skin(Vector<Ref<GLTFNode>> &out_nodes, Ref<GLTFSkin> in_skin);
	static Error _verify_skin(Vector<Ref<GLTFNode>> &out_nodes, Ref<GLTFSkin> in_skin);
	static Error _asset_parse_skins(
			const Vector<SkinNodeIndex> &in_input_skin_indices,
			const Vector<Ref<GLTFSkin>> &in_input_skins,
			const Vector<Ref<GLTFNode>> &in_input_nodes,
			Vector<SkinNodeIndex> &out_output_skin_indices,
			Vector<Ref<GLTFSkin>> &out_output_skins,
			HashMap<GLTFNodeIndex, bool> &out_joint_mapping);
	static Error _determine_skeletons(
			Vector<Ref<GLTFSkin>> &out_skins,
			Vector<Ref<GLTFNode>> &out_nodes,
			Vector<Ref<GLTFSkeleton>> &out_skeletons,
			const Vector<GLTFNodeIndex> &in_single_skeleton_root,
			bool in_turn_non_joint_descendants_into_bones);
	static Error _create_skeletons(
			HashSet<String> &out_unique_names,
			Vector<Ref<GLTFSkin>> &out_skins,
			Vector<Ref<GLTFNode>> &out_nodes,
			HashMap<ObjectID, GLTFSkeletonIndex> &out_skeleton3d_to_fbx_skeleton,
			Vector<Ref<GLTFSkeleton>> &out_skeletons,
			HashMap<GLTFNodeIndex, Entity *> &out_scene_nodes,
			int in_naming_version);
	static Error _create_skins(Vector<Ref<GLTFSkin>> &skins, Vector<Ref<GLTFNode>> &nodes, bool use_named_skin_binds, HashSet<String> &unique_names);
};
