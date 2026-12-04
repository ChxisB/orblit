/**************************************************************************/
/*  skeleton_modification_planar.cpp                                          */

#include "skeleton_modification_planar.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/planar/skeleton_planar.h"

#ifdef TOOLS_ENABLED
#include "editor/settings/editor_settings.h"
#endif // TOOLS_ENABLED

///////////////////////////////////////
// Modification2D
///////////////////////////////////////

void SkeletonModification2D::_execute(float in_delta_arg) {
	ORBLIT_VIRTUAL_CALL(_execute, in_delta_arg);

	if (!enabled) {
		return;
	}
}

void SkeletonModification2D::_setup_modification(SkeletonModificationStack2D *in_stack) {
	stack = in_stack;
	if (stack) {
		is_setup = true;
	} else {
		PRINT_WARNING("Could not setup modification with name " + get_name());
	}

	ORBLIT_VIRTUAL_CALL(_setup_modification, Ref<SkeletonModificationStack2D>(in_stack));
}

void SkeletonModification2D::_draw_editor_gizmo() {
	ORBLIT_VIRTUAL_CALL(_draw_editor_gizmo);
}

void SkeletonModification2D::set_enabled(bool in_enabled) {
	enabled = in_enabled;

#ifdef TOOLS_ENABLED
	if (editor_draw_gizmo) {
		if (stack) {
			stack->set_editor_gizmos_dirty(true);
		}
	}
#endif // TOOLS_ENABLED
}

bool SkeletonModification2D::get_enabled() {
	return enabled;
}

float SkeletonModification2D::clamp_angle(float in_angle, float in_min_bound, float in_max_bound, bool in_invert) {
	// Map to the 0 to 360 range (in radians though) instead of the -180 to 180 range.
	if (in_angle < 0) {
		in_angle = Math::TAU + in_angle;
	}

	// Make min and max in the range of 0 to 360 (in radians), and make sure they are in the right order
	if (in_min_bound < 0) {
		in_min_bound = Math::TAU + in_min_bound;
	}
	if (in_max_bound < 0) {
		in_max_bound = Math::TAU + in_max_bound;
	}
	if (in_min_bound > in_max_bound) {
		SWAP(in_min_bound, in_max_bound);
	}

	bool is_beyond_bounds = (in_angle < in_min_bound || in_angle > in_max_bound);
	bool is_within_bounds = (in_angle > in_min_bound && in_angle < in_max_bound);

	// Note: May not be the most optimal way to clamp, but it always constraints to the nearest angle.
	if ((!in_invert && is_beyond_bounds) || (in_invert && is_within_bounds)) {
		Vector2 min_bound_vec = Vector2(Math::cos(in_min_bound), Math::sin(in_min_bound));
		Vector2 max_bound_vec = Vector2(Math::cos(in_max_bound), Math::sin(in_max_bound));
		Vector2 angle_vec = Vector2(Math::cos(in_angle), Math::sin(in_angle));

		if (angle_vec.distance_squared_to(min_bound_vec) <= angle_vec.distance_squared_to(max_bound_vec)) {
			in_angle = in_min_bound;
		} else {
			in_angle = in_max_bound;
		}
	}

	return in_angle;
}

void SkeletonModification2D::editor_draw_angle_constraints(Bone2D *in_operation_bone, float in_min_bound, float in_max_bound,
		bool in_constraint_enabled, bool in_constraint_in_localspace, bool in_constraint_inverted) {
	if (!in_operation_bone) {
		return;
	}

	Color bone_ik_color = Color(1.0, 0.65, 0.0, 0.4);
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		bone_ik_color = GET_EDITOR_SETTING("editors/planar/bone_ik_color");
	}
