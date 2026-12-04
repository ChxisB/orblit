/**************************************************************************/
/*  gltf_mesh_export.h                                                    */

#pragma once

#include "gltf_document.h"

// Writes every GLTFMesh on the state into the file's "meshes" list.
class GLTFMeshExport final {
public:
	explicit GLTFMeshExport(const Ref<GLTFState> &in_state) :
			_state(in_state) {}

	[[nodiscard]] Error run();

private:
	// One mesh surface on its way to becoming a glTF primitive.
	struct Surface {
		int index = 0;
		Mesh::PrimitiveType type = Mesh::PRIMITIVE_TRIANGLES;
		uint64_t format = 0;
		Array arrays;
		int32_t vertex_count = 0;
		bool shapes_hold_positions = false; // Otherwise they already hold offsets.
		Dictionary attributes;
	};

	// Where a blend shape array comes from and how it is stored.
	struct MorphChannel {
		const char *attribute;
		int slot;
		float rounding;
	};

	Error _export_mesh(const Ref<GLTFMesh> &in_mesh, Array &io_meshes);
	Error _export_surface(const Ref<GLTFMesh> &in_mesh, Surface &io_surface, Dictionary &out_primitive);
	static void _write_weights(const Ref<GLTFMesh> &in_mesh, int in_shape_count, Dictionary &io_mesh);

	Error _write_vertices(Surface &io_surface);
	void _write_tangents(Surface &io_surface);
	void _write_normals(Surface &io_surface);
	void _write_custom_channels(Surface &io_surface);
	void _pad_texture_coords(Surface &io_surface, int in_first_set);
	void _write_pairs(Surface &io_surface, int in_set, const Vector<float> &in_values, int in_width);
	void _write_colors(Surface &io_surface);
	void _write_joints(Surface &io_surface);
	void _write_skin_weights(Surface &io_surface);
	void _write_indices(const Surface &in_surface, Dictionary &io_primitive);

	void _write_morph_targets(const Surface &in_surface, const Ref<ImporterMesh> &in_mesh, Array &out_targets);
	void _write_vector_offsets(const Surface &in_surface, const Array &in_shape, const MorphChannel &in_channel, Dictionary &io_target);
	void _write_tangent_offsets(const Surface &in_surface, const Array &in_shape, Dictionary &io_target);
	void _write_sparse_offsets(const Surface &in_surface, const MorphChannel &in_channel, const Vector<Vector3> &in_offsets, Dictionary &io_target);

	void _write_material(const Ref<Material> &in_material, Dictionary &io_primitive);

	Ref<GLTFState> _state;
};
