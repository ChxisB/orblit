/**************************************************************************/
/*  rendering_system.cpp                                                  */

#include "rendering_system.h"

#include "core/config/project_settings.h"
#include "core/math/geometry_spatial.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_warnings.h"

RenderingSystem *RenderingSystem::singleton = nullptr;
RenderingSystem *(*RenderingSystem::create_func)() = nullptr;

RenderingSystem *RenderingSystem::get_singleton() {
	return singleton;
}

RenderingSystem *RenderingSystem::create() {
	RETURN_VALUE_IF(singleton, nullptr);

	if (create_func) {
		return create_func();
	}

	return nullptr;
}

Array RenderingSystem::_texture_debug_usage_bind() {
	List<RenderingSystemTypes::TextureInfo> list;
	texture_debug_usage(&list);
	Array arr;
	for (const RenderingSystemTypes::TextureInfo &E : list) {
		Dictionary dict;
		dict["texture"] = E.texture;
		dict["width"] = E.width;
		dict["height"] = E.height;
		dict["depth"] = E.depth;
		dict["format"] = E.format;
		dict["bytes"] = E.bytes;
		dict["path"] = E.path;
		arr.push_back(dict);
	}
	return arr;
}

static PackedInt64Array to_int_array(const Vector<ObjectID> &ids) {
	PackedInt64Array a;
	a.resize(ids.size());
	for (int i = 0; i < ids.size(); ++i) {
		a.write[i] = ids[i];
	}
	return a;
}

PackedInt64Array RenderingSystem::_instances_cull_aabb_bind(const AABB &in_aabb_arg, RID in_scenario) const {
	Vector<ObjectID> ids = instances_cull_aabb(in_aabb_arg, in_scenario);
	return to_int_array(ids);
}

PackedInt64Array RenderingSystem::_instances_cull_ray_bind(const Vector3 &in_from, const Vector3 &in_to, RID in_scenario) const {
	Vector<ObjectID> ids = instances_cull_ray(in_from, in_to, in_scenario);
	return to_int_array(ids);
}

PackedInt64Array RenderingSystem::_instances_cull_convex_bind(const TypedArray<Plane> &in_convex, RID in_scenario) const {
	Vector<Plane> planes;
	for (int i = 0; i < in_convex.size(); ++i) {
		const Variant &v = in_convex[i];
		RETURN_VALUE_IF(v.get_type() != Variant::PLANE, PackedInt64Array());
		planes.push_back(v);
	}

	Vector<ObjectID> ids = instances_cull_convex(planes, in_scenario);
	return to_int_array(ids);
}

RID RenderingSystem::get_test_texture() {
	if (test_texture.is_valid()) {
		return test_texture;
	};

#define TEST_TEXTURE_SIZE 256

	Vector<uint8_t> test_data;
	test_data.resize(TEST_TEXTURE_SIZE * TEST_TEXTURE_SIZE * 3);

	{
		uint8_t *w = test_data.ptrw();

		for (int x = 0; x < TEST_TEXTURE_SIZE; x++) {
			for (int y = 0; y < TEST_TEXTURE_SIZE; y++) {
				Color c;
				int r = 255 - (x + y) / 2;

				if ((x % (TEST_TEXTURE_SIZE / 8)) < 2 || (y % (TEST_TEXTURE_SIZE / 8)) < 2) {
					c.r = y;
					c.g = r;
					c.b = x;

				} else {
					c.r = r;
					c.g = x;
					c.b = y;
				}

				w[(y * TEST_TEXTURE_SIZE + x) * 3 + 0] = uint8_t(CLAMP(c.r, 0, 255));
				w[(y * TEST_TEXTURE_SIZE + x) * 3 + 1] = uint8_t(CLAMP(c.g, 0, 255));
				w[(y * TEST_TEXTURE_SIZE + x) * 3 + 2] = uint8_t(CLAMP(c.b, 0, 255));
			}
		}
	}

	Ref<Image> data = heap_new(Image(TEST_TEXTURE_SIZE, TEST_TEXTURE_SIZE, false, Image::FORMAT_RGB8, test_data));

	test_texture = texture_2d_create(data);

	return test_texture;
}

void RenderingSystem::_free_internal_rids() {
	if (test_texture.is_valid()) {
		free_rid(test_texture);
	}
	if (white_texture.is_valid()) {
		free_rid(white_texture);
	}
	if (test_material.is_valid()) {
		free_rid(test_material);
	}
}

RID RenderingSystem::_make_test_cube() {
	Vector<Vector3> vertices;
	Vector<Vector3> normals;
	Vector<float> tangents;
	Vector<Vector3> uvs;

#define ADD_VTX(m_idx) \
	vertices.push_back(face_points[m_idx]); \
	normals.push_back(normal_points[m_idx]); \
	tangents.push_back(normal_points[m_idx][1]); \
	tangents.push_back(normal_points[m_idx][2]); \
	tangents.push_back(normal_points[m_idx][0]); \
	tangents.push_back(1.0); \
	uvs.push_back(Vector3(uv_points[m_idx * 2 + 0], uv_points[m_idx * 2 + 1], 0));

	for (int i = 0; i < 6; i++) {
		Vector3 face_points[4];
		Vector3 normal_points[4];
		float uv_points[8] = { 0, 0, 0, 1, 1, 1, 1, 0 };

		for (int j = 0; j < 4; j++) {
			float v[3];
			v[0] = 1.0;
			v[1] = 1 - 2 * ((j >> 1) & 1);
			v[2] = v[1] * (1 - 2 * (j & 1));

			for (int k = 0; k < 3; k++) {
				if (i < 3) {
					face_points[j][(i + k) % 3] = v[k];
				} else {
					face_points[3 - j][(i + k) % 3] = -v[k];
				}
			}
			normal_points[j] = Vector3();
			normal_points[j][i % 3] = (i >= 3 ? -1 : 1);
		}

		// Tri 1
		ADD_VTX(0);
		ADD_VTX(1);
		ADD_VTX(2);
		// Tri 2
		ADD_VTX(2);
		ADD_VTX(3);
		ADD_VTX(0);
	}

	RID test_cube = mesh_create();

	Array d;
	d.resize(RenderingSystemEnums::ARRAY_MAX);
	d[RenderingSystemEnums::ARRAY_NORMAL] = normals;
	d[RenderingSystemEnums::ARRAY_TANGENT] = tangents;
	d[RenderingSystemEnums::ARRAY_TEX_UV] = uvs;
	d[RenderingSystemEnums::ARRAY_VERTEX] = vertices;

	Vector<int> indices;
	indices.resize(vertices.size());
	for (int i = 0; i < vertices.size(); i++) {
		indices.set(i, i);
	}
	d[RenderingSystemEnums::ARRAY_INDEX] = indices;

	mesh_add_surface_from_arrays(test_cube, RenderingSystemEnums::PRIMITIVE_TRIANGLES, d);

	/*
	test_material = fixed_material_create();
	//material_set_flag(material, MATERIAL_FLAG_BILLBOARD_TOGGLE,true);
	fixed_material_set_texture( test_material, FIXED_MATERIAL_PARAM_DIFFUSE, get_test_texture() );
	fixed_material_set_param( test_material, FIXED_MATERIAL_PARAM_SPECULAR_EXP, 70 );
	fixed_material_set_param( test_material, FIXED_MATERIAL_PARAM_EMISSION, Color(0.2,0.2,0.2) );

	fixed_material_set_param( test_material, FIXED_MATERIAL_PARAM_DIFFUSE, Color(1, 1, 1) );
	fixed_material_set_param( test_material, FIXED_MATERIAL_PARAM_SPECULAR, Color(1,1,1) );
*/
	mesh_surface_set_material(test_cube, 0, test_material);

	return test_cube;
}

RID RenderingSystem::make_sphere_mesh(int in_lats, int in_lons, real_t in_radius) {
	Vector<Vector3> vertices;
	Vector<Vector3> normals;
	const double lat_step = Math::TAU / in_lats;
	const double lon_step = Math::TAU / in_lons;

	for (int i = 1; i <= in_lats; i++) {
		double lat0 = lat_step * (i - 1) - Math::TAU / 4;
		double z0 = Math::sin(lat0);
		double zr0 = Math::cos(lat0);

		double lat1 = lat_step * i - Math::TAU / 4;
		double z1 = Math::sin(lat1);
		double zr1 = Math::cos(lat1);

		for (int j = in_lons; j >= 1; j--) {
			double lng0 = lon_step * (j - 1);
			double x0 = Math::cos(lng0);
			double y0 = Math::sin(lng0);

			double lng1 = lon_step * j;
			double x1 = Math::cos(lng1);
			double y1 = Math::sin(lng1);

			Vector3 v[4] = {
				Vector3(x1 * zr0, z0, y1 * zr0),
				Vector3(x1 * zr1, z1, y1 * zr1),
				Vector3(x0 * zr1, z1, y0 * zr1),
				Vector3(x0 * zr0, z0, y0 * zr0)
			};

#define ADD_POINT(m_idx) \
	normals.push_back(v[m_idx]); \
	vertices.push_back(v[m_idx] * in_radius);

			ADD_POINT(0);
			ADD_POINT(1);
			ADD_POINT(2);

			ADD_POINT(2);
			ADD_POINT(3);
			ADD_POINT(0);
		}
	}

	RID mesh = mesh_create();
	Array d;
	d.resize(RenderingSystemEnums::ARRAY_MAX);

	d[RenderingSystemEnums::ARRAY_VERTEX] = vertices;
	d[RenderingSystemEnums::ARRAY_NORMAL] = normals;

	mesh_add_surface_from_arrays(mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, d);

	return mesh;
}

RID RenderingSystem::get_white_texture() {
	if (white_texture.is_valid()) {
		return white_texture;
	}

	Vector<uint8_t> wt;
	wt.resize(16 * 3);
	{
		uint8_t *w = wt.ptrw();
		for (int i = 0; i < 16 * 3; i++) {
			w[i] = 255;
		}
	}
	Ref<Image> white = heap_new(Image(4, 4, false, Image::FORMAT_RGB8, wt));
	white_texture = texture_2d_create(white);
	return white_texture;
}

void _get_axis_angle(const Vector3 &in_normal, const Vector4 &in_tangent_arg, float &out_angle, Vector3 &out_axis) {
	Vector3 normal = in_normal.normalized();
	Vector3 tangent = Vector3(in_tangent_arg.x, in_tangent_arg.y, in_tangent_arg.z).normalized();
	float d = in_tangent_arg.w;
	Vector3 binormal = normal.cross(tangent).normalized();
	real_t angle;

	Basis tbn = Basis();
	tbn.rows[0] = tangent;
	tbn.rows[1] = binormal;
	tbn.rows[2] = normal;
	tbn.get_axis_angle(out_axis, angle);
	out_angle = float(angle);

	if (d < 0.0) {
		out_angle = CLAMP((1.0 - out_angle / Math::PI) * 0.5, 0.0, 0.49999);
	} else {
		out_angle = CLAMP((out_angle / Math::PI) * 0.5 + 0.5, 0.500008, 1.0);
	}
}

// The inputs to this function should match the outputs of _get_axis_angle. I.e. in_axis is a normalized vector
// and in_angle includes the binormal direction.
void _get_tbn_from_axis_angle(const Vector3 &in_axis, float in_angle, Vector3 &out_normal, Vector4 &out_tangent_arg) {
	float binormal_sign = in_angle > 0.5 ? 1.0 : -1.0;
	float angle = Math::abs(in_angle * 2.0 - 1.0) * Math::PI;

	Basis tbn = Basis(in_axis, angle);
	Vector3 tan = tbn.rows[0];
	out_tangent_arg = Vector4(tan.x, tan.y, tan.z, binormal_sign);
	out_normal = tbn.rows[2];
}

AABB _compute_aabb_from_points(const Vector3 *in_data_arg, int in_length_arg) {
	if (in_length_arg == 0) {
		return AABB();
	}

	Vector3 min = in_data_arg[0];
	Vector3 max = in_data_arg[0];

	for (int i = 1; i < in_length_arg; ++i) {
		min = min.min(in_data_arg[i]);
		max = max.max(in_data_arg[i]);
	}

	return AABB(min, max - min);
}

