/**************************************************************************/
/*  demo_car_yard.cpp                                                     */

#include "demo_car_yard.h"

#include "editor/project_manager/demo_car_models.h"
#include "editor/project_manager/graph_recipe.h"
#include "editor/project_manager/template_parts.h"
#include "scene/resources/spatial/cylinder_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoCarYard {
namespace {

// The road lies well away from the garage, and runs towards +Z.
constexpr float ROAD_X = 200.0f;
constexpr float ROAD_LENGTH = 600.0f;
constexpr float ROAD_WIDTH = 14.0f;
const Vector3 ROAD_START(ROAD_X, 0.3f, 0);

MeshInstance3D *add_mesh(Entity *in_on, const String &in_name_arg, const Ref<PrimitiveMesh> &in_mesh, const Color &in_color, const Vector3 &in_at) {
	in_mesh->set_material(TemplateParts::matte(in_color));
	MeshInstance3D *look = heap_new(MeshInstance3D);
	look->set_name(in_name_arg);
	look->set_mesh(in_mesh);
	look->set_position(in_at);
	in_on->add_child(look);
	return look;
}

void add_spot(Entity3D *in_root, const String &in_name_arg, const Vector3 &in_at, const Color &in_color) {
	SpotLight3D *spot = heap_new(SpotLight3D);
	spot->set_name(in_name_arg);
	spot->set_color(in_color);
	spot->set_param(Light3D::PARAM_RANGE, 18.0f);
	spot->set_param(Light3D::PARAM_ENERGY, 6.0f);
	spot->set_param(Light3D::PARAM_SPOT_ANGLE, 34.0f);
	in_root->add_child(spot);
	spot->set_transform(Transform3D(Basis(), in_at).looking_at(Vector3(0, 0.6f, 0)));
}

void add_camera(Entity3D *in_root, const String &in_name_arg, const Vector3 &in_at, const Vector3 &in_target) {
	Camera3D *camera = heap_new(Camera3D);
	camera->set_name(in_name_arg);
	in_root->add_child(camera);
	camera->set_transform(Transform3D(Basis(), in_at).looking_at(in_target));
}

void add_garage(Entity3D *in_root) {
	TemplateParts::add_block(in_root, "Garage floor", Vector3(18, 1, 18), Vector3(0, -0.5f, 0));
	Ref<CylinderMesh> disc;
	disc.instantiate();
	disc->set_top_radius(3.2f);
	disc->set_bottom_radius(3.4f);
	disc->set_height(0.1f);
	add_mesh(in_root, "Turntable", disc, Color(0.16f, 0.17f, 0.2f), Vector3(0, 0.05f, 0));
	Ref<BoxMesh> wall;
	wall.instantiate();
	wall->set_size(Vector3(18, 6, 0.4f));
	add_mesh(in_root, "Back wall", wall, Color(0.09f, 0.1f, 0.13f), Vector3(0, 3, -6));
	add_spot(in_root, "Warm light", Vector3(4, 5, 4), Color(1.0f, 0.85f, 0.65f));
	add_spot(in_root, "Cool light", Vector3(-5, 4, 2), Color(0.6f, 0.75f, 1.0f));
	add_camera(in_root, "Showroom", Vector3(0, 2.1f, 6.0f), Vector3(0, 0.6f, 0));
}

// Every car waits on the turntable, and only the picked one is shown.
void add_cars(Entity3D *in_root) {
	Entity3D *cars = heap_new(Entity3D);
	cars->set_name("Cars");
	in_root->add_child(cars);
	for (int i = 0; i < DemoCarModels::COUNT; i++) {
		VehicleBody3D *car = DemoCarModels::build(i);
		car->set_position(Vector3(0, 0.1f, 0));
		car->set_visible(i == 0);
		cars->add_child(car);
	}
}

// A cone is light enough that any car sends it flying.
void add_cone(Entity3D *in_root, int in_number, const Vector3 &in_at) {
	RigidBody3D *cone = heap_new(RigidBody3D);
	cone->set_name(vformat("Cone %d", in_number));
	cone->set_mass(3.0f);
	in_root->add_child(cone);
	cone->set_position(in_at);
	Ref<CylinderShape3D> shape;
	shape.instantiate();
	shape->set_radius(0.22f);
	shape->set_height(0.6f);
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	cone->add_child(hull);
	Ref<CylinderMesh> body;
	body.instantiate();
	body->set_top_radius(0.05f);
	body->set_bottom_radius(0.22f);
	body->set_height(0.6f);
	add_mesh(cone, "Cone", body, Color(0.95f, 0.45f, 0.08f), Vector3());
}

void add_road(Entity3D *in_root) {
	const float middle = ROAD_LENGTH * 0.5f - 30.0f;
	StaticBody3D *road = TemplateParts::add_block(in_root, "Road", Vector3(ROAD_WIDTH, 1, ROAD_LENGTH), Vector3(ROAD_X, -0.5f, middle));
	for (int i = 0; i < road->get_child_count(); i++) {
		MeshInstance3D *surface = Object::cast_to<MeshInstance3D>(road->get_child(i));
		if (surface) {
			surface->set_material_override(TemplateParts::matte(Color(0.17f, 0.18f, 0.2f)));
		}
	}
	const float edge = ROAD_WIDTH * 0.5f + 0.25f;
	TemplateParts::add_block(in_root, "Left rail", Vector3(0.5f, 0.9f, ROAD_LENGTH), Vector3(ROAD_X + edge, 0.45f, middle));
	TemplateParts::add_block(in_root, "Right rail", Vector3(0.5f, 0.9f, ROAD_LENGTH), Vector3(ROAD_X - edge, 0.45f, middle));
	// Walls at both ends, so a car cannot drive off into nothing.
	TemplateParts::add_block(in_root, "Near end", Vector3(ROAD_WIDTH, 0.9f, 0.5f), Vector3(ROAD_X, 0.45f, middle - ROAD_LENGTH * 0.5f));
	TemplateParts::add_block(in_root, "Far end", Vector3(ROAD_WIDTH, 0.9f, 0.5f), Vector3(ROAD_X, 0.45f, middle + ROAD_LENGTH * 0.5f));
	Ref<BoxMesh> dash;
	dash.instantiate();
	dash->set_size(Vector3(0.25f, 0.02f, 4));
	for (int i = 0; i < int(ROAD_LENGTH / 12); i++) {
		add_mesh(in_root, vformat("Dash %d", i + 1), dash, Color(0.95f, 0.95f, 0.9f), Vector3(ROAD_X, 0.01f, i * 12.0f - 24.0f));
	}
	StaticBody3D *ramp = TemplateParts::add_block(in_root, "Ramp", Vector3(5, 0.3f, 8), Vector3(ROAD_X - 3, 0.3f, 90));
	ramp->set_rotation_degrees(Vector3(-7, 0, 0));
	for (int i = 0; i < 10; i++) {
		add_cone(in_root, i + 1, Vector3(ROAD_X + (i % 2 == 0 ? 2.5f : -2.5f), 0.3f, 30.0f + i * 5.0f));
	}
	add_camera(in_root, "Chase", ROAD_START + Vector3(0, 2.4f, -6.5f), ROAD_START + Vector3(0, 0.8f, 0));
}

// A button that takes clicks and never the keys, so Enter stays the game's.
Button *add_button(Control *in_on, const String &in_name_arg, const String &in_text) {
	Button *button = heap_new(Button);
	button->set_name(in_name_arg);
	button->set_text(in_text);
	button->set_focus_mode(Control::FOCUS_NONE);
	in_on->add_child(button);
	return button;
}

HBoxContainer *add_bar(CanvasLayer *in_screen, const String &in_name_arg) {
	HBoxContainer *bar = heap_new(HBoxContainer);
	bar->set_name(in_name_arg);
	in_screen->add_child(bar);
	bar->set_anchors_and_offsets_preset(Control::PRESET_CENTER_BOTTOM, Control::PRESET_MODE_MINSIZE, 24);
	bar->set_h_grow_direction(Control::GROW_DIRECTION_BOTH);
	bar->set_v_grow_direction(Control::GROW_DIRECTION_BEGIN);
	return bar;
}

void add_screens(Entity3D *in_root) {
	CanvasLayer *screen = TemplateParts::add_screen(in_root);
	TemplateParts::add_label(screen, "Title", String(), Point2(24, 20));
	TemplateParts::add_label(screen, "Specs", String(), Point2(24, 56));
	HBoxContainer *garage = add_bar(screen, "Garage");
	add_button(garage, "Prev", "Previous  (A)");
	add_button(garage, "Drive", "Drive  (Enter)");
	add_button(garage, "Next", "Next  (D)");
	HBoxContainer *road = add_bar(screen, "Road");
	road->set_visible(false);
	Label *speed = heap_new(Label);
	speed->set_name("Speed");
	road->add_child(speed);
	add_button(road, "Back", "Garage  (Backspace)");
	Label *help = heap_new(Label);
	help->set_name("Help");
	help->set_text("W and S: drive    A and D: steer    Space: brake    R: reset");
	road->add_child(help);
}

int add_at(GraphRecipe &io_recipe, const char *in_path, int in_column, int in_row) {
	return io_recipe.add_value("entity_at_path", Point2i(in_column, in_row), GraphRecipe::with("path", in_path));
}

// The picked car: the child of Cars at `index`.
int add_picked(GraphRecipe &io_recipe, int in_column, int in_row) {
	const int cars = add_at(io_recipe, "../Cars", in_column, in_row + 2);
	const int index = io_recipe.add_value("get", Point2i(in_column, in_row + 1), GraphRecipe::with("name", "index"));
	Dictionary child = GraphRecipe::method_of("Entity", "get_child");
	child["argument_1"] = false; // include_internal
	return io_recipe.add_value("query_method", Point2i(in_column, in_row), child, { cars, index });
}

int add_put(GraphRecipe &io_recipe, const char *in_class, const char *in_property, const Variant &in_value, int in_target, int in_column, int in_row) {
	Dictionary parameters = GraphRecipe::property_of(in_class, in_property);
	parameters["value"] = in_value;
	return io_recipe.add_action("set_property", Point2i(in_column, in_row), parameters, { in_target });
}

int add_call(GraphRecipe &io_recipe, const char *in_function, int in_column, int in_row) {
	return io_recipe.add_step("call_function", Point2i(in_column, in_row), GraphRecipe::with("function", in_function));
}

void chain(GraphRecipe &io_recipe, std::initializer_list<int> in_steps) {
	int before = 0;
	for (const int step : in_steps) {
		if (before != 0) {
			io_recipe.wire(before, 0, step, 0);
		}
		before = step;
	}
}

int add_input(GraphRecipe &io_recipe, int in_column, int in_row) {
	return io_recipe.add_value("singleton", Point2i(in_column, in_row), GraphRecipe::with("name", "Input"));
}

// Shows the picked car and writes its name and figures.
void write_showing(GraphRecipe &io_recipe) {
	io_recipe.add_function("show_car");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int cars = add_at(io_recipe, "../Cars", 1, 2);
	Dictionary all_of = GraphRecipe::method_of("Entity", "get_children");
	all_of["argument_0"] = false; // include_internal
	const int every = io_recipe.add_value("query_method", Point2i(1, 1), all_of, { cars });
	const int each = io_recipe.add_action("each", Point2i(1, 0), Dictionary(), { every });
	const int index = io_recipe.add_value("get", Point2i(2, 2), GraphRecipe::with("name", "index"));
	const int picked = io_recipe.add_value("operator", Point2i(2, 1), GraphRecipe::with("operator", "=="), { 0, index });
	const int show = io_recipe.add_action("set_property", Point2i(2, 0), GraphRecipe::property_of("Entity3D", "visible"), { 0, picked });
	const int car = add_picked(io_recipe, 4, 2);
	Dictionary titled = GraphRecipe::method_of("Object", "get_meta");
	titled["argument_0"] = "title";
	const int title = io_recipe.add_value("query_method", Point2i(3, 1), titled, { car });
	Dictionary described = GraphRecipe::method_of("Object", "get_meta");
	described["argument_0"] = "specs";
	const int specs = io_recipe.add_value("query_method", Point2i(5, 1), described, { car });
	const int title_label = add_at(io_recipe, "../Screen/Title", 3, 2);
	const int write_title = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("Label", "text"), { title_label, title });
	const int specs_label = add_at(io_recipe, "../Screen/Specs", 5, 2);
	const int write_specs = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Label", "text"), { specs_label, specs });
	io_recipe.wire(entry, 0, each, 0);
	io_recipe.wire(each, 3, picked, 0);
	io_recipe.wire(each, 2, show, 1);
	io_recipe.wire(each, 0, show, 0);
	io_recipe.wire(each, 1, write_title, 0);
	io_recipe.wire(write_title, 0, write_specs, 0);
}

