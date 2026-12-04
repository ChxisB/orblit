/**************************************************************************/
/*  mesh_data_tool.cpp                                                    */

#include "mesh_data_tool.h"

#include "core/object/class_registry.h"

void MeshDataTool::clear() {
	vertices.clear();
	edges.clear();
	faces.clear();
	material = Ref<Material>();
	format = 0;
}

Error MeshDataTool::create_from_surface(const Ref<ArrayMesh> &in_mesh, int in_surface) {
	RETURN_VALUE_IF(in_mesh.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_mesh->surface_get_primitive_type(in_surface) != Mesh::PRIMITIVE_TRIANGLES, ERR_INVALID_PARAMETER);

	Array arrays = in_mesh->surface_get_arrays(in_surface);
	RETURN_VALUE_IF(arrays.is_empty(), ERR_INVALID_PARAMETER);

	Vector<Vector3> varray = arrays[Mesh::ARRAY_VERTEX];

	int vcount = varray.size();
	RETURN_VALUE_IF(vcount == 0, ERR_INVALID_PARAMETER);

	Vector<int> indices;

	if (arrays[Mesh::ARRAY_INDEX].get_type() != Variant::NIL) {
		indices = arrays[Mesh::ARRAY_INDEX];
	} else {
		//make code simpler
		indices.resize(vcount);
		int *iw = indices.ptrw();
		for (int i = 0; i < vcount; i++) {
			iw[i] = i;
		}
	}

	int icount = indices.size();
	const int *r = indices.ptr();

	RETURN_VALUE_IF(icount == 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(icount % 3, ERR_INVALID_PARAMETER);
	for (int i = 0; i < icount; i++) {
		RETURN_VALUE_IF_BAD_INDEX(r[i], vcount, ERR_INVALID_PARAMETER);
	}

	clear();
	format = in_mesh->surface_get_format(in_surface);
	material = in_mesh->surface_get_material(in_surface);

	const Vector3 *vr = varray.ptr();
	Vector<Vector3> vector_nr;
	Vector<real_t> vector_ta;
	Vector<Vector2> vector_uv;
	Vector<Vector2> vector_uv2;
	Vector<Color> vector_col;
	Vector<int> vector_bo;
	Vector<float> vector_we;

	const Vector3 *nr = nullptr;
	if (arrays[Mesh::ARRAY_NORMAL].get_type() != Variant::NIL) {
		vector_nr = arrays[Mesh::ARRAY_NORMAL].operator Vector<Vector3>();
		nr = vector_nr.ptr();
	}

	const real_t *ta = nullptr;
	if (arrays[Mesh::ARRAY_TANGENT].get_type() != Variant::NIL) {
		vector_ta = arrays[Mesh::ARRAY_TANGENT].operator Vector<real_t>();
		ta = vector_ta.ptr();
	}

	const Vector2 *uv = nullptr;
	if (arrays[Mesh::ARRAY_TEX_UV].get_type() != Variant::NIL) {
		vector_uv = arrays[Mesh::ARRAY_TEX_UV].operator Vector<Vector2>();
		uv = vector_uv.ptr();
	}
	const Vector2 *uv2 = nullptr;
	if (arrays[Mesh::ARRAY_TEX_UV2].get_type() != Variant::NIL) {
		vector_uv2 = arrays[Mesh::ARRAY_TEX_UV2].operator Vector<Vector2>();
		uv2 = vector_uv2.ptr();
	}

	const Color *col = nullptr;
	if (arrays[Mesh::ARRAY_COLOR].get_type() != Variant::NIL) {
		vector_col = arrays[Mesh::ARRAY_COLOR].operator Vector<Color>();
		col = vector_col.ptr();
	}

	const int *bo = nullptr;
	if (arrays[Mesh::ARRAY_BONES].get_type() != Variant::NIL) {
		vector_bo = arrays[Mesh::ARRAY_BONES].operator Vector<int>();
		bo = vector_bo.ptr();
	}

	const float *we = nullptr;
	if (arrays[Mesh::ARRAY_WEIGHTS].get_type() != Variant::NIL) {
		vector_we = arrays[Mesh::ARRAY_WEIGHTS].operator Vector<float>();
		we = vector_we.ptr();
	}

	vertices.resize(vcount);

	for (int i = 0; i < vcount; i++) {
		Vertex v;
		v.vertex = vr[i];
		if (nr) {
			v.normal = nr[i];
		}
		if (ta) {
			v.tangent = Plane(ta[i * 4 + 0], ta[i * 4 + 1], ta[i * 4 + 2], ta[i * 4 + 3]);
		}
		if (uv) {
			v.uv = uv[i];
		}
		if (uv2) {
			v.uv2 = uv2[i];
		}
		if (col) {
			v.color = col[i];
		}

		if (we) {
			v.weights.push_back(we[i * 4 + 0]);
			v.weights.push_back(we[i * 4 + 1]);
			v.weights.push_back(we[i * 4 + 2]);
			v.weights.push_back(we[i * 4 + 3]);
		}

		if (bo) {
			v.bones.push_back(bo[i * 4 + 0]);
			v.bones.push_back(bo[i * 4 + 1]);
			v.bones.push_back(bo[i * 4 + 2]);
			v.bones.push_back(bo[i * 4 + 3]);
		}

		vertices.write[i] = v;
	}

	HashMap<Point2i, int> edge_indices;

	for (int i = 0; i < icount; i += 3) {
		Vertex *v[3] = { &vertices.write[r[i + 0]], &vertices.write[r[i + 1]], &vertices.write[r[i + 2]] };

		int fidx = faces.size();
		Face face;

		for (int j = 0; j < 3; j++) {
			face.v[j] = r[i + j];

			Point2i edge(r[i + j], r[i + (j + 1) % 3]);
			if (edge.x > edge.y) {
				SWAP(edge.x, edge.y);
			}

			if (edge_indices.has(edge)) {
				face.edges[j] = edge_indices[edge];

			} else {
				face.edges[j] = edge_indices.size();
				edge_indices[edge] = face.edges[j];
				Edge e;
				e.vertex[0] = edge.x;
				e.vertex[1] = edge.y;
				edges.push_back(e);
				v[j]->edges.push_back(face.edges[j]);
				v[(j + 1) % 3]->edges.push_back(face.edges[j]);
			}

			edges.write[face.edges[j]].faces.push_back(fidx);
			v[j]->faces.push_back(fidx);
		}

		faces.push_back(face);
	}

	return OK;
}

Error MeshDataTool::commit_to_surface(const Ref<ArrayMesh> &in_mesh, uint64_t in_compression_flags) {
	RETURN_VALUE_IF(in_mesh.is_null(), ERR_INVALID_PARAMETER);
	Array arr;
	arr.resize(Mesh::ARRAY_MAX);

	int vcount = vertices.size();

	Vector<Vector3> v;
	Vector<Vector3> n;
	Vector<real_t> t;
	Vector<Vector2> u;
	Vector<Vector2> u2;
	Vector<Color> c;
	Vector<int> b;
	Vector<real_t> w;
	Vector<int> in;

	{
		v.resize(vcount);
		Vector3 *vr = v.ptrw();

		Vector3 *nr = nullptr;
		if (format & Mesh::ARRAY_FORMAT_NORMAL) {
			n.resize(vcount);
			nr = n.ptrw();
		}

		real_t *ta = nullptr;
		if (format & Mesh::ARRAY_FORMAT_TANGENT) {
			t.resize(vcount * 4);
			ta = t.ptrw();
		}

		Vector2 *uv = nullptr;
		if (format & Mesh::ARRAY_FORMAT_TEX_UV) {
			u.resize(vcount);
			uv = u.ptrw();
		}

		Vector2 *uv2 = nullptr;
		if (format & Mesh::ARRAY_FORMAT_TEX_UV2) {
			u2.resize(vcount);
			uv2 = u2.ptrw();
		}

		Color *col = nullptr;
		if (format & Mesh::ARRAY_FORMAT_COLOR) {
			c.resize(vcount);
			col = c.ptrw();
		}

		int *bo = nullptr;
		if (format & Mesh::ARRAY_FORMAT_BONES) {
			b.resize(vcount * 4);
			bo = b.ptrw();
		}

		real_t *we = nullptr;
		if (format & Mesh::ARRAY_FORMAT_WEIGHTS) {
			w.resize(vcount * 4);
			we = w.ptrw();
		}

		for (int i = 0; i < vcount; i++) {
			const Vertex &vtx = vertices[i];

			vr[i] = vtx.vertex;
			if (nr) {
				nr[i] = vtx.normal;
			}
			if (ta) {
				ta[i * 4 + 0] = vtx.tangent.normal.x;
				ta[i * 4 + 1] = vtx.tangent.normal.y;
				ta[i * 4 + 2] = vtx.tangent.normal.z;
				ta[i * 4 + 3] = vtx.tangent.d;
			}
			if (uv) {
				uv[i] = vtx.uv;
			}
			if (uv2) {
				uv2[i] = vtx.uv2;
			}
			if (col) {
				col[i] = vtx.color;
			}

			if (we) {
				we[i * 4 + 0] = vtx.weights[0];
				we[i * 4 + 1] = vtx.weights[1];
				we[i * 4 + 2] = vtx.weights[2];
				we[i * 4 + 3] = vtx.weights[3];
			}

			if (bo) {
				bo[i * 4 + 0] = vtx.bones[0];
				bo[i * 4 + 1] = vtx.bones[1];
				bo[i * 4 + 2] = vtx.bones[2];
				bo[i * 4 + 3] = vtx.bones[3];
			}
		}

		int fc = faces.size();
		in.resize(fc * 3);
		int *iw = in.ptrw();
		for (int i = 0; i < fc; i++) {
			iw[i * 3 + 0] = faces[i].v[0];
			iw[i * 3 + 1] = faces[i].v[1];
			iw[i * 3 + 2] = faces[i].v[2];
		}
	}

	arr[Mesh::ARRAY_VERTEX] = v;
	arr[Mesh::ARRAY_INDEX] = in;
	if (n.size()) {
		arr[Mesh::ARRAY_NORMAL] = n;
	}
	if (c.size()) {
		arr[Mesh::ARRAY_COLOR] = c;
	}
	if (u.size()) {
		arr[Mesh::ARRAY_TEX_UV] = u;
	}
	if (u2.size()) {
		arr[Mesh::ARRAY_TEX_UV2] = u2;
	}
	if (t.size()) {
		arr[Mesh::ARRAY_TANGENT] = t;
	}
	if (b.size()) {
		arr[Mesh::ARRAY_BONES] = b;
	}
	if (w.size()) {
		arr[Mesh::ARRAY_WEIGHTS] = w;
	}

	Ref<ArrayMesh> ncmesh = in_mesh;
	int sc = ncmesh->get_surface_count();
	ncmesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr, TypedArray<Array>(), Dictionary(), in_compression_flags);
	ncmesh->surface_set_material(sc, material);

	return OK;
}

