/**************************************************************************/
/*  render_scene_buffers_rendering_device.cpp                                           */

#include "render_scene_buffers_rendering_device.h"

#include "core/object/class_registry.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/rendering_device_binds.h"
#include "systems/rendering/rendering_system.h" // IWYU pragma: keep // Needed to bind RenderingSystemEnums enums.
#include "systems/rendering/rendering_system_enums.h"

RenderSceneBuffersRD::RenderSceneBuffersRD() {
}

RenderSceneBuffersRD::~RenderSceneBuffersRD() {
	cleanup();

	data_buffers.clear();

	RendererRD::MaterialStorage::get_singleton()->samplers_rd_free(samplers);
}

void RenderSceneBuffersRD::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_texture", "context", "name"), &RenderSceneBuffersRD::has_texture);
	ClassRegistry::bind_method(D_METHOD("create_texture", "context", "name", "data_format", "usage_bits", "texture_samples", "size", "layers", "mipmaps", "unique", "discardable"), &RenderSceneBuffersRD::create_texture);
	ClassRegistry::bind_method(D_METHOD("create_texture_from_format", "context", "name", "format", "view", "unique"), &RenderSceneBuffersRD::_create_texture_from_format);
	ClassRegistry::bind_method(D_METHOD("create_texture_view", "context", "name", "view_name", "view"), &RenderSceneBuffersRD::_create_texture_view);
	ClassRegistry::bind_method(D_METHOD("get_texture", "context", "name"), &RenderSceneBuffersRD::get_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture_format", "context", "name"), &RenderSceneBuffersRD::_get_texture_format);
	ClassRegistry::bind_method(D_METHOD("get_texture_slice", "context", "name", "layer", "mipmap", "layers", "mipmaps"), &RenderSceneBuffersRD::get_texture_slice);
	ClassRegistry::bind_method(D_METHOD("get_texture_slice_view", "context", "name", "layer", "mipmap", "layers", "mipmaps", "view"), &RenderSceneBuffersRD::_get_texture_slice_view);
	ClassRegistry::bind_method(D_METHOD("get_texture_slice_size", "context", "name", "mipmap"), &RenderSceneBuffersRD::get_texture_slice_size);
	ClassRegistry::bind_method(D_METHOD("clear_context", "context"), &RenderSceneBuffersRD::clear_context);

	// Access to some core buffers so users don't need to know their names.
	ClassRegistry::bind_method(D_METHOD("get_color_texture", "msaa"), &RenderSceneBuffersRD::_get_color_texture, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_color_layer", "layer", "msaa"), &RenderSceneBuffersRD::_get_color_layer, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_depth_texture", "msaa"), &RenderSceneBuffersRD::_get_depth_texture, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_depth_layer", "layer", "msaa"), &RenderSceneBuffersRD::_get_depth_layer, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_velocity_texture", "msaa"), &RenderSceneBuffersRD::_get_velocity_texture, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_velocity_layer", "layer", "msaa"), &RenderSceneBuffersRD::_get_velocity_layer, DEFVAL(false));

	// Expose a few properties we're likely to use externally
	ClassRegistry::bind_method(D_METHOD("get_render_target"), &RenderSceneBuffersRD::get_render_target);
	ClassRegistry::bind_method(D_METHOD("get_view_count"), &RenderSceneBuffersRD::get_view_count);
	ClassRegistry::bind_method(D_METHOD("get_internal_size"), &RenderSceneBuffersRD::get_internal_size);
	ClassRegistry::bind_method(D_METHOD("get_target_size"), &RenderSceneBuffersRD::get_target_size);
	ClassRegistry::bind_method(D_METHOD("get_scaling_3d_mode"), &RenderSceneBuffersRD::get_scaling_3d_mode);
	ClassRegistry::bind_method(D_METHOD("get_fsr_sharpness"), &RenderSceneBuffersRD::get_fsr_sharpness);
	ClassRegistry::bind_method(D_METHOD("get_msaa_3d"), &RenderSceneBuffersRD::get_msaa_3d);
	ClassRegistry::bind_method(D_METHOD("get_texture_samples"), &RenderSceneBuffersRD::get_texture_samples);
	ClassRegistry::bind_method(D_METHOD("get_screen_space_aa"), &RenderSceneBuffersRD::get_screen_space_aa);
	ClassRegistry::bind_method(D_METHOD("get_use_taa"), &RenderSceneBuffersRD::get_use_taa);
	ClassRegistry::bind_method(D_METHOD("get_use_debanding"), &RenderSceneBuffersRD::get_use_debanding);
}