// Moves the pick along the row, round from either end.
void write_turning(GraphRecipe &io_recipe) {
	io_recipe.add_function("turn_to");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("by", Variant::INT));
	const int index = io_recipe.add_value("get", Point2i(0, 1), GraphRecipe::with("name", "index"));
	const int moved = io_recipe.add_value("operator", Point2i(1, 1), GraphRecipe::with("operator", "+"), { index });
	Dictionary round = GraphRecipe::with("function", "posmod");
	round["argument_1"] = DemoCarModels::COUNT;
	const int wrapped = io_recipe.add_value("query_utility", Point2i(2, 1), round, { moved });
	const int keep = io_recipe.add_action("set", Point2i(1, 0), GraphRecipe::with("name", "index"), { wrapped });
	const int show = add_call(io_recipe, "show_car", 2, 0);
	io_recipe.wire(entry, 1, moved, 1);
	chain(io_recipe, { entry, keep, show });

	const char *names[] = { "pick_previous", "pick_next" };
	for (int i = 0; i < 2; i++) {
		io_recipe.add_function(names[i]);
		const int start = io_recipe.add_step("entry", Point2i(0, 0));
		Dictionary step = GraphRecipe::with("function", "turn_to");
		step["pins"] = 1;
		step["argument0"] = i * 2 - 1;
		chain(io_recipe, { start, io_recipe.add_step("call_function", Point2i(1, 0), step) });
	}
}

