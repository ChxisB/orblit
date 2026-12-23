/**************************************************************************/
/*  tile_map_layer_editor_rules.cpp                                       */

#include "tile_map_layer_editor_rules.h"

#include "../tile_set.h"

#include "core/math/math_funcs.h"

namespace TileMapLayerEditorRules {

Stroke stroke_for_press(Tool in_tool, bool in_picker_pressed, bool in_ctrl, bool in_shift) {
	if (in_picker_pressed || (in_ctrl && !in_shift)) {
		return Stroke::PICK;
	}
	return drawing_stroke_for_tool(in_tool, in_ctrl, in_shift);
}

Stroke drawing_stroke_for_tool(Tool in_tool, bool in_ctrl, bool in_shift) {
	const bool paint = in_tool == Tool::PAINT;
	if (paint && !in_ctrl && !in_shift) {
		return Stroke::PAINT;
	}
	if (in_tool == Tool::LINE || (paint && in_shift && !in_ctrl)) {
		return Stroke::LINE;
	}
	if (in_tool == Tool::RECT || (paint && in_shift && in_ctrl)) {
		return Stroke::RECT;
	}
	return in_tool == Tool::BUCKET ? Stroke::BUCKET : Stroke::NONE;
}

Vector2i transformed_cell(PatternTransform in_transform, const Vector2i &in_cell, const Vector2i &in_size) {
	switch (in_transform) {
		case PatternTransform::ROTATE_LEFT:
			return Vector2i(in_cell.y, in_size.x - in_cell.x - 1);
		case PatternTransform::ROTATE_RIGHT:
			return Vector2i(in_size.y - in_cell.y - 1, in_cell.x);
		case PatternTransform::FLIP_H:
			return Vector2i(in_size.x - in_cell.x - 1, in_cell.y);
		case PatternTransform::FLIP_V:
			return Vector2i(in_cell.x, in_size.y - in_cell.y - 1);
	}
	return Vector2i();
}

int transformed_alternative(int in_alternative_id, PatternTransform in_transform) {
	bool flip_h = in_alternative_id & TileSetAtlasSource::TRANSFORM_FLIP_H;
	bool flip_v = in_alternative_id & TileSetAtlasSource::TRANSFORM_FLIP_V;
	bool transpose = in_alternative_id & TileSetAtlasSource::TRANSFORM_TRANSPOSE;

	switch (in_transform) {
		case PatternTransform::ROTATE_LEFT: // (h, v, t) -> (v, !h, !t)
			std::swap(flip_h, flip_v);
			flip_v = !flip_v;
			transpose = !transpose;
			break;
		case PatternTransform::ROTATE_RIGHT: // (h, v, t) -> (!v, h, !t)
			std::swap(flip_h, flip_v);
			flip_h = !flip_h;
			transpose = !transpose;
			break;
		case PatternTransform::FLIP_H:
			flip_h = !flip_h;
			break;
		case PatternTransform::FLIP_V:
			flip_v = !flip_v;
			break;
	}

	return TileSetAtlasSource::alternative_no_transform(in_alternative_id) |
			int(flip_h) * TileSetAtlasSource::TRANSFORM_FLIP_H |
			int(flip_v) * TileSetAtlasSource::TRANSFORM_FLIP_V |
			int(transpose) * TileSetAtlasSource::TRANSFORM_TRANSPOSE;
}

Vector2i wrapped_pattern_cell(const Vector2i &in_offset, const Vector2i &in_pattern_size) {
	// The remainder keeps the sign of the offset, so a negative one is lifted by one pattern size.
	Vector2i wrapped = in_offset % in_pattern_size;
	if (wrapped.x < 0) {
		wrapped.x += in_pattern_size.x;
	}
	if (wrapped.y < 0) {
		wrapped.y += in_pattern_size.y;
	}
	return wrapped;
}

namespace {
float edge_fade(int in_position, int in_size, int in_fading) {
	const float from_start = CLAMP(Math::inverse_lerp(0.0f, (float)in_fading, (float)in_position), 0.0f, 1.0f);
	const float from_end = CLAMP(Math::inverse_lerp((float)in_size, (float)(in_size - in_fading), (float)(in_position + 1)), 0.0f, 1.0f);
	return MIN(from_start, from_end);
}
} // namespace

float grid_opacity(const Vector2i &in_cell, const Vector2i &in_grid_size, int in_fading) {
	const float faded = MIN(edge_fade(in_cell.x, in_grid_size.x, in_fading), edge_fade(in_cell.y, in_grid_size.y, in_fading));
	return CLAMP(faded + 0.1, 0.0f, 1.0f);
}

Rect2i inclusive_rect(const Vector2i &in_start, const Vector2i &in_end) {
	Rect2i rect = Rect2i(in_start, in_end - in_start).abs();
	rect.size += Vector2i(1, 1);
	return rect;
}

Rect2i terrain_preview_bounds(const RBSet<Vector2i> &in_cells) {
	Rect2i bounds(in_cells.front()->get(), Vector2i());
	for (const Vector2i &cell : in_cells) {
		bounds.expand_to(cell);
	}
	// A rectangle does not hold its far edge, so the last row and column are added.
	bounds.size += Vector2i(1, 1);
	return bounds;
}

Vector2i min_corner(const RBSet<Vector2i> &in_cells) {
	Vector2i corner;
	if (!in_cells.is_empty()) {
		corner = in_cells.front()->get();
	}
	for (const Vector2i &cell : in_cells) {
		corner = corner.min(cell);
	}
	return corner;
}

int combine_picked_source(int in_picked, int in_source) {
	if (in_picked == -1) {
		return in_source;
	}
	return in_picked == in_source ? in_picked : -2;
}

int cycled_index(int in_index, int in_step, int in_count) {
	if (in_count == 0) {
		return 0;
	}
	return Math::posmod(in_index + in_step, in_count);
}

LayerHighlight layer_highlight(bool in_is_edited, bool in_after_edited, int in_layer_z, int in_edited_z) {
	if (in_is_edited) {
		return LayerHighlight::DEFAULT;
	}
	return (in_after_edited || in_layer_z > in_edited_z) ? LayerHighlight::ABOVE : LayerHighlight::BELOW;
}

Rect2i trimmed_to_extent(const Rect2i &in_rect, int in_max_extent) {
	const Vector2i excess = (in_rect.size - Vector2i(in_max_extent, in_max_extent)).max(Vector2i());
	return Rect2i(in_rect.position + excess / 2, in_rect.size - excess);
}

float overlay_fade(const Vector2 &in_tile_screen_size) {
	const real_t shorter_side = MIN(in_tile_screen_size.x, in_tile_screen_size.y);
	return MIN(real_t(1), (shorter_side - 5) / 5);
}

Vector2 missing_tile_icon_size(const Vector2 &in_texture_size, const Vector2i &in_tile_size) {
	const int short_axis = in_texture_size.min_axis_index();
	const int long_axis = (short_axis + 1) % 2;
	Vector2 icon_size;
	icon_size[short_axis] = in_tile_size[short_axis] / 3;
	icon_size[long_axis] = icon_size[short_axis] * in_texture_size[long_axis] / in_texture_size[short_axis];
	return icon_size;
}

} // namespace TileMapLayerEditorRules
