/**************************************************************************/
/*  noise_texture_planar.cpp                                                  */

#include "noise_texture_planar.h"

#include "noise.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

NoiseTexture2D::NoiseTexture2D() {
	noise = Ref<Noise>();

	_queue_update();
}

NoiseTexture2D::~NoiseTexture2D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (texture.is_valid()) {
		RS::get_singleton()->free_rid(texture);
	}
	if (current_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		regen_queued = false;
		WorkerThreadPool::get_singleton()->wait_for_task_completion(current_task_id);
	}
}

void NoiseTexture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &NoiseTexture2D::set_width);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &NoiseTexture2D::set_height);

	ClassRegistry::bind_method(D_METHOD("set_generate_mipmaps", "invert"), &NoiseTexture2D::set_generate_mipmaps);
	ClassRegistry::bind_method(D_METHOD("is_generating_mipmaps"), &NoiseTexture2D::is_generating_mipmaps);

	ClassRegistry::bind_method(D_METHOD("set_noise", "noise"), &NoiseTexture2D::set_noise);
	ClassRegistry::bind_method(D_METHOD("get_noise"), &NoiseTexture2D::get_noise);

	ClassRegistry::bind_method(D_METHOD("set_color_ramp", "gradient"), &NoiseTexture2D::set_color_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_ramp"), &NoiseTexture2D::get_color_ramp);

	ClassRegistry::bind_method(D_METHOD("set_seamless", "seamless"), &NoiseTexture2D::set_seamless);
	ClassRegistry::bind_method(D_METHOD("get_seamless"), &NoiseTexture2D::get_seamless);

	ClassRegistry::bind_method(D_METHOD("set_invert", "invert"), &NoiseTexture2D::set_invert);
	ClassRegistry::bind_method(D_METHOD("get_invert"), &NoiseTexture2D::get_invert);

	ClassRegistry::bind_method(D_METHOD("set_in_3d_space", "enable"), &NoiseTexture2D::set_in_3d_space);
	ClassRegistry::bind_method(D_METHOD("is_in_3d_space"), &NoiseTexture2D::is_in_3d_space);

	ClassRegistry::bind_method(D_METHOD("set_as_normal_map", "as_normal_map"), &NoiseTexture2D::set_as_normal_map);
	ClassRegistry::bind_method(D_METHOD("is_normal_map"), &NoiseTexture2D::is_normal_map);

	ClassRegistry::bind_method(D_METHOD("set_normalize", "normalize"), &NoiseTexture2D::set_normalize);
	ClassRegistry::bind_method(D_METHOD("is_normalized"), &NoiseTexture2D::is_normalized);

	ClassRegistry::bind_method(D_METHOD("set_seamless_blend_skirt", "seamless_blend_skirt"), &NoiseTexture2D::set_seamless_blend_skirt);
	ClassRegistry::bind_method(D_METHOD("get_seamless_blend_skirt"), &NoiseTexture2D::get_seamless_blend_skirt);

	ClassRegistry::bind_method(D_METHOD("set_bump_strength", "bump_strength"), &NoiseTexture2D::set_bump_strength);
	ClassRegistry::bind_method(D_METHOD("get_bump_strength"), &NoiseTexture2D::get_bump_strength);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "width", PROPERTY_HINT_RANGE, "1,2048,1,or_greater,suffix:px"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height", PROPERTY_HINT_RANGE, "1,2048,1,or_greater,suffix:px"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_mipmaps"), "set_generate_mipmaps", "is_generating_mipmaps");
	// List FastNoiseLite first for automatic resource creation, but allow subclasses for custom noise types.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "noise", PROPERTY_HINT_RESOURCE_TYPE, "FastNoiseLite,Noise", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_noise", "get_noise");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_ramp", PROPERTY_HINT_RESOURCE_TYPE, Gradient::get_static_class_name()), "set_color_ramp", "get_color_ramp");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "seamless"), "set_seamless", "get_seamless");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "invert"), "set_invert", "get_invert");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "in_3d_space"), "set_in_3d_space", "is_in_3d_space");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "as_normal_map"), "set_as_normal_map", "is_normal_map");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "normalize"), "set_normalize", "is_normalized");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "seamless_blend_skirt", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_seamless_blend_skirt", "get_seamless_blend_skirt");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bump_strength", PROPERTY_HINT_RANGE, "0,32,0.1,or_greater"), "set_bump_strength", "get_bump_strength");
}