// Stands the picked car at the start of the road, still.
void write_resetting(GraphRecipe &io_recipe) {
	io_recipe.add_function("reset");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int car = add_picked(io_recipe, 1, 1);
	const int place = add_put(io_recipe, "Entity3D", "global_position", ROAD_START, car, 1, 0);
	const int face = add_put(io_recipe, "Entity3D", "rotation", Vector3(), car, 2, 0);
	const int stop = add_put(io_recipe, "RigidBody3D", "linear_velocity", Vector3(), car, 3, 0);
	const int settle = add_put(io_recipe, "RigidBody3D", "angular_velocity", Vector3(), car, 4, 0);
	const int coast = add_put(io_recipe, "VehicleBody3D", "engine_force", 0.0, car, 5, 0);
	chain(io_recipe, { entry, place, face, stop, settle, coast });
}

// Switches the camera and the buttons between the garage and the road.
void write_switching(GraphRecipe &io_recipe) {
	io_recipe.add_function("drive");
	int entry = io_recipe.add_step("entry", Point2i(0, 0));
	Dictionary started = GraphRecipe::with("name", "driving");
	started["value"] = true;
	int flag = io_recipe.add_action("set", Point2i(1, 0), started);
	int car = add_picked(io_recipe, 2, 1);
	const int thaw = add_put(io_recipe, "RigidBody3D", "freeze", false, car, 2, 0);
	const int move = add_call(io_recipe, "reset", 3, 0);
	const int chase = add_at(io_recipe, "../Chase", 4, 1);
	const int watch = io_recipe.add_action("call_method", Point2i(4, 0), GraphRecipe::method_of("Camera3D", "make_current"), { chase });
	const int garage_bar = add_at(io_recipe, "../Screen/Garage", 5, 1);
	const int hide = add_put(io_recipe, "CanvasItem", "visible", false, garage_bar, 5, 0);
	const int road_bar = add_at(io_recipe, "../Screen/Road", 6, 1);
	const int show = add_put(io_recipe, "CanvasItem", "visible", true, road_bar, 6, 0);
	chain(io_recipe, { entry, flag, thaw, move, watch, hide, show });

	io_recipe.add_function("garage");
	entry = io_recipe.add_step("entry", Point2i(0, 0));
	Dictionary stopped = GraphRecipe::with("name", "driving");
	stopped["value"] = false;
	flag = io_recipe.add_action("set", Point2i(1, 0), stopped);
	car = add_picked(io_recipe, 2, 1);
	const int freeze = add_put(io_recipe, "RigidBody3D", "freeze", true, car, 2, 0);
	const int park = add_put(io_recipe, "Entity3D", "position", Vector3(0, 0.1f, 0), car, 3, 0);
	const int straight = add_put(io_recipe, "Entity3D", "rotation", Vector3(), car, 4, 0);
	const int showroom = add_at(io_recipe, "../Showroom", 5, 1);
	const int look = io_recipe.add_action("call_method", Point2i(5, 0), GraphRecipe::method_of("Camera3D", "make_current"), { showroom });
	const int bar = add_at(io_recipe, "../Screen/Road", 6, 1);
	const int away = add_put(io_recipe, "CanvasItem", "visible", false, bar, 6, 0);
	const int bar_back = add_at(io_recipe, "../Screen/Garage", 7, 1);
	const int back = add_put(io_recipe, "CanvasItem", "visible", true, bar_back, 7, 0);
	chain(io_recipe, { entry, flag, freeze, park, straight, look, away, back });
}

