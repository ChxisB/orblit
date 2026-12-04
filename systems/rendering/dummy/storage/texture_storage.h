/**************************************************************************/
/*  texture_storage.h                                                     */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/storage/texture_storage.h"

namespace RendererDummy {

class TextureStorage : public RendererTextureStorage {
private:
	static inline TextureStorage *singleton = nullptr;

	struct DummyTexture {
		Ref<Image> image;
	};
	mutable RID_PtrOwner<DummyTexture, true> texture_owner;

public:
	static TextureStorage *get_singleton() { return singleton; }

	TextureStorage() { singleton = this; }
	~TextureStorage() { singleton = nullptr; }

	/* Canvas Texture API */

	virtual RID canvas_texture_allocate() override { return RID(); }
	virtual void canvas_texture_initialize(RID in_rid) override {}
	virtual void canvas_texture_free(RID in_rid) override {}

	virtual void canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) override {}
	virtual void canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess) override {}

	virtual void canvas_texture_set_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter) override {}
	virtual void canvas_texture_set_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) override {}

	/* Texture API */

	bool owns_texture(RID in_rid) { return texture_owner.owns(in_rid); }

	virtual RID texture_allocate() override {
		DummyTexture *texture = heap_new(DummyTexture);
		RETURN_VALUE_IF_NULL(texture, RID());
		return texture_owner.make_rid(texture);
	}

	virtual void texture_free(RID in_rid) override {
		// delete the texture
		DummyTexture *texture = texture_owner.get_or_null(in_rid);
		RETURN_IF_NULL(texture);
		texture_owner.free(in_rid);
		heap_delete(texture);
	}

	virtual void texture_2d_initialize(RID in_texture, const Ref<Image> &in_image_arg) override {
		DummyTexture *t = texture_owner.get_or_null(in_texture);
		RETURN_IF_NULL(t);
		t->image = in_image_arg->duplicate();
	}
	virtual void texture_2d_layered_initialize(RID in_texture, const Vector<Ref<Image>> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) override {}
	virtual void texture_3d_initialize(RID in_texture, Image::Format, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) override {}
	virtual void texture_external_initialize(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) override {}
	virtual void texture_proxy_initialize(RID in_texture, RID in_base) override {} //all slices, then all the mipmaps, must be coherent
	virtual void texture_drawable_initialize(RID in_texture, int in_width_arg, int in_height_arg, RenderingSystemEnums::TextureDrawableFormat in_format_arg, const Color &in_color, bool in_with_mipmaps) override {}

	virtual RID texture_create_from_native_handle(RenderingSystemEnums::TextureType in_type_arg, Image::Format in_format_arg, uint64_t in_native_handle, int in_width_arg, int in_height_arg, int in_depth, int in_layers = 1, RenderingSystemEnums::TextureLayeredType in_layered_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) override { return RID(); }

	virtual void texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer = 0) override {}
	virtual void texture_3d_update(RID in_texture, const Vector<Ref<Image>> &in_data_arg) override {}
	virtual void texture_external_update(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) override {}
	virtual void texture_proxy_update(RID in_proxy, RID in_base) override {}

	virtual void texture_drawable_blit_rect(const TypedArray<RID> &in_textures, const Rect2i &in_rect_arg, RID in_material, const Color &in_modulate, const TypedArray<RID> &in_source_textures, int in_to_mipmap) override {}

	//these two APIs can be used together or in combination with the others.
	virtual void texture_2d_placeholder_initialize(RID in_texture) override {}
	virtual void texture_2d_layered_placeholder_initialize(RID in_texture, RenderingSystemEnums::TextureLayeredType in_layered_type) override {}
	virtual void texture_3d_placeholder_initialize(RID in_texture) override {}

	virtual Ref<Image> texture_2d_get(RID in_texture) const override {
		DummyTexture *t = texture_owner.get_or_null(in_texture);
		RETURN_VALUE_IF_NULL(t, Ref<Image>());
		return t->image;
	}
	virtual Ref<Image> texture_2d_layer_get(RID in_texture, int in_layer) const override { return Ref<Image>(); }
	virtual Vector<Ref<Image>> texture_3d_get(RID in_texture) const override { return Vector<Ref<Image>>(); }

	virtual void texture_drawable_generate_mipmaps(RID in_texture) override {}
	virtual RID texture_drawable_get_default_material() const override { return RID(); }

	virtual void texture_replace(RID in_texture, RID in_by_texture) override { texture_free(in_by_texture); }
	virtual void texture_replace_compatible(RID in_texture, RID in_by_texture) override { texture_free(in_by_texture); }
	virtual void texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) override {}

	virtual void texture_set_path(RID in_texture, const String &in_path) override {}
	virtual String texture_get_path(RID in_texture) const override { return String(); }

	virtual Image::Format texture_get_format(RID in_texture) const override { return Image::FORMAT_MAX; }

	virtual void texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override {}
	virtual void texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override {}
	virtual void texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) override {}

	virtual void texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) override {}

	virtual void texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) override {}

	virtual Size2 texture_size_with_proxy(RID in_proxy) override { return Size2(); }

	virtual void texture_rd_initialize(RID in_texture, const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) override {}
	virtual RID texture_get_rd_texture(RID in_texture, bool in_srgb = false) const override { return RID(); }
	virtual uint64_t texture_get_native_handle(RID in_texture, bool in_srgb = false) const override { return 0; }

	/* AREA LIGHT ATLAS API */
	virtual void texture_add_to_area_light_atlas(RID in_texture) override {}
	virtual void texture_remove_from_area_light_atlas(RID in_texture) override {}

	/* DECAL API */
	virtual RID decal_allocate() override { return RID(); }
	virtual void decal_initialize(RID in_rid) override {}
	virtual void decal_free(RID in_rid) override {}

	virtual void decal_set_size(RID in_decal, const Vector3 &in_size_arg) override {}
	virtual void decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) override {}
	virtual void decal_set_emission_energy(RID in_decal, float in_energy) override {}
	virtual void decal_set_albedo_mix(RID in_decal, float in_mix) override {}
	virtual void decal_set_modulate(RID in_decal, const Color &in_modulate) override {}
	virtual void decal_set_cull_mask(RID in_decal, uint32_t in_layers) override {}
	virtual void decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) override {}
	virtual void decal_set_fade(RID in_decal, float in_above, float in_below) override {}
	virtual void decal_set_normal_fade(RID in_decal, float in_fade) override {}

	virtual AABB decal_get_aabb(RID in_decal) const override { return AABB(); }
	virtual uint32_t decal_get_cull_mask(RID in_decal) const override { return 0; }

	virtual void texture_add_to_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override {}
	virtual void texture_remove_from_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override {}

	/* DECAL INSTANCE */

	virtual RID decal_instance_create(RID in_decal) override { return RID(); }
	virtual void decal_instance_free(RID in_decal_instance) override {}
	virtual void decal_instance_set_transform(RID in_decal, const Transform3D &in_transform) override {}
	virtual void decal_instance_set_sorting_offset(RID in_decal_instance, float in_sorting_offset) override {}

	/* RENDER TARGET */

	virtual RID render_target_create() override { return RID(); }
	virtual void render_target_free(RID in_rid) override {}
	virtual void render_target_set_position(RID in_render_target, int in_x_arg, int in_y_arg) override {}
	virtual Point2i render_target_get_position(RID in_render_target) const override { return Point2i(); }
	virtual void render_target_set_size(RID in_render_target, int in_width_arg, int in_height_arg, uint32_t in_view_count) override {}
	virtual Size2i render_target_get_size(RID in_render_target) const override { return Size2i(); }
	virtual void render_target_set_transparent(RID in_render_target, bool in_is_transparent) override {}
	virtual bool render_target_get_transparent(RID in_render_target) const override { return false; }
	virtual void render_target_set_direct_to_screen(RID in_render_target, bool in_direct_to_screen) override {}
	virtual bool render_target_get_direct_to_screen(RID in_render_target) const override { return false; }
	virtual bool render_target_was_used(RID in_render_target) const override { return false; }
	virtual void render_target_set_as_unused(RID in_render_target) override {}
	virtual void render_target_set_msaa(RID in_render_target, RenderingSystemEnums::ViewportMSAA in_msaa) override {}
	virtual RenderingSystemEnums::ViewportMSAA render_target_get_msaa(RID in_render_target) const override { return RenderingSystemEnums::VIEWPORT_MSAA_DISABLED; }
	virtual void render_target_set_msaa_needs_resolve(RID in_render_target, bool in_needs_resolve) override {}
	virtual bool render_target_get_msaa_needs_resolve(RID in_render_target) const override { return false; }
	virtual void render_target_do_msaa_resolve(RID in_render_target) override {}
	virtual void render_target_set_use_hdr(RID in_render_target, bool in_use_hdr_2d) override {}
	virtual bool render_target_is_using_hdr(RID in_render_target) const override { return false; }
	virtual void render_target_set_use_debanding(RID in_render_target, bool in_use_debanding) override {}
	virtual bool render_target_is_using_debanding(RID in_render_target) const override { return false; }

	virtual void render_target_request_clear(RID in_render_target, const Color &in_clear_color) override {}
	virtual bool render_target_is_clear_requested(RID in_render_target) override { return false; }
	virtual Color render_target_get_clear_request_color(RID in_render_target) override { return Color(); }
	virtual void render_target_disable_clear_request(RID in_render_target) override {}
	virtual void render_target_do_clear_request(RID in_render_target) override {}

	virtual void render_target_set_sdf_size_and_scale(RID in_render_target, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) override {}
	virtual Rect2i render_target_get_sdf_rect(RID in_render_target) const override { return Rect2i(); }
	virtual void render_target_mark_sdf_enabled(RID in_render_target, bool in_enabled) override {}

	virtual void render_target_set_vrs_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSMode in_mode) override {}
	virtual RenderingSystemEnums::ViewportVRSMode render_target_get_vrs_mode(RID in_render_target) const override { return RenderingSystemEnums::VIEWPORT_VRS_DISABLED; }
	virtual void render_target_set_vrs_update_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) override {}
	virtual RenderingSystemEnums::ViewportVRSUpdateMode render_target_get_vrs_update_mode(RID in_render_target) const override { return RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED; }
	virtual void render_target_set_vrs_texture(RID in_render_target, RID in_texture) override {}
	virtual RID render_target_get_vrs_texture(RID in_render_target) const override { return RID(); }

	virtual void render_target_set_override(RID in_render_target, RID in_color_texture, RID in_depth_texture, RID in_velocity_texture, RID in_velocity_depth_texture) override {}
	virtual RID render_target_get_override_color(RID in_render_target) const override { return RID(); }
	virtual RID render_target_get_override_depth(RID in_render_target) const override { return RID(); }
	virtual RID render_target_get_override_velocity(RID in_render_target) const override { return RID(); }
	virtual RID render_target_get_override_velocity_depth(RID in_render_target) const override { return RID(); }

	virtual void render_target_set_render_region(RID in_render_target, const Rect2i &in_render_region) override {}
	virtual Rect2i render_target_get_render_region(RID in_render_target) const override { return Rect2i(); }

	virtual void render_target_set_subsampled_enabled(RID in_render_target, bool in_enabled) override {}
	virtual bool render_target_is_subsampled_enabled(RID in_render_target) const override { return false; }

	virtual void render_target_set_subsampled_allowed(RID in_render_target, bool in_allowed) override {}
	virtual bool render_target_is_subsampled_allowed(RID in_render_target) const override { return false; }

	virtual RID render_target_get_texture(RID in_render_target) override { return RID(); }

	virtual void render_target_set_velocity_target_size(RID in_render_target, const Size2i &in_target_size) override {}
	virtual Size2i render_target_get_velocity_target_size(RID in_render_target) const override { return Size2i(0, 0); }

	virtual void texture_2d_attach_streaming_state(RID in_texture, RID in_streaming_state) override {}
};

} // namespace RendererDummy
