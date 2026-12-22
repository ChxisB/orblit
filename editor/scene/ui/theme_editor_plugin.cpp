/**************************************************************************/
/*  theme_editor_plugin.cpp                                               */

#include "theme_editor_plugin.h"

#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"

void add_theme_type_rename(EditorUndoRedoManager *in_undo_redo, Theme *in_theme, const String &in_old_type, const String &in_new_type) {
	in_undo_redo->add_do_method(in_theme, "rename_type", in_old_type, in_new_type);
	in_undo_redo->add_undo_method(in_theme, "rename_type", in_new_type, in_old_type);

	// Some renames cut type variation links, and reversing the rename does not bring the links back.
	// These are a rename to an empty name and a rename of a variation to the name of a built-in class.
	const StringName old_base_type = in_theme->get_type_variation_base(in_old_type);
	const bool empties_name = !in_old_type.is_empty() && in_new_type.is_empty();
	const bool takes_class_name = old_base_type != StringName() && ClassRegistry::class_exists(in_new_type);
	if (!empties_name && !takes_class_name) {
		return;
	}

	if (old_base_type != StringName()) {
		in_undo_redo->add_undo_method(in_theme, "set_type_variation", in_old_type, old_base_type);
	}

	List<StringName> variations_of_old_type;
	in_theme->get_type_variation_list(in_old_type, &variations_of_old_type);
	for (const StringName &variation : variations_of_old_type) {
		in_undo_redo->add_undo_method(in_theme, "set_type_variation", variation, in_old_type);
	}
}

Ref<Texture2D> get_theme_type_icon(const StringName &in_type, const Ref<Texture2D> &in_empty_type_icon) {
	if (in_type == StringName()) {
		return in_empty_type_icon;
	}
	return EditorNode::get_singleton()->get_class_icon(in_type, "NodeDisabled");
}

Control *ThemeItemLabel::make_custom_tooltip(const String &in_text) const {
	return EditorHelpBitTooltip::make_tooltip(const_cast<ThemeItemLabel *>(this), in_text);
}

void ThemeEditorPlugin::edit(Object *in_object) {
	theme_editor->edit(Ref<Theme>(in_object));
}

bool ThemeEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<Theme>(in_object) != nullptr;
}

void ThemeEditorPlugin::make_visible(bool in_visible) {
	if (!in_visible) {
		theme_editor->close();
		return;
	}
	theme_editor->make_visible();
}

// The editor stays open while it holds a theme, even if nothing else is selected.
bool ThemeEditorPlugin::can_auto_hide() const {
	return theme_editor->theme.is_null();
}

ThemeEditorPlugin::ThemeEditorPlugin() {
	theme_editor = heap_new(ThemeEditor);
	// The dock needs to know its plugin before the dock manager shows it.
	theme_editor->plugin = this;
	EditorDockManager::get_singleton()->add_dock(theme_editor);
	// The dock starts closed. Editing a theme opens it.
	theme_editor->close();
}
