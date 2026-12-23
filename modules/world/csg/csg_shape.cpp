/**************************************************************************/
/*  csg_shape.cpp                                                         */

#include "csg_shape.h"

#include "csg_boolean.h"
#include "csg_mesh.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/stage/stage.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/rendering/rendering_system.h" // Only used for debug collision shapes.
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
Callable CSGShape3D::_navmesh_source_geometry_parsing_callback;
RID CSGShape3D::_navmesh_source_geometry_parser;

void CSGShape3D::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	if (!_navmesh_source_geometry_parser.is_valid()) {
		_navmesh_source_geometry_parsing_callback = static_callable(&CSGShape3D::navmesh_parse_source_geometry);
		_navmesh_source_geometry_parser = NavigationSystem3D::get_singleton()->source_geometry_parser_create();
		NavigationSystem3D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
	}
}

void CSGShape3D::navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg) {
	CSGShape3D *csgshape3d = Object::cast_to<CSGShape3D>(in_node_arg);

	if (csgshape3d == nullptr) {
		return;
	}

	NavigationMesh::ParsedGeometryType parsed_geometry_type = in_navigation_mesh->get_parsed_geometry_type();

#ifndef PHYSICS_SPATIAL_DISABLED
	bool nav_collision = (parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS && csgshape3d->is_using_collision() && (csgshape3d->get_collision_layer() & in_navigation_mesh->get_collision_mask()));
#else
	bool nav_collision = false;
#endif // PHYSICS_SPATIAL_DISABLED
	if (parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_MESH_INSTANCES || nav_collision || parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_BOTH) {
		Array meshes = csgshape3d->get_meshes();
		if (!meshes.is_empty()) {
			Ref<Mesh> mesh = meshes[1];
			if (mesh.is_valid()) {
				in_source_geometry_data->add_mesh(mesh, csgshape3d->get_global_transform());
			}
		}
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
void CSGShape3D::set_use_collision(bool in_enable) {
	if (use_collision == in_enable) {
		return;
	}
	use_collision = in_enable;
	if (!is_inside_stage() || !is_root_shape()) {
		return;
	}
	if (use_collision) {
		_create_collision_body();
	} else {
		_free_collision_body();
	}
	notify_property_list_changed();
	update_gizmos();
}

void CSGShape3D::_create_collision_body() {
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	root_collision_shape.instantiate();
	root_collision_body = physics->body_create();
	physics->body_set_mode(root_collision_body, PS3DE::BODY_MODE_STATIC);
	physics->body_set_state(root_collision_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
	physics->body_add_shape(root_collision_body, root_collision_shape->get_rid());
	physics->body_set_space(root_collision_body, get_world_3d()->get_space());
	physics->body_attach_object_instance_id(root_collision_body, get_instance_id());
	set_collision_layer(collision_layer);
	set_collision_mask(collision_mask);
	set_collision_priority(collision_priority);
	debug_shape_old_transform = get_global_transform();
	// The update fills the shape with faces.
	_make_dirty();
}

void CSGShape3D::_free_collision_body() {
	if (!root_collision_body.is_valid()) {
		return;
	}
	PhysicsSystem3D::get_singleton()->free_rid(root_collision_body);
	root_collision_body = RID();
	root_collision_shape.unref();
	_clear_debug_collision_shape();
}

bool CSGShape3D::is_using_collision() const {
	return use_collision;
}

void CSGShape3D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_layer(root_collision_body, in_layer);
	}
}

uint32_t CSGShape3D::get_collision_layer() const {
	return collision_layer;
}

void CSGShape3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_mask(root_collision_body, in_mask_arg);
	}
}

uint32_t CSGShape3D::get_collision_mask() const {
	return collision_mask;
}

static uint32_t _csg_with_bit(uint32_t in_bits, int in_number, bool in_value) {
	const uint32_t bit = 1u << (in_number - 1);
	return in_value ? in_bits | bit : in_bits & ~bit;
}

void CSGShape3D::set_collision_layer_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1 || in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	set_collision_layer(_csg_with_bit(collision_layer, in_layer_number, in_value));
}

bool CSGShape3D::get_collision_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1 || in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return collision_layer & (1u << (in_layer_number - 1));
}

void CSGShape3D::set_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1 || in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	set_collision_mask(_csg_with_bit(collision_mask, in_layer_number, in_value));
}

bool CSGShape3D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1 || in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return collision_mask & (1u << (in_layer_number - 1));
}

RID CSGShape3D::_get_root_collision_instance() const {
	if (root_collision_body.is_valid()) {
		return root_collision_body;
	} else if (parent_shape) {
		return parent_shape->_get_root_collision_instance();
	}

	return RID();
}

