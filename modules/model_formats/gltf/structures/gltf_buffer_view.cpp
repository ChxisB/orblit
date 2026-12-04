/**************************************************************************/
/*  gltf_buffer_view.cpp                                                  */

#include "gltf_buffer_view.h"

#include "../gltf_state.h"

#include "core/object/class_registry.h"

void GLTFBufferView::register_members() {
	ClassRegistry::bind_method(D_METHOD("load_buffer_view_data", "state"), &GLTFBufferView::load_buffer_view_data);

	ClassRegistry::bind_static_method("GLTFBufferView", D_METHOD("from_dictionary", "dictionary"), &GLTFBufferView::from_dictionary);
	ClassRegistry::bind_method(D_METHOD("to_dictionary"), &GLTFBufferView::to_dictionary);

	ClassRegistry::bind_method(D_METHOD("get_buffer"), &GLTFBufferView::get_buffer);
	ClassRegistry::bind_method(D_METHOD("set_buffer", "buffer"), &GLTFBufferView::set_buffer);
	ClassRegistry::bind_method(D_METHOD("get_byte_offset"), &GLTFBufferView::get_byte_offset);
	ClassRegistry::bind_method(D_METHOD("set_byte_offset", "byte_offset"), &GLTFBufferView::set_byte_offset);
	ClassRegistry::bind_method(D_METHOD("get_byte_length"), &GLTFBufferView::get_byte_length);
	ClassRegistry::bind_method(D_METHOD("set_byte_length", "byte_length"), &GLTFBufferView::set_byte_length);
	ClassRegistry::bind_method(D_METHOD("get_byte_stride"), &GLTFBufferView::get_byte_stride);
	ClassRegistry::bind_method(D_METHOD("set_byte_stride", "byte_stride"), &GLTFBufferView::set_byte_stride);
	ClassRegistry::bind_method(D_METHOD("get_indices"), &GLTFBufferView::get_indices);
	ClassRegistry::bind_method(D_METHOD("set_indices", "indices"), &GLTFBufferView::set_indices);
	ClassRegistry::bind_method(D_METHOD("get_vertex_attributes"), &GLTFBufferView::get_vertex_attributes);
	ClassRegistry::bind_method(D_METHOD("set_vertex_attributes", "is_attributes"), &GLTFBufferView::set_vertex_attributes);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "buffer"), "set_buffer", "get_buffer"); // GLTFBufferIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "byte_offset"), "set_byte_offset", "get_byte_offset"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "byte_length"), "set_byte_length", "get_byte_length"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "byte_stride"), "set_byte_stride", "get_byte_stride"); // int
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "indices"), "set_indices", "get_indices"); // bool
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "vertex_attributes"), "set_vertex_attributes", "get_vertex_attributes"); // bool
}

GLTFBufferIndex GLTFBufferView::get_buffer() const {
	return buffer;
}

void GLTFBufferView::set_buffer(GLTFBufferIndex in_buffer_arg) {
	buffer = in_buffer_arg;
}

int64_t GLTFBufferView::get_byte_offset() const {
	return byte_offset;
}

void GLTFBufferView::set_byte_offset(int64_t in_byte_offset) {
	byte_offset = in_byte_offset;
}

int64_t GLTFBufferView::get_byte_length() const {
	return byte_length;
}

void GLTFBufferView::set_byte_length(int64_t in_byte_length) {
	byte_length = in_byte_length;
}

int64_t GLTFBufferView::get_byte_stride() const {
	return byte_stride;
}

void GLTFBufferView::set_byte_stride(int64_t in_byte_stride) {
	byte_stride = in_byte_stride;
}

bool GLTFBufferView::get_indices() const {
	return indices;
}

void GLTFBufferView::set_indices(bool in_indices_arg) {
	indices = in_indices_arg;
}

bool GLTFBufferView::get_vertex_attributes() const {
	return vertex_attributes;
}

void GLTFBufferView::set_vertex_attributes(bool in_attributes) {
	vertex_attributes = in_attributes;
}

Vector<uint8_t> GLTFBufferView::load_buffer_view_data(const Ref<GLTFState> in_gltf_state) const {
	RETURN_VALUE_IF(in_gltf_state.is_null(), Vector<uint8_t>());
	const Vector<PackedByteArray> &buffers = in_gltf_state->get_buffers();
	RETURN_VALUE_IF_BAD_INDEX(buffer, buffers.size(), Vector<uint8_t>());
	const PackedByteArray &buffer_data = buffers[buffer];
	const int64_t byte_end = byte_offset + byte_length;
	// Note that for buffer views with a byte stride, the parts of this data which get used may
	// only be determined in combination with the accessors that reference this buffer view.
	return buffer_data.slice(byte_offset, byte_end);
}

