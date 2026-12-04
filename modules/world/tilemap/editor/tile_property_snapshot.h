/**************************************************************************/
/*  tile_property_snapshot.h                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"

class EditorUndoRedoManager;
class TileSetAtlasSource;

// The stored property names of an atlas source, grouped by tile. A removal that can be undone asks it
// for the calls that put a tile's values back.
class TilePropertySnapshot {
	TileSetAtlasSource *source = nullptr;
	HashMap<Vector2i, Vector<String>> names_by_tile;

public:
	explicit TilePropertySnapshot(TileSetAtlasSource *in_source);

	// Removes the tile, and brings it back with its stored properties on undo.
	void add_removal_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords) const;

	// Undo calls for every stored property of a base tile. Properties that are not set are skipped.
	void add_restore_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords) const;

	// The same for the properties of one alternative of the tile.
	void add_alternative_restore_calls(EditorUndoRedoManager *in_undo_redo, const Vector2i &in_coords, int in_alternative) const;
};