void CSGShape3D::set_collision_priority(real_t in_priority) {
	collision_priority = in_priority;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_priority(root_collision_body, in_priority);
	}
}

real_t CSGShape3D::get_collision_priority() const {
	return collision_priority;
}
#endif // PHYSICS_SPATIAL_DISABLED

void CSGShape3D::set_autosmooth(bool in_smooth) {
	autosmooth = in_smooth;
	_make_dirty();
	notify_property_list_changed();
}

bool CSGShape3D::is_autosmooth() const {
	return autosmooth;
}

void CSGShape3D::set_smoothing_angle(const float in_angle) {
	smoothing_angle = in_angle;
	_make_dirty();
}

float CSGShape3D::get_smoothing_angle() const {
	return smoothing_angle;
}

bool CSGShape3D::is_root_shape() const {
	return !parent_shape;
}

void CSGShape3D::_make_dirty(bool in_parent_removing) {
	// Deferred, because is_root_shape() still sees the previous parent here.
	// A removed shape may be dirty already with nothing queued.
	if (in_parent_removing || (is_root_shape() && !dirty)) {
		member_callable(this, &CSGShape3D::update_shape).call_deferred();
	}
	if (!is_root_shape()) {
		parent_shape->_make_dirty();
	}
	dirty = true;
}

static AABB _csg_bounds(const CSGBrush &in_brush) {
	if (in_brush.faces.is_empty()) {
		return AABB();
	}
	AABB bounds(in_brush.faces[0].vertices[0], Vector3());
	for (const CSGBrush::Face &face : in_brush.faces) {
		for (const Vector3 &vertex : face.vertices) {
			bounds.expand_to(vertex);
		}
	}
	return bounds;
}

// This shape's own brush, combined with every visible child in order.
CSGBrush *CSGShape3D::_combine_brushes() {
	CSGBrush *own = _build_brush();
	RETURN_VALUE_IF_NULL_MSG(own, nullptr, "Cannot build CSGBrush.");
	CSGBooleanChain chain(*own, get_operation());
	heap_delete(own);
	for (int i = 0; i < get_child_count(); i++) {
		CSGShape3D *child = Object::cast_to<CSGShape3D>(get_child(i));
		if (!child || !child->is_visible()) {
			continue;
		}
		const CSGBrush *child_brush = child->_get_brush();
		if (!child_brush) {
			continue;
		}
		CSGBrush placed;
		placed.copy_from(*child_brush, child->get_transform());
		chain.add(placed, child->get_operation());
	}
	return chain.build();
}

CSGBrush *CSGShape3D::_get_brush() {
	if (!dirty) {
		return brush;
	}
	heap_delete(brush);
	// Cleared first, because a child's warning check reads it while combining.
	brush = nullptr;
	brush = _combine_brushes();
	node_aabb = brush ? _csg_bounds(*brush) : AABB();
	dirty = false;
	update_configuration_warnings();
	return brush;
}

void CSGShape3D::update_shape() {
	if (!is_root_shape()) {
		return;
	}

	set_base(RID());
	root_mesh.unref();

	const CSGBrush *built = _get_brush();
	RETURN_IF_NULL_MSG(built, "Cannot get CSGBrush.");

	root_mesh = csg_build_mesh(*built, { autosmooth, smoothing_angle, calculate_tangents });
	RETURN_IF(root_mesh.is_null());
	set_base(root_mesh->get_rid());
	update_gizmos();

#ifndef PHYSICS_SPATIAL_DISABLED
	_update_collision_faces();
#endif // PHYSICS_SPATIAL_DISABLED
}

void CSGShape3D::_physics_debug_changed() {
#if defined(DEBUG_ENABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	if (_is_debug_collision_shape_visible()) {
		_update_debug_collision_shape();
	} else {
		_clear_debug_collision_shape();
	}
#endif
}

Ref<ArrayMesh> CSGShape3D::bake_static_mesh() {
	return is_root_shape() ? root_mesh : Ref<ArrayMesh>();
}

#ifndef PHYSICS_SPATIAL_DISABLED
Vector<Vector3> CSGShape3D::_get_brush_collision_faces() {
	Vector<Vector3> collision_faces;
	const CSGBrush *built = _get_brush();
	RETURN_VALUE_IF_NULL_MSG(built, collision_faces, "Cannot get CSGBrush.");
	collision_faces.resize(built->faces.size() * 3);
	Vector3 *out = collision_faces.ptrw();
	for (const CSGBrush::Face &face : built->faces) {
		// An inverted face winds the other way.
		*out++ = face.vertices[0];
		*out++ = face.vertices[face.invert ? 2 : 1];
		*out++ = face.vertices[face.invert ? 1 : 2];
	}
	return collision_faces;
}

