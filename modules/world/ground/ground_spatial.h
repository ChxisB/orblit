/**************************************************************************/
/*  ground_spatial.h                                                      */

#pragma once

#include "ground_atlas.h"
#include "ground_brush.h"
#include "ground_collision.h"
#include "ground_grass.h"
#include "ground_palette.h"
#include "ground_prop.h"
#include "ground_scatter.h"
#include "ground_stroke.h"
#include "ground_tile.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/variant/typed_array.h"
#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

#ifndef NAVIGATION_SPATIAL_DISABLED
class NavigationMesh;
class NavigationMeshSourceGeometryData3D;
#endif // NAVIGATION_SPATIAL_DISABLED

// A terrain made of sparse square tiles. Tile (0, 0) covers texels 0 to
// tile_size - 1 on each axis. One texel is `vertex_spacing` units apart.
// Tile coordinates run from -64 to 63 on each axis. The ground draws itself
// around the camera, out to 4096 times the vertex spacing. It is solid to
// physics wherever it is drawn: a hole texel and a missing tile are gaps.
// It also scatters props, such as grass or rocks, over the surface. A prop is
// named by its place in the list, and a tile stores the instances of its props.
// A navigation bake reads the texels that have the navigation bit.
class Ground3D : public Entity3D {
	ORBLIT_CLASS(Ground3D, Entity3D);

	float vertex_spacing = 1.0f;
	int tile_size = 256;
	HashMap<Vector2i, Ref<GroundTile>> tiles;
	GroundAtlas atlas;
	Ref<ShaderMaterial> material;
	Ref<GroundPalette> palette;
	Ref<Texture2DArray> albedo_array;
	Ref<Texture2DArray> normal_array;
	GroundCollision collision{ get_instance_id() };
	LocalVector<Ref<GroundProp>> props;
	GroundScatter instancer{ *this, props };
	Ref<GroundGrass> grass;
	class GroundGrassSurface *meadow = nullptr;
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;

	// One brush dab, in texel units. `heights` is a copy of the ground taken
	// before the dab, so smooth does not depend on the order of the texels.
	struct Dab {
		Ref<GroundBrush> brush;
		Ref<GroundStroke> stroke;
		Vector2 center;
		float reach = 0.0f;
		Rect2i heights_area;
		Vector<float> heights;
	};

	// A dab wider than this many texels is refused, so one call cannot walk
	// an unbounded number of texels.
	static constexpr float MAX_BRUSH_TEXELS = 512.0f;

	// One import of an image, in texel units. `pixels` holds the floats of the
	// image, one for each texel of `area`, and outlives the call.
	struct Import {
		const float *pixels = nullptr;
		Rect2i area;
		Vector2 range;
		Ref<GroundStroke> stroke;
	};

	bool _is_in_window(const Rect2i &in_texels) const;
	Rect2i _tile_range(const Rect2i &in_texels) const;
	bool _can_import(const Rect2i &in_area) const;
	float _imported_height(const Import &in_import, const Vector2i &in_texel) const;
	bool _has_imported_data(const Import &in_import, const Rect2i &in_hit) const;
	void _write_imported(const Import &in_import, GroundTile &out_tile, const Vector2i &in_origin, const Rect2i &in_hit) const;
	void _import_tile(const Import &in_import, const Vector2i &in_coord);

	float _find_height(int in_texel_x, int in_texel_z) const;
	Vector<float> _sample_heights(const Rect2i &in_area) const;
	float _neighbour_mean(const Dab &in_dab, const Vector2i &in_texel) const;
	void _shape_texel(const Dab &in_dab, GroundTile &in_tile, const Vector2i &in_texel) const;
	void _dab_tile(const Dab &in_dab, const Vector2i &in_coord, const Ref<GroundTile> &in_tile, const Rect2i &in_hit) const;
	void _write_blocks(const Ref<GroundStroke> &in_stroke, Vector<uint32_t> GroundStroke::Block::*in_words) const;

#ifndef NAVIGATION_SPATIAL_DISABLED
	static RID _navmesh_source_geometry_parser;

	float _find_walkable_height(int in_texel_x, int in_texel_z) const;
	void _fill_walkable_heights(const Vector2i &in_coord, LocalVector<float> &out_heights) const;
	void _add_walkable_faces(const Vector2i &in_coord, PackedVector3Array &out_faces) const;
	PackedVector3Array _find_walkable_faces() const;
#endif // NAVIGATION_SPATIAL_DISABLED

	void _build_surface();
	void _sync_material();
	void _sync_lookups(const Ref<ShaderMaterial> &in_material) const;
	void _sync_rules(const Ref<ShaderMaterial> &in_material) const;
	void _draw_grass();
	void _attach_grass();
	void _drop_grass();
	void _sync_grass();
	void _sync_palette();
	void _rebuild_palette();
	void _refresh_tile(const Vector2i &in_coord);
	void _redraw_props();

