/**************************************************************************/
/*  gltf_document.cpp                                                     */

#include "gltf_document.h"

#include "extensions/gltf_document_extension_convert_importer_mesh.h"
#include "extensions/gltf_spec_gloss.h"
#include "gltf_animation_export.h"
#include "gltf_animation_import.h"
#include "gltf_object_model.h"
#include "gltf_state.h"
#include "gltf_template_convert.h"
#include "skin_tool.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"
#include "core/io/json.h"
#include "core/io/stream_peer.h"
#include "core/object/class_registry.h"
#include "core/object/object_id.h"
#include "core/version.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/spatial/skin.h"
#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"

#include "modules/modules_enabled.gen.h" // For csg, gridmap.

#ifdef MODULE_CSG_ENABLED
#include "modules/world/csg/csg_shape.h"
#endif
#ifdef MODULE_GRIDMAP_ENABLED
#include "modules/world/gridmap/grid_map.h"
#endif

Error GLTFDocument::_serialize(Ref<GLTFState> in_state_arg) {
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		Error err = ext->export_preserialize(in_state_arg);
		CONTINUE_IF(err != OK);
	}
	_convert_mesh_instances(in_state_arg);

	// Each step indexes into what earlier ones wrote, so the order is fixed.
	static constexpr StateStep STEPS[] = {
		&GLTFDocument::_serialize_cameras,
		&GLTFDocument::_serialize_skins,
		&GLTFDocument::_serialize_meshes,
		&GLTFDocument::_serialize_materials,
		&GLTFDocument::_serialize_texture_samplers,
		&GLTFDocument::_serialize_animations,
		&GLTFDocument::_serialize_images,
		&GLTFDocument::_serialize_textures,
		&GLTFDocument::_serialize_nodes,
		&GLTFDocument::_serialize_scenes,
		&GLTFDocument::_serialize_lights,
		&GLTFDocument::_serialize_gltf_extensions,
		&GLTFDocument::_serialize_asset_header,
		// The accessor and view tables are written once every step has added to them.
		&GLTFDocument::_encode_accessors,
		&GLTFDocument::_encode_buffer_views,
	};
	for (const StateStep step : STEPS) {
		if ((this->*step)(in_state_arg) != OK) {
			return Error::FAILED;
		}
	}

	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->export_post(in_state_arg);
		RETURN_VALUE_IF(err != OK, err);
	}
	return OK;
}

// The animation code lives in its own classes. These two fit it into the step tables.
Error GLTFDocument::_serialize_animations(Ref<GLTFState> in_state_arg) {
	return GLTFAnimationExport::serialize(in_state_arg);
}

Error GLTFDocument::_parse_animations(Ref<GLTFState> in_state_arg) {
	return GLTFAnimationImport::parse(in_state_arg);
}

// The extension lists are written sorted, and left out of the file when empty.
static void _write_gltf_extension_list(Dictionary &io_json, const char *in_key, Vector<String> in_names) {
	if (!in_names.is_empty()) {
		in_names.sort();
		io_json[in_key] = in_names;
	}
}

