/**************************************************************************/
/*  ground_tile.h                                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/image.h"
#include "core/io/resource.h"

// A square of terrain texels. One texel is one vertex. The cover image holds
// raw 32 bit words (see CoverTexel), so nothing may mipmap, compress or
// resize it.
class GroundTile : public Resource {
	ORBLIT_CLASS(GroundTile, Resource);

public:
	static constexpr int MIN_SIZE = 64;
	static constexpr int MAX_SIZE = 1024;
	// Divides every valid tile size, so a block never leaves its tile.
	static constexpr int BLOCK_SIZE = 32;
	static constexpr int BLOCK_WORDS = 3 * BLOCK_SIZE * BLOCK_SIZE;

private:
	int size = 256;
	Ref<Image> height_map;
	Ref<Image> cover_map;
	Ref<Image> color_map;
	// Scattered instances, by prop id. Four floats each: x and z in texels
	// from the corner of the tile, yaw and scale.
	HashMap<int, Vector<float>> instances;

	void _allocate();
	bool _fits(const Ref<Image> &in_image_arg, Image::Format in_format_arg) const;
	bool _contains(int in_x_arg, int in_y_arg) const;
	bool _instances_fit(const Vector<float> &in_data_arg) const;
	bool _has_block(const Vector2i &in_block_arg) const;
	int _index(int in_x_arg, int in_y_arg) const { return in_y_arg * size + in_x_arg; }

protected:
	static void register_members();

	// The images are stored as raw bytes. A stored object property would
	// make the class default hold an image of its own for the whole run.
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	static bool is_valid_size(int in_size_arg);

	void set_size(int in_size_arg);
	int get_size() const;

	// Texel setters do not emit `changed`. Call `emit_changed` after a batch.
	void set_height(int in_x_arg, int in_y_arg, float in_height_arg);
	float get_height(int in_x_arg, int in_y_arg) const;
	void set_cover(int in_x_arg, int in_y_arg, uint32_t in_bits_arg);
	uint32_t get_cover(int in_x_arg, int in_y_arg) const;
	void set_color(int in_x_arg, int in_y_arg, const Color &in_color);
	Color get_color(int in_x_arg, int in_y_arg) const;

	// The height of a texel, or NaN when the cover map makes it a hole.
	float get_solid_height(int in_x_arg, int in_y_arg) const;

	// Writes get_solid_height for the first in_count.x by in_count.y texels. Rows
	// go to `out_out`, `in_stride_arg` floats apart. The caller owns the memory.
	void write_solid_heights(const Vector2i &in_count, int in_stride_arg, real_t *out_out) const;

	// A block is BLOCK_SIZE squared texels of the height, cover and colour
	// layers in that order, as raw 32 bit words. Writing a block does not
	// emit `changed`.
	Vector<uint32_t> read_block(const Vector2i &in_block_arg) const;
	void write_block(const Vector2i &in_block_arg, const Vector<uint32_t> &in_words);

	// Instances of one prop, four floats each: x and z in texels from the corner
	// of the tile, yaw in radians and scale. Data of the wrong length, a value
	// that is not finite or a position outside the tile is refused. Empty data
	// clears the prop. These do not emit `changed`, because a texel layer did
	// not change.
	void set_instances(int in_prop, const Vector<float> &in_data_arg);
	Vector<float> get_instances(int in_prop) const;

	// Drops the instances of one prop. Ids above it move down one, as the
	// props of a ground do when one is removed.
	void erase_instances(int in_prop);

	// Returns (lowest, highest) height of the tile.
	Vector2 get_height_range() const;

	void set_height_map(const Ref<Image> &in_image_arg);
	Ref<Image> get_height_map() const;
	void set_cover_map(const Ref<Image> &in_image_arg);
	Ref<Image> get_cover_map() const;
	void set_color_map(const Ref<Image> &in_image_arg);
	Ref<Image> get_color_map() const;

	GroundTile();
};
