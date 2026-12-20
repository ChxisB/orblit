/**************************************************************************/
/*  demo_drone_yard.cpp                                                   */

#include "demo_drone_yard.h"

#include "editor/project_manager/graph_recipe.h"
#include "editor/project_manager/template_parts.h"
#include "scene/planar/physics/touch_screen_button.h"
#include "scene/resources/gradient.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/ray_cast_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/label.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoDroneYard {
namespace {

constexpr float YARD = 40.0f;
constexpr float DRONE_HEIGHT = 1.6f;

// Where a drone comes back in, on a ring round the middle of the yard.
const Vector3 SPAWNS[] = {
	Vector3(16, DRONE_HEIGHT, 0),
	Vector3(11, DRONE_HEIGHT, 11),
	Vector3(0, DRONE_HEIGHT, 16),
	Vector3(-11, DRONE_HEIGHT, 11),
	Vector3(-16, DRONE_HEIGHT, 0),
	Vector3(-11, DRONE_HEIGHT, -11),
	Vector3(0, DRONE_HEIGHT, -16),
	Vector3(11, DRONE_HEIGHT, -11),
};

const Vector3 CRATES[] = {
	Vector3(6, 0, -6),
	Vector3(-7, 0, -4),
	Vector3(4, 0, 8),
	Vector3(-9, 0, 9),
	Vector3(12, 0, 3),
	Vector3(-3, 0, -12),
};

MeshInstance3D *add_shape(Entity *in_on, const String &in_name_arg, const Ref<PrimitiveMesh> &in_mesh, const Color &in_color, const Vector3 &in_at) {
	in_mesh->set_material(TemplateParts::matte(in_color));
	MeshInstance3D *look = heap_new(MeshInstance3D);
	look->set_name(in_name_arg);
	look->set_mesh(in_mesh);
	look->set_position(in_at);
	in_on->add_child(look);
	return look;
}

Ref<BoxMesh> box(const Vector3 &in_size_arg) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(in_size_arg);
	return mesh;
}

void add_yard(Entity3D *in_root) {
	TemplateParts::add_block(in_root, "Ground", Vector3(YARD, 1, YARD), Vector3(0, -0.5f, 0));
	const float edge = YARD * 0.5f;
	TemplateParts::add_block(in_root, "North wall", Vector3(YARD, 4, 1), Vector3(0, 2, -edge));
	TemplateParts::add_block(in_root, "South wall", Vector3(YARD, 4, 1), Vector3(0, 2, edge));
	TemplateParts::add_block(in_root, "West wall", Vector3(1, 4, YARD), Vector3(-edge, 2, 0));
	TemplateParts::add_block(in_root, "East wall", Vector3(1, 4, YARD), Vector3(edge, 2, 0));
	int number = 0;
	for (const Vector3 &at : CRATES) {
		TemplateParts::add_block(in_root, vformat("Crate %d", ++number), Vector3(2, 1.4f, 2), at + Vector3(0, 0.7f, 0));
	}
}

void add_drone(Entity3D *in_root, int in_number, const Vector3 &in_at) {
	StaticBody3D *drone = heap_new(StaticBody3D);
	drone->set_name(vformat("Drone %d", in_number));
	drone->add_to_group("drones", true);
	in_root->add_child(drone);
	drone->set_position(in_at);

	Ref<SphereShape3D> shape;
	shape.instantiate();
	shape->set_radius(0.45f);
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	drone->add_child(hull);

	Ref<SphereMesh> shell;
	shell.instantiate();
	shell->set_radius(0.4f);
	shell->set_height(0.8f);
	add_shape(drone, "Shell", shell, Color(0.12f, 0.13f, 0.16f), Vector3());
	add_shape(drone, "Ring", box(Vector3(1.1f, 0.07f, 0.2f)), Color(0.95f, 0.45f, 0.1f), Vector3());
}

// The capsule the third person view shows. The first person view hides it.
void add_body(CharacterBody3D *in_player) {
	Entity3D *body = heap_new(Entity3D);
	body->set_name("Body");
	body->set_visible(false);
	in_player->add_child(body);
	Ref<CapsuleMesh> trunk;
	trunk.instantiate();
	trunk->set_radius(0.35f);
	trunk->set_height(1.7f);
	add_shape(body, "Trunk", trunk, Color(0.2f, 0.45f, 0.75f), Vector3(0, 0.85f, 0));
	add_shape(body, "Visor", box(Vector3(0.45f, 0.14f, 0.12f)), Color(0.9f, 0.85f, 0.3f), Vector3(0, 1.45f, -0.32f));
}