void write_start(GraphRecipe &io_recipe) {
	io_recipe.add_function("_start");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const char *buttons[][2] = {
		{ "../Screen/Garage/Prev", "pick_previous" },
		{ "../Screen/Garage/Next", "pick_next" },
		{ "../Screen/Garage/Drive", "drive" },
		{ "../Screen/Road/Back", "garage" },
	};
	int before = entry;
	for (int i = 0; i < 4; i++) {
		const int source = add_at(io_recipe, buttons[i][0], i + 1, 1);
		Dictionary listen = GraphRecipe::with("signal", "pressed");
		listen["method"] = buttons[i][1];
		const int step = io_recipe.add_action("connect", Point2i(i + 1, 0), listen, { source });
		chain(io_recipe, { before, step });
		before = step;
	}
	chain(io_recipe, { before, add_call(io_recipe, "show_car", 5, 0) });
}

// Calls `in_function` when `in_action` is first pressed. Returns the branch.
int add_on_press(GraphRecipe &io_recipe, const char *in_action, const char *in_function, int in_column, int in_row) {
	const int press = io_recipe.add_value("input_action", Point2i(in_column, in_row + 1), GraphRecipe::pressed(in_action));
	const int asked = io_recipe.add_step("branch", Point2i(in_column, in_row));
	io_recipe.wire(press, 0, asked, 1);
	io_recipe.wire(asked, 0, add_call(io_recipe, in_function, in_column + 1, in_row), 0);
	return asked;
}

