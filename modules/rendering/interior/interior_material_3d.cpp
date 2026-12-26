/**************************************************************************/
/*  interior_material_3d.cpp                                              */

#include "interior_material_3d.h"

#include "interior_shader.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

Mutex InteriorMaterial3D::shader_mutex;
RID InteriorMaterial3D::shader;

void InteriorMaterial3D::_update_shader() {
	MutexLock lock(shader_mutex);
	if (shader.is_null()) {
		shader = RS::get_singleton()->shader_create();
		RS::get_singleton()->shader_set_code(shader, InteriorShader::CODE);
	}
}

void InteriorMaterial3D::cleanup_shader() {
	if (shader.is_valid()) {
		RS::get_singleton()->free_rid(shader);
		shader = RID();
	}
}

void InteriorMaterial3D::_set_shader_value(const StringName &in_name, const Variant &in_value) {
	RS::get_singleton()->material_set_param(_get_material(), in_name, in_value);
}

void InteriorMaterial3D::set_rooms(const Vector2i &in_rooms) {
	rooms = Vector2i(MAX(in_rooms.x, 1), MAX(in_rooms.y, 1));
	_set_shader_value("rooms", Vector2(rooms));
}

Vector2i InteriorMaterial3D::get_rooms() const {
	return rooms;
}

void InteriorMaterial3D::set_room_depth(real_t in_depth) {
	room_depth = MAX(in_depth, real_t(0.01));
	_set_shader_value("room_depth", room_depth);
}

real_t InteriorMaterial3D::get_room_depth() const {
	return room_depth;
}

void InteriorMaterial3D::set_wall_color(const Color &in_color) {
	wall_color = in_color;
	_set_shader_value("wall_color", wall_color);
}

Color InteriorMaterial3D::get_wall_color() const {
	return wall_color;
}

void InteriorMaterial3D::set_floor_color(const Color &in_color) {
	floor_color = in_color;
	_set_shader_value("floor_color", floor_color);
}

Color InteriorMaterial3D::get_floor_color() const {
	return floor_color;
}

void InteriorMaterial3D::set_ceiling_color(const Color &in_color) {
	ceiling_color = in_color;
	_set_shader_value("ceiling_color", ceiling_color);
}

Color InteriorMaterial3D::get_ceiling_color() const {
	return ceiling_color;
}

void InteriorMaterial3D::set_frame_color(const Color &in_color) {
	frame_color = in_color;
	_set_shader_value("frame_color", frame_color);
}

Color InteriorMaterial3D::get_frame_color() const {
	return frame_color;
}

void InteriorMaterial3D::set_frame_width(real_t in_width) {
	frame_width = CLAMP(in_width, real_t(0.0), real_t(0.5));
	_set_shader_value("frame_width", frame_width);
}

real_t InteriorMaterial3D::get_frame_width() const {
	return frame_width;
}

void InteriorMaterial3D::set_light_color(const Color &in_color) {
	light_color = in_color;
	_set_shader_value("light_color", light_color);
}

Color InteriorMaterial3D::get_light_color() const {
	return light_color;
}

void InteriorMaterial3D::set_light_energy(real_t in_energy) {
	light_energy = MAX(in_energy, real_t(0.0));
	_set_shader_value("light_energy", light_energy);
}

real_t InteriorMaterial3D::get_light_energy() const {
	return light_energy;
}

void InteriorMaterial3D::set_lit_share(real_t in_share) {
	lit_share = CLAMP(in_share, real_t(0.0), real_t(1.0));
	_set_shader_value("lit_share", lit_share);
}

real_t InteriorMaterial3D::get_lit_share() const {
	return lit_share;
}

void InteriorMaterial3D::set_unlit_energy(real_t in_energy) {
	unlit_energy = MAX(in_energy, real_t(0.0));
	_set_shader_value("unlit_energy", unlit_energy);
}

real_t InteriorMaterial3D::get_unlit_energy() const {
	return unlit_energy;
}

void InteriorMaterial3D::set_back_texture(const Ref<Texture2D> &in_texture) {
	back_texture = in_texture;
	_set_shader_value("back_texture", back_texture.is_valid() ? Variant(back_texture->get_rid()) : Variant());
}

Ref<Texture2D> InteriorMaterial3D::get_back_texture() const {
	return back_texture;
}

Shader::Mode InteriorMaterial3D::get_shader_mode() const {
	return Shader::MODE_SPATIAL;
}

RID InteriorMaterial3D::get_shader_rid() const {
	_update_shader();
	return shader;
}

RID InteriorMaterial3D::get_rid() const {
	_update_shader();
	if (!shader_set) {
		RS::get_singleton()->material_set_shader(_get_material(), shader);
		shader_set = true;
	}
	return _get_material();
}

