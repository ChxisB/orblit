/**************************************************************************/
/*  entity_spatial.cpp                                                         */

#include "entity_spatial.h"

#include "core/config/engine.h"
#include "core/math/transform_interpolator.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/property_utils.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

/*

 possible algorithms:

 Algorithm 1: (current)

 definition of invalidation: global is invalid

 1) If a node sets a LOCAL, it produces an invalidation of everything above
 .  a) If above is invalid, don't keep invalidating upwards
 2) If a node sets a GLOBAL, it is converted to LOCAL (and forces validation of everything pending below)

 drawback: setting/reading globals is useful and used very often, and using affine inverses is slow

---

 Algorithm 2: (no longer current)

 definition of invalidation: NONE dirty, LOCAL dirty, GLOBAL dirty

 1) If a node sets a LOCAL, it must climb the tree and set it as GLOBAL dirty
 .  a) marking GLOBALs as dirty up all the tree must be done always
 2) If a node sets a GLOBAL, it marks local as dirty, and that's all?

 //is clearing the dirty state correct in this case?

 drawback: setting a local down the tree forces many tree walks often

--

future: no idea

 */

Entity3DGizmo::Entity3DGizmo() {
}

void Entity3D::_notify_dirty() {
#ifdef TOOLS_ENABLED
	if ((!data.gizmos.is_empty() || data.notify_transform) && !data.ignore_notification && !xform_change.in_list()) {
#else
	if (data.notify_transform && !data.ignore_notification && !xform_change.in_list()) {

#endif
		get_stage()->xform_change_list.add(&xform_change);
	}
}

void Entity3D::_update_local_transform() const {
	// This function is called when the local transform (data.local_transform) is dirty and the right value is contained in the Euler rotation and scale.
	data.local_transform.basis.set_euler_scale(data.euler_rotation, data.scale, data.euler_rotation_order);
	_clear_dirty_bits(DIRTY_LOCAL_TRANSFORM);
}

void Entity3D::_update_rotation_and_scale() const {
	// This function is called when the Euler rotation (data.euler_rotation) is dirty and the right value is contained in the local transform

	data.scale = data.local_transform.basis.get_scale();
	data.euler_rotation = data.local_transform.basis.get_euler_normalized(data.euler_rotation_order);
	_clear_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE);
}

void Entity3D::_propagate_transform_changed_deferred() {
	if (is_inside_stage() && !xform_change.in_list()) {
		get_stage()->xform_change_list.add(&xform_change);
	}
}

void Entity3D::_propagate_transform_changed(Entity3D *in_origin) {
	if (!is_inside_stage()) {
		return;
	}

	for (uint32_t n = 0; n < data.node3d_children.size(); n++) {
		Entity3D *s = data.node3d_children[n];

		// Don't propagate to a toplevel.
		if (!s->data.top_level) {
			s->_propagate_transform_changed(in_origin);
		}
	}

#ifdef TOOLS_ENABLED
	if ((!data.gizmos.is_empty() || data.notify_transform) && !data.ignore_notification && !xform_change.in_list()) {
#else
	if (data.notify_transform && !data.ignore_notification && !xform_change.in_list()) {
#endif
		// Stage::xform_change_list is not thread safe to modify, and is read by the main thread when processings are done.
		if (Thread::is_main_thread()) {
			get_stage()->xform_change_list.add(&xform_change);
		} else {
			// For any threaded-processed node, add it to xform_change_list on the main thread in a deferred manner.
			member_callable(this, &Entity3D::_propagate_transform_changed_deferred).call_deferred();
		}
	}
	_set_dirty_bits(DIRTY_GLOBAL_TRANSFORM | DIRTY_GLOBAL_INTERPOLATED_TRANSFORM);
}

void Entity3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			ERR_MAIN_THREAD_GUARD;
			RETURN_IF_NULL(get_stage());

			Entity *p = get_parent();
			if (p) {
				data.parent = Object::cast_to<Entity3D>(p);
			}

			if (data.parent) {
				data.index_in_parent = data.parent->data.node3d_children.size();
				data.parent->data.node3d_children.push_back(this);
			} else if (data.index_in_parent != UINT32_MAX) {
				data.index_in_parent = UINT32_MAX;
				PRINT_ERROR("Entity3D ENTER_TREE detected without EXIT_TREE, recovering.");
			}

			if (data.top_level && !Engine::get_singleton()->is_editor_hint()) {
				if (data.parent) {
					if (!data.top_level) {
						data.local_transform = data.parent->get_global_transform() * get_transform();
					} else {
						data.local_transform = get_transform();
					}
					_replace_dirty_mask(DIRTY_EULER_ROTATION_AND_SCALE); // As local transform was updated, rot/scale should be dirty.
				}
			}

			_set_dirty_bits(DIRTY_GLOBAL_TRANSFORM | DIRTY_GLOBAL_INTERPOLATED_TRANSFORM); // Global is always dirty upon entering a scene.
			_notify_dirty();

			notification(NOTIFICATION_ENTER_WORLD);
			_update_visibility_parent(true);

			if (is_inside_stage() && get_stage()->is_physics_interpolation_enabled()) {
				// Always reset FTI when entering tree and update the servers,
				// both for interpolated and non-interpolated nodes,
				// to ensure the server xforms are up to date.
				fti_pump_xform();

				// No need to interpolate as we are doing a reset.
				data.global_transform_interpolated = get_global_transform();

				// Make sure servers are up to date.
				fti_update_systems_xform();

				// As well as a reset based on the transform when adding, the user may change
				// the transform during the first tick / frame, and we want to reset automatically
				// at the end of the frame / tick (unless the user manually called `reset_physics_interpolation()`).
				if (is_physics_interpolated()) {
					get_stage()->get_scene_tree_fti().node_3d_request_reset(this);
				}
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			ERR_MAIN_THREAD_GUARD;

			if (is_inside_stage()) {
				get_stage()->get_scene_tree_fti().node_3d_notify_delete(this);
			}

			notification(NOTIFICATION_EXIT_WORLD, true);
			if (xform_change.in_list()) {
				get_stage()->xform_change_list.remove(&xform_change);
			}

			if (data.parent) {
				if (data.index_in_parent != UINT32_MAX) {
					// Aliases
					uint32_t c = data.index_in_parent;
					LocalVector<Entity3D *> &parent_children = data.parent->data.node3d_children;

					parent_children.remove_at_unordered(c);

					// After unordered remove, we need to inform the moved child
					// what their new id is in the parent children list.
					if (parent_children.size() > c) {
						parent_children[c]->data.index_in_parent = c;
					}
				} else {
					PRINT_ERROR("Entity3D index_in_parent unset at EXIT_TREE.");
				}
			}
			data.index_in_parent = UINT32_MAX;

			data.parent = nullptr;
			_update_visibility_parent(true);
		} break;

		case NOTIFICATION_ENTER_WORLD: {
			ERR_MAIN_THREAD_GUARD;

			data.inside_world = true;
			data.viewport = nullptr;
			Entity *parent = get_parent();
			while (parent && !data.viewport) {
				data.viewport = Object::cast_to<Viewport>(parent);
				parent = parent->get_parent();
			}

			RETURN_IF_NULL(data.viewport);

#ifdef TOOLS_ENABLED
			if (is_part_of_edited_scene() && !data.gizmos_requested) {
				data.gizmos_requested = true;
				get_stage()->call_group_flags(Stage::GROUP_CALL_DEFERRED, SCENE_NAME(_spatial_editor_group), CACHED_NAME("_request_gizmo_for_id"), get_instance_id());
			}
#endif
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			ERR_MAIN_THREAD_GUARD;

#ifdef TOOLS_ENABLED
			clear_gizmos();
#endif

			data.viewport = nullptr;
			data.inside_world = false;
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			RETURN_IF_WRONG_THREAD;

#ifdef TOOLS_ENABLED
			for (int i = 0; i < data.gizmos.size(); i++) {
				data.gizmos.write[i]->transform();
			}
#endif
		} break;

		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			// In most cases, nodes derived from Entity3D will have to already have reset code available for StageFTI,
			// so it makes sense for them to reuse this method rather than respond individually to NOTIFICATION_RESET_PHYSICS_INTERPOLATION,
			// unless they need to perform specific tasks (like changing process modes).
			fti_pump_xform();
			fti_pump_property();

			// Detect whether we are using an identity transform.
			// This is an optimization for faster tree transform concatenation.
			data.fti_is_identity_xform = data.local_transform == Transform3D();
		} break;
		case NOTIFICATION_SUSPENDED:
		case NOTIFICATION_PAUSED: {
			if (is_physics_interpolated_and_enabled()) {
				data.local_transform_prev = get_transform();
			}
		} break;
	}
}

