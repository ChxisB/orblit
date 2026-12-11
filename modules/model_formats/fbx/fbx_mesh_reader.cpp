/**************************************************************************/
/*  fbx_mesh_reader.cpp                                                   */

#include "fbx_convert.h"
#include "fbx_document.h"
#include "fbx_math.h"
#include "fbx_names.h"

#include "scene/resources/material.h"
#include "scene/resources/surface_tool.h"

#include "modules/model_formats/gltf/structures/gltf_mesh.h"

// One surface to build: the faces of one size in one material part.
struct FBXDocument::SurfaceRequest {
	const ufbx_mesh &mesh;
	Mesh::PrimitiveType primitive;
	uint32_t part_index;
	// The file's index behind every corner, in drawing order.
	Vector<uint32_t> corners;
};

namespace {

// A mesh part holds faces of three sizes and each size draws differently.
struct FaceKind {
	Mesh::PrimitiveType primitive;
	size_t ufbx_mesh_part::*face_count;
	uint32_t corners;
};

const FaceKind FACE_KINDS[] = {
	{ Mesh::PRIMITIVE_TRIANGLES, &ufbx_mesh_part::num_triangles, 3 },
	{ Mesh::PRIMITIVE_POINTS, &ufbx_mesh_part::num_point_faces, 1 },
	{ Mesh::PRIMITIVE_LINES, &ufbx_mesh_part::num_line_faces, 2 },
};

// Fills r_corners with the faces that belong to this kind and returns how many
// entries it wrote.
uint32_t collect_corners(const ufbx_mesh &in_mesh, const ufbx_mesh_part &in_part, const FaceKind &in_kind, Vector<uint32_t> &r_corners) {
	const bool triangulate = in_kind.primitive == Mesh::PRIMITIVE_TRIANGLES;
	uint32_t filled = 0;
	for (uint32_t face_index : in_part.face_indices) {
		const ufbx_face face = in_mesh.faces[face_index];
		if (triangulate && face.num_indices >= 3) {
			uint32_t *target = r_corners.ptrw() + filled;
			const uint32_t triangles = ufbx_triangulate_face(target, r_corners.size() - filled, &in_mesh, face);
			// The file winds counter clockwise and the engine clockwise.
			for (uint32_t i = 0; i < triangles; i++) {
				SWAP(target[i * 3], target[i * 3 + 2]);
			}
			filled += triangles * 3;
		} else if (face.num_indices == in_kind.corners) {
			for (uint32_t i = 0; i < in_kind.corners; i++) {
				r_corners.write[filled++] = face.index_begin + i;
			}
		}
	}
	return filled;
}

// One value per corner of the surface, converted to the engine's type.
template <typename Out, typename Attribute, typename Value>
Vector<Out> gather_corners(const Attribute &in_attribute, const Vector<uint32_t> &in_corners, Out (*in_convert)(const Value &)) {
	Vector<Out> values;
	values.resize(in_corners.size());
	Out *write = values.ptrw();
	for (int i = 0; i < in_corners.size(); i++) {
		write[i] = in_convert(in_attribute[in_corners[i]]);
	}
	return values;
}

// Empty when the mesh has no UV set of that number.
Vector<Vector2> read_uv_set(const ufbx_mesh &in_mesh, size_t in_set, const Vector<uint32_t> &in_corners) {
	if (in_set >= in_mesh.uv_sets.count || !in_mesh.uv_sets[in_set].vertex_uv.exists) {
		return Vector<Vector2>();
	}
	Vector<Vector2> uvs = gather_corners(in_mesh.uv_sets[in_set].vertex_uv, in_corners, FBXConvert::to_vector2);
	FBXMath::flip_uvs(uvs);
	return uvs;
}

void read_uvs(const ufbx_mesh &in_mesh, const Vector<uint32_t> &in_corners, Array &r_arrays) {
	if (in_mesh.vertex_uv.exists) {
		Vector<Vector2> uvs = gather_corners(in_mesh.vertex_uv, in_corners, FBXConvert::to_vector2);
		FBXMath::flip_uvs(uvs);
		r_arrays[Mesh::ARRAY_TEX_UV] = uvs;
	}
	const Vector<Vector2> second = read_uv_set(in_mesh, 1, in_corners);
	if (!second.is_empty()) {
		r_arrays[Mesh::ARRAY_TEX_UV2] = second;
	}
}

// UV sets past the second travel two to a channel in CUSTOM0 to CUSTOM2.
void read_extra_uvs(const ufbx_mesh &in_mesh, const Vector<uint32_t> &in_corners, Array &r_arrays, uint32_t &r_flags) {
	for (int slot = 0; slot < 3; slot++) {
		const Vector<Vector2> first = read_uv_set(in_mesh, 2 + slot * 2, in_corners);
		const Vector<Vector2> second = read_uv_set(in_mesh, 3 + slot * 2, in_corners);
		if (first.is_empty() && second.is_empty()) {
			return;
		}
		r_arrays[Mesh::ARRAY_CUSTOM0 + slot] = FBXMath::pack_uv_pair(first, second, in_corners.size());
		const uint32_t format = second.is_empty() ? Mesh::ARRAY_CUSTOM_RG_FLOAT : Mesh::ARRAY_CUSTOM_RGBA_FLOAT;
		r_flags |= format << (Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT + slot * Mesh::ARRAY_FORMAT_CUSTOM_BITS);
	}
}

// xyz per corner, with w set to the handedness the file's bitangents give.
Vector<float> read_tangents(const ufbx_mesh &in_mesh, const Vector<uint32_t> &in_corners, const Vector<Vector3> &in_normals) {
	Vector<float> tangents;
	tangents.resize(in_corners.size() * 4);
	float *write = tangents.ptrw();
	for (int i = 0; i < in_corners.size(); i++, write += 4) {
		const Vector3 tangent = FBXConvert::to_vector3(in_mesh.vertex_tangent[in_corners[i]]);
		write[0] = tangent.x;
		write[1] = tangent.y;
		write[2] = tangent.z;
		write[3] = 1.0f;
		if (in_mesh.vertex_bitangent.exists) {
			const Vector3 bitangent = FBXConvert::to_vector3(in_mesh.vertex_bitangent[in_corners[i]]);
			write[3] = FBXMath::bitangent_sign(in_normals[i], tangent, bitangent);
		}
	}
	return tangents;
}

// Blend shapes move vertices by their index in the file, and merging equal
// positions would lose it. The index rides in the position until the surface
// has been indexed.
Vector<Vector3> mark_vertices(const ufbx_mesh &in_mesh, const Vector<uint32_t> &in_corners) {
	Vector<Vector3> marks;
	marks.resize(in_corners.size());
	Vector3 *write = marks.ptrw();
	for (int i = 0; i < in_corners.size(); i++) {
		write[i] = FBXMath::pack_vertex_index(in_mesh.vertex_indices[in_corners[i]]);
	}
	return marks;
}

void unmark_vertices(const ufbx_mesh &in_mesh, Array &r_arrays) {
	Vector<Vector3> positions = r_arrays[Mesh::ARRAY_VERTEX];
	Vector3 *write = positions.ptrw();
	for (int i = 0; i < positions.size(); i++) {
		write[i] = FBXConvert::to_vector3(in_mesh.vertices[FBXMath::unpack_vertex_index(write[i])]);
	}
	r_arrays[Mesh::ARRAY_VERTEX] = positions;
}

Array read_surface_arrays(const ufbx_mesh &in_mesh, const Vector<uint32_t> &in_corners, uint32_t &r_flags) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	if (in_mesh.blend_deformers.count > 0) {
		arrays[Mesh::ARRAY_VERTEX] = mark_vertices(in_mesh, in_corners);
	} else {
		arrays[Mesh::ARRAY_VERTEX] = gather_corners(in_mesh.vertex_position, in_corners, FBXConvert::to_vector3);
	}
	// The loader generates normals for files that have none.
	const Vector<Vector3> normals = gather_corners(in_mesh.vertex_normal, in_corners, FBXConvert::to_vector3);
	arrays[Mesh::ARRAY_NORMAL] = normals;
	if (in_mesh.vertex_tangent.exists) {
		arrays[Mesh::ARRAY_TANGENT] = read_tangents(in_mesh, in_corners, normals);
	}
	read_uvs(in_mesh, in_corners, arrays);
	read_extra_uvs(in_mesh, in_corners, arrays, r_flags);
	if (in_mesh.vertex_color.exists) {
		arrays[Mesh::ARRAY_COLOR] = gather_corners(in_mesh.vertex_color, in_corners, FBXConvert::to_color);
	}
	return arrays;
}