void RenderSceneBuffersRD::update_sizes(NamedTexture &in_named_texture) {
	RETURN_IF(in_named_texture.texture.is_null());

	in_named_texture.sizes.resize(in_named_texture.format.mipmaps);

	Size2i mipmap_size = Size2i(in_named_texture.format.width, in_named_texture.format.height);
	for (uint32_t mipmap = 0; mipmap < in_named_texture.format.mipmaps; mipmap++) {
		in_named_texture.sizes.ptrw()[mipmap] = mipmap_size;

		mipmap_size = Size2i(mipmap_size.width >> 1, mipmap_size.height >> 1).maxi(1);
	}
}

void RenderSceneBuffersRD::free_named_texture(NamedTexture &in_named_texture) {
	if (in_named_texture.texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(in_named_texture.texture);
	}
	in_named_texture.texture = RID();
	in_named_texture.slices.clear(); // slices should be freed automatically as dependents...
}

void RenderSceneBuffersRD::update_samplers() {
	float computed_mipmap_bias = texture_mipmap_bias;

	if (use_taa || (RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode) == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL)) {
		// Use negative mipmap LOD bias when TAA or FSR2 is enabled to compensate for loss of sharpness.
		// This restores sharpness in still images to be roughly at the same level as without TAA,
		// but moving scenes will still be blurrier.
		computed_mipmap_bias -= 0.5;
	}

	if (screen_space_aa == RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_FXAA) {
		// Use negative mipmap LOD bias when FXAA is enabled to compensate for loss of sharpness.
		// If both TAA and FXAA are enabled, combine their negative LOD biases together.
		computed_mipmap_bias -= 0.25;
	}

	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	material_storage->samplers_rd_free(samplers);
	samplers = material_storage->samplers_rd_allocate(computed_mipmap_bias, anisotropic_filtering_level);
}

void RenderSceneBuffersRD::cleanup() {
	// Free our data buffers (but don't destroy them)
	for (KeyValue<StringName, Ref<RenderBufferCustomDataRD>> &E : data_buffers) {
		E.value->free_data();
	}

	// Clear our named textures
	for (KeyValue<NTKey, NamedTexture> &E : named_textures) {
		free_named_texture(E.value);
	}
	named_textures.clear();

	// Clear weight_buffer / blur textures.
	for (WeightBuffers &weight_buffer : weight_buffers) {
		if (weight_buffer.weight.is_valid()) {
			RenderingDevice::get_singleton()->free_rid(weight_buffer.weight);
			weight_buffer.weight = RID();
		}
	}

#ifdef METAL_ENABLED
	if (mfx_spatial_context) {
		heap_delete(mfx_spatial_context);
		mfx_spatial_context = nullptr;
	}
#endif
}

void RenderSceneBuffersRD::configure(const RenderSceneBuffersConfiguration *in_config) {
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

	render_target = in_config->get_render_target();
	force_hdr = texture_storage->render_target_is_using_hdr(render_target);

	target_size = in_config->get_target_size();
	internal_size = in_config->get_internal_size();
	view_count = in_config->get_view_count();

	scaling_3d_mode = in_config->get_scaling_3d_mode();
	msaa_3d = in_config->get_msaa_3d();
	screen_space_aa = in_config->get_screen_space_aa();

	fsr_sharpness = in_config->get_fsr_sharpness();
	texture_mipmap_bias = in_config->get_texture_mipmap_bias();
	anisotropic_filtering_level = in_config->get_anisotropic_filtering_level();
	use_taa = in_config->get_use_taa();
	use_debanding = in_config->get_use_debanding();

	RETURN_IF_MSG(view_count == 0, "Must have at least 1 view");

	vrs_mode = texture_storage->render_target_get_vrs_mode(render_target);

	update_samplers();

	// cleanout any old buffers we had.
	cleanup();

	// Create our color buffer.
	const bool resolve_target = msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	create_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR, get_base_data_format(), get_color_usage_bits(resolve_target, false, can_be_storage));

	// TODO: Detect when it is safe to use RenderingDevice::TEXTURE_USAGE_TRANSIENT_BIT for RB_TEX_DEPTH, RB_TEX_COLOR_MSAA and/or RB_TEX_DEPTH_MSAA.
	// (it means we cannot sample from it, we cannot copy from/to it) to save VRAM (and maybe performance too).

	// Create our depth buffer.
	create_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH, get_depth_format(resolve_target, false, can_be_storage), get_depth_usage_bits(resolve_target, false, can_be_storage));

	// Create our MSAA buffers.
	if (msaa_3d == RenderingSystemEnums::VIEWPORT_MSAA_DISABLED) {
		texture_samples = RenderingDevice::TEXTURE_SAMPLES_1;
	} else {
		texture_samples = msaa_to_samples(msaa_3d);
		create_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA, get_base_data_format(), get_color_usage_bits(false, true, can_be_storage), texture_samples, Size2i(), 0, 1, true, true);
		create_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA, get_depth_format(false, true, can_be_storage), get_depth_usage_bits(false, true, can_be_storage), texture_samples, Size2i(), 0, 1, true, true);
	}

	// VRS (note, our vrs object will only be set if VRS is supported)
	RID vrs_texture;
	if (vrs && vrs_mode != RenderingSystemEnums::VIEWPORT_VRS_DISABLED) {
		vrs_texture = create_texture(RB_SCOPE_VRS, RB_TEXTURE, get_vrs_format(), get_vrs_usage_bits(), RenderingDevice::TEXTURE_SAMPLES_1, vrs->get_vrs_texture_size(internal_size));
	}

	// (re-)configure any named buffers
	for (KeyValue<StringName, Ref<RenderBufferCustomDataRD>> &E : data_buffers) {
		E.value->configure(this);
	}
}