uint64_t MeshDataTool::get_format() const {
	return format;
}

int MeshDataTool::get_vertex_count() const {
	return vertices.size();
}

int MeshDataTool::get_edge_count() const {
	return edges.size();
}

int MeshDataTool::get_face_count() const {
	return faces.size();
}

Vector3 MeshDataTool::get_vertex(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector3());
	return vertices[in_idx_arg].vertex;
}

void MeshDataTool::set_vertex(int in_idx_arg, const Vector3 &in_vertex) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].vertex = in_vertex;
}

Vector3 MeshDataTool::get_vertex_normal(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector3());
	return vertices[in_idx_arg].normal;
}

void MeshDataTool::set_vertex_normal(int in_idx_arg, const Vector3 &in_normal) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].normal = in_normal;
	format |= Mesh::ARRAY_FORMAT_NORMAL;
}

Plane MeshDataTool::get_vertex_tangent(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Plane());
	return vertices[in_idx_arg].tangent;
}

void MeshDataTool::set_vertex_tangent(int in_idx_arg, const Plane &in_tangent_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].tangent = in_tangent_arg;
	format |= Mesh::ARRAY_FORMAT_TANGENT;
}

Vector2 MeshDataTool::get_vertex_uv(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector2());
	return vertices[in_idx_arg].uv;
}

