/**************************************************************************/
/*  ground_tile.cpp                                                       */

#include "ground_tile.h"

#include "cover_texel.h"

#include "core/math/math_funcs.h"
#include "core/math/math_funcs_binary.h"
#include "core/object/class_registry.h"

#include <cstring>

static_assert(GroundTile::MIN_SIZE % GroundTile::BLOCK_SIZE == 0, "A block must fit the smallest tile.");

bool GroundTile::is_valid_size(int in_size_arg) {
	return in_size_arg >= MIN_SIZE && in_size_arg <= MAX_SIZE && Math::is_power_of_2(in_size_arg);
}

void GroundTile::_allocate() {
	height_map = Image::create_empty(size, size, false, Image::FORMAT_RF);
	cover_map = Image::create_empty(size, size, false, Image::FORMAT_RF);
	color_map = Image::create_empty(size, size, false, Image::FORMAT_RGBA8);
}

bool GroundTile::_fits(const Ref<Image> &in_image_arg, Image::Format in_format_arg) const {
	return in_image_arg.is_valid() && in_image_arg->get_width() == size && in_image_arg->get_height() == size &&
			in_image_arg->get_format() == in_format_arg && !in_image_arg->has_mipmaps();
}

bool GroundTile::_contains(int in_x_arg, int in_y_arg) const {
	return in_x_arg >= 0 && in_y_arg >= 0 && in_x_arg < size && in_y_arg < size;
}

bool GroundTile::_has_block(const Vector2i &in_block_arg) const {
	const int blocks = size / BLOCK_SIZE;
	return in_block_arg.x >= 0 && in_block_arg.y >= 0 && in_block_arg.x < blocks && in_block_arg.y < blocks;
}

void GroundTile::set_size(int in_size_arg) {
	RETURN_IF_MSG(!is_valid_size(in_size_arg), vformat("Tile size must be a power of two from %d to %d.", MIN_SIZE, MAX_SIZE));
	if (in_size_arg == size) {
		return;
	}
	size = in_size_arg;
	instances.clear();
	// shortcut: a load allocates for the size, then replaces each image. Upgrade if tile loads show in a profile.
	_allocate();
	emit_changed();
}

int GroundTile::get_size() const {
	return size;
}

void GroundTile::set_height(int in_x_arg, int in_y_arg, float in_height_arg) {
	RETURN_IF_MSG(!_contains(in_x_arg, in_y_arg), "Texel out of range.");
	reinterpret_cast<float *>(height_map->ptrw())[_index(in_x_arg, in_y_arg)] = in_height_arg;
}

float GroundTile::get_height(int in_x_arg, int in_y_arg) const {
	RETURN_VALUE_IF_MSG(!_contains(in_x_arg, in_y_arg), 0.0f, "Texel out of range.");
	return reinterpret_cast<const float *>(height_map->ptr())[_index(in_x_arg, in_y_arg)];
}

void GroundTile::set_cover(int in_x_arg, int in_y_arg, uint32_t in_bits_arg) {
	RETURN_IF_MSG(!_contains(in_x_arg, in_y_arg), "Texel out of range.");
	reinterpret_cast<float *>(cover_map->ptrw())[_index(in_x_arg, in_y_arg)] = CoverTexel::from_bits(in_bits_arg).to_float();
}

uint32_t GroundTile::get_cover(int in_x_arg, int in_y_arg) const {
	RETURN_VALUE_IF_MSG(!_contains(in_x_arg, in_y_arg), 0u, "Texel out of range.");
	return CoverTexel::from_float(reinterpret_cast<const float *>(cover_map->ptr())[_index(in_x_arg, in_y_arg)]).to_bits();
}

void GroundTile::set_color(int in_x_arg, int in_y_arg, const Color &in_color) {
	RETURN_IF_MSG(!_contains(in_x_arg, in_y_arg), "Texel out of range.");
	color_map->set_pixel(in_x_arg, in_y_arg, in_color);
}

Color GroundTile::get_color(int in_x_arg, int in_y_arg) const {
	RETURN_VALUE_IF_MSG(!_contains(in_x_arg, in_y_arg), Color(), "Texel out of range.");
	return color_map->get_pixel(in_x_arg, in_y_arg);
}

float GroundTile::get_solid_height(int in_x_arg, int in_y_arg) const {
	return CoverTexel::from_bits(get_cover(in_x_arg, in_y_arg)).is_hole() ? Math::NaN : get_height(in_x_arg, in_y_arg);
}

