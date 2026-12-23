/**************************************************************************/
/*  dependency_dialog_support.cpp                                         */

#include "editor/file_system/dependency_dialog_support.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/margin_container.h"

namespace DependencyDialogs {

LocalVector<PathSetting> read_path_settings() {
	LocalVector<PathSetting> settings;
	for (const StringName &name : FileSystemDock::get_singleton()->get_path_project_settings()) {
		settings.push_back({ name, ResourceUID::ensure_path(GET_PROJECT_SETTING(name)) });
	}
	return settings;
}

void setup_replacement_search(EditorFileDialog *in_dialog, const String &in_file, const String &in_type) {
	in_dialog->set_title(vformat(TTR("Search Replacement For: %s"), in_file.get_file()));
	// The dialog falls back to the closest folder that still exists.
	in_dialog->set_current_dir(in_file.get_base_dir());

	in_dialog->clear_filters();
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type(in_type, &extensions);
	for (const String &extension : extensions) {
		in_dialog->add_filter("*." + extension);
	}
}

MarginContainer *add_borderless_margin(Control *in_parent) {
	MarginContainer *margin = heap_new(MarginContainer);
	margin->set_theme_type_variation("NoBorderHorizontalWindow");
	margin->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(margin);
	return margin;
}

} // namespace DependencyDialogs