// Adds up to four or eight bone weights per corner and returns which.
int32_t write_skin_weights(const ufbx_mesh &in_mesh, const ufbx_skin_deformer &in_skin, const Vector<uint32_t> &in_corners, Array &r_arrays) {
	const int32_t slots = in_skin.max_weights_per_vertex > 4 ? 8 : 4;
	Vector<int32_t> bones;
	Vector<float> weights;
	bones.resize(in_corners.size() * slots);
	weights.resize(in_corners.size() * slots);
	int32_t *corner_bones = bones.ptrw();
	float *corner_weights = weights.ptrw();
	for (int c = 0; c < in_corners.size(); c++, corner_bones += slots, corner_weights += slots) {
		const ufbx_skin_vertex vertex = in_skin.vertices[in_mesh.vertex_indices[in_corners[c]]];
		const int32_t used = MIN(int32_t(vertex.num_weights), slots);
		for (int32_t i = 0; i < used; i++) {
			const ufbx_skin_weight weight = in_skin.weights[vertex.weight_begin + i];
			corner_bones[i] = int(weight.cluster_index);
			corner_weights[i] = float(weight.weight);
		}
		FBXMath::normalize_weights(corner_weights, corner_bones, used, slots);
	}
	r_arrays[Mesh::ARRAY_BONES] = bones;
	r_arrays[Mesh::ARRAY_WEIGHTS] = weights;
	return slots;
}

