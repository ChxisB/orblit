/**************************************************************************/
/*  water_3d.cpp                                                          */

#include "water_3d.h"

#include "water_shader.h"

#include "core/io/image.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/viewport.h"

namespace {
constexpr float MIN_SIZE = 0.5f;
constexpr float MIN_CELL = 0.1f;
// The clipmap reaches 4096 cells, so finer ones would end the sea before the horizon.
constexpr float MIN_SEA_CELL = 1.0f;
// The sea moves with the camera, so its bounds cover any level sideways.
constexpr float SEA_REACH = 1e6f;
// The underwater layer is drawn when the view meets this box around the water.
constexpr float LAYER_DEPTH = 1000.0f;
constexpr float LAYER_HEIGHT = 100.0f;

Ref<ArrayMesh> make_clipmap_mesh() {
	const ClipmapMesh::Mesh clipmap = ClipmapMesh::build();
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = clipmap.vertices;
	arrays[Mesh::ARRAY_INDEX] = clipmap.indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}
} //namespace

// Everything that differs between a lake and an ocean.
void Water3D::rebuild_surface() {
	const String method = OS::get_singleton()->get_current_rendering_method();
	terms = ocean ? WaterWaves::ocean_terms_for_renderer(method) : WaterWaves::terms_for_renderer(method);
	// A material only takes its values when the shader it is given already has code.
	Ref<Shader> shader;
	shader.instantiate();
	const int steps = WaterShader::reflect_steps_for_renderer(method);
	shader->set_code(ocean ? WaterShader::sea_code(terms, steps) : WaterShader::lake_code(terms, steps));
	material->set_shader(shader);
	Ref<Shader> inside;
	inside.instantiate();
	inside->set_code(WaterShader::underwater_code(terms));
	layer_material->set_shader(inside);
	pixel_waves = method == "forward_plus";
	material->set_shader_parameter("pixel_waves", pixel_waves);
	material->set_shader_parameter("ring_cells", ClipmapMesh::CELLS);
	if (ocean) {
		if (sea.is_null()) {
			sea = make_clipmap_mesh();
		}
		// Only the shader places these vertices, so they are not the entity's mesh. Picking
		// and baking would read them as eight grids stacked at the origin.
		set_mesh(Ref<Mesh>());
		set_base(sea->get_rid());
	} else {
		set_mesh(plane);
		set_custom_aabb(AABB());
	}
	rebuild_grid();
	rebuild_waves();
}

float Water3D::sea_cell() const {
	return MAX(cell_size, MIN_SEA_CELL);
}

void Water3D::rebuild_grid() {
	material->set_shader_parameter("vertex_spacing", sea_cell());
	const Vector2i cells = Vector2i(Vector2(size / cell_size).ceil()).clamp(Vector2i(1, 1), Vector2i(MAX_CELLS, MAX_CELLS));
	plane->set_size(size);
	plane->set_subdivide_width(cells.x - 1);
	plane->set_subdivide_depth(cells.y - 1);
	layer_material->set_shader_parameter("grid_origin", ocean ? Vector2() : size * -0.5f);
	layer_material->set_shader_parameter("grid_cell", ocean ? Vector2(sea_cell(), sea_cell()) : size / Vector2(cells));
	const Vector2 reach = ocean ? Vector2(SEA_REACH, SEA_REACH) : size * 0.5f;
	layer->set_custom_aabb(AABB(Vector3(-reach.x, -LAYER_DEPTH, -reach.y), Vector3(2.0f * reach.x, LAYER_DEPTH + LAYER_HEIGHT, 2.0f * reach.y)));
	layer_material->set_shader_parameter("half_size", ocean ? Vector2(-1, -1) : reach);
	reset_ripples();
}