Error RenderingSystem::_surface_set_data(Array in_arrays, uint64_t in_format_arg, uint32_t *in_offsets, uint32_t in_vertex_stride, uint32_t in_normal_stride, uint32_t in_attrib_stride, uint32_t in_skin_stride, Vector<uint8_t> &out_vertex_array, Vector<uint8_t> &out_attrib_array, Vector<uint8_t> &out_skin_array, int in_vertex_array_len, Vector<uint8_t> &out_index_array, int in_index_array_len, AABB &out_aabb, Vector<AABB> &out_bone_aabb, Vector4 &out_uv_scale) {
	uint8_t *vw = out_vertex_array.ptrw();
	uint8_t *aw = out_attrib_array.ptrw();
	uint8_t *sw = out_skin_array.ptrw();

	uint8_t *iw = nullptr;
	if (out_index_array.size()) {
		iw = out_index_array.ptrw();
	}

	int max_bone = 0;

	// Preprocess UVs if compression is enabled
	if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES && ((in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV) || (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2))) {
		const Vector2 *uv_src = nullptr;
		if (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV) {
			Vector<Vector2> array = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV];
			uv_src = array.ptr();
		}

		const Vector2 *uv2_src = nullptr;
		if (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2) {
			Vector<Vector2> array = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
			uv2_src = array.ptr();
		}

		Vector2 max_val = Vector2(0.0, 0.0);
		Vector2 min_val = Vector2(0.0, 0.0);
		Vector2 max_val2 = Vector2(0.0, 0.0);
		Vector2 min_val2 = Vector2(0.0, 0.0);

		for (int i = 0; i < in_vertex_array_len; i++) {
			if (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV) {
				max_val = max_val.max(uv_src[i]);
				min_val = min_val.min(uv_src[i]);
			}
			if (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2) {
				max_val2 = max_val2.max(uv2_src[i]);
				min_val2 = min_val2.min(uv2_src[i]);
			}
		}

		max_val = max_val.abs().max(min_val.abs());
		max_val2 = max_val2.abs().max(min_val2.abs());

		if (min_val.x >= 0.0 && min_val2.x >= 0.0 && max_val.x <= 1.0 && max_val2.x <= 1.0 &&
				min_val.y >= 0.0 && min_val2.y >= 0.0 && max_val.y <= 1.0 && max_val2.y <= 1.0) {
			// When all channels are in the 0-1 range, we will compress to 16-bit without scaling to
			// preserve the bits as best as possible.
			out_uv_scale = Vector4(0.0, 0.0, 0.0, 0.0);
		} else {
			out_uv_scale = Vector4(max_val.x, max_val.y, max_val2.x, max_val2.y) * Vector4(2.0, 2.0, 2.0, 2.0);
		}
	}

	for (int ai = 0; ai < RenderingSystemEnums::ARRAY_MAX; ai++) {
		if (!(in_format_arg & (1ULL << ai))) { // No array
			continue;
		}

		switch (ai) {
			case RenderingSystemEnums::ARRAY_VERTEX: {
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
					Vector<Vector2> array = in_arrays[ai];
					RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

					const Vector2 *src = array.ptr();

					// Setting vertices means regenerating the AABB.
					Rect2 aabb;

					{
						for (int i = 0; i < in_vertex_array_len; i++) {
							float vector[2] = { (float)src[i].x, (float)src[i].y };

							memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(float) * 2);

							if (i == 0) {
								aabb = Rect2(src[i], SMALL_VEC2); // Must have a bit of size.
							} else {
								aabb.expand_to(src[i]);
							}
						}
					}

					out_aabb = AABB(Vector3(aabb.position.x, aabb.position.y, 0), Vector3(aabb.size.x, aabb.size.y, 0));

				} else {
					Vector<Vector3> array = in_arrays[ai];
					RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

					const Vector3 *src = array.ptr();

					out_aabb = _compute_aabb_from_points(src, in_vertex_array_len);
					out_aabb.size = out_aabb.size.max(SMALL_VEC3);

					if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
						if (!(in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_NORMAL)) {
							// Early out if we are only setting vertex positions.
							for (int i = 0; i < in_vertex_array_len; i++) {
								Vector3 pos = (src[i] - out_aabb.position) / out_aabb.size;
								uint16_t vector[4] = {
									(uint16_t)CLAMP(pos.x * 65535, 0, 65535),
									(uint16_t)CLAMP(pos.y * 65535, 0, 65535),
									(uint16_t)CLAMP(pos.z * 65535, 0, 65535),
									(uint16_t)0
								};

								memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(uint16_t) * 4);
							}
							continue;
						}

						// Validate normal and tangent arrays.
						RETURN_VALUE_IF(in_arrays[RenderingSystemEnums::ARRAY_NORMAL].get_type() != Variant::PACKED_VECTOR3_ARRAY, ERR_INVALID_PARAMETER);

						Vector<Vector3> normal_array = in_arrays[RenderingSystemEnums::ARRAY_NORMAL];
						RETURN_VALUE_IF(normal_array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);
						const Vector3 *normal_src = normal_array.ptr();

						Variant::Type tangent_type = in_arrays[RenderingSystemEnums::ARRAY_TANGENT].get_type();
						RETURN_VALUE_IF(tangent_type != Variant::PACKED_FLOAT32_ARRAY && tangent_type != Variant::PACKED_FLOAT64_ARRAY && tangent_type != Variant::NIL, ERR_INVALID_PARAMETER);

						// We need a different version if using double precision tangents.
						if (tangent_type == Variant::PACKED_FLOAT32_ARRAY) {
							Vector<float> tangent_array = in_arrays[RenderingSystemEnums::ARRAY_TANGENT];
							RETURN_VALUE_IF(tangent_array.size() != in_vertex_array_len * 4, ERR_INVALID_PARAMETER);
							const float *tangent_src = tangent_array.ptr();

							// Set data for vertex, normal, and tangent.
							for (int i = 0; i < in_vertex_array_len; i++) {
								float angle = 0.0;
								Vector3 axis;
								Vector4 tangent = Vector4(tangent_src[i * 4 + 0], tangent_src[i * 4 + 1], tangent_src[i * 4 + 2], tangent_src[i * 4 + 3]);
								_get_axis_angle(normal_src[i], tangent, angle, axis);

								// Store axis.
								{
									Vector2 res = axis.octahedron_encode();
									uint16_t vector[2] = {
										(uint16_t)CLAMP(res.x * 65535, 0, 65535),
										(uint16_t)CLAMP(res.y * 65535, 0, 65535),
									};

									memcpy(&vw[in_offsets[RenderingSystemEnums::ARRAY_NORMAL] + i * in_normal_stride], vector, 4);
								}

								// Store vertex position + angle.
								{
									Vector3 pos = (src[i] - out_aabb.position) / out_aabb.size;
									uint16_t vector[4] = {
										(uint16_t)CLAMP(pos.x * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.y * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.z * 65535, 0, 65535),
										(uint16_t)CLAMP(angle * 65535, 0, 65535)
									};

									memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(uint16_t) * 4);
								}
							}
						} else if (tangent_type == Variant::PACKED_FLOAT64_ARRAY) {
							Vector<double> tangent_array = in_arrays[RenderingSystemEnums::ARRAY_TANGENT];
							RETURN_VALUE_IF(tangent_array.size() != in_vertex_array_len * 4, ERR_INVALID_PARAMETER);
							const double *tangent_src = tangent_array.ptr();

							// Set data for vertex, normal, and tangent.
							for (int i = 0; i < in_vertex_array_len; i++) {
								float angle;
								Vector3 axis;
								Vector4 tangent = Vector4(tangent_src[i * 4 + 0], tangent_src[i * 4 + 1], tangent_src[i * 4 + 2], tangent_src[i * 4 + 3]);
								_get_axis_angle(normal_src[i], tangent, angle, axis);

								// Store axis.
								{
									Vector2 res = axis.octahedron_encode();
									uint16_t vector[2] = {
										(uint16_t)CLAMP(res.x * 65535, 0, 65535),
										(uint16_t)CLAMP(res.y * 65535, 0, 65535),
									};

									memcpy(&vw[in_offsets[RenderingSystemEnums::ARRAY_NORMAL] + i * in_normal_stride], vector, 4);
								}

								// Store vertex position + angle.
								{
									Vector3 pos = (src[i] - out_aabb.position) / out_aabb.size;
									uint16_t vector[4] = {
										(uint16_t)CLAMP(pos.x * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.y * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.z * 65535, 0, 65535),
										(uint16_t)CLAMP(angle * 65535, 0, 65535)
									};

									memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(uint16_t) * 4);
								}
							}
						} else { // No tangent array.
							// Set data for vertex, normal, and tangent.
							for (int i = 0; i < in_vertex_array_len; i++) {
								float angle;
								Vector3 axis;
								// Generate an arbitrary vector that is tangential to normal.
								// This assumes that the normal is never (0,0,0).
								Vector3 tan = Vector3(normal_src[i].z, -normal_src[i].x, normal_src[i].y).cross(normal_src[i].normalized()).normalized();
								Vector4 tangent = Vector4(tan.x, tan.y, tan.z, 1.0);
								_get_axis_angle(normal_src[i], tangent, angle, axis);

								// Store axis.
								{
									Vector2 res = axis.octahedron_encode();
									uint16_t vector[2] = {
										(uint16_t)CLAMP(res.x * 65535, 0, 65535),
										(uint16_t)CLAMP(res.y * 65535, 0, 65535),
									};

									memcpy(&vw[in_offsets[RenderingSystemEnums::ARRAY_NORMAL] + i * in_normal_stride], vector, 4);
								}

								// Store vertex position + angle.
								{
									Vector3 pos = (src[i] - out_aabb.position) / out_aabb.size;
									uint16_t vector[4] = {
										(uint16_t)CLAMP(pos.x * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.y * 65535, 0, 65535),
										(uint16_t)CLAMP(pos.z * 65535, 0, 65535),
										(uint16_t)CLAMP(angle * 65535, 0, 65535)
									};

									memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(uint16_t) * 4);
								}
							}
						}
					} else {
						for (int i = 0; i < in_vertex_array_len; i++) {
							float vector[3] = { (float)src[i].x, (float)src[i].y, (float)src[i].z };

							memcpy(&vw[in_offsets[ai] + i * in_vertex_stride], vector, sizeof(float) * 3);
						}
					}
				}

			} break;
			case RenderingSystemEnums::ARRAY_NORMAL: {
				// If using compression we store normal while storing vertices.
				if (!(in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
					RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_VECTOR3_ARRAY, ERR_INVALID_PARAMETER);

					Vector<Vector3> array = in_arrays[ai];
					RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

					const Vector3 *src = array.ptr();
					for (int i = 0; i < in_vertex_array_len; i++) {
						Vector2 res = src[i].octahedron_encode();
						uint16_t vector[2] = {
							(uint16_t)CLAMP(res.x * 65535, 0, 65535),
							(uint16_t)CLAMP(res.y * 65535, 0, 65535),
						};

						memcpy(&vw[in_offsets[ai] + i * in_normal_stride], vector, 4);
					}
				}
			} break;

			case RenderingSystemEnums::ARRAY_TANGENT: {
				// If using compression we store tangent while storing vertices.
				if (!(in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
					Variant::Type type = in_arrays[ai].get_type();
					RETURN_VALUE_IF(type != Variant::PACKED_FLOAT32_ARRAY && type != Variant::PACKED_FLOAT64_ARRAY && type != Variant::NIL, ERR_INVALID_PARAMETER);

					if (type == Variant::PACKED_FLOAT32_ARRAY) {
						Vector<float> array = in_arrays[ai];
						RETURN_VALUE_IF(array.size() != in_vertex_array_len * 4, ERR_INVALID_PARAMETER);
						const float *src_ptr = array.ptr();

						for (int i = 0; i < in_vertex_array_len; i++) {
							const Vector3 src(src_ptr[i * 4 + 0], src_ptr[i * 4 + 1], src_ptr[i * 4 + 2]);
							Vector2 res = src.octahedron_tangent_encode(src_ptr[i * 4 + 3]);
							uint16_t vector[2] = {
								(uint16_t)CLAMP(res.x * 65535, 0, 65535),
								(uint16_t)CLAMP(res.y * 65535, 0, 65535),
							};

							if (vector[0] == 0 && vector[1] == 65535) {
								// (1, 1) and (0, 1) decode to the same value, but (0, 1) messes with our compression detection.
								// So we sanitize here.
								vector[0] = 65535;
							}

							memcpy(&vw[in_offsets[ai] + i * in_normal_stride], vector, 4);
						}
					} else if (type == Variant::PACKED_FLOAT64_ARRAY) {
						Vector<double> array = in_arrays[ai];
						RETURN_VALUE_IF(array.size() != in_vertex_array_len * 4, ERR_INVALID_PARAMETER);
						const double *src_ptr = array.ptr();

						for (int i = 0; i < in_vertex_array_len; i++) {
							const Vector3 src(src_ptr[i * 4 + 0], src_ptr[i * 4 + 1], src_ptr[i * 4 + 2]);
							Vector2 res = src.octahedron_tangent_encode(src_ptr[i * 4 + 3]);
							uint16_t vector[2] = {
								(uint16_t)CLAMP(res.x * 65535, 0, 65535),
								(uint16_t)CLAMP(res.y * 65535, 0, 65535),
							};

							if (vector[0] == 0 && vector[1] == 65535) {
								// (1, 1) and (0, 1) decode to the same value, but (0, 1) messes with our compression detection.
								// So we sanitize here.
								vector[0] = 65535;
							}

							memcpy(&vw[in_offsets[ai] + i * in_normal_stride], vector, 4);
						}
					} else { // No tangent array.
						RETURN_VALUE_IF(in_arrays[RenderingSystemEnums::ARRAY_NORMAL].get_type() != Variant::PACKED_VECTOR3_ARRAY, ERR_INVALID_PARAMETER);

						Vector<Vector3> normal_array = in_arrays[RenderingSystemEnums::ARRAY_NORMAL];
						RETURN_VALUE_IF(normal_array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);
						const Vector3 *normal_src = normal_array.ptr();
						// Set data for tangent.
						for (int i = 0; i < in_vertex_array_len; i++) {
							// Generate an arbitrary vector that is tangential to normal.
							// This assumes that the normal is never (0,0,0).
							Vector3 tan = Vector3(normal_src[i].z, -normal_src[i].x, normal_src[i].y).cross(normal_src[i].normalized()).normalized();
							Vector2 res = tan.octahedron_tangent_encode(1.0);
							uint16_t vector[2] = {
								(uint16_t)CLAMP(res.x * 65535, 0, 65535),
								(uint16_t)CLAMP(res.y * 65535, 0, 65535),
							};

							if (vector[0] == 0 && vector[1] == 65535) {
								// (1, 1) and (0, 1) decode to the same value, but (0, 1) messes with our compression detection.
								// So we sanitize here.
								vector[0] = 65535;
							}

							memcpy(&vw[in_offsets[ai] + i * in_normal_stride], vector, 4);
						}
					}
				}
			} break;
			case RenderingSystemEnums::ARRAY_COLOR: {
				RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_COLOR_ARRAY, ERR_INVALID_PARAMETER);

				Vector<Color> array = in_arrays[ai];

				RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

				const Color *src = array.ptr();
				for (int i = 0; i < in_vertex_array_len; i++) {
					uint8_t color8[4] = {
						uint8_t(CLAMP(src[i].r * 255.0, 0.0, 255.0)),
						uint8_t(CLAMP(src[i].g * 255.0, 0.0, 255.0)),
						uint8_t(CLAMP(src[i].b * 255.0, 0.0, 255.0)),
						uint8_t(CLAMP(src[i].a * 255.0, 0.0, 255.0))
					};
					memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], color8, 4);
				}
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV: {
				RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_VECTOR3_ARRAY && in_arrays[ai].get_type() != Variant::PACKED_VECTOR2_ARRAY, ERR_INVALID_PARAMETER);

				Vector<Vector2> array = in_arrays[ai];

				RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

				const Vector2 *src = array.ptr();
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					for (int i = 0; i < in_vertex_array_len; i++) {
						Vector2 vec = src[i];
						if (!out_uv_scale.is_zero_approx()) {
							// Normalize into 0-1 from possible range -uv_scale - uv_scale.
							vec = vec / (Vector2(out_uv_scale.x, out_uv_scale.y)) + Vector2(0.5, 0.5);
						}

						uint16_t uv[2] = { (uint16_t)CLAMP(vec.x * 65535, 0, 65535), (uint16_t)CLAMP(vec.y * 65535, 0, 65535) };
						memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], uv, 4);
					}
				} else {
					for (int i = 0; i < in_vertex_array_len; i++) {
						float uv[2] = { (float)src[i].x, (float)src[i].y };
						memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], uv, 2 * 4);
					}
				}
			} break;

			case RenderingSystemEnums::ARRAY_TEX_UV2: {
				RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_VECTOR3_ARRAY && in_arrays[ai].get_type() != Variant::PACKED_VECTOR2_ARRAY, ERR_INVALID_PARAMETER);

				Vector<Vector2> array = in_arrays[ai];

				RETURN_VALUE_IF(array.size() != in_vertex_array_len, ERR_INVALID_PARAMETER);

				const Vector2 *src = array.ptr();

				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					for (int i = 0; i < in_vertex_array_len; i++) {
						Vector2 vec = src[i];
						if (!out_uv_scale.is_zero_approx()) {
							// Normalize into 0-1 from possible range -uv_scale - uv_scale.
							vec = vec / (Vector2(out_uv_scale.z, out_uv_scale.w)) + Vector2(0.5, 0.5);
						}
						uint16_t uv[2] = { (uint16_t)CLAMP(vec.x * 65535, 0, 65535), (uint16_t)CLAMP(vec.y * 65535, 0, 65535) };
						memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], uv, 4);
					}
				} else {
					for (int i = 0; i < in_vertex_array_len; i++) {
						float uv[2] = { (float)src[i].x, (float)src[i].y };
						memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], uv, 2 * 4);
					}
				}
			} break;
			case RenderingSystemEnums::ARRAY_CUSTOM0:
			case RenderingSystemEnums::ARRAY_CUSTOM1:
			case RenderingSystemEnums::ARRAY_CUSTOM2:
			case RenderingSystemEnums::ARRAY_CUSTOM3: {
				uint32_t type = (in_format_arg >> (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE + RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS * (ai - RenderingSystemEnums::ARRAY_CUSTOM0))) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK;
				switch (type) {
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM:
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF: {
						// Size 4
						RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_BYTE_ARRAY, ERR_INVALID_PARAMETER);

						Vector<uint8_t> array = in_arrays[ai];

						RETURN_VALUE_IF(array.size() != in_vertex_array_len * 4, ERR_INVALID_PARAMETER);

						const uint8_t *src = array.ptr();

						for (int i = 0; i < in_vertex_array_len; i++) {
							memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], &src[i * 4], 4);
						}

					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF: {
						// Size 8
						RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_BYTE_ARRAY, ERR_INVALID_PARAMETER);

						Vector<uint8_t> array = in_arrays[ai];

						RETURN_VALUE_IF(array.size() != in_vertex_array_len * 8, ERR_INVALID_PARAMETER);

						const uint8_t *src = array.ptr();

						for (int i = 0; i < in_vertex_array_len; i++) {
							memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], &src[i * 8], 8);
						}
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT: {
						// RF
						RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_FLOAT32_ARRAY, ERR_INVALID_PARAMETER);

						Vector<float> array = in_arrays[ai];
						int32_t s = type - RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT + 1;

						RETURN_VALUE_IF(array.size() != in_vertex_array_len * s, ERR_INVALID_PARAMETER);

						const float *src = array.ptr();

						for (int i = 0; i < in_vertex_array_len; i++) {
							memcpy(&aw[in_offsets[ai] + i * in_attrib_stride], &src[i * s], sizeof(float) * s);
						}
					} break;
					default: {
					}
				}

			} break;
			case RenderingSystemEnums::ARRAY_WEIGHTS: {
				Variant::Type type = in_arrays[ai].get_type();
				RETURN_VALUE_IF(type != Variant::PACKED_FLOAT32_ARRAY && type != Variant::PACKED_FLOAT64_ARRAY, ERR_INVALID_PARAMETER);
				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;
				if (type == Variant::PACKED_FLOAT32_ARRAY) {
					Vector<float> array = in_arrays[ai];
					RETURN_VALUE_IF(array.size() != (int32_t)(in_vertex_array_len * bone_count), ERR_INVALID_PARAMETER);
					const float *src = array.ptr();
					{
						uint16_t data[8];
						for (int i = 0; i < in_vertex_array_len; i++) {
							for (uint32_t j = 0; j < bone_count; j++) {
								data[j] = CLAMP(src[i * bone_count + j] * 65535, 0, 65535);
							}

							memcpy(&sw[in_offsets[ai] + i * in_skin_stride], data, 2 * bone_count);
						}
					}
				} else { // PACKED_FLOAT64_ARRAY
					Vector<double> array = in_arrays[ai];
					RETURN_VALUE_IF(array.size() != (int32_t)(in_vertex_array_len * bone_count), ERR_INVALID_PARAMETER);
					const double *src = array.ptr();
					{
						uint16_t data[8];
						for (int i = 0; i < in_vertex_array_len; i++) {
							for (uint32_t j = 0; j < bone_count; j++) {
								data[j] = CLAMP(src[i * bone_count + j] * 65535, 0, 65535);
							}

							memcpy(&sw[in_offsets[ai] + i * in_skin_stride], data, 2 * bone_count);
						}
					}
				}
			} break;
			case RenderingSystemEnums::ARRAY_BONES: {
				RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_INT32_ARRAY && in_arrays[ai].get_type() != Variant::PACKED_FLOAT32_ARRAY, ERR_INVALID_PARAMETER);

				Vector<int> array = in_arrays[ai];

				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;

				RETURN_VALUE_IF(array.size() != (int32_t)(in_vertex_array_len * bone_count), ERR_INVALID_PARAMETER);

				const int *src = array.ptr();

				uint16_t data[8];

				for (int i = 0; i < in_vertex_array_len; i++) {
					for (uint32_t j = 0; j < bone_count; j++) {
						data[j] = src[i * bone_count + j];
						max_bone = MAX(data[j], max_bone);
					}

					memcpy(&sw[in_offsets[ai] + i * in_skin_stride], data, 2 * bone_count);
				}

			} break;

			case RenderingSystemEnums::ARRAY_INDEX: {
				RETURN_VALUE_IF_NULL(iw, ERR_INVALID_DATA);
				RETURN_VALUE_IF(in_index_array_len <= 0, ERR_INVALID_DATA);
				RETURN_VALUE_IF(in_arrays[ai].get_type() != Variant::PACKED_INT32_ARRAY, ERR_INVALID_PARAMETER);

				Vector<int> indices = in_arrays[ai];
				RETURN_VALUE_IF(indices.is_empty(), ERR_INVALID_PARAMETER);
				RETURN_VALUE_IF(indices.size() != in_index_array_len, ERR_INVALID_PARAMETER);

				/* determine whether using 16 or 32 bits indices */

				const int *src = indices.ptr();

				for (int i = 0; i < in_index_array_len; i++) {
					if (in_vertex_array_len <= (1 << 16) && in_vertex_array_len > 0) {
						uint16_t v = src[i];

						memcpy(&iw[i * 2], &v, 2);
					} else {
						uint32_t v = src[i];

						memcpy(&iw[i * 4], &v, 4);
					}
				}
			} break;
			default: {
				RETURN_VALUE_AFTER_ERROR(ERR_INVALID_DATA);
			}
		}
	}

	if (in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_BONES) {
		// Create AABBs for each detected bone.
		int total_bones = max_bone + 1;

		bool first = out_bone_aabb.is_empty();

		out_bone_aabb.resize(total_bones);

		int weight_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;

		if (first) {
			for (int i = 0; i < total_bones; i++) {
				out_bone_aabb.write[i].size = Vector3(-1, -1, -1); // Negative means unused.
			}
		}

		Vector<Vector3> vertices = in_arrays[RenderingSystemEnums::ARRAY_VERTEX];
		Vector<int> bones = in_arrays[RenderingSystemEnums::ARRAY_BONES];
		Vector<float> weights = in_arrays[RenderingSystemEnums::ARRAY_WEIGHTS];

		bool any_valid = false;

		if (vertices.size() && bones.size() == vertices.size() * weight_count && weights.size() == bones.size()) {
			int vs = vertices.size();
			const Vector3 *rv = vertices.ptr();
			const int *rb = bones.ptr();
			const float *rw = weights.ptr();

			AABB *bptr = out_bone_aabb.ptrw();

			for (int i = 0; i < vs; i++) {
				Vector3 v = rv[i];
				for (int j = 0; j < weight_count; j++) {
					int idx = rb[i * weight_count + j];
					float w = rw[i * weight_count + j];
					if (w == 0) {
						continue; //break;
					}
					RETURN_VALUE_IF_BAD_INDEX(idx, total_bones, ERR_INVALID_DATA);

					if (bptr[idx].size.x < 0) {
						// First
						bptr[idx] = AABB(v, SMALL_VEC3);
						any_valid = true;
					} else {
						bptr[idx].expand_to(v);
					}
				}
			}
		}

		if (!any_valid && first) {
			out_bone_aabb.clear();
		}
	}
	return OK;
}

uint32_t RenderingSystem::mesh_surface_get_format_offset(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len, int in_array_index_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_array_index_arg, RenderingSystemEnums::ARRAY_MAX, 0);
	in_format_arg = uint64_t(in_format_arg) & ~RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vstr;
	uint32_t ntstr;
	uint32_t astr;
	uint32_t sstr;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, 0, offsets, vstr, ntstr, astr, sstr);
	return offsets[in_array_index_arg];
}

uint32_t RenderingSystem::mesh_surface_get_format_vertex_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const {
	in_format_arg = uint64_t(in_format_arg) & ~RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vstr;
	uint32_t ntstr;
	uint32_t astr;
	uint32_t sstr;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, 0, offsets, vstr, ntstr, astr, sstr);
	return vstr;
}

uint32_t RenderingSystem::mesh_surface_get_format_normal_tangent_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const {
	in_format_arg = uint64_t(in_format_arg) & ~RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vstr;
	uint32_t ntstr;
	uint32_t astr;
	uint32_t sstr;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, 0, offsets, vstr, ntstr, astr, sstr);
	return ntstr;
}

uint32_t RenderingSystem::mesh_surface_get_format_attribute_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const {
	in_format_arg = uint64_t(in_format_arg) & ~RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vstr;
	uint32_t ntstr;
	uint32_t astr;
	uint32_t sstr;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, 0, offsets, vstr, ntstr, astr, sstr);
	return astr;
}

uint32_t RenderingSystem::mesh_surface_get_format_skin_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const {
	in_format_arg = uint64_t(in_format_arg) & ~RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vstr;
	uint32_t ntstr;
	uint32_t astr;
	uint32_t sstr;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, 0, offsets, vstr, ntstr, astr, sstr);
	return sstr;
}

uint32_t RenderingSystem::mesh_surface_get_format_index_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const {
	if (!(in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_INDEX)) {
		return 0;
	}

	// Determine whether using 16 or 32 bits indices.
	if (in_vertex_len <= (1 << 16) && in_vertex_len > 0) {
		return 2;
	} else {
		return 4;
	}
}

