/**************************************************************************/
/*  lightmap_area_atlas.cpp                                               */

#include "lightmap_area_atlas.h"

#include "core/containers/local_vector.h"
#include "systems/rendering/rendering_system.h"

namespace {

struct LightmapAtlasItem {
	Ref<Texture2D> texture;
	Size2i pixel_size;
	// Footprint in blocks of the border size, with one block of padding.
	Size2i size;
	Point2i pos;

	// Tallest first, then widest.
	bool operator<(const LightmapAtlasItem &in_other) const {
		return size.height == in_other.size.height ? size.width > in_other.size.width : size.height > in_other.size.height;
	}
};

LightmapAtlasItem lightmap_atlas_item(const Ref<Texture2D> &in_texture, int in_border) {
	const Size2i texture_size(in_texture->get_width(), in_texture->get_height());
	const Vector2i blocks(Math::ceil(float(texture_size.width) / in_border), Math::ceil(float(texture_size.height) / in_border));

	LightmapAtlasItem item;
	item.texture = in_texture;
	item.size = blocks + Vector2i(1, 1);
	// Each side is either a small power of two or a whole number of blocks.
	item.pixel_size = blocks * in_border;
	if (texture_size.width < in_border) {
		item.pixel_size.width = Math::nearest_power_of_2_templated(texture_size.width);
	}
	if (texture_size.height < in_border) {
		item.pixel_size.height = Math::nearest_power_of_2_templated(texture_size.height);
	}
	return item;
}

// Highest of the columns under an item. It stops early once it passes in_limit.
int lightmap_skyline_height(const int *in_columns, int in_width, int in_limit) {
	int height = 0;
	for (int i = 0; i < in_width && height <= in_limit; i++) {
		height = MAX(height, in_columns[i]);
	}
	return height;
}

// Where an item of that width rests lowest, leftmost on ties.
Point2i lightmap_skyline_slot(const LocalVector<int> &in_skyline, int in_width) {
	Point2i best(-1, 0x7FFFFFFF);
	for (uint32_t x = 0; x <= in_skyline.size() - in_width; x++) {
		const int height = lightmap_skyline_height(in_skyline.ptr() + x, in_width, best.y);
		if (height < best.y) {
			best = Point2i(x, height);
		}
	}
	return best;
}

// Places the items in order and returns the height they reach.
int lightmap_stack_items(LocalVector<LightmapAtlasItem> &r_items, uint32_t in_columns) {
	LocalVector<int> skyline;
	skyline.resize_initialized(in_columns);

	int max_height = 0;
	for (LightmapAtlasItem &item : r_items) {
		item.pos = lightmap_skyline_slot(skyline, item.size.width);
		const int top = item.pos.y + item.size.height;
		for (int i = 0; i < item.size.width; i++) {
			skyline[item.pos.x + i] = top;
		}
		max_height = MAX(max_height, top);
	}
	return max_height;
}

} // namespace

LightmapAreaAtlas::LightmapAreaAtlas(const Vector<LightmapBakeLight> &in_lights) {
	// The compatibility renderer has no area light textures.
	if (RenderingSystem::get_singleton()->get_current_rendering_method() != "gl_compatibility") {
		_collect_textures(in_lights);
	}
	if (!entries.is_empty()) {
		_pack();
	}
}

void LightmapAreaAtlas::_collect_textures(const Vector<LightmapBakeLight> &in_lights) {
	for (const LightmapBakeLight &light : in_lights) {
		const AreaLight3D *area = Object::cast_to<AreaLight3D>(light.light);
		if (!area) {
			continue;
		}
		const Ref<Texture2D> texture = area->get_area_texture();
		if (texture.is_valid() && !entries.has(texture)) {
			entries[texture] = Entry();
		}
	}
}

void LightmapAreaAtlas::_pack() {
	mipmaps = 8;
	// Items sit on a grid this coarse, so they stay apart down to the last mipmap.
	const int border = 1 << (mipmaps - 1);

	LocalVector<LightmapAtlasItem> items;
	uint32_t columns = 1;
	for (const KeyValue<Ref<Texture2D>, Entry> &E : entries) {
		const LightmapAtlasItem item = lightmap_atlas_item(E.key, border);
		if (columns < (uint32_t)item.size.width) {
			columns = Math::nearest_power_of_2_templated(item.size.width);
		}
		items.push_back(item);
	}
	items.sort();

	// Widen until the atlas is at most twice as tall as it is wide.
	int height = lightmap_stack_items(items, columns);
	while ((uint32_t)height > columns * 2) {
		columns *= 2;
		height = lightmap_stack_items(items, columns);
	}
	size = Size2i(columns * border, Math::nearest_power_of_2_templated(height * border));

	for (const LightmapAtlasItem &item : items) {
		Rect2 uv_rect(Point2(item.pos * border), Size2(item.pixel_size));
		uv_rect.position /= Size2(size);
		uv_rect.size /= Size2(size);

		Entry &entry = entries[item.texture];
		entry.texture_rect = uv_rect;
		entry.max_mipmap = MIN(Math::floor(Math::log2(MAX(MIN(item.pixel_size.x, item.pixel_size.y), 1.0f))), mipmaps) - 1.0f;
	}
}

PackedByteArray LightmapAreaAtlas::render() const {
	if (entries.is_empty()) {
		PackedByteArray blank;
		blank.resize_initialized(4); // One RGBA8 texel.
		return blank;
	}

	TypedArray<RID> textures;
	TypedArray<Rect2> rects;
	for (const KeyValue<Ref<Texture2D>, Entry> &E : entries) {
		textures.push_back(E.key->get_rid());
		rects.push_back(E.value.texture_rect);
	}
	return RS::get_singleton()->bake_render_area_light_atlas(textures, rects, size, mipmaps);
}

LightmapAreaAtlas::Entry LightmapAreaAtlas::find(const Ref<Texture2D> &in_texture) const {
	const Entry *entry = in_texture.is_valid() ? entries.getptr(in_texture) : nullptr;
	return entry ? *entry : Entry();
}
