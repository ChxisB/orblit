/**************************************************************************/
/*  project_template.cpp                                                  */

#include "project_template.h"

#include "core/io/resource_saver.h"
#include "editor/project_manager/demo_block_island.h"
#include "editor/project_manager/demo_car_yard.h"
#include "editor/project_manager/demo_cellar.h"
#include "editor/project_manager/demo_drone_yard.h"
#include "editor/project_manager/demo_orb_rush.h"
#include "editor/project_manager/lantern_cove.h"
#include "editor/project_manager/template_parts.h"
#include "scene/planar/camera_planar.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/center_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

namespace {

using namespace TemplateParts;

struct Recipe {
	ProjectTemplates::Entry entry;
	Entity *(*build)();
	// Null when the template reads no input actions.
	void (*add_settings)(ProjectSettings::CustomMap &out_settings);
	// Writes the template's scripts into the folder and puts them on the scene. Null when it has none.
	Error (*add_scripts)(Entity *in_root, const String &in_dir_arg);
};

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

const Recipe *get_recipes(int &out_count) {
	static const Recipe recipes[] = {
		{ { "empty_3d", TTRC("Empty 3D"), TTRC("An Entity3D root and a camera."), "3D", ProjectTemplates::TONE_ACCENT }, build_empty_3d, nullptr, nullptr },
		{ { "empty_2d", TTRC("Empty 2D"), TTRC("An Entity2D root and a camera."), "2D", ProjectTemplates::TONE_INFO }, build_empty_2d, nullptr, nullptr },
		{ { "third_person", TTRC("Third person"), TTRC("A character, a camera and a small level."), "BoneMapHumanBody", ProjectTemplates::TONE_SUCCESS }, build_third_person, add_movement_actions, nullptr },
		{ { "first_person", TTRC("First person"), TTRC("Walk and look around a small level."), "GuiVisibilityVisible", ProjectTemplates::TONE_INFO }, build_first_person, add_movement_actions, nullptr },
		{ { "interface_app", TTRC("Interface app"), TTRC("Menus and forms, no game."), "CanvasLayer", ProjectTemplates::TONE_SUCCESS }, build_interface_app, nullptr, nullptr },
		{ { "block_island", TTRC("Block island"), TTRC("Walk a small island, break blocks and build."), "GridMap", ProjectTemplates::TONE_ACCENT }, DemoBlockIsland::build, DemoBlockIsland::add_settings, DemoBlockIsland::add_scripts },
		{ { "dark_cellar", TTRC("Dark cellar"), TTRC("Find the fuses before you are heard."), "SpotLight3D", ProjectTemplates::TONE_WARNING }, DemoCellar::build, DemoCellar::add_settings, DemoCellar::add_scripts },
		{ { "drone_yard", TTRC("Drone yard"), TTRC("Shoot drones in first or third person."), "RayCast3D", ProjectTemplates::TONE_INFO }, DemoDroneYard::build, DemoDroneYard::add_settings, DemoDroneYard::add_scripts },
		{ { "drone_yard_touch", TTRC("Drone yard for touch"), TTRC("The same yard with sticks and buttons on screen."), "VirtualJoystick", ProjectTemplates::TONE_INFO }, DemoDroneYard::build_touch, DemoDroneYard::add_touch_settings, DemoDroneYard::add_touch_scripts },
		{ { "orb_rush", TTRC("Orb rush"), TTRC("Race up to three friends for orbs over the network."), "NetworkSession", ProjectTemplates::TONE_INFO }, DemoOrbRush::build, DemoOrbRush::add_settings, DemoOrbRush::add_scripts },
		{ { "car_yard", TTRC("Car yard"), TTRC("Pick from 24 cars, then drive on a test road."), "VehicleBody3D", ProjectTemplates::TONE_ACCENT }, DemoCarYard::build, DemoCarYard::add_settings, DemoCarYard::add_scripts },
		{ { ProjectTemplates::SAMPLE_ID, TTRC("Lantern Cove"), TTRC("A harbour at dusk to look around."), "Camera", ProjectTemplates::TONE_WARNING }, LanternCove::build, nullptr, nullptr },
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

Error ProjectTemplates::apply(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings) {
	const int index = find_index(in_id_arg);
	RETURN_VALUE_IF_MSG(index < 0, ERR_DOES_NOT_EXIST, vformat("No project template has the id \"%s\".", in_id_arg));
	int count = 0;
	const Recipe &recipe = get_recipes(count)[index];

	Entity *scene = recipe.build();
	adopt(scene, scene);
	Error err = recipe.add_scripts != nullptr ? recipe.add_scripts(scene, in_dir_arg) : OK;
	if (err != OK) {
		heap_delete(scene);
		return err;
	}
	Ref<Prefab> prefab;
	prefab.instantiate();
	err = prefab->pack(scene);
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
