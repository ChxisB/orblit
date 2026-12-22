/**************************************************************************/
/*  tile_set_atlas_source_proxy_objects.cpp                               */

#include "tile_set_atlas_source_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

String TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::_stored_name(const StringName &in_name) {
	// The source keeps its display name in the resource name property.
	return in_name == "name" ? String("resource_name") : String(in_name);
}

void TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::register_members() {
	ADD_SIGNAL(MethodInfo("changed", PropertyInfo(Variant::STRING, "what")));
}

int TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::get_id() const {
	return source_id;
}

void TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::set_id(int in_id_arg) {
	RETURN_IF(in_id_arg < 0);
	if (in_id_arg == source_id) {
		return;
	}
	RETURN_IF_MSG(tile_set->has_source(in_id_arg), vformat("Cannot change TileSet Atlas Source ID. Another source exists with id %d.", in_id_arg));

	// The source list refreshes during the change and reads the ID, so it has to be stored first.
	const int old_id = source_id;
	source_id = in_id_arg;
	tile_set->set_source_id(old_id, in_id_arg);
	emit_signal(CoreStringName(changed), "id");
}

bool TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "id") {
		set_id(in_value);
		return true;
	}
	const String stored_name = _stored_name(in_name_arg);
	bool accepted = false;
	tile_set_atlas_source->set(stored_name, in_value, &accepted);
	if (accepted) {
		emit_signal(CoreStringName(changed), stored_name.utf8().get_data());
	}
	return accepted;
}

bool TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (tile_set_atlas_source.is_null()) {
		return false;
	}
	if (in_name_arg == "id") {
		out_ret = get_id();
		return true;
	}
	bool found = false;
	out_ret = tile_set_atlas_source->get(_stored_name(in_name_arg), &found);
	return found;
}

void TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	const auto add = [in_list_arg](Variant::Type in_type, const StringName &in_name, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_text = String()) {
		in_list_arg->push_back(PropertyInfo(in_type, in_name, in_hint, in_hint_text));
	};

	in_list_arg->push_back(PropertyInfo(Variant::NIL, TTRC("Atlas"), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_CATEGORY));
	add(Variant::INT, PNAME("id"), PROPERTY_HINT_RANGE, "0," + itos(INT_MAX) + ",1");
	add(Variant::STRING, PNAME("name"));
	add(Variant::OBJECT, PNAME("texture"), PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name());
	add(Variant::VECTOR2I, PNAME("margins"), PROPERTY_HINT_NONE, "suffix:px");
	add(Variant::VECTOR2I, PNAME("separation"), PROPERTY_HINT_NONE, "suffix:px");
	add(Variant::VECTOR2I, PNAME("texture_region_size"), PROPERTY_HINT_NONE, "suffix:px");
	add(Variant::BOOL, PNAME("use_texture_padding"));
}

