/**************************************************************************/
/*  test_ai_tools.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_tools)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "core/object/object.h"
#include "editor/ai/ai_build_tools.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_file_tools.h"
#include "editor/ai/ai_graph_shapes.h"
#include "editor/ai/ai_graph_tools.h"
#include "editor/ai/ai_guide.h"
#include "editor/ai/ai_project_tools.h"
#include "editor/ai/ai_reference_tools.h"
#include "editor/ai/ai_render_tools.h"
#include "editor/ai/ai_run_tools.h"
#include "editor/ai/ai_scene_tools.h"
#include "scene/resources/material.h"
#include "scene/resources/shader.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/entity.h"
#include "tests/test_utils.h"

namespace TestAiTools {

// A scene root, the tools over it and the undo steps they made. The history is a list the test replays.
class Fixture {
	Entity *root = heap_new(Entity);
	AiUndo undo;
	AiSceneTools scene;

	AiSceneHooks _make_hooks() {
		AiSceneHooks hooks;
		hooks.get_root = [this]() { return root; };
		hooks.get_scene_file = []() { return String("res://field.oscn"); };
		hooks.open = [](const String &) { return ERR_UNAVAILABLE; };
		hooks.create = [](const String &, const String &) { return ERR_UNAVAILABLE; };
		hooks.save = []() { return ERR_UNAVAILABLE; };
		hooks.get_undo_name = [this]() { return steps.is_empty() ? undo_name : steps[steps.size() - 1].label; };
		hooks.undo = [this]() {
			undo_last();
			return true;
		};
		return hooks;
	}

public:
	// The name undo sees when no tool made a step, as when the person did.
	String undo_name;
	Vector<AiStep> steps;
	AiCatalogue catalog;

	Fixture() :
			undo([this](const AiStep &in_step_arg) { steps.push_back(in_step_arg); }),
			scene(undo, _make_hooks()),
			catalog(undo) {
		root->set_name("Field");
		scene.add_tools(catalog);
	}

	~Fixture() {
		// An entity that undo took out of the scene has no parent, so nothing else frees it.
		HashSet<ObjectID> orphans;
		for (const AiStep &step : steps) {
			for (Object *owned : step.redo_owned) {
				orphans.insert(owned->get_instance_id());
			}
			for (Object *owned : step.undo_owned) {
				orphans.insert(owned->get_instance_id());
			}
		}
		for (const ObjectID &id : orphans) {
			Entity *entity = Object::cast_to<Entity>(ObjectRegistry::get_instance(id));
			if (entity && !entity->get_parent()) {
				heap_delete(entity);
			}
		}
		heap_delete(root);
	}

	Entity *get_root() const { return root; }

	AiResult call(const String &in_name_arg, const String &in_json = "{}") {
		return catalog.call(in_name_arg, JSON::parse_string(in_json));
	}

	Entity *find(const String &in_path) const { return root->get_entity_or_null(EntityPath(in_path)); }

	void undo_last() {
		for (const AiCall &call : steps[steps.size() - 1].get_undo_calls()) {
			call.run();
		}
	}

	void redo_last() {
		for (const AiCall &call : steps[steps.size() - 1].get_redo_calls()) {
			call.run();
		}
	}
};

TEST_CASE("[Editor][AiTools] A call with a missing, mistyped or unknown argument fails before the tool runs") {
	Fixture fixture;
	CHECK(fixture.call("nothing").get_code() == "unknown_tool");
	CHECK(fixture.call("entity_get").get_code() == "bad_argument");
	CHECK(fixture.call("entity_get", "{\"path\": 5}").get_code() == "bad_argument");
	CHECK(fixture.call("entity_get", "{\"path\": \".\"}").is_error() == false);
}

TEST_CASE("[Editor][AiTools] A path that is not there lists what its parent holds") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	const AiResult missing = fixture.call("entity_get", "{\"path\": \"Lamp/Bulb\"}");
	CHECK(missing.get_code() == "not_found");
	CHECK(missing.get_message().contains("has no children"));
	const AiResult wrong = fixture.call("entity_get", "{\"path\": \"Lamps\"}");
	CHECK(wrong.get_message().contains("has Lamp"));
}

TEST_CASE("[Editor][AiTools] One edit is one undo step that undo and redo replay") {
	Fixture fixture;
	const AiResult added = fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}");
	REQUIRE_FALSE(added.is_error());
	CHECK(Dictionary(added.get_value())["path"] == "Lamp");
	REQUIRE(fixture.steps.size() == 1);
	CHECK(fixture.steps[0].label == "AI: entity_add");
	CHECK(fixture.get_root()->get_child_count() == 1);
	CHECK(fixture.find("Lamp")->get_owner() == fixture.get_root());

	fixture.undo_last();
	CHECK(fixture.get_root()->get_child_count() == 0);
	fixture.redo_last();
	CHECK(fixture.get_root()->get_child_count() == 1);
	CHECK(fixture.find("Lamp")->get_owner() == fixture.get_root());
}

TEST_CASE("[Editor][AiTools] A read makes no undo step") {
	Fixture fixture;
	CHECK_FALSE(fixture.call("scene_outline").is_error());
	CHECK_FALSE(fixture.call("classes").is_error());
	CHECK(fixture.steps.is_empty());
}

TEST_CASE("[Editor][AiTools] entity_set sets nothing when one value is wrong") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	const AiResult wrong = fixture.call("entity_set", "{\"path\": \"Lamp\", \"values\": {\"position\": [1, 2, 3], \"visible\": \"no\"}}");
	CHECK(wrong.get_code() == "bad_argument");
	CHECK(wrong.get_message().contains("visible"));
	CHECK(fixture.find("Lamp")->get("position") == Variant(Vector3()));
	CHECK(fixture.steps.size() == 1);

	const AiResult right = fixture.call("entity_set", "{\"path\": \"Lamp\", \"values\": {\"position\": [1, 2, 3]}}");
	REQUIRE_FALSE(right.is_error());
	CHECK(fixture.find("Lamp")->get("position") == Variant(Vector3(1, 2, 3)));
	fixture.undo_last();
	CHECK(fixture.find("Lamp")->get("position") == Variant(Vector3()));
}

TEST_CASE("[Editor][AiTools] A name that a sibling holds is refused") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	CHECK(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").get_code() == "bad_argument");
	CHECK(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"A/B\"}").get_code() == "bad_argument");
	CHECK(fixture.call("entity_add", "{\"class\": \"Nothing\", \"name\": \"Bulb\"}").get_code() == "bad_argument");
	CHECK(fixture.steps.size() == 1);
}

TEST_CASE("[Editor][AiTools] Rename, move and remove undo to the same scene") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Bulb\", \"parent\": \"Lamp\"}").is_error());
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Table\"}").is_error());

	REQUIRE_FALSE(fixture.call("entity_rename", "{\"path\": \"Lamp\", \"name\": \"Light\"}").is_error());
	CHECK(fixture.find("Light/Bulb") != nullptr);
	fixture.undo_last();
	CHECK(fixture.find("Lamp/Bulb") != nullptr);

	REQUIRE_FALSE(fixture.call("entity_move", "{\"path\": \"Lamp/Bulb\", \"parent\": \"Table\"}").is_error());
	CHECK(fixture.find("Table/Bulb") != nullptr);
	fixture.undo_last();
	CHECK(fixture.find("Lamp/Bulb") != nullptr);

	REQUIRE_FALSE(fixture.call("entity_remove", "{\"path\": \"Lamp\"}").is_error());
	CHECK(fixture.find("Lamp") == nullptr);
	fixture.undo_last();
	CHECK(fixture.find("Lamp/Bulb")->get_owner() == fixture.get_root());
	CHECK(fixture.find("Lamp")->get_index() == 0);
}

TEST_CASE("[Editor][AiTools] A duplicate lands after the original and is owned by the scene") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Bulb\", \"parent\": \"Lamp\"}").is_error());
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Table\"}").is_error());
	const AiResult copy = fixture.call("entity_duplicate", "{\"path\": \"Lamp\"}");
	REQUIRE_FALSE(copy.is_error());
	Entity *made = fixture.find(Dictionary(copy.get_value())["path"]);
	REQUIRE(made != nullptr);
	CHECK(made->get_index() == 1);
	CHECK(made->get_owner() == fixture.get_root());
	CHECK(made->get_child(0)->get_owner() == fixture.get_root());
}

TEST_CASE("[Editor][AiTools] The scene root cannot be removed or moved") {
	Fixture fixture;
	CHECK(fixture.call("entity_remove", "{\"path\": \".\"}").get_code() == "refused");
	CHECK(fixture.call("entity_move", "{\"path\": \".\", \"index\": 0}").get_code() == "refused");
	CHECK(fixture.steps.is_empty());
}

TEST_CASE("[Editor][AiTools] A batch is one step and a failed batch is taken back") {
	Fixture fixture;
	const AiResult done = fixture.call("batch", "{\"calls\": [{\"tool\": \"entity_add\", \"args\": {\"class\": \"Entity3D\", \"name\": \"Lamp\"}}, {\"tool\": \"entity_add\", \"args\": {\"class\": \"Entity3D\", \"name\": \"Bulb\", \"parent\": \"Lamp\"}}]}");
	REQUIRE_FALSE(done.is_error());
	CHECK(fixture.steps.size() == 1);
	CHECK(fixture.find("Lamp/Bulb") != nullptr);

	const AiResult failed = fixture.call("batch", "{\"calls\": [{\"tool\": \"entity_add\", \"args\": {\"class\": \"Entity3D\", \"name\": \"Table\"}}, {\"tool\": \"entity_add\", \"args\": {\"class\": \"Entity3D\", \"name\": \"Cup\", \"parent\": \"Nowhere\"}}]}");
	CHECK(failed.get_code() == "not_found");
	CHECK(failed.get_message().contains("Call 2 (entity_add) failed and the batch was taken back"));
	CHECK(fixture.find("Table") == nullptr);
	CHECK(fixture.steps.size() == 1);
}

TEST_CASE("[Editor][AiTools] A batch refuses a tool that undo cannot bring back") {
	Fixture fixture;
	CHECK(fixture.call("batch", "{\"calls\": [{\"tool\": \"scene_save\"}]}").get_code() == "refused");
	CHECK(fixture.call("batch", "{\"calls\": [{\"tool\": \"batch\", \"args\": {\"calls\": []}}]}").get_code() == "refused");
	CHECK(fixture.call("batch", "{\"calls\": [{\"tool\": \"nothing\"}]}").get_code() == "unknown_tool");
}

TEST_CASE("[Editor][AiTools] The call hook gets the name and the outcome and nothing else") {
	Fixture fixture;
	Vector<String> seen;
	fixture.catalog.set_on_called([&seen](const String &in_name_arg, bool in_ok_arg) { seen.push_back(in_name_arg + (in_ok_arg ? ":ok" : ":failed")); });
	fixture.call("scene_outline");
	fixture.call("entity_get", "{\"path\": \"Nowhere\"}");
	REQUIRE(seen.size() == 2);
	CHECK(seen[0] == "scene_outline:ok");
	CHECK(seen[1] == "entity_get:failed");
}

TEST_CASE("[Editor][AiTools] The schema lists the required arguments only") {
	Fixture fixture;
	const AiTool *tool = fixture.catalog.get_tool("entity_move");
	REQUIRE(tool != nullptr);
	const Dictionary schema = tool->get_schema();
	CHECK(Dictionary(schema["properties"]).size() == 4);
	CHECK(Array(schema["required"]).size() == 1);
}

TEST_CASE("[Editor][AiTools] entity_group changes a group, and undo takes back only a tool's step") {
	Fixture fixture;
	fixture.undo_name = "Move Entity";
	CHECK(fixture.call("undo").get_code() == "refused");

	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"Entity3D\", \"name\": \"Lamp\"}").is_error());
	REQUIRE_FALSE(fixture.call("entity_group", "{\"path\": \"Lamp\", \"group\": \"lights\", \"action\": \"add\"}").is_error());
	CHECK(fixture.find("Lamp")->is_in_group("lights"));
	CHECK(Array(Dictionary(fixture.call("entity_get", "{\"path\": \"Lamp\"}").get_value())["groups"]).has("lights"));
	// A batch may hold only what one undo step can take back.
	CHECK(fixture.call("batch", "{\"calls\": [{\"tool\": \"undo\"}]}").get_code() == "refused");

	REQUIRE_FALSE(fixture.call("undo").is_error());
	CHECK_FALSE(fixture.find("Lamp")->is_in_group("lights"));
}

TEST_CASE("[Editor][AiTools] A path cannot leave the project and a value cannot build an object") {
	Fixture fixture;
	CHECK(fixture.call("scene_open", "{\"scene\": \"res://../secret.oscn\"}").get_code() == "bad_argument");
	REQUIRE_FALSE(fixture.call("entity_add", "{\"class\": \"MeshInstance3D\", \"name\": \"Wall\"}").is_error());
	const AiResult built = fixture.call("entity_set", "{\"path\": \"Wall\", \"values\": {\"custom_aabb\": \"Object(Entity)\"}}");
	CHECK(built.get_code() == "bad_argument");
	const AiResult plain = fixture.call("entity_set", "{\"path\": \"Wall\", \"values\": {\"custom_aabb\": \"AABB(1, 2, 3, 4, 5, 6)\"}}");
	REQUIRE_FALSE_MESSAGE(plain.is_error(), plain.get_message());
	CHECK(fixture.find("Wall")->get("custom_aabb") == Variant(AABB(Vector3(1, 2, 3), Vector3(4, 5, 6))));
}

// Reads a property with entity_get and gives the value back with entity_set, as a client does through JSON.
static AiResult give_back(Fixture &in_fixture, const String &in_path, const String &in_property) {
	const Dictionary read = JSON::parse_string(in_fixture.call("entity_get", vformat("{\"path\": \"%s\"}", in_path)).get_text());
	Dictionary values;
	for (const Variant &entry : Array(read["properties"])) {
		const Dictionary property = entry;
		if (String(property["name"]) == in_property) {
			values[in_property] = property["value"];
		}
	}
	REQUIRE(values.size() == 1);
	Dictionary args;
	args["path"] = in_path;
	args["values"] = values;
	return in_fixture.call("entity_set", JSON::stringify(args));
}

static MeshInstance3D *add_mesh_entity(Fixture &in_fixture) {
	REQUIRE_FALSE(in_fixture.call("entity_add", "{\"class\": \"MeshInstance3D\", \"name\": \"Box\"}").is_error());
	MeshInstance3D *box = Object::cast_to<MeshInstance3D>(in_fixture.find("Box"));
	REQUIRE(box);
	return box;
}

TEST_CASE("[Stage][Editor][AiTools] A resource made in the scene is shown with its properties and can be given back") {
	Fixture fixture;
	MeshInstance3D *box = add_mesh_entity(fixture);
	const AiResult set = fixture.call("entity_set", R"json({"path": "Box", "values": {"mesh": {"class": "BoxMesh", "properties": {"size": [2, 1, 3], "material": {"class": "StandardMaterial3D", "properties": {"emission": [0, 1, 0, 1], "emission_enabled": true}}}}}})json");
	REQUIRE_MESSAGE(!set.is_error(), set.get_message());
	const Dictionary shown = Dictionary(Dictionary(set.get_value())["values"])["mesh"];
	CHECK(String(shown["class"]) == "BoxMesh");
	CHECK_FALSE(shown.has("left_out"));
	const Dictionary properties = shown["properties"];
	CHECK(properties.size() == 2);
	CHECK(Array(properties["size"])[2] == Variant(3.0));

	const Ref<BoxMesh> before = box->get_mesh();
	const AiResult again = give_back(fixture, "Box", "mesh");
	REQUIRE_MESSAGE(!again.is_error(), again.get_message());
	const Ref<BoxMesh> after = box->get_mesh();
	REQUIRE(after.is_valid());
	CHECK(after != before);
	CHECK(after->get_size() == Vector3(2, 1, 3));
	const Ref<StandardMaterial3D> material = after->get_material();
	REQUIRE(material.is_valid());
	CHECK(material->get_emission() == Color(0, 1, 0, 1));
	CHECK(material->get_feature(BaseMaterial3D::FEATURE_EMISSION));
}

TEST_CASE("[Stage][Editor][AiTools] The parameters a shader gives a material come back with it") {
	Fixture fixture;
	MeshInstance3D *box = add_mesh_entity(fixture);
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type spatial;\nuniform float amount = 1.0;\n");
	// The path stands for a shader saved in the project, and the cache answers for it.
	shader->set_path("res://test_ai_tools_wave.oshader");
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	material->set_shader_parameter("amount", 0.25);
	box->set_material_override(material);

	const AiResult again = give_back(fixture, "Box", "material_override");
	REQUIRE_MESSAGE(!again.is_error(), again.get_message());
	const Ref<ShaderMaterial> after = box->get_material_override();
	REQUIRE(after.is_valid());
	CHECK(after != material);
	CHECK(after->get_shader() == shader);
	CHECK(double(after->get_shader_parameter("amount")) == doctest::Approx(0.25));
}

TEST_CASE("[Stage][Editor][AiTools] A resource that JSON cannot hold says what is left out and is not replaced") {
	Fixture fixture;
	MeshInstance3D *box = add_mesh_entity(fixture);
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_meta("made_by", "a person");
	box->set_mesh(mesh);

	const AiResult refused = give_back(fixture, "Box", "mesh");
	CHECK(refused.get_code() == "bad_argument");
	CHECK(refused.get_message().contains("metadata/made_by"));
	CHECK(box->get_mesh() == mesh);
	CHECK(fixture.call("entity_set", R"json({"path": "Box", "values": {"mesh": {"class": "BoxMesh", "properties": {"nothing": 1}}}})json").get_code() == "bad_argument");
}

// The tools that need no scene: the project, the graph scripts and the guide. A graph script lives under a res://
// that points at a scratch folder, so the test writes no file into the source tree.
class ToolsFixture {
	AiUndo undo;
	AiProjectTools project;
	AiGraphTools graph;
	AiRenderTools render;
	// These are only listed here too, so their hooks are empty.
	AiFileTools files{ AiFileHooks() };
	AiRunTools game{ AiRunHooks() };
	AiBuildTools build{ AiBuildHooks() };
	AiReferenceTools reference{ AiReferenceHooks() };
	String old_resource_path;

	static Vector<String> _find_files(const String &in_extension) {
		Vector<String> found;
		if (in_extension == "oscn") {
			found.push_back("res://field.oscn");
		}
		if (in_extension == "ograph") {
			found.push_back("res://sample.ograph");
		}
		return found;
	}

	AiProjectHooks _make_project_hooks() {
		AiProjectHooks hooks;
		hooks.get_open_scene = []() { return String("res://field.oscn"); };
		hooks.find_files = _find_files;
		hooks.get_engine_version = []() { return String("9.9.9"); };
		hooks.save_settings = [this]() {
			saves++;
			return OK;
		};
		return hooks;
	}

	AiGraphHooks _make_graph_hooks() {
		AiGraphHooks hooks;
		hooks.find_graphs = []() { return _find_files("ograph"); };
		hooks.on_written = [this](const String &in_path) { written.push_back(in_path); };
		return hooks;
	}

	// The render tool is only listed here. Its own tests run it over a fake engine.
	static AiRenderHooks _make_render_hooks() {
		AiRenderHooks hooks;
		hooks.get_open_scene = []() { return String("res://field.oscn"); };
		hooks.find_scenes = []() { return _find_files("oscn"); };
		hooks.has_edits = []() { return false; };
		hooks.save_scene = []() { return OK; };
		hooks.get_project_folder = []() { return String(); };
		hooks.run_engine = [](const Vector<String> &, int) { return AiEngineRun(); };
		return hooks;
	}

public:
	int saves = 0;
	Vector<String> written;
	AiCatalogue catalog;

	ToolsFixture() :
			undo([](const AiStep &) {}),
			project(_make_project_hooks()),
			graph(_make_graph_hooks()),
			render(_make_render_hooks()),
			catalog(undo) {
		project.add_tools(catalog);
		graph.add_tools(catalog);
		render.add_tools(catalog);
		files.add_tools(catalog);
		game.add_tools(catalog);
		build.add_tools(catalog);
		reference.add_tools(catalog);
		AiGuide::add_tools(catalog);
		const String scratch = TestUtils::get_temp_path("ai_graphs");
		DirAccess::make_dir_recursive_absolute(scratch);
		old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
		TestProjectSettingsInternalsAccessor::resource_path() = scratch;
	}

	~ToolsFixture() {
		TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
	}

	AiResult call(const String &in_name_arg, const String &in_json = "{}") {
		return catalog.call(in_name_arg, JSON::parse_string(in_json));
	}
};

// The editor does not link the graph script module, so a build without it has nothing to test here.
static bool has_graph_scripts() {
	if (ClassRegistry::can_instantiate("GraphScript")) {
		return true;
	}
	MESSAGE("The graph script module is not built, so this check does nothing.");
	return false;
}

TEST_CASE("[Editor][AiTools] project_info names the scenes, graph scripts and engine version the hooks give") {
	ToolsFixture fixture;
	const AiResult info = fixture.call("project_info");
	REQUIRE_FALSE(info.is_error());
	const Dictionary shown = info.get_value();
	CHECK(Array(shown["scenes"]).size() == 1);
	CHECK(Array(shown["graph_scripts"])[0] == "res://sample.ograph");
	CHECK(shown["open_scene"] == "res://field.oscn");
	CHECK(shown["engine_version"] == "9.9.9");
}

TEST_CASE("[Editor][AiTools] project_settings sets a setting, writes the file and resets it") {
	ToolsFixture fixture;
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const Variant before = settings->get_setting("application/config/name");

	const AiResult set = fixture.call("project_settings", "{\"action\": \"set\", \"name\": \"application/config/name\", \"value\": \"Ember\"}");
	REQUIRE_FALSE(set.is_error());
	CHECK(settings->get_setting("application/config/name") == "Ember");
	CHECK(fixture.saves == 1);

	const AiResult reset = fixture.call("project_settings", "{\"action\": \"reset\", \"name\": \"application/config/name\"}");
	REQUIRE_FALSE(reset.is_error());
	CHECK(fixture.saves == 2);
	CHECK(settings->get_setting("application/config/name") != "Ember");
	settings->set_setting("application/config/name", before);
}

TEST_CASE("[Editor][AiTools] A number given as text is read as a number") {
	ToolsFixture fixture;
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const Variant before = settings->get_setting("display/window/size/viewport_width");

	const AiResult set = fixture.call("project_settings", "{\"action\": \"set\", \"name\": \"display/window/size/viewport_width\", \"value\": \"1280\"}");
	REQUIRE_FALSE(set.is_error());
	CHECK(int(settings->get_setting("display/window/size/viewport_width")) == 1280);
	settings->set_setting("display/window/size/viewport_width", before);

	const AiResult wrong = fixture.call("project_settings", "{\"action\": \"set\", \"name\": \"display/window/size/viewport_width\", \"value\": \"wide\"}");
	CHECK(wrong.get_code() == "bad_argument");
}

TEST_CASE("[Editor][AiTools] A setting that holds a key is in no answer") {
	ToolsFixture fixture;
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set_setting("ai/key_test", "not-for-a-reply");
	settings->set_custom_property_info(PropertyInfo(Variant::STRING, "ai/key_test", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR));

	const AiResult found = fixture.call("project_settings", "{\"action\": \"list\", \"filter\": \"key_test\"}");
	REQUIRE_FALSE(found.is_error());
	CHECK(int(Dictionary(found.get_value())["total"]) == 0);
	CHECK(fixture.call("project_settings", "{\"action\": \"get\", \"name\": \"ai/key_test\"}").get_code() == "not_found");
	CHECK(fixture.call("project_settings", "{\"action\": \"set\", \"name\": \"ai/key_test\", \"value\": \"x\"}").get_code() == "not_found");
	settings->set_setting("ai/key_test", Variant());
}

TEST_CASE("[Editor][AiTools] The guide lists its topics and reads one") {
	ToolsFixture fixture;
	const AiResult index = fixture.call("guide");
	REQUIRE_FALSE(index.is_error());
	const Array topics = Dictionary(index.get_value())["topics"];
	CHECK(topics.size() == AiGuide::get_topics().size());
	for (const Variant &topic : topics) {
		const AiResult read = fixture.call("guide", vformat("{\"topic\": \"%s\"}", String(topic)));
		REQUIRE_FALSE(read.is_error());
		CHECK_FALSE(String(Dictionary(read.get_value())["text"]).is_empty());
	}
	const AiResult unknown = fixture.call("guide", "{\"topic\": \"cooking\"}");
	CHECK(unknown.get_code() == "bad_argument");
	CHECK(unknown.get_message().contains("workflow"));
}

TEST_CASE("[Editor][AiTools] The classes topic lists the classes entity_add can create") {
	CHECK(AiGuide::get_topic_text("classes").contains("Entity3D"));
	CHECK(AiSceneTools::get_addable_classes().has("Entity2D"));
}

// A tool the guide names must exist, or an assistant is told to call something that is not there.
TEST_CASE("[Editor][AiTools] Every tool the guide names is in the catalog") {
	if (!has_graph_scripts()) {
		return;
	}
	Fixture scene;
	ToolsFixture tools;
	const Vector<String> prefixes = String("scene_ entity_ signal_ graph_ project_ render_ file_ resource_ game_ tests_ export_ input_map autoload class_reference undo").split(" ");
	for (const String &topic : AiGuide::get_topics()) {
		const Vector<String> pieces = AiGuide::get_topic_text(topic).split("`");
		// Odd pieces sit between two backticks.
		for (int i = 1; i < pieces.size(); i += 2) {
			bool is_tool_name = pieces[i] == "batch" || pieces[i] == "guide" || pieces[i] == "classes";
			for (const String &prefix : prefixes) {
				is_tool_name = is_tool_name || (pieces[i].begins_with(prefix) && !pieces[i].contains(" ") && !pieces[i].contains("/"));
			}
			if (is_tool_name) {
				CAPTURE(pieces[i]);
				CHECK((scene.catalog.has_tool(pieces[i]) || tools.catalog.has_tool(pieces[i])));
			}
		}
	}
}

TEST_CASE("[Editor][AiTools] The type names cover every Variant type and are found with the case ignored") {
	CHECK(AiGraphShapes::list_type_names().size() == Variant::VARIANT_MAX);
	CHECK(AiGraphShapes::find_type("float") == Variant::FLOAT);
	CHECK(AiGraphShapes::find_type("VECTOR3") == Variant::VECTOR3);
	CHECK(AiGraphShapes::find_type("Banana") == -1);
	CHECK(AiGraphShapes::get_type_name(Variant::STRING) == "String");
	CHECK(AiGraphShapes::get_type_name(500) == "Type 500");
}

TEST_CASE("[Editor][AiTools] A graph script is written, edited, wired and saved") {
	if (!has_graph_scripts()) {
		return;
	}
	ToolsFixture fixture;
	const String path = "res://ai_made.ograph";
	const String named = vformat("\"path\": \"%s\"", path);
	REQUIRE_FALSE(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());
	CHECK(fixture.written.size() == 1);
	CHECK(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).get_code() == "refused");

	REQUIRE_FALSE(fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named)).is_error());
	const AiResult added = fixture.call("graph_step", vformat("{%s, \"action\": \"add\", \"kind\": \"branch\", \"x\": 300, \"y\": 40}", named));
	REQUIRE_FALSE(added.is_error());
	const Dictionary step = Dictionary(added.get_value())["step"];
	CHECK(step["kind"] == "branch");
	CHECK(Array(step["outputs"]).size() > 0);

	const AiResult read = fixture.call("graph_read", vformat("{%s, \"function\": \"run\"}", named));
	REQUIRE_FALSE(read.is_error());
	const Dictionary function = Dictionary(read.get_value())["function"];
	CHECK(Array(function["steps"]).size() == 1);

	CHECK_FALSE(fixture.call("graph_check", vformat("{%s}", named)).is_error());
	CHECK_FALSE(fixture.call("graph_save", vformat("{%s}", named)).is_error());
	CHECK(fixture.written.size() == 2);
}

TEST_CASE("[Editor][AiTools] A function named after an engine callback starts with the arguments the engine passes") {
	if (!has_graph_scripts()) {
		return;
	}
	ToolsFixture fixture;
	const String named = "\"path\": \"res://callbacks.ograph\"";
	REQUIRE_FALSE(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());

	const AiResult added = fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"_frame\"}", named));
	REQUIRE_FALSE(added.is_error());
	CHECK(Dictionary(added.get_value()).has("entry"));
	const Dictionary read = fixture.call("graph_read", vformat("{%s, \"function\": \"_frame\"}", named)).get_value();
	const Array steps = Dictionary(read["function"])["steps"];
	REQUIRE(steps.size() == 1);
	const Array outputs = Dictionary(steps[0])["outputs"];
	CHECK(JSON::stringify(outputs).contains("\"delta\""));

	const AiResult plain = fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named));
	REQUIRE_FALSE(plain.is_error());
	CHECK_FALSE(Dictionary(plain.get_value()).has("entry"));
}

TEST_CASE("[Editor][AiTools] Plain text for a parameter picked by name is quoted") {
	if (!has_graph_scripts()) {
		return;
	}
	ToolsFixture fixture;
	const String named = "\"path\": \"res://names.ograph\"";
	REQUIRE_FALSE(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());
	REQUIRE_FALSE(fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named)).is_error());
	REQUIRE_FALSE(fixture.call("input_map", "{\"action\": \"set\", \"name\": \"test_jump\", \"events\": [{\"key\": \"Space\"}]}").is_error());

	const AiResult added = fixture.call("graph_step", vformat("{%s, \"action\": \"add\", \"kind\": \"input_action\", \"parameters\": {\"action\": \"test_jump\"}}", named));
	REQUIRE_FALSE(added.is_error());
	const Dictionary step = Dictionary(added.get_value())["step"];
	CHECK(String(Dictionary(step["parameters"])["action"]) == "\"test_jump\"");
	CHECK_FALSE(fixture.call("input_map", "{\"action\": \"remove\", \"name\": \"test_jump\"}").is_error());
}

// A script with one function to add steps to, and the parameters a new step ends up with.
class StepFixture {
	String named;

public:
	ToolsFixture tools;

	explicit StepFixture(const String &in_file) :
			named(vformat("\"path\": \"res://%s.ograph\"", in_file)) {
		REQUIRE_FALSE(tools.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());
		REQUIRE_FALSE(tools.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named)).is_error());
	}

	AiResult call(const String &in_tool, const String &in_rest) {
		return tools.call(in_tool, vformat("{%s, %s}", named, in_rest));
	}

	Dictionary add(const String &in_kind, const String &in_parameters) {
		const AiResult added = call("graph_step", vformat("\"action\": \"add\", \"kind\": \"%s\", \"parameters\": %s", in_kind, in_parameters));
		CAPTURE(in_parameters);
		REQUIRE_MESSAGE(!added.is_error(), added.get_message());
		return Dictionary(Dictionary(added.get_value())["step"])["parameters"];
	}
};

TEST_CASE("[Editor][AiTools] A step from graph_steps_find is added with its parameters as they are") {
	if (!has_graph_scripts()) {
		return;
	}
	StepFixture fixture("found_steps");
	const Array found = Dictionary(fixture.call("graph_steps_find", "\"text\": \"is action pressed\"").get_value())["steps"];
	REQUIRE_FALSE(found.is_empty());
	const Dictionary entry = found[0];
	const Dictionary given = entry["parameters"];
	CHECK(String(given["class"]) == "&\"Input\"");
	const Dictionary kept = fixture.add(entry["kind"], JSON::stringify(given));
	CHECK(kept == given);
}

TEST_CASE("[Editor][AiTools] Plain text is taken where a parameter can hold text") {
	if (!has_graph_scripts()) {
		return;
	}
	StepFixture fixture("plain_text");
	CHECK(String(fixture.add("print", R"json({"text": "hello"})json")["text"]) == "\"hello\"");
	CHECK(String(fixture.add("print", R"json({"text": "5 lives (left)"})json")["text"]) == "\"5 lives (left)\"");
	CHECK(String(fixture.add("print", R"json({"text": ""})json")["text"]) == "\"\"");
	CHECK(String(fixture.add("print", R"json({"text": "\"hello\""})json")["text"]) == "\"hello\"");
	CHECK(String(fixture.add("print", R"json({"text": "Vector2(1, 2)"})json")["text"]) == "Vector2(1, 2)");
	CHECK(String(fixture.add("print", R"json({"text": 5})json")["text"]) == "5");
	CHECK(String(fixture.add("input_action", R"json({"action": "ui_accept", "state": "just_pressed"})json")["state"]) == "\"just_pressed\"");
	// The argument comes first here, and the step has that input only once it has its class and method.
	const Dictionary pressed = fixture.add("query_method", R"json({"argument_0": "jump", "class": "Input", "method": "is_action_pressed"})json");
	CHECK(String(pressed["argument_0"]) == "\"jump\"");
	CHECK(String(fixture.add("query_method", R"json({"argument_0": "&\"jump\"", "class": "Input", "method": "is_action_pressed"})json")["argument_0"]) == "&\"jump\"");
}

TEST_CASE("[Editor][AiTools] Text is refused where a parameter holds another kind of value") {
	if (!has_graph_scripts()) {
		return;
	}
	StepFixture fixture("no_text");
	CHECK(fixture.call("graph_step", R"json("action": "add", "kind": "wait", "parameters": {"seconds": "soon"})json").is_error());
	CHECK(fixture.call("graph_step", R"json("action": "add", "kind": "entry", "parameters": {"arguments": "[{"})json").is_error());
}

TEST_CASE("[Editor][AiTools] An edit that asks to save tells the hook, and one that does not stays in memory") {
	if (!has_graph_scripts()) {
		return;
	}
	ToolsFixture fixture;
	const String named = "\"path\": \"res://saved_edit.ograph\"";
	REQUIRE_FALSE(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());
	REQUIRE(fixture.written.size() == 1);

	REQUIRE_FALSE(fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named)).is_error());
	CHECK(fixture.written.size() == 1);

	REQUIRE_FALSE(fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"stop\", \"save\": true}", named)).is_error());
	CHECK(fixture.written.size() == 2);

	// A refused edit writes nothing, even when it asked to.
	CHECK(fixture.call("graph_step", vformat("{%s, \"action\": \"add\", \"kind\": \"no_such_step\", \"save\": true}", named)).is_error());
	CHECK(fixture.written.size() == 2);
}

TEST_CASE("[Editor][AiTools] An edit the engine refuses leaves the graph script as it was") {
	if (!has_graph_scripts()) {
		return;
	}
	ToolsFixture fixture;
	const String named = "\"path\": \"res://refused.ograph\"";
	REQUIRE_FALSE(fixture.call("graph_create", vformat("{%s, \"base_type\": \"Entity3D\"}", named)).is_error());
	REQUIRE_FALSE(fixture.call("graph_function", vformat("{%s, \"action\": \"add\", \"name\": \"run\"}", named)).is_error());
	REQUIRE_FALSE(fixture.call("graph_step", vformat("{%s, \"action\": \"add\", \"kind\": \"entry\"}", named)).is_error());

	const AiResult refused = fixture.call("graph_step", vformat("{%s, \"action\": \"add\", \"kind\": \"no_such_step\"}", named));
	CHECK(refused.is_error());
	const Dictionary function = Dictionary(Dictionary(fixture.call("graph_read", vformat("{%s, \"function\": \"run\"}", named)).get_value())["function"]);
	CHECK(Array(function["steps"]).size() == 1);
}

TEST_CASE("[Editor][AiTools] input_map sets, lists and removes an action") {
	ToolsFixture fixture;
	const AiResult set = fixture.call("input_map", "{\"action\": \"set\", \"name\": \"test_jump\", \"events\": [{\"key\": \"Space\"}, {\"joy_axis\": 1, \"value\": -1}]}");
	REQUIRE_FALSE(set.is_error());
	CHECK(fixture.saves == 1);
	const Array actions = Dictionary(fixture.call("input_map", "{\"action\": \"list\"}").get_value())["actions"];
	CHECK(JSON::stringify(actions).contains("test_jump"));
	CHECK(JSON::stringify(actions).contains("Space"));

	CHECK(fixture.call("input_map", "{\"action\": \"set\", \"name\": \"test_bad\", \"events\": [{\"key\": \"NoSuchKey\"}]}").get_code() == "bad_argument");
	CHECK(fixture.call("input_map", "{\"action\": \"remove\", \"name\": \"ui_accept\"}").get_code() == "refused");
	REQUIRE_FALSE(fixture.call("input_map", "{\"action\": \"remove\", \"name\": \"test_jump\"}").is_error());
	CHECK_FALSE(ProjectSettings::get_singleton()->has_setting("input/test_jump"));
}

TEST_CASE("[Editor][AiTools] autoload takes a file of the project under a name that is free") {
	ToolsFixture fixture;
	CHECK(fixture.call("autoload", "{\"action\": \"set\", \"name\": \"Entity\", \"path\": \"res://field.oscn\"}").get_code() == "bad_argument");
	CHECK(fixture.call("autoload", "{\"action\": \"set\", \"name\": \"TestMusic\", \"path\": \"res://nope.oscn\"}").get_code() == "not_found");
	REQUIRE_FALSE(fixture.call("autoload", "{\"action\": \"set\", \"name\": \"TestMusic\", \"path\": \"res://field.oscn\"}").is_error());
	CHECK(String(ProjectSettings::get_singleton()->get_setting("globals/TestMusic")) == "*res://field.oscn");
	CHECK(JSON::stringify(fixture.call("project_info").get_value()).contains("TestMusic"));
	REQUIRE_FALSE(fixture.call("autoload", "{\"action\": \"remove\", \"name\": \"TestMusic\"}").is_error());
	CHECK_FALSE(ProjectSettings::get_singleton()->has_setting("globals/TestMusic"));
	CHECK_FALSE(JSON::stringify(fixture.call("project_info").get_value()).contains("TestMusic"));
}

TEST_CASE("[Editor][AiTools] A graph path outside res:// or without the extension is refused") {
	ToolsFixture fixture;
	CHECK(fixture.call("graph_read", "{\"path\": \"/etc/passwd\"}").get_code() == "bad_argument");
	CHECK(fixture.call("graph_read", "{\"path\": \"res://notes.txt\"}").get_code() == "bad_argument");
	CHECK(fixture.call("graph_read", "{\"path\": \"res://missing.ograph\"}").get_code() == "not_found");
}

} // namespace TestAiTools

#endif // TOOLS_ENABLED