void GroundTile::write_solid_heights(const Vector2i &in_count, int in_stride_arg, real_t *out_out) const {
	RETURN_IF_NULL(out_out);
	RETURN_IF_MSG(in_count.x < 0 || in_count.y < 0 || in_count.x > size || in_count.y > size, "Count is larger than the tile.");
	RETURN_IF_MSG(in_stride_arg < in_count.x, "Stride is smaller than a row.");
	const float *heights = reinterpret_cast<const float *>(height_map->ptr());
	const float *covers = reinterpret_cast<const float *>(cover_map->ptr());
	for (int y = 0; y < in_count.y; y++) {
		for (int x = 0; x < in_count.x; x++) {
			const int index = _index(x, y);
			out_out[y * in_stride_arg + x] = CoverTexel::from_float(covers[index]).is_hole() ? Math::NaN : heights[index];
		}
	}
}

Vector<uint32_t> GroundTile::read_block(const Vector2i &in_block_arg) const {
	RETURN_VALUE_IF_MSG(!_has_block(in_block_arg), Vector<uint32_t>(), "Block out of range.");
	Vector<uint32_t> words;
	words.resize(BLOCK_WORDS);
	uint32_t *out = words.ptrw();
	for (const Ref<Image> &map : { height_map, cover_map, color_map }) {
		const uint8_t *data = map->ptr();
		for (int row = 0; row < BLOCK_SIZE; row++, out += BLOCK_SIZE) {
			memcpy(out, data + sizeof(uint32_t) * _index(in_block_arg.x * BLOCK_SIZE, in_block_arg.y * BLOCK_SIZE + row), sizeof(uint32_t) * BLOCK_SIZE);
		}
	}
	return words;
}

void GroundTile::write_block(const Vector2i &in_block_arg, const Vector<uint32_t> &in_words) {
	RETURN_IF_MSG(!_has_block(in_block_arg), "Block out of range.");
	RETURN_IF_MSG(in_words.size() != BLOCK_WORDS, vformat("A block has %d words.", BLOCK_WORDS));
	const uint32_t *in = in_words.ptr();
	for (const Ref<Image> &map : { height_map, cover_map, color_map }) {
		uint8_t *data = map->ptrw();
		for (int row = 0; row < BLOCK_SIZE; row++, in += BLOCK_SIZE) {
			memcpy(data + sizeof(uint32_t) * _index(in_block_arg.x * BLOCK_SIZE, in_block_arg.y * BLOCK_SIZE + row), in, sizeof(uint32_t) * BLOCK_SIZE);
		}
	}
}

bool GroundTile::_instances_fit(const Vector<float> &in_data_arg) const {
	if (in_data_arg.size() % 4 != 0) {
		return false;
	}
	const float *data = in_data_arg.ptr();
	for (int i = 0; i < in_data_arg.size(); i += 4) {
		const bool finite = Math::is_finite(data[i]) && Math::is_finite(data[i + 1]) && Math::is_finite(data[i + 2]) && Math::is_finite(data[i + 3]);
		const bool inside = data[i] >= 0.0f && data[i] < size && data[i + 1] >= 0.0f && data[i + 1] < size;
		if (!finite || !inside) {
			return false;
		}
	}
	return true;
}

void GroundTile::set_instances(int in_prop, const Vector<float> &in_data_arg) {
	RETURN_IF_MSG(in_prop < 0, "Prop id cannot be negative.");
	RETURN_IF_MSG(!_instances_fit(in_data_arg), "Instances are four finite floats each, inside the tile.");
	if (in_data_arg.is_empty()) {
		instances.erase(in_prop);
	} else {
		instances[in_prop] = in_data_arg;
	}
}

Vector<float> GroundTile::get_instances(int in_prop) const {
	const HashMap<int, Vector<float>>::ConstIterator found = instances.find(in_prop);
	return found == instances.end() ? Vector<float>() : found->value;
}

void GroundTile::erase_instances(int in_prop) {
	HashMap<int, Vector<float>> kept;
	for (const KeyValue<int, Vector<float>> &entry : instances) {
		if (entry.key != in_prop) {
			kept.insert(entry.key > in_prop ? entry.key - 1 : entry.key, entry.value);
		}
	}
	instances = kept;
}

Vector2 GroundTile::get_height_range() const {
	const float *heights = reinterpret_cast<const float *>(height_map->ptr());
	float lowest = heights[0];
	float highest = heights[0];
	// shortcut: scans every texel on each call. Cache the range if a caller needs it each frame.
	for (int i = 1; i < size * size; i++) {
		lowest = MIN(lowest, heights[i]);
		highest = MAX(highest, heights[i]);
	}
	return Vector2(lowest, highest);
}

void GroundTile::set_height_map(const Ref<Image> &in_image_arg) {
	RETURN_IF_MSG(!_fits(in_image_arg, Image::FORMAT_RF), "Height map must be a float image of the tile size, without mipmaps.");
	height_map = in_image_arg;
	emit_changed();
}