	bool _insert_tile(const Vector2i &in_coord, const Ref<GroundTile> &in_tile);
	Vector<real_t> _collision_heights(const Vector2i &in_coord) const;
	void _update_collision_tile(const Vector2i &in_coord);
	void _refresh_collision(const Vector2i &in_coord);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void set_vertex_spacing(float in_spacing);
	float get_vertex_spacing() const;

	// Can only change while there are no tiles.
	void set_tile_size(int in_size_arg);
	int get_tile_size() const;

	void set_collision_layer(uint32_t in_layer);
	uint32_t get_collision_layer() const;
	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	// Null draws the plain colour of the surface. The ground rebuilds its
	// textures whenever the palette or one of its slots changes.
	void set_palette(const Ref<GroundPalette> &in_palette);
	Ref<GroundPalette> get_palette() const;

	void add_tile(const Vector2i &in_coord, const Ref<GroundTile> &in_tile);
	void remove_tile(const Vector2i &in_coord);
	bool has_tile(const Vector2i &in_coord) const;
	Ref<GroundTile> get_tile(const Vector2i &in_coord) const;

	// Storage form of the tile map: tile coordinate to tile.
	void set_tiles(const Dictionary &in_tiles);
	Dictionary get_tiles() const;

	// Blades grown around the camera where the paint grows grass.
	void set_grass(const Ref<GroundGrass> &in_grass);
	Ref<GroundGrass> get_grass() const { return grass; }

	// The props. Adding one or removing one changes the number of every prop
	// after it, so a tile keeps the instances of the props that are left.
	void add_prop(const Ref<GroundProp> &in_prop);
	void remove_prop(int in_index);
	void set_props(const TypedArray<GroundProp> &in_props);
	TypedArray<GroundProp> get_props() const;

	// Tops a circle up to the density of the prop. Takes the center in the local
	// space of this node and the radius in local units. A call that would place
	// more than GroundScatter::MAX_PER_CALL props does nothing.
	void scatter(int in_prop, const Vector2 &in_center, float in_radius, int64_t in_seed);
	void erase_props(int in_prop, const Vector2 &in_center, float in_radius);

	// The instances of one prop in one tile, four floats each, as a tile stores
	// them. Reading them before a stroke and writing them back undoes it.
	Vector<float> get_prop_instances(const Vector2i &in_coord, int in_prop) const;
	void set_prop_instances(const Vector2i &in_coord, int in_prop, const Vector<float> &in_data_arg);

	// Takes a position in the local space of this node. Returns the height of
	// the drawn triangle under it, so it agrees with a ray. Returns NaN when a
	// corner of that triangle is a hole or has no tile.
	float get_height_at(const Vector2 &in_local_xz) const;

	// Writes the heights of an area of texels to a FORMAT_RF image of that size.
	// A texel with no tile is NaN. A hole texel gives the height it stores. The
	// area must lie inside the window of the tiles and hold at most
	// Image::MAX_PIXELS texels.
	Ref<Image> get_height_image(const Rect2i &in_texels) const;

	// Puts the top left pixel of the image on the texel `origin`. Pixel value 0
	// becomes range.x and value 1 becomes range.y, so (0, 1) keeps a float
	// image as it is. Any uncompressed format is read. A pixel that is not
	// finite writes nothing, and a missing tile with no finite pixel is not
	// made. A call whose area leaves the window of the tiles, or needs more
	// tiles than a ground holds, changes nothing. Each edited tile is recorded
	// in the stroke and emits `changed` once. A tile the import made is
	// recorded as flat, and stays after an undo. A null stroke keeps no record.
	void import_height_image(const Ref<Image> &in_image_arg, const Vector2i &in_origin, const Vector2 &in_range_arg, const Ref<GroundStroke> &in_stroke);

	// Runs one dab of the brush at a position in the local space of this node.
	// It edits the tiles that exist and records what it changed in the stroke.
	// Emits `changed` once on each tile it edited.
	void apply_brush(const Ref<GroundBrush> &in_brush, const Vector2 &in_center, const Ref<GroundStroke> &in_stroke);

	// Put back the words from before the stroke, or the words after it. A tile
	// that has been removed since the stroke is skipped.
	void undo_stroke(const Ref<GroundStroke> &in_stroke);
	void redo_stroke(const Ref<GroundStroke> &in_stroke);

#ifndef NAVIGATION_SPATIAL_DISABLED
	// A bake reads a ground like a static collider. A cell gives two triangles
	// when its four texels have a tile, no hole and the navigation bit.
	static void navmesh_parse_init();
	static void navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg);
#endif // NAVIGATION_SPATIAL_DISABLED

	Ground3D();
};
