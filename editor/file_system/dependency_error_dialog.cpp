/**************************************************************************/
/*  dependency_error_dialog.cpp                                           */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/dependency_dialog_support.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"

namespace {

// Reads each owner's dependencies once while the dialog is checked.
class OwnerDependencyScan final {
	HashMap<String, LocalVector<String>> stored_paths;
	bool found_broken = false;

	void _read(const String &in_owner) {
		List<String> dependencies;
		ResourceLoader::get_dependencies(in_owner, &dependencies);
		LocalVector<String> &paths = stored_paths[in_owner];
		for (const String &dependency : dependencies) {
			found_broken = found_broken || !FileAccess::exists(DependencyRules::get_resolved_path(dependency));
			paths.push_back(DependencyRules::get_stored_path(dependency));
		}
	}

public:
	// True when an owner listed under the missing file still points at it.
	bool is_still_referenced(TreeItem *in_missing) {
		const String missing_path = String(in_missing->get_metadata(0)).get_slice("::", 0);
		for (TreeItem *owner = in_missing->get_first_child(); owner; owner = owner->get_next()) {
			const String owner_path = owner->get_metadata(0);
			if (!stored_paths.has(owner_path)) {
				_read(owner_path);
			}
			if (stored_paths[owner_path].has(missing_path)) {
				return true;
			}
		}
		return false;
	}

	// Whether any owner read so far has a dependency that does not exist.
	[[nodiscard]] bool has_broken() const { return found_broken; }
};

} // namespace

DependencyErrorDialog::DependencyErrorDialog() {
	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);

	files = heap_new(Tree);
	files->set_columns(2);
	files->set_column_expand(1, false);
	files->set_select_mode(Tree::SELECT_ROW);
	files->set_hide_root(true);
	files->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	files->connect("button_clicked", member_callable(this, &DependencyErrorDialog::_on_files_button_clicked));
	rows->add_margin_child(TTRC("Load failed due to missing dependencies:"), files, true);

	Label *question = heap_new(Label(TTRC("Which action should be taken?")));
	question->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	rows->add_child(question);

	set_cancel_button_text(TTRC("Close"));
	set_min_size(Size2(500, 320) * EDSCALE);
}

void DependencyErrorDialog::show(const String &in_for_file, const HashMap<String, HashSet<String>> &in_report) {
	for_file = in_for_file;
	// TRANSLATORS: The placeholder is a filename.
	set_title(vformat(TTR("Error loading: %s"), in_for_file.get_file()));

	// The report is keyed by owner. The tree is keyed by missing file.
	HashMap<String, HashSet<String>> missing_to_owners;
	for (const KeyValue<String, HashSet<String>> &owner : in_report) {
		for (const String &missing : owner.value) {
			missing_to_owners[missing].insert(owner.key);
		}
	}

	files->clear();
	TreeItem *root = files->create_item(nullptr);
	for (const KeyValue<String, HashSet<String>> &missing : missing_to_owners) {
		_add_missing_item(root, missing.key, missing.value);
	}

	set_ok_button_text(TTRC("Open Anyway"));
	popup_centered();
}

void DependencyErrorDialog::_add_missing_item(TreeItem *in_root, const String &in_missing, const HashSet<String> &in_owners) {
	TreeItem *item = in_root->create_child();
	item->set_metadata(0, in_missing);
	item->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
	item->set_text(0, in_missing.get_slice("::", 0));
	item->set_icon(0, EditorNode::get_singleton()->get_class_icon(in_missing.get_slice("::", 1)));
	item->set_icon(1, get_editor_theme_icon(CACHED_NAME("ImportFail")));
	item->add_button(1, get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog")), BUTTON_ID_SEARCH, false, TTRC("Search"));
	item->set_collapsed(true);

	for (const String &owner : in_owners) {
		_add_referrer_item(item, owner);
	}
}

void DependencyErrorDialog::_add_referrer_item(TreeItem *in_parent, const String &in_owner) {
	TreeItem *item = in_parent->create_child();
	item->set_metadata(0, in_owner);
	item->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
	// TRANSLATORS: The placeholder is a file path.
	item->set_text(0, vformat(TTR("Referenced by %s"), in_owner));
	item->add_button(1, files->get_editor_theme_icon(CACHED_NAME("Edit")), BUTTON_ID_OPEN_DEPS_EDITOR, false, TTRC("Fix Dependencies"));
}

void DependencyErrorDialog::ok_pressed() {
	EditorNode::get_singleton()->load_scene_or_resource(for_file, !errors_fixed);
}

void DependencyErrorDialog::_on_files_button_clicked(TreeItem *in_item, int in_column, int in_id, MouseButton in_button) {
	switch (in_id) {
		case BUTTON_ID_SEARCH:
			_search_replacement(in_item);
			break;
		case BUTTON_ID_OPEN_DEPS_EDITOR:
			_open_dependency_editor(in_item->get_metadata(0));
			break;
	}
}

void DependencyErrorDialog::_search_replacement(TreeItem *in_item) {
	if (!replacement_file_dialog) {
		replacement_file_dialog = heap_new(EditorFileDialog);
		replacement_file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
		replacement_file_dialog->connect("file_selected", member_callable(this, &DependencyErrorDialog::_on_replacement_file_selected));
		add_child(replacement_file_dialog);
	}

	replacing_item = in_item;
	const String missing = in_item->get_metadata(0);
	DependencyDialogs::setup_replacement_search(replacement_file_dialog, missing.get_slice("::", 0), missing.get_slice("::", 1));
	replacement_file_dialog->popup_file_dialog();
}

void DependencyErrorDialog::_open_dependency_editor(const String &in_owner) {
	if (!deps_editor) {
		deps_editor = heap_new(DependencyEditor);
		deps_editor->connect(SCENE_NAME(visibility_changed), member_callable(this, &DependencyErrorDialog::_check_for_resolved));
		add_child(deps_editor);
	}
	deps_editor->edit(in_owner);
}

void DependencyErrorDialog::_on_replacement_file_selected(const String &in_path) {
	const String missing_path = String(replacing_item->get_metadata(0)).get_slice("::", 0);
	for (TreeItem *owner = replacing_item->get_first_child(); owner; owner = owner->get_next()) {
		ResourceLoader::rename_dependencies(owner->get_metadata(0), { { missing_path, in_path } });
	}
	_check_for_resolved();
}

void DependencyErrorDialog::_check_for_resolved() {
	// The dependency editor also reports when it opens. Wait until it closes.
	if (deps_editor && deps_editor->is_visible()) {
		return;
	}

	OwnerDependencyScan scan;
	for (TreeItem *missing = files->get_root()->get_first_child(); missing; missing = missing->get_next()) {
		const bool referenced = scan.is_still_referenced(missing);
		missing->set_icon(1, get_editor_theme_icon(referenced ? CACHED_NAME("ImportFail") : CACHED_NAME("ImportCheck")));
	}
	errors_fixed = !scan.has_broken();
	set_ok_button_text(errors_fixed ? TTRC("Open") : TTRC("Open Anyway"));
}
