/**************************************************************************/
/*  river_3d.h                                                            */

#pragma once

#include "river_bake.h"
#include "water_system.h"

#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/spatial/mesh_instance_spatial.h"

// A river that follows a curve. The bake turns the curve into a strip of water with its own
// flow map, and the lookup reads the bake, so a boat or a swimmer needs no mesh. The strip
// is rebuilt after the curve, the width or the step changes, once a frame at most. The river
// has one width and one level along each sample, and a bend tighter than the width folds the
// strip over itself.
class River3D final : public MeshInstance3D, public WaterSurface {
	ORBLIT_CLASS(River3D, MeshInstance3D);

public:
	enum Style {
		STYLE_SMOOTH,
		STYLE_LOW_POLY,
	};

private:
	Ref<Curve3D> curve;
	float width = 4.0f;
	float sample_step = 1.0f;
	float flow_speed = 1.0f;
	double time = 0.0;
	Color shallow_color = Color(0.2f, 0.55f, 0.6f);
	Color deep_color = Color(0.02f, 0.12f, 0.25f);
	float clarity = 2.5f;
	bool reflections = true;
	float caustics = 1.0f;
	Style style = STYLE_SMOOTH;
	int color_steps = 4;

	RiverBake river;
	bool rebuild_queued = false;
	Ref<ArrayMesh> strip;
	Ref<ShaderMaterial> material;

	void queue_rebuild();
	void write_look();
	void update_frame_processing();
	void on_curve_changed();
	void add_default_curve();

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	void set_curve(const Ref<Curve3D> &in_curve);
	Ref<Curve3D> get_curve() const { return curve; }
	void set_width(float in_width_arg);
	float get_width() const { return width; }
	void set_sample_step(float in_step_arg);
	float get_sample_step() const { return sample_step; }
	void set_flow_speed(float in_speed);
	float get_flow_speed() const { return flow_speed; }
	void set_shallow_color(const Color &in_color);
	Color get_shallow_color() const { return shallow_color; }
	void set_deep_color(const Color &in_color);
	Color get_deep_color() const { return deep_color; }
	void set_clarity(float in_clarity);
	float get_clarity() const { return clarity; }
	// Reflects what is on the screen, such as a bank or a bridge. The compatibility renderer
	// draws none.
	void set_reflections(bool in_reflections);
	bool has_reflections() const { return reflections; }
	// The web of light on a shallow bed seen through the water. Zero draws none.
	void set_caustics(float in_strength);
	float get_caustics() const { return caustics; }

	// Low poly draws every face of the strip flat, bands the depth color and gives the foam a hard
	// edge. A larger `sample_step` gives larger faces. The lookup is the same in both styles.
	void set_style(Style in_style);
	Style get_style() const { return style; }
	// How many bands the depth color has in the low poly style, at least 2.
	void set_color_steps(int in_steps);
	int get_color_steps() const { return color_steps; }

	// Builds the strip and the flow map now.
	void bake();
	int get_sample_count() const { return river.get_sample_count(); }
	Ref<Image> get_flow_map() const { return river.make_flow_map(); }

	virtual WaterReading read(const Vector3 &in_world_point) const override;

	River3D();
};

DECLARE_VARIANT_ENUM(River3D::Style);