// Turns the car on the table: by the mouse while it is held, slowly by itself if not.
int add_table_turn(GraphRecipe &io_recipe, int in_entry, int in_row) {
	const int input = add_input(io_recipe, 0, in_row + 3);
	// Reading the mouse works out its speed afresh, so it is a step that runs, not a value.
	const int mouse = io_recipe.add_action("call_method", Point2i(1, in_row), GraphRecipe::method_of("Input", "get_last_mouse_velocity"), { input });
	// The first member of a Vector2 is x.
	const int swipe = io_recipe.add_value("decompose", Point2i(2, in_row + 3), GraphRecipe::with("type", "Vector2"));
	io_recipe.wire(mouse, 1, swipe, 0);
	Dictionary by_hand = GraphRecipe::with("operator", "*");
	by_hand["b"] = 0.01;
	const int pulled = io_recipe.add_value("operator", Point2i(3, in_row + 3), by_hand, { swipe });
	Dictionary held = GraphRecipe::with("action", "drag");
	held["state"] = "pressed";
	const int holding = io_recipe.add_value("input_action", Point2i(3, in_row + 2), held);
	Dictionary pace = GraphRecipe::with("b", 0.4);
	const int rate = io_recipe.add_value("select", Point2i(4, in_row + 2), pace, { holding, pulled });
	const int angle = io_recipe.add_value("operator", Point2i(5, in_row + 2), GraphRecipe::with("operator", "*"), { rate });
	io_recipe.wire(in_entry, 1, angle, 1);
	const int car = add_picked(io_recipe, 5, in_row + 3);
	const int turn = io_recipe.add_action("call_method", Point2i(4, in_row), GraphRecipe::method_of("Entity3D", "rotate_y"), { car, angle });
	io_recipe.wire(mouse, 0, turn, 0);
	return mouse;
}