void RenderSceneBuffersRD::configure_for_reflections(const Size2i in_reflection_size) {
	// For now our render buffers for reflections are only used for effects/environment (Sky/Fog/Etc)
	// Possibly at some point move our entire reflection atlas buffer management into this class

	target_size = in_reflection_size;
	internal_size = in_reflection_size;
	render_target = RID();
	scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
	fsr_sharpness = 0.0;
	msaa_3d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
	use_taa = false;
	use_debanding = false;
	view_count = 1;

	// cleanout any old buffers we had.
	cleanup();

	// (re-)configure any named buffers
	for (KeyValue<StringName, Ref<RenderBufferCustomDataRD>> &E : data_buffers) {
		E.value->configure(this);
	}
}

void RenderSceneBuffersRD::set_fsr_sharpness(float in_fsr_sharpness) {
	fsr_sharpness = in_fsr_sharpness;
}

void RenderSceneBuffersRD::set_texture_mipmap_bias(float in_texture_mipmap_bias) {
	texture_mipmap_bias = in_texture_mipmap_bias;

	update_samplers();
}

void RenderSceneBuffersRD::set_anisotropic_filtering_level(RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) {
	anisotropic_filtering_level = in_anisotropic_filtering_level;

	update_samplers();
}

void RenderSceneBuffersRD::set_use_debanding(bool in_use_debanding) {
	use_debanding = in_use_debanding;
}

#ifdef METAL_ENABLED
void RenderSceneBuffersRD::ensure_mfx(RendererRD::MFXSpatialEffect *in_effect) {
	if (mfx_spatial_context) {
		return;
	}

	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RenderingDevice *rd = RenderingDevice::get_singleton();

	// Determine the output format of the render target.
	RID dest = texture_storage->render_target_get_rd_texture(render_target);
	RenderingDevice::TextureFormat tf = rd->texture_get_format(dest);
	RenderingDevice::DataFormat output_format = tf.format;

	RendererRD::MFXSpatialEffect::CreateParams params = {
		.input_size = internal_size,
		.output_size = target_size,
		.input_format = get_base_data_format(),
		.output_format = output_format,
	};

	mfx_spatial_context = in_effect->create_context(params);
}
#endif

// Named textures

bool RenderSceneBuffersRD::has_texture(const StringName &in_context_arg, const StringName &in_texture_name) const {
	NTKey key(in_context_arg, in_texture_name);

	return named_textures.has(key);
}

