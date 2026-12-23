/**************************************************************************/
/*  gltf_document.cpp                                                     */

#include "gltf_document.h"

#include "extensions/gltf_document_extension_convert_importer_mesh.h"
#include "extensions/gltf_spec_gloss.h"
#include "gltf_animation_export.h"
#include "gltf_animation_import.h"
#include "gltf_extras.h"
#include "gltf_object_model.h"
#include "gltf_state.h"
#include "gltf_template_convert.h"
#include "skin_tool.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/stream_peer.h"
#include "core/object/class_registry.h"
#include "core/object/object_id.h"
#include "core/version.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/portable_compressed_texture.h"
#include "scene/resources/spatial/skin.h"
#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"

#ifdef TOOLS_ENABLED
#include "editor/file_system/editor_file_system.h"
#endif

#include "modules/modules_enabled.gen.h" // For csg, gridmap.

#ifdef MODULE_CSG_ENABLED
#include "modules/world/csg/csg_shape.h"
#endif
#ifdef MODULE_GRIDMAP_ENABLED
#include "modules/world/gridmap/grid_map.h"
#endif

#include <cstdio>
#include <cstdlib>

Error GLTFDocument::_serialize(Ref<GLTFState> in_state_arg) {
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		Error err = ext->export_preserialize(in_state_arg);
		CONTINUE_IF(err != OK);
	}

	/* STEP CONVERT MESH INSTANCES */
	_convert_mesh_instances(in_state_arg);

	/* STEP SERIALIZE CAMERAS */
	Error err = _serialize_cameras(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP 3 CREATE SKINS */
	err = _serialize_skins(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE MESHES (we have enough info now) */
	err = _serialize_meshes(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE TEXTURES */
	err = _serialize_materials(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE TEXTURE SAMPLERS */
	err = _serialize_texture_samplers(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE ANIMATIONS */
	err = GLTFAnimationExport::serialize(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE IMAGES */
	err = _serialize_images(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE TEXTURES */
	err = _serialize_textures(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE NODES */
	err = _serialize_nodes(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE SCENE */
	err = _serialize_scenes(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE LIGHTS */
	err = _serialize_lights(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE EXTENSIONS */
	err = _serialize_gltf_extensions(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE VERSION */
	err = _serialize_asset_header(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE ACCESSORS */
	err = _encode_accessors(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	/* STEP SERIALIZE BUFFER VIEWS */
	err = _encode_buffer_views(in_state_arg);
	if (err != OK) {
		return Error::FAILED;
	}

	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		err = ext->export_post(in_state_arg);
		RETURN_VALUE_IF(err != OK, err);
	}

	return OK;
}

Error GLTFDocument::_serialize_gltf_extensions(Ref<GLTFState> in_state_arg) const {
	Vector<String> extensions_used = in_state_arg->extensions_used;
	Vector<String> extensions_required = in_state_arg->extensions_required;
	if (!in_state_arg->lights.is_empty()) {
		extensions_used.push_back("KHR_lights_punctual");
	}
	if (in_state_arg->use_khr_texture_transform) {
		extensions_used.push_back("KHR_texture_transform");
		extensions_required.push_back("KHR_texture_transform");
	}
	if (!extensions_used.is_empty()) {
		extensions_used.sort();
		in_state_arg->json["extensionsUsed"] = extensions_used;
	}
	if (!extensions_required.is_empty()) {
		extensions_required.sort();
		in_state_arg->json["extensionsRequired"] = extensions_required;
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

Error GLTFDocument::_parse_json(const String &in_path, Ref<GLTFState> in_state_arg) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	if (file.is_null()) {
		return err;
	}

	Vector<uint8_t> array;
	array.resize(file->get_length());
	file->get_buffer(array.ptrw(), array.size());
	String text = String::utf8((const char *)array.ptr(), array.size());

	JSON json;
	err = json.parse(text);
	if (err != OK) {
		_err_print_error("", in_path.utf8().get_data(), json.get_error_line(), json.get_error_message().utf8().get_data(), false, ERR_HANDLER_SCRIPT);
		return err;
	}
	in_state_arg->json = json.get_data();

	return OK;
}

Error GLTFDocument::_parse_glb(Ref<FileAccess> in_file, Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_file.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_file->get_position() != 0, ERR_FILE_CANT_READ);
	uint32_t magic = in_file->get_32();
	RETURN_VALUE_IF(magic != 0x46546C67, ERR_FILE_UNRECOGNIZED); //glTF
	in_file->get_32(); // version
	in_file->get_32(); // length
	uint32_t chunk_length = in_file->get_32();
	uint32_t chunk_type = in_file->get_32();

	RETURN_VALUE_IF(chunk_type != 0x4E4F534A, ERR_PARSE_ERROR); //JSON
	Vector<uint8_t> json_data;
	json_data.resize(chunk_length);
	uint32_t len = in_file->get_buffer(json_data.ptrw(), chunk_length);
	RETURN_VALUE_IF(len != chunk_length, ERR_FILE_CORRUPT);

	String text = String::utf8((const char *)json_data.ptr(), json_data.size());

	JSON json;
	Error err = json.parse(text);
	RETURN_VALUE_IF_MSG(err != OK, err, "glTF Binary: Error parsing .glb file's JSON data: " + json.get_error_message() + " at line: " + itos(json.get_error_line()));

	in_state_arg->json = json.get_data();

	//data?

	chunk_length = in_file->get_32();
	chunk_type = in_file->get_32();

	if (in_file->eof_reached()) {
		return OK; //all good
	}

	RETURN_VALUE_IF(chunk_type != 0x004E4942, ERR_PARSE_ERROR); //BIN

	in_state_arg->glb_data.resize(chunk_length);
	len = in_file->get_buffer(in_state_arg->glb_data.ptrw(), chunk_length);
	RETURN_VALUE_IF(len != chunk_length, ERR_FILE_CORRUPT);

	return OK;
}

static Array _vec3_to_arr(const Vector3 &in_vec3) {
	Array array;
	array.resize(3);
	array[0] = in_vec3.x;
	array[1] = in_vec3.y;
	array[2] = in_vec3.z;
	return array;
}

static Vector3 _arr_to_vec3(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 3, Vector3());
	return Vector3(in_array[0], in_array[1], in_array[2]);
}

static Array _quaternion_to_array(const Quaternion &in_quaternion) {
	Array array;
	array.resize(4);
	array[0] = in_quaternion.x;
	array[1] = in_quaternion.y;
	array[2] = in_quaternion.z;
	array[3] = in_quaternion.w;
	return array;
}

static Quaternion _arr_to_quaternion(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 4, Quaternion());
	return Quaternion(in_array[0], in_array[1], in_array[2], in_array[3]);
}

static Transform3D _arr_to_xform(const Array &in_array) {
	RETURN_VALUE_IF(in_array.size() != 16, Transform3D());

	Transform3D xform;
	xform.basis.set_column(Vector3::AXIS_X, Vector3(in_array[0], in_array[1], in_array[2]));
	xform.basis.set_column(Vector3::AXIS_Y, Vector3(in_array[4], in_array[5], in_array[6]));
	xform.basis.set_column(Vector3::AXIS_Z, Vector3(in_array[8], in_array[9], in_array[10]));
	xform.set_origin(Vector3(in_array[12], in_array[13], in_array[14]));

	return xform;
}

static Vector<real_t> _xform_to_array(const Transform3D in_transform) {
	Vector<real_t> array;
	array.resize(16);
	Vector3 axis_x = in_transform.get_basis().get_column(Vector3::AXIS_X);
	array.write[0] = axis_x.x;
	array.write[1] = axis_x.y;
	array.write[2] = axis_x.z;
	array.write[3] = 0.0f;
	Vector3 axis_y = in_transform.get_basis().get_column(Vector3::AXIS_Y);
	array.write[4] = axis_y.x;
	array.write[5] = axis_y.y;
	array.write[6] = axis_y.z;
	array.write[7] = 0.0f;
	Vector3 axis_z = in_transform.get_basis().get_column(Vector3::AXIS_Z);
	array.write[8] = axis_z.x;
	array.write[9] = axis_z.y;
	array.write[10] = axis_z.z;
	array.write[11] = 0.0f;
	Vector3 origin = in_transform.get_origin();
	array.write[12] = origin.x;
	array.write[13] = origin.y;
	array.write[14] = origin.z;
	array.write[15] = 1.0f;
	return array;
}

Error GLTFDocument::_serialize_nodes(Ref<GLTFState> in_state_arg) {
	Array nodes;
	for (int i = 0; i < in_state_arg->nodes.size(); i++) {
		Dictionary node;
		Ref<GLTFNode> gltf_node = in_state_arg->nodes[i];
		Dictionary extensions;
		node["extensions"] = extensions;
		if (!gltf_node->get_name().is_empty()) {
			node["name"] = gltf_node->get_name();
		}
		if (gltf_node->camera != -1) {
			node["camera"] = gltf_node->camera;
		}
		if (gltf_node->light != -1) {
			Dictionary lights_punctual;
			extensions["KHR_lights_punctual"] = lights_punctual;
			lights_punctual["light"] = gltf_node->light;
		}
		if (!gltf_node->visible) {
			Dictionary khr_node_visibility;
			extensions["KHR_node_visibility"] = khr_node_visibility;
			khr_node_visibility["visible"] = gltf_node->visible;
			if (!in_state_arg->extensions_used.has("KHR_node_visibility")) {
				in_state_arg->extensions_used.push_back("KHR_node_visibility");
				if (_visibility_mode == VISIBILITY_MODE_INCLUDE_REQUIRED) {
					in_state_arg->extensions_required.push_back("KHR_node_visibility");
				}
			}
		}
		if (gltf_node->mesh != -1) {
			node["mesh"] = gltf_node->mesh;
		}
		if (gltf_node->skin != -1) {
			node["skin"] = gltf_node->skin;
		}
		if (gltf_node->skeleton != -1 && gltf_node->skin < 0) {
		}
		if (gltf_node->transform.basis.is_orthogonal()) {
			// An orthogonal transform is decomposable into TRS, so prefer that.
			const Vector3 position = gltf_node->get_position();
			if (!position.is_zero_approx()) {
				node["translation"] = _vec3_to_arr(position);
			}
			const Quaternion rotation = gltf_node->get_rotation();
			if (!rotation.is_equal_approx(Quaternion())) {
				node["rotation"] = _quaternion_to_array(rotation);
			}
			const Vector3 scale = gltf_node->get_scale();
			if (!scale.is_equal_approx(Vector3(1.0f, 1.0f, 1.0f))) {
				node["scale"] = _vec3_to_arr(scale);
			}
		} else {
			node["matrix"] = _xform_to_array(gltf_node->transform);
		}
		if (gltf_node->children.size()) {
			Array children;
			for (int j = 0; j < gltf_node->children.size(); j++) {
				children.push_back(gltf_node->children[j]);
			}
			node["children"] = children;
		}

		Entity *scene_node = nullptr;
		if (i < (int)in_state_arg->scene_nodes.size()) {
			scene_node = in_state_arg->scene_nodes[i];
		}
		for (Ref<GLTFDocumentExtension> ext : document_extensions) {
			CONTINUE_IF(ext.is_null());
			Error err = ext->export_node(in_state_arg, gltf_node, node, scene_node);
			CONTINUE_IF(err != OK);
		}

		if (extensions.is_empty()) {
			node.erase("extensions");
		}
		gltf_meta_to_extras(gltf_node, node);
		nodes.push_back(node);
	}
	if (!nodes.is_empty()) {
		in_state_arg->json["nodes"] = nodes;
	}
	return OK;
}

String GLTFDocument::_gen_unique_name(Ref<GLTFState> in_state_arg, const String &in_name_arg) {
	return _gen_unique_name_static(in_state_arg->unique_names, in_name_arg);
}

String GLTFDocument::_sanitize_bone_name(const String &in_name_arg) {
	String bone_name = in_name_arg;
	bone_name = bone_name.replace_chars(":/", '_');
	return bone_name;
}

String GLTFDocument::_gen_unique_bone_name(Ref<GLTFState> in_state_arg, const GLTFSkeletonIndex in_skel_i, const String &in_name_arg) {
	String s_name = _sanitize_bone_name(in_name_arg);
	if (s_name.is_empty()) {
		s_name = "bone";
	}
	String u_name;
	int index = 1;
	while (true) {
		u_name = s_name;

		if (index > 1) {
			u_name += "_" + itos(index);
		}
		if (!in_state_arg->skeletons[in_skel_i]->unique_names.has(u_name)) {
			break;
		}
		index++;
	}

	in_state_arg->skeletons.write[in_skel_i]->unique_names.insert(u_name);

	return u_name;
}

Error GLTFDocument::_parse_scenes(Ref<GLTFState> in_state_arg) {
	in_state_arg->unique_names.insert("Skeleton3D"); // Reserve skeleton name.
	if (!in_state_arg->json.has("scenes")) {
		return OK; // No scenes.
	}
	const Array &scenes = in_state_arg->json["scenes"];
	int loaded_scene = 0;
	if (in_state_arg->json.has("scene")) {
		loaded_scene = in_state_arg->json["scene"];
	} else {
		PRINT_WARNING("The load-time scene is not defined in the glTF2 file. Picking the first scene.");
	}

	if (scenes.size()) {
		RETURN_VALUE_IF(loaded_scene >= scenes.size(), ERR_FILE_CORRUPT);
		const Dictionary &scene_dict = scenes[loaded_scene];
		if (scene_dict.has("nodes")) {
			const Array &nodes = scene_dict["nodes"];
			for (const Variant &node : nodes) {
				in_state_arg->root_nodes.push_back(node);
			}
		}
		// Determine what to use for the scene name.
		if (scene_dict.has("name") && !String(scene_dict["name"]).is_empty() && !((String)scene_dict["name"]).begins_with("Scene")) {
			in_state_arg->scene_name = scene_dict["name"];
		} else if (in_state_arg->scene_name.is_empty()) {
			in_state_arg->scene_name = in_state_arg->filename;
		}
		if (_naming_version == 0) {
			in_state_arg->scene_name = _gen_unique_name(in_state_arg, in_state_arg->scene_name);
		}
	}

	return OK;
}

Error GLTFDocument::_parse_nodes(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("nodes")) {
		return OK; // No nodes to parse.
	}
	const Array &nodes = in_state_arg->json["nodes"];
	for (int i = 0; i < nodes.size(); i++) {
		Ref<GLTFNode> node;
		node.instantiate();
		const Dictionary &n = nodes[i];

		if (n.has("name")) {
			node->set_original_name(n["name"]);
			node->set_name(n["name"]);
		}
		if (n.has("camera")) {
			node->camera = n["camera"];
		}
		if (n.has("mesh")) {
			node->mesh = n["mesh"];
		}
		if (n.has("skin")) {
			node->skin = n["skin"];
		}
		if (n.has("matrix")) {
			node->transform = _arr_to_xform(n["matrix"]);
		} else {
			if (n.has("translation")) {
				node->set_position(_arr_to_vec3(n["translation"]));
			}
			if (n.has("rotation")) {
				node->set_rotation(_arr_to_quaternion(n["rotation"]));
			}
			if (n.has("scale")) {
				node->set_scale(_arr_to_vec3(n["scale"]));
			}
		}
		node->set_additional_data("ORBLIT_rest_transform", node->transform);

		if (n.has("extensions")) {
			Dictionary extensions = n["extensions"];
			if (extensions.has("KHR_lights_punctual")) {
				Dictionary lights_punctual = extensions["KHR_lights_punctual"];
				if (lights_punctual.has("light")) {
					GLTFLightIndex light = lights_punctual["light"];
					node->light = light;
				}
			}
			if (extensions.has("KHR_node_visibility")) {
				Dictionary khr_node_visibility = extensions["KHR_node_visibility"];
				if (khr_node_visibility.has("visible")) {
					node->visible = khr_node_visibility["visible"];
				}
			}
			for (Ref<GLTFDocumentExtension> ext : document_extensions) {
				CONTINUE_IF(ext.is_null());
				Error err = ext->parse_node_extensions(in_state_arg, node, extensions);
				CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing node extensions for node " + node->get_name() + " in file " + in_state_arg->filename + ". Continuing.");
			}
		}

		if (n.has("extras")) {
			gltf_extras_to_meta(n["extras"], node);
		}

		if (n.has("children")) {
			const Array &children = n["children"];
			for (int j = 0; j < children.size(); j++) {
				node->children.push_back(children[j]);
			}
		}

		in_state_arg->nodes.push_back(node);
	}

	// build the hierarchy
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); node_i++) {
		for (int j = 0; j < in_state_arg->nodes[node_i]->children.size(); j++) {
			GLTFNodeIndex child_i = in_state_arg->nodes[node_i]->children[j];

			RETURN_VALUE_IF_BAD_INDEX(child_i, in_state_arg->nodes.size(), ERR_FILE_CORRUPT);
			CONTINUE_IF(in_state_arg->nodes[child_i]->parent != -1); //node already has a parent, wtf.

			in_state_arg->nodes.write[child_i]->parent = node_i;
		}
	}

	_compute_node_heights(in_state_arg);

	return OK;
}

void GLTFDocument::_compute_node_heights(Ref<GLTFState> in_state_arg) {
	if (_naming_version < 2) {
		in_state_arg->root_nodes.clear();
	}
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); ++node_i) {
		Ref<GLTFNode> node = in_state_arg->nodes[node_i];
		node->height = 0;

		GLTFNodeIndex current_i = node_i;
		while (current_i >= 0) {
			const GLTFNodeIndex parent_i = in_state_arg->nodes[current_i]->parent;
			if (parent_i >= 0) {
				++node->height;
			}
			current_i = parent_i;
		}

		if (_naming_version < 2) {
			// This is incorrect, but required for compatibility with previous Orblit versions.
			if (node->height == 0) {
				in_state_arg->root_nodes.push_back(node_i);
			}
		}
	}
}

static Vector<uint8_t> _parse_base64_uri(const String &in_uri) {
	int start = in_uri.find_char(',');
	RETURN_VALUE_IF(start == -1, Vector<uint8_t>());

	CharString substr = in_uri.substr(start + 1).ascii();

	int strlen = substr.length();

	Vector<uint8_t> buf;
	buf.resize(strlen / 4 * 3 + 1 + 1);

	size_t len = 0;
	RETURN_VALUE_IF(CryptoCore::b64_decode(buf.ptrw(), buf.size(), &len, (unsigned char *)substr.get_data(), strlen) != OK, Vector<uint8_t>());

	buf.resize(len);

	return buf;
}

static inline bool _all_buffers_empty(const Vector<Vector<uint8_t>> &in_buffers, int start_idx = 0) {
	for (int i = start_idx; i < in_buffers.size(); i++) {
		if (!in_buffers[i].is_empty()) {
			return false;
		}
	}
	return true;
}

Error GLTFDocument::_encode_buffer_glb(Ref<GLTFState> in_state_arg, const String &in_path) {
	print_verbose("glTF: Total buffers: " + itos(in_state_arg->buffers.size()));

	if (in_state_arg->buffers.is_empty() || _all_buffers_empty(in_state_arg->buffers)) {
		RETURN_VALUE_IF_MSG(!in_state_arg->buffer_views.is_empty(), ERR_INVALID_DATA, "glTF: Buffer views are present, but buffers are empty.");
		return OK;
	}
	Array buffers;
	Dictionary first_buffer;

	first_buffer["byteLength"] = in_state_arg->buffers[0].size();
	buffers.push_back(first_buffer);

	for (GLTFBufferIndex i = 1; i < in_state_arg->buffers.size(); i++) {
		const Vector<uint8_t> &buffer_data = in_state_arg->buffers[i];
		Dictionary gltf_buffer;
		if (buffer_data.is_empty()) {
			if (i < in_state_arg->buffers.size() - 1 && !_all_buffers_empty(in_state_arg->buffers, i + 1)) {
				// Have to push back an empty buffer to avoid changing the buffer index, even though this is against spec.
				PRINT_WARNING("glTF: Buffer " + itos(i) + " is empty, but there are non-empty subsequent buffers.");
				gltf_buffer["byteLength"] = 0;
				buffers.push_back(gltf_buffer);
			}
			continue;
		}
		String filename = in_path.get_basename().get_file() + itos(i) + ".bin";
		String path = in_path.get_base_dir() + "/" + filename;
		Error err;
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE, &err);
		if (file.is_null()) {
			return err;
		}
		file->create(FileAccess::ACCESS_RESOURCES);
		file->store_buffer(buffer_data.ptr(), buffer_data.size());
		gltf_buffer["uri"] = filename;
		gltf_buffer["byteLength"] = buffer_data.size();
		buffers.push_back(gltf_buffer);
	}
	in_state_arg->json["buffers"] = buffers;

	return OK;
}

Error GLTFDocument::_encode_buffer_bins(Ref<GLTFState> in_state_arg, const String &in_path) {
	print_verbose("glTF: Total buffers: " + itos(in_state_arg->buffers.size()));

	if (in_state_arg->buffers.is_empty() || _all_buffers_empty(in_state_arg->buffers)) {
		RETURN_VALUE_IF_MSG(!in_state_arg->buffer_views.is_empty(), ERR_INVALID_DATA, "glTF: Buffer views are present, but buffers are empty.");
		return OK;
	}
	Array buffers;

	for (GLTFBufferIndex i = 0; i < in_state_arg->buffers.size(); i++) {
		const Vector<uint8_t> &buffer_data = in_state_arg->buffers[i];
		Dictionary gltf_buffer;
		if (buffer_data.is_empty()) {
			if (i < in_state_arg->buffers.size() - 1 && !_all_buffers_empty(in_state_arg->buffers, i + 1)) {
				// Have to push back an empty buffer to avoid changing the buffer index, even though this is against spec.
				PRINT_WARNING("glTF: Buffer " + itos(i) + " is empty, but there are non-empty subsequent buffers.");
				gltf_buffer["byteLength"] = 0;
				buffers.push_back(gltf_buffer);
			}
			continue;
		}
		String filename = in_path.get_basename().get_file() + itos(i) + ".bin";
		String path = in_path.get_base_dir() + "/" + filename;
		Error err;
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE, &err);
		if (file.is_null()) {
			return err;
		}
		file->store_buffer(buffer_data.ptr(), buffer_data.size());
		gltf_buffer["uri"] = filename;
		gltf_buffer["byteLength"] = buffer_data.size();
		buffers.push_back(gltf_buffer);
	}
	if (!buffers.is_empty()) {
		in_state_arg->json["buffers"] = buffers;
	}

	return OK;
}

Error GLTFDocument::_parse_buffers(Ref<GLTFState> in_state_arg, const String &in_base_path) {
	if (!in_state_arg->json.has("buffers")) {
		return OK;
	}

	const Array &buffers = in_state_arg->json["buffers"];
	for (GLTFBufferIndex i = 0; i < buffers.size(); i++) {
		const Dictionary &buffer = buffers[i];
		Vector<uint8_t> buffer_data;
		if (buffer.has("uri")) {
			String uri = buffer["uri"];

			if (uri.begins_with("data:")) { // Embedded data using base64.
				// Validate data MIME types and throw an error if it's one we don't know/support.
				if (!uri.begins_with("data:application/octet-stream;base64") &&
						!uri.begins_with("data:application/gltf-buffer;base64")) {
					PRINT_ERROR("glTF: Got buffer with an unknown URI data type: " + uri);
				}
				buffer_data = _parse_base64_uri(uri);
			} else { // Relative path to an external image file.
				RETURN_VALUE_IF(in_base_path.is_empty(), ERR_INVALID_PARAMETER);
				uri = uri.uri_file_decode();
				uri = in_base_path.path_join(uri).replace_char('\\', '/'); // Fix for Windows.
				RETURN_VALUE_IF_MSG(!FileAccess::exists(uri), ERR_FILE_NOT_FOUND, "glTF: Binary file not found: " + uri);
				buffer_data = FileAccess::get_file_as_bytes(uri);
				RETURN_VALUE_IF_MSG(buffer_data.is_empty(), ERR_PARSE_ERROR, "glTF: Couldn't load binary file as an array: " + uri);
			}

			RETURN_VALUE_IF(!buffer.has("byteLength"), ERR_PARSE_ERROR);
			int64_t byteLength = buffer["byteLength"];
			RETURN_VALUE_IF(byteLength < buffer_data.size(), ERR_PARSE_ERROR);
		} else if (i == 0 && in_state_arg->glb_data.size()) {
			buffer_data = in_state_arg->glb_data;
		} else {
			PRINT_ERROR("glTF: Buffer " + itos(i) + " has no data and cannot be loaded.");
		}
		in_state_arg->buffers.push_back(buffer_data);
	}

	print_verbose("glTF: Total buffers: " + itos(in_state_arg->buffers.size()));

	return OK;
}

Error GLTFDocument::_encode_buffer_views(Ref<GLTFState> in_state_arg) {
	Array buffers;
	for (GLTFBufferViewIndex i = 0; i < in_state_arg->buffer_views.size(); i++) {
		const Ref<GLTFBufferView> buffer_view = in_state_arg->buffer_views[i];
		buffers.push_back(buffer_view->to_dictionary());
	}
	print_verbose("glTF: Total buffer views: " + itos(in_state_arg->buffer_views.size()));
	if (!buffers.size()) {
		return OK;
	}
	in_state_arg->json["bufferViews"] = buffers;
	return OK;
}

Error GLTFDocument::_parse_buffer_views(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("bufferViews")) {
		return OK;
	}
	const Array &buffers = in_state_arg->json["bufferViews"];
	for (GLTFBufferViewIndex i = 0; i < buffers.size(); i++) {
		const Dictionary &dict = buffers[i];
		// Both "buffer" and "byteLength" are required by the spec.
		RETURN_VALUE_IF(!dict.has("buffer"), ERR_PARSE_ERROR);
		RETURN_VALUE_IF(!dict.has("byteLength"), ERR_PARSE_ERROR);
		Ref<GLTFBufferView> buffer_view = GLTFBufferView::from_dictionary(dict);
		in_state_arg->buffer_views.push_back(buffer_view);
	}

	print_verbose("glTF: Total buffer views: " + itos(in_state_arg->buffer_views.size()));

	return OK;
}

Error GLTFDocument::_encode_accessors(Ref<GLTFState> in_state_arg) {
	Array accessors;
	for (GLTFAccessorIndex i = 0; i < in_state_arg->accessors.size(); i++) {
		const Ref<GLTFAccessor> accessor = in_state_arg->accessors[i];
		accessors.push_back(accessor->to_dictionary());
	}

	if (!accessors.size()) {
		return OK;
	}
	in_state_arg->json["accessors"] = accessors;
	RETURN_VALUE_IF(!in_state_arg->json.has("accessors"), ERR_FILE_CORRUPT);
	print_verbose("glTF: Total accessors: " + itos(in_state_arg->accessors.size()));

	return OK;
}

Error GLTFDocument::_parse_accessors(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("accessors")) {
		return OK;
	}
	const Array &accessors = in_state_arg->json["accessors"];
	for (GLTFAccessorIndex i = 0; i < accessors.size(); i++) {
		const Dictionary &dict = accessors[i];
		// All of these fields are required by the spec.
		RETURN_VALUE_IF(!dict.has("componentType"), ERR_PARSE_ERROR);
		RETURN_VALUE_IF(!dict.has("count"), ERR_PARSE_ERROR);
		RETURN_VALUE_IF(!dict.has("type"), ERR_PARSE_ERROR);
		Ref<GLTFAccessor> accessor = GLTFAccessor::from_dictionary(dict);
		in_state_arg->accessors.push_back(accessor);
	}

	print_verbose("glTF: Total accessors: " + itos(in_state_arg->accessors.size()));

	return OK;
}

template <typename T>
T GLTFDocument::_decode_unpack_indexed_data(const T &in_source, const PackedInt32Array &in_indices_arg) {
	// Handle unpacking indexed data as if it was a regular array.
	// This isn't a feature of accessors, rather a feature of places using accessors like
	// indexed meshes, but GLTFDocument needs it in several places when reading accessors.
	T ret;
	const int64_t last_index = in_indices_arg[in_indices_arg.size() - 1];
	RETURN_VALUE_IF(last_index >= in_source.size(), ret);
	ret.resize(in_indices_arg.size());
	for (int64_t i = 0; i < in_indices_arg.size(); i++) {
		const int64_t source_index = in_indices_arg[i];
		ret.set(i, in_source[source_index]);
	}
	return ret;
}

Array GLTFDocument::_decode_accessor_as_variants(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, Variant::Type in_variant_type) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	Array variants = accessor->decode_as_variants(in_gltf_state, in_variant_type);
	return variants;
}