void CSGShape3D::_update_collision_faces() {
	if (use_collision && is_root_shape() && root_collision_shape.is_valid()) {
		root_collision_shape->set_faces(_get_brush_collision_faces());

		if (_is_debug_collision_shape_visible()) {
			_update_debug_collision_shape();
		}
	}
}

Ref<ConcavePolygonShape3D> CSGShape3D::bake_collision_shape() {
	Ref<ConcavePolygonShape3D> baked;
	if (!is_root_shape()) {
		return baked;
	}
	baked.instantiate();
	baked->set_faces(root_collision_shape.is_valid() ? root_collision_shape->get_faces() : _get_brush_collision_faces());
	return baked;
}

bool CSGShape3D::_is_debug_collision_shape_visible() {
	return !Engine::get_singleton()->is_editor_hint() && is_inside_stage() && PhysicsSystem3D::get_singleton()->debug_is_enabled();
}

void CSGShape3D::_update_debug_collision_shape() {
	if (!use_collision || !is_root_shape() || root_collision_shape.is_null() || !_is_debug_collision_shape_visible()) {
		return;
	}

	RETURN_IF_NULL(RenderingSystem::get_singleton());

	if (root_collision_debug_instance.is_null()) {
		root_collision_debug_instance = RS::get_singleton()->instance_create();
	}

	Ref<Mesh> debug_mesh = root_collision_shape->get_debug_mesh();
	RS::get_singleton()->instance_set_scenario(root_collision_debug_instance, get_world_3d()->get_scenario());
	RS::get_singleton()->instance_set_base(root_collision_debug_instance, debug_mesh->get_rid());
	RS::get_singleton()->instance_set_transform(root_collision_debug_instance, get_global_transform());
}

void CSGShape3D::_clear_debug_collision_shape() {
	if (root_collision_debug_instance.is_valid()) {
		RS::get_singleton()->free_rid(root_collision_debug_instance);
		root_collision_debug_instance = RID();
	}
}

void CSGShape3D::_sync_collision_transform() {
	if (use_collision && is_root_shape() && root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_state(root_collision_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
	}
	if (root_collision_debug_instance.is_valid() && !debug_shape_old_transform.is_equal_approx(get_global_transform())) {
		debug_shape_old_transform = get_global_transform();
		RS::get_singleton()->instance_set_transform(root_collision_debug_instance, debug_shape_old_transform);
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

AABB CSGShape3D::get_aabb() const {
	return node_aabb;
}

Vector<Vector3> CSGShape3D::get_brush_faces() {
	Vector<Vector3> faces;
	RETURN_VALUE_IF(!is_inside_stage(), faces);
	const CSGBrush *built = _get_brush();
	if (!built) {
		return faces;
	}
	faces.resize(built->faces.size() * 3);
	Vector3 *out = faces.ptrw();
	for (const CSGBrush::Face &face : built->faces) {
		for (const Vector3 &vertex : face.vertices) {
			*out++ = vertex;
		}
	}
	return faces;
}

void CSGShape3D::_parented() {
	parent_shape = Object::cast_to<CSGShape3D>(get_parent());
	if (parent_shape) {
		// Only the root draws.
		set_base(RID());
		root_mesh.unref();
	}
	if (!brush || parent_shape) {
		_make_dirty();
	}
	last_visible = is_visible();
}

void CSGShape3D::_unparented() {
	if (!is_root_shape()) {
		// Forced, because this shape is now a root with nothing queued.
		_make_dirty(true);
	}
	parent_shape = nullptr;
}

// The parent rebuilds for this shape's own changes, not for its ancestors'.
void CSGShape3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_PARENTED: {
			_parented();
		} break;

		case NOTIFICATION_UNPARENTED: {
			_unparented();
		} break;

		case NOTIFICATION_CHILD_ORDER_CHANGED: {
			_make_dirty();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_root_shape() && last_visible != is_visible()) {
				parent_shape->_make_dirty();
			}
			last_visible = is_visible();
		} break;

		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			if (!is_root_shape()) {
				parent_shape->_make_dirty();
			}
		} break;

#ifndef PHYSICS_SPATIAL_DISABLED
		case NOTIFICATION_ENTER_STAGE: {
			if (use_collision && is_root_shape()) {
				_create_collision_body();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_free_collision_body();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_sync_collision_transform();
		} break;
#endif // PHYSICS_SPATIAL_DISABLED
	}
}

void CSGShape3D::set_operation(Operation in_operation) {
	operation = in_operation;
	_make_dirty();
	update_gizmos();
}

CSGShape3D::Operation CSGShape3D::get_operation() const {
	return operation;
}

