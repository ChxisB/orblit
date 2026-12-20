/**************************************************************************/
/*  demo_orb_rush.cpp                                                     */

#include "demo_orb_rush.h"

#include "core/object/class_registry.h"
#include "editor/project_manager/graph_recipe.h"
#include "editor/project_manager/template_parts.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/stage/canvas_layer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoOrbRush {
namespace {

constexpr float ARENA = 24.0f;
constexpr int PORT = 24575;
constexpr int SEATS = 4;

const Color SEAT_COLORS[SEATS] = {
	Color(0.9f, 0.3f, 0.25f),
	Color(0.25f, 0.55f, 0.9f),
	Color(0.3f, 0.75f, 0.35f),
	Color(0.95f, 0.75f, 0.2f),
};

const Vector3 STARTS[SEATS] = {
	Vector3(-8, 0.1f, 8),
	Vector3(8, 0.1f, -8),
	Vector3(8, 0.1f, 8),
	Vector3(-8, 0.1f, -8),
};

const Vector3 ORB_STARTS[] = {
	Vector3(0, 1, 0),
	Vector3(6, 1, 2),
	Vector3(-5, 1, -3),
	Vector3(2, 1, -9),
	Vector3(-9, 1, 1),
	Vector3(4, 1, 9),
};

MeshInstance3D *add_mesh(Entity *in_on, const String &in_name_arg, const Ref<PrimitiveMesh> &in_mesh, const Ref<StandardMaterial3D> &in_paint, const Vector3 &in_at) {
	in_mesh->set_material(in_paint);
	MeshInstance3D *look = heap_new(MeshInstance3D);
	look->set_name(in_name_arg);
	look->set_mesh(in_mesh);
	look->set_position(in_at);
	in_on->add_child(look);
	return look;
}

// A step passes every argument of a method, so one with a default still needs its value here.
Dictionary child_of() {
	Dictionary parameters = GraphRecipe::method_of("Entity", "get_child");
	parameters["argument_1"] = false; // include_internal
	return parameters;
}

void add_arena(Entity3D *in_root) {
	TemplateParts::add_block(in_root, "Ground", Vector3(ARENA, 1, ARENA), Vector3(0, -0.5f, 0));
	const float edge = ARENA * 0.5f;
	TemplateParts::add_block(in_root, "North wall", Vector3(ARENA, 2, 1), Vector3(0, 1, -edge));
	TemplateParts::add_block(in_root, "South wall", Vector3(ARENA, 2, 1), Vector3(0, 1, edge));
	TemplateParts::add_block(in_root, "West wall", Vector3(1, 2, ARENA), Vector3(-edge, 1, 0));
	TemplateParts::add_block(in_root, "East wall", Vector3(1, 2, ARENA), Vector3(edge, 1, 0));
}

// The view from the lobby, before anyone has a seat.
void add_overview(Entity3D *in_root) {
	Camera3D *overview = heap_new(Camera3D);
	overview->set_name("Overview");
	in_root->add_child(overview);
	overview->set_position(Vector3(0, 20, 18));
	overview->set_rotation_degrees(Vector3(-50, 0, 0));
	overview->set_current(true);
}

void add_orbs(Entity3D *in_root) {
	Entity3D *orbs = heap_new(Entity3D);
	orbs->set_name("Orbs");
	in_root->add_child(orbs);
	Ref<StandardMaterial3D> glow = TemplateParts::matte(Color(1.0f, 0.85f, 0.35f));
	glow->set_feature(StandardMaterial3D::FEATURE_EMISSION, true);
	glow->set_emission(Color(1.0f, 0.7f, 0.2f));
	int number = 0;
	for (const Vector3 &at : ORB_STARTS) {
		Ref<SphereMesh> ball;
		ball.instantiate();
		ball->set_radius(0.35f);
		ball->set_height(0.7f);
		add_mesh(orbs, vformat("Orb %d", ++number), ball, glow, at);
	}
}

// Sends the seat's place and facing from the player who owns it to the others.
void add_sync(CharacterBody3D *in_seat) {
	Ref<Resource> shared = Object::cast_to<Resource>(ClassRegistry::instantiate("SceneReplicationConfig"));
	if (shared.is_valid()) {
		shared->call("add_property", EntityPath(".:position"));
		shared->call("add_property", EntityPath(".:rotation"));
	}
	Entity *sync = TemplateParts::make_from_module("MultiplayerSynchronizer", "Sync");
	sync->set("replication_config", shared);
	in_seat->add_child(sync);
}

// A seat waits hidden under the floor until a player is given it.
void add_seat(Entity3D *in_players, int in_index) {
	CharacterBody3D *seat = heap_new(CharacterBody3D);
	seat->set_name(vformat("Seat %d", in_index + 1));
	seat->set_visible(false);
	in_players->add_child(seat);
	seat->set_position(Vector3(in_index * 2.0f, -20, 0));

	Ref<CapsuleShape3D> shape;
	shape.instantiate();
	shape->set_radius(0.4f);
	shape->set_height(1.8f);
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Shape");
	hull->set_shape(shape);
	hull->set_position(Vector3(0, 0.9f, 0));
	seat->add_child(hull);
	Ref<CapsuleMesh> trunk;
	trunk.instantiate();
	trunk->set_radius(0.4f);
	trunk->set_height(1.8f);
	add_mesh(seat, "Body", trunk, TemplateParts::matte(SEAT_COLORS[in_index]), Vector3(0, 0.9f, 0));

	Entity *boom = TemplateParts::make_from_module("CameraBoom3D", "Boom");
	boom->set("length", 6.0f);
	seat->add_child(boom);
	Camera3D *camera = heap_new(Camera3D);
	camera->set_name("Camera");
	boom->add_child(camera);
	Entity *walk = TemplateParts::make_from_module("ThirdPersonController3D", "Walk");
	walk->set("boom", EntityPath("../Boom"));
	// Only the seat of the player at this machine is ever walked here.
	walk->set_run_mode(Entity::RUN_MODE_DISABLED);
	seat->add_child(walk);
	add_sync(seat);
}

Button *add_button(Control *in_on, const String &in_name_arg, const String &in_text) {
	Button *button = heap_new(Button);
	button->set_name(in_name_arg);
	button->set_text(in_text);
	in_on->add_child(button);
	return button;
}

LineEdit *add_field(Control *in_on, const String &in_name_arg, const String &in_text) {
	LineEdit *field = heap_new(LineEdit);
	field->set_name(in_name_arg);
	field->set_text(in_text);
	in_on->add_child(field);
	return field;
}

void add_screens(Entity3D *in_root) {
	CanvasLayer *screen = TemplateParts::add_screen(in_root);
	VBoxContainer *lobby = heap_new(VBoxContainer);
	lobby->set_name("Lobby");
	lobby->set_position(Point2(16, 16));
	lobby->set_custom_minimum_size(Size2(260, 0));
	screen->add_child(lobby);
	add_field(lobby, "Name", "Player");
	add_field(lobby, "Address", "127.0.0.1");
	add_button(lobby, "Host", "Host a match");
	add_button(lobby, "Join", "Join the address above");
	add_button(lobby, "Start", "Start the match")->set_visible(false);
	Label *status = heap_new(Label);
	status->set_name("Status");
	lobby->add_child(status);

	TemplateParts::add_label(screen, "Scores", String(), Point2(16, 16));
	Label *help = TemplateParts::add_label(screen, "Help", "Grab the glowing orbs.    Click: look    Esc: free the mouse", Point2());
	help->set_anchors_and_offsets_preset(Control::PRESET_CENTER_BOTTOM, Control::PRESET_MODE_MINSIZE, 20);
	help->set_h_grow_direction(Control::GROW_DIRECTION_BOTH);
}

int add_at(GraphRecipe &io_recipe, const char *in_path, int in_column, int in_row) {
	return io_recipe.add_value("entity_at_path", Point2i(in_column, in_row), GraphRecipe::with("path", in_path));
}

int add_say(GraphRecipe &io_recipe, const String &in_words, int in_column) {
	const int label = add_at(io_recipe, "../Screen/Lobby/Status", in_column, 1);
	Dictionary words = GraphRecipe::property_of("Label", "text");
	words["value"] = in_words;
	return io_recipe.add_action("set_property", Point2i(in_column, 0), words, { label });
}

// Runs before the seats enter the stage, so they register with the session's multiplayer.
void write_wiring(GraphRecipe &io_recipe) {
	io_recipe.add_function("_enter_stage");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int session = add_at(io_recipe, "../Session", 0, 1);
	const int link = io_recipe.add_value("query_method", Point2i(1, 1), GraphRecipe::method_of("NetworkSession", "get_scene_multiplayer"), { session });
	const int stage = io_recipe.add_value("stage", Point2i(1, 2), Dictionary());
	Dictionary everywhere = GraphRecipe::method_of("Stage", "set_multiplayer");
	everywhere["argument_1"] = EntityPath();
	const int use = io_recipe.add_action("call_method", Point2i(1, 0), everywhere, { stage, link });
	io_recipe.wire(entry, 0, use, 0);
}

int add_listen(GraphRecipe &io_recipe, const char *in_path, const char *in_signal, const char *in_method, int in_column) {
	const int source = add_at(io_recipe, in_path, in_column, 1);
	Dictionary listen = GraphRecipe::with("signal", in_signal);
	listen["method"] = in_method;
	return io_recipe.add_action("connect", Point2i(in_column, 0), listen, { source });
}

void write_start(GraphRecipe &io_recipe) {
	io_recipe.add_function("_start");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int host = add_listen(io_recipe, "../Screen/Lobby/Host", "pressed", "host_match", 1);
	const int join = add_listen(io_recipe, "../Screen/Lobby/Join", "pressed", "join_match", 2);
	const int start = add_listen(io_recipe, "../Screen/Lobby/Start", "pressed", "start_match", 3);
	const int state = add_listen(io_recipe, "../Session", "state_changed", "on_state", 4);
	const int started = add_listen(io_recipe, "../Session", "match_started", "on_started", 5);
	const int failed = add_listen(io_recipe, "../Session", "failed", "on_failed", 6);
	int before = entry;
	for (const int step : { host, join, start, state, started, failed }) {
		io_recipe.wire(before, 0, step, 0);
		before = step;
	}
}

void write_joining(GraphRecipe &io_recipe) {
	io_recipe.add_function("host_match");
	int entry = io_recipe.add_step("entry", Point2i(0, 0));
	int session = add_at(io_recipe, "../Session", 0, 1);
	int name_field = add_at(io_recipe, "../Screen/Lobby/Name", 0, 2);
	int name = io_recipe.add_value("get_property", Point2i(1, 2), GraphRecipe::property_of("LineEdit", "text"), { name_field });
	Dictionary hosting = GraphRecipe::method_of("NetworkSession", "host");
	hosting["argument_0"] = PORT;
	hosting["argument_1"] = SEATS;
	const int host = io_recipe.add_action("call_method", Point2i(1, 0), hosting, { session, 0, 0, name });
	io_recipe.wire(entry, 0, host, 0);

	io_recipe.add_function("join_match");
	entry = io_recipe.add_step("entry", Point2i(0, 0));
	session = add_at(io_recipe, "../Session", 0, 1);
	name_field = add_at(io_recipe, "../Screen/Lobby/Name", 0, 2);
	name = io_recipe.add_value("get_property", Point2i(1, 2), GraphRecipe::property_of("LineEdit", "text"), { name_field });
	const int address_field = add_at(io_recipe, "../Screen/Lobby/Address", 0, 3);
	const int address = io_recipe.add_value("get_property", Point2i(1, 3), GraphRecipe::property_of("LineEdit", "text"), { address_field });
	Dictionary joining = GraphRecipe::method_of("NetworkSession", "join");
	joining["argument_1"] = PORT;
	const int join = io_recipe.add_action("call_method", Point2i(1, 0), joining, { session, address, 0, name });
	io_recipe.wire(entry, 0, join, 0);

	io_recipe.add_function("start_match");
	entry = io_recipe.add_step("entry", Point2i(0, 0));
	session = add_at(io_recipe, "../Session", 0, 1);
	const int start = io_recipe.add_action("call_method", Point2i(1, 0), GraphRecipe::method_of("NetworkSession", "start"), { session });
	io_recipe.wire(entry, 0, start, 0);

	io_recipe.add_function("on_failed");
	entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("reason", Variant::STRING));
	const int label = add_at(io_recipe, "../Screen/Lobby/Status", 0, 1);
	const int show = io_recipe.add_action("set_property", Point2i(1, 0), GraphRecipe::property_of("Label", "text"), { label });
	io_recipe.wire(entry, 0, show, 0);
	io_recipe.wire(entry, 1, show, 2);
}