// A camera and the ray that shoots from the middle of its view.
Camera3D *add_eye(Entity *in_on, const String &in_name_arg) {
	Camera3D *eye = heap_new(Camera3D);
	eye->set_name(in_name_arg);
	in_on->add_child(eye);
	RayCast3D *aim = heap_new(RayCast3D);
	aim->set_name("Aim");
	aim->set_target_position(Vector3(0, 0, -60));
	eye->add_child(aim);
	return eye;
}

void add_views(CharacterBody3D *in_player) {
	Camera3D *eyes = add_eye(in_player, "Camera");
	eyes->set_position(Vector3(0, 1.6f, 0));
	add_shape(eyes, "Blaster", box(Vector3(0.1f, 0.12f, 0.5f)), Color(0.15f, 0.16f, 0.2f), Vector3(0.22f, -0.2f, -0.5f));

	Entity *boom = TemplateParts::make_from_module("CameraBoom3D", "Boom");
	boom->set("length", 4.0f);
	boom->set("shoulder_offset", Vector2(0.7f, 0.3f));
	in_player->add_child(boom);
	add_eye(boom, "ChaseCamera");

	Entity *views = TemplateParts::make_from_module("ControllerSwitch3D", "Views");
	views->set("default_controller", StringName("Eyes"));
	in_player->add_child(views);
	Entity *first = TemplateParts::make_from_module("FirstPersonController3D", "Eyes");
	first->set("camera", EntityPath("../../Camera"));
	views->add_child(first);
	Entity *third = TemplateParts::make_from_module("ThirdPersonController3D", "Chase");
	third->set("boom", EntityPath("../../Boom"));
	views->add_child(third);
}

void add_sampler(CharacterBody3D *in_player, const char *in_class, const String &in_name_arg, bool in_captures) {
	Entity *sampler = TemplateParts::make_from_module(in_class, in_name_arg);
	sampler->set("controller", EntityPath("../Views/Eyes"));
	if (in_captures) {
		sampler->set("capture_mouse", true);
	}
	in_player->add_child(sampler);
}

void add_hud(CanvasLayer *in_screen, const String &in_help) {
	TemplateParts::add_label(in_screen, "Crosshair", "+", Point2())->set_anchors_and_offsets_preset(Control::PRESET_CENTER);
	TemplateParts::add_label(in_screen, "Score", "Score: 0", Point2(16, 16));
	TemplateParts::add_label(in_screen, "Health", "Health: 5", Point2(16, 44));
	TemplateParts::add_label(in_screen, "Help", in_help, Point2(16, 72));
	Label *message = TemplateParts::add_label(in_screen, "Message", String(), Point2());
	message->set_anchors_and_offsets_preset(Control::PRESET_CENTER_TOP, Control::PRESET_MODE_MINSIZE, 100);
	message->set_h_grow_direction(Control::GROW_DIRECTION_BOTH);
}

// A round soft button that presses an input action, for any number of fingers.
void add_touch_button(Control *in_corner, const String &in_name_arg, const char *in_action, const Point2 &in_at) {
	constexpr int SIZE = 110;
	Ref<Gradient> fade;
	fade.instantiate();
	fade->set_colors({ Color(1, 1, 1, 0.45f), Color(1, 1, 1, 0.3f), Color(1, 1, 1, 0) });
	fade->set_offsets({ 0.0f, 0.9f, 1.0f });
	Ref<GradientTexture2D> face;
	face.instantiate();
	face->set_gradient(fade);
	face->set_fill(GradientTexture2D::FILL_RADIAL);
	face->set_fill_from(Vector2(0.5f, 0.5f));
	face->set_fill_to(Vector2(1.0f, 0.5f));
	face->set_width(SIZE);
	face->set_height(SIZE);

	TouchScreenButton *button = heap_new(TouchScreenButton);
	button->set_name(in_name_arg);
	button->set_texture_normal(face);
	button->set_action(in_action);
	button->set_position(in_at);
	in_corner->add_child(button);
	Label *caption = heap_new(Label);
	caption->set_name("Caption");
	caption->set_text(in_name_arg);
	caption->set_position(Point2(32, 42));
	button->add_child(caption);
}

