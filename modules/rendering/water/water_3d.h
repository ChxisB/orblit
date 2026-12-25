/**************************************************************************/
/*  water_3d.h                                                            */

#pragma once

#include "water_system.h"
#include "water_waves.h"

#include "scene/resources/material.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"

// A lake or a sea: a flat grid that the vertex shader lifts with a sum of waves. The number of
// waves follows the renderer, so every tier draws the surface and the lookup reads the same
// table the shader runs. The grid lies on the local XZ plane, centered on the origin. The lookup
// treats the entity as upright, so turn it around Y and scale it, but do not tilt it.
// The clock runs while `time_scale` is not zero. It writes one uniform a frame, and nothing
// while paused.
class Water3D final : public MeshInstance3D, public WaterSurface {
	ORBLIT_CLASS(Water3D, MeshInstance3D);

public:
	static constexpr int MAX_CELLS = 256;
	enum Style {
		STYLE_SMOOTH,
		STYLE_LOW_POLY,
	};

private:
	Vector2 size = Vector2(64, 64);
	float cell_size = 1.0f;
	WaterWaveSettings wave_settings;
	float time_scale = 1.0f;
	double time = 0.0;
	Color shallow_color = Color(0.2f, 0.55f, 0.6f);
	Color deep_color = Color(0.02f, 0.12f, 0.25f);
	float clarity = 2.5f;
	float refraction = 0.05f;
	float foam_depth = 0.35f;
	Style style = STYLE_SMOOTH;
	int color_steps = 4;

	WaterWaves waves{ WaterWaveSettings(), 1 };
	int terms = 1;
	// Radians the waves run now, their own or the world wind's.
	float running_direction = 0.0f;
	Ref<PlaneMesh> plane;
	Ref<ShaderMaterial> material;

	void rebuild_grid();
	void rebuild_waves();
	void write_waves();
	float heading() const;
	void follow_wind();
	void write_look();

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	void set_size(const Vector2 &in_size_arg);
	Vector2 get_size() const { return size; }
	void set_cell_size(float in_cell_size);
	float get_cell_size() const { return cell_size; }

	void set_wave_height(float in_height_arg);
	float get_wave_height() const { return wave_settings.height; }
	void set_wavelength(float in_wavelength);
	float get_wavelength() const { return wave_settings.wavelength; }
	void set_steepness(float in_steepness);
	float get_steepness() const { return wave_settings.steepness; }
	void set_wind_direction(float in_degrees);
	float get_wind_direction() const;
	void set_wave_speed(float in_speed);
	float get_wave_speed() const { return wave_settings.speed; }

	void set_shallow_color(const Color &in_color);
	Color get_shallow_color() const { return shallow_color; }
	void set_deep_color(const Color &in_color);
	Color get_deep_color() const { return deep_color; }
	void set_clarity(float in_clarity);
	float get_clarity() const { return clarity; }
	void set_refraction(float in_refraction);
	float get_refraction() const { return refraction; }
	void set_foam_depth(float in_depth);
	float get_foam_depth() const { return foam_depth; }

	// Low poly draws every face of the grid flat, bands the depth color and gives the foam a hard
	// edge. A larger `cell_size` gives larger faces. The height lookup is the same in both styles.
	void set_style(Style in_style);
	Style get_style() const { return style; }
	// How many bands the depth color has in the low poly style, at least 2.
	void set_color_steps(int in_steps);
	int get_color_steps() const { return color_steps; }

	void set_time_scale(float in_scale);
	float get_time_scale() const { return time_scale; }
	void set_time(double in_seconds);
	double get_time() const { return time; }

	int get_wave_count() const { return terms; }
	virtual WaterReading read(const Vector3 &in_world_point) const override;
	float get_height_at(const Vector3 &in_world_point) const;

	Water3D();
};

DECLARE_VARIANT_ENUM(Water3D::Style);
