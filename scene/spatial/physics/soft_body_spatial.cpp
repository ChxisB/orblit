/**************************************************************************/
/*  soft_body_spatial.cpp                                                      */

#include "soft_body_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/physics/physics_body_spatial.h"
#include "systems/rendering/rendering_system.h"

SoftBodyRenderingSystemHandler::SoftBodyRenderingSystemHandler() {}

void SoftBodyRenderingSystemHandler::prepare(RID in_mesh, int in_surface) {
	clear();

	RETURN_IF(!in_mesh.is_valid());

	mesh = in_mesh;
	surface = in_surface;

	RenderingSystemTypes::SurfaceData surface_data = RS::get_singleton()->mesh_get_surface(mesh, surface);

	uint32_t surface_offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vertex_stride;
	uint32_t normal_tangent_stride;
	uint32_t attrib_stride;
	uint32_t skin_stride;
	RS::get_singleton()->mesh_surface_make_offsets_from_format(surface_data.format, surface_data.vertex_count, surface_data.index_count, surface_offsets, vertex_stride, normal_tangent_stride, attrib_stride, skin_stride);

	buffer = surface_data.vertex_data;
	stride = vertex_stride;
	normal_stride = normal_tangent_stride;
	offset_vertices = surface_offsets[RenderingSystemEnums::ARRAY_VERTEX];
	offset_normal = surface_offsets[RenderingSystemEnums::ARRAY_NORMAL];
}

void SoftBodyRenderingSystemHandler::clear() {
	buffer.resize(0);
	stride = 0;
	normal_stride = 0;
	offset_vertices = 0;
	offset_normal = 0;

	surface = 0;
	mesh = RID();
}

void SoftBodyRenderingSystemHandler::open() {
	write_buffer = buffer.ptrw();
}

void SoftBodyRenderingSystemHandler::close() {
	write_buffer = nullptr;
}

void SoftBodyRenderingSystemHandler::commit_changes() {
	RS::get_singleton()->mesh_surface_update_vertex_region(mesh, surface, 0, buffer);
}

void SoftBodyRenderingSystemHandler::set_vertex(int in_vertex_id, const Vector3 &in_vertex) {
	float *vertex_buffer = reinterpret_cast<float *>(write_buffer + in_vertex_id * stride + offset_vertices);
	*vertex_buffer++ = (float)in_vertex.x;
	*vertex_buffer++ = (float)in_vertex.y;
	*vertex_buffer++ = (float)in_vertex.z;
}

void SoftBodyRenderingSystemHandler::set_normal(int in_vertex_id, const Vector3 &in_normal) {
	Vector2 res = in_normal.octahedron_encode();
	uint32_t value = 0;
	value |= (uint16_t)CLAMP(res.x * 65535, 0, 65535);
	value |= (uint16_t)CLAMP(res.y * 65535, 0, 65535) << 16;
	memcpy(&write_buffer[in_vertex_id * normal_stride + offset_normal], &value, sizeof(uint32_t));
}

void SoftBodyRenderingSystemHandler::set_aabb(const AABB &in_aabb_arg) {
	RS::get_singleton()->mesh_set_custom_aabb(mesh, in_aabb_arg);
}

SoftBody3D::PinnedPoint::PinnedPoint() {
}

SoftBody3D::PinnedPoint::PinnedPoint(const PinnedPoint &obj_tocopy) {
	point_index = obj_tocopy.point_index;
	spatial_attachment_path = obj_tocopy.spatial_attachment_path;
	spatial_attachment = obj_tocopy.spatial_attachment;
	offset = obj_tocopy.offset;
}

void SoftBody3D::PinnedPoint::operator=(const PinnedPoint &obj) {
	point_index = obj.point_index;
	spatial_attachment_path = obj.spatial_attachment_path;
	spatial_attachment = obj.spatial_attachment;
	offset = obj.offset;
}

void SoftBody3D::_update_pickable() {
	if (!is_inside_stage()) {
		return;
	}
	bool pickable = ray_pickable && is_visible_in_stage();
	PhysicsSystem3D::get_singleton()->soft_body_set_ray_pickable(physics_rid, pickable);
}

