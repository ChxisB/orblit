/**************************************************************************/
/*  demo_cellar.cpp                                                       */

#include "demo_cellar.h"

#include "editor/project_manager/graph_recipe.h"
#include "editor/project_manager/template_parts.h"
#include "scene/resources/environment.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/label.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoCellar {
namespace {

// The cellar from above. `#` is wall, `P` the player, `F` a fuse, `B` the
// breakers, `L` a lamp and `W` where the listener waits.
const char *const PLAN[] = {
	"###########",
	"#P..#....F#",
	"#.#.#.###.#",
	"#L#...#..L#",
	"#.###.#.#.#",
	"#F..#...#B#",
	"###.#####.#",
	"#L..#..F..#",
	"#.###.###.#",
	"#.....#W.L#",
	"###########",
};

constexpr float CELL = 3.0f;
constexpr float WALL_HEIGHT = 3.0f;

Vector3 place(int in_column, int in_row, float in_height) {
	return Vector3(in_column * CELL, in_height, in_row * CELL);
}

// A small thing that shows in the dark.
void add_glow(Entity *in_on, const Ref<PrimitiveMesh> &in_mesh, const Color &in_color, const Vector3 &in_at) {
	Ref<StandardMaterial3D> material = TemplateParts::matte(in_color);
	material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	material->set_emission(in_color);
	material->set_emission_energy_multiplier(2.0f);
	in_mesh->set_material(material);
	MeshInstance3D *glow = heap_new(MeshInstance3D);
	glow->set_name("Glow");
	glow->set_mesh(in_mesh);
	glow->set_position(in_at);
	in_on->add_child(glow, true);
}

void add_air(Entity3D *in_root) {
	Ref<Environment> environment;
	environment.instantiate();
	environment->set_background(Environment::BG_COLOR);
	environment->set_bg_color(Color(0, 0, 0));
	environment->set_ambient_source(Environment::AMBIENT_SOURCE_COLOR);
	environment->set_ambient_light_color(Color(0.05f, 0.06f, 0.09f));
	environment->set_tonemapper(Environment::TONE_MAPPER_FILMIC);
	environment->set_volumetric_fog_enabled(true);
	environment->set_volumetric_fog_density(0.04f);
	environment->set_volumetric_fog_albedo(Color(0.5f, 0.52f, 0.56f));
	WorldEnvironment *world = heap_new(WorldEnvironment);
	world->set_name("Air");
	world->set_environment(environment);
	in_root->add_child(world);
}

void add_lamp(Entity3D *in_root, const String &in_name_arg, const Vector3 &in_at) {
	OmniLight3D *lamp = heap_new(OmniLight3D);
	lamp->set_name(in_name_arg);
	lamp->set_color(Color(1.0f, 0.5f, 0.22f));
	lamp->set_param(Light3D::PARAM_ENERGY, 0.7f);
	lamp->set_param(Light3D::PARAM_RANGE, 7.0f);
	lamp->set_shadow(true);
	lamp->add_to_group("lamps", true);
	in_root->add_child(lamp);
	lamp->set_position(in_at);
}

// Something an interactor can find and use.
Entity *add_usable(Entity3D *in_root, const String &in_name_arg, const String &in_prompt, const Vector3 &in_at) {
	Entity *usable = TemplateParts::make_from_module("Interactable3D", in_name_arg);
	in_root->add_child(usable);
	usable->set("position", in_at);
	usable->set("prompt", in_prompt);
	Ref<SphereShape3D> shape;
	shape.instantiate();
	shape->set_radius(0.4f);
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	usable->add_child(hull);
	return usable;
}

void add_fuse(Entity3D *in_root, int in_number, const Vector3 &in_at) {
	Entity *fuse = add_usable(in_root, vformat("Fuse %d", in_number), "Take the fuse", in_at);
	Ref<CylinderMesh> tube;
	tube.instantiate();
	tube->set_top_radius(0.07f);
	tube->set_bottom_radius(0.07f);
	tube->set_height(0.3f);
	add_glow(fuse, tube, Color(0.55f, 0.9f, 0.3f), Vector3());
}

void add_breakers(Entity3D *in_root, const Vector3 &in_at) {
	Entity *breakers = add_usable(in_root, "Breakers", "Fit the fuses", in_at);
	Ref<BoxMesh> cabinet;
	cabinet.instantiate();
	cabinet->set_size(Vector3(0.6f, 0.8f, 0.25f));
	cabinet->set_material(TemplateParts::matte(Color(0.25f, 0.27f, 0.3f)));
	MeshInstance3D *box = heap_new(MeshInstance3D);
	box->set_name("Cabinet");
	box->set_mesh(cabinet);
	breakers->add_child(box);
	Ref<BoxMesh> dot;
	dot.instantiate();
	dot->set_size(Vector3(0.1f, 0.1f, 0.05f));
	add_glow(breakers, dot, Color(0.9f, 0.1f, 0.08f), Vector3(0, 0.22f, 0.14f));
}

// A tall dark shape with two eyes. It looks along -Z.
void add_listener(Entity3D *in_root, const Vector3 &in_at) {
	Entity3D *listener = heap_new(Entity3D);
	listener->set_name("Listener");
	in_root->add_child(listener);
	listener->set_position(in_at);

	Ref<CapsuleMesh> shape;
	shape.instantiate();
	shape->set_radius(0.35f);
	shape->set_height(2.2f);
	shape->set_material(TemplateParts::matte(Color(0.02f, 0.02f, 0.025f)));
	MeshInstance3D *body = heap_new(MeshInstance3D);
	body->set_name("Body");
	body->set_mesh(shape);
	listener->add_child(body);
	body->set_position(Vector3(0, 1.1f, 0));

	for (const float side : { -0.11f, 0.11f }) {
		Ref<SphereMesh> eye;
		eye.instantiate();
		eye->set_radius(0.035f);
		eye->set_height(0.07f);
		add_glow(listener, eye, Color(1.0f, 0.25f, 0.1f), Vector3(side, 1.85f, -0.34f));
	}
}

void add_thing(Entity3D *in_root, char in_mark, int in_column, int in_row, int &io_fuses, int &io_lamps) {
	switch (in_mark) {
		case '#':
			TemplateParts::add_block(in_root, vformat("Wall %d %d", in_column, in_row), Vector3(CELL, WALL_HEIGHT, CELL), place(in_column, in_row, WALL_HEIGHT * 0.5f));
			break;
		case 'F':
			add_fuse(in_root, ++io_fuses, place(in_column, in_row, 1.1f));
			break;
		case 'B':
			add_breakers(in_root, place(in_column, in_row, 1.3f));
			break;
		case 'L':
			// The first lamp is the one that flickers.
			io_lamps++;
			add_lamp(in_root, io_lamps == 1 ? String("Flicker") : vformat("Lamp %d", io_lamps), place(in_column, in_row, 2.6f));
			break;
		case 'W':
			add_listener(in_root, place(in_column, in_row, 0.0f));
			break;
		default:
			break;
	}
}

void add_cellar(Entity3D *in_root) {
	const int rows = int(std_size(PLAN));
	const int columns = String(PLAN[0]).length();
	const Vector3 size(columns * CELL, 1.0f, rows * CELL);
	const Vector3 middle((columns - 1) * CELL * 0.5f, 0.0f, (rows - 1) * CELL * 0.5f);
	TemplateParts::add_block(in_root, "Floor", size, middle + Vector3(0, -0.5f, 0));
	TemplateParts::add_block(in_root, "Ceiling", size, middle + Vector3(0, WALL_HEIGHT + 0.5f, 0));
	int fuses = 0;
	int lamps = 0;
	for (int row = 0; row < rows; row++) {
		for (int column = 0; column < columns; column++) {
			add_thing(in_root, PLAN[row][column], column, row, fuses, lamps);
		}
	}
}

void add_walker(Entity3D *in_root) {
	CharacterBody3D *player = TemplateParts::add_player(in_root);
	player->set_position(place(1, 1, 0.1f));
	player->set_rotation(Vector3(0, Math::PI, 0));

	Camera3D *eye = heap_new(Camera3D);
	eye->set_name("Camera");
	player->add_child(eye);
	eye->set_position(Vector3(0, 1.6f, 0));

	SpotLight3D *torch = heap_new(SpotLight3D);
	torch->set_name("Torch");
	torch->set_color(Color(1.0f, 0.95f, 0.85f));
	// A weak beam that fades slowly, so a wall up close does not turn solid white.
	torch->set_param(Light3D::PARAM_ENERGY, 2.0f);
	torch->set_param(Light3D::PARAM_ATTENUATION, 0.35f);
	torch->set_param(Light3D::PARAM_RANGE, 18.0f);
	torch->set_param(Light3D::PARAM_SPOT_ANGLE, 28.0f);
	torch->set_shadow(true);
	eye->add_child(torch);

	Entity *use = TemplateParts::make_from_module("Interactor3D", "Use");
	use->set("reach", 2.5f);
	use->set("action", StringName("interact"));
	eye->add_child(use);

	Entity *walker = TemplateParts::add_controller(player, "FirstPersonController3D");
	walker->set("camera", EntityPath("../Camera"));
	walker->set("walk_noise_radius", 7.0f);
}

// A label centered on a point of the screen, however long its text is.
void add_centered(CanvasLayer *in_screen, const String &in_name_arg, Control::LayoutPreset in_preset) {
	Label *label = TemplateParts::add_label(in_screen, in_name_arg, String(), Point2());
	label->set_anchors_and_offsets_preset(in_preset, Control::PRESET_MODE_MINSIZE, 80);
	label->set_h_grow_direction(Control::GROW_DIRECTION_BOTH);
	label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
}

void add_text(Entity3D *in_root) {
	CanvasLayer *screen = TemplateParts::add_screen(in_root);
	TemplateParts::add_label(screen, "Objective", "Fuses: 0 of 3", Point2(16, 16));
	TemplateParts::add_label(screen, "Help", "E: use    F: torch    C: creep    Shift: run", Point2(16, 44));
	add_centered(screen, "Prompt", Control::PRESET_CENTER_BOTTOM);
	add_centered(screen, "Message", Control::PRESET_CENTER_TOP);
}

// Using a fuse takes it. Using the breakers with all three lights the lamps.
void write_using(GraphRecipe &io_recipe) {
	io_recipe.add_function("on_used");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("target", Variant::OBJECT));
	const int name = io_recipe.add_value("get_property", Point2i(0, 1), GraphRecipe::property_of("Entity", "name"));
	Dictionary starts = GraphRecipe::with("type", "String");
	starts["method"] = "begins_with";
	starts["argument_0"] = "Fuse ";
	const int is_fuse = io_recipe.add_value("query_builtin", Point2i(1, 1), starts, { name });
	const int which = io_recipe.add_step("branch", Point2i(2, 0));
	io_recipe.wire(entry, 1, name, 0);
	io_recipe.wire(entry, 0, which, 0);
	io_recipe.wire(is_fuse, 0, which, 1);