void RenderingSystem::mesh_surface_make_offsets_from_format(uint64_t in_format_arg, int in_vertex_len, int in_index_len, uint32_t *out_offsets_arg, uint32_t &out_vertex_element_size, uint32_t &out_normal_element_size, uint32_t &out_attrib_element_size, uint32_t &out_skin_element_size) const {
	out_vertex_element_size = 0;
	out_normal_element_size = 0;
	out_attrib_element_size = 0;
	out_skin_element_size = 0;

	uint32_t *size_accum = nullptr;

	for (int i = 0; i < RenderingSystemEnums::ARRAY_MAX; i++) {
		out_offsets_arg[i] = 0; // Reset

		if (i == RenderingSystemEnums::ARRAY_VERTEX) {
			size_accum = &out_vertex_element_size;
		} else if (i == RenderingSystemEnums::ARRAY_NORMAL) {
			size_accum = &out_normal_element_size;
		} else if (i == RenderingSystemEnums::ARRAY_COLOR) {
			size_accum = &out_attrib_element_size;
		} else if (i == RenderingSystemEnums::ARRAY_BONES) {
			size_accum = &out_skin_element_size;
		}

		if (!(in_format_arg & (1ULL << i))) { // No array
			continue;
		}

		int elem_size = 0;

		switch (i) {
			case RenderingSystemEnums::ARRAY_VERTEX: {
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
					elem_size = 2;
				} else {
					elem_size = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) ? 2 : 3;
				}

				elem_size *= sizeof(float);
			} break;
			case RenderingSystemEnums::ARRAY_NORMAL: {
				elem_size = 4;
			} break;
			case RenderingSystemEnums::ARRAY_TANGENT: {
				elem_size = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) ? 0 : 4;
			} break;
			case RenderingSystemEnums::ARRAY_COLOR: {
				elem_size = 4;
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV: {
				elem_size = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) ? 4 : 8;
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV2: {
				elem_size = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) ? 4 : 8;
			} break;
			case RenderingSystemEnums::ARRAY_CUSTOM0:
			case RenderingSystemEnums::ARRAY_CUSTOM1:
			case RenderingSystemEnums::ARRAY_CUSTOM2:
			case RenderingSystemEnums::ARRAY_CUSTOM3: {
				uint64_t format = (in_format_arg >> (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE + (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS * (i - RenderingSystemEnums::ARRAY_CUSTOM0)))) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK;
				switch (format) {
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM: {
						elem_size = 4;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM: {
						elem_size = 4;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF: {
						elem_size = 4;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF: {
						elem_size = 8;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT: {
						elem_size = 4;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT: {
						elem_size = 8;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT: {
						elem_size = 12;
					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT: {
						elem_size = 16;
					} break;
				}
			} break;
			case RenderingSystemEnums::ARRAY_WEIGHTS: {
				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;
				elem_size = sizeof(uint16_t) * bone_count;

			} break;
			case RenderingSystemEnums::ARRAY_BONES: {
				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;
				elem_size = sizeof(uint16_t) * bone_count;
			} break;
			case RenderingSystemEnums::ARRAY_INDEX: {
				if (in_index_len <= 0) {
					PRINT_ERROR("index_array_len==NO_INDEX_ARRAY");
					break;
				}
				/* determine whether using 16 or 32 bits indices */
				if (in_vertex_len <= (1 << 16) && in_vertex_len > 0) {
					elem_size = 2;
				} else {
					elem_size = 4;
				}
				out_offsets_arg[i] = elem_size;
				continue;
			}
			default: {
				RETURN_AFTER_ERROR();
			}
		}

		if (size_accum != nullptr) {
			out_offsets_arg[i] = (*size_accum);
			if (i == RenderingSystemEnums::ARRAY_NORMAL || i == RenderingSystemEnums::ARRAY_TANGENT) {
				out_offsets_arg[i] += out_vertex_element_size * in_vertex_len;
			}
			(*size_accum) += elem_size;
		} else {
			out_offsets_arg[i] = 0;
		}
	}
}

Error RenderingSystem::mesh_create_surface_data_from_arrays(RenderingSystemTypes::SurfaceData *out_surface_data, RenderingSystemEnums::PrimitiveType in_primitive, const Array &in_arrays, const Array &in_blend_shapes, const Dictionary &in_lods, uint64_t in_compress_format) {
	RETURN_VALUE_IF_BAD_INDEX(in_primitive, RenderingSystemEnums::PRIMITIVE_MAX, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_arrays.size() != RenderingSystemEnums::ARRAY_MAX, ERR_INVALID_PARAMETER);

	uint64_t format = 0;

	// Validation
	int index_array_len = 0;
	int array_len = 0;

	for (int i = 0; i < in_arrays.size(); i++) {
		if (in_arrays[i].get_type() == Variant::NIL) {
			continue;
		}

		format |= (1ULL << i);

		if (i == RenderingSystemEnums::ARRAY_VERTEX) {
			switch (in_arrays[i].get_type()) {
				case Variant::PACKED_VECTOR2_ARRAY: {
					Vector<Vector2> v2 = in_arrays[i];
					array_len = v2.size();
					format |= RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES;
				} break;
				case Variant::PACKED_VECTOR3_ARRAY: {
					RETURN_VALUE_IF(in_compress_format & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES, ERR_INVALID_PARAMETER);
					Vector<Vector3> v3 = in_arrays[i];
					array_len = v3.size();
				} break;
				default: {
					RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_DATA, "Vertex array must be a PackedVector2Array or PackedVector3Array.");
				} break;
			}
			RETURN_VALUE_IF(array_len == 0, ERR_INVALID_DATA);
		} else if (i == RenderingSystemEnums::ARRAY_NORMAL) {
			if (in_arrays[RenderingSystemEnums::ARRAY_TANGENT].get_type() == Variant::NIL) {
				// We must use tangents if using normals.
				format |= (1ULL << RenderingSystemEnums::ARRAY_TANGENT);
			}
		} else if (i == RenderingSystemEnums::ARRAY_BONES) {
			switch (in_arrays[i].get_type()) {
				case Variant::PACKED_INT32_ARRAY: {
					Vector<Vector3> vertices = in_arrays[RenderingSystemEnums::ARRAY_VERTEX];
					Vector<int32_t> bones = in_arrays[i];
					int32_t bone_8_group_count = bones.size() / (RenderingSystemEnums::ARRAY_WEIGHTS_SIZE * 2);
					int32_t vertex_count = vertices.size();
					if (vertex_count == bone_8_group_count) {
						format |= RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
					}
				} break;
				default: {
					RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_DATA, "Bones array must be a PackedInt32Array.");
				} break;
			}
		} else if (i == RenderingSystemEnums::ARRAY_INDEX) {
			index_array_len = PackedInt32Array(in_arrays[i]).size();
		}
	}

	if (in_blend_shapes.size()) {
		// Validate format for morphs.
		for (int i = 0; i < in_blend_shapes.size(); i++) {
			uint32_t bsformat = 0;
			Array arr = in_blend_shapes[i];
			for (int j = 0; j < arr.size(); j++) {
				if (arr[j].get_type() != Variant::NIL) {
					bsformat |= (1 << j);
				}
			}
			if (bsformat & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) {
				// We must use tangents if using normals.
				bsformat |= RenderingSystemEnums::ARRAY_FORMAT_TANGENT;
			}

			RETURN_VALUE_IF_MSG(bsformat != (format & RenderingSystemEnums::ARRAY_FORMAT_BLEND_SHAPE_MASK), ERR_INVALID_PARAMETER, "Blend shape format must match the main array format for Vertex, Normal and Tangent arrays.");
		}
	}

	for (uint32_t i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; ++i) {
		// Include custom array format type.
		if (format & (1ULL << (RenderingSystemEnums::ARRAY_CUSTOM0 + i))) {
			format |= (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK << (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE + i * RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS)) & in_compress_format;
		}
	}

	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];

	uint32_t vertex_element_size;
	uint32_t normal_element_size;
	uint32_t attrib_element_size;
	uint32_t skin_element_size;

	uint64_t mask = (1ULL << RenderingSystemEnums::ARRAY_MAX) - 1ULL;
	format |= (~mask) & in_compress_format; // Make the full format.

	// Blend shapes have no compressed layout, and their data must use the stride of the surface.
	if (!in_blend_shapes.is_empty() && (format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
		PRINT_WARNING("Surfaces with blend shapes are stored uncompressed.");
		format &= ~(uint64_t)RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
	}

	// Force version to the current version as this function will always return a surface with the current version.
	format &= ~(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_MASK << RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT);
	format |= RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION & (RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_MASK << RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT);

	mesh_surface_make_offsets_from_format(format, array_len, index_array_len, offsets, vertex_element_size, normal_element_size, attrib_element_size, skin_element_size);

	if ((format & RenderingSystemEnums::ARRAY_FORMAT_VERTEX) == 0 && !(format & RenderingSystemEnums::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY)) {
		PRINT_ERROR("Mesh created without vertex array. This mesh will not be visible with the default shader. If using an empty vertex array is intentional, create the mesh with the RSE::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY flag to silence this error.");
		// Set the flag here after warning to suppress errors down the pipeline.
		format |= RenderingSystemEnums::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY;
	}

	if ((format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) && ((format & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) || (format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT))) {
		// If using normals or tangents, then we need all three.
		RETURN_VALUE_IF_MSG(!(format & RenderingSystemEnums::ARRAY_FORMAT_VERTEX), ERR_INVALID_PARAMETER, "Can't use compression flag 'RSE::ARRAY_FLAG_COMPRESS_ATTRIBUTES' while using normals or tangents without vertex array.");
		RETURN_VALUE_IF_MSG(!(format & RenderingSystemEnums::ARRAY_FORMAT_NORMAL), ERR_INVALID_PARAMETER, "Can't use compression flag 'RSE::ARRAY_FLAG_COMPRESS_ATTRIBUTES' while using tangents without normal array.");
	}

	int vertex_array_size = (vertex_element_size + normal_element_size) * array_len;
	int attrib_array_size = attrib_element_size * array_len;
	int skin_array_size = skin_element_size * array_len;
	int index_array_size = offsets[RenderingSystemEnums::ARRAY_INDEX] * index_array_len;

	Vector<uint8_t> vertex_array;
	vertex_array.resize(vertex_array_size);

	Vector<uint8_t> attrib_array;
	attrib_array.resize(attrib_array_size);

	Vector<uint8_t> skin_array;
	skin_array.resize(skin_array_size);

	Vector<uint8_t> index_array;
	index_array.resize(index_array_size);

	AABB aabb;
	Vector<AABB> bone_aabb;

	Vector4 uv_scale = Vector4(0.0, 0.0, 0.0, 0.0);

	Error err = _surface_set_data(in_arrays, format, offsets, vertex_element_size, normal_element_size, attrib_element_size, skin_element_size, vertex_array, attrib_array, skin_array, array_len, index_array, index_array_len, aabb, bone_aabb, uv_scale);
	RETURN_VALUE_IF_MSG(err != OK, ERR_INVALID_DATA, "Invalid array format for surface.");

	Vector<uint8_t> blend_shape_data;

	if (in_blend_shapes.size()) {
		const uint32_t bs_format = format & (RenderingSystemEnums::ARRAY_FORMAT_BLEND_SHAPE_MASK | RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
		for (int i = 0; i < in_blend_shapes.size(); i++) {
			Vector<uint8_t> vertex_array_shape;
			vertex_array_shape.resize(vertex_array_size);
			Vector<uint8_t> noindex;
			Vector<uint8_t> noattrib;
			Vector<uint8_t> noskin;

			AABB laabb;
			Vector4 bone_uv_scale; // Not used.
			Error err2 = _surface_set_data(in_blend_shapes[i], bs_format, offsets, vertex_element_size, normal_element_size, 0, 0, vertex_array_shape, noattrib, noskin, array_len, noindex, 0, laabb, bone_aabb, bone_uv_scale);
			aabb.merge_with(laabb);
			RETURN_VALUE_IF_MSG(err2 != OK, ERR_INVALID_DATA, "Invalid blend shape array format for surface.");

			blend_shape_data.append_array(vertex_array_shape);
		}
	}
	Vector<RenderingSystemTypes::SurfaceData::LOD> lods;
	if (index_array_len) {
		LocalVector<Variant> keys = in_lods.get_key_list();
		keys.sort(); // otherwise lod levels may get skipped
		for (const Variant &E : keys) {
			float distance = E;
			CONTINUE_IF(distance <= 0.0);
			Vector<int> indices = in_lods[E];
			CONTINUE_IF(indices.is_empty());
			uint32_t index_count = indices.size();
			CONTINUE_IF(index_count >= (uint32_t)index_array_len); // Should be smaller..

			const int *r = indices.ptr();

			Vector<uint8_t> data;
			if (array_len <= 65536) {
				// 16 bits indices
				data.resize(indices.size() * 2);
				uint8_t *w = data.ptrw();
				uint16_t *index_ptr = (uint16_t *)w;
				for (uint32_t i = 0; i < index_count; i++) {
					index_ptr[i] = r[i];
				}
			} else {
				// 32 bits indices
				data.resize(indices.size() * 4);
				uint8_t *w = data.ptrw();
				uint32_t *index_ptr = (uint32_t *)w;
				for (uint32_t i = 0; i < index_count; i++) {
					index_ptr[i] = r[i];
				}
			}

			RenderingSystemTypes::SurfaceData::LOD lod;
			lod.edge_length = distance;
			lod.index_data = data;
			lods.push_back(lod);
		}
	}

	RenderingSystemTypes::SurfaceData &surface_data = *out_surface_data;
	surface_data.format = format;
	surface_data.primitive = in_primitive;
	surface_data.aabb = aabb;
	surface_data.vertex_data = vertex_array;
	surface_data.attribute_data = attrib_array;
	surface_data.skin_data = skin_array;
	surface_data.vertex_count = array_len;
	surface_data.index_data = index_array;
	surface_data.index_count = index_array_len;
	surface_data.blend_shape_data = blend_shape_data;
	surface_data.bone_aabbs = bone_aabb;
	surface_data.lods = lods;
	surface_data.uv_scale = uv_scale;

	return OK;
}

void RenderingSystem::mesh_add_surface_from_arrays(RID in_mesh, RenderingSystemEnums::PrimitiveType in_primitive, const Array &in_arrays, const Array &in_blend_shapes, const Dictionary &in_lods, BitField<RenderingSystemEnums::ArrayFormat> in_compress_format) {
	RenderingSystemTypes::SurfaceData sd;
	Error err = mesh_create_surface_data_from_arrays(&sd, in_primitive, in_arrays, in_blend_shapes, in_lods, in_compress_format);
	if (err != OK) {
		return;
	}
	mesh_add_surface(in_mesh, sd);
}

Array RenderingSystem::_get_array_from_surface(uint64_t in_format_arg, Vector<uint8_t> in_vertex_data, Vector<uint8_t> in_attrib_data, Vector<uint8_t> in_skin_data, int in_vertex_len, Vector<uint8_t> in_index_data, int in_index_len, const AABB &in_aabb_arg, const Vector4 &in_uv_scale) const {
	uint32_t offsets[RenderingSystemEnums::ARRAY_MAX];

	uint32_t vertex_elem_size;
	uint32_t normal_elem_size;
	uint32_t attrib_elem_size;
	uint32_t skin_elem_size;
	mesh_surface_make_offsets_from_format(in_format_arg, in_vertex_len, in_index_len, offsets, vertex_elem_size, normal_elem_size, attrib_elem_size, skin_elem_size);

	Array ret;
	ret.resize(RenderingSystemEnums::ARRAY_MAX);

	const uint8_t *r = in_vertex_data.ptr();
	const uint8_t *ar = in_attrib_data.ptr();
	const uint8_t *sr = in_skin_data.ptr();

	for (int i = 0; i < RenderingSystemEnums::ARRAY_MAX; i++) {
		if (!(in_format_arg & (1ULL << i))) {
			continue;
		}

		switch (i) {
			case RenderingSystemEnums::ARRAY_VERTEX: {
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
					Vector<Vector2> arr_2d;
					arr_2d.resize(in_vertex_len);

					{
						Vector2 *w = arr_2d.ptrw();

						for (int j = 0; j < in_vertex_len; j++) {
							const float *v = reinterpret_cast<const float *>(&r[j * vertex_elem_size + offsets[i]]);
							w[j] = Vector2(v[0], v[1]);
						}
					}

					ret[i] = arr_2d;
				} else {
					Vector<Vector3> arr_3d;
					arr_3d.resize(in_vertex_len);

					{
						Vector3 *w = arr_3d.ptrw();

						if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
							// We only have vertices to read, so just read them and skip everything else.
							if (!(in_format_arg & RenderingSystemEnums::ARRAY_FORMAT_NORMAL)) {
								for (int j = 0; j < in_vertex_len; j++) {
									const uint16_t *v = reinterpret_cast<const uint16_t *>(&r[j * vertex_elem_size + offsets[i]]);
									Vector3 vec = Vector3(float(v[0]) / 65535.0, float(v[1]) / 65535.0, float(v[2]) / 65535.0);
									w[j] = (vec * in_aabb_arg.size) + in_aabb_arg.position;
								}
								ret[i] = arr_3d;
								continue;
							}

							Vector<Vector3> normals;
							normals.resize(in_vertex_len);
							Vector3 *normalsw = normals.ptrw();

							Vector<float> tangents;
							tangents.resize(in_vertex_len * 4);
							float *tangentsw = tangents.ptrw();

							for (int j = 0; j < in_vertex_len; j++) {
								const uint32_t n = *(const uint32_t *)&r[j * normal_elem_size + offsets[RenderingSystemEnums::ARRAY_NORMAL]];
								Vector3 axis = Vector3::octahedron_decode(Vector2((n & 0xFFFF) / 65535.0, ((n >> 16) & 0xFFFF) / 65535.0));

								const uint16_t *v = reinterpret_cast<const uint16_t *>(&r[j * vertex_elem_size + offsets[i]]);
								Vector3 vec = Vector3(float(v[0]) / 65535.0, float(v[1]) / 65535.0, float(v[2]) / 65535.0);
								float angle = float(v[3]) / 65535.0;
								w[j] = (vec * in_aabb_arg.size) + in_aabb_arg.position;

								Vector3 normal;
								Vector4 tan;
								_get_tbn_from_axis_angle(axis, angle, normal, tan);

								normalsw[j] = normal;
								tangentsw[j * 4 + 0] = tan.x;
								tangentsw[j * 4 + 1] = tan.y;
								tangentsw[j * 4 + 2] = tan.z;
								tangentsw[j * 4 + 3] = tan.w;
							}
							ret[RenderingSystemEnums::ARRAY_NORMAL] = normals;
							ret[RenderingSystemEnums::ARRAY_TANGENT] = tangents;

						} else {
							for (int j = 0; j < in_vertex_len; j++) {
								const float *v = reinterpret_cast<const float *>(&r[j * vertex_elem_size + offsets[i]]);
								w[j] = Vector3(v[0], v[1], v[2]);
							}
						}
					}

					ret[i] = arr_3d;
				}

			} break;
			case RenderingSystemEnums::ARRAY_NORMAL: {
				if (!(in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
					Vector<Vector3> arr;
					arr.resize(in_vertex_len);

					Vector3 *w = arr.ptrw();

					for (int j = 0; j < in_vertex_len; j++) {
						const uint32_t v = *(const uint32_t *)&r[j * normal_elem_size + offsets[i]];

						w[j] = Vector3::octahedron_decode(Vector2((v & 0xFFFF) / 65535.0, ((v >> 16) & 0xFFFF) / 65535.0));
					}

					ret[i] = arr;
				}
			} break;

			case RenderingSystemEnums::ARRAY_TANGENT: {
				if (!(in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES)) {
					Vector<float> arr;
					arr.resize(in_vertex_len * 4);

					float *w = arr.ptrw();

					for (int j = 0; j < in_vertex_len; j++) {
						const uint32_t v = *(const uint32_t *)&r[j * normal_elem_size + offsets[i]];
						float tangent_sign;
						Vector3 res = Vector3::octahedron_tangent_decode(Vector2((v & 0xFFFF) / 65535.0, ((v >> 16) & 0xFFFF) / 65535.0), &tangent_sign);
						w[j * 4 + 0] = res.x;
						w[j * 4 + 1] = res.y;
						w[j * 4 + 2] = res.z;
						w[j * 4 + 3] = tangent_sign;
					}

					ret[i] = arr;
				}
			} break;
			case RenderingSystemEnums::ARRAY_COLOR: {
				Vector<Color> arr;
				arr.resize(in_vertex_len);

				Color *w = arr.ptrw();

				for (int32_t j = 0; j < in_vertex_len; j++) {
					const uint8_t *v = reinterpret_cast<const uint8_t *>(&ar[j * attrib_elem_size + offsets[i]]);

					w[j] = Color(v[0] / 255.0, v[1] / 255.0, v[2] / 255.0, v[3] / 255.0);
				}

				ret[i] = arr;
			} break;
			case RenderingSystemEnums::ARRAY_TEX_UV: {
				Vector<Vector2> arr;
				arr.resize(in_vertex_len);

				Vector2 *w = arr.ptrw();
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					for (int j = 0; j < in_vertex_len; j++) {
						const uint16_t *v = reinterpret_cast<const uint16_t *>(&ar[j * attrib_elem_size + offsets[i]]);
						Vector2 vec = Vector2(float(v[0]) / 65535.0, float(v[1]) / 65535.0);
						if (!in_uv_scale.is_zero_approx()) {
							vec = (vec - Vector2(0.5, 0.5)) * Vector2(in_uv_scale.x, in_uv_scale.y);
						}

						w[j] = vec;
					}
				} else {
					for (int j = 0; j < in_vertex_len; j++) {
						const float *v = reinterpret_cast<const float *>(&ar[j * attrib_elem_size + offsets[i]]);
						w[j] = Vector2(v[0], v[1]);
					}
				}
				ret[i] = arr;
			} break;

			case RenderingSystemEnums::ARRAY_TEX_UV2: {
				Vector<Vector2> arr;
				arr.resize(in_vertex_len);

				Vector2 *w = arr.ptrw();

				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
					for (int j = 0; j < in_vertex_len; j++) {
						const uint16_t *v = reinterpret_cast<const uint16_t *>(&ar[j * attrib_elem_size + offsets[i]]);
						Vector2 vec = Vector2(float(v[0]) / 65535.0, float(v[1]) / 65535.0);
						if (!in_uv_scale.is_zero_approx()) {
							vec = (vec - Vector2(0.5, 0.5)) * Vector2(in_uv_scale.z, in_uv_scale.w);
						}
						w[j] = vec;
					}
				} else {
					for (int j = 0; j < in_vertex_len; j++) {
						const float *v = reinterpret_cast<const float *>(&ar[j * attrib_elem_size + offsets[i]]);
						w[j] = Vector2(v[0], v[1]);
					}
				}

				ret[i] = arr;

			} break;
			case RenderingSystemEnums::ARRAY_CUSTOM0:
			case RenderingSystemEnums::ARRAY_CUSTOM1:
			case RenderingSystemEnums::ARRAY_CUSTOM2:
			case RenderingSystemEnums::ARRAY_CUSTOM3: {
				uint32_t type = (in_format_arg >> (RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE + RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS * (i - RenderingSystemEnums::ARRAY_CUSTOM0))) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK;
				switch (type) {
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM:
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF: {
						// Size 4
						int s = type == RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF ? 8 : 4;
						Vector<uint8_t> arr;
						arr.resize(in_vertex_len * s);

						uint8_t *w = arr.ptrw();

						for (int j = 0; j < in_vertex_len; j++) {
							const uint8_t *v = reinterpret_cast<const uint8_t *>(&ar[j * attrib_elem_size + offsets[i]]);
							memcpy(&w[j * s], v, s);
						}

						ret[i] = arr;

					} break;
					case RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT:
					case RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT: {
						uint32_t s = type - RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT + 1;

						Vector<float> arr;
						arr.resize(s * in_vertex_len);

						float *w = arr.ptrw();

						for (int j = 0; j < in_vertex_len; j++) {
							const float *v = reinterpret_cast<const float *>(&ar[j * attrib_elem_size + offsets[i]]);
							memcpy(&w[j * s], v, s * sizeof(float));
						}
						ret[i] = arr;

					} break;
					default: {
					}
				}

			} break;
			case RenderingSystemEnums::ARRAY_WEIGHTS: {
				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;

				Vector<float> arr;
				arr.resize(in_vertex_len * bone_count);
				{
					float *w = arr.ptrw();

					for (int j = 0; j < in_vertex_len; j++) {
						const uint16_t *v = (const uint16_t *)&sr[j * skin_elem_size + offsets[i]];
						for (uint32_t k = 0; k < bone_count; k++) {
							w[j * bone_count + k] = float(v[k] / 65535.0);
						}
					}
				}

				ret[i] = arr;

			} break;
			case RenderingSystemEnums::ARRAY_BONES: {
				uint32_t bone_count = (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? 8 : 4;

				Vector<int> arr;
				arr.resize(in_vertex_len * bone_count);

				int *w = arr.ptrw();

				for (int j = 0; j < in_vertex_len; j++) {
					const uint16_t *v = (const uint16_t *)&sr[j * skin_elem_size + offsets[i]];
					for (uint32_t k = 0; k < bone_count; k++) {
						w[j * bone_count + k] = v[k];
					}
				}

				ret[i] = arr;

			} break;
			case RenderingSystemEnums::ARRAY_INDEX: {
				/* determine whether using 16 or 32 bits indices */

				const uint8_t *ir = in_index_data.ptr();

				Vector<int> arr;
				arr.resize(in_index_len);
				if (in_vertex_len <= (1 << 16) && in_vertex_len > 0) {
					int *w = arr.ptrw();

					for (int j = 0; j < in_index_len; j++) {
						const uint16_t *v = (const uint16_t *)&ir[j * 2];
						w[j] = *v;
					}
				} else {
					int *w = arr.ptrw();

					for (int j = 0; j < in_index_len; j++) {
						const int *v = (const int *)&ir[j * 4];
						w[j] = *v;
					}
				}
				ret[i] = arr;
			} break;
			default: {
				RETURN_VALUE_AFTER_ERROR(ret);
			}
		}
	}

	return ret;
}

Array RenderingSystem::mesh_surface_get_arrays(RID in_mesh, int in_surface) const {
	RenderingSystemTypes::SurfaceData sd = mesh_get_surface(in_mesh, in_surface);
	return mesh_create_arrays_from_surface_data(sd);
}

Dictionary RenderingSystem::mesh_surface_get_lods(RID in_mesh, int in_surface) const {
	RenderingSystemTypes::SurfaceData sd = mesh_get_surface(in_mesh, in_surface);
	RETURN_VALUE_IF(sd.vertex_count == 0, Dictionary());

	Dictionary ret;

	for (int i = 0; i < sd.lods.size(); i++) {
		Vector<int> lods;
		if (sd.vertex_count <= 65536) {
			uint32_t lc = sd.lods[i].index_data.size() / 2;
			lods.resize(lc);
			const uint8_t *r = sd.lods[i].index_data.ptr();
			const uint16_t *rptr = (const uint16_t *)r;
			int *w = lods.ptrw();
			for (uint32_t j = 0; j < lc; j++) {
				w[j] = rptr[j];
			}
		} else {
			uint32_t lc = sd.lods[i].index_data.size() / 4;
			lods.resize(lc);
			const uint8_t *r = sd.lods[i].index_data.ptr();
			const uint32_t *rptr = (const uint32_t *)r;
			int *w = lods.ptrw();
			for (uint32_t j = 0; j < lc; j++) {
				w[j] = rptr[j];
			}
		}

		ret[sd.lods[i].edge_length] = lods;
	}

	return ret;
}

TypedArray<Array> RenderingSystem::mesh_surface_get_blend_shape_arrays(RID in_mesh, int in_surface) const {
	RenderingSystemTypes::SurfaceData sd = mesh_get_surface(in_mesh, in_surface);
	RETURN_VALUE_IF(sd.vertex_count == 0, Array());

	Vector<uint8_t> blend_shape_data = sd.blend_shape_data;

	if (blend_shape_data.size() > 0) {
		uint32_t bs_offsets[RenderingSystemEnums::ARRAY_MAX];
		const uint32_t bs_format = sd.format & (RenderingSystemEnums::ARRAY_FORMAT_BLEND_SHAPE_MASK | RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
		uint32_t vertex_elem_size;
		uint32_t normal_elem_size;
		uint32_t attrib_elem_size;
		uint32_t skin_elem_size;

		mesh_surface_make_offsets_from_format(bs_format, sd.vertex_count, 0, bs_offsets, vertex_elem_size, normal_elem_size, attrib_elem_size, skin_elem_size);

		int divisor = (vertex_elem_size + normal_elem_size) * sd.vertex_count;
		RETURN_VALUE_IF((blend_shape_data.size() % divisor) != 0, Array());

		uint32_t blend_shape_count = blend_shape_data.size() / divisor;

		RETURN_VALUE_IF(blend_shape_count != (uint32_t)mesh_get_blend_shape_count(in_mesh), Array());

		TypedArray<Array> blend_shape_array;
		blend_shape_array.resize(mesh_get_blend_shape_count(in_mesh));
		for (uint32_t i = 0; i < blend_shape_count; i++) {
			Vector<uint8_t> bs_data = blend_shape_data.slice(i * divisor, (i + 1) * divisor);
			Vector<uint8_t> unused;
			blend_shape_array.set(i, _get_array_from_surface(bs_format, bs_data, unused, unused, sd.vertex_count, unused, 0, sd.aabb, sd.uv_scale));
		}

		return blend_shape_array;
	} else {
		return TypedArray<Array>();
	}
}

Array RenderingSystem::mesh_create_arrays_from_surface_data(const RenderingSystemTypes::SurfaceData &in_data_arg) const {
	Vector<uint8_t> vertex_data = in_data_arg.vertex_data;
	Vector<uint8_t> attrib_data = in_data_arg.attribute_data;
	Vector<uint8_t> skin_data = in_data_arg.skin_data;

	RETURN_VALUE_IF(vertex_data.is_empty() && (in_data_arg.format & RenderingSystemEnums::ARRAY_FORMAT_VERTEX), Array());
	int vertex_len = in_data_arg.vertex_count;

	Vector<uint8_t> index_data = in_data_arg.index_data;
	int index_len = in_data_arg.index_count;

	uint64_t format = in_data_arg.format;

	return _get_array_from_surface(format, vertex_data, attrib_data, skin_data, vertex_len, index_data, index_len, in_data_arg.aabb, in_data_arg.uv_scale);
}

Rect2 RenderingSystem::debug_canvas_item_get_rect(RID in_item) {
#ifdef TOOLS_ENABLED
	return _debug_canvas_item_get_rect(in_item);
#else
	return Rect2();
#endif
}

int RenderingSystem::global_shader_uniform_type_get_shader_datatype(RenderingSystemEnums::GlobalShaderParameterType in_type_arg) {
	switch (in_type_arg) {
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL:
			return ShaderLanguage::TYPE_BOOL;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC2:
			return ShaderLanguage::TYPE_BVEC2;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC3:
			return ShaderLanguage::TYPE_BVEC3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC4:
			return ShaderLanguage::TYPE_BVEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_INT:
			return ShaderLanguage::TYPE_INT;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC2:
			return ShaderLanguage::TYPE_IVEC2;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC3:
			return ShaderLanguage::TYPE_IVEC3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC4:
			return ShaderLanguage::TYPE_IVEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2I:
			return ShaderLanguage::TYPE_IVEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UINT:
			return ShaderLanguage::TYPE_UINT;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC2:
			return ShaderLanguage::TYPE_UVEC2;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC3:
			return ShaderLanguage::TYPE_UVEC3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC4:
			return ShaderLanguage::TYPE_UVEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT:
			return ShaderLanguage::TYPE_FLOAT;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2:
			return ShaderLanguage::TYPE_VEC2;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3:
			return ShaderLanguage::TYPE_VEC3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4:
			return ShaderLanguage::TYPE_VEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR:
			return ShaderLanguage::TYPE_VEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2:
			return ShaderLanguage::TYPE_VEC4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2:
			return ShaderLanguage::TYPE_MAT2;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3:
			return ShaderLanguage::TYPE_MAT3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4:
			return ShaderLanguage::TYPE_MAT4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D:
			return ShaderLanguage::TYPE_MAT3;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM:
			return ShaderLanguage::TYPE_MAT4;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D:
			return ShaderLanguage::TYPE_SAMPLER2D;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2DARRAY:
			return ShaderLanguage::TYPE_SAMPLER2DARRAY;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER3D:
			return ShaderLanguage::TYPE_SAMPLER3D;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLERCUBE:
			return ShaderLanguage::TYPE_SAMPLERCUBE;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLEREXT:
			return ShaderLanguage::TYPE_SAMPLEREXT;
		default:
			return ShaderLanguage::TYPE_MAX; // Invalid or not found.
	}
}

#ifdef RD_ENABLED
RenderingDevice *RenderingSystem::get_rendering_device() const {
	// Return the rendering device we're using globally.
	return RenderingDevice::get_singleton();
}

RenderingDevice *RenderingSystem::create_local_rendering_device() const {
	RenderingDevice *device = RenderingDevice::get_singleton();
	if (!device) {
		return nullptr;
	}
	return device->create_local_device();
}
#endif // RD_ENABLED

static Vector<Ref<Image>> _get_imgvec(const TypedArray<Image> &in_layers) {
	Vector<Ref<Image>> images;
	images.resize(in_layers.size());
	for (int i = 0; i < in_layers.size(); i++) {
		images.write[i] = in_layers[i];
	}
	return images;
}

RID RenderingSystem::_texture_2d_layered_create(const TypedArray<Image> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	return texture_2d_layered_create(_get_imgvec(in_layers), in_layered_type);
}
RID RenderingSystem::_texture_3d_create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const TypedArray<Image> &in_data_arg) {
	return texture_3d_create(in_format_arg, in_width_arg, in_height_arg, in_depth, in_mipmaps, _get_imgvec(in_data_arg));
}

void RenderingSystem::_texture_3d_update(RID in_texture, const TypedArray<Image> &in_data_arg) {
	texture_3d_update(in_texture, _get_imgvec(in_data_arg));
}

TypedArray<Image> RenderingSystem::_texture_3d_get(RID in_texture) const {
	Vector<Ref<Image>> images = texture_3d_get(in_texture);
	TypedArray<Image> ret;
	ret.resize(images.size());
	for (int i = 0; i < images.size(); i++) {
		ret[i] = images[i];
	}
	return ret;
}

TypedArray<Dictionary> RenderingSystem::_shader_get_shader_parameter_list(RID in_shader) const {
	List<PropertyInfo> l;
	get_shader_parameter_list(in_shader, &l);
	return convert_property_list(&l);
}

static RenderingSystemTypes::SurfaceData _dict_to_surf(const Dictionary &in_dictionary) {
	RETURN_VALUE_IF(!in_dictionary.has("primitive"), RenderingSystemTypes::SurfaceData());
	RETURN_VALUE_IF(!in_dictionary.has("format"), RenderingSystemTypes::SurfaceData());
	RETURN_VALUE_IF(!in_dictionary.has("vertex_data"), RenderingSystemTypes::SurfaceData());
	RETURN_VALUE_IF(!in_dictionary.has("vertex_count"), RenderingSystemTypes::SurfaceData());
	RETURN_VALUE_IF(!in_dictionary.has("aabb"), RenderingSystemTypes::SurfaceData());

	RenderingSystemTypes::SurfaceData sd;

	sd.primitive = RenderingSystemEnums::PrimitiveType(int(in_dictionary["primitive"]));
	sd.format = in_dictionary["format"];
	sd.vertex_data = in_dictionary["vertex_data"];
	if (in_dictionary.has("attribute_data")) {
		sd.attribute_data = in_dictionary["attribute_data"];
	}
	if (in_dictionary.has("skin_data")) {
		sd.skin_data = in_dictionary["skin_data"];
	}

	sd.vertex_count = in_dictionary["vertex_count"];

	if (in_dictionary.has("index_data")) {
		sd.index_data = in_dictionary["index_data"];
		RETURN_VALUE_IF(!in_dictionary.has("index_count"), RenderingSystemTypes::SurfaceData());
		sd.index_count = in_dictionary["index_count"];
	}

	sd.aabb = in_dictionary["aabb"];
	if (in_dictionary.has("uv_scale")) {
		sd.uv_scale = in_dictionary["uv_scale"];
	}

	if (in_dictionary.has("lods")) {
		Array lods = in_dictionary["lods"];
		for (int i = 0; i < lods.size(); i++) {
			Dictionary lod = lods[i];
			CONTINUE_IF(!lod.has("edge_length"));
			CONTINUE_IF(!lod.has("index_data"));
			RenderingSystemTypes::SurfaceData::LOD l;
			l.edge_length = lod["edge_length"];
			l.index_data = lod["index_data"];
			sd.lods.push_back(l);
		}
	}

	if (in_dictionary.has("bone_aabbs")) {
		Array aabbs = in_dictionary["bone_aabbs"];
		for (int i = 0; i < aabbs.size(); i++) {
			AABB aabb = aabbs[i];
			sd.bone_aabbs.push_back(aabb);
		}
	}

	if (in_dictionary.has("blend_shape_data")) {
		sd.blend_shape_data = in_dictionary["blend_shape_data"];
	}

	if (in_dictionary.has("material")) {
		sd.material = in_dictionary["material"];
	}

	return sd;
}
RID RenderingSystem::_mesh_create_from_surfaces(const TypedArray<Dictionary> &in_surfaces, int in_blend_shape_count) {
	Vector<RenderingSystemTypes::SurfaceData> surfaces;
	for (int i = 0; i < in_surfaces.size(); i++) {
		surfaces.push_back(_dict_to_surf(in_surfaces[i]));
	}
	return mesh_create_from_surfaces(surfaces);
}
void RenderingSystem::_mesh_add_surface(RID in_mesh, const Dictionary &in_surface) {
	mesh_add_surface(in_mesh, _dict_to_surf(in_surface));
}
Dictionary RenderingSystem::_mesh_get_surface(RID in_mesh, int in_idx_arg) {
	RenderingSystemTypes::SurfaceData sd = mesh_get_surface(in_mesh, in_idx_arg);

	Dictionary d;
	d["primitive"] = sd.primitive;
	d["format"] = sd.format;
	d["vertex_data"] = sd.vertex_data;
	if (sd.attribute_data.size()) {
		d["attribute_data"] = sd.attribute_data;
	}
	if (sd.skin_data.size()) {
		d["skin_data"] = sd.skin_data;
	}
	d["vertex_count"] = sd.vertex_count;
	if (sd.index_count) {
		d["index_data"] = sd.index_data;
		d["index_count"] = sd.index_count;
	}
	d["aabb"] = sd.aabb;
	d["uv_scale"] = sd.uv_scale;

	if (sd.lods.size()) {
		Array lods;
		for (int i = 0; i < sd.lods.size(); i++) {
			Dictionary ld;
			ld["edge_length"] = sd.lods[i].edge_length;
			ld["index_data"] = sd.lods[i].index_data;
			lods.push_back(ld);
		}
		d["lods"] = lods;
	}

	if (sd.bone_aabbs.size()) {
		Array aabbs;
		for (int i = 0; i < sd.bone_aabbs.size(); i++) {
			aabbs.push_back(sd.bone_aabbs[i]);
		}
		d["bone_aabbs"] = aabbs;
	}

	if (sd.blend_shape_data.size()) {
		d["blend_shape_data"] = sd.blend_shape_data;
	}

	if (sd.material.is_valid()) {
		d["material"] = sd.material;
	}
	return d;
}

TypedArray<Dictionary> RenderingSystem::_instance_geometry_get_shader_parameter_list(RID in_instance) const {
	List<PropertyInfo> params;
	instance_geometry_get_shader_parameter_list(in_instance, &params);
	return convert_property_list(&params);
}

TypedArray<Dictionary> RenderingSystem::_canvas_item_get_instance_shader_parameter_list(RID in_instance) const {
	List<PropertyInfo> params;
	canvas_item_get_instance_shader_parameter_list(in_instance, &params);
	return convert_property_list(&params);
}

TypedArray<Image> RenderingSystem::_bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) {
	TypedArray<RID> mat_overrides;
	for (int i = 0; i < in_material_overrides.size(); i++) {
		mat_overrides.push_back(in_material_overrides[i]);
	}
	return bake_render_uv2(in_base, mat_overrides, in_image_size);
}

