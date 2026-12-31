/**************************************************************************/
/*  test_editor_new_project.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_new_project)

#ifdef TOOLS_ENABLED

#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/editor_string_names.h"
#include "editor/project_manager/new_project_page.h"
#include "editor/project_manager/project_form.h"
#include "editor/project_manager/project_stepper.h"
#include "editor/project_manager/project_template.h"
#include "editor/project_manager/project_template_card.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/http_request.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"
#include "tests/signal_watcher.h"
#include "tests/test_utils.h"

#include "modules/zip/zip_packer.h"

class TestProjectFormAccessor {
public:
	static void show_step(ProjectForm *in_form, int in_step_arg) { in_form->_show_step(in_step_arg); }
	static VBoxContainer *template_page(ProjectForm *in_form) { return in_form->template_container; }
	static ProjectTemplateCard *template_card(ProjectForm *in_form, int in_index) { return in_form->template_cards[in_index]; }
	static void set_path_invalid(ProjectForm *in_form, bool in_invalid) { _set(in_form, ProjectForm::INVALID_STATE_FLAG_PATH_INPUT, in_invalid); }
	static void set_renderer_invalid(ProjectForm *in_form, bool in_invalid) { _set(in_form, ProjectForm::INVALID_STATE_FLAG_RENDERER_SELECT, in_invalid); }
	static bool is_template_visible(ProjectForm *in_form) { return in_form->template_container->is_visible(); }
	static bool is_renderer_visible(ProjectForm *in_form) { return in_form->renderer_container->is_visible(); }
	static void choose_template(ProjectForm *in_form, int in_index) { in_form->template_cards[in_index]->get_button()->set_pressed(true); }
	static bool is_summary_visible(ProjectForm *in_form) { return in_form->summary_container->is_visible(); }
	static bool is_path_visible(ProjectForm *in_form) { return in_form->project_path_container->is_visible(); }
	static String summary_value(ProjectForm *in_form, int in_row_arg) { return in_form->summary_values[in_row_arg]->get_text(); }
	static void set_name(ProjectForm *in_form, const String &in_name_arg) { in_form->project_name->set_text(in_name_arg); }
	static void set_path(ProjectForm *in_form, const String &in_path) { in_form->project_path->set_text(in_path); }
	static bool is_message_visible(ProjectForm *in_form) { return in_form->msg->is_visible(); }
	static void validate(ProjectForm *in_form) { in_form->_validate_path(); }
	static String kit_zip(ProjectForm *in_form, const String &in_id_arg) { return in_form->_get_kit_zip(in_id_arg); }
	static void finish_download(ProjectForm *in_form, int in_result, int in_code) {
		in_form->kit_request->emit_signal("request_completed", in_result, in_code, PackedStringArray(), PackedByteArray());
	}
	static String kit_ready(ProjectForm *in_form) { return in_form->kit_ready_id; }
	static bool is_downloading(ProjectForm *in_form) { return in_form->_is_downloading(); }
	static bool is_download_asked(ProjectForm *in_form) { return in_form->download_confirmation != nullptr && in_form->download_confirmation->is_visible(); }
	static void agree_to_download(ProjectForm *in_form) { in_form->download_confirmation->get_ok_button()->emit_signal(SCENE_NAME(pressed)); }

private:
	static void _set(ProjectForm *in_form, ProjectForm::InvalidStateFlag p_flag, bool in_on) {
		if (in_on) {
			in_form->invalid_state_flags.set_flag(p_flag);
		} else {
			in_form->invalid_state_flags.clear_flag(p_flag);
		}
		in_form->emit_signal(CACHED_NAME("changed"));
	}
};

class TestNewProjectPageAccessor {
public:
	static Button *left_button(NewProjectPage *in_page) { return in_page->left_button; }
	static Button *next_button(NewProjectPage *in_page) { return in_page->next_button; }
	static Label *heading(NewProjectPage *in_page) { return in_page->heading; }
	static PanelContainer *form_card(NewProjectPage *in_page) { return in_page->form_card; }
	static ProjectStepper *stepper(NewProjectPage *in_page) { return in_page->stepper; }
	static ScrollContainer *scroll(NewProjectPage *in_page) { return in_page->scroll; }
	static MarginContainer *content(NewProjectPage *in_page) { return in_page->content; }
	static MarginContainer *footer_bar(NewProjectPage *in_page) { return in_page->footer_bar; }
	static void press_left(NewProjectPage *in_page) { in_page->_left_pressed(); }
	static void press_next(NewProjectPage *in_page) { in_page->_next_pressed(); }
};

namespace TestEditorNewProject {

static const char *const palette_names[] = { "Ember", "Graphite", "Orchid", "Tide" };

TEST_CASE("[Editor][NewProject] A step is done before the current one, current at it and todo after it") {
	CHECK(ProjectStepper::get_state_of(0, 1) == ProjectStepper::STATE_DONE);
	CHECK(ProjectStepper::get_state_of(1, 1) == ProjectStepper::STATE_CURRENT);
	CHECK(ProjectStepper::get_state_of(2, 1) == ProjectStepper::STATE_TODO);
}

TEST_CASE("[Editor][NewProject] The stepper keeps its current step inside the steps") {
	PackedStringArray names;
	names.push_back("Details");
	names.push_back("Renderer");
	names.push_back("Create");
	ProjectStepper *stepper = heap_new(ProjectStepper(names));

	CHECK(stepper->get_current() == 0);
	stepper->set_current(2);
	CHECK(stepper->get_state(1) == ProjectStepper::STATE_DONE);
	CHECK(stepper->get_state(2) == ProjectStepper::STATE_CURRENT);
	stepper->set_current(9);
	CHECK(stepper->get_current() == 2);
	stepper->set_current(-4);
	CHECK(stepper->get_current() == 0);

	heap_delete(stepper);
}

// The form stays out of the stage here, because entering it needs the editor's theme.
TEST_CASE("[Editor][NewProject] A new project goes through template, details, renderer and create") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_TEMPLATE);

	CHECK(form->get_step() == ProjectForm::STEP_TEMPLATE);
	CHECK(TestProjectFormAccessor::is_template_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_path_visible(form));

	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK_FALSE(TestProjectFormAccessor::is_template_visible(form));
	CHECK(TestProjectFormAccessor::is_path_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_renderer_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_summary_visible(form));

	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);
	CHECK(TestProjectFormAccessor::is_renderer_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_path_visible(form));

	TestProjectFormAccessor::set_name(form, "Harbour Lights");
	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_CREATE);
	CHECK(TestProjectFormAccessor::is_summary_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_renderer_visible(form));
	CHECK(TestProjectFormAccessor::summary_value(form, 1) == "Harbour Lights");

	form->back();
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);
	form->back();
	form->back();
	CHECK(form->get_step() == ProjectForm::STEP_TEMPLATE);
	form->back();
	CHECK(form->get_step() == ProjectForm::STEP_TEMPLATE);

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] The chosen template is the one the summary and the project use") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	CHECK_MESSAGE(form->get_template_id() == ProjectTemplates::get_entry(0).id, "The first card is chosen before anything is clicked.");

	const int last = ProjectTemplates::get_count() - 1;
	TestProjectFormAccessor::choose_template(form, last);
	CHECK(form->get_template_id() == ProjectTemplates::get_entry(last).id);
	CHECK_MESSAGE(String(ProjectTemplates::get_entry(0).id) != form->get_template_id(), "Choosing one card lets go of the other.");

	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);
	CHECK(TestProjectFormAccessor::summary_value(form, 0) == String(ProjectTemplates::get_entry(last).title));

	form->prepare();
	CHECK_MESSAGE(form->get_template_id() == ProjectTemplates::get_entry(0).id, "A new page starts on the first card again.");
	CHECK(form->get_step() == ProjectForm::STEP_TEMPLATE);

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] A template can be chosen by its id") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	const String first = ProjectTemplates::get_entry(0).id;

	form->choose_template(ProjectTemplates::SAMPLE_ID);
	CHECK(form->get_template_id() == ProjectTemplates::SAMPLE_ID);

	form->choose_template("no_such_template");
	CHECK_MESSAGE(form->get_template_id() == ProjectTemplates::SAMPLE_ID, "An id that names no card leaves the choice as it was.");
	CHECK(form->get_template_id() != first);

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] The page opens on the template it is given") {
	NewProjectPage *page = heap_new(NewProjectPage);

	page->open();
	CHECK_MESSAGE(page->get_form()->get_template_id() == ProjectTemplates::get_entry(0).id, "With no id the first card is chosen.");

	page->open(ProjectTemplates::SAMPLE_ID);
	CHECK(page->get_form()->get_template_id() == ProjectTemplates::SAMPLE_ID);
	CHECK(page->get_form()->get_step() == ProjectForm::STEP_TEMPLATE);

	page->open();
	CHECK_MESSAGE(page->get_form()->get_template_id() == ProjectTemplates::get_entry(0).id, "The next visit does not keep the last choice.");

	heap_delete(page);
}

TEST_CASE("[Editor][NewProject] A step is held up only by its own checks") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_TEMPLATE);

	TestProjectFormAccessor::set_path_invalid(form, true);
	TestProjectFormAccessor::set_renderer_invalid(form, true);
	CHECK_MESSAGE(form->is_ready(), "Neither check stops the template step.");
	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK_MESSAGE(!form->is_ready(), "A bad path stops the details step.");
	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);

	TestProjectFormAccessor::set_path_invalid(form, false);
	CHECK_MESSAGE(form->is_ready(), "A bad renderer does not stop the details step.");
	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);
	CHECK_MESSAGE(!form->is_ready(), "A bad renderer stops the renderer step.");
	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);

	form->back();
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] A project that cannot be written goes back to the page that shows why") {
	// A folder cannot be made below a file, so the last step fails on any machine.
	const String blocker = TestUtils::get_temp_path("new_project_blocker");
	Ref<FileAccess> file = FileAccess::open(blocker, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file.unref();

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::set_path(form, blocker.path_join("project"));
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);
	CHECK_FALSE(TestProjectFormAccessor::is_message_visible(form));

	form->next();
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK(TestProjectFormAccessor::is_message_visible(form));
	CHECK_FALSE(form->is_ready());

	heap_delete(form);
	DirAccess::remove_file_or_error(blocker);
}

TEST_CASE("[Editor][NewProject] Enter does nothing while a check of the page fails") {
	const String blocker = TestUtils::get_temp_path("new_project_enter");
	Ref<FileAccess> file = FileAccess::open(blocker, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file.unref();

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::set_path(form, blocker.path_join("project"));
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);
	TestProjectFormAccessor::set_path_invalid(form, true);

	form->next();
	CHECK_MESSAGE(form->get_step() == ProjectForm::STEP_CREATE, "A create that was tried would have failed and gone back.");

	heap_delete(form);
	DirAccess::remove_file_or_error(blocker);
}

TEST_CASE("[Editor][NewProject] A folder that already holds a main.oscn is refused") {
	const String dir = TestUtils::get_temp_path("new_project_clash");
	REQUIRE(DirAccess::make_dir_recursive_absolute(dir) == OK);
	const String scene = dir.path_join("main.oscn");
	Ref<FileAccess> file = FileAccess::open(scene, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file.unref();

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_DETAILS);
	TestProjectFormAccessor::set_name(form, "Clash");
	TestProjectFormAccessor::set_path(form, dir);

	TestProjectFormAccessor::validate(form);
	CHECK_FALSE(form->is_ready());

	DirAccess::remove_file_or_error(scene);
	TestProjectFormAccessor::validate(form);
	CHECK(form->is_ready());

	heap_delete(form);
	DirAccess::remove_absolute(dir);
}

TEST_CASE("[Editor][NewProject] A project made from a template holds the template's scene") {
	const String folder = TestUtils::get_temp_path("new_project_template");
	DirAccess::make_dir_recursive_absolute(folder);

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::choose_template(form, ProjectTemplates::find_index("third_person"));
	TestProjectFormAccessor::set_name(form, "Harbour Lights");
	TestProjectFormAccessor::set_path(form, folder);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);

	form->next();
	CHECK(FileAccess::exists(folder.path_join("project.orblit")));
	CHECK(FileAccess::exists(folder.path_join("main.oscn")));

	Ref<ConfigFile> config;
	config.instantiate();
	REQUIRE(config->load(folder.path_join("project.orblit")) == OK);
	CHECK(String(config->get_value("application", "run/main_scene")) == "res://main.oscn");
	CHECK(config->has_section_key("input", "jump"));

	heap_delete(form);
	for (const char *file : { "project.orblit", "main.oscn", "icon.svg", ".editorconfig" }) {
		DirAccess::remove_file_or_error(folder.path_join(file));
	}
	DirAccess::remove_absolute(folder);
}

// What GitHub serves for a repository: one folder named after the repository and its branch.
static void add_to_zip(const Ref<ZIPPacker> &in_packer, const String &in_name_arg, const String &in_text) {
	REQUIRE(in_packer->start_file(in_name_arg) == OK);
	REQUIRE(in_packer->write_file(in_text.to_utf8_buffer()) == OK);
	REQUIRE(in_packer->close_file() == OK);
}

TEST_CASE("[Editor][NewProject] A starter kit installs from its downloaded zip under the typed name") {
	const String folder = TestUtils::get_temp_path("new_project_kit");
	DirAccess::make_dir_recursive_absolute(folder);

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	form->choose_template("drone_yard");
	TestProjectFormAccessor::set_name(form, "Yard Test");
	TestProjectFormAccessor::set_path(form, folder);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);

	const String zip = TestProjectFormAccessor::kit_zip(form, "drone_yard");
	Ref<ZIPPacker> packer;
	packer.instantiate();
	REQUIRE(packer->open(zip, ZIPPacker::APPEND_CREATE) == OK);
	add_to_zip(packer, "project.orblit", "config_version=5\n\n[application]\n\nconfig/name=\"Drone yard\"\n");
	add_to_zip(packer, "main.oscn", "scene");
	add_to_zip(packer, "sounds/shot.wav", "sound");
	REQUIRE(packer->close() == OK);

	TestProjectFormAccessor::finish_download(form, HTTPRequest::RESULT_SUCCESS, 200);

	CHECK(FileAccess::exists(folder.path_join("main.oscn")));
	CHECK(FileAccess::exists(folder.path_join("sounds/shot.wav")));
	CHECK_MESSAGE(TestProjectFormAccessor::kit_ready(form).is_empty(), "The zip serves one install.");
	CHECK_FALSE(FileAccess::exists(zip));

	Ref<ConfigFile> config;
	config.instantiate();
	REQUIRE(config->load(folder.path_join("project.orblit")) == OK);
	CHECK(String(config->get_value("application", "config/name")) == "Yard Test");

	heap_delete(form);
	for (const char *file : { "project.orblit", "main.oscn", "sounds/shot.wav" }) {
		DirAccess::remove_file_or_error(folder.path_join(file));
	}
	DirAccess::remove_absolute(folder.path_join("sounds"));
	DirAccess::remove_absolute(folder);
}

TEST_CASE("[Editor][NewProject] A download that fails warns, keeps the form ready and installs nothing") {
	const String folder = TestUtils::get_temp_path("new_project_kit_failed");
	DirAccess::make_dir_recursive_absolute(folder);

	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	form->choose_template("drone_yard");
	TestProjectFormAccessor::set_name(form, "Failed Test");
	TestProjectFormAccessor::set_path(form, folder);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);

	TestProjectFormAccessor::finish_download(form, HTTPRequest::RESULT_SUCCESS, 404);
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK(TestProjectFormAccessor::is_message_visible(form));
	CHECK_MESSAGE(form->is_ready(), "A failed download can be tried again without editing a field.");
	CHECK(TestProjectFormAccessor::kit_ready(form).is_empty());

	TestProjectFormAccessor::finish_download(form, HTTPRequest::RESULT_CANT_CONNECT, 0);
	CHECK(form->is_ready());
	CHECK_FALSE(FileAccess::exists(folder.path_join("project.orblit")));

	heap_delete(form);
	DirAccess::remove_absolute(folder);
}

TEST_CASE("[Editor][NewProject] An offline editor asks before it fetches a starter kit") {
	const String folder = TestUtils::get_temp_path("new_project_kit_offline");
	DirAccess::make_dir_recursive_absolute(folder);
	const Variant old_mode = EditorSettings::get_singleton()->get("network/connection/network_mode");
	EditorSettings::get_singleton()->set_manually("network/connection/network_mode", EditorSettings::NETWORK_OFFLINE);

	ProjectForm *form = heap_new(ProjectForm);
	Stage::get_singleton()->get_root()->add_child(form);
	// The form hands its file dialog to the stage in a deferred call, and the dialog leaks if that call never runs.
	Stage::get_singleton()->process(0);
	form->set_mode(ProjectForm::MODE_NEW);
	form->choose_template("quay_clash");
	TestProjectFormAccessor::set_name(form, "Offline Test");
	TestProjectFormAccessor::set_path(form, folder);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);
	form->next();

	CHECK(TestProjectFormAccessor::is_download_asked(form));
	CHECK_FALSE(TestProjectFormAccessor::is_downloading(form));
	CHECK(form->get_step() == ProjectForm::STEP_CREATE);
	CHECK_FALSE(FileAccess::exists(folder.path_join("project.orblit")));
	CHECK_MESSAGE(int(EditorSettings::get_singleton()->get("network/connection/network_mode")) == EditorSettings::NETWORK_OFFLINE, "The setting stays as it was.");

	heap_delete(form);
	EditorSettings::get_singleton()->set_manually("network/connection/network_mode", old_mode);
	DirAccess::remove_absolute(folder);
}

TEST_CASE("[Editor][NewProject] The template page keeps the basics, the demo games and the showcase scenes apart") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_NEW);
	VBoxContainer *page = TestProjectFormAccessor::template_page(form);
	REQUIRE(page->get_child_count() == 3);

	static const char *const titles[] = { "Basics", "Demo games", "Showcase scenes" };
	for (int i = 0; i < 3; i++) {
		const Label *title = Object::cast_to<Label>(page->get_child(i)->get_child(0));
		REQUIRE(title != nullptr);
		CHECK(title->get_text() == titles[i]);
	}
	const PackedStringArray scenes = { "stormy_woods", "foggy_lake", "ruined_city", "abandoned_dome" };
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const String id = ProjectTemplates::get_entry(i).id;
		int group = 0;
		if (ProjectTemplates::is_download(id)) {
			group = scenes.has(id) ? 2 : 1;
		}
		CHECK_MESSAGE(TestProjectFormAccessor::template_card(form, i)->get_parent()->get_parent() == page->get_child(group), ProjectTemplates::get_entry(i).id);
	}

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] Each starter kit has a 16 by 9 screenshot built into the editor") {
	int kits = 0;
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const ProjectTemplates::Entry &entry = ProjectTemplates::get_entry(i);
		if (entry.repo == nullptr) {
			continue;
		}
		kits++;
		const Ref<Image> picture = ProjectTemplateCard::load_picture(entry.repo);
		REQUIRE_MESSAGE(picture.is_valid(), entry.id);
		CHECK_MESSAGE(picture->get_width() >= 400, entry.id);
		CHECK_MESSAGE(Math::abs(float(picture->get_width()) / picture->get_height() - 16.0f / 9.0f) < 0.02f, entry.id);
	}
	CHECK(kits == 10);
	CHECK(ProjectTemplateCard::load_picture("no-such-kit").is_null());
}

TEST_CASE("[Editor][NewProject] The other modes show one page") {
	ProjectForm *form = heap_new(ProjectForm);
	form->set_mode(ProjectForm::MODE_RENAME);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_CREATE);

	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK_FALSE(TestProjectFormAccessor::is_template_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_renderer_visible(form));
	CHECK_FALSE(TestProjectFormAccessor::is_summary_visible(form));
	CHECK(TestProjectFormAccessor::is_path_visible(form));
	CHECK_FALSE(form->get_dialog_title().is_empty());
	CHECK_FALSE(form->get_action_text().is_empty());

	form->set_mode(ProjectForm::MODE_NEW);
	CHECK_MESSAGE(form->get_dialog_title().is_empty(), "A new project has a page with headings, not a dialog title.");

	heap_delete(form);
}

TEST_CASE("[Editor][NewProject] The page names each step and what its buttons do") {
	NewProjectPage *page = heap_new(NewProjectPage);
	ProjectForm *form = page->get_form();
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_TEMPLATE);

	CHECK(TestNewProjectPageAccessor::heading(page)->get_text() == "Pick a template");
	CHECK(TestNewProjectPageAccessor::left_button(page)->get_text() == "Cancel");
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_text() == "Next: Details");
	CHECK(TestNewProjectPageAccessor::stepper(page)->get_current() == ProjectForm::STEP_TEMPLATE);
	// The template cards sit straight on the page, not inside another card.
	CHECK(TestNewProjectPageAccessor::form_card(page)->get_theme_type_variation() == "ProjectFormBare");
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_icon_alignment() == HORIZONTAL_ALIGNMENT_RIGHT);

	TestNewProjectPageAccessor::press_next(page);
	CHECK(form->get_step() == ProjectForm::STEP_DETAILS);
	CHECK(TestNewProjectPageAccessor::heading(page)->get_text() == "Name your project");
	CHECK(TestNewProjectPageAccessor::left_button(page)->get_text() == "Back");
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_text() == "Next: Renderer");
	CHECK(TestNewProjectPageAccessor::form_card(page)->get_theme_type_variation() == "ProjectFormCard");
	CHECK(TestNewProjectPageAccessor::stepper(page)->get_current() == ProjectForm::STEP_DETAILS);

	TestNewProjectPageAccessor::press_next(page);
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);
	CHECK(TestNewProjectPageAccessor::form_card(page)->get_theme_type_variation() == "ProjectFormBare");
	CHECK(TestNewProjectPageAccessor::heading(page)->get_text() == "Pick a renderer");
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_text() == "Next: Create");
	CHECK(TestNewProjectPageAccessor::stepper(page)->get_current() == ProjectForm::STEP_RENDERER);

	TestNewProjectPageAccessor::press_next(page);
	CHECK(TestNewProjectPageAccessor::heading(page)->get_text() == "Check and create");
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_text() == "Create project");
	CHECK(TestNewProjectPageAccessor::form_card(page)->get_theme_type_variation() == "ProjectFormCard");
	// The tick comes before the words on the last step.
	CHECK(TestNewProjectPageAccessor::next_button(page)->get_icon_alignment() == HORIZONTAL_ALIGNMENT_LEFT);
	CHECK(TestNewProjectPageAccessor::stepper(page)->get_current() == ProjectForm::STEP_CREATE);

	TestNewProjectPageAccessor::press_left(page);
	CHECK(form->get_step() == ProjectForm::STEP_RENDERER);
	CHECK(TestNewProjectPageAccessor::stepper(page)->get_current() == ProjectForm::STEP_RENDERER);

	heap_delete(page);
}

TEST_CASE("[Editor][NewProject] The page leaves only from its first step") {
	NewProjectPage *page = heap_new(NewProjectPage);
	ProjectForm *form = page->get_form();
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_DETAILS);
	page->show();

	SIGNAL_WATCH(page, "closed");
	TestNewProjectPageAccessor::press_left(page);
	SIGNAL_CHECK_FALSE("closed");
	CHECK(page->is_visible());
	CHECK(form->get_step() == ProjectForm::STEP_TEMPLATE);

	TestNewProjectPageAccessor::press_left(page);
	SIGNAL_CHECK("closed", { {} });
	CHECK_FALSE(page->is_visible());
	SIGNAL_UNWATCH(page, "closed");

	heap_delete(page);
}

TEST_CASE("[Editor][NewProject] The footer follows the content and stays in view on a short window") {
	NewProjectPage *page = heap_new(NewProjectPage);
	// The sizes of a control are only kept once it is in the stage.
	Stage::get_singleton()->get_root()->add_child(page);
	page->show();
	ScrollContainer *scroll = TestNewProjectPageAccessor::scroll(page);
	MarginContainer *footer = TestNewProjectPageAccessor::footer_bar(page);
	const float footer_height = footer->get_combined_minimum_size().y;

	// A window that is too short for the content gives the footer its place at the bottom.
	page->set_size(Size2(1000, footer_height + 16));
	Stage::get_singleton()->process(0);
	CHECK(scroll->get_size().y == 16);
	CHECK(footer->get_position().y + footer->get_size().y == page->get_size().y);

	// A tall window puts the footer right under the content, as the design draws it.
	page->set_size(Size2(1000, 5000));
	// The text wraps to the new width, which can change the content height, so the page sorts twice.
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->process(0);
	const float content_height = Math::ceil(TestNewProjectPageAccessor::content(page)->get_combined_minimum_size().y);
	CHECK(scroll->get_size().y == content_height);
	CHECK(footer->get_position().y == content_height);

	// The page never asks for more than its footer, so a short window cannot push it past the edge.
	CHECK(page->get_minimum_size().y == footer_height);

	heap_delete(page);
}

TEST_CASE("[Editor][NewProject] The next button waits for the checks of its step") {
	NewProjectPage *page = heap_new(NewProjectPage);
	ProjectForm *form = page->get_form();
	form->set_mode(ProjectForm::MODE_NEW);
	TestProjectFormAccessor::show_step(form, ProjectForm::STEP_DETAILS);
	CHECK_FALSE(TestNewProjectPageAccessor::next_button(page)->is_disabled());

	TestProjectFormAccessor::set_path_invalid(form, true);
	CHECK(TestNewProjectPageAccessor::next_button(page)->is_disabled());

	TestProjectFormAccessor::set_path_invalid(form, false);
	CHECK_FALSE(TestNewProjectPageAccessor::next_button(page)->is_disabled());

	heap_delete(page);
}

TEST_CASE("[Editor][NewProject] The steps are drawn from the palette") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> lit = theme->get_stylebox("normal", "StepMarkerOn");
		const Ref<StyleBoxFlat> ring = theme->get_stylebox("normal", "StepMarkerOff");
		REQUIRE(lit.is_valid());
		REQUIRE(ring.is_valid());
		CHECK_MESSAGE(lit->get_bg_color() == palette->accent, name);
		CHECK_MESSAGE(ring->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(lit->get_corner_radius(CORNER_TOP_LEFT) >= EDSCALE_RND(13), name);
		CHECK_MESSAGE(theme->get_color("font_color", "StepMarkerOn") == palette->window, name);
		// The button sizes itself to its largest box, so every state is the same flush circle.
		CHECK_MESSAGE(theme->get_stylebox("disabled", "StepMarkerOn") == lit, name);
		CHECK_MESSAGE(theme->get_stylebox("disabled", "StepMarkerOff") == ring, name);
		CHECK_MESSAGE(lit->get_content_margin(SIDE_LEFT) == 0, name);
		CHECK_MESSAGE(theme->get_constant("icon_max_width", "StepMarkerOn") == EDSCALE_RND(14), name);

		CHECK_MESSAGE(theme->get_color("font_color", "StepLabelCurrent") == palette->text, name);
		CHECK_MESSAGE(theme->get_color("font_color", "StepLabel") == palette->text_soft, name);

		const Ref<StyleBoxFlat> line = theme->get_stylebox("panel", "StepLine");
		const Ref<StyleBoxFlat> done_line = theme->get_stylebox("panel", "StepLineDone");
		REQUIRE(line.is_valid());
		REQUIRE(done_line.is_valid());
		CHECK_MESSAGE(line->get_bg_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(done_line->get_bg_color() == palette->accent_tint_edge, name);

		// A chosen renderer has an accent edge with a ring beside it. The others sit on the panel colour.
		const Ref<StyleBoxFlat> chosen = theme->get_stylebox("pressed", "RendererCard");
		const Ref<StyleBoxFlat> idle = theme->get_stylebox("normal", "RendererCard");
		REQUIRE(chosen.is_valid());
		REQUIRE(idle.is_valid());
		CHECK_MESSAGE(chosen->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(chosen->get_border_color() == palette->accent, name);
		CHECK_MESSAGE(chosen->get_shadow_color() == palette->accent_tint_edge, name);
		CHECK_MESSAGE(chosen->get_shadow_size() == EDSCALE_RND(2), name);
		CHECK_MESSAGE(idle->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(idle->get_border_color() == palette->line, name);
		CHECK_MESSAGE(idle->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(20), name);
		CHECK_MESSAGE(theme->get_constant("margin_left", "RendererCardBody") == EDSCALE_RND(20), name);
		CHECK_MESSAGE(theme->get_color("icon_color", "RendererCardBody") == palette->accent.lightened(0.22), name);
		CHECK_MESSAGE(theme->get_color("font_color", "RendererCardTitle") == palette->text, name);
		CHECK_MESSAGE(theme->get_color("font_color", "RendererCardDetail") == palette->text_soft, name);

		// A template card draws its text from the same palette as a renderer card.
		CHECK_MESSAGE(theme->get_color("font_color", "TemplateCardTitle") == palette->text, name);
		CHECK_MESSAGE(theme->get_color("font_color", "TemplateCardBlurb") == palette->text_soft, name);
		CHECK_MESSAGE(theme->get_constant("margin_left", "TemplateCardText") == EDSCALE_RND(12), name);

		// The details and the summary sit on a card of the same box.
		const Ref<StyleBoxFlat> card = theme->get_stylebox("panel", "ProjectFormCard");
		REQUIRE(card.is_valid());
		CHECK_MESSAGE(card->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(card->get_border_color() == palette->line, name);
		CHECK_MESSAGE(card->get_content_margin(SIDE_LEFT) == EDSCALE_RND(20), name);
		// The first field label brings its own space above, so the card pads less at the top.
		CHECK_MESSAGE(card->get_content_margin(SIDE_TOP) == EDSCALE_RND(12), name);
		CHECK_MESSAGE(card->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(20), name);

		// A hint and a switch sit flush in the card, so they line up with the fields.
		CHECK_MESSAGE(theme->get_color("font_color", "ProjectFormMessage") == palette->text_dim, name);
		const Ref<StyleBoxFlat> switch_box = theme->get_stylebox("normal", "ProjectFormSwitch");
		REQUIRE(switch_box.is_valid());
		CHECK_MESSAGE(switch_box->get_content_margin(SIDE_LEFT) == 0, name);
		CHECK_MESSAGE(theme->get_stylebox("hover_pressed_mirrored", "ProjectFormSwitch") == switch_box, name);
		CHECK_MESSAGE(theme->get_stylebox("panel", "SummaryRule").is_valid(), name);
		CHECK_MESSAGE(theme->get_font("font", "ProjectSummaryPath") == theme->get_font("source", EditorStringName(EditorFonts)), name);

		CHECK_MESSAGE(theme->get_color("font_color", "ProjectSummaryKey") == palette->text_dim, name);
		CHECK_MESSAGE(theme->get_color("font_color", "ProjectSummaryValue") == palette->text, name);
		CHECK_MESSAGE(theme->get_color("font_color", "FieldLabel") == palette->text_soft, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][Launcher] The page headings follow the Start and Projects boards") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	CHECK(theme->get_font_size("font_size", "LauncherArtHeading") == EDSCALE_RND(38));
	CHECK(theme->get_font_size("font_size", "LauncherPageHeading") == EDSCALE_RND(26));
	CHECK_MESSAGE(theme->get_constant("line_spacing", "LauncherArtHeading") < 0, "A wrapped headline is set tight.");

	for (const char *label : { "LauncherPageHeading", "LauncherArtHeading", "LauncherArtLead", "LauncherCardTitle", "LauncherCardLine" }) {
		const Ref<StyleBox> box = theme->get_stylebox("normal", label);
		REQUIRE_MESSAGE(box.is_valid(), label);
		CHECK_MESSAGE(box->get_minimum_size() == Size2(), label);
	}

	for (const char *wordmark : { "LauncherWordmark", "LauncherArtWordmark" }) {
		CHECK_MESSAGE(theme->get_constant("align_to_largest_stylebox", wordmark) == 0, "The name sits on the margin, with no padding from the disabled box.");
	}

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][NewProject] The renderer and template icons exist") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	for (const char *icon : { "RendererForward", "RendererMobile", "RendererCompatibility", "Check" }) {
		const Ref<Texture2D> texture = theme->get_icon(icon, EditorStringName(EditorIcons));
		CHECK_MESSAGE(texture.is_valid(), icon);
	}
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const char *icon = ProjectTemplates::get_entry(i).icon;
		CHECK_MESSAGE(theme->get_icon(icon, EditorStringName(EditorIcons)).is_valid(), icon);
	}

	EditorThemeManager::finalize();
}

} // namespace TestEditorNewProject

#endif // TOOLS_ENABLED
