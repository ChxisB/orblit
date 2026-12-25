/**************************************************************************/
/*  project_list.cpp                                                      */

#include "editor/project_manager/project_list.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/file_system/editor_paths.h"
#include "editor/file_system/project_card.h"
#include "editor/project_manager/project_list_rules.h"
#include "editor/project_manager/project_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/progress_bar.h"
#include "systems/display/accessibility_system.h"

struct ProjectListComparator {
	ProjectList::FilterOption order_option = ProjectList::FilterOption::EDIT_DATE;

	// Favorites come first in every order.
	bool operator()(const ProjectList::Item &a, const ProjectList::Item &b) const {
		if (a.favorite != b.favorite) {
			return a.favorite;
		}
		switch (order_option) {
			case ProjectList::PATH:
				return a.path < b.path;
			case ProjectList::EDIT_DATE:
				return a.last_edited > b.last_edited;
			case ProjectList::TAGS:
				return a.tag_sort_string < b.tag_sort_string;
			default:
				return a.project_name < b.project_name;
		}
	}
};

bool ProjectList::project_feature_looks_like_version(const String &in_feature) {
	return in_feature.contains_char('.') && in_feature.substr(0, 3).is_numeric();
}

String ProjectList::describe_age(int64_t in_seconds) {
	constexpr int64_t MINUTE = 60;
	constexpr int64_t HOUR = 60 * MINUTE;
	constexpr int64_t DAY = 24 * HOUR;

	if (in_seconds < MINUTE) {
		return TTR("Just now");
	}
	if (in_seconds < HOUR) {
		const int minutes = int(in_seconds / MINUTE);
		return vformat(TTRN("%d minute ago", "%d minutes ago", minutes), minutes);
	}
	if (in_seconds < DAY) {
		const int hours = int(in_seconds / HOUR);
		return vformat(TTRN("%d hour ago", "%d hours ago", hours), hours);
	}
	if (in_seconds >= 7 * DAY) {
		return String();
	}
	const int days = int(in_seconds / DAY);
	return days == 1 ? TTR("Yesterday") : vformat(TTR("%d days ago"), days);
}

void ProjectList::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_ready()) {
				for (const Item &item : _projects) {
					_update_project_control_translatable_fields(item);
				}
				update_dock_menu();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			if (project_context_menu) {
				_update_menu_icons();
			}
		} break;

		case NOTIFICATION_FRAME: {
			_step_background_work();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
			accessibility->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX);
			accessibility->update_set_list_item_count(ae, _projects.size());
			accessibility->update_set_flag(ae, AccessibilitySystemEnums::AccessibilityFlags::FLAG_MULTISELECTABLE, false);
		}
	}
}

// The list used to live in the editor settings. It moves over once, while there is no list file yet.
void ProjectList::_migrate_config() {
	if (FileAccess::exists(_config_path)) {
		return;
	}

	List<PropertyInfo> properties;
	EditorSettings::get_singleton()->get_property_list(&properties);

	for (const PropertyInfo &property : properties) {
		// A setting such as "projects/C:::Documents::Orblit::Projects::MyGame".
		if (property.name.begins_with("projects/")) {
			_migrate_setting(property.name);
		}
	}

	save_config();
}

void ProjectList::_migrate_setting(const String &in_setting) {
	EditorSettings *settings = EditorSettings::get_singleton();
	const String path = GET_EDITOR_SETTING(in_setting);
	print_line("Migrating legacy project '" + path + "'.");

	const String favorite_setting = "favorite_projects/" + in_setting.get_slicec('/', 1);
	const bool favorite = settings->has_setting(favorite_setting);
	add_project(path, favorite);
	if (favorite) {
		settings->erase(favorite_setting);
	}
	settings->erase(in_setting);
}

void ProjectList::save_config() {
	_config.save(_config_path);
}

void ProjectList::load_project_list() {
	_config.load(_config_path);

	for (const String &path : _config.get_sections()) {
		_projects.push_back(Item::load(path, _config.get_value(path, "favorite", false)));
	}
}

void ProjectList::_update_icons_async() {
	_icon_load_index = 0;
	set_frame_enabled(true);
}

void ProjectList::_load_project_icon(int in_index) {
	const Item &item = _projects[in_index];

	const String card_path = item.path.path_join(ProjectSettings::get_singleton()->get_project_data_dir_name()).path_join(ProjectCard::FILE_NAME);
	// With no picture the card draws shapes.
	Ref<Texture2D> picture;
	if (FileAccess::exists(card_path)) {
		const Ref<Image> card = Image::load_from_file(card_path);
		if (card.is_valid()) {
			picture = ImageTexture::create_from_image(card);
		}
	}
	item.control->set_project_picture(picture);
}

// Icons load one a frame, so that a list of hundreds of projects opens at once.
void ProjectList::_step_background_work() {
	if (_icon_load_index < _projects.size()) {
		if (_projects[_icon_load_index].control->should_load_project_icon()) {
			_load_project_icon(_icon_load_index);
		}
		_icon_load_index++;
	} else if (!scan.is_running()) {
		set_frame_enabled(false);
		_scan_finished();
	}
}

