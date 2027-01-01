/**************************************************************************/
/*  project_template.cpp                                                  */

#include "project_template.h"

#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/project_manager/lantern_cove.h"
#include "scene/planar/camera_planar.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/environment.h"
#include "scene/resources/prefab.h"
#include "scene/resources/sky.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sky_material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/center_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

namespace {

struct Recipe {
	ProjectTemplates::Entry entry;
	// Null for a starter kit, which is downloaded.
	Entity *(*build)();
	// Null when the template reads no input actions.
	void (*add_settings)(ProjectSettings::CustomMap &out_settings);
};

struct Action {
	const char *name;
	Key key;
	Key alternate;
};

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

Entity *build_empty_3d() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	Camera3D *camera = heap_new(Camera3D);
	camera->set_name("Camera");
	root->add_child(camera);
	camera->set_position(Vector3(0, 1.5f, 5));
	return root;
}

Entity *build_empty_2d() {
	Entity2D *root = heap_new(Entity2D);
	root->set_name("Main");
	Camera2D *camera = heap_new(Camera2D);
	camera->set_name("Camera");
	root->add_child(camera);
	return root;
}

// The sky, a ground, two steps and a wall, so a body has something to walk on.
void add_level(Entity3D *in_root) {
	add_daylight(in_root);
	add_block(in_root, "Ground", Vector3(60, 1, 60), Vector3(0, -0.5f, 0));
	add_block(in_root, "Step low", Vector3(4, 0.5f, 4), Vector3(6, 0.25f, -4));
	add_block(in_root, "Step high", Vector3(4, 1.0f, 4), Vector3(10, 0.5f, -4));
	add_block(in_root, "Wall", Vector3(12, 3, 1), Vector3(-6, 1.5f, -10));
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

Entity *build_third_person() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	add_level(root);
	CharacterBody3D *player = add_player(root);

	Ref<CapsuleMesh> capsule;
	capsule.instantiate();
	MeshInstance3D *look = heap_new(MeshInstance3D);
	look->set_name("Mesh");
	look->set_mesh(capsule);
	look->set_material_override(matte(Color(0.9f, 0.5f, 0.2f)));
	player->add_child(look);

	Entity *boom = make_from_module("CameraBoom3D", "Boom");
	player->add_child(boom);
	Camera3D *eye = heap_new(Camera3D);
	eye->set_name("Camera");
	boom->add_child(eye);

	add_controller(player, "ThirdPersonController3D")->set("boom", EntityPath("../Boom"));
	return root;
}

// No body mesh: the camera sits inside the capsule at eye height.
Entity *build_first_person() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	add_level(root);
	CharacterBody3D *player = add_player(root);

	Camera3D *eye = heap_new(Camera3D);
	eye->set_name("Camera");
	player->add_child(eye);

	add_controller(player, "FirstPersonController3D")->set("camera", EntityPath("../Camera"));
	return root;
}

Entity *build_interface_app() {
	Control *root = heap_new(Control);
	root->set_name("Main");
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	CenterContainer *center = heap_new(CenterContainer);
	center->set_name("Center");
	root->add_child(center);
	center->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_name("Column");
	column->set_custom_minimum_size(Size2(320, 0));
	center->add_child(column);

	Label *title = heap_new(Label);
	title->set_name("Title");
	title->set_text("Hello, Orblit");
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	column->add_child(title);

	LineEdit *field = heap_new(LineEdit);
	field->set_name("Name");
	field->set_placeholder("Your name");
	column->add_child(field);

	Button *go = heap_new(Button);
	go->set_name("Continue");
	go->set_text("Continue");
	column->add_child(go);
	return root;
}

void add_movement_actions(ProjectSettings::CustomMap &out_settings) {
	static const Action actions[] = {
		{ "move_forward", Key::W, Key::UP },
		{ "move_back", Key::S, Key::DOWN },
		{ "move_left", Key::A, Key::LEFT },
		{ "move_right", Key::D, Key::RIGHT },
		{ "jump", Key::SPACE, Key::NONE },
		{ "sprint", Key::SHIFT, Key::NONE },
		{ "crouch", Key::C, Key::NONE },
	};
	for (const Action &action : actions) {
		Array events;
		for (const Key key : { action.key, action.alternate }) {
			if (key == Key::NONE) {
				continue;
			}
			Ref<InputEventKey> event;
			event.instantiate();
			event->set_physical_keycode(key);
			events.push_back(event);
		}
		Dictionary binding;
		binding["deadzone"] = 0.2f;
		binding["events"] = events;
		out_settings[String("input/") + action.name] = binding;
	}
}

