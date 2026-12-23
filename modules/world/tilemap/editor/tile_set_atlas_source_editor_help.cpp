/**************************************************************************/
/*  tile_set_atlas_source_editor_help.cpp                                 */

#include "tile_set_atlas_source_editor.h"

#include "editor/inspector/editor_inspector.h"

namespace {

struct PropertyHelp {
	const char *property;
	const char *text;
};

const PropertyHelp SOURCE_HELP[] = {
	{ "id", TTRC("The tile's unique identifier within this TileSet. Each tile stores its source ID, so changing one may make tiles invalid.") },
	{ "name", TTRC("The human-readable name for the atlas. Use a descriptive name here for organizational purposes (such as \"terrain\", \"decoration\", etc.).") },
	{ "texture", TTRC("The image from which the tiles will be created.") },
	{ "margins", TTRC("The margins on the image's edges that should not be selectable as tiles (in pixels). Increasing this can be useful if you download a tilesheet image that has margins on the edges (e.g. for attribution).") },
	{ "separation", TTRC("The separation between each tile on the atlas in pixels. Increasing this can be useful if the tilesheet image you're using contains guides (such as outlines between every tile).") },
	{ "texture_region_size", TTRC("The size of each tile on the atlas in pixels. In most cases, this should match the tile size defined in the TileMap property (although this is not strictly necessary).") },
	{ "use_texture_padding", TTRC("If checked, adds a 1-pixel transparent edge around each tile to prevent texture bleeding when filtering is enabled. It's recommended to leave this enabled unless you're running into rendering issues due to texture padding.") },
};

const PropertyHelp TILE_HELP[] = {
	{ "atlas_coords", TTRC("The position of the tile's top-left corner in the atlas. The position and size must be within the atlas and can't overlap another tile.\nEach painted tile has associated atlas coords, so changing this property may cause your TileMaps to not display properly.") },
	{ "size_in_atlas", TTRC("The unit size of the tile.") },
	{ "animation_columns", TTRC("Number of columns for the animation grid. If number of columns is lower than number of frames, the animation will automatically adjust row count.") },
	{ "animation_separation", TTRC("The space (in tiles) between each frame of the animation.") },
	{ "animation_speed", TTRC("Animation speed in frames per second.") },
	{ "animation_mode", TTRC("Determines how animation will start. In \"Default\" mode all tiles start animating at the same frame. In \"Random Start Times\" mode, each tile starts animation with a random offset.") },
	{ "flip_h", TTRC("If [code]true[/code], the tile is horizontally flipped.") },
	{ "flip_v", TTRC("If [code]true[/code], the tile is vertically flipped.") },
	{ "transpose", TTRC("If [code]true[/code], the tile is rotated 90 degrees [i]counter-clockwise[/i] and then flipped vertically. In practice, this means that to rotate a tile by 90 degrees clockwise without flipping it, you should enable [b]Flip H[/b] and [b]Transpose[/b]. To rotate a tile by 180 degrees clockwise, enable [b]Flip H[/b] and [b]Flip V[/b]. To rotate a tile by 270 degrees clockwise, enable [b]Flip V[/b] and [b]Transpose[/b].") },
	{ "texture_origin", TTRC("The origin to use for drawing the tile. This can be used to visually offset the tile compared to the base tile.") },
	{ "modulate", TTRC("The color multiplier to use when rendering the tile.") },
	{ "material", TTRC("The material to use for this tile. This can be used to apply a different blend mode or custom shaders to a single tile.") },
	{ "z_index", TTRC("The sorting order for this tile. Higher values will make the tile render in front of others on the same layer. The index is relative to the TileMap's own Z index.") },
	{ "y_sort_origin", TTRC("The vertical offset to use for tile sorting based on its Y coordinate (in pixels). This allows using layers as if they were on different height for top-down games. Adjusting this can help alleviate issues with sorting certain tiles. Only effective if Y Sort Enabled is true on the TileMap layer the tile is placed on.") },
	{ "terrain_set", TTRC("The index of the terrain set this tile belongs to. [code]-1[/code] means it will not be used in terrains.") },
	{ "terrain", TTRC("The index of the terrain inside the terrain set this tile belongs to. [code]-1[/code] means it will not be used in terrains.") },
	{ "probability", TTRC("The relative probability of this tile appearing when painting with \"Place Random Tile\" enabled.") },
};

} // namespace

void TileSetAtlasSourceEditor::_describe_inspector_properties() {
	for (const PropertyHelp &help : SOURCE_HELP) {
		source_inspector->add_custom_property_description("TileSetAtlasSourceProxyObject", help.property, help.text);
	}
	for (const PropertyHelp &help : TILE_HELP) {
		tile_inspector->add_custom_property_description("AtlasTileProxyObject", help.property, help.text);
	}
}
