/**************************************************************************/
/*  river_3d.cpp                                                          */

#include "river_3d.h"

#include "water_shader.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/shader.h"

namespace {
// The river runs down -Z until the author bends it.
constexpr float DEFAULT_LENGTH = 24.0f;
} //namespace

void River3D::queue_rebuild() {
	if (rebuild_queued) {
		return;
	}
	rebuild_queued = true;
	member_callable(this, &River3D::bake).call_deferred();
}

void River3D::write_look() {
	material->set_shader_parameter("shallow_color", shallow_color);
	material->set_shader_parameter("deep_color", deep_color);
	material->set_shader_parameter("clarity", clarity);
	material->set_shader_parameter("flow_speed", flow_speed);
	material->set_shader_parameter("poly_steps", style == STYLE_LOW_POLY ? float(color_steps) : 0.0f);
	material->set_shader_parameter("reflections", reflections);
	material->set_shader_parameter("caustics", caustics);
}

void River3D::update_frame_processing() {
	set_internal_frame_enabled(is_inside_stage() && flow_speed != 0.0f);
}

void River3D::on_curve_changed() {
	queue_rebuild();
}

// The editor reads a default for each property from a spare entity, and keeps it until exit.
// A curve made in the constructor would live past the renderer, so the stage makes it.
void River3D::add_default_curve() {
	Ref<Curve3D> start;
	start.instantiate();
	start->add_point(Vector3());
	start->add_point(Vector3(0, 0, -DEFAULT_LENGTH));
	set_curve(start);
	bake();
}

// The entity owns its strip and material. A saved copy would replace the live one on load,
// and the editor would keep a default copy past the renderer.
void River3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "mesh" || in_property.name == "material_override") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void River3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (curve.is_null()) {
				add_default_curve();
			}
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
			time += get_frame_delta();
			material->set_shader_parameter("time", time);
		} break;
	}
}

void River3D::set_curve(const Ref<Curve3D> &in_curve) {
	if (curve == in_curve) {
		return;
	}
	if (curve.is_valid()) {
		curve->disconnect_changed(member_callable(this, &River3D::on_curve_changed));
	}
	curve = in_curve;
	if (curve.is_valid()) {
		curve->connect_changed(member_callable(this, &River3D::on_curve_changed));
	}
	queue_rebuild();
}

void River3D::set_width(float in_width_arg) {
	width = MAX(in_width_arg, RiverBake::MIN_WIDTH);
	queue_rebuild();
}

void River3D::set_sample_step(float in_step_arg) {
	sample_step = MAX(in_step_arg, RiverBake::MIN_STEP);
	queue_rebuild();
}

void River3D::set_flow_speed(float in_speed) {
	flow_speed = in_speed;
	write_look();
	update_frame_processing();
}

void River3D::set_shallow_color(const Color &in_color) {
	shallow_color = in_color;
	write_look();
}

void River3D::set_deep_color(const Color &in_color) {
	deep_color = in_color;
	write_look();
}

void River3D::set_clarity(float in_clarity) {
	clarity = MAX(in_clarity, CMP_EPSILON);
	write_look();
}

void River3D::set_reflections(bool in_reflections) {
	reflections = in_reflections;
	write_look();
}

void River3D::set_caustics(float in_strength) {
	caustics = MAX(in_strength, 0.0f);
	write_look();
}

void River3D::set_style(Style in_style) {
	RETURN_IF_BAD_INDEX(int(in_style), int(STYLE_LOW_POLY) + 1);
	style = in_style;
	write_look();
}

void River3D::set_color_steps(int in_steps) {
	color_steps = MAX(in_steps, WaterShader::MIN_POLY_STEPS);
	write_look();
}