RID RenderSceneBuffersRD::create_texture(const StringName &in_context_arg, const StringName &in_texture_name, const RenderingDevice::DataFormat in_data_format, const uint32_t in_usage_bits, const RenderingDevice::TextureSamples in_texture_samples, const Size2i in_size_arg, const uint32_t in_layers, const uint32_t in_mipmaps, bool in_unique, bool in_discardable) {
	// Keep some useful data, we use default values when these are 0.
	Size2i size = in_size_arg == Size2i(0, 0) ? internal_size : in_size_arg;
	uint32_t layers = in_layers == 0 ? view_count : in_layers;
	uint32_t mipmaps = in_mipmaps == 0 ? 1 : in_mipmaps;

	// Create our texture
	RenderingDevice::TextureFormat tf;
	tf.format = in_data_format;
	if (layers > 1) {
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
	}

	tf.width = size.x;
	tf.height = size.y;
	tf.depth = 1;
	tf.array_layers = layers;
	tf.mipmaps = mipmaps;
	tf.usage_bits = in_usage_bits;
	tf.samples = in_texture_samples;
	tf.is_discardable = in_discardable;

	return create_texture_from_format(in_context_arg, in_texture_name, tf, RenderingDevice::TextureView(), in_unique);
}

RID RenderSceneBuffersRD::_create_texture_from_format(const StringName &in_context_arg, const StringName &in_texture_name, const Ref<RDTextureFormat> &in_texture_format, const Ref<RDTextureView> &in_view, bool in_unique) {
	RETURN_VALUE_IF(in_texture_format.is_null(), RID());

	RenderingDevice::TextureView texture_view;
	if (in_view.is_valid()) { // only use when supplied, else default.
		texture_view = in_view->base;
	}

	return create_texture_from_format(in_context_arg, in_texture_name, in_texture_format->base, texture_view, in_unique);
}

RID RenderSceneBuffersRD::create_texture_from_format(const StringName &in_context_arg, const StringName &in_texture_name, const RenderingDevice::TextureFormat &in_texture_format, RenderingDevice::TextureView in_view, bool in_unique) {
	// TODO in_unique, if in_unique is true, this is a texture that can be shared. This will be implemented later as an optimization.

	NTKey key(in_context_arg, in_texture_name);

	// check if this is a known texture
	if (named_textures.has(key)) {
		return named_textures[key].texture;
	}

	// Add a new entry..
	NamedTexture &named_texture = named_textures[key];
	named_texture.format = in_texture_format;
	named_texture.is_unique = in_unique;
	named_texture.texture = RenderingDevice::get_singleton()->texture_create(in_texture_format, in_view);

	Array arr = { in_context_arg, in_texture_name };
	RenderingDevice::get_singleton()->set_resource_name(named_texture.texture, String("RenderBuffer {0}/{1}").format(arr));

	update_sizes(named_texture);

	// The rest is lazy created..

	return named_texture.texture;
}

RID RenderSceneBuffersRD::_create_texture_view(const StringName &in_context_arg, const StringName &in_texture_name, const StringName &in_view_name, const Ref<RDTextureView> in_view) {
	RenderingDevice::TextureView texture_view;
	if (in_view.is_valid()) { // only use when supplied, else default.
		texture_view = in_view->base;
	}

	return create_texture_view(in_context_arg, in_texture_name, in_view_name, texture_view);
}

RID RenderSceneBuffersRD::create_texture_view(const StringName &in_context_arg, const StringName &in_texture_name, const StringName &in_view_name, RenderingDevice::TextureView in_view) {
	NTKey view_key(in_context_arg, in_view_name);

	// check if this is a known texture
	if (named_textures.has(view_key)) {
		return named_textures[view_key].texture;
	}

	NTKey key(in_context_arg, in_texture_name);

	RETURN_VALUE_IF(!named_textures.has(key), RID());

	NamedTexture &named_texture = named_textures[key];
	NamedTexture &view_texture = named_textures[view_key];

	view_texture.format = named_texture.format;
	view_texture.is_unique = named_texture.is_unique;

	view_texture.texture = RenderingDevice::get_singleton()->texture_create_shared(in_view, named_texture.texture);

	Array arr = { in_context_arg, in_view_name };
	RenderingDevice::get_singleton()->set_resource_name(view_texture.texture, String("RenderBuffer View {0}/{1}").format(arr));

	update_sizes(named_texture);

	return view_texture.texture;
}

RID RenderSceneBuffersRD::get_texture(const StringName &in_context_arg, const StringName &in_texture_name) const {
	NTKey key(in_context_arg, in_texture_name);

	RETURN_VALUE_IF(!named_textures.has(key), RID());

	return named_textures[key].texture;
}

Ref<RDTextureFormat> RenderSceneBuffersRD::_get_texture_format(const StringName &in_context_arg, const StringName &in_texture_name) const {
	Ref<RDTextureFormat> tf;
	tf.instantiate();

	tf->base = get_texture_format(in_context_arg, in_texture_name);

	return tf;
}

