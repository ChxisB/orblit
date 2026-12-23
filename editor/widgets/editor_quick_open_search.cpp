/**************************************************************************/
/*  editor_quick_open_search.cpp                                          */

#include "core/containers/sort_array.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_quick_open_results.h"
#include "editor/widgets/editor_quick_open_rules.h"
#include "scene/ui/check_button.h"

void QuickOpenResultContainer::set_query_and_update(const String &in_query) {
	query = in_query;
	update_results();
}

void QuickOpenResultContainer::_create_initial_results() {
	uids.clear();
	filetypes.clear();
	_find_uids_in_folder(EditorFileSystem::get_singleton()->get_filesystem(), include_addons_toggle->is_pressed());

	history_set.clear();
	if (const Vector<ResourceUID::ID> *picks = _get_history()) {
		for (const ResourceUID::ID &uid : *picks) {
			history_set.insert(uid);
		}
	}

	file_type_icons.clear();
	file_type_icons.insert(CACHED_NAME("__default_icon"), get_editor_theme_icon(CACHED_NAME("Object")));

	_sort_uids(result_items.size());
	max_total_results = MIN(uids.size(), result_items.size());
	update_results();
}

void QuickOpenResultContainer::_find_uids_in_folder(EditorFileSystemDirectory *in_directory, bool in_include_addons) {
	// Only the folders inside "addons" are left out. Files right in it are still found.
	if (in_include_addons || in_directory->get_name() != "addons") {
		for (int i = 0; i < in_directory->get_subdir_count(); i++) {
			_find_uids_in_folder(in_directory->get_subdir(i), in_include_addons);
		}
	}
	for (int i = 0; i < in_directory->get_file_count(); i++) {
		_add_file_if_wanted(in_directory, i);
	}
}

void QuickOpenResultContainer::_add_file_if_wanted(EditorFileSystemDirectory *in_directory, int in_file) {
	const ResourceUID::ID uid = in_directory->get_file_uid(in_file);
	if (uid == ResourceUID::INVALID_ID) {
		return;
	}

	const StringName engine_type = in_directory->get_file_type(in_file);
	const StringName script_type = in_directory->get_file_resource_script_class(in_file);
	if (_matches_base_types(engine_type, script_type)) {
		uids.push_back(uid);
		filetypes.insert(uid, script_type == StringName() ? engine_type : script_type);
	}
}

bool QuickOpenResultContainer::_matches_base_types(const StringName &in_engine_type, const StringName &in_script_type) const {
	for (const StringName &base_type : base_types) {
		if (ClassRegistry::is_parent_class(in_engine_type, base_type)) {
			return true;
		}
		if (in_script_type != StringName() && EditorNode::get_editor_data().script_class_is_parent(in_script_type, base_type)) {
			return true;
		}
	}
	return false;
}

// Shorter paths lead, then by name, so files near the project root come first.
struct QuickOpenShorterPathFirst {
	bool operator()(const ResourceUID::ID &in_lhs, const ResourceUID::ID &in_rhs) const {
		const String lhs = ResourceUID::get_singleton()->get_id_path(in_lhs);
		const String rhs = ResourceUID::get_singleton()->get_id_path(in_rhs);
		if (lhs.length() != rhs.length()) {
			return lhs.length() < rhs.length();
		}
		return lhs < rhs;
	}
};

// Only as many as can be shown need to be in order.
void QuickOpenResultContainer::_sort_uids(int in_max_results) {
	SortArray<ResourceUID::ID, QuickOpenShorterPathFirst> sorter;
	if (static_cast<int>(uids.size()) <= in_max_results) {
		sorter.sort(uids.ptr(), uids.size());
		return;
	}
	sorter.partial_sort(0, uids.size(), in_max_results, uids.ptr());
}

// A search over several types has no recent picks.
const Vector<ResourceUID::ID> *QuickOpenResultContainer::_get_history() const {
	return base_types.size() == 1 ? history.find(base_types[0]) : nullptr;
}

