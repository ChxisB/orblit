/**************************************************************************/
/*  shape_cast_spatial.cpp                                                     */

#include "shape_cast_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "scene/stage/stage.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/rendering/rendering_system.h"

void ShapeCast3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				_update_debug_shape_vertices();
			}
			if (enabled && !Engine::get_singleton()->is_editor_hint()) {
				set_internal_step_enabled(true);
			} else {
				set_internal_step_enabled(false);
			}

			if (PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
				_update_debug_shape();
			}

			if (Object::cast_to<CollisionObject3D>(get_parent())) {
				if (exclude_parent_body) {
					exclude.insert(Object::cast_to<CollisionObject3D>(get_parent())->get_rid());
				} else {
					exclude.erase(Object::cast_to<CollisionObject3D>(get_parent())->get_rid());
				}
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (enabled) {
				set_internal_step_enabled(false);
			}

			if (debug_instance.is_valid()) {
				_clear_debug_shape();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_inside_stage() && debug_instance.is_valid()) {
				RenderingSystem::get_singleton()->instance_set_visible(debug_instance, is_visible_in_stage());
			}
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			if (!enabled) {
				break;
			}

			bool prev_collision_state = collided;
			_update_shapecast_state();
			if (PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
				if (prev_collision_state != collided) {
					_update_debug_shape_material(true);
				}
				if (collided) {
					_update_debug_shape();
				}
				if (prev_collision_state == collided && !collided) {
					_update_debug_shape();
				}
				// With interpolation on, fti_update_systems_xform sends the transform each frame.
				if (is_inside_stage() && debug_instance.is_valid() && !get_stage()->is_physics_interpolation_enabled()) {
					RenderingSystem::get_singleton()->instance_set_transform(debug_instance, get_global_transform());
				}
			}
		} break;
	}
}

void ShapeCast3D::fti_update_systems_xform() {
	if (debug_instance.is_valid()) {
		RenderingSystem::get_singleton()->instance_set_transform(debug_instance, _get_cached_global_transform_interpolated());
	}
	Entity3D::fti_update_systems_xform();
}

