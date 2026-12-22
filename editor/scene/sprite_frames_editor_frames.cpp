/**************************************************************************/
/*  sprite_frames_editor_frames.cpp                                       */

#include "sprite_frames_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_string_names.h"
#include "editor/scene/sprite_frames_editor_rules.h"
#include "editor/scene/sprite_frames_editor_undo.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/popup_menu.h"

void SpriteFramesEditor::_fill_texture_filters(EditorFileDialog *in_picker) {
	in_picker->clear_filters();
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("Texture2D", &extensions);
	for (const String &extension : extensions) {
		in_picker->add_filter("*." + extension);
	}
}

void SpriteFramesEditor::_load_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	_fill_texture_filters(file);
	file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
	file->popup_file_dialog();
}

void SpriteFramesEditor::_file_load_request(const Vector<String> &in_path, int in_at_pos) {
	RETURN_IF(!frames->has_animation(edited_anim));

	Vector<Ref<Texture2D>> textures;
	for (const String &path : in_path) {
		const Ref<Texture2D> texture = ResourceLoader::load(path);
		if (texture.is_null()) {
			dialog->set_text(TTRC("ERROR: Couldn't load frame resource!"));
			dialog->set_title(TTRC("Error!"));
			dialog->set_ok_button_text(TTRC("Close"));
			dialog->popup_centered();
			return;
		}
		textures.push_back(texture);
	}
	if (textures.is_empty()) {
		return;
	}

	const int first_new = frames->get_frame_count(edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Add Frame"));
	for (int i = 0; i < textures.size(); i++) {
		undo.do_frames("add_frame", edited_anim, textures[i], 1.0, in_at_pos == -1 ? -1 : in_at_pos + i);
		undo.undo_frames("remove_frame", edited_anim, in_at_pos == -1 ? first_new : in_at_pos);
	}
	undo.commit();
}

void SpriteFramesEditor::_copy_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	const Vector<int> chosen = frame_tools.list->get_selected_items();
	if (chosen.is_empty()) {
		return;
	}

	Ref<ClipboardSpriteFrames> clipboard = heap_new(ClipboardSpriteFrames);
	for (const int index : chosen) {
		const Ref<Texture2D> texture = frames->get_frame_texture(edited_anim, index);
		if (texture.is_null()) {
			continue;
		}
		clipboard->frames.push_back({ texture, frames->get_frame_duration(edited_anim, index) });
	}
	EditorSettings::get_singleton()->set_resource_clipboard(clipboard);
}

void SpriteFramesEditor::_paste_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	const Ref<ClipboardSpriteFrames> clipboard_frames = EditorSettings::get_singleton()->get_resource_clipboard();
	if (clipboard_frames.is_valid()) {
		_paste_frame_array(clipboard_frames);
		return;
	}

	const Ref<Texture2D> texture = EditorSettings::get_singleton()->get_resource_clipboard();
	if (texture.is_valid()) {
		_paste_texture(texture);
	}
}

void SpriteFramesEditor::_paste_frame_array(const Ref<ClipboardSpriteFrames> &in_clipboard_frames) {
	if (in_clipboard_frames->frames.is_empty()) {
		return;
	}

	const int first_new = frames->get_frame_count(edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Paste Frame(s)"));
	for (const ClipboardSpriteFrames::Frame &frame : in_clipboard_frames->frames) {
		undo.do_frames("add_frame", edited_anim, frame.texture, frame.duration);
		undo.undo_frames("remove_frame", edited_anim, first_new);
	}
	undo.commit();
}

void SpriteFramesEditor::_paste_texture(const Ref<Texture2D> &in_texture) {
	const int first_new = frames->get_frame_count(edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Paste Texture"));
	undo.do_frames("add_frame", edited_anim, in_texture, 1.0f);
	undo.undo_frames("remove_frame", edited_anim, first_new);
	undo.commit();
}

void SpriteFramesEditor::_empty_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	const Vector<int> chosen = frame_tools.list->get_selected_items();
	int at = frames->get_frame_count(edited_anim);
	if (!chosen.is_empty()) {
		at = chosen[0];
		selection.clear();
		selection.push_back(at + 1);
	}
	_insert_empty_frame(at);
}

void SpriteFramesEditor::_empty2_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	const Vector<int> chosen = frame_tools.list->get_selected_items();
	int last = frames->get_frame_count(edited_anim);
	if (!chosen.is_empty()) {
		last = chosen[chosen.size() - 1];
		selection.clear();
		selection.push_back(last);
	}
	_insert_empty_frame(last + 1);
}

void SpriteFramesEditor::_insert_empty_frame(int in_at) {
	const Ref<Texture2D> nothing;
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Add Empty"));
	undo.do_frames("add_frame", edited_anim, nothing, 1.0, in_at);
	undo.undo_frames("remove_frame", edited_anim, in_at);
	undo.commit();
}

void SpriteFramesEditor::_up_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));
	_move_selected_frames(-1);
}

void SpriteFramesEditor::_down_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));
	_move_selected_frames(1);
}

