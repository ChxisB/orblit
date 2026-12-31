/**************************************************************************/
/*  water_3d.h                                                            */

#pragma once

#include "water_ripples.h"
#include "water_system.h"
#include "water_waves.h"

#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"

class Camera3D;

// A lake or a sea: a flat grid that the vertex shader lifts with a sum of waves. The number of
// waves follows the renderer, so every tier draws the surface and the lookup reads the same
// table the shader runs. A lake's grid lies on the local XZ plane, centered on the origin. An
// ocean has no edge: its grid follows the camera. The lookup treats the entity as upright, so
// turn it around Y and scale it, but do not tilt it.
// The clock runs while `time_scale` is not zero. It writes one uniform a frame, and nothing
// while paused. Ripples cost a grid step and a texture a frame, and only while some are live.
class Water3D final : public MeshInstance3D, public WaterSurface {
	ORBLIT_CLASS(Water3D, MeshInstance3D);

public:
	static constexpr int MAX_CELLS = 256;
	enum Style {
		STYLE_SMOOTH,
		STYLE_LOW_POLY,
	};

private:
	bool ocean = false;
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
	bool reflections = true;
	float caustics = 1.0f;
	bool pixel_waves = true;
	float crest_light = 1.0f;
	float crest_foam = 0.5f;
	Style style = STYLE_SMOOTH;
	int color_steps = 4;

	WaterWaves waves{ WaterWaveSettings(), 1 };
	int terms = 1;
	// Radians the waves run now, their own or the world wind's.
	float running_direction = 0.0f;
	Ref<PlaneMesh> plane;
	Ref<ArrayMesh> sea;
	Ref<ShaderMaterial> material;
	bool underwater = true;
	MeshInstance3D *layer = nullptr;
	Ref<ShaderMaterial> layer_material;
	float ripple_area = 32.0f;
	WaterRipples ripples;
	Ref<ImageTexture> ripple_map;
	// A push since the shaders last got the grid.
	bool ripples_pushed = false;

	// The water and its underwater layer read the same values.
	void write(const StringName &in_name, const Variant &in_value);
	float sea_cell() const;
	void rebuild_surface();
	void rebuild_grid();
	void rebuild_waves();
	void write_waves();
	float heading() const;
	void follow_wind();
	void write_crests();
	void write_look();
	void reset_ripples();
	void step_ripples();
	void follow_camera();
	void upload_ripples();
	Vector2 ripple_focus(const Camera3D &in_camera) const;
	void follow_layer_mask();

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	virtual PackedStringArray get_configuration_warnings() const override;

	// An ocean reaches the horizon. It ignores `size` and reads `wave_height` as the significant
	// wave height and `wavelength` as the peak of the spectrum.
	void set_ocean(bool in_ocean);
	bool is_ocean() const { return ocean; }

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
	// Reflects what is on the screen, such as a jetty or the far shore. The compatibility
	// renderer draws none.
	void set_reflections(bool in_reflections);
	bool has_reflections() const { return reflections; }
	// Tints and fogs the view of a camera inside the water, and splits the view at the surface.
	void set_underwater(bool in_underwater);
	bool has_underwater() const { return underwater; }
	// The web of light on a shallow bed seen through the water. Zero draws none.
	void set_caustics(float in_strength);
	float get_caustics() const { return caustics; }
	// How strongly light shows through thin crests. It needs waves to be steep.
	void set_crest_light(float in_strength);
	float get_crest_light() const { return crest_light; }
	// How much the steepest crests break into foam, from 0 to 1.
	void set_crest_foam(float in_amount);
	float get_crest_foam() const { return crest_foam; }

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

	// The side of the square round what the camera looks at that can ripple. Zero turns
	// ripples off.
	void set_ripple_area(float in_meters);
	float get_ripple_area() const { return ripple_area; }
	virtual void add_ripple(const Vector3 &in_world_point, float in_radius, float in_depth) override;

	int get_wave_count() const { return terms; }
	virtual WaterReading read(const Vector3 &in_world_point) const override;
	float get_height_at(const Vector3 &in_world_point) const;

	Water3D();
};

DECLARE_VARIANT_ENUM(Water3D::Style);