void InteriorMaterial3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_rooms", "rooms"), &InteriorMaterial3D::set_rooms);
	ClassRegistry::bind_method(D_METHOD("get_rooms"), &InteriorMaterial3D::get_rooms);
	ClassRegistry::bind_method(D_METHOD("set_room_depth", "depth"), &InteriorMaterial3D::set_room_depth);
	ClassRegistry::bind_method(D_METHOD("get_room_depth"), &InteriorMaterial3D::get_room_depth);
	ClassRegistry::bind_method(D_METHOD("set_wall_color", "color"), &InteriorMaterial3D::set_wall_color);
	ClassRegistry::bind_method(D_METHOD("get_wall_color"), &InteriorMaterial3D::get_wall_color);
	ClassRegistry::bind_method(D_METHOD("set_floor_color", "color"), &InteriorMaterial3D::set_floor_color);
	ClassRegistry::bind_method(D_METHOD("get_floor_color"), &InteriorMaterial3D::get_floor_color);
	ClassRegistry::bind_method(D_METHOD("set_ceiling_color", "color"), &InteriorMaterial3D::set_ceiling_color);
	ClassRegistry::bind_method(D_METHOD("get_ceiling_color"), &InteriorMaterial3D::get_ceiling_color);
	ClassRegistry::bind_method(D_METHOD("set_frame_color", "color"), &InteriorMaterial3D::set_frame_color);
	ClassRegistry::bind_method(D_METHOD("get_frame_color"), &InteriorMaterial3D::get_frame_color);
	ClassRegistry::bind_method(D_METHOD("set_frame_width", "width"), &InteriorMaterial3D::set_frame_width);
	ClassRegistry::bind_method(D_METHOD("get_frame_width"), &InteriorMaterial3D::get_frame_width);
	ClassRegistry::bind_method(D_METHOD("set_light_color", "color"), &InteriorMaterial3D::set_light_color);
	ClassRegistry::bind_method(D_METHOD("get_light_color"), &InteriorMaterial3D::get_light_color);
	ClassRegistry::bind_method(D_METHOD("set_light_energy", "energy"), &InteriorMaterial3D::set_light_energy);
	ClassRegistry::bind_method(D_METHOD("get_light_energy"), &InteriorMaterial3D::get_light_energy);
	ClassRegistry::bind_method(D_METHOD("set_lit_share", "share"), &InteriorMaterial3D::set_lit_share);
	ClassRegistry::bind_method(D_METHOD("get_lit_share"), &InteriorMaterial3D::get_lit_share);
	ClassRegistry::bind_method(D_METHOD("set_unlit_energy", "energy"), &InteriorMaterial3D::set_unlit_energy);
	ClassRegistry::bind_method(D_METHOD("get_unlit_energy"), &InteriorMaterial3D::get_unlit_energy);
	ClassRegistry::bind_method(D_METHOD("set_back_texture", "texture"), &InteriorMaterial3D::set_back_texture);
	ClassRegistry::bind_method(D_METHOD("get_back_texture"), &InteriorMaterial3D::get_back_texture);

	ADD_GROUP("Rooms", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "rooms"), "set_rooms", "get_rooms");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "room_depth", PROPERTY_HINT_RANGE, "0.01,20,0.01,or_greater,suffix:m"), "set_room_depth", "get_room_depth");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "wall_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_wall_color", "get_wall_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "floor_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_floor_color", "get_floor_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ceiling_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_ceiling_color", "get_ceiling_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "back_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_back_texture", "get_back_texture");

	ADD_GROUP("Frame", "frame_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "frame_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_frame_color", "get_frame_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "frame_width", PROPERTY_HINT_RANGE, "0,0.5,0.005"), "set_frame_width", "get_frame_width");

	ADD_GROUP("Light", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lit_share", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_lit_share", "get_lit_share");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "light_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_light_color", "get_light_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "light_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_light_energy", "get_light_energy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "unlit_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_unlit_energy", "get_unlit_energy");
}

InteriorMaterial3D::InteriorMaterial3D() {
	_set_material(RS::get_singleton()->material_create());
	set_rooms(Vector2i(4, 3));
	set_room_depth(3.0);
	set_wall_color(Color(0.72, 0.68, 0.6));
	set_floor_color(Color(0.35, 0.25, 0.18));
	set_ceiling_color(Color(0.85, 0.84, 0.8));
	set_frame_color(Color(0.12, 0.12, 0.13));
	set_frame_width(0.05);
	set_light_color(Color(1.0, 0.82, 0.55));
	set_light_energy(1.5);
	set_lit_share(0.35);
	set_unlit_energy(0.15);
}