void Entity3D::set_basis(const Basis &in_basis) {
	RETURN_IF_WRONG_THREAD;

	set_transform(Transform3D(in_basis, data.local_transform.origin));
}
void Entity3D::set_quaternion(const Quaternion &in_quaternion) {
	RETURN_IF_WRONG_THREAD;
	if (_test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		// We need the scale part, so if these are dirty, update it
		data.scale = data.local_transform.basis.get_scale();
		_clear_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE);
	}
	data.local_transform.basis = Basis(in_quaternion, data.scale);
	// Rotscale should not be marked dirty because that would cause precision loss issues with the scale. Instead reconstruct rotation now.
	data.euler_rotation = data.local_transform.basis.get_euler_normalized(data.euler_rotation_order);

	_replace_dirty_mask(DIRTY_NONE);

	_propagate_transform_changed(this);
	if (data.notify_local_transform) {
		notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	}
	fti_notify_node_changed();
}

Vector3 Entity3D::get_global_position() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	return get_global_transform().get_origin();
}

Basis Entity3D::get_global_basis() const {
	ERR_READ_THREAD_GUARD_V(Basis());
	return get_global_transform().get_basis();
}

void Entity3D::set_global_position(const Vector3 &in_position) {
	RETURN_IF_WRONG_THREAD;
	Transform3D transform = get_global_transform();
	transform.set_origin(in_position);
	set_global_transform(transform);
}

void Entity3D::set_global_basis(const Basis &in_basis) {
	RETURN_IF_WRONG_THREAD;
	Transform3D transform = get_global_transform();
	transform.set_basis(in_basis);
	set_global_transform(transform);
}

Vector3 Entity3D::get_global_rotation() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	return get_global_transform().get_basis().get_euler_normalized();
}

Vector3 Entity3D::get_global_rotation_degrees() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	Vector3 radians = get_global_rotation();
	return Vector3(Math::rad_to_deg(radians.x), Math::rad_to_deg(radians.y), Math::rad_to_deg(radians.z));
}

void Entity3D::set_global_rotation(const Vector3 &in_euler_rad) {
	RETURN_IF_WRONG_THREAD;
	Transform3D transform = get_global_transform();
	transform.basis = Basis::from_euler(in_euler_rad) * Basis::from_scale(transform.basis.get_scale());
	set_global_transform(transform);
}

void Entity3D::set_global_rotation_degrees(const Vector3 &in_euler_degrees) {
	RETURN_IF_WRONG_THREAD;
	Vector3 radians(Math::deg_to_rad(in_euler_degrees.x), Math::deg_to_rad(in_euler_degrees.y), Math::deg_to_rad(in_euler_degrees.z));
	set_global_rotation(radians);
}

void Entity3D::fti_pump_xform() {
	data.local_transform_prev = get_transform();
}

void Entity3D::fti_notify_node_changed(bool in_transform_changed) {
	if (is_inside_stage()) {
		get_stage()->get_scene_tree_fti().node_3d_notify_changed(*this, in_transform_changed);
	}
}

void Entity3D::set_transform(const Transform3D &in_transform) {
	RETURN_IF_WRONG_THREAD;
	data.local_transform = in_transform;
	_replace_dirty_mask(DIRTY_EULER_ROTATION_AND_SCALE); // Make rot/scale dirty.

	_propagate_transform_changed(this);
	if (data.notify_local_transform) {
		notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	}
	fti_notify_node_changed();
}

Basis Entity3D::get_basis() const {
	ERR_READ_THREAD_GUARD_V(Basis());
	return get_transform().basis;
}

Quaternion Entity3D::get_quaternion() const {
	return get_transform().basis.get_rotation_quaternion();
}

void Entity3D::set_global_transform(const Transform3D &in_transform) {
	RETURN_IF_WRONG_THREAD;
	Transform3D xform = (data.parent && !data.top_level)
			? data.parent->get_global_transform().affine_inverse() * in_transform
			: in_transform;

	set_transform(xform);
}