// In the lobby each player is ready at once, and only the host is shown Start.
void write_lobby(GraphRecipe &io_recipe) {
	io_recipe.add_function("on_state");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("state", Variant::INT));
	Dictionary is_lobby = GraphRecipe::with("operator", "==");
	is_lobby["b"] = 2; // NetworkSession.STATE_LOBBY
	const int in_lobby = io_recipe.add_value("operator", Point2i(0, 1), is_lobby, { 0 });
	const int if_lobby = io_recipe.add_step("branch", Point2i(1, 0));
	const int session = add_at(io_recipe, "../Session", 1, 1);
	Dictionary ready = GraphRecipe::method_of("NetworkSession", "set_ready");
	ready["argument_0"] = true;
	const int say_ready = io_recipe.add_action("call_method", Point2i(2, 0), ready, { session });
	const int hosting = io_recipe.add_value("query_method", Point2i(2, 2), GraphRecipe::method_of("NetworkSession", "is_host"), { session });
	const int button = add_at(io_recipe, "../Screen/Lobby/Start", 3, 1);
	const int offer = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("CanvasItem", "visible"), { button, hosting });
	const int say = add_say(io_recipe, "In the lobby. The host starts the match.", 4);
	io_recipe.wire(entry, 1, in_lobby, 0);
	io_recipe.wire(entry, 0, if_lobby, 0);
	io_recipe.wire(in_lobby, 0, if_lobby, 1);
	io_recipe.wire(if_lobby, 0, say_ready, 0);
	io_recipe.wire(say_ready, 0, offer, 0);
	io_recipe.wire(offer, 0, say, 0);
}

