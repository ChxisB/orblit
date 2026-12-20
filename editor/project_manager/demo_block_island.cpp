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
#include "scene/stage/canvas_layer.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/label.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoBlockIsland {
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

// The hotbar, in pixels. It is centered on the bottom edge of the window.
constexpr int SWATCH = 32;
constexpr int SWATCH_STEP = SWATCH + 8;
constexpr int HOTBAR_LEFT = -(SWATCH_STEP * BLOCK_COUNT - 8) / 2;
constexpr int HOTBAR_TOP = -56;
// How far the marker behind the chosen swatch sticks out.
constexpr int MARK = 4;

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

void add_swatch(Control *in_hotbar, const String &in_name_arg, const Color &in_color, const Rect2 &in_rect) {
	ColorRect *swatch = heap_new(ColorRect);
	swatch->set_name(in_name_arg);
	swatch->set_color(in_color);
	swatch->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	in_hotbar->add_child(swatch);
	swatch->set_position(in_rect.position);
	swatch->set_size(in_rect.size);
}

// One square for each block, in number key order, with a marker on the chosen one.
void add_hotbar(CanvasLayer *in_screen) {
	Control *hotbar = heap_new(Control);
	hotbar->set_name("Hotbar");
	hotbar->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	in_screen->add_child(hotbar);
	hotbar->set_anchors_preset(Control::PRESET_CENTER_BOTTOM);
	add_swatch(hotbar, "Chosen", Color(1, 1, 1), Rect2(HOTBAR_LEFT - MARK, HOTBAR_TOP - MARK, SWATCH + 2 * MARK, SWATCH + 2 * MARK));
	for (int i = 0; i < BLOCK_COUNT; i++) {
		add_swatch(hotbar, LOOKS[i].name, LOOKS[i].color, Rect2(HOTBAR_LEFT + i * SWATCH_STEP, HOTBAR_TOP, SWATCH, SWATCH));
	}
}

void add_text(Entity3D *in_root) {
	CanvasLayer *screen = TemplateParts::add_screen(in_root);
	add_hotbar(screen);
	TemplateParts::add_label(screen, "Crosshair", "+", Point2())->set_anchors_and_offsets_preset(Control::PRESET_CENTER);
	TemplateParts::add_label(screen, "Help", "Left click: break    Right click: place    1-6 or Q: choose a block", Point2(16, 16));
	TemplateParts::add_label(screen, "Block", LOOKS[GRASS].name, Point2(16, 44));
}