void add_stick(CanvasLayer *in_screen, const String &in_name_arg, Control::LayoutPreset in_corner, const Vector2 &in_offset) {
	Entity *stick = TemplateParts::make_from_module("VirtualJoystick", in_name_arg);
	in_screen->add_child(stick);
	Control *control = Object::cast_to<Control>(stick);
	control->set_anchors_preset(in_corner);
	control->set_offset(SIDE_LEFT, in_offset.x);
	control->set_offset(SIDE_TOP, in_offset.y);
	control->set_offset(SIDE_RIGHT, in_offset.x + 240);
	control->set_offset(SIDE_BOTTOM, in_offset.y + 240);
}

// A point pinned to a corner. A touch button has no anchors, so it hangs from one of these.
Control *add_corner(CanvasLayer *in_screen, const String &in_name_arg, Control::LayoutPreset in_preset) {
	Control *corner = heap_new(Control);
	corner->set_name(in_name_arg);
	corner->set_anchors_preset(in_preset);
	corner->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	in_screen->add_child(corner);
	return corner;
}

// The sticks move and look. The buttons press the same actions the keys do.
void add_touch_controls(CharacterBody3D *in_player, CanvasLayer *in_screen) {
	add_stick(in_screen, "Move", Control::PRESET_BOTTOM_LEFT, Vector2(20, -260));
	add_stick(in_screen, "Look", Control::PRESET_BOTTOM_RIGHT, Vector2(-260, -260));
	Control *thumb = add_corner(in_screen, "Thumb", Control::PRESET_BOTTOM_RIGHT);
	add_touch_button(thumb, "Fire", "fire", Point2(-142, -398));
	add_touch_button(thumb, "Jump", "jump", Point2(-262, -328));
	Control *top = add_corner(in_screen, "Top", Control::PRESET_TOP_RIGHT);
	add_touch_button(top, "View", "view", Point2(-142, 20));
	add_touch_button(top, "Again", "restart", Point2(-262, 20));

	add_sampler(in_player, "ScreenSampler", "Touch", false);
	Entity *touch = in_player->get_entity(EntityPath("Touch"));
	touch->set("move_stick", EntityPath("../../Screen/Move"));
	touch->set("look_stick", EntityPath("../../Screen/Look"));
}

Entity *build_yard(bool in_touch) {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	TemplateParts::add_daylight(root);
	add_yard(root);
	int number = 0;
	for (const Vector3 &at : SPAWNS) {
		add_drone(root, ++number, at);
	}

	CharacterBody3D *player = TemplateParts::add_player(root);
	player->set_position(Vector3(0, 0.1f, 0));
	add_body(player);
	add_views(player);
	// The touch build reads the keys too, without taking the mouse from the buttons.
	add_sampler(player, "DeviceSampler", "Input", !in_touch);

	Entity *rules = heap_new(Entity);
	rules->set_name("Rules");
	root->add_child(rules);
	CanvasLayer *screen = TemplateParts::add_screen(root);
	add_hud(screen, in_touch ? String() : String("Click: shoot    V: view    Shift: run    Space: jump    R: again"));
	if (in_touch) {
		add_touch_controls(player, screen);
	}
	return root;
}

// Writes one number into a label. Returns the step that writes it.
int add_readout(GraphRecipe &io_recipe, const char *in_variable, const char *in_format, const char *in_label, int in_column) {
	const int number = io_recipe.add_value("get", Point2i(in_column, 1), GraphRecipe::with("name", in_variable));
	Dictionary format = GraphRecipe::with("operator", "%");
	format["a"] = in_format;
	const int line = io_recipe.add_value("operator", Point2i(in_column + 1, 1), format, { 0, number });
	const int label = io_recipe.add_value("entity_at_path", Point2i(in_column + 1, 2), GraphRecipe::with("path", in_label));
	return io_recipe.add_action("set_property", Point2i(in_column + 1, 0), GraphRecipe::property_of("Label", "text"), { label, line });
}