Transform3D Entity3D::get_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform3D());
	if (_test_dirty_bits(DIRTY_LOCAL_TRANSFORM)) {
		// This update can happen if needed over multiple threads.
		_update_local_transform();
	}

	return data.local_transform;
}

// Visible nodes - get_global_transform_interpolated is cheap.
// Invisible nodes - get_global_transform_interpolated is expensive, try to avoid.
Transform3D Entity3D::get_global_transform_interpolated() const {
	// Pass through if physics interpolation is switched off.
	// This is a convenience, as it allows you to easy turn off interpolation
	// without changing any code.
	if (Stage::is_fti_enabled() && is_inside_stage() && !Engine::get_singleton()->is_in_physics_frame()) {
		// Note that with StageFTI, we may want to calculate interpolated transform for a node
		// with physics interpolation set to OFF, if it has a parent that is ON.

		// Cheap case.
		// We already pre-cache the visible_in_tree for VisualInstances, but NOT for Entity3Ds, so we have to
		// deal with non-VIs the slow way.
		if (Object::cast_to<VisualInstance3D>(this) && _is_vi_visible() && data.fti_global_xform_interp_set) {
			return data.global_transform_interpolated;
		}

		// Find out if visible in tree.
		// If not visible in tree, find the FIRST ancestor that is visible in tree.
		const Entity3D *visible_parent = nullptr;
		const Entity3D *s = this;
		bool visible = true;
		bool visible_in_tree = true;

		while (s) {
			if (!s->data.visible) {
				visible_in_tree = false;
				visible = false;
			} else {
				if (!visible) {
					visible_parent = s;
					visible = true;
				}
			}
			s = s->data.parent;
		}

		// Simplest case, we can return the interpolated xform calculated by StageFTI.
		if (visible_in_tree) {
			return data.fti_global_xform_interp_set ? data.global_transform_interpolated : get_global_transform();
		} else if (visible_parent) {
			// INVISIBLE case. Not visible, but there is a visible ancestor somewhere in the chain.
			if (_get_scene_tree_depth() < 1) {
				// This should not happen unless there a problem has been introduced in the scene tree depth code.
				// Print a non-spammy error and return something reasonable.
				PRINT_ERROR_ONCE("depth is < 1.");
				return get_global_transform();
			}

			// The interpolated xform is not already calculated for invisible nodes, but we can calculate this
			// manually on demand if there is a visible parent.
			// First create the chain (backwards), from the node up to first visible parent.
			const Entity3D **parents = (const Entity3D **)alloca((sizeof(const Entity3D *) * _get_scene_tree_depth()));
			int32_t num_parents = 0;

			s = this;
			while (s) {
				if (s == visible_parent) {
					// Finished.
					break;
				}

				parents[num_parents++] = s;
				s = s->data.parent;
			}

			// Now calculate the interpolated chain forwards.
			float interpolation_fraction = Engine::get_singleton()->get_physics_interpolation_fraction();

			// Seed the xform with the visible parent.
			Transform3D xform = visible_parent->data.fti_global_xform_interp_set ? visible_parent->data.global_transform_interpolated : visible_parent->get_global_transform();
			Transform3D local_interp;

			// Backwards through the list is forwards through the chain through the tree.
			for (int32_t n = num_parents - 1; n >= 0; n--) {
				s = parents[n];

				if (s->is_physics_interpolated()) {
					// Make sure to call `get_transform()` rather than using local_transform directly, because
					// local_transform may be dirty and need updating from rotation / scale.
					TransformInterpolator::interpolate_transform_3d(s->data.local_transform_prev, s->get_transform(), local_interp, interpolation_fraction);
				} else {
					local_interp = s->get_transform();
				}
				xform *= local_interp;
			}

			// We could save this in case of multiple calls,
			// but probably not necessary.
			return xform;
		}
	}

	return get_global_transform();
}

Transform3D Entity3D::get_global_transform() const {
	RETURN_VALUE_IF(!is_inside_stage(), Transform3D());

	/* Due to how threads work at scene level, while this global transform won't be able to be changed from outside a thread,
	 * it is possible that multiple threads can access it while it's dirty from previous work. Due to this, we must ensure that
	 * the dirty/update process is thread safe by utilizing atomic copies.
	 */

	uint32_t dirty = _read_dirty_mask();
	if (dirty & DIRTY_GLOBAL_TRANSFORM) {
		if (dirty & DIRTY_LOCAL_TRANSFORM) {
			_update_local_transform(); // Update local transform atomically.
		}

		Transform3D new_global;
		if (data.parent && !data.top_level) {
			new_global = data.parent->get_global_transform() * data.local_transform;
		} else {
			new_global = data.local_transform;
		}

		if (data.disable_scale) {
			new_global.basis.orthonormalize();
		}

		data.global_transform = new_global;
		_clear_dirty_bits(DIRTY_GLOBAL_TRANSFORM);
	}

	return data.global_transform;
}

#ifdef TOOLS_ENABLED
Transform3D Entity3D::get_global_gizmo_transform() const {
	return get_global_transform();
}

Transform3D Entity3D::get_local_gizmo_transform() const {
	return get_transform();
}
#endif

Entity3D *Entity3D::get_parent_entity_3d() const {
	ERR_READ_THREAD_GUARD_V(nullptr); // This can't be changed on threads anyway.
	if (data.top_level) {
		return nullptr;
	}

	return Object::cast_to<Entity3D>(get_parent());
}

Transform3D Entity3D::get_relative_transform(const Entity *in_parent) const {
	ERR_READ_THREAD_GUARD_V(Transform3D());
	if (in_parent == this) {
		return Transform3D();
	}

	RETURN_VALUE_IF_NULL(data.parent, Transform3D());

	if (in_parent == data.parent) {
		return get_transform();
	} else {
		return data.parent->get_relative_transform(in_parent) * get_transform();
	}
}

void Entity3D::set_position(const Vector3 &in_position) {
	RETURN_IF_WRONG_THREAD;
	data.local_transform.origin = in_position;
	_propagate_transform_changed(this);
	if (data.notify_local_transform) {
		notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	}
	fti_notify_node_changed();
}