// The cell beside the face the ray hit, `in_sign` halves of a block along its
// normal: -1 is the block hit, +1 is the empty cell on top of it.
int add_cell(GraphRecipe &io_recipe, int in_ray, int in_island, int in_row, const char *in_sign) {
	const int point = io_recipe.add_step("query_method", Point2i(0, in_row), GraphRecipe::method_of("RayCast3D", "get_collision_point"));
	const int normal = io_recipe.add_step("query_method", Point2i(0, in_row + 1), GraphRecipe::method_of("RayCast3D", "get_collision_normal"));
	Dictionary halved = GraphRecipe::with("operator", "*");
	halved["b"] = 0.5;
	const int half = io_recipe.add_step("operator", Point2i(1, in_row + 1), halved);
	const int target = io_recipe.add_step("operator", Point2i(2, in_row), GraphRecipe::with("operator", in_sign));
	const int local = io_recipe.add_step("query_method", Point2i(3, in_row), GraphRecipe::method_of("Entity3D", "to_local"));
	const int cell = io_recipe.add_step("query_method", Point2i(4, in_row), GraphRecipe::method_of("GridMap", "local_to_map"));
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

// True when a block in in_cell would overlap the player. The controller stands a
// capsule 1.8 tall and 0.45 in radius on the body's origin, so the box holds
// every cell center closer than half a block to it, less a hair so cells that
// only touch stay open.
int add_overlap(GraphRecipe &io_recipe, int in_island, int in_cell, int in_row) {
	const int center = io_recipe.add_value("query_method", Point2i(5, in_row), GraphRecipe::method_of("GridMap", "map_to_local"), { in_island, in_cell });
	const int player = io_recipe.add_step("entity_at_path", Point2i(4, in_row + 1), GraphRecipe::with("path", "../Player"));
	const int stands = io_recipe.add_value("get_property", Point2i(5, in_row + 1), GraphRecipe::property_of("Entity3D", "global_position"), { player });
	const int offset = io_recipe.add_value("operator", Point2i(6, in_row), GraphRecipe::with("operator", "-"), { center, stands });
	const AABB touching(Vector3(-0.94f, -0.49f, -0.94f), Vector3(1.88f, 2.78f, 1.88f));
	const int box = io_recipe.add_step("constant", Point2i(6, in_row + 1), GraphRecipe::with("value", touching));
	Dictionary inside;
	inside["type"] = "AABB";
	inside["method"] = "has_point";
	return io_recipe.add_value("query_builtin", Point2i(7, in_row), inside, { box, offset });
}

// Each physics frame: when the ray meets a block, the left button takes it away
// and the right button puts the chosen block against it, unless the player is
// standing there.
void write_building(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int ray = io_recipe.add_step("entity_at_path", Point2i(0, 2), GraphRecipe::with("path", "../Player/Camera/Ray"));
	const int island = io_recipe.add_step("entity_at_path", Point2i(0, 3), GraphRecipe::with("path", "../Island"));
	const int meets = io_recipe.add_step("query_method", Point2i(1, 1), GraphRecipe::method_of("RayCast3D", "is_colliding"));
	const int if_meets = io_recipe.add_step("branch", Point2i(2, 0));
	const int left = io_recipe.add_step("input_action", Point2i(2, 1), GraphRecipe::pressed("break_block"));
	const int if_left = io_recipe.add_step("branch", Point2i(3, 0));
	const int right = io_recipe.add_step("input_action", Point2i(3, 2), GraphRecipe::pressed("place_block"));
	const int if_right = io_recipe.add_step("branch", Point2i(4, 1));
	io_recipe.wire(ray, 0, meets, 0);
	io_recipe.wire(entry, 0, if_meets, 0);
	io_recipe.wire(meets, 0, if_meets, 1);
	io_recipe.wire(if_meets, 0, if_left, 0);
	io_recipe.wire(left, 0, if_left, 1);
	io_recipe.wire(if_left, 1, if_right, 0);
	io_recipe.wire(right, 0, if_right, 1);

	// An unwired argument goes by its position. The second is the item, and -1 is none.
	Dictionary empty = GraphRecipe::method_of("GridMap", "set_cell_item");
	empty["argument_1"] = -1;
	const int take = io_recipe.add_step("call_method", Point2i(6, 0), empty);
	io_recipe.wire(if_left, 0, take, 0);
	io_recipe.wire(island, 0, take, 1);
	io_recipe.wire(add_cell(io_recipe, ray, island, 4, "-"), 0, take, 2);

	const int chosen = io_recipe.add_step("get", Point2i(5, 3), GraphRecipe::with("name", "block"));
	const int put = io_recipe.add_step("call_method", Point2i(6, 1), GraphRecipe::method_of("GridMap", "set_cell_item"));
	const int target = add_cell(io_recipe, ray, island, 7, "+");
	const int in_the_way = io_recipe.add_step("branch", Point2i(5, 1));
	io_recipe.wire(if_right, 0, in_the_way, 0);
	io_recipe.wire(add_overlap(io_recipe, island, target, 9), 0, in_the_way, 1);
	io_recipe.wire(in_the_way, 1, put, 0);
	io_recipe.wire(island, 0, put, 1);
	io_recipe.wire(target, 0, put, 2);
	io_recipe.wire(chosen, 0, put, 3);
}

// Writes the chosen block's name and moves the marker to its swatch.
void write_showing(GraphRecipe &io_recipe) {
	Array names;
	for (const BlockLook &look : LOOKS) {
		names.push_back(look.name);
	}
	io_recipe.add_function("show_block");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int chosen = io_recipe.add_step("get", Point2i(0, 1), GraphRecipe::with("name", "block"));
	const int list = io_recipe.add_step("constant", Point2i(0, 2), GraphRecipe::with("value", names));
	Dictionary element;
	element["type"] = "Array";
	element["method"] = "get";
	const int name = io_recipe.add_value("query_builtin", Point2i(1, 2), element, { list, chosen });
	const int label = io_recipe.add_step("entity_at_path", Point2i(1, 1), GraphRecipe::with("path", "../Screen/Block"));
	const int write = io_recipe.add_action("set_property", Point2i(2, 0), GraphRecipe::property_of("Label", "text"), { label, name });

	Dictionary across = GraphRecipe::with("operator", "*");
	across["a"] = Vector2(SWATCH_STEP, 0);
	const int shift = io_recipe.add_step("operator", Point2i(1, 3), across);
	Dictionary along = GraphRecipe::with("operator", "+");
	along["b"] = Vector2(HOTBAR_LEFT - MARK, HOTBAR_TOP - MARK);
	const int spot = io_recipe.add_value("operator", Point2i(2, 3), along, { shift });
	const int marker = io_recipe.add_step("entity_at_path", Point2i(2, 1), GraphRecipe::with("path", "../Screen/Hotbar/Chosen"));
	const int move = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("Control", "position"), { marker, spot });

	io_recipe.wire(chosen, 0, shift, 1);
	io_recipe.wire(entry, 0, write, 0);
	io_recipe.wire(write, 0, move, 0);
}