	// A fuse.
	const int held = io_recipe.add_value("get", Point2i(2, 1), GraphRecipe::with("name", "fuses"));
	Dictionary one_more = GraphRecipe::with("operator", "+");
	one_more["b"] = 1;
	const int more = io_recipe.add_value("operator", Point2i(3, 1), one_more, { held });
	const int store = io_recipe.add_action("set", Point2i(3, 0), GraphRecipe::with("name", "fuses"), { more });
	const int take = io_recipe.add_action("call_method", Point2i(4, 0), GraphRecipe::method_of("Entity", "queue_destroy"));
	const int lines = io_recipe.add_value("constant", Point2i(4, 2), GraphRecipe::with("value", Array{ "Fuses: 0 of 3", "Fuses: 1 of 3", "Fuses: 2 of 3", "Fuses: 3 of 3. Find the breakers." }));
	const int total = io_recipe.add_value("get", Point2i(4, 3), GraphRecipe::with("name", "fuses"));
	Dictionary element = GraphRecipe::with("type", "Array");
	element["method"] = "get";
	const int line = io_recipe.add_value("query_builtin", Point2i(5, 2), element, { lines, total });
	const int objective = io_recipe.add_value("entity_at_path", Point2i(5, 1), GraphRecipe::with("path", "../Screen/Objective"));
	const int show = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Label", "text"), { objective, line });
	io_recipe.wire(which, 0, store, 0);
	io_recipe.wire(store, 0, take, 0);
	io_recipe.wire(entry, 1, take, 1);
	io_recipe.wire(take, 0, show, 0);

