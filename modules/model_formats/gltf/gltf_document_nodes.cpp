/**************************************************************************/
/*  gltf_document_nodes.cpp                                               */
/**************************************************************************/

// The "nodes" and "scenes" arrays of GLTFDocument.

#include "gltf_document.h"
#include "gltf_extras.h"

static Array _gltf_array_from_vector3(const Vector3 &in_vec3) {
	return Array{ in_vec3.x, in_vec3.y, in_vec3.z };
}

static Vector3 _gltf_vector3_from_array(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 3, Vector3());
	return Vector3(in_array[0], in_array[1], in_array[2]);
}

static Array _gltf_array_from_quaternion(const Quaternion &in_quaternion) {
	return Array{ in_quaternion.x, in_quaternion.y, in_quaternion.z, in_quaternion.w };
}

static Quaternion _gltf_quaternion_from_array(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 4, Quaternion());
	return Quaternion(in_array[0], in_array[1], in_array[2], in_array[3]);
}

// glTF matrices are 4x4 and stored by column. The fourth column is the origin.
static Transform3D _gltf_transform_from_matrix(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 16, Transform3D());
	Transform3D transform;
	for (int column = 0; column < 4; column++) {
		const Vector3 axis(in_array[column * 4], in_array[column * 4 + 1], in_array[column * 4 + 2]);
		if (column < 3) {
			transform.basis.set_column(column, axis);
		} else {
			transform.origin = axis;
		}
	}
	return transform;
}

static Vector<real_t> _gltf_matrix_from_transform(const Transform3D &in_transform) {
	Vector<real_t> matrix;
	matrix.resize(16);
	for (int column = 0; column < 4; column++) {
		const Vector3 axis = column < 3 ? in_transform.basis.get_column(column) : in_transform.origin;
		for (int row = 0; row < 3; row++) {
			matrix.write[column * 4 + row] = axis[row];
		}
		matrix.write[column * 4 + 3] = column == 3 ? 1.0f : 0.0f;
	}
	return matrix;
}

// Translation, rotation and scale read better and animate. Shear only fits a matrix.
static void _write_gltf_node_transform(const Ref<GLTFNode> &in_node, Dictionary &io_node) {
	const Transform3D transform = in_node->get_xform();
	if (!transform.basis.is_orthogonal()) {
		io_node["matrix"] = _gltf_matrix_from_transform(transform);
		return;
	}
	// Parts left at their defaults stay out of the file.
	const Vector3 position = in_node->get_position();
	if (!position.is_zero_approx()) {
		io_node["translation"] = _gltf_array_from_vector3(position);
	}
	const Quaternion rotation = in_node->get_rotation();
	if (!rotation.is_equal_approx(Quaternion())) {
		io_node["rotation"] = _gltf_array_from_quaternion(rotation);
	}
	const Vector3 scale = in_node->get_scale();
	if (!scale.is_equal_approx(Vector3(1.0f, 1.0f, 1.0f))) {
		io_node["scale"] = _gltf_array_from_vector3(scale);
	}
}

// A matrix wins over separate translation, rotation and scale.
static void _read_gltf_node_transform(const Dictionary &in_entry, const Ref<GLTFNode> &out_node) {
	if (in_entry.has("matrix")) {
		out_node->set_xform(_gltf_transform_from_matrix(in_entry["matrix"]));
		return;
	}
	if (in_entry.has("translation")) {
		out_node->set_position(_gltf_vector3_from_array(in_entry["translation"]));
	}
	if (in_entry.has("rotation")) {
		out_node->set_rotation(_gltf_quaternion_from_array(in_entry["rotation"]));
	}
	if (in_entry.has("scale")) {
		out_node->set_scale(_gltf_vector3_from_array(in_entry["scale"]));
	}
}

// An index of -1 means the node has none, and the file leaves the key out.
static void _write_gltf_index(Dictionary &io_node, const char *in_key, int in_index) {
	if (in_index != -1) {
		io_node[in_key] = in_index;
	}
}

void GLTFDocument::_serialize_node_extensions(Ref<GLTFState> in_state_arg, const Ref<GLTFNode> &in_node, Dictionary &io_extensions) {
	if (in_node->light != -1) {
		io_extensions["KHR_lights_punctual"] = Dictionary{ { "light", in_node->light } };
	}
	if (in_node->visible) {
		return;
	}
	io_extensions["KHR_node_visibility"] = Dictionary{ { "visible", false } };
	if (in_state_arg->extensions_used.has("KHR_node_visibility")) {
		return;
	}
	in_state_arg->extensions_used.push_back("KHR_node_visibility");
	if (_visibility_mode == VISIBILITY_MODE_INCLUDE_REQUIRED) {
		in_state_arg->extensions_required.push_back("KHR_node_visibility");
	}
}

