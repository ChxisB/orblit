/**************************************************************************/
/*  gltf_mesh_import.h                                                    */

#pragma once

#include "gltf_document.h"

// Turns every entry of the file's "meshes" list into a GLTFMesh on the state.
class GLTFMeshImport final {
public:
	GLTFMeshImport(GLTFDocument &in_document, const Ref<GLTFState> &in_state) :
			_document(in_document), _state(in_state) {}

	[[nodiscard]] Error run();

private:
	// One mesh being built from its primitives.
	struct MeshBuild {
		int index = 0;
		String name = "mesh";
		Dictionary extras;
		Ref<GLTFMesh> mesh;
		Ref<ImporterMesh> surfaces;
		TypedArray<Material> instance_materials;
	};

	// The material a primitive draws with, and where its two UV channels come from.
	struct SurfaceMaterial {
		Ref<Material> resource;
		String name;
		String uv_attribute = "TEXCOORD_0";
		String uv2_attribute = "TEXCOORD_1";
	};

	// The file vertices a primitive keeps. Vertices no index uses are dropped.
	struct VertexSelection {
		Vector<int> indices;
		Vector<int> kept; // File vertex behind each kept vertex.
		Vector<int> kept_lanes; // The same for data with four numbers per vertex.
		Vector<int> renumbered; // Kept vertex of each file vertex.
		int32_t count = 0;
	};

	// One glTF primitive on its way to becoming one surface.
	struct Primitive {
		int index = 0;
		Dictionary json;
		Dictionary attributes;
		SurfaceMaterial material;
		Mesh::PrimitiveType type = Mesh::PRIMITIVE_TRIANGLES;
		VertexSelection vertices;
		Array arrays;
		uint64_t flags = RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
		bool generate_tangents = false;
	};

	Error _import_mesh(MeshBuild &io_mesh, const Dictionary &in_json);
	void _name_mesh(MeshBuild &io_mesh, const Dictionary &in_json);
	void _store_mesh(const MeshBuild &in_mesh, const Dictionary &in_json);

	Error _import_primitive(MeshBuild &io_mesh, Primitive &io_primitive);
	Error _choose_material(MeshBuild &io_mesh, Primitive &io_primitive);
	static void _read_uv_sets(const Ref<Material> &in_material, SurfaceMaterial &io_material);

	Error _read_geometry(const MeshBuild &in_mesh, Primitive &io_primitive);
	Error _select_vertices(const MeshBuild &in_mesh, Primitive &io_primitive, int32_t in_file_vertices);
	static Error _keep_used_vertices(VertexSelection &io_selection, int32_t in_file_vertices);

	void _read_attributes(Primitive &io_primitive);
	void _read_custom_channels(Primitive &io_primitive);
	void _read_colors(Primitive &io_primitive);
	int _read_custom_channel(const Primitive &in_primitive, int in_channel, Vector<float> &out_values);
	Error _read_joints(Primitive &io_primitive);
	Error _read_weights(Primitive &io_primitive);

	Error _finish_indices(const MeshBuild &in_mesh, Primitive &io_primitive);
	void _finish_surface(const MeshBuild &in_mesh, Primitive &io_primitive);

	Error _read_morphs(const MeshBuild &in_mesh, const Primitive &in_primitive, Array &out_morphs);
	static void _name_blend_shapes(const MeshBuild &in_mesh, int in_count);
	Error _build_morph(const Primitive &in_primitive, const Dictionary &in_target, Array &out_morph);

	GLTFDocument &_document;
	Ref<GLTFState> _state;
};
