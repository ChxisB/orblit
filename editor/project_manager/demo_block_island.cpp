/**************************************************************************/
/*  demo_block_island.cpp                                                 */

#include "demo_block_island.h"

#include "core/math/vector2.h"
#include "editor/project_manager/graph_recipe.h"
#include "editor/project_manager/template_parts.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/ray_cast_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/label.h"

namespace {

enum Block {
	GRASS,
	SOIL,
	STONE,
	SAND,
	WOOD,
	LEAVES,
	BLOCK_COUNT,
};

struct BlockLook {
	const char *name;
	Color color;
};

const BlockLook LOOKS[BLOCK_COUNT] = {
	{ "Grass", Color(0.36f, 0.66f, 0.27f) },
	{ "Soil", Color(0.48f, 0.33f, 0.21f) },
	{ "Stone", Color(0.52f, 0.54f, 0.57f) },
	{ "Sand", Color(0.86f, 0.78f, 0.52f) },
	{ "Wood", Color(0.40f, 0.26f, 0.14f) },
	{ "Leaves", Color(0.20f, 0.48f, 0.22f) },
};

constexpr int RADIUS = 18;

Ref<MeshLibrary> make_blocks() {
	Ref<BoxShape3D> shape;
	shape.instantiate();
	Ref<MeshLibrary> library;
	library.instantiate();
	for (int i = 0; i < BLOCK_COUNT; i++) {
		Ref<BoxMesh> mesh;
		mesh.instantiate();
		mesh->set_material(TemplateParts::matte(LOOKS[i].color));
		library->create_item(i);
		library->set_item_name(i, LOOKS[i].name);
		library->set_item_mesh(i, mesh);
		library->set_item_shapes(i, { { shape, Transform3D() } });
	}
	return library;
}

// Blocks stacked in one column of the island. Zero is open sea.
int column_height(int in_x, int in_z) {
	const float out = Vector2(in_x, in_z).length() / RADIUS;
	if (out >= 1.0f) {
		return 0;
	}
	const float hills = Math::sin(in_x * 0.35f) * Math::cos(in_z * 0.28f);
	return int(Math::round(6.0f * (1.0f - out * out) + 1.5f * hills));
}

void set_block(Entity *in_island, const Vector3i &in_cell, Block in_block) {
	in_island->call("set_cell_item", in_cell, int(in_block));
}

void add_column(Entity *in_island, int in_x, int in_z) {
	const int height = column_height(in_x, in_z);
	for (int y = 0; y < height; y++) {
		Block block = y >= height - 3 ? SOIL : STONE;
		if (y == height - 1) {
			block = height <= 2 ? SAND : GRASS;
		}
		set_block(in_island, Vector3i(in_x, y, in_z), block);
	}
}

void add_tree(Entity *in_island, int in_x, int in_z) {
	const int ground = column_height(in_x, in_z);
	for (int y = 0; y < 2; y++) {
		for (int x = -1; x <= 1; x++) {
			for (int z = -1; z <= 1; z++) {
				set_block(in_island, Vector3i(in_x + x, ground + 3 + y, in_z + z), LEAVES);
			}
		}
	}
	for (int y = 0; y < 4; y++) {
		set_block(in_island, Vector3i(in_x, ground + y, in_z), WOOD);
	}
}

Entity *make_island() {
	Entity *island = TemplateParts::make_from_module("GridMap", "Island");
	island->set("mesh_library", make_blocks());
	island->set("cell_size", Vector3(1, 1, 1));
	for (int x = -RADIUS; x <= RADIUS; x++) {
		for (int z = -RADIUS; z <= RADIUS; z++) {
			add_column(island, x, z);
		}
	}
	for (const Vector2i &at : { Vector2i(-7, 4), Vector2i(5, -8), Vector2i(8, 6), Vector2i(-4, -9) }) {
		add_tree(island, at.x, at.y);
	}
	return island;
}

// Shallow water over a floor, so a walk off the beach is a wade and not a fall.
void add_sea(Entity3D *in_root) {
	TemplateParts::add_block(in_root, "Sea floor", Vector3(160, 1, 160), Vector3(0, -0.5f, 0));
	Ref<StandardMaterial3D> water = TemplateParts::matte(Color(0.18f, 0.45f, 0.72f, 0.7f));
	water->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	water->set_roughness(0.15f);
	Ref<PlaneMesh> plane;
	plane.instantiate();
	plane->set_size(Size2(160, 160));
	plane->set_material(water);
	MeshInstance3D *sea = heap_new(MeshInstance3D);
	sea->set_name("Sea");
	sea->set_mesh(plane);
	in_root->add_child(sea);
	sea->set_position(Vector3(0, 0.6f, 0));
}

void add_walker(Entity3D *in_root) {
	CharacterBody3D *player = TemplateParts::add_player(in_root);
	player->set_position(Vector3(0.5f, column_height(0, 0) + 1.5f, 0.5f));

	Camera3D *eye = heap_new(Camera3D);
	eye->set_name("Camera");
	player->add_child(eye);
	eye->set_position(Vector3(0, 0.6f, 0));

	RayCast3D *reach = heap_new(RayCast3D);
	reach->set_name("Ray");
	reach->set_target_position(Vector3(0, 0, -5));
	eye->add_child(reach);

	TemplateParts::add_controller(player, "FirstPersonController3D")->set("camera", EntityPath("../Camera"));
}

Label *add_label(CanvasLayer *in_screen, const String &in_name_arg, const String &in_text, const Point2 &in_at) {
	Label *label = heap_new(Label);
	label->set_name(in_name_arg);
	label->set_text(in_text);
	in_screen->add_child(label);
	label->set_position(in_at);
	return label;
}

void add_screen(Entity3D *in_root) {
	CanvasLayer *screen = heap_new(CanvasLayer);
	screen->set_name("Screen");
	in_root->add_child(screen);
	add_label(screen, "Crosshair", "+", Point2())->set_anchors_and_offsets_preset(Control::PRESET_CENTER);
	add_label(screen, "Help", "Left click: break    Right click: place    Q: next block", Point2(16, 16));
	add_label(screen, "Block", LOOKS[GRASS].name, Point2(16, 44));
}

Dictionary of_method(const char *in_class, const char *in_method) {
	Dictionary parameters;
	parameters["class"] = in_class;
	parameters["method"] = in_method;
	return parameters;
}

Dictionary of_press(const char *in_action) {
	Dictionary parameters;
	parameters["action"] = in_action;
	parameters["state"] = "just_pressed";
	return parameters;
}

Dictionary of(const char *in_key, const Variant &in_value) {
	Dictionary parameters;
	parameters[in_key] = in_value;
	return parameters;
}

// The arguments the engine passes to `_frame` and `_step`.
Dictionary of_tick() {
	Dictionary delta;
	delta["name"] = "delta";
	delta["type"] = int(Variant::FLOAT);
	return of("arguments", Array{ delta });
}

// The cell beside the face the ray hit, `in_sign` halves of a block along its
// normal: -1 is the block hit, +1 is the empty cell on top of it.
int add_cell(GraphRecipe &io_recipe, int in_ray, int in_island, int in_row, const char *in_sign) {
	const int point = io_recipe.add_step("query_method", Point2i(0, in_row), of_method("RayCast3D", "get_collision_point"));
	const int normal = io_recipe.add_step("query_method", Point2i(0, in_row + 1), of_method("RayCast3D", "get_collision_normal"));
	Dictionary halved = of("operator", "*");
	halved["b"] = 0.5;
	const int half = io_recipe.add_step("operator", Point2i(1, in_row + 1), halved);
	const int target = io_recipe.add_step("operator", Point2i(2, in_row), of("operator", in_sign));
	const int local = io_recipe.add_step("query_method", Point2i(3, in_row), of_method("Entity3D", "to_local"));
	const int cell = io_recipe.add_step("query_method", Point2i(4, in_row), of_method("GridMap", "local_to_map"));
	io_recipe.wire(in_ray, 0, point, 0);
	io_recipe.wire(in_ray, 0, normal, 0);
	io_recipe.wire(normal, 0, half, 0);
	io_recipe.wire(point, 0, target, 0);
	io_recipe.wire(half, 0, target, 1);
	io_recipe.wire(in_island, 0, local, 0);
	io_recipe.wire(target, 0, local, 1);
	io_recipe.wire(in_island, 0, cell, 0);
	io_recipe.wire(local, 0, cell, 1);
	return cell;
}

// Each physics frame: when the ray meets a block, the left button takes it away
// and the right button puts the chosen block against it.
void write_building(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), of_tick());
	const int ray = io_recipe.add_step("entity_at_path", Point2i(0, 2), of("path", "../Player/Camera/Ray"));
	const int island = io_recipe.add_step("entity_at_path", Point2i(0, 3), of("path", "../Island"));
	const int meets = io_recipe.add_step("query_method", Point2i(1, 1), of_method("RayCast3D", "is_colliding"));
	const int if_meets = io_recipe.add_step("branch", Point2i(2, 0));
	const int left = io_recipe.add_step("input_action", Point2i(2, 1), of_press("break_block"));
	const int if_left = io_recipe.add_step("branch", Point2i(3, 0));
	const int right = io_recipe.add_step("input_action", Point2i(3, 2), of_press("place_block"));
	const int if_right = io_recipe.add_step("branch", Point2i(4, 1));
	io_recipe.wire(ray, 0, meets, 0);
	io_recipe.wire(entry, 0, if_meets, 0);
	io_recipe.wire(meets, 0, if_meets, 1);
	io_recipe.wire(if_meets, 0, if_left, 0);
	io_recipe.wire(left, 0, if_left, 1);
	io_recipe.wire(if_left, 1, if_right, 0);
	io_recipe.wire(right, 0, if_right, 1);

	// An unwired argument goes by its position. The second is the item, and -1 is none.
	Dictionary empty = of_method("GridMap", "set_cell_item");
	empty["argument_1"] = -1;
	const int take = io_recipe.add_step("call_method", Point2i(6, 0), empty);
	io_recipe.wire(if_left, 0, take, 0);
	io_recipe.wire(island, 0, take, 1);
	io_recipe.wire(add_cell(io_recipe, ray, island, 4, "-"), 0, take, 2);

	const int chosen = io_recipe.add_step("get", Point2i(5, 3), of("name", "block"));
	const int put = io_recipe.add_step("call_method", Point2i(6, 1), of_method("GridMap", "set_cell_item"));
	io_recipe.wire(if_right, 0, put, 0);
	io_recipe.wire(island, 0, put, 1);
	io_recipe.wire(add_cell(io_recipe, ray, island, 7, "+"), 0, put, 2);
	io_recipe.wire(chosen, 0, put, 3);
}