bool SoftBody3D::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;
	String which = name.get_slicec('/', 0);

	if ("pinned_points" == which) {
		return _set_property_pinned_points_indices(in_value);

	} else if ("attachments" == which) {
		int idx = name.get_slicec('/', 1).to_int();
		String what = name.get_slicec('/', 2);

		return _set_property_pinned_points_attachment(idx, what, in_value);
	}

	return false;
}

bool SoftBody3D::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;
	String which = name.get_slicec('/', 0);

	if ("pinned_points" == which) {
		Array arr_ret;
		const int pinned_points_indices_size = pinned_points.size();
		const PinnedPoint *r = pinned_points.ptr();
		arr_ret.resize(pinned_points_indices_size);

		for (int i = 0; i < pinned_points_indices_size; ++i) {
			arr_ret[i] = r[i].point_index;
		}

		out_ret = arr_ret;
		return true;

	} else if ("attachments" == which) {
		int idx = name.get_slicec('/', 1).to_int();
		String what = name.get_slicec('/', 2);

		return _get_property_pinned_points(idx, what, out_ret);
	}

	return false;
}

void SoftBody3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	const int pinned_points_indices_size = pinned_points.size();

	in_list_arg->push_back(PropertyInfo(Variant::PACKED_INT32_ARRAY, PNAME("pinned_points")));

	for (int i = 0; i < pinned_points_indices_size; ++i) {
		const String prefix = vformat("%s/%d/", PNAME("attachments"), i);
		in_list_arg->push_back(PropertyInfo(Variant::INT, prefix + PNAME("point_index")));
		in_list_arg->push_back(PropertyInfo(Variant::ENTITY_PATH, prefix + PNAME("spatial_attachment_path")));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR3, prefix + PNAME("offset")));
	}
}

bool SoftBody3D::_set_property_pinned_points_indices(const Array &in_indices_arg) {
	const int in_indices_size = in_indices_arg.size();

	{ // Remove the pined points on physics server that will be removed by resize
		const PinnedPoint *r = pinned_points.ptr();
		if (in_indices_size < pinned_points.size()) {
			for (int i = pinned_points.size() - 1; i >= in_indices_size; --i) {
				pin_point(r[i].point_index, false);
			}
		}
	}

	pinned_points.resize(in_indices_size);

	PinnedPoint *w = pinned_points.ptrw();
	int point_index;
	for (int i = 0; i < in_indices_size; ++i) {
		point_index = in_indices_arg.get(i);
		if (w[i].point_index != point_index || pinned_points.size() < in_indices_size) {
			bool insert = false;
			if (w[i].point_index != -1 && in_indices_arg.find(w[i].point_index) == -1) {
				pin_point(w[i].point_index, false);
				insert = true;
			}
			w[i].point_index = point_index;
			if (insert) {
				pin_point(w[i].point_index, true, EntityPath(), i);
			} else {
				pin_point(w[i].point_index, true);
			}
		}
	}
	return true;
}

bool SoftBody3D::_set_property_pinned_points_attachment(int in_item, const String &in_what, const Variant &in_value) {
	if (pinned_points.size() <= in_item) {
		return false;
	}

	if ("spatial_attachment_path" == in_what) {
		PinnedPoint *w = pinned_points.ptrw();

		if (is_inside_stage()) {
			member_callable(this, &SoftBody3D::_pin_point_deferred).call_deferred(Variant(w[in_item].point_index), true, in_value);
		} else {
			pin_point(w[in_item].point_index, true, in_value);
			_make_cache_dirty();
		}
	} else if ("offset" == in_what) {
		PinnedPoint *w = pinned_points.ptrw();
		w[in_item].offset = in_value;
	} else {
		return false;
	}

	return true;
}

bool SoftBody3D::_get_property_pinned_points(int in_item, const String &in_what, Variant &out_ret) const {
	if (pinned_points.size() <= in_item) {
		return false;
	}
	const PinnedPoint *r = pinned_points.ptr();

	if ("point_index" == in_what) {
		out_ret = r[in_item].point_index;
	} else if ("spatial_attachment_path" == in_what) {
		out_ret = r[in_item].spatial_attachment_path;
	} else if ("offset" == in_what) {
		out_ret = r[in_item].offset;
	} else {
		return false;
	}

	return true;
}