RID RenderSceneBuffersRD::_get_texture_slice_view(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers, const uint32_t in_mipmaps, const Ref<RDTextureView> in_view) {
	RenderingDevice::TextureView texture_view;
	if (in_view.is_valid()) {
		texture_view = in_view->base;
	}

	return get_texture_slice_view(in_context_arg, in_texture_name, in_layer, in_mipmap, in_layers, in_mipmaps, texture_view);
}

const RenderingDevice::TextureFormat RenderSceneBuffersRD::get_texture_format(const StringName &in_context_arg, const StringName &in_texture_name) const {
	NTKey key(in_context_arg, in_texture_name);

	RETURN_VALUE_IF(!named_textures.has(key), RenderingDevice::TextureFormat());

	return named_textures[key].format;
}

RID RenderSceneBuffersRD::get_texture_slice(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers, const uint32_t in_mipmaps) {
	return get_texture_slice_view(in_context_arg, in_texture_name, in_layer, in_mipmap, in_layers, in_mipmaps, RenderingDevice::TextureView());
}

RID RenderSceneBuffersRD::get_texture_slice_view(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers, const uint32_t in_mipmaps, RenderingDevice::TextureView in_view) {
	NTKey key(in_context_arg, in_texture_name);

	// check if this is a known texture
	RETURN_VALUE_IF(!named_textures.has(key), RID());
	NamedTexture &named_texture = named_textures[key];
	RETURN_VALUE_IF(named_texture.texture.is_null(), RID());

	// check if we're in bounds
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_layer, named_texture.format.array_layers, RID());
	RETURN_VALUE_IF(in_layers == 0, RID());
	RETURN_VALUE_IF(in_layer + in_layers > named_texture.format.array_layers, RID());
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_mipmap, named_texture.format.mipmaps, RID());
	RETURN_VALUE_IF(in_mipmaps == 0, RID());
	RETURN_VALUE_IF(in_mipmap + in_mipmaps > named_texture.format.mipmaps, RID());

	// asking the whole thing? just return the original
	RenderingDevice::TextureView default_view = RenderingDevice::TextureView();
	RenderingDevice::TextureSliceType slice_type = (in_layers > 1 ? RenderingDevice::TEXTURE_SLICE_2D_ARRAY : RenderingDevice::TEXTURE_SLICE_2D);
	if (in_layer == 0 && in_mipmap == 0 && named_texture.format.array_layers == in_layers && named_texture.format.mipmaps == in_mipmaps && in_view == default_view && ((named_texture.format.texture_type == RenderingDevice::TEXTURE_TYPE_2D && slice_type == RenderingDevice::TEXTURE_SLICE_2D) || (named_texture.format.texture_type == RenderingDevice::TEXTURE_TYPE_2D_ARRAY && slice_type == RenderingDevice::TEXTURE_SLICE_2D_ARRAY))) {
		return named_texture.texture;
	}

	// see if we have this
	NTSliceKey slice_key(in_layer, in_layers, in_mipmap, in_mipmaps, in_view, slice_type);
	if (named_texture.slices.has(slice_key)) {
		return named_texture.slices[slice_key];
	}

	// create our slice
	RID &slice = named_texture.slices[slice_key];
	slice = RenderingDevice::get_singleton()->texture_create_shared_from_slice(in_view, named_texture.texture, in_layer, in_mipmap, in_mipmaps, slice_type, in_layers);

	Array arr = {
		in_context_arg,
		in_texture_name,
		itos(in_layer),
		itos(in_layers),
		itos(in_mipmap),
		itos(in_mipmaps),
		itos(in_view.format_override),
		itos(in_view.swizzle_r),
		itos(in_view.swizzle_g),
		itos(in_view.swizzle_b),
		itos(in_view.swizzle_a)
	};
	RenderingDevice::get_singleton()->set_resource_name(slice, String("RenderBuffer {0}/{1}, layer {2}/{3}, mipmap {4}/{5}, view {6}/{7}/{8}/{9}/{10}").format(arr));

	// and return our slice
	return slice;
}

Size2i RenderSceneBuffersRD::get_texture_slice_size(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_mipmap) {
	NTKey key(in_context_arg, in_texture_name);

	// check if this is a known texture
	RETURN_VALUE_IF(!named_textures.has(key), Size2i());
	NamedTexture &named_texture = named_textures[key];
	RETURN_VALUE_IF(named_texture.texture.is_null(), Size2i());

	// check if we're in bounds
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_mipmap, named_texture.format.mipmaps, Size2i());

	// return our size
	return named_texture.sizes[in_mipmap];
}