// Writes a line for each seat in play: the player's name and how many orbs they hold.
void write_scores(GraphRecipe &io_recipe) {
	io_recipe.add_function("show_scores");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	Dictionary empty = GraphRecipe::with("name", "table");
	empty["value"] = String();
	const int clear = io_recipe.add_action("set", Point2i(1, 0), empty);
	const int session = add_at(io_recipe, "../Session", 1, 2);
	const int ids = io_recipe.add_value("query_method", Point2i(2, 2), GraphRecipe::method_of("NetworkSession", "get_player_ids"), { session });
	const int each = io_recipe.add_action("each", Point2i(2, 0), Dictionary(), { ids });
	const int name = io_recipe.add_value("query_method", Point2i(3, 2), GraphRecipe::method_of("NetworkSession", "get_player_name"), { session });
	const int players = add_at(io_recipe, "../Players", 3, 4);
	const int seat = io_recipe.add_value("query_method", Point2i(4, 4), child_of(), { players });
	Dictionary held = GraphRecipe::method_of("Object", "get_meta");
	held["argument_0"] = "score";
	held["argument_1"] = 0;
	const int score = io_recipe.add_value("query_method", Point2i(5, 4), held, { seat });
	// One format step for each value, because a graph has no step that gathers two into a list.
	Dictionary named = GraphRecipe::with("operator", "%");
	named["a"] = "%s: ";
	const int who = io_recipe.add_value("operator", Point2i(5, 2), named, { 0, name });
	Dictionary counted = GraphRecipe::with("operator", "%");
	counted["a"] = "%d\n";
	const int how_many = io_recipe.add_value("operator", Point2i(5, 3), counted, { 0, score });
	const int line = io_recipe.add_value("operator", Point2i(6, 2), GraphRecipe::with("operator", "+"), { who, how_many });
	const int so_far = io_recipe.add_value("get", Point2i(6, 1), GraphRecipe::with("name", "table"));
	const int longer = io_recipe.add_value("operator", Point2i(7, 1), GraphRecipe::with("operator", "+"), { so_far, line });
	const int grow = io_recipe.add_action("set", Point2i(3, 0), GraphRecipe::with("name", "table"), { longer });
	const int table = io_recipe.add_value("get", Point2i(4, 1), GraphRecipe::with("name", "table"));
	const int label = add_at(io_recipe, "../Screen/Scores", 4, 2);
	const int show = io_recipe.add_action("set_property", Point2i(4, 0), GraphRecipe::property_of("Label", "text"), { label, table });
	io_recipe.wire(entry, 0, clear, 0);
	io_recipe.wire(clear, 0, each, 0);
	io_recipe.wire(each, 2, name, 1);
	io_recipe.wire(each, 3, seat, 1);
	io_recipe.wire(each, 0, grow, 0);
	io_recipe.wire(each, 1, show, 0);
}