void SoftBody3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_WORLD: {
			if (Engine::get_singleton()->is_editor_hint()) {
				// I have no idea what this is supposed to do, it's really weird
				// leaving for upcoming PK work on physics
				//add_change_receptor(this);
			}

			RID space = get_world_3d()->get_space();
			PhysicsSystem3D::get_singleton()->soft_body_set_space(physics_rid, space);
			_prepare_physics_system();
		} break;

		case NOTIFICATION_START: {
			if (!parent_collision_ignore.is_empty()) {
				add_collision_exception_with(get_entity(parent_collision_ignore));
			}
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (Engine::get_singleton()->is_editor_hint()) {
				_reset_points_offsets();
				return;
			}

			PhysicsSystem3D::get_singleton()->soft_body_set_transform(physics_rid, get_global_transform());

			set_notify_transform(false);
			// Required to be top level with Transform at center of world in order to modify RenderingSystem only to support custom Transform
			set_as_top_level(true);
			set_transform(Transform3D());
			set_notify_transform(true);
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_pickable();
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			PhysicsSystem3D::get_singleton()->soft_body_set_space(physics_rid, RID());
		} break;

		case NOTIFICATION_DISABLED: {
			if (is_inside_stage() && (disable_mode == DISABLE_MODE_REMOVE)) {
				_prepare_physics_system();
			}
		} break;

		case NOTIFICATION_ENABLED: {
			if (is_inside_stage() && (disable_mode == DISABLE_MODE_REMOVE)) {
				_prepare_physics_system();
			}
		} break;
	}
}

