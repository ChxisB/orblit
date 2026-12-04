/**************************************************************************/
/*  noise_texture_spatial.cpp                                                  */

#include "noise_texture_spatial.h"

#include "noise.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

NoiseTexture3D::NoiseTexture3D() {
	noise = Ref<Noise>();

	_queue_update();
}

NoiseTexture3D::~NoiseTexture3D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (texture.is_valid()) {
		RS::get_singleton()->free_rid(texture);
	}
	if (current_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		regen_queued = false;
		WorkerThreadPool::get_singleton()->wait_for_task_completion(current_task_id);
	}
}

void NoiseTexture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &NoiseTexture3D::set_width);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &NoiseTexture3D::set_height);
	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &NoiseTexture3D::set_depth);

	ClassRegistry::bind_method(D_METHOD("set_noise", "noise"), &NoiseTexture3D::set_noise);
	ClassRegistry::bind_method(D_METHOD("get_noise"), &NoiseTexture3D::get_noise);

	ClassRegistry::bind_method(D_METHOD("set_color_ramp", "gradient"), &NoiseTexture3D::set_color_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_ramp"), &NoiseTexture3D::get_color_ramp);

	ClassRegistry::bind_method(D_METHOD("set_seamless", "seamless"), &NoiseTexture3D::set_seamless);
	ClassRegistry::bind_method(D_METHOD("get_seamless"), &NoiseTexture3D::get_seamless);

	ClassRegistry::bind_method(D_METHOD("set_invert", "invert"), &NoiseTexture3D::set_invert);
	ClassRegistry::bind_method(D_METHOD("get_invert"), &NoiseTexture3D::get_invert);

	ClassRegistry::bind_method(D_METHOD("set_normalize", "normalize"), &NoiseTexture3D::set_normalize);
	ClassRegistry::bind_method(D_METHOD("is_normalized"), &NoiseTexture3D::is_normalized);

	ClassRegistry::bind_method(D_METHOD("set_seamless_blend_skirt", "seamless_blend_skirt"), &NoiseTexture3D::set_seamless_blend_skirt);
	ClassRegistry::bind_method(D_METHOD("get_seamless_blend_skirt"), &NoiseTexture3D::get_seamless_blend_skirt);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "width", PROPERTY_HINT_RANGE, "1,2048,1,or_greater,suffix:px"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height", PROPERTY_HINT_RANGE, "1,2048,1,or_greater,suffix:px"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "depth", PROPERTY_HINT_RANGE, "1,2048,1,or_greater,suffix:px"), "set_depth", "get_depth");
	// List FastNoiseLite first for automatic resource creation, but allow subclasses for custom noise types.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "noise", PROPERTY_HINT_RESOURCE_TYPE, "FastNoiseLite,Noise", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_noise", "get_noise");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_ramp", PROPERTY_HINT_RESOURCE_TYPE, Gradient::get_static_class_name()), "set_color_ramp", "get_color_ramp");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "seamless"), "set_seamless", "get_seamless");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "invert"), "set_invert", "get_invert");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "normalize"), "set_normalize", "is_normalized");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "seamless_blend_skirt", PROPERTY_HINT_RANGE, "0.05,1,0.001"), "set_seamless_blend_skirt", "get_seamless_blend_skirt");
}

void NoiseTexture3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "seamless_blend_skirt") {
		if (!seamless) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void NoiseTexture3D::_set_texture_data(const TypedArray<Image> &in_data_arg) {
	if (!in_data_arg.is_empty()) {
		Vector<Ref<Image>> data;

		data.resize(in_data_arg.size());

		for (int i = 0; i < data.size(); i++) {
			data.write[i] = in_data_arg[i];
		}

		if (texture.is_valid()) {
			RID new_texture = RS::get_singleton()->texture_3d_create(data[0]->get_format(), data[0]->get_width(), data[0]->get_height(), data.size(), false, data);
			RS::get_singleton()->texture_replace(texture, new_texture);
		} else {
			texture = RS::get_singleton()->texture_3d_create(data[0]->get_format(), data[0]->get_width(), data[0]->get_height(), data.size(), false, data);
		}
		format = data[0]->get_format();
	}
	emit_changed();
}

void NoiseTexture3D::_thread_done(const TypedArray<Image> &in_data_arg) {
	if (current_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(current_task_id);
		current_task_id = WorkerThreadPool::INVALID_TASK_ID;
	}
	_set_texture_data(in_data_arg);
	if (regen_queued) {
		current_task_id = WorkerThreadPool::get_singleton()->add_task(member_callable(this, &NoiseTexture3D::_thread_function), false, "Noise Texture 3D Image generation");
		regen_queued = false;
	}
}

void NoiseTexture3D::_thread_function() {
	member_callable(this, &NoiseTexture3D::_thread_done).call_deferred(_generate_texture());
}

void NoiseTexture3D::_queue_update() {
	if (update_queued) {
		return;
	}

	update_queued = true;
	member_callable(this, &NoiseTexture3D::_update_texture).call_deferred();
}

TypedArray<Image> NoiseTexture3D::_generate_texture() {
	// Prevent heap_delete due to unref() on other thread.
	Ref<Noise> ref_noise = noise;

	if (ref_noise.is_null()) {
		return TypedArray<Image>();
	}

	RETURN_VALUE_IF_MSG((int64_t)width * height * depth > Image::MAX_PIXELS, TypedArray<Image>(), "The NoiseTexture3D is too big, consider lowering its width, height, or depth.");

	Vector<Ref<Image>> images;

	if (seamless) {
		images = ref_noise->_get_seamless_image(width, height, depth, invert, true, seamless_blend_skirt, normalize);
	} else {
		images = ref_noise->_get_image(width, height, depth, invert, true, normalize);
	}

	if (color_ramp.is_valid()) {
		for (int i = 0; i < images.size(); i++) {
			images.write[i] = _modulate_with_gradient(images[i], color_ramp);
		}
	}

	TypedArray<Image> new_data;
	new_data.resize(images.size());

	for (int i = 0; i < new_data.size(); i++) {
		new_data[i] = images[i];
	}

	return new_data;
}

Ref<Image> NoiseTexture3D::_modulate_with_gradient(Ref<Image> in_image_arg, Ref<Gradient> in_gradient) {
	int w = in_image_arg->get_width();
	int h = in_image_arg->get_height();

	Ref<Image> new_image = Image::create_empty(w, h, false, Image::FORMAT_RGBA8);

	for (int row = 0; row < h; row++) {
		for (int col = 0; col < w; col++) {
			Color pixel_color = in_image_arg->get_pixel(col, row);
			Color ramp_color = in_gradient->get_color_at_offset(pixel_color.get_luminance());
			new_image->set_pixel(col, row, ramp_color);
		}
	}

	return new_image;
}

void NoiseTexture3D::_update_texture() {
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
			current_task_id = WorkerThreadPool::get_singleton()->add_task(member_callable(this, &NoiseTexture3D::_thread_function), false, "Noise Texture 3D Image generation");
			regen_queued = false;
		} else {
			regen_queued = true;
		}

	} else {
		TypedArray<Image> new_data = _generate_texture();
		_set_texture_data(new_data);
	}
	update_queued = false;
}

