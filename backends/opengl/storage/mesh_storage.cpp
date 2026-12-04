/**************************************************************************/
/*  mesh_storage.cpp                                                      */

#include "mesh_storage.h"

#ifdef GLES3_ENABLED

#include "backends/opengl/storage/config.h"
#include "backends/opengl/storage/texture_storage.h"
#include "backends/opengl/storage/utilities.h"
#include "systems/rendering/renderer_viewport.h"
#include "systems/rendering/rendering_system.h"

using namespace GLES3;

MeshStorage *MeshStorage::singleton = nullptr;

MeshStorage *MeshStorage::get_singleton() {
	return singleton;
}

MeshStorage::MeshStorage() {
	singleton = this;

	{
		skeleton_shader.shader.initialize();
		skeleton_shader.shader_version = skeleton_shader.shader.version_create();
	}
}

MeshStorage::~MeshStorage() {
	singleton = nullptr;
	skeleton_shader.shader.version_free(skeleton_shader.shader_version);
}

/* MESH API */

RID MeshStorage::mesh_allocate() {
	return mesh_owner.allocate_rid();
}

void MeshStorage::mesh_initialize(RID in_rid) {
	mesh_owner.initialize_rid(in_rid, Mesh());
}

void MeshStorage::mesh_free(RID in_rid) {
	mesh_clear(in_rid);
	mesh_set_shadow_mesh(in_rid, RID());
	Mesh *mesh = mesh_owner.get_or_null(in_rid);
	RETURN_IF_NULL(mesh);

	mesh->dependency.deleted_notify(in_rid);
	if (mesh->instances.size()) {
		PRINT_ERROR("deleting mesh with active instances");
	}
	if (mesh->shadow_owners.size()) {
		for (Mesh *E : mesh->shadow_owners) {
			Mesh *shadow_owner = E;
			shadow_owner->shadow_mesh = RID();
			shadow_owner->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
		}
	}
	mesh_owner.free(in_rid);
}

void MeshStorage::mesh_set_blend_shape_count(RID in_mesh, int in_blend_shape_count) {
	RETURN_IF(in_blend_shape_count < 0);

	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);

	RETURN_IF(mesh->surface_count > 0); //surfaces already exist
	mesh->blend_shape_count = in_blend_shape_count;
}

bool MeshStorage::mesh_needs_instance(RID in_mesh, bool in_has_skeleton) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, false);

	return mesh->blend_shape_count > 0 || (mesh->has_bone_weights && in_has_skeleton);
}

void MeshStorage::mesh_add_surface(RID in_mesh, const RenderingSystemTypes::SurfaceData &in_surface) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);

	RETURN_IF(mesh->surface_count == RenderingSystemEnums::MAX_MESH_SURFACES);

#ifdef DEBUG_ENABLED
	//do a validation, to catch errors first
	{
		uint32_t stride = 0;
		uint32_t attrib_stride = 0;
		uint32_t skin_stride = 0;

		for (int i = 0; i < RenderingSystemEnums::ARRAY_WEIGHTS; i++) {
			if ((in_surface.format & (1ULL << i))) {
				switch (i) {
					case RenderingSystemEnums::ARRAY_VERTEX: {
						if ((in_surface.format & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) || (in_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
							stride += sizeof(float) * 2;
						} else {
							stride += sizeof(float) * 3;
						}
					} break;
					case RenderingSystemEnums::ARRAY_NORMAL: {
						stride += sizeof(uint16_t) * 2;

					} break;
					case RenderingSystemEnums::ARRAY_TANGENT: {
						if (!(in_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
							stride += sizeof(uint16_t) * 2;
						}
					} break;
					case RenderingSystemEnums::ARRAY_COLOR: {
						attrib_stride += sizeof(uint32_t);
					} break;
					case RenderingSystemEnums::ARRAY_TEX_UV: {
						if (in_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
							attrib_stride += sizeof(uint16_t) * 2;
						} else {
							attrib_stride += sizeof(float) * 2;
						}
					} break;
					case RenderingSystemEnums::ARRAY_TEX_UV2: {
						if (in_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
							attrib_stride += sizeof(uint16_t) * 2;
						} else {
							attrib_stride += sizeof(float) * 2;
						}
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM0:
					case RenderingSystemEnums::ARRAY_CUSTOM1:
					case RenderingSystemEnums::ARRAY_CUSTOM2:
					case RenderingSystemEnums::ARRAY_CUSTOM3: {
						int idx = i - RenderingSystemEnums::ARRAY_CUSTOM0;
						uint32_t fmt_shift[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3_SHIFT };
						uint32_t fmt = (in_surface.format >> fmt_shift[idx]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK;
						uint32_t fmtsize[RenderingSystemEnums::ARRAY_CUSTOM_MAX] = { 4, 4, 4, 8, 4, 8, 12, 16 };
						attrib_stride += fmtsize[fmt];

					} break;
					case RenderingSystemEnums::ARRAY_WEIGHTS:
					case RenderingSystemEnums::ARRAY_BONES: {
						//uses a separate array
						bool use_8 = in_surface.format & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
						skin_stride += sizeof(int16_t) * (use_8 ? 16 : 8);
					} break;
				}
			}
		}

		int expected_size = stride * in_surface.vertex_count;
		RETURN_IF_MSG(expected_size != in_surface.vertex_data.size(), "Size of vertex data provided (" + itos(in_surface.vertex_data.size()) + ") does not match expected (" + itos(expected_size) + ")");

		int bs_expected_size = expected_size * mesh->blend_shape_count;

		RETURN_IF_MSG(bs_expected_size != in_surface.blend_shape_data.size(), "Size of blend shape data provided (" + itos(in_surface.blend_shape_data.size()) + ") does not match expected (" + itos(bs_expected_size) + ")");

		int expected_attrib_size = attrib_stride * in_surface.vertex_count;
		RETURN_IF_MSG(expected_attrib_size != in_surface.attribute_data.size(), "Size of attribute data provided (" + itos(in_surface.attribute_data.size()) + ") does not match expected (" + itos(expected_attrib_size) + ")");

		if ((in_surface.format & RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS) && (in_surface.format & RenderingSystemEnums::ARRAY_FORMAT_BONES)) {
			expected_size = skin_stride * in_surface.vertex_count;
			RETURN_IF_MSG(expected_size != in_surface.skin_data.size(), "Size of skin data provided (" + itos(in_surface.skin_data.size()) + ") does not match expected (" + itos(expected_size) + ")");
		}
	}

#endif

	uint64_t surface_version = in_surface.format & (uint64_t(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_MASK) << RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT);
	RenderingSystemTypes::SurfaceData new_surface = in_surface;

	RETURN_IF_MSG(surface_version != RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION, "Surface version provided (" + itos(int(surface_version >> RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT)) + ") does not match current version (" + itos(RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION >> RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT) + ")");

	Mesh::Surface *s = heap_new(Mesh::Surface);

	s->format = new_surface.format;
	s->primitive = new_surface.primitive;

	if (new_surface.vertex_data.size()) {
		glGenBuffers(1, &s->vertex_buffer);
		glBindBuffer(GL_ARRAY_BUFFER, s->vertex_buffer);
		// If we have an uncompressed surface that contains normals, but not tangents, we need to differentiate the array
		// from a compressed array in the shader. To do so, we allow the normal to read 4 components out of the buffer
		// But only give it 2 components per normal. So essentially, each vertex reads the next normal in normal.zw.
		// This allows us to avoid adding a shader permutation, and avoid passing dummy tangents. Since the stride is kept small
		// this should still be a net win for bandwidth.
		// If we do this, then the last normal will read past the end of the array. So we need to pad the array with dummy data.
		if (!(new_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) && (new_surface.format & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) && !(new_surface.format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT)) {
			// Unfortunately, we need to copy the buffer, which is fine as doing a resize triggers a CoW anyway.
			Vector<uint8_t> new_vertex_data;
			new_vertex_data.resize_initialized(new_surface.vertex_data.size() + sizeof(uint16_t) * 2);
			memcpy(new_vertex_data.ptrw(), new_surface.vertex_data.ptr(), new_surface.vertex_data.size());
			GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s->vertex_buffer, new_vertex_data.size(), new_vertex_data.ptr(), (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Mesh vertex buffer");
			s->vertex_buffer_size = new_vertex_data.size();
		} else {
			GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s->vertex_buffer, new_surface.vertex_data.size(), new_surface.vertex_data.ptr(), (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Mesh vertex buffer");
			s->vertex_buffer_size = new_surface.vertex_data.size();
		}
	}

	if (new_surface.attribute_data.size()) {
		glGenBuffers(1, &s->attribute_buffer);
		glBindBuffer(GL_ARRAY_BUFFER, s->attribute_buffer);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s->attribute_buffer, new_surface.attribute_data.size(), new_surface.attribute_data.ptr(), (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Mesh attribute buffer");
		s->attribute_buffer_size = new_surface.attribute_data.size();
	}

	if (new_surface.skin_data.size()) {
		glGenBuffers(1, &s->skin_buffer);
		glBindBuffer(GL_ARRAY_BUFFER, s->skin_buffer);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s->skin_buffer, new_surface.skin_data.size(), new_surface.skin_data.ptr(), (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Mesh skin buffer");
		s->skin_buffer_size = new_surface.skin_data.size();
	}

	glBindBuffer(GL_ARRAY_BUFFER, 0);

	s->vertex_count = new_surface.vertex_count;

	if (new_surface.format & RenderingSystemEnums::ARRAY_FORMAT_BONES) {
		mesh->has_bone_weights = true;
	}

	if (new_surface.index_count) {
		bool is_index_16 = new_surface.vertex_count <= 65536 && new_surface.vertex_count > 0;
		glGenBuffers(1, &s->index_buffer);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->index_buffer);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ELEMENT_ARRAY_BUFFER, s->index_buffer, new_surface.index_data.size(), new_surface.index_data.ptr(), GL_STATIC_DRAW, "Mesh index buffer");
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); //unbind
		s->index_count = new_surface.index_count;
		s->index_buffer_size = new_surface.index_data.size();

		if (new_surface.lods.size()) {
			s->lods = heap_new_array(Mesh::Surface::LOD, new_surface.lods.size());
			s->lod_count = new_surface.lods.size();

			for (int i = 0; i < new_surface.lods.size(); i++) {
				glGenBuffers(1, &s->lods[i].index_buffer);
				glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->lods[i].index_buffer);
				GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ELEMENT_ARRAY_BUFFER, s->lods[i].index_buffer, new_surface.lods[i].index_data.size(), new_surface.lods[i].index_data.ptr(), GL_STATIC_DRAW, "Mesh index buffer LOD[" + itos(i) + "]");
				glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); //unbind
				s->lods[i].edge_length = new_surface.lods[i].edge_length;
				s->lods[i].index_count = new_surface.lods[i].index_data.size() / (is_index_16 ? 2 : 4);
				s->lods[i].index_buffer_size = new_surface.lods[i].index_data.size();
			}
		}
	}

	RETURN_IF_MSG(!new_surface.index_count && !new_surface.vertex_count, "Meshes must contain a vertex array, an index array, or both");

	if (GLES3::Config::get_singleton()->generate_wireframes && s->primitive == RenderingSystemEnums::PRIMITIVE_TRIANGLES) {
		// Generate wireframes. This is mostly used by the editor.
		s->wireframe = heap_new(Mesh::Surface::Wireframe);
		Vector<uint32_t> wf_indices;
		uint32_t &wf_index_count = s->wireframe->index_count;
		uint32_t *wr = nullptr;

		if (new_surface.format & RenderingSystemEnums::ARRAY_FORMAT_INDEX) {
			wf_index_count = s->index_count * 2;
			wf_indices.resize(wf_index_count);

			Vector<uint8_t> ir = new_surface.index_data;
			wr = wf_indices.ptrw();

			if (new_surface.vertex_count <= 65536) {
				// Read 16 bit indices.
				const uint16_t *src_idx = (const uint16_t *)ir.ptr();
				for (uint32_t i = 0; i + 5 < wf_index_count; i += 6) {
					// We use GL_LINES instead of GL_TRIANGLES for drawing these primitives later,
					// so we need double the indices for each triangle.
					wr[i + 0] = src_idx[i / 2];
					wr[i + 1] = src_idx[i / 2 + 1];
					wr[i + 2] = src_idx[i / 2 + 1];
					wr[i + 3] = src_idx[i / 2 + 2];
					wr[i + 4] = src_idx[i / 2 + 2];
					wr[i + 5] = src_idx[i / 2];
				}

			} else {
				// Read 32 bit indices.
				const uint32_t *src_idx = (const uint32_t *)ir.ptr();
				for (uint32_t i = 0; i + 5 < wf_index_count; i += 6) {
					wr[i + 0] = src_idx[i / 2];
					wr[i + 1] = src_idx[i / 2 + 1];
					wr[i + 2] = src_idx[i / 2 + 1];
					wr[i + 3] = src_idx[i / 2 + 2];
					wr[i + 4] = src_idx[i / 2 + 2];
					wr[i + 5] = src_idx[i / 2];
				}
			}
		} else {
			// Not using indices.
			wf_index_count = s->vertex_count * 2;
			wf_indices.resize(wf_index_count);
			wr = wf_indices.ptrw();

			for (uint32_t i = 0; i + 5 < wf_index_count; i += 6) {
				wr[i + 0] = i / 2;
				wr[i + 1] = i / 2 + 1;
				wr[i + 2] = i / 2 + 1;
				wr[i + 3] = i / 2 + 2;
				wr[i + 4] = i / 2 + 2;
				wr[i + 5] = i / 2;
			}
		}

		s->wireframe->index_buffer_size = wf_index_count * sizeof(uint32_t);
		glGenBuffers(1, &s->wireframe->index_buffer);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->wireframe->index_buffer);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ELEMENT_ARRAY_BUFFER, s->wireframe->index_buffer, s->wireframe->index_buffer_size, wr, GL_STATIC_DRAW, "Mesh wireframe index buffer");
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); // unbind
	}

	s->aabb = new_surface.aabb;
	s->bone_aabbs = new_surface.bone_aabbs; //only really useful for returning them.
	s->mesh_to_skeleton_xform = in_surface.mesh_to_skeleton_xform;

	s->uv_scale = new_surface.uv_scale;

	if (new_surface.skin_data.size() || mesh->blend_shape_count > 0) {
		// Size must match the size of the vertex array.
		int size = new_surface.vertex_data.size();
		int vertex_size = 0;
		int position_stride = 0;
		int normal_tangent_stride = 0;
		int normal_offset = 0;
		int tangent_offset = 0;
		if ((new_surface.format & (1ULL << RenderingSystemEnums::ARRAY_VERTEX))) {
			if (new_surface.format & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
				vertex_size = 2;
				position_stride = sizeof(float) * vertex_size;
			} else {
				if (new_surface.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					vertex_size = 4;
					position_stride = sizeof(uint16_t) * vertex_size;
				} else {
					vertex_size = 3;
					position_stride = sizeof(float) * vertex_size;
				}
			}
		}
		if ((new_surface.format & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
			normal_offset = position_stride * s->vertex_count;
			normal_tangent_stride += sizeof(uint16_t) * 2;
		}
		if ((new_surface.format & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
			tangent_offset = normal_offset + normal_tangent_stride;
			normal_tangent_stride += sizeof(uint16_t) * 2;
		}

		if (mesh->blend_shape_count > 0) {
			// Blend shapes are passed as one large array, for OpenGL, we need to split each of them into their own buffer
			s->blend_shapes = heap_new_array(Mesh::Surface::BlendShape, mesh->blend_shape_count);

			for (uint32_t i = 0; i < mesh->blend_shape_count; i++) {
				glGenVertexArrays(1, &s->blend_shapes[i].vertex_array);
				glBindVertexArray(s->blend_shapes[i].vertex_array);
				glGenBuffers(1, &s->blend_shapes[i].vertex_buffer);
				glBindBuffer(GL_ARRAY_BUFFER, s->blend_shapes[i].vertex_buffer);
				GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s->blend_shapes[i].vertex_buffer, size, new_surface.blend_shape_data.ptr() + i * size, (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Mesh blend shape buffer");

				if ((new_surface.format & (1ULL << RenderingSystemEnums::ARRAY_VERTEX))) {
					glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_VERTEX + 3);
					glVertexAttribPointer(RenderingSystemEnums::ARRAY_VERTEX + 3, vertex_size, GL_FLOAT, GL_FALSE, position_stride, CAST_INT_TO_UCHAR_PTR(0));
				}
				if ((new_surface.format & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
					// Normal and tangent are packed into the same attribute.
					glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_NORMAL + 3);
					glVertexAttribPointer(RenderingSystemEnums::ARRAY_NORMAL + 3, 2, GL_UNSIGNED_SHORT, GL_TRUE, normal_tangent_stride, CAST_INT_TO_UCHAR_PTR(normal_offset));
				}
				if ((in_surface.format & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
					glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_TANGENT + 3);
					glVertexAttribPointer(RenderingSystemEnums::ARRAY_TANGENT + 3, 2, GL_UNSIGNED_SHORT, GL_TRUE, normal_tangent_stride, CAST_INT_TO_UCHAR_PTR(tangent_offset));
				}
			}
			glBindVertexArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, 0);
		}

		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	if (mesh->surface_count == 0) {
		mesh->aabb = new_surface.aabb;
	} else {
		mesh->aabb.merge_with(new_surface.aabb);
	}
	mesh->skeleton_aabb_version = 0;

	s->material = new_surface.material;

	mesh->surfaces = (Mesh::Surface **)heap_realloc(mesh->surfaces, sizeof(Mesh::Surface *) * (mesh->surface_count + 1));
	mesh->surfaces[mesh->surface_count] = s;
	mesh->surface_count++;

	for (MeshInstance *mi : mesh->instances) {
		_mesh_instance_add_surface(mi, mesh, mesh->surface_count - 1);
	}

	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);

	for (Mesh *E : mesh->shadow_owners) {
		Mesh *shadow_owner = E;
		shadow_owner->shadow_mesh = RID();
		shadow_owner->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
	}

	mesh->material_cache.clear();
}

