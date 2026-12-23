/**************************************************************************/
/*  animation_library_editor.h                                            */

#pragma once

#include "core/containers/vector.h"
#include "editor/animation/animation_library_folding.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/animation/animation_mixer.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

class AnimationMixer;
class EditorFileDialog;

// Lists the animation libraries of one mixer, and adds, loads, saves, renames
// and removes them and their animations.
class AnimationLibraryEditor : public AcceptDialog {
	ORBLIT_CLASS(AnimationLibraryEditor, AcceptDialog)

	// The buttons at the end of a library or animation row.
	enum RowButton {
		BUTTON_ADD,
		BUTTON_LOAD,
		BUTTON_PASTE,
		BUTTON_COPY,
		BUTTON_FILE,
		BUTTON_DELETE,
	};

	// The file menu. It serves whichever of the two the row holds.
	enum FileMenu {
		FILE_MENU_SAVE,
		FILE_MENU_SAVE_AS,
		FILE_MENU_MAKE_UNIQUE,
		FILE_MENU_OPEN_IN_INSPECTOR,
	};

	// What the files picked in the file dialog are for.
	enum class FileTask {
		ADD_LIBRARIES,
		ADD_ANIMATIONS,
		SAVE_LIBRARY,
		SAVE_ANIMATION,
	};

	AnimationMixer *mixer = nullptr;
	// Set while a rename commits, so the tree keeps the row being edited.
	bool updating = false;

	FileTask file_task = FileTask::ADD_ANIMATIONS;
	// The target of the file menu. No animation means the library itself.
	StringName file_dialog_library;
	StringName file_dialog_animation;
	// What the name dialog and the load button add to.
	bool adding_animation = false;
	StringName adding_animation_to_library;

	Button *new_library_button = nullptr;
	Button *load_library_button = nullptr;
	Tree *tree = nullptr;
	PopupMenu *file_popup = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	AcceptDialog *error_dialog = nullptr;
	ConfirmationDialog *add_library_dialog = nullptr;
	LineEdit *add_library_name = nullptr;
	Label *add_library_validate = nullptr;

	void _build_name_dialog();
	Control *_build_contents();
	void _build_tree(Control *p_parent);

	void _show_error(const String &p_message);
	[[nodiscard]] String _edited_scene_path() const;
	void _commit_with_refresh(EditorUndoRedoManager *p_undo_redo);
	void _commit_keeping_tree(EditorUndoRedoManager *p_undo_redo);

	// The tree.
	void _add_library_row(TreeItem *p_root, const StringName &p_name, bool p_folded);
	void _add_animation_row(TreeItem *p_library_row, const StringName &p_name, const Ref<Animation> &p_animation, bool p_locked);
	void _item_renamed();
	[[nodiscard]] bool _rename_library(const String &p_from, const String &p_to);
	[[nodiscard]] bool _rename_animation(const StringName &p_library, const String &p_from, const String &p_to);
	[[nodiscard]] animation_library_folding::Entry _folding_entry() const;
	void _store_folding(TreeItem *p_row);

	// Row buttons and the name dialog.
	void _button_pressed(TreeItem *p_row, int p_column, int p_button, MouseButton p_mouse_button);
	void _library_button_pressed(TreeItem *p_row, int p_button);
	void _animation_button_pressed(TreeItem *p_row, int p_button);
	void _show_file_menu(TreeItem *p_row);
	void _ask_for_library();
	void _ask_for_name();
	void _add_library_validate(const String &p_name);
	void _add_library_confirm();
	void _add_animation(const Ref<AnimationLibrary> &p_library, const String &p_name, const Ref<Animation> &p_animation);
	void _paste_animation(const Ref<AnimationLibrary> &p_library);
	void _remove_library(const StringName &p_name, const Ref<AnimationLibrary> &p_library);
	void _remove_animation(const Ref<AnimationLibrary> &p_library, const StringName &p_name, const Ref<Animation> &p_animation);

	// The file menu and the file dialog.
	void _file_popup_selected(int p_action);
	void _library_file_action(const Ref<AnimationLibrary> &p_library, int p_action);
	void _animation_file_action(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation, int p_action);
	void _make_library_unique(const Ref<AnimationLibrary> &p_library);
	void _make_animation_unique(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation);
	void _save_library_as(const Ref<AnimationLibrary> &p_library);
	void _save_animation_as(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation);
	void _load_library();
	void _open_for_loading(const String &p_type, FileTask p_task);
	void _suggest_save_path(const String &p_current_path, const String &p_new_name);
	void _filter_by_type(const String &p_type);
	void _popup_file_dialog(FileTask p_task);
	void _load_file(const String &p_path);
	void _save_to(const Ref<Resource> &p_resource, const String &p_path, const String &p_label);
	void _load_files(const PackedStringArray &p_paths);
	void _add_libraries_from(const PackedStringArray &p_paths);
	void _add_animations_from(const PackedStringArray &p_paths);
	void _finish_import(bool p_added, const String &p_refusal);

protected:
	void _notification(int p_what);
	void _update_editor(Object *p_mixer);
	virtual void shortcut_input(const Ref<InputEvent> &p_event) override;
	static void register_members();

public:
	void set_animation_mixer(Object *p_mixer);
	void show_dialog();
	void update_tree();
	AnimationLibraryEditor();
};