// Gives the local player its seat's camera and controls.
void write_taking_seat(GraphRecipe &io_recipe) {
	io_recipe.add_function("take_seat");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("seat", Variant::OBJECT));
	Dictionary camera_at = GraphRecipe::method_of("Entity", "get_entity");
	camera_at["argument_0"] = EntityPath("Boom/Camera");
	const int camera = io_recipe.add_value("query_method", Point2i(1, 1), camera_at);
	const int look = io_recipe.add_action("call_method", Point2i(1, 0), GraphRecipe::method_of("Camera3D", "make_current"), { camera });
	Dictionary walk_at = GraphRecipe::method_of("Entity", "get_entity");
	walk_at["argument_0"] = EntityPath("Walk");
	const int walk = io_recipe.add_value("query_method", Point2i(2, 1), walk_at);
	Dictionary awake = GraphRecipe::property_of("Entity", "run_mode");
	awake["value"] = int(Entity::RUN_MODE_INHERIT);
	const int wake = io_recipe.add_action("set_property", Point2i(2, 0), awake, { walk });
	const int sampler = add_at(io_recipe, "../Input", 3, 1);
	const int path = io_recipe.add_value("query_method", Point2i(3, 2), GraphRecipe::method_of("Entity", "get_path"), { walk });
	const int drive = io_recipe.add_action("set_property", Point2i(3, 0), GraphRecipe::property_of("DeviceSampler", "controller"), { sampler, path });
	Dictionary held = GraphRecipe::property_of("DeviceSampler", "capture_mouse");
	held["value"] = true;
	const int hold = io_recipe.add_action("set_property", Point2i(4, 0), held, { sampler });
	io_recipe.wire(entry, 1, camera, 0);
	io_recipe.wire(entry, 1, walk, 0);
	io_recipe.wire(entry, 0, look, 0);
	io_recipe.wire(look, 0, wake, 0);
	io_recipe.wire(wake, 0, drive, 0);
	io_recipe.wire(drive, 0, hold, 0);
}