void MeshStorage::_mesh_surface_clear(Mesh *mesh, int in_surface) {
	Mesh::Surface &s = *mesh->surfaces[in_surface];

	if (s.vertex_buffer != 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(s.vertex_buffer);
		s.vertex_buffer = 0;
	}

	if (s.version_count != 0) {
		for (uint32_t j = 0; j < s.version_count; j++) {
			glDeleteVertexArrays(1, &s.versions[j].vertex_array);
			s.versions[j].vertex_array = 0;
		}
	}

	if (s.attribute_buffer != 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(s.attribute_buffer);
		s.attribute_buffer = 0;
	}

	if (s.skin_buffer != 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(s.skin_buffer);
		s.skin_buffer = 0;
	}

	if (s.index_buffer != 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(s.index_buffer);
		s.index_buffer = 0;
	}

	if (s.versions) {
		heap_free(s.versions); // reallocs, so free with heap_free.
	}

	if (s.wireframe) {
		GLES3::Utilities::get_singleton()->buffer_free_data(s.wireframe->index_buffer);
		heap_delete(s.wireframe);
	}

	if (s.lod_count) {
		for (uint32_t j = 0; j < s.lod_count; j++) {
			if (s.lods[j].index_buffer != 0) {
				GLES3::Utilities::get_singleton()->buffer_free_data(s.lods[j].index_buffer);
				s.lods[j].index_buffer = 0;
			}
		}
		heap_delete_array(s.lods);
	}

	if (mesh->blend_shape_count) {
		for (uint32_t j = 0; j < mesh->blend_shape_count; j++) {
			if (s.blend_shapes[j].vertex_buffer != 0) {
				GLES3::Utilities::get_singleton()->buffer_free_data(s.blend_shapes[j].vertex_buffer);
				s.blend_shapes[j].vertex_buffer = 0;
			}
			if (s.blend_shapes[j].vertex_array != 0) {
				glDeleteVertexArrays(1, &s.blend_shapes[j].vertex_array);
				s.blend_shapes[j].vertex_array = 0;
			}
		}
		heap_delete_array(s.blend_shapes);
	}

	heap_delete(mesh->surfaces[in_surface]);
}

int MeshStorage::mesh_get_blend_shape_count(RID in_mesh) const {
	const Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, -1);
	return mesh->blend_shape_count;
}

void MeshStorage::mesh_set_blend_shape_mode(RID in_mesh, RenderingSystemEnums::BlendShapeMode in_mode) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_INDEX((int)in_mode, 2);

	mesh->blend_shape_mode = in_mode;
}

RenderingSystemEnums::BlendShapeMode MeshStorage::mesh_get_blend_shape_mode(RID in_mesh) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED);
	return mesh->blend_shape_mode;
}

void MeshStorage::mesh_surface_update_vertex_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);

	uint64_t data_size = in_data_arg.size();
	RETURN_IF(in_offset_arg + data_size > mesh->surfaces[in_surface]->vertex_buffer_size);
	const uint8_t *r = in_data_arg.ptr();

	glBindBuffer(GL_ARRAY_BUFFER, mesh->surfaces[in_surface]->vertex_buffer);
	glBufferSubData(GL_ARRAY_BUFFER, in_offset_arg, data_size, r);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshStorage::mesh_surface_update_attribute_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);

	uint64_t data_size = in_data_arg.size();
	RETURN_IF(in_offset_arg + data_size > mesh->surfaces[in_surface]->attribute_buffer_size);
	const uint8_t *r = in_data_arg.ptr();

	glBindBuffer(GL_ARRAY_BUFFER, mesh->surfaces[in_surface]->attribute_buffer);
	glBufferSubData(GL_ARRAY_BUFFER, in_offset_arg, data_size, r);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshStorage::mesh_surface_update_skin_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);

	uint64_t data_size = in_data_arg.size();
	RETURN_IF(in_offset_arg + data_size > mesh->surfaces[in_surface]->skin_buffer_size);
	const uint8_t *r = in_data_arg.ptr();

	glBindBuffer(GL_ARRAY_BUFFER, mesh->surfaces[in_surface]->skin_buffer);
	glBufferSubData(GL_ARRAY_BUFFER, in_offset_arg, data_size, r);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshStorage::mesh_surface_update_index_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);

	uint64_t data_size = in_data_arg.size();
	RETURN_IF(in_offset_arg + data_size > mesh->surfaces[in_surface]->index_buffer_size);
	const uint8_t *r = in_data_arg.ptr();

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->surfaces[in_surface]->index_buffer);
	glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, in_offset_arg, data_size, r);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void MeshStorage::mesh_surface_set_material(RID in_mesh, int in_surface, RID in_material) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);
	mesh->surfaces[in_surface]->material = in_material;

	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
	mesh->material_cache.clear();
}

RID MeshStorage::mesh_surface_get_material(RID in_mesh, int in_surface) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, RID());
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count, RID());

	return mesh->surfaces[in_surface]->material;
}

RenderingSystemTypes::SurfaceData MeshStorage::mesh_get_surface(RID in_mesh, int in_surface) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, RenderingSystemTypes::SurfaceData());
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count, RenderingSystemTypes::SurfaceData());

	Mesh::Surface &s = *mesh->surfaces[in_surface];

	RenderingSystemTypes::SurfaceData sd;
	sd.format = s.format;
	if (s.vertex_buffer != 0) {
		sd.vertex_data = Utilities::buffer_get_data(GL_ARRAY_BUFFER, s.vertex_buffer, s.vertex_buffer_size);

		// When using an uncompressed buffer with normals, but without tangents, we have to trim the padding.
		if (!(s.format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) && (s.format & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) && !(s.format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT)) {
			sd.vertex_data.resize(sd.vertex_data.size() - sizeof(uint16_t) * 2);
		}
	}

	if (s.attribute_buffer != 0) {
		sd.attribute_data = Utilities::buffer_get_data(GL_ARRAY_BUFFER, s.attribute_buffer, s.attribute_buffer_size);
	}

	if (s.skin_buffer != 0) {
		sd.skin_data = Utilities::buffer_get_data(GL_ARRAY_BUFFER, s.skin_buffer, s.skin_buffer_size);
	}

	sd.vertex_count = s.vertex_count;
	sd.index_count = s.index_count;
	sd.primitive = s.primitive;

	if (sd.index_count) {
		sd.index_data = Utilities::buffer_get_data(GL_ELEMENT_ARRAY_BUFFER, s.index_buffer, s.index_buffer_size);
	}

	sd.aabb = s.aabb;
	for (uint32_t i = 0; i < s.lod_count; i++) {
		RenderingSystemTypes::SurfaceData::LOD lod;
		lod.edge_length = s.lods[i].edge_length;
		lod.index_data = Utilities::buffer_get_data(GL_ELEMENT_ARRAY_BUFFER, s.lods[i].index_buffer, s.lods[i].index_buffer_size);
		sd.lods.push_back(lod);
	}

	sd.bone_aabbs = s.bone_aabbs;
	sd.mesh_to_skeleton_xform = s.mesh_to_skeleton_xform;

	if (mesh->blend_shape_count) {
		sd.blend_shape_data = Vector<uint8_t>();
		for (uint32_t i = 0; i < mesh->blend_shape_count; i++) {
			sd.blend_shape_data.append_array(Utilities::buffer_get_data(GL_ARRAY_BUFFER, s.blend_shapes[i].vertex_buffer, s.vertex_buffer_size));
		}
	}

	sd.uv_scale = s.uv_scale;

	return sd;
}

int MeshStorage::mesh_get_surface_count(RID in_mesh) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, 0);
	return mesh->surface_count;
}

void MeshStorage::mesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	mesh->custom_aabb = in_aabb_arg;

	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

AABB MeshStorage::mesh_get_custom_aabb(RID in_mesh) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, AABB());
	return mesh->custom_aabb;
}