void CSGShape3D::set_calculate_tangents(bool in_calculate_tangents) {
	calculate_tangents = in_calculate_tangents;
	_make_dirty();
}

bool CSGShape3D::is_calculating_tangents() const {
	return calculate_tangents;
}

// Only a root shape smooths and collides, so a child hides those settings.
void CSGShape3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const bool is_child = is_inside_stage() && !is_root_shape();
	const bool is_collision_setting = in_property.name.begins_with("collision_");
	bool hidden = false;
	if (in_property.name == "autosmooth" || in_property.name.begins_with("use_collision")) {
		hidden = is_child;
	} else if (in_property.name == "smoothing_angle") {
		hidden = is_child || !autosmooth;
	} else if (is_collision_setting) {
		hidden = is_child || !bool(get("use_collision"));
	}
	if (hidden) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

Array CSGShape3D::get_meshes() const {
	Array meshes;
	if (root_mesh.is_valid()) {
		meshes.push_back(Transform3D());
		meshes.push_back(root_mesh);
	}
	return meshes;
}

PackedStringArray CSGShape3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	for (const CSGShape3D *shape = this; shape; shape = shape->parent_shape) {
		if (!shape->brush || shape->brush->faces.is_empty()) {
			warnings.push_back(RTR("The CSGShape3D has an empty shape.\nCSGShape3D empty shapes typically occur because the mesh is not manifold.\nA manifold mesh forms a solid object without gaps, holes, or loose edges.\nEach edge must be a member of exactly two faces."));
			break;
		}
	}
	return warnings;
}

Ref<TriangleMesh> CSGShape3D::generate_triangle_mesh() const {
	if (root_mesh.is_valid()) {
		return root_mesh->generate_triangle_mesh();
	}
	return Ref<TriangleMesh>();
}

void CSGShape3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_root_shape"), &CSGShape3D::is_root_shape);

	ClassRegistry::bind_method(D_METHOD("set_operation", "operation"), &CSGShape3D::set_operation);
	ClassRegistry::bind_method(D_METHOD("get_operation"), &CSGShape3D::get_operation);

#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_use_collision", "operation"), &CSGShape3D::set_use_collision);
	ClassRegistry::bind_method(D_METHOD("is_using_collision"), &CSGShape3D::is_using_collision);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &CSGShape3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &CSGShape3D::get_collision_layer);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &CSGShape3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &CSGShape3D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &CSGShape3D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &CSGShape3D::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("_get_root_collision_instance"), &CSGShape3D::_get_root_collision_instance);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &CSGShape3D::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &CSGShape3D::get_collision_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_collision_priority", "priority"), &CSGShape3D::set_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_collision_priority"), &CSGShape3D::get_collision_priority);

	ClassRegistry::bind_method(D_METHOD("bake_collision_shape"), &CSGShape3D::bake_collision_shape);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_calculate_tangents", "enabled"), &CSGShape3D::set_calculate_tangents);
	ClassRegistry::bind_method(D_METHOD("is_calculating_tangents"), &CSGShape3D::is_calculating_tangents);

	ClassRegistry::bind_method(D_METHOD("get_meshes"), &CSGShape3D::get_meshes);

	ClassRegistry::bind_method(D_METHOD("bake_static_mesh"), &CSGShape3D::bake_static_mesh);

	ClassRegistry::bind_method(D_METHOD("set_autosmooth", "autosmooth"), &CSGShape3D::set_autosmooth);
	ClassRegistry::bind_method(D_METHOD("is_autosmooth"), &CSGShape3D::is_autosmooth);

	ClassRegistry::bind_method(D_METHOD("set_smoothing_angle", "smoothing_angle"), &CSGShape3D::set_smoothing_angle);
	ClassRegistry::bind_method(D_METHOD("get_smoothing_angle"), &CSGShape3D::get_smoothing_angle);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autosmooth"), "set_autosmooth", "is_autosmooth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothing_angle", PROPERTY_HINT_RANGE, "0,180,0.1,degrees"), "set_smoothing_angle", "get_smoothing_angle");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operation", PROPERTY_HINT_ENUM, "Union,Intersection,Subtraction"), "set_operation", "get_operation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "calculate_tangents"), "set_calculate_tangents", "is_calculating_tangents");

#ifndef PHYSICS_SPATIAL_DISABLED
	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_collision"), "set_use_collision", "is_using_collision");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_priority"), "set_collision_priority", "get_collision_priority");
#endif // PHYSICS_SPATIAL_DISABLED

	BIND_ENUM_VALUE(OPERATION_UNION);
	BIND_ENUM_VALUE(OPERATION_INTERSECTION);
	BIND_ENUM_VALUE(OPERATION_SUBTRACTION);
}

