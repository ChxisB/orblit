/**************************************************************************/
/*  tile_atlas_rules.cpp                                                  */

#include "tile_atlas_rules.h"

namespace TileAtlasRules {

namespace {

// Corner multipliers for the frame, clockwise from the top left.
const Vector2 CORNER_FACTORS[4] = { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };

const Vector2i GROWTH_DIRECTIONS[4] = { Vector2i(0, -1), Vector2i(1, 0), Vector2i(0, 1), Vector2i(-1, 0) };

// Indexed by handle number.
const int HANDLE_SIDES[HANDLE_COUNT] = {
	LEFT_BIT | TOP_BIT,
	TOP_BIT,
	TOP_BIT | RIGHT_BIT,
	RIGHT_BIT,
	RIGHT_BIT | BOTTOM_BIT,
	BOTTOM_BIT,
	BOTTOM_BIT | LEFT_BIT,
	LEFT_BIT,
};

Point2 corner_point(const Rect2 &in_frame, int in_slot) {
	return in_frame.position + in_frame.size * CORNER_FACTORS[in_slot % 4];
}

} // namespace

int corner_handle(int in_slot) {
	return in_slot * 2;
}

int edge_handle(int in_slot) {
	return in_slot * 2 + 1;
}

int sides_moved_by(int in_handle) {
	if (in_handle < 0 || in_handle >= HANDLE_COUNT) {
		return 0;
	}
	return HANDLE_SIDES[in_handle];
}

HandleCursor cursor_for_handle(int in_handle) {
	const bool odd_slot = (in_handle / 2) % 2 != 0;
	if (in_handle % 2 == 0) {
		return odd_slot ? HandleCursor::DIAGONAL_BACK : HandleCursor::DIAGONAL_FORWARD;
	}
	return odd_slot ? HandleCursor::HORIZONTAL : HandleCursor::VERTICAL;
}

Vector2i growth_direction(int in_slot) {
	return GROWTH_DIRECTIONS[in_slot % 4];
}

bool can_grow_toward(int in_slot, bool in_has_room, const Vector2i &in_size_in_atlas) {
	const bool vertical_slot = in_slot % 2 == 0;
	const bool can_shrink_other_way = vertical_slot ? in_size_in_atlas.y > 1 : in_size_in_atlas.x > 1;
	return in_has_room || can_shrink_other_way;
}

HandleLayout HandleLayout::around(const Rect2 &in_region, const Size2 &in_handle_size, const bool *in_slot_can_grow) {
	HandleLayout layout;
	layout.frame = in_region.grow_individual(in_handle_size.x, in_handle_size.y, 0, 0);
	layout.handle_size = in_handle_size;
	for (int slot = 0; slot < 4; slot++) {
		layout.slot_can_grow[slot] = in_slot_can_grow[slot];
	}
	return layout;
}

bool HandleLayout::corner_usable(int in_slot) const {
	return slot_can_grow[in_slot] && slot_can_grow[(in_slot + 3) % 4];
}

bool HandleLayout::edge_usable(int in_slot) const {
	return slot_can_grow[in_slot];
}

Rect2 HandleLayout::corner_rect(int in_slot) const {
	return Rect2(corner_point(frame, in_slot), handle_size);
}

Rect2 HandleLayout::edge_rect(int in_slot) const {
	const Point2 from = corner_point(frame, in_slot);
	const Point2 to = corner_point(frame, in_slot + 1);
	return Rect2((from + to) / 2.0, handle_size);
}

int HandleLayout::pick(const Point2 &in_point) const {
	int picked = NO_HANDLE;
	for (int slot = 0; slot < 4; slot++) {
		if (corner_usable(slot) && corner_rect(slot).has_point(in_point)) {
			picked = corner_handle(slot);
		}
		if (edge_usable(slot) && edge_rect(slot).has_point(in_point)) {
			picked = edge_handle(slot);
		}
	}
	return picked;
}

Vector2i clamped_cell(const Vector2i &in_cell, const Vector2i &in_grid_size) {
	return in_cell.maxi(0).min(in_grid_size - Vector2i(1, 1));
}

Rect2i spanned_cells(const Vector2i &in_from, const Vector2i &in_to) {
	Rect2i span = Rect2i(in_from, in_to - in_from).abs();
	span.size += Vector2i(1, 1);
	return span;
}

Rect2i dragged_area(const Vector2i &in_from, const Vector2i &in_to, const Vector2i &in_grid_size) {
	Rect2i area = Rect2i(in_from, in_to - in_from).abs();
	area.set_end((area.get_end() + Vector2i(1, 1)).min(in_grid_size));
	return area;
}

Vector2i cell_origin(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Vector2i &in_cell) {
	return in_margins + (in_cell * (in_cell_size + in_separation));
}

Rect2i cells_in_pixels(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Rect2i &in_cells) {
	const Vector2i gaps = (in_cells.size - Vector2i(1, 1)).maxi(0);
	return Rect2i(cell_origin(in_margins, in_separation, in_cell_size, in_cells.position), in_cells.size * in_cell_size + gaps * in_separation);
}

bool reaches_past_grid(const Vector2i &in_coords, const Vector2i &in_size, const Vector2i &in_grid_size) {
	return (in_coords.x + in_size.x) > in_grid_size.x || (in_coords.y + in_size.y) > in_grid_size.y;
}

Rect2i tile_pixels(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Vector2i &in_coords, const Vector2i &in_size_in_atlas) {
	return Rect2i(cell_origin(in_margins, in_separation, in_cell_size, in_coords), in_cell_size * in_size_in_atlas);
}

bool parse_indexed_name(const String &in_name, const String &in_prefix, int &out_index) {
	if (!in_name.begins_with(in_prefix)) {
		return false;
	}
	const String number = in_name.trim_prefix(in_prefix);
	if (!number.is_valid_int()) {
		return false;
	}
	out_index = number.to_int();
	return true;
}

bool parse_animation_frame_path(const String &in_path, int &out_frame, String &out_field) {
	const Vector<String> parts = in_path.split("/", true, 2);
	if (parts.size() != 2 || !parse_indexed_name(parts[0], "animation_frame_", out_frame)) {
		return false;
	}
	out_field = parts[1];
	return true;
}

bool parse_tile_key(const String &in_property, Vector2i &out_coords) {
	const Vector<String> head = in_property.split("/", true, 1);
	if (head.is_empty()) {
		return false;
	}
	const Vector<String> pair = head[0].split(":");
	if (pair.size() != 2 || !pair[0].is_valid_int() || !pair[1].is_valid_int()) {
		return false;
	}
	out_coords = Vector2i(pair[0].to_int(), pair[1].to_int());
	return true;
}

bool is_alternative_key(const String &in_property, int in_alternative) {
	const Vector<String> parts = in_property.split("/", true, 2);
	return parts.size() >= 2 && parts[1].is_valid_int() && parts[1].to_int() == in_alternative;
}

HashMap<Vector2i, Vector<String>> group_by_tile(const List<PropertyInfo> &in_properties) {
	HashMap<Vector2i, Vector<String>> grouped;
	for (const PropertyInfo &property : in_properties) {
		Vector2i coords;
		if (parse_tile_key(property.name, coords)) {
			grouped[coords].push_back(property.name);
		}
	}
	return grouped;
}

void CommonPropertyTally::add_tile(const List<PropertyInfo> &in_properties, bool in_allows_transform) {
	HashMap<String, int> seen_so_far;
	for (const PropertyInfo &property : in_properties) {
		if (property.usage & PROPERTY_USAGE_CATEGORY) {
			continue;
		}
		const String &name = property.name;
		const bool is_transform_flag = name == "flip_h" || name == "flip_v" || name == "transpose";
		if (is_transform_flag && !in_allows_transform) {
			continue;
		}

		seen_so_far[name] += 1;

		// The storage flag differs between tiles for no reason that matters here.
		PropertyInfo comparable = property;
		comparable.usage |= PROPERTY_USAGE_STORAGE;

		const Key key = { seen_so_far[name], name };
		RBMap<Key, Entry>::Element *found = entries.find(key);
		if (!found) {
			entries[key] = { 1, comparable };
			in_order.push_back(key);
		} else if (found->value().info == comparable) {
			found->value().uses += 1;
		}
	}
}

Vector<PropertyInfo> CommonPropertyTally::shared_by(int in_tile_count) const {
	Vector<PropertyInfo> shared;
	for (const Key &key : in_order) {
		const Entry &entry = entries[key];
		if (entry.uses == in_tile_count) {
			shared.push_back(entry.info);
		}
	}
	return shared;
}

} // namespace TileAtlasRules
