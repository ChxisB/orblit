/**************************************************************************/
/*  lightmap_area_atlas.h                                                 */

#pragma once

#include "core/containers/hash_map.h"
#include "scene/resources/texture.h"
#include "scene/spatial/lightmap_bake_scene.h"

// Packs the textures of textured area lights into one mipmapped atlas.
class LightmapAreaAtlas {
public:
	// Where a light's texture sits, in 0 to 1 atlas coordinates.
	struct Entry {
		Rect2 texture_rect;
		float max_mipmap = 0.0f;
	};

private:
	HashMap<Ref<Texture2D>, Entry> entries;
	Size2i size = Size2i(1, 1);
	int mipmaps = 1;

	void _collect_textures(const Vector<LightmapBakeLight> &in_lights);
	void _pack();

public:
	explicit LightmapAreaAtlas(const Vector<LightmapBakeLight> &in_lights);

	// The atlas pixels, or a single blank one when no light has a texture.
	[[nodiscard]] PackedByteArray render() const;
	// An empty entry for a light without a packed texture.
	[[nodiscard]] Entry find(const Ref<Texture2D> &in_texture) const;

	Size2i get_size() const { return size; }
	int get_mipmaps() const { return mipmaps; }
};