PackedFloat32Array GLTFDocument::_decode_accessor_as_float32s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedFloat32Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedFloat32Array numbers = accessor->decode_as_float32s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return numbers;
	}
	return _decode_unpack_indexed_data<PackedFloat32Array>(numbers, in_packed_vertex_ids);
}

PackedFloat64Array GLTFDocument::_decode_accessor_as_float64s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedFloat64Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedFloat64Array numbers = accessor->decode_as_float64s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return numbers;
	}
	return _decode_unpack_indexed_data<PackedFloat64Array>(numbers, in_packed_vertex_ids);
}

PackedInt32Array GLTFDocument::_decode_accessor_as_int32s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedInt32Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedInt32Array numbers = accessor->decode_as_int32s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return numbers;
	}
	return _decode_unpack_indexed_data<PackedInt32Array>(numbers, in_packed_vertex_ids);
}

PackedVector2Array GLTFDocument::_decode_accessor_as_vec2(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedVector2Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedVector2Array vectors = accessor->decode_as_vector2s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return vectors;
	}
	return _decode_unpack_indexed_data<PackedVector2Array>(vectors, in_packed_vertex_ids);
}

PackedVector3Array GLTFDocument::_decode_accessor_as_vec3(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedVector3Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedVector3Array vectors = accessor->decode_as_vector3s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return vectors;
	}
	return _decode_unpack_indexed_data<PackedVector3Array>(vectors, in_packed_vertex_ids);
}

PackedVector4Array GLTFDocument::_decode_accessor_as_vec4(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedVector4Array());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedVector4Array vectors = accessor->decode_as_vector4s(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return vectors;
	}
	return _decode_unpack_indexed_data<PackedVector4Array>(vectors, in_packed_vertex_ids);
}

PackedColorArray GLTFDocument::_decode_accessor_as_color(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), PackedColorArray());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	PackedColorArray colors = accessor->decode_as_colors(in_gltf_state);
	if (in_packed_vertex_ids.is_empty()) {
		return colors;
	}
	return _decode_unpack_indexed_data<PackedColorArray>(colors, in_packed_vertex_ids);
}

Vector<Quaternion> GLTFDocument::_decode_accessor_as_quaternion(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_accessor_index, in_gltf_state->accessors.size(), Vector<Quaternion>());
	Ref<GLTFAccessor> accessor = in_gltf_state->accessors[in_accessor_index];
	Vector<Quaternion> quaternions = accessor->decode_as_quaternions(in_gltf_state);
	return quaternions;
}

void GLTFDocument::set_naming_version(int in_version_arg) {
	_naming_version = in_version_arg;
}

int GLTFDocument::get_naming_version() const {
	return _naming_version;
}

void GLTFDocument::set_image_format(const String &in_image_format) {
	_image_format = in_image_format;
}

String GLTFDocument::get_image_format() const {
	return _image_format;
}

void GLTFDocument::set_lossy_quality(float in_lossy_quality) {
	_lossy_quality = in_lossy_quality;
}

float GLTFDocument::get_lossy_quality() const {
	return _lossy_quality;
}

void GLTFDocument::set_fallback_image_format(const String &in_fallback_image_format) {
	_fallback_image_format = in_fallback_image_format;
}

String GLTFDocument::get_fallback_image_format() const {
	return _fallback_image_format;
}

void GLTFDocument::set_fallback_image_quality(float in_fallback_image_quality) {
	_fallback_image_quality = in_fallback_image_quality;
}

float GLTFDocument::get_fallback_image_quality() const {
	return _fallback_image_quality;
}

Error GLTFDocument::_serialize_images(Ref<GLTFState> in_state_arg) {
	Array images;
	// Check if any extension wants to be the image saver.
	_image_save_extension = Ref<GLTFDocumentExtension>();
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		Vector<String> image_formats = ext->get_saveable_image_formats();
		if (image_formats.has(_image_format)) {
			_image_save_extension = ext;
			break;
		}
	}
	// Serialize every image in the state's images array.
	for (int i = 0; i < in_state_arg->images.size(); i++) {
		Dictionary image_dict;
		if (in_state_arg->images[i].is_null()) {
			PRINT_ERROR("glTF export: Image Texture2D is null.");
		} else {
			Ref<Image> image = in_state_arg->images[i]->get_image();
			if (image.is_null()) {
				PRINT_ERROR("glTF export: Image's image is null.");
			} else {
				String image_name = in_state_arg->images[i]->get_name();
				if (image_name.is_empty()) {
					image_name = itos(i).pad_zeros(3);
				}
				image_name = _gen_unique_name(in_state_arg, image_name);
				image->set_name(image_name);
				image_dict = _serialize_image(in_state_arg, image, _image_format, _lossy_quality, _image_save_extension);
			}
		}
		images.push_back(image_dict);
	}

	print_verbose("Total images: " + itos(in_state_arg->images.size()));

	if (!images.size()) {
		return OK;
	}
	in_state_arg->json["images"] = images;

	return OK;
}

static inline Ref<Image> _duplicate_and_decompress_image(const Ref<Image> &in_image_arg) {
	Ref<Image> img = in_image_arg->duplicate();
	if (img->is_compressed()) {
		img->decompress();
	}
	return img;
}

Dictionary GLTFDocument::_serialize_image(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const String &in_image_format, float in_lossy_quality, Ref<GLTFDocumentExtension> in_image_save_extension) {
	Dictionary image_dict;
	// The name is guaranteed to be set to a non-empty value by all callers of this internal function.
	const String image_name = in_image_arg->get_name();
	RETURN_VALUE_IF_MSG(image_name.is_empty(), image_dict, "glTF: Image name is empty.");
	image_dict["name"] = image_name;
	// We can only export uncompressed images, so if the image is compressed, we need to decompress it first.
	if (in_image_arg->is_compressed()) {
		in_image_arg = _duplicate_and_decompress_image(in_image_arg);
		RETURN_VALUE_IF_MSG(in_image_arg->is_compressed(), image_dict, "glTF: Image was compressed, but could not be decompressed.");
	}

	if (in_state_arg->filename.to_lower().ends_with("gltf")) {
		String relative_texture_dir = "textures";
		String full_texture_dir = in_state_arg->base_path.path_join(relative_texture_dir);
		Ref<DirAccess> da = DirAccess::open(in_state_arg->base_path);
		RETURN_VALUE_IF(da.is_null(), image_dict);

		if (!da->dir_exists(full_texture_dir)) {
			da->make_dir(full_texture_dir);
		}
		String image_file_name = image_name;
		if (in_image_save_extension.is_valid()) {
			image_file_name = image_file_name + in_image_save_extension->get_image_file_extension();
			Error err = in_image_save_extension->save_image_at_path(in_state_arg, in_image_arg, full_texture_dir.path_join(image_file_name), in_image_format, in_lossy_quality);
			RETURN_VALUE_IF_MSG(err != OK, image_dict, "glTF: Failed to save image in '" + in_image_format + "' format as a separate file, error " + itos(err) + ".");
		} else if (in_image_format == "PNG") {
			image_file_name = image_file_name + ".png";
			in_image_arg->save_png(full_texture_dir.path_join(image_file_name));
		} else if (in_image_format == "JPEG") {
			image_file_name = image_file_name + ".jpg";
			in_image_arg->save_jpg(full_texture_dir.path_join(image_file_name), in_lossy_quality);
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(image_dict, "glTF: Unknown image format '" + in_image_format + "'.");
		}
		image_dict["uri"] = relative_texture_dir.path_join(image_file_name).uri_encode();
	} else {
		GLTFBufferViewIndex bvi;

		Ref<GLTFBufferView> bv;
		bv.instantiate();

		const GLTFBufferIndex bi = 0;
		bv->buffer = bi;
		RETURN_VALUE_IF_BAD_INDEX(bi, in_state_arg->buffers.size(), image_dict);
		bv->byte_offset = in_state_arg->buffers[bi].size();

		Vector<uint8_t> buffer;
		// Save in various image formats. Note that if the format is "None",
		// the state's images will be empty, so this code will not be reached.
		if (_image_save_extension.is_valid()) {
			buffer = _image_save_extension->serialize_image_to_bytes(in_state_arg, in_image_arg, image_dict, in_image_format, in_lossy_quality);
		} else if (in_image_format == "PNG") {
			buffer = in_image_arg->save_png_to_buffer();
			image_dict["mimeType"] = "image/png";
		} else if (in_image_format == "JPEG") {
			buffer = in_image_arg->save_jpg_to_buffer(in_lossy_quality);
			image_dict["mimeType"] = "image/jpeg";
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(image_dict, "glTF: Unknown image format '" + in_image_format + "'.");
		}
		RETURN_VALUE_IF_MSG(buffer.is_empty(), image_dict, "glTF: Failed to save image in '" + in_image_format + "' format.");

		bv->byte_length = buffer.size();
		in_state_arg->buffers.write[bi].resize(in_state_arg->buffers[bi].size() + bv->byte_length);
		memcpy(&in_state_arg->buffers.write[bi].write[bv->byte_offset], buffer.ptr(), buffer.size());
		RETURN_VALUE_IF(bv->byte_offset + bv->byte_length > in_state_arg->buffers[bi].size(), image_dict);

		in_state_arg->buffer_views.push_back(bv);
		bvi = in_state_arg->buffer_views.size() - 1;
		image_dict["bufferView"] = bvi;
	}
	return image_dict;
}

Ref<Image> GLTFDocument::_parse_image_bytes_into_image(Ref<GLTFState> in_state_arg, const Vector<uint8_t> &in_bytes_arg, const String &in_mime_type, int in_index, String &out_file_extension) {
	Ref<Image> out_image_arg;
	out_image_arg.instantiate();
	// Check if any GLTFDocumentExtensions want to import this data as an image.
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		Error err = ext->parse_image_data(in_state_arg, in_bytes_arg, in_mime_type, out_image_arg);
		CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing image " + itos(in_index) + " in file " + in_state_arg->filename + ". Continuing.");
		if (!out_image_arg->is_empty()) {
			out_file_extension = ext->get_image_file_extension();
			return out_image_arg;
		}
	}
	// If no extension wanted to import this data as an image, try to load a PNG or JPEG.
	// First we honor the mime types if they were defined.
	if (in_mime_type == "image/png") { // Load buffer as PNG.
		out_image_arg->load_png_from_buffer(in_bytes_arg);
		out_file_extension = ".png";
	} else if (in_mime_type == "image/jpeg") { // Loader buffer as JPEG.
		out_image_arg->load_jpg_from_buffer(in_bytes_arg);
		out_file_extension = ".jpg";
	}
	// If we didn't pass the above tests, we attempt loading as PNG and then JPEG directly.
	// This covers URIs with base64-encoded data with application/* type but
	// no optional mimeType property, or bufferViews with a bogus mimeType
	// (e.g. `image/jpeg` but the data is actually PNG).
	// That's not *exactly* what the spec mandates but this lets us be
	// lenient with bogus glb files which do exist in production.
	if (out_image_arg->is_empty()) { // Try PNG first.
		out_image_arg->load_png_from_buffer(in_bytes_arg);
	}
	if (out_image_arg->is_empty()) { // And then JPEG.
		out_image_arg->load_jpg_from_buffer(in_bytes_arg);
	}
	// If it still can't be loaded, give up and insert an empty image as placeholder.
	if (out_image_arg->is_empty()) {
		PRINT_ERROR(vformat("glTF: Couldn't load image index '%d' with its given mimetype: %s.", in_index, in_mime_type));
	}
	return out_image_arg;
}