Dictionary GLTFDocument::_serialize_node(Ref<GLTFState> in_state_arg, int in_index) {
	const Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_index];
	Dictionary node;
	// Added first to keep its place in the file, and dropped again if nothing fills it.
	Dictionary extensions;
	node["extensions"] = extensions;
	if (!gltf_node->get_name().is_empty()) {
		node["name"] = gltf_node->get_name();
	}
	_write_gltf_index(node, "camera", gltf_node->camera);
	_serialize_node_extensions(in_state_arg, gltf_node, extensions);
	_write_gltf_index(node, "mesh", gltf_node->mesh);
	_write_gltf_index(node, "skin", gltf_node->skin);
	_write_gltf_node_transform(gltf_node, node);
	if (!gltf_node->children.is_empty()) {
		Array children;
		for (const int child : gltf_node->children) {
			children.push_back(child);
		}
		node["children"] = children;
	}

	Entity *scene_node = nullptr;
	if (in_index < (int)in_state_arg->scene_nodes.size()) {
		scene_node = in_state_arg->scene_nodes[in_index];
	}
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		// A failing extension is reported and the others still run.
		const Error err = ext->export_node(in_state_arg, gltf_node, node, scene_node);
		CONTINUE_IF(err != OK);
	}
	if (extensions.is_empty()) {
		node.erase("extensions");
	}
	gltf_meta_to_extras(gltf_node, node);
	return node;
}

Error GLTFDocument::_serialize_nodes(Ref<GLTFState> in_state_arg) {
	Array nodes;
	for (int i = 0; i < in_state_arg->nodes.size(); i++) {
		nodes.push_back(_serialize_node(in_state_arg, i));
	}
	if (!nodes.is_empty()) {
		in_state_arg->json["nodes"] = nodes;
	}
	return OK;
}

Error GLTFDocument::_serialize_scenes(Ref<GLTFState> in_state_arg) {
	// Orblit only supports one scene per glTF file.
	Array scenes;
	Dictionary scene_dict;
	scenes.append(scene_dict);
	in_state_arg->json["scenes"] = scenes;
	in_state_arg->json["scene"] = 0;
	// Add nodes to the scene dict.
	if (!in_state_arg->root_nodes.is_empty()) {
		scene_dict["nodes"] = in_state_arg->root_nodes;
	}
	if (!in_state_arg->scene_name.is_empty()) {
		scene_dict["name"] = in_state_arg->scene_name;
	}
	return OK;
}

Error GLTFDocument::_parse_scenes(Ref<GLTFState> in_state_arg) {
	in_state_arg->unique_names.insert("Skeleton3D"); // Reserve skeleton name.
	if (!in_state_arg->json.has("scenes")) {
		return OK;
	}
	const Array &scenes = in_state_arg->json["scenes"];
	if (!in_state_arg->json.has("scene")) {
		PRINT_WARNING("The load-time scene is not defined in the glTF2 file. Picking the first scene.");
	}
	const int loaded_scene = in_state_arg->json.get("scene", 0);
	if (scenes.is_empty()) {
		return OK;
	}
	RETURN_VALUE_IF(loaded_scene >= scenes.size(), ERR_FILE_CORRUPT);
	const Dictionary &scene_dict = scenes[loaded_scene];
	if (scene_dict.has("nodes")) {
		const Array &roots = scene_dict["nodes"];
		for (const Variant &root : roots) {
			in_state_arg->root_nodes.push_back(root);
		}
	}
	// Exporters call an unnamed scene "Scene", so the file name says more.
	const String scene_name = scene_dict.get("name", String());
	if (!scene_name.is_empty() && !scene_name.begins_with("Scene")) {
		in_state_arg->scene_name = scene_name;
	} else if (in_state_arg->scene_name.is_empty()) {
		in_state_arg->scene_name = in_state_arg->filename;
	}
	if (_naming_version == 0) {
		in_state_arg->scene_name = _gen_unique_name(in_state_arg, in_state_arg->scene_name);
	}
	return OK;
}