// Sets the block to the value from in_source and shows it.
void add_choose(GraphRecipe &io_recipe, int in_from, int in_source, int in_column, int in_row) {
	const int store = io_recipe.add_step("set", Point2i(in_column, in_row), GraphRecipe::with("name", "block"));
	const int show = io_recipe.add_step("call_function", Point2i(in_column + 1, in_row), GraphRecipe::with("function", "show_block"));
	io_recipe.wire(in_from, 0, store, 0);
	io_recipe.wire(in_source, 0, store, 1);
	io_recipe.wire(store, 0, show, 0);
}

// Each frame: a number key picks its block, and Q takes the next one.
void write_choosing(GraphRecipe &io_recipe) {
	io_recipe.add_function("_frame");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	Dictionary numbers;
	numbers["from"] = 1;
	numbers["to"] = int(BLOCK_COUNT);
	const int keys = io_recipe.add_step("count_loop", Point2i(1, 0), numbers);
	Dictionary named = GraphRecipe::with("operator", "%");
	named["a"] = "block_%d";
	const int action = io_recipe.add_step("operator", Point2i(1, 1), named);
	const int input = io_recipe.add_step("singleton", Point2i(1, 2), GraphRecipe::with("name", "Input"));
	Dictionary just = GraphRecipe::method_of("Input", "is_action_just_pressed");
	just["argument_1"] = false;
	const int typed = io_recipe.add_value("query_method", Point2i(2, 1), just, { input, action });
	const int if_typed = io_recipe.add_step("branch", Point2i(2, 0));
	Dictionary one_less = GraphRecipe::with("operator", "-");
	one_less["b"] = 1;
	const int numbered = io_recipe.add_step("operator", Point2i(3, 1), one_less);
	io_recipe.wire(entry, 0, keys, 0);
	io_recipe.wire(keys, 2, action, 1);
	io_recipe.wire(keys, 0, if_typed, 0);
	io_recipe.wire(typed, 0, if_typed, 1);
	io_recipe.wire(keys, 2, numbered, 0);
	add_choose(io_recipe, if_typed, numbered, 3, 0);

	const int pressed = io_recipe.add_step("input_action", Point2i(1, 4), GraphRecipe::pressed("next_block"));
	const int if_pressed = io_recipe.add_step("branch", Point2i(2, 3));
	const int current = io_recipe.add_step("get", Point2i(1, 5), GraphRecipe::with("name", "block"));
	Dictionary one_more = GraphRecipe::with("operator", "+");
	one_more["b"] = 1;
	const int next = io_recipe.add_value("operator", Point2i(2, 5), one_more, { current });
	Dictionary around = GraphRecipe::with("operator", "%");
	around["b"] = int(BLOCK_COUNT);
	const int wrapped = io_recipe.add_value("operator", Point2i(3, 5), around, { next });
	io_recipe.wire(keys, 1, if_pressed, 0);
	io_recipe.wire(pressed, 0, if_pressed, 1);
	add_choose(io_recipe, if_pressed, wrapped, 3, 3);
}

} // namespace
} // namespace DemoBlockIsland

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
	add_text(root);
	return root;
}

void DemoBlockIsland::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	TemplateParts::add_mouse_action(out_settings, "break_block", MouseButton::LEFT);
	TemplateParts::add_mouse_action(out_settings, "place_block", MouseButton::RIGHT);
	TemplateParts::add_key_action(out_settings, "next_block", Key::Q);
	for (int i = 0; i < BLOCK_COUNT; i++) {
		TemplateParts::add_key_action(out_settings, vformat("block_%d", i + 1), Key(int(Key::KEY_1) + i));
	}
}

Error DemoBlockIsland::add_scripts(Entity *in_root, const String &in_dir_arg) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("block", Variant::INT);
	write_building(recipe);
	write_showing(recipe);
	write_choosing(recipe);
	const Error error = recipe.save(in_dir_arg, "builder.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Builder"))->set_script(recipe.get_script());
	return OK;
}