void GLTFDocument::_parse_image_save_image(Ref<GLTFState> in_state_arg, const Vector<uint8_t> &in_bytes_arg, const String &in_resource_uri, const String &in_file_extension, int in_index, Ref<Image> in_image_arg) {
	GLTFState::HandleBinaryImageMode handling = GLTFState::HandleBinaryImageMode(in_state_arg->handle_binary_image_mode);
	if (in_image_arg->is_empty() || handling == GLTFState::HandleBinaryImageMode::HANDLE_BINARY_IMAGE_MODE_DISCARD_TEXTURES) {
		in_state_arg->images.push_back(Ref<Texture2D>());
		in_state_arg->source_images.push_back(Ref<Image>());
		return;
	}
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && handling == GLTFState::HandleBinaryImageMode::HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES) {
		if (in_state_arg->extract_path.is_empty()) {
			PRINT_WARNING("glTF: Couldn't extract image because the base and extract paths are empty. It will be loaded directly instead, uncompressed.");
		} else if (in_state_arg->extract_path.begins_with("res://.orblit/imported")) {
			PRINT_WARNING(vformat("glTF: Extract path is in the imported directory. Image index '%d' will be loaded directly, uncompressed.", in_index));
		} else {
			if (in_image_arg->get_name().is_empty()) {
				PRINT_WARNING(vformat("glTF: Image index '%d' did not have a name. It will be automatically given a name based on its index.", in_index));
				in_image_arg->set_name(itos(in_index));
			}
			bool must_write = true; // If the resource does not exist on the disk within res:// directory write it.
			bool must_import = true; // Trigger import.
			Vector<uint8_t> img_data = in_image_arg->get_data();
			Dictionary generator_parameters;
			String file_path;
			// If resource_uri is within res:// folder but outside of .orblit/imported folder, use it.
			if (!in_resource_uri.is_empty() && !in_resource_uri.begins_with("res://.orblit/imported") && !in_resource_uri.begins_with("res://..")) {
				file_path = in_resource_uri;
				must_import = true;
				must_write = !FileAccess::exists(file_path);
			} else {
				// Texture data has to be written to the res:// folder and imported.
				file_path = in_state_arg->get_extract_path().path_join(in_state_arg->get_extract_prefix() + "_" + in_image_arg->get_name());
				file_path += in_file_extension.is_empty() ? ".png" : in_file_extension;
				if (FileAccess::exists(file_path + ".import")) {
					Ref<ConfigFile> config;
					config.instantiate();
					config->load(file_path + ".import");
					if (config->has_section_key("remap", "generator_parameters")) {
						generator_parameters = (Dictionary)config->get_value("remap", "generator_parameters");
					}
					if (!generator_parameters.has("md5")) {
						must_write = false; // Didn't come from a gltf document; don't overwrite.
						must_import = false; // And don't import.
					}
				}
			}

			if (must_write) {
				String existing_md5 = generator_parameters["md5"];
				unsigned char md5_hash[16];
				CryptoCore::md5(img_data.ptr(), img_data.size(), md5_hash);
				String new_md5 = String::hex_encode_buffer(md5_hash, 16);
				generator_parameters["md5"] = new_md5;
				if (new_md5 == existing_md5) {
					must_write = false;
					must_import = false;
				}
			}
			if (must_write) {
				Error err = OK;
				if (in_file_extension.is_empty()) {
					// If a file extension was not specified, save the image data to a PNG file.
					err = in_image_arg->save_png(file_path);
					RETURN_IF(err != OK);
				} else {
					// If a file extension was specified, save the original bytes to a file with that extension.
					Ref<FileAccess> file = FileAccess::open(file_path, FileAccess::WRITE, &err);
					RETURN_IF(err != OK);
					file->store_buffer(in_bytes_arg);
					file->close();
				}
			}
			if (must_import) {
				// ResourceLoader::import will crash if not is_editor_hint(), so this case is protected above and will fall through to uncompressed.
				HashMap<StringName, Variant> custom_options;
				custom_options[CACHED_NAME("mipmaps/generate")] = true;
				// Will only use project settings defaults if custom_importer is empty.

				EditorFileSystem::get_singleton()->update_file(file_path);
				EditorFileSystem::get_singleton()->reimport_append(file_path, custom_options, String(), generator_parameters);
			}
			Ref<Texture2D> saved_image = ResourceLoader::load(file_path, "Texture2D");
			if (saved_image.is_valid()) {
				in_state_arg->images.push_back(saved_image);
				in_state_arg->source_images.push_back(saved_image->get_image());
				return;
			} else {
				PRINT_WARNING(vformat("glTF: Image index '%d' with the name '%s' resolved to %s couldn't be imported. It will be loaded directly instead, uncompressed.", in_index, in_image_arg->get_name(), file_path));
			}
		}
	}
#endif // TOOLS_ENABLED
	if (handling == GLTFState::HandleBinaryImageMode::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU) {
		Ref<PortableCompressedTexture2D> tex;
		tex.instantiate();
		tex->set_name(in_image_arg->get_name());
		tex->set_keep_compressed_buffer(true);
		tex->create_from_image(in_image_arg, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL);
		in_state_arg->images.push_back(tex);
		in_state_arg->source_images.push_back(in_image_arg);
		return;
	}
	// This handles the case of HANDLE_BINARY_IMAGE_MODE_EMBED_AS_UNCOMPRESSED, and it also serves
	// as a fallback for HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES when this is not the editor.
	Ref<ImageTexture> tex;
	tex.instantiate();
	tex->set_name(in_image_arg->get_name());
	tex->set_image(in_image_arg);
	in_state_arg->images.push_back(tex);
	in_state_arg->source_images.push_back(in_image_arg);
}

Error GLTFDocument::_parse_images(Ref<GLTFState> in_state_arg, const String &in_base_path) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	if (!in_state_arg->json.has("images")) {
		return OK;
	}

	// Ref: https://github.com/KhronosGroup/glTF/blob/master/specification/2.0/README.md#images

	const Array &images = in_state_arg->json["images"];
	HashSet<String> used_names;
	for (int i = 0; i < images.size(); i++) {
		const Dictionary &dict = images[i];

		// glTF 2.0 supports PNG and JPEG types, which can be specified as (from spec):
		// "- a URI to an external file in one of the supported images formats, or
		//  - a URI with embedded base64-encoded data, or
		//  - a reference to a bufferView; in that case mimeType must be defined."
		// Since mimeType is optional for external files and base64 data, we'll have to
		// fall back on letting Orblit parse the data to figure out if it's PNG or JPEG.

		// We'll assume that we use either URI or bufferView, so let's warn the user
		// if their image somehow uses both. And fail if it has neither.
		CONTINUE_IF_MSG(!dict.has("uri") && !dict.has("bufferView"), "Invalid image definition in glTF file, it should specify an 'uri' or 'bufferView'.");
		if (dict.has("uri") && dict.has("bufferView")) {
			PRINT_WARNING("Invalid image definition in glTF file using both 'uri' and 'bufferView'. 'uri' will take precedence.");
		}

		String mime_type;
		if (dict.has("mimeType")) { // Should be "image/png", "image/jpeg", or something handled by an extension.
			mime_type = dict["mimeType"];
		}

		String image_name;
		if (dict.has("name")) {
			image_name = dict["name"];
			image_name = image_name.get_file().get_basename().validate_filename();
		}
		if (image_name.is_empty()) {
			image_name = itos(i);
		}
		while (used_names.has(image_name)) {
			image_name += "_" + itos(i);
		}

		String resource_uri;

		used_names.insert(image_name);
		// Load the image data. If we get a byte array, store here for later.
		Vector<uint8_t> data;
		if (dict.has("uri")) {
			// Handles the first two bullet points from the spec (embedded data, or external file).
			String uri = dict["uri"];
			if (uri.begins_with("data:")) { // Embedded data using base64.
				data = _parse_base64_uri(uri);
				// mimeType is optional, but if we have it defined in the URI, let's use it.
				if (mime_type.is_empty() && uri.contains_char(';')) {
					// Trim "data:" prefix which is 5 characters long, and end at ";base64".
					mime_type = uri.substr(5, uri.find(";base64") - 5);
				}
			} else { // Relative path to an external image file.
				RETURN_VALUE_IF(in_base_path.is_empty(), ERR_INVALID_PARAMETER);
				uri = uri.uri_file_decode();
				uri = in_base_path.path_join(uri).replace_char('\\', '/'); // Fix for Windows.
				resource_uri = uri.simplify_path();
				// ResourceLoader will rely on the file extension to use the relevant loader.
				// The spec says that if mimeType is defined, it should take precedence (e.g.
				// there could be a `.png` image which is actually JPEG), but there's no easy
				// API for that in Orblit, so we'd have to load as a buffer (i.e. embedded in
				// the material), so we only do that only as fallback.
				if (ResourceLoader::exists(resource_uri)) {
					Ref<Texture2D> texture = ResourceLoader::load(resource_uri, "Texture2D");
					if (texture.is_valid()) {
						in_state_arg->images.push_back(texture);
						in_state_arg->source_images.push_back(texture->get_image());
						continue;
					}
				}
				// mimeType is optional, but if we have it in the file extension, let's use it.
				// If the mimeType does not match with the file extension, either it should be
				// specified in the file, or the GLTFDocumentExtension should handle it.
				if (mime_type.is_empty()) {
					mime_type = "image/" + resource_uri.get_extension();
				}
				// Fallback to loading as byte array. This enables us to support the
				// spec's requirement that we honor mimetype regardless of file URI.
				data = FileAccess::get_file_as_bytes(resource_uri);
				if (data.is_empty()) {
					PRINT_WARNING(vformat("glTF: Image index '%d' couldn't be loaded as a buffer of MIME type '%s' from URI: %s because there was no data to load. Skipping it.", i, mime_type, resource_uri));
					in_state_arg->images.push_back(Ref<Texture2D>()); // Placeholder to keep count.
					in_state_arg->source_images.push_back(Ref<Image>());
					continue;
				}
			}
		} else if (dict.has("bufferView")) {
			// Handles the third bullet point from the spec (bufferView).
			RETURN_VALUE_IF_MSG(mime_type.is_empty(), ERR_FILE_CORRUPT, vformat("glTF: Image index '%d' specifies 'bufferView' but no 'mimeType', which is invalid.", i));
			const GLTFBufferViewIndex bvi = dict["bufferView"];
			RETURN_VALUE_IF_BAD_INDEX(bvi, in_state_arg->buffer_views.size(), ERR_PARAMETER_RANGE_ERROR);
			Ref<GLTFBufferView> bv = in_state_arg->buffer_views[bvi];
			const GLTFBufferIndex bi = bv->buffer;
			RETURN_VALUE_IF_BAD_INDEX(bi, in_state_arg->buffers.size(), ERR_PARAMETER_RANGE_ERROR);
			RETURN_VALUE_IF(bv->byte_offset + bv->byte_length > in_state_arg->buffers[bi].size(), ERR_FILE_CORRUPT);
			const PackedByteArray &buffer = in_state_arg->buffers[bi];
			data = buffer.slice(bv->byte_offset, bv->byte_offset + bv->byte_length);
		}
		// Done loading the image data bytes. Check that we actually got data to parse.
		// Note: There are paths above that return early, so this point might not be reached.
		if (data.is_empty()) {
			PRINT_WARNING(vformat("glTF: Image index '%d' couldn't be loaded, no data found. Skipping it.", i));
			in_state_arg->images.push_back(Ref<Texture2D>()); // Placeholder to keep count.
			in_state_arg->source_images.push_back(Ref<Image>());
			continue;
		}
		// Parse the image data from bytes into an Image resource and save if needed.
		String file_extension;
		Ref<Image> img = _parse_image_bytes_into_image(in_state_arg, data, mime_type, i, file_extension);
		img->set_name(image_name);
		_parse_image_save_image(in_state_arg, data, resource_uri, file_extension, i, img);
	}

	print_verbose("glTF: Total images: " + itos(in_state_arg->images.size()));

	return OK;
}

void GLTFDocument::_serialize_fallback_image(Ref<GLTFState> in_state_arg, GLTFImageIndex in_source, Dictionary &io_texture_dict) {
	// A texture whose image never loaded has nothing to fall back to.
	if (in_source < 0 || in_source >= in_state_arg->source_images.size() || in_state_arg->source_images[in_source].is_null()) {
		return;
	}
	const Ref<Image> source = in_state_arg->source_images[in_source];
	const String fallback_name = _gen_unique_name(in_state_arg, source->get_name() + "_fallback");
	Ref<Image> image = source->duplicate();
	image->set_name(fallback_name);
	if (_fallback_image_format == "PNG") {
		image->resize(image->get_width() * _fallback_image_quality, image->get_height() * _fallback_image_quality);
	}
	Array json_images = in_state_arg->json["images"];
	io_texture_dict["source"] = json_images.size();
	json_images.push_back(_serialize_image(in_state_arg, image, _fallback_image_format, _fallback_image_quality, nullptr));
}

Error GLTFDocument::_serialize_textures(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->textures.size()) {
		return OK;
	}

	Array textures;
	for (int32_t i = 0; i < in_state_arg->textures.size(); i++) {
		Dictionary texture_dict;
		Ref<GLTFTexture> gltf_texture = in_state_arg->textures[i];
		if (_image_save_extension.is_valid()) {
			Error err = _image_save_extension->serialize_texture_json(in_state_arg, texture_dict, gltf_texture, _image_format);
			RETURN_VALUE_IF(err != OK, err);
			// If a fallback image format was specified, serialize another image for it.
			// Note: This must only be done after serializing other images to keep the indices of those consistent.
			if (_fallback_image_format != "None" && in_state_arg->json.has("images")) {
				_serialize_fallback_image(in_state_arg, gltf_texture->get_src_image(), texture_dict);
			}
		} else {
			CONTINUE_IF(gltf_texture->get_src_image() == -1);
			texture_dict["source"] = gltf_texture->get_src_image();
		}
		GLTFTextureSamplerIndex sampler_index = gltf_texture->get_sampler();
		if (sampler_index != -1) {
			texture_dict["sampler"] = sampler_index;
		}
		textures.push_back(texture_dict);
	}
	in_state_arg->json["textures"] = textures;

	return OK;
}

Error GLTFDocument::_parse_textures(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("textures")) {
		return OK;
	}

	const Array &textures = in_state_arg->json["textures"];
	for (GLTFTextureIndex i = 0; i < textures.size(); i++) {
		const Dictionary &texture_dict = textures[i];
		Ref<GLTFTexture> gltf_texture;
		gltf_texture.instantiate();
		// Check if any GLTFDocumentExtensions want to handle this texture JSON.
		for (Ref<GLTFDocumentExtension> ext : document_extensions) {
			CONTINUE_IF(ext.is_null());
			Error err = ext->parse_texture_json(in_state_arg, texture_dict, gltf_texture);
			CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing texture JSON " + String(Variant(texture_dict)) + " in file " + in_state_arg->filename + ". Continuing.");
			if (gltf_texture->get_src_image() != -1) {
				break;
			}
		}
		if (gltf_texture->get_src_image() == -1) {
			// No extensions handled it, so use the base glTF source.
			// This may be the fallback, or the only option anyway.
			RETURN_VALUE_IF(!texture_dict.has("source"), ERR_PARSE_ERROR);
			gltf_texture->set_src_image(texture_dict["source"]);
		}
		if (gltf_texture->get_sampler() == -1 && texture_dict.has("sampler")) {
			gltf_texture->set_sampler(texture_dict["sampler"]);
		}
		in_state_arg->textures.push_back(gltf_texture);
	}

	return OK;
}

GLTFTextureIndex GLTFDocument::_set_texture(Ref<GLTFState> in_state_arg, Ref<Texture2D> in_texture, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats) {
	RETURN_VALUE_IF(in_texture.is_null(), -1);
	Ref<GLTFTexture> gltf_texture;
	gltf_texture.instantiate();
	RETURN_VALUE_IF(in_texture->get_image().is_null(), -1);
	GLTFImageIndex gltf_src_image_i = in_state_arg->images.find(in_texture);
	if (gltf_src_image_i == -1) {
		gltf_src_image_i = in_state_arg->images.size();
		in_state_arg->images.push_back(in_texture);
		in_state_arg->source_images.push_back(in_texture->get_image());
	}
	gltf_texture->set_src_image(gltf_src_image_i);
	gltf_texture->set_sampler(_set_sampler_for_mode(in_state_arg, in_filter_mode, in_repeats));
	GLTFTextureIndex gltf_texture_i = in_state_arg->textures.size();
	in_state_arg->textures.push_back(gltf_texture);
	return gltf_texture_i;
}

Ref<Texture2D> GLTFDocument::_get_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture, int in_texture_types) {
	RETURN_VALUE_IF_MSG(in_state_arg->textures.is_empty(), Ref<Texture2D>(), "glTF import: Tried to read texture at index " + itos(in_texture) + ", but this glTF file does not contain any textures.");
	RETURN_VALUE_IF_BAD_INDEX(in_texture, in_state_arg->textures.size(), Ref<Texture2D>());
	const GLTFImageIndex image = in_state_arg->textures[in_texture]->get_src_image();
	RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->images.size(), Ref<Texture2D>());
	if (GLTFState::HandleBinaryImageMode(in_state_arg->handle_binary_image_mode) == GLTFState::HandleBinaryImageMode::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU) {
		RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->source_images.size(), Ref<Texture2D>());
		const Ref<Image> source_image = in_state_arg->source_images[image];
		// An image that failed to load has no source. Its empty placeholder stands, as in the other modes.
		if (source_image.is_null()) {
			return in_state_arg->images[image];
		}
		Ref<PortableCompressedTexture2D> portable_texture;
		portable_texture.instantiate();
		portable_texture->set_keep_compressed_buffer(true);
		Ref<Image> new_img = source_image->duplicate();
		new_img->generate_mipmaps();
		if (in_texture_types) {
			portable_texture->create_from_image(new_img, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL, true);
		} else {
			portable_texture->create_from_image(new_img, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL, false);
		}
		in_state_arg->images.write[image] = portable_texture;
		in_state_arg->source_images.write[image] = new_img;
	}
	return in_state_arg->images[image];
}

GLTFTextureSamplerIndex GLTFDocument::_set_sampler_for_mode(Ref<GLTFState> in_state_arg, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats) {
	for (int i = 0; i < in_state_arg->texture_samplers.size(); ++i) {
		if (in_state_arg->texture_samplers[i]->get_filter_mode() == in_filter_mode) {
			return i;
		}
	}

	GLTFTextureSamplerIndex gltf_sampler_i = in_state_arg->texture_samplers.size();
	Ref<GLTFTextureSampler> gltf_sampler;
	gltf_sampler.instantiate();
	gltf_sampler->set_filter_mode(in_filter_mode);
	gltf_sampler->set_wrap_mode(in_repeats);
	in_state_arg->texture_samplers.push_back(gltf_sampler);
	return gltf_sampler_i;
}