void Water3D::rebuild_waves() {
	WaterWaveSettings running = wave_settings;
	running.direction = heading();
	running_direction = running.direction;
	waves = ocean ? WaterWaves::ocean(running, terms, sea_cell()) : WaterWaves(running, terms);
	if (ocean) {
		// Thin bounds pair only with lamps and probes near the surface.
		// shortcut: the sea is one instance, so Mobile and Compatibility light all of it with
		// eight lamps at most. Split it into tiles when a level puts more on the water.
		float crest = 1.0f;
		for (const WaterWaves::Term &term : waves.get_terms()) {
			crest += term.amplitude;
		}
		set_custom_aabb(AABB(Vector3(-SEA_REACH, -crest, -SEA_REACH), Vector3(SEA_REACH, crest, SEA_REACH) * 2.0f));
	}
	write_waves();
}

// Waves run along the world's wind while one blows, and along their own heading when none does.
float Water3D::heading() const {
	const Vector3 wind = WorldWind::get_state().velocity;
	if (!is_inside_stage() || (Math::is_zero_approx(wind.x) && Math::is_zero_approx(wind.z))) {
		return wave_settings.direction;
	}
	const Vector3 local = get_global_transform().basis.inverse().xform(wind);
	return Math::atan2(local.z, local.x);
}

// shortcut: a turning wind turns the whole wave field at once. Blend two sets if that shows.
void Water3D::follow_wind() {
	if (Math::abs(Math::angle_difference(running_direction, heading())) > Math::deg_to_rad(0.5f)) {
		rebuild_waves();
	}
}

void Water3D::write_waves() {
	PackedVector4Array direction;
	PackedVector3Array shape;
	// The layer sits at the eye, where the surface is what the cells there can draw.
	PackedVector3Array drawn_shape;
	float reach = 0.0f;
	for (const WaterWaves::Term &term : waves.get_terms()) {
		reach += term.amplitude;
		direction.push_back(Vector4(term.direction.x, term.direction.y, term.k, term.omega));
		shape.push_back(Vector3(term.amplitude, term.lean, term.phase));
		drawn_shape.push_back(Vector3(term.amplitude * term.drawn, term.lean * term.drawn, term.phase));
	}
	write("wave_dir", direction);
	write("wave_reach", reach);
	material->set_shader_parameter("wave_amp", shape);
	layer_material->set_shader_parameter("wave_amp", drawn_shape);
	write_crests();
}

void Water3D::write_crests() {
	// A sea lit from its vertices only squeezes by the waves its cells draw.
	const float cell = ocean && !pixel_waves ? sea_cell() : 0.0f;
	const WaterShader::Crest crest = WaterShader::crest_for({ waves.fold_spread(cell), wave_settings.height / wave_settings.wavelength, crest_light, crest_foam });
	write("fold_scale", crest.fold_scale);
	write("crest_light", crest.light);
	write("foam_from", crest.foam_from);
	write("foam_gain", crest.foam_gain);
}

void Water3D::write_look() {
	write("shallow_color", shallow_color);
	write("deep_color", deep_color);
	write("clarity", clarity);
	write("refraction", refraction);
	write("foam_depth", foam_depth);
	write("poly_steps", style == STYLE_LOW_POLY ? float(color_steps) : 0.0f);
	write("reflections", reflections);
	write("caustics", caustics);
}

void Water3D::write(const StringName &in_name, const Variant &in_value) {
	material->set_shader_parameter(in_name, in_value);
	layer_material->set_shader_parameter(in_name, in_value);
}

// A change of size or kind drops the ripples, which lie on the old water.
void Water3D::reset_ripples() {
	ripples.reset(ripple_area, ocean ? Rect2() : Rect2(size * -0.5f, size));
	write("ripple_span", 0.0f);
}

// Ripples run on the frame's time, not the waves' clock, so they keep pace with what made them.
void Water3D::step_ripples() {
	if (!ripples.is_awake()) {
		return;
	}
	const Vector2 origin = ripples.get_origin();
	follow_camera();
	const bool stepped = ripples.advance(get_frame_delta());
	if (!ripples.is_awake()) {
		write("ripple_span", 0.0f);
	} else if (stepped || ripples_pushed || origin != ripples.get_origin()) {
		upload_ripples();
	}
}