void QuickOpenResultContainer::update_results() {
	candidates.clear();
	candidates_uids.clear();

	if (max_total_results != 0) {
		if (query.is_empty()) {
			_use_default_candidates();
		} else {
			_use_search_matches();
		}
	}

	_update_result_items(MIN(candidates.size(), max_total_results), 0);
}

// With no query the recent picks lead, then the other files until the results are full.
void QuickOpenResultContainer::_use_default_candidates() {
	if (const Vector<ResourceUID::ID> *picks = _get_history()) {
		for (const ResourceUID::ID &uid : *picks) {
			_add_candidate(uid, Ref<FuzzySearchMatch>());
		}
	}

	for (const ResourceUID::ID &uid : uids) {
		if (candidates.size() >= max_total_results) {
			return;
		}
		if (!candidates_uids.has(uid)) {
			_add_candidate(uid, Ref<FuzzySearchMatch>());
		}
	}
}

Vector<Ref<FuzzySearchMatch>> QuickOpenResultContainer::_get_fuzzy_search_results() const {
	PackedStringArray paths;
	paths.reserve_exact(uids.size());
	for (const ResourceUID::ID &uid : uids) {
		paths.push_back(ResourceUID::get_singleton()->get_id_path(uid));
	}

	const bool approximate = GET_EDITOR_SETTING("filesystem/quick_open_dialog/enable_fuzzy_matching");
	const int max_misses = GET_EDITOR_SETTING("filesystem/quick_open_dialog/max_fuzzy_misses");
	FuzzySearch search;
	search.set_use_exact_tokens(!approximate);
	search.set_max_misses(approximate ? max_misses : 0);
	search.set_case_sensitive(!query.is_lowercase());
	search.set_start_offset(6); // Every path starts with "res://", which is not worth matching.
	search.set_max_results(max_total_results);
	return search.search_all(query, paths);
}

void QuickOpenResultContainer::_use_search_matches() {
	for (const Ref<FuzzySearchMatch> &match : _get_fuzzy_search_results()) {
		_add_candidate(EditorFileSystem::get_singleton()->get_file_uid(match->get_target()), match);
	}
}

void QuickOpenResultContainer::_add_candidate(ResourceUID::ID in_uid, const Ref<FuzzySearchMatch> &in_match) {
	if (in_uid == ResourceUID::INVALID_ID || !ResourceUID::get_singleton()->has_id(in_uid)) {
		return;
	}

	StringName type;
	if (const StringName *found = filetypes.getptr(in_uid)) {
		type = *found;
	} else {
		PRINT_ERROR(vformat("EditorQuickOpenDialog: No type for path %s.", ResourceUID::get_singleton()->get_id_path(in_uid)));
	}

	const String path = ResourceUID::get_singleton()->get_id_path(in_uid);
	// Open Scene lists whole scenes only, not other files that also load as a Prefab.
	if (base_types.size() == 1 && base_types[0] == CACHED_NAME("Prefab") && !QuickOpenRules::is_scene_file(path)) {
		return;
	}

	QuickOpenResultCandidate candidate;
	candidate.uid = in_uid;
	candidate.result = in_match;
	candidate.thumbnail = _get_thumbnail(path, type);
	candidates.push_back(candidate);
	candidates_uids.insert(in_uid);
}

// A preview of the file if one is ready, else the icon of its type. Theme icons are looked up once.
Ref<Texture2D> QuickOpenResultContainer::_get_thumbnail(const String &in_path, const StringName &in_type) {
	const EditorResourcePreview::PreviewItem item = EditorResourcePreview::get_singleton()->get_resource_preview_if_available(in_path);
	if (item.preview.is_valid()) {
		return item.preview;
	}
	if (const Ref<Texture2D> *cached = file_type_icons.getptr(in_type)) {
		return *cached;
	}
	if (has_theme_icon(in_type, EditorStringName(EditorIcons))) {
		const Ref<Texture2D> icon = get_editor_theme_icon(in_type);
		file_type_icons.insert(in_type, icon);
		return icon;
	}
	return *file_type_icons.getptr(CACHED_NAME("__default_icon"));
}