Ref<GLTFTextureSampler> GLTFDocument::_get_sampler_for_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture) {
	RETURN_VALUE_IF_MSG(in_state_arg->textures.is_empty(), Ref<GLTFTextureSampler>(), "glTF import: Tried to read sampler for texture at index " + itos(in_texture) + ", but this glTF file does not contain any textures.");
	RETURN_VALUE_IF_BAD_INDEX(in_texture, in_state_arg->textures.size(), Ref<GLTFTextureSampler>());
	const GLTFTextureSamplerIndex sampler = in_state_arg->textures[in_texture]->get_sampler();

	if (sampler == -1) {
		return in_state_arg->default_texture_sampler;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(sampler, in_state_arg->texture_samplers.size(), Ref<GLTFTextureSampler>());

		return in_state_arg->texture_samplers[sampler];
	}
}

Error GLTFDocument::_serialize_texture_samplers(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->texture_samplers.size()) {
		return OK;
	}

	Array samplers;
	for (int32_t i = 0; i < in_state_arg->texture_samplers.size(); ++i) {
		Dictionary d;
		Ref<GLTFTextureSampler> s = in_state_arg->texture_samplers[i];
		d["magFilter"] = s->get_mag_filter();
		d["minFilter"] = s->get_min_filter();
		d["wrapS"] = s->get_wrap_s();
		d["wrapT"] = s->get_wrap_t();
		samplers.push_back(d);
	}
	in_state_arg->json["samplers"] = samplers;

	return OK;
}

Error GLTFDocument::_parse_texture_samplers(Ref<GLTFState> in_state_arg) {
	in_state_arg->default_texture_sampler.instantiate();
	in_state_arg->default_texture_sampler->set_min_filter(GLTFTextureSampler::FilterMode::LINEAR_MIPMAP_LINEAR);
	in_state_arg->default_texture_sampler->set_mag_filter(GLTFTextureSampler::FilterMode::LINEAR);
	in_state_arg->default_texture_sampler->set_wrap_s(GLTFTextureSampler::WrapMode::REPEAT);
	in_state_arg->default_texture_sampler->set_wrap_t(GLTFTextureSampler::WrapMode::REPEAT);

	if (!in_state_arg->json.has("samplers")) {
		return OK;
	}

	const Array &samplers = in_state_arg->json["samplers"];
	for (int i = 0; i < samplers.size(); ++i) {
		const Dictionary &d = samplers[i];

		Ref<GLTFTextureSampler> sampler;
		sampler.instantiate();

		if (d.has("minFilter")) {
			sampler->set_min_filter(d["minFilter"]);
		} else {
			sampler->set_min_filter(GLTFTextureSampler::FilterMode::LINEAR_MIPMAP_LINEAR);
		}
		if (d.has("magFilter")) {
			sampler->set_mag_filter(d["magFilter"]);
		} else {
			sampler->set_mag_filter(GLTFTextureSampler::FilterMode::LINEAR);
		}

		if (d.has("wrapS")) {
			sampler->set_wrap_s(d["wrapS"]);
		} else {
			sampler->set_wrap_s(GLTFTextureSampler::WrapMode::DEFAULT);
		}

		if (d.has("wrapT")) {
			sampler->set_wrap_t(d["wrapT"]);
		} else {
			sampler->set_wrap_t(GLTFTextureSampler::WrapMode::DEFAULT);
		}

		in_state_arg->texture_samplers.push_back(sampler);
	}

	return OK;
}

Error GLTFDocument::_parse_skins(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("skins")) {
		return OK;
	}

	const Array &skins = in_state_arg->json["skins"];

	// Create the base skins, and mark nodes that are joints
	for (int i = 0; i < skins.size(); i++) {
		const Dictionary &d = skins[i];

		Ref<GLTFSkin> skin;
		skin.instantiate();

		RETURN_VALUE_IF(!d.has("joints"), ERR_PARSE_ERROR);

		const Array &joints = d["joints"];

		if (d.has("inverseBindMatrices")) {
			const GLTFAccessorIndex inv_bind_accessor_index = d["inverseBindMatrices"];
			Array inv_binds_arr = _decode_accessor_as_variants(in_state_arg, inv_bind_accessor_index, Variant::TRANSFORM3D);
			RETURN_VALUE_IF(inv_binds_arr.size() != joints.size(), ERR_PARSE_ERROR);
			GLTFTemplateConvert::set_from_array(skin->inverse_binds, inv_binds_arr);
		}

		for (int j = 0; j < joints.size(); j++) {
			const GLTFNodeIndex node = joints[j];
			RETURN_VALUE_IF_BAD_INDEX(node, in_state_arg->nodes.size(), ERR_PARSE_ERROR);

			skin->joints.push_back(node);
			skin->joints_original.push_back(node);

			in_state_arg->nodes.write[node]->joint = true;
		}

		if (d.has("name") && !String(d["name"]).is_empty()) {
			skin->set_name(d["name"]);
		} else {
			skin->set_name(vformat("skin_%s", itos(i)));
		}

		if (d.has("skeleton")) {
			skin->skin_root = d["skeleton"];
		}

		in_state_arg->skins.push_back(skin);
	}

	for (GLTFSkinIndex i = 0; i < in_state_arg->skins.size(); ++i) {
		Ref<GLTFSkin> skin = in_state_arg->skins.write[i];

		// Expand the skin to capture all the extra non-joints that lie in between the actual joints,
		// and expand the hierarchy to ensure multi-rooted trees lie on the same height level
		RETURN_VALUE_IF(SkinTool::_expand_skin(in_state_arg->nodes, skin), ERR_PARSE_ERROR);
		RETURN_VALUE_IF(SkinTool::_verify_skin(in_state_arg->nodes, skin), ERR_PARSE_ERROR);
	}

	print_verbose("glTF: Total skins: " + itos(in_state_arg->skins.size()));

	return OK;
}
Error GLTFDocument::_serialize_skins(Ref<GLTFState> in_state_arg) {
	_remove_duplicate_skins(in_state_arg);
	Array json_skins;
	for (int skin_i = 0; skin_i < in_state_arg->skins.size(); skin_i++) {
		Ref<GLTFSkin> gltf_skin = in_state_arg->skins[skin_i];
		Dictionary json_skin;
		Array inv_binds_arr = GLTFTemplateConvert::to_array(gltf_skin->inverse_binds);
		json_skin["inverseBindMatrices"] = GLTFAccessor::encode_new_accessor_from_variants(in_state_arg, inv_binds_arr, Variant::TRANSFORM3D, GLTFAccessor::TYPE_MAT4, GLTFAccessor::COMPONENT_TYPE_SINGLE_FLOAT);
		json_skin["joints"] = gltf_skin->get_joints();
		json_skin["name"] = gltf_skin->get_name();
		json_skins.push_back(json_skin);
	}
	if (!in_state_arg->skins.size()) {
		return OK;
	}

	in_state_arg->json["skins"] = json_skins;
	return OK;
}

Error GLTFDocument::_create_skins(Ref<GLTFState> in_state_arg) {
	for (GLTFSkinIndex skin_i = 0; skin_i < in_state_arg->skins.size(); ++skin_i) {
		Ref<GLTFSkin> gltf_skin = in_state_arg->skins.write[skin_i];

		Ref<Skin> skin;
		skin.instantiate();

		// Some skins don't have IBM's! What absolute monsters!
		const bool has_ibms = !gltf_skin->inverse_binds.is_empty();

		for (int joint_i = 0; joint_i < gltf_skin->joints_original.size(); ++joint_i) {
			GLTFNodeIndex node = gltf_skin->joints_original[joint_i];
			String bone_name = in_state_arg->nodes[node]->get_name();

			Transform3D xform;
			if (has_ibms) {
				xform = gltf_skin->inverse_binds[joint_i];
			}

			if (in_state_arg->use_named_skin_binds) {
				skin->add_named_bind(bone_name, xform);
			} else {
				int32_t bone_i = gltf_skin->joint_i_to_bone_i[joint_i];
				skin->add_bind(bone_i, xform);
			}
		}

		gltf_skin->orblit_skin = skin;
	}

	// Purge the duplicates!
	_remove_duplicate_skins(in_state_arg);

	// Create unique names now, after removing duplicates
	for (GLTFSkinIndex skin_i = 0; skin_i < in_state_arg->skins.size(); ++skin_i) {
		Ref<Skin> skin = in_state_arg->skins.write[skin_i]->orblit_skin;
		if (skin->get_name().is_empty()) {
			// Make a unique name, no gltf node represents this skin
			skin->set_name(_gen_unique_name(in_state_arg, "Skin"));
		}
	}

	return OK;
}

bool GLTFDocument::_skins_are_same(const Ref<Skin> &in_skin_a, const Ref<Skin> &in_skin_b) {
	if (in_skin_a->get_bind_count() != in_skin_b->get_bind_count()) {
		return false;
	}

	for (int i = 0; i < in_skin_a->get_bind_count(); ++i) {
		if (in_skin_a->get_bind_bone(i) != in_skin_b->get_bind_bone(i)) {
			return false;
		}
		if (in_skin_a->get_bind_name(i) != in_skin_b->get_bind_name(i)) {
			return false;
		}

		Transform3D a_xform = in_skin_a->get_bind_pose(i);
		Transform3D b_xform = in_skin_b->get_bind_pose(i);

		if (a_xform != b_xform) {
			return false;
		}
	}

	return true;
}

void GLTFDocument::_remove_duplicate_skins(Ref<GLTFState> in_state_arg) {
	for (int i = 0; i < in_state_arg->skins.size(); ++i) {
		for (int j = i + 1; j < in_state_arg->skins.size(); ++j) {
			const Ref<Skin> skin_i = in_state_arg->skins[i]->orblit_skin;
			const Ref<Skin> skin_j = in_state_arg->skins[j]->orblit_skin;

			if (_skins_are_same(skin_i, skin_j)) {
				// replace it and delete the old
				in_state_arg->skins.write[j]->orblit_skin = skin_i;
			}
		}
	}
}

Error GLTFDocument::_serialize_lights(Ref<GLTFState> in_state_arg) {
	if (in_state_arg->lights.is_empty()) {
		return OK;
	}
	Array lights;
	for (GLTFLightIndex i = 0; i < in_state_arg->lights.size(); i++) {
		lights.push_back(in_state_arg->lights[i]->to_dictionary());
	}

	Dictionary extensions;
	if (in_state_arg->json.has("extensions")) {
		extensions = in_state_arg->json["extensions"];
	} else {
		in_state_arg->json["extensions"] = extensions;
	}
	Dictionary lights_punctual;
	extensions["KHR_lights_punctual"] = lights_punctual;
	lights_punctual["lights"] = lights;

	print_verbose("glTF: Total lights: " + itos(in_state_arg->lights.size()));

	return OK;
}

Error GLTFDocument::_serialize_cameras(Ref<GLTFState> in_state_arg) {
	Array cameras;
	cameras.resize(in_state_arg->cameras.size());
	for (GLTFCameraIndex i = 0; i < in_state_arg->cameras.size(); i++) {
		cameras[i] = in_state_arg->cameras[i]->to_dictionary();
	}

	if (!in_state_arg->cameras.size()) {
		return OK;
	}

	in_state_arg->json["cameras"] = cameras;

	print_verbose("glTF: Total cameras: " + itos(in_state_arg->cameras.size()));

	return OK;
}

Error GLTFDocument::_parse_lights(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("extensions")) {
		return OK;
	}
	Dictionary extensions = in_state_arg->json["extensions"];
	if (!extensions.has("KHR_lights_punctual")) {
		return OK;
	}
	Dictionary lights_punctual = extensions["KHR_lights_punctual"];
	if (!lights_punctual.has("lights")) {
		return OK;
	}

	const Array &lights = lights_punctual["lights"];

	for (GLTFLightIndex light_i = 0; light_i < lights.size(); light_i++) {
		Ref<GLTFLight> light = GLTFLight::from_dictionary(lights[light_i]);
		if (light.is_null()) {
			return Error::ERR_PARSE_ERROR;
		}
		in_state_arg->lights.push_back(light);
	}

	print_verbose("glTF: Total lights: " + itos(in_state_arg->lights.size()));

	return OK;
}

Error GLTFDocument::_parse_cameras(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("cameras")) {
		return OK;
	}

	const Array cameras = in_state_arg->json["cameras"];

	for (GLTFCameraIndex i = 0; i < cameras.size(); i++) {
		in_state_arg->cameras.push_back(GLTFCamera::from_dictionary(cameras[i]));
	}

	print_verbose("glTF: Total cameras: " + itos(in_state_arg->cameras.size()));

	return OK;
}

void GLTFDocument::_assign_node_names(Ref<GLTFState> in_state_arg) {
	for (int i = 0; i < in_state_arg->nodes.size(); i++) {
		Ref<GLTFNode> gltf_node = in_state_arg->nodes[i];
		// Any joints get unique names generated when the skeleton is made, unique to the skeleton
		if (gltf_node->skeleton >= 0) {
			continue;
		}
		String gltf_node_name = gltf_node->get_name();
		if (gltf_node_name.is_empty()) {
			if (_naming_version == 0) {
				if (gltf_node->mesh >= 0) {
					gltf_node_name = _gen_unique_name(in_state_arg, "Mesh");
				} else if (gltf_node->camera >= 0) {
					gltf_node_name = _gen_unique_name(in_state_arg, "Camera3D");
				} else {
					gltf_node_name = _gen_unique_name(in_state_arg, "Entity");
				}
			} else {
				if (gltf_node->mesh >= 0) {
					gltf_node_name = "Mesh";
				} else if (gltf_node->camera >= 0) {
					gltf_node_name = "Camera";
				} else {
					gltf_node_name = "Entity";
				}
			}
		}
		gltf_node->set_name(_gen_unique_name(in_state_arg, gltf_node_name));
	}
}

BoneAttachment3D *GLTFDocument::_generate_bone_attachment(Skeleton3D *in_orblit_skeleton, const Ref<GLTFNode> &in_bone_node) {
	BoneAttachment3D *bone_attachment = heap_new(BoneAttachment3D);
	print_verbose("glTF: Creating bone attachment for: " + in_bone_node->get_name());
	bone_attachment->set_name(in_bone_node->get_name());
	in_orblit_skeleton->add_child(bone_attachment, true);
	bone_attachment->set_bone_name(in_bone_node->get_name());
	return bone_attachment;
}

BoneAttachment3D *GLTFDocument::_generate_bone_attachment_compat_4pt4(Ref<GLTFState> in_state_arg, Skeleton3D *in_skeleton, const GLTFNodeIndex in_node_index, const GLTFNodeIndex in_bone_index) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];
	Ref<GLTFNode> bone_node = in_state_arg->nodes[in_bone_index];
	BoneAttachment3D *bone_attachment = heap_new(BoneAttachment3D);
	print_verbose("glTF: Creating bone attachment for: " + gltf_node->get_name());

	RETURN_VALUE_IF(!bone_node->joint, nullptr);

	bone_attachment->set_bone_name(bone_node->get_name());

	return bone_attachment;
}

GLTFMeshIndex GLTFDocument::_convert_mesh_to_gltf(Ref<GLTFState> in_state_arg, MeshInstance3D *in_mesh_instance) {
	RETURN_VALUE_IF_NULL(in_mesh_instance, -1);
	RETURN_VALUE_IF_MSG(in_mesh_instance->get_mesh().is_null(), -1, "glTF: Tried to export a MeshInstance3D node named " + in_mesh_instance->get_name() + ", but it has no mesh. This node will be exported without a mesh.");
	Ref<Mesh> mesh_resource = in_mesh_instance->get_mesh();
	RETURN_VALUE_IF_MSG(mesh_resource->get_surface_count() == 0, -1, "glTF: Tried to export a MeshInstance3D node named " + in_mesh_instance->get_name() + ", but its mesh has no surfaces. This node will be exported without a mesh.");
	TypedArray<Material> instance_materials;
	for (int32_t surface_i = 0; surface_i < mesh_resource->get_surface_count(); surface_i++) {
		Ref<Material> mat = in_mesh_instance->get_active_material(surface_i);
		instance_materials.append(mat);
	}
	Vector<float> blend_weights;
	int32_t blend_count = mesh_resource->get_blend_shape_count();
	blend_weights.resize(blend_count);
	for (int32_t blend_i = 0; blend_i < blend_count; blend_i++) {
		blend_weights.write[blend_i] = in_mesh_instance->get_blend_shape_value(blend_i);
	}

	Ref<GLTFMesh> gltf_mesh;
	gltf_mesh.instantiate();
	if (!mesh_resource->get_name().is_empty()) {
		gltf_mesh->set_original_name(mesh_resource->get_name());
		gltf_mesh->set_name(_gen_unique_name(in_state_arg, mesh_resource->get_name()));
	}
	gltf_mesh->set_instance_materials(instance_materials);
	gltf_mesh->set_mesh(ImporterMesh::from_mesh(mesh_resource));
	gltf_mesh->set_blend_weights(blend_weights);
	GLTFMeshIndex mesh_i = in_state_arg->meshes.size();
	in_state_arg->meshes.push_back(gltf_mesh);
	return mesh_i;
}

ImporterMeshInstance3D *GLTFDocument::_generate_mesh_instance(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	RETURN_VALUE_IF_BAD_INDEX(gltf_node->mesh, in_state_arg->meshes.size(), nullptr);

	ImporterMeshInstance3D *mi = heap_new(ImporterMeshInstance3D);
	print_verbose("glTF: Creating mesh for: " + gltf_node->get_name());

	in_state_arg->scene_mesh_instances.insert(in_node_index, mi);
	Ref<GLTFMesh> mesh = in_state_arg->meshes.write[gltf_node->mesh];
	if (mesh.is_null()) {
		return mi;
	}
	Ref<ImporterMesh> import_mesh = mesh->get_mesh();
	if (import_mesh.is_null()) {
		return mi;
	}
	mi->set_mesh(import_mesh);
	import_mesh->merge_meta_from(*mesh);
	return mi;
}

Light3D *GLTFDocument::_generate_light(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	RETURN_VALUE_IF_BAD_INDEX(gltf_node->light, in_state_arg->lights.size(), nullptr);

	print_verbose("glTF: Creating light for: " + gltf_node->get_name());

	Ref<GLTFLight> l = in_state_arg->lights[gltf_node->light];
	return l->to_node();
}

Camera3D *GLTFDocument::_generate_camera(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	RETURN_VALUE_IF_BAD_INDEX(gltf_node->camera, in_state_arg->cameras.size(), nullptr);

	print_verbose("glTF: Creating camera for: " + gltf_node->get_name());

	Ref<GLTFCamera> c = in_state_arg->cameras[gltf_node->camera];
	return c->to_node();
}

GLTFCameraIndex GLTFDocument::_convert_camera(Ref<GLTFState> in_state_arg, Camera3D *in_camera) {
	print_verbose("glTF: Converting camera: " + in_camera->get_name());

	Ref<GLTFCamera> c = GLTFCamera::from_node(in_camera);
	GLTFCameraIndex camera_index = in_state_arg->cameras.size();
	in_state_arg->cameras.push_back(c);
	return camera_index;
}

GLTFLightIndex GLTFDocument::_convert_light(Ref<GLTFState> in_state_arg, Light3D *in_light) {
	print_verbose("glTF: Converting light: " + in_light->get_name());

	Ref<GLTFLight> l = GLTFLight::from_node(in_light);

	GLTFLightIndex light_index = in_state_arg->lights.size();
	in_state_arg->lights.push_back(l);
	return light_index;
}