void RenderingSystem::_particles_set_trail_bind_poses(RID in_particles, const TypedArray<Transform3D> &in_bind_poses) {
	Vector<Transform3D> tbposes;
	tbposes.resize(in_bind_poses.size());
	for (int i = 0; i < in_bind_poses.size(); i++) {
		tbposes.write[i] = in_bind_poses[i];
	}
	particles_set_trail_bind_poses(in_particles, tbposes);
}

String RenderingSystem::get_current_rendering_driver_name() const {
	// Needs to remain in OS, since it's actually OS that interacts with it, but it's better exposed here.
	return ::OS::get_singleton()->get_current_rendering_driver_name();
}

String RenderingSystem::get_current_rendering_method() const {
	// Needs to remain in OS, since it's actually OS that interacts with it, but it's better exposed here.
	return ::OS::get_singleton()->get_current_rendering_method();
}

Vector<uint8_t> _convert_surface_version_1_to_surface_version_2(uint64_t in_format_arg, Vector<uint8_t> in_vertex_data, uint32_t in_vertex_count, uint32_t in_old_stride, uint32_t in_vertex_size, uint32_t in_normal_size, uint32_t in_position_stride, uint32_t in_normal_tangent_stride) {
	Vector<uint8_t> new_vertex_data;
	new_vertex_data.resize(in_vertex_data.size());
	uint8_t *dst_vertex_ptr = new_vertex_data.ptrw();

	const uint8_t *src_vertex_ptr = in_vertex_data.ptr();

	uint32_t position_size = in_position_stride * in_vertex_count;

	for (uint32_t j = 0; j < RenderingSystemEnums::ARRAY_COLOR; j++) {
		if (!(in_format_arg & (1ULL << j))) {
			continue;
		}
		switch (j) {
			case RenderingSystemEnums::ARRAY_VERTEX: {
				if (in_format_arg & RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES) {
					for (uint32_t i = 0; i < in_vertex_count; i++) {
						const float *src = (const float *)&src_vertex_ptr[i * in_old_stride];
						float *dst = (float *)&dst_vertex_ptr[i * in_position_stride];
						dst[0] = src[0];
						dst[1] = src[1];
					}
				} else {
					for (uint32_t i = 0; i < in_vertex_count; i++) {
						const float *src = (const float *)&src_vertex_ptr[i * in_old_stride];
						float *dst = (float *)&dst_vertex_ptr[i * in_position_stride];
						dst[0] = src[0];
						dst[1] = src[1];
						dst[2] = src[2];
					}
				}
			} break;
			case RenderingSystemEnums::ARRAY_NORMAL: {
				for (uint32_t i = 0; i < in_vertex_count; i++) {
					const uint16_t *src = (const uint16_t *)&src_vertex_ptr[i * in_old_stride + in_vertex_size];
					uint16_t *dst = (uint16_t *)&dst_vertex_ptr[i * in_normal_tangent_stride + position_size];

					dst[0] = src[0];
					dst[1] = src[1];
				}
			} break;
			case RenderingSystemEnums::ARRAY_TANGENT: {
				for (uint32_t i = 0; i < in_vertex_count; i++) {
					const uint16_t *src = (const uint16_t *)&src_vertex_ptr[i * in_old_stride + in_vertex_size + in_normal_size];
					uint16_t *dst = (uint16_t *)&dst_vertex_ptr[i * in_normal_tangent_stride + position_size + in_normal_size];

					dst[0] = src[0];
					dst[1] = src[1];
				}
			} break;
		}
	}
	return new_vertex_data;
}

#ifdef TOOLS_ENABLED
void RenderingSystem::set_surface_upgrade_callback(SurfaceUpgradeCallback in_callback) {
	surface_upgrade_callback = in_callback;
}

void RenderingSystem::set_warn_on_surface_upgrade(bool in_warn) {
	warn_on_surface_upgrade = in_warn;
}
#endif