void Entity3D::set_rotation_edit_mode(RotationEditMode in_mode) {
	RETURN_IF_WRONG_THREAD;
	if (data.rotation_edit_mode == in_mode) {
		return;
	}

	bool transform_changed = false;
	if (data.rotation_edit_mode == ROTATION_EDIT_MODE_BASIS && !_test_dirty_bits(DIRTY_LOCAL_TRANSFORM)) {
		data.local_transform.orthogonalize();
		transform_changed = true;
	}

	data.rotation_edit_mode = in_mode;

	if (in_mode == ROTATION_EDIT_MODE_EULER && _test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		// If going to Euler mode, ensure that vectors are _not_ dirty, else the retrieved value may be wrong.
		// Otherwise keep what is there, so switching back and forth between modes does not break the vectors.

		_update_rotation_and_scale();
	}

	if (transform_changed) {
		_propagate_transform_changed(this);
		if (data.notify_local_transform) {
			notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
		}
	}

	notify_property_list_changed();
}

Entity3D::RotationEditMode Entity3D::get_rotation_edit_mode() const {
	ERR_READ_THREAD_GUARD_V(ROTATION_EDIT_MODE_EULER);
	return data.rotation_edit_mode;
}

void Entity3D::set_rotation_order(EulerOrder in_order_arg) {
	RETURN_IF_WRONG_THREAD;
	if (data.euler_rotation_order == in_order_arg) {
		return;
	}

	RETURN_IF_BAD_INDEX(int32_t(in_order_arg), 6);
	bool transform_changed = false;

	uint32_t dirty = _read_dirty_mask();
	if ((dirty & DIRTY_EULER_ROTATION_AND_SCALE)) {
		_update_rotation_and_scale();
	} else if ((dirty & DIRTY_LOCAL_TRANSFORM)) {
		data.euler_rotation = Basis::from_euler(data.euler_rotation, data.euler_rotation_order).get_euler_normalized(in_order_arg);
		transform_changed = true;
	} else {
		_set_dirty_bits(DIRTY_LOCAL_TRANSFORM);
		transform_changed = true;
	}

	data.euler_rotation_order = in_order_arg;

	if (transform_changed) {
		_propagate_transform_changed(this);
		if (data.notify_local_transform) {
			notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
		}
	}
	notify_property_list_changed(); // Will change the rotation property.
}

EulerOrder Entity3D::get_rotation_order() const {
	ERR_READ_THREAD_GUARD_V(EulerOrder::XYZ);
	return data.euler_rotation_order;
}

void Entity3D::set_rotation(const Vector3 &in_euler_rad) {
	RETURN_IF_WRONG_THREAD;
	if (_test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		// Update scale only if rotation and scale are dirty, as rotation will be overridden.
		data.scale = data.local_transform.basis.get_scale();
		_clear_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE);
	}

	data.euler_rotation = in_euler_rad;
	_replace_dirty_mask(DIRTY_LOCAL_TRANSFORM);
	_propagate_transform_changed(this);
	if (data.notify_local_transform) {
		notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	}
	fti_notify_node_changed();
}

void Entity3D::set_rotation_degrees(const Vector3 &in_euler_degrees) {
	RETURN_IF_WRONG_THREAD;
	Vector3 radians(Math::deg_to_rad(in_euler_degrees.x), Math::deg_to_rad(in_euler_degrees.y), Math::deg_to_rad(in_euler_degrees.z));
	set_rotation(radians);
}

void Entity3D::set_scale(const Vector3 &in_scale) {
	RETURN_IF_WRONG_THREAD;
	if (_test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		// Update rotation only if rotation and scale are dirty, as scale will be overridden.
		data.euler_rotation = data.local_transform.basis.get_euler_normalized(data.euler_rotation_order);
		_clear_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE);
	}

	data.scale = in_scale;
	_replace_dirty_mask(DIRTY_LOCAL_TRANSFORM);
	_propagate_transform_changed(this);
	if (data.notify_local_transform) {
		notification(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	}
	fti_notify_node_changed();
}

Vector3 Entity3D::get_position() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	return data.local_transform.origin;
}

Vector3 Entity3D::get_rotation() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	if (_test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		_update_rotation_and_scale();
	}

	return data.euler_rotation;
}

Vector3 Entity3D::get_rotation_degrees() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	Vector3 radians = get_rotation();
	return Vector3(Math::rad_to_deg(radians.x), Math::rad_to_deg(radians.y), Math::rad_to_deg(radians.z));
}

Vector3 Entity3D::get_scale() const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	if (_test_dirty_bits(DIRTY_EULER_ROTATION_AND_SCALE)) {
		_update_rotation_and_scale();
	}

	return data.scale;
}

void Entity3D::update_gizmos() {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	if (!is_inside_world()) {
		return;
	}

	if (data.gizmos.is_empty()) {
		if (!data.gizmos_requested) {
			data.gizmos_requested = true;
			get_stage()->call_group_flags(Stage::GROUP_CALL_DEFERRED, SCENE_NAME(_spatial_editor_group), CACHED_NAME("_request_gizmo_for_id"), get_instance_id());
		}
		return;
	}
	if (data.gizmos_dirty) {
		return;
	}
	data.gizmos_dirty = true;
	member_callable(this, &Entity3D::_update_gizmos).call_deferred();
#endif
}

void Entity3D::set_subgizmo_selection(Ref<Entity3DGizmo> in_gizmo, int in_id_arg, Transform3D in_transform) {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	if (!is_inside_world()) {
		return;
	}

	if (is_part_of_edited_scene()) {
		get_stage()->call_group_flags(Stage::GROUP_CALL_DEFERRED, SCENE_NAME(_spatial_editor_group), CACHED_NAME("_set_subgizmo_selection"), this, in_gizmo, in_id_arg, in_transform);
	}
#endif
}

void Entity3D::clear_subgizmo_selection() {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	if (!is_inside_world()) {
		return;
	}

	if (data.gizmos.is_empty()) {
		return;
	}

	if (is_part_of_edited_scene()) {
		get_stage()->call_group_flags(Stage::GROUP_CALL_DEFERRED, SCENE_NAME(_spatial_editor_group), CACHED_NAME("_clear_subgizmo_selection"), this);
	}
#endif
}

void Entity3D::add_gizmo(Ref<Entity3DGizmo> in_gizmo) {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	if (data.gizmos_disabled || in_gizmo.is_null()) {
		return;
	}
	data.gizmos.push_back(in_gizmo);

	if (in_gizmo.is_valid() && is_inside_world()) {
		in_gizmo->create();
		if (is_visible_in_stage()) {
			in_gizmo->redraw();
		}
		in_gizmo->transform();
	}
#endif
}