AABB MeshStorage::mesh_get_aabb(RID in_mesh, RID in_skeleton) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, AABB());

	if (mesh->custom_aabb != AABB()) {
		return mesh->custom_aabb;
	}

	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	if (!skeleton || skeleton->size == 0 || mesh->skeleton_aabb_version == skeleton->version) {
		return mesh->aabb;
	}

	// Calculate AABB based on Skeleton

	AABB aabb;

	for (uint32_t i = 0; i < mesh->surface_count; i++) {
		AABB laabb;
		const Mesh::Surface &surface = *mesh->surfaces[i];
		if ((surface.format & RenderingSystemEnums::ARRAY_FORMAT_BONES) && surface.bone_aabbs.size()) {
			int bs = surface.bone_aabbs.size();
			const AABB *skbones = surface.bone_aabbs.ptr();

			int sbs = skeleton->size;
			CONTINUE_IF(bs > sbs);
			const float *baseptr = skeleton->data.ptr();

			bool found_bone_aabb = false;

			if (skeleton->use_2d) {
				for (int j = 0; j < bs; j++) {
					if (skbones[j].size == Vector3(-1, -1, -1)) {
						continue; //bone is unused
					}

					const float *dataptr = baseptr + j * 8;

					Transform3D mtx;

					mtx.basis.rows[0][0] = dataptr[0];
					mtx.basis.rows[0][1] = dataptr[1];
					mtx.origin.x = dataptr[3];

					mtx.basis.rows[1][0] = dataptr[4];
					mtx.basis.rows[1][1] = dataptr[5];
					mtx.origin.y = dataptr[7];

					// Transform bounds to skeleton's space before applying animation data.
					AABB baabb = surface.mesh_to_skeleton_xform.xform(skbones[j]);
					baabb = mtx.xform(baabb);

					if (!found_bone_aabb) {
						laabb = baabb;
						found_bone_aabb = true;
					} else {
						laabb.merge_with(baabb);
					}
				}
			} else {
				for (int j = 0; j < bs; j++) {
					if (skbones[j].size == Vector3(-1, -1, -1)) {
						continue; //bone is unused
					}

					const float *dataptr = baseptr + j * 12;

					Transform3D mtx;

					mtx.basis.rows[0][0] = dataptr[0];
					mtx.basis.rows[0][1] = dataptr[1];
					mtx.basis.rows[0][2] = dataptr[2];
					mtx.origin.x = dataptr[3];
					mtx.basis.rows[1][0] = dataptr[4];
					mtx.basis.rows[1][1] = dataptr[5];
					mtx.basis.rows[1][2] = dataptr[6];
					mtx.origin.y = dataptr[7];
					mtx.basis.rows[2][0] = dataptr[8];
					mtx.basis.rows[2][1] = dataptr[9];
					mtx.basis.rows[2][2] = dataptr[10];
					mtx.origin.z = dataptr[11];

					// Transform bounds to skeleton's space before applying animation data.
					AABB baabb = surface.mesh_to_skeleton_xform.xform(skbones[j]);
					baabb = mtx.xform(baabb);

					if (!found_bone_aabb) {
						laabb = baabb;
						found_bone_aabb = true;
					} else {
						laabb.merge_with(baabb);
					}
				}
			}

			if (found_bone_aabb) {
				// Transform skeleton bounds back to mesh's space if any animated AABB applied.
				laabb = surface.mesh_to_skeleton_xform.affine_inverse().xform(laabb);
			}

			if (laabb.size == Vector3()) {
				laabb = surface.aabb;
			}
		} else {
			laabb = surface.aabb;
		}

		if (i == 0) {
			aabb = laabb;
		} else {
			aabb.merge_with(laabb);
		}
	}

	mesh->aabb = aabb;
	mesh->skeleton_aabb_version = skeleton->version;
	return aabb;
}

void MeshStorage::mesh_set_path(RID in_mesh, const String &in_path) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);

	mesh->path = in_path;
}

String MeshStorage::mesh_get_path(RID in_mesh) const {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_VALUE_IF_NULL(mesh, String());

	return mesh->path;
}

void MeshStorage::mesh_set_shadow_mesh(RID in_mesh, RID in_shadow_mesh) {
	RETURN_IF_MSG(in_mesh == in_shadow_mesh, "Cannot set a mesh as its own shadow mesh.");
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);

	Mesh *shadow_mesh = mesh_owner.get_or_null(mesh->shadow_mesh);
	if (shadow_mesh) {
		shadow_mesh->shadow_owners.erase(mesh);
	}
	mesh->shadow_mesh = in_shadow_mesh;

	shadow_mesh = mesh_owner.get_or_null(mesh->shadow_mesh);

	if (shadow_mesh) {
		shadow_mesh->shadow_owners.insert(mesh);
	}

	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
}

void MeshStorage::mesh_clear(RID in_mesh) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);

	// Clear instance data before mesh data.
	for (MeshInstance *mi : mesh->instances) {
		_mesh_instance_clear(mi);
	}

	for (uint32_t i = 0; i < mesh->surface_count; i++) {
		_mesh_surface_clear(mesh, i);
	}
	if (mesh->surfaces) {
		heap_free(mesh->surfaces);
	}

	mesh->surfaces = nullptr;
	mesh->surface_count = 0;
	mesh->material_cache.clear();
	mesh->has_bone_weights = false;
	mesh->aabb = AABB();
	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);

	for (Mesh *E : mesh->shadow_owners) {
		Mesh *shadow_owner = E;
		shadow_owner->shadow_mesh = RID();
		shadow_owner->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
	}
}

