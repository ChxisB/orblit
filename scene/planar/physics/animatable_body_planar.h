/**************************************************************************/
/*  animatable_body_planar.h                                                  */

#pragma once

#include "scene/planar/physics/static_body_planar.h"

class PhysicsDirectBodyState2D;

class AnimatableBody2D : public StaticBody2D {
	ORBLIT_CLASS(AnimatableBody2D, StaticBody2D);

private:
	bool sync_to_physics = true;

	Transform2D last_valid_transform;

	static void _body_state_changed_callback(void *in_instance, PhysicsDirectBodyState2D *in_state_arg);
	void _body_state_changed(PhysicsDirectBodyState2D *in_state_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	AnimatableBody2D();

private:
	void _update_kinematic_motion();

	void set_sync_to_physics(bool in_enable);
	bool is_sync_to_physics_enabled() const;
};