void Entity3D::remove_gizmo(Ref<Entity3DGizmo> in_gizmo) {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	int idx = data.gizmos.find(in_gizmo);
	if (idx != -1) {
		in_gizmo->free();
		data.gizmos.remove_at(idx);
	}
#endif
}

void Entity3D::clear_gizmos() {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	for (int i = 0; i < data.gizmos.size(); i++) {
		data.gizmos.write[i]->free();
	}
	data.gizmos.clear();
	data.gizmos_requested = false;
#endif
}

TypedArray<Entity3DGizmo> Entity3D::get_gizmos_bind() const {
	RETURN_VALUE_IF_WRONG_THREAD(TypedArray<Entity3DGizmo>());
	TypedArray<Entity3DGizmo> ret;

#ifdef TOOLS_ENABLED
	for (int i = 0; i < data.gizmos.size(); i++) {
		ret.push_back(Variant(data.gizmos[i].ptr()));
	}
#endif

	return ret;
}

Vector<Ref<Entity3DGizmo>> Entity3D::get_gizmos() const {
	RETURN_VALUE_IF_WRONG_THREAD(Vector<Ref<Entity3DGizmo>>());
#ifdef TOOLS_ENABLED
	return data.gizmos;
#else
	return Vector<Ref<Entity3DGizmo>>();
#endif
}

void Entity3D::_replace_dirty_mask(uint32_t in_mask_arg) const {
	if (is_group_processing()) {
		data.dirty.mt.set(in_mask_arg);
	} else {
		data.dirty.st = in_mask_arg;
	}
}

void Entity3D::_set_dirty_bits(uint32_t in_bits_arg) const {
	if (is_group_processing()) {
		data.dirty.mt.bit_or(in_bits_arg);
	} else {
		data.dirty.st |= in_bits_arg;
	}
}

void Entity3D::_clear_dirty_bits(uint32_t in_bits_arg) const {
	if (is_group_processing()) {
		data.dirty.mt.bit_and(~in_bits_arg);
	} else {
		data.dirty.st &= ~in_bits_arg;
	}
}

void Entity3D::_update_gizmos() {
#ifdef TOOLS_ENABLED
	if (data.gizmos_disabled || !is_inside_world() || !data.gizmos_dirty) {
		data.gizmos_dirty = false;
		return;
	}
	data.gizmos_dirty = false;
	for (int i = 0; i < data.gizmos.size(); i++) {
		if (is_visible_in_stage()) {
			data.gizmos.write[i]->redraw();
		} else {
			data.gizmos.write[i]->clear();
		}
	}
#endif
}

void Entity3D::set_disable_gizmos(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	data.gizmos_disabled = in_enabled;
	if (!in_enabled) {
		clear_gizmos();
	}
#endif
}

void Entity3D::reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform) {
	RETURN_IF_WRONG_THREAD;
	if (in_keep_global_transform) {
		Transform3D temp = get_global_transform();
		Entity::reparent(in_parent, in_keep_global_transform);
		set_global_transform(temp);
	} else {
		Entity::reparent(in_parent, in_keep_global_transform);
	}
}

void Entity3D::set_disable_scale(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	data.disable_scale = in_enabled;
}

bool Entity3D::is_scale_disabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.disable_scale;
}

void Entity3D::set_as_top_level(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	if (data.top_level == in_enabled) {
		return;
	}
	if (is_inside_stage()) {
		if (in_enabled) {
			set_transform(get_global_transform());
		} else if (data.parent) {
			set_transform(data.parent->get_global_transform().affine_inverse() * get_global_transform());
		}
	}
	data.top_level = in_enabled;
	reset_physics_interpolation();
}

void Entity3D::set_as_top_level_keep_local(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	if (data.top_level == in_enabled) {
		return;
	}
	data.top_level = in_enabled;
	_propagate_transform_changed(this);
	reset_physics_interpolation();
}

bool Entity3D::is_set_as_top_level() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.top_level;
}

Ref<World3D> Entity3D::get_world_3d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World3D>()); // World3D can only be set from main thread, so it's safe to obtain on threads.
	RETURN_VALUE_IF(!is_inside_world(), Ref<World3D>());
	RETURN_VALUE_IF_NULL(data.viewport, Ref<World3D>());

	return data.viewport->find_world_3d();
}

void Entity3D::_propagate_visibility_changed() {
	notification(NOTIFICATION_VISIBILITY_CHANGED);
	emit_signal(SCENE_NAME(visibility_changed));

#ifdef TOOLS_ENABLED
	if (!data.gizmos.is_empty()) {
		data.gizmos_dirty = true;
		_update_gizmos();
	}
#endif

	for (uint32_t n = 0; n < data.node3d_children.size(); n++) {
		Entity3D *s = data.node3d_children[n];

		if (s->data.visible) {
			s->_propagate_visibility_changed();
		}
	}
}

void Entity3D::show() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(true);
}

void Entity3D::hide() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(false);
}

void Entity3D::set_visible(bool in_visible) {
	ERR_MAIN_THREAD_GUARD;
	if (data.visible == in_visible) {
		return;
	}

	data.visible = in_visible;

	if (!is_inside_stage()) {
		return;
	}
	_propagate_visibility_changed();
}

bool Entity3D::is_visible() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.visible;
}

bool Entity3D::is_visible_in_stage() const {
	ERR_READ_THREAD_GUARD_V(false); // Since visibility can only be changed from main thread, this is safe to call.
	const Entity3D *s = this;

	while (s) {
		if (!s->data.visible) {
			return false;
		}
		s = s->data.parent;
	}

	return true;
}

void Entity3D::rotate_object_local(const Vector3 &in_axis, real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.rotate_local(in_axis, in_angle);
	set_transform(t);
}

void Entity3D::rotate(const Vector3 &in_axis, real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.rotate(in_axis, in_angle);
	set_transform(t);
}

void Entity3D::rotate_x(real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.rotate(Vector3(1, 0, 0), in_angle);
	set_transform(t);
}

void Entity3D::rotate_y(real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.rotate(Vector3(0, 1, 0), in_angle);
	set_transform(t);
}

void Entity3D::rotate_z(real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.rotate(Vector3(0, 0, 1), in_angle);
	set_transform(t);
}

void Entity3D::translate(const Vector3 &in_offset_arg) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.translate_local(in_offset_arg);
	set_transform(t);
}

void Entity3D::translate_object_local(const Vector3 &in_offset_arg) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();

	Transform3D s;
	s.translate_local(in_offset_arg);
	set_transform(t * s);
}