void MeshDataTool::set_vertex_uv(int in_idx_arg, const Vector2 &in_uv) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].uv = in_uv;
	format |= Mesh::ARRAY_FORMAT_TEX_UV;
}

Vector2 MeshDataTool::get_vertex_uv2(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector2());
	return vertices[in_idx_arg].uv2;
}

void MeshDataTool::set_vertex_uv2(int in_idx_arg, const Vector2 &in_uv2) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].uv2 = in_uv2;
	format |= Mesh::ARRAY_FORMAT_TEX_UV2;
}

Color MeshDataTool::get_vertex_color(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Color());
	return vertices[in_idx_arg].color;
}

void MeshDataTool::set_vertex_color(int in_idx_arg, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].color = in_color;
	format |= Mesh::ARRAY_FORMAT_COLOR;
}

Vector<int> MeshDataTool::get_vertex_bones(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector<int>());
	return vertices[in_idx_arg].bones;
}

void MeshDataTool::set_vertex_bones(int in_idx_arg, const Vector<int> &in_bones) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	RETURN_IF(in_bones.size() != 4);
	vertices.write[in_idx_arg].bones = in_bones;
	format |= Mesh::ARRAY_FORMAT_BONES;
}

Vector<float> MeshDataTool::get_vertex_weights(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector<float>());
	return vertices[in_idx_arg].weights;
}