void ShapeCast3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &ShapeCast3D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &ShapeCast3D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_shape", "shape"), &ShapeCast3D::set_shape);
	ClassRegistry::bind_method(D_METHOD("get_shape"), &ShapeCast3D::get_shape);

	ClassRegistry::bind_method(D_METHOD("set_target_position", "local_point"), &ShapeCast3D::set_target_position);
	ClassRegistry::bind_method(D_METHOD("get_target_position"), &ShapeCast3D::get_target_position);

	ClassRegistry::bind_method(D_METHOD("set_margin", "margin"), &ShapeCast3D::set_margin);
	ClassRegistry::bind_method(D_METHOD("get_margin"), &ShapeCast3D::get_margin);

	ClassRegistry::bind_method(D_METHOD("set_max_results", "max_results"), &ShapeCast3D::set_max_results);
	ClassRegistry::bind_method(D_METHOD("get_max_results"), &ShapeCast3D::get_max_results);

	ClassRegistry::bind_method(D_METHOD("is_colliding"), &ShapeCast3D::is_colliding);
	ClassRegistry::bind_method(D_METHOD("get_collision_count"), &ShapeCast3D::get_collision_count);

	ClassRegistry::bind_method(D_METHOD("force_shapecast_update"), &ShapeCast3D::force_shapecast_update);

	ClassRegistry::bind_method(D_METHOD("get_collider", "index"), &ShapeCast3D::get_collider);
	ClassRegistry::bind_method(D_METHOD("get_collider_rid", "index"), &ShapeCast3D::get_collider_rid);
	ClassRegistry::bind_method(D_METHOD("get_collider_shape", "index"), &ShapeCast3D::get_collider_shape);
	ClassRegistry::bind_method(D_METHOD("get_collision_point", "index"), &ShapeCast3D::get_collision_point);
	ClassRegistry::bind_method(D_METHOD("get_collision_normal", "index"), &ShapeCast3D::get_collision_normal);

	ClassRegistry::bind_method(D_METHOD("get_closest_collision_safe_fraction"), &ShapeCast3D::get_closest_collision_safe_fraction);
	ClassRegistry::bind_method(D_METHOD("get_closest_collision_unsafe_fraction"), &ShapeCast3D::get_closest_collision_unsafe_fraction);

	ClassRegistry::bind_method(D_METHOD("add_exception_rid", "rid"), &ShapeCast3D::add_exception_rid);
	ClassRegistry::bind_method(D_METHOD("add_exception", "node"), &ShapeCast3D::add_exception);

	ClassRegistry::bind_method(D_METHOD("remove_exception_rid", "rid"), &ShapeCast3D::remove_exception_rid);
	ClassRegistry::bind_method(D_METHOD("remove_exception", "node"), &ShapeCast3D::remove_exception);

	ClassRegistry::bind_method(D_METHOD("clear_exceptions"), &ShapeCast3D::clear_exceptions);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &ShapeCast3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &ShapeCast3D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &ShapeCast3D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &ShapeCast3D::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_exclude_parent_body", "mask"), &ShapeCast3D::set_exclude_parent_body);
	ClassRegistry::bind_method(D_METHOD("get_exclude_parent_body"), &ShapeCast3D::get_exclude_parent_body);

	ClassRegistry::bind_method(D_METHOD("set_collide_with_areas", "enable"), &ShapeCast3D::set_collide_with_areas);
	ClassRegistry::bind_method(D_METHOD("is_collide_with_areas_enabled"), &ShapeCast3D::is_collide_with_areas_enabled);

	ClassRegistry::bind_method(D_METHOD("set_collide_with_bodies", "enable"), &ShapeCast3D::set_collide_with_bodies);
	ClassRegistry::bind_method(D_METHOD("is_collide_with_bodies_enabled"), &ShapeCast3D::is_collide_with_bodies_enabled);

	ClassRegistry::bind_method(D_METHOD("get_collision_result"), &ShapeCast3D::get_collision_result);

	ClassRegistry::bind_method(D_METHOD("set_debug_shape_custom_color", "debug_shape_custom_color"), &ShapeCast3D::set_debug_shape_custom_color);
	ClassRegistry::bind_method(D_METHOD("get_debug_shape_custom_color"), &ShapeCast3D::get_debug_shape_custom_color);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shape", PROPERTY_HINT_RESOURCE_TYPE, Shape3D::get_static_class_name()), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "exclude_parent"), "set_exclude_parent_body", "get_exclude_parent_body");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "target_position", PROPERTY_HINT_NONE, "suffix:m"), "set_target_position", "get_target_position");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "margin", PROPERTY_HINT_RANGE, "0,100,0.01,suffix:m"), "set_margin", "get_margin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_results"), "set_max_results", "get_max_results");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "collision_result", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "", "get_collision_result");

	ADD_GROUP("Collide With", "collide_with");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_areas"), "set_collide_with_areas", "is_collide_with_areas_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_bodies"), "set_collide_with_bodies", "is_collide_with_bodies_enabled");

	ADD_GROUP("Debug Shape", "debug_shape");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "debug_shape_custom_color"), "set_debug_shape_custom_color", "get_debug_shape_custom_color");
}

PackedStringArray ShapeCast3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (shape.is_null()) {
		warnings.push_back(RTR("This node cannot interact with other objects unless a Shape3D is assigned."));
	}
	if (shape.is_valid() && Object::cast_to<ConcavePolygonShape3D>(*shape)) {
		warnings.push_back(RTR("ShapeCast3D does not support ConcavePolygonShape3Ds. Collisions will not be reported."));
	}
	return warnings;
}

void ShapeCast3D::set_enabled(bool in_enabled) {
	enabled = in_enabled;
	update_gizmos();

	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		set_internal_step_enabled(in_enabled);
	}
	if (!in_enabled) {
		collided = false;
	}

	if (is_inside_stage() && PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
		if (in_enabled) {
			_update_debug_shape();
		} else {
			_clear_debug_shape();
		}
	}
}

bool ShapeCast3D::is_enabled() const {
	return enabled;
}

void ShapeCast3D::set_target_position(const Vector3 &in_point) {
	target_position = in_point;
	if (is_inside_stage() && PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
		_update_debug_shape();
	}
	update_gizmos();

	if (Engine::get_singleton()->is_editor_hint()) {
		if (is_inside_stage()) {
			_update_debug_shape_vertices();
		}
	} else if (debug_instance.is_valid()) {
		_update_debug_shape();
	}
}

