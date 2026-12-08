/**************************************************************************/
/*  project_manager_tags.cpp                                              */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/project_manager/project_manager_rules.h"
#include "editor/project_manager/project_tag.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

// Returns why the tags could not be written, or an empty string.
static String save_project_tags(const String &in_project_file, const PackedStringArray &in_tags) {
	ProjectSettings *config = heap_new(ProjectSettings(in_project_file));
	String problem;
	if (!config->is_project_loaded()) {
		problem = vformat(TTR("Couldn't load project at '%s'. It may be missing or corrupted."), in_project_file);
	} else {
		config->set("application/config/tags", in_tags);
		const Error err = config->save_custom(in_project_file);
		if (err != OK) {
			problem = vformat(TTR("Couldn't save project at '%s' (error %d)."), in_project_file, err);
		}
	}
	heap_delete(config);
	return problem;
}

void ProjectManager::_manage_project_tags() {
	for (int i = 0; i < project_tags->get_child_count(); i++) {
		project_tags->get_child(i)->queue_destroy();
	}

	current_project_tags = project_list->get_selected_projects()[0].tags;
	for (const String &tag : current_project_tags) {
		_show_project_tag(tag);
	}

	tag_edit_error->hide();
	tag_manage_dialog->popup_centered(Vector2i(500, 0) * EDSCALE);
}

// A tag of the edited project. Clicking it takes it off.
void ProjectManager::_show_project_tag(const String &in_tag) {
	ProjectTag *tag_control = heap_new(ProjectTag(in_tag, true));
	project_tags->add_child(tag_control);
	tag_control->connect_button_to(member_callable(this, &ProjectManager::_delete_project_tag).bind(in_tag));
}

void ProjectManager::_add_project_tag(const String &in_tag) {
	if (!current_project_tags.has(in_tag)) {
		current_project_tags.append(in_tag);
		_show_project_tag(in_tag);
	}
}

void ProjectManager::_delete_project_tag(const String &in_tag) {
	current_project_tags.erase(in_tag);
	for (int i = 0; i < project_tags->get_child_count(); i++) {
		ProjectTag *tag_control = Object::cast_to<ProjectTag>(project_tags->get_child(i));
		if (tag_control && tag_control->get_tag() == in_tag) {
			heap_delete(tag_control);
			break;
		}
	}
}

// Sorted, as that is how the project file keeps them.
PackedStringArray ProjectManager::_get_shown_tags() const {
	PackedStringArray tags;
	for (int i = 0; i < project_tags->get_child_count(); i++) {
		ProjectTag *tag_control = Object::cast_to<ProjectTag>(project_tags->get_child(i));
		if (tag_control) {
			tags.append(tag_control->get_tag());
		}
	}
	tags.sort();
	return tags;
}

void ProjectManager::_apply_project_tags() {
	const String project_file = project_list->get_selected_projects()[0].path.path_join("project.orblit");
	const String problem = save_project_tags(project_file, _get_shown_tags());
	if (!problem.is_empty()) {
		tag_edit_error->set_text(problem);
		tag_edit_error->show();
		// The dialog closes after this returns, so it reopens on the next frame.
		member_callable((Window *)tag_manage_dialog, &Window::show).call_deferred();
		return;
	}
	_on_projects_updated();
}

void ProjectManager::_set_new_tag_name(const String &in_name) {
	const String problem = ProjectManagerRules::get_tag_name_problem(in_name);
	tag_error->set_text(problem);
	create_tag_dialog->get_ok_button()->set_disabled(!problem.is_empty());
}

void ProjectManager::_create_new_tag() {
	if (!tag_error->get_text().is_empty()) {
		return;
	}
	// Enter in the name field does not close the dialog by itself.
	create_tag_dialog->hide();

	const String tag = ProjectManagerRules::to_tag(new_tag_name->get_text());
	add_new_tag(tag);
	_add_project_tag(tag);
}

void ProjectManager::add_new_tag(const String &in_tag) {
	if (tag_set.has(in_tag)) {
		return;
	}
	tag_set.insert(in_tag);
	ProjectTag *tag_control = heap_new(ProjectTag(in_tag));
	all_tags->add_child(tag_control);
	// The create button stays last.
	all_tags->move_child(tag_control, -2);
	tag_control->connect_button_to(member_callable(this, &ProjectManager::_add_project_tag).bind(in_tag));
}