void NoiseTexture2D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "bump_strength") {
		if (!as_normal_map) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "seamless_blend_skirt") {
		if (!seamless) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void NoiseTexture2D::_set_texture_image(const Ref<Image> &in_image_arg) {
	image = in_image_arg;
	if (image.is_valid()) {
		if (texture.is_valid()) {
			RID new_texture = RS::get_singleton()->texture_2d_create(in_image_arg);
			RS::get_singleton()->texture_replace(texture, new_texture);
		} else {
			texture = RS::get_singleton()->texture_2d_create(in_image_arg);
		}
		RS::get_singleton()->texture_set_path(texture, get_path());
	}
	emit_changed();
}

void NoiseTexture2D::_thread_done(const Ref<Image> &in_image_arg) {
	if (current_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(current_task_id);
		current_task_id = WorkerThreadPool::INVALID_TASK_ID;
	}
	_set_texture_image(in_image_arg);
	if (regen_queued) {
		current_task_id = WorkerThreadPool::get_singleton()->add_task(member_callable(this, &NoiseTexture2D::_thread_function), false, "Noise Texture 2D Image generation");
		regen_queued = false;
	}
}

void NoiseTexture2D::_thread_function() {
	member_callable(this, &NoiseTexture2D::_thread_done).call_deferred(_generate_texture());
}

void NoiseTexture2D::_queue_update() {
	if (update_queued) {
		return;
	}

	update_queued = true;
	member_callable(this, &NoiseTexture2D::_update_texture).call_deferred();
}

Ref<Image> NoiseTexture2D::_generate_texture() {
	// Prevent heap_delete due to unref() on other thread.
	Ref<Noise> ref_noise = noise;

	if (ref_noise.is_null()) {
		return Ref<Image>();
	}

	Ref<Image> new_image;

	if (seamless) {
		new_image = ref_noise->get_seamless_image(size.x, size.y, invert, in_3d_space, seamless_blend_skirt, normalize);
	} else {
		new_image = ref_noise->get_image(size.x, size.y, invert, in_3d_space, normalize);
	}
	if (color_ramp.is_valid()) {
		new_image = _modulate_with_gradient(new_image, color_ramp);
	}
	if (as_normal_map) {
		new_image->bump_map_to_normal_map(bump_strength);
	}
	if (generate_mipmaps) {
		new_image->generate_mipmaps();
	}

	return new_image;
}

Ref<Image> NoiseTexture2D::_modulate_with_gradient(Ref<Image> in_image_arg, Ref<Gradient> in_gradient) {
	int width = in_image_arg->get_width();
	int height = in_image_arg->get_height();

	Ref<Image> new_image = Image::create_empty(width, height, false, Image::FORMAT_RGBA8);

	for (int row = 0; row < height; row++) {
		for (int col = 0; col < width; col++) {
			Color pixel_color = in_image_arg->get_pixel(col, row);
			Color ramp_color = in_gradient->get_color_at_offset(pixel_color.get_luminance());
			new_image->set_pixel(col, row, ramp_color);
		}
	}

	return new_image;
}

void NoiseTexture2D::_update_texture() {
	bool use_thread = true;
#ifndef THREADS_ENABLED
	use_thread = false;
#endif
	if (first_time) {
		use_thread = false;
		first_time = false;
	}
	if (use_thread) {
		if (current_task_id == WorkerThreadPool::INVALID_TASK_ID) {
			current_task_id = WorkerThreadPool::get_singleton()->add_task(member_callable(this, &NoiseTexture2D::_thread_function), false, "Noise Texture 2D Image generation");
			regen_queued = false;
		} else {
			regen_queued = true;
		}

	} else {
		Ref<Image> new_image = _generate_texture();
		_set_texture_image(new_image);
	}
	update_queued = false;
}

void NoiseTexture2D::set_noise(Ref<Noise> in_noise) {
	if (in_noise == noise) {
		return;
	}
	if (noise.is_valid()) {
		noise->disconnect_changed(member_callable(this, &NoiseTexture2D::_queue_update));
	}
	noise = in_noise;
	if (noise.is_valid()) {
		noise->connect_changed(member_callable(this, &NoiseTexture2D::_queue_update));
	}
	_queue_update();
}

Ref<Noise> NoiseTexture2D::get_noise() {
	return noise;
}

void NoiseTexture2D::set_width(int in_width_arg) {
	RETURN_IF(in_width_arg <= 0);
	if (in_width_arg == size.x) {
		return;
	}
	size.x = in_width_arg;
	_queue_update();
}

void NoiseTexture2D::set_height(int in_height_arg) {
	RETURN_IF(in_height_arg <= 0);
	if (in_height_arg == size.y) {
		return;
	}
	size.y = in_height_arg;
	_queue_update();
}

void NoiseTexture2D::set_invert(bool in_invert) {
	if (in_invert == invert) {
		return;
	}
	invert = in_invert;
	_queue_update();
}

bool NoiseTexture2D::get_invert() const {
	return invert;
}

void NoiseTexture2D::set_in_3d_space(bool in_enable) {
	if (in_enable == in_3d_space) {
		return;
	}
	in_3d_space = in_enable;
	_queue_update();
}
bool NoiseTexture2D::is_in_3d_space() const {
	return in_3d_space;
}

void NoiseTexture2D::set_generate_mipmaps(bool in_enable) {
	if (in_enable == generate_mipmaps) {
		return;
	}
	generate_mipmaps = in_enable;
	_queue_update();
}

bool NoiseTexture2D::is_generating_mipmaps() const {
	return generate_mipmaps;
}

void NoiseTexture2D::set_seamless(bool in_seamless) {
	if (in_seamless == seamless) {
		return;
	}
	seamless = in_seamless;
	_queue_update();
	notify_property_list_changed();
}

bool NoiseTexture2D::get_seamless() {
	return seamless;
}

void NoiseTexture2D::set_seamless_blend_skirt(real_t in_blend_skirt) {
	RETURN_IF(in_blend_skirt < 0 || in_blend_skirt > 1);

	if (in_blend_skirt == seamless_blend_skirt) {
		return;
	}
	seamless_blend_skirt = in_blend_skirt;
	_queue_update();
}
real_t NoiseTexture2D::get_seamless_blend_skirt() {
	return seamless_blend_skirt;
}

void NoiseTexture2D::set_as_normal_map(bool in_as_normal_map) {
	if (in_as_normal_map == as_normal_map) {
		return;
	}
	as_normal_map = in_as_normal_map;
	_queue_update();
	notify_property_list_changed();
}

bool NoiseTexture2D::is_normal_map() {
	return as_normal_map;
}

void NoiseTexture2D::set_bump_strength(float in_bump_strength) {
	if (in_bump_strength == bump_strength) {
		return;
	}
	bump_strength = in_bump_strength;
	if (as_normal_map) {
		_queue_update();
	}
}

float NoiseTexture2D::get_bump_strength() {
	return bump_strength;
}

void NoiseTexture2D::set_color_ramp(const Ref<Gradient> &in_gradient) {
	if (in_gradient == color_ramp) {
		return;
	}
	if (color_ramp.is_valid()) {
		color_ramp->disconnect_changed(member_callable(this, &NoiseTexture2D::_queue_update));
	}
	color_ramp = in_gradient;
	if (color_ramp.is_valid()) {
		color_ramp->connect_changed(member_callable(this, &NoiseTexture2D::_queue_update));
	}
	_queue_update();
}

void NoiseTexture2D::set_normalize(bool in_normalize) {
	if (normalize == in_normalize) {
		return;
	}
	normalize = in_normalize;
	_queue_update();
}

bool NoiseTexture2D::is_normalized() const {
	return normalize;
}

Ref<Gradient> NoiseTexture2D::get_color_ramp() const {
	return color_ramp;
}

int NoiseTexture2D::get_width() const {
	return size.x;
}

int NoiseTexture2D::get_height() const {
	return size.y;
}

RID NoiseTexture2D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_2d_placeholder_create();
	}

	return texture;
}

Ref<Image> NoiseTexture2D::get_image() const {
	return image;
}