// Each frame: in the garage the keys pick, and on the road the camera follows.
void write_frame(GraphRecipe &io_recipe) {
	io_recipe.add_function("_frame");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int driving = io_recipe.add_value("get", Point2i(0, 1), GraphRecipe::with("name", "driving"));
	const int where = io_recipe.add_step("branch", Point2i(1, 0));
	io_recipe.wire(entry, 0, where, 0);
	io_recipe.wire(driving, 0, where, 1);

	// The garage.
	const int in_garage = io_recipe.add_step("sequence", Point2i(2, 8));
	Dictionary three = GraphRecipe::with("pins", 3);
	const int picking = io_recipe.add_step("sequence", Point2i(3, 8), three);
	io_recipe.wire(where, 1, in_garage, 0);
	// The table turns before the keys, so a car just sent to the road is not turned.
	io_recipe.wire(in_garage, 0, add_table_turn(io_recipe, entry, 8), 0);
	io_recipe.wire(in_garage, 1, picking, 0);
	io_recipe.wire(picking, 0, add_on_press(io_recipe, "move_left", "pick_previous", 6, 8), 0);
	io_recipe.wire(picking, 1, add_on_press(io_recipe, "move_right", "pick_next", 6, 11), 0);
	io_recipe.wire(picking, 2, add_on_press(io_recipe, "drive", "drive", 6, 14), 0);

	// The road.
	const int on_road = io_recipe.add_step("sequence", Point2i(2, 0), GraphRecipe::with("pins", 3));
	io_recipe.wire(where, 0, on_road, 0);
	const int car = add_picked(io_recipe, 3, 3);
	const int there = io_recipe.add_value("get_property", Point2i(3, 2), GraphRecipe::property_of("Entity3D", "global_position"), { car });
	const int pose = io_recipe.add_value("get_property", Point2i(4, 4), GraphRecipe::property_of("Entity3D", "global_transform"), { car });
	Dictionary behind = GraphRecipe::with("operator", "*");
	behind["b"] = Vector3(0, 2.4f, -6.5f);
	const int target = io_recipe.add_value("operator", Point2i(5, 3), behind, { pose });
	const int chase = add_at(io_recipe, "../Chase", 4, 3);
	const int from = io_recipe.add_value("get_property", Point2i(5, 2), GraphRecipe::property_of("Entity3D", "global_position"), { chase });
	Dictionary quickness = GraphRecipe::with("operator", "*");
	quickness["b"] = 6.0;
	const int weight = io_recipe.add_value("operator", Point2i(5, 4), quickness);
	Dictionary ease = GraphRecipe::with("type", "Vector3");
	ease["method"] = "lerp";
	const int next = io_recipe.add_value("query_builtin", Point2i(6, 2), ease, { from, target, weight });
	const int follow = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("Entity3D", "global_position"), { chase, next });
	Dictionary above = GraphRecipe::with("operator", "+");
	above["b"] = Vector3(0, 0.8f, 0);
	const int aim = io_recipe.add_value("operator", Point2i(4, 2), above, { there });
	Dictionary look_at = GraphRecipe::method_of("Entity3D", "look_at");
	look_at["argument_1"] = Vector3(0, 1, 0); // up
	look_at["argument_2"] = false; // use_model_front
	const int look = io_recipe.add_action("call_method", Point2i(4, 0), look_at, { chase, aim });
	const int velocity = io_recipe.add_value("get_property", Point2i(5, 1), GraphRecipe::property_of("RigidBody3D", "linear_velocity"), { car });
	Dictionary long_as = GraphRecipe::with("type", "Vector3");
	long_as["method"] = "length";
	const int pace = io_recipe.add_value("query_builtin", Point2i(6, 1), long_as, { velocity });
	Dictionary hourly = GraphRecipe::with("operator", "*");
	hourly["b"] = 3.6;
	const int speed = io_recipe.add_value("operator", Point2i(7, 1), hourly, { pace });
	Dictionary written = GraphRecipe::with("operator", "%");
	written["a"] = "%d km/h";
	const int reading = io_recipe.add_value("operator", Point2i(8, 1), written, { 0, speed });
	const int dial = add_at(io_recipe, "../Screen/Road/Speed", 8, 2);
	const int show = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Label", "text"), { dial, reading });
	io_recipe.wire(entry, 1, weight, 0);
	chain(io_recipe, { follow, look, show });
	io_recipe.wire(on_road, 0, follow, 0);
	io_recipe.wire(on_road, 1, add_on_press(io_recipe, "reset", "reset", 9, 0), 0);
	io_recipe.wire(on_road, 2, add_on_press(io_recipe, "back", "garage", 9, 3), 0);
}

