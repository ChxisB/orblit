/**************************************************************************/
/*  project_list_menu.cpp                                                 */

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/project_manager/project_list.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/native_menu.h"

struct ProjectMenuEntry {
	int id;
	// Null takes the name that the platform gives its file manager.
	const char *label;
	const char *icon;
	// Off for a project whose folder is missing.
	bool needs_project;
};

static constexpr int PROJECT_MENU_SEPARATOR_ID = -1;
static constexpr ProjectMenuEntry PROJECT_MENU_SEPARATOR = { PROJECT_MENU_SEPARATOR_ID, nullptr, nullptr, false };

static const ProjectMenuEntry project_menu_entries[] = {
	{ ProjectList::MENU_EDIT, TTRC("Open in Editor"), "Edit", true },
	{ ProjectList::MENU_EDIT_VERBOSE, TTRC("Open in Editor (Verbose Mode)"), "Notification", true },
	{ ProjectList::MENU_EDIT_RECOVERY, TTRC("Open in Editor (Recovery Mode)"), "NodeWarning", true },
	{ ProjectList::MENU_RUN, TTRC("Run Project"), "Play", true },
	PROJECT_MENU_SEPARATOR,
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	{ ProjectList::MENU_SHOW_IN_FILE_MANAGER, nullptr, "Load", true },
#endif // !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	{ ProjectList::MENU_COPY_PATH, TTRC("Copy Path"), "ActionCopy", false },
	PROJECT_MENU_SEPARATOR,
	{ ProjectList::MENU_RENAME, TTRC("Rename"), "Rename", true },
	{ ProjectList::MENU_MANAGE_TAGS, TTRC("Manage Tags"), "Script", true },
	{ ProjectList::MENU_DUPLICATE, TTRC("Duplicate"), "Duplicate", true },
	{ ProjectList::MENU_REMOVE, TTRC("Remove from Project List"), "Remove", false },
};

void ProjectList::_build_menu() {
	project_context_menu = heap_new(PopupMenu);
	for (const ProjectMenuEntry &entry : project_menu_entries) {
		if (entry.id == PROJECT_MENU_SEPARATOR_ID) {
			project_context_menu->add_separator();
		} else if (entry.label) {
			project_context_menu->add_item(entry.label, entry.id);
		} else {
			project_context_menu->add_item(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_OPEN), entry.id);
		}
	}
	add_child(project_context_menu);
	project_context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ProjectList::_menu_option));
	_update_menu_icons();
}

void ProjectList::_update_menu_icons() {
	for (const ProjectMenuEntry &entry : project_menu_entries) {
		if (entry.id != PROJECT_MENU_SEPARATOR_ID) {
			project_context_menu->set_item_icon(project_context_menu->get_item_index(entry.id), get_editor_theme_icon(entry.icon));
		}
	}
}

void ProjectList::_open_menu(const Vector2 &in_at, Control *in_card) {
	_popup_menu(in_card->get_index(), in_card->get_screen_position() + in_at);
}

void ProjectList::_popup_menu(int in_index, const Vector2 &in_screen_position) {
	ProjectListItemControl *card = _projects[in_index].control;
	const bool missing = _projects[in_index].missing;

	if (!project_context_menu) {
		_build_menu();
	}
	// The menu acts on the selection, and focus moves the selection to this card.
	if (card->is_visible_in_stage()) {
		card->grab_focus(true);
	}

	for (const ProjectMenuEntry &entry : project_menu_entries) {
		if (entry.needs_project) {
			project_context_menu->set_item_disabled(project_context_menu->get_item_index(entry.id), missing);
		}
	}

	project_context_menu->set_position(in_screen_position);
	project_context_menu->reset_size();
	project_context_menu->popup();
}

void ProjectList::_menu_option(int in_option) {
	emit_signal(SIGNAL_MENU_OPTION_SELECTED, in_option);
}

// The menu on the dock icon opens a project without the manager window.
void ProjectList::update_dock_menu() {
	NativeMenu *menu = NativeMenu::get_singleton();
	if (!menu->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		return;
	}
	const RID dock = menu->get_system_menu(NativeMenu::DOCK_MENU_ID);
	menu->clear(dock);

	const Callable open_project = member_callable(this, &ProjectList::_global_menu_open_project);
	bool after_favorite = false;
	bool any_added = false;
	for (int i = 0; i < _projects.size(); ++i) {
		const Item &item = _projects[i];
		if (item.grayed || item.missing) {
			continue;
		}
		// A line parts the favorites from the rest.
		if (after_favorite && !item.favorite) {
			menu->add_separator(dock);
		}
		after_favorite = item.favorite;
		menu->add_item(dock, item.project_name + " ( " + item.path + " )", open_project, Callable(), i);
		any_added = true;
	}
	if (any_added) {
		menu->add_separator(dock);
	}
	menu->add_item(dock, TTR("New Window"), member_callable(this, &ProjectList::_global_menu_new_window));
}

void ProjectList::_global_menu_new_window(const Variant &in_tag) {
	OS::get_singleton()->create_instance({ "-p" });
}

void ProjectList::_global_menu_open_project(const Variant &in_tag) {
	const int index = int(in_tag);
	if (index < 0 || index >= _projects.size()) {
		return;
	}
	OS::get_singleton()->create_instance({ _projects[index].path.path_join("project.orblit") });
}