// Every machine seats the players in the same order, from the list the host sent.
void write_seating(GraphRecipe &io_recipe) {
	io_recipe.add_function("on_started");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0));
	const int lobby = add_at(io_recipe, "../Screen/Lobby", 1, 1);
	Dictionary gone = GraphRecipe::property_of("CanvasItem", "visible");
	gone["value"] = false;
	const int hide = io_recipe.add_action("set_property", Point2i(1, 0), gone, { lobby });
	const int session = add_at(io_recipe, "../Session", 1, 2);
	const int ids = io_recipe.add_value("query_method", Point2i(2, 2), GraphRecipe::method_of("NetworkSession", "get_player_ids"), { session });
	const int each = io_recipe.add_action("each", Point2i(2, 0), Dictionary(), { ids });
	const int players = add_at(io_recipe, "../Players", 3, 3);
	const int seat = io_recipe.add_value("query_method", Point2i(3, 2), child_of(), { players });
	Dictionary owning = GraphRecipe::method_of("Entity", "set_multiplayer_authority");
	owning["argument_1"] = true; // recursive
	const int own = io_recipe.add_action("call_method", Point2i(3, 0), owning, { seat });
	Dictionary seen = GraphRecipe::property_of("Entity3D", "visible");
	seen["value"] = true;
	const int show = io_recipe.add_action("set_property", Point2i(4, 0), seen, { seat });
	Array starts;
	for (const Vector3 &at : STARTS) {
		starts.push_back(at);
	}
	const int spots = io_recipe.add_value("constant", Point2i(4, 3), GraphRecipe::with("value", starts));
	Dictionary pick = GraphRecipe::with("type", "Array");
	pick["method"] = "get";
	const int spot = io_recipe.add_value("query_builtin", Point2i(5, 3), pick, { spots });
	const int place = io_recipe.add_action("set_property", Point2i(5, 0), GraphRecipe::property_of("Entity3D", "position"), { seat, spot });
	const int mine = io_recipe.add_value("query_method", Point2i(6, 2), GraphRecipe::method_of("NetworkSession", "get_local_id"), { session });
	const int is_mine = io_recipe.add_value("operator", Point2i(6, 1), GraphRecipe::with("operator", "=="), { mine });
	const int if_mine = io_recipe.add_step("branch", Point2i(6, 0));
	Dictionary sitting = GraphRecipe::with("function", "take_seat");
	sitting["pins"] = 1;
	const int sit = io_recipe.add_step("call_function", Point2i(7, 0), sitting);
	const int score = io_recipe.add_step("call_function", Point2i(3, 5), GraphRecipe::with("function", "show_scores"));
	io_recipe.wire(entry, 0, hide, 0);
	io_recipe.wire(hide, 0, each, 0);
	io_recipe.wire(each, 3, seat, 1);
	io_recipe.wire(each, 2, own, 2);
	io_recipe.wire(each, 3, spot, 1);
	io_recipe.wire(each, 2, is_mine, 1);
	io_recipe.wire(each, 0, own, 0);
	io_recipe.wire(own, 0, show, 0);
	io_recipe.wire(show, 0, place, 0);
	io_recipe.wire(place, 0, if_mine, 0);
	io_recipe.wire(is_mine, 0, if_mine, 1);
	io_recipe.wire(if_mine, 0, sit, 0);
	// Port 1 is the object to call, so the seat goes in the port after it.
	io_recipe.wire(seat, 0, sit, 2);
	io_recipe.wire(each, 1, score, 0);
}

