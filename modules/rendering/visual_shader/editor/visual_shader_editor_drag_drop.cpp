/**************************************************************************/
/*  visual_shader_editor_drag_drop.cpp                                    */

#include "visual_shader_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

namespace {
// Controls report this point while the drag is being cancelled.
bool is_cancel_point(const Point2 &in_point) {
	return in_point == Vector2(Math::INF, Math::INF);
}
} //namespace

Variant VisualShaderEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	if (is_cancel_point(in_point) || in_from != members) {
		return Variant();
	}

	const TreeItem *item = members->get_item_at_position(in_point);
	if (!item || !item->has_meta("id")) {
		return Variant();
	}

	Label *drag_label = heap_new(Label);
	drag_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	drag_label->set_text(item->get_text(0));
	drag_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_drag_preview(drag_label);

	Dictionary payload;
	payload["id"] = item->get_meta("id");
	return payload;
}

bool VisualShaderEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (is_cancel_point(in_point) || in_from != graph) {
		return false;
	}
	const Dictionary payload = in_data_arg;
	return payload.has("id") || payload.has("files");
}

int VisualShaderEditor::_option_for_dropped_type(const String &in_type) const {
	if (in_type == "CurveTexture") {
		return curve_node_option_idx;
	}
	if (in_type == "CurveXYZTexture") {
		return curve_xyz_node_option_idx;
	}
	if (in_type == "Texture2DArray") {
		return texture2d_array_node_option_idx;
	}
	if (in_type == "Cubemap") {
		return cubemap_node_option_idx;
	}

	const StringName parent = ClassRegistry::get_parent_class(in_type);
	if (parent == "Texture2D") {
		return texture2d_node_option_idx;
	}
	if (parent == "Texture3D") {
		return texture3d_node_option_idx;
	}

	const VisualShader::Type stage = get_current_shader_type();
	const bool emits_in_start = stage == VisualShader::TYPE_START || stage == VisualShader::TYPE_START_CUSTOM;
	if (in_type == "Mesh" && emits_in_start && visual_shader->get_mode() == Shader::MODE_PARTICLES) {
		return mesh_emitter_option_idx;
	}
	return -1;
}

void VisualShaderEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (is_cancel_point(in_point) || in_from != graph) {
		return;
	}

	const Dictionary payload = in_data_arg;
	if (payload.has("id")) {
		const int option_index = payload["id"];
		saved_node_pos = in_point;
		saved_node_pos_dirty = true;
		_add_node(option_index, add_options[option_index].ops);
		return;
	}
	if (!payload.has("files")) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Add Node(s) to Visual Shader"));
	if (payload["files"].get_type() == Variant::PACKED_STRING_ARRAY) {
		const PackedStringArray paths = payload["files"];
		// Each dropped file gets its own row so the new nodes do not overlap.
		for (int i = 0; i < paths.size(); i++) {
			const int option_index = _option_for_dropped_type(ResourceLoader::get_resource_type(paths[i]));
			if (option_index < 0) {
				continue;
			}
			saved_node_pos = in_point + Vector2(0, i * 250 * EDSCALE);
			saved_node_pos_dirty = true;
			_add_node(option_index, {}, paths[i], i);
		}
	}
	history->commit_action();
}