#ifdef TOOLS_ENABLED
void RenderingSystem::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "global_shader_parameter_set" || pf == "global_shader_parameter_set_override" ||
				pf == "global_shader_parameter_get" || pf == "global_shader_parameter_get_type" || pf == "global_shader_parameter_remove") {
			for (const StringName &E : global_shader_parameter_get_list()) {
				out_options->push_back(E.string().quote());
			}
		} else if (pf == "has_os_feature") {
			for (const String E : { "\"rgtc\"", "\"s3tc\"", "\"bptc\"", "\"etc\"", "\"etc2\"", "\"astc\"", "\"astc_hdr\"" }) {
				out_options->push_back(E);
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void RenderingSystem::register_members() {
	BIND_CONSTANT(RenderingSystemEnums::NO_INDEX_ARRAY);
	BIND_CONSTANT(RenderingSystemEnums::ARRAY_WEIGHTS_SIZE);
	BIND_CONSTANT(RenderingSystemEnums::CANVAS_ITEM_Z_MIN);
	BIND_CONSTANT(RenderingSystemEnums::CANVAS_ITEM_Z_MAX);
	BIND_CONSTANT(RenderingSystemEnums::CANVAS_LAYER_MIN);
	BIND_CONSTANT(RenderingSystemEnums::CANVAS_LAYER_MAX);
	BIND_CONSTANT(RenderingSystemEnums::MAX_GLOW_LEVELS);
	BIND_CONSTANT(RenderingSystemEnums::MAX_2D_DIRECTIONAL_LIGHTS);
	BIND_CONSTANT(RenderingSystemEnums::MAX_MESH_SURFACES);

	/* TEXTURE */

	ClassRegistry::bind_method(D_METHOD("texture_2d_create", "image"), &RenderingSystem::texture_2d_create);
	ClassRegistry::bind_method(D_METHOD("texture_2d_layered_create", "layers", "layered_type"), &RenderingSystem::_texture_2d_layered_create);
	ClassRegistry::bind_method(D_METHOD("texture_3d_create", "format", "width", "height", "depth", "mipmaps", "data"), &RenderingSystem::_texture_3d_create);
	ClassRegistry::bind_method(D_METHOD("texture_create_from_native_handle", "type", "format", "native_handle", "width", "height", "depth", "layers", "layered_type"), &RenderingSystem::texture_create_from_native_handle, DEFVAL(1), DEFVAL(RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY));
	ClassRegistry::bind_method(D_METHOD("texture_drawable_create", "width", "height", "format", "color", "with_mipmaps"), &RenderingSystem::texture_drawable_create, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("texture_2d_update", "texture", "image", "layer"), &RenderingSystem::texture_2d_update);
	ClassRegistry::bind_method(D_METHOD("texture_3d_update", "texture", "data"), &RenderingSystem::_texture_3d_update);

	ClassRegistry::bind_method(D_METHOD("texture_drawable_blit_rect", "textures", "rect", "material", "modulate", "source_textures", "to_mipmap"), &RenderingSystem::texture_drawable_blit_rect, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("texture_2d_placeholder_create"), &RenderingSystem::texture_2d_placeholder_create);
	ClassRegistry::bind_method(D_METHOD("texture_2d_layered_placeholder_create", "layered_type"), &RenderingSystem::texture_2d_layered_placeholder_create);
	ClassRegistry::bind_method(D_METHOD("texture_3d_placeholder_create"), &RenderingSystem::texture_3d_placeholder_create);

	ClassRegistry::bind_method(D_METHOD("texture_2d_get", "texture"), &RenderingSystem::texture_2d_get);
	ClassRegistry::bind_method(D_METHOD("texture_2d_layer_get", "texture", "layer"), &RenderingSystem::texture_2d_layer_get);
	ClassRegistry::bind_method(D_METHOD("texture_3d_get", "texture"), &RenderingSystem::_texture_3d_get);

	ClassRegistry::bind_method(D_METHOD("texture_drawable_generate_mipmaps", "texture"), &RenderingSystem::texture_drawable_generate_mipmaps);
	ClassRegistry::bind_method(D_METHOD("texture_drawable_get_default_material"), &RenderingSystem::texture_drawable_get_default_material);

	ClassRegistry::bind_method(D_METHOD("texture_replace", "texture", "by_texture"), &RenderingSystem::texture_replace);
	ClassRegistry::bind_method(D_METHOD("texture_replace_compatible", "texture", "by_texture"), &RenderingSystem::texture_replace_compatible);
	ClassRegistry::bind_method(D_METHOD("texture_set_size_override", "texture", "width", "height"), &RenderingSystem::texture_set_size_override);

	ClassRegistry::bind_method(D_METHOD("texture_set_path", "texture", "path"), &RenderingSystem::texture_set_path);
	ClassRegistry::bind_method(D_METHOD("texture_get_path", "texture"), &RenderingSystem::texture_get_path);

	ClassRegistry::bind_method(D_METHOD("texture_get_format", "texture"), &RenderingSystem::texture_get_format);

	ClassRegistry::bind_method(D_METHOD("texture_set_force_redraw_if_visible", "texture", "enable"), &RenderingSystem::texture_set_force_redraw_if_visible);
	ClassRegistry::bind_method(D_METHOD("texture_rd_create", "rd_texture", "layer_type"), &RenderingSystem::texture_rd_create, DEFVAL(RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY));
	ClassRegistry::bind_method(D_METHOD("texture_get_rd_texture", "texture", "srgb"), &RenderingSystem::texture_get_rd_texture, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("texture_get_native_handle", "texture", "srgb"), &RenderingSystem::texture_get_native_handle, DEFVAL(false));

	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_TYPE_2D);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_TYPE_LAYERED);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_TYPE_3D);

	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY);

	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_LEFT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_RIGHT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_BOTTOM);
	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_TOP);
	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_FRONT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CUBEMAP_LAYER_BACK);

	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8_SRGB);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAH);
	BIND_ENUM_VALUE(RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAF);

	/* SHADER */

	ClassRegistry::bind_method(D_METHOD("shader_create"), &RenderingSystem::shader_create);
	ClassRegistry::bind_method(D_METHOD("shader_set_code", "shader", "code"), &RenderingSystem::shader_set_code);
	ClassRegistry::bind_method(D_METHOD("shader_set_path_hint", "shader", "path"), &RenderingSystem::shader_set_path_hint);
	ClassRegistry::bind_method(D_METHOD("shader_get_code", "shader"), &RenderingSystem::shader_get_code);
	ClassRegistry::bind_method(D_METHOD("get_shader_parameter_list", "shader"), &RenderingSystem::_shader_get_shader_parameter_list);
	ClassRegistry::bind_method(D_METHOD("shader_get_parameter_default", "shader", "name"), &RenderingSystem::shader_get_parameter_default);

	ClassRegistry::bind_method(D_METHOD("shader_set_default_texture_parameter", "shader", "name", "texture", "index"), &RenderingSystem::shader_set_default_texture_parameter, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("shader_get_default_texture_parameter", "shader", "name", "index"), &RenderingSystem::shader_get_default_texture_parameter, DEFVAL(0));

	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_SPATIAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_CANVAS_ITEM);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_PARTICLES);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_SKY);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_FOG);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_TEXTURE_BLIT);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADER_MAX);

	/* MATERIAL */

	ClassRegistry::bind_method(D_METHOD("material_create"), &RenderingSystem::material_create);
	ClassRegistry::bind_method(D_METHOD("material_set_shader", "shader_material", "shader"), &RenderingSystem::material_set_shader);
	ClassRegistry::bind_method(D_METHOD("material_set_param", "material", "parameter", "value"), &RenderingSystem::material_set_param);
	ClassRegistry::bind_method(D_METHOD("material_get_param", "material", "parameter"), &RenderingSystem::material_get_param);
	ClassRegistry::bind_method(D_METHOD("material_set_render_priority", "material", "priority"), &RenderingSystem::material_set_render_priority);

	ClassRegistry::bind_method(D_METHOD("material_set_next_pass", "material", "next_material"), &RenderingSystem::material_set_next_pass);

	ClassRegistry::bind_method(D_METHOD("material_set_use_debanding", "enable"), &RenderingSystem::material_set_use_debanding);

	BIND_CONSTANT(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN);
	BIND_CONSTANT(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX);

	/* MESH API */

	ClassRegistry::bind_method(D_METHOD("mesh_create_from_surfaces", "surfaces", "blend_shape_count"), &RenderingSystem::_mesh_create_from_surfaces, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("mesh_create"), &RenderingSystem::mesh_create);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_offset", "format", "vertex_count", "array_index"), &RenderingSystem::mesh_surface_get_format_offset);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_vertex_stride", "format", "vertex_count"), &RenderingSystem::mesh_surface_get_format_vertex_stride);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_normal_tangent_stride", "format", "vertex_count"), &RenderingSystem::mesh_surface_get_format_normal_tangent_stride);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_attribute_stride", "format", "vertex_count"), &RenderingSystem::mesh_surface_get_format_attribute_stride);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_skin_stride", "format", "vertex_count"), &RenderingSystem::mesh_surface_get_format_skin_stride);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_format_index_stride", "format", "vertex_count"), &RenderingSystem::mesh_surface_get_format_index_stride);
	ClassRegistry::bind_method(D_METHOD("mesh_add_surface", "mesh", "surface"), &RenderingSystem::_mesh_add_surface);
	ClassRegistry::bind_method(D_METHOD("mesh_add_surface_from_arrays", "mesh", "primitive", "arrays", "blend_shapes", "lods", "compress_format"), &RenderingSystem::mesh_add_surface_from_arrays, DEFVAL(Array()), DEFVAL(Dictionary()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("mesh_get_blend_shape_count", "mesh"), &RenderingSystem::mesh_get_blend_shape_count);
	ClassRegistry::bind_method(D_METHOD("mesh_set_blend_shape_mode", "mesh", "mode"), &RenderingSystem::mesh_set_blend_shape_mode);
	ClassRegistry::bind_method(D_METHOD("mesh_get_blend_shape_mode", "mesh"), &RenderingSystem::mesh_get_blend_shape_mode);

	ClassRegistry::bind_method(D_METHOD("mesh_surface_set_material", "mesh", "surface", "material"), &RenderingSystem::mesh_surface_set_material);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_material", "mesh", "surface"), &RenderingSystem::mesh_surface_get_material);
	ClassRegistry::bind_method(D_METHOD("mesh_get_surface", "mesh", "surface"), &RenderingSystem::_mesh_get_surface);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_arrays", "mesh", "surface"), &RenderingSystem::mesh_surface_get_arrays);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_blend_shape_arrays", "mesh", "surface"), &RenderingSystem::mesh_surface_get_blend_shape_arrays);
	ClassRegistry::bind_method(D_METHOD("mesh_get_surface_count", "mesh"), &RenderingSystem::mesh_get_surface_count);
	ClassRegistry::bind_method(D_METHOD("mesh_set_custom_aabb", "mesh", "aabb"), &RenderingSystem::mesh_set_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("mesh_get_custom_aabb", "mesh"), &RenderingSystem::mesh_get_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_remove", "mesh", "surface"), &RenderingSystem::mesh_surface_remove);
	ClassRegistry::bind_method(D_METHOD("mesh_clear", "mesh"), &RenderingSystem::mesh_clear);

	ClassRegistry::bind_method(D_METHOD("mesh_surface_update_vertex_region", "mesh", "surface", "offset", "data"), &RenderingSystem::mesh_surface_update_vertex_region);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_update_attribute_region", "mesh", "surface", "offset", "data"), &RenderingSystem::mesh_surface_update_attribute_region);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_update_skin_region", "mesh", "surface", "offset", "data"), &RenderingSystem::mesh_surface_update_skin_region);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_update_index_region", "mesh", "surface", "offset", "data"), &RenderingSystem::mesh_surface_update_index_region);

	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_vertex_buffer_rd_rid", "mesh", "surface"), &RenderingSystem::mesh_surface_get_vertex_buffer_rd_rid);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_attribute_buffer_rd_rid", "mesh", "surface"), &RenderingSystem::mesh_surface_get_attribute_buffer_rd_rid);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_skin_buffer_rd_rid", "mesh", "surface"), &RenderingSystem::mesh_surface_get_skin_buffer_rd_rid);
	ClassRegistry::bind_method(D_METHOD("mesh_surface_get_index_buffer_rd_rid", "mesh", "surface"), &RenderingSystem::mesh_surface_get_index_buffer_rd_rid);

	ClassRegistry::bind_method(D_METHOD("mesh_set_shadow_mesh", "mesh", "shadow_mesh"), &RenderingSystem::mesh_set_shadow_mesh);

	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_VERTEX);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_NORMAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_TANGENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_TEX_UV);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_TEX_UV2);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM0);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM1);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM2);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM3);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_BONES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_WEIGHTS);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_INDEX);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_MAX);

	BIND_CONSTANT(RenderingSystemEnums::ARRAY_CUSTOM_COUNT);

	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ARRAY_CUSTOM_MAX);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_VERTEX);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_NORMAL);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_TANGENT);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_COLOR);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_TEX_UV);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_BONES);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_INDEX);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_BLEND_SHAPE_MASK);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0_SHIFT);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1_SHIFT);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2_SHIFT);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3_SHIFT);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_COMPRESS_FLAGS_BASE);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_USE_STORAGE_BUFFER);

	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_BASE);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_1);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_2);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION);
	BIND_FLAG_VALUE(RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_MASK);

	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_POINTS);
	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_LINES);
	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_LINE_STRIP);
	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_TRIANGLES);
	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP);
	BIND_ENUM_VALUE(RenderingSystemEnums::PRIMITIVE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED);
	BIND_ENUM_VALUE(RenderingSystemEnums::BLEND_SHAPE_MODE_RELATIVE);

	/* MULTIMESH API */

	ClassRegistry::bind_method(D_METHOD("multimesh_create"), &RenderingSystem::multimesh_create);
	ClassRegistry::bind_method(D_METHOD("multimesh_allocate_data", "multimesh", "instances", "transform_format", "color_format", "custom_data_format", "use_indirect"), &RenderingSystem::multimesh_allocate_data, DEFVAL(false), DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("multimesh_get_instance_count", "multimesh"), &RenderingSystem::multimesh_get_instance_count);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_mesh", "multimesh", "mesh"), &RenderingSystem::multimesh_set_mesh);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_set_transform", "multimesh", "index", "transform"), &RenderingSystem::multimesh_instance_set_transform);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_set_transform_2d", "multimesh", "index", "transform"), &RenderingSystem::multimesh_instance_set_transform_2d);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_set_color", "multimesh", "index", "color"), &RenderingSystem::multimesh_instance_set_color);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_set_custom_data", "multimesh", "index", "custom_data"), &RenderingSystem::multimesh_instance_set_custom_data);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_mesh", "multimesh"), &RenderingSystem::multimesh_get_mesh);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_aabb", "multimesh"), &RenderingSystem::multimesh_get_aabb);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_custom_aabb", "multimesh", "aabb"), &RenderingSystem::multimesh_set_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_custom_aabb", "multimesh"), &RenderingSystem::multimesh_get_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_get_transform", "multimesh", "index"), &RenderingSystem::multimesh_instance_get_transform);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_get_transform_2d", "multimesh", "index"), &RenderingSystem::multimesh_instance_get_transform_2d);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_get_color", "multimesh", "index"), &RenderingSystem::multimesh_instance_get_color);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_get_custom_data", "multimesh", "index"), &RenderingSystem::multimesh_instance_get_custom_data);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_visible_instances", "multimesh", "visible"), &RenderingSystem::multimesh_set_visible_instances);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_visible_instances", "multimesh"), &RenderingSystem::multimesh_get_visible_instances);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_buffer", "multimesh", "buffer"), &RenderingSystem::multimesh_set_buffer);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_command_buffer_rd_rid", "multimesh"), &RenderingSystem::multimesh_get_command_buffer_rd_rid);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_buffer_rd_rid", "multimesh"), &RenderingSystem::multimesh_get_buffer_rd_rid);
	ClassRegistry::bind_method(D_METHOD("multimesh_get_buffer", "multimesh"), &RenderingSystem::multimesh_get_buffer);

	ClassRegistry::bind_method(D_METHOD("multimesh_set_buffer_interpolated", "multimesh", "buffer", "buffer_previous"), &RenderingSystem::multimesh_set_buffer_interpolated);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_physics_interpolated", "multimesh", "interpolated"), &RenderingSystem::multimesh_set_physics_interpolated);
	ClassRegistry::bind_method(D_METHOD("multimesh_set_physics_interpolation_quality", "multimesh", "quality"), &RenderingSystem::multimesh_set_physics_interpolation_quality);
	ClassRegistry::bind_method(D_METHOD("multimesh_instance_reset_physics_interpolation", "multimesh", "index"), &RenderingSystem::multimesh_instance_reset_physics_interpolation);
	ClassRegistry::bind_method(D_METHOD("multimesh_instances_reset_physics_interpolation", "multimesh"), &RenderingSystem::multimesh_instances_reset_physics_interpolation);

	BIND_ENUM_VALUE(RenderingSystemEnums::MULTIMESH_TRANSFORM_2D);
	BIND_ENUM_VALUE(RenderingSystemEnums::MULTIMESH_TRANSFORM_3D);
	BIND_ENUM_VALUE(RenderingSystemEnums::MULTIMESH_INTERP_QUALITY_FAST);
	BIND_ENUM_VALUE(RenderingSystemEnums::MULTIMESH_INTERP_QUALITY_HIGH);

	/* SKELETON API */

	ClassRegistry::bind_method(D_METHOD("skeleton_create"), &RenderingSystem::skeleton_create);
	ClassRegistry::bind_method(D_METHOD("skeleton_allocate_data", "skeleton", "bones", "is_2d_skeleton"), &RenderingSystem::skeleton_allocate_data, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("skeleton_get_bone_count", "skeleton"), &RenderingSystem::skeleton_get_bone_count);
	ClassRegistry::bind_method(D_METHOD("skeleton_bone_set_transform", "skeleton", "bone", "transform"), &RenderingSystem::skeleton_bone_set_transform);
	ClassRegistry::bind_method(D_METHOD("skeleton_bone_get_transform", "skeleton", "bone"), &RenderingSystem::skeleton_bone_get_transform);
	ClassRegistry::bind_method(D_METHOD("skeleton_bone_set_transform_2d", "skeleton", "bone", "transform"), &RenderingSystem::skeleton_bone_set_transform_2d);
	ClassRegistry::bind_method(D_METHOD("skeleton_bone_get_transform_2d", "skeleton", "bone"), &RenderingSystem::skeleton_bone_get_transform_2d);
	ClassRegistry::bind_method(D_METHOD("skeleton_set_base_transform_2d", "skeleton", "base_transform"), &RenderingSystem::skeleton_set_base_transform_2d);

	/* Light API */

	ClassRegistry::bind_method(D_METHOD("directional_light_create"), &RenderingSystem::directional_light_create);
	ClassRegistry::bind_method(D_METHOD("omni_light_create"), &RenderingSystem::omni_light_create);
	ClassRegistry::bind_method(D_METHOD("spot_light_create"), &RenderingSystem::spot_light_create);
	ClassRegistry::bind_method(D_METHOD("area_light_create"), &RenderingSystem::area_light_create);

	ClassRegistry::bind_method(D_METHOD("light_set_color", "light", "color"), &RenderingSystem::light_set_color);
	ClassRegistry::bind_method(D_METHOD("light_set_param", "light", "param", "value"), &RenderingSystem::light_set_param);
	ClassRegistry::bind_method(D_METHOD("light_set_shadow", "light", "enabled"), &RenderingSystem::light_set_shadow);
	ClassRegistry::bind_method(D_METHOD("light_set_projector", "light", "texture"), &RenderingSystem::light_set_projector);
	ClassRegistry::bind_method(D_METHOD("light_set_negative", "light", "enable"), &RenderingSystem::light_set_negative);
	ClassRegistry::bind_method(D_METHOD("light_set_cull_mask", "light", "mask"), &RenderingSystem::light_set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("light_set_distance_fade", "decal", "enabled", "begin", "shadow", "length"), &RenderingSystem::light_set_distance_fade);
	ClassRegistry::bind_method(D_METHOD("light_set_reverse_cull_face_mode", "light", "enabled"), &RenderingSystem::light_set_reverse_cull_face_mode);
	ClassRegistry::bind_method(D_METHOD("light_set_shadow_caster_mask", "light", "mask"), &RenderingSystem::light_set_shadow_caster_mask);
	ClassRegistry::bind_method(D_METHOD("light_set_bake_mode", "light", "bake_mode"), &RenderingSystem::light_set_bake_mode);
	ClassRegistry::bind_method(D_METHOD("light_set_max_sdfgi_cascade", "light", "cascade"), &RenderingSystem::light_set_max_sdfgi_cascade);
	ClassRegistry::bind_method(D_METHOD("light_set_allow_contact_shadows", "light", "enable"), &RenderingSystem::light_set_allow_contact_shadows);

	ClassRegistry::bind_method(D_METHOD("light_omni_set_shadow_mode", "light", "mode"), &RenderingSystem::light_omni_set_shadow_mode);

	ClassRegistry::bind_method(D_METHOD("light_directional_set_shadow_mode", "light", "mode"), &RenderingSystem::light_directional_set_shadow_mode);
	ClassRegistry::bind_method(D_METHOD("light_directional_set_blend_splits", "light", "enable"), &RenderingSystem::light_directional_set_blend_splits);
	ClassRegistry::bind_method(D_METHOD("light_directional_set_sky_mode", "light", "mode"), &RenderingSystem::light_directional_set_sky_mode);

	ClassRegistry::bind_method(D_METHOD("light_area_set_size", "light", "size"), &RenderingSystem::light_area_set_size);
	ClassRegistry::bind_method(D_METHOD("light_area_set_normalize_energy", "light", "enable"), &RenderingSystem::light_area_set_normalize_energy);

	ClassRegistry::bind_method(D_METHOD("light_projectors_set_filter", "filter"), &RenderingSystem::light_projectors_set_filter);
	ClassRegistry::bind_method(D_METHOD("lightmaps_set_bicubic_filter", "enable"), &RenderingSystem::lightmaps_set_bicubic_filter);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS_ANISOTROPIC);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_OMNI);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_SPOT);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_AREA);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_ENERGY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_INDIRECT_ENERGY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SPECULAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_RANGE);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SIZE);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_ATTENUATION);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SPOT_ATTENUATION);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_MAX_DISTANCE);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_1_OFFSET);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_2_OFFSET);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_3_OFFSET);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_FADE_START);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_OPACITY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_INTENSITY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_CONTACT_SHADOW_BLUR);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_PARAM_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_BAKE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_BAKE_STATIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_BAKE_DYNAMIC);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_OMNI_SHADOW_DUAL_PARABOLOID);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_OMNI_SHADOW_CUBE);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_2_SPLITS);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_4_SPLITS);

	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_LIGHT_AND_SKY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_LIGHT_ONLY);
	BIND_ENUM_VALUE(RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_SKY_ONLY);

	ClassRegistry::bind_method(D_METHOD("positional_soft_shadow_filter_set_quality", "quality"), &RenderingSystem::positional_soft_shadow_filter_set_quality);
	ClassRegistry::bind_method(D_METHOD("directional_soft_shadow_filter_set_quality", "quality"), &RenderingSystem::directional_soft_shadow_filter_set_quality);
	ClassRegistry::bind_method(D_METHOD("directional_shadow_atlas_set_size", "size", "is_16bits"), &RenderingSystem::directional_shadow_atlas_set_size);

	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_HARD);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_SOFT_VERY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_SOFT_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_SOFT_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_SOFT_HIGH);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_SOFT_ULTRA);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_QUALITY_MAX);

	/* REFLECTION PROBE */

	ClassRegistry::bind_method(D_METHOD("reflection_probe_create"), &RenderingSystem::reflection_probe_create);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_update_mode", "probe", "mode"), &RenderingSystem::reflection_probe_set_update_mode);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_intensity", "probe", "intensity"), &RenderingSystem::reflection_probe_set_intensity);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_blend_distance", "probe", "blend_distance"), &RenderingSystem::reflection_probe_set_blend_distance);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_ambient_mode", "probe", "mode"), &RenderingSystem::reflection_probe_set_ambient_mode);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_ambient_color", "probe", "color"), &RenderingSystem::reflection_probe_set_ambient_color);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_ambient_energy", "probe", "energy"), &RenderingSystem::reflection_probe_set_ambient_energy);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_max_distance", "probe", "distance"), &RenderingSystem::reflection_probe_set_max_distance);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_size", "probe", "size"), &RenderingSystem::reflection_probe_set_size);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_origin_offset", "probe", "offset"), &RenderingSystem::reflection_probe_set_origin_offset);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_as_interior", "probe", "enable"), &RenderingSystem::reflection_probe_set_as_interior);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_enable_box_projection", "probe", "enable"), &RenderingSystem::reflection_probe_set_enable_box_projection);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_enable_shadows", "probe", "enable"), &RenderingSystem::reflection_probe_set_enable_shadows);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_cull_mask", "probe", "layers"), &RenderingSystem::reflection_probe_set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_reflection_mask", "probe", "layers"), &RenderingSystem::reflection_probe_set_reflection_mask);
	ClassRegistry::bind_method(D_METHOD("reflection_probe_set_mesh_lod_threshold", "probe", "pixels"), &RenderingSystem::reflection_probe_set_mesh_lod_threshold);

	BIND_ENUM_VALUE(RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ONCE);
	BIND_ENUM_VALUE(RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS);

	BIND_ENUM_VALUE(RenderingSystemEnums::REFLECTION_PROBE_AMBIENT_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::REFLECTION_PROBE_AMBIENT_ENVIRONMENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::REFLECTION_PROBE_AMBIENT_COLOR);

	/* DECAL */

	ClassRegistry::bind_method(D_METHOD("decal_create"), &RenderingSystem::decal_create);
	ClassRegistry::bind_method(D_METHOD("decal_set_size", "decal", "size"), &RenderingSystem::decal_set_size);
	ClassRegistry::bind_method(D_METHOD("decal_set_texture", "decal", "type", "texture"), &RenderingSystem::decal_set_texture);
	ClassRegistry::bind_method(D_METHOD("decal_set_emission_energy", "decal", "energy"), &RenderingSystem::decal_set_emission_energy);
	ClassRegistry::bind_method(D_METHOD("decal_set_albedo_mix", "decal", "albedo_mix"), &RenderingSystem::decal_set_albedo_mix);
	ClassRegistry::bind_method(D_METHOD("decal_set_modulate", "decal", "color"), &RenderingSystem::decal_set_modulate);
	ClassRegistry::bind_method(D_METHOD("decal_set_cull_mask", "decal", "mask"), &RenderingSystem::decal_set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("decal_set_distance_fade", "decal", "enabled", "begin", "length"), &RenderingSystem::decal_set_distance_fade);
	ClassRegistry::bind_method(D_METHOD("decal_set_fade", "decal", "above", "below"), &RenderingSystem::decal_set_fade);
	ClassRegistry::bind_method(D_METHOD("decal_set_normal_fade", "decal", "fade"), &RenderingSystem::decal_set_normal_fade);

	ClassRegistry::bind_method(D_METHOD("decals_set_filter", "filter"), &RenderingSystem::decals_set_filter);

	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_TEXTURE_ALBEDO);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_TEXTURE_NORMAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_TEXTURE_ORM);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_TEXTURE_EMISSION);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_TEXTURE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_NEAREST);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_LINEAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS_ANISOTROPIC);

	/* GI API (affects VoxelGI and SDFGI) */

	ClassRegistry::bind_method(D_METHOD("gi_set_use_half_resolution", "half_resolution"), &RenderingSystem::gi_set_use_half_resolution);

	/* VOXEL GI API */

	ClassRegistry::bind_method(D_METHOD("voxel_gi_create"), &RenderingSystem::voxel_gi_create);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_allocate_data", "voxel_gi", "to_cell_xform", "aabb", "octree_size", "octree_cells", "data_cells", "distance_field", "level_counts"), &RenderingSystem::voxel_gi_allocate_data);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_octree_size", "voxel_gi"), &RenderingSystem::voxel_gi_get_octree_size);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_octree_cells", "voxel_gi"), &RenderingSystem::voxel_gi_get_octree_cells);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_data_cells", "voxel_gi"), &RenderingSystem::voxel_gi_get_data_cells);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_distance_field", "voxel_gi"), &RenderingSystem::voxel_gi_get_distance_field);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_level_counts", "voxel_gi"), &RenderingSystem::voxel_gi_get_level_counts);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_get_to_cell_xform", "voxel_gi"), &RenderingSystem::voxel_gi_get_to_cell_xform);

	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_dynamic_range", "voxel_gi", "range"), &RenderingSystem::voxel_gi_set_dynamic_range);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_propagation", "voxel_gi", "amount"), &RenderingSystem::voxel_gi_set_propagation);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_energy", "voxel_gi", "energy"), &RenderingSystem::voxel_gi_set_energy);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_baked_exposure_normalization", "voxel_gi", "baked_exposure"), &RenderingSystem::voxel_gi_set_baked_exposure_normalization);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_bias", "voxel_gi", "bias"), &RenderingSystem::voxel_gi_set_bias);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_normal_bias", "voxel_gi", "bias"), &RenderingSystem::voxel_gi_set_normal_bias);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_interior", "voxel_gi", "enable"), &RenderingSystem::voxel_gi_set_interior);
	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_use_two_bounces", "voxel_gi", "enable"), &RenderingSystem::voxel_gi_set_use_two_bounces);

	ClassRegistry::bind_method(D_METHOD("voxel_gi_set_quality", "quality"), &RenderingSystem::voxel_gi_set_quality);

	BIND_ENUM_VALUE(RenderingSystemEnums::VOXEL_GI_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::VOXEL_GI_QUALITY_HIGH);

	/* LIGHTMAP */

	ClassRegistry::bind_method(D_METHOD("lightmap_create"), &RenderingSystem::lightmap_create);
	ClassRegistry::bind_method(D_METHOD("lightmap_set_textures", "lightmap", "light", "uses_sh"), &RenderingSystem::lightmap_set_textures);
	ClassRegistry::bind_method(D_METHOD("lightmap_set_probe_bounds", "lightmap", "bounds"), &RenderingSystem::lightmap_set_probe_bounds);
	ClassRegistry::bind_method(D_METHOD("lightmap_set_probe_interior", "lightmap", "interior"), &RenderingSystem::lightmap_set_probe_interior);
	ClassRegistry::bind_method(D_METHOD("lightmap_set_probe_capture_data", "lightmap", "points", "point_sh", "tetrahedra", "bsp_tree"), &RenderingSystem::lightmap_set_probe_capture_data);
	ClassRegistry::bind_method(D_METHOD("lightmap_get_probe_capture_points", "lightmap"), &RenderingSystem::lightmap_get_probe_capture_points);
	ClassRegistry::bind_method(D_METHOD("lightmap_get_probe_capture_sh", "lightmap"), &RenderingSystem::lightmap_get_probe_capture_sh);
	ClassRegistry::bind_method(D_METHOD("lightmap_get_probe_capture_tetrahedra", "lightmap"), &RenderingSystem::lightmap_get_probe_capture_tetrahedra);
	ClassRegistry::bind_method(D_METHOD("lightmap_get_probe_capture_bsp_tree", "lightmap"), &RenderingSystem::lightmap_get_probe_capture_bsp_tree);
	ClassRegistry::bind_method(D_METHOD("lightmap_set_baked_exposure_normalization", "lightmap", "baked_exposure"), &RenderingSystem::lightmap_set_baked_exposure_normalization);

	ClassRegistry::bind_method(D_METHOD("lightmap_set_probe_capture_update_speed", "speed"), &RenderingSystem::lightmap_set_probe_capture_update_speed);

	/* PARTICLES API */

	ClassRegistry::bind_method(D_METHOD("particles_create"), &RenderingSystem::particles_create);
	ClassRegistry::bind_method(D_METHOD("particles_set_mode", "particles", "mode"), &RenderingSystem::particles_set_mode);
	ClassRegistry::bind_method(D_METHOD("particles_set_emitting", "particles", "emitting"), &RenderingSystem::particles_set_emitting);
	ClassRegistry::bind_method(D_METHOD("particles_get_emitting", "particles"), &RenderingSystem::particles_get_emitting);
	ClassRegistry::bind_method(D_METHOD("particles_set_amount", "particles", "amount"), &RenderingSystem::particles_set_amount);
	ClassRegistry::bind_method(D_METHOD("particles_set_amount_ratio", "particles", "ratio"), &RenderingSystem::particles_set_amount_ratio);
	ClassRegistry::bind_method(D_METHOD("particles_set_lifetime", "particles", "lifetime"), &RenderingSystem::particles_set_lifetime);
	ClassRegistry::bind_method(D_METHOD("particles_set_one_shot", "particles", "one_shot"), &RenderingSystem::particles_set_one_shot);
	ClassRegistry::bind_method(D_METHOD("particles_set_pre_process_time", "particles", "time"), &RenderingSystem::particles_set_pre_process_time);
	ClassRegistry::bind_method(D_METHOD("particles_request_process_time", "particles", "process_time", "process_time_residual"), &RenderingSystem::particles_request_process_time, DEFVAL(0.0f));
	ClassRegistry::bind_method(D_METHOD("particles_set_explosiveness_ratio", "particles", "ratio"), &RenderingSystem::particles_set_explosiveness_ratio);
	ClassRegistry::bind_method(D_METHOD("particles_set_randomness_ratio", "particles", "ratio"), &RenderingSystem::particles_set_randomness_ratio);
	ClassRegistry::bind_method(D_METHOD("particles_set_interp_to_end", "particles", "factor"), &RenderingSystem::particles_set_interp_to_end);
	ClassRegistry::bind_method(D_METHOD("particles_set_emitter_velocity", "particles", "velocity"), &RenderingSystem::particles_set_emitter_velocity);
	ClassRegistry::bind_method(D_METHOD("particles_set_custom_aabb", "particles", "aabb"), &RenderingSystem::particles_set_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("particles_set_speed_scale", "particles", "scale"), &RenderingSystem::particles_set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("particles_set_use_local_coordinates", "particles", "enable"), &RenderingSystem::particles_set_use_local_coordinates);
	ClassRegistry::bind_method(D_METHOD("particles_set_process_material", "particles", "material"), &RenderingSystem::particles_set_process_material);
	ClassRegistry::bind_method(D_METHOD("particles_set_fixed_fps", "particles", "fps"), &RenderingSystem::particles_set_fixed_fps);
	ClassRegistry::bind_method(D_METHOD("particles_set_interpolate", "particles", "enable"), &RenderingSystem::particles_set_interpolate);
	ClassRegistry::bind_method(D_METHOD("particles_set_fractional_delta", "particles", "enable"), &RenderingSystem::particles_set_fractional_delta);
	ClassRegistry::bind_method(D_METHOD("particles_set_collision_base_size", "particles", "size"), &RenderingSystem::particles_set_collision_base_size);
	ClassRegistry::bind_method(D_METHOD("particles_set_transform_align", "particles", "align"), &RenderingSystem::particles_set_transform_align);
	ClassRegistry::bind_method(D_METHOD("particles_set_transform_align_channel_filter", "particles", "channel_filter"), &RenderingSystem::particles_set_transform_align_channel_filter);
	ClassRegistry::bind_method(D_METHOD("particles_set_transform_align_axis", "particles", "rotation_axis"), &RenderingSystem::particles_set_transform_align_axis);
	ClassRegistry::bind_method(D_METHOD("particles_set_trails", "particles", "enable", "length_sec"), &RenderingSystem::particles_set_trails);
	ClassRegistry::bind_method(D_METHOD("particles_set_trail_bind_poses", "particles", "bind_poses"), &RenderingSystem::_particles_set_trail_bind_poses);

	ClassRegistry::bind_method(D_METHOD("particles_is_inactive", "particles"), &RenderingSystem::particles_is_inactive);
	ClassRegistry::bind_method(D_METHOD("particles_request_process", "particles"), &RenderingSystem::particles_request_process);
	ClassRegistry::bind_method(D_METHOD("particles_restart", "particles"), &RenderingSystem::particles_restart);

	ClassRegistry::bind_method(D_METHOD("particles_set_subemitter", "particles", "subemitter_particles"), &RenderingSystem::particles_set_subemitter);
	ClassRegistry::bind_method(D_METHOD("particles_emit", "particles", "transform", "velocity", "color", "custom", "emit_flags"), &RenderingSystem::particles_emit);

	ClassRegistry::bind_method(D_METHOD("particles_set_draw_order", "particles", "order"), &RenderingSystem::particles_set_draw_order);
	ClassRegistry::bind_method(D_METHOD("particles_set_draw_passes", "particles", "count"), &RenderingSystem::particles_set_draw_passes);
	ClassRegistry::bind_method(D_METHOD("particles_set_draw_pass_mesh", "particles", "pass", "mesh"), &RenderingSystem::particles_set_draw_pass_mesh);
	ClassRegistry::bind_method(D_METHOD("particles_get_current_aabb", "particles"), &RenderingSystem::particles_get_current_aabb);
	ClassRegistry::bind_method(D_METHOD("particles_set_emission_transform", "particles", "transform"), &RenderingSystem::particles_set_emission_transform);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_MODE_2D);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_MODE_3D);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Y_TO_VELOCITY);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_LOCAL_BILLBOARD);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_X);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_Y);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_Z);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_W);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_AXIS_X)
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_ALIGN_AXIS_Y)

	BIND_CONSTANT(RenderingSystemEnums::PARTICLES_EMIT_FLAG_POSITION);
	BIND_CONSTANT(RenderingSystemEnums::PARTICLES_EMIT_FLAG_ROTATION_SCALE);
	BIND_CONSTANT(RenderingSystemEnums::PARTICLES_EMIT_FLAG_VELOCITY);
	BIND_CONSTANT(RenderingSystemEnums::PARTICLES_EMIT_FLAG_COLOR);
	BIND_CONSTANT(RenderingSystemEnums::PARTICLES_EMIT_FLAG_CUSTOM);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_DRAW_ORDER_INDEX);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_DRAW_ORDER_LIFETIME);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_DRAW_ORDER_VIEW_DEPTH);

	/* PARTICLES COLLISION */

	ClassRegistry::bind_method(D_METHOD("particles_collision_create"), &RenderingSystem::particles_collision_create);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_collision_type", "particles_collision", "type"), &RenderingSystem::particles_collision_set_collision_type);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_cull_mask", "particles_collision", "mask"), &RenderingSystem::particles_collision_set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_sphere_radius", "particles_collision", "radius"), &RenderingSystem::particles_collision_set_sphere_radius);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_box_extents", "particles_collision", "extents"), &RenderingSystem::particles_collision_set_box_extents);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_attractor_strength", "particles_collision", "strength"), &RenderingSystem::particles_collision_set_attractor_strength);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_attractor_directionality", "particles_collision", "amount"), &RenderingSystem::particles_collision_set_attractor_directionality);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_attractor_attenuation", "particles_collision", "curve"), &RenderingSystem::particles_collision_set_attractor_attenuation);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_field_texture", "particles_collision", "texture"), &RenderingSystem::particles_collision_set_field_texture);

	ClassRegistry::bind_method(D_METHOD("particles_collision_height_field_update", "particles_collision"), &RenderingSystem::particles_collision_height_field_update);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_height_field_resolution", "particles_collision", "resolution"), &RenderingSystem::particles_collision_set_height_field_resolution);
	ClassRegistry::bind_method(D_METHOD("particles_collision_set_height_field_mask", "particles_collision", "mask"), &RenderingSystem::particles_collision_set_height_field_mask);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_ATTRACT);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_BOX_ATTRACT);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_VECTOR_FIELD_ATTRACT);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_COLLIDE);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_BOX_COLLIDE);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SDF_COLLIDE);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_TYPE_HEIGHTFIELD_COLLIDE);

	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_256);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_512);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_1024);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_2048);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_4096);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_8192);
	BIND_ENUM_VALUE(RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_MAX);

	/* FOG VOLUMES */

	ClassRegistry::bind_method(D_METHOD("fog_volume_create"), &RenderingSystem::fog_volume_create);
	ClassRegistry::bind_method(D_METHOD("fog_volume_set_shape", "fog_volume", "shape"), &RenderingSystem::fog_volume_set_shape);
	ClassRegistry::bind_method(D_METHOD("fog_volume_set_size", "fog_volume", "size"), &RenderingSystem::fog_volume_set_size);
	ClassRegistry::bind_method(D_METHOD("fog_volume_set_material", "fog_volume", "material"), &RenderingSystem::fog_volume_set_material);

	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_ELLIPSOID);
	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_CONE);
	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_CYLINDER);
	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_BOX);
	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_WORLD);
	BIND_ENUM_VALUE(RenderingSystemEnums::FOG_VOLUME_SHAPE_MAX);

	/* VISIBILITY NOTIFIER */

	ClassRegistry::bind_method(D_METHOD("visibility_notifier_create"), &RenderingSystem::visibility_notifier_create);
	ClassRegistry::bind_method(D_METHOD("visibility_notifier_set_aabb", "notifier", "aabb"), &RenderingSystem::visibility_notifier_set_aabb);
	ClassRegistry::bind_method(D_METHOD("visibility_notifier_set_callbacks", "notifier", "enter_callable", "exit_callable"), &RenderingSystem::visibility_notifier_set_callbacks);

	/* OCCLUDER */

	ClassRegistry::bind_method(D_METHOD("occluder_create"), &RenderingSystem::occluder_create);
	ClassRegistry::bind_method(D_METHOD("occluder_set_mesh", "occluder", "vertices", "indices"), &RenderingSystem::occluder_set_mesh);

	/* CAMERA */

	ClassRegistry::bind_method(D_METHOD("camera_create"), &RenderingSystem::camera_create);
	ClassRegistry::bind_method(D_METHOD("camera_set_perspective", "camera", "fovy_degrees", "z_near", "z_far"), &RenderingSystem::camera_set_perspective);
	ClassRegistry::bind_method(D_METHOD("camera_set_orthogonal", "camera", "size", "z_near", "z_far"), &RenderingSystem::camera_set_orthogonal);
	ClassRegistry::bind_method(D_METHOD("camera_set_frustum", "camera", "size", "offset", "z_near", "z_far"), &RenderingSystem::camera_set_frustum);
	ClassRegistry::bind_method(D_METHOD("camera_set_xr_projections", "camera", "projections", "offsets"), &RenderingSystem::camera_set_xr_projections, DEFVAL(TypedArray<Transform3D>()));
	ClassRegistry::bind_method(D_METHOD("camera_set_transform", "camera", "transform"), &RenderingSystem::camera_set_transform);
	ClassRegistry::bind_method(D_METHOD("camera_set_cull_mask", "camera", "layers"), &RenderingSystem::camera_set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("camera_set_environment", "camera", "env"), &RenderingSystem::camera_set_environment);
	ClassRegistry::bind_method(D_METHOD("camera_set_camera_attributes", "camera", "effects"), &RenderingSystem::camera_set_camera_attributes);
	ClassRegistry::bind_method(D_METHOD("camera_set_compositor", "camera", "compositor"), &RenderingSystem::camera_set_compositor);
	ClassRegistry::bind_method(D_METHOD("camera_set_use_vertical_aspect", "camera", "enable"), &RenderingSystem::camera_set_use_vertical_aspect);

	/* VIEWPORT */

	ClassRegistry::bind_method(D_METHOD("viewport_create"), &RenderingSystem::viewport_create);