// The host says who took which orb and where the next one appears.
void write_taking(GraphRecipe &io_recipe) {
	Dictionary rpc;
	rpc["rpc_mode"] = 2; // Only the host may call it.
	rpc["call_local"] = true;
	Array arguments;
	const char *names[] = { "orb", "seat", "next" };
	const Variant::Type types[] = { Variant::INT, Variant::INT, Variant::VECTOR3 };
	for (int i = 0; i < 3; i++) {
		Dictionary argument;
		argument["name"] = names[i];
		argument["type"] = int(types[i]);
		arguments.push_back(argument);
	}
	Dictionary signature = GraphRecipe::with("arguments", arguments);
	signature["rpc"] = rpc;

	io_recipe.add_function("take_orb");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), signature);
	const int orbs = add_at(io_recipe, "../Orbs", 1, 2);
	const int orb = io_recipe.add_value("query_method", Point2i(1, 1), child_of(), { orbs });
	const int move = io_recipe.add_action("set_property", Point2i(1, 0), GraphRecipe::property_of("Entity3D", "position"), { orb });
	const int players = add_at(io_recipe, "../Players", 2, 3);
	const int seat = io_recipe.add_value("query_method", Point2i(2, 2), child_of(), { players });
	Dictionary held = GraphRecipe::method_of("Object", "get_meta");
	held["argument_0"] = "score";
	held["argument_1"] = 0;
	const int score = io_recipe.add_value("query_method", Point2i(3, 2), held, { seat });
	Dictionary one_more = GraphRecipe::with("operator", "+");
	one_more["b"] = 1;
	const int more = io_recipe.add_value("operator", Point2i(3, 1), one_more, { score });
	Dictionary kept = GraphRecipe::method_of("Object", "set_meta");
	kept["argument_0"] = "score";
	const int keep = io_recipe.add_action("call_method", Point2i(2, 0), kept, { seat, 0, more });
	const int show = io_recipe.add_step("call_function", Point2i(3, 0), GraphRecipe::with("function", "show_scores"));
	io_recipe.wire(entry, 1, orb, 1);
	io_recipe.wire(entry, 2, seat, 1);
	io_recipe.wire(entry, 3, move, 2);
	io_recipe.wire(entry, 0, move, 0);
	io_recipe.wire(move, 0, keep, 0);
	io_recipe.wire(keep, 0, show, 0);
}