CSGShape3D::CSGShape3D() {
	set_notify_local_transform(true);

#if defined(DEBUG_ENABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	PhysicsSystem3D::get_singleton()->connect("_debug_changed", member_callable(this, &CSGShape3D::_physics_debug_changed));
#endif
}

CSGShape3D::~CSGShape3D() {
	heap_delete(brush);
}

CSGBrush *CSGCombiner3D::_build_brush() {
	// A combiner is only its children.
	return heap_new(CSGBrush);
}

void CSGPrimitive3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_flip_faces", "flip_faces"), &CSGPrimitive3D::set_flip_faces);
	ClassRegistry::bind_method(D_METHOD("get_flip_faces"), &CSGPrimitive3D::get_flip_faces);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_faces"), "set_flip_faces", "get_flip_faces");
}

void CSGPrimitive3D::set_flip_faces(bool in_invert) {
	if (flip_faces == in_invert) {
		return;
	}

	flip_faces = in_invert;

	_make_dirty();
}

bool CSGPrimitive3D::get_flip_faces() {
	return flip_faces;
}

void CSGMesh3D::_mesh_changed() {
	_make_dirty();

	member_callable((Entity3D *)this, &Entity3D::update_gizmos).call_deferred();
}

void CSGMesh3D::set_material(const Ref<Material> &in_material) {
	if (material == in_material) {
		return;
	}
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGMesh3D::get_material() const {
	return material;
}

void CSGMesh3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &CSGMesh3D::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &CSGMesh3D::get_mesh);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGMesh3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGMesh3D::get_material);

	// Hide PrimitiveMeshes that are always non-manifold and therefore can't be used as CSG meshes.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh,-PlaneMesh,-PointMesh,-QuadMesh,-RibbonTrailMesh"), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGMesh3D::set_mesh(const Ref<Mesh> &in_mesh) {
	if (mesh == in_mesh) {
		return;
	}
	if (mesh.is_valid()) {
		mesh->disconnect_changed(member_callable(this, &CSGMesh3D::_mesh_changed));
	}
	mesh = in_mesh;

	if (mesh.is_valid()) {
		mesh->connect_changed(member_callable(this, &CSGMesh3D::_mesh_changed));
	}

	_mesh_changed();
}

Ref<Mesh> CSGMesh3D::get_mesh() {
	return mesh;
}

void CSGSphere3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CSGSphere3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CSGSphere3D::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "radial_segments"), &CSGSphere3D::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &CSGSphere3D::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &CSGSphere3D::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &CSGSphere3D::get_rings);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGSphere3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGSphere3D::get_smooth_faces);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGSphere3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGSphere3D::get_material);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "1,100,1"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "1,100,1"), "set_rings", "get_rings");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGSphere3D::set_radius(const float in_radius) {
	RETURN_IF(in_radius <= 0);
	radius = in_radius;
	_make_dirty();
	update_gizmos();
}

float CSGSphere3D::get_radius() const {
	return radius;
}

void CSGSphere3D::set_radial_segments(const int in_radial_segments) {
	radial_segments = in_radial_segments > 4 ? in_radial_segments : 4;
	_make_dirty();
	update_gizmos();
}

int CSGSphere3D::get_radial_segments() const {
	return radial_segments;
}

void CSGSphere3D::set_rings(const int in_rings) {
	rings = in_rings > 1 ? in_rings : 1;
	_make_dirty();
	update_gizmos();
}

int CSGSphere3D::get_rings() const {
	return rings;
}

void CSGSphere3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGSphere3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGSphere3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGSphere3D::get_material() const {
	return material;
}

void CSGBox3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &CSGBox3D::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &CSGBox3D::get_size);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGBox3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGBox3D::get_material);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGBox3D::set_size(const Vector3 &in_size_arg) {
	size = in_size_arg;
	_make_dirty();
	update_gizmos();
}

Vector3 CSGBox3D::get_size() const {
	return size;
}

void CSGBox3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
	update_gizmos();
}

Ref<Material> CSGBox3D::get_material() const {
	return material;
}

void CSGCylinder3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CSGCylinder3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CSGCylinder3D::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &CSGCylinder3D::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &CSGCylinder3D::get_height);

	ClassRegistry::bind_method(D_METHOD("set_sides", "sides"), &CSGCylinder3D::set_sides);
	ClassRegistry::bind_method(D_METHOD("get_sides"), &CSGCylinder3D::get_sides);

	ClassRegistry::bind_method(D_METHOD("set_cone", "cone"), &CSGCylinder3D::set_cone);
	ClassRegistry::bind_method(D_METHOD("is_cone"), &CSGCylinder3D::is_cone);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGCylinder3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGCylinder3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGCylinder3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGCylinder3D::get_smooth_faces);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_sides", "get_sides");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cone"), "set_cone", "is_cone");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGCylinder3D::set_radius(const float in_radius) {
	radius = in_radius;
	_make_dirty();
	update_gizmos();
}

