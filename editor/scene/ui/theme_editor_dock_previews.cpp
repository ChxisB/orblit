/**************************************************************************/
/*  theme_editor_dock_previews.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/tab_bar.h"

void ThemeEditor::_add_preview_button_cbk() {
	preview_scene_dialog->popup_file_dialog();
}

void ThemeEditor::_add_scene_preview(const String &in_path) {
	SceneThemeEditorPreview *scene_preview = heap_new(SceneThemeEditorPreview);
	if (!scene_preview->set_preview_scene(in_path)) {
		heap_delete(scene_preview);
		return;
	}

	_add_preview_tab(scene_preview, in_path.get_file(), get_editor_theme_icon(CACHED_NAME("Prefab")));
	scene_preview->connect("scene_invalidated", member_callable(this, &ThemeEditor::_remove_preview_tab_invalid).bind(scene_preview));
	scene_preview->connect("scene_reloaded", member_callable(this, &ThemeEditor::_update_preview_tab).bind(scene_preview));
}

void ThemeEditor::_preview_scene_dialog_cbk(const String &in_path) {
	_add_scene_preview(in_path);
}

void ThemeEditor::_add_preview_tab(ThemeEditorPreview *in_preview_tab, const String &in_preview_name, const Ref<Texture2D> &in_icon) {
	in_preview_tab->set_preview_theme(theme);
	in_preview_tab->connect("control_picked", member_callable(this, &ThemeEditor::_preview_control_picked));
	preview_tabs_content->add_child(in_preview_tab);

	preview_tabs->add_tab(in_preview_name, in_icon);
	const int new_tab = preview_tabs->get_tab_count() - 1;
	preview_tabs->set_tab_button_icon(new_tab, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("close"), CACHED_NAME("TabBar")));
	preview_tabs->set_current_tab(new_tab);

	_preview_tabs_resized();
}

void ThemeEditor::_change_preview_tab(int in_tab) {
	RETURN_IF_BAD_INDEX_MSG(in_tab, preview_tabs_content->get_child_count(), "Attempting to open a preview tab that doesn't exist.");

	for (int child = 0; child < preview_tabs_content->get_child_count(); child++) {
		Control *page = Object::cast_to<Control>(preview_tabs_content->get_child(child));
		if (page) {
			page->set_visible(child == in_tab);
		}
	}
}

void ThemeEditor::_remove_preview_tab(int in_tab) {
	RETURN_IF_BAD_INDEX_MSG(in_tab, preview_tabs_content->get_child_count(), "Attempting to remove a preview tab that doesn't exist.");

	ThemeEditorPreview *preview = Object::cast_to<ThemeEditorPreview>(preview_tabs_content->get_child(in_tab));
	RETURN_IF_MSG(Object::cast_to<DefaultThemeEditorPreview>(preview), "Attemptying to remove the default preview tab.");
	if (!preview) {
		return;
	}

	// Only previews of scenes have the scene signals.
	const Callable on_invalidated = member_callable(this, &ThemeEditor::_remove_preview_tab_invalid);
	const Callable on_reloaded = member_callable(this, &ThemeEditor::_update_preview_tab);
	preview->disconnect("control_picked", member_callable(this, &ThemeEditor::_preview_control_picked));
	if (preview->is_connected("scene_invalidated", on_invalidated)) {
		preview->disconnect("scene_invalidated", on_invalidated);
	}
	if (preview->is_connected("scene_reloaded", on_reloaded)) {
		preview->disconnect("scene_reloaded", on_reloaded);
	}

	preview_tabs_content->remove_child(preview);
	preview->queue_destroy();

	preview_tabs->remove_tab(in_tab);
	_change_preview_tab(preview_tabs->get_current_tab());
	_preview_tabs_resized();
}

void ThemeEditor::_remove_preview_tab_invalid(Entity *in_tab_control) {
	_remove_preview_tab(in_tab_control->get_index());
}

void ThemeEditor::_update_preview_tab(Entity *in_tab_control) {
	SceneThemeEditorPreview *scene_preview = Object::cast_to<SceneThemeEditorPreview>(in_tab_control);
	if (!scene_preview) {
		return;
	}

	preview_tabs->set_tab_title(in_tab_control->get_index(), scene_preview->get_preview_scene_path().get_file());
	_preview_tabs_resized();
}

void ThemeEditor::_preview_control_picked(String in_class_name) {
	theme_type_editor->select_type(in_class_name);
}

bool ThemeEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary dropped = in_data_arg;
	if (!dropped.has("type") || String(dropped["type"]) != "files") {
		return false;
	}

	const Vector<String> files = dropped["files"];
	return files.size() == 1 && EditorFileSystem::get_singleton()->get_file_type(files[0]) == "Prefab";
}

void ThemeEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary dropped = in_data_arg;
	const Vector<String> files = dropped["files"];
	_add_scene_preview(files[0]);
}

void ThemeEditor::_preview_tabs_resized() {
	const Size2 button_size = Size2(add_preview_button->get_size().x, preview_tabs->get_size().y);

	if (preview_tabs->get_offset_buttons_visible()) {
		// The bar scrolls, so the add button waits at a fixed place beside it.
		if (add_preview_button->get_parent() == preview_tabs) {
			add_preview_button->reparent(add_preview_button_ph);
			add_preview_button->set_rect(Rect2(Point2(), button_size));
		}
		return;
	}

	// Otherwise the button follows the last tab.
	if (add_preview_button->get_parent() == add_preview_button_ph) {
		add_preview_button->reparent(preview_tabs);
	}

	const Rect2 last_tab = preview_tabs->get_tab_rect(preview_tabs->get_tab_count() - 1);
	const int gap = preview_tabs->get_theme_constant(CACHED_NAME("h_separation"));
	const float left_edge = preview_tabs->is_layout_rtl() ? last_tab.position.x - button_size.x - gap : last_tab.position.x + last_tab.size.width + gap;
	add_preview_button->set_rect(Rect2(Point2(left_edge, last_tab.position.y), button_size));
}