// Writes the score and health on the screen.
void write_showing(GraphRecipe &io_recipe) {
	io_recipe.add_function("show_status");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int score = add_readout(io_recipe, "score", "Score: %d", "../Screen/Score", 1);
	const int health = add_readout(io_recipe, "health", "Health: %d", "../Screen/Health", 3);
	io_recipe.wire(entry, 0, score, 0);
	io_recipe.wire(score, 0, health, 0);
}

// The player's own body never stops their shots.
void write_start(GraphRecipe &io_recipe) {
	io_recipe.add_function("_start");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	Dictionary full = GraphRecipe::with("name", "health");
	full["value"] = 5;
	const int heal = io_recipe.add_action("set", Point2i(1, 0), full);
	const int player = io_recipe.add_value("entity_at_path", Point2i(1, 2), GraphRecipe::with("path", "../Player"));
	const int eyes = io_recipe.add_value("entity_at_path", Point2i(1, 3), GraphRecipe::with("path", "../Player/Camera/Aim"));
	const int chase = io_recipe.add_value("entity_at_path", Point2i(2, 3), GraphRecipe::with("path", "../Player/Boom/ChaseCamera/Aim"));
	const int first = io_recipe.add_action("call_method", Point2i(2, 0), GraphRecipe::method_of("RayCast3D", "add_exception"), { eyes, player });
	const int second = io_recipe.add_action("call_method", Point2i(3, 0), GraphRecipe::method_of("RayCast3D", "add_exception"), { chase, player });
	io_recipe.wire(entry, 0, heal, 0);
	io_recipe.wire(heal, 0, first, 0);
	io_recipe.wire(first, 0, second, 0);
}

// Sends a drone to a spawn point picked at random. Returns the step that moves it.
int add_respawn(GraphRecipe &io_recipe, int in_drone, int in_drone_port, int in_column, int in_row) {
	Array points;
	for (const Vector3 &at : SPAWNS) {
		points.push_back(at);
	}
	const int ring = io_recipe.add_value("constant", Point2i(in_column, in_row + 2), GraphRecipe::with("value", points));
	const int pick = io_recipe.add_value("pick_random", Point2i(in_column, in_row + 1), Dictionary(), { ring });
	const int send = io_recipe.add_action("set_property", Point2i(in_column, in_row), GraphRecipe::property_of("Entity3D", "global_position"), { 0, pick });
	io_recipe.wire(in_drone, in_drone_port, send, 1);
	return send;
}

int add_show(GraphRecipe &io_recipe, int in_column, int in_row) {
	return io_recipe.add_step("call_function", Point2i(in_column, in_row), GraphRecipe::with("function", "show_status"));
}

// A click shoots from the middle of whichever view is on.
void write_shooting(GraphRecipe &io_recipe) {
	io_recipe.add_function("shoot");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int eyes = io_recipe.add_value("entity_at_path", Point2i(0, 2), GraphRecipe::with("path", "../Player/Camera/Aim"));
	const int chase = io_recipe.add_value("entity_at_path", Point2i(0, 3), GraphRecipe::with("path", "../Player/Boom/ChaseCamera/Aim"));
	const int behind = io_recipe.add_value("get", Point2i(0, 1), GraphRecipe::with("name", "chase"));
	const int aim = io_recipe.add_value("select", Point2i(1, 2), Dictionary(), { behind, chase, eyes });
	const int look = io_recipe.add_action("call_method", Point2i(1, 0), GraphRecipe::method_of("RayCast3D", "force_raycast_update"), { aim });
	const int meets = io_recipe.add_value("query_method", Point2i(2, 1), GraphRecipe::method_of("RayCast3D", "is_colliding"), { aim });
	const int if_meets = io_recipe.add_step("branch", Point2i(2, 0));
	const int hit = io_recipe.add_value("query_method", Point2i(3, 2), GraphRecipe::method_of("RayCast3D", "get_collider"), { aim });
	const int is_drone = io_recipe.add_value("in_group", Point2i(3, 1), GraphRecipe::with("group", "drones"), { hit });
	const int if_drone = io_recipe.add_step("branch", Point2i(3, 0));
	const int score = io_recipe.add_value("get", Point2i(4, 2), GraphRecipe::with("name", "score"));
	Dictionary one_more = GraphRecipe::with("operator", "+");
	one_more["b"] = 1;
	const int more = io_recipe.add_value("operator", Point2i(4, 1), one_more, { score });
	const int count = io_recipe.add_action("set", Point2i(4, 0), GraphRecipe::with("name", "score"), { more });
	const int show = add_show(io_recipe, 5, 0);
	// Scored first, because moving the drone takes it out of the ray.
	const int send = add_respawn(io_recipe, hit, 0, 6, 0);
	io_recipe.wire(entry, 0, look, 0);
	io_recipe.wire(look, 0, if_meets, 0);
	io_recipe.wire(meets, 0, if_meets, 1);
	io_recipe.wire(if_meets, 0, if_drone, 0);
	io_recipe.wire(is_drone, 0, if_drone, 1);
	io_recipe.wire(if_drone, 0, count, 0);
	io_recipe.wire(count, 0, show, 0);
	io_recipe.wire(show, 0, send, 0);
}