Ref<Image> GroundTile::get_height_map() const {
	return height_map;
}

void GroundTile::set_cover_map(const Ref<Image> &in_image_arg) {
	RETURN_IF_MSG(!_fits(in_image_arg, Image::FORMAT_RF), "Cover map must be a float image of the tile size, without mipmaps.");
	cover_map = in_image_arg;
	emit_changed();
}

Ref<Image> GroundTile::get_cover_map() const {
	return cover_map;
}

void GroundTile::set_color_map(const Ref<Image> &in_image_arg) {
	RETURN_IF_MSG(!_fits(in_image_arg, Image::FORMAT_RGBA8), "Colour map must be an RGBA8 image of the tile size, without mipmaps.");
	color_map = in_image_arg;
	emit_changed();
}

Ref<Image> GroundTile::get_color_map() const {
	return color_map;
}

bool GroundTile::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "instance_data") {
		instances.clear();
		const Dictionary stored = in_value;
		for (const KeyValue<Variant, Variant> &entry : stored) {
			set_instances(entry.key, entry.value);
		}
		return true;
	}
	const PackedByteArray data = in_value;
	if (in_name_arg == "height_data") {
		set_height_map(Image::create_from_data(size, size, false, Image::FORMAT_RF, data));
	} else if (in_name_arg == "cover_data") {
		set_cover_map(Image::create_from_data(size, size, false, Image::FORMAT_RF, data));
	} else if (in_name_arg == "color_data") {
		set_color_map(Image::create_from_data(size, size, false, Image::FORMAT_RGBA8, data));
	} else {
		return false;
	}
	return true;
}

bool GroundTile::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "instance_data") {
		Dictionary stored;
		for (const KeyValue<int, Vector<float>> &entry : instances) {
			stored[entry.key] = entry.value;
		}
		out_ret = stored;
	} else if (in_name_arg == "height_data") {
		out_ret = height_map->get_data();
	} else if (in_name_arg == "cover_data") {
		out_ret = cover_map->get_data();
	} else if (in_name_arg == "color_data") {
		out_ret = color_map->get_data();
	} else {
		return false;
	}
	return true;
}

void GroundTile::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	// shortcut: the class default holds three blank arrays of the default size. Store blank maps as empty if that memory matters.
	in_list_arg->push_back(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "height_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
	in_list_arg->push_back(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "cover_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
	in_list_arg->push_back(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "color_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
	// Left out when empty, so a tile with no props is stored as it was before props.
	if (!instances.is_empty()) {
		in_list_arg->push_back(PropertyInfo(Variant::DICTIONARY, "instance_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
	}
}

void GroundTile::register_members() {
	ClassRegistry::bind_static_method("GroundTile", D_METHOD("is_valid_size", "size"), &GroundTile::is_valid_size);

	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &GroundTile::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &GroundTile::get_size);
	ClassRegistry::bind_method(D_METHOD("set_height", "x", "y", "height"), &GroundTile::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height", "x", "y"), &GroundTile::get_height);
	ClassRegistry::bind_method(D_METHOD("set_cover", "x", "y", "bits"), &GroundTile::set_cover);
	ClassRegistry::bind_method(D_METHOD("get_cover", "x", "y"), &GroundTile::get_cover);
	ClassRegistry::bind_method(D_METHOD("set_color", "x", "y", "color"), &GroundTile::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color", "x", "y"), &GroundTile::get_color);
	ClassRegistry::bind_method(D_METHOD("set_instances", "prop", "data"), &GroundTile::set_instances);
	ClassRegistry::bind_method(D_METHOD("get_instances", "prop"), &GroundTile::get_instances);
	ClassRegistry::bind_method(D_METHOD("erase_instances", "prop"), &GroundTile::erase_instances);
	ClassRegistry::bind_method(D_METHOD("get_height_range"), &GroundTile::get_height_range);

	ClassRegistry::bind_method(D_METHOD("set_height_map", "image"), &GroundTile::set_height_map);
	ClassRegistry::bind_method(D_METHOD("get_height_map"), &GroundTile::get_height_map);
	ClassRegistry::bind_method(D_METHOD("set_cover_map", "image"), &GroundTile::set_cover_map);
	ClassRegistry::bind_method(D_METHOD("get_cover_map"), &GroundTile::get_cover_map);
	ClassRegistry::bind_method(D_METHOD("set_color_map", "image"), &GroundTile::set_color_map);
	ClassRegistry::bind_method(D_METHOD("get_color_map"), &GroundTile::get_color_map);

	BIND_CONSTANT(MIN_SIZE);
	BIND_CONSTANT(MAX_SIZE);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_size", "get_size");
}

GroundTile::GroundTile() {
	_allocate();
}