// The host alone looks for a seat touching an orb.
void write_hunting(GraphRecipe &io_recipe) {
	io_recipe.add_function("_step");
	const int entry = io_recipe.add_step("entry", Point2i(0, 0), GraphRecipe::taking("delta", Variant::FLOAT));
	const int session = add_at(io_recipe, "../Session", 0, 1);
	const int state = io_recipe.add_value("query_method", Point2i(0, 2), GraphRecipe::method_of("NetworkSession", "get_state"), { session });
	Dictionary is_playing = GraphRecipe::with("operator", "==");
	is_playing["b"] = 3; // NetworkSession.STATE_PLAYING
	const int playing = io_recipe.add_value("operator", Point2i(1, 2), is_playing, { state });
	const int hosting = io_recipe.add_value("query_method", Point2i(1, 3), GraphRecipe::method_of("NetworkSession", "is_host"), { session });
	const int judge = io_recipe.add_value("operator", Point2i(2, 2), GraphRecipe::with("operator", "and"), { playing, hosting });
	const int go = io_recipe.add_step("branch", Point2i(1, 0));
	const int orbs = add_at(io_recipe, "../Orbs", 2, 4);
	Dictionary all_of = GraphRecipe::method_of("Entity", "get_children");
	all_of["argument_0"] = false; // include_internal
	const int every_orb = io_recipe.add_value("query_method", Point2i(2, 3), all_of, { orbs });
	const int each_orb = io_recipe.add_action("each", Point2i(2, 0), Dictionary(), { every_orb });
	const int ids = io_recipe.add_value("query_method", Point2i(3, 2), GraphRecipe::method_of("NetworkSession", "get_player_ids"), { session });
	const int each_seat = io_recipe.add_action("each", Point2i(3, 0), Dictionary(), { ids });
	const int players = add_at(io_recipe, "../Players", 3, 4);
	const int seat = io_recipe.add_value("query_method", Point2i(4, 4), child_of(), { players });
	const int there = io_recipe.add_value("get_property", Point2i(5, 4), GraphRecipe::property_of("Entity3D", "position"), { seat });
	const int here = io_recipe.add_value("get_property", Point2i(5, 3), GraphRecipe::property_of("Entity3D", "position"));
	Dictionary across = GraphRecipe::with("type", "Vector3");
	across["method"] = "distance_to";
	const int gap = io_recipe.add_value("query_builtin", Point2i(6, 3), across, { here, there });
	Dictionary reach = GraphRecipe::with("operator", "<");
	reach["b"] = 1.4;
	const int close = io_recipe.add_value("operator", Point2i(6, 2), reach, { gap });
	const int touched = io_recipe.add_step("branch", Point2i(4, 0));

	Dictionary span = GraphRecipe::with("function", "randf_range");
	span["argument_0"] = -10.0;
	span["argument_1"] = 10.0;
	const int x = io_recipe.add_value("query_utility", Point2i(5, 1), span);
	const int z = io_recipe.add_value("query_utility", Point2i(5, 2), span);
	Dictionary spot = GraphRecipe::with("type", "Vector3");
	spot["pins"] = 3;
	spot["argument1"] = 1.0;
	const int next = io_recipe.add_value("compose", Point2i(6, 1), spot, { x, 0, z });
	Dictionary tell = GraphRecipe::method_of("Entity", "rpc");
	tell["argument_0"] = StringName("take_orb");
	tell["pins"] = 3;
	const int send = io_recipe.add_action("call_method", Point2i(5, 0), tell, { 0, 0, 0, 0, next });

	io_recipe.wire(entry, 0, go, 0);
	io_recipe.wire(judge, 0, go, 1);
	io_recipe.wire(go, 0, each_orb, 0);
	io_recipe.wire(each_orb, 0, each_seat, 0);
	io_recipe.wire(each_seat, 3, seat, 1);
	io_recipe.wire(each_orb, 2, here, 0);
	io_recipe.wire(each_seat, 0, touched, 0);
	io_recipe.wire(close, 0, touched, 1);
	io_recipe.wire(touched, 0, send, 0);
	io_recipe.wire(each_orb, 3, send, 3);
	io_recipe.wire(each_seat, 3, send, 4);
}