void GLTFDocument::_convert_spatial(Ref<GLTFState> in_state_arg, Entity3D *in_spatial, Ref<GLTFNode> in_node_arg) {
	in_node_arg->transform = in_spatial->get_transform();
}

Entity3D *GLTFDocument::_generate_spatial(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	Entity3D *spatial = heap_new(Entity3D);
	print_verbose("glTF: Converting spatial: " + gltf_node->get_name());

	return spatial;
}

void GLTFDocument::_convert_scene_node(Ref<GLTFState> in_state_arg, Entity *in_current, const GLTFNodeIndex in_gltf_parent, const GLTFNodeIndex in_gltf_root) {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && in_gltf_root != -1 && in_current->get_owner() == nullptr) {
		PRINT_WARNING_VERBOSE("glTF export warning: Entity '" + in_current->get_name() + "' has no owner. This is likely a temporary node generated by a @tool script. This would not be saved when saving the Orblit scene, therefore it will not be exported to glTF.");
		return;
	}
#endif // TOOLS_ENABLED
	Ref<GLTFNode> gltf_node;
	gltf_node.instantiate();

	Callable::CallError err;
	bool visible = in_current->callp(SCENE_NAME(is_visible), nullptr, 0, err);
	if (err.error == Callable::CallError::CALL_OK) {
		if (!visible && _visibility_mode == VISIBILITY_MODE_EXCLUDE) {
			return;
		}
		gltf_node->visible = visible;
	}
	gltf_node->set_original_name(in_current->get_name());
	gltf_node->set_name(_gen_unique_name(in_state_arg, in_current->get_name()));
	gltf_node->merge_meta_from(in_current);
	if (Object::cast_to<Entity3D>(in_current)) {
		Entity3D *spatial = Object::cast_to<Entity3D>(in_current);
		_convert_spatial(in_state_arg, spatial, gltf_node);
	}
	if (Object::cast_to<MeshInstance3D>(in_current)) {
		MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(in_current);
		_convert_mesh_instance_to_gltf(mi, in_state_arg, gltf_node);
	} else if (Object::cast_to<BoneAttachment3D>(in_current)) {
		BoneAttachment3D *bone = Object::cast_to<BoneAttachment3D>(in_current);
		_convert_bone_attachment_to_gltf(bone, in_state_arg, in_gltf_parent, in_gltf_root, gltf_node);
		return;
	} else if (Object::cast_to<Skeleton3D>(in_current)) {
		Skeleton3D *skel = Object::cast_to<Skeleton3D>(in_current);
		_convert_skeleton_to_gltf(skel, in_state_arg, in_gltf_parent, in_gltf_root, gltf_node);
		// We ignore the Orblit Engine node that is the skeleton.
		return;
	} else if (Object::cast_to<MultiMeshInstance3D>(in_current)) {
		MultiMeshInstance3D *multi = Object::cast_to<MultiMeshInstance3D>(in_current);
		_convert_multi_mesh_instance_to_gltf(multi, in_gltf_parent, in_gltf_root, gltf_node, in_state_arg);
#ifdef MODULE_CSG_ENABLED
	} else if (Object::cast_to<CSGShape3D>(in_current)) {
		CSGShape3D *shape = Object::cast_to<CSGShape3D>(in_current);
		if (shape->get_parent() && shape->is_root_shape()) {
			_convert_csg_shape_to_gltf(shape, in_gltf_parent, gltf_node, in_state_arg);
		}
#endif // MODULE_CSG_ENABLED
#ifdef MODULE_GRIDMAP_ENABLED
	} else if (Object::cast_to<GridMap>(in_current)) {
		GridMap *gridmap = Object::cast_to<GridMap>(in_current);
		_convert_grid_map_to_gltf(gridmap, in_gltf_parent, in_gltf_root, gltf_node, in_state_arg);
#endif // MODULE_GRIDMAP_ENABLED
	} else if (Object::cast_to<Camera3D>(in_current)) {
		Camera3D *camera = Object::cast_to<Camera3D>(in_current);
		_convert_camera_to_gltf(camera, in_state_arg, gltf_node);
	} else if (Object::cast_to<Light3D>(in_current)) {
		Light3D *light = Object::cast_to<Light3D>(in_current);
		_convert_light_to_gltf(light, in_state_arg, gltf_node);
	} else if (Object::cast_to<AnimationPlayer>(in_current)) {
		AnimationPlayer *animation_player = Object::cast_to<AnimationPlayer>(in_current);
		in_state_arg->animation_players.push_back(animation_player);
		if (animation_player->get_child_count() == 0) {
			gltf_node->set_parent(-2); // Don't export AnimationPlayer nodes as glTF nodes (unless they have children).
		}
	}
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		ext->convert_scene_node(in_state_arg, gltf_node, in_current);
	}
	GLTFNodeIndex current_node_i;
	if (gltf_node->get_parent() == -1) {
		current_node_i = in_state_arg->append_gltf_node(gltf_node, in_current, in_gltf_parent);
	} else if (gltf_node->get_parent() < -1) {
		return;
	} else {
		current_node_i = in_state_arg->nodes.size() - 1;
		while (gltf_node != in_state_arg->nodes[current_node_i]) {
			current_node_i--;
		}
	}
	const GLTFNodeIndex gltf_root = (in_gltf_root == -1) ? current_node_i : in_gltf_root;
	for (int node_i = 0; node_i < in_current->get_child_count(); node_i++) {
		_convert_scene_node(in_state_arg, in_current->get_child(node_i), current_node_i, gltf_root);
	}
}

void GLTFDocument::_convert_csg_shape_to_gltf(CSGShape3D *in_current, GLTFNodeIndex in_gltf_parent, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
#ifndef MODULE_CSG_ENABLED
	RETURN_AFTER_ERROR_MSG("csg module is disabled.");
#else
	CSGShape3D *csg = in_current;
	csg->update_shape();
	Array meshes = csg->get_meshes();
	if (meshes.size() != 2) {
		return;
	}

	Ref<ImporterMesh> mesh;
	mesh.instantiate();
	{
		Ref<ArrayMesh> csg_mesh = csg->get_meshes()[1];
		for (int32_t surface_i = 0; surface_i < csg_mesh->get_surface_count(); surface_i++) {
			Array array = csg_mesh->surface_get_arrays(surface_i);

			Ref<Material> mat;

			Ref<Material> mat_override = csg->get_material_override();
			if (mat_override.is_valid()) {
				mat = mat_override;
			}

			Ref<Material> mat_surface_override = csg_mesh->surface_get_material(surface_i);
			if (mat_surface_override.is_valid() && mat.is_null()) {
				mat = mat_surface_override;
			}

			String mat_name;
			if (mat.is_valid()) {
				mat_name = mat->get_name();
			} else {
				// Assign default material when no material is assigned.
				mat.instantiate();
			}

			mesh->add_surface(csg_mesh->surface_get_primitive_type(surface_i),
					array, csg_mesh->surface_get_blend_shape_arrays(surface_i), csg_mesh->surface_get_lods(surface_i), mat,
					mat_name, csg_mesh->surface_get_format(surface_i));
		}
	}

	Ref<GLTFMesh> gltf_mesh;
	gltf_mesh.instantiate();
	gltf_mesh->set_mesh(mesh);
	gltf_mesh->set_original_name(csg->get_name());
	const String unique_name = _gen_unique_name(in_state_arg, csg->get_name());
	gltf_mesh->set_name(unique_name);
	GLTFMeshIndex mesh_i = in_state_arg->meshes.size();
	in_state_arg->meshes.push_back(gltf_mesh);
	in_gltf_node->mesh = mesh_i;
	in_gltf_node->transform = csg->get_transform();
	in_gltf_node->set_original_name(csg->get_name());
	in_gltf_node->set_name(unique_name);
#endif // MODULE_CSG_ENABLED
}

void GLTFDocument::_convert_camera_to_gltf(Camera3D *camera, Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node) {
	RETURN_IF_NULL(camera);
	GLTFCameraIndex camera_index = _convert_camera(in_state_arg, camera);
	if (camera_index != -1) {
		in_gltf_node->camera = camera_index;
	}
}

void GLTFDocument::_convert_light_to_gltf(Light3D *light, Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node) {
	RETURN_IF_NULL(light);
	GLTFLightIndex light_index = _convert_light(in_state_arg, light);
	if (light_index != -1) {
		in_gltf_node->light = light_index;
	}
}

void GLTFDocument::_convert_grid_map_to_gltf(GridMap *in_grid_map, GLTFNodeIndex in_parent_node_index, GLTFNodeIndex in_root_node_index, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
#ifndef MODULE_GRIDMAP_ENABLED
	RETURN_AFTER_ERROR_MSG("gridmap module is disabled.");
#else
	const Array &cells = in_grid_map->get_used_cells();
	for (int32_t k = 0; k < cells.size(); k++) {
		Ref<GLTFNode> new_gltf_node;
		new_gltf_node.instantiate();
		in_gltf_node->children.push_back(in_state_arg->nodes.size());
		in_state_arg->nodes.push_back(new_gltf_node);
		Vector3 cell_location = cells[k];
		int32_t cell = in_grid_map->get_cell_item(
				Vector3(cell_location.x, cell_location.y, cell_location.z));
		Transform3D cell_xform;
		cell_xform.basis = in_grid_map->get_basis_with_orthogonal_index(
				in_grid_map->get_cell_item_orientation(
						Vector3(cell_location.x, cell_location.y, cell_location.z)));
		cell_xform.basis.scale(Vector3(in_grid_map->get_cell_scale(),
				in_grid_map->get_cell_scale(),
				in_grid_map->get_cell_scale()));
		cell_xform.set_origin(in_grid_map->map_to_local(
				Vector3(cell_location.x, cell_location.y, cell_location.z)));
		Ref<GLTFMesh> gltf_mesh;
		gltf_mesh.instantiate();
		gltf_mesh->set_mesh(ImporterMesh::from_mesh(in_grid_map->get_mesh_library()->get_item_mesh(cell)));
		gltf_mesh->set_original_name(in_grid_map->get_mesh_library()->get_item_name(cell));
		const String unique_name = _gen_unique_name(in_state_arg, in_grid_map->get_mesh_library()->get_item_name(cell));
		gltf_mesh->set_name(unique_name);
		new_gltf_node->mesh = in_state_arg->meshes.size();
		in_state_arg->meshes.push_back(gltf_mesh);
		new_gltf_node->transform = cell_xform * in_grid_map->get_transform();
		new_gltf_node->set_original_name(in_grid_map->get_mesh_library()->get_item_name(cell));
		new_gltf_node->set_name(unique_name);
	}
#endif // MODULE_GRIDMAP_ENABLED
}

void GLTFDocument::_convert_multi_mesh_instance_to_gltf(
		MultiMeshInstance3D *in_multi_mesh_instance,
		GLTFNodeIndex in_parent_node_index,
		GLTFNodeIndex in_root_node_index,
		Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
	RETURN_IF_NULL(in_multi_mesh_instance);
	Ref<MultiMesh> multi_mesh = in_multi_mesh_instance->get_multimesh();
	if (multi_mesh.is_null()) {
		return;
	}
	Ref<GLTFMesh> gltf_mesh;
	gltf_mesh.instantiate();
	Ref<Mesh> mesh = multi_mesh->get_mesh();
	if (mesh.is_null()) {
		return;
	}
	gltf_mesh->set_original_name(multi_mesh->get_name());
	gltf_mesh->set_name(multi_mesh->get_name());
	gltf_mesh->set_mesh(ImporterMesh::from_mesh(mesh));
	GLTFMeshIndex mesh_index = in_state_arg->meshes.size();
	in_state_arg->meshes.push_back(gltf_mesh);
	for (int32_t instance_i = 0; instance_i < multi_mesh->get_instance_count();
			instance_i++) {
		Transform3D transform;
		if (multi_mesh->get_transform_format() == MultiMesh::TRANSFORM_2D) {
			Transform2D xform_2d = multi_mesh->get_instance_transform_2d(instance_i);
			transform.origin =
					Vector3(xform_2d.get_origin().x, 0, xform_2d.get_origin().y);
			real_t rotation = xform_2d.get_rotation();
			Quaternion quaternion(Vector3(0, 1, 0), rotation);
			Size2 scale = xform_2d.get_scale();
			transform.basis.set_quaternion_scale(quaternion,
					Vector3(scale.x, 0, scale.y));
			transform = in_multi_mesh_instance->get_transform() * transform;
		} else if (multi_mesh->get_transform_format() == MultiMesh::TRANSFORM_3D) {
			transform = in_multi_mesh_instance->get_transform() *
					multi_mesh->get_instance_transform(instance_i);
		}
		Ref<GLTFNode> new_gltf_node;
		new_gltf_node.instantiate();
		new_gltf_node->mesh = mesh_index;
		new_gltf_node->transform = transform;
		new_gltf_node->set_original_name(in_multi_mesh_instance->get_name());
		new_gltf_node->set_name(_gen_unique_name(in_state_arg, in_multi_mesh_instance->get_name()));
		in_gltf_node->children.push_back(in_state_arg->nodes.size());
		in_state_arg->nodes.push_back(new_gltf_node);
	}
}

void GLTFDocument::_convert_skeleton_to_gltf(Skeleton3D *in_skeleton3d, Ref<GLTFState> in_state_arg, GLTFNodeIndex in_parent_node_index, GLTFNodeIndex in_root_node_index, Ref<GLTFNode> in_gltf_node) {
	Skeleton3D *skeleton = in_skeleton3d;
	Ref<GLTFSkeleton> gltf_skeleton;
	gltf_skeleton.instantiate();
	// GLTFSkeleton is only used to hold internal in_state_arg data. It will not be written to the document.
	//
	gltf_skeleton->orblit_skeleton = skeleton;
	GLTFSkeletonIndex skeleton_i = in_state_arg->skeletons.size();
	in_state_arg->skeleton3d_to_gltf_skeleton[skeleton->get_instance_id()] = skeleton_i;
	in_state_arg->skeletons.push_back(gltf_skeleton);

	BoneId bone_count = skeleton->get_bone_count();
	for (BoneId bone_i = 0; bone_i < bone_count; bone_i++) {
		Ref<GLTFNode> joint_node;
		joint_node.instantiate();
		// Note that we cannot use _gen_unique_bone_name here, because glTF spec requires all node
		// names to be unique regardless of whether or not they are used as joints.
		joint_node->set_original_name(skeleton->get_bone_name(bone_i));
		joint_node->set_name(_gen_unique_name(in_state_arg, skeleton->get_bone_name(bone_i)));
		joint_node->transform = skeleton->get_bone_pose(bone_i);
		joint_node->joint = true;

		if (in_skeleton3d->has_bone_meta(bone_i, "extras")) {
			joint_node->set_meta("extras", in_skeleton3d->get_bone_meta(bone_i, "extras"));
		}
		GLTFNodeIndex current_node_i = in_state_arg->nodes.size();
		in_state_arg->scene_nodes.insert(current_node_i, skeleton);
		in_state_arg->nodes.push_back(joint_node);

		gltf_skeleton->joints.push_back(current_node_i);
		if (skeleton->get_bone_parent(bone_i) == -1) {
			gltf_skeleton->roots.push_back(current_node_i);
		}
		gltf_skeleton->orblit_bone_node.insert(bone_i, current_node_i);
	}
	for (BoneId bone_i = 0; bone_i < bone_count; bone_i++) {
		GLTFNodeIndex current_node_i = gltf_skeleton->orblit_bone_node[bone_i];
		BoneId parent_bone_id = skeleton->get_bone_parent(bone_i);
		if (parent_bone_id == -1) {
			if (in_parent_node_index != -1) {
				in_state_arg->nodes.write[current_node_i]->parent = in_parent_node_index;
				in_state_arg->nodes.write[in_parent_node_index]->children.push_back(current_node_i);
			}
		} else {
			GLTFNodeIndex parent_node_i = gltf_skeleton->orblit_bone_node[parent_bone_id];
			in_state_arg->nodes.write[current_node_i]->parent = parent_node_i;
			in_state_arg->nodes.write[parent_node_i]->children.push_back(current_node_i);
		}
	}
	// Remove placeholder skeleton3d node by not creating the gltf node
	// Skins are per mesh
	for (int node_i = 0; node_i < skeleton->get_child_count(); node_i++) {
		_convert_scene_node(in_state_arg, skeleton->get_child(node_i), in_parent_node_index, in_root_node_index);
	}
}

void GLTFDocument::_convert_bone_attachment_to_gltf(BoneAttachment3D *in_bone_attachment, Ref<GLTFState> in_state_arg, GLTFNodeIndex in_parent_node_index, GLTFNodeIndex in_root_node_index, Ref<GLTFNode> in_gltf_node) {
	Skeleton3D *skeleton;
	// Note that relative transforms to external skeletons and pose overrides are not supported.
	if (in_bone_attachment->get_use_external_skeleton()) {
		skeleton = Object::cast_to<Skeleton3D>(in_bone_attachment->get_entity_or_null(in_bone_attachment->get_external_skeleton()));
	} else {
		skeleton = Object::cast_to<Skeleton3D>(in_bone_attachment->get_parent());
	}
	GLTFSkeletonIndex skel_gltf_i = -1;
	if (skeleton != nullptr && in_state_arg->skeleton3d_to_gltf_skeleton.has(skeleton->get_instance_id())) {
		skel_gltf_i = in_state_arg->skeleton3d_to_gltf_skeleton[skeleton->get_instance_id()];
	}
	int bone_idx = -1;
	if (skeleton != nullptr) {
		bone_idx = in_bone_attachment->get_bone_idx();
		if (bone_idx == -1) {
			bone_idx = skeleton->find_bone(in_bone_attachment->get_bone_name());
		}
	}
	GLTFNodeIndex par_node_index = in_parent_node_index;
	if (skeleton != nullptr && bone_idx != -1 && skel_gltf_i != -1) {
		Ref<GLTFSkeleton> gltf_skeleton = in_state_arg->skeletons.write[skel_gltf_i];
		gltf_skeleton->bone_attachments.push_back(in_bone_attachment);
		par_node_index = gltf_skeleton->joints[bone_idx];
	}

	for (int node_i = 0; node_i < in_bone_attachment->get_child_count(); node_i++) {
		_convert_scene_node(in_state_arg, in_bone_attachment->get_child(node_i), par_node_index, in_root_node_index);
	}
}

void GLTFDocument::_convert_mesh_instance_to_gltf(MeshInstance3D *in_scene_parent, Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node) {
	GLTFMeshIndex gltf_mesh_index = _convert_mesh_to_gltf(in_state_arg, in_scene_parent);
	if (gltf_mesh_index != -1) {
		in_gltf_node->mesh = gltf_mesh_index;
	}
}

void _set_node_tree_owner(Entity *in_current_node, Entity *&in_scene_root) {
	// Note: in_scene_parent and in_scene_root must either both be null or both be valid.
	if (in_scene_root == nullptr) {
		// If the root node argument is null, this is the root node.
		in_scene_root = in_current_node;
		// If multiple nodes were generated under the root node, ensure they have the owner set.
		if (unlikely(in_current_node->get_child_count() > 0)) {
			Array args;
			args.append(in_scene_root);
			for (int i = 0; i < in_current_node->get_child_count(); i++) {
				Entity *child = in_current_node->get_child(i);
				child->propagate_call(StringName("set_owner"), args);
			}
		}
	} else {
		// Add the node we generated and set the owner to the scene root.
		Array args;
		args.append(in_scene_root);
		in_current_node->propagate_call(StringName("set_owner"), args);
	}
}