void Water3D::upload_ripples() {
	const Ref<Image> image = Image::create_from_data(WaterRipples::CELLS, WaterRipples::CELLS, false, Image::FORMAT_RGBAH, ripples.texels());
	if (ripple_map.is_null()) {
		ripple_map = ImageTexture::create_from_image(image);
		write("ripple_map", ripple_map);
	} else {
		ripple_map->update(image);
	}
	write("ripple_origin", ripples.get_origin());
	write("ripple_span", ripples.get_span());
	ripples_pushed = false;
}

void Water3D::follow_camera() {
	if (!is_inside_stage()) {
		return;
	}
	if (const Camera3D *camera = get_viewport()->get_camera_3d()) {
		ripples.follow(ripple_focus(*camera));
	}
}

// Where the camera's view meets the water, no farther from the camera than half the grid. A view
// that misses the water looks that far ahead.
Vector2 Water3D::ripple_focus(const Camera3D &in_camera) const {
	const Transform3D to_water = get_global_transform().affine_inverse();
	const Transform3D camera = in_camera.get_global_transform();
	const Vector3 eye = to_water.xform(camera.origin);
	const Vector3 ahead = to_water.basis.xform(-camera.basis.get_column(Vector3::AXIS_Z));
	const float hit = ahead.y != 0.0f ? -eye.y / ahead.y : -1.0f;
	const Vector2 toward = Vector2(ahead.x, ahead.z) * (hit > 0.0f ? hit : ripple_area);
	return Vector2(eye.x, eye.z) + toward.limit_length(ripples.get_span() * 0.5f);
}

// The entity owns its plane and material. A saved copy would replace the live one on load,
// and the editor would keep a default copy past the renderer.
void Water3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "mesh" || in_property.name == "material_override") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (ocean && in_property.name == "custom_aabb") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (ocean && in_property.name == "size") {
		in_property.usage = PROPERTY_USAGE_STORAGE;
	}
}

// An ocean has no mesh on purpose, so it skips the warning that asks for one.
PackedStringArray Water3D::get_configuration_warnings() const {
	return ocean ? GeometryInstance3D::get_configuration_warnings() : MeshInstance3D::get_configuration_warnings();
}

void Water3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (WaterSystem *system = WaterSystem::get_singleton()) {
				system->add_surface(this);
			}
			follow_layer_mask();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (WaterSystem *system = WaterSystem::get_singleton()) {
				system->remove_surface(this);
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			follow_wind();
			if (time_scale != 0.0f) {
				set_time(time + get_frame_delta() * time_scale);
			}
			step_ripples();
			follow_layer_mask();
		} break;
	}
}

// A camera that leaves the water out must not see its fog either.
void Water3D::follow_layer_mask() {
	if (layer->get_layer_mask() != get_layer_mask()) {
		layer->set_layer_mask(get_layer_mask());
	}
}

void Water3D::set_ocean(bool in_ocean) {
	if (ocean == in_ocean) {
		return;
	}
	ocean = in_ocean;
	rebuild_surface();
	notify_property_list_changed();
}

void Water3D::set_size(const Vector2 &in_size_arg) {
	size = Vector2(MAX(in_size_arg.x, MIN_SIZE), MAX(in_size_arg.y, MIN_SIZE));
	rebuild_grid();
}

void Water3D::set_cell_size(float in_cell_size) {
	cell_size = MAX(in_cell_size, MIN_CELL);
	rebuild_grid();
	// An ocean's table holds how much of each wave its cells draw.
	rebuild_waves();
}

void Water3D::set_wave_height(float in_height_arg) {
	wave_settings.height = MAX(in_height_arg, 0.0f);
	rebuild_waves();
}

void Water3D::set_wavelength(float in_wavelength) {
	wave_settings.wavelength = MAX(in_wavelength, WaterWaves::MIN_WAVELENGTH);
	rebuild_waves();
}