float CSGCylinder3D::get_radius() const {
	return radius;
}

void CSGCylinder3D::set_height(const float in_height_arg) {
	height = in_height_arg;
	_make_dirty();
	update_gizmos();
}

float CSGCylinder3D::get_height() const {
	return height;
}

void CSGCylinder3D::set_sides(const int in_sides) {
	RETURN_IF(in_sides < 3);
	sides = in_sides;
	_make_dirty();
	update_gizmos();
}

int CSGCylinder3D::get_sides() const {
	return sides;
}

void CSGCylinder3D::set_cone(const bool in_cone) {
	cone = in_cone;
	_make_dirty();
	update_gizmos();
}

bool CSGCylinder3D::is_cone() const {
	return cone;
}

void CSGCylinder3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGCylinder3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGCylinder3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGCylinder3D::get_material() const {
	return material;
}

void CSGTorus3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_inner_radius", "radius"), &CSGTorus3D::set_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_inner_radius"), &CSGTorus3D::get_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_outer_radius", "radius"), &CSGTorus3D::set_outer_radius);
	ClassRegistry::bind_method(D_METHOD("get_outer_radius"), &CSGTorus3D::get_outer_radius);

	ClassRegistry::bind_method(D_METHOD("set_sides", "sides"), &CSGTorus3D::set_sides);
	ClassRegistry::bind_method(D_METHOD("get_sides"), &CSGTorus3D::get_sides);

	ClassRegistry::bind_method(D_METHOD("set_ring_sides", "sides"), &CSGTorus3D::set_ring_sides);
	ClassRegistry::bind_method(D_METHOD("get_ring_sides"), &CSGTorus3D::get_ring_sides);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGTorus3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGTorus3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGTorus3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGTorus3D::get_smooth_faces);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inner_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_inner_radius", "get_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "outer_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_outer_radius", "get_outer_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_sides", "get_sides");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ring_sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_ring_sides", "get_ring_sides");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGTorus3D::set_inner_radius(const float in_inner_radius) {
	inner_radius = in_inner_radius;
	_make_dirty();
	update_gizmos();
}

float CSGTorus3D::get_inner_radius() const {
	return inner_radius;
}

void CSGTorus3D::set_outer_radius(const float in_outer_radius) {
	outer_radius = in_outer_radius;
	_make_dirty();
	update_gizmos();
}

float CSGTorus3D::get_outer_radius() const {
	return outer_radius;
}

void CSGTorus3D::set_sides(const int in_sides) {
	RETURN_IF(in_sides < 3);
	sides = in_sides;
	_make_dirty();
	update_gizmos();
}

int CSGTorus3D::get_sides() const {
	return sides;
}

void CSGTorus3D::set_ring_sides(const int in_ring_sides) {
	RETURN_IF(in_ring_sides < 3);
	ring_sides = in_ring_sides;
	_make_dirty();
	update_gizmos();
}

int CSGTorus3D::get_ring_sides() const {
	return ring_sides;
}

void CSGTorus3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGTorus3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGTorus3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGTorus3D::get_material() const {
	return material;
}

void CSGPolygon3D::_notification(int in_what) {
	if (in_what == NOTIFICATION_EXIT_STAGE) {
		_unwatch_path();
		return;
	}
	if (in_what != NOTIFICATION_ENTER_STAGE || mode != MODE_PATH) {
		return;
	}
#ifndef PHYSICS_SPATIAL_DISABLED
	// A collision body rebuilds the shape on entry anyway.
	if (is_using_collision()) {
		return;
	}
#endif // PHYSICS_SPATIAL_DISABLED
	// The path may have changed while this shape was away.
	_make_dirty();
}

void CSGPolygon3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name.begins_with("spin") && mode != MODE_SPIN) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (in_property.name.begins_with("path") && mode != MODE_PATH) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (in_property.name == "depth" && mode != MODE_DEPTH) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void CSGPolygon3D::_path_changed() {
	_make_dirty();
	update_gizmos();
}

void CSGPolygon3D::_path_exited() {
	_unwatch_path();
}