Error write_rules(Entity *in_root, const String &in_dir_arg) {
	GraphRecipe recipe("Entity");
	recipe.add_variable("table", Variant::STRING);
	// Called functions come before their callers.
	write_scores(recipe);
	write_taking_seat(recipe);
	write_taking(recipe);
	write_wiring(recipe);
	write_start(recipe);
	write_joining(recipe);
	write_lobby(recipe);
	write_seating(recipe);
	write_hunting(recipe);
	const Error error = recipe.save(in_dir_arg, "orbs.ograph");
	RETURN_VALUE_IF(error != OK, error);
	in_root->get_entity(EntityPath("Rules"))->set_script(recipe.get_script());
	return OK;
}

} // namespace
} // namespace DemoOrbRush

Entity *DemoOrbRush::build() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("Main");
	// First, so its script runs before the seats enter the stage.
	Entity *rules = heap_new(Entity);
	rules->set_name("Rules");
	root->add_child(rules);
	root->add_child(TemplateParts::make_from_module("NetworkSession", "Session"));

	TemplateParts::add_daylight(root);
	add_arena(root);
	add_overview(root);
	add_orbs(root);
	Entity3D *players = heap_new(Entity3D);
	players->set_name("Players");
	root->add_child(players);
	for (int i = 0; i < SEATS; i++) {
		add_seat(players, i);
	}
	root->add_child(TemplateParts::make_from_module("DeviceSampler", "Input"));
	add_screens(root);
	return root;
}

void DemoOrbRush::add_settings(ProjectSettings::CustomMap &out_settings) {
	TemplateParts::add_movement_actions(out_settings);
}

Error DemoOrbRush::add_scripts(Entity *in_root, const String &in_dir_arg) {
	return write_rules(in_root, in_dir_arg);
}