	// The breakers.
	Dictionary named = GraphRecipe::with("operator", "==");
	named["b"] = "Breakers";
	const int is_breakers = io_recipe.add_value("operator", Point2i(2, 4), named, { name });
	const int all = io_recipe.add_value("get", Point2i(1, 5), GraphRecipe::with("name", "fuses"));
	Dictionary three = GraphRecipe::with("operator", ">=");
	three["b"] = 3;
	const int enough = io_recipe.add_value("operator", Point2i(2, 5), three, { all });
	const int both = io_recipe.add_value("operator", Point2i(3, 4), GraphRecipe::with("operator", "and"), { is_breakers, enough });
	const int ready = io_recipe.add_step("branch", Point2i(3, 3));
	io_recipe.wire(which, 1, ready, 0);
	io_recipe.wire(both, 0, ready, 1);

	Dictionary won = GraphRecipe::with("name", "over");
	won["value"] = true;
	const int finish = io_recipe.add_action("set", Point2i(4, 4), won);
	const int lamps = io_recipe.add_value("entities_in_group", Point2i(4, 6), GraphRecipe::with("group", "lamps"));
	const int each = io_recipe.add_action("each", Point2i(5, 4), Dictionary(), { lamps });
	Dictionary bright = GraphRecipe::property_of("OmniLight3D", "light_energy");
	bright["value"] = 2.5;
	const int light = io_recipe.add_action("set_property", Point2i(6, 5), bright);
	const int message = io_recipe.add_value("entity_at_path", Point2i(5, 7), GraphRecipe::with("path", "../Screen/Message"));
	Dictionary out = GraphRecipe::property_of("Label", "text");
	out["value"] = "The power is back. You made it out.";
	const int end = io_recipe.add_action("set_property", Point2i(6, 4), out, { message });
	io_recipe.wire(ready, 0, finish, 0);
	io_recipe.wire(finish, 0, each, 0);
	io_recipe.wire(each, 0, light, 0);
	io_recipe.wire(each, 2, light, 1);
	io_recipe.wire(each, 1, end, 0);