#ifndef XR_DISABLED
	ClassRegistry::bind_method(D_METHOD("viewport_set_use_xr", "viewport", "use_xr"), &RenderingSystem::viewport_set_use_xr);
#endif // XR_DISABLED
	ClassRegistry::bind_method(D_METHOD("viewport_set_size", "viewport", "width", "height", "view_count"), &RenderingSystem::viewport_set_size, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("viewport_set_active", "viewport", "active"), &RenderingSystem::viewport_set_active);
	ClassRegistry::bind_method(D_METHOD("viewport_set_parent_viewport", "viewport", "parent_viewport"), &RenderingSystem::viewport_set_parent_viewport);
	ClassRegistry::bind_method(D_METHOD("viewport_attach_to_screen", "viewport", "rect", "screen"), &RenderingSystem::viewport_attach_to_screen, DEFVAL(Rect2()), DEFVAL(DisplaySystemEnums::MAIN_WINDOW_ID));
	ClassRegistry::bind_method(D_METHOD("viewport_set_render_direct_to_screen", "viewport", "enabled"), &RenderingSystem::viewport_set_render_direct_to_screen);
	ClassRegistry::bind_method(D_METHOD("viewport_set_canvas_cull_mask", "viewport", "canvas_cull_mask"), &RenderingSystem::viewport_set_canvas_cull_mask);

	ClassRegistry::bind_method(D_METHOD("viewport_set_scaling_3d_mode", "viewport", "scaling_3d_mode"), &RenderingSystem::viewport_set_scaling_3d_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_set_scaling_3d_scale", "viewport", "scale"), &RenderingSystem::viewport_set_scaling_3d_scale);
	ClassRegistry::bind_method(D_METHOD("viewport_set_dynamic_resolution", "viewport", "target_fps", "min_scale"), &RenderingSystem::viewport_set_dynamic_resolution);
	ClassRegistry::bind_method(D_METHOD("viewport_set_fsr_sharpness", "viewport", "sharpness"), &RenderingSystem::viewport_set_fsr_sharpness);
	ClassRegistry::bind_method(D_METHOD("viewport_set_texture_mipmap_bias", "viewport", "mipmap_bias"), &RenderingSystem::viewport_set_texture_mipmap_bias);
	ClassRegistry::bind_method(D_METHOD("viewport_set_anisotropic_filtering_level", "viewport", "anisotropic_filtering_level"), &RenderingSystem::viewport_set_anisotropic_filtering_level);
	ClassRegistry::bind_method(D_METHOD("viewport_set_update_mode", "viewport", "update_mode"), &RenderingSystem::viewport_set_update_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_get_update_mode", "viewport"), &RenderingSystem::viewport_get_update_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_set_clear_mode", "viewport", "clear_mode"), &RenderingSystem::viewport_set_clear_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_get_render_target", "viewport"), &RenderingSystem::viewport_get_render_target);
	ClassRegistry::bind_method(D_METHOD("viewport_get_texture", "viewport"), &RenderingSystem::viewport_get_texture);
	ClassRegistry::bind_method(D_METHOD("viewport_set_disable_spatial", "viewport", "disable"), &RenderingSystem::viewport_set_disable_spatial);
	ClassRegistry::bind_method(D_METHOD("viewport_set_disable_planar", "viewport", "disable"), &RenderingSystem::viewport_set_disable_planar);
	ClassRegistry::bind_method(D_METHOD("viewport_set_environment_mode", "viewport", "mode"), &RenderingSystem::viewport_set_environment_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_attach_camera", "viewport", "camera"), &RenderingSystem::viewport_attach_camera);
	ClassRegistry::bind_method(D_METHOD("viewport_set_scenario", "viewport", "scenario"), &RenderingSystem::viewport_set_scenario);
	ClassRegistry::bind_method(D_METHOD("viewport_attach_canvas", "viewport", "canvas"), &RenderingSystem::viewport_attach_canvas);
	ClassRegistry::bind_method(D_METHOD("viewport_remove_canvas", "viewport", "canvas"), &RenderingSystem::viewport_remove_canvas);
	ClassRegistry::bind_method(D_METHOD("viewport_set_snap_2d_transforms_to_pixel", "viewport", "enabled"), &RenderingSystem::viewport_set_snap_2d_transforms_to_pixel);
	ClassRegistry::bind_method(D_METHOD("viewport_set_snap_2d_vertices_to_pixel", "viewport", "enabled"), &RenderingSystem::viewport_set_snap_2d_vertices_to_pixel);

	ClassRegistry::bind_method(D_METHOD("viewport_set_default_canvas_item_texture_filter", "viewport", "filter"), &RenderingSystem::viewport_set_default_canvas_item_texture_filter);
	ClassRegistry::bind_method(D_METHOD("viewport_set_default_canvas_item_texture_repeat", "viewport", "repeat"), &RenderingSystem::viewport_set_default_canvas_item_texture_repeat);

	ClassRegistry::bind_method(D_METHOD("viewport_set_canvas_transform", "viewport", "canvas", "offset"), &RenderingSystem::viewport_set_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("viewport_set_canvas_stacking", "viewport", "canvas", "layer", "sublayer"), &RenderingSystem::viewport_set_canvas_stacking);

	ClassRegistry::bind_method(D_METHOD("viewport_set_transparent_background", "viewport", "enabled"), &RenderingSystem::viewport_set_transparent_background);
	ClassRegistry::bind_method(D_METHOD("viewport_set_global_canvas_transform", "viewport", "transform"), &RenderingSystem::viewport_set_global_canvas_transform);

	ClassRegistry::bind_method(D_METHOD("viewport_set_sdf_oversize_and_scale", "viewport", "oversize", "scale"), &RenderingSystem::viewport_set_sdf_oversize_and_scale);

	ClassRegistry::bind_method(D_METHOD("viewport_set_positional_shadow_atlas_size", "viewport", "size", "use_16_bits"), &RenderingSystem::viewport_set_positional_shadow_atlas_size, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("viewport_set_positional_shadow_atlas_quadrant_subdivision", "viewport", "quadrant", "subdivision"), &RenderingSystem::viewport_set_positional_shadow_atlas_quadrant_subdivision);
	ClassRegistry::bind_method(D_METHOD("viewport_set_msaa_3d", "viewport", "msaa"), &RenderingSystem::viewport_set_msaa_3d);
	ClassRegistry::bind_method(D_METHOD("viewport_set_msaa_2d", "viewport", "msaa"), &RenderingSystem::viewport_set_msaa_2d);
	ClassRegistry::bind_method(D_METHOD("viewport_set_use_hdr_2d", "viewport", "enabled"), &RenderingSystem::viewport_set_use_hdr_2d);
	ClassRegistry::bind_method(D_METHOD("viewport_set_screen_space_aa", "viewport", "mode"), &RenderingSystem::viewport_set_screen_space_aa);
	ClassRegistry::bind_method(D_METHOD("viewport_set_use_taa", "viewport", "enable"), &RenderingSystem::viewport_set_use_taa);
	ClassRegistry::bind_method(D_METHOD("viewport_set_use_debanding", "viewport", "enable"), &RenderingSystem::viewport_set_use_debanding);
	ClassRegistry::bind_method(D_METHOD("viewport_set_use_occlusion_culling", "viewport", "enable"), &RenderingSystem::viewport_set_use_occlusion_culling);
	ClassRegistry::bind_method(D_METHOD("viewport_set_occlusion_rays_per_thread", "rays_per_thread"), &RenderingSystem::viewport_set_occlusion_rays_per_thread);
	ClassRegistry::bind_method(D_METHOD("viewport_set_occlusion_culling_build_quality", "quality"), &RenderingSystem::viewport_set_occlusion_culling_build_quality);

	ClassRegistry::bind_method(D_METHOD("viewport_get_render_info", "viewport", "type", "info"), &RenderingSystem::viewport_get_render_info);
	ClassRegistry::bind_method(D_METHOD("viewport_set_debug_draw", "viewport", "draw"), &RenderingSystem::viewport_set_debug_draw);

	ClassRegistry::bind_method(D_METHOD("viewport_set_measure_render_time", "viewport", "enable"), &RenderingSystem::viewport_set_measure_render_time);
	ClassRegistry::bind_method(D_METHOD("viewport_get_measured_render_time_cpu", "viewport"), &RenderingSystem::viewport_get_measured_render_time_cpu);

	ClassRegistry::bind_method(D_METHOD("viewport_get_measured_render_time_gpu", "viewport"), &RenderingSystem::viewport_get_measured_render_time_gpu);

	ClassRegistry::bind_method(D_METHOD("viewport_set_vrs_mode", "viewport", "mode"), &RenderingSystem::viewport_set_vrs_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_set_vrs_update_mode", "viewport", "mode"), &RenderingSystem::viewport_set_vrs_update_mode);
	ClassRegistry::bind_method(D_METHOD("viewport_set_vrs_texture", "viewport", "texture"), &RenderingSystem::viewport_set_vrs_texture);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_NEAREST);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_UPDATE_ONCE); // Then goes to disabled, must be manually updated.
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE); // Default
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_PARENT_VISIBLE);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_UPDATE_ALWAYS);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_CLEAR_ALWAYS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_CLEAR_NEVER);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_CLEAR_ONLY_NEXT_FRAME);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ENVIRONMENT_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ENVIRONMENT_ENABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ENVIRONMENT_INHERIT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ENVIRONMENT_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_100_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_120_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_150_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_200_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_SCALE_100_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_SCALE_25_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SDF_SCALE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_MSAA_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_MSAA_2X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_MSAA_4X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_MSAA_8X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_MSAA_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_2X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_4X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_8X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_16X);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_ANISOTROPY_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_FXAA);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_SMAA);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_OCCLUSION_BUILD_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_OCCLUSION_BUILD_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_OCCLUSION_BUILD_QUALITY_HIGH);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_CANVAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_UNSHADED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_LIGHTING);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OVERDRAW);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_WIREFRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_NORMAL_BUFFER);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_VOXEL_GI_ALBEDO);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_VOXEL_GI_LIGHTING);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_VOXEL_GI_EMISSION);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SHADOW_ATLAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SCENE_LUMINANCE);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SSAO);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SSIL);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_PSSM_SPLITS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DECAL_ATLAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SDFGI);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_SDFGI_PROBES);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_GI_BUFFER);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLE_LOD);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_CLUSTER_OMNI_LIGHTS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_CLUSTER_SPOT_LIGHTS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_CLUSTER_DECALS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_CLUSTER_REFLECTION_PROBES);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OCCLUDERS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_MOTION_VECTORS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_INTERNAL_BUFFER);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_TEXTURE);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_XR);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ONCE); // Then goes to disabled, must be manually updated.
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ALWAYS);
	BIND_ENUM_VALUE(RenderingSystemEnums::VIEWPORT_VRS_UPDATE_MAX);

	/* SKY API */

	ClassRegistry::bind_method(D_METHOD("sky_create"), &RenderingSystem::sky_create);
	ClassRegistry::bind_method(D_METHOD("sky_set_radiance_size", "sky", "radiance_size"), &RenderingSystem::sky_set_radiance_size);
	ClassRegistry::bind_method(D_METHOD("sky_set_mode", "sky", "mode"), &RenderingSystem::sky_set_mode);
	ClassRegistry::bind_method(D_METHOD("sky_set_material", "sky", "material"), &RenderingSystem::sky_set_material);
	ClassRegistry::bind_method(D_METHOD("sky_bake_panorama", "sky", "energy", "bake_irradiance", "size"), &RenderingSystem::sky_bake_panorama);

	BIND_ENUM_VALUE(RenderingSystemEnums::SKY_MODE_AUTOMATIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::SKY_MODE_QUALITY);
	BIND_ENUM_VALUE(RenderingSystemEnums::SKY_MODE_INCREMENTAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::SKY_MODE_REALTIME);

	/* COMPOSITOR EFFECT API */

	ClassRegistry::bind_method(D_METHOD("compositor_effect_create"), &RenderingSystem::compositor_effect_create);
	ClassRegistry::bind_method(D_METHOD("compositor_effect_set_enabled", "effect", "enabled"), &RenderingSystem::compositor_effect_set_enabled);
	ClassRegistry::bind_method(D_METHOD("compositor_effect_set_callback", "effect", "callback_type", "callback"), &RenderingSystem::compositor_effect_set_callback);
	ClassRegistry::bind_method(D_METHOD("compositor_effect_set_flag", "effect", "flag", "set"), &RenderingSystem::compositor_effect_set_flag);

	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_ACCESS_RESOLVED_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_ACCESS_RESOLVED_DEPTH);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_NEEDS_MOTION_VECTORS);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_NEEDS_ROUGHNESS);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_NEEDS_SEPARATE_SPECULAR);

	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_PRE_OPAQUE);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_OPAQUE);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_SKY);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_PRE_TRANSPARENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_TRANSPARENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY);

	/* COMPOSITOR */

	ClassRegistry::bind_method(D_METHOD("compositor_create"), &RenderingSystem::compositor_create);

	ClassRegistry::bind_method(D_METHOD("compositor_set_compositor_effects", "compositor", "effects"), &RenderingSystem::compositor_set_compositor_effects);

	/* ENVIRONMENT */

	ClassRegistry::bind_method(D_METHOD("environment_create"), &RenderingSystem::environment_create);
	ClassRegistry::bind_method(D_METHOD("environment_set_background", "env", "bg"), &RenderingSystem::environment_set_background);
	ClassRegistry::bind_method(D_METHOD("environment_set_camera_id", "env", "id"), &RenderingSystem::environment_set_camera_feed_id);
	ClassRegistry::bind_method(D_METHOD("environment_set_sky", "env", "sky"), &RenderingSystem::environment_set_sky);
	ClassRegistry::bind_method(D_METHOD("environment_set_sky_custom_fov", "env", "scale"), &RenderingSystem::environment_set_sky_custom_fov);
	ClassRegistry::bind_method(D_METHOD("environment_set_sky_orientation", "env", "orientation"), &RenderingSystem::environment_set_sky_orientation);
	ClassRegistry::bind_method(D_METHOD("environment_set_bg_color", "env", "color"), &RenderingSystem::environment_set_bg_color);
	ClassRegistry::bind_method(D_METHOD("environment_set_bg_energy", "env", "multiplier", "exposure_value"), &RenderingSystem::environment_set_bg_energy);
	ClassRegistry::bind_method(D_METHOD("environment_set_canvas_max_layer", "env", "max_layer"), &RenderingSystem::environment_set_canvas_max_layer);
	ClassRegistry::bind_method(D_METHOD("environment_set_ambient_light", "env", "color", "ambient", "energy", "sky_contribution", "reflection_source"), &RenderingSystem::environment_set_ambient_light, DEFVAL(RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG), DEFVAL(1.0), DEFVAL(0.0), DEFVAL(RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG));
	ClassRegistry::bind_method(D_METHOD("environment_set_glow", "env", "enable", "levels", "intensity", "strength", "mix", "bloom_threshold", "blend_mode", "hdr_bleed_threshold", "hdr_bleed_scale", "hdr_luminance_cap", "glow_map_strength", "glow_map"), &RenderingSystem::environment_set_glow);
	ClassRegistry::bind_method(D_METHOD("environment_set_tonemap", "env", "tone_mapper", "exposure", "white"), &RenderingSystem::environment_set_tonemap);
	ClassRegistry::bind_method(D_METHOD("environment_set_tonemap_agx_contrast", "env", "agx_contrast"), &RenderingSystem::environment_set_tonemap_agx_contrast);
	ClassRegistry::bind_method(D_METHOD("environment_set_adjustment", "env", "enable", "brightness", "contrast", "saturation", "use_1d_color_correction", "color_correction"), &RenderingSystem::environment_set_adjustment);
	ClassRegistry::bind_method(D_METHOD("environment_set_ssr", "env", "enable", "max_steps", "fade_in", "fade_out", "depth_tolerance"), &RenderingSystem::environment_set_ssr);
	ClassRegistry::bind_method(D_METHOD("environment_set_ssao", "env", "enable", "radius", "intensity", "power", "detail", "horizon", "sharpness", "light_affect", "ao_channel_affect"), &RenderingSystem::environment_set_ssao);
	ClassRegistry::bind_method(D_METHOD("environment_set_fog", "env", "enable", "light_color", "light_energy", "sun_scatter", "density", "height", "height_density", "aerial_perspective", "sky_affect", "fog_mode"), &RenderingSystem::environment_set_fog, DEFVAL(RenderingSystemEnums::ENV_FOG_MODE_EXPONENTIAL));
	ClassRegistry::bind_method(D_METHOD("environment_set_fog_depth", "env", "curve", "begin", "end"), &RenderingSystem::environment_set_fog_depth);
	ClassRegistry::bind_method(D_METHOD("environment_set_sdfgi", "env", "enable", "cascades", "min_cell_size", "y_scale", "use_occlusion", "bounce_feedback", "read_sky", "energy", "normal_bias", "probe_bias"), &RenderingSystem::environment_set_sdfgi);
	ClassRegistry::bind_method(D_METHOD("environment_set_volumetric_fog", "env", "enable", "density", "albedo", "emission", "emission_energy", "anisotropy", "length", "detail_spread", "gi_inject", "temporal_reprojection", "temporal_reprojection_amount", "ambient_inject", "sky_affect"), &RenderingSystem::environment_set_volumetric_fog);

	ClassRegistry::bind_method(D_METHOD("environment_glow_set_use_bicubic_upscale", "enable"), &RenderingSystem::environment_glow_set_use_bicubic_upscale);
	ClassRegistry::bind_method(D_METHOD("environment_set_ssr_half_size", "half_size"), &RenderingSystem::environment_set_ssr_half_size);
	ClassRegistry::bind_method(D_METHOD("environment_set_ssao_quality", "quality", "half_size", "adaptive_target", "blur_passes", "fadeout_from", "fadeout_to"), &RenderingSystem::environment_set_ssao_quality);
	ClassRegistry::bind_method(D_METHOD("environment_set_ssil_quality", "quality", "half_size", "adaptive_target", "blur_passes", "fadeout_from", "fadeout_to"), &RenderingSystem::environment_set_ssil_quality);
	ClassRegistry::bind_method(D_METHOD("environment_set_sdfgi_ray_count", "ray_count"), &RenderingSystem::environment_set_sdfgi_ray_count);
	ClassRegistry::bind_method(D_METHOD("environment_set_sdfgi_frames_to_converge", "frames"), &RenderingSystem::environment_set_sdfgi_frames_to_converge);
	ClassRegistry::bind_method(D_METHOD("environment_set_sdfgi_frames_to_update_light", "frames"), &RenderingSystem::environment_set_sdfgi_frames_to_update_light);
	ClassRegistry::bind_method(D_METHOD("environment_set_volumetric_fog_volume_size", "size", "depth"), &RenderingSystem::environment_set_volumetric_fog_volume_size);
	ClassRegistry::bind_method(D_METHOD("environment_set_volumetric_fog_filter_active", "active"), &RenderingSystem::environment_set_volumetric_fog_filter_active);

	ClassRegistry::bind_method(D_METHOD("environment_bake_panorama", "environment", "bake_irradiance", "size"), &RenderingSystem::environment_bake_panorama);

	ClassRegistry::bind_method(D_METHOD("screen_space_roughness_limiter_set_active", "enable", "amount", "limit"), &RenderingSystem::screen_space_roughness_limiter_set_active);
	ClassRegistry::bind_method(D_METHOD("sub_surface_scattering_set_quality", "quality"), &RenderingSystem::sub_surface_scattering_set_quality);
	ClassRegistry::bind_method(D_METHOD("sub_surface_scattering_set_scale", "scale", "depth_scale"), &RenderingSystem::sub_surface_scattering_set_scale);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_CLEAR_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_SKY);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_CANVAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_KEEP);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_CAMERA_FEED);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_BG_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_AMBIENT_SOURCE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_AMBIENT_SOURCE_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_AMBIENT_SOURCE_SKY);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_REFLECTION_SOURCE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_REFLECTION_SOURCE_SKY);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_GLOW_BLEND_MODE_ADDITIVE);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SCREEN);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SOFTLIGHT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_GLOW_BLEND_MODE_REPLACE);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_GLOW_BLEND_MODE_MIX);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_FOG_MODE_EXPONENTIAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_FOG_MODE_DEPTH);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_TONE_MAPPER_REINHARD);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_TONE_MAPPER_FILMIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_TONE_MAPPER_ACES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_TONE_MAPPER_AGX);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSAO_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSAO_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSAO_QUALITY_HIGH);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSAO_QUALITY_ULTRA);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSIL_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSIL_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSIL_QUALITY_HIGH);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SSIL_QUALITY_ULTRA);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_Y_SCALE_50_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_Y_SCALE_75_PERCENT);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_Y_SCALE_100_PERCENT);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_4);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_8);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_16);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_32);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_64);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_96);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_128);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_5_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_10_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_15_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_20_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_25_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_30_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_CONVERGE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_1_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_2_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_4_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_8_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_16_FRAMES);
	BIND_ENUM_VALUE(RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::SUB_SURFACE_SCATTERING_QUALITY_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::SUB_SURFACE_SCATTERING_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::SUB_SURFACE_SCATTERING_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::SUB_SURFACE_SCATTERING_QUALITY_HIGH);

	/* CAMERA EFFECTS */

	ClassRegistry::bind_method(D_METHOD("camera_attributes_create"), &RenderingSystem::camera_attributes_create);

	ClassRegistry::bind_method(D_METHOD("camera_attributes_set_dof_blur_quality", "quality", "use_jitter"), &RenderingSystem::camera_attributes_set_dof_blur_quality);
	ClassRegistry::bind_method(D_METHOD("camera_attributes_set_dof_blur_bokeh_shape", "shape"), &RenderingSystem::camera_attributes_set_dof_blur_bokeh_shape);

	ClassRegistry::bind_method(D_METHOD("camera_attributes_set_dof_blur", "camera_attributes", "far_enable", "far_distance", "far_transition", "near_enable", "near_distance", "near_transition", "amount"), &RenderingSystem::camera_attributes_set_dof_blur);
	ClassRegistry::bind_method(D_METHOD("camera_attributes_set_exposure", "camera_attributes", "multiplier", "normalization"), &RenderingSystem::camera_attributes_set_exposure);
	ClassRegistry::bind_method(D_METHOD("camera_attributes_set_auto_exposure", "camera_attributes", "enable", "min_sensitivity", "max_sensitivity", "speed", "scale"), &RenderingSystem::camera_attributes_set_auto_exposure);

	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BOKEH_BOX);
	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BOKEH_HEXAGON);
	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BOKEH_CIRCLE);

	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BLUR_QUALITY_VERY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BLUR_QUALITY_LOW);
	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BLUR_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(RenderingSystemEnums::DOF_BLUR_QUALITY_HIGH);

	/* SCENARIO */

	ClassRegistry::bind_method(D_METHOD("scenario_create"), &RenderingSystem::scenario_create);
	ClassRegistry::bind_method(D_METHOD("scenario_set_environment", "scenario", "environment"), &RenderingSystem::scenario_set_environment);
	ClassRegistry::bind_method(D_METHOD("scenario_set_fallback_environment", "scenario", "environment"), &RenderingSystem::scenario_set_fallback_environment);
	ClassRegistry::bind_method(D_METHOD("scenario_set_camera_attributes", "scenario", "effects"), &RenderingSystem::scenario_set_camera_attributes);
	ClassRegistry::bind_method(D_METHOD("scenario_set_compositor", "scenario", "compositor"), &RenderingSystem::scenario_set_compositor);

	/* INSTANCE */

	ClassRegistry::bind_method(D_METHOD("instance_create2", "base", "scenario"), &RenderingSystem::instance_create2);
	ClassRegistry::bind_method(D_METHOD("instance_create"), &RenderingSystem::instance_create);
	ClassRegistry::bind_method(D_METHOD("instance_set_base", "instance", "base"), &RenderingSystem::instance_set_base);
	ClassRegistry::bind_method(D_METHOD("instance_set_scenario", "instance", "scenario"), &RenderingSystem::instance_set_scenario);
	ClassRegistry::bind_method(D_METHOD("instance_set_layer_mask", "instance", "mask"), &RenderingSystem::instance_set_layer_mask);
	ClassRegistry::bind_method(D_METHOD("instance_set_pivot_data", "instance", "sorting_offset", "use_aabb_center"), &RenderingSystem::instance_set_pivot_data);
	ClassRegistry::bind_method(D_METHOD("instance_set_transform", "instance", "transform"), &RenderingSystem::instance_set_transform);
	ClassRegistry::bind_method(D_METHOD("instance_attach_object_instance_id", "instance", "id"), &RenderingSystem::instance_attach_object_instance_id);
	ClassRegistry::bind_method(D_METHOD("instance_set_blend_shape_weight", "instance", "shape", "weight"), &RenderingSystem::instance_set_blend_shape_weight);
	ClassRegistry::bind_method(D_METHOD("instance_set_surface_override_material", "instance", "surface", "material"), &RenderingSystem::instance_set_surface_override_material);
	ClassRegistry::bind_method(D_METHOD("instance_set_visible", "instance", "visible"), &RenderingSystem::instance_set_visible);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_transparency", "instance", "transparency"), &RenderingSystem::instance_geometry_set_transparency);

	ClassRegistry::bind_method(D_METHOD("instance_teleport", "instance"), &RenderingSystem::instance_teleport);

	ClassRegistry::bind_method(D_METHOD("instance_set_custom_aabb", "instance", "aabb"), &RenderingSystem::instance_set_custom_aabb);

	ClassRegistry::bind_method(D_METHOD("instance_attach_skeleton", "instance", "skeleton"), &RenderingSystem::instance_attach_skeleton);
	ClassRegistry::bind_method(D_METHOD("instance_set_extra_visibility_margin", "instance", "margin"), &RenderingSystem::instance_set_extra_visibility_margin);
	ClassRegistry::bind_method(D_METHOD("instance_set_visibility_parent", "instance", "parent"), &RenderingSystem::instance_set_visibility_parent);
	ClassRegistry::bind_method(D_METHOD("instance_set_ignore_culling", "instance", "enabled"), &RenderingSystem::instance_set_ignore_culling);

	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_flag", "instance", "flag", "enabled"), &RenderingSystem::instance_geometry_set_flag);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_cast_shadows_setting", "instance", "shadow_casting_setting"), &RenderingSystem::instance_geometry_set_cast_shadows_setting);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_material_override", "instance", "material"), &RenderingSystem::instance_geometry_set_material_override);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_material_overlay", "instance", "material"), &RenderingSystem::instance_geometry_set_material_overlay);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_visibility_range", "instance", "min", "max", "min_margin", "max_margin", "fade_mode"), &RenderingSystem::instance_geometry_set_visibility_range);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_lightmap", "instance", "lightmap", "lightmap_uv_scale", "lightmap_slice"), &RenderingSystem::instance_geometry_set_lightmap);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_lod_bias", "instance", "lod_bias"), &RenderingSystem::instance_geometry_set_lod_bias);

	ClassRegistry::bind_method(D_METHOD("instance_geometry_set_shader_parameter", "instance", "parameter", "value"), &RenderingSystem::instance_geometry_set_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_get_shader_parameter", "instance", "parameter"), &RenderingSystem::instance_geometry_get_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_get_shader_parameter_default_value", "instance", "parameter"), &RenderingSystem::instance_geometry_get_shader_parameter_default_value);
	ClassRegistry::bind_method(D_METHOD("instance_geometry_get_shader_parameter_list", "instance"), &RenderingSystem::_instance_geometry_get_shader_parameter_list);

	ClassRegistry::bind_method(D_METHOD("instances_cull_aabb", "aabb", "scenario"), &RenderingSystem::_instances_cull_aabb_bind, DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("instances_cull_ray", "from", "to", "scenario"), &RenderingSystem::_instances_cull_ray_bind, DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("instances_cull_convex", "convex", "scenario"), &RenderingSystem::_instances_cull_convex_bind, DEFVAL(RID()));

	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_NONE);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_MESH);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_MULTIMESH);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_PARTICLES);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_LIGHT);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_REFLECTION_PROBE);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_DECAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_VOXEL_GI);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_LIGHTMAP);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_OCCLUDER);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FOG_VOLUME);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_GEOMETRY_MASK);

	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FLAG_USE_DYNAMIC_GI);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FLAG_DRAW_NEXT_FRAME_IF_VISIBLE);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING);
	BIND_ENUM_VALUE(RenderingSystemEnums::INSTANCE_FLAG_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_CASTING_SETTING_ON);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_CASTING_SETTING_DOUBLE_SIDED);
	BIND_ENUM_VALUE(RenderingSystemEnums::SHADOW_CASTING_SETTING_SHADOWS_ONLY);

	BIND_ENUM_VALUE(RenderingSystemEnums::VISIBILITY_RANGE_FADE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::VISIBILITY_RANGE_FADE_SELF);
	BIND_ENUM_VALUE(RenderingSystemEnums::VISIBILITY_RANGE_FADE_DEPENDENCIES);

	/* Bake 3D Object */

	ClassRegistry::bind_method(D_METHOD("bake_render_uv2", "base", "material_overrides", "image_size"), &RenderingSystem::bake_render_uv2);

	BIND_ENUM_VALUE(RenderingSystemEnums::BAKE_CHANNEL_ALBEDO_ALPHA);
	BIND_ENUM_VALUE(RenderingSystemEnums::BAKE_CHANNEL_NORMAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::BAKE_CHANNEL_ORM);
	BIND_ENUM_VALUE(RenderingSystemEnums::BAKE_CHANNEL_EMISSION);

	/* CANVAS (2D) */

	ClassRegistry::bind_method(D_METHOD("canvas_create"), &RenderingSystem::canvas_create);
	ClassRegistry::bind_method(D_METHOD("canvas_set_item_mirroring", "canvas", "item", "mirroring"), &RenderingSystem::canvas_set_item_mirroring);
	ClassRegistry::bind_method(D_METHOD("canvas_set_item_repeat", "item", "repeat_size", "repeat_times"), &RenderingSystem::canvas_set_item_repeat);
	ClassRegistry::bind_method(D_METHOD("canvas_set_modulate", "canvas", "color"), &RenderingSystem::canvas_set_modulate);
	ClassRegistry::bind_method(D_METHOD("canvas_set_disable_scale", "disable"), &RenderingSystem::canvas_set_disable_scale);

	/* CANVAS TEXTURE */

	ClassRegistry::bind_method(D_METHOD("canvas_texture_create"), &RenderingSystem::canvas_texture_create);
	ClassRegistry::bind_method(D_METHOD("canvas_texture_set_channel", "canvas_texture", "channel", "texture"), &RenderingSystem::canvas_texture_set_channel);
	ClassRegistry::bind_method(D_METHOD("canvas_texture_set_shading_parameters", "canvas_texture", "base_color", "shininess"), &RenderingSystem::canvas_texture_set_shading_parameters);

	ClassRegistry::bind_method(D_METHOD("canvas_texture_set_texture_filter", "canvas_texture", "filter"), &RenderingSystem::canvas_texture_set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("canvas_texture_set_texture_repeat", "canvas_texture", "repeat"), &RenderingSystem::canvas_texture_set_texture_repeat);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR);

	/* CANVAS ITEM */

	ClassRegistry::bind_method(D_METHOD("canvas_item_create"), &RenderingSystem::canvas_item_create);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_parent", "item", "parent"), &RenderingSystem::canvas_item_set_parent);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_default_texture_filter", "item", "filter"), &RenderingSystem::canvas_item_set_default_texture_filter);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_default_texture_repeat", "item", "repeat"), &RenderingSystem::canvas_item_set_default_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_visible", "item", "visible"), &RenderingSystem::canvas_item_set_visible);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_light_mask", "item", "mask"), &RenderingSystem::canvas_item_set_light_mask);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_visibility_layer", "item", "visibility_layer"), &RenderingSystem::canvas_item_set_visibility_layer);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_transform", "item", "transform"), &RenderingSystem::canvas_item_set_transform);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_clip", "item", "clip"), &RenderingSystem::canvas_item_set_clip);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_distance_field_mode", "item", "enabled"), &RenderingSystem::canvas_item_set_distance_field_mode);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_custom_rect", "item", "use_custom_rect", "rect"), &RenderingSystem::canvas_item_set_custom_rect, DEFVAL(Rect2()));
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_modulate", "item", "color"), &RenderingSystem::canvas_item_set_modulate);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_self_modulate", "item", "color"), &RenderingSystem::canvas_item_set_self_modulate);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_draw_behind_parent", "item", "enabled"), &RenderingSystem::canvas_item_set_draw_behind_parent);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_interpolated", "item", "interpolated"), &RenderingSystem::canvas_item_set_interpolated);
	ClassRegistry::bind_method(D_METHOD("canvas_item_reset_physics_interpolation", "item"), &RenderingSystem::canvas_item_reset_physics_interpolation);
	ClassRegistry::bind_method(D_METHOD("canvas_item_transform_physics_interpolation", "item", "transform"), &RenderingSystem::canvas_item_transform_physics_interpolation);

	/* Primitives */

	ClassRegistry::bind_method(D_METHOD("canvas_item_add_line", "item", "from", "to", "color", "width", "antialiased"), &RenderingSystem::canvas_item_add_line, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_polyline", "item", "points", "colors", "width", "antialiased"), &RenderingSystem::canvas_item_add_polyline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_multiline", "item", "points", "colors", "width", "antialiased"), &RenderingSystem::canvas_item_add_multiline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_rect", "item", "rect", "color", "antialiased"), &RenderingSystem::canvas_item_add_rect, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_circle", "item", "pos", "radius", "color", "antialiased"), &RenderingSystem::canvas_item_add_circle, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_ellipse", "item", "pos", "major", "minor", "color", "antialiased"), &RenderingSystem::canvas_item_add_ellipse, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_texture_rect", "item", "rect", "texture", "tile", "modulate", "transpose"), &RenderingSystem::canvas_item_add_texture_rect, DEFVAL(false), DEFVAL(Color(1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_msdf_texture_rect_region", "item", "rect", "texture", "src_rect", "modulate", "outline_size", "px_range", "scale"), &RenderingSystem::canvas_item_add_msdf_texture_rect_region, DEFVAL(Color(1, 1, 1)), DEFVAL(0), DEFVAL(1.0), DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_lcd_texture_rect_region", "item", "rect", "texture", "src_rect", "modulate"), &RenderingSystem::canvas_item_add_lcd_texture_rect_region);
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_texture_rect_region", "item", "rect", "texture", "src_rect", "modulate", "transpose", "clip_uv"), &RenderingSystem::canvas_item_add_texture_rect_region, DEFVAL(Color(1, 1, 1)), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_nine_patch", "item", "rect", "source", "texture", "topleft", "bottomright", "x_axis_mode", "y_axis_mode", "draw_center", "modulate"), &RenderingSystem::canvas_item_add_nine_patch, DEFVAL(RenderingSystemEnums::NINE_PATCH_STRETCH), DEFVAL(RenderingSystemEnums::NINE_PATCH_STRETCH), DEFVAL(true), DEFVAL(Color(1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_primitive", "item", "points", "colors", "uvs", "texture"), &RenderingSystem::canvas_item_add_primitive);
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_polygon", "item", "points", "colors", "uvs", "texture"), &RenderingSystem::canvas_item_add_polygon, DEFVAL(Vector<Point2>()), DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_triangle_array", "item", "indices", "points", "colors", "uvs", "bones", "weights", "texture", "count"), &RenderingSystem::canvas_item_add_triangle_array, DEFVAL(Vector<Point2>()), DEFVAL(Vector<int>()), DEFVAL(Vector<float>()), DEFVAL(RID()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_mesh", "item", "mesh", "transform", "modulate", "texture"), &RenderingSystem::canvas_item_add_mesh, DEFVAL(Transform2D()), DEFVAL(Color(1, 1, 1)), DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_multimesh", "item", "mesh", "texture"), &RenderingSystem::canvas_item_add_multimesh, DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_particles", "item", "particles", "texture"), &RenderingSystem::canvas_item_add_particles);
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_set_transform", "item", "transform"), &RenderingSystem::canvas_item_add_set_transform);
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_clip_ignore", "item", "ignore"), &RenderingSystem::canvas_item_add_clip_ignore);
	ClassRegistry::bind_method(D_METHOD("canvas_item_add_animation_slice", "item", "animation_length", "slice_begin", "slice_end", "offset"), &RenderingSystem::canvas_item_add_animation_slice, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_sort_children_by_y", "item", "enabled"), &RenderingSystem::canvas_item_set_sort_children_by_y);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_z_index", "item", "z_index"), &RenderingSystem::canvas_item_set_z_index);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_z_as_relative_to_parent", "item", "enabled"), &RenderingSystem::canvas_item_set_z_as_relative_to_parent);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_copy_to_backbuffer", "item", "enabled", "rect"), &RenderingSystem::canvas_item_set_copy_to_backbuffer);
	ClassRegistry::bind_method(D_METHOD("canvas_item_attach_skeleton", "item", "skeleton"), &RenderingSystem::canvas_item_attach_skeleton);

	ClassRegistry::bind_method(D_METHOD("canvas_item_clear", "item"), &RenderingSystem::canvas_item_clear);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_draw_index", "item", "index"), &RenderingSystem::canvas_item_set_draw_index);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_material", "item", "material"), &RenderingSystem::canvas_item_set_material);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_use_parent_material", "item", "enabled"), &RenderingSystem::canvas_item_set_use_parent_material);

	ClassRegistry::bind_method(D_METHOD("canvas_item_set_instance_shader_parameter", "instance", "parameter", "value"), &RenderingSystem::canvas_item_set_instance_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("canvas_item_get_instance_shader_parameter", "instance", "parameter"), &RenderingSystem::canvas_item_get_instance_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("canvas_item_get_instance_shader_parameter_default_value", "instance", "parameter"), &RenderingSystem::canvas_item_get_instance_shader_parameter_default_value);
	ClassRegistry::bind_method(D_METHOD("canvas_item_get_instance_shader_parameter_list", "instance"), &RenderingSystem::_canvas_item_get_instance_shader_parameter_list);

	ClassRegistry::bind_method(D_METHOD("canvas_item_set_visibility_notifier", "item", "enable", "area", "enter_callable", "exit_callable"), &RenderingSystem::canvas_item_set_visibility_notifier);
	ClassRegistry::bind_method(D_METHOD("canvas_item_set_canvas_group_mode", "item", "mode", "clear_margin", "fit_empty", "fit_margin", "blur_mipmaps"), &RenderingSystem::canvas_item_set_canvas_group_mode, DEFVAL(5.0), DEFVAL(false), DEFVAL(0.0), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("debug_canvas_item_get_rect", "item"), &RenderingSystem::debug_canvas_item_get_rect);

	BIND_ENUM_VALUE(RenderingSystemEnums::NINE_PATCH_STRETCH);
	BIND_ENUM_VALUE(RenderingSystemEnums::NINE_PATCH_TILE);
	BIND_ENUM_VALUE(RenderingSystemEnums::NINE_PATCH_TILE_FIT);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MIRROR);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_GROUP_MODE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_GROUP_MODE_CLIP_ONLY);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_GROUP_MODE_CLIP_AND_DRAW);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_GROUP_MODE_TRANSPARENT);

	/* CANVAS LIGHT */

	ClassRegistry::bind_method(D_METHOD("canvas_light_create"), &RenderingSystem::canvas_light_create);
	ClassRegistry::bind_method(D_METHOD("canvas_light_attach_to_canvas", "light", "canvas"), &RenderingSystem::canvas_light_attach_to_canvas);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_enabled", "light", "enabled"), &RenderingSystem::canvas_light_set_enabled);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_texture_scale", "light", "scale"), &RenderingSystem::canvas_light_set_texture_scale);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_transform", "light", "transform"), &RenderingSystem::canvas_light_set_transform);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_texture", "light", "texture"), &RenderingSystem::canvas_light_set_texture);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_texture_offset", "light", "offset"), &RenderingSystem::canvas_light_set_texture_offset);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_color", "light", "color"), &RenderingSystem::canvas_light_set_color);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_height", "light", "height"), &RenderingSystem::canvas_light_set_height);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_energy", "light", "energy"), &RenderingSystem::canvas_light_set_energy);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_z_range", "light", "min_z", "max_z"), &RenderingSystem::canvas_light_set_z_range);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_layer_range", "light", "min_layer", "max_layer"), &RenderingSystem::canvas_light_set_layer_range);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_item_cull_mask", "light", "mask"), &RenderingSystem::canvas_light_set_item_cull_mask);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_item_shadow_cull_mask", "light", "mask"), &RenderingSystem::canvas_light_set_item_shadow_cull_mask);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_mode", "light", "mode"), &RenderingSystem::canvas_light_set_mode);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_shadow_enabled", "light", "enabled"), &RenderingSystem::canvas_light_set_shadow_enabled);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_shadow_filter", "light", "filter"), &RenderingSystem::canvas_light_set_shadow_filter);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_shadow_color", "light", "color"), &RenderingSystem::canvas_light_set_shadow_color);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_shadow_smooth", "light", "smooth"), &RenderingSystem::canvas_light_set_shadow_smooth);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_blend_mode", "light", "mode"), &RenderingSystem::canvas_light_set_blend_mode);
	ClassRegistry::bind_method(D_METHOD("canvas_light_set_interpolated", "light", "interpolated"), &RenderingSystem::canvas_light_set_interpolated);
	ClassRegistry::bind_method(D_METHOD("canvas_light_reset_physics_interpolation", "light"), &RenderingSystem::canvas_light_reset_physics_interpolation);
	ClassRegistry::bind_method(D_METHOD("canvas_light_transform_physics_interpolation", "light", "transform"), &RenderingSystem::canvas_light_transform_physics_interpolation);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_MODE_POINT);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_MODE_DIRECTIONAL);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_BLEND_MODE_ADD);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_BLEND_MODE_SUB);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_BLEND_MODE_MIX);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_FILTER_NONE);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_FILTER_PCF5);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_FILTER_PCF13);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_LIGHT_FILTER_MAX);

	/* CANVAS OCCLUDER */

	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_create"), &RenderingSystem::canvas_light_occluder_create);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_attach_to_canvas", "occluder", "canvas"), &RenderingSystem::canvas_light_occluder_attach_to_canvas);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_enabled", "occluder", "enabled"), &RenderingSystem::canvas_light_occluder_set_enabled);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_polygon", "occluder", "polygon"), &RenderingSystem::canvas_light_occluder_set_polygon);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_as_sdf_collision", "occluder", "enable"), &RenderingSystem::canvas_light_occluder_set_as_sdf_collision);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_transform", "occluder", "transform"), &RenderingSystem::canvas_light_occluder_set_transform);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_light_mask", "occluder", "mask"), &RenderingSystem::canvas_light_occluder_set_light_mask);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_set_interpolated", "occluder", "interpolated"), &RenderingSystem::canvas_light_occluder_set_interpolated);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_reset_physics_interpolation", "occluder"), &RenderingSystem::canvas_light_occluder_reset_physics_interpolation);
	ClassRegistry::bind_method(D_METHOD("canvas_light_occluder_transform_physics_interpolation", "occluder", "transform"), &RenderingSystem::canvas_light_occluder_transform_physics_interpolation);

	/* CANVAS LIGHT OCCLUDER POLYGON */

	ClassRegistry::bind_method(D_METHOD("canvas_occluder_polygon_create"), &RenderingSystem::canvas_occluder_polygon_create);
	ClassRegistry::bind_method(D_METHOD("canvas_occluder_polygon_set_shape", "occluder_polygon", "shape", "closed"), &RenderingSystem::canvas_occluder_polygon_set_shape);
	ClassRegistry::bind_method(D_METHOD("canvas_occluder_polygon_set_cull_mode", "occluder_polygon", "mode"), &RenderingSystem::canvas_occluder_polygon_set_cull_mode);

	ClassRegistry::bind_method(D_METHOD("canvas_set_shadow_texture_size", "size"), &RenderingSystem::canvas_set_shadow_texture_size);

	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_OCCLUDER_POLYGON_CULL_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_OCCLUDER_POLYGON_CULL_CLOCKWISE);
	BIND_ENUM_VALUE(RenderingSystemEnums::CANVAS_OCCLUDER_POLYGON_CULL_COUNTER_CLOCKWISE);

	/* GLOBAL SHADER UNIFORMS */

	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_add", "name", "type", "default_value"), &RenderingSystem::global_shader_parameter_add);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_remove", "name"), &RenderingSystem::global_shader_parameter_remove);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_get_list"), &RenderingSystem::_global_shader_parameter_get_list);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_set", "name", "value"), &RenderingSystem::global_shader_parameter_set);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_set_override", "name", "value"), &RenderingSystem::global_shader_parameter_set_override);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_get", "name"), &RenderingSystem::global_shader_parameter_get);
	ClassRegistry::bind_method(D_METHOD("global_shader_parameter_get_type", "name"), &RenderingSystem::global_shader_parameter_get_type);

	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC3);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC4);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_INT);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC3);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC4);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2I);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_UINT);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC3);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC4);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2DARRAY);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER3D);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLERCUBE);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLEREXT);
	BIND_ENUM_VALUE(RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX);

	/* Free */
	ClassRegistry::bind_method(D_METHOD("free_rid", "rid"), &RenderingSystem::free_rid);

	/* Misc */

	ClassRegistry::bind_method(D_METHOD("request_frame_drawn_callback", "callable"), &RenderingSystem::request_frame_drawn_callback);
	ClassRegistry::bind_method(D_METHOD("has_changed"), &RenderingSystem::has_changed);
	ClassRegistry::bind_method(D_METHOD("get_rendering_info", "info"), &RenderingSystem::get_rendering_info);
	ClassRegistry::bind_method(D_METHOD("get_video_adapter_name"), &RenderingSystem::get_video_adapter_name);
	ClassRegistry::bind_method(D_METHOD("get_video_adapter_vendor"), &RenderingSystem::get_video_adapter_vendor);
