/**************************************************************************/
/*  water_3d.cpp                                                          */

#include "water_3d.h"

#include "water_shader.h"

#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/shader.h"

namespace {
constexpr float MIN_SIZE = 0.5f;
constexpr float MIN_CELL = 0.1f;
} //namespace

void Water3D::rebuild_grid() {
	plane->set_size(size);
	plane->set_subdivide_width(CLAMP(int(Math::ceil(size.x / cell_size)), 1, MAX_CELLS) - 1);
	plane->set_subdivide_depth(CLAMP(int(Math::ceil(size.y / cell_size)), 1, MAX_CELLS) - 1);
}

void Water3D::rebuild_waves() {
	waves = WaterWaves(wave_settings, terms);
	write_waves();
}

void Water3D::write_waves() {
	PackedVector4Array direction;
	PackedVector2Array shape;
	for (const WaterWaves::Term &term : waves.get_terms()) {
		direction.push_back(Vector4(term.direction.x, term.direction.y, term.k, term.omega));
		shape.push_back(Vector2(term.amplitude, term.lean));
	}
	material->set_shader_parameter("wave_dir", direction);
	material->set_shader_parameter("wave_amp", shape);
}

void Water3D::write_look() {
	material->set_shader_parameter("shallow_color", shallow_color);
	material->set_shader_parameter("deep_color", deep_color);
	material->set_shader_parameter("clarity", clarity);
	material->set_shader_parameter("refraction", refraction);
	material->set_shader_parameter("foam_depth", foam_depth);
	material->set_shader_parameter("poly_steps", style == STYLE_LOW_POLY ? float(color_steps) : 0.0f);
}

void Water3D::update_frame_processing() {
	set_internal_frame_enabled(is_inside_stage() && time_scale != 0.0f);
}

// The entity owns its plane and material. A saved copy would replace the live one on load,
// and the editor would keep a default copy past the renderer.
void Water3D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "mesh" || p_property.name == "material_override") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void Water3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (WaterSystem *system = WaterSystem::get_singleton()) {
				system->add_surface(this);
			}
			update_frame_processing();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (WaterSystem *system = WaterSystem::get_singleton()) {
				system->remove_surface(this);
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			set_time(time + get_frame_delta() * time_scale);
		} break;
	}
}

void Water3D::set_size(const Vector2 &p_size) {
	size = Vector2(MAX(p_size.x, MIN_SIZE), MAX(p_size.y, MIN_SIZE));
	rebuild_grid();
}

void Water3D::set_cell_size(float p_cell_size) {
	cell_size = MAX(p_cell_size, MIN_CELL);
	rebuild_grid();
}

void Water3D::set_wave_height(float p_height) {
	wave_settings.height = MAX(p_height, 0.0f);
	rebuild_waves();
}

void Water3D::set_wavelength(float p_wavelength) {
	wave_settings.wavelength = MAX(p_wavelength, WaterWaves::MIN_WAVELENGTH);
	rebuild_waves();
}

void Water3D::set_steepness(float p_steepness) {
	wave_settings.steepness = CLAMP(p_steepness, 0.0f, 1.0f);
	rebuild_waves();
}

void Water3D::set_wind_direction(float p_degrees) {
	wave_settings.direction = Math::deg_to_rad(p_degrees);
	rebuild_waves();
}

float Water3D::get_wind_direction() const {
	return Math::rad_to_deg(wave_settings.direction);
}

void Water3D::set_wave_speed(float p_speed) {
	wave_settings.speed = MAX(p_speed, 0.0f);
	rebuild_waves();
}

void Water3D::set_shallow_color(const Color &p_color) {
	shallow_color = p_color;
	write_look();
}

void Water3D::set_deep_color(const Color &p_color) {
	deep_color = p_color;
	write_look();
}

void Water3D::set_clarity(float p_clarity) {
	clarity = MAX(p_clarity, CMP_EPSILON);
	write_look();
}

void Water3D::set_refraction(float p_refraction) {
	refraction = p_refraction;
	write_look();
}

void Water3D::set_foam_depth(float p_depth) {
	foam_depth = MAX(p_depth, CMP_EPSILON);
	write_look();
}

void Water3D::set_style(Style p_style) {
	ERR_FAIL_INDEX(int(p_style), int(STYLE_LOW_POLY) + 1);
	style = p_style;
	write_look();
}

void Water3D::set_color_steps(int p_steps) {
	color_steps = MAX(p_steps, WaterShader::MIN_POLY_STEPS);
	write_look();
}

void Water3D::set_time_scale(float p_scale) {
	time_scale = p_scale;
	update_frame_processing();
}

void Water3D::set_time(double p_seconds) {
	time = p_seconds;
	material->set_shader_parameter("time", time);
}

WaterReading Water3D::read(const Vector3 &p_world_point) const {
	const Transform3D to_world = get_global_transform();
	const Vector3 local = to_world.affine_inverse().xform(p_world_point);
	WaterReading reading;
	if (Math::abs(local.x) > size.x * 0.5f || Math::abs(local.z) > size.y * 0.5f) {
		return reading;
	}
	reading.over_water = true;
	reading.height = to_world.xform(Vector3(local.x, waves.height_at(Vector2(local.x, local.z), time), local.z)).y;
	return reading;
}

float Water3D::get_height_at(const Vector3 &p_world_point) const {
	const WaterReading reading = read(p_world_point);
	return reading.over_water ? reading.height : float(Math::NaN);
}