	const int too_few = io_recipe.add_step("branch", Point2i(4, 8));
	Dictionary need = GraphRecipe::property_of("Label", "text");
	need["value"] = "It needs all three fuses.";
	const int tell = io_recipe.add_action("set_property", Point2i(6, 8), need, { message });
	io_recipe.wire(ready, 1, too_few, 0);
	io_recipe.wire(is_breakers, 0, too_few, 1);
	io_recipe.wire(too_few, 0, tell, 0);
}

// Listens for the interactor, and remembers where everyone began.
void write_start(GraphRecipe &io_recipe) {
	io_recipe.add_function("_start");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int use = io_recipe.add_value("entity_at_path", Point2i(0, 1), GraphRecipe::with("path", "../Player/Camera/Use"));
	Dictionary listen = GraphRecipe::with("signal", "interacted");
	listen["method"] = "on_used";
	const int connect = io_recipe.add_action("connect", Point2i(1, 0), listen, { use });
	const int player = io_recipe.add_value("entity_at_path", Point2i(1, 2), GraphRecipe::with("path", "../Player"));
	const int here = io_recipe.add_value("get_property", Point2i(2, 2), GraphRecipe::property_of("Entity3D", "global_position"), { player });
	const int keep = io_recipe.add_action("set", Point2i(2, 0), GraphRecipe::with("name", "start"), { here });
	const int listener = io_recipe.add_value("entity_at_path", Point2i(2, 3), GraphRecipe::with("path", "../Listener"));
	const int there = io_recipe.add_value("get_property", Point2i(3, 3), GraphRecipe::property_of("Entity3D", "global_position"), { listener });
	const int keep_lair = io_recipe.add_action("set", Point2i(3, 0), GraphRecipe::with("name", "lair"), { there });
	io_recipe.wire(entry, 0, connect, 0);
	io_recipe.wire(connect, 0, keep, 0);
	io_recipe.wire(keep, 0, keep_lair, 0);
}