void SoftBody3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_physics_rid"), &SoftBody3D::get_physics_rid);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "collision_mask"), &SoftBody3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &SoftBody3D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "collision_layer"), &SoftBody3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &SoftBody3D::get_collision_layer);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &SoftBody3D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &SoftBody3D::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &SoftBody3D::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &SoftBody3D::get_collision_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_parent_collision_ignore", "parent_collision_ignore"), &SoftBody3D::set_parent_collision_ignore);
	ClassRegistry::bind_method(D_METHOD("get_parent_collision_ignore"), &SoftBody3D::get_parent_collision_ignore);

	ClassRegistry::bind_method(D_METHOD("set_disable_mode", "mode"), &SoftBody3D::set_disable_mode);
	ClassRegistry::bind_method(D_METHOD("get_disable_mode"), &SoftBody3D::get_disable_mode);

	ClassRegistry::bind_method(D_METHOD("get_collision_exceptions"), &SoftBody3D::get_collision_exceptions);
	ClassRegistry::bind_method(D_METHOD("add_collision_exception_with", "body"), &SoftBody3D::add_collision_exception_with);
	ClassRegistry::bind_method(D_METHOD("remove_collision_exception_with", "body"), &SoftBody3D::remove_collision_exception_with);

	ClassRegistry::bind_method(D_METHOD("set_simulation_precision", "simulation_precision"), &SoftBody3D::set_simulation_precision);
	ClassRegistry::bind_method(D_METHOD("get_simulation_precision"), &SoftBody3D::get_simulation_precision);

	ClassRegistry::bind_method(D_METHOD("set_total_mass", "mass"), &SoftBody3D::set_total_mass);
	ClassRegistry::bind_method(D_METHOD("get_total_mass"), &SoftBody3D::get_total_mass);

	ClassRegistry::bind_method(D_METHOD("set_linear_stiffness", "linear_stiffness"), &SoftBody3D::set_linear_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_linear_stiffness"), &SoftBody3D::get_linear_stiffness);

	ClassRegistry::bind_method(D_METHOD("set_shrinking_factor", "shrinking_factor"), &SoftBody3D::set_shrinking_factor);
	ClassRegistry::bind_method(D_METHOD("get_shrinking_factor"), &SoftBody3D::get_shrinking_factor);

	ClassRegistry::bind_method(D_METHOD("set_pressure_coefficient", "pressure_coefficient"), &SoftBody3D::set_pressure_coefficient);
	ClassRegistry::bind_method(D_METHOD("get_pressure_coefficient"), &SoftBody3D::get_pressure_coefficient);

	ClassRegistry::bind_method(D_METHOD("set_damping_coefficient", "damping_coefficient"), &SoftBody3D::set_damping_coefficient);
	ClassRegistry::bind_method(D_METHOD("get_damping_coefficient"), &SoftBody3D::get_damping_coefficient);

	ClassRegistry::bind_method(D_METHOD("set_drag_coefficient", "drag_coefficient"), &SoftBody3D::set_drag_coefficient);
	ClassRegistry::bind_method(D_METHOD("get_drag_coefficient"), &SoftBody3D::get_drag_coefficient);

	ClassRegistry::bind_method(D_METHOD("get_point_transform", "point_index"), &SoftBody3D::get_point_transform);

	ClassRegistry::bind_method(D_METHOD("apply_impulse", "point_index", "impulse"), &SoftBody3D::apply_impulse);
	ClassRegistry::bind_method(D_METHOD("apply_force", "point_index", "force"), &SoftBody3D::apply_force);
	ClassRegistry::bind_method(D_METHOD("apply_central_impulse", "impulse"), &SoftBody3D::apply_central_impulse);
	ClassRegistry::bind_method(D_METHOD("apply_central_force", "force"), &SoftBody3D::apply_central_force);

	ClassRegistry::bind_method(D_METHOD("set_point_pinned", "point_index", "pinned", "attachment_path", "insert_at"), &SoftBody3D::pin_point, DEFVAL(EntityPath()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("is_point_pinned", "point_index"), &SoftBody3D::is_point_pinned);

	ClassRegistry::bind_method(D_METHOD("get_point_count"), &SoftBody3D::get_point_count);

	ClassRegistry::bind_method(D_METHOD("set_ray_pickable", "ray_pickable"), &SoftBody3D::set_ray_pickable);
	ClassRegistry::bind_method(D_METHOD("is_ray_pickable"), &SoftBody3D::is_ray_pickable);

	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "parent_collision_ignore", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "CollisionObject3D"), "set_parent_collision_ignore", "get_parent_collision_ignore");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "simulation_precision", PROPERTY_HINT_RANGE, "1,100,1"), "set_simulation_precision", "get_simulation_precision");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "total_mass", PROPERTY_HINT_RANGE, "0.001,1000,0.001,or_greater,exp,suffix:kg"), "set_total_mass", "get_total_mass");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "linear_stiffness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_linear_stiffness", "get_linear_stiffness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shrinking_factor", PROPERTY_HINT_RANGE, "-1,1,0.01,or_less,or_greater"), "set_shrinking_factor", "get_shrinking_factor");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pressure_coefficient"), "set_pressure_coefficient", "get_pressure_coefficient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping_coefficient", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "set_damping_coefficient", "get_damping_coefficient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_coefficient", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_drag_coefficient", "get_drag_coefficient");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ray_pickable"), "set_ray_pickable", "is_ray_pickable");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "point_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_point_count");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "disable_mode", PROPERTY_HINT_ENUM, "Remove,KeepActive"), "set_disable_mode", "get_disable_mode");

	BIND_ENUM_VALUE(DISABLE_MODE_REMOVE);
	BIND_ENUM_VALUE(DISABLE_MODE_KEEP_ACTIVE);
}

PackedStringArray SoftBody3D::get_configuration_warnings() const {
	PackedStringArray warnings = MeshInstance3D::get_configuration_warnings();

	if (mesh.is_null()) {
		warnings.push_back(RTR("This body will be ignored until you set a mesh."));
	}

	return warnings;
}

void SoftBody3D::_update_physics_system() {
	if (!simulation_started) {
		return;
	}

	_update_cache_pin_points_datas();
	// Submit bone attachment
	const int pinned_points_indices_size = pinned_points.size();
	const PinnedPoint *r = pinned_points.ptr();
	for (int i = 0; i < pinned_points_indices_size; ++i) {
		if (r[i].spatial_attachment) {
			PhysicsSystem3D::get_singleton()->soft_body_move_point(physics_rid, r[i].point_index, r[i].spatial_attachment->get_global_transform().xform(r[i].offset));
		}
	}
}