void Water3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &Water3D::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Water3D::get_size);
	ClassRegistry::bind_method(D_METHOD("set_cell_size", "meters"), &Water3D::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &Water3D::get_cell_size);
	ClassRegistry::bind_method(D_METHOD("set_wave_height", "meters"), &Water3D::set_wave_height);
	ClassRegistry::bind_method(D_METHOD("get_wave_height"), &Water3D::get_wave_height);
	ClassRegistry::bind_method(D_METHOD("set_wavelength", "meters"), &Water3D::set_wavelength);
	ClassRegistry::bind_method(D_METHOD("get_wavelength"), &Water3D::get_wavelength);
	ClassRegistry::bind_method(D_METHOD("set_steepness", "steepness"), &Water3D::set_steepness);
	ClassRegistry::bind_method(D_METHOD("get_steepness"), &Water3D::get_steepness);
	ClassRegistry::bind_method(D_METHOD("set_wind_direction", "degrees"), &Water3D::set_wind_direction);
	ClassRegistry::bind_method(D_METHOD("get_wind_direction"), &Water3D::get_wind_direction);
	ClassRegistry::bind_method(D_METHOD("set_wave_speed", "speed"), &Water3D::set_wave_speed);
	ClassRegistry::bind_method(D_METHOD("get_wave_speed"), &Water3D::get_wave_speed);
	ClassRegistry::bind_method(D_METHOD("set_shallow_color", "color"), &Water3D::set_shallow_color);
	ClassRegistry::bind_method(D_METHOD("get_shallow_color"), &Water3D::get_shallow_color);
	ClassRegistry::bind_method(D_METHOD("set_deep_color", "color"), &Water3D::set_deep_color);
	ClassRegistry::bind_method(D_METHOD("get_deep_color"), &Water3D::get_deep_color);
	ClassRegistry::bind_method(D_METHOD("set_clarity", "meters"), &Water3D::set_clarity);
	ClassRegistry::bind_method(D_METHOD("get_clarity"), &Water3D::get_clarity);
	ClassRegistry::bind_method(D_METHOD("set_refraction", "amount"), &Water3D::set_refraction);
	ClassRegistry::bind_method(D_METHOD("get_refraction"), &Water3D::get_refraction);
	ClassRegistry::bind_method(D_METHOD("set_foam_depth", "meters"), &Water3D::set_foam_depth);
	ClassRegistry::bind_method(D_METHOD("get_foam_depth"), &Water3D::get_foam_depth);
	ClassRegistry::bind_method(D_METHOD("set_style", "style"), &Water3D::set_style);
	ClassRegistry::bind_method(D_METHOD("get_style"), &Water3D::get_style);
	ClassRegistry::bind_method(D_METHOD("set_color_steps", "steps"), &Water3D::set_color_steps);
	ClassRegistry::bind_method(D_METHOD("get_color_steps"), &Water3D::get_color_steps);
	ClassRegistry::bind_method(D_METHOD("set_time_scale", "scale"), &Water3D::set_time_scale);
	ClassRegistry::bind_method(D_METHOD("get_time_scale"), &Water3D::get_time_scale);
	ClassRegistry::bind_method(D_METHOD("set_time", "seconds"), &Water3D::set_time);
	ClassRegistry::bind_method(D_METHOD("get_time"), &Water3D::get_time);
	ClassRegistry::bind_method(D_METHOD("get_wave_count"), &Water3D::get_wave_count);
	ClassRegistry::bind_method(D_METHOD("get_height_at", "world_point"), &Water3D::get_height_at);

	ADD_GROUP("Surface", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.1,16,0.1,or_greater,suffix:m"), "set_cell_size", "get_cell_size");

	ADD_GROUP("Waves", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_height", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater,suffix:m"), "set_wave_height", "get_wave_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wavelength", PROPERTY_HINT_RANGE, "0.25,200,0.1,or_greater,suffix:m"), "set_wavelength", "get_wavelength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "steepness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_steepness", "get_steepness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_direction", PROPERTY_HINT_RANGE, "-360,360,0.1,degrees"), "set_wind_direction", "get_wind_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_speed", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_wave_speed", "get_wave_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_scale", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_time_scale", "get_time_scale");

	ADD_GROUP("Look", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shallow_color"), "set_shallow_color", "get_shallow_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "deep_color"), "set_deep_color", "get_deep_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clarity", PROPERTY_HINT_RANGE, "0.1,50,0.1,or_greater,suffix:m"), "set_clarity", "get_clarity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "refraction", PROPERTY_HINT_RANGE, "0,0.5,0.001"), "set_refraction", "get_refraction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "foam_depth", PROPERTY_HINT_RANGE, "0.01,5,0.01,suffix:m"), "set_foam_depth", "get_foam_depth");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Smooth,Low Poly"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_steps", PROPERTY_HINT_RANGE, "2,12,1,or_greater"), "set_color_steps", "get_color_steps");

	BIND_ENUM_CONSTANT(STYLE_SMOOTH);
	BIND_ENUM_CONSTANT(STYLE_LOW_POLY);
}

Water3D::Water3D() {
	terms = WaterWaves::terms_for_renderer(OS::get_singleton()->get_current_rendering_method());
	plane.instantiate();
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(WaterShader::lake_code(terms));
	material.instantiate();
	material->set_shader(shader);
	material->set_shader_parameter("depth_is_signed", OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" ? 1.0f : 0.0f);
	set_mesh(plane);
	set_material_override(material);
	// The surface is lit by the sky, and a shadow on the sea floor would be wrong.
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
	rebuild_grid();
	rebuild_waves();
	write_look();
	set_time(0.0);
}