void RenderSceneBuffersRD::clear_context(const StringName &in_context_arg) {
	Vector<NTKey> to_free; // free these

	// Find all entries for our context, we don't want to free them yet or our loop fails.
	for (KeyValue<NTKey, NamedTexture> &E : named_textures) {
		if (E.key.context == in_context_arg) {
			to_free.push_back(E.key);
		}
	}

	// Now free these and remove them from our textures
	for (NTKey &key : to_free) {
		free_named_texture(named_textures[key]);
		named_textures.erase(key);
	}
}

// Allocate shared buffers
void RenderSceneBuffersRD::allocate_blur_textures() {
	if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0)) {
		// already allocated...
		return;
	}

	Size2i blur_size = internal_size;
	if (RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode) == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL) {
		// The blur texture should be as big as the target size when using an upscaler.
		blur_size = target_size;
	}

	uint32_t mipmaps_required = Image::get_image_required_mipmaps(blur_size.x, blur_size.y, Image::FORMAT_RGBAH);

	uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;
	if (can_be_storage) {
		usage_bits += RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	} else {
		usage_bits += RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
	}

	create_texture(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0, get_base_data_format(), usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, blur_size, view_count, mipmaps_required);
	create_texture(RB_SCOPE_BUFFERS, RB_TEX_BLUR_1, get_base_data_format(), usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, Size2i(blur_size.x >> 1, blur_size.y >> 1), view_count, mipmaps_required - 1);

	// TODO redo this:
	if (!can_be_storage) {
		// create 4 weight textures, 2 full size, 2 half size

		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_R16_SFLOAT; // We could probably use DATA_FORMAT_R8_SNORM if we don't pre-multiply by blur_size but that depends on whether we can remove DEPTH_GAP
		tf.width = blur_size.x;
		tf.height = blur_size.y;
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
		tf.array_layers = 1; // Our DOF effect handles one eye per turn
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
		tf.mipmaps = 1;
		for (uint32_t i = 0; i < 4; i++) {
			// associated blur texture
			RID texture;
			if (i == 1) {
				texture = get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0, 0, 0);
			} else if (i == 2) {
				texture = get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_BLUR_1, 0, 0);
			} else if (i == 3) {
				texture = get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0, 0, 1);
			}

			// create weight texture
			weight_buffers[i].weight = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());

			// create frame buffer
			Vector<RID> fb;
			if (i != 0) {
				fb.push_back(texture);
			}
			fb.push_back(weight_buffers[i].weight);
			weight_buffers[i].fb = RenderingDevice::get_singleton()->framebuffer_create(fb);

			if (i == 1) {
				// next 2 are half size
				tf.width = MAX(1u, tf.width >> 1);
				tf.height = MAX(1u, tf.height >> 1);
			}
		}
	}
}

// Data buffers

bool RenderSceneBuffersRD::has_custom_data(const StringName &in_name_arg) {
	return data_buffers.has(in_name_arg);
}

void RenderSceneBuffersRD::set_custom_data(const StringName &in_name_arg, Ref<RenderBufferCustomDataRD> in_data_arg) {
	if (in_data_arg.is_valid()) {
		data_buffers[in_name_arg] = in_data_arg;
	} else if (has_custom_data(in_name_arg)) {
		data_buffers.erase(in_name_arg);
	}
}

Ref<RenderBufferCustomDataRD> RenderSceneBuffersRD::get_custom_data(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!data_buffers.has(in_name_arg), Ref<RenderBufferCustomDataRD>());

	Ref<RenderBufferCustomDataRD> ret = data_buffers[in_name_arg];

	return ret;
}

// Depth texture

bool RenderSceneBuffersRD::has_depth_texture() {
	if (render_target.is_null()) {
		// not applicable when there is no render target (likely this is for a reflection probe)
		return false;
	}

	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RID depth = texture_storage->render_target_get_override_depth(render_target);
	if (depth.is_valid()) {
		return true;
	} else {
		return has_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH);
	}
}

RID RenderSceneBuffersRD::get_depth_texture() {
	if (render_target.is_null()) {
		// not applicable when there is no render target (likely this is for a reflection probe)
		return RID();
	}

	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RID depth = texture_storage->render_target_get_override_depth(render_target);
	if (depth.is_valid()) {
		return depth;
	} else {
		return get_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH);
	}
}