Error GLTFDocument::_serialize_gltf_extensions(Ref<GLTFState> in_state_arg) {
	Vector<String> used = in_state_arg->extensions_used;
	Vector<String> required = in_state_arg->extensions_required;
	if (!in_state_arg->lights.is_empty()) {
		used.push_back("KHR_lights_punctual");
	}
	if (in_state_arg->use_khr_texture_transform) {
		used.push_back("KHR_texture_transform");
		required.push_back("KHR_texture_transform");
	}
	_write_gltf_extension_list(in_state_arg->json, "extensionsUsed", used);
	_write_gltf_extension_list(in_state_arg->json, "extensionsRequired", required);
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

Vector<uint8_t> GLTFDocument::_parse_base64_uri(const String &in_uri) {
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

// A GLB file is a 12 byte header, a JSON chunk and an optional binary chunk.
// Each chunk starts with its own 8 byte header and is aligned to 4 bytes.
static constexpr uint64_t GLTF_GLB_HEADER_SIZE = 12;
static constexpr uint64_t GLTF_GLB_CHUNK_HEADER_SIZE = 8;
static constexpr uint32_t GLTF_GLB_MAGIC = 0x46546C67; // "glTF" read as little-endian.
static constexpr uint32_t GLTF_GLB_JSON_CHUNK = 0x4E4F534A; // "JSON"
static constexpr uint32_t GLTF_GLB_BINARY_CHUNK = 0x004E4942; // "BIN" and a zero byte.

static uint64_t _gltf_glb_aligned(uint64_t in_length) {
	return (in_length + 3) & ~uint64_t(3);
}

// The JSON of a GLB file as the bytes to write, with its length once padded.
struct GLTFGlbJson {
	CharString text;
	uint64_t padded_length = 0;

	explicit GLTFGlbJson(const Dictionary &in_json) :
			text(JSON::stringify(in_json, "", true, true).utf8()),
			padded_length(_gltf_glb_aligned(text.length())) {}

	uint64_t end_offset() const { return GLTF_GLB_HEADER_SIZE + GLTF_GLB_CHUNK_HEADER_SIZE + padded_length; }
};

Error GLTFDocument::_serialize_file(Ref<GLTFState> in_state_arg, const String in_path) {
	if (in_path.to_lower().ends_with("glb")) {
		return _write_glb_file(in_state_arg, in_path);
	}
	return _write_gltf_file(in_state_arg, in_path);
}

Error GLTFDocument::_write_gltf_file(Ref<GLTFState> in_state_arg, const String &in_path) {
	Error err = _encode_buffer_bins(in_state_arg, in_path);
	RETURN_VALUE_IF(err != OK, err);
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF(file.is_null(), FAILED);
	file->store_string(JSON::stringify(in_state_arg->json, "", true, true));
	return err;
}

Error GLTFDocument::_write_glb_file(Ref<GLTFState> in_state_arg, const String &in_path) {
	Error err = _encode_buffer_glb(in_state_arg, in_path);
	RETURN_VALUE_IF(err != OK, err);
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF(file.is_null(), FAILED);

	GLTFGlbJson json(in_state_arg->json);
	uint64_t total_file_length = json.end_offset();
	uint64_t binary_length = 0;
	if (!in_state_arg->buffers.is_empty()) {
		binary_length = in_state_arg->buffers[0].size();
		const uint64_t length_with_binary = total_file_length + GLTF_GLB_CHUNK_HEADER_SIZE + _gltf_glb_aligned(binary_length);
		// A buffer that would take the file past 4 GiB goes into a file of its own instead.
		if (unlikely(length_with_binary > (uint64_t)UINT32_MAX)) {
			err = _encode_buffer_bins(in_state_arg, in_path);
			RETURN_VALUE_IF(err != OK, err);
			// The JSON names that file now, so it has to be built again.
			json = GLTFGlbJson(in_state_arg->json);
			total_file_length = json.end_offset();
			binary_length = 0;
		} else {
			total_file_length = length_with_binary;
		}
	}
	RETURN_VALUE_IF_MSG(total_file_length > (uint64_t)UINT32_MAX, ERR_CANT_CREATE,
			"glTF: File size exceeds glTF Binary's maximum of 4 GiB. Cannot serialize as a GLB file.");

	file->store_32(GLTF_GLB_MAGIC);
	file->store_32(in_state_arg->major_version);
	file->store_32((uint32_t)total_file_length);
	file->store_32((uint32_t)json.padded_length);
	file->store_32(GLTF_GLB_JSON_CHUNK);
	file->store_buffer((const uint8_t *)json.text.get_data(), json.text.length());
	for (uint64_t at = json.text.length(); at < json.padded_length; at++) {
		file->store_8(' ');
	}
	if (binary_length > 0) {
		const uint64_t padded_length = _gltf_glb_aligned(binary_length);
		file->store_32((uint32_t)padded_length);
		file->store_32(GLTF_GLB_BINARY_CHUNK);
		file->store_buffer(in_state_arg->buffers[0].ptr(), binary_length);
		for (uint64_t at = binary_length; at < padded_length; at++) {
			file->store_8(0);
		}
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

Vector<Ref<GLTFDocumentExtension>> GLTFDocument::all_document_extensions;
Mutex GLTFDocument::all_document_extensions_mutex;

void GLTFDocument::register_gltf_document_extension(Ref<GLTFDocumentExtension> in_extension, bool in_first_priority) {
	MutexLock lock(all_document_extensions_mutex);
	if (all_document_extensions.has(in_extension)) {
		return;
	}
	// Extensions run in list order, so a first priority one goes to the front.
	all_document_extensions.insert(in_first_priority ? 0 : all_document_extensions.size(), in_extension);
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

// What GLTFDocument handles itself. GLTFDocumentExtension classes add their own.
static const char *const GLTF_CORE_EXTENSIONS[] = {
	"ORBLIT_single_root",
	"KHR_animation_pointer",
	"KHR_lights_punctual",
	"KHR_materials_emissive_strength",
	"KHR_materials_pbrSpecularGlossiness",
	"KHR_materials_unlit",
	"KHR_node_visibility",
	"KHR_texture_transform",
};

Vector<String> GLTFDocument::get_supported_gltf_extensions() {
	Vector<String> names;
	for (const String &name : get_supported_gltf_extensions_hashset()) {
		names.append(name);
	}
	names.sort();
	return names;
}

HashSet<String> GLTFDocument::get_supported_gltf_extensions_hashset() {
	HashSet<String> names;
	for (const char *name : GLTF_CORE_EXTENSIONS) {
		names.insert(name);
	}
	for (const Ref<GLTFDocumentExtension> &ext : get_all_gltf_document_extensions()) {
		CONTINUE_IF(ext.is_null());
		for (const String &name : ext->get_supported_extensions()) {
			names.insert(name);
		}
	}
	return names;
}

PackedByteArray GLTFDocument::_serialize_glb_buffer(Ref<GLTFState> in_state_arg, Error *out_err) {
	const Error err = _encode_buffer_glb(in_state_arg, "");
	if (out_err) {
		*out_err = err;
	}
	RETURN_VALUE_IF(err != OK, PackedByteArray());

	const GLTFGlbJson json(in_state_arg->json);
	uint64_t total_file_length = json.end_offset();
	RETURN_VALUE_IF(total_file_length > (uint64_t)UINT32_MAX, PackedByteArray());
	// In memory the binary chunk is not padded, unlike in a file written to disk.
	uint64_t binary_length = 0;
	if (!in_state_arg->buffers.is_empty()) {
		binary_length = in_state_arg->buffers[0].size();
		total_file_length += GLTF_GLB_CHUNK_HEADER_SIZE + binary_length;
	}
	RETURN_VALUE_IF_MSG(total_file_length > (uint64_t)UINT32_MAX, PackedByteArray(),
			"glTF: File size exceeds glTF Binary's maximum of 4 GiB. Cannot serialize as a single GLB in-memory buffer.");

	Ref<StreamPeerBuffer> buffer;
	buffer.instantiate();
	buffer->put_32(GLTF_GLB_MAGIC);
	buffer->put_32(in_state_arg->major_version);
	buffer->put_32((uint32_t)total_file_length);
	buffer->put_32((uint32_t)json.padded_length);
	buffer->put_32(GLTF_GLB_JSON_CHUNK);
	buffer->put_data((const uint8_t *)json.text.get_data(), json.text.length());
	for (uint64_t at = json.text.length(); at < json.padded_length; at++) {
		buffer->put_8(' ');
	}
	if (binary_length > 0) {
		buffer->put_32((uint32_t)binary_length);
		buffer->put_32(GLTF_GLB_BINARY_CHUNK);
		buffer->put_data(in_state_arg->buffers[0].ptr(), binary_length);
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

Error GLTFDocument::_run_parse_steps(Ref<GLTFState> in_state_arg, Span<StateStep> in_steps) {
	for (const StateStep step : in_steps) {
		const Error err = (this->*step)(in_state_arg);
		RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	}
	return OK;
}

// Everything that only matters when meshes and materials are kept.
Error GLTFDocument::_parse_appearance(Ref<GLTFState> in_state_arg, const String &in_search_path) {
	const Error err = _parse_images(in_state_arg, in_search_path);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	static constexpr StateStep STEPS[] = {
		&GLTFDocument::_parse_texture_samplers,
		&GLTFDocument::_parse_textures,
		&GLTFDocument::_parse_materials,
	};
	return _run_parse_steps(in_state_arg, STEPS);
}

Error GLTFDocument::_determine_skeletons(Ref<GLTFState> in_state_arg) {
	// Importing as skeleton bones puts everything under the scene roots into one skeleton.
	if (in_state_arg->get_import_as_skeleton_bones()) {
		return SkinTool::_determine_skeletons(in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeletons, in_state_arg->root_nodes, true);
	}
	return SkinTool::_determine_skeletons(in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeletons, Vector<GLTFNodeIndex>(), _naming_version < 2);
}

Error GLTFDocument::_parse_gltf_state(Ref<GLTFState> in_state_arg, const String &in_search_path) {
	// Each step reads what the ones before it filled in.
	Error err = _parse_buffers(in_state_arg, in_search_path);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	static constexpr StateStep LAYOUT_STEPS[] = {
		&GLTFDocument::_parse_buffer_views,
		&GLTFDocument::_parse_accessors,
		&GLTFDocument::_parse_gltf_extensions,
		&GLTFDocument::_parse_scenes,
		&GLTFDocument::_parse_nodes,
	};
	err = _run_parse_steps(in_state_arg, LAYOUT_STEPS);
	if (err != OK) {
		return err;
	}

	if (!in_state_arg->discard_meshes_and_materials) {
		err = _parse_appearance(in_state_arg, in_search_path);
		if (err != OK) {
			return err;
		}
	}

	static constexpr StateStep SKIN_STEPS[] = { &GLTFDocument::_parse_skins, &GLTFDocument::_determine_skeletons };
	err = _run_parse_steps(in_state_arg, SKIN_STEPS);
	if (err != OK) {
		return err;
	}

	// Node names depend on the skeletons found above, and animation tracks depend on the names.
	_assign_node_names(in_state_arg);
	static constexpr StateStep CONTENT_STEPS[] = {
		&GLTFDocument::_parse_meshes,
		&GLTFDocument::_parse_lights,
		&GLTFDocument::_parse_cameras,
		&GLTFDocument::_parse_animations,
	};
	return _run_parse_steps(in_state_arg, CONTENT_STEPS);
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