Vector3 ShapeCast3D::get_target_position() const {
	return target_position;
}

void ShapeCast3D::set_margin(real_t in_margin) {
	margin = in_margin;
}

real_t ShapeCast3D::get_margin() const {
	return margin;
}

void ShapeCast3D::set_max_results(int in_max_results) {
	max_results = in_max_results;
}

int ShapeCast3D::get_max_results() const {
	return max_results;
}

void ShapeCast3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
}

uint32_t ShapeCast3D::get_collision_mask() const {
	return collision_mask;
}

void ShapeCast3D::set_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t mask = get_collision_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_collision_mask(mask);
}

bool ShapeCast3D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

int ShapeCast3D::get_collision_count() const {
	return result.size();
}

bool ShapeCast3D::is_colliding() const {
	return collided;
}

Object *ShapeCast3D::get_collider(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), nullptr, "No collider found.");

	if (result[in_idx_arg].collider_id.is_null()) {
		return nullptr;
	}
	return ObjectRegistry::get_instance(result[in_idx_arg].collider_id);
}

RID ShapeCast3D::get_collider_rid(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), RID(), "No collider RID found.");
	return result[in_idx_arg].rid;
}

int ShapeCast3D::get_collider_shape(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), -1, "No collider shape found.");
	return result[in_idx_arg].shape;
}

Vector3 ShapeCast3D::get_collision_point(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), Vector3(), "No collision point found.");
	return result[in_idx_arg].point;
}

Vector3 ShapeCast3D::get_collision_normal(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_idx_arg, result.size(), Vector3(), "No collision normal found.");
	return result[in_idx_arg].normal;
}

real_t ShapeCast3D::get_closest_collision_safe_fraction() const {
	return collision_safe_fraction;
}

real_t ShapeCast3D::get_closest_collision_unsafe_fraction() const {
	return collision_unsafe_fraction;
}

void ShapeCast3D::_shape_changed() {
	update_gizmos();
	bool is_editor = Engine::get_singleton()->is_editor_hint();
	if (is_inside_stage() && (is_editor || PhysicsSystem3D::get_singleton()->debug_is_enabled())) {
		_update_debug_shape();
	}
}

void ShapeCast3D::set_shape(const Ref<Shape3D> &in_shape) {
	if (in_shape == shape) {
		return;
	}
	if (shape.is_valid()) {
		shape->disconnect_changed(member_callable(this, &ShapeCast3D::_shape_changed));
	}
	shape = in_shape;
	if (shape.is_valid()) {
		shape->connect_changed(member_callable(this, &ShapeCast3D::_shape_changed));
		shape_rid = shape->get_rid();
	}

	bool is_editor = Engine::get_singleton()->is_editor_hint();
	if (is_inside_stage() && (is_editor || PhysicsSystem3D::get_singleton()->debug_is_enabled())) {
		_update_debug_shape();
	}
	update_gizmos();
	update_configuration_warnings();
}

Ref<Shape3D> ShapeCast3D::get_shape() const {
	return shape;
}

void ShapeCast3D::set_exclude_parent_body(bool in_exclude_parent_body) {
	if (exclude_parent_body == in_exclude_parent_body) {
		return;
	}
	exclude_parent_body = in_exclude_parent_body;

	if (!is_inside_stage()) {
		return;
	}
	if (Object::cast_to<CollisionObject3D>(get_parent())) {
		if (exclude_parent_body) {
			exclude.insert(Object::cast_to<CollisionObject3D>(get_parent())->get_rid());
		} else {
			exclude.erase(Object::cast_to<CollisionObject3D>(get_parent())->get_rid());
		}
	}
}

bool ShapeCast3D::get_exclude_parent_body() const {
	return exclude_parent_body;
}