RID RenderSceneBuffersRD::get_depth_texture(const uint32_t in_layer) {
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RID depth_slice = texture_storage->render_target_get_override_depth_slice(render_target, in_layer);
	if (depth_slice.is_valid()) {
		return depth_slice;
	} else {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_DEPTH, in_layer, 0);
	}
}

// Subsampled textures.

RID RenderSceneBuffersRD::get_color_subsampled() {
	const bool use_msaa = (msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED);

	RenderingDevice::TextureFormat tf;
	tf.format = get_base_data_format();
	if (view_count > 1) {
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
	}
	tf.width = internal_size.x;
	tf.height = internal_size.y;
	tf.array_layers = view_count;
	tf.usage_bits = get_color_usage_bits(use_msaa, false, can_be_storage);
	tf.is_subsampled = true;

	return create_texture_from_format(RB_SCOPE_BUFFERS, RB_TEX_COLOR_SUBSAMPLED, tf);
}

RID RenderSceneBuffersRD::get_color_msaa_subsampled() {
	RETURN_VALUE_IF(msaa_3d == RenderingSystemEnums::VIEWPORT_MSAA_DISABLED, RID());

	RenderingDevice::TextureFormat tf;
	tf.format = get_base_data_format();
	if (view_count > 1) {
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
	}
	tf.width = internal_size.x;
	tf.height = internal_size.y;
	tf.array_layers = view_count;
	tf.samples = msaa_to_samples(msaa_3d);
	tf.usage_bits = get_color_usage_bits(false, true, can_be_storage);
	tf.is_discardable = true;
	tf.is_subsampled = true;

	return create_texture_from_format(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA_SUBSAMPLED, tf);
}

RID RenderSceneBuffersRD::get_depth_subsampled() {
	const bool use_msaa = (msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED);

	RenderingDevice::TextureFormat tf;
	tf.format = get_depth_format(use_msaa, false, can_be_storage);
	if (view_count > 1) {
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
	}
	tf.width = internal_size.x;
	tf.height = internal_size.y;
	tf.array_layers = view_count;
	tf.usage_bits = get_depth_usage_bits(use_msaa, false, can_be_storage);
	tf.is_subsampled = true;

	return create_texture_from_format(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_SUBSAMPLED, tf);
}

RID RenderSceneBuffersRD::get_depth_msaa_subsampled() {
	RETURN_VALUE_IF(msaa_3d == RenderingSystemEnums::VIEWPORT_MSAA_DISABLED, RID());

	RenderingDevice::TextureFormat tf;
	tf.format = get_depth_format(false, true, can_be_storage);
	if (view_count > 1) {
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
	}
	tf.width = internal_size.x;
	tf.height = internal_size.y;
	tf.array_layers = view_count;
	tf.samples = msaa_to_samples(msaa_3d);
	tf.usage_bits = get_depth_usage_bits(false, true, can_be_storage);
	tf.is_discardable = true;
	tf.is_subsampled = true;

	return create_texture_from_format(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA_SUBSAMPLED, tf);
}

// Upscaled texture.

void RenderSceneBuffersRD::ensure_upscaled() {
	if (!has_upscaled_texture()) {
		uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | (can_be_storage ? RenderingDevice::TEXTURE_USAGE_STORAGE_BIT : 0) | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
		usage_bits |= RenderingDevice::TEXTURE_USAGE_INPUT_ATTACHMENT_BIT;
		create_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_UPSCALED, get_base_data_format(), usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, target_size);
	}
}

// Velocity texture.

void RenderSceneBuffersRD::ensure_velocity() {
	if (!has_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY)) {
		const bool msaa = msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
		create_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY, get_velocity_format(), get_velocity_usage_bits(msaa, false, can_be_storage));

		if (msaa) {
			create_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY_MSAA, get_velocity_format(), get_velocity_usage_bits(false, msaa, can_be_storage), texture_samples, Size2i(), 0, 1, true, true);
		}
	}
}

bool RenderSceneBuffersRD::has_velocity_buffer(bool in_has_msaa) {
	if (in_has_msaa) {
		return has_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY_MSAA);
	} else {
		RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
		RID velocity = texture_storage->render_target_get_override_velocity(render_target);
		if (velocity.is_valid()) {
			return true;
		} else {
			return has_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY);
		}
	}
}