// A drone that reaches the player costs health and starts again.
void write_bitten(GraphRecipe &io_recipe) {
	io_recipe.add_function("bitten");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("drone", Variant::OBJECT));
	const int health = io_recipe.add_value("get", Point2i(1, 2), GraphRecipe::with("name", "health"));
	Dictionary one_less = GraphRecipe::with("operator", "-");
	one_less["b"] = 1;
	const int less = io_recipe.add_value("operator", Point2i(1, 1), one_less, { health });
	const int hurt = io_recipe.add_action("set", Point2i(1, 0), GraphRecipe::with("name", "health"), { less });
	const int send = add_respawn(io_recipe, entry, 1, 2, 0);
	const int show = add_show(io_recipe, 3, 0);
	const int left = io_recipe.add_value("get", Point2i(3, 2), GraphRecipe::with("name", "health"));
	Dictionary gone = GraphRecipe::with("operator", "<=");
	gone["b"] = 0;
	const int spent = io_recipe.add_value("operator", Point2i(3, 1), gone, { left });
	const int if_spent = io_recipe.add_step("branch", Point2i(4, 0));
	Dictionary ended = GraphRecipe::with("name", "over");
	ended["value"] = true;
	const int stop = io_recipe.add_action("set", Point2i(5, 0), ended);
	const int message = io_recipe.add_value("entity_at_path", Point2i(5, 1), GraphRecipe::with("path", "../Screen/Message"));
	Dictionary words = GraphRecipe::property_of("Label", "text");
	words["value"] = "Overrun. Press R, or Again, to go again.";
	const int tell = io_recipe.add_action("set_property", Point2i(6, 0), words, { message });
	io_recipe.wire(entry, 0, hurt, 0);
	io_recipe.wire(hurt, 0, send, 0);
	io_recipe.wire(send, 0, show, 0);
	io_recipe.wire(show, 0, if_spent, 0);
	io_recipe.wire(spent, 0, if_spent, 1);
	io_recipe.wire(if_spent, 0, stop, 0);
	io_recipe.wire(stop, 0, tell, 0);
}