#endif // TOOLS_ENABLED

	float arc_angle_min = in_min_bound;
	float arc_angle_max = in_max_bound;
	if (arc_angle_min < 0) {
		arc_angle_min = (Math::PI * 2) + arc_angle_min;
	}
	if (arc_angle_max < 0) {
		arc_angle_max = (Math::PI * 2) + arc_angle_max;
	}
	if (arc_angle_min > arc_angle_max) {
		SWAP(arc_angle_min, arc_angle_max);
	}
	arc_angle_min += in_operation_bone->get_bone_angle();
	arc_angle_max += in_operation_bone->get_bone_angle();

	if (in_constraint_enabled) {
		if (in_constraint_in_localspace) {
			Entity *operation_bone_parent = in_operation_bone->get_parent();
			Bone2D *operation_bone_parent_bone = Object::cast_to<Bone2D>(operation_bone_parent);

			if (operation_bone_parent_bone) {
				stack->skeleton->draw_set_transform(
						stack->skeleton->to_local(in_operation_bone->get_global_position()),
						operation_bone_parent_bone->get_global_rotation() - stack->skeleton->get_global_rotation());
			} else {
				stack->skeleton->draw_set_transform(stack->skeleton->to_local(in_operation_bone->get_global_position()));
			}
		} else {
			stack->skeleton->draw_set_transform(stack->skeleton->to_local(in_operation_bone->get_global_position()));
		}

		if (in_constraint_inverted) {
			stack->skeleton->draw_arc(Vector2(0, 0), in_operation_bone->get_length(),
					arc_angle_min + (Math::PI * 2), arc_angle_max, 32, bone_ik_color, 1.0);
		} else {
			stack->skeleton->draw_arc(Vector2(0, 0), in_operation_bone->get_length(),
					arc_angle_min, arc_angle_max, 32, bone_ik_color, 1.0);
		}
		stack->skeleton->draw_line(Vector2(0, 0), Vector2(Math::cos(arc_angle_min), Math::sin(arc_angle_min)) * in_operation_bone->get_length(), bone_ik_color, 1.0);
		stack->skeleton->draw_line(Vector2(0, 0), Vector2(Math::cos(arc_angle_max), Math::sin(arc_angle_max)) * in_operation_bone->get_length(), bone_ik_color, 1.0);

	} else {
		stack->skeleton->draw_set_transform(stack->skeleton->to_local(in_operation_bone->get_global_position()));
		stack->skeleton->draw_arc(Vector2(0, 0), in_operation_bone->get_length(), 0, Math::PI * 2, 32, bone_ik_color, 1.0);
		stack->skeleton->draw_line(Vector2(0, 0), Vector2(1, 0) * in_operation_bone->get_length(), bone_ik_color, 1.0);
	}
}

Ref<SkeletonModificationStack2D> SkeletonModification2D::get_modification_stack() {
	return stack;
}

void SkeletonModification2D::set_is_setup(bool in_setup) {
	is_setup = in_setup;
}

bool SkeletonModification2D::get_is_setup() const {
	return is_setup;
}

void SkeletonModification2D::set_execution_mode(int in_mode) {
	execution_mode = in_mode;
}

int SkeletonModification2D::get_execution_mode() const {
	return execution_mode;
}

void SkeletonModification2D::set_editor_draw_gizmo(bool in_draw_gizmo) {
	editor_draw_gizmo = in_draw_gizmo;
#ifdef TOOLS_ENABLED
	if (is_setup) {
		if (stack) {
			stack->set_editor_gizmos_dirty(true);
		}
	}
#endif // TOOLS_ENABLED
}

bool SkeletonModification2D::get_editor_draw_gizmo() const {
	return editor_draw_gizmo;
}

void SkeletonModification2D::register_members() {
	ORBLIT_VIRTUAL_BIND(_execute, "delta");
	ORBLIT_VIRTUAL_BIND(_setup_modification, "modification_stack")
	ORBLIT_VIRTUAL_BIND(_draw_editor_gizmo)

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &SkeletonModification2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("get_enabled"), &SkeletonModification2D::get_enabled);
	ClassRegistry::bind_method(D_METHOD("get_modification_stack"), &SkeletonModification2D::get_modification_stack);
	ClassRegistry::bind_method(D_METHOD("set_is_setup", "is_setup"), &SkeletonModification2D::set_is_setup);
	ClassRegistry::bind_method(D_METHOD("get_is_setup"), &SkeletonModification2D::get_is_setup);
	ClassRegistry::bind_method(D_METHOD("set_execution_mode", "execution_mode"), &SkeletonModification2D::set_execution_mode);
	ClassRegistry::bind_method(D_METHOD("get_execution_mode"), &SkeletonModification2D::get_execution_mode);
	ClassRegistry::bind_method(D_METHOD("clamp_angle", "angle", "min", "max", "invert"), &SkeletonModification2D::clamp_angle);
	ClassRegistry::bind_method(D_METHOD("set_editor_draw_gizmo", "draw_gizmo"), &SkeletonModification2D::set_editor_draw_gizmo);
	ClassRegistry::bind_method(D_METHOD("get_editor_draw_gizmo"), &SkeletonModification2D::get_editor_draw_gizmo);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "execution_mode", PROPERTY_HINT_ENUM, "process,physics_process"), "set_execution_mode", "get_execution_mode");
}

void SkeletonModification2D::reset_state() {
	stack = nullptr;
	is_setup = false;
}

SkeletonModification2D::SkeletonModification2D() {
	stack = nullptr;
	is_setup = false;
}