// Q moves to the next block and shows its name.
void write_choosing(GraphRecipe &io_recipe) {
	Array names;
	for (const BlockLook &look : LOOKS) {
		names.push_back(look.name);
	}
	io_recipe.add_function("_frame");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), of_tick());
	const int pressed = io_recipe.add_step("input_action", Point2i(0, 1), of_press("next_block"));
	const int if_pressed = io_recipe.add_step("branch", Point2i(1, 0));
	const int current = io_recipe.add_step("get", Point2i(0, 2), of("name", "block"));
	Dictionary one_more = of("operator", "+");
	one_more["b"] = 1;
	const int next = io_recipe.add_step("operator", Point2i(1, 2), one_more);
	Dictionary around = of("operator", "%");
	around["b"] = int(BLOCK_COUNT);
	const int wrapped = io_recipe.add_step("operator", Point2i(2, 2), around);
	const int store = io_recipe.add_step("set", Point2i(2, 0), of("name", "block"));
	const int list = io_recipe.add_step("constant", Point2i(2, 3), of("value", names));
	Dictionary element;
	element["type"] = "Array";
	element["method"] = "get";
	const int name = io_recipe.add_step("query_builtin", Point2i(3, 3), element);
	// A value step is worked out again at each read, so the label reads what was stored.
	const int stored = io_recipe.add_step("get", Point2i(2, 4), of("name", "block"));
	const int label = io_recipe.add_step("entity_at_path", Point2i(3, 2), of("path", "../Screen/Block"));
	Dictionary text;
	text["class"] = "Label";
	text["property"] = "text";
	const int show = io_recipe.add_step("set_property", Point2i(4, 0), text);

	io_recipe.wire(entry, 0, if_pressed, 0);
	io_recipe.wire(pressed, 0, if_pressed, 1);
	io_recipe.wire(current, 0, next, 0);
	io_recipe.wire(next, 0, wrapped, 0);
	io_recipe.wire(if_pressed, 0, store, 0);
	io_recipe.wire(wrapped, 0, store, 1);
	io_recipe.wire(list, 0, name, 0);
	io_recipe.wire(stored, 0, name, 1);
	io_recipe.wire(store, 0, show, 0);
	io_recipe.wire(label, 0, show, 1);
	io_recipe.wire(name, 0, show, 2);
}

} // namespace

Entity *DemoBlockIsland::build() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	TemplateParts::add_daylight(root);
	add_sea(root);
	root->add_child(make_island());
	add_walker(root);

	Entity *builder = heap_new(Entity);
	builder->set_name("Builder");
	root->add_child(builder);
	add_screen(root);
	return root;
}

void DemoBlockIsland::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	TemplateParts::add_mouse_action(out_settings, "break_block", MouseButton::LEFT);
	TemplateParts::add_mouse_action(out_settings, "place_block", MouseButton::RIGHT);
	TemplateParts::add_key_action(out_settings, "next_block", Key::Q);
}

Error DemoBlockIsland::add_scripts(Entity *in_root, const String &in_dir_arg) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("block", Variant::INT);
	write_building(recipe);
	write_choosing(recipe);
	const Error error = recipe.save(in_dir_arg, "builder.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Builder"))->set_script(recipe.get_script());
	return OK;
}