#ifdef RD_ENABLED
	ClassRegistry::bind_method(D_METHOD("get_video_adapter_type"), &RenderingSystem::get_video_adapter_type);
	ClassRegistry::bind_method(D_METHOD("get_video_adapter_api_version"), &RenderingSystem::get_video_adapter_api_version);
#endif // RD_ENABLED

	ClassRegistry::bind_method(D_METHOD("get_current_rendering_driver_name"), &RenderingSystem::get_current_rendering_driver_name);
	ClassRegistry::bind_method(D_METHOD("get_current_rendering_method"), &RenderingSystem::get_current_rendering_method);

	ClassRegistry::bind_method(D_METHOD("make_sphere_mesh", "latitudes", "longitudes", "radius"), &RenderingSystem::make_sphere_mesh);
	ClassRegistry::bind_method(D_METHOD("get_test_cube"), &RenderingSystem::get_test_cube);

	ClassRegistry::bind_method(D_METHOD("get_test_texture"), &RenderingSystem::get_test_texture);
	ClassRegistry::bind_method(D_METHOD("get_white_texture"), &RenderingSystem::get_white_texture);

	ClassRegistry::bind_method(D_METHOD("set_boot_image_with_stretch", "image", "color", "stretch_mode", "use_filter"), &RenderingSystem::set_boot_image_with_stretch, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_default_clear_color"), &RenderingSystem::get_default_clear_color);
	ClassRegistry::bind_method(D_METHOD("set_default_clear_color", "color"), &RenderingSystem::set_default_clear_color);

	ClassRegistry::bind_method(D_METHOD("has_os_feature", "feature"), &RenderingSystem::has_os_feature);
	ClassRegistry::bind_method(D_METHOD("set_debug_generate_wireframes", "generate"), &RenderingSystem::set_debug_generate_wireframes);

	ClassRegistry::bind_method(D_METHOD("is_render_loop_enabled"), &RenderingSystem::is_render_loop_enabled);
	ClassRegistry::bind_method(D_METHOD("set_render_loop_enabled", "enabled"), &RenderingSystem::set_render_loop_enabled);

	ClassRegistry::bind_method(D_METHOD("get_frame_setup_time_cpu"), &RenderingSystem::get_frame_setup_time_cpu);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "render_loop_enabled"), "set_render_loop_enabled", "is_render_loop_enabled");

	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_TOTAL_OBJECTS_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_TEXTURE_MEM_USED);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_BUFFER_MEM_USED);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_VIDEO_MEM_USED);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_PIPELINE_COMPILATIONS_CANVAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_PIPELINE_COMPILATIONS_MESH);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_PIPELINE_COMPILATIONS_SURFACE);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_PIPELINE_COMPILATIONS_DRAW);
	BIND_ENUM_VALUE(RenderingSystemEnums::RENDERING_INFO_PIPELINE_COMPILATIONS_SPECIALIZATION);

	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_CANVAS);
	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_MESH);
	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_SURFACE);
	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_DRAW);
	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_SPECIALIZATION);
	BIND_ENUM_VALUE(RenderingSystemEnums::PIPELINE_SOURCE_MAX);

	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_DISABLED);
	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP);
	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP_WIDTH);
	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP_HEIGHT);
	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_COVER);
	BIND_ENUM_VALUE(RenderingSystemEnums::SPLASH_STRETCH_MODE_IGNORE);

	ADD_SIGNAL(MethodInfo("frame_pre_draw"));
	ADD_SIGNAL(MethodInfo("frame_post_draw"));

	ClassRegistry::bind_method(D_METHOD("force_sync"), &RenderingSystem::sync);
	ClassRegistry::bind_method(D_METHOD("force_draw", "swap_buffers", "frame_step"), &RenderingSystem::draw, DEFVAL(true), DEFVAL(0.0));