struct SurfacePasses {
	SurfaceTool::SkinWeightCount weights = SurfaceTool::SKIN_4_WEIGHTS;
	bool index = false;
	bool tangents = false;
	bool split = false;
};

Array run_surface_passes(const Array &in_arrays, const SurfacePasses &in_passes) {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->create_from_triangle_arrays(in_arrays);
	tool->set_skin_weight_count(in_passes.weights);
	if (in_passes.index) {
		tool->index();
	}
	if (in_passes.tangents) {
		tool->generate_tangents(in_passes.split);
	}
	return tool->commit_to_arrays();
}

// Channels without a keyframe have no shape to show.
LocalVector<const ufbx_blend_channel *> keyed_channels(const ufbx_mesh &in_mesh) {
	LocalVector<const ufbx_blend_channel *> channels;
	for (const ufbx_blend_deformer *deformer : in_mesh.blend_deformers) {
		for (const ufbx_blend_channel *channel : deformer->channels) {
			if (channel->keyframes.count > 0) {
				channels.push_back(channel);
			}
		}
	}
	return channels;
}

// Names the mesh's blend shapes and records which file channel drives each, for
// the animation tracks.
void declare_blend_shapes(const ufbx_mesh &in_mesh, const Ref<ImporterMesh> &in_import_mesh, Vector<float> &r_weights, Vector<int> &r_channels) {
	for (const ufbx_blend_channel *channel : keyed_channels(in_mesh)) {
		const String name = channel->name.length > 0 ? FBXConvert::to_string(channel->name) : String("morph_") + itos(r_channels.size());
		in_import_mesh->add_blend_shape(name);
		r_weights.push_back(float(channel->weight));
		r_channels.push_back(int(channel->typed_id));
	}
}

void move_to_shape(const ufbx_mesh &in_mesh, const ufbx_blend_shape &in_shape, Vector<Vector3> &r_marks, Vector<Vector3> &r_normals) {
	Vector3 *positions = r_marks.ptrw();
	Vector3 *normals = r_normals.ptrw();
	for (int i = 0; i < r_marks.size(); i++) {
		const uint32_t vertex = FBXMath::unpack_vertex_index(positions[i]);
		const uint32_t offset = ufbx_get_blend_shape_offset_index(&in_shape, vertex);
		positions[i] = FBXConvert::to_vector3(in_mesh.vertices[vertex]);
		if (offset == UFBX_NO_INDEX) {
			continue;
		}
		if (offset < in_shape.position_offsets.count) {
			positions[i] += FBXConvert::to_vector3(in_shape.position_offsets[offset]);
		}
		if (offset < in_shape.normal_offsets.count) {
			normals[i] = (normals[i].normalized() + FBXConvert::to_vector3(in_shape.normal_offsets[offset])).normalized();
		}
	}
}

