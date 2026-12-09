/**************************************************************************/
/*  collada_skeletons.cpp                                                 */

#include "editor/import/spatial/collada_parse.h"

// Groups joints under skeletons and hangs each skinned mesh from its own.
namespace ColladaParse {
namespace {

using Node = Collada::Node;
using NodeGeometry = Collada::NodeGeometry;
using NodeJoint = Collada::NodeJoint;
using NodeSkeleton = Collada::NodeSkeleton;

NodeSkeleton *insert_skeleton(Node **r_slot) {
	Node *joint = *r_slot;
	NodeSkeleton *skeleton = heap_new(NodeSkeleton);
	*r_slot = skeleton;
	skeleton->children.push_back(joint);
	skeleton->parent = joint->parent;
	joint->parent = skeleton;
	return skeleton;
}

// A chain of joints shares one skeleton. Any other node ends the chain.
void create_skeletons(Node **r_slot, NodeSkeleton *in_skeleton = nullptr) {
	Node *node = *r_slot;
	NodeSkeleton *skeleton = nullptr;
	if (node->type == Node::TYPE_JOINT) {
		skeleton = in_skeleton ? in_skeleton : insert_skeleton(r_slot);
		static_cast<NodeJoint *>(node)->owner = skeleton;
	}
	for (int i = 0; i < node->children.size(); i++) {
		create_skeletons(&node->children.write[i], skeleton);
	}
}

void set_joint_owner(Node *in_node, NodeSkeleton *in_owner) {
	if (in_node->type != Node::TYPE_JOINT) {
		return;
	}
	static_cast<NodeJoint *>(in_node)->owner = in_owner;
	for (Node *child : in_node->children) {
		set_joint_owner(child, in_owner);
	}
}

bool is_above(const Node *in_upper, const Node *in_lower) {
	for (const Node *node = in_lower->parent; node; node = node->parent) {
		if (node == in_upper) {
			return true;
		}
	}
	return false;
}

// Answers whether the node was found and taken out of the tree.
bool remove_below(Node &r_parent, Node *in_node) {
	for (int i = 0; i < r_parent.children.size(); i++) {
		if (r_parent.children[i] == in_node) {
			r_parent.children.remove_at(i);
			return true;
		}
		if (remove_below(*r_parent.children[i], in_node)) {
			return true;
		}
	}
	return false;
}

bool remove_from_scene(Collada::VisualScene &r_scene, Node *in_node) {
	for (int i = 0; i < r_scene.root_nodes.size(); i++) {
		if (r_scene.root_nodes[i] == in_node) {
			r_scene.root_nodes.remove_at(i);
			return true;
		}
		if (remove_below(*r_scene.root_nodes[i], in_node)) {
			return true;
		}
	}
	return false;
}

NodeSkeleton *find_skeleton_above(Node *in_node) {
	for (Node *node = in_node; node; node = node->parent) {
		if (node->type == Node::TYPE_SKELETON) {
			return static_cast<NodeSkeleton *>(node);
		}
	}
	return nullptr;
}

// A mesh or skin that uses bones of several skeletons makes them one.
struct ColladaSkeletonMerger final {
	ColladaSkeletonMerger(Collada::State &in_state, Collada::VisualScene &in_scene) :
			state(in_state), scene(in_scene) {}

	Collada::State &state;
	Collada::VisualScene &scene;
	// Freed at the end, because a walk may still stand on a merged skeleton.
	Vector<Node *> absorbed;

	void absorb(NodeSkeleton *in_base, NodeSkeleton *in_merged) {
		// A skeleton that holds the base cannot move into it without a loop.
		if (is_above(in_merged, in_base)) {
			return;
		}
		const bool removed = remove_from_scene(scene, in_merged);
		if (!removed) {
			PRINT_ERROR("Not found node to remove?");
		}
		for (Node *child : in_merged->children) {
			set_joint_owner(child, in_base);
			in_base->children.push_back(child);
			child->parent = in_base;
		}
		in_merged->children.clear();
		// One from another scene is still held there, so it must live on.
		if (removed) {
			absorbed.push_back(in_merged);
		}
	}