void SoftBody3D::_draw_soft_mesh() {
	if (mesh.is_null()) {
		return;
	}

	RID mesh_rid = mesh->get_rid();
	if (owned_mesh != mesh_rid) {
		_become_mesh_owner();
		mesh_rid = mesh->get_rid();
		PhysicsSystem3D::get_singleton()->soft_body_set_mesh(physics_rid, mesh_rid);
	}

	if (!rendering_system_handler->is_ready(mesh_rid)) {
		rendering_system_handler->prepare(mesh_rid, 0);

		/// Necessary in order to render the mesh correctly (Soft body nodes are in global space)
		simulation_started = true;
		member_callable((Entity3D *)this, &Entity3D::set_as_top_level).call_deferred(true);
		member_callable((Entity3D *)this, &Entity3D::set_transform).call_deferred(Transform3D());
	}

	_update_physics_system();

	rendering_system_handler->open();
	PhysicsSystem3D::get_singleton()->soft_body_update_rendering_system(physics_rid, rendering_system_handler);
	rendering_system_handler->close();

	rendering_system_handler->commit_changes();
}

void SoftBody3D::_prepare_physics_system() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		if (mesh.is_valid()) {
			PhysicsSystem3D::get_singleton()->soft_body_set_mesh(physics_rid, mesh->get_rid());
		} else {
			PhysicsSystem3D::get_singleton()->soft_body_set_mesh(physics_rid, RID());
		}

		return;
	}
#endif

	if (mesh.is_valid() && (is_enabled() || (disable_mode != DISABLE_MODE_REMOVE))) {
		RID mesh_rid = mesh->get_rid();
		if (owned_mesh != mesh_rid) {
			_become_mesh_owner();
			mesh_rid = mesh->get_rid();
		}
		PhysicsSystem3D::get_singleton()->soft_body_set_mesh(physics_rid, mesh_rid);
		RS::get_singleton()->connect("frame_pre_draw", member_callable(this, &SoftBody3D::_draw_soft_mesh));
	} else {
		PhysicsSystem3D::get_singleton()->soft_body_set_mesh(physics_rid, RID());
		if (RS::get_singleton()->is_connected("frame_pre_draw", member_callable(this, &SoftBody3D::_draw_soft_mesh))) {
			RS::get_singleton()->disconnect("frame_pre_draw", member_callable(this, &SoftBody3D::_draw_soft_mesh));
		}
	}
}

void SoftBody3D::_become_mesh_owner() {
	Vector<Ref<Material>> copy_materials;
	copy_materials.append_array(surface_override_materials);

	RETURN_IF(!mesh->get_surface_count());

	// Get current mesh array and create new mesh array with necessary flag for SoftBody
	Array surface_arrays = mesh->surface_get_arrays(0);
	Array surface_blend_arrays = mesh->surface_get_blend_shape_arrays(0);
	Dictionary surface_lods = mesh->surface_get_lods(0);
	uint32_t surface_format = mesh->surface_get_format(0);

	surface_format |= Mesh::ARRAY_FLAG_USE_DYNAMIC_UPDATE;
	surface_format &= ~Mesh::ARRAY_FLAG_COMPRESS_ATTRIBUTES;

	Ref<ArrayMesh> soft_mesh;
	soft_mesh.instantiate();
	soft_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface_arrays, surface_blend_arrays, surface_lods, surface_format);
	soft_mesh->surface_set_material(0, mesh->surface_get_material(0));

	set_mesh(soft_mesh);

	for (int i = copy_materials.size() - 1; 0 <= i; --i) {
		set_surface_override_material(i, copy_materials[i]);
	}

	owned_mesh = soft_mesh->get_rid();
}

void SoftBody3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	PhysicsSystem3D::get_singleton()->soft_body_set_collision_mask(physics_rid, in_mask_arg);
}

uint32_t SoftBody3D::get_collision_mask() const {
	return collision_mask;
}

void SoftBody3D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	PhysicsSystem3D::get_singleton()->soft_body_set_collision_layer(physics_rid, in_layer);
}

uint32_t SoftBody3D::get_collision_layer() const {
	return collision_layer;
}

void SoftBody3D::set_collision_layer_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t collision_layer_new = get_collision_layer();
	if (in_value) {
		collision_layer_new |= 1 << (in_layer_number - 1);
	} else {
		collision_layer_new &= ~(1 << (in_layer_number - 1));
	}
	set_collision_layer(collision_layer_new);
}

