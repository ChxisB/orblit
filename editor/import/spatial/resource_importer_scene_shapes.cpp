/**************************************************************************/
/*  resource_importer_scene_shapes.cpp                                    */

#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/spatial/physics/collision_shape_spatial.h"

namespace {

using SceneImportRules::ShapeKind;

float shapes_read_float(const ResourceImporterScene::OptionLookup &in_options, const StringName &in_key, float in_fallback) {
	return in_options.contains(in_key) ? in_options.value(in_key).operator float() : in_fallback;
}

ShapeKind shapes_get_kind(const ResourceImporterScene::OptionLookup &in_options) {
	const StringName &shape_key = CACHED_NAME("physics/shape_type");
	const StringName &body_key = CACHED_NAME("physics/body_type");
	const bool has_shape = in_options.contains(shape_key);
	const bool has_body = in_options.contains(body_key);
	const int shape = has_shape ? in_options.value(shape_key).operator int() : 0;
	const int body = has_body ? in_options.value(body_key).operator int() : 0;
	return SceneImportRules::resolve_shape_kind(has_shape ? &shape : nullptr, has_body ? &body : nullptr);
}

Vector<Ref<Shape3D>> shapes_single(const Ref<Shape3D> &in_shape) {
	Vector<Ref<Shape3D>> list;
	list.push_back(in_shape);
	return list;
}

// Runs the setter for every key that the options hold.
template <typename F>
void shapes_read_key(const ResourceImporterScene::OptionLookup &in_options, const char *in_key, const F &in_apply) {
	const StringName key(in_key);
	if (in_options.contains(key)) {
		in_apply(in_options.value(key));
	}
}

void shapes_apply_advanced(const ResourceImporterScene::OptionLookup &in_options, const Ref<MeshConvexDecompositionSettings> &in_settings) {
	MeshConvexDecompositionSettings &out = **in_settings;
	shapes_read_key(in_options, "decomposition/max_concavity", [&](const Variant &v) { out.set_max_concavity(v); });
	shapes_read_key(in_options, "decomposition/symmetry_planes_clipping_bias", [&](const Variant &v) { out.set_symmetry_planes_clipping_bias(v); });
	shapes_read_key(in_options, "decomposition/revolution_axes_clipping_bias", [&](const Variant &v) { out.set_revolution_axes_clipping_bias(v); });
	shapes_read_key(in_options, "decomposition/min_volume_per_convex_hull", [&](const Variant &v) { out.set_min_volume_per_convex_hull(v); });
	shapes_read_key(in_options, "decomposition/resolution", [&](const Variant &v) { out.set_resolution(v); });
	shapes_read_key(in_options, "decomposition/max_num_vertices_per_convex_hull", [&](const Variant &v) { out.set_max_num_vertices_per_convex_hull(v); });
	shapes_read_key(in_options, "decomposition/plane_downsampling", [&](const Variant &v) { out.set_plane_downsampling(v); });
	shapes_read_key(in_options, "decomposition/convexhull_downsampling", [&](const Variant &v) { out.set_convex_hull_downsampling(v); });
	shapes_read_key(in_options, "decomposition/normalize_mesh", [&](const Variant &v) { out.set_normalize_mesh(v); });
	shapes_read_key(in_options, "decomposition/mode", [&](const Variant &v) { out.set_mode((MeshConvexDecompositionSettings::Mode)v.operator int()); });
	shapes_read_key(in_options, "decomposition/convexhull_approximation", [&](const Variant &v) { out.set_convex_hull_approximation(v); });
	shapes_read_key(in_options, "decomposition/max_convex_hulls", [&](const Variant &v) { out.set_max_convex_hulls(MAX(1, (int)v)); });
	shapes_read_key(in_options, "decomposition/project_hull_vertices", [&](const Variant &v) { out.set_project_hull_vertices(v); });
}

// The precision slider runs from 1 to 10 and moves every limit between its coarse and fine value.
void shapes_apply_precision(const ResourceImporterScene::OptionLookup &in_options, const Ref<MeshConvexDecompositionSettings> &in_settings) {
	int level = 5;
	shapes_read_key(in_options, "decomposition/precision", [&](const Variant &v) { level = v; });
	const real_t precision = real_t(level - 1) / 9.0;

	const real_t concavity = Math::lerp(real_t(1.0), real_t(0.001), precision);
	const real_t hull_volume = Math::lerp(real_t(0.01), real_t(0.0001), precision);
	const int resolution = Math::lerp(10'000, 100'000, precision);
	const int hull_vertices = Math::lerp(32, 64, precision);
	const int plane_downsampling = Math::lerp(3, 16, precision);
	const int hull_downsampling = Math::lerp(3, 16, precision);
	const int hull_count = Math::lerp(1, 32, precision);

	in_settings->set_max_concavity(concavity);
	in_settings->set_min_volume_per_convex_hull(hull_volume);
	in_settings->set_resolution(resolution);
	in_settings->set_max_num_vertices_per_convex_hull(hull_vertices);
	in_settings->set_plane_downsampling(plane_downsampling);
	in_settings->set_convex_hull_downsampling(hull_downsampling);
	in_settings->set_max_convex_hulls(hull_count);
}

Vector<Ref<Shape3D>> shapes_decompose(const ResourceImporterScene::OptionLookup &in_options, const Ref<ImporterMesh> &in_mesh) {
	Ref<MeshConvexDecompositionSettings> settings;
	settings.instantiate();

	const StringName &advanced_key = CACHED_NAME("decomposition/advanced");
	const bool advanced = in_options.contains(advanced_key) && in_options.value(advanced_key).operator bool();
	if (advanced) {
		shapes_apply_advanced(in_options, settings);
	} else {
		shapes_apply_precision(in_options, settings);
	}
	return in_mesh->convex_decompose(settings);
}

Ref<Shape3D> shapes_make_box(const ResourceImporterScene::OptionLookup &in_options, float in_scale) {
	Ref<BoxShape3D> box;
	box.instantiate();
	const StringName &size_key = CACHED_NAME("primitive/size");
	const Vector3 size = in_options.contains(size_key) ? in_options.value(size_key).operator Vector3() : Vector3(2, 2, 2);
	box->set_size(size * in_scale);
	return box;
}

Ref<Shape3D> shapes_make_sphere(const ResourceImporterScene::OptionLookup &in_options, float in_scale) {
	Ref<SphereShape3D> sphere;
	sphere.instantiate();
	sphere->set_radius(shapes_read_float(in_options, CACHED_NAME("primitive/radius"), 1.0f) * in_scale);
	return sphere;
}

Ref<Shape3D> shapes_make_cylinder(const ResourceImporterScene::OptionLookup &in_options, float in_scale) {
	Ref<CylinderShape3D> cylinder;
	cylinder.instantiate();
	cylinder->set_height(shapes_read_float(in_options, CACHED_NAME("primitive/height"), 1.0f) * in_scale);
	cylinder->set_radius(shapes_read_float(in_options, CACHED_NAME("primitive/radius"), 1.0f) * in_scale);
	return cylinder;
}

Ref<Shape3D> shapes_make_capsule(const ResourceImporterScene::OptionLookup &in_options, float in_scale) {
	Ref<CapsuleShape3D> capsule;
	capsule.instantiate();
	capsule->set_height(shapes_read_float(in_options, CACHED_NAME("primitive/height"), 1.0f) * in_scale);
	capsule->set_radius(shapes_read_float(in_options, CACHED_NAME("primitive/radius"), 1.0f) * in_scale);
	return capsule;
}

} //namespace