	void merge_used_by(const NodeGeometry &in_geometry) {
		HashSet<NodeSkeleton *> skeletons;
		for (const String &nodeid : in_geometry.skeletons) {
			CONTINUE_IF(!state.scene_map.has(nodeid));
			NodeJoint *nj = dynamic_cast<NodeJoint *>(state.scene_map[nodeid]);
			CONTINUE_IF(!nj);
			CONTINUE_IF(!nj->owner);
			skeletons.insert(nj->owner);
		}
		if (skeletons.size() < 2) {
			return;
		}
		HashSet<NodeSkeleton *>::Iterator E = skeletons.begin();
		NodeSkeleton *base = *E;
		for (++E; E; ++E) {
			absorb(base, *E);
		}
	}

	// Walks by index, because a merge changes child lists on the way.
	void merge_for_meshes(Node *in_node) {
		if (in_node->type == Node::TYPE_GEOMETRY && static_cast<NodeGeometry *>(in_node)->controller) {
			merge_used_by(*static_cast<NodeGeometry *>(in_node));
		}
		for (int i = 0; i < in_node->children.size(); i++) {
			merge_for_meshes(in_node->children[i]);
		}
	}

	void merge_for_skins() {
		for (const KeyValue<String, Collada::SkinControllerData> &E : state.skin_controller_data_map) {
			NodeSkeleton *skeleton = nullptr;
			for (const KeyValue<String, Transform3D> &F : E.value.bone_rest_map) {
				if (!state.sid_to_node_map.has(F.key)) {
					continue;
				}
				const String name = state.sid_to_node_map[F.key];
				CONTINUE_IF(!state.scene_map.has(name));
				Node *node = state.scene_map[name];
				CONTINUE_IF(node->type != Node::TYPE_JOINT);
				NodeSkeleton *sk = find_skeleton_above(node);
				CONTINUE_IF(!sk);
				if (!skeleton) {
					skeleton = sk;
				} else if (skeleton != sk) {
					absorb(skeleton, sk);
				}
			}
		}
	}