void ProjectList::_build_scan_progress() {
	scan_progress = heap_new(AcceptDialog);
	scan_progress->set_title(TTRC("Scanning"));
	scan_progress->set_ok_button_text(TTRC("Cancel"));

	VBoxContainer *content = heap_new(VBoxContainer);
	scan_progress->add_child(content);

	Label *label = heap_new(Label);
	label->set_text(TTRC("Scanning for projects..."));
	content->add_child(label);

	ProgressBar *progress = heap_new(ProgressBar);
	progress->set_indeterminate(true);
	content->add_child(progress);

	add_child(scan_progress);
	scan_progress->connect(SCENE_NAME(confirmed), member_callable(this, &ProjectList::_scan_finished));
	scan_progress->connect("canceled", member_callable(this, &ProjectList::_scan_finished));
}

void ProjectList::find_projects(const String &in_path) {
	find_projects_multiple({ in_path });
}

void ProjectList::find_projects_multiple(const PackedStringArray &in_paths) {
	if (!scan_progress && is_inside_stage()) {
		_build_scan_progress();
	}

	scan.start(in_paths);

	if (scan_progress) {
		scan_progress->reset_size();
		scan_progress->popup_centered();
	}
	set_frame_enabled(true);
}

// Also runs when the user cancels, and then keeps what was found so far.
void ProjectList::_scan_finished() {
	if (!scan.is_pending()) {
		return;
	}
	scan.stop();
	if (scan_progress) {
		scan_progress->hide();
	}

	for (const String &path : scan.get_found()) {
		add_project(path, false);
	}
	save_config();

	if (ProjectManager::get_singleton()->is_initialized()) {
		update_project_list();
	}
}

// Reads every project file and icon again. It is slow with a long list, so call it only when the list has changed.
void ProjectList::update_project_list() {
	if (ProjectManager::get_singleton()->is_initialized()) {
		_reload_items();
	}

	for (int i = 0; i < _projects.size(); ++i) {
		_create_project_item_control(i);
	}

	sort_projects();

	set_v_scroll(0);
	emit_signal(CACHED_NAME(SIGNAL_LIST_CHANGED));
	queue_accessibility_update();
}

// Drops every card and the selection, then reads the list file again.
void ProjectList::_reload_items() {
	for (int i = 0; i < _projects.size(); ++i) {
		const Item &project = _projects[i];
		CRASH_IF(project.control == nullptr);

		heap_delete(project.control);
	}

	_projects.clear();
	_last_clicked = "";
	_selected_project_paths.clear();

	load_project_list();
}

void ProjectList::sort_projects() {
	_projects.sort_custom<ProjectListComparator>(_order_option);

	const ProjectListRules::Search search = ProjectListRules::parse_search(_search_term);
	for (int i = 0; i < _projects.size(); ++i) {
		const Item &item = _projects[i];
		item.control->set_visible(search.matches(item.project_name, item.path, item.tags));
		rows->move_child(item.control, i);
	}

	// The order changed, so the icons are walked from the start again.
	_update_icons_async();
	update_dock_menu();
	queue_accessibility_update();
}

int ProjectList::get_project_count() const {
	return _projects.size();
}

void ProjectList::add_project(const String &in_dir_path, bool in_favorite) {
	if (!_config.has_section(in_dir_path)) {
		_config.set_value(in_dir_path, "favorite", in_favorite);
	}
	queue_accessibility_update();
}

// A new project gets a card, one that left the list file loses it, and one with no folder is marked missing.
int ProjectList::refresh_project(const String &in_dir_path) {
	const bool listed = _config.has_section(in_dir_path);
	const bool favorite = _config.get_value(in_dir_path, "favorite", false);
	const bool was_selected = _selected_project_paths.has(in_dir_path);

	const int old_index = _find_project(in_dir_path);
	if (old_index >= 0) {
		_remove_project(old_index, false);
	}
	if (!listed) {
		return -1;
	}

	_projects.push_back(Item::load(in_dir_path, favorite));
	_create_project_item_control(_projects.size() - 1);
	sort_projects();

	const int index = _find_project(in_dir_path);
	if (index >= 0) {
		if (was_selected) {
			ensure_project_visible(index);
		}
		_load_project_icon(index);
	}
	return index;
}

int ProjectList::_find_project(const String &in_path) const {
	for (int i = 0; i < _projects.size(); ++i) {
		if (_projects[i].path == in_path) {
			return i;
		}
	}
	return -1;
}

int ProjectList::get_index(const ProjectListItemControl *in_control) const {
	for (int i = 0; i < _projects.size(); ++i) {
		if (_projects[i].control == in_control) {
			return i;
		}
	}
	return -1;
}