void MeshStorage::_mesh_surface_generate_version_for_input_mask(Mesh::Surface::Version &v, Mesh::Surface *s, uint64_t in_input_mask, bool in_uses_motion_vectors, MeshInstance::Surface *mis, int in_current_vertex_buffer, int in_prev_vertex_buffer) {
	Mesh::Surface::Attrib attribs[RenderingSystemEnums::ARRAY_MAX];

	int position_stride = 0; // Vertex position only.
	int normal_tangent_stride = 0;
	int attributes_stride = 0;
	int skin_stride = 0;

	for (int i = 0; i < RenderingSystemEnums::ARRAY_INDEX; i++) {
		attribs[i].enabled = false;
		attribs[i].integer = false;
		if (!(s->format & (1ULL << i))) {
			continue;
		}

		if ((in_input_mask & (1ULL << i))) {
			// Only enable if it matches input mask.
			// Iterate over all anyway, so we can calculate stride.
			attribs[i].enabled = true;
		}

		switch (i) {
			case RenderingSystemEnums::ARRAY_VERTEX: {
				attribs[i].offset = 0;
				attribs[i].type = GL_FLOAT;
				attribs[i].normalized = GL_FALSE;
				if (s->format & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
					attribs[i].size = 2;
					position_stride = attribs[i].size * sizeof(float);
				} else {
					if (!mis && (s->format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
						attribs[i].size = 4;
						position_stride = attribs[i].size * sizeof(uint16_t);
						attribs[i].type = GL_UNSIGNED_SHORT;
						attribs[i].normalized = GL_TRUE;
					} else {
						attribs[i].size = 3;
						position_stride = attribs[i].size * sizeof(float);
					}
				}
			} break;
			case RenderingSystemEnums::ARRAY_NORMAL: {
				if (!mis && (s->format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
					attribs[i].size = 2;
					normal_tangent_stride += 2 * attribs[i].size;
				} else {
					attribs[i].size = 4;
					// A small trick here: if we are uncompressed and we have normals, but no tangents. We need
					// the shader to think there are 4 components to "axis_tangent_attrib". So we give a size of 4,
					// but a stride based on only having 2 elements.
					if (!(s->format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT)) {
						normal_tangent_stride += (mis ? sizeof(float) : sizeof(uint16_t)) * 2;
					} else {
						normal_tangent_stride += (mis ? sizeof(float) : sizeof(uint16_t)) * 4;
					}
				}

				if (mis) {
					// Transform feedback has interleave all or no attributes. It can't mix interleaving.
					attribs[i].offset = position_stride;
					normal_tangent_stride += position_stride;
					position_stride = normal_tangent_stride;
				} else {
					attribs[i].offset = position_stride * s->vertex_count;
				}
				attribs[i].type = (mis ? GL_FLOAT : GL_UNSIGNED_SHORT);
				attribs[i].normalized = GL_TRUE;
			} break;
			case RenderingSystemEnums::ARRAY_TANGENT: {
				// We never use the tangent attribute. It is always packed in ARRAY_NORMAL, or ARRAY_VERTEX.
				attribs[i].enabled = false;
				attribs[i].integer = false;
			} break;
			case RenderingSystemEnums::ARRAY_COLOR: {
				attribs[i].offset = attributes_stride;
				attribs[i].size = 4;
				attribs[i].type = GL_UNSIGNED_BYTE;
				attributes_stride += 4;
				attribs[i].normalized = GL_TRUE;
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV: {
				attribs[i].offset = attributes_stride;
				attribs[i].size = 2;
				if (s->format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					attribs[i].type = GL_UNSIGNED_SHORT;
					attributes_stride += 2 * sizeof(uint16_t);
					attribs[i].normalized = GL_TRUE;
				} else {
					attribs[i].type = GL_FLOAT;
					attributes_stride += 2 * sizeof(float);
					attribs[i].normalized = GL_FALSE;
				}
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV2: {
				attribs[i].offset = attributes_stride;
				attribs[i].size = 2;
				if (s->format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					attribs[i].type = GL_UNSIGNED_SHORT;
					attributes_stride += 2 * sizeof(uint16_t);
					attribs[i].normalized = GL_TRUE;
				} else {
					attribs[i].type = GL_FLOAT;
					attributes_stride += 2 * sizeof(float);
					attribs[i].normalized = GL_FALSE;
				}
			} break;
			case RenderingSystemEnums::ARRAY_CUSTOM0:
			case RenderingSystemEnums::ARRAY_CUSTOM1:
			case RenderingSystemEnums::ARRAY_CUSTOM2:
			case RenderingSystemEnums::ARRAY_CUSTOM3: {
				attribs[i].offset = attributes_stride;

				int idx = i - RenderingSystemEnums::ARRAY_CUSTOM0;
				uint32_t fmt_shift[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2_SHIFT, RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3_SHIFT };
				uint32_t fmt = (s->format >> fmt_shift[idx]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK;
				uint32_t fmtsize[RenderingSystemEnums::ARRAY_CUSTOM_MAX] = { 4, 4, 4, 8, 4, 8, 12, 16 };
				GLenum gl_type[RenderingSystemEnums::ARRAY_CUSTOM_MAX] = { GL_UNSIGNED_BYTE, GL_BYTE, GL_HALF_FLOAT, GL_HALF_FLOAT, GL_FLOAT, GL_FLOAT, GL_FLOAT, GL_FLOAT };
				GLboolean norm[RenderingSystemEnums::ARRAY_CUSTOM_MAX] = { GL_TRUE, GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE };
				size_t gl_size[RenderingSystemEnums::ARRAY_CUSTOM_MAX] = { sizeof(GLubyte), sizeof(GLbyte), sizeof(GLhalf), sizeof(GLhalf), sizeof(GLfloat), sizeof(GLfloat), sizeof(GLfloat), sizeof(GLfloat) };
				attribs[i].type = gl_type[fmt];
				attributes_stride += fmtsize[fmt];
				attribs[i].size = fmtsize[fmt] / gl_size[fmt];
				attribs[i].normalized = norm[fmt];
			} break;
			case RenderingSystemEnums::ARRAY_BONES: {
				attribs[i].offset = skin_stride;
				attribs[i].size = 4;
				attribs[i].type = GL_UNSIGNED_SHORT;
				skin_stride += 4 * sizeof(uint16_t);
				attribs[i].normalized = GL_FALSE;
				attribs[i].integer = true;
			} break;
			case RenderingSystemEnums::ARRAY_WEIGHTS: {
				attribs[i].offset = skin_stride;
				attribs[i].size = 4;
				attribs[i].type = GL_UNSIGNED_SHORT;
				skin_stride += 4 * sizeof(uint16_t);
				attribs[i].normalized = GL_TRUE;
			} break;
		}
	}

	glGenVertexArrays(1, &v.vertex_array);
	glBindVertexArray(v.vertex_array);

	for (int i = 0; i < RenderingSystemEnums::ARRAY_INDEX; i++) {
		if (!attribs[i].enabled) {
			glDisableVertexAttribArray(i);
			continue;
		}
		if (i <= RenderingSystemEnums::ARRAY_TANGENT) {
			attribs[i].stride = (i == RenderingSystemEnums::ARRAY_VERTEX) ? position_stride : normal_tangent_stride;
			if (mis) {
				glBindBuffer(GL_ARRAY_BUFFER, mis->vertex_buffers[in_current_vertex_buffer]);
			} else {
				glBindBuffer(GL_ARRAY_BUFFER, s->vertex_buffer);
			}
		} else if (i <= RenderingSystemEnums::ARRAY_CUSTOM3) {
			attribs[i].stride = attributes_stride;
			glBindBuffer(GL_ARRAY_BUFFER, s->attribute_buffer);
		} else {
			attribs[i].stride = skin_stride;
			glBindBuffer(GL_ARRAY_BUFFER, s->skin_buffer);
		}

		if (attribs[i].integer) {
			glVertexAttribIPointer(i, attribs[i].size, attribs[i].type, attribs[i].stride, CAST_INT_TO_UCHAR_PTR(attribs[i].offset));
		} else {
			glVertexAttribPointer(i, attribs[i].size, attribs[i].type, attribs[i].normalized, attribs[i].stride, CAST_INT_TO_UCHAR_PTR(attribs[i].offset));
		}
		glEnableVertexAttribArray(i);
	}

	if (in_uses_motion_vectors) {
		for (int i = 0; i < RenderingSystemEnums::ARRAY_TANGENT; i++) {
			if (mis) {
				glBindBuffer(GL_ARRAY_BUFFER, mis->vertex_buffers[mis->prev_vertex_buffer]);
			} else {
				glBindBuffer(GL_ARRAY_BUFFER, s->vertex_buffer);
			}

			glVertexAttribPointer(i + 16, attribs[i].size, attribs[i].type, attribs[i].normalized, attribs[i].stride, CAST_INT_TO_UCHAR_PTR(attribs[i].offset));
			glEnableVertexAttribArray(i + 16);
		}
	}

	// Do not bind index here as we want to switch between index buffers for LOD

	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	v.input_mask = in_input_mask;
	v.uses_motion_vectors = in_uses_motion_vectors;
	v.current_vertex_buffer = in_current_vertex_buffer;
	v.prev_vertex_buffer = in_prev_vertex_buffer;
}

void MeshStorage::mesh_surface_remove(RID in_mesh, int in_surface) {
	Mesh *mesh = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(mesh);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, mesh->surface_count);

	// Clear instance data before mesh data.
	for (MeshInstance *mi : mesh->instances) {
		_mesh_instance_remove_surface(mi, in_surface);
	}

	_mesh_surface_clear(mesh, in_surface);

	if ((uint32_t)in_surface < mesh->surface_count - 1) {
		memmove(mesh->surfaces + in_surface, mesh->surfaces + in_surface + 1, sizeof(Mesh::Surface *) * (mesh->surface_count - (in_surface + 1)));
	}
	mesh->surfaces = (Mesh::Surface **)heap_realloc(mesh->surfaces, sizeof(Mesh::Surface *) * (mesh->surface_count - 1));
	--mesh->surface_count;

	mesh->material_cache.clear();

	mesh->skeleton_aabb_version = 0;

	if (mesh->has_bone_weights) {
		mesh->has_bone_weights = false;
		for (uint32_t i = 0; i < mesh->surface_count; i++) {
			if (mesh->surfaces[i]->format & RenderingSystemEnums::ARRAY_FORMAT_BONES) {
				mesh->has_bone_weights = true;
				break;
			}
		}
	}

	if (mesh->surface_count == 0) {
		mesh->aabb = AABB();
	} else {
		mesh->aabb = mesh->surfaces[0]->aabb;
		for (uint32_t i = 1; i < mesh->surface_count; i++) {
			mesh->aabb.merge_with(mesh->surfaces[i]->aabb);
		}
	}

	mesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);

	for (Mesh *E : mesh->shadow_owners) {
		Mesh *shadow_owner = E;
		shadow_owner->shadow_mesh = RID();
		shadow_owner->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
	}
}

/* MESH INSTANCE API */

RID MeshStorage::mesh_instance_create(RID in_base) {
	Mesh *mesh = mesh_owner.get_or_null(in_base);
	RETURN_VALUE_IF_NULL(mesh, RID());

	RID rid = mesh_instance_owner.make_rid();
	MeshInstance *mi = mesh_instance_owner.get_or_null(rid);

	mi->mesh = mesh;

	for (uint32_t i = 0; i < mesh->surface_count; i++) {
		_mesh_instance_add_surface(mi, mesh, i);
	}

	mi->I = mesh->instances.push_back(mi);

	mi->dirty = true;

	return rid;
}

void MeshStorage::mesh_instance_free(RID in_rid) {
	MeshInstance *mi = mesh_instance_owner.get_or_null(in_rid);
	_mesh_instance_clear(mi);
	mi->mesh->instances.erase(mi->I);
	mi->I = nullptr;

	mesh_instance_owner.free(in_rid);
}

void MeshStorage::mesh_instance_set_skeleton(RID in_mesh_instance, RID in_skeleton) {
	MeshInstance *mi = mesh_instance_owner.get_or_null(in_mesh_instance);
	if (mi->skeleton == in_skeleton) {
		return;
	}
	mi->skeleton = in_skeleton;
	mi->skeleton_version = 0;
	mi->dirty = true;
}

void MeshStorage::mesh_instance_set_blend_shape_weight(RID in_mesh_instance, int in_shape, float in_weight) {
	MeshInstance *mi = mesh_instance_owner.get_or_null(in_mesh_instance);
	RETURN_IF_NULL(mi);
	RETURN_IF_BAD_INDEX(in_shape, (int)mi->blend_weights.size());
	mi->blend_weights[in_shape] = in_weight;
	mi->dirty = true;
}

void MeshStorage::_mesh_instance_clear(MeshInstance *mi) {
	while (mi->surfaces.size()) {
		_mesh_instance_remove_surface(mi, mi->surfaces.size() - 1);
	}
	mi->dirty = false;
}

void MeshStorage::_mesh_instance_add_surface(MeshInstance *mi, Mesh *mesh, uint32_t in_surface) {
	if (mesh->blend_shape_count > 0) {
		mi->blend_weights.resize(mesh->blend_shape_count);
		for (uint32_t i = 0; i < mi->blend_weights.size(); i++) {
			mi->blend_weights[i] = 0.0;
		}
	}

	MeshInstance::Surface s;
	if ((mesh->blend_shape_count > 0 || (mesh->surfaces[in_surface]->format & RenderingSystemEnums::ARRAY_FORMAT_BONES)) && mesh->surfaces[in_surface]->vertex_buffer_size > 0) {
		// Cache surface properties
		s.format_cache = mesh->surfaces[in_surface]->format;
		if ((s.format_cache & (1ULL << RenderingSystemEnums::ARRAY_VERTEX))) {
			if (s.format_cache & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
				s.vertex_size_cache = 2;
			} else {
				s.vertex_size_cache = 3;
			}
			s.vertex_stride_cache = sizeof(float) * s.vertex_size_cache;
		}
		if ((s.format_cache & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
			s.vertex_normal_offset_cache = s.vertex_stride_cache;
			s.vertex_stride_cache += sizeof(uint32_t) * 2;
		}
		if ((s.format_cache & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
			s.vertex_tangent_offset_cache = s.vertex_stride_cache;
			s.vertex_stride_cache += sizeof(uint32_t) * 2;
		}

		int buffer_size = s.vertex_stride_cache * mesh->surfaces[in_surface]->vertex_count;

		// First buffer to be used for rendering. Final output of skeleton and blend shapes.
		// If motion vectors are enabled, a second buffer will be created on demand, and they'll be swapped every frame.
		glGenBuffers(1, &s.vertex_buffers[0]);
		glBindBuffer(GL_ARRAY_BUFFER, s.vertex_buffers[0]);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s.vertex_buffers[0], buffer_size, nullptr, GL_DYNAMIC_DRAW, "MeshInstance vertex buffer");
		if (mesh->blend_shape_count > 0) {
			// Ping-Pong buffers for processing blendshapes.
			glGenBuffers(2, s.blend_shape_vertex_buffers);
			for (uint32_t i = 0; i < 2; i++) {
				glBindBuffer(GL_ARRAY_BUFFER, s.blend_shape_vertex_buffers[i]);
				GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, s.blend_shape_vertex_buffers[i], buffer_size, nullptr, GL_DYNAMIC_DRAW, "MeshInstance process buffer[" + itos(i) + "]");
			}
		}
		glBindBuffer(GL_ARRAY_BUFFER, 0); //unbind
	}

	mi->surfaces.push_back(s);
	mi->dirty = true;
}

void MeshStorage::_mesh_instance_remove_surface(MeshInstance *mi, int in_surface) {
	MeshInstance::Surface &surface = mi->surfaces[in_surface];

	if (surface.version_count != 0) {
		for (uint32_t j = 0; j < surface.version_count; j++) {
			glDeleteVertexArrays(1, &surface.versions[j].vertex_array);
			surface.versions[j].vertex_array = 0;
		}
		heap_free(surface.versions);
	}

	if (surface.blend_shape_vertex_buffers[0] != 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(surface.blend_shape_vertex_buffers[0]);
		GLES3::Utilities::get_singleton()->buffer_free_data(surface.blend_shape_vertex_buffers[1]);
		surface.blend_shape_vertex_buffers[0] = 0;
		surface.blend_shape_vertex_buffers[1] = 0;
	}

	for (int i = 0; i < 2; i++) {
		if (surface.vertex_buffers[i] != 0) {
			GLES3::Utilities::get_singleton()->buffer_free_data(surface.vertex_buffers[i]);
			surface.vertex_buffers[i] = 0;
		}
	}

	mi->surfaces.remove_at(in_surface);

	if (mi->surfaces.is_empty()) {
		mi->blend_weights.clear();
		mi->weights_dirty = false;
		mi->skeleton_version = 0;
	}
	mi->dirty = true;
}

void MeshStorage::mesh_instance_check_for_update(RID in_mesh_instance) {
	MeshInstance *mi = mesh_instance_owner.get_or_null(in_mesh_instance);

	bool needs_update = mi->dirty;

	if (mi->array_update_list.in_list()) {
		return;
	}

	if (!needs_update && mi->skeleton.is_valid()) {
		Skeleton *sk = skeleton_owner.get_or_null(mi->skeleton);
		if (sk && sk->version != mi->skeleton_version) {
			needs_update = true;
		}
	}

	if (needs_update) {
		dirty_mesh_instance_arrays.add(&mi->array_update_list);
	}
}

void MeshStorage::mesh_instance_set_canvas_item_transform(RID in_mesh_instance, const Transform2D &in_transform) {
	MeshInstance *mi = mesh_instance_owner.get_or_null(in_mesh_instance);
	mi->canvas_item_transform_2d = in_transform;
}

void MeshStorage::_blend_shape_bind_mesh_instance_buffer(MeshInstance *in_mi, uint32_t in_surface) {
	glBindBuffer(GL_ARRAY_BUFFER, in_mi->surfaces[in_surface].blend_shape_vertex_buffers[0]);

	if ((in_mi->surfaces[in_surface].format_cache & (1ULL << RenderingSystemEnums::ARRAY_VERTEX))) {
		glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_VERTEX);
		glVertexAttribPointer(RenderingSystemEnums::ARRAY_VERTEX, in_mi->surfaces[in_surface].vertex_size_cache, GL_FLOAT, GL_FALSE, in_mi->surfaces[in_surface].vertex_stride_cache, CAST_INT_TO_UCHAR_PTR(0));
	} else {
		glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_VERTEX);
	}
	if ((in_mi->surfaces[in_surface].format_cache & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
		glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_NORMAL);
		glVertexAttribIPointer(RenderingSystemEnums::ARRAY_NORMAL, 2, GL_UNSIGNED_INT, in_mi->surfaces[in_surface].vertex_stride_cache, CAST_INT_TO_UCHAR_PTR(in_mi->surfaces[in_surface].vertex_normal_offset_cache));
	} else {
		glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_NORMAL);
	}
	if ((in_mi->surfaces[in_surface].format_cache & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
		glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_TANGENT);
		glVertexAttribIPointer(RenderingSystemEnums::ARRAY_TANGENT, 2, GL_UNSIGNED_INT, in_mi->surfaces[in_surface].vertex_stride_cache, CAST_INT_TO_UCHAR_PTR(in_mi->surfaces[in_surface].vertex_tangent_offset_cache));
	} else {
		glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_TANGENT);
	}
}

void MeshStorage::_compute_skeleton(MeshInstance *in_mi, Skeleton *in_sk, uint32_t in_surface) {
	// Add in the bones and weights.
	glBindBuffer(GL_ARRAY_BUFFER, in_mi->mesh->surfaces[in_surface]->skin_buffer);

	bool use_8_weights = in_mi->surfaces[in_surface].format_cache & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	int skin_stride = sizeof(int16_t) * (use_8_weights ? 16 : 8);
	glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_BONES);
	glVertexAttribIPointer(RenderingSystemEnums::ARRAY_BONES, 4, GL_UNSIGNED_SHORT, skin_stride, CAST_INT_TO_UCHAR_PTR(0));
	if (use_8_weights) {
		glEnableVertexAttribArray(11);
		glVertexAttribIPointer(11, 4, GL_UNSIGNED_SHORT, skin_stride, CAST_INT_TO_UCHAR_PTR(4 * sizeof(uint16_t)));
		glEnableVertexAttribArray(12);
		glVertexAttribPointer(12, 4, GL_UNSIGNED_SHORT, GL_TRUE, skin_stride, CAST_INT_TO_UCHAR_PTR(8 * sizeof(uint16_t)));
		glEnableVertexAttribArray(13);
		glVertexAttribPointer(13, 4, GL_UNSIGNED_SHORT, GL_TRUE, skin_stride, CAST_INT_TO_UCHAR_PTR(12 * sizeof(uint16_t)));
	} else {
		glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_WEIGHTS);
		glVertexAttribPointer(RenderingSystemEnums::ARRAY_WEIGHTS, 4, GL_UNSIGNED_SHORT, GL_TRUE, skin_stride, CAST_INT_TO_UCHAR_PTR(4 * sizeof(uint16_t)));
	}

	glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, in_mi->surfaces[in_surface].vertex_buffers[in_mi->surfaces[in_surface].current_vertex_buffer]);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, in_sk->transforms_texture);

	glBeginTransformFeedback(GL_POINTS);
	glDrawArrays(GL_POINTS, 0, in_mi->mesh->surfaces[in_surface]->vertex_count);
	glEndTransformFeedback();

	glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_BONES);
	glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_WEIGHTS);
	glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_BONES + 2);
	glDisableVertexAttribArray(RenderingSystemEnums::ARRAY_WEIGHTS + 2);
	glBindVertexArray(0);
	glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, 0);
}

