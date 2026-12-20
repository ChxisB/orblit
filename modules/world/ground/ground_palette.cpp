/**************************************************************************/
/*  ground_palette.cpp                                                    */

#include "ground_palette.h"

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

namespace {

// A private RGBA8 copy of the pixels of a texture, or null when it has none.
// The copy is private because the texture may hand out its own image.
Ref<Image> read_rgba(const Ref<Texture2D> &in_texture) {
	if (in_texture.is_null()) {
		return Ref<Image>();
	}
	const Ref<Image> source = in_texture->get_image();
	if (source.is_null() || source->is_empty()) {
		return Ref<Image>();
	}
	Ref<Image> image = Image::create_from_data(source->get_width(), source->get_height(), source->has_mipmaps(), source->get_format(), source->get_data());
	if (image->is_compressed()) {
		RETURN_VALUE_IF_MSG(image->decompress() != OK, Ref<Image>(), "Could not decompress a ground texture.");
	}
	image->clear_mipmaps();
	image->convert(Image::FORMAT_RGBA8);
	return image;
}

// Every layer of an array must match in size and mipmaps.
Ref<Image> fit_layer(Ref<Image> in_image_arg, int in_size_arg, const Color &in_blank) {
	if (in_image_arg.is_null()) {
		in_image_arg = Image::create_empty(in_size_arg, in_size_arg, false, Image::FORMAT_RGBA8);
		in_image_arg->fill(in_blank);
	} else if (in_image_arg->get_width() != in_size_arg || in_image_arg->get_height() != in_size_arg) {
		in_image_arg->resize(in_size_arg, in_size_arg, Image::INTERPOLATE_LANCZOS);
	}
	in_image_arg->generate_mipmaps();
	return in_image_arg;
}

} // namespace

void GroundPalette::_on_slot_changed() {
	emit_changed();
}

int GroundPalette::_find_size() const {
	for (const Ref<GroundSlot> &slot : slots) {
		if (slot.is_null()) {
			continue;
		}
		const Ref<Texture2D> found = slot->get_albedo().is_valid() ? slot->get_albedo() : slot->get_normal();
		if (found.is_valid() && found->get_width() > 0) {
			return MAX(found->get_width(), found->get_height());
		}
	}
	return 0;
}

void GroundPalette::set_slots(const TypedArray<GroundSlot> &in_slots) {
	RETURN_IF_MSG(in_slots.size() > MAX_SLOTS, vformat("A palette holds at most %d slots.", MAX_SLOTS));
	const Callable on_changed = member_callable(this, &GroundPalette::_on_slot_changed);
	for (const Ref<GroundSlot> &slot : slots) {
		if (slot.is_valid()) {
			slot->disconnect_changed(on_changed);
		}
	}
	slots.clear();
	for (int i = 0; i < in_slots.size(); i++) {
		const Ref<GroundSlot> slot = in_slots[i];
		if (slot.is_valid()) {
			slot->connect_changed(on_changed);
		}
		slots.push_back(slot);
	}
	emit_changed();
}

TypedArray<GroundSlot> GroundPalette::get_slots() const {
	TypedArray<GroundSlot> result;
	for (const Ref<GroundSlot> &slot : slots) {
		result.push_back(slot);
	}
	return result;
}

int GroundPalette::get_slot_count() const {
	return slots.size();
}

void GroundPalette::set_auto_base(int in_slot) {
	RETURN_IF_BAD_INDEX(in_slot, MAX_SLOTS);
	auto_base = in_slot;
	emit_changed();
}

int GroundPalette::get_auto_base() const {
	return auto_base;
}

void GroundPalette::set_auto_overlay(int in_slot) {
	RETURN_IF_BAD_INDEX(in_slot, MAX_SLOTS);
	auto_overlay = in_slot;
	emit_changed();
}

int GroundPalette::get_auto_overlay() const {
	return auto_overlay;
}

void GroundPalette::set_auto_slope(float in_degrees) {
	RETURN_IF_MSG(!(in_degrees >= 0.0f && in_degrees <= 90.0f), "Auto slope must be from 0 to 90 degrees.");
	auto_slope = in_degrees;
	emit_changed();
}

float GroundPalette::get_auto_slope() const {
	return auto_slope;
}

void GroundPalette::set_blend_depth(float in_depth) {
	RETURN_IF_MSG(!(in_depth > 0.0f && in_depth <= 1.0f), "Blend depth must be above 0 and at most 1.");
	blend_depth = in_depth;
	emit_changed();
}

float GroundPalette::get_blend_depth() const {
	return blend_depth;
}

Vector<Ref<Image>> GroundPalette::make_images(Kind in_kind) const {
	const int size = _find_size();
	Vector<Ref<Image>> images;
	if (size == 0) {
		return images;
	}
	for (const Ref<GroundSlot> &slot : slots) {
		Ref<Image> image;
		if (slot.is_valid()) {
			image = read_rgba(in_kind == KIND_ALBEDO ? slot->get_albedo() : slot->get_normal());
		}
		images.push_back(image);
	}
	const Color blank = in_kind == KIND_ALBEDO ? Color(0.5f, 0.5f, 0.5f, 0.5f) : Color(0.5f, 0.5f, 1.0f, 1.0f);
	for (Ref<Image> &image : images) {
		image = fit_layer(image, size, blank);
	}
	return images;
}

Vector<float> GroundPalette::get_repeat_lengths() const {
	Vector<float> lengths;
	for (int i = 0; i < MAX_SLOTS; i++) {
		const bool filled = i < (int)slots.size() && slots[i].is_valid();
		lengths.push_back(filled ? slots[i]->get_repeat_length() : GroundSlot::DEFAULT_REPEAT_LENGTH);
	}
	return lengths;
}

void GroundPalette::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_slots", "slots"), &GroundPalette::set_slots);
	ClassRegistry::bind_method(D_METHOD("get_slots"), &GroundPalette::get_slots);
	ClassRegistry::bind_method(D_METHOD("get_slot_count"), &GroundPalette::get_slot_count);
	ClassRegistry::bind_method(D_METHOD("set_auto_base", "slot"), &GroundPalette::set_auto_base);
	ClassRegistry::bind_method(D_METHOD("get_auto_base"), &GroundPalette::get_auto_base);
	ClassRegistry::bind_method(D_METHOD("set_auto_overlay", "slot"), &GroundPalette::set_auto_overlay);
	ClassRegistry::bind_method(D_METHOD("get_auto_overlay"), &GroundPalette::get_auto_overlay);
	ClassRegistry::bind_method(D_METHOD("set_auto_slope", "degrees"), &GroundPalette::set_auto_slope);
	ClassRegistry::bind_method(D_METHOD("get_auto_slope"), &GroundPalette::get_auto_slope);
	ClassRegistry::bind_method(D_METHOD("set_blend_depth", "depth"), &GroundPalette::set_blend_depth);
	ClassRegistry::bind_method(D_METHOD("get_blend_depth"), &GroundPalette::get_blend_depth);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "slots", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("GroundSlot")), "set_slots", "get_slots");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "auto_base", PROPERTY_HINT_RANGE, "0,31,1"), "set_auto_base", "get_auto_base");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "auto_overlay", PROPERTY_HINT_RANGE, "0,31,1"), "set_auto_overlay", "get_auto_overlay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_slope", PROPERTY_HINT_RANGE, "0,90,0.1,suffix:deg"), "set_auto_slope", "get_auto_slope");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_depth", PROPERTY_HINT_RANGE, "0.001,1,0.001"), "set_blend_depth", "get_blend_depth");
}