void Water3D::set_steepness(float in_steepness) {
	wave_settings.steepness = CLAMP(in_steepness, 0.0f, 1.0f);
	rebuild_waves();
}

void Water3D::set_wind_direction(float in_degrees) {
	wave_settings.direction = Math::deg_to_rad(in_degrees);
	rebuild_waves();
}

float Water3D::get_wind_direction() const {
	return Math::rad_to_deg(wave_settings.direction);
}

void Water3D::set_wave_speed(float in_speed) {
	wave_settings.speed = MAX(in_speed, 0.0f);
	rebuild_waves();
}

void Water3D::set_shallow_color(const Color &in_color) {
	shallow_color = in_color;
	write_look();
}

void Water3D::set_deep_color(const Color &in_color) {
	deep_color = in_color;
	write_look();
}

void Water3D::set_clarity(float in_clarity) {
	clarity = MAX(in_clarity, CMP_EPSILON);
	write_look();
}

void Water3D::set_refraction(float in_refraction) {
	refraction = in_refraction;
	write_look();
}

void Water3D::set_foam_depth(float in_depth) {
	foam_depth = MAX(in_depth, CMP_EPSILON);
	write_look();
}

void Water3D::set_reflections(bool in_reflections) {
	reflections = in_reflections;
	write_look();
}

void Water3D::set_underwater(bool in_underwater) {
	underwater = in_underwater;
	layer->set_visible(underwater);
}

void Water3D::set_caustics(float in_strength) {
	caustics = MAX(in_strength, 0.0f);
	write_look();
}

void Water3D::set_crest_light(float in_strength) {
	crest_light = MAX(in_strength, 0.0f);
	write_crests();
}

void Water3D::set_crest_foam(float in_amount) {
	crest_foam = CLAMP(in_amount, 0.0f, 1.0f);
	write_crests();
}

void Water3D::set_style(Style in_style) {
	RETURN_IF_BAD_INDEX(int(in_style), int(STYLE_LOW_POLY) + 1);
	style = in_style;
	write_look();
}

void Water3D::set_color_steps(int in_steps) {
	color_steps = MAX(in_steps, WaterShader::MIN_POLY_STEPS);
	write_look();
}

void Water3D::set_time_scale(float in_scale) {
	time_scale = in_scale;
}

void Water3D::set_time(double in_seconds) {
	time = in_seconds;
	write("time", time);
}

WaterReading Water3D::read(const Vector3 &in_world_point) const {
	const Transform3D to_world = get_global_transform();
	const Vector3 local = to_world.affine_inverse().xform(in_world_point);
	WaterReading reading;
	if (!ocean && (Math::abs(local.x) > size.x * 0.5f || Math::abs(local.z) > size.y * 0.5f)) {
		return reading;
	}
	reading.over_water = true;
	const Vector2 point(local.x, local.z);
	const float ripple = ripples.height_at(point);
	reading.height = to_world.xform(Vector3(local.x, waves.height_at(point, time) + ripple, local.z)).y;
	reading.ripple = to_world.basis.get_column(1).y * ripple;
	return reading;
}

void Water3D::set_ripple_area(float in_meters) {
	ripple_area = MAX(in_meters, 0.0f);
	reset_ripples();
}

void Water3D::add_ripple(const Vector3 &in_world_point, float in_radius, float in_depth) {
	RETURN_IF_MSG(!in_world_point.is_finite() || !Math::is_finite(in_radius) || !Math::is_finite(in_depth), "A ripple needs finite numbers.");
	if (ripple_area <= 0.0f) {
		return;
	}
	const Transform3D to_world = get_global_transform();
	const Vector3 local = to_world.affine_inverse().xform(in_world_point);
	const Vector3 scale = to_world.basis.get_scale();
	// A sleeping grid has not been following.
	if (!ripples.is_awake()) {
		follow_camera();
	}
	ripples.push(Vector2(local.x, local.z), in_radius / scale.x, in_depth / scale.y);
	if (ripples.is_awake()) {
		ripples_pushed = true;
	}
}