void MeshStorage::update_mesh_instances() {
	if (dirty_mesh_instance_arrays.first() == nullptr) {
		return; //nothing to do
	}

	glEnable(GL_RASTERIZER_DISCARD);
	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
	// Process skeletons and blend shapes using transform feedback
	while (dirty_mesh_instance_arrays.first()) {
		MeshInstance *mi = dirty_mesh_instance_arrays.first()->self();

		bool uses_motion_vectors = RSG::viewport->get_num_viewports_with_motion_vectors() > 0;
		int frame = RSG::rasterizer->get_frame_number();
		if (uses_motion_vectors) {
			for (uint32_t i = 0; i < mi->surfaces.size(); i++) {
				mi->surfaces[i].prev_vertex_buffer = mi->surfaces[i].current_vertex_buffer;

				if (frame - mi->surfaces[i].last_change == 1) {
					// Previous buffer's data can only be one frame old to be able to use motion vectors.
					uint32_t new_buffer_index = mi->surfaces[i].current_vertex_buffer ^ 1;

					if (mi->surfaces[i].vertex_buffers[new_buffer_index] == 0) {
						// Create the new vertex buffer on demand where the result for the current frame will be stored.
						GLuint new_vertex_buffer = 0;
						GLES3::Mesh::Surface *surface = mi->mesh->surfaces[i];
						int buffer_size = mi->surfaces[i].vertex_stride_cache * surface->vertex_count;
						glGenBuffers(1, &new_vertex_buffer);
						glBindBuffer(GL_ARRAY_BUFFER, new_vertex_buffer);
						GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, new_vertex_buffer, buffer_size, nullptr, (surface->format & RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW, "Secondary mesh vertex buffer");
						glBindBuffer(GL_ARRAY_BUFFER, 0);

						mi->surfaces[i].vertex_buffers[new_buffer_index] = new_vertex_buffer;
					}

					mi->surfaces[i].current_vertex_buffer = new_buffer_index;
				}

				mi->surfaces[i].last_change = frame;
			}
		}

		Skeleton *sk = skeleton_owner.get_or_null(mi->skeleton);

		// Precompute base weight if using blend shapes.
		float base_weight = 1.0;
		if (mi->surfaces.size() && mi->mesh->blend_shape_count && mi->mesh->blend_shape_mode == RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED) {
			for (uint32_t i = 0; i < mi->mesh->blend_shape_count; i++) {
				base_weight -= mi->blend_weights[i];
			}
		}

		for (uint32_t i = 0; i < mi->surfaces.size(); i++) {
			if (mi->surfaces[i].vertex_buffers[mi->surfaces[i].current_vertex_buffer] == 0) {
				continue;
			}

			bool array_is_2d = mi->surfaces[i].format_cache & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES;
			bool can_use_skeleton = sk != nullptr && sk->use_2d == array_is_2d && (mi->surfaces[i].format_cache & RenderingSystemEnums::ARRAY_FORMAT_BONES);
			bool use_8_weights = mi->surfaces[i].format_cache & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;

			// Always process blend shapes first.
			if (mi->mesh->blend_shape_count) {
				SkeletonShaderGLES3::ShaderVariant variant = SkeletonShaderGLES3::MODE_BASE_PASS;
				uint64_t specialization = 0;
				specialization |= array_is_2d ? (uint64_t)SkeletonShaderGLES3::MODE_2D : 0;
				specialization |= SkeletonShaderGLES3::USE_BLEND_SHAPES;
				if (!array_is_2d) {
					if ((mi->surfaces[i].format_cache & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
						specialization |= SkeletonShaderGLES3::USE_NORMAL;
					}
					if ((mi->surfaces[i].format_cache & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
						specialization |= SkeletonShaderGLES3::USE_TANGENT;
					}
				}

				bool success = skeleton_shader.shader.version_bind_shader(skeleton_shader.shader_version, variant, specialization);
				if (!success) {
					continue;
				}

				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_WEIGHT, base_weight, skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_SHAPE_COUNT, float(mi->mesh->blend_shape_count), skeleton_shader.shader_version, variant, specialization);

				glBindBuffer(GL_ARRAY_BUFFER, 0);
				GLuint vertex_array_gl = 0;
				uint64_t mask = RenderingSystemEnums::ARRAY_FORMAT_VERTEX | RenderingSystemEnums::ARRAY_FORMAT_NORMAL | RenderingSystemEnums::ARRAY_FORMAT_VERTEX;
				uint64_t format = mi->mesh->surfaces[i]->format & mask; // Format should only have vertex, normal, tangent (as necessary).
				mesh_surface_get_vertex_arrays_and_format(mi->mesh->surfaces[i], format, false, vertex_array_gl);
				glBindVertexArray(vertex_array_gl);
				glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, mi->surfaces[i].blend_shape_vertex_buffers[0]);
				glBeginTransformFeedback(GL_POINTS);
				glDrawArrays(GL_POINTS, 0, mi->mesh->surfaces[i]->vertex_count);
				glEndTransformFeedback();

				variant = SkeletonShaderGLES3::MODE_BLEND_PASS;
				success = skeleton_shader.shader.version_bind_shader(skeleton_shader.shader_version, variant, specialization);
				if (!success) {
					continue;
				}

				//Do the last blend shape separately, as it can be combined with the skeleton pass.
				for (uint32_t bs = 0; bs < mi->mesh->blend_shape_count - 1; bs++) {
					float weight = mi->blend_weights[bs];

					if (Math::is_zero_approx(weight)) {
						//not bother with this one
						continue;
					}
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_WEIGHT, weight, skeleton_shader.shader_version, variant, specialization);
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_SHAPE_COUNT, float(mi->mesh->blend_shape_count), skeleton_shader.shader_version, variant, specialization);

					// Ensure the skeleton shader outputs to the correct (current) VBO.

					glBindVertexArray(mi->mesh->surfaces[i]->blend_shapes[bs].vertex_array);
					_blend_shape_bind_mesh_instance_buffer(mi, i);
					glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, mi->surfaces[i].blend_shape_vertex_buffers[1]);

					glBeginTransformFeedback(GL_POINTS);
					glDrawArrays(GL_POINTS, 0, mi->mesh->surfaces[i]->vertex_count);
					glEndTransformFeedback();

					SWAP(mi->surfaces[i].blend_shape_vertex_buffers[0], mi->surfaces[i].blend_shape_vertex_buffers[1]);
				}
				uint32_t bs = mi->mesh->blend_shape_count - 1;

				float weight = mi->blend_weights[bs];

				glBindVertexArray(mi->mesh->surfaces[i]->blend_shapes[bs].vertex_array);
				_blend_shape_bind_mesh_instance_buffer(mi, i);

				specialization |= can_use_skeleton ? (uint64_t)SkeletonShaderGLES3::USE_SKELETON : 0;
				specialization |= (can_use_skeleton && use_8_weights) ? (uint64_t)SkeletonShaderGLES3::USE_EIGHT_WEIGHTS : 0;
				specialization |= SkeletonShaderGLES3::FINAL_PASS;
				success = skeleton_shader.shader.version_bind_shader(skeleton_shader.shader_version, variant, specialization);
				if (!success) {
					continue;
				}

				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_WEIGHT, weight, skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::BLEND_SHAPE_COUNT, float(mi->mesh->blend_shape_count), skeleton_shader.shader_version, variant, specialization);

				if (can_use_skeleton) {
					Transform2D transform = mi->canvas_item_transform_2d.affine_inverse() * sk->base_transform_2d;
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_X, transform[0], skeleton_shader.shader_version, variant, specialization);
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_Y, transform[1], skeleton_shader.shader_version, variant, specialization);
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_OFFSET, transform[2], skeleton_shader.shader_version, variant, specialization);

					Transform2D inverse_transform = transform.affine_inverse();
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_X, inverse_transform[0], skeleton_shader.shader_version, variant, specialization);
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_Y, inverse_transform[1], skeleton_shader.shader_version, variant, specialization);
					skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_OFFSET, inverse_transform[2], skeleton_shader.shader_version, variant, specialization);

					// Do last blendshape in the same pass as the Skeleton.
					_compute_skeleton(mi, sk, i);
					can_use_skeleton = false;
				} else {
					// Do last blendshape by itself and prepare vertex data for use by the renderer.
					glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, mi->surfaces[i].vertex_buffers[mi->surfaces[i].current_vertex_buffer]);

					glBeginTransformFeedback(GL_POINTS);
					glDrawArrays(GL_POINTS, 0, mi->mesh->surfaces[i]->vertex_count);
					glEndTransformFeedback();
				}

				glBindVertexArray(0);
				glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, 0);
			}

			// This branch should only execute when Skeleton is run by itself.
			if (can_use_skeleton) {
				SkeletonShaderGLES3::ShaderVariant variant = SkeletonShaderGLES3::MODE_BASE_PASS;
				uint64_t specialization = 0;
				specialization |= array_is_2d ? (uint64_t)SkeletonShaderGLES3::MODE_2D : 0;
				specialization |= SkeletonShaderGLES3::USE_SKELETON;
				specialization |= SkeletonShaderGLES3::FINAL_PASS;
				specialization |= use_8_weights ? (uint64_t)SkeletonShaderGLES3::USE_EIGHT_WEIGHTS : 0;
				if (!array_is_2d) {
					if ((mi->surfaces[i].format_cache & (1ULL << RenderingSystemEnums::ARRAY_NORMAL))) {
						specialization |= SkeletonShaderGLES3::USE_NORMAL;
					}
					if ((mi->surfaces[i].format_cache & (1ULL << RenderingSystemEnums::ARRAY_TANGENT))) {
						specialization |= SkeletonShaderGLES3::USE_TANGENT;
					}
				}

				bool success = skeleton_shader.shader.version_bind_shader(skeleton_shader.shader_version, variant, specialization);
				if (!success) {
					continue;
				}

				Transform2D transform = mi->canvas_item_transform_2d.affine_inverse() * sk->base_transform_2d;
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_X, transform[0], skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_Y, transform[1], skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::SKELETON_TRANSFORM_OFFSET, transform[2], skeleton_shader.shader_version, variant, specialization);

				Transform2D inverse_transform = transform.affine_inverse();
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_X, inverse_transform[0], skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_Y, inverse_transform[1], skeleton_shader.shader_version, variant, specialization);
				skeleton_shader.shader.version_set_uniform(SkeletonShaderGLES3::INVERSE_TRANSFORM_OFFSET, inverse_transform[2], skeleton_shader.shader_version, variant, specialization);

				GLuint vertex_array_gl = 0;
				uint64_t mask = RenderingSystemEnums::ARRAY_FORMAT_VERTEX | RenderingSystemEnums::ARRAY_FORMAT_NORMAL | RenderingSystemEnums::ARRAY_FORMAT_VERTEX;
				uint64_t format = mi->mesh->surfaces[i]->format & mask; // Format should only have vertex, normal, tangent (as necessary).
				mesh_surface_get_vertex_arrays_and_format(mi->mesh->surfaces[i], format, false, vertex_array_gl);
				glBindVertexArray(vertex_array_gl);
				_compute_skeleton(mi, sk, i);
			}
		}
		mi->dirty = false;
		if (sk) {
			mi->skeleton_version = sk->version;
		}
		dirty_mesh_instance_arrays.remove(&mi->array_update_list);
	}
	glDisable(GL_RASTERIZER_DISCARD);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
}

/* MULTIMESH API */

RID MeshStorage::_multimesh_allocate() {
	return multimesh_owner.allocate_rid();
}

void MeshStorage::_multimesh_initialize(RID in_rid) {
	multimesh_owner.initialize_rid(in_rid, MultiMesh());
}

void MeshStorage::_multimesh_free(RID in_rid) {
	// Remove from interpolator.
	_interpolation_data.notify_free_multimesh(in_rid);
	_update_dirty_multimeshes();
	multimesh_allocate_data(in_rid, 0, RenderingSystemEnums::MULTIMESH_TRANSFORM_2D);
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_rid);
	multimesh->dependency.deleted_notify(in_rid);
	multimesh_owner.free(in_rid);
}