void CSGPolygon3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_polygon", "polygon"), &CSGPolygon3D::set_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon"), &CSGPolygon3D::get_polygon);

	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &CSGPolygon3D::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &CSGPolygon3D::get_mode);

	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &CSGPolygon3D::set_depth);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &CSGPolygon3D::get_depth);

	ClassRegistry::bind_method(D_METHOD("set_spin_degrees", "degrees"), &CSGPolygon3D::set_spin_degrees);
	ClassRegistry::bind_method(D_METHOD("get_spin_degrees"), &CSGPolygon3D::get_spin_degrees);

	ClassRegistry::bind_method(D_METHOD("set_spin_sides", "spin_sides"), &CSGPolygon3D::set_spin_sides);
	ClassRegistry::bind_method(D_METHOD("get_spin_sides"), &CSGPolygon3D::get_spin_sides);

	ClassRegistry::bind_method(D_METHOD("set_path_node", "path"), &CSGPolygon3D::set_path_node);
	ClassRegistry::bind_method(D_METHOD("get_path_node"), &CSGPolygon3D::get_path_node);

	ClassRegistry::bind_method(D_METHOD("set_path_interval_type", "interval_type"), &CSGPolygon3D::set_path_interval_type);
	ClassRegistry::bind_method(D_METHOD("get_path_interval_type"), &CSGPolygon3D::get_path_interval_type);

	ClassRegistry::bind_method(D_METHOD("set_path_interval", "interval"), &CSGPolygon3D::set_path_interval);
	ClassRegistry::bind_method(D_METHOD("get_path_interval"), &CSGPolygon3D::get_path_interval);

	ClassRegistry::bind_method(D_METHOD("set_path_simplify_angle", "degrees"), &CSGPolygon3D::set_path_simplify_angle);
	ClassRegistry::bind_method(D_METHOD("get_path_simplify_angle"), &CSGPolygon3D::get_path_simplify_angle);

	ClassRegistry::bind_method(D_METHOD("set_path_rotation", "path_rotation"), &CSGPolygon3D::set_path_rotation);
	ClassRegistry::bind_method(D_METHOD("get_path_rotation"), &CSGPolygon3D::get_path_rotation);

	ClassRegistry::bind_method(D_METHOD("set_path_rotation_accurate", "enable"), &CSGPolygon3D::set_path_rotation_accurate);
	ClassRegistry::bind_method(D_METHOD("get_path_rotation_accurate"), &CSGPolygon3D::get_path_rotation_accurate);

	ClassRegistry::bind_method(D_METHOD("set_path_local", "enable"), &CSGPolygon3D::set_path_local);
	ClassRegistry::bind_method(D_METHOD("is_path_local"), &CSGPolygon3D::is_path_local);

	ClassRegistry::bind_method(D_METHOD("set_path_continuous_u", "enable"), &CSGPolygon3D::set_path_continuous_u);
	ClassRegistry::bind_method(D_METHOD("is_path_continuous_u"), &CSGPolygon3D::is_path_continuous_u);

	ClassRegistry::bind_method(D_METHOD("set_path_u_distance", "distance"), &CSGPolygon3D::set_path_u_distance);
	ClassRegistry::bind_method(D_METHOD("get_path_u_distance"), &CSGPolygon3D::get_path_u_distance);

	ClassRegistry::bind_method(D_METHOD("set_path_joined", "enable"), &CSGPolygon3D::set_path_joined);
	ClassRegistry::bind_method(D_METHOD("is_path_joined"), &CSGPolygon3D::is_path_joined);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGPolygon3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGPolygon3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGPolygon3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGPolygon3D::get_smooth_faces);

	ClassRegistry::bind_method(D_METHOD("_is_editable_3d_polygon"), &CSGPolygon3D::_is_editable_3d_polygon);
	ClassRegistry::bind_method(D_METHOD("_has_editable_3d_polygon_no_depth"), &CSGPolygon3D::_has_editable_3d_polygon_no_depth);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "polygon"), "set_polygon", "get_polygon");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Depth,Spin,Path"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth", PROPERTY_HINT_RANGE, "0.01,100.0,0.01,or_greater,exp,suffix:m"), "set_depth", "get_depth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spin_degrees", PROPERTY_HINT_RANGE, "1,360,0.1"), "set_spin_degrees", "get_spin_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "spin_sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_spin_sides", "get_spin_sides");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "path_node", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Path3D"), "set_path_node", "get_path_node");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_interval_type", PROPERTY_HINT_ENUM, "Distance,Subdivide"), "set_path_interval_type", "get_path_interval_type");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_interval", PROPERTY_HINT_RANGE, "0.01,1.0,0.01,exp,or_greater"), "set_path_interval", "get_path_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_simplify_angle", PROPERTY_HINT_RANGE, "0.0,180.0,0.1"), "set_path_simplify_angle", "get_path_simplify_angle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_rotation", PROPERTY_HINT_ENUM, "Polygon,Path,PathFollow"), "set_path_rotation", "get_path_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_rotation_accurate"), "set_path_rotation_accurate", "get_path_rotation_accurate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_local"), "set_path_local", "is_path_local");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_continuous_u"), "set_path_continuous_u", "is_path_continuous_u");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_u_distance", PROPERTY_HINT_RANGE, "0.0,10.0,0.01,or_greater,suffix:m"), "set_path_u_distance", "get_path_u_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_joined"), "set_path_joined", "is_path_joined");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");

	BIND_ENUM_VALUE(MODE_DEPTH);
	BIND_ENUM_VALUE(MODE_SPIN);
	BIND_ENUM_VALUE(MODE_PATH);

	BIND_ENUM_VALUE(PATH_ROTATION_POLYGON);
	BIND_ENUM_VALUE(PATH_ROTATION_PATH);
	BIND_ENUM_VALUE(PATH_ROTATION_PATH_FOLLOW);

	BIND_ENUM_VALUE(PATH_INTERVAL_DISTANCE);
	BIND_ENUM_VALUE(PATH_INTERVAL_SUBDIVIDE);
}