void GLTFDocument::_parse_node_extensions(Ref<GLTFState> in_state_arg, Ref<GLTFNode> out_node, Dictionary in_extensions) {
	const Dictionary punctual = in_extensions.get("KHR_lights_punctual", Dictionary());
	out_node->light = punctual.get("light", out_node->light);
	const Dictionary visibility = in_extensions.get("KHR_node_visibility", Dictionary());
	out_node->visible = visibility.get("visible", out_node->visible);
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->parse_node_extensions(in_state_arg, out_node, in_extensions);
		CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing node extensions for node " + out_node->get_name() + " in file " + in_state_arg->filename + ". Continuing.");
	}
}

Ref<GLTFNode> GLTFDocument::_parse_node(Ref<GLTFState> in_state_arg, const Dictionary &in_entry) {
	Ref<GLTFNode> node;
	node.instantiate();
	if (in_entry.has("name")) {
		node->set_original_name(in_entry["name"]);
		node->set_name(in_entry["name"]);
	}
	node->camera = in_entry.get("camera", node->camera);
	node->mesh = in_entry.get("mesh", node->mesh);
	node->skin = in_entry.get("skin", node->skin);
	_read_gltf_node_transform(in_entry, node);
	node->set_additional_data("ORBLIT_rest_transform", node->transform);
	if (in_entry.has("extensions")) {
		_parse_node_extensions(in_state_arg, node, in_entry["extensions"]);
	}
	if (in_entry.has("extras")) {
		gltf_extras_to_meta(in_entry["extras"], node);
	}
	if (in_entry.has("children")) {
		const Array &children = in_entry["children"];
		for (const Variant &child : children) {
			node->children.push_back(child);
		}
	}
	return node;
}

// Peels off the nodes no other node still points at. Whatever is left sits on a loop.
// The child indices must be in range.
static bool _gltf_children_form_a_loop(const Vector<Ref<GLTFNode>> &in_nodes) {
	LocalVector<int> incoming;
	incoming.resize_initialized(in_nodes.size());
	for (const Ref<GLTFNode> &node : in_nodes) {
		for (const int child : node->get_children()) {
			incoming[child]++;
		}
	}
	LocalVector<int> peeled;
	for (int i = 0; i < in_nodes.size(); i++) {
		if (incoming[i] == 0) {
			peeled.push_back(i);
		}
	}
	for (uint32_t i = 0; i < peeled.size(); i++) {
		for (const int child : in_nodes[peeled[i]]->get_children()) {
			if (--incoming[child] == 0) {
				peeled.push_back(child);
			}
		}
	}
	return (int)peeled.size() != in_nodes.size();
}

Error GLTFDocument::_link_node_parents(Ref<GLTFState> in_state_arg) {
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); node_i++) {
		for (const int child_i : in_state_arg->nodes[node_i]->get_children()) {
			RETURN_VALUE_IF_BAD_INDEX(child_i, in_state_arg->nodes.size(), ERR_FILE_CORRUPT);
			// The first parent to claim a child keeps it.
			CONTINUE_IF(in_state_arg->nodes[child_i]->parent != -1);
			in_state_arg->nodes.write[child_i]->parent = node_i;
		}
	}
	// Every walk up or down the hierarchy would go round a loop forever.
	RETURN_VALUE_IF_MSG(_gltf_children_form_a_loop(in_state_arg->nodes), ERR_FILE_CORRUPT, "glTF: The node hierarchy contains a loop.");
	return OK;
}

Error GLTFDocument::_parse_nodes(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("nodes")) {
		return OK;
	}
	const Array &entries = in_state_arg->json["nodes"];
	for (const Variant &entry : entries) {
		in_state_arg->nodes.push_back(_parse_node(in_state_arg, entry));
	}
	const Error err = _link_node_parents(in_state_arg);
	if (err != OK) {
		return err;
	}
	_compute_node_heights(in_state_arg);
	return OK;
}

void GLTFDocument::_compute_node_heights(Ref<GLTFState> in_state_arg) {
	// Older naming versions take every node without a parent as a root. That is wrong,
	// and scenes imported that way depend on it.
	const bool roots_are_orphans = _naming_version < 2;
	if (roots_are_orphans) {
		in_state_arg->root_nodes.clear();
	}
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); ++node_i) {
		Ref<GLTFNode> node = in_state_arg->nodes[node_i];
		node->height = 0;
		for (GLTFNodeIndex above = node->parent; above >= 0; above = in_state_arg->nodes[above]->parent) {
			++node->height;
		}
		if (roots_are_orphans && node->height == 0) {
			in_state_arg->root_nodes.push_back(node_i);
		}
	}
}
