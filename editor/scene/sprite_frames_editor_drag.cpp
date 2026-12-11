/**************************************************************************/
/*  sprite_frames_editor_drag.cpp                                         */

#include "core/input/input.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/scene/sprite_frames_editor_undo.h"

namespace SpriteFramesDrag {

bool are_all_textures(const Vector<String> &in_files) {
	if (in_files.is_empty()) {
		return false;
	}
	for (const String &path : in_files) {
		if (!ClassRegistry::is_parent_class(EditorFileSystem::get_singleton()->get_file_type(path), "Texture2D")) {
			return false;
		}
	}
	return true;
}

} // namespace SpriteFramesDrag

int SpriteFramesEditor::_frame_at_drag_point(const Point2 &in_point) const {
	// An infinite point stands for a drag started from the keyboard, which uses the selection.
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return frame_tools.list->is_anything_selected() ? frame_tools.list->get_selected_items()[0] : -1;
	}
	return frame_tools.list->get_item_at_position(in_point, true);
}

Variant SpriteFramesEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	if (read_only || !frames->has_animation(edited_anim)) {
		return false;
	}

	const int index = _frame_at_drag_point(in_point);
	if (index < 0 || index >= frames->get_frame_count(edited_anim)) {
		return Variant();
	}
	const Ref<Resource> frame = frames->get_frame_texture(edited_anim, index);
	if (frame.is_null()) {
		return Variant();
	}

	Dictionary drag_data = EditorNode::get_singleton()->drag_resource(frame, in_from);
	// Lets the drop tell a reorder inside this list from a frame that comes from elsewhere.
	drag_data["frame"] = index;
	return drag_data;
}

bool SpriteFramesEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (read_only) {
		return false;
	}

	Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type")) {
		return false;
	}
	if (drag_data.has("from") && (Object *)(drag_data["from"]) == frame_tools.list) {
		return true;
	}

	const String type = drag_data["type"];
	if (type == "resource" && drag_data.has("resource")) {
		const Ref<Resource> resource = drag_data["resource"];
		if (Ref<Texture2D>(resource).is_valid()) {
			return true;
		}
	}
	return type == "files" && SpriteFramesDrag::are_all_textures(drag_data["files"]);
}

void SpriteFramesEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	Dictionary drag_data = in_data_arg;
	const int at_pos = _frame_at_drag_point(in_point);
	const String type = drag_data["type"];

	if (type == "resource" && drag_data.has("resource")) {
		const Ref<Resource> resource = drag_data["resource"];
		const Ref<Texture2D> texture = resource;
		if (texture.is_valid()) {
			const bool is_reorder = drag_data.has("from") && (Object *)(drag_data["from"]) == frame_tools.list;
			_drop_texture(texture, is_reorder, drag_data.has("frame") ? int(drag_data["frame"]) : -1, at_pos);
		}
	}

	if (type == "files") {
		const Vector<String> files = drag_data["files"];
		// Holding Ctrl opens the file as a sprite sheet instead of adding it as a frame.
		if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
			_prepare_sprite_sheet(files[0]);
		} else {
			_file_load_request(files, at_pos);
		}
	}
}

void SpriteFramesEditor::_drop_texture(const Ref<Texture2D> &in_texture, bool in_reorder, int in_from_frame, int in_at_pos) {
	const int count = frames->get_frame_count(edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());

	if (!in_reorder) {
		undo.begin(TTR("Add Frame"));
		undo.do_frames("add_frame", edited_anim, in_texture, 1.0, in_at_pos);
		undo.undo_frames("remove_frame", edited_anim, in_at_pos == -1 ? count : in_at_pos);
		undo.commit();
		return;
	}

	const float duration = in_from_frame == -1 ? 1.0f : frames->get_frame_duration(edited_anim, in_from_frame);
	undo.begin(TTR("Move Frame"));
	undo.do_frames("remove_frame", edited_anim, in_from_frame == -1 ? count : in_from_frame);
	undo.do_frames("add_frame", edited_anim, in_texture, duration, in_at_pos);
	undo.undo_frames("remove_frame", edited_anim, in_at_pos == -1 ? count - 1 : in_at_pos);
	undo.undo_frames("add_frame", edited_anim, in_texture, duration, in_from_frame);
	undo.commit();
}