	void run() {
		for (int i = 0; i < scene.root_nodes.size(); i++) {
			merge_for_meshes(scene.root_nodes[i]);
		}
		merge_for_skins();
		for (Node *node : absorbed) {
			heap_delete(node);
		}
	}
};

// The skeleton stands in for a plain node that holds nothing else. It takes
// over that node's identity, so tracks aimed at the node move the skeleton.
void replace_parent(Collada::State &state, Collada::VisualScene &r_scene, Node *in_skeleton) {
	Node *parent = in_skeleton->parent;
	in_skeleton->id = parent->id;
	in_skeleton->name = parent->name;
	in_skeleton->xform_list = parent->xform_list;
	in_skeleton->default_transform = parent->default_transform;
	state.scene_map[in_skeleton->id] = in_skeleton;
	in_skeleton->parent = parent->parent;

	Vector<Node *> &siblings = parent->parent ? parent->parent->children : r_scene.root_nodes;
	const int at = static_cast<int>(siblings.find(parent));
	if (at < 0) {
		PRINT_ERROR("BUG");
	} else {
		siblings.write[at] = in_skeleton;
	}
	parent->children.clear();
	heap_delete(parent);
}

// Answers true when the node replaced its parent, which ends the parent's walk.
bool optimize_skeletons(Collada::State &state, Collada::VisualScene &r_scene, Node *in_node) {
	const Node *parent = in_node->parent;
	if (in_node->type == Node::TYPE_SKELETON && parent && parent->type == Node::TYPE_NODE && parent->children.size() == 1) {
		replace_parent(state, r_scene, in_node);
		return true;
	}
	for (int i = 0; i < in_node->children.size(); i++) {
		if (optimize_skeletons(state, r_scene, in_node->children[i])) {
			break;
		}
	}
	return false;
}

// The bind shape places the mesh relative to the skeleton. The bone rests come
// in world space and are made local to it too.
void bind_to_skeleton(Collada::State &state, NodeGeometry &r_geometry, NodeSkeleton *in_skeleton) {
	Collada::SkinControllerData &skin = state.skin_controller_data_map[r_geometry.source];
	const Transform3D to_local = in_skeleton->get_global_transform().affine_inverse();
	r_geometry.default_transform = to_local * skin.bind_shape;
	for (KeyValue<String, Transform3D> &E : skin.bone_rest_map) {
		E.value = to_local * E.value;
		state.bone_rest_map[E.key] = E.value;
	}
	// Animating the mesh node itself is not supported once it is bound.
	r_geometry.ignore_anim = true;
	r_geometry.parent = in_skeleton;
}

bool attach_to_skeleton(Collada::State &state, NodeGeometry *ng) {
	const String nodeid = ng->skeletons[0];

	RETURN_VALUE_IF(!state.scene_map.has(nodeid), false);
	NodeJoint *nj = dynamic_cast<NodeJoint *>(state.scene_map[nodeid]);
	RETURN_VALUE_IF_NULL(nj, false);
	RETURN_VALUE_IF_NULL(nj->owner, false);

	NodeSkeleton *sk = nj->owner;
	const bool node_is_parent_of_skeleton = is_above(ng, sk);
	RETURN_VALUE_IF(node_is_parent_of_skeleton, false);
	RETURN_VALUE_IF(!state.skin_controller_data_map.has(ng->source), false);

	bind_to_skeleton(state, *ng, sk);
	return true;
}

// Takes skinned meshes out of the tree into r_moved. Answers whether in_node
// itself has to come out.
bool take_skinned_meshes(Collada::State &state, Node *in_node, Vector<Node *> &r_moved) {
	if (in_node->type == Node::TYPE_GEOMETRY) {
		NodeGeometry *geometry = static_cast<NodeGeometry *>(in_node);
		if (geometry->ignore_anim) {
			return false;
		}
		if (geometry->controller && geometry->skeletons.size()) {
			const bool attached = attach_to_skeleton(state, geometry);
			if (attached) {
				r_moved.push_back(geometry);
			}
			return attached;
		}
	}
	for (int i = 0; i < in_node->children.size(); i++) {
		if (take_skinned_meshes(state, in_node->children[i], r_moved)) {
			in_node->children.remove_at(i);
			i--;
		}
	}
	return false;
}

void move_skinned_meshes(Collada::State &state, Collada::VisualScene &r_scene) {
	for (int i = 0; i < r_scene.root_nodes.size(); i++) {
		Vector<Node *> moved;
		if (take_skinned_meshes(state, r_scene.root_nodes[i], moved)) {
			r_scene.root_nodes.remove_at(i);
			i--;
		}
		// Added after the walk, so that it never meets a mesh it already moved.
		for (Node *node : moved) {
			node->parent->children.push_back(node);
		}
	}
}

// Reports a mesh instance whose chain of controllers never reaches a mesh.
void check_controller_chains(Collada::State &state, const Node *in_node) {
	if (in_node->type == Node::TYPE_GEOMETRY) {
		const NodeGeometry *geometry = static_cast<const NodeGeometry *>(in_node);
		String base = geometry->controller ? geometry->source : String();
		// More steps than there are skins means the skins point round in a circle.
		int steps_left = state.skin_controller_data_map.size();
		while (!base.is_empty() && !state.mesh_data_map.has(base)) {
			if (state.skin_controller_data_map.has(base) && steps_left-- > 0) {
				base = state.skin_controller_data_map[base].base;
			} else if (state.morph_controller_data_map.has(base)) {
				break;
			} else {
				RETURN_AFTER_ERROR_MSG("Invalid scene.");
			}
		}
	}
	for (const Node *child : in_node->children) {
		check_controller_chains(state, child);
	}
}

// Each step relies on the one before it.
void arrange_scene(Collada::State &state, Collada::VisualScene &r_scene) {
	for (int i = 0; i < r_scene.root_nodes.size(); i++) {
		create_skeletons(&r_scene.root_nodes.write[i]);
	}
	ColladaSkeletonMerger{ state, r_scene }.run();
	for (int i = 0; i < r_scene.root_nodes.size(); i++) {
		optimize_skeletons(state, r_scene, r_scene.root_nodes[i]);
	}
	move_skinned_meshes(state, r_scene);
	for (const Node *root : r_scene.root_nodes) {
		check_controller_chains(state, root);
	}
}

} // namespace

void arrange_skeletons(Collada::State &state) {
	for (KeyValue<String, Collada::VisualScene> &E : state.visual_scene_map) {
		arrange_scene(state, E.value);
	}
}

} // namespace ColladaParse