// Each physics step the listener drifts to a player it can hear, or see by the
// torch. It passes through walls. Reaching the player sends both back.
void write_hunting(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int player = io_recipe.add_value("entity_at_path", Point2i(0, 2), GraphRecipe::with("path", "../Player"));
	const int listener = io_recipe.add_value("entity_at_path", Point2i(0, 3), GraphRecipe::with("path", "../Listener"));
	const int walker = io_recipe.add_value("entity_at_path", Point2i(0, 5), GraphRecipe::with("path", "../Player/Controller"));
	const int torch = io_recipe.add_value("entity_at_path", Point2i(0, 7), GraphRecipe::with("path", "../Player/Camera/Torch"));
	const int here = io_recipe.add_value("get_property", Point2i(1, 3), GraphRecipe::property_of("Entity3D", "global_position"), { listener });
	const int there = io_recipe.add_value("get_property", Point2i(1, 2), GraphRecipe::property_of("Entity3D", "global_position"), { player });
	const int offset = io_recipe.add_value("operator", Point2i(2, 2), GraphRecipe::with("operator", "-"), { there, here });
	Dictionary level = GraphRecipe::with("operator", "*");
	level["b"] = Vector3(1, 0, 1);
	const int flat = io_recipe.add_value("operator", Point2i(3, 2), level, { offset });
	Dictionary length = GraphRecipe::with("type", "Vector3");
	length["method"] = "length";
	const int far = io_recipe.add_value("query_builtin", Point2i(4, 2), length, { flat });

	const int noise = io_recipe.add_value("query_method", Point2i(1, 5), GraphRecipe::method_of("BodyController3D", "get_current_noise_radius"), { walker });
	Dictionary reach = GraphRecipe::with("operator", "+");
	reach["b"] = 1.0;
	const int ears = io_recipe.add_value("operator", Point2i(2, 5), reach, { noise });
	const int heard = io_recipe.add_value("operator", Point2i(5, 5), GraphRecipe::with("operator", "<"), { far, ears });
	const int lit = io_recipe.add_value("get_property", Point2i(1, 7), GraphRecipe::property_of("Entity3D", "visible"), { torch });
	Dictionary sight = GraphRecipe::with("operator", "<");
	sight["b"] = 9.0;
	const int near = io_recipe.add_value("operator", Point2i(5, 6), sight, { far });
	const int seen = io_recipe.add_value("operator", Point2i(6, 6), GraphRecipe::with("operator", "and"), { lit, near });
	const int hunts = io_recipe.add_value("operator", Point2i(7, 5), GraphRecipe::with("operator", "or"), { heard, seen });
	const int over = io_recipe.add_value("get", Point2i(6, 8), GraphRecipe::with("name", "over"));
	Dictionary still = GraphRecipe::with("operator", "==");
	still["b"] = false;
	const int playing = io_recipe.add_value("operator", Point2i(7, 8), still, { over });
	const int chasing = io_recipe.add_value("operator", Point2i(8, 5), GraphRecipe::with("operator", "and"), { hunts, playing });

	const int both = io_recipe.add_step("sequence", Point2i(1, 0));
	const int chase = io_recipe.add_step("branch", Point2i(9, 0));
	io_recipe.wire(entry, 0, both, 0);
	io_recipe.wire(both, 0, chase, 0);
	io_recipe.wire(chasing, 0, chase, 1);

	Dictionary ahead = GraphRecipe::with("type", "Vector3");
	ahead["method"] = "normalized";
	const int heading = io_recipe.add_value("query_builtin", Point2i(8, 2), ahead, { flat });
	Dictionary speed = GraphRecipe::with("operator", "*");
	speed["b"] = 2.2;
	const int stride = io_recipe.add_value("operator", Point2i(8, 1), speed);
	io_recipe.wire(entry, 1, stride, 0);
	const int move = io_recipe.add_value("operator", Point2i(9, 2), GraphRecipe::with("operator", "*"), { heading, stride });
	const int next = io_recipe.add_value("operator", Point2i(10, 2), GraphRecipe::with("operator", "+"), { here, move });
	const int drift = io_recipe.add_action("set_property", Point2i(10, 0), GraphRecipe::property_of("Entity3D", "global_position"), { listener, next });
	// Read after the move, so the point is the player's at the listener's height.
	const int face = io_recipe.add_value("operator", Point2i(10, 3), GraphRecipe::with("operator", "+"), { here, flat });
	const int look = io_recipe.add_action("call_method", Point2i(11, 0), GraphRecipe::method_of("Entity3D", "look_at"), { listener, face });
	io_recipe.wire(chase, 0, drift, 0);
	io_recipe.wire(drift, 0, look, 0);

	Dictionary touch = GraphRecipe::with("operator", "<");
	touch["b"] = 1.2;
	const int close = io_recipe.add_value("operator", Point2i(8, 10), touch, { far });
	const int caught = io_recipe.add_value("operator", Point2i(9, 10), GraphRecipe::with("operator", "and"), { close, playing });
	const int got = io_recipe.add_step("branch", Point2i(9, 9));
	const int start = io_recipe.add_value("get", Point2i(9, 11), GraphRecipe::with("name", "start"));
	const int lair = io_recipe.add_value("get", Point2i(10, 11), GraphRecipe::with("name", "lair"));
	const int message = io_recipe.add_value("entity_at_path", Point2i(11, 11), GraphRecipe::with("path", "../Screen/Message"));
	const int back = io_recipe.add_action("set_property", Point2i(10, 9), GraphRecipe::property_of("Entity3D", "global_position"), { player, start });
	const int home = io_recipe.add_action("set_property", Point2i(11, 9), GraphRecipe::property_of("Entity3D", "global_position"), { listener, lair });
	Dictionary heard_you = GraphRecipe::property_of("Label", "text");
	heard_you["value"] = "It heard you. Back to the start.";
	const int told = io_recipe.add_action("set_property", Point2i(12, 9), heard_you, { message });
	io_recipe.wire(both, 1, got, 0);
	io_recipe.wire(caught, 0, got, 1);
	io_recipe.wire(got, 0, back, 0);
	io_recipe.wire(back, 0, home, 0);
	io_recipe.wire(home, 0, told, 0);
}

