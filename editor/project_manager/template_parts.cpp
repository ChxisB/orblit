/**************************************************************************/
/*  template_parts.cpp                                                    */

#include "template_parts.h"

#include "core/input/input_event.h"
#include "core/object/class_registry.h"
#include "scene/resources/environment.h"
#include "scene/resources/sky.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sky_material.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/label.h"

namespace TemplateParts {

namespace {

void add_action(ProjectSettings::CustomMap &out_settings, const String &in_name_arg, const Array &in_events) {
	Dictionary binding;
	binding["deadzone"] = 0.2f;
	binding["events"] = in_events;
	out_settings["input/" + in_name_arg] = binding;
}

} // namespace

// A module's node, made by name so a build without that module still saves a scene.
Entity *make_from_module(const char *in_class, const String &in_name_arg) {
	Entity *node = Object::cast_to<Entity>(ClassRegistry::instantiate(in_class));
	if (node == nullptr) {
		PRINT_ERROR(vformat("The class %s is not in this build.", in_class));
		node = heap_new(Entity);
	}
	node->set_name(in_name_arg);
	return node;
}

Ref<StandardMaterial3D> matte(const Color &in_albedo) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(in_albedo);
	material->set_roughness(0.9f);
	return material;
}

// A box that blocks the body: a static body with a mesh and a matching shape.
StaticBody3D *add_block(Entity3D *in_root, const String &in_name_arg, const Vector3 &in_size_arg, const Vector3 &in_position) {
	StaticBody3D *block = heap_new(StaticBody3D);
	block->set_name(in_name_arg);
	in_root->add_child(block);
	block->set_position(in_position);

	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(in_size_arg);
	MeshInstance3D *look = heap_new(MeshInstance3D);
	look->set_name("Mesh");
	look->set_mesh(mesh);
	look->set_material_override(matte(Color(0.55f, 0.58f, 0.62f)));
	block->add_child(look);

	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(in_size_arg);
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	block->add_child(hull);
	return block;
}

void add_daylight(Entity3D *in_root) {
	Ref<ProceduralSkyMaterial> material;
	material.instantiate();
	Ref<Sky> sky;
	sky.instantiate();
	sky->set_material(material);
	Ref<Environment> environment;
	environment.instantiate();
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(sky);
	environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);

	WorldEnvironment *world = heap_new(WorldEnvironment);
	world->set_name("Sky");
	world->set_environment(environment);
	in_root->add_child(world);

	DirectionalLight3D *sun = heap_new(DirectionalLight3D);
	sun->set_name("Sun");
	sun->set_shadow(true);
	in_root->add_child(sun);
	sun->set_rotation_degrees(Vector3(-50, -30, 0));
}

CharacterBody3D *add_player(Entity3D *in_root) {
	CharacterBody3D *player = heap_new(CharacterBody3D);
	player->set_name("Player");
	in_root->add_child(player);
	player->set_position(Vector3(0, 1, 0));

	Ref<CapsuleShape3D> shape;
	shape.instantiate();
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	player->add_child(hull);
	return player;
}

// The sampler reads the keys and the mouse and hands them to the controller.
Entity *add_controller(CharacterBody3D *in_player, const char *in_class) {
	Entity *controller = make_from_module(in_class, "Controller");
	in_player->add_child(controller);
	Entity *sampler = make_from_module("DeviceSampler", "Input");
	sampler->set("controller", EntityPath("../Controller"));
	sampler->set("capture_mouse", true);
	in_player->add_child(sampler);
	return controller;
}

CanvasLayer *add_screen(Entity3D *in_root) {
	CanvasLayer *screen = heap_new(CanvasLayer);
	screen->set_name("Screen");
	in_root->add_child(screen);
	return screen;
}

Label *add_label(CanvasLayer *in_screen, const String &in_name_arg, const String &in_text, const Point2 &in_at) {
	Label *label = heap_new(Label);
	label->set_name(in_name_arg);
	label->set_text(in_text);
	in_screen->add_child(label);
	label->set_position(in_at);
	return label;
}

void add_key_action(ProjectSettings::CustomMap &out_settings, const String &in_name_arg, Key in_key, Key in_alternate) {
	Array events;
	for (const Key key : { in_key, in_alternate }) {
		if (key == Key::NONE) {
			continue;
		}
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_physical_keycode(key);
		events.push_back(event);
	}
	add_action(out_settings, in_name_arg, events);
}

void add_mouse_action(ProjectSettings::CustomMap &out_settings, const String &in_name_arg, MouseButton in_button) {
	Ref<InputEventMouseButton> event;
	event.instantiate();
	event->set_button_index(in_button);
	add_action(out_settings, in_name_arg, Array{ event });
}

void add_movement_actions(ProjectSettings::CustomMap &out_settings) {
	add_key_action(out_settings, "move_forward", Key::W, Key::UP);
	add_key_action(out_settings, "move_back", Key::S, Key::DOWN);
	add_key_action(out_settings, "move_left", Key::A, Key::LEFT);
	add_key_action(out_settings, "move_right", Key::D, Key::RIGHT);
	add_key_action(out_settings, "jump", Key::SPACE);
	add_key_action(out_settings, "sprint", Key::SHIFT);
	add_key_action(out_settings, "crouch", Key::C);
}

} // namespace TemplateParts
