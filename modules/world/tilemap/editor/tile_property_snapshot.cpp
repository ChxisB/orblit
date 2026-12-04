/**************************************************************************/
/*  tile_property_snapshot.cpp                                            */

#include "tile_property_snapshot.h"

#include "../tile_set.h"
#include "tile_atlas_rules.h"

#include "editor/editor_undo_redo_manager.h"

TilePropertySnapshot::TilePropertySnapshot(TileSetAtlasSource *in_source) :
		source(in_source) {
	List<PropertyInfo> properties;
	source->get_property_list(&properties);
	names_by_tile = TileAtlasRules::group_by_tile(properties);
}

void TilePropertySnapshot::add_removal_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords) const {
	in_undo_redo->add_do_method(source, "remove_tile", in_coords);
	in_undo_redo->add_undo_method(source, "create_tile", in_coords);
	add_restore_calls(in_undo_redo, in_coords);
}

void TilePropertySnapshot::add_restore_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords) const {
	const Vector<String> *names = names_by_tile.getptr(in_coords);
	if (!names) {
		return;
	}
	for (const String &name : *names) {
		const Variant stored = source->get(name);
		if (stored.get_type() != Variant::NIL) {
			in_undo_redo->add_undo_method(source, "set", name, stored);
		}
	}
}

void TilePropertySnapshot::add_alternative_restore_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords, int in_alternative) const {
	const Vector<String> *names = names_by_tile.getptr(in_coords);
	if (!names) {
		return;
	}
	for (const String &name : *names) {
		if (!TileAtlasRules::is_alternative_key(name, in_alternative)) {
			continue;
		}
		const Variant stored = source->get(name);
		if (stored.get_type() != Variant::NIL) {
			in_undo_redo->add_undo_method(source, "set", name, stored);
		}
	}
}