bool GLTFDocument::_does_skinned_mesh_require_placeholder_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node) {
	if (in_gltf_node->skin < 0) {
		return false; // Not a skinned mesh.
	}
	// Check for child nodes that aren't joints/bones.
	for (int i = 0; i < in_gltf_node->children.size(); ++i) {
		Ref<GLTFNode> child = in_state_arg->nodes[in_gltf_node->children[i]];
		if (!child->joint) {
			return true;
		}
		// Edge case: If a child's skeleton is not yet in the tree, then we must add it as a child of this node.
		// While the Skeleton3D node isn't a glTF node, it's still a case where we need a placeholder.
		const GLTFSkeletonIndex skel_index = child->skeleton;
		RETURN_VALUE_IF_BAD_INDEX(skel_index, in_state_arg->skeletons.size(), false);
		if (in_state_arg->skeletons[skel_index]->orblit_skeleton->get_parent() == nullptr) {
			return true;
		}
	}
	return false;
}

void GLTFDocument::_generate_scene_node(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];
	Entity3D *current_node = nullptr;
	// Check if any GLTFDocumentExtension classes want to generate a node for us.
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		current_node = ext->generate_scene_node(in_state_arg, gltf_node, in_scene_parent);
		if (current_node) {
			break;
		}
	}
	// If none of our GLTFDocumentExtension classes generated us a node, try using built-in glTF types.
	if (!current_node) {
		if (gltf_node->mesh >= 0) {
			current_node = _generate_mesh_instance(in_state_arg, in_node_index);
			// glTF specifies that skinned meshes should ignore their node transforms,
			// only being controlled by the skeleton, so Orblit will reparent a skinned
			// mesh to its skeleton. However, we still need to ensure any child nodes
			// keep their place in the tree, so if there are any child nodes, the skinned
			// mesh must not be the base node, so generate an empty spatial base.
			if (_does_skinned_mesh_require_placeholder_node(in_state_arg, gltf_node)) {
				Entity3D *placeholder;
				// We need a placeholder, but maybe the Skeleton3D *is* the placeholder?
				const GLTFSkeletonIndex skel_index = gltf_node->skeleton;
				if (skel_index >= 0 && skel_index < in_state_arg->skeletons.size() && in_state_arg->skeletons[skel_index]->orblit_skeleton->get_parent() == nullptr) {
					placeholder = in_state_arg->skeletons[skel_index]->orblit_skeleton;
				} else {
					placeholder = _generate_spatial(in_state_arg, in_node_index);
				}
				current_node->set_name(gltf_node->get_name());
				placeholder->add_child(current_node, true);
				current_node = placeholder;
			}
		} else if (gltf_node->camera >= 0) {
			current_node = _generate_camera(in_state_arg, in_node_index);
		} else if (gltf_node->light >= 0) {
			current_node = _generate_light(in_state_arg, in_node_index);
		}
	}
	// The only case where current_node is a Skeleton3D is when it is the placeholder for a skinned mesh.
	// In that case, we don't set the name or possibly generate a bone attachment. But usually, we do.
	// It is also possible that user code generates a Skeleton3D node, and this code also works for that case.
	if (likely(!Object::cast_to<Skeleton3D>(current_node))) {
		if (current_node) {
			// Set the name of the Orblit node to the name of the glTF node.
			String gltf_node_name = gltf_node->get_name();
			if (!gltf_node_name.is_empty()) {
				current_node->set_name(gltf_node_name);
			}
		}
		// Skeleton stuff: If this node is in a skeleton, we need to attach it to a bone attachment pointing to its bone.
		if (gltf_node->skeleton >= 0) {
			_generate_skeleton_bone_node(in_state_arg, in_node_index, current_node, in_scene_parent, in_scene_root);
			return;
		}
	}
	// Skeleton stuff: If the parent node is in a skeleton, we need to attach this node to a bone attachment pointing to the parent's bone.
	if (Object::cast_to<Skeleton3D>(in_scene_parent)) {
		Skeleton3D *parent_skeleton = Object::cast_to<Skeleton3D>(in_scene_parent);
		_attach_node_to_skeleton(in_state_arg, in_node_index, current_node, parent_skeleton, in_scene_root);
		return;
	}
	// Not a skeleton bone, so definitely some kind of node that goes in the Orblit scene tree.
	if (current_node == nullptr) {
		current_node = _generate_spatial(in_state_arg, in_node_index);
		// Set the name of the Orblit node to the name of the glTF node.
		String gltf_node_name = gltf_node->get_name();
		if (!gltf_node_name.is_empty()) {
			current_node->set_name(gltf_node_name);
		}
	}
	if (in_scene_parent) {
		in_scene_parent->add_child(current_node, true);
	}
	// Set the owner of the nodes to the scene root.
	// Note: in_scene_parent and in_scene_root must either both be null or both be valid.
	_set_node_tree_owner(current_node, in_scene_root);
	current_node->set_transform(gltf_node->transform);
	current_node->set_visible(gltf_node->visible);
	current_node->merge_meta_from(*gltf_node);
	in_state_arg->scene_nodes.insert(in_node_index, current_node);
	for (int i = 0; i < gltf_node->children.size(); ++i) {
		_generate_scene_node(in_state_arg, gltf_node->children[i], current_node, in_scene_root);
	}
}

void GLTFDocument::_generate_skeleton_bone_node(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity3D *in_current_node, Entity *in_scene_parent, Entity *in_scene_root) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];
	// Grab the current skeleton, and ensure it's added to the tree.
	Skeleton3D *orblit_skeleton = in_state_arg->skeletons[gltf_node->skeleton]->orblit_skeleton;
	if (orblit_skeleton->get_parent() == nullptr) {
		if (in_scene_root) {
			if (Object::cast_to<Skeleton3D>(in_scene_parent)) {
				Skeleton3D *parent_skeleton = Object::cast_to<Skeleton3D>(in_scene_parent);
				// Explicitly specifying the bone of the parent glTF node is required to
				// handle the edge case where a skeleton is a child of another skeleton.
				_attach_node_to_skeleton(in_state_arg, in_node_index, orblit_skeleton, parent_skeleton, in_scene_root, gltf_node->parent);
			} else {
				in_scene_parent->add_child(orblit_skeleton, true);
				orblit_skeleton->set_owner(in_scene_root);
			}
		} else {
			in_scene_root = orblit_skeleton;
		}
	}
	_attach_node_to_skeleton(in_state_arg, in_node_index, in_current_node, orblit_skeleton, in_scene_root);
}

void GLTFDocument::_attach_node_to_skeleton(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity3D *in_current_node, Skeleton3D *in_orblit_skeleton, Entity *in_scene_root, GLTFNodeIndex in_bone_node_index) {
	RETURN_IF_NULL(in_orblit_skeleton->get_parent());
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];
	if (Object::cast_to<ImporterMeshInstance3D>(in_current_node) && gltf_node->skin >= 0) {
		// Skinned meshes should be attached directly to the skeleton without a BoneAttachment3D.
		RETURN_IF_MSG(in_current_node->get_child_count() > 0, "Skinned mesh nodes passed to this function should not have children (a placeholder should be inserted by `_generate_scene_node`).");
		in_orblit_skeleton->add_child(in_current_node, true);
	} else if (in_current_node || !gltf_node->joint) {
		// If we have a node in need of attaching, we need a BoneAttachment3D.
		// This happens when a node in Blender has Relations -> Parent set to a bone.
		GLTFNodeIndex attachment_node_index = likely(in_bone_node_index == -1) ? (gltf_node->joint ? in_node_index : gltf_node->parent) : in_bone_node_index;
		RETURN_IF(!in_state_arg->scene_nodes.has(attachment_node_index));
		Entity *attachment_orblit_node = in_state_arg->scene_nodes[attachment_node_index];
		// If the parent is a Skeleton3D, we need to make a BoneAttachment3D.
		if (Object::cast_to<Skeleton3D>(attachment_orblit_node)) {
			Ref<GLTFNode> attachment_gltf_node = in_state_arg->nodes[attachment_node_index];
			BoneAttachment3D *bone_attachment = _generate_bone_attachment(in_orblit_skeleton, attachment_gltf_node);
			bone_attachment->set_owner(in_scene_root);
			bone_attachment->merge_meta_from(*in_state_arg->nodes[attachment_node_index]);
			in_state_arg->scene_nodes.insert(attachment_node_index, bone_attachment);
			attachment_orblit_node = bone_attachment;
		}
		// By this point, `attachment_orblit_node` is either a BoneAttachment3D or part of a BoneAttachment3D subtree.
		// If the node is a plain non-joint, we should generate a Orblit node for it.
		if (in_current_node == nullptr) {
			ASSERT_IN_DEV_BUILD(!gltf_node->joint);
			in_current_node = _generate_spatial(in_state_arg, in_node_index);
		}
		if (!gltf_node->joint) {
			in_current_node->set_transform(gltf_node->transform);
		}
		in_current_node->set_name(gltf_node->get_name());
		attachment_orblit_node->add_child(in_current_node, true);
	} else {
		// If this glTF is a plain joint, this glTF node only becomes a Orblit bone.
		// We refer to the skeleton itself as this glTF node's corresponding Orblit node.
		// This may be overridden later if the joint has a non-joint as a child in need of an attachment.
		in_current_node = in_orblit_skeleton;
	}
	_set_node_tree_owner(in_current_node, in_scene_root);
	in_current_node->merge_meta_from(*gltf_node);
	in_state_arg->scene_nodes.insert(in_node_index, in_current_node);
	for (int i = 0; i < gltf_node->children.size(); ++i) {
		_generate_scene_node(in_state_arg, gltf_node->children[i], in_current_node, in_scene_root);
	}
}

// Deprecated code used when naming_version is 0 or 1 (Orblit 4.0 to 4.4).
void GLTFDocument::_generate_scene_node_compat_4pt4(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	if (gltf_node->skeleton >= 0) {
		_generate_skeleton_bone_node_compat_4pt4(in_state_arg, in_node_index, in_scene_parent, in_scene_root);
		return;
	}

	Entity3D *current_node = nullptr;

	// Is our parent a skeleton
	Skeleton3D *active_skeleton = Object::cast_to<Skeleton3D>(in_scene_parent);

	const bool non_bone_parented_to_skeleton = active_skeleton;

	// skinned meshes must not be placed in a bone attachment.
	if (non_bone_parented_to_skeleton && gltf_node->skin < 0) {
		// Bone Attachment - Parent Case
		BoneAttachment3D *bone_attachment = _generate_bone_attachment_compat_4pt4(in_state_arg, active_skeleton, in_node_index, gltf_node->parent);

		in_scene_parent->add_child(bone_attachment, true);

		// Find the correct bone_idx so we can properly serialize it.
		bone_attachment->set_bone_idx(active_skeleton->find_bone(gltf_node->get_name()));

		bone_attachment->set_owner(in_scene_root);

		// There is no gltf_node that represent this, so just directly create a unique name
		bone_attachment->set_name(gltf_node->get_name());

		// We change the scene_parent to our bone attachment now. We do not set current_node because we want to make the node
		// and attach it to the bone_attachment
		in_scene_parent = bone_attachment;
	}
	// Check if any GLTFDocumentExtension classes want to generate a node for us.
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		current_node = ext->generate_scene_node(in_state_arg, gltf_node, in_scene_parent);
		if (current_node) {
			break;
		}
	}
	// If none of our GLTFDocumentExtension classes generated us a node, we generate one.
	if (!current_node) {
		if (gltf_node->skin >= 0 && gltf_node->mesh >= 0 && !gltf_node->children.is_empty()) {
			// glTF specifies that skinned meshes should ignore their node transforms,
			// only being controlled by the skeleton, so Orblit will reparent a skinned
			// mesh to its skeleton. However, we still need to ensure any child nodes
			// keep their place in the tree, so if there are any child nodes, the skinned
			// mesh must not be the base node, so generate an empty spatial base.
			current_node = _generate_spatial(in_state_arg, in_node_index);
			Entity3D *mesh_inst = _generate_mesh_instance(in_state_arg, in_node_index);
			mesh_inst->set_name(gltf_node->get_name());
			current_node->add_child(mesh_inst, true);
		} else if (gltf_node->mesh >= 0) {
			current_node = _generate_mesh_instance(in_state_arg, in_node_index);
		} else if (gltf_node->camera >= 0) {
			current_node = _generate_camera(in_state_arg, in_node_index);
		} else if (gltf_node->light >= 0) {
			current_node = _generate_light(in_state_arg, in_node_index);
		} else {
			current_node = _generate_spatial(in_state_arg, in_node_index);
		}
	}
	String gltf_node_name = gltf_node->get_name();
	if (!gltf_node_name.is_empty()) {
		current_node->set_name(gltf_node_name);
	}
	current_node->set_visible(gltf_node->visible);
	// Note: in_scene_parent and in_scene_root must either both be null or both be valid.
	if (in_scene_root == nullptr) {
		// If the root node argument is null, this is the root node.
		in_scene_root = current_node;
		// If multiple nodes were generated under the root node, ensure they have the owner set.
		if (unlikely(current_node->get_child_count() > 0)) {
			Array args;
			args.append(in_scene_root);
			for (int i = 0; i < current_node->get_child_count(); i++) {
				Entity *child = current_node->get_child(i);
				child->propagate_call(StringName("set_owner"), args);
			}
		}
	} else {
		// Add the node we generated and set the owner to the scene root.
		in_scene_parent->add_child(current_node, true);
		Array args;
		args.append(in_scene_root);
		current_node->propagate_call(StringName("set_owner"), args);
		current_node->set_transform(gltf_node->transform);
	}

	current_node->merge_meta_from(*gltf_node);

	in_state_arg->scene_nodes.insert(in_node_index, current_node);
	for (int i = 0; i < gltf_node->children.size(); ++i) {
		_generate_scene_node_compat_4pt4(in_state_arg, gltf_node->children[i], current_node, in_scene_root);
	}
}

// Deprecated code used when naming_version is 0 or 1 (Orblit 4.0 to 4.4).
void GLTFDocument::_generate_skeleton_bone_node_compat_4pt4(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root) {
	Ref<GLTFNode> gltf_node = in_state_arg->nodes[in_node_index];

	Entity3D *current_node = nullptr;

	Skeleton3D *skeleton = in_state_arg->skeletons[gltf_node->skeleton]->orblit_skeleton;
	// In this case, this node is already a bone in skeleton.
	const bool is_skinned_mesh = (gltf_node->skin >= 0 && gltf_node->mesh >= 0);
	const bool requires_extra_node = (gltf_node->mesh >= 0 || gltf_node->camera >= 0 || gltf_node->light >= 0);

	Skeleton3D *active_skeleton = Object::cast_to<Skeleton3D>(in_scene_parent);
	if (active_skeleton != skeleton) {
		if (active_skeleton) {
			// Should no longer be possible.
			PRINT_ERROR(vformat("glTF: Generating scene detected direct parented Skeletons at node %d", in_node_index));
			BoneAttachment3D *bone_attachment = _generate_bone_attachment_compat_4pt4(in_state_arg, active_skeleton, in_node_index, gltf_node->parent);
			in_scene_parent->add_child(bone_attachment, true);
			bone_attachment->set_owner(in_scene_root);
			// There is no gltf_node that represent this, so just directly create a unique name
			bone_attachment->set_name(_gen_unique_name(in_state_arg, "BoneAttachment3D"));
			// We change the scene_parent to our bone attachment now. We do not set current_node because we want to make the node
			// and attach it to the bone_attachment
			in_scene_parent = bone_attachment;
		}
		if (skeleton->get_parent() == nullptr) {
			if (in_scene_root) {
				in_scene_parent->add_child(skeleton, true);
				skeleton->set_owner(in_scene_root);
			} else {
				in_scene_parent = skeleton;
				in_scene_root = skeleton;
			}
		}
	}

	active_skeleton = skeleton;
	current_node = active_skeleton;
	if (active_skeleton) {
		in_scene_parent = active_skeleton;
	}

	if (requires_extra_node) {
		current_node = nullptr;
		// skinned meshes must not be placed in a bone attachment.
		if (!is_skinned_mesh) {
			// Bone Attachment - Same Entity Case
			BoneAttachment3D *bone_attachment = _generate_bone_attachment_compat_4pt4(in_state_arg, active_skeleton, in_node_index, in_node_index);

			in_scene_parent->add_child(bone_attachment, true);

			// Find the correct bone_idx so we can properly serialize it.
			bone_attachment->set_bone_idx(active_skeleton->find_bone(gltf_node->get_name()));

			bone_attachment->set_owner(in_scene_root);

			// There is no gltf_node that represent this, so just directly create a unique name
			bone_attachment->set_name(gltf_node->get_name());

			// We change the scene_parent to our bone attachment now. We do not set current_node because we want to make the node
			// and attach it to the bone_attachment
			in_scene_parent = bone_attachment;
		}
		// Check if any GLTFDocumentExtension classes want to generate a node for us.
		for (Ref<GLTFDocumentExtension> ext : document_extensions) {
			CONTINUE_IF(ext.is_null());
			current_node = ext->generate_scene_node(in_state_arg, gltf_node, in_scene_parent);
			if (current_node) {
				break;
			}
		}
		// If none of our GLTFDocumentExtension classes generated us a node, we generate one.
		if (!current_node) {
			if (gltf_node->mesh >= 0) {
				current_node = _generate_mesh_instance(in_state_arg, in_node_index);
			} else if (gltf_node->camera >= 0) {
				current_node = _generate_camera(in_state_arg, in_node_index);
			} else if (gltf_node->light >= 0) {
				current_node = _generate_light(in_state_arg, in_node_index);
			} else {
				current_node = _generate_spatial(in_state_arg, in_node_index);
			}
		}
		// Add the node we generated and set the owner to the scene root.
		in_scene_parent->add_child(current_node, true);
		if (current_node != in_scene_root) {
			Array args;
			args.append(in_scene_root);
			current_node->propagate_call(StringName("set_owner"), args);
		}
		// Do not set transform here. Transform is already applied to our bone.
		current_node->set_name(gltf_node->get_name());
	}

	in_state_arg->scene_nodes.insert(in_node_index, current_node);

	for (int i = 0; i < gltf_node->children.size(); ++i) {
		_generate_scene_node_compat_4pt4(in_state_arg, gltf_node->children[i], active_skeleton, in_scene_root);
	}
}

Ref<GLTFObjectModelProperty> GLTFDocument::import_object_model_property(Ref<GLTFState> in_state_arg, const String &in_json_pointer) {
	return GLTFObjectModel::import_property(in_state_arg, in_json_pointer);
}

Ref<GLTFObjectModelProperty> GLTFDocument::export_object_model_property(Ref<GLTFState> in_state_arg, const EntityPath &in_node_path, const Entity *in_orblit_node, GLTFNodeIndex in_gltf_node_index) {
	return GLTFObjectModel::export_property(in_state_arg, in_node_path, in_orblit_node, in_gltf_node_index);
}

