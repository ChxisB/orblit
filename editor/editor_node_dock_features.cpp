/**************************************************************************/
/*  editor_node_dock_features.cpp                                         */

#include "core/config/engine.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/history_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/editor_node.h"
#include "editor/run/game_view_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_feature_profile.h"

void EditorNode::_feature_profile_changed() {
	const Ref<EditorFeatureProfile> profile = feature_profile_manager->get_current_profile();
	const bool in_recovery_mode = Engine::get_singleton()->is_recovery_mode_hint();

	if (profile.is_null()) {
		// Without a profile every dock is available.
		EditorDock *const all_docks[] = {
			ImportDock::get_singleton(),
			SignalsDock::get_singleton(),
			GroupsDock::get_singleton(),
			FileSystemDock::get_singleton(),
			history_dock,
			Entity3DEditor::get_singleton(),
			ScriptEditor::get_singleton(),
		};
		for (EditorDock *dock : all_docks) {
			editor_dock_manager->set_dock_enabled(dock, true);
		}
		if (!in_recovery_mode && GameView::get_dock()) {
			editor_dock_manager->set_dock_enabled(GameView::get_dock(), true);
		}
		editor_dock_manager->update_docks_menu();
		return;
	}

	const auto is_allowed = [&profile](auto in_feature) {
		return !profile->is_feature_disabled(in_feature);
	};
	// The Import dock is useless without the FileSystem dock, so it follows that dock as well.
	const bool filesystem_allowed = is_allowed(EditorFeatureProfile::FEATURE_FILESYSTEM_DOCK);
	struct DockSwitch {
		EditorDock *dock;
		bool enabled;
	};
	const DockSwitch switches[] = {
		{ SignalsDock::get_singleton(), is_allowed(EditorFeatureProfile::FEATURE_SIGNALS_DOCK) },
		{ GroupsDock::get_singleton(), is_allowed(EditorFeatureProfile::FEATURE_GROUPS_DOCK) },
		{ FileSystemDock::get_singleton(), filesystem_allowed },
		{ ImportDock::get_singleton(), filesystem_allowed && is_allowed(EditorFeatureProfile::FEATURE_IMPORT_DOCK) },
		{ history_dock, is_allowed(EditorFeatureProfile::FEATURE_HISTORY_DOCK) },
		{ Entity3DEditor::get_singleton(), is_allowed(EditorFeatureProfile::FEATURE_3D) },
		{ ScriptEditor::get_singleton(), is_allowed(EditorFeatureProfile::FEATURE_SCRIPT) },
	};
	for (const DockSwitch &entry : switches) {
		editor_dock_manager->set_dock_enabled(entry.dock, entry.enabled);
	}
	if (!in_recovery_mode) {
		editor_dock_manager->set_dock_enabled(GameView::get_dock(), is_allowed(EditorFeatureProfile::FEATURE_GAME));
	}
	editor_dock_manager->update_docks_menu();
}
