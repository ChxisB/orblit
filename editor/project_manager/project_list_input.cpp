/**************************************************************************/
/*  project_list_input.cpp                                                */

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/project_manager/project_list.h"

void ProjectList::_list_item_input(const Ref<InputEvent> &in_ev, Control *in_card) {
	const Ref<InputEventMouseButton> click = in_ev;
	if (click.is_valid() && click->is_pressed()) {
		_handle_click(click, in_card);
	}

	const Ref<InputEventKey> key = in_ev;
	if (key.is_valid() && key->is_pressed()) {
		_handle_key(key, in_card);
	}
}

void ProjectList::_handle_click(const Ref<InputEventMouseButton> &in_click, Control *in_card) {
	if (in_click->get_button_index() == MouseButton::RIGHT) {
		_open_menu(in_click->get_position(), in_card);
		return;
	}
	if (in_click->get_button_index() != MouseButton::LEFT) {
		return;
	}

	_select_by_click(in_click, in_card->get_index());
	emit_signal(CACHED_NAME(SIGNAL_SELECTION_CHANGED));

	if (!in_click->is_command_or_control_pressed() && in_click->is_double_click()) {
		_ask_open();
	}
}

// Shift selects from the last plain click to here, and the command key adds or removes one.
void ProjectList::_select_by_click(const Ref<InputEventMouseButton> &in_click, int in_index) {
	const String path = _projects[in_index].path;
	if (in_click->is_shift_pressed() && !_selected_project_paths.is_empty() && !_last_clicked.is_empty() && path != _last_clicked) {
		const int anchor_index = _find_project(_last_clicked);
		CRASH_IF(anchor_index == -1);
		_select_project_range(anchor_index, in_index);
	} else if (in_click->is_command_or_control_pressed()) {
		_toggle_project(in_index);
	} else {
		_last_clicked = path;
		select_project(in_index, true);
	}
}

void ProjectList::_handle_key(const Ref<InputEventKey> &in_key, Control *in_card) {
	switch (in_key->get_keycode()) {
		case Key::ENTER: {
			_ask_open();
			accept_event();
		} break;
		case Key::E: {
			OS::get_singleton()->shell_show_in_file_manager(_projects[in_card->get_index()].path, true);
			accept_event();
		} break;
		case Key::F: {
			// With the command key, the project manager uses this to reach the search box.
			if (!in_key->is_command_or_control_pressed()) {
				_on_favorite_pressed(in_card);
				accept_event();
			}
		} break;
		default: {
		} break;
	}
}

void ProjectList::_ask_open() {
	// Two editors on one project overwrite each other's work, so one manager opens a project once.
	if (!project_opening_initiated) {
		emit_signal(CACHED_NAME(SIGNAL_PROJECT_ASK_OPEN));
	}
}

void ProjectList::_on_favorite_pressed(Entity *in_card) {
	ProjectListItemControl *control = Object::cast_to<ProjectListItemControl>(in_card);
	const int index = control->get_index();

	Item &item = _projects.write[index];
	item.favorite = !item.favorite;
	_config.set_value(item.path, "favorite", item.favorite);
	save_config();
	control->set_is_favorite(item.favorite);

	sort_projects();

	// The cards have just moved, so the scroll waits for the next idle time.
	if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
		member_callable(static_cast<ScrollContainer *>(this), &ScrollContainer::ensure_control_visible).call_deferred(control);
	} else {
		// Shows the old row rather than the card, so the view does not jump after it.
		member_callable(this, &ProjectList::ensure_project_visible).call_deferred(index);
	}
}

void ProjectList::_clear_project_selection() {
	const Vector<Item> selected = get_selected_projects();
	_selected_project_paths.clear();

	for (const Item &item : selected) {
		item.control->set_selected(false);
	}
	queue_accessibility_update();
}

void ProjectList::_toggle_project(int in_index) {
	if (_selected_project_paths.has(_projects[in_index].path)) {
		_deselect_project_nocheck(in_index);
	} else {
		_select_project_nocheck(in_index);
	}
}

void ProjectList::_select_project_nocheck(int in_index, bool in_hide_focus) {
	const Item &item = _projects[in_index];
	_selected_project_paths.insert(item.path);
	item.control->set_selected(true, in_hide_focus);
	queue_accessibility_update();
}

void ProjectList::_deselect_project_nocheck(int in_index) {
	const Item &item = _projects[in_index];
	_selected_project_paths.erase(item.path);
	item.control->set_selected(false);
	queue_accessibility_update();
}

void ProjectList::_select_project_range(int in_from, int in_to) {
	_clear_project_selection();

	const int last = MAX(in_from, in_to);
	for (int i = MIN(in_from, in_to); i <= last; ++i) {
		_select_project_nocheck(i);
	}
}

void ProjectList::select_project(int in_index, bool in_hide_focus) {
	_clear_project_selection();
	_select_project_nocheck(in_index, in_hide_focus);
}

void ProjectList::deselect_project(int in_index) {
	_deselect_project_nocheck(in_index);
}

LocalVector<int> ProjectList::_get_visible_indices() const {
	LocalVector<int> visible;
	for (int i = 0; i < _projects.size(); i++) {
		if (_projects[i].control->is_visible()) {
			visible.push_back(i);
		}
	}
	return visible;
}

void ProjectList::select_first_visible_project() {
	_clear_project_selection();

	const LocalVector<int> visible = _get_visible_indices();
	if (!visible.is_empty()) {
		_select_project_nocheck(visible[0]);
	}
}

void ProjectList::deselect_all_visible_projects() {
	for (const int index : _get_visible_indices()) {
		_deselect_project_nocheck(index);
	}
}

void ProjectList::select_all_visible_projects() {
	for (const int index : _get_visible_indices()) {
		_select_project_nocheck(index);
	}
}

// In list order.
Vector<ProjectList::Item> ProjectList::get_selected_projects() const {
	Vector<Item> items;
	if (_selected_project_paths.is_empty()) {
		return items;
	}
	items.resize(_selected_project_paths.size());
	int j = 0;
	for (const Item &item : _projects) {
		if (_selected_project_paths.has(item.path)) {
			items.write[j++] = item;
		}
	}
	RETURN_VALUE_IF(j != items.size(), items);
	return items;
}

const HashSet<String> &ProjectList::get_selected_project_keys() const {
	return _selected_project_paths;
}

int ProjectList::get_single_selected_index() const {
	if (_selected_project_paths.is_empty()) {
		return 0;
	}
	// With several selected, the last one clicked counts as the main one.
	const String key = _selected_project_paths.size() == 1 ? *_selected_project_paths.begin() : _last_clicked;
	return MAX(_find_project(key), 0);
}