void River3D::bake() {
	rebuild_queued = false;
	river = curve.is_valid() ? RiverBake(**curve, width, sample_step) : RiverBake();
	strip->clear_surfaces();
	const int count = river.get_sample_count();
	if (count < 2) {
		return;
	}
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array tile_uv;
	PackedVector2Array map_uv;
	PackedInt32Array indices;
	for (int i = 0; i < count; i++) {
		const RiverBake::Sample &sample = river.get_samples()[i];
		const Vector3 across = Vector3(0, 1, 0).cross(sample.flow) * (river.get_width() * 0.5f);
		const float along = river.get_distance(i) / RiverBake::TILE;
		for (int side = 0; side < 2; side++) {
			vertices.push_back(sample.position + (side == 0 ? across : -across));
			normals.push_back(Vector3(0, 1, 0));
			tile_uv.push_back(Vector2(side * river.get_width() / RiverBake::TILE, along));
			map_uv.push_back(Vector2((side == 0 ? 0.5f : RiverBake::ACROSS - 0.5f) / RiverBake::ACROSS, (i + 0.5f) / count));
		}
	}
	for (int i = 0; i + 1 < count; i++) {
		const int left = i * 2;
		const int quad[6] = { left, left + 2, left + 1, left + 1, left + 2, left + 3 };
		for (const int index : quad) {
			indices.push_back(index);
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_TEX_UV] = tile_uv;
	arrays[Mesh::ARRAY_TEX_UV2] = map_uv;
	arrays[Mesh::ARRAY_INDEX] = indices;
	strip->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	material->set_shader_parameter("flow_map", ImageTexture::create_from_image(river.make_flow_map()));
}

WaterReading River3D::read(const Vector3 &in_world_point) const {
	const Transform3D to_world = get_global_transform();
	WaterReading reading = river.read(to_world.affine_inverse().xform(in_world_point));
	if (reading.over_water) {
		reading.height = to_world.xform(Vector3(0, reading.height, 0)).y;
		reading.flow = to_world.basis.xform(reading.flow) * flow_speed;
	}
	return reading;
}

void River3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_curve", "curve"), &River3D::set_curve);
	ClassRegistry::bind_method(D_METHOD("get_curve"), &River3D::get_curve);
	ClassRegistry::bind_method(D_METHOD("set_width", "meters"), &River3D::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &River3D::get_width);
	ClassRegistry::bind_method(D_METHOD("set_sample_step", "meters"), &River3D::set_sample_step);
	ClassRegistry::bind_method(D_METHOD("get_sample_step"), &River3D::get_sample_step);
	ClassRegistry::bind_method(D_METHOD("set_flow_speed", "speed"), &River3D::set_flow_speed);
	ClassRegistry::bind_method(D_METHOD("get_flow_speed"), &River3D::get_flow_speed);
	ClassRegistry::bind_method(D_METHOD("set_shallow_color", "color"), &River3D::set_shallow_color);
	ClassRegistry::bind_method(D_METHOD("get_shallow_color"), &River3D::get_shallow_color);
	ClassRegistry::bind_method(D_METHOD("set_deep_color", "color"), &River3D::set_deep_color);
	ClassRegistry::bind_method(D_METHOD("get_deep_color"), &River3D::get_deep_color);
	ClassRegistry::bind_method(D_METHOD("set_clarity", "meters"), &River3D::set_clarity);
	ClassRegistry::bind_method(D_METHOD("get_clarity"), &River3D::get_clarity);
	ClassRegistry::bind_method(D_METHOD("set_reflections", "enabled"), &River3D::set_reflections);
	ClassRegistry::bind_method(D_METHOD("has_reflections"), &River3D::has_reflections);
	ClassRegistry::bind_method(D_METHOD("set_caustics", "strength"), &River3D::set_caustics);
	ClassRegistry::bind_method(D_METHOD("get_caustics"), &River3D::get_caustics);
	ClassRegistry::bind_method(D_METHOD("set_style", "style"), &River3D::set_style);
	ClassRegistry::bind_method(D_METHOD("get_style"), &River3D::get_style);
	ClassRegistry::bind_method(D_METHOD("set_color_steps", "steps"), &River3D::set_color_steps);
	ClassRegistry::bind_method(D_METHOD("get_color_steps"), &River3D::get_color_steps);
	ClassRegistry::bind_method(D_METHOD("bake"), &River3D::bake);
	ClassRegistry::bind_method(D_METHOD("get_sample_count"), &River3D::get_sample_count);
	ClassRegistry::bind_method(D_METHOD("get_flow_map"), &River3D::get_flow_map);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "curve", PROPERTY_HINT_RESOURCE_TYPE, Curve3D::get_static_class_name()), "set_curve", "get_curve");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_RANGE, "0.1,200,0.1,or_greater,suffix:m"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sample_step", PROPERTY_HINT_RANGE, "0.1,16,0.1,or_greater,suffix:m"), "set_sample_step", "get_sample_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "flow_speed", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater,suffix:m/s"), "set_flow_speed", "get_flow_speed");

	ADD_GROUP("Look", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shallow_color"), "set_shallow_color", "get_shallow_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "deep_color"), "set_deep_color", "get_deep_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clarity", PROPERTY_HINT_RANGE, "0.1,50,0.1,or_greater,suffix:m"), "set_clarity", "get_clarity");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reflections"), "set_reflections", "has_reflections");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "caustics", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_caustics", "get_caustics");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Smooth,Low Poly"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_steps", PROPERTY_HINT_RANGE, "2,12,1,or_greater"), "set_color_steps", "get_color_steps");

	BIND_ENUM_VALUE(STYLE_SMOOTH);
	BIND_ENUM_VALUE(STYLE_LOW_POLY);
}

River3D::River3D() {
	strip.instantiate();
	Ref<Shader> shader;
	shader.instantiate();
	const int steps = WaterShader::reflect_steps_for_renderer(OS::get_singleton()->get_current_rendering_method());
	shader->set_code(WaterShader::river_code(steps));
	material.instantiate();
	material->set_shader(shader);
	material->set_shader_parameter("tile_size", RiverBake::TILE);
	material->set_shader_parameter("depth_is_signed", OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" ? 1.0f : 0.0f);
	set_mesh(strip);
	set_material_override(material);
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
	write_look();
}