// Each physics step the drones close in, and the trigger is read.
void write_drones(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int over = io_recipe.add_value("get", Point2i(0, 2), GraphRecipe::with("name", "over"));
	Dictionary still = GraphRecipe::with("operator", "==");
	still["b"] = false;
	const int playing = io_recipe.add_value("operator", Point2i(1, 2), still, { over });
	const int go = io_recipe.add_step("branch", Point2i(1, 0));
	const int both = io_recipe.add_step("sequence", Point2i(2, 0));
	const int drones = io_recipe.add_value("entities_in_group", Point2i(2, 2), GraphRecipe::with("group", "drones"));
	const int each = io_recipe.add_action("each", Point2i(3, 0), Dictionary(), { drones });

	const int player = io_recipe.add_value("entity_at_path", Point2i(3, 4), GraphRecipe::with("path", "../Player"));
	const int there = io_recipe.add_value("get_property", Point2i(4, 4), GraphRecipe::property_of("Entity3D", "global_position"), { player });
	const int here = io_recipe.add_value("get_property", Point2i(4, 3), GraphRecipe::property_of("Entity3D", "global_position"));
	const int offset = io_recipe.add_value("operator", Point2i(5, 3), GraphRecipe::with("operator", "-"), { there, here });
	Dictionary level = GraphRecipe::with("operator", "*");
	level["b"] = Vector3(1, 0, 1);
	const int flat = io_recipe.add_value("operator", Point2i(6, 3), level, { offset });
	Dictionary ahead = GraphRecipe::with("type", "Vector3");
	ahead["method"] = "normalized";
	const int heading = io_recipe.add_value("query_builtin", Point2i(7, 3), ahead, { flat });
	Dictionary speed = GraphRecipe::with("operator", "*");
	speed["b"] = 1.6;
	const int stride = io_recipe.add_value("operator", Point2i(7, 4), speed);
	const int move = io_recipe.add_value("operator", Point2i(8, 3), GraphRecipe::with("operator", "*"), { heading, stride });
	const int next = io_recipe.add_value("operator", Point2i(8, 2), GraphRecipe::with("operator", "+"), { here, move });
	const int drift = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Entity3D", "global_position"), { 0, next });
	Dictionary length = GraphRecipe::with("type", "Vector3");
	length["method"] = "length";
	const int far = io_recipe.add_value("query_builtin", Point2i(6, 2), length, { flat });
	Dictionary reach = GraphRecipe::with("operator", "<");
	reach["b"] = 1.0;
	const int close = io_recipe.add_value("operator", Point2i(7, 2), reach, { far });
	const int if_close = io_recipe.add_step("branch", Point2i(6, 0));
	Dictionary biting = GraphRecipe::with("function", "bitten");
	biting["pins"] = 1;
	const int bite = io_recipe.add_step("call_function", Point2i(7, 0), biting);

	const int press = io_recipe.add_value("input_action", Point2i(2, 6), GraphRecipe::pressed("fire"));
	const int pulled = io_recipe.add_step("branch", Point2i(3, 6));
	const int fire = io_recipe.add_step("call_function", Point2i(4, 6), GraphRecipe::with("function", "shoot"));

	io_recipe.wire(entry, 0, go, 0);
	io_recipe.wire(playing, 0, go, 1);
	io_recipe.wire(go, 0, both, 0);
	io_recipe.wire(both, 0, each, 0);
	io_recipe.wire(each, 2, here, 0);
	io_recipe.wire(entry, 1, stride, 0);
	io_recipe.wire(each, 0, drift, 0);
	io_recipe.wire(each, 2, drift, 1);
	io_recipe.wire(drift, 0, if_close, 0);
	io_recipe.wire(close, 0, if_close, 1);
	io_recipe.wire(if_close, 0, bite, 0);
	// Port 1 is the object to call, so the drone goes in the port after it.
	io_recipe.wire(each, 2, bite, 2);
	io_recipe.wire(both, 1, pulled, 0);
	io_recipe.wire(press, 0, pulled, 1);
	io_recipe.wire(pulled, 0, fire, 0);
}

// Hands the sampler at `in_path` to the controller of the view that is on.
int add_handover(GraphRecipe &io_recipe, const char *in_path, const char *in_class, int in_chosen, int in_column) {
	const int sampler = io_recipe.add_value("entity_at_path", Point2i(in_column, 2), GraphRecipe::with("path", in_path));
	return io_recipe.add_action("set_property", Point2i(in_column, 0), GraphRecipe::property_of(in_class, "controller"), { sampler, in_chosen });
}