// The indexed surface as one blend channel leaves it, holding only the arrays
// a blend shape may have. The last keyframe is the full shape.
Array shape_arrays(const ufbx_mesh &in_mesh, const ufbx_blend_channel &in_channel, const Array &in_base, const SurfacePasses &in_passes) {
	Array arrays = in_base.duplicate();
	Vector<Vector3> positions = in_base[Mesh::ARRAY_VERTEX];
	Vector<Vector3> normals = in_base[Mesh::ARRAY_NORMAL];
	move_to_shape(in_mesh, *in_channel.keyframes[in_channel.keyframes.count - 1].shape, positions, normals);
	arrays[Mesh::ARRAY_VERTEX] = positions;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays = run_surface_passes(arrays, in_passes);
	for (int i = 0; i < Mesh::ARRAY_MAX; i++) {
		if (!(Mesh::ARRAY_FORMAT_BLEND_SHAPE_MASK & (static_cast<int64_t>(1) << i))) {
			arrays[i] = Variant();
		}
	}
	return arrays;
}

// The node that shows each mesh, or -1. The last node wins.
LocalVector<GLTFNodeIndex> mesh_owners(const Vector<Ref<GLTFNode>> &in_nodes, size_t in_mesh_count) {
	LocalVector<GLTFNodeIndex> owners;
	owners.resize(in_mesh_count);
	for (GLTFNodeIndex &owner : owners) {
		owner = -1;
	}
	for (int i = 0; i < in_nodes.size(); i++) {
		const GLTFMeshIndex mesh = in_nodes[i]->get_mesh();
		if (mesh >= 0 && size_t(mesh) < owners.size()) {
			owners[mesh] = i;
		}
	}
	return owners;
}

} // namespace

// Also tags every node that shows the mesh with the skin its surfaces use.
const ufbx_skin_deformer *FBXDocument::_bind_mesh_skin(Ref<FBXState> in_state_arg, const ufbx_mesh &in_mesh) {
	for (const ufbx_skin_deformer *skin : in_mesh.skin_deformers) {
		const GLTFSkinIndex skin_i = in_state_arg->original_skin_indices[skin->typed_id];
		if (skin_i < 0) {
			continue;
		}
		for (const ufbx_node *node : in_mesh.instances) {
			in_state_arg->nodes[node->typed_id]->skin = skin_i;
		}
		return skin;
	}
	return nullptr;
}

// The part's material from the file, or a plain one when it has none.
Error FBXDocument::_surface_material(Ref<FBXState> in_state_arg, const SurfaceRequest &in_request, Ref<Material> &r_material) {
	const ufbx_mesh &mesh = in_request.mesh;
	const ufbx_material *file_material = in_request.part_index < mesh.materials.count ? mesh.materials[in_request.part_index] : nullptr;
	if (!file_material) {
		Ref<StandardMaterial3D> plain;
		plain.instantiate();
		if (mesh.vertex_color.exists) {
			plain->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		}
		r_material = plain;
		return OK;
	}
	const int material = int(file_material->typed_id);
	RETURN_VALUE_IF_BAD_INDEX(material, in_state_arg->materials.size(), ERR_FILE_CORRUPT);
	Ref<Material> mat3d = in_state_arg->materials[material];
	RETURN_VALUE_IF(mat3d.is_null(), ERR_FILE_CORRUPT);
	// The material is shared, so every surface that uses it takes vertex colors.
	Ref<BaseMaterial3D> base_material = mat3d;
	if (mesh.vertex_color.exists && base_material.is_valid()) {
		base_material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	}
	r_material = mat3d;
	return OK;
}