void ShapeCast3D::_update_shapecast_state() {
	result.clear();

	RETURN_IF_MSG(shape.is_null(), "Null reference to shape. ShapeCast3D requires a Shape3D to sweep for collisions.");

	Ref<World3D> w3d = get_world_3d();
	RETURN_IF(w3d.is_null());

	PhysicsDirectSpaceState3D *dss = PhysicsSystem3D::get_singleton()->space_get_direct_state(w3d->get_space());
	RETURN_IF_NULL(dss);

	Transform3D gt = get_global_transform();

	PS3DT::ShapeParameters params;
	params.shape_rid = shape_rid;
	params.transform = gt;
	params.motion = gt.basis.xform(target_position);
	params.margin = margin;
	params.exclude = exclude;
	params.collision_mask = collision_mask;
	params.collide_with_bodies = collide_with_bodies;
	params.collide_with_areas = collide_with_areas;

	collision_safe_fraction = 0.0;
	collision_unsafe_fraction = 0.0;

	if (target_position != Vector3()) {
		dss->cast_motion(params, collision_safe_fraction, collision_unsafe_fraction);
		if (collision_unsafe_fraction < 1.0) {
			// Move shape transform to the point of impact,
			// so we can collect contact info at that point.
			gt.set_origin(gt.get_origin() + params.motion * (collision_unsafe_fraction + CMP_EPSILON));
			params.transform = gt;
		}
	}
	// Regardless of whether the shape is stuck or it's moved along
	// the motion vector, we'll only consider static collisions from now on.
	params.motion = Vector3();

	bool intersected = true;
	while (intersected && result.size() < max_results) {
		PS3DT::ShapeRestInfo info;
		intersected = dss->rest_info(params, &info);
		if (intersected) {
			result.push_back(info);
			params.exclude.insert(info.rid);
		}
	}
	collided = !result.is_empty();
}

void ShapeCast3D::force_shapecast_update() {
	_update_shapecast_state();
}

void ShapeCast3D::add_exception_rid(const RID &in_rid) {
	exclude.insert(in_rid);
}

void ShapeCast3D::add_exception(RequiredParam<const CollisionObject3D> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL_MSG(node, in_node_arg, "The passed Entity must be an instance of CollisionObject3D.");
	add_exception_rid(node->get_rid());
}

void ShapeCast3D::remove_exception_rid(const RID &in_rid) {
	exclude.erase(in_rid);
}

void ShapeCast3D::remove_exception(RequiredParam<const CollisionObject3D> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL_MSG(node, in_node_arg, "The passed Entity must be an instance of CollisionObject3D.");
	remove_exception_rid(node->get_rid());
}

void ShapeCast3D::clear_exceptions() {
	exclude.clear();
}

void ShapeCast3D::set_collide_with_areas(bool in_clip) {
	collide_with_areas = in_clip;
}

bool ShapeCast3D::is_collide_with_areas_enabled() const {
	return collide_with_areas;
}

void ShapeCast3D::set_collide_with_bodies(bool in_clip) {
	collide_with_bodies = in_clip;
}

bool ShapeCast3D::is_collide_with_bodies_enabled() const {
	return collide_with_bodies;
}

Array ShapeCast3D::get_collision_result() const {
	Array ret;

	for (int i = 0; i < result.size(); ++i) {
		const PS3DT::ShapeRestInfo &sri = result[i];

		Dictionary col;
		col["point"] = sri.point;
		col["normal"] = sri.normal;
		col["rid"] = sri.rid;
		col["collider"] = ObjectRegistry::get_instance(sri.collider_id);
		col["collider_id"] = sri.collider_id;
		col["shape"] = sri.shape;
		col["linear_velocity"] = sri.linear_velocity;

		ret.push_back(col);
	}
	return ret;
}

void ShapeCast3D::_update_debug_shape_vertices() {
	debug_shape_vertices.clear();
	debug_line_vertices.clear();

	if (shape.is_valid()) {
		debug_shape_vertices.append_array(shape->get_debug_mesh_lines());
		for (int i = 0; i < debug_shape_vertices.size(); i++) {
			debug_shape_vertices.set(i, debug_shape_vertices[i] + Vector3(target_position * get_closest_collision_safe_fraction()));
		}
	}

	if (target_position == Vector3()) {
		return;
	}

	debug_line_vertices.push_back(Vector3());
	debug_line_vertices.push_back(target_position);
}

const Vector<Vector3> &ShapeCast3D::get_debug_shape_vertices() const {
	return debug_shape_vertices;
}