// V swaps between the first and third person views. R starts over.
void write_views(GraphRecipe &io_recipe, bool in_touch) {
	io_recipe.add_function("_frame");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int both = io_recipe.add_step("sequence", Point2i(1, 0));
	const int press = io_recipe.add_value("input_action", Point2i(1, 2), GraphRecipe::pressed("view"));
	const int asked = io_recipe.add_step("branch", Point2i(2, 0));
	const int was = io_recipe.add_value("get", Point2i(2, 2), GraphRecipe::with("name", "chase"));
	Dictionary other = GraphRecipe::with("operator", "==");
	other["b"] = false;
	const int flipped = io_recipe.add_value("operator", Point2i(3, 2), other, { was });
	const int swap = io_recipe.add_action("set", Point2i(3, 0), GraphRecipe::with("name", "chase"), { flipped });
	// Read after the swap, so each of these is the new view.
	const int behind = io_recipe.add_value("get", Point2i(4, 3), GraphRecipe::with("name", "chase"));
	Dictionary names = GraphRecipe::with("a", "Chase");
	names["b"] = "Eyes";
	const int name = io_recipe.add_value("select", Point2i(4, 2), names, { behind });
	Dictionary paths = GraphRecipe::with("a", "../Views/Chase");
	paths["b"] = "../Views/Eyes";
	const int chosen = io_recipe.add_value("select", Point2i(5, 3), paths, { behind });
	const int views = io_recipe.add_value("entity_at_path", Point2i(4, 1), GraphRecipe::with("path", "../Player/Views"));
	const int select = io_recipe.add_action("call_method", Point2i(4, 0), GraphRecipe::method_of("ControllerSwitch3D", "select"), { views, name });
	const int body = io_recipe.add_value("entity_at_path", Point2i(5, 1), GraphRecipe::with("path", "../Player/Body"));
	const int shown = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Entity3D", "visible"), { body, behind });
	const int keys = add_handover(io_recipe, "../Player/Input", "DeviceSampler", chosen, 6);
	io_recipe.wire(entry, 0, both, 0);
	io_recipe.wire(both, 0, asked, 0);
	io_recipe.wire(press, 0, asked, 1);
	io_recipe.wire(asked, 0, swap, 0);
	io_recipe.wire(swap, 0, select, 0);
	io_recipe.wire(select, 0, shown, 0);
	io_recipe.wire(shown, 0, keys, 0);
	if (in_touch) {
		const int fingers = add_handover(io_recipe, "../Player/Touch", "ScreenSampler", chosen, 7);
		io_recipe.wire(keys, 0, fingers, 0);
	}

	const int again = io_recipe.add_value("input_action", Point2i(1, 5), GraphRecipe::pressed("restart"));
	const int asked_again = io_recipe.add_step("branch", Point2i(2, 5));
	const int stage = io_recipe.add_value("stage", Point2i(2, 6), Dictionary());
	const int reload = io_recipe.add_action("call_method", Point2i(3, 5), GraphRecipe::method_of("Stage", "reload_current_scene"), { stage });
	io_recipe.wire(both, 1, asked_again, 0);
	io_recipe.wire(again, 0, asked_again, 1);
	io_recipe.wire(asked_again, 0, reload, 0);
}

Error write_rules(Entity *in_root, const String &in_dir_arg, bool in_touch) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("score", Variant::INT);
	recipe.add_variable("health", Variant::INT);
	recipe.add_variable("over", Variant::BOOL);
	recipe.add_variable("chase", Variant::BOOL);
	// Called functions come before their callers.
	write_showing(recipe);
	write_shooting(recipe);
	write_bitten(recipe);
	write_start(recipe);
	write_drones(recipe);
	write_views(recipe, in_touch);
	const Error error = recipe.save(in_dir_arg, "yard.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Rules"))->set_script(recipe.get_script());
	return OK;
}

} // namespace
} // namespace DemoDroneYard

Entity *DemoDroneYard::build() {
	return build_yard(false);
}

Entity *DemoDroneYard::build_touch() {
	return build_yard(true);
}

void DemoDroneYard::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	TemplateParts::add_mouse_action(out_settings, "fire", MouseButton::LEFT);
	TemplateParts::add_key_action(out_settings, "view", Key::V);
	TemplateParts::add_key_action(out_settings, "restart", Key::R);
}

void DemoDroneYard::add_touch_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	// The buttons press these, so they need no keys or mouse button of their own.
	TemplateParts::add_key_action(out_settings, "fire", Key::F);
	TemplateParts::add_key_action(out_settings, "view", Key::V);
	TemplateParts::add_key_action(out_settings, "restart", Key::R);
	// A mouse stands in for a finger when the game is tried on a computer.
	out_settings["input_devices/pointing/emulate_touch_from_mouse"] = true;
	out_settings["display/window/stretch/mode"] = "canvas_items";
	out_settings["display/window/stretch/aspect"] = "expand";
}

Error DemoDroneYard::add_scripts(Entity *in_root, const String &in_dir_arg) {
	return write_rules(in_root, in_dir_arg, false);
}

Error DemoDroneYard::add_touch_scripts(Entity *in_root, const String &in_dir_arg) {
	return write_rules(in_root, in_dir_arg, true);
}