const Recipe *get_recipes(int &out_count) {
	static const Recipe recipes[] = {
		{ { "empty_3d", TTRC("Empty 3D"), TTRC("An Entity3D root and a camera."), "3D", ProjectTemplates::TONE_ACCENT }, build_empty_3d, nullptr },
		{ { "empty_2d", TTRC("Empty 2D"), TTRC("An Entity2D root and a camera."), "2D", ProjectTemplates::TONE_INFO }, build_empty_2d, nullptr },
		{ { "third_person", TTRC("Third person"), TTRC("A character, a camera and a small level."), "BoneMapHumanBody", ProjectTemplates::TONE_SUCCESS }, build_third_person, add_movement_actions },
		{ { "first_person", TTRC("First person"), TTRC("Walk and look around a small level."), "GuiVisibilityVisible", ProjectTemplates::TONE_INFO }, build_first_person, add_movement_actions },
		{ { "interface_app", TTRC("Interface app"), TTRC("Menus and forms, no game."), "CanvasLayer", ProjectTemplates::TONE_SUCCESS }, build_interface_app, nullptr },
		{ { "block_wilds", TTRC("Block Wilds"), TTRC("Dig, craft and light an endless cube world."), "GridMap", ProjectTemplates::TONE_ACCENT, "block-wilds", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "drone_yard", TTRC("Drone yard"), TTRC("Shoot ten rounds of drones in first or third person."), "RayCast3D", ProjectTemplates::TONE_INFO, "drone-yard", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "drone_yard_touch", TTRC("Drone yard for touch"), TTRC("The same yard with sticks and buttons on screen."), "VirtualJoystick", ProjectTemplates::TONE_INFO, "drone-yard-touch", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "quay_clash", TTRC("Quay clash"), TTRC("An arena shooter for up to eight players, with bots."), "NetworkSession", ProjectTemplates::TONE_INFO, "quay-clash", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "apex_garage", TTRC("Apex Garage"), TTRC("Look over 24 cars in an underground garage."), "VehicleBody3D", ProjectTemplates::TONE_ACCENT, "apex-garage", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "turndown", TTRC("Turndown"), TTRC("A night shift in a hotel with eight rooms to make up."), "SpotLight3D", ProjectTemplates::TONE_INFO, "turndown", ProjectTemplates::SECTION_GAMES }, nullptr, nullptr },
		{ { "stormy_woods", TTRC("Stormy Woods"), TTRC("A cabin in the trees, at night, in a storm."), "GPUParticles3D", ProjectTemplates::TONE_INFO, "stormy-woods", ProjectTemplates::SECTION_SCENES }, nullptr, nullptr },
		{ { "foggy_lake", TTRC("Foggy Lake"), TTRC("Still water and pine shores under morning fog."), "FogVolume", ProjectTemplates::TONE_SUCCESS, "foggy-lake", ProjectTemplates::SECTION_SCENES }, nullptr, nullptr },
		{ { "ruined_city", TTRC("Ruined City"), TTRC("Streets that nature is taking back."), "MultiMeshInstance3D", ProjectTemplates::TONE_ACCENT, "ruined-city", ProjectTemplates::SECTION_SCENES }, nullptr, nullptr },
		{ { "abandoned_dome", TTRC("Abandoned Dome"), TTRC("A war-torn observatory under artillery at dusk."), "SphereMesh", ProjectTemplates::TONE_WARNING, "abandoned-dome", ProjectTemplates::SECTION_SCENES }, nullptr, nullptr },
		{ { ProjectTemplates::SAMPLE_ID, TTRC("Lantern Cove"), TTRC("A harbour at dusk to look around."), "Camera", ProjectTemplates::TONE_WARNING }, LanternCove::build, nullptr },
	};
	out_count = sizeof(recipes) / sizeof(recipes[0]);
	return recipes;
}

void adopt(Entity *in_root, Entity *in_node_arg) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		child->set_owner(in_root);
		adopt(in_root, child);
	}
}

} //namespace

int ProjectTemplates::get_count() {
	int count = 0;
	get_recipes(count);
	return count;
}

const ProjectTemplates::Entry &ProjectTemplates::get_entry(int in_index) {
	int count = 0;
	const Recipe *recipes = get_recipes(count);
	RETURN_VALUE_IF_BAD_INDEX(in_index, count, recipes[0].entry);
	return recipes[in_index].entry;
}

int ProjectTemplates::find_index(const String &in_id_arg) {
	int count = 0;
	const Recipe *recipes = get_recipes(count);
	for (int i = 0; i < count; i++) {
		if (in_id_arg == recipes[i].entry.id) {
			return i;
		}
	}
	return -1;
}

String ProjectTemplates::get_download_url(const String &in_id_arg) {
	const int index = find_index(in_id_arg);
	if (index < 0 || get_entry(index).repo == nullptr) {
		return String();
	}
	return vformat("https://github.com/ChxisB/%s/releases/latest/download/%s.zip", get_entry(index).repo, get_entry(index).repo);
}

bool ProjectTemplates::is_download(const String &in_id_arg) {
	return !get_download_url(in_id_arg).is_empty();
}

Error ProjectTemplates::apply(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings) {
	const int index = find_index(in_id_arg);
	RETURN_VALUE_IF_MSG(index < 0, ERR_DOES_NOT_EXIST, vformat("No project template has the id \"%s\".", in_id_arg));
	int count = 0;
	const Recipe &recipe = get_recipes(count)[index];

	RETURN_VALUE_IF_MSG(recipe.build == nullptr, ERR_UNAVAILABLE, vformat("The project template \"%s\" is a download.", in_id_arg));
	Entity *scene = recipe.build();
	adopt(scene, scene);
	Ref<Prefab> prefab;
	prefab.instantiate();
	Error err = prefab->pack(scene);
	heap_delete(scene);
	RETURN_VALUE_IF(err != OK, err);

	err = ResourceSaver::save(prefab, in_dir_arg.path_join("main.oscn"));
	RETURN_VALUE_IF(err != OK, err);

	out_settings["application/run/main_scene"] = "res://main.oscn";
	if (recipe.add_settings != nullptr) {
		recipe.add_settings(out_settings);
	}
	return OK;
}
