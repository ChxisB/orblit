/**************************************************************************/
/*  spring_arm_spatial.h                                                       */

#pragma once

#include "scene/resources/spatial/shape_spatial.h"
#include "scene/spatial/entity_spatial.h"

class SpringArm3D : public Entity3D {
	ORBLIT_CLASS(SpringArm3D, Entity3D);

	Ref<Shape3D> shape;
	HashSet<RID> excluded_objects;
	real_t spring_length = 1.0;
	real_t current_spring_length = 0.0;
	uint32_t mask = 1;
	real_t margin = 0.01;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_length(real_t in_length_arg);
	real_t get_length() const;
	void set_shape(Ref<Shape3D> in_shape);
	Ref<Shape3D> get_shape() const;
	void set_mask(uint32_t in_mask_arg);
	uint32_t get_mask();
	void add_excluded_object(RID in_rid);
	bool remove_excluded_object(RID in_rid);
	void clear_excluded_objects();
	real_t get_hit_length();
	void set_margin(real_t in_margin);
	real_t get_margin();

private:
	void process_spring();
	real_t _get_delta_with_margin(real_t in_motion_delta) const;
};