GLTFBufferViewIndex GLTFBufferView::write_new_buffer_view_into_state(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_input_data, const int64_t in_alignment, const ArrayBufferTarget in_target, const int64_t in_byte_stride, const GLTFBufferIndex in_buffer_index, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_buffer_index < 0, -1, "Buffer index must be greater than or equal to zero.");
	const bool target_is_indices = in_target == ArrayBufferTarget::TARGET_ELEMENT_ARRAY_BUFFER;
	const bool target_is_vertex_attributes = in_target == ArrayBufferTarget::TARGET_ARRAY_BUFFER;
	if (target_is_vertex_attributes) {
		RETURN_VALUE_IF_MSG(in_byte_stride < 4 || in_byte_stride % 4 != 0, -1, "glTF export: Vertex attributes using TARGET_ARRAY_BUFFER must have a byte stride that is a multiple of 4 as required by section 3.6.2.4 of the glTF specification.");
	}
	// Check for duplicate buffer views before adding a new one.
	Vector<Ref<GLTFBufferView>> state_buffer_views = in_gltf_state->get_buffer_views();
	const int buffer_view_index = state_buffer_views.size();
	if (in_deduplicate) {
		for (int i = 0; i < buffer_view_index; i++) {
			const Ref<GLTFBufferView> &existing_buffer_view = state_buffer_views[i];
			if (existing_buffer_view->get_byte_offset() % in_alignment == 0 &&
					existing_buffer_view->get_byte_length() == in_input_data.size() &&
					existing_buffer_view->get_byte_stride() == in_byte_stride &&
					existing_buffer_view->get_indices() == target_is_indices &&
					existing_buffer_view->get_vertex_attributes() == target_is_vertex_attributes) {
				if (existing_buffer_view->load_buffer_view_data(in_gltf_state) == in_input_data) {
					// Duplicate found, return the index of the existing buffer view.
					return i;
				}
			}
		}
	}
	// Write the data into the buffer at the specified index.
	Vector<PackedByteArray> state_buffers = in_gltf_state->get_buffers();
	if (state_buffers.size() <= in_buffer_index) {
		state_buffers.resize(in_buffer_index + 1);
	}
	PackedByteArray state_buffer = state_buffers[in_buffer_index];
	const int64_t input_data_size = in_input_data.size();
	// This is used by accessors. The byte offset of an accessor MUST be a multiple of the accessor's component size.
	// https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#data-alignment
	int64_t byte_offset = state_buffer.size();
	int64_t padding_bytes = 0;
	if (byte_offset % in_alignment != 0) {
		padding_bytes = in_alignment - (byte_offset % in_alignment);
		byte_offset += padding_bytes;
	}
	state_buffer.resize(byte_offset + input_data_size);
	if (padding_bytes > 0) {
		memset(state_buffer.ptrw() + (byte_offset - padding_bytes), 0, padding_bytes);
	}
	uint8_t *buffer_ptr = state_buffer.ptrw();
	memcpy(buffer_ptr + byte_offset, in_input_data.ptr(), input_data_size);
	state_buffers.set(in_buffer_index, state_buffer);
	in_gltf_state->set_buffers(state_buffers);
	// Create a new GLTFBufferView that references the new buffer.
	Ref<GLTFBufferView> buffer_view;
	buffer_view.instantiate();
	buffer_view->set_buffer(in_buffer_index);
	buffer_view->set_byte_offset(byte_offset);
	buffer_view->set_byte_length(input_data_size);
	buffer_view->set_byte_stride(in_byte_stride);
	buffer_view->set_indices(target_is_indices);
	buffer_view->set_vertex_attributes(target_is_vertex_attributes);
	// Add the new buffer view to the state.
	state_buffer_views.append(buffer_view);
	in_gltf_state->set_buffer_views(state_buffer_views);
	return buffer_view_index;
}

Ref<GLTFBufferView> GLTFBufferView::from_dictionary(const Dictionary &in_dict_arg) {
	// See https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/schema/bufferView.schema.json
	Ref<GLTFBufferView> buffer_view;
	buffer_view.instantiate();
	if (in_dict_arg.has("buffer")) {
		buffer_view->set_buffer(in_dict_arg["buffer"]);
	}
	if (in_dict_arg.has("byteLength")) {
		buffer_view->set_byte_length(in_dict_arg["byteLength"]);
	}
	if (in_dict_arg.has("byteOffset")) {
		buffer_view->set_byte_offset(in_dict_arg["byteOffset"]);
	}
	if (in_dict_arg.has("byteStride")) {
		buffer_view->byte_stride = in_dict_arg["byteStride"];
		if (buffer_view->byte_stride < 4 || buffer_view->byte_stride > 252 || buffer_view->byte_stride % 4 != 0) {
			PRINT_ERROR("glTF import: Invalid byte stride " + itos(buffer_view->byte_stride) + " for buffer view. If defined, byte stride must be a multiple of 4 and between 4 and 252.");
		}
	}
	if (in_dict_arg.has("target")) {
		const int target = in_dict_arg["target"];
		buffer_view->indices = target == ArrayBufferTarget::TARGET_ELEMENT_ARRAY_BUFFER;
		buffer_view->vertex_attributes = target == ArrayBufferTarget::TARGET_ARRAY_BUFFER;
	}
	return buffer_view;
}

Dictionary GLTFBufferView::to_dictionary() const {
	Dictionary dict;
	RETURN_VALUE_IF_MSG(buffer == -1, dict, "Buffer index must be set to a valid buffer before converting to Dictionary.");
	dict["buffer"] = buffer;
	dict["byteLength"] = byte_length;
	if (byte_offset != 0) {
		dict["byteOffset"] = byte_offset;
	}
	if (byte_stride != -1) {
		dict["byteStride"] = byte_stride;
	}
	if (indices) {
		dict["target"] = ArrayBufferTarget::TARGET_ELEMENT_ARRAY_BUFFER;
	} else if (vertex_attributes) {
		dict["target"] = ArrayBufferTarget::TARGET_ARRAY_BUFFER;
	}
	return dict;
}
