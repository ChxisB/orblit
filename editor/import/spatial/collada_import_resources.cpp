/**************************************************************************/
/*  collada_import_resources.cpp                                          */

#include "editor/import/spatial/collada_import.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/path_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

using CurveSource = Collada::CurveData::Source;

struct CurveSources {
	const CurveSource *positions = nullptr;
	const CurveSource *in_tangents = nullptr;
	const CurveSource *out_tangents = nullptr;
	const CurveSource *tilts = nullptr; // Optional.
};

Error find_curve_sources(const Collada::CurveData &cd, CurveSources &r_sources) {
	const CurveSource *interpolations = nullptr;
	const struct {
		const char *semantic;
		int stride;
		const CurveSource *&source;
	} required[] = {
		{ "POSITION", 3, r_sources.positions },
		{ "IN_TANGENT", 3, r_sources.in_tangents },
		{ "OUT_TANGENT", 3, r_sources.out_tangents },
		{ "INTERPOLATION", 1, interpolations },
	};
	for (const auto &wanted : required) {
		RETURN_VALUE_IF(!cd.control_vertices.has(wanted.semantic), ERR_INVALID_DATA);
	}
	for (const auto &wanted : required) {
		wanted.source = cd.sources.getptr(cd.control_vertices[wanted.semantic]);
		RETURN_VALUE_IF_NULL(wanted.source, ERR_INVALID_DATA);
		RETURN_VALUE_IF(wanted.source->stride != wanted.stride, ERR_INVALID_DATA);
	}
	if (const String *tilt = cd.control_vertices.getptr("TILT")) {
		r_sources.tilts = cd.sources.getptr(*tilt);
	}
	return OK;
}

} // namespace

// The vector of a curve point, in the engine's axes and units.
Vector3 ColladaImport::_curve_vector(const Collada::CurveData::Source &in_source, int in_point) const {
	const float *values = in_source.array.ptr() + in_point * 3;
	Vector3 vector(values[0], values[1], values[2]);
	if (collada_is_z_up(collada)) {
		vector = collada_z_up_to_y_up(vector);
	}
	return vector * collada.state.unit_scale;
}

Error ColladaImport::_build_curve(const Collada::CurveData &cd, Ref<Curve3D> &r_curve) const {
	CurveSources sources;
	RETURN_IF_ERROR(find_curve_sources(cd, sources));
	const int points = sources.positions->array.size() / 3;
	RETURN_VALUE_IF(sources.in_tangents->array.size() < points * 3 || sources.out_tangents->array.size() < points * 3, ERR_INVALID_DATA);

	r_curve.instantiate();
	for (int i = 0; i < points; i++) {
		const Vector3 position = _curve_vector(*sources.positions, i);
		// The file's tangents are points. The curve wants them relative to their point.
		r_curve->add_point(position, _curve_vector(*sources.in_tangents, i) - position, _curve_vector(*sources.out_tangents, i) - position);
		if (sources.tilts && i < sources.tilts->array.size()) {
			r_curve->set_point_tilt(i, sources.tilts->array[i]);
		}
	}
	// A closed curve ends on a copy of its first point.
	if (cd.closed && points > 1) {
		r_curve->add_point(r_curve->get_point_position(0), r_curve->get_point_in(0), r_curve->get_point_out(0), -1);
	}
	return OK;
}

Error ColladaImport::_fill_path(Path3D &in_path, const String &in_source) {
	if (!curve_cache.has(in_source)) {
		Ref<Curve3D> curve;
		RETURN_IF_ERROR(_build_curve(collada.state.curve_data_map[in_source], curve));
		curve_cache[in_source] = curve;
	}
	in_path.set_curve(curve_cache[in_source]);
	return OK;
}

Error ColladaImport::_bind_skin(const Collada::NodeGeometry &in_node, ImporterMeshInstance3D &in_instance, ColladaMeshRequest &r_request) {
	const Vector<String> &skeletons = in_node.skeletons;
	RETURN_VALUE_IF(skeletons.is_empty(), ERR_INVALID_DATA);
	const String &skname = skeletons[0];
	RETURN_VALUE_IF(!node_map.has(skname), ERR_INVALID_DATA);
	Skeleton3D *sk = Object::cast_to<Skeleton3D>(node_map[skname].node);
	RETURN_VALUE_IF_NULL(sk, ERR_INVALID_DATA);
	RETURN_VALUE_IF(!skeleton_bone_map.has(sk), ERR_INVALID_DATA);
	const HashMap<String, int> &bone_remap_map = skeleton_bone_map[sk];

	// The instance's transform goes into the vertices, which then follow the bones alone.
	r_request.xform = collada.fix_transform(in_node.default_transform);
	in_instance.set_transform(Transform3D());

	const Collada::SkinControllerData *skin = r_request.skin;
	RETURN_VALUE_IF(!skin->weights.sources.has("JOINT"), ERR_INVALID_DATA);
	const String joint_id = skin->weights.sources["JOINT"].source;
	RETURN_VALUE_IF(!skin->sources.has(joint_id), ERR_INVALID_DATA);
	for (const String &str : skin->sources[joint_id].sarray) {
		RETURN_VALUE_IF(!bone_remap_map.has(str), ERR_INVALID_DATA);
		r_request.bone_remap.push_back(bone_remap_map[str]);
	}
	return OK;
}