void Entity3D::scale(const Vector3 &in_ratio) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.scale(in_ratio);
	set_transform(t);
}

void Entity3D::scale_object_local(const Vector3 &in_scale) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.basis.scale_local(in_scale);
	set_transform(t);
}

void Entity3D::global_rotate(const Vector3 &in_axis, real_t in_angle) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_global_transform();
	t.basis.rotate(in_axis, in_angle);
	set_global_transform(t);
}

void Entity3D::global_scale(const Vector3 &in_scale) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_global_transform();
	t.basis.scale(in_scale);
	set_global_transform(t);
}

void Entity3D::global_translate(const Vector3 &in_offset_arg) {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_global_transform();
	t.origin += in_offset_arg;
	set_global_transform(t);
}

void Entity3D::orthonormalize() {
	RETURN_IF_WRONG_THREAD;
	Transform3D t = get_transform();
	t.orthonormalize();
	set_transform(t);
}

void Entity3D::set_identity() {
	RETURN_IF_WRONG_THREAD;
	set_transform(Transform3D());
}

void Entity3D::look_at(const Vector3 &in_target, const Vector3 &in_up, bool in_use_model_front) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF_MSG(!is_inside_stage(), "Entity not inside tree. Use look_at_from_position() instead.");
	Vector3 origin = get_global_transform().origin;
	look_at_from_position(origin, in_target, in_up, in_use_model_front);
}

void Entity3D::look_at_from_position(const Vector3 &in_pos_arg, const Vector3 &in_target, const Vector3 &in_up, bool in_use_model_front) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF_MSG(in_pos_arg.is_equal_approx(in_target), "Entity origin and target are in the same position, look_at() failed.");
	RETURN_IF_MSG(in_up.is_zero_approx(), "The up vector can't be zero, look_at() failed.");

	Vector3 forward = in_target - in_pos_arg;
	Basis lookat_basis = Basis::looking_at(forward, in_up, in_use_model_front);
	Vector3 original_scale = get_scale();
	set_global_transform(Transform3D(lookat_basis, in_pos_arg));
	set_scale(original_scale);
}

Vector3 Entity3D::to_local(Vector3 in_global) const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	return get_global_transform().affine_inverse().xform(in_global);
}

Vector3 Entity3D::to_global(Vector3 in_local) const {
	ERR_READ_THREAD_GUARD_V(Vector3());
	return get_global_transform().xform(in_local);
}

void Entity3D::set_notify_transform(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	data.notify_transform = in_enabled;
}

bool Entity3D::is_transform_notification_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.notify_transform;
}

void Entity3D::set_notify_local_transform(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	data.notify_local_transform = in_enabled;
}

bool Entity3D::is_local_transform_notification_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.notify_local_transform;
}

void Entity3D::force_update_transform() {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF(!is_inside_stage());
	if (!xform_change.in_list()) {
		return; //nothing to update
	}
	get_stage()->xform_change_list.remove(&xform_change);

	notification(NOTIFICATION_TRANSFORM_CHANGED);
}

void Entity3D::_update_visibility_parent(bool in_update_root) {
	RID new_parent;

	if (!visibility_parent_path.is_empty()) {
		if (!in_update_root) {
			return;
		}
		Entity *parent = get_entity_or_null(visibility_parent_path);
		RETURN_IF_NULL_MSG(parent, "Can't find visibility parent node at path: " + String(visibility_parent_path));
		RETURN_IF_MSG(parent == this, "The visibility parent can't be the same node.");
		GeometryInstance3D *gi = Object::cast_to<GeometryInstance3D>(parent);
		RETURN_IF_NULL_MSG(gi, "The visibility parent node must be a GeometryInstance3D, at path: " + String(visibility_parent_path));
		new_parent = gi ? gi->get_instance() : RID();
	} else if (data.parent) {
		new_parent = data.parent->data.visibility_parent;
	}

	if (new_parent == data.visibility_parent) {
		return;
	}

	data.visibility_parent = new_parent;

	VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(this);
	if (vi) {
		RS::get_singleton()->instance_set_visibility_parent(vi->get_instance(), data.visibility_parent);
	}

	for (Entity3D *c : data.node3d_children) {
		c->_update_visibility_parent(false);
	}
}

void Entity3D::set_visibility_parent(const EntityPath &in_path) {
	ERR_MAIN_THREAD_GUARD;
	visibility_parent_path = in_path;
	if (is_inside_stage()) {
		_update_visibility_parent(true);
	}
}

EntityPath Entity3D::get_visibility_parent() const {
	ERR_READ_THREAD_GUARD_V(EntityPath());
	return visibility_parent_path;
}

void Entity3D::_validate_property(PropertyInfo &in_property) const {
	if (data.rotation_edit_mode != ROTATION_EDIT_MODE_BASIS && in_property.name == "basis") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (data.rotation_edit_mode == ROTATION_EDIT_MODE_BASIS && in_property.name == "scale") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (data.rotation_edit_mode != ROTATION_EDIT_MODE_QUATERNION && in_property.name == "quaternion") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (data.rotation_edit_mode != ROTATION_EDIT_MODE_EULER && in_property.name == "rotation") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (data.rotation_edit_mode != ROTATION_EDIT_MODE_EULER && in_property.name == "rotation_order") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

bool Entity3D::_property_can_revert(const StringName &in_name_arg) const {
	const String sname = in_name_arg;
	if (sname == "basis") {
		return true;
	} else if (sname == "scale") {
		return true;
	} else if (sname == "quaternion") {
		return true;
	} else if (sname == "rotation") {
		return true;
	} else if (sname == "position") {
		return true;
	}
	return false;
}

bool Entity3D::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	bool valid = false;

	const String sname = in_name_arg;
	if (sname == "basis") {
		Variant variant = PropertyUtils::get_property_default_value(this, "transform", &valid);
		if (valid && variant.get_type() == Variant::Type::TRANSFORM3D) {
			out_property = Transform3D(variant).get_basis();
		} else {
			out_property = Basis();
		}
	} else if (sname == "scale") {
		Variant variant = PropertyUtils::get_property_default_value(this, "transform", &valid);
		if (valid && variant.get_type() == Variant::Type::TRANSFORM3D) {
			out_property = Transform3D(variant).get_basis().get_scale();
		} else {
			out_property = Vector3(1.0, 1.0, 1.0);
		}
	} else if (sname == "quaternion") {
		Variant variant = PropertyUtils::get_property_default_value(this, "transform", &valid);
		if (valid && variant.get_type() == Variant::Type::TRANSFORM3D) {
			out_property = Quaternion(Transform3D(variant).get_basis().get_rotation_quaternion());
		} else {
			out_property = Quaternion();
		}
	} else if (sname == "rotation") {
		Variant variant = PropertyUtils::get_property_default_value(this, "transform", &valid);
		if (valid && variant.get_type() == Variant::Type::TRANSFORM3D) {
			out_property = Transform3D(variant).get_basis().get_euler_normalized(data.euler_rotation_order);
		} else {
			out_property = Vector3();
		}
	} else if (sname == "position") {
		Variant variant = PropertyUtils::get_property_default_value(this, "transform", &valid);
		if (valid) {
			out_property = Transform3D(variant).get_origin();
		} else {
			out_property = Vector3();
		}
	} else {
		return false;
	}
	return true;
}

