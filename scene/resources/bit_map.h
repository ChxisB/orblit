/**************************************************************************/
/*  bit_map.h                                                             */

#pragma once

#include "core/io/image.h"
#include "core/io/resource.h"

template <typename T>
class TypedArray;

class BitMap : public Resource {
	ORBLIT_CLASS(BitMap, Resource);
	OBJ_SAVE_TYPE(BitMap);

	Vector<uint8_t> bitmask;
	int width = 0;
	int height = 0;

	Vector<Vector<Vector2>> _march_square(const Rect2i &in_rect_arg, const Point2i &in_start) const;

	TypedArray<PackedVector2Array> _opaque_to_polygons_bind(const Rect2i &in_rect_arg, float in_epsilon) const;

protected:
	void _set_data(const Dictionary &in_d);
	Dictionary _get_data() const;

	static void register_members();

public:
	void create(const Size2i &in_size_arg);
	void create_from_image_alpha(const Ref<Image> &in_image_arg, float in_threshold = 0.1);

	void set_bitv(const Point2i &in_pos_arg, bool in_value);
	void set_bit(int in_x_arg, int in_y_arg, bool in_value);
	void set_bit_rect(const Rect2i &in_rect_arg, bool in_value);
	bool get_bitv(const Point2i &in_pos_arg) const;
	bool get_bit(int in_x_arg, int in_y_arg) const;

	int get_true_bit_count() const;

	Size2i get_size() const;
	void resize(const Size2i &in_new_size);

	void grow_mask(int in_pixels, const Rect2i &in_rect_arg);
	void shrink_mask(int in_pixels, const Rect2i &in_rect_arg);

	void blit(const Vector2i &in_pos_arg, const Ref<BitMap> &in_bitmap);
	Ref<Image> convert_to_image() const;

	Vector<Vector<Vector2>> clip_opaque_to_polygons(const Rect2i &in_rect_arg, float in_epsilon = 2.0) const;
};