RID RenderSceneBuffersRD::get_velocity_buffer(bool in_get_msaa) {
	if (in_get_msaa) {
		if (!has_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY_MSAA)) {
			return RID();
		} else {
			return get_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY_MSAA);
		}
	} else {
		RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
		RID velocity = texture_storage->render_target_get_override_velocity(render_target);
		if (velocity.is_valid()) {
			return velocity;
		} else if (!has_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY)) {
			return RID();
		} else {
			return get_texture(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY);
		}
	}
}

RID RenderSceneBuffersRD::get_velocity_buffer(bool in_get_msaa, uint32_t in_layer) {
	if (in_get_msaa) {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY_MSAA, in_layer, 0);
	} else {
		RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
		RID velocity_slice = texture_storage->render_target_get_override_velocity_slice(render_target, in_layer);
		if (velocity_slice.is_valid()) {
			return velocity_slice;
		} else {
			return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_VELOCITY, in_layer, 0);
		}
	}
}

RID RenderSceneBuffersRD::get_velocity_depth_buffer() {
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RID velocity_depth = texture_storage->render_target_get_override_velocity_depth(render_target);
	return velocity_depth;
}

uint32_t RenderSceneBuffersRD::get_color_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg) {
	ASSERT_IN_DEV_BUILD((!in_resolve && !in_msaa) || (in_resolve != in_msaa));

	uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_INPUT_ATTACHMENT_BIT;
	if (in_msaa) {
		usage_bits |= RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
	} else if (in_resolve) {
		usage_bits |= RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT | (in_storage_arg ? RenderingDevice::TEXTURE_USAGE_STORAGE_BIT : 0);
	} else {
		usage_bits |= (in_storage_arg ? RenderingDevice::TEXTURE_USAGE_STORAGE_BIT : 0);
	}

	return usage_bits;
}

RenderingDevice::DataFormat RenderSceneBuffersRD::get_depth_format(bool in_resolve, bool in_msaa, bool in_storage_arg) {
	if (in_resolve && (in_storage_arg || !RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_FRAMEBUFFER_DEPTH_RESOLVE))) {
		// Use R32 for resolve on Forward+ (in_storage_arg == true), or if we don't support depth resolve.
		return RenderingDevice::DATA_FORMAT_R32_SFLOAT;
	} else {
		const RenderingDeviceCommons::DataFormat preferred_formats[2] = {
			in_storage_arg ? RenderingDevice::DATA_FORMAT_D32_SFLOAT_S8_UINT : RenderingDevice::DATA_FORMAT_D24_UNORM_S8_UINT,
			in_storage_arg ? RenderingDevice::DATA_FORMAT_D24_UNORM_S8_UINT : RenderingDevice::DATA_FORMAT_D32_SFLOAT_S8_UINT
		};

		return RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(preferred_formats[0], get_depth_usage_bits(in_resolve, in_msaa, in_storage_arg)) ? preferred_formats[0] : preferred_formats[1];
	}
}

uint32_t RenderSceneBuffersRD::get_depth_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg) {
	ASSERT_IN_DEV_BUILD((!in_resolve && !in_msaa) || (in_resolve != in_msaa));

	uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
	if (in_msaa) {
		usage_bits |= RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
	} else if (in_resolve) {
		usage_bits |= RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;
		if (in_storage_arg) {
			usage_bits |= RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
		} else if (RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_FRAMEBUFFER_DEPTH_RESOLVE)) {
			// We're able to resolve depth in (sub)passes and we make use of this in our mobile renderer.
			usage_bits |= RenderingDevice::TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT;
		}
	} else {
		usage_bits |= RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
	}

	return usage_bits;
}

RenderingDevice::DataFormat RenderSceneBuffersRD::get_velocity_format() {
	return RenderingDevice::DATA_FORMAT_R16G16_SFLOAT;
}

uint32_t RenderSceneBuffersRD::get_velocity_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg) {
	return get_color_usage_bits(in_resolve, in_msaa, in_storage_arg);
}

RenderingDevice::DataFormat RenderSceneBuffersRD::get_vrs_format() {
	return RenderingDevice::get_singleton()->vrs_get_format();
}

uint32_t RenderSceneBuffersRD::get_vrs_usage_bits() {
	return RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_VRS_ATTACHMENT_BIT;
}

float RenderSceneBuffersRD::get_luminance_multiplier() const {
	// On mobile renderer when not using HDR2D we need to scale HDR values by two
	// to fit 0-2 range color values into a UNORM buffer.
	return (force_hdr || can_be_storage) ? 1.0 : 2.0;
}