bool SoftBody3D::get_collision_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_layer() & (1 << (in_layer_number - 1));
}

void SoftBody3D::set_collision_mask_value(int in_layer_number, bool in_value) {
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

bool SoftBody3D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

void SoftBody3D::set_disable_mode(DisableMode in_mode) {
	if (disable_mode == in_mode) {
		return;
	}

	disable_mode = in_mode;

	if (mesh.is_valid() && is_inside_stage() && !is_enabled()) {
		_prepare_physics_system();
	}
}

SoftBody3D::DisableMode SoftBody3D::get_disable_mode() const {
	return disable_mode;
}

void SoftBody3D::set_parent_collision_ignore(const EntityPath &in_parent_collision_ignore) {
	parent_collision_ignore = in_parent_collision_ignore;
}

const EntityPath &SoftBody3D::get_parent_collision_ignore() const {
	return parent_collision_ignore;
}

void SoftBody3D::set_pinned_points_indices(Vector<SoftBody3D::PinnedPoint> in_pinned_points_indices) {
	pinned_points = in_pinned_points_indices;
	for (int i = pinned_points.size() - 1; 0 <= i; --i) {
		pin_point(in_pinned_points_indices[i].point_index, true);
	}
}

Vector<SoftBody3D::PinnedPoint> SoftBody3D::get_pinned_points_indices() {
	return pinned_points;
}

TypedArray<PhysicsBody3D> SoftBody3D::get_collision_exceptions() {
	List<RID> exceptions;
	PhysicsSystem3D::get_singleton()->soft_body_get_collision_exceptions(physics_rid, &exceptions);
	TypedArray<PhysicsBody3D> ret;
	for (const RID &body : exceptions) {
		ObjectID instance_id = PhysicsSystem3D::get_singleton()->body_get_object_instance_id(body);
		Object *obj = ObjectRegistry::get_instance(instance_id);
		PhysicsBody3D *physics_body = Object::cast_to<PhysicsBody3D>(obj);
		ret.append(physics_body);
	}
	return ret;
}

void SoftBody3D::add_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	CollisionObject3D *collision_object = Object::cast_to<CollisionObject3D>(node);
	RETURN_IF_NULL_MSG(collision_object, "Collision exception only works between two nodes that inherit from CollisionObject3D (such as Area3D or PhysicsBody3D).");
	PhysicsSystem3D::get_singleton()->soft_body_add_collision_exception(physics_rid, collision_object->get_rid());
}

void SoftBody3D::remove_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	CollisionObject3D *collision_object = Object::cast_to<CollisionObject3D>(node);
	RETURN_IF_NULL_MSG(collision_object, "Collision exception only works between two nodes that inherit from CollisionObject3D (such as Area3D or PhysicsBody3D).");
	PhysicsSystem3D::get_singleton()->soft_body_remove_collision_exception(physics_rid, collision_object->get_rid());
}

int SoftBody3D::get_simulation_precision() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_simulation_precision(physics_rid);
}

void SoftBody3D::set_simulation_precision(int in_simulation_precision) {
	PhysicsSystem3D::get_singleton()->soft_body_set_simulation_precision(physics_rid, in_simulation_precision);
}

real_t SoftBody3D::get_total_mass() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_total_mass(physics_rid);
}

void SoftBody3D::set_total_mass(real_t in_total_mass) {
	PhysicsSystem3D::get_singleton()->soft_body_set_total_mass(physics_rid, in_total_mass);
}

void SoftBody3D::set_linear_stiffness(real_t in_linear_stiffness) {
	PhysicsSystem3D::get_singleton()->soft_body_set_linear_stiffness(physics_rid, in_linear_stiffness);
}

real_t SoftBody3D::get_linear_stiffness() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_linear_stiffness(physics_rid);
}

void SoftBody3D::set_shrinking_factor(real_t in_shrinking_factor) {
	PhysicsSystem3D::get_singleton()->soft_body_set_shrinking_factor(physics_rid, in_shrinking_factor);
}

real_t SoftBody3D::get_shrinking_factor() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_shrinking_factor(physics_rid);
}