void NoiseTexture3D::set_noise(Ref<Noise> in_noise) {
	if (in_noise == noise) {
		return;
	}
	if (noise.is_valid()) {
		noise->disconnect_changed(member_callable(this, &NoiseTexture3D::_queue_update));
	}
	noise = in_noise;
	if (noise.is_valid()) {
		noise->connect_changed(member_callable(this, &NoiseTexture3D::_queue_update));
	}
	_queue_update();
}

Ref<Noise> NoiseTexture3D::get_noise() {
	return noise;
}

void NoiseTexture3D::set_width(int in_width_arg) {
	RETURN_IF(in_width_arg <= 0);
	if (in_width_arg == width) {
		return;
	}
	width = in_width_arg;
	_queue_update();
}

void NoiseTexture3D::set_height(int in_height_arg) {
	RETURN_IF(in_height_arg <= 0);
	if (in_height_arg == height) {
		return;
	}
	height = in_height_arg;
	_queue_update();
}

void NoiseTexture3D::set_depth(int in_depth) {
	RETURN_IF(in_depth <= 0);
	if (in_depth == depth) {
		return;
	}
	depth = in_depth;
	_queue_update();
}

void NoiseTexture3D::set_invert(bool in_invert) {
	if (in_invert == invert) {
		return;
	}
	invert = in_invert;
	_queue_update();
}

bool NoiseTexture3D::get_invert() const {
	return invert;
}

void NoiseTexture3D::set_seamless(bool in_seamless) {
	if (in_seamless == seamless) {
		return;
	}
	seamless = in_seamless;
	_queue_update();
	notify_property_list_changed();
}

bool NoiseTexture3D::get_seamless() {
	return seamless;
}

void NoiseTexture3D::set_seamless_blend_skirt(real_t in_blend_skirt) {
	RETURN_IF(in_blend_skirt < 0.05 || in_blend_skirt > 1);

	if (in_blend_skirt == seamless_blend_skirt) {
		return;
	}
	seamless_blend_skirt = in_blend_skirt;
	_queue_update();
}
real_t NoiseTexture3D::get_seamless_blend_skirt() {
	return seamless_blend_skirt;
}

void NoiseTexture3D::set_color_ramp(const Ref<Gradient> &in_gradient) {
	if (in_gradient == color_ramp) {
		return;
	}
	if (color_ramp.is_valid()) {
		color_ramp->disconnect_changed(member_callable(this, &NoiseTexture3D::_queue_update));
	}
	color_ramp = in_gradient;
	if (color_ramp.is_valid()) {
		color_ramp->connect_changed(member_callable(this, &NoiseTexture3D::_queue_update));
	}
	_queue_update();
}

void NoiseTexture3D::set_normalize(bool in_normalize) {
	if (normalize == in_normalize) {
		return;
	}
	normalize = in_normalize;
	_queue_update();
}

bool NoiseTexture3D::is_normalized() const {
	return normalize;
}

Ref<Gradient> NoiseTexture3D::get_color_ramp() const {
	return color_ramp;
}

int NoiseTexture3D::get_width() const {
	return width;
}

int NoiseTexture3D::get_height() const {
	return height;
}

int NoiseTexture3D::get_depth() const {
	return depth;
}

bool NoiseTexture3D::has_mipmaps() const {
	return false;
}

RID NoiseTexture3D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_3d_placeholder_create();
	}

	return texture;
}

Vector<Ref<Image>> NoiseTexture3D::get_data() const {
	RETURN_VALUE_IF(!texture.is_valid(), Vector<Ref<Image>>());
	return RS::get_singleton()->texture_3d_get(texture);
}

Image::Format NoiseTexture3D::get_format() const {
	return format;
}