void GLTFDocument::_convert_mesh_instances(Ref<GLTFState> in_state_arg) {
	for (GLTFNodeIndex mi_node_i = 0; mi_node_i < in_state_arg->nodes.size(); ++mi_node_i) {
		Ref<GLTFNode> node = in_state_arg->nodes[mi_node_i];

		if (node->mesh < 0) {
			continue;
		}
		HashMap<GLTFNodeIndex, Entity *>::Iterator mi_element = in_state_arg->scene_nodes.find(mi_node_i);
		if (!mi_element) {
			continue;
		}
		MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(mi_element->value);
		if (!mi) {
			continue;
		}
		node->transform = mi->get_transform();

		Entity *skel_node = mi->get_entity_or_null(mi->get_skeleton_path());
		Skeleton3D *orblit_skeleton = Object::cast_to<Skeleton3D>(skel_node);
		if (!orblit_skeleton || orblit_skeleton->get_bone_count() == 0) {
			continue;
		}
		// At this point in the code, we know we have a Skeleton3D with at least one bone.
		Ref<Skin> skin = mi->get_skin();
		Ref<GLTFSkin> gltf_skin;
		gltf_skin.instantiate();
		if (in_state_arg->skeleton3d_to_gltf_skeleton.has(orblit_skeleton->get_instance_id())) {
			// This is a skinned mesh. If the mesh has no ARRAY_WEIGHTS or ARRAY_BONES, it will be invisible.
			const GLTFSkeletonIndex skeleton_gltf_i = in_state_arg->skeleton3d_to_gltf_skeleton[orblit_skeleton->get_instance_id()];
			Ref<GLTFSkeleton> gltf_skeleton = in_state_arg->skeletons[skeleton_gltf_i];
			int bone_cnt = orblit_skeleton->get_bone_count();
			RETURN_IF(bone_cnt != gltf_skeleton->joints.size());

			ObjectID gltf_skin_key;
			if (skin.is_valid()) {
				gltf_skin_key = skin->get_instance_id();
			}
			ObjectID gltf_skel_key = orblit_skeleton->get_instance_id();
			GLTFSkinIndex skin_gltf_i = -1;
			GLTFNodeIndex root_gltf_i = -1;
			if (!gltf_skeleton->roots.is_empty()) {
				root_gltf_i = gltf_skeleton->roots[0];
			}
			if (in_state_arg->skin_and_skeleton3d_to_gltf_skin.has(gltf_skin_key) && in_state_arg->skin_and_skeleton3d_to_gltf_skin[gltf_skin_key].has(gltf_skel_key)) {
				skin_gltf_i = in_state_arg->skin_and_skeleton3d_to_gltf_skin[gltf_skin_key][gltf_skel_key];
			} else {
				if (skin.is_null()) {
					// Note that gltf_skin_key should remain null, so these can share a reference.
					skin = orblit_skeleton->create_skin_from_rest_transforms();
				}
				gltf_skin.instantiate();
				gltf_skin->orblit_skin = skin;
				gltf_skin->set_name(skin->get_name());
				gltf_skin->skeleton = skeleton_gltf_i;
				gltf_skin->skin_root = root_gltf_i;
				//gltf_state->orblit_to_gltf_node[skel_node]
				HashMap<StringName, int> bone_name_to_idx;
				for (int bone_i = 0; bone_i < bone_cnt; bone_i++) {
					bone_name_to_idx[orblit_skeleton->get_bone_name(bone_i)] = bone_i;
				}
				for (int bind_i = 0, cnt = skin->get_bind_count(); bind_i < cnt; bind_i++) {
					int bone_i = skin->get_bind_bone(bind_i);
					Transform3D bind_pose = skin->get_bind_pose(bind_i);
					StringName bind_name = skin->get_bind_name(bind_i);
					if (bind_name != StringName()) {
						bone_i = bone_name_to_idx[bind_name];
					}
					CONTINUE_IF(bone_i < 0 || bone_i >= bone_cnt);
					if (bind_name == StringName()) {
						bind_name = orblit_skeleton->get_bone_name(bone_i);
					}
					Vector3 skin_scale = orblit_skeleton->get_bone_skin_scale(bone_i);
					bind_pose = bind_pose.scaled(skin_scale);
					GLTFNodeIndex skeleton_bone_i = gltf_skeleton->joints[bone_i];
					gltf_skin->joints_original.push_back(skeleton_bone_i);
					gltf_skin->joints.push_back(skeleton_bone_i);
					gltf_skin->inverse_binds.push_back(bind_pose);
					if (orblit_skeleton->get_bone_parent(bone_i) == -1) {
						gltf_skin->roots.push_back(skeleton_bone_i);
					}
					gltf_skin->joint_i_to_bone_i[bind_i] = bone_i;
					gltf_skin->joint_i_to_name[bind_i] = bind_name;
				}
				skin_gltf_i = in_state_arg->skins.size();
				in_state_arg->skins.push_back(gltf_skin);
				in_state_arg->skin_and_skeleton3d_to_gltf_skin[gltf_skin_key][gltf_skel_key] = skin_gltf_i;
			}
			node->skin = skin_gltf_i;
			node->skeleton = skeleton_gltf_i;
		}
	}
}

void GLTFDocument::_process_mesh_instances(Ref<GLTFState> in_state_arg, Entity *in_scene_root) {
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); ++node_i) {
		Ref<GLTFNode> node = in_state_arg->nodes[node_i];

		if (node->skin >= 0 && node->mesh >= 0) {
			const GLTFSkinIndex skin_i = node->skin;

			ImporterMeshInstance3D *mi = nullptr;
			HashMap<GLTFNodeIndex, ImporterMeshInstance3D *>::Iterator mi_element = in_state_arg->scene_mesh_instances.find(node_i);
			if (mi_element) {
				mi = mi_element->value;
			} else {
				HashMap<GLTFNodeIndex, Entity *>::Iterator si_element = in_state_arg->scene_nodes.find(node_i);
				CONTINUE_IF_MSG(!si_element, vformat("Unable to find node %d", node_i));
				mi = Object::cast_to<ImporterMeshInstance3D>(si_element->value);
				CONTINUE_IF_MSG(mi == nullptr, vformat("Unable to cast node %d of type %s to ImporterMeshInstance3D", node_i, si_element->value->get_class_name()));
			}
			CONTINUE_IF_MSG(mi->get_child_count() > 0, "The glTF importer must generate skinned mesh instances as leaf nodes without any children to allow them to be repositioned in the tree without affecting other nodes.");

			const GLTFSkeletonIndex skel_i = in_state_arg->skins.write[node->skin]->skeleton;
			Ref<GLTFSkeleton> gltf_skeleton = in_state_arg->skeletons.write[skel_i];
			Skeleton3D *skeleton = gltf_skeleton->orblit_skeleton;
			CONTINUE_IF_MSG(skeleton == nullptr, vformat("Unable to find Skeleton for node %d skin %d", node_i, skin_i));

			mi->get_parent()->remove_child(mi);
			mi->set_owner(nullptr);
			skeleton->add_child(mi, true);
			mi->set_owner(in_scene_root);

			mi->set_skin(in_state_arg->skins.write[skin_i]->orblit_skin);
			mi->set_skeleton_path(mi->get_path_to(skeleton));
			mi->set_transform(Transform3D());
		}
	}
}

Error GLTFDocument::_parse(Ref<GLTFState> in_state_arg, const String &in_path, Ref<FileAccess> in_file) {
	Error err;
	if (in_file.is_null()) {
		return FAILED;
	}
	in_file->seek(0);
	uint32_t magic = in_file->get_32();
	if (magic == 0x46546C67) {
		// Binary file.
		in_file->seek(0);
		err = _parse_glb(in_file, in_state_arg);
		if (err != OK) {
			return err;
		}
	} else {
		// Text file.
		in_file->seek(0);
		String text = in_file->get_as_utf8_string();
		JSON json;
		err = json.parse(text);
		RETURN_VALUE_IF_MSG(err != OK, err, "glTF: Error parsing .gltf JSON data: " + json.get_error_message() + " at line: " + itos(json.get_error_line()));
		in_state_arg->json = json.get_data();
	}

	err = _parse_asset_header(in_state_arg);
	RETURN_VALUE_IF(err != OK, err);

	document_extensions.clear();
	for (Ref<GLTFDocumentExtension> ext : get_all_gltf_document_extensions()) {
		CONTINUE_IF(ext.is_null());
		Ref<GLTFDocumentExtension> ext_dup = ext;
		if (ClassRegistry::is_class_exposed(ext->get_class_name())) {
			ext_dup = ext->duplicate();
		}
		err = ext_dup->import_preflight(in_state_arg, in_state_arg->json["extensionsUsed"]);
		if (err == OK) {
			document_extensions.push_back(ext_dup);
		}
	}

	err = _parse_gltf_state(in_state_arg, in_path);
	RETURN_VALUE_IF(err != OK, err);

	return OK;
}

Error GLTFDocument::_serialize_asset_header(Ref<GLTFState> in_state_arg) {
	const String version = "2.0";
	in_state_arg->major_version = version.get_slicec('.', 0).to_int();
	in_state_arg->minor_version = version.get_slicec('.', 1).to_int();
	Dictionary asset;
	asset["version"] = version;
	if (!in_state_arg->copyright.is_empty()) {
		asset["copyright"] = in_state_arg->copyright;
	}
	String hash = String(ORBLIT_VERSION_HASH);
	asset["generator"] = String(ORBLIT_VERSION_FULL_NAME) + String("@") + (hash.is_empty() ? String("unknown") : hash);
	in_state_arg->json["asset"] = asset;
	RETURN_VALUE_IF(!asset.has("version"), Error::FAILED);
	RETURN_VALUE_IF(!in_state_arg->json.has("asset"), Error::FAILED);
	return OK;
}

Error GLTFDocument::_serialize_file(Ref<GLTFState> in_state_arg, const String in_path) {
	Error err = FAILED;
	if (in_path.to_lower().ends_with("glb")) {
		err = _encode_buffer_glb(in_state_arg, in_path);
		RETURN_VALUE_IF(err != OK, err);
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
		RETURN_VALUE_IF(file.is_null(), FAILED);

		constexpr uint64_t header_size = 12;
		constexpr uint64_t chunk_header_size = 8;
		constexpr uint32_t magic = 0x46546C67; // The byte sequence "glTF" as little-endian.
		constexpr uint32_t text_chunk_type = 0x4E4F534A; // The byte sequence "JSON" as little-endian.
		constexpr uint32_t binary_chunk_type = 0x004E4942; // The byte sequence "BIN\0" as little-endian.

		String json_string = JSON::stringify(in_state_arg->json, "", true, true);
		CharString cs = json_string.utf8();
		uint64_t text_data_length = cs.length();
		uint64_t text_chunk_length = ((text_data_length + 3) & ~uint64_t(3));
		uint64_t total_file_length = header_size + chunk_header_size + text_chunk_length;
		uint64_t binary_data_length = 0;
		uint64_t binary_chunk_length = 0;
		if (in_state_arg->buffers.size() > 0) {
			binary_data_length = in_state_arg->buffers[0].size();
			binary_chunk_length = ((binary_data_length + 3) & ~uint64_t(3));
			const uint64_t file_length_with_buffer = total_file_length + chunk_header_size + binary_chunk_length;
			// Check if the file length with the buffer is greater than glTF's maximum of 4 GiB.
			// If it is, we can't write the buffer into the file, but can write it separately.
			if (unlikely(file_length_with_buffer > (uint64_t)UINT32_MAX)) {
				err = _encode_buffer_bins(in_state_arg, in_path);
				RETURN_VALUE_IF(err != OK, err);
				// Since the buffer bins were re-encoded, we need to re-convert the JSON to string.
				json_string = JSON::stringify(in_state_arg->json, "", true, true);
				cs = json_string.utf8();
				text_data_length = cs.length();
				text_chunk_length = ((text_data_length + 3) & ~uint64_t(3));
				total_file_length = header_size + chunk_header_size + text_chunk_length;
				binary_data_length = 0;
				binary_chunk_length = 0;
			} else {
				total_file_length = file_length_with_buffer;
			}
		}
		RETURN_VALUE_IF_MSG(total_file_length > (uint64_t)UINT32_MAX, ERR_CANT_CREATE,
				"glTF: File size exceeds glTF Binary's maximum of 4 GiB. Cannot serialize as a GLB file.");

		file->store_32(magic);
		file->store_32(in_state_arg->major_version); // version
		file->store_32(total_file_length);

		// Write the JSON text chunk.
		file->store_32(text_chunk_length);
		file->store_32(text_chunk_type);
		file->store_buffer((uint8_t *)&cs[0], text_data_length);
		for (uint64_t pad_i = text_data_length; pad_i < text_chunk_length; pad_i++) {
			file->store_8(' ');
		}

		// Write a single binary chunk.
		if (binary_chunk_length) {
			file->store_32((uint32_t)binary_chunk_length);
			file->store_32(binary_chunk_type);
			file->store_buffer(in_state_arg->buffers[0].ptr(), binary_data_length);
			for (uint32_t pad_i = binary_data_length; pad_i < binary_chunk_length; pad_i++) {
				file->store_8(0);
			}
		}
	} else {
		err = _encode_buffer_bins(in_state_arg, in_path);
		RETURN_VALUE_IF(err != OK, err);
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
		RETURN_VALUE_IF(file.is_null(), FAILED);

		String json = JSON::stringify(in_state_arg->json, "", true, true);
		file->store_string(json);
	}
	return err;
}

void GLTFDocument::register_members() {
	BIND_ENUM_VALUE(ROOT_NODE_MODE_SINGLE_ROOT);
	BIND_ENUM_VALUE(ROOT_NODE_MODE_KEEP_ROOT);
	BIND_ENUM_VALUE(ROOT_NODE_MODE_MULTI_ROOT);

	BIND_ENUM_VALUE(TEXTURE_MAP_MODE_DO_NOT_REMAP);
	BIND_ENUM_VALUE(TEXTURE_MAP_MODE_REMAP_TO_STANDARD_MATERIAL);

	BIND_ENUM_VALUE(VISIBILITY_MODE_INCLUDE_REQUIRED);
	BIND_ENUM_VALUE(VISIBILITY_MODE_INCLUDE_OPTIONAL);
	BIND_ENUM_VALUE(VISIBILITY_MODE_EXCLUDE);

	BIND_FLAG_VALUE(IMPORT_FLAG_GENERATE_TANGENT_ARRAYS);
	BIND_FLAG_VALUE(IMPORT_FLAG_USE_NAMED_SKIN_BINDS);
	BIND_FLAG_VALUE(IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS);
	BIND_FLAG_VALUE(IMPORT_FLAG_FORCE_DISABLE_MESH_COMPRESSION);

	ClassRegistry::bind_method(D_METHOD("set_image_format", "image_format"), &GLTFDocument::set_image_format);
	ClassRegistry::bind_method(D_METHOD("get_image_format"), &GLTFDocument::get_image_format);
	ClassRegistry::bind_method(D_METHOD("set_lossy_quality", "lossy_quality"), &GLTFDocument::set_lossy_quality);
	ClassRegistry::bind_method(D_METHOD("get_lossy_quality"), &GLTFDocument::get_lossy_quality);
	ClassRegistry::bind_method(D_METHOD("set_fallback_image_format", "fallback_image_format"), &GLTFDocument::set_fallback_image_format);
	ClassRegistry::bind_method(D_METHOD("get_fallback_image_format"), &GLTFDocument::get_fallback_image_format);
	ClassRegistry::bind_method(D_METHOD("set_fallback_image_quality", "fallback_image_quality"), &GLTFDocument::set_fallback_image_quality);
	ClassRegistry::bind_method(D_METHOD("get_fallback_image_quality"), &GLTFDocument::get_fallback_image_quality);
	ClassRegistry::bind_method(D_METHOD("set_root_node_mode", "root_node_mode"), &GLTFDocument::set_root_node_mode);
	ClassRegistry::bind_method(D_METHOD("get_root_node_mode"), &GLTFDocument::get_root_node_mode);
	ClassRegistry::bind_method(D_METHOD("set_texture_map_mode", "texture_map_mode"), &GLTFDocument::set_texture_map_mode);
	ClassRegistry::bind_method(D_METHOD("get_texture_map_mode"), &GLTFDocument::get_texture_map_mode);
	ClassRegistry::bind_method(D_METHOD("set_visibility_mode", "visibility_mode"), &GLTFDocument::set_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("get_visibility_mode"), &GLTFDocument::get_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("append_from_file", "path", "state", "flags", "base_path"),
			&GLTFDocument::append_from_file, DEFVAL(0), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("append_from_buffer", "bytes", "base_path", "state", "flags"),
			&GLTFDocument::append_from_buffer, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("append_from_scene", "node", "state", "flags"),
			&GLTFDocument::append_from_scene, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("generate_scene", "state", "bake_fps", "trimming", "remove_immutable_tracks"),
			&GLTFDocument::generate_scene, DEFVAL(30), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("generate_buffer", "state"),
			&GLTFDocument::generate_buffer);
	ClassRegistry::bind_method(D_METHOD("write_to_filesystem", "state", "path"),
			&GLTFDocument::write_to_filesystem);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "image_format"), "set_image_format", "get_image_format");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lossy_quality"), "set_lossy_quality", "get_lossy_quality");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "fallback_image_format"), "set_fallback_image_format", "get_fallback_image_format");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fallback_image_quality"), "set_fallback_image_quality", "get_fallback_image_quality");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "root_node_mode"), "set_root_node_mode", "get_root_node_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_map_mode"), "set_texture_map_mode", "get_texture_map_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visibility_mode"), "set_visibility_mode", "get_visibility_mode");

	ClassRegistry::bind_static_method("GLTFDocument", D_METHOD("import_object_model_property", "state", "json_pointer"), &GLTFDocument::import_object_model_property);
	ClassRegistry::bind_static_method("GLTFDocument", D_METHOD("export_object_model_property", "state", "node_path", "orblit_node", "gltf_node_index"), &GLTFDocument::export_object_model_property);

	ClassRegistry::bind_static_method("GLTFDocument", D_METHOD("register_gltf_document_extension", "extension", "first_priority"),
			&GLTFDocument::register_gltf_document_extension, DEFVAL(false));
	ClassRegistry::bind_static_method("GLTFDocument", D_METHOD("unregister_gltf_document_extension", "extension"),
			&GLTFDocument::unregister_gltf_document_extension);
	ClassRegistry::bind_static_method("GLTFDocument", D_METHOD("get_supported_gltf_extensions"),
			&GLTFDocument::get_supported_gltf_extensions);
}

void GLTFDocument::_build_parent_hierarchy(Ref<GLTFState> in_state_arg) {
	// build the hierarchy
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); node_i++) {
		for (int j = 0; j < in_state_arg->nodes[node_i]->children.size(); j++) {
			GLTFNodeIndex child_i = in_state_arg->nodes[node_i]->children[j];
			RETURN_IF_BAD_INDEX(child_i, in_state_arg->nodes.size());
			if (in_state_arg->nodes.write[child_i]->parent != -1) {
				continue;
			}
			in_state_arg->nodes.write[child_i]->parent = node_i;
		}
	}
}

Vector<Ref<GLTFDocumentExtension>> GLTFDocument::all_document_extensions;
Mutex GLTFDocument::all_document_extensions_mutex;

void GLTFDocument::register_gltf_document_extension(Ref<GLTFDocumentExtension> in_extension, bool in_first_priority) {
	MutexLock lock(all_document_extensions_mutex);
	if (!all_document_extensions.has(in_extension)) {
		if (in_first_priority) {
			all_document_extensions.insert(0, in_extension);
		} else {
			all_document_extensions.push_back(in_extension);
		}
	}
}

void GLTFDocument::unregister_gltf_document_extension(Ref<GLTFDocumentExtension> in_extension) {
	MutexLock lock(all_document_extensions_mutex);
	all_document_extensions.erase(in_extension);
}

void GLTFDocument::unregister_all_gltf_document_extensions() {
	MutexLock lock(all_document_extensions_mutex);
	all_document_extensions.clear();
}

Vector<Ref<GLTFDocumentExtension>> GLTFDocument::get_all_gltf_document_extensions() {
	MutexLock lock(all_document_extensions_mutex);
	return all_document_extensions;
}