real_t SoftBody3D::get_pressure_coefficient() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_pressure_coefficient(physics_rid);
}

void SoftBody3D::set_pressure_coefficient(real_t in_pressure_coefficient) {
	PhysicsSystem3D::get_singleton()->soft_body_set_pressure_coefficient(physics_rid, in_pressure_coefficient);
}

real_t SoftBody3D::get_damping_coefficient() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_damping_coefficient(physics_rid);
}

void SoftBody3D::set_damping_coefficient(real_t in_damping_coefficient) {
	PhysicsSystem3D::get_singleton()->soft_body_set_damping_coefficient(physics_rid, in_damping_coefficient);
}

real_t SoftBody3D::get_drag_coefficient() {
	return PhysicsSystem3D::get_singleton()->soft_body_get_drag_coefficient(physics_rid);
}

void SoftBody3D::set_drag_coefficient(real_t in_drag_coefficient) {
	PhysicsSystem3D::get_singleton()->soft_body_set_drag_coefficient(physics_rid, in_drag_coefficient);
}

Vector3 SoftBody3D::get_point_transform(int in_point_index) {
	return PhysicsSystem3D::get_singleton()->soft_body_get_point_global_position(physics_rid, in_point_index);
}

int SoftBody3D::get_point_count() const {
	if (mesh.is_null()) {
		return 0;
	}

	const int vertex_count = mesh->surface_get_array_len(0);
	RETURN_VALUE_IF(vertex_count < 0, 0);
	return vertex_count;
}

void SoftBody3D::apply_impulse(int in_point_index, const Vector3 &in_impulse) {
	PhysicsSystem3D::get_singleton()->soft_body_apply_point_impulse(physics_rid, in_point_index, in_impulse);
}

void SoftBody3D::apply_force(int in_point_index, const Vector3 &in_force) {
	PhysicsSystem3D::get_singleton()->soft_body_apply_point_force(physics_rid, in_point_index, in_force);
}

void SoftBody3D::apply_central_impulse(const Vector3 &in_impulse) {
	PhysicsSystem3D::get_singleton()->soft_body_apply_central_impulse(physics_rid, in_impulse);
}

void SoftBody3D::apply_central_force(const Vector3 &in_force) {
	PhysicsSystem3D::get_singleton()->soft_body_apply_central_force(physics_rid, in_force);
}

void SoftBody3D::pin_point(int in_point_index, bool pin, const EntityPath &in_spatial_attachment_path, int in_insert_at) {
	RETURN_IF_MSG(in_insert_at < -1 || in_insert_at >= pinned_points.size(), "Invalid index for pin point insertion position.");
	_pin_point_on_physics_system(in_point_index, pin);
	if (pin) {
		_add_pinned_point(in_point_index, in_spatial_attachment_path, in_insert_at);
	} else {
		_remove_pinned_point(in_point_index);
	}
}

void SoftBody3D::_pin_point_deferred(int in_point_index, bool pin, const EntityPath in_spatial_attachment_path) {
	pin_point(in_point_index, pin, in_spatial_attachment_path);
	_make_cache_dirty();
}

bool SoftBody3D::is_point_pinned(int in_point_index) const {
	return -1 != _has_pinned_point(in_point_index);
}

void SoftBody3D::set_ray_pickable(bool in_ray_pickable) {
	ray_pickable = in_ray_pickable;
	_update_pickable();
}

bool SoftBody3D::is_ray_pickable() const {
	return ray_pickable;
}

SoftBody3D::SoftBody3D() :
		physics_rid(PhysicsSystem3D::get_singleton()->soft_body_create()) {
	rendering_system_handler = heap_new(SoftBodyRenderingSystemHandler);
	PhysicsSystem3D::get_singleton()->body_attach_object_instance_id(physics_rid, get_instance_id());
}

SoftBody3D::~SoftBody3D() {
	heap_delete(rendering_system_handler);
	RETURN_IF_NULL(PhysicsSystem3D::get_singleton());
	PhysicsSystem3D::get_singleton()->free_rid(physics_rid);
}

void SoftBody3D::_make_cache_dirty() {
	pinned_points_cache_dirty = true;
}