void SpriteFramesEditor::_move_selected_frames(int in_delta) {
	const Vector<int> chosen = frame_tools.list->get_selected_items();
	if (!SpriteFramesRules::can_move(chosen, frames->get_frame_count(edited_anim), in_delta)) {
		return;
	}

	const SpriteFramesRules::FrameMove move = SpriteFramesRules::plan_move(chosen, in_delta);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Move Frame"));
	for (const SpriteFramesRules::MoveStep &step : move.steps) {
		// Both sides read the frames now, before any step of the move has run.
		undo.do_frames("set_frame", edited_anim, step.slot, frames->get_frame_texture(edited_anim, step.from), frames->get_frame_duration(edited_anim, step.from));
		undo.undo_frames("set_frame", edited_anim, step.slot, frames->get_frame_texture(edited_anim, step.slot), frames->get_frame_duration(edited_anim, step.slot));
	}
	selection = move.selection;
	undo.commit();
}

void SpriteFramesEditor::_delete_pressed() {
	RETURN_IF(!frames->has_animation(edited_anim));

	const Vector<int> chosen = frame_tools.list->get_selected_items();
	if (chosen.is_empty()) {
		return;
	}

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Delete Resource"));
	for (int i = 0; i < chosen.size(); i++) {
		// Earlier removals shift the later frames down, so the do side subtracts the count removed so far.
		undo.do_frames("remove_frame", edited_anim, chosen[i] - i);
		undo.undo_frames("add_frame", edited_anim, frames->get_frame_texture(edited_anim, chosen[i]), frames->get_frame_duration(edited_anim, chosen[i]), chosen[i]);
	}
	undo.commit();
}

void SpriteFramesEditor::_frame_duration_changed(double in_value) {
	if (frames.is_null() || updating || selection.is_empty()) {
		return;
	}

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Set Frame Duration"), UndoRedo::MERGE_ENDS);
	for (const int index : selection) {
		const Ref<Texture2D> texture = frames->get_frame_texture(edited_anim, index);
		undo.do_frames("set_frame", edited_anim, index, texture, in_value);
		undo.undo_frames("set_frame", edited_anim, index, texture, frames->get_frame_duration(edited_anim, index));
	}
	undo.commit();
}

void SpriteFramesEditor::_frame_list_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || !button->is_pressed()) {
		return;
	}

	const MouseButton which = button->get_button_index();
	if (button->is_ctrl_pressed() && (which == MouseButton::WHEEL_UP || which == MouseButton::WHEEL_DOWN)) {
		if (which == MouseButton::WHEEL_UP) {
			_zoom_in();
		} else {
			_zoom_out();
		}
		// The list would scroll as well if it saw the wheel event.
		accept_event();
		return;
	}
	if (which == MouseButton::RIGHT) {
		_open_frame_menu(button->get_position());
	}
}

void SpriteFramesEditor::_open_frame_menu(const Point2 &in_position) {
	right_clicked_frame = frame_tools.list->get_item_at_position(in_position, true);
	if (right_clicked_frame == -1 || frames->get_frame_texture(edited_anim, right_clicked_frame).is_null()) {
		return;
	}

	if (!menu) {
		menu = heap_new(PopupMenu);
		add_child(menu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &SpriteFramesEditor::_menu_selected));
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ShowInFileSystem")), TTRC("Show in FileSystem"), MENU_SHOW_IN_FILESYSTEM);
	}
	menu->set_position(get_screen_position() + get_local_mouse_position());
	menu->popup();
}

void SpriteFramesEditor::_menu_selected(int in_id_arg) {
	if (in_id_arg != MENU_SHOW_IN_FILESYSTEM) {
		return;
	}

	const Ref<Texture2D> texture = frames->get_frame_texture(edited_anim, right_clicked_frame);
	if (texture.is_null()) {
		return;
	}
	// An atlas frame is shown through the image it is cut from.
	FileSystemDock::get_singleton()->navigate_to_path(SpriteFramesRules::source_path(texture));
}

void SpriteFramesEditor::_frame_list_item_selected(int in_index, bool in_selected) {
	if (updating) {
		return;
	}

	selection = frame_tools.list->get_selected_items();
	if (selection.is_empty() || !in_selected) {
		return;
	}

	updating = true;
	frame_tools.duration->set_value(frames->get_frame_duration(edited_anim, selection[0]));
	updating = false;
}

void SpriteFramesEditor::_set_thumbnail_size(int in_size) {
	frame_tools.list->set_fixed_column_width(in_size * 3 / 2);
	frame_tools.list->set_fixed_icon_size(Size2(in_size, in_size));
}

void SpriteFramesEditor::_zoom_in() {
	// With no frames there is nothing to zoom.
	if (frames->get_frame_count(edited_anim) <= 0) {
		return;
	}
	if (thumbnail_zoom.level < thumbnail_zoom.most) {
		thumbnail_zoom.level *= ZOOM_STEP;
		_set_thumbnail_size(int(thumbnail_default_size * thumbnail_zoom.level));
	}
}

void SpriteFramesEditor::_zoom_out() {
	if (frames->get_frame_count(edited_anim) <= 0) {
		return;
	}
	if (thumbnail_zoom.level > thumbnail_zoom.least) {
		thumbnail_zoom.level /= ZOOM_STEP;
		_set_thumbnail_size(int(thumbnail_default_size * thumbnail_zoom.level));
	}
}

void SpriteFramesEditor::_zoom_reset() {
	// Editor scales below 100% keep the full size, because shrinking blurs pixel art.
	thumbnail_zoom.level = MAX(1.0f, EDSCALE);
	_set_thumbnail_size(thumbnail_default_size);
}