// Each frame: the prompt follows the interactor, one lamp stutters and F
// switches the torch.
void write_looking(GraphRecipe &io_recipe) {
	io_recipe.add_function("_frame");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int both = io_recipe.add_step("sequence", Point2i(1, 0));
	const int use = io_recipe.add_value("entity_at_path", Point2i(0, 2), GraphRecipe::with("path", "../Player/Camera/Use"));
	const int asks = io_recipe.add_value("query_method", Point2i(1, 2), GraphRecipe::method_of("Interactor3D", "get_prompt"), { use });
	const int prompt = io_recipe.add_value("entity_at_path", Point2i(1, 1), GraphRecipe::with("path", "../Screen/Prompt"));
	const int show = io_recipe.add_action("set_property", Point2i(2, 0), GraphRecipe::property_of("Label", "text"), { prompt, asks });
	const int dice = io_recipe.add_action("chance", Point2i(3, 0), GraphRecipe::with("chance", 0.08));
	Dictionary roll_range = GraphRecipe::with("function", "randf_range");
	roll_range["argument_0"] = 0.1;
	roll_range["argument_1"] = 1.1;
	const int roll = io_recipe.add_step("call_utility", Point2i(4, 0), roll_range);
	const int lamp = io_recipe.add_value("entity_at_path", Point2i(4, 1), GraphRecipe::with("path", "../Flicker"));
	const int flick = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("OmniLight3D", "light_energy"), { lamp });
	io_recipe.wire(entry, 0, both, 0);
	io_recipe.wire(both, 0, show, 0);
	io_recipe.wire(show, 0, dice, 0);
	io_recipe.wire(dice, 0, roll, 0);
	io_recipe.wire(roll, 0, flick, 0);
	io_recipe.wire(roll, 1, flick, 2);

	const int press = io_recipe.add_value("input_action", Point2i(1, 4), GraphRecipe::pressed("torch"));
	const int pressed = io_recipe.add_step("branch", Point2i(2, 3));
	const int torch = io_recipe.add_value("entity_at_path", Point2i(1, 5), GraphRecipe::with("path", "../Player/Camera/Torch"));
	const int lit = io_recipe.add_value("get_property", Point2i(2, 5), GraphRecipe::property_of("Entity3D", "visible"), { torch });
	Dictionary other = GraphRecipe::with("operator", "==");
	other["b"] = false;
	const int flipped = io_recipe.add_value("operator", Point2i(3, 5), other, { lit });
	const int toggle = io_recipe.add_action("set_property", Point2i(4, 3), GraphRecipe::property_of("Entity3D", "visible"), { torch, flipped });
	io_recipe.wire(both, 1, pressed, 0);
	io_recipe.wire(press, 0, pressed, 1);
	io_recipe.wire(pressed, 0, toggle, 0);
}

} // namespace
} // namespace DemoCellar

Entity *DemoCellar::build() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	add_air(root);
	add_cellar(root);
	add_walker(root);

	Entity *rules = heap_new(Entity);
	rules->set_name("Rules");
	root->add_child(rules);
	add_text(root);
	return root;
}

void DemoCellar::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
	TemplateParts::add_key_action(out_settings, "interact", Key::E);
	TemplateParts::add_key_action(out_settings, "torch", Key::F);
}

Error DemoCellar::add_scripts(Entity *in_root, const String &in_dir_arg) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("fuses", Variant::INT);
	recipe.add_variable("over", Variant::BOOL);
	recipe.add_variable("start", Variant::VECTOR3);
	recipe.add_variable("lair", Variant::VECTOR3);
	write_using(recipe);
	write_start(recipe);
	write_hunting(recipe);
	write_looking(recipe);
	const Error error = recipe.save(in_dir_arg, "cellar.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Rules"))->set_script(recipe.get_script());
	return OK;
}