// Builds one mesh per morph target. A target the file does not define drops them all.
Error ColladaImport::_build_morph_meshes(const Collada::MorphControllerData &in_morph, ColladaMeshRequest &r_request) {
	const Collada::MorphControllerData::Source *targets = in_morph.sources.getptr(in_morph.targets["MORPH_TARGET"]);
	if (!targets) {
		return OK;
	}
	ColladaMeshRequest request = r_request;
	request.morph = nullptr;

	Vector<Ref<ImporterMesh>> meshes;
	bool complete = true;
	for (const String &id : targets->sarray) {
		if (!collada.state.mesh_data_map.has(id)) {
			complete = false;
			continue;
		}
		request.data = &collada.state.mesh_data_map[id];
		Ref<ImporterMesh> mesh;
		mesh.instantiate();
		mesh->set_name(request.data->name);
		const Error err = _create_mesh_surfaces(request, mesh);
		RETURN_VALUE_IF(err, err);
		meshes.push_back(mesh);
	}
	if (complete) {
		r_request.morph_meshes = meshes;
	}
	return OK;
}

// Follows a controller instance to the mesh it deforms: a skin, a morph, or a skin over a morph.
Error ColladaImport::_follow_controllers(const Collada::NodeGeometry &in_node, ImporterMeshInstance3D &in_instance, ColladaMeshRequest &r_request, String &r_mesh_id) {
	String ngsource = in_node.source; // Emptied once a controller accounts for it.

	if (collada.state.skin_controller_data_map.has(ngsource)) {
		r_request.skin = &collada.state.skin_controller_data_map[ngsource];
		RETURN_IF_ERROR(_bind_skin(in_node, in_instance, r_request));
		r_mesh_id = r_request.skin->base;
		ngsource = collada.state.morph_controller_data_map.has(r_mesh_id) ? r_mesh_id : String();
	}

	if (collada.state.morph_controller_data_map.has(ngsource)) {
		const Collada::MorphControllerData &morph = collada.state.morph_controller_data_map[ngsource];
		r_request.morph = &morph;
		r_mesh_id = morph.mesh;
		if (morph.targets.has("MORPH_TARGET")) {
			RETURN_IF_ERROR(_build_morph_meshes(morph, r_request));
			ngsource = "";
		}
	}

	RETURN_VALUE_IF_MSG(!ngsource.is_empty(), ERR_INVALID_DATA, "Controller instance source '" + ngsource + "' is neither skin or morph!");
	return OK;
}

// Instances of the same geometry share one mesh. `r_mesh` stays null for one that is not there.
Error ColladaImport::_find_or_build_mesh(const String &meshid, ColladaMeshRequest &r_request, Ref<ImporterMesh> &r_mesh) {
	if (const Ref<ImporterMesh> *cached = mesh_cache.getptr(meshid)) {
		r_mesh = *cached;
		return OK;
	}
	if (!collada.state.mesh_data_map.has(meshid)) {
		PRINT_WARNING("Collada: Will not import geometry: " + meshid);
		return OK;
	}
	r_request.data = &collada.state.mesh_data_map[meshid];
	r_mesh.instantiate();
	const String name = r_request.data->name;
	r_mesh->set_name(_take_unique_name(mesh_unique_names, name.is_empty() ? String("Mesh") : name));
	const Error err = _create_mesh_surfaces(r_request, r_mesh);
	RETURN_VALUE_IF_MSG(err, err, "Cannot create mesh surface.");
	mesh_cache[meshid] = r_mesh;
	return OK;
}

void ColladaImport::_set_instance_materials(ImporterMeshInstance3D &in_instance, const Collada::NodeGeometry &in_node, const Collada::MeshData &in_data) {
	for (int i = 0; i < in_data.primitives.size(); i++) {
		const String &symbol = in_data.primitives[i].material;
		const Ref<Material> material = _bound_material(symbol, in_node.material_map);
		if (in_node.material_map.has(symbol)) {
			in_instance.set_surface_material(i, material);
		}
	}
}

Error ColladaImport::_fill_mesh_instance(ImporterMeshInstance3D &in_instance, const Collada::NodeGeometry &in_node, bool in_use_compression) {
	ColladaMeshRequest request;
	request.materials = &in_node.material_map;
	String meshid = in_node.source;
	if (in_node.controller) {
		RETURN_IF_ERROR(_follow_controllers(in_node, in_instance, request, meshid));
	}
	request.optimize = request.morph_meshes.is_empty();
	request.compress = in_use_compression;
	request.keep_materials = use_mesh_builtin_materials;

	Ref<ImporterMesh> mesh;
	RETURN_IF_ERROR(_find_or_build_mesh(meshid, request, mesh));
	if (mesh.is_null()) {
		return OK;
	}
	in_instance.set_mesh(mesh);
	if (!use_mesh_builtin_materials) {
		_set_instance_materials(in_instance, in_node, collada.state.mesh_data_map[meshid]);
	}
	return OK;
}

Error ColladaImport::_create_resources(Collada::Node *in_node_arg, bool in_use_compression) {
	if (in_node_arg->type == Collada::Node::TYPE_GEOMETRY && node_map.has(in_node_arg->id)) {
		Entity3D *node = node_map[in_node_arg->id].node;
		const Collada::NodeGeometry &geometry = *static_cast<const Collada::NodeGeometry *>(in_node_arg);
		if (Path3D *path = Object::cast_to<Path3D>(node)) {
			RETURN_IF_ERROR(_fill_path(*path, geometry.source));
		}
		if (ImporterMeshInstance3D *instance = Object::cast_to<ImporterMeshInstance3D>(node)) {
			RETURN_IF_ERROR(_fill_mesh_instance(*instance, geometry, in_use_compression));
		}
	}

	for (Collada::Node *child : in_node_arg->children) {
		RETURN_IF_ERROR(_create_resources(child, in_use_compression));
	}
	return OK;
}