void CSGPolygon3D::set_polygon(const Vector<Vector2> &in_polygon) {
	polygon = in_polygon;
	_make_dirty();
	update_gizmos();
}

Vector<Vector2> CSGPolygon3D::get_polygon() const {
	return polygon;
}

void CSGPolygon3D::set_mode(Mode in_mode) {
	mode = in_mode;
	_make_dirty();
	update_gizmos();
	notify_property_list_changed();
}

CSGPolygon3D::Mode CSGPolygon3D::get_mode() const {
	return mode;
}

void CSGPolygon3D::set_depth(const float in_depth) {
	RETURN_IF(in_depth < 0.001);
	depth = in_depth;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_depth() const {
	return depth;
}

void CSGPolygon3D::set_path_continuous_u(bool in_enable) {
	path_continuous_u = in_enable;
	_make_dirty();
}

bool CSGPolygon3D::is_path_continuous_u() const {
	return path_continuous_u;
}

void CSGPolygon3D::set_path_u_distance(real_t in_path_u_distance) {
	path_u_distance = in_path_u_distance;
	_make_dirty();
	update_gizmos();
}

real_t CSGPolygon3D::get_path_u_distance() const {
	return path_u_distance;
}

void CSGPolygon3D::set_spin_degrees(const float in_spin_degrees) {
	RETURN_IF(in_spin_degrees < 0.01 || in_spin_degrees > 360);
	spin_degrees = in_spin_degrees;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_spin_degrees() const {
	return spin_degrees;
}

void CSGPolygon3D::set_spin_sides(int in_spin_sides) {
	RETURN_IF(in_spin_sides < 3);
	spin_sides = in_spin_sides;
	_make_dirty();
	update_gizmos();
}

int CSGPolygon3D::get_spin_sides() const {
	return spin_sides;
}

void CSGPolygon3D::set_path_node(const EntityPath &in_path) {
	path_node = in_path;
	_make_dirty();
	update_gizmos();
}

EntityPath CSGPolygon3D::get_path_node() const {
	return path_node;
}

void CSGPolygon3D::set_path_interval_type(PathIntervalType in_interval_type) {
	path_interval_type = in_interval_type;
	_make_dirty();
	update_gizmos();
}

CSGPolygon3D::PathIntervalType CSGPolygon3D::get_path_interval_type() const {
	return path_interval_type;
}

void CSGPolygon3D::set_path_interval(float in_interval) {
	path_interval = in_interval;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_path_interval() const {
	return path_interval;
}

void CSGPolygon3D::set_path_simplify_angle(float in_angle) {
	path_simplify_angle = in_angle;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_path_simplify_angle() const {
	return path_simplify_angle;
}

void CSGPolygon3D::set_path_rotation(PathRotation in_rotation) {
	path_rotation = in_rotation;
	_make_dirty();
	update_gizmos();
}

CSGPolygon3D::PathRotation CSGPolygon3D::get_path_rotation() const {
	return path_rotation;
}

void CSGPolygon3D::set_path_rotation_accurate(bool in_enabled) {
	path_rotation_accurate = in_enabled;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::get_path_rotation_accurate() const {
	return path_rotation_accurate;
}

void CSGPolygon3D::set_path_local(bool in_enable) {
	path_local = in_enable;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::is_path_local() const {
	return path_local;
}

void CSGPolygon3D::set_path_joined(bool in_enable) {
	path_joined = in_enable;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::is_path_joined() const {
	return path_joined;
}

void CSGPolygon3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGPolygon3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGPolygon3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGPolygon3D::get_material() const {
	return material;
}

bool CSGPolygon3D::_is_editable_3d_polygon() const {
	return true;
}

bool CSGPolygon3D::_has_editable_3d_polygon_no_depth() const {
	return true;
}