#ifdef RD_ENABLED
	ClassRegistry::bind_method(D_METHOD("get_rendering_device"), &RenderingSystem::get_rendering_device);
	ClassRegistry::bind_method(D_METHOD("create_local_rendering_device"), &RenderingSystem::create_local_rendering_device);
#endif // RD_ENABLED

	ClassRegistry::bind_method(D_METHOD("is_on_render_thread"), &RenderingSystem::is_on_render_thread);
	ClassRegistry::bind_method(D_METHOD("call_on_render_thread", "callable"), &RenderingSystem::call_on_render_thread);
}

void RenderingSystem::mesh_add_surface_from_mesh_data(RID in_mesh, const Geometry3D::MeshData &in_mesh_data) {
	Vector<Vector3> vertices;
	Vector<Vector3> normals;

	for (const Geometry3D::MeshData::Face &f : in_mesh_data.faces) {
		for (uint32_t j = 2; j < f.indices.size(); j++) {
			vertices.push_back(in_mesh_data.vertices[f.indices[0]]);
			normals.push_back(f.plane.normal);

			vertices.push_back(in_mesh_data.vertices[f.indices[j - 1]]);
			normals.push_back(f.plane.normal);

			vertices.push_back(in_mesh_data.vertices[f.indices[j]]);
			normals.push_back(f.plane.normal);
		}
	}

	Array d;
	d.resize(RenderingSystemEnums::ARRAY_MAX);
	d[RenderingSystemEnums::ARRAY_VERTEX] = vertices;
	d[RenderingSystemEnums::ARRAY_NORMAL] = normals;
	mesh_add_surface_from_arrays(in_mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, d);
}

void RenderingSystem::mesh_add_surface_from_planes(RID in_mesh, const Vector<Plane> &in_planes) {
	Geometry3D::MeshData mdata = Geometry3D::build_convex_mesh(in_planes);
	mesh_add_surface_from_mesh_data(in_mesh, mdata);
}

RID RenderingSystem::instance_create2(RID in_base, RID in_scenario) {
	RID instance = instance_create();
	instance_set_base(instance, in_base);
	instance_set_scenario(instance, in_scenario);
	return instance;
}

bool RenderingSystem::is_render_loop_enabled() const {
	return render_loop_enabled;
}

void RenderingSystem::set_render_loop_enabled(bool in_enabled) {
	render_loop_enabled = in_enabled;
}

RenderingSystem::RenderingSystem() {
	//RETURN_IF(singleton);

	singleton = this;
}

TypedArray<StringName> RenderingSystem::_global_shader_parameter_get_list() const {
	TypedArray<StringName> gsp;
	Vector<StringName> gsp_sn = global_shader_parameter_get_list();
	gsp.resize(gsp_sn.size());
	for (int i = 0; i < gsp_sn.size(); i++) {
		gsp[i] = gsp_sn[i];
	}
	return gsp;
}

void RenderingSystem::init() {
	// These are overrides, even if they are false Orblit will still
	// import the texture formats that the host platform needs.
	// See `const bool can_s3tc_bptc` in the resource importer.
	DEFINE_PROJECT_SETTING_RESTART("rendering/textures/vram_compression/import_s3tc_bptc", false);
	DEFINE_PROJECT_SETTING_RESTART("rendering/textures/vram_compression/import_etc2_astc", false);
	DEFINE_PROJECT_SETTING("rendering/textures/vram_compression/compress_with_gpu", true);
	DEFINE_PROJECT_SETTING("rendering/textures/vram_compression/cache_gpu_compressor", true);

	DEFINE_PROJECT_SETTING("rendering/textures/lossless_compression/force_png", false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/textures/webp_compression/compression_method", PROPERTY_HINT_RANGE, "0,6,1"), 2);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/textures/webp_compression/lossless_compression_factor", PROPERTY_HINT_RANGE, "0,100,1"), 25);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/limits/time/time_rollover_secs", PROPERTY_HINT_RANGE, "1,10000,1,or_greater,suffix:s"), 3600);

	DEFINE_PROJECT_SETTING_RESTART("rendering/lights_and_shadows/use_physical_light_units", false);

	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/contact_shadow/enabled", false);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lights_and_shadows/contact_shadow/shadow_length", PROPERTY_HINT_ENUM, "Short (Fast),Medium (Average),Long (Slow)"), 1);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/lights_and_shadows/contact_shadow/surface_thickness", PROPERTY_HINT_RANGE, "0.001,0.1,0.001"), 0.01);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lights_and_shadows/directional_shadow/size", PROPERTY_HINT_RANGE, "256,16384"), 4096);
	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/size.mobile", 2048);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lights_and_shadows/directional_shadow/soft_shadow_filter_quality", PROPERTY_HINT_ENUM, "Hard (Fastest),Soft Very Low (Faster),Soft Low (Fast),Soft Medium (Average),Soft High (Slow),Soft Ultra (Slowest)"), 2);
	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/soft_shadow_filter_quality.mobile", 0);
	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/16_bits", true);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::BOOL, "rendering/lights_and_shadows/multi_bounce_occlusion/enabled"), false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lights_and_shadows/positional_shadow/soft_shadow_filter_quality", PROPERTY_HINT_ENUM, "Hard (Fastest),Soft Very Low (Faster),Soft Low (Fast),Soft Medium (Average),Soft High (Slow),Soft Ultra (Slowest)"), 2);
	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/positional_shadow/soft_shadow_filter_quality.mobile", 0);
	DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/positional_shadow/atlas_16_bits", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/planar/shadow_atlas/size", PROPERTY_HINT_RANGE, "128,16384"), 2048);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/planar/batching/item_buffer_size", PROPERTY_HINT_RANGE, "128,1048576,1"), 16384);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/planar/batching/uniform_set_cache_size", PROPERTY_HINT_RANGE, "256,1048576,1"), 4096);

	// Number of commands that can be drawn per frame.
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/gl_compatibility/item_buffer_size", PROPERTY_HINT_RANGE, "128,1048576,1"), 16384);

	DEFINE_PROJECT_SETTING("rendering/shader_compiler/shader_cache/enabled", true);
	DEFINE_PROJECT_SETTING("rendering/shader_compiler/shader_cache/compress", true);
	DEFINE_PROJECT_SETTING("rendering/shader_compiler/shader_cache/use_zstd_compression", true);
	DEFINE_PROJECT_SETTING("rendering/shader_compiler/shader_cache/strip_debug", false);
	DEFINE_PROJECT_SETTING("rendering/shader_compiler/shader_cache/strip_debug.release", true);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/reflections/sky_reflections/roughness_layers", PROPERTY_HINT_RANGE, "1,32,1"), 8);
	DEFINE_PROJECT_SETTING_RESTART("rendering/reflections/sky_reflections/texture_array_reflections", true);
	DEFINE_PROJECT_SETTING("rendering/reflections/sky_reflections/texture_array_reflections.mobile", false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/reflections/sky_reflections/ggx_samples", PROPERTY_HINT_RANGE, "0,256,1"), 32);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/reflections/sky_reflections/ggx_samples.mobile", PROPERTY_HINT_RANGE, "0,128,1"), 16);
	DEFINE_PROJECT_SETTING("rendering/reflections/sky_reflections/fast_filter_high_quality", false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/reflections/reflection_atlas/reflection_size", PROPERTY_HINT_RANGE, "4,4096,1"), 256);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/reflections/reflection_atlas/reflection_size.mobile", PROPERTY_HINT_RANGE, "4,2048,1"), 128);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/reflections/reflection_atlas/reflection_count", PROPERTY_HINT_RANGE, "1,256,1"), 64);
	DEFINE_PROJECT_SETTING_RESTART("rendering/reflections/specular_occlusion/enabled", true);

	DEFINE_PROJECT_SETTING("rendering/global_illumination/gi/use_half_resolution", false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/global_illumination/voxel_gi/quality", PROPERTY_HINT_ENUM, "Low (4 Cones - Fast),High (6 Cones - Slow)"), 0);

	DEFINE_PROJECT_SETTING_RESTART("rendering/shading/overrides/force_vertex_shading", false);
	DEFINE_PROJECT_SETTING("rendering/shading/overrides/force_lambert_over_burley", false);
	DEFINE_PROJECT_SETTING("rendering/shading/overrides/force_lambert_over_burley.mobile", true);

	DEFINE_PROJECT_SETTING_RESTART("rendering/driver/depth_prepass/enable", true);
	DEFINE_PROJECT_SETTING_RESTART("rendering/driver/depth_prepass/disable_for_vendors", "PowerVR,Mali,Adreno,Apple");

	DEFINE_PROJECT_SETTING_RESTART("rendering/textures/default_filters/use_nearest_mipmap_filter", false);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/textures/default_filters/anisotropic_filtering_level", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Faster),4× (Fast),8× (Average),16× (Slow)")), 2);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/camera/depth_of_field/depth_of_field_bokeh_shape", PROPERTY_HINT_ENUM, "Box (Fast),Hexagon (Average),Circle (Slowest)"), 1);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/camera/depth_of_field/depth_of_field_bokeh_quality", PROPERTY_HINT_ENUM, "Very Low (Fastest),Low (Fast),Medium (Average),High (Slow)"), 1);
	DEFINE_PROJECT_SETTING("rendering/camera/depth_of_field/depth_of_field_use_jitter", false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/ssao/quality", PROPERTY_HINT_ENUM, "Very Low (Fast),Low (Fast),Medium (Average),High (Slow),Ultra (Custom)"), 2);
	DEFINE_PROJECT_SETTING("rendering/environment/ssao/half_size", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssao/adaptive_target", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), 0.5);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/ssao/blur_passes", PROPERTY_HINT_RANGE, "0,6"), 2);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssao/fadeout_from", PROPERTY_HINT_RANGE, "0.0,512,0.1,or_greater"), 50.0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssao/fadeout_to", PROPERTY_HINT_RANGE, "64,65536,0.1,or_greater"), 300.0);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/ssil/quality", PROPERTY_HINT_ENUM, "Very Low (Fast),Low (Fast),Medium (Average),High (Slow),Ultra (Custom)"), 2);
	DEFINE_PROJECT_SETTING("rendering/environment/ssil/half_size", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssil/adaptive_target", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), 0.5);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/ssil/blur_passes", PROPERTY_HINT_RANGE, "0,6"), 4);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssil/fadeout_from", PROPERTY_HINT_RANGE, "0.0,512,0.1,or_greater"), 50.0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/ssil/fadeout_to", PROPERTY_HINT_RANGE, "64,65536,0.1,or_greater"), 300.0);

	// Move the project setting definitions here so they are available when we init the rendering internals.
	DEFINE_PROJECT_SETTING_BASIC("rendering/viewport/hdr_planar", false);

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/anti_aliasing/quality/msaa_planar", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Average),4× (Slow),8× (Slowest)")), 0);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/anti_aliasing/quality/msaa_spatial", PROPERTY_HINT_ENUM, String::utf8("Disabled (Fastest),2× (Average),4× (Slow),8× (Slowest)")), 0);

	DEFINE_PROJECT_SETTING("rendering/anti_aliasing/screen_space_roughness_limiter/enabled", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/anti_aliasing/screen_space_roughness_limiter/amount", PROPERTY_HINT_RANGE, "0.01,4.0,0.01"), 0.25);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/anti_aliasing/screen_space_roughness_limiter/limit", PROPERTY_HINT_RANGE, "0.01,1.0,0.01"), 0.18);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "rendering/anti_aliasing/quality/smaa_edge_detection_threshold", PROPERTY_HINT_RANGE, "0.01,0.2,0.01"), 0.05);

	DEFINE_PROJECT_SETTING("rendering/anti_aliasing/quality/use_debanding", false);

	{
		String mode_hints;
		String mode_hints_metal;
		{
			Vector<String> mode_hints_arr = { "Nearest (Fastest):5", "Bilinear (Fastest):0", "FSR 1.0 (Fast):1", "FSR 2.2 (Slow):2" };
			mode_hints = String(",").join(mode_hints_arr);

			mode_hints_arr.push_back("MetalFX (Spatial - Fast):3");
			mode_hints_arr.push_back("MetalFX (Temporal - Slow):4");
			mode_hints_metal = String(",").join(mode_hints_arr);
		}

		DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/scaling_spatial/mode", PROPERTY_HINT_ENUM, mode_hints), 0);
		DEFINE_PROJECT_SETTING_NO_VALUE(PropertyInfo(Variant::INT, "rendering/scaling_spatial/mode.ios", PROPERTY_HINT_ENUM, mode_hints_metal), 0);
		DEFINE_PROJECT_SETTING_NO_VALUE(PropertyInfo(Variant::INT, "rendering/scaling_spatial/mode.macos", PROPERTY_HINT_ENUM, mode_hints_metal), 0);
	}
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/scaling_spatial/scale", PROPERTY_HINT_RANGE, "0.1,2.0,0.0001"), 1.0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/scaling_spatial/fsr_sharpness", PROPERTY_HINT_RANGE, "0,2,0.01"), 0.2f);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/textures/default_filters/texture_mipmap_bias", PROPERTY_HINT_RANGE, "-2,2,0.001"), 0.0f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/textures/decals/filter", PROPERTY_HINT_ENUM, "Nearest (Fast),Linear (Fast),Nearest Mipmap (Fast),Linear Mipmap (Fast),Nearest Mipmap Anisotropic (Average),Linear Mipmap Anisotropic (Average)"), RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/textures/light_projectors/filter", PROPERTY_HINT_ENUM, "Nearest (Fast),Linear (Fast),Nearest Mipmap (Fast),Linear Mipmap (Fast),Nearest Mipmap Anisotropic (Average),Linear Mipmap Anisotropic (Average)"), RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/occlusion_culling/occlusion_rays_per_thread", PROPERTY_HINT_RANGE, "1,2048,1,or_greater"), 512);
	DEFINE_PROJECT_SETTING_RESTART("rendering/culling/gpu_multimesh_culling", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/glow/upscale_mode", PROPERTY_HINT_ENUM, "Linear (Fast),Bicubic (Slow)"), 1);
	DEFINE_PROJECT_SETTING("rendering/environment/glow/upscale_mode.mobile", 0);

	DEFINE_PROJECT_SETTING("rendering/environment/screen_space_reflection/half_size", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/subsurface_scattering/subsurface_scattering_quality", PROPERTY_HINT_ENUM, "Disabled (Fastest),Low (Fast),Medium (Average),High (Slow)"), 1);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/subsurface_scattering/subsurface_scattering_scale", PROPERTY_HINT_RANGE, "0.001,1,0.001"), 0.05);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/environment/subsurface_scattering/subsurface_scattering_depth_scale", PROPERTY_HINT_RANGE, "0.001,1,0.001"), 0.01);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/global_shader_variables/buffer_size", PROPERTY_HINT_RANGE, "1024,1048576,1"), 65536);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/lightmapping/probe_capture/update_speed", PROPERTY_HINT_RANGE, "0.001,256,0.001"), 15);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/lightmapping/primitive_meshes/texel_size", PROPERTY_HINT_RANGE, "0.001,100,0.001"), 0.2);
	DEFINE_PROJECT_SETTING("rendering/lightmapping/lightmap_gi/use_bicubic_filter", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/global_illumination/sdfgi/probe_ray_count", PROPERTY_HINT_ENUM, "8 (Fastest),16,32,64,96,128 (Slowest)"), 1);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/global_illumination/sdfgi/frames_to_converge", PROPERTY_HINT_ENUM, "5 (Less Latency but Lower Quality),10,15,20,25,30 (More Latency but Higher Quality)"), 5);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/global_illumination/sdfgi/frames_to_update_lights", PROPERTY_HINT_ENUM, "1 (Slower),2,4,8,16 (Faster)"), 2);

	DEFINE_PROJECT_SETTING_RESTART("rendering/environment/fog/use_legacy_blending", false);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/volumetric_fog/volume_size", PROPERTY_HINT_RANGE, "16,512,1"), 64);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/volumetric_fog/volume_depth", PROPERTY_HINT_RANGE, "16,512,1"), 64);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/environment/volumetric_fog/use_filter", PROPERTY_HINT_ENUM, "No (Faster),Yes (Higher Quality)"), 1);

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/spatial_indexer/update_iterations_per_frame", PROPERTY_HINT_RANGE, "0,1024,1"), 10);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/spatial_indexer/threaded_cull_minimum_instances", PROPERTY_HINT_RANGE, "32,65536,1"), 1000);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/limits/cluster_builder/max_clustered_elements", PROPERTY_HINT_RANGE, "32,8192,1"), 512);

	// OpenGL limits
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/opengl/max_renderable_elements", PROPERTY_HINT_RANGE, "1024,65536,1"), 65536);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/opengl/max_decals", PROPERTY_HINT_RANGE, "2,512,1"), 64);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/opengl/max_renderable_lights", PROPERTY_HINT_RANGE, "2,256,1"), 32);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/limits/opengl/max_lights_per_object", PROPERTY_HINT_RANGE, "2,1024,1"), 8);

#ifndef XR_DISABLED
	DEFINE_PROJECT_SETTING_RESTART_BASIC("xr/shaders/enabled", false);
#endif // XR_DISABLED

	DEFINE_PROJECT_SETTING("debug/shader_language/warnings/enable", true);
	DEFINE_PROJECT_SETTING("debug/shader_language/warnings/treat_warnings_as_errors", false);

#ifdef DEBUG_ENABLED
	for (int i = 0; i < (int)ShaderWarning::WARNING_MAX; i++) {
		DEFINE_PROJECT_SETTING("debug/shader_language/warnings/" + ShaderWarning::get_name_from_code((ShaderWarning::Code)i).to_lower(), true);
	}
#endif
}

RenderingSystem::~RenderingSystem() {
	singleton = nullptr;
}