void MeshStorage::_multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors, bool in_use_custom_data, bool in_use_indirect) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);

	if (multimesh->instances == in_instances && multimesh->xform_format == in_transform_format && multimesh->uses_colors == in_use_colors && multimesh->uses_custom_data == in_use_custom_data) {
		return;
	}

	for (int i = 0; i < 2; i++) {
		if (multimesh->buffer[i] != 0) {
			GLES3::Utilities::get_singleton()->buffer_free_data(multimesh->buffer[i]);
			multimesh->buffer[i] = 0;
		}
	}

	if (multimesh->data_cache_dirty_regions) {
		heap_delete_array(multimesh->data_cache_dirty_regions);
		multimesh->data_cache_dirty_regions = nullptr;
		multimesh->data_cache_used_dirty_regions = 0;
	}

	// If we have either color or custom data, reserve space for both to make data handling logic simpler.
	// This way we can always treat them both as a single, compressed uvec4.
	int color_and_custom_strides = (in_use_colors || in_use_custom_data) ? 2 : 0;

	multimesh->instances = in_instances;
	multimesh->xform_format = in_transform_format;
	multimesh->uses_colors = in_use_colors;
	multimesh->color_offset_cache = in_transform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12;
	multimesh->uses_custom_data = in_use_custom_data;
	multimesh->custom_data_offset_cache = multimesh->color_offset_cache + color_and_custom_strides;
	multimesh->stride_cache = multimesh->custom_data_offset_cache + color_and_custom_strides;
	multimesh->buffer_set = false;

	multimesh->data_cache = Vector<float>();
	multimesh->aabb = AABB();
	multimesh->aabb_dirty = false;
	multimesh->visible_instances = MIN(multimesh->visible_instances, multimesh->instances);

	if (multimesh->instances) {
		uint32_t buffer_size = multimesh->instances * multimesh->stride_cache * sizeof(float);

		LocalVector<uint8_t> zeros;
		zeros.resize_initialized(buffer_size);

		glGenBuffers(1, &multimesh->buffer[0]);
		glBindBuffer(GL_ARRAY_BUFFER, multimesh->buffer[0]);
		GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, multimesh->buffer[0], buffer_size, zeros.ptr(), GL_STATIC_DRAW, "MultiMesh buffer");
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MULTIMESH);
}

int MeshStorage::_multimesh_get_instance_count(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, 0);
	return multimesh->instances;
}

void MeshStorage::_multimesh_set_mesh(RID in_multimesh, RID in_mesh) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	if (multimesh->mesh == in_mesh || in_mesh.is_null()) {
		return;
	}
	multimesh->mesh = in_mesh;

	if (multimesh->instances == 0) {
		return;
	}

	if (multimesh->data_cache.size()) {
		//we have a data cache, just mark it dirty
		_multimesh_mark_all_dirty(multimesh, false, true);
	} else if (multimesh->instances) {
		// Need to re-create AABB. Unfortunately, calling this has a penalty.
		if (multimesh->buffer_set) {
			Vector<uint8_t> buffer = Utilities::buffer_get_data(GL_ARRAY_BUFFER, multimesh->buffer[multimesh->current_buffer], multimesh->instances * multimesh->stride_cache * sizeof(float));
			const uint8_t *r = buffer.ptr();
			const float *data = (const float *)r;
			_multimesh_re_create_aabb(multimesh, data, multimesh->instances);
		}
	}

	multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
}

#define MULTIMESH_DIRTY_REGION_SIZE 512

void MeshStorage::_multimesh_make_local(MultiMesh *multimesh) const {
	if (multimesh->data_cache.size() > 0 || multimesh->instances == 0) {
		return; //already local
	}
	RETURN_IF(multimesh->data_cache.size() > 0);
	// this means that the user wants to load/save individual elements,
	// for this, the data must reside on CPU, so just copy it there.
	multimesh->data_cache.resize(multimesh->instances * multimesh->stride_cache);
	{
		float *w = multimesh->data_cache.ptrw();

		if (multimesh->buffer_set) {
			Vector<uint8_t> buffer = Utilities::buffer_get_data(GL_ARRAY_BUFFER, multimesh->buffer[multimesh->current_buffer], multimesh->instances * multimesh->stride_cache * sizeof(float));

			{
				const uint8_t *r = buffer.ptr();
				memcpy(w, r, buffer.size());
			}
		} else {
			memset(w, 0, (size_t)multimesh->instances * multimesh->stride_cache * sizeof(float));
		}
	}
	uint32_t data_cache_dirty_region_count = Math::division_round_up(multimesh->instances, MULTIMESH_DIRTY_REGION_SIZE);
	multimesh->data_cache_dirty_regions = heap_new_array(bool, data_cache_dirty_region_count);
	for (uint32_t i = 0; i < data_cache_dirty_region_count; i++) {
		multimesh->data_cache_dirty_regions[i] = false;
	}
	multimesh->data_cache_used_dirty_regions = 0;
}

void MeshStorage::_multimesh_mark_dirty(MultiMesh *multimesh, int in_index, bool in_aabb_arg) {
	uint32_t region_index = in_index / MULTIMESH_DIRTY_REGION_SIZE;
#ifdef DEBUG_ENABLED
	uint32_t data_cache_dirty_region_count = Math::division_round_up(multimesh->instances, MULTIMESH_DIRTY_REGION_SIZE);
	RETURN_IF_BAD_UNSIGNED_INDEX(region_index, data_cache_dirty_region_count); //bug
#endif
	if (!multimesh->data_cache_dirty_regions[region_index]) {
		multimesh->data_cache_dirty_regions[region_index] = true;
		multimesh->data_cache_used_dirty_regions++;
	}

	if (in_aabb_arg) {
		multimesh->aabb_dirty = true;
	}

	if (!multimesh->dirty) {
		multimesh->dirty_list = multimesh_dirty_list;
		multimesh_dirty_list = multimesh;
		multimesh->dirty = true;
	}
}

void MeshStorage::_multimesh_mark_all_dirty(MultiMesh *multimesh, bool in_data_arg, bool in_aabb_arg) {
	if (in_data_arg) {
		uint32_t data_cache_dirty_region_count = Math::division_round_up(multimesh->instances, MULTIMESH_DIRTY_REGION_SIZE);

		for (uint32_t i = 0; i < data_cache_dirty_region_count; i++) {
			if (!multimesh->data_cache_dirty_regions[i]) {
				multimesh->data_cache_dirty_regions[i] = true;
				multimesh->data_cache_used_dirty_regions++;
			}
		}
	}

	if (in_aabb_arg) {
		multimesh->aabb_dirty = true;
	}

	if (!multimesh->dirty) {
		multimesh->dirty_list = multimesh_dirty_list;
		multimesh_dirty_list = multimesh;
		multimesh->dirty = true;
	}
}

void MeshStorage::_multimesh_re_create_aabb(MultiMesh *multimesh, const float *in_data_arg, int in_instances) {
	RETURN_IF(multimesh->mesh.is_null());
	if (multimesh->custom_aabb != AABB()) {
		return;
	}
	AABB aabb;
	AABB mesh_aabb = mesh_get_aabb(multimesh->mesh);
	for (int i = 0; i < in_instances; i++) {
		const float *data = in_data_arg + multimesh->stride_cache * i;
		Transform3D t;

		if (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_3D) {
			t.basis.rows[0][0] = data[0];
			t.basis.rows[0][1] = data[1];
			t.basis.rows[0][2] = data[2];
			t.origin.x = data[3];
			t.basis.rows[1][0] = data[4];
			t.basis.rows[1][1] = data[5];
			t.basis.rows[1][2] = data[6];
			t.origin.y = data[7];
			t.basis.rows[2][0] = data[8];
			t.basis.rows[2][1] = data[9];
			t.basis.rows[2][2] = data[10];
			t.origin.z = data[11];

		} else {
			t.basis.rows[0][0] = data[0];
			t.basis.rows[0][1] = data[1];
			t.origin.x = data[3];

			t.basis.rows[1][0] = data[4];
			t.basis.rows[1][1] = data[5];
			t.origin.y = data[7];
		}

		if (i == 0) {
			aabb = t.xform(mesh_aabb);
		} else {
			aabb.merge_with(t.xform(mesh_aabb));
		}
	}

	multimesh->aabb = aabb;
}

void MeshStorage::_multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	RETURN_IF_BAD_INDEX(in_index, multimesh->instances);
	RETURN_IF(multimesh->xform_format != RenderingSystemEnums::MULTIMESH_TRANSFORM_3D);

	_multimesh_make_local(multimesh);

	{
		float *w = multimesh->data_cache.ptrw();

		float *dataptr = w + in_index * multimesh->stride_cache;

		dataptr[0] = in_transform.basis.rows[0][0];
		dataptr[1] = in_transform.basis.rows[0][1];
		dataptr[2] = in_transform.basis.rows[0][2];
		dataptr[3] = in_transform.origin.x;
		dataptr[4] = in_transform.basis.rows[1][0];
		dataptr[5] = in_transform.basis.rows[1][1];
		dataptr[6] = in_transform.basis.rows[1][2];
		dataptr[7] = in_transform.origin.y;
		dataptr[8] = in_transform.basis.rows[2][0];
		dataptr[9] = in_transform.basis.rows[2][1];
		dataptr[10] = in_transform.basis.rows[2][2];
		dataptr[11] = in_transform.origin.z;
	}

	_multimesh_mark_dirty(multimesh, in_index, true);
}

void MeshStorage::_multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	RETURN_IF_BAD_INDEX(in_index, multimesh->instances);
	RETURN_IF(multimesh->xform_format != RenderingSystemEnums::MULTIMESH_TRANSFORM_2D);

	_multimesh_make_local(multimesh);

	{
		float *w = multimesh->data_cache.ptrw();

		float *dataptr = w + in_index * multimesh->stride_cache;

		dataptr[0] = in_transform.columns[0][0];
		dataptr[1] = in_transform.columns[1][0];
		dataptr[2] = 0;
		dataptr[3] = in_transform.columns[2][0];
		dataptr[4] = in_transform.columns[0][1];
		dataptr[5] = in_transform.columns[1][1];
		dataptr[6] = 0;
		dataptr[7] = in_transform.columns[2][1];
	}

	_multimesh_mark_dirty(multimesh, in_index, true);
}

void MeshStorage::_multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	RETURN_IF_BAD_INDEX(in_index, multimesh->instances);
	RETURN_IF(!multimesh->uses_colors);

	_multimesh_make_local(multimesh);

	{
		// Colors are packed into 2 floats.
		float *w = multimesh->data_cache.ptrw();

		float *dataptr = w + in_index * multimesh->stride_cache + multimesh->color_offset_cache;
		uint16_t val[4] = { Math::make_half_float(in_color.r), Math::make_half_float(in_color.g), Math::make_half_float(in_color.b), Math::make_half_float(in_color.a) };
		memcpy(dataptr, val, 2 * 4);
	}

	_multimesh_mark_dirty(multimesh, in_index, false);
}

void MeshStorage::_multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	RETURN_IF_BAD_INDEX(in_index, multimesh->instances);
	RETURN_IF(!multimesh->uses_custom_data);

	_multimesh_make_local(multimesh);

	{
		float *w = multimesh->data_cache.ptrw();

		float *dataptr = w + in_index * multimesh->stride_cache + multimesh->custom_data_offset_cache;
		uint16_t val[4] = { Math::make_half_float(in_color.r), Math::make_half_float(in_color.g), Math::make_half_float(in_color.b), Math::make_half_float(in_color.a) };
		memcpy(dataptr, val, 2 * 4);
	}

	_multimesh_mark_dirty(multimesh, in_index, false);
}

RID MeshStorage::_multimesh_get_mesh(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, RID());

	return multimesh->mesh;
}

void MeshStorage::_multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	multimesh->custom_aabb = in_aabb_arg;
	multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

AABB MeshStorage::_multimesh_get_custom_aabb(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, AABB());
	return multimesh->custom_aabb;
}

AABB MeshStorage::_multimesh_get_aabb(RID in_multimesh) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, AABB());
	if (multimesh->custom_aabb != AABB()) {
		return multimesh->custom_aabb;
	}
	if (multimesh->aabb_dirty) {
		_update_dirty_multimeshes();
	}
	return multimesh->aabb;
}

Transform3D MeshStorage::_multimesh_instance_get_transform(RID in_multimesh, int in_index) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Transform3D());
	RETURN_VALUE_IF_BAD_INDEX(in_index, multimesh->instances, Transform3D());
	RETURN_VALUE_IF(multimesh->xform_format != RenderingSystemEnums::MULTIMESH_TRANSFORM_3D, Transform3D());

	_multimesh_make_local(multimesh);

	Transform3D t;
	{
		const float *r = multimesh->data_cache.ptr();

		const float *dataptr = r + in_index * multimesh->stride_cache;

		t.basis.rows[0][0] = dataptr[0];
		t.basis.rows[0][1] = dataptr[1];
		t.basis.rows[0][2] = dataptr[2];
		t.origin.x = dataptr[3];
		t.basis.rows[1][0] = dataptr[4];
		t.basis.rows[1][1] = dataptr[5];
		t.basis.rows[1][2] = dataptr[6];
		t.origin.y = dataptr[7];
		t.basis.rows[2][0] = dataptr[8];
		t.basis.rows[2][1] = dataptr[9];
		t.basis.rows[2][2] = dataptr[10];
		t.origin.z = dataptr[11];
	}

	return t;
}