void Entity3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_transform", "local"), &Entity3D::set_transform);
	ClassRegistry::bind_method(D_METHOD("get_transform"), &Entity3D::get_transform);
	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &Entity3D::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &Entity3D::get_position);
	ClassRegistry::bind_method(D_METHOD("set_rotation", "euler_radians"), &Entity3D::set_rotation);
	ClassRegistry::bind_method(D_METHOD("get_rotation"), &Entity3D::get_rotation);
	ClassRegistry::bind_method(D_METHOD("set_rotation_degrees", "euler_degrees"), &Entity3D::set_rotation_degrees);
	ClassRegistry::bind_method(D_METHOD("get_rotation_degrees"), &Entity3D::get_rotation_degrees);
	ClassRegistry::bind_method(D_METHOD("set_rotation_order", "order"), &Entity3D::set_rotation_order);
	ClassRegistry::bind_method(D_METHOD("get_rotation_order"), &Entity3D::get_rotation_order);
	ClassRegistry::bind_method(D_METHOD("set_rotation_edit_mode", "edit_mode"), &Entity3D::set_rotation_edit_mode);
	ClassRegistry::bind_method(D_METHOD("get_rotation_edit_mode"), &Entity3D::get_rotation_edit_mode);
	ClassRegistry::bind_method(D_METHOD("set_scale", "scale"), &Entity3D::set_scale);
	ClassRegistry::bind_method(D_METHOD("get_scale"), &Entity3D::get_scale);
	ClassRegistry::bind_method(D_METHOD("set_quaternion", "quaternion"), &Entity3D::set_quaternion);
	ClassRegistry::bind_method(D_METHOD("get_quaternion"), &Entity3D::get_quaternion);
	ClassRegistry::bind_method(D_METHOD("set_basis", "basis"), &Entity3D::set_basis);
	ClassRegistry::bind_method(D_METHOD("get_basis"), &Entity3D::get_basis);

	ClassRegistry::bind_method(D_METHOD("set_global_transform", "global"), &Entity3D::set_global_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform"), &Entity3D::get_global_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform_interpolated"), &Entity3D::get_global_transform_interpolated);
	ClassRegistry::bind_method(D_METHOD("set_global_position", "position"), &Entity3D::set_global_position);
	ClassRegistry::bind_method(D_METHOD("get_global_position"), &Entity3D::get_global_position);
	ClassRegistry::bind_method(D_METHOD("set_global_basis", "basis"), &Entity3D::set_global_basis);
	ClassRegistry::bind_method(D_METHOD("get_global_basis"), &Entity3D::get_global_basis);
	ClassRegistry::bind_method(D_METHOD("set_global_rotation", "euler_radians"), &Entity3D::set_global_rotation);
	ClassRegistry::bind_method(D_METHOD("get_global_rotation"), &Entity3D::get_global_rotation);
	ClassRegistry::bind_method(D_METHOD("set_global_rotation_degrees", "euler_degrees"), &Entity3D::set_global_rotation_degrees);
	ClassRegistry::bind_method(D_METHOD("get_global_rotation_degrees"), &Entity3D::get_global_rotation_degrees);

	ClassRegistry::bind_method(D_METHOD("get_parent_entity_3d"), &Entity3D::get_parent_entity_3d);
	ClassRegistry::bind_method(D_METHOD("set_ignore_transform_notification", "enabled"), &Entity3D::set_ignore_transform_notification);
	ClassRegistry::bind_method(D_METHOD("set_as_top_level", "enable"), &Entity3D::set_as_top_level);
	ClassRegistry::bind_method(D_METHOD("is_set_as_top_level"), &Entity3D::is_set_as_top_level);
	ClassRegistry::bind_method(D_METHOD("set_disable_scale", "disable"), &Entity3D::set_disable_scale);
	ClassRegistry::bind_method(D_METHOD("is_scale_disabled"), &Entity3D::is_scale_disabled);
	ClassRegistry::bind_method(D_METHOD("get_world_3d"), &Entity3D::get_world_3d);

	ClassRegistry::bind_method(D_METHOD("force_update_transform"), &Entity3D::force_update_transform);

	ClassRegistry::bind_method(D_METHOD("set_visibility_parent", "path"), &Entity3D::set_visibility_parent);
	ClassRegistry::bind_method(D_METHOD("get_visibility_parent"), &Entity3D::get_visibility_parent);

	ClassRegistry::bind_method(D_METHOD("update_gizmos"), &Entity3D::update_gizmos);
	ClassRegistry::bind_method(D_METHOD("add_gizmo", "gizmo"), &Entity3D::add_gizmo);
	ClassRegistry::bind_method(D_METHOD("get_gizmos"), &Entity3D::get_gizmos_bind);
	ClassRegistry::bind_method(D_METHOD("clear_gizmos"), &Entity3D::clear_gizmos);
	ClassRegistry::bind_method(D_METHOD("set_subgizmo_selection", "gizmo", "id", "transform"), &Entity3D::set_subgizmo_selection);
	ClassRegistry::bind_method(D_METHOD("clear_subgizmo_selection"), &Entity3D::clear_subgizmo_selection);

	ClassRegistry::bind_method(D_METHOD("set_visible", "visible"), &Entity3D::set_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible"), &Entity3D::is_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible_in_stage"), &Entity3D::is_visible_in_stage);
	ClassRegistry::bind_method(D_METHOD("show"), &Entity3D::show);
	ClassRegistry::bind_method(D_METHOD("hide"), &Entity3D::hide);

	ClassRegistry::bind_method(D_METHOD("set_notify_local_transform", "enable"), &Entity3D::set_notify_local_transform);
	ClassRegistry::bind_method(D_METHOD("is_local_transform_notification_enabled"), &Entity3D::is_local_transform_notification_enabled);

	ClassRegistry::bind_method(D_METHOD("set_notify_transform", "enable"), &Entity3D::set_notify_transform);
	ClassRegistry::bind_method(D_METHOD("is_transform_notification_enabled"), &Entity3D::is_transform_notification_enabled);

	ClassRegistry::bind_method(D_METHOD("rotate", "axis", "angle"), &Entity3D::rotate);
	ClassRegistry::bind_method(D_METHOD("global_rotate", "axis", "angle"), &Entity3D::global_rotate);
	ClassRegistry::bind_method(D_METHOD("global_scale", "scale"), &Entity3D::global_scale);
	ClassRegistry::bind_method(D_METHOD("global_translate", "offset"), &Entity3D::global_translate);
	ClassRegistry::bind_method(D_METHOD("rotate_object_local", "axis", "angle"), &Entity3D::rotate_object_local);
	ClassRegistry::bind_method(D_METHOD("scale_object_local", "scale"), &Entity3D::scale_object_local);
	ClassRegistry::bind_method(D_METHOD("translate_object_local", "offset"), &Entity3D::translate_object_local);
	ClassRegistry::bind_method(D_METHOD("rotate_x", "angle"), &Entity3D::rotate_x);
	ClassRegistry::bind_method(D_METHOD("rotate_y", "angle"), &Entity3D::rotate_y);
	ClassRegistry::bind_method(D_METHOD("rotate_z", "angle"), &Entity3D::rotate_z);
	ClassRegistry::bind_method(D_METHOD("translate", "offset"), &Entity3D::translate);
	ClassRegistry::bind_method(D_METHOD("orthonormalize"), &Entity3D::orthonormalize);
	ClassRegistry::bind_method(D_METHOD("set_identity"), &Entity3D::set_identity);

	ClassRegistry::bind_method(D_METHOD("look_at", "target", "up", "use_model_front"), &Entity3D::look_at, DEFVAL(Vector3::UP), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("look_at_from_position", "position", "target", "up", "use_model_front"), &Entity3D::look_at_from_position, DEFVAL(Vector3::UP), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("to_local", "global_point"), &Entity3D::to_local);
	ClassRegistry::bind_method(D_METHOD("to_global", "local_point"), &Entity3D::to_global);

	BIND_CONSTANT(NOTIFICATION_TRANSFORM_CHANGED);
	BIND_CONSTANT(NOTIFICATION_ENTER_WORLD);
	BIND_CONSTANT(NOTIFICATION_EXIT_WORLD);
	BIND_CONSTANT(NOTIFICATION_VISIBILITY_CHANGED);
	BIND_CONSTANT(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);

	BIND_ENUM_VALUE(ROTATION_EDIT_MODE_EULER);
	BIND_ENUM_VALUE(ROTATION_EDIT_MODE_QUATERNION);
	BIND_ENUM_VALUE(ROTATION_EDIT_MODE_BASIS);

	ADD_GROUP("Transform", "");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "transform", PROPERTY_HINT_NONE, "suffix:m", PROPERTY_USAGE_NO_EDITOR), "set_transform", "get_transform");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "global_transform", PROPERTY_HINT_NONE, "suffix:m", PROPERTY_USAGE_NONE), "set_global_transform", "get_global_transform");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "position", PROPERTY_HINT_RANGE, "-99999,99999,or_greater,or_less,hide_control,suffix:m", PROPERTY_USAGE_EDITOR), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees", PROPERTY_USAGE_EDITOR), "set_rotation", "get_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation_degrees", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_rotation_degrees", "get_rotation_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::QUATERNION, "quaternion", PROPERTY_HINT_HIDE_QUATERNION_EDIT, "", PROPERTY_USAGE_EDITOR), "set_quaternion", "get_quaternion");
	ADD_PROPERTY(PropertyInfo(Variant::BASIS, "basis", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), "set_basis", "get_basis");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "scale", PROPERTY_HINT_LINK, "", PROPERTY_USAGE_EDITOR), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rotation_edit_mode", PROPERTY_HINT_ENUM, "Euler,Quaternion,Basis"), "set_rotation_edit_mode", "get_rotation_edit_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rotation_order", PROPERTY_HINT_ENUM, "XYZ,XZY,YXZ,YZX,ZXY,ZYX"), "set_rotation_order", "get_rotation_order");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "top_level"), "set_as_top_level", "is_set_as_top_level");

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "global_position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_global_position", "get_global_position");
	ADD_PROPERTY(PropertyInfo(Variant::BASIS, "global_basis", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_global_basis", "get_global_basis");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "global_rotation", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_global_rotation", "get_global_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "global_rotation_degrees", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_global_rotation_degrees", "get_global_rotation_degrees");
	ADD_GROUP("Visibility", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "visible"), "set_visible", "is_visible");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "visibility_parent", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "GeometryInstance3D"), "set_visibility_parent", "get_visibility_parent");

	ADD_SIGNAL(MethodInfo("visibility_changed"));
}

Entity3D::Entity3D() :
		xform_change(this) {
	_define_ancestry(AncestralClass::NODE_3D);

	// Default member initializer for bitfield is a C++20 extension, so:

	data.top_level = false;
	data.inside_world = false;

	data.ignore_notification = false;
	data.notify_local_transform = false;
	data.notify_transform = false;

	data.visible = true;
	data.disable_scale = false;
	data.vi_visible = true;

	data.fti_on_frame_xform_list = false;
	data.fti_on_frame_property_list = false;
	data.fti_on_tick_xform_list = false;
	data.fti_on_tick_property_list = false;
	data.fti_global_xform_interp_set = false;
	data.fti_frame_xform_force_update = false;
	data.fti_is_identity_xform = false;
	data.fti_processed = false;

#ifdef TOOLS_ENABLED
	data.gizmos_requested = false;
	data.gizmos_disabled = false;
	data.gizmos_dirty = false;
	data.transform_gizmo_visible = true;
#endif
}

Entity3D::~Entity3D() {
	if (is_inside_stage()) {
		get_stage()->get_scene_tree_fti().node_3d_notify_delete(this);
	}
}