Error FBXDocument::_add_surface(Ref<FBXState> in_state_arg, const Ref<ImporterMesh> &in_import_mesh, const SurfaceRequest &in_request) {
	const ufbx_mesh &mesh = in_request.mesh;
	const bool use_blend_shapes = mesh.blend_deformers.count > 0;
	uint32_t flags = 0;
	Array arrays = read_surface_arrays(mesh, in_request.corners, flags);

	SurfacePasses passes;
	const ufbx_skin_deformer *skin = _bind_mesh_skin(in_state_arg, mesh);
	if (skin && write_skin_weights(mesh, *skin, in_request.corners, arrays) == 8) {
		passes.weights = SurfaceTool::SKIN_8_WEIGHTS;
		flags |= Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	}
	passes.index = true;
	passes.tangents = in_request.primitive == Mesh::PRIMITIVE_TRIANGLES && !arrays[Mesh::ARRAY_TANGENT] && arrays[Mesh::ARRAY_TEX_UV] && arrays[Mesh::ARRAY_NORMAL];
	passes.split = !use_blend_shapes;
	arrays = run_surface_passes(arrays, passes);

	Array morphs;
	if (use_blend_shapes) {
		print_verbose("FBX: Mesh has targets");
		in_import_mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_NORMALIZED);
		// A shape must keep the vertex order of the surface it moves.
		passes.index = false;
		passes.split = false;
		for (const ufbx_blend_channel *channel : keyed_channels(mesh)) {
			const int size = Vector<Vector3>(arrays[Mesh::ARRAY_VERTEX]).size();
			RETURN_VALUE_IF(size == 0, ERR_PARSE_ERROR);
			morphs.push_back(shape_arrays(mesh, *channel, arrays, passes));
		}
		unmark_vertices(mesh, arrays);
	}

	Ref<Material> mat;
	String mat_name;
	if (!in_state_arg->discard_meshes_and_materials) {
		const Error err = _surface_material(in_state_arg, in_request, mat);
		if (err != OK) {
			return err;
		}
		RETURN_VALUE_IF(mat.is_null(), ERR_FILE_CORRUPT);
		mat_name = mat->get_name();
	}
	in_import_mesh->add_surface(in_request.primitive, arrays, morphs, Dictionary(), mat, mat_name, flags);
	return OK;
}

Error FBXDocument::_read_mesh(Ref<FBXState> in_state_arg, const ufbx_mesh &in_mesh, GLTFNodeIndex in_owner) {
	Ref<ImporterMesh> import_mesh;
	import_mesh.instantiate();
	String mesh_name = "mesh";
	String original_name;
	if (in_mesh.name.length > 0) {
		mesh_name = FBXConvert::to_string(in_mesh.name);
		original_name = mesh_name;
	} else if (in_mesh.typed_id < (unsigned)in_state_arg->nodes.size() && in_owner != -1) {
		// An unnamed mesh takes the name of the node that shows it.
		mesh_name = in_state_arg->nodes[in_owner]->get_name();
		original_name = in_state_arg->nodes[in_owner]->get_original_name();
	}
	import_mesh->set_name(FBXNames::claim_entity_name(in_state_arg->unique_mesh_names, mesh_name));

	Vector<float> blend_weights;
	Vector<int> blend_channels;
	if (in_mesh.blend_deformers.count > 0) {
		print_verbose("FBX: Mesh has targets");
		import_mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_NORMALIZED);
		declare_blend_shapes(in_mesh, import_mesh, blend_weights, blend_channels);
	}

	for (const ufbx_mesh_part &part : in_mesh.material_parts) {
		for (const FaceKind &kind : FACE_KINDS) {
			const uint32_t num_indices = part.*kind.face_count * kind.corners;
			if (num_indices == 0) {
				continue;
			}
			Vector<uint32_t> indices;
			indices.resize(num_indices);
			const uint32_t offset = collect_corners(in_mesh, part, kind, indices);
			CONTINUE_IF((uint64_t)offset != (uint64_t)indices.size());

			const Error err = _add_surface(in_state_arg, import_mesh, { in_mesh, kind.primitive, part.index, indices });
			if (err != OK) {
				return err;
			}
		}
	}

	Ref<GLTFMesh> mesh;
	mesh.instantiate();
	Dictionary additional_data;
	additional_data["blend_channels"] = blend_channels;
	mesh->set_additional_data("ORBLIT_mesh_blend_channels", additional_data);
	mesh->set_blend_weights(blend_weights);
	mesh->set_mesh(import_mesh);
	mesh->set_name(import_mesh->get_name());
	mesh->set_original_name(original_name);
	in_state_arg->meshes.push_back(mesh);
	return OK;
}

Error FBXDocument::_parse_meshes(Ref<FBXState> in_state_arg) {
	ufbx_scene *fbx_scene = in_state_arg->scene.get();
	const LocalVector<GLTFNodeIndex> owners = mesh_owners(in_state_arg->nodes, fbx_scene->meshes.count);
	for (const ufbx_mesh *fbx_mesh : fbx_scene->meshes) {
		print_verbose("FBX: Parsing mesh: " + itos(int64_t(fbx_mesh->typed_id)));
		const Error err = _read_mesh(in_state_arg, *fbx_mesh, owners[fbx_mesh->typed_id]);
		if (err != OK) {
			return err;
		}
	}
	print_verbose("FBX: Total meshes: " + itos(in_state_arg->meshes.size()));
	return OK;
}