Transform2D MeshStorage::_multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Transform2D());
	RETURN_VALUE_IF_BAD_INDEX(in_index, multimesh->instances, Transform2D());
	RETURN_VALUE_IF(multimesh->xform_format != RenderingSystemEnums::MULTIMESH_TRANSFORM_2D, Transform2D());

	_multimesh_make_local(multimesh);

	Transform2D t;
	{
		const float *r = multimesh->data_cache.ptr();

		const float *dataptr = r + in_index * multimesh->stride_cache;

		t.columns[0][0] = dataptr[0];
		t.columns[1][0] = dataptr[1];
		t.columns[2][0] = dataptr[3];
		t.columns[0][1] = dataptr[4];
		t.columns[1][1] = dataptr[5];
		t.columns[2][1] = dataptr[7];
	}

	return t;
}

Color MeshStorage::_multimesh_instance_get_color(RID in_multimesh, int in_index) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Color());
	RETURN_VALUE_IF_BAD_INDEX(in_index, multimesh->instances, Color());
	RETURN_VALUE_IF(!multimesh->uses_colors, Color());

	_multimesh_make_local(multimesh);

	Color c;
	{
		const float *r = multimesh->data_cache.ptr();

		const float *dataptr = r + in_index * multimesh->stride_cache + multimesh->color_offset_cache;
		uint16_t raw_data[4];
		memcpy(raw_data, dataptr, 2 * 4);
		c.r = Math::half_to_float(raw_data[0]);
		c.g = Math::half_to_float(raw_data[1]);
		c.b = Math::half_to_float(raw_data[2]);
		c.a = Math::half_to_float(raw_data[3]);
	}

	return c;
}

Color MeshStorage::_multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Color());
	RETURN_VALUE_IF_BAD_INDEX(in_index, multimesh->instances, Color());
	RETURN_VALUE_IF(!multimesh->uses_custom_data, Color());

	_multimesh_make_local(multimesh);

	Color c;
	{
		const float *r = multimesh->data_cache.ptr();

		const float *dataptr = r + in_index * multimesh->stride_cache + multimesh->custom_data_offset_cache;
		uint16_t raw_data[4];
		memcpy(raw_data, dataptr, 2 * 4);
		c.r = Math::half_to_float(raw_data[0]);
		c.g = Math::half_to_float(raw_data[1]);
		c.b = Math::half_to_float(raw_data[2]);
		c.a = Math::half_to_float(raw_data[3]);
	}

	return c;
}

void MeshStorage::_multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);

	// Assign data to previous buffer if motion vectors are used, that data will be made current in _update_dirty_multimeshes().
	bool uses_motion_vectors = RSG::viewport->get_num_viewports_with_motion_vectors() > 0;
	int buffer_index = uses_motion_vectors ? multimesh->prev_buffer : multimesh->current_buffer;

	if (multimesh->uses_colors || multimesh->uses_custom_data) {
		// Color and custom need to be packed so copy buffer to data_cache and pack.

		_multimesh_make_local(multimesh);

		uint32_t old_stride = multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12;
		old_stride += multimesh->uses_colors ? 4 : 0;
		old_stride += multimesh->uses_custom_data ? 4 : 0;
		RETURN_IF(in_buffer_arg.size() != (multimesh->instances * (int)old_stride));

		multimesh->data_cache = in_buffer_arg;

		float *w = multimesh->data_cache.ptrw();

		for (int i = 0; i < multimesh->instances; i++) {
			{
				float *dataptr = w + i * old_stride;
				float *newptr = w + i * multimesh->stride_cache;
				float vals[8] = { dataptr[0], dataptr[1], dataptr[2], dataptr[3], dataptr[4], dataptr[5], dataptr[6], dataptr[7] };
				memcpy(newptr, vals, 8 * 4);
			}

			if (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_3D) {
				float *dataptr = w + i * old_stride + 8;
				float *newptr = w + i * multimesh->stride_cache + 8;
				float vals[8] = { dataptr[0], dataptr[1], dataptr[2], dataptr[3] };
				memcpy(newptr, vals, 4 * 4);
			}

			if (multimesh->uses_colors) {
				float *dataptr = w + i * old_stride + (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12);
				float *newptr = w + i * multimesh->stride_cache + multimesh->color_offset_cache;
				uint16_t val[4] = { Math::make_half_float(dataptr[0]), Math::make_half_float(dataptr[1]), Math::make_half_float(dataptr[2]), Math::make_half_float(dataptr[3]) };
				memcpy(newptr, val, 2 * 4);
			}
			if (multimesh->uses_custom_data) {
				float *dataptr = w + i * old_stride + (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12) + (multimesh->uses_colors ? 4 : 0);
				float *newptr = w + i * multimesh->stride_cache + multimesh->custom_data_offset_cache;
				uint16_t val[4] = { Math::make_half_float(dataptr[0]), Math::make_half_float(dataptr[1]), Math::make_half_float(dataptr[2]), Math::make_half_float(dataptr[3]) };
				memcpy(newptr, val, 2 * 4);
			}
		}

		multimesh->data_cache.resize(multimesh->instances * (int)multimesh->stride_cache);
		const float *r = multimesh->data_cache.ptr();
		glBindBuffer(GL_ARRAY_BUFFER, multimesh->buffer[buffer_index]);
		glBufferData(GL_ARRAY_BUFFER, multimesh->data_cache.size() * sizeof(float), r, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);

	} else {
		// If we have a data cache, just update it.
		if (multimesh->data_cache.size()) {
			multimesh->data_cache = in_buffer_arg;
		}

		// Only Transform is being used, so we can upload directly.
		RETURN_IF(in_buffer_arg.size() != (multimesh->instances * (int)multimesh->stride_cache));
		const float *r = in_buffer_arg.ptr();
		glBindBuffer(GL_ARRAY_BUFFER, multimesh->buffer[buffer_index]);
		glBufferData(GL_ARRAY_BUFFER, in_buffer_arg.size() * sizeof(float), r, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	multimesh->buffer_set = true;

	if (multimesh->data_cache.size() || multimesh->uses_colors || multimesh->uses_custom_data) {
		// Clear dirty since nothing will be dirty anymore.
		uint32_t data_cache_dirty_region_count = Math::division_round_up(multimesh->instances, MULTIMESH_DIRTY_REGION_SIZE);
		for (uint32_t i = 0; i < data_cache_dirty_region_count; i++) {
			multimesh->data_cache_dirty_regions[i] = false;
		}
		multimesh->data_cache_used_dirty_regions = 0;

		_multimesh_mark_all_dirty(multimesh, false, true); //update AABB
	} else if (multimesh->mesh.is_valid()) {
		//if we have a mesh set, we need to re-generate the AABB from the new data
		const float *data = in_buffer_arg.ptr();

		if (multimesh->custom_aabb == AABB()) {
			_multimesh_re_create_aabb(multimesh, data, multimesh->instances);
			multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
		}
	}
}

RID MeshStorage::_multimesh_get_command_buffer_rd_rid(RID in_multimesh) const {
	RETURN_VALUE_AFTER_ERROR_MSG(RID(), "GLES3 does not implement indirect multimeshes.");
}

RID MeshStorage::_multimesh_get_buffer_rd_rid(RID in_multimesh) const {
	RETURN_VALUE_AFTER_ERROR_MSG(RID(), "GLES3 does not contain a Rid for the multimesh buffer.");
}

Vector<float> MeshStorage::_multimesh_get_buffer(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Vector<float>());
	Vector<float> ret;
	if (multimesh->buffer[multimesh->current_buffer] == 0 || multimesh->instances == 0) {
		return Vector<float>();
	} else if (multimesh->data_cache.size()) {
		ret = multimesh->data_cache;
	} else {
		// Buffer not cached, so fetch from GPU memory. This can be a stalling operation, avoid whenever possible.

		Vector<uint8_t> buffer = Utilities::buffer_get_data(GL_ARRAY_BUFFER, multimesh->buffer[multimesh->current_buffer], multimesh->instances * multimesh->stride_cache * sizeof(float));
		ret.resize(multimesh->instances * multimesh->stride_cache);
		{
			float *w = ret.ptrw();
			const uint8_t *r = buffer.ptr();
			memcpy(w, r, buffer.size());
		}
	}
	if (multimesh->uses_colors || multimesh->uses_custom_data) {
		// Need to decompress buffer.
		uint32_t new_stride = multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12;
		new_stride += multimesh->uses_colors ? 4 : 0;
		new_stride += multimesh->uses_custom_data ? 4 : 0;

		Vector<float> decompressed;
		decompressed.resize(multimesh->instances * (int)new_stride);
		float *w = decompressed.ptrw();
		const float *r = ret.ptr();

		for (int i = 0; i < multimesh->instances; i++) {
			{
				float *newptr = w + i * new_stride;
				const float *oldptr = r + i * multimesh->stride_cache;
				float vals[8] = { oldptr[0], oldptr[1], oldptr[2], oldptr[3], oldptr[4], oldptr[5], oldptr[6], oldptr[7] };
				memcpy(newptr, vals, 8 * 4);
			}

			if (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_3D) {
				float *newptr = w + i * new_stride + 8;
				const float *oldptr = r + i * multimesh->stride_cache + 8;
				float vals[8] = { oldptr[0], oldptr[1], oldptr[2], oldptr[3] };
				memcpy(newptr, vals, 4 * 4);
			}

			if (multimesh->uses_colors) {
				float *newptr = w + i * new_stride + (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12);
				const float *oldptr = r + i * multimesh->stride_cache + multimesh->color_offset_cache;
				uint16_t raw_data[4];
				memcpy(raw_data, oldptr, 2 * 4);
				newptr[0] = Math::half_to_float(raw_data[0]);
				newptr[1] = Math::half_to_float(raw_data[1]);
				newptr[2] = Math::half_to_float(raw_data[2]);
				newptr[3] = Math::half_to_float(raw_data[3]);
			}
			if (multimesh->uses_custom_data) {
				float *newptr = w + i * new_stride + (multimesh->xform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12) + (multimesh->uses_colors ? 4 : 0);
				const float *oldptr = r + i * multimesh->stride_cache + multimesh->custom_data_offset_cache;
				uint16_t raw_data[4];
				memcpy(raw_data, oldptr, 2 * 4);
				newptr[0] = Math::half_to_float(raw_data[0]);
				newptr[1] = Math::half_to_float(raw_data[1]);
				newptr[2] = Math::half_to_float(raw_data[2]);
				newptr[3] = Math::half_to_float(raw_data[3]);
			}
		}
		return decompressed;
	} else {
		return ret;
	}
}

void MeshStorage::_multimesh_set_visible_instances(RID in_multimesh, int in_visible) {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	RETURN_IF(in_visible < -1 || in_visible > multimesh->instances);
	if (multimesh->visible_instances == in_visible) {
		return;
	}

	if (multimesh->data_cache.size()) {
		// There is a data cache, but we may need to update some sections.
		_multimesh_mark_all_dirty(multimesh, false, true);
		int start = multimesh->visible_instances >= 0 ? multimesh->visible_instances : multimesh->instances;
		for (int i = start; i < in_visible; i++) {
			_multimesh_mark_dirty(multimesh, i, true);
		}
	}

	multimesh->visible_instances = in_visible;

	multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MULTIMESH_VISIBLE_INSTANCES);
}

int MeshStorage::_multimesh_get_visible_instances(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, 0);
	return multimesh->visible_instances;
}

MeshStorage::MultiMeshInterpolator *MeshStorage::_multimesh_get_interpolator(RID in_multimesh) const {
	MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL_MSG(multimesh, nullptr, "Multimesh not found: " + itos(in_multimesh.get_id()));

	return &multimesh->interpolator;
}

void MeshStorage::_update_dirty_multimeshes() {
	while (multimesh_dirty_list) {
		MultiMesh *multimesh = multimesh_dirty_list;

		bool uses_motion_vectors = RSG::viewport->get_num_viewports_with_motion_vectors() > 0;
		if (uses_motion_vectors) {
			multimesh->prev_buffer = multimesh->current_buffer;
			uint32_t new_buffer_index = multimesh->current_buffer ^ 1;

			// Generate secondary buffer if it doesn't exist.
			if (multimesh->buffer[new_buffer_index] == 0 && multimesh->instances) {
				GLuint new_buffer = 0;
				glGenBuffers(1, &new_buffer);
				glBindBuffer(GL_ARRAY_BUFFER, new_buffer);
				GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_ARRAY_BUFFER, new_buffer, multimesh->instances * multimesh->stride_cache * sizeof(float), nullptr, GL_STATIC_DRAW, "MultiMesh secondary buffer");
				glBindBuffer(GL_ARRAY_BUFFER, 0);
				multimesh->buffer[new_buffer_index] = new_buffer;
			}

			multimesh->current_buffer = new_buffer_index;
			multimesh->last_change = RSG::rasterizer->get_frame_number();
		}

		_update_dirty_multimesh(multimesh, uses_motion_vectors);

		multimesh_dirty_list = multimesh->dirty_list;

		multimesh->dirty_list = nullptr;
		multimesh->dirty = false;
	}

	multimesh_dirty_list = nullptr;
}

