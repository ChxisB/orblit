/**************************************************************************/
/*  root_motion_view.h                                                    */

#pragma once

#include "scene/resources/immediate_mesh.h"
#include "scene/spatial/visual_instance_spatial.h"
class RootMotionView : public VisualInstance3D {
	ORBLIT_CLASS(RootMotionView, VisualInstance3D);

public:
	Ref<ImmediateMesh> immediate;
	EntityPath path;
	real_t cell_size = 1.0;
	real_t radius = 10.0;
	bool use_in_game = false;
	Color color = Color(0.5, 0.5, 1.0);
	bool first = true;
	bool zero_y = true;

	Ref<Material> immediate_material;

	Transform3D accumulated;

private:
	void _notification(int in_what);
	static void register_members();

public:
	void set_animation_mixer(const EntityPath &in_path);
	EntityPath get_animation_mixer() const;

	void set_color(const Color &in_color);
	Color get_color() const;

	void set_cell_size(float in_size_arg);
	float get_cell_size() const;

	void set_radius(float in_radius);
	float get_radius() const;

	void set_zero_y(bool in_zero_y);
	bool get_zero_y() const;

	virtual AABB get_aabb() const override;

	RootMotionView();
	~RootMotionView();
};