void MeshDataTool::set_vertex_weights(int in_idx_arg, const Vector<float> &in_weights) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	RETURN_IF(in_weights.size() != 4);
	vertices.write[in_idx_arg].weights = in_weights;
	format |= Mesh::ARRAY_FORMAT_WEIGHTS;
}

Variant MeshDataTool::get_vertex_meta(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Variant());
	return vertices[in_idx_arg].meta;
}

void MeshDataTool::set_vertex_meta(int in_idx_arg, const Variant &in_meta) {
	RETURN_IF_BAD_INDEX(in_idx_arg, vertices.size());
	vertices.write[in_idx_arg].meta = in_meta;
}

Vector<int> MeshDataTool::get_vertex_edges(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector<int>());
	return vertices[in_idx_arg].edges;
}

Vector<int> MeshDataTool::get_vertex_faces(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, vertices.size(), Vector<int>());
	return vertices[in_idx_arg].faces;
}

int MeshDataTool::get_edge_vertex(int in_edge, int in_vertex) const {
	RETURN_VALUE_IF_BAD_INDEX(in_edge, edges.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_vertex, 2, -1);
	return edges[in_edge].vertex[in_vertex];
}

Vector<int> MeshDataTool::get_edge_faces(int in_edge) const {
	RETURN_VALUE_IF_BAD_INDEX(in_edge, edges.size(), Vector<int>());
	return edges[in_edge].faces;
}

Variant MeshDataTool::get_edge_meta(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edges.size(), Variant());
	return edges[in_idx_arg].meta;
}

void MeshDataTool::set_edge_meta(int in_idx_arg, const Variant &in_meta) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edges.size());
	edges.write[in_idx_arg].meta = in_meta;
}

int MeshDataTool::get_face_vertex(int in_face, int in_vertex) const {
	RETURN_VALUE_IF_BAD_INDEX(in_face, faces.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_vertex, 3, -1);
	return faces[in_face].v[in_vertex];
}

int MeshDataTool::get_face_edge(int in_face, int in_vertex) const {
	RETURN_VALUE_IF_BAD_INDEX(in_face, faces.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_vertex, 3, -1);
	return faces[in_face].edges[in_vertex];
}

Variant MeshDataTool::get_face_meta(int in_face) const {
	RETURN_VALUE_IF_BAD_INDEX(in_face, faces.size(), Variant());
	return faces[in_face].meta;
}

void MeshDataTool::set_face_meta(int in_face, const Variant &in_meta) {
	RETURN_IF_BAD_INDEX(in_face, faces.size());
	faces.write[in_face].meta = in_meta;
}

Vector3 MeshDataTool::get_face_normal(int in_face) const {
	RETURN_VALUE_IF_BAD_INDEX(in_face, faces.size(), Vector3());
	Vector3 v0 = vertices[faces[in_face].v[0]].vertex;
	Vector3 v1 = vertices[faces[in_face].v[1]].vertex;
	Vector3 v2 = vertices[faces[in_face].v[2]].vertex;

	return Plane(v0, v1, v2).normal;
}

Ref<Material> MeshDataTool::get_material() const {
	return material;
}

void MeshDataTool::set_material(const Ref<Material> &in_material) {
	material = in_material;
}