void SoftBody3D::_update_cache_pin_points_datas() {
	if (!pinned_points_cache_dirty) {
		return;
	}

	pinned_points_cache_dirty = false;

	PinnedPoint *w = pinned_points.ptrw();
	for (int i = pinned_points.size() - 1; 0 <= i; --i) {
		if (!w[i].spatial_attachment_path.is_empty()) {
			w[i].spatial_attachment = Object::cast_to<Entity3D>(get_entity(w[i].spatial_attachment_path));
		}
	}
}

void SoftBody3D::_pin_point_on_physics_system(int in_point_index, bool pin) {
	PhysicsSystem3D::get_singleton()->soft_body_pin_point(physics_rid, in_point_index, pin);
}

void SoftBody3D::_add_pinned_point(int in_point_index, const EntityPath &in_spatial_attachment_path, int in_insert_at) {
	SoftBody3D::PinnedPoint *pinned_point;
	if (-1 == _get_pinned_point(in_point_index, pinned_point)) {
		// Create new
		PinnedPoint pp;
		pp.point_index = in_point_index;
		pp.spatial_attachment_path = in_spatial_attachment_path;

		if (!in_spatial_attachment_path.is_empty() && has_entity(in_spatial_attachment_path)) {
			pp.spatial_attachment = Object::cast_to<Entity3D>(get_entity(in_spatial_attachment_path));
			pp.offset = (pp.spatial_attachment->get_global_transform().affine_inverse() * get_global_transform()).xform(PhysicsSystem3D::get_singleton()->soft_body_get_point_global_position(physics_rid, pp.point_index));
		}

		if (in_insert_at != -1) {
			pinned_points.insert(in_insert_at, pp);
		} else {
			pinned_points.push_back(pp);
		}

	} else {
		pinned_point->point_index = in_point_index;
		pinned_point->spatial_attachment_path = in_spatial_attachment_path;

		if (!in_spatial_attachment_path.is_empty() && has_entity(in_spatial_attachment_path)) {
			Entity3D *attachment_node = Object::cast_to<Entity3D>(get_entity(in_spatial_attachment_path));

			RETURN_IF_NULL_MSG(attachment_node, "Attachment node path is invalid.");

			pinned_point->spatial_attachment = attachment_node;
			pinned_point->offset = (pinned_point->spatial_attachment->get_global_transform().affine_inverse() * get_global_transform()).xform(PhysicsSystem3D::get_singleton()->soft_body_get_point_global_position(physics_rid, pinned_point->point_index));
		}
	}
}

void SoftBody3D::_reset_points_offsets() {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	const PinnedPoint *r = pinned_points.ptr();
	PinnedPoint *w = pinned_points.ptrw();
	for (int i = pinned_points.size() - 1; 0 <= i; --i) {
		if (!r[i].spatial_attachment) {
			if (!r[i].spatial_attachment_path.is_empty() && has_entity(r[i].spatial_attachment_path)) {
				w[i].spatial_attachment = Object::cast_to<Entity3D>(get_entity(r[i].spatial_attachment_path));
			}
		}

		if (!r[i].spatial_attachment) {
			continue;
		}

		w[i].offset = (r[i].spatial_attachment->get_global_transform().affine_inverse() * get_global_transform()).xform(PhysicsSystem3D::get_singleton()->soft_body_get_point_global_position(physics_rid, r[i].point_index));
	}
}

void SoftBody3D::_remove_pinned_point(int in_point_index) {
	const int id(_has_pinned_point(in_point_index));
	if (-1 != id) {
		pinned_points.remove_at(id);
	}
}

int SoftBody3D::_get_pinned_point(int in_point_index, SoftBody3D::PinnedPoint *&out_point) const {
	const int id = _has_pinned_point(in_point_index);
	if (-1 == id) {
		out_point = nullptr;
		return -1;
	} else {
		out_point = const_cast<SoftBody3D::PinnedPoint *>(&pinned_points.ptr()[id]);
		return id;
	}
}

int SoftBody3D::_has_pinned_point(int in_point_index) const {
	const PinnedPoint *r = pinned_points.ptr();
	for (int i = pinned_points.size() - 1; 0 <= i; --i) {
		if (in_point_index == r[i].point_index) {
			return i;
		}
	}
	return -1;
}