void TileSetAtlasSourceEditor::TileSetAtlasSourceProxyObject::edit(Ref<TileSet> in_tile_set, Ref<TileSetAtlasSource> in_tile_set_atlas_source, int in_source_id) {
	RETURN_IF(in_tile_set_atlas_source.is_null());
	RETURN_IF(in_source_id < 0);
	RETURN_IF(in_tile_set.is_valid() && in_tile_set->get_source(in_source_id) != in_tile_set_atlas_source);

	const bool same_target = in_tile_set == tile_set && in_tile_set_atlas_source == tile_set_atlas_source && in_source_id == source_id;
	if (same_target) {
		return;
	}

	const Callable refresh_list = member_callable((Object *)this, &Object::notify_property_list_changed);
	if (tile_set_atlas_source.is_valid()) {
		tile_set_atlas_source->disconnect(CoreStringName(property_list_changed), refresh_list);
	}

	tile_set = in_tile_set;
	tile_set_atlas_source = in_tile_set_atlas_source;
	source_id = in_source_id;

	if (tile_set_atlas_source.is_valid() && !tile_set_atlas_source->is_connected(CoreStringName(property_list_changed), refresh_list)) {
		tile_set_atlas_source->connect(CoreStringName(property_list_changed), refresh_list);
	}

	notify_property_list_changed();
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::register_members() {
	ADD_SIGNAL(MethodInfo("changed", PropertyInfo(Variant::STRING, "what")));
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_edits_only_base_tiles() const {
	for (const TileSelection &tile : edited) {
		if (tile.alternative != 0) {
			return false;
		}
	}
	return true;
}

TileData *TileSetAtlasSourceEditor::AtlasTileProxyObject::_find_tile_data(const TileSelection &in_tile) const {
	const bool exists = source.is_valid() && source->has_tile(in_tile.tile) && source->has_alternative_tile(in_tile.tile, in_tile.alternative);
	return exists ? source->get_tile_data(in_tile.tile, in_tile.alternative) : nullptr;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_fits_with(const Vector2i &in_tile, const Vector2i &in_coords, const Vector2i &in_size, int in_columns, const Vector2i &in_separation, int in_frames) const {
	return source->has_room_for_tile(in_coords, in_size, in_columns, in_separation, in_frames, in_tile);
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_announce(const String &in_property) {
	emit_signal(CoreStringName(changed), in_property);
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::is_different(const Ref<TileSetAtlasSource> &in_tile_set_atlas_source, const RBSet<TileSelection> &in_tiles) const {
	if (in_tile_set_atlas_source != source || in_tiles.size() != edited.size()) {
		return true;
	}
	RBSet<TileSelection>::ConstIterator own = edited.begin();
	for (const TileSelection &incoming : in_tiles) {
		const TileSelection &current = *own;
		// Only base tiles count here, so any alternative on either side is a difference.
		if (incoming.tile != current.tile || incoming.alternative || current.alternative) {
			return true;
		}
		++own;
	}
	return false;
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::edit(Ref<TileSetAtlasSource> in_tile_set_atlas_source, const RBSet<TileSelection> &in_tiles) {
	RETURN_IF(in_tile_set_atlas_source.is_null());
	RETURN_IF(in_tiles.is_empty());
	for (const TileSelection &incoming : in_tiles) {
		if (incoming.tile == TileSetSource::INVALID_ATLAS_COORDS) {
			return;
		}
		if (incoming.alternative < 0) {
			return;
		}
	}

	const Callable refresh_list = member_callable((Object *)this, &Object::notify_property_list_changed);
	for (const TileSelection &old_tile : edited) {
		TileData *data = _find_tile_data(old_tile);
		if (data && data->is_connected(CoreStringName(property_list_changed), refresh_list)) {
			data->disconnect(CoreStringName(property_list_changed), refresh_list);
		}
	}

	source = in_tile_set_atlas_source;
	edited = RBSet<TileSelection>(in_tiles);

	for (const TileSelection &new_tile : in_tiles) {
		TileData *data = _find_tile_data(new_tile);
		if (data && !data->is_connected(CoreStringName(property_list_changed), refresh_list)) {
			data->connect(CoreStringName(property_list_changed), refresh_list);
		}
	}

	notify_property_list_changed();
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_move_base_tile(const Vector2i &in_coords, const Vector2i &in_target) {
	const bool has_room = _fits_with(in_coords, in_target, source->get_tile_size_in_atlas(in_coords), source->get_tile_animation_columns(in_coords), source->get_tile_animation_separation(in_coords), source->get_tile_animation_frames_count(in_coords));
	RETURN_VALUE_IF_EDITOR_MSG(!has_room, false, "Cannot move the tile, invalid coordinates or not enough room in the atlas for the tile and its animation frames.");

	if (host->selected_tiles.front()->get().tile == in_coords) {
		host->selected_tiles.clear();
		host->selected_tiles.insert({ in_target, 0 });
		host->_update_tile_id_label();
	}

	source->move_tile_in_atlas(in_coords, in_target);
	edited.clear();
	edited.insert({ in_target, 0 });
	_announce("atlas_coords");
	return true;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_resize_base_tile(const Vector2i &in_coords, const Vector2i &in_size) {
	const bool has_room = _fits_with(in_coords, in_coords, in_size, source->get_tile_animation_columns(in_coords), source->get_tile_animation_separation(in_coords), source->get_tile_animation_frames_count(in_coords));
	RETURN_VALUE_IF_EDITOR_MSG(!has_room, false, "Invalid size or not enough room in the atlas for the tile.");
	source->move_tile_in_atlas(in_coords, TileSetSource::INVALID_ATLAS_COORDS, in_size);
	_announce("size_in_atlas");
	return true;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_renumber_alternative(const Vector2i &in_coords, int in_alternative, int in_new_id) {
	if (in_new_id < 0) {
		return false;
	}
	RETURN_VALUE_IF_MSG(source->has_alternative_tile(in_coords, in_new_id), false, vformat("Cannot change alternative tile ID. Another alternative exists with id %d for tile at coords %s.", in_new_id, in_coords));

	if (host->selected_tiles.front()->get().alternative == in_alternative) {
		host->selected_tiles.clear();
		host->selected_tiles.insert({ in_coords, in_new_id });
	}

	// The edited set must change before the source does, because the source change refreshes the inspector.
	edited.clear();
	edited.insert({ in_coords, in_new_id });
	source->set_alternative_tile_id(in_coords, in_alternative, in_new_id);

	_announce("alternative_id");
	return true;
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_columns_on_all(const Variant &in_value) {
	for (const TileSelection &tile : edited) {
		const Vector2i &coords = tile.tile;
		const int frames = source->get_tile_animation_frames_count(coords);
		if (_fits_with(coords, coords, source->get_tile_size_in_atlas(coords), in_value, source->get_tile_animation_separation(coords), frames)) {
			source->set_tile_animation_columns(coords, in_value);
		} else {
			PRINT_ERROR(vformat("Cannot change the number of columns to %s for tile animation. Not enough room in the atlas to layout %s frame(s).", in_value, frames));
		}
	}
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_separation_on_all(const Variant &in_value) {
	for (const TileSelection &tile : edited) {
		const Vector2i &coords = tile.tile;
		const int frames = source->get_tile_animation_frames_count(coords);
		if (_fits_with(coords, coords, source->get_tile_size_in_atlas(coords), source->get_tile_animation_columns(coords), in_value, frames)) {
			source->set_tile_animation_separation(coords, in_value);
		} else {
			PRINT_ERROR(vformat("Cannot change separation between frames of the animation to %s. Not enough room in the atlas to layout %s frame(s).", in_value, frames));
		}
	}
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_frame_count_on_all(const Variant &in_value) {
	for (const TileSelection &tile : edited) {
		const Vector2i &coords = tile.tile;
		// Zero frames would hide the tile, so it counts as one.
		const int frame_count = int(in_value) == 0 ? 1 : int(in_value);
		if (_fits_with(coords, coords, source->get_tile_size_in_atlas(coords), source->get_tile_animation_columns(coords), source->get_tile_animation_separation(coords), frame_count)) {
			source->set_tile_animation_frames_count(coords, frame_count);
		} else {
			PRINT_ERROR(vformat("Cannot add frames to the animation, not enough room in the atlas to layout %s frames.", frame_count));
		}
	}
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_frame_field(int in_frame, const String &in_field, const Variant &in_value) {
	for (const TileSelection &tile : edited) {
		if (in_frame < 0 || in_frame >= source->get_tile_animation_frames_count(tile.tile)) {
			PRINT_ERROR(vformat("No tile animation frame with index %d", in_frame));
		} else if (in_field == "duration") {
			source->set_tile_animation_frame_duration(tile.tile, in_frame, in_value);
		}
	}
}

TileSetAtlasSourceEditor::AtlasTileProxyObject::Verdict TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_placement(const StringName &in_name, const Variant &in_value) {
	const TileSelection only = edited.front()->get();
	if (only.alternative == 0 && in_name == "atlas_coords") {
		return _move_base_tile(only.tile, Vector2i(in_value)) ? Verdict::ACCEPT : Verdict::REJECT;
	}
	if (only.alternative == 0 && in_name == "size_in_atlas") {
		return _resize_base_tile(only.tile, Vector2i(in_value)) ? Verdict::ACCEPT : Verdict::REJECT;
	}
	if (only.alternative > 0 && in_name == "alternative_id") {
		return _renumber_alternative(only.tile, only.alternative, int(in_value)) ? Verdict::ACCEPT : Verdict::REJECT;
	}
	return Verdict::SKIP;
}

TileSetAtlasSourceEditor::AtlasTileProxyObject::Verdict TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_animation(const StringName &in_name, const Variant &in_value) {
	if (in_name == "animation_columns") {
		_set_columns_on_all(in_value);
	} else if (in_name == "animation_separation") {
		_set_separation_on_all(in_value);
	} else if (in_name == "animation_speed") {
		for (const TileSelection &tile : edited) {
			source->set_tile_animation_speed(tile.tile, in_value);
		}
	} else if (in_name == "animation_mode") {
		for (const TileSelection &tile : edited) {
			source->set_tile_animation_mode(tile.tile, VariantCaster<TileSetAtlasSource::TileAnimationMode>::cast(in_value));
		}
	} else if (in_name == "animation_frames_count") {
		_set_frame_count_on_all(in_value);
		notify_property_list_changed();
		// The signal carries the separation name here and the listeners only refresh, so it stays as it was.
		_announce("animation_separation");
		return Verdict::ACCEPT;
	} else {
		int frame = 0;
		String field;
		if (!TileAtlasRules::parse_animation_frame_path(String(in_name), frame, field)) {
			return Verdict::SKIP;
		}
		// Frame edits write quietly, as the inspector sends one change per row.
		_set_frame_field(frame, field, in_value);
		return Verdict::ACCEPT;
	}
	_announce(in_name);
	return Verdict::ACCEPT;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_set_tile_data(const StringName &in_name, const Variant &in_value) {
	bool any_accepted = false;
	for (const TileSelection &tile : edited) {
		TileData *data = source->get_tile_data(tile.tile, tile.alternative);
		RETURN_VALUE_IF_NULL(data, false);
		bool accepted = false;
		data->set(in_name, in_value, &accepted);
		any_accepted |= accepted;
	}
	if (any_accepted) {
		_announce(String(in_name));
	}
	return any_accepted;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (source.is_null()) {
		return false;
	}
	if (edited.size() == 1) {
		const Verdict placement = _set_placement(in_name_arg, in_value);
		if (placement != Verdict::SKIP) {
			return placement == Verdict::ACCEPT;
		}
	}
	if (_edits_only_base_tiles() && _set_animation(in_name_arg, in_value) == Verdict::ACCEPT) {
		return true;
	}
	return _set_tile_data(in_name_arg, in_value);
}

TileSetAtlasSourceEditor::AtlasTileProxyObject::Verdict TileSetAtlasSourceEditor::AtlasTileProxyObject::_get_placement(const StringName &in_name, Variant &out_ret) const {
	const TileSelection &only = edited.front()->get();
	if (only.alternative == 0 && in_name == "atlas_coords") {
		out_ret = only.tile;
		return Verdict::ACCEPT;
	}
	if (only.alternative == 0 && in_name == "size_in_atlas") {
		out_ret = source->get_tile_size_in_atlas(only.tile);
		return Verdict::ACCEPT;
	}
	if (only.alternative > 0 && in_name == "alternative_id") {
		out_ret = only.alternative;
		return Verdict::ACCEPT;
	}
	return Verdict::SKIP;
}

TileSetAtlasSourceEditor::AtlasTileProxyObject::Verdict TileSetAtlasSourceEditor::AtlasTileProxyObject::_get_animation(const StringName &in_name, Variant &out_ret) const {
	// The first tile answers for the whole selection.
	const Vector2i &coords = edited.front()->get().tile;
	if (in_name == "animation_columns") {
		out_ret = source->get_tile_animation_columns(coords);
	} else if (in_name == "animation_separation") {
		out_ret = source->get_tile_animation_separation(coords);
	} else if (in_name == "animation_speed") {
		out_ret = source->get_tile_animation_speed(coords);
	} else if (in_name == "animation_mode") {
		out_ret = source->get_tile_animation_mode(coords);
	} else if (in_name == "animation_frames_count") {
		out_ret = source->get_tile_animation_frames_count(coords);
	} else {
		int frame = 0;
		String field;
		if (!TileAtlasRules::parse_animation_frame_path(String(in_name), frame, field) || field != "duration") {
			return Verdict::SKIP;
		}
		if (frame < 0 || frame >= source->get_tile_animation_frames_count(coords)) {
			return Verdict::REJECT;
		}
		out_ret = source->get_tile_animation_frame_duration(coords, frame);
	}
	return Verdict::ACCEPT;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_get_tile_data(const StringName &in_name, Variant &out_ret) const {
	// The first tile that has the property wins, the same as when several entities are edited together.
	for (const TileSelection &tile : edited) {
		TileData *data = source->get_tile_data(tile.tile, tile.alternative);
		RETURN_VALUE_IF_NULL(data, false);
		bool found = false;
		out_ret = data->get(in_name, &found);
		if (found) {
			return true;
		}
	}
	return false;
}

bool TileSetAtlasSourceEditor::AtlasTileProxyObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (source.is_null()) {
		return false;
	}
	if (edited.size() == 1) {
		const Verdict placement = _get_placement(in_name_arg, out_ret);
		if (placement != Verdict::SKIP) {
			return placement == Verdict::ACCEPT;
		}
	}
	if (_edits_only_base_tiles()) {
		const Verdict animation = _get_animation(in_name_arg, out_ret);
		if (animation != Verdict::SKIP) {
			return animation == Verdict::ACCEPT;
		}
	}
	return _get_tile_data(in_name_arg, out_ret);
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_list_placement(List<PropertyInfo> *out_list) const {
	if (edited.size() != 1) {
		out_list->push_back(PropertyInfo(Variant::NIL, TTRC("Tiles"), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_CATEGORY));
		return;
	}
	if (edited.front()->get().alternative > 0) {
		out_list->push_back(PropertyInfo(Variant::NIL, TTRC("Alternative Tile"), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_CATEGORY));
		out_list->push_back(PropertyInfo(Variant::INT, PNAME("alternative_id")));
		return;
	}
	out_list->push_back(PropertyInfo(Variant::NIL, TTRC("Base Tile"), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_CATEGORY));
	out_list->push_back(PropertyInfo(Variant::VECTOR2I, PNAME("atlas_coords")));
	out_list->push_back(PropertyInfo(Variant::VECTOR2I, PNAME("size_in_atlas")));
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_list_animation(List<PropertyInfo> *out_list) const {
	out_list->push_back(PropertyInfo(Variant::NIL, GNAME("Animation", "animation_"), PROPERTY_HINT_NONE, "animation_", PROPERTY_USAGE_GROUP));
	out_list->push_back(PropertyInfo(Variant::INT, PNAME("animation_columns")));
	out_list->push_back(PropertyInfo(Variant::VECTOR2I, PNAME("animation_separation")));
	out_list->push_back(PropertyInfo(Variant::FLOAT, PNAME("animation_speed")));
	out_list->push_back(PropertyInfo(Variant::INT, PNAME("animation_mode"), PROPERTY_HINT_ENUM, "Default,Random Start Times"));
	out_list->push_back(PropertyInfo(Variant::INT, PNAME("animation_frames_count"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ARRAY, "Frames,animation_frame_"));

	// Not optimal, but it lists the frames of the first tile, like the multi entity edit does.
	const int frames = source->get_tile_animation_frames_count(edited.front()->get().tile);
	if (frames == 1) {
		out_list->push_back(PropertyInfo(Variant::FLOAT, "animation_frame_0/duration", PROPERTY_HINT_NONE, "suffix:s", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY));
		return;
	}
	for (int frame = 0; frame < frames; frame++) {
		out_list->push_back(PropertyInfo(Variant::FLOAT, vformat("animation_frame_%d/%s", frame, PNAME("duration")), PROPERTY_HINT_NONE, "suffix:s"));
	}
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_list_tile_data(List<PropertyInfo> *out_list) const {
	TileAtlasRules::CommonPropertyTally tally;
	for (const TileSelection &tile : edited) {
		TileData *data = source->get_tile_data(tile.tile, tile.alternative);
		RETURN_IF_NULL(data);

		List<PropertyInfo> own_properties;
		data->get_property_list(&own_properties);
		tally.add_tile(own_properties, data->is_allowing_transform());
	}
	for (const PropertyInfo &shared : tally.shared_by(edited.size())) {
		out_list->push_back(shared);
	}
}

void TileSetAtlasSourceEditor::AtlasTileProxyObject::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (source.is_null()) {
		return;
	}
	_list_placement(in_list_arg);
	if (_edits_only_base_tiles()) {
		_list_animation(in_list_arg);
	}
	_list_tile_data(in_list_arg);
}