void MeshStorage::_update_dirty_multimesh(MultiMesh *in_multimesh, bool in_uses_motion_vectors) {
	if (in_multimesh->data_cache.size()) { // May have been cleared, so only process if it exists.
		const float *data = in_multimesh->data_cache.ptr();

		uint32_t visible_instances = in_multimesh->visible_instances >= 0 ? in_multimesh->visible_instances : in_multimesh->instances;

		if (in_multimesh->data_cache_used_dirty_regions) {
			uint32_t data_cache_dirty_region_count = Math::division_round_up(in_multimesh->instances, (int)MULTIMESH_DIRTY_REGION_SIZE);
			uint32_t visible_region_count = visible_instances == 0 ? 0 : Math::division_round_up(visible_instances, (uint32_t)MULTIMESH_DIRTY_REGION_SIZE);

			GLint region_size = in_multimesh->stride_cache * MULTIMESH_DIRTY_REGION_SIZE * sizeof(float);

			if (in_multimesh->data_cache_used_dirty_regions > 32 || in_multimesh->data_cache_used_dirty_regions > visible_region_count / 2 || in_uses_motion_vectors) {
				// If there are too many dirty regions, the dirty regions represent the majority of visible regions, or motion vectors are used:
				// Just copy all, else transfer cost piles up too much.
				glBindBuffer(GL_ARRAY_BUFFER, in_multimesh->buffer[in_multimesh->current_buffer]);
				glBufferSubData(GL_ARRAY_BUFFER, 0, MIN(visible_region_count * region_size, in_multimesh->instances * in_multimesh->stride_cache * sizeof(float)), data);
				glBindBuffer(GL_ARRAY_BUFFER, 0);
			} else {
				// Not that many regions? Update them all.
				// TODO: profile the performance cost on low end
				glBindBuffer(GL_ARRAY_BUFFER, in_multimesh->buffer[in_multimesh->current_buffer]);
				for (uint32_t i = 0; i < visible_region_count; i++) {
					if (in_multimesh->data_cache_dirty_regions[i]) {
						GLint offset = i * region_size;
						GLint size = in_multimesh->stride_cache * (uint32_t)in_multimesh->instances * (uint32_t)sizeof(float);
						uint32_t region_start_index = in_multimesh->stride_cache * MULTIMESH_DIRTY_REGION_SIZE * i;
						glBufferSubData(GL_ARRAY_BUFFER, offset, MIN(region_size, size - offset), &data[region_start_index]);
					}
				}
				glBindBuffer(GL_ARRAY_BUFFER, 0);
			}

			for (uint32_t i = 0; i < data_cache_dirty_region_count; i++) {
				in_multimesh->data_cache_dirty_regions[i] = false;
			}

			in_multimesh->data_cache_used_dirty_regions = 0;
		}

		if (in_multimesh->aabb_dirty && in_multimesh->mesh.is_valid()) {
			in_multimesh->aabb_dirty = false;
			if (in_multimesh->custom_aabb == AABB()) {
				_multimesh_re_create_aabb(in_multimesh, data, visible_instances);
				in_multimesh->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
			}
		}
	}
}

void GLES3::MeshStorage::multimesh_vertex_attrib_setup(GLuint in_instance_buffer, uint32_t in_stride_arg, bool in_uses_format_2d, bool in_has_color_or_custom_data, int in_attrib_base_index) {
	glBindBuffer(GL_ARRAY_BUFFER, in_instance_buffer);

	glEnableVertexAttribArray(in_attrib_base_index + 0);
	glVertexAttribPointer(in_attrib_base_index + 0, 4, GL_FLOAT, GL_FALSE, in_stride_arg * sizeof(float), CAST_INT_TO_UCHAR_PTR(0));
	glVertexAttribDivisor(in_attrib_base_index + 0, 1);
	glEnableVertexAttribArray(in_attrib_base_index + 1);
	glVertexAttribPointer(in_attrib_base_index + 1, 4, GL_FLOAT, GL_FALSE, in_stride_arg * sizeof(float), CAST_INT_TO_UCHAR_PTR(sizeof(float) * 4));
	glVertexAttribDivisor(in_attrib_base_index + 1, 1);
	if (!in_uses_format_2d) {
		glEnableVertexAttribArray(in_attrib_base_index + 2);
		glVertexAttribPointer(in_attrib_base_index + 2, 4, GL_FLOAT, GL_FALSE, in_stride_arg * sizeof(float), CAST_INT_TO_UCHAR_PTR(sizeof(float) * 8));
		glVertexAttribDivisor(in_attrib_base_index + 2, 1);
	}

	if (in_has_color_or_custom_data) {
		uint32_t color_custom_offset = in_uses_format_2d ? 8 : 12;
		glEnableVertexAttribArray(in_attrib_base_index + 3);
		glVertexAttribIPointer(in_attrib_base_index + 3, 4, GL_UNSIGNED_INT, in_stride_arg * sizeof(float), CAST_INT_TO_UCHAR_PTR(color_custom_offset * sizeof(float)));
		glVertexAttribDivisor(in_attrib_base_index + 3, 1);
	} else {
		// Set all default instance color and custom data values to 1.0 or 0.0 using a compressed format.
		uint16_t zero = Math::make_half_float(0.0f);
		uint16_t one = Math::make_half_float(1.0f);
		GLuint default_color = (uint32_t(one) << 16) | one;
		GLuint default_custom = (uint32_t(zero) << 16) | zero;
		glVertexAttribI4ui(in_attrib_base_index + 3, default_color, default_color, default_custom, default_custom);
	}
}

/* SKELETON API */

RID MeshStorage::skeleton_allocate() {
	return skeleton_owner.allocate_rid();
}

void MeshStorage::skeleton_initialize(RID in_rid) {
	skeleton_owner.initialize_rid(in_rid, Skeleton());
}

void MeshStorage::skeleton_free(RID in_rid) {
	_update_dirty_skeletons();
	skeleton_allocate_data(in_rid, 0);
	Skeleton *skeleton = skeleton_owner.get_or_null(in_rid);
	skeleton->dependency.deleted_notify(in_rid);
	skeleton_owner.free(in_rid);
}

void MeshStorage::_skeleton_make_dirty(Skeleton *skeleton) {
	if (!skeleton->dirty) {
		skeleton->dirty = true;
		skeleton->dirty_list = skeleton_dirty_list;
		skeleton_dirty_list = skeleton;
	}
}

void MeshStorage::skeleton_allocate_data(RID in_skeleton, int in_bones, bool in_2d_skeleton) {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);
	RETURN_IF_NULL(skeleton);
	RETURN_IF(in_bones < 0);

	if (skeleton->size == in_bones && skeleton->use_2d == in_2d_skeleton) {
		return;
	}

	skeleton->size = in_bones;
	skeleton->use_2d = in_2d_skeleton;
	skeleton->height = (in_bones * (in_2d_skeleton ? 2 : 3)) / 256;
	if ((in_bones * (in_2d_skeleton ? 2 : 3)) % 256) {
		skeleton->height++;
	}

	if (skeleton->transforms_texture != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(skeleton->transforms_texture);
		skeleton->transforms_texture = 0;
		skeleton->data.clear();
	}

	if (skeleton->size) {
		skeleton->data.resize(256 * skeleton->height * 4);
		glGenTextures(1, &skeleton->transforms_texture);
		glBindTexture(GL_TEXTURE_2D, skeleton->transforms_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 256, skeleton->height, 0, GL_RGBA, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
		GLES3::Utilities::get_singleton()->texture_allocated_data(skeleton->transforms_texture, skeleton->data.size() * sizeof(float), "Skeleton transforms texture");

		memset(skeleton->data.ptr(), 0, skeleton->data.size() * sizeof(float));

		_skeleton_make_dirty(skeleton);
	}

	skeleton->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_SKELETON_DATA);
}

void MeshStorage::skeleton_set_base_transform_2d(RID in_skeleton, const Transform2D &in_base_transform) {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	RETURN_IF_NULL(skeleton);
	RETURN_IF(!skeleton->use_2d);

	skeleton->base_transform_2d = in_base_transform;
}

int MeshStorage::skeleton_get_bone_count(RID in_skeleton) const {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);
	RETURN_VALUE_IF_NULL(skeleton, 0);

	return skeleton->size;
}

void MeshStorage::skeleton_bone_set_transform(RID in_skeleton, int in_bone, const Transform3D &in_transform) {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	RETURN_IF_NULL(skeleton);
	RETURN_IF_BAD_INDEX(in_bone, skeleton->size);
	RETURN_IF(skeleton->use_2d);

	float *dataptr = skeleton->data.ptr() + in_bone * 12;

	dataptr[0] = in_transform.basis.rows[0][0];
	dataptr[1] = in_transform.basis.rows[0][1];
	dataptr[2] = in_transform.basis.rows[0][2];
	dataptr[3] = in_transform.origin.x;
	dataptr[4] = in_transform.basis.rows[1][0];
	dataptr[5] = in_transform.basis.rows[1][1];
	dataptr[6] = in_transform.basis.rows[1][2];
	dataptr[7] = in_transform.origin.y;
	dataptr[8] = in_transform.basis.rows[2][0];
	dataptr[9] = in_transform.basis.rows[2][1];
	dataptr[10] = in_transform.basis.rows[2][2];
	dataptr[11] = in_transform.origin.z;

	_skeleton_make_dirty(skeleton);
}

Transform3D MeshStorage::skeleton_bone_get_transform(RID in_skeleton, int in_bone) const {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	RETURN_VALUE_IF_NULL(skeleton, Transform3D());
	RETURN_VALUE_IF_BAD_INDEX(in_bone, skeleton->size, Transform3D());
	RETURN_VALUE_IF(skeleton->use_2d, Transform3D());

	const float *dataptr = skeleton->data.ptr() + in_bone * 12;

	Transform3D t;

	t.basis.rows[0][0] = dataptr[0];
	t.basis.rows[0][1] = dataptr[1];
	t.basis.rows[0][2] = dataptr[2];
	t.origin.x = dataptr[3];
	t.basis.rows[1][0] = dataptr[4];
	t.basis.rows[1][1] = dataptr[5];
	t.basis.rows[1][2] = dataptr[6];
	t.origin.y = dataptr[7];
	t.basis.rows[2][0] = dataptr[8];
	t.basis.rows[2][1] = dataptr[9];
	t.basis.rows[2][2] = dataptr[10];
	t.origin.z = dataptr[11];

	return t;
}

void MeshStorage::skeleton_bone_set_transform_2d(RID in_skeleton, int in_bone, const Transform2D &in_transform) {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	RETURN_IF_NULL(skeleton);
	RETURN_IF_BAD_INDEX(in_bone, skeleton->size);
	RETURN_IF(!skeleton->use_2d);

	float *dataptr = skeleton->data.ptr() + in_bone * 8;

	dataptr[0] = in_transform.columns[0][0];
	dataptr[1] = in_transform.columns[1][0];
	dataptr[2] = 0;
	dataptr[3] = in_transform.columns[2][0];
	dataptr[4] = in_transform.columns[0][1];
	dataptr[5] = in_transform.columns[1][1];
	dataptr[6] = 0;
	dataptr[7] = in_transform.columns[2][1];

	_skeleton_make_dirty(skeleton);
}

Transform2D MeshStorage::skeleton_bone_get_transform_2d(RID in_skeleton, int in_bone) const {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);

	RETURN_VALUE_IF_NULL(skeleton, Transform2D());
	RETURN_VALUE_IF_BAD_INDEX(in_bone, skeleton->size, Transform2D());
	RETURN_VALUE_IF(!skeleton->use_2d, Transform2D());

	const float *dataptr = skeleton->data.ptr() + in_bone * 8;

	Transform2D t;
	t.columns[0][0] = dataptr[0];
	t.columns[1][0] = dataptr[1];
	t.columns[2][0] = dataptr[3];
	t.columns[0][1] = dataptr[4];
	t.columns[1][1] = dataptr[5];
	t.columns[2][1] = dataptr[7];

	return t;
}

void MeshStorage::_update_dirty_skeletons() {
	while (skeleton_dirty_list) {
		Skeleton *skeleton = skeleton_dirty_list;

		if (skeleton->size) {
			glBindTexture(GL_TEXTURE_2D, skeleton->transforms_texture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 256, skeleton->height, 0, GL_RGBA, GL_FLOAT, skeleton->data.ptr());
			glBindTexture(GL_TEXTURE_2D, 0);
		}

		skeleton_dirty_list = skeleton->dirty_list;

		skeleton->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_SKELETON_BONES);

		skeleton->version++;

		skeleton->dirty = false;
		skeleton->dirty_list = nullptr;
	}

	skeleton_dirty_list = nullptr;
}

void MeshStorage::skeleton_update_dependency(RID in_skeleton, DependencyTracker *in_instance) {
	Skeleton *skeleton = skeleton_owner.get_or_null(in_skeleton);
	RETURN_IF_NULL(skeleton);

	in_instance->update_dependency(&skeleton->dependency);
}

#endif // GLES3_ENABLED