Vector<Ref<Shape3D>> ResourceImporterScene::_build_collision_shapes(const OptionLookup &in_options, const Ref<ImporterMesh> &in_mesh, float in_applied_root_scale) {
	RETURN_VALUE_IF(in_mesh.is_null(), Vector<Ref<Shape3D>>());

	switch (shapes_get_kind(in_options)) {
		case ShapeKind::DECOMPOSE_CONVEX:
			return shapes_decompose(in_options, in_mesh);
		case ShapeKind::SIMPLE_CONVEX: {
			// Passing false for the second flag, as true would run the decomposition to simplify the mesh.
			return shapes_single(in_mesh->create_convex_shape(true, false));
		}
		case ShapeKind::TRIMESH:
			return shapes_single(in_mesh->create_trimesh_shape());
		case ShapeKind::BOX:
			return shapes_single(shapes_make_box(in_options, in_applied_root_scale));
		case ShapeKind::SPHERE:
			return shapes_single(shapes_make_sphere(in_options, in_applied_root_scale));
		case ShapeKind::CYLINDER:
			return shapes_single(shapes_make_cylinder(in_options, in_applied_root_scale));
		case ShapeKind::CAPSULE:
			return shapes_single(shapes_make_capsule(in_options, in_applied_root_scale));
		default:
			return Vector<Ref<Shape3D>>();
	}
}

Transform3D ResourceImporterScene::_get_collision_transform(const OptionLookup &in_options) {
	Transform3D transform;
	const ShapeKind kind = shapes_get_kind(in_options);
	const bool is_primitive = kind == ShapeKind::BOX || kind == ShapeKind::SPHERE || kind == ShapeKind::CYLINDER || kind == ShapeKind::CAPSULE;
	if (!is_primitive) {
		return transform;
	}

	const StringName &position_key = CACHED_NAME("primitive/position");
	if (in_options.contains(position_key)) {
		transform.origin = in_options.value(position_key);
	}
	const StringName &rotation_key = CACHED_NAME("primitive/rotation");
	if (in_options.contains(rotation_key)) {
		const Vector3 degrees = in_options.value(rotation_key);
		transform.basis = Basis::from_euler(degrees * (Math::PI / 180.0));
	}
	return transform;
}

void ResourceImporterScene::_append_mesh_shapes(const Ref<ImporterMesh> &in_mesh, Vector<Ref<Shape3D>> &out_shapes, bool in_convex) {
	RETURN_IF_MSG(in_mesh.is_null(), "Cannot generate shape list with null mesh value.");
	if (in_convex) {
		out_shapes.push_back(in_mesh->create_convex_shape(true, false));
	} else {
		out_shapes.push_back(in_mesh->create_trimesh_shape());
	}
}

void ResourceImporterScene::_add_shapes(Entity *in_node_arg, const Vector<Ref<Shape3D>> &in_shapes) {
	for (const Ref<Shape3D> &shape : in_shapes) {
		CollisionShape3D *holder = heap_new(CollisionShape3D);
		holder->set_shape(shape);
		in_node_arg->add_child(holder, true);
		holder->set_owner(in_node_arg->get_owner());
	}
}

void ResourceImporterScene::_copy_meta(Object *in_src_object, Object *in_dst_object) {
	List<StringName> keys;
	in_src_object->get_meta_list(&keys);
	for (const StringName &key : keys) {
		in_dst_object->set_meta(key, in_src_object->get_meta(key));
	}
}
