/**************************************************************************/
/*  test_editor_project_template.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_template)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/project_manager/project_template.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
#include "tests/test_utils.h"

namespace TestEditorProjectTemplate {

static int count_class(const Entity *in_node_arg, const StringName &in_class) {
	int total = in_node_arg->is_class(in_class) ? 1 : 0;
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		total += count_class(in_node_arg->get_child(i), in_class);
	}
	return total;
}

// A scene written by a template, loaded back from its folder.
struct Written {
	String dir = TestUtils::get_temp_path("project_template");
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	ProjectSettings::CustomMap settings;
	Entity *scene = nullptr;

	explicit Written(const String &in_id_arg) {
		// Saving an area reads the audio buses, and these tests start no audio.
		if (AudioSystem::get_singleton() == nullptr) {
			AudioDriverManager::initialize(AudioDriverManager::get_driver_count() - 1);
			AudioSystem *audio = heap_new(AudioSystem);
			audio->init();
		}
		DirAccess::make_dir_recursive_absolute(dir);
		REQUIRE(ProjectTemplates::apply(in_id_arg, dir, settings) == OK);
		TestProjectSettingsInternalsAccessor::resource_path() = dir;
		Ref<Prefab> prefab = ResourceLoader::load(dir.path_join("main.oscn"), "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		REQUIRE(prefab.is_valid());
		scene = prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED);
		REQUIRE(scene != nullptr);
	}

	~Written() {
		heap_delete(scene);
		free_sounds();
		DirAccess::remove_absolute(dir.path_join("main.oscn"));
		TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
	}

	// A deleted player leaves its sound to the mixer thread. It fades out there, and
	// later updates free it. Leaving sooner would leak every sound still playing.
	static void free_sounds() {
		for (int i = 0; i < 50; i++) {
			OS::get_singleton()->delay_usec(4000);
			AudioSystem::get_singleton()->update();
		}
	}
};

TEST_CASE("[Editor][ProjectTemplate] The picker lists each template once, with a title and a blurb") {
	CHECK(ProjectTemplates::get_count() >= 5);
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const ProjectTemplates::Entry &entry = ProjectTemplates::get_entry(i);
		CHECK(String(entry.title).length() > 0);
		CHECK(String(entry.blurb).length() > 0);
		CHECK(ProjectTemplates::find_index(entry.id) == i);
	}
	CHECK(ProjectTemplates::find_index("nothing") == -1);
}

TEST_CASE("[Editor][ProjectTemplate] Every template built here saves a scene that loads, and names it the main scene") {
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		if (ProjectTemplates::is_download(ProjectTemplates::get_entry(i).id)) {
			continue;
		}
		Written written(ProjectTemplates::get_entry(i).id);
		CHECK(written.scene->get_child_count() > 0);
		CHECK(String(written.settings["application/run/main_scene"]) == "res://main.oscn");
	}
}

TEST_CASE("[Editor][ProjectTemplate] Empty 3D and Empty 2D hold a root and a camera") {
	{
		Written flat("empty_2d");
		CHECK(flat.scene->is_class("Entity2D"));
		CHECK(count_class(flat.scene, "Camera2D") == 1);
	}
	{
		Written deep("empty_3d");
		CHECK(deep.scene->is_class("Entity3D"));
		CHECK(count_class(deep.scene, "Camera3D") == 1);
	}
}

TEST_CASE("[Editor][ProjectTemplate] Third person holds a body, a boom, a camera and a controller, and reads the movement actions") {
	Written written("third_person");
	CHECK(count_class(written.scene, "CharacterBody3D") == 1);
	CHECK(count_class(written.scene, "CameraBoom3D") == 1);
	CHECK(count_class(written.scene, "ThirdPersonController3D") == 1);
	CHECK(count_class(written.scene, "DeviceSampler") == 1);
	CHECK(count_class(written.scene, "StaticBody3D") >= 2);

	for (const char *action : { "move_forward", "move_back", "move_left", "move_right", "jump", "sprint", "crouch" }) {
		CHECK(written.settings.has(String("input/") + action));
	}
}

TEST_CASE("[Editor][ProjectTemplate] First person holds a body, a camera on it and a controller aimed at that camera") {
	Written written("first_person");
	CHECK(count_class(written.scene, "CharacterBody3D") == 1);
	CHECK(count_class(written.scene, "FirstPersonController3D") == 1);
	CHECK(count_class(written.scene, "DeviceSampler") == 1);
	CHECK(count_class(written.scene, "Camera3D") == 1);
	CHECK(written.settings.has("input/move_forward"));
}

TEST_CASE("[Editor][ProjectTemplate] Each starter kit points at its own repository") {
	static const char *const ids[] = { "block_wilds", "drone_yard", "drone_yard_touch", "quay_clash", "apex_garage", "turndown", "stormy_woods", "foggy_lake", "ruined_city", "abandoned_dome" };
	static const char *const repos[] = { "block-wilds", "drone-yard", "drone-yard-touch", "quay-clash", "apex-garage", "turndown", "stormy-woods", "foggy-lake", "ruined-city", "abandoned-dome" };
	for (int i = 0; i < 10; i++) {
		CHECK(ProjectTemplates::is_download(ids[i]));
		CHECK(String(ProjectTemplates::get_entry(ProjectTemplates::find_index(ids[i])).repo) == repos[i]);
		CHECK(ProjectTemplates::get_download_url(ids[i]) == vformat("https://github.com/ChxisB/%s/releases/latest/download/%s.zip", repos[i], repos[i]));
	}
}

TEST_CASE("[Editor][ProjectTemplate] A template built here has no download") {
	for (const char *id : { "empty_3d", "empty_2d", "third_person", "first_person", "interface_app", "lantern_cove", "nothing" }) {
		CHECK_FALSE(ProjectTemplates::is_download(id));
		CHECK(ProjectTemplates::get_download_url(id).is_empty());
	}
}

TEST_CASE("[Editor][ProjectTemplate] A starter kit has no scene to write, so applying it refuses and writes nothing") {
	ProjectSettings::CustomMap settings;
	MUTE_ERROR_PRINTING;
	CHECK(ProjectTemplates::apply("drone_yard", TestUtils::get_temp_path("kit_apply"), settings) == ERR_UNAVAILABLE);
	UNMUTE_ERROR_PRINTING;
	CHECK(settings.is_empty());
}

TEST_CASE("[Editor][ProjectTemplate] An unknown id writes nothing") {
	ProjectSettings::CustomMap settings;
	MUTE_ERROR_PRINTING;
	CHECK(ProjectTemplates::apply("nothing", TestUtils::get_temp_path("none"), settings) == ERR_DOES_NOT_EXIST);
	UNMUTE_ERROR_PRINTING;
	CHECK(settings.is_empty());
}

} // namespace TestEditorProjectTemplate

#endif // TOOLS_ENABLED