const Vector<Vector3> &ShapeCast3D::get_debug_line_vertices() const {
	return debug_line_vertices;
}

void ShapeCast3D::set_debug_shape_custom_color(const Color &in_color) {
	debug_shape_custom_color = in_color;
	if (debug_material.is_valid()) {
		_update_debug_shape_material();
	}
}

Ref<StandardMaterial3D> ShapeCast3D::get_debug_material() {
	_update_debug_shape_material();
	return debug_material;
}

const Color &ShapeCast3D::get_debug_shape_custom_color() const {
	return debug_shape_custom_color;
}

void ShapeCast3D::_create_debug_shape() {
	_update_debug_shape_material();

	if (!debug_instance.is_valid()) {
		debug_instance = RenderingSystem::get_singleton()->instance_create();
	}

	if (debug_mesh.is_null()) {
		debug_mesh.instantiate();
	}
}

void ShapeCast3D::_update_debug_shape_material(bool in_check_collision) {
	if (debug_material.is_null()) {
		Ref<StandardMaterial3D> material = heap_new(StandardMaterial3D);
		debug_material = material;

		material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
		material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
		// Use double-sided rendering so that the RayCast can be seen if the camera is inside.
		material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	}

	Color color = debug_shape_custom_color;
	if (color == Color(0.0, 0.0, 0.0)) {
		// Use the default debug shape color defined in the Project Settings.
		color = get_stage()->get_debug_collisions_color();
	}

	if (in_check_collision && collided) {
		if ((color.get_h() < 0.055 || color.get_h() > 0.945) && color.get_s() > 0.5 && color.get_v() > 0.5) {
			// If base color is already quite reddish, highlight collision with green color
			color = Color(0.0, 1.0, 0.0, color.a);
		} else {
			// Else, highlight collision with red color
			color = Color(1.0, 0, 0, color.a);
		}
	}

	Ref<StandardMaterial3D> material = static_cast<Ref<StandardMaterial3D>>(debug_material);
	material->set_albedo(color);
}

void ShapeCast3D::_update_debug_shape() {
	if (!enabled) {
		return;
	}

	if (!debug_instance.is_valid()) {
		_create_debug_shape();
	}

	_update_debug_shape_vertices();

	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	if (!debug_instance.is_valid() || debug_mesh.is_null()) {
		return;
	}

	debug_mesh->clear_surfaces();

	Array a;
	a.resize(Mesh::ARRAY_MAX);

	uint32_t flags = 0;
	int surface_count = 0;

	if (!debug_shape_vertices.is_empty()) {
		a[Mesh::ARRAY_VERTEX] = debug_shape_vertices;
		debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, a, Array(), Dictionary(), flags);
		debug_mesh->surface_set_material(surface_count, debug_material);
		++surface_count;
	}

	if (!debug_line_vertices.is_empty()) {
		a[Mesh::ARRAY_VERTEX] = debug_line_vertices;
		debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, a, Array(), Dictionary(), flags);
		debug_mesh->surface_set_material(surface_count, debug_material);
		++surface_count;
	}

	RenderingSystem::get_singleton()->instance_set_base(debug_instance, debug_mesh->get_rid());
	if (is_inside_stage()) {
		RenderingSystem::get_singleton()->instance_set_scenario(debug_instance, get_world_3d()->get_scenario());
		RenderingSystem::get_singleton()->instance_set_visible(debug_instance, is_visible_in_stage());
		RenderingSystem::get_singleton()->instance_set_transform(debug_instance, get_global_transform());
	}
}

void ShapeCast3D::_clear_debug_shape() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (debug_instance.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_instance);
		debug_instance = RID();
	}
	if (debug_mesh.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_mesh->get_rid());
		debug_mesh = Ref<ArrayMesh>();
	}
}

void ShapeCast3D::_physics_debug_changed() {
	if (PhysicsSystem3D::get_singleton()->debug_is_enabled()) {
		_update_debug_shape();
	} else {
		_clear_debug_shape();
	}
}

ShapeCast3D::ShapeCast3D() {
#ifdef DEBUG_ENABLED
	PhysicsSystem3D::get_singleton()->connect("_debug_changed", member_callable(this, &ShapeCast3D::_physics_debug_changed));
#endif
}