float Water3D::get_height_at(const Vector3 &in_world_point) const {
	const WaterReading reading = read(in_world_point);
	return reading.over_water ? reading.height : float(Math::NaN);
}

void Water3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_ocean", "ocean"), &Water3D::set_ocean);
	ClassRegistry::bind_method(D_METHOD("is_ocean"), &Water3D::is_ocean);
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
	ClassRegistry::bind_method(D_METHOD("set_reflections", "enabled"), &Water3D::set_reflections);
	ClassRegistry::bind_method(D_METHOD("has_reflections"), &Water3D::has_reflections);
	ClassRegistry::bind_method(D_METHOD("set_underwater", "enabled"), &Water3D::set_underwater);
	ClassRegistry::bind_method(D_METHOD("has_underwater"), &Water3D::has_underwater);
	ClassRegistry::bind_method(D_METHOD("set_caustics", "strength"), &Water3D::set_caustics);
	ClassRegistry::bind_method(D_METHOD("get_caustics"), &Water3D::get_caustics);
	ClassRegistry::bind_method(D_METHOD("set_crest_light", "strength"), &Water3D::set_crest_light);
	ClassRegistry::bind_method(D_METHOD("get_crest_light"), &Water3D::get_crest_light);
	ClassRegistry::bind_method(D_METHOD("set_crest_foam", "amount"), &Water3D::set_crest_foam);
	ClassRegistry::bind_method(D_METHOD("get_crest_foam"), &Water3D::get_crest_foam);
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
	ClassRegistry::bind_method(D_METHOD("set_ripple_area", "meters"), &Water3D::set_ripple_area);
	ClassRegistry::bind_method(D_METHOD("get_ripple_area"), &Water3D::get_ripple_area);
	ClassRegistry::bind_method(D_METHOD("add_ripple", "world_point", "radius", "depth"), &Water3D::add_ripple);

	ADD_GROUP("Surface", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ocean"), "set_ocean", "is_ocean");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.1,16,0.1,or_greater,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ripple_area", PROPERTY_HINT_RANGE, "0,128,1,or_greater,suffix:m"), "set_ripple_area", "get_ripple_area");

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
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reflections"), "set_reflections", "has_reflections");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "underwater"), "set_underwater", "has_underwater");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "caustics", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_caustics", "get_caustics");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "crest_light", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_crest_light", "get_crest_light");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "crest_foam", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_crest_foam", "get_crest_foam");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Smooth,Low Poly"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_steps", PROPERTY_HINT_RANGE, "2,12,1,or_greater"), "set_color_steps", "get_color_steps");

	BIND_ENUM_VALUE(STYLE_SMOOTH);
	BIND_ENUM_VALUE(STYLE_LOW_POLY);
}

Water3D::Water3D() {
	plane.instantiate();
	material.instantiate();
	set_material_override(material);
	// The surface is lit by the sky, and a shadow on the sea floor would be wrong.
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);

	Ref<QuadMesh> screen;
	screen.instantiate();
	screen->set_size(Vector2(2, 2));
	// The waterline is solved at the vertices, so there are enough to follow a fold in it.
	screen->set_subdivide_width(15);
	screen->set_subdivide_depth(15);
	layer_material.instantiate();
	// Over the water surface and what else is see-through.
	layer_material->set_render_priority(1);
	layer = heap_new(MeshInstance3D);
	layer->set_mesh(screen);
	layer->set_material_override(layer_material);
	layer->set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
	layer->set_gi_mode(GI_MODE_DISABLED);
	layer->set_ignore_occlusion_culling(true);
	add_child(layer, false, INTERNAL_MODE_BACK);

	rebuild_surface();
	write("depth_is_signed", OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" ? 1.0f : 0.0f);
	write_look();
	set_time(0.0);
	set_internal_frame_enabled(true);
}
