/**************************************************************************/
/*  gltf_buffer_view.h                                                    */

#pragma once

#include "../gltf_defines.h"

#include "core/io/resource.h"

class GLTFBufferView : public Resource {
	ORBLIT_CLASS(GLTFBufferView, Resource);
	friend class GLTFDocument;

public:
	// When a buffer view is used by vertex indices or attribute accessors it SHOULD specify
	// "target" with a value of ELEMENT_ARRAY_BUFFER (34963) or ARRAY_BUFFER (34962) respectively.
	// This is only used for mesh data. For non-mesh buffer views, the target should be left blank.
	// https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#buffers-and-buffer-views-overview
	enum ArrayBufferTarget {
		TARGET_NONE = 0,
		TARGET_ARRAY_BUFFER = 34962,
		TARGET_ELEMENT_ARRAY_BUFFER = 34963,
	};

private:
	GLTFBufferIndex buffer = -1;
	int64_t byte_offset = 0;
	int64_t byte_length = 0;
	int64_t byte_stride = -1;
	bool indices = false; // True for TARGET_ELEMENT_ARRAY_BUFFER.
	bool vertex_attributes = false; // True for TARGET_ARRAY_BUFFER.

protected:
	static void register_members();

public:
	GLTFBufferIndex get_buffer() const;
	void set_buffer(GLTFBufferIndex in_buffer_arg);

	int64_t get_byte_offset() const;
	void set_byte_offset(int64_t in_byte_offset);

	int64_t get_byte_length() const;
	void set_byte_length(int64_t in_byte_length);

	int64_t get_byte_stride() const;
	void set_byte_stride(int64_t in_byte_stride);

	bool get_indices() const;
	void set_indices(bool in_indices_arg);

	bool get_vertex_attributes() const;
	void set_vertex_attributes(bool in_attributes);

	Vector<uint8_t> load_buffer_view_data(const Ref<GLTFState> in_gltf_state) const;
	static GLTFBufferViewIndex write_new_buffer_view_into_state(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_input_data, const int64_t in_alignment = 1, const ArrayBufferTarget in_target = TARGET_NONE, const int64_t in_byte_stride = -1, const GLTFBufferIndex in_buffer_index = 0, const bool in_deduplicate = true);

	static Ref<GLTFBufferView> from_dictionary(const Dictionary &in_dict_arg);
	Dictionary to_dictionary() const;
};
