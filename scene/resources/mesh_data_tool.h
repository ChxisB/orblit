/**************************************************************************/
/*  mesh_data_tool.h                                                      */

#pragma once

#include "scene/resources/mesh.h"

class MeshDataTool : public RefCounted {
	ORBLIT_CLASS(MeshDataTool, RefCounted);

	uint64_t format = 0;
	struct Vertex {
		Vector3 vertex;
		Color color;
		Vector3 normal; // normal, binormal, tangent
		Plane tangent;
		Vector2 uv;
		Vector2 uv2;
		Vector<int> bones;
		Vector<float> weights;
		Vector<int> edges;
		Vector<int> faces;
		Variant meta;
	};

	Vector<Vertex> vertices;

	struct Edge {
		int vertex[2] = {};
		Vector<int> faces;
		Variant meta;
	};

	Vector<Edge> edges;

	struct Face {
		int v[3] = {};
		int edges[3] = {};
		Variant meta;
	};

	Vector<Face> faces;

	Ref<Material> material;

protected:
	static void register_members();

public:
	void clear();
	Error create_from_surface(const Ref<ArrayMesh> &in_mesh, int in_surface);
	Error commit_to_surface(const Ref<ArrayMesh> &in_mesh, uint64_t in_compression_flags = 0);

	uint64_t get_format() const;

	int get_vertex_count() const;
	int get_edge_count() const;
	int get_face_count() const;

	Vector3 get_vertex(int in_idx_arg) const;
	void set_vertex(int in_idx_arg, const Vector3 &in_vertex);

	Vector3 get_vertex_normal(int in_idx_arg) const;
	void set_vertex_normal(int in_idx_arg, const Vector3 &in_normal);

	Plane get_vertex_tangent(int in_idx_arg) const;
	void set_vertex_tangent(int in_idx_arg, const Plane &in_tangent_arg);

	Vector2 get_vertex_uv(int in_idx_arg) const;
	void set_vertex_uv(int in_idx_arg, const Vector2 &in_uv);

	Vector2 get_vertex_uv2(int in_idx_arg) const;
	void set_vertex_uv2(int in_idx_arg, const Vector2 &in_uv2);

	Color get_vertex_color(int in_idx_arg) const;
	void set_vertex_color(int in_idx_arg, const Color &in_color);

	Vector<int> get_vertex_bones(int in_idx_arg) const;
	void set_vertex_bones(int in_idx_arg, const Vector<int> &in_bones);

	Vector<float> get_vertex_weights(int in_idx_arg) const;
	void set_vertex_weights(int in_idx_arg, const Vector<float> &in_weights);

	Variant get_vertex_meta(int in_idx_arg) const;
	void set_vertex_meta(int in_idx_arg, const Variant &in_meta);

	Vector<int> get_vertex_edges(int in_idx_arg) const;
	Vector<int> get_vertex_faces(int in_idx_arg) const;

	int get_edge_vertex(int in_edge, int in_vertex) const;
	Vector<int> get_edge_faces(int in_edge) const;
	Variant get_edge_meta(int in_idx_arg) const;
	void set_edge_meta(int in_idx_arg, const Variant &in_meta);

	int get_face_vertex(int in_face, int in_vertex) const;
	int get_face_edge(int in_face, int in_vertex) const;
	Variant get_face_meta(int in_face) const;
	void set_face_meta(int in_face, const Variant &in_meta);
	Vector3 get_face_normal(int in_face) const;

	Ref<Material> get_material() const;
	void set_material(const Ref<Material> &in_material);

	MeshDataTool();
};