// Each physics step on the road: the keys drive, steer and brake the picked car.
void write_step(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int driving = io_recipe.add_value("get", Point2i(0, 1), GraphRecipe::with("name", "driving"));
	const int go = io_recipe.add_step("branch", Point2i(1, 0));
	const int input = add_input(io_recipe, 1, 4);

	const int car = add_picked(io_recipe, 2, 2);
	Dictionary pedal = GraphRecipe::method_of("Input", "get_axis");
	pedal["argument_0"] = StringName("move_back");
	pedal["argument_1"] = StringName("move_forward");
	const int throttle = io_recipe.add_value("query_method", Point2i(2, 1), pedal, { input });
	Dictionary strength = GraphRecipe::method_of("Object", "get_meta");
	strength["argument_0"] = "power";
	const int power = io_recipe.add_value("query_method", Point2i(3, 2), strength, { car });
	const int force = io_recipe.add_value("operator", Point2i(3, 1), GraphRecipe::with("operator", "*"), { throttle, power });
	const int push = io_recipe.add_action("set_property", Point2i(2, 0), GraphRecipe::property_of("VehicleBody3D", "engine_force"), { car, force });

	Dictionary wheel = GraphRecipe::method_of("Input", "get_axis");
	wheel["argument_0"] = StringName("move_right");
	wheel["argument_1"] = StringName("move_left");
	const int turn = io_recipe.add_value("query_method", Point2i(4, 1), wheel, { input });
	Dictionary lock = GraphRecipe::with("operator", "*");
	lock["b"] = 0.45;
	const int wanted = io_recipe.add_value("operator", Point2i(5, 1), lock, { turn });
	const int now = io_recipe.add_value("get_property", Point2i(5, 2), GraphRecipe::property_of("VehicleBody3D", "steering"), { car });
	Dictionary rate = GraphRecipe::with("operator", "*");
	rate["b"] = 1.5;
	const int most = io_recipe.add_value("operator", Point2i(5, 3), rate);
	const int eased = io_recipe.add_value("query_utility", Point2i(6, 1), GraphRecipe::with("function", "move_toward"), { now, wanted, most });
	const int steer = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("VehicleBody3D", "steering"), { car, eased });

	Dictionary holding = GraphRecipe::with("action", "jump");
	holding["state"] = "pressed";
	const int braking = io_recipe.add_value("input_action", Point2i(7, 2), holding);
	Dictionary amounts = GraphRecipe::with("a", 30.0);
	amounts["b"] = 0.0;
	const int amount = io_recipe.add_value("select", Point2i(7, 1), amounts, { braking });
	const int brake = io_recipe.add_action("set_property", Point2i(4, 0), GraphRecipe::property_of("VehicleBody3D", "brake"), { car, amount });

	io_recipe.wire(entry, 0, go, 0);
	io_recipe.wire(driving, 0, go, 1);
	io_recipe.wire(entry, 1, most, 0);
	chain(io_recipe, { go, push, steer, brake });
}

Error write_rules(Entity *in_root, const String &in_dir_arg) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("index", Variant::INT);
	recipe.add_variable("driving", Variant::BOOL);
	// Called functions come before their callers.
	write_showing(recipe);
	write_turning(recipe);
	write_resetting(recipe);
	write_switching(recipe);
	write_start(recipe);
	write_frame(recipe);
	write_step(recipe);
	const Error error = recipe.save(in_dir_arg, "garage.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Rules"))->set_script(recipe.get_script());
	return OK;
}

} // namespace
} // namespace DemoCarYard

Entity *DemoCarYard::build() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	Entity *rules = heap_new(Entity);
	rules->set_name("Rules");
	root->add_child(rules);
	TemplateParts::add_daylight(root);
	add_garage(root);
	add_cars(root);
	add_road(root);
	add_screens(root);
	return root;
}

void DemoCarYard::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	TemplateParts::add_mouse_action(out_settings, "drag", MouseButton::LEFT);
	TemplateParts::add_key_action(out_settings, "drive", Key::ENTER);
	TemplateParts::add_key_action(out_settings, "back", Key::BACKSPACE);
	TemplateParts::add_key_action(out_settings, "reset", Key::R);
}

Error DemoCarYard::add_scripts(Entity *in_root, const String &in_dir_arg) {
	return write_rules(in_root, in_dir_arg);
}