void ProjectList::ensure_project_visible(int in_index) {
	// The list follows focus, so giving the card focus scrolls to it.
	_projects[in_index].control->grab_focus(true);
}

void ProjectList::_create_project_item_control(int in_index) {
	// The card goes last, so its row must be the next free one.
	RETURN_IF(in_index != rows->get_child_count());

	Item &item = _projects.write[in_index];
	RETURN_IF(item.control != nullptr);

	ProjectListItemControl *card = heap_new(ProjectListItemControl);
	item.control = card;

	_update_project_control_translatable_fields(item);

	// The card has no room for the path, so the tooltip carries it above the description.
	card->set_tooltip_text(item.description.is_empty() ? item.path : item.path + "\n" + item.description);
	card->set_tags(item.tags, this);
	card->set_shape_seed(item.path.hash());
	card->set_project_version(item.project_version);

	card->set_is_favorite(item.favorite);
	card->set_is_missing(item.missing);
	card->set_is_grayed(item.grayed);

	card->connect(SCENE_NAME(gui_input), member_callable(this, &ProjectList::_list_item_input).bind(card));
	card->connect("favorite_pressed", member_callable(this, &ProjectList::_on_favorite_pressed).bind(card));
	card->connect("request_menu", member_callable(this, &ProjectList::_open_menu).bind(card));

	rows->add_child(card);
}

void ProjectList::_update_project_control_translatable_fields(const Item &item) {
	item.control->set_project_title(!item.missing ? item.project_name : TTR("Missing Project"));
	item.control->set_last_edited_info(item.get_last_edited_string());
	item.control->set_unsupported_features(item.unsupported_features);
}

// The caller saves the list file, so that several removals cost one write.
void ProjectList::_remove_project(int in_index, bool in_update_config) {
	const Item item = _projects[in_index];

	_selected_project_paths.erase(item.path);

	if (_last_clicked == item.path) {
		_last_clicked = "";
	}

	heap_delete(item.control);
	_projects.remove_at(in_index);

	if (in_update_config) {
		_config.erase_section(item.path);
	}

	queue_accessibility_update();
	update_dock_menu();
}

bool ProjectList::is_any_project_missing() const {
	for (const Item &item : _projects) {
		if (item.missing) {
			return true;
		}
	}
	return false;
}

void ProjectList::erase_missing_projects() {
	if (_projects.is_empty()) {
		return;
	}

	const int count_before = _projects.size();
	// Backwards, so that a removal does not move the rows still to check.
	for (int i = _projects.size() - 1; i >= 0; --i) {
		if (_projects[i].missing) {
			_remove_project(i, true);
		}
	}

	print_line("Removed " + itos(count_before - _projects.size()) + " projects from the list, remaining " + itos(_projects.size()) + " projects");
	save_config();
}

// Only the list entries go. The folders stay, because the files in them cannot be brought back.
void ProjectList::erase_selected_projects(bool) {
	if (_selected_project_paths.is_empty()) {
		return;
	}

	for (int i = _projects.size() - 1; i >= 0; --i) {
		const Item &item = _projects[i];
		// A project that the search hides is left alone.
		if (_selected_project_paths.has(item.path) && item.control->is_visible()) {
			_config.erase_section(item.path);
			heap_delete(item.control);
			_projects.remove_at(i);
		}
	}

	save_config();
	_selected_project_paths.clear();
	_last_clicked = "";

	update_dock_menu();
}

void ProjectList::set_search_term(const String &in_search_term) {
	_search_term = in_search_term;
}

void ProjectList::add_search_tag(const String &in_tag) {
	_search_term = ProjectListRules::toggle_search_tag(_search_term, in_tag);
	ProjectManager::get_singleton()->get_search_box()->set_text(_search_term);

	sort_projects();
}

void ProjectList::set_order_option(int in_option, bool in_save) {
	if (in_save) {
		EditorSettings::get_singleton()->set("project_manager/sorting_order", in_option);
		EditorSettings::get_singleton()->save();
	}
	_order_option = FilterOption(in_option);

	sort_projects();
}

void ProjectList::register_members() {
	ADD_SIGNAL(MethodInfo(SIGNAL_LIST_CHANGED));
	ADD_SIGNAL(MethodInfo(SIGNAL_SELECTION_CHANGED));
	ADD_SIGNAL(MethodInfo(SIGNAL_PROJECT_ASK_OPEN));
	ADD_SIGNAL(MethodInfo(SIGNAL_MENU_OPTION_SELECTED));
}

ProjectList::ProjectList() {
	set_follow_focus(true);

	rows = heap_new(GridContainer);
	// An empty column counts as expanded, so a lone card keeps to its half of the grid.
	rows->set_columns(2);
	rows->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	rows->add_theme_constant_override("h_separation", 16 * EDSCALE);
	rows->add_theme_constant_override("v_separation", 16 * EDSCALE);
	add_child(rows);

	_config_path = EditorPaths::get_singleton()->get_data_dir().path_join("projects.cfg");
	_migrate_config();
}