Vector<String> GLTFDocument::get_supported_gltf_extensions() {
	HashSet<String> set = get_supported_gltf_extensions_hashset();
	Vector<String> vec;
	for (const String &s : set) {
		vec.append(s);
	}
	vec.sort();
	return vec;
}

HashSet<String> GLTFDocument::get_supported_gltf_extensions_hashset() {
	HashSet<String> supported_extensions;
	// If the extension is supported directly in GLTFDocument, list it here.
	// Other built-in extensions are supported by GLTFDocumentExtension classes.
	supported_extensions.insert("ORBLIT_single_root");
	supported_extensions.insert("KHR_animation_pointer");
	supported_extensions.insert("KHR_lights_punctual");
	supported_extensions.insert("KHR_materials_emissive_strength");
	supported_extensions.insert("KHR_materials_pbrSpecularGlossiness");
	supported_extensions.insert("KHR_materials_unlit");
	supported_extensions.insert("KHR_node_visibility");
	supported_extensions.insert("KHR_texture_transform");
	for (Ref<GLTFDocumentExtension> ext : get_all_gltf_document_extensions()) {
		CONTINUE_IF(ext.is_null());
		Vector<String> ext_supported_extensions = ext->get_supported_extensions();
		for (int i = 0; i < ext_supported_extensions.size(); ++i) {
			supported_extensions.insert(ext_supported_extensions[i]);
		}
	}
	return supported_extensions;
}

PackedByteArray GLTFDocument::_serialize_glb_buffer(Ref<GLTFState> in_state_arg, Error *out_err) {
	Error err = _encode_buffer_glb(in_state_arg, "");
	if (out_err) {
		*out_err = err;
	}
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	String json_string = JSON::stringify(in_state_arg->json, "", true, true);

	constexpr uint64_t header_size = 12;
	constexpr uint64_t chunk_header_size = 8;
	constexpr uint32_t magic = 0x46546C67; // The byte sequence "glTF" as little-endian.
	constexpr uint32_t text_chunk_type = 0x4E4F534A; // The byte sequence "JSON" as little-endian.
	constexpr uint32_t binary_chunk_type = 0x004E4942; // The byte sequence "BIN\0" as little-endian.
	const CharString cs = json_string.utf8();
	const uint64_t text_data_length = cs.length();
	const uint64_t text_chunk_length = ((text_data_length + 3) & ~uint64_t(3));

	uint64_t total_file_length = header_size + chunk_header_size + text_chunk_length;
	RETURN_VALUE_IF(total_file_length > (uint64_t)UINT32_MAX, PackedByteArray());
	uint64_t binary_data_length = 0;
	if (in_state_arg->buffers.size() > 0) {
		binary_data_length = in_state_arg->buffers[0].size();
		const uint64_t file_length_with_buffer = total_file_length + chunk_header_size + binary_data_length;
		total_file_length = file_length_with_buffer;
	}
	RETURN_VALUE_IF_MSG(total_file_length > (uint64_t)UINT32_MAX, PackedByteArray(),
			"glTF: File size exceeds glTF Binary's maximum of 4 GiB. Cannot serialize as a single GLB in-memory buffer.");
	const uint32_t binary_chunk_length = binary_data_length;

	Ref<StreamPeerBuffer> buffer;
	buffer.instantiate();
	buffer->put_32(magic);
	buffer->put_32(in_state_arg->major_version); // version
	buffer->put_32((uint32_t)total_file_length); // length
	buffer->put_32((uint32_t)text_chunk_length);
	buffer->put_32(text_chunk_type);
	buffer->put_data((uint8_t *)&cs[0], text_data_length);
	for (uint64_t pad_i = text_data_length; pad_i < text_chunk_length; pad_i++) {
		buffer->put_8(' ');
	}
	if (binary_chunk_length) {
		buffer->put_32(binary_chunk_length);
		buffer->put_32(binary_chunk_type);
		buffer->put_data(in_state_arg->buffers[0].ptr(), binary_data_length);
	}
	return buffer->get_data_array();
}

Entity *GLTFDocument::_generate_scene_node_tree(Ref<GLTFState> in_state_arg) {
	// Generate the skeletons and skins (if any).
	HashMap<ObjectID, SkinSkeletonIndex> skeleton_map;
	Error err = SkinTool::_create_skeletons(in_state_arg->unique_names, in_state_arg->skins, in_state_arg->nodes,
			skeleton_map, in_state_arg->skeletons, in_state_arg->scene_nodes, _naming_version);
	RETURN_VALUE_IF_MSG(err != OK, nullptr, "glTF: Failed to create skeletons.");
	err = _create_skins(in_state_arg);
	RETURN_VALUE_IF_MSG(err != OK, nullptr, "glTF: Failed to create skins.");
	// Run pre-generate for each extension, in case an extension needs to do something before generating the scene.
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		err = ext->import_pre_generate(in_state_arg);
		CONTINUE_IF(err != OK);
	}
	// Generate the node tree.
	Entity *single_root;
	if (in_state_arg->extensions_used.has("ORBLIT_single_root")) {
		RETURN_VALUE_IF_MSG(in_state_arg->nodes.is_empty(), nullptr, "glTF: Single root file has no nodes. This glTF file is invalid.");
		if (_naming_version < 2) {
			_generate_scene_node_compat_4pt4(in_state_arg, 0, nullptr, nullptr);
		} else {
			_generate_scene_node(in_state_arg, 0, nullptr, nullptr);
		}
		single_root = in_state_arg->scene_nodes[0];
		if (single_root && single_root->get_owner() && single_root->get_owner() != single_root) {
			single_root = single_root->get_owner();
		}
	} else {
		single_root = heap_new(Entity3D);
		for (int32_t root_i = 0; root_i < in_state_arg->root_nodes.size(); root_i++) {
			if (_naming_version < 2) {
				_generate_scene_node_compat_4pt4(in_state_arg, in_state_arg->root_nodes[root_i], single_root, single_root);
			} else {
				_generate_scene_node(in_state_arg, in_state_arg->root_nodes[root_i], single_root, single_root);
			}
		}
	}
	// Assign the scene name and single root name to each other
	// if one is missing, or do nothing if both are already set.
	if (unlikely(in_state_arg->scene_name.is_empty())) {
		in_state_arg->scene_name = single_root->get_name();
	} else if (single_root->get_name() == StringName()) {
		if (_naming_version == 0) {
			single_root->set_name(in_state_arg->scene_name);
		} else {
			single_root->set_name(_gen_unique_name(in_state_arg, in_state_arg->scene_name));
		}
	}
	return single_root;
}

Error GLTFDocument::_parse_asset_header(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("asset")) {
		return ERR_PARSE_ERROR;
	}
	Dictionary asset = in_state_arg->json["asset"];
	if (!asset.has("version")) {
		return ERR_PARSE_ERROR;
	}
	String version = asset["version"];
	in_state_arg->major_version = version.get_slicec('.', 0).to_int();
	in_state_arg->minor_version = version.get_slicec('.', 1).to_int();
	if (asset.has("copyright")) {
		in_state_arg->copyright = asset["copyright"];
	}
	return OK;
}

Error GLTFDocument::_parse_gltf_state(Ref<GLTFState> in_state_arg, const String &in_search_path) {
	Error err;

	/* PARSE BUFFERS */
	err = _parse_buffers(in_state_arg, in_search_path);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE BUFFER VIEWS */
	err = _parse_buffer_views(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE ACCESSORS */
	err = _parse_accessors(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE EXTENSIONS */
	err = _parse_gltf_extensions(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE SCENE */
	err = _parse_scenes(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE NODES */
	err = _parse_nodes(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	if (!in_state_arg->discard_meshes_and_materials) {
		/* PARSE IMAGES */
		err = _parse_images(in_state_arg, in_search_path);

		RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

		/* PARSE TEXTURE SAMPLERS */
		err = _parse_texture_samplers(in_state_arg);

		RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

		/* PARSE TEXTURES */
		err = _parse_textures(in_state_arg);

		RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

		/* PARSE TEXTURES */
		err = _parse_materials(in_state_arg);

		RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	}

	/* PARSE SKINS */
	err = _parse_skins(in_state_arg);

	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* DETERMINE SKELETONS */
	if (in_state_arg->get_import_as_skeleton_bones()) {
		err = SkinTool::_determine_skeletons(in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeletons, in_state_arg->root_nodes, true);
	} else {
		err = SkinTool::_determine_skeletons(in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeletons, Vector<GLTFNodeIndex>(), _naming_version < 2);
	}
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* ASSIGN SCENE NODE NAMES */
	// This must be run AFTER determining skeletons, and BEFORE parsing animations.
	_assign_node_names(in_state_arg);

	/* PARSE MESHES (we have enough info now) */
	err = _parse_meshes(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE LIGHTS */
	err = _parse_lights(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE CAMERAS */
	err = _parse_cameras(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	/* PARSE ANIMATIONS */
	err = GLTFAnimationImport::parse(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);

	return OK;
}

PackedByteArray GLTFDocument::generate_buffer(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), PackedByteArray());
	// For buffers, set the state filename to an empty string, but
	// don't touch the base path, in case the user set it manually.
	in_state_arg->filename = "";
	Error err = _serialize(in_state_arg);
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	PackedByteArray bytes = _serialize_glb_buffer(in_state_arg, &err);
	return bytes;
}

Error GLTFDocument::write_to_filesystem(Ref<GLTFState> in_state_arg, const String &in_path) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	in_state_arg->set_base_path(in_path.get_base_dir());
	in_state_arg->filename = in_path.get_file();
	RETURN_IF_ERROR(_serialize(in_state_arg));
	Error err = _serialize_file(in_state_arg, in_path);
	if (err != OK) {
		return Error::FAILED;
	}
	return OK;
}

Entity *GLTFDocument::generate_scene(Ref<GLTFState> in_state_arg, float in_bake_fps, bool in_trimming, bool in_remove_immutable_tracks) {
	RETURN_VALUE_IF(in_state_arg.is_null(), nullptr);
	// The glTF file must have nodes, and have some marked as root nodes, in order to generate a scene.
	if (in_state_arg->nodes.is_empty()) {
		PRINT_WARNING("glTF: This glTF file has no nodes, the generated Orblit scene will be empty.");
	}
	// Now that we know that we have glTF nodes, we can begin generating a scene from the parsed glTF data.
	Error err = OK;
	in_state_arg->set_bake_fps(in_bake_fps);
	Entity *orblit_root_node = _generate_scene_node_tree(in_state_arg);
	RETURN_VALUE_IF_NULL(orblit_root_node, nullptr);
	_process_mesh_instances(in_state_arg, orblit_root_node);
	if (in_state_arg->get_create_animations() && in_state_arg->animations.size()) {
		AnimationPlayer *anim_player = heap_new(AnimationPlayer);
		orblit_root_node->add_child(anim_player, true);
		anim_player->set_owner(orblit_root_node);
		for (int i = 0; i < in_state_arg->animations.size(); i++) {
			GLTFAnimationImport::add_to_player(in_state_arg, anim_player, i, { in_trimming, in_remove_immutable_tracks });
		}
	}
	for (KeyValue<GLTFNodeIndex, Entity *> E : in_state_arg->scene_nodes) {
		CONTINUE_IF(!E.value);
		for (Ref<GLTFDocumentExtension> ext : document_extensions) {
			CONTINUE_IF(ext.is_null());
			Dictionary node_json;
			if (in_state_arg->json.has("nodes")) {
				Array nodes = in_state_arg->json["nodes"];
				if (0 <= E.key && E.key < nodes.size()) {
					node_json = nodes[E.key];
				}
			}
			Ref<GLTFNode> gltf_node = in_state_arg->nodes[E.key];
			err = ext->import_node(in_state_arg, gltf_node, node_json, E.value);
			CONTINUE_IF(err != OK);
		}
	}
	ImporterMeshInstance3D *root_importer_mesh = Object::cast_to<ImporterMeshInstance3D>(orblit_root_node);
	if (unlikely(root_importer_mesh)) {
		orblit_root_node = GLTFDocumentExtensionConvertImporterMesh::convert_importer_mesh_instance_3d(root_importer_mesh);
		heap_delete(root_importer_mesh);
	}
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		err = ext->import_post(in_state_arg, orblit_root_node);
		CONTINUE_IF(err != OK);
	}
	RETURN_VALUE_IF_NULL(orblit_root_node, nullptr);
	return orblit_root_node;
}

Error GLTFDocument::append_from_scene(Entity *in_node_arg, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg) {
	RETURN_VALUE_IF_NULL(in_node_arg, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	in_state_arg->use_named_skin_binds = in_flags_arg & ImportFlags::IMPORT_FLAG_USE_NAMED_SKIN_BINDS;
	in_state_arg->discard_meshes_and_materials = in_flags_arg & ImportFlags::IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS;
	in_state_arg->force_generate_tangents = in_flags_arg & ImportFlags::IMPORT_FLAG_GENERATE_TANGENT_ARRAYS;
	in_state_arg->force_disable_compression = in_flags_arg & ImportFlags::IMPORT_FLAG_FORCE_DISABLE_MESH_COMPRESSION;
	if (!in_state_arg->buffers.size()) {
		in_state_arg->buffers.push_back(Vector<uint8_t>());
	}
	// Perform export preflight for document extensions. Only extensions that
	// return OK will be used for the rest of the export steps.
	document_extensions.clear();
	for (Ref<GLTFDocumentExtension> ext : get_all_gltf_document_extensions()) {
		CONTINUE_IF(ext.is_null());
		Ref<GLTFDocumentExtension> ext_dup = ext;
		if (ClassRegistry::is_class_exposed(ext->get_class_name())) {
			ext_dup = ext->duplicate();
		}
		Error err = ext_dup->export_preflight(in_state_arg, in_node_arg);
		if (err == OK) {
			document_extensions.push_back(ext_dup);
		}
	}
	// Add the root node(s) and their descendants to the state.
	if (_root_node_mode == RootNodeMode::ROOT_NODE_MODE_MULTI_ROOT) {
		const int child_count = in_node_arg->get_child_count();
		for (int i = 0; i < child_count; i++) {
			_convert_scene_node(in_state_arg, in_node_arg->get_child(i), -1, -1);
		}
		in_state_arg->scene_name = in_node_arg->get_name();
	} else {
		if (_root_node_mode == RootNodeMode::ROOT_NODE_MODE_SINGLE_ROOT) {
			in_state_arg->extensions_used.append("ORBLIT_single_root");
		}
		_convert_scene_node(in_state_arg, in_node_arg, -1, -1);
	}
	// Run post-convert for each extension, in case an extension needs to do something after converting the scene.
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		Error err = ext->export_post_convert(in_state_arg, in_node_arg);
		CONTINUE_IF(err != OK);
	}
	return OK;
}

Error GLTFDocument::append_from_buffer(const PackedByteArray &in_bytes_arg, const String &in_base_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	// TODO Add missing texture and missing .bin file paths to out_missing_deps 2021-09-10 fire
	Error err = FAILED;
	in_state_arg->use_named_skin_binds = in_flags_arg & ImportFlags::IMPORT_FLAG_USE_NAMED_SKIN_BINDS;
	in_state_arg->discard_meshes_and_materials = in_flags_arg & ImportFlags::IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS;
	in_state_arg->force_generate_tangents = in_flags_arg & ImportFlags::IMPORT_FLAG_GENERATE_TANGENT_ARRAYS;
	in_state_arg->force_disable_compression = in_flags_arg & ImportFlags::IMPORT_FLAG_FORCE_DISABLE_MESH_COMPRESSION;

	Ref<FileAccessMemory> file_access;
	file_access.instantiate();
	file_access->open_custom(in_bytes_arg.ptr(), in_bytes_arg.size());
	in_state_arg->set_base_path(in_base_path.get_base_dir());
	err = _parse(in_state_arg, in_state_arg->base_path, file_access);
	RETURN_VALUE_IF(err != OK, err);
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		err = ext->import_post_parse(in_state_arg);
		RETURN_VALUE_IF(err != OK, err);
	}
	return OK;
}

Error GLTFDocument::append_from_file(const String &in_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg, const String &in_base_path) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	// TODO Add missing texture and missing .bin file paths to out_missing_deps 2021-09-10 fire
	in_state_arg->set_filename(in_path.get_file().get_basename());
	in_state_arg->use_named_skin_binds = in_flags_arg & ImportFlags::IMPORT_FLAG_USE_NAMED_SKIN_BINDS;
	in_state_arg->discard_meshes_and_materials = in_flags_arg & ImportFlags::IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS;
	in_state_arg->force_generate_tangents = in_flags_arg & ImportFlags::IMPORT_FLAG_GENERATE_TANGENT_ARRAYS;
	in_state_arg->force_disable_compression = in_flags_arg & ImportFlags::IMPORT_FLAG_FORCE_DISABLE_MESH_COMPRESSION;

	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	RETURN_VALUE_IF_MSG(err != OK, err, vformat(R"(Can't open file at path "%s")", in_path));
	RETURN_VALUE_IF(file.is_null(), ERR_FILE_CANT_OPEN);
	String base_path = in_base_path;
	if (base_path.is_empty()) {
		base_path = in_path.get_base_dir();
	}
	in_state_arg->set_base_path(base_path);
	err = _parse(in_state_arg, base_path, file);
	RETURN_VALUE_IF(err != OK, err);
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		err = ext->import_post_parse(in_state_arg);
		RETURN_VALUE_IF(err != OK, err);
	}
	return OK;
}

Error GLTFDocument::_parse_gltf_extensions(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	if (in_state_arg->json.has("extensionsUsed")) {
		Vector<String> ext_array = in_state_arg->json["extensionsUsed"];
		in_state_arg->extensions_used = ext_array;
	}
	if (in_state_arg->json.has("extensionsRequired")) {
		Vector<String> ext_array = in_state_arg->json["extensionsRequired"];
		in_state_arg->extensions_required = ext_array;
	}
	HashSet<String> supported_extensions = get_supported_gltf_extensions_hashset();
	Error ret = OK;
	for (int i = 0; i < in_state_arg->extensions_required.size(); i++) {
		if (!supported_extensions.has(in_state_arg->extensions_required[i])) {
			PRINT_ERROR("glTF: Can't import file '" + in_state_arg->filename + "', required extension '" + String(in_state_arg->extensions_required[i]) + "' is not supported. Are you missing a GLTFDocumentExtension plugin?");
			ret = ERR_UNAVAILABLE;
		}
	}
	return ret;
}

void GLTFDocument::set_root_node_mode(GLTFDocument::RootNodeMode in_root_node_mode) {
	_root_node_mode = in_root_node_mode;
}

GLTFDocument::RootNodeMode GLTFDocument::get_root_node_mode() const {
	return _root_node_mode;
}

void GLTFDocument::set_texture_map_mode(GLTFDocument::TextureMapMode in_texture_map_mode) {
	_texture_map_mode = in_texture_map_mode;
}

void GLTFDocument::set_visibility_mode(VisibilityMode in_visibility_mode) {
	_visibility_mode = in_visibility_mode;
}

GLTFDocument::VisibilityMode GLTFDocument::get_visibility_mode() const {
	return _visibility_mode;
}

String GLTFDocument::_gen_unique_name_static(HashSet<String> &out_unique_names, const String &in_name_arg) {
	const String s_name = in_name_arg.validate_node_name();

	String u_name;
	int index = 1;
	while (true) {
		u_name = s_name;

		if (index > 1) {
			u_name += itos(index);
		}
		if (!out_unique_names.has(u_name)) {
			break;
		}
		index++;
	}

	out_unique_names.insert(u_name);

	return u_name;
}