void MeshDataTool::register_members() {
	ClassRegistry::bind_method(D_METHOD("clear"), &MeshDataTool::clear);
	ClassRegistry::bind_method(D_METHOD("create_from_surface", "mesh", "surface"), &MeshDataTool::create_from_surface);
	ClassRegistry::bind_method(D_METHOD("commit_to_surface", "mesh", "compression_flags"), &MeshDataTool::commit_to_surface, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_format"), &MeshDataTool::get_format);

	ClassRegistry::bind_method(D_METHOD("get_vertex_count"), &MeshDataTool::get_vertex_count);
	ClassRegistry::bind_method(D_METHOD("get_edge_count"), &MeshDataTool::get_edge_count);
	ClassRegistry::bind_method(D_METHOD("get_face_count"), &MeshDataTool::get_face_count);

	ClassRegistry::bind_method(D_METHOD("set_vertex", "idx", "vertex"), &MeshDataTool::set_vertex);
	ClassRegistry::bind_method(D_METHOD("get_vertex", "idx"), &MeshDataTool::get_vertex);

	ClassRegistry::bind_method(D_METHOD("set_vertex_normal", "idx", "normal"), &MeshDataTool::set_vertex_normal);
	ClassRegistry::bind_method(D_METHOD("get_vertex_normal", "idx"), &MeshDataTool::get_vertex_normal);

	ClassRegistry::bind_method(D_METHOD("set_vertex_tangent", "idx", "tangent"), &MeshDataTool::set_vertex_tangent);
	ClassRegistry::bind_method(D_METHOD("get_vertex_tangent", "idx"), &MeshDataTool::get_vertex_tangent);

	ClassRegistry::bind_method(D_METHOD("set_vertex_uv", "idx", "uv"), &MeshDataTool::set_vertex_uv);
	ClassRegistry::bind_method(D_METHOD("get_vertex_uv", "idx"), &MeshDataTool::get_vertex_uv);

	ClassRegistry::bind_method(D_METHOD("set_vertex_uv2", "idx", "uv2"), &MeshDataTool::set_vertex_uv2);
	ClassRegistry::bind_method(D_METHOD("get_vertex_uv2", "idx"), &MeshDataTool::get_vertex_uv2);

	ClassRegistry::bind_method(D_METHOD("set_vertex_color", "idx", "color"), &MeshDataTool::set_vertex_color);
	ClassRegistry::bind_method(D_METHOD("get_vertex_color", "idx"), &MeshDataTool::get_vertex_color);

	ClassRegistry::bind_method(D_METHOD("set_vertex_bones", "idx", "bones"), &MeshDataTool::set_vertex_bones);
	ClassRegistry::bind_method(D_METHOD("get_vertex_bones", "idx"), &MeshDataTool::get_vertex_bones);

	ClassRegistry::bind_method(D_METHOD("set_vertex_weights", "idx", "weights"), &MeshDataTool::set_vertex_weights);
	ClassRegistry::bind_method(D_METHOD("get_vertex_weights", "idx"), &MeshDataTool::get_vertex_weights);

	ClassRegistry::bind_method(D_METHOD("set_vertex_meta", "idx", "meta"), &MeshDataTool::set_vertex_meta);
	ClassRegistry::bind_method(D_METHOD("get_vertex_meta", "idx"), &MeshDataTool::get_vertex_meta);

	ClassRegistry::bind_method(D_METHOD("get_vertex_edges", "idx"), &MeshDataTool::get_vertex_edges);
	ClassRegistry::bind_method(D_METHOD("get_vertex_faces", "idx"), &MeshDataTool::get_vertex_faces);

	ClassRegistry::bind_method(D_METHOD("get_edge_vertex", "idx", "vertex"), &MeshDataTool::get_edge_vertex);
	ClassRegistry::bind_method(D_METHOD("get_edge_faces", "idx"), &MeshDataTool::get_edge_faces);

	ClassRegistry::bind_method(D_METHOD("set_edge_meta", "idx", "meta"), &MeshDataTool::set_edge_meta);
	ClassRegistry::bind_method(D_METHOD("get_edge_meta", "idx"), &MeshDataTool::get_edge_meta);

	ClassRegistry::bind_method(D_METHOD("get_face_vertex", "idx", "vertex"), &MeshDataTool::get_face_vertex);
	ClassRegistry::bind_method(D_METHOD("get_face_edge", "idx", "edge"), &MeshDataTool::get_face_edge);

	ClassRegistry::bind_method(D_METHOD("set_face_meta", "idx", "meta"), &MeshDataTool::set_face_meta);
	ClassRegistry::bind_method(D_METHOD("get_face_meta", "idx"), &MeshDataTool::get_face_meta);

	ClassRegistry::bind_method(D_METHOD("get_face_normal", "idx"), &MeshDataTool::get_face_normal);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &MeshDataTool::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &MeshDataTool::get_material);
}

MeshDataTool::MeshDataTool() {
	clear();
}
