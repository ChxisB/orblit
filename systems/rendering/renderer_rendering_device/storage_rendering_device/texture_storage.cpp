/**************************************************************************/
/*  texture_storage.cpp                                                   */

#include "texture_storage.h"

#include "core/config/engine.h"
#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"
#include "systems/rendering/renderer_rendering_device/framebuffer_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"
#include "systems/rendering/rendering_system_globals.h"

using namespace RendererRD;

///////////////////////////////////////////////////////////////////////////
// TextureStorage::CanvasTexture

void TextureStorage::CanvasTexture::clear_cache() {
	info_cache[0] = CanvasTextureCache();
	info_cache[1] = CanvasTextureCache();
	if (invalidated_callback != nullptr) {
		invalidated_callback(false, invalidated_callback_userdata);
	}
}

TextureStorage::CanvasTexture::~CanvasTexture() {
	if (invalidated_callback != nullptr) {
		invalidated_callback(true, invalidated_callback_userdata);
	}
}

///////////////////////////////////////////////////////////////////////////
// TextureStorage::Texture

void TextureStorage::Texture::cleanup() {
	if (RenderingDevice::get_singleton()->texture_is_valid(rd_texture_srgb)) {
		//erase this first, as it's a dependency of the one below
		RenderingDevice::get_singleton()->free_rid(rd_texture_srgb);
	}
	if (RenderingDevice::get_singleton()->texture_is_valid(rd_texture)) {
		RenderingDevice::get_singleton()->free_rid(rd_texture);
	}
	heap_delete(canvas_texture);
}

///////////////////////////////////////////////////////////////////////////
// TextureStorage

TextureStorage *TextureStorage::singleton = nullptr;

TextureStorage *TextureStorage::get_singleton() {
	return singleton;
}

TextureStorage::TextureStorage() {
	singleton = this;

	{ //create default textures

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			// Opaque white.
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 255);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_WHITE] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}

		for (int i = 0; i < 16; i++) {
			// Opaque black.
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_BLACK] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}

		for (int i = 0; i < 16; i++) {
			// Transparent black.
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_TRANSPARENT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}

		for (int i = 0; i < 16; i++) {
			// Opaque normal map "flat" color.
			pv.set(i * 4 + 0, 128);
			pv.set(i * 4 + 1, 128);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_NORMAL] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}

		for (int i = 0; i < 16; i++) {
			// Opaque flowmap "flat" color.
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 128);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_ANISO] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}

		{
			RenderingDevice::TextureFormat tf;
			tf.format = RenderingDevice::DATA_FORMAT_D16_UNORM;
			tf.width = 4;
			tf.height = 4;
			tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
			tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

			Vector<uint8_t> sv;
			sv.resize(16 * 2);
			uint16_t *ptr = (uint16_t *)sv.ptrw();
			for (int i = 0; i < 16; i++) {
				ptr[i] = Math::make_half_float(1.0f);
			}

			default_rd_textures[DEFAULT_RD_TEXTURE_DEPTH] = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
			RenderingDevice::get_singleton()->texture_update(default_rd_textures[DEFAULT_RD_TEXTURE_DEPTH], 0, sv);
		}

		memset(pv.ptrw(), 0, 16 * 4);
		default_rd_textures[DEFAULT_RD_TEXTURE_MULTIMESH_BUFFER] = RenderingDevice::get_singleton()->texture_buffer_create(16, RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM, pv);

		// Can be skipped, is still 0 from the previous call.
		//memset(pv.ptrw(), 0, 16 * 4);
		{
			tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UINT;
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_UINT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default black cubemap array

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_BLACK] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default white cubemap array

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 255);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_WHITE] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default transparent cubemap array

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_TRANSPARENT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default black cubemap

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_BLACK] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default white cubemap

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 255);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_WHITE] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default transparent cubemap

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 6;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			for (int i = 0; i < 6; i++) {
				vpv.push_back(pv);
			}
			default_rd_textures[DEFAULT_RD_TEXTURE_CUBEMAP_TRANSPARENT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default 3D

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.depth = 4;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_3D;

		Vector<uint8_t> pv;
		pv.resize(64 * 4);
		for (int i = 0; i < 64; i++) {
			// opaque black
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_3D_BLACK] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
		for (int i = 0; i < 64; i++) {
			// transparent black
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_3D_TRANSPARENT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
		for (int i = 0; i < 64; i++) {
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 255);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_3D_WHITE] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ // Creates a default 2D texture array filled with a white color.

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 1;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 255);
			pv.set(i * 4 + 1, 255);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ // Сreates a default 2D texture array filled with a black color.

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 1;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_BLACK] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ // Creates a default 2D texture array filled with a transparent color.

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 1;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_TRANSPARENT] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default array normal

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 1;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 128);
			pv.set(i * 4 + 1, 128);
			pv.set(i * 4 + 2, 255);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_NORMAL] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{ //create default array depth

		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_D16_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.array_layers = 1;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;

		Vector<uint8_t> sv;
		sv.resize(16 * 2);
		uint16_t *ptr = (uint16_t *)sv.ptrw();
		for (int i = 0; i < 16; i++) {
			ptr[i] = Math::make_half_float(1.0f);
		}

		{
			default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_DEPTH] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());
			RenderingDevice::get_singleton()->texture_update(default_rd_textures[DEFAULT_RD_TEXTURE_2D_ARRAY_DEPTH], 0, sv);
		}
	}

	{ // default atlas texture
		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			decal_atlas.texture = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
			decal_atlas.texture_srgb = decal_atlas.texture;
		}
	}

	{ // default area light atlas texture
		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		for (int i = 0; i < 16; i++) {
			pv.set(i * 4 + 0, 0);
			pv.set(i * 4 + 1, 0);
			pv.set(i * 4 + 2, 0);
			pv.set(i * 4 + 3, 255);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			area_light_atlas.texture = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{
		// Create default VRS texture.
		bool vrs_supported = RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_ATTACHMENT_VRS);
		RenderingDevice::TextureFormat tformat;
		tformat.format = vrs_supported ? RenderingDevice::get_singleton()->vrs_get_format() : RenderingDevice::DATA_FORMAT_R8_UINT;
		tformat.width = 4;
		tformat.height = 4;
		// Only a real VRS texture is written as a storage image. Some devices cannot store to the 8-bit fallback format.
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | (vrs_supported ? RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_VRS_ATTACHMENT_BIT : 0);
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

		uint32_t pixel_size = RenderingDevice::get_image_format_pixel_size(tformat.format);
		Vector<uint8_t> pv;
		pv.resize(4 * 4 * pixel_size);
		for (int i = 0; i < pv.size(); i++) {
			pv.set(i, 0);
		}

		{
			Vector<Vector<uint8_t>> vpv;
			vpv.push_back(pv);
			default_rd_textures[DEFAULT_RD_TEXTURE_VRS] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
		}
	}

	{
		Vector<String> sdf_modes;
		sdf_modes.push_back("\n#define MODE_LOAD\n");
		sdf_modes.push_back("\n#define MODE_LOAD_SHRINK\n");
		sdf_modes.push_back("\n#define MODE_PROCESS\n");
		sdf_modes.push_back("\n#define MODE_PROCESS_OPTIMIZED\n");
		sdf_modes.push_back("\n#define MODE_STORE\n");
		sdf_modes.push_back("\n#define MODE_STORE_SHRINK\n");

		rt_sdf.shader.initialize(sdf_modes);

		rt_sdf.shader_version = rt_sdf.shader.version_create();

		for (int i = 0; i < RenderTargetSDF::SHADER_MAX; i++) {
			rt_sdf.pipelines[i] = RenderingDevice::get_singleton()->compute_pipeline_create(rt_sdf.shader.version_get_shader(rt_sdf.shader_version, i));
		}
	}

	// Initialize texture placeholder data for the `texture_*_placeholder_initialize()` methods.

	constexpr int placeholder_size = 4;
	texture_2d_placeholder = Image::create_empty(placeholder_size, placeholder_size, false, Image::FORMAT_RGBA8);
	// Draw a magenta/black checkerboard pattern.
	for (int i = 0; i < placeholder_size * placeholder_size; i++) {
		const int x = i % placeholder_size;
		const int y = i / placeholder_size;
		texture_2d_placeholder->set_pixel(x, y, (x + y) % 2 == 0 ? Color(1, 0, 1) : Color(0, 0, 0));
	}

	texture_2d_array_placeholder.push_back(texture_2d_placeholder);

	for (int i = 0; i < 6; i++) {
		cubemap_placeholder.push_back(texture_2d_placeholder);
	}

	Ref<Image> texture_2d_placeholder_rotated;
	texture_2d_placeholder_rotated.instantiate();
	texture_2d_placeholder_rotated->copy_from(texture_2d_placeholder);
	texture_2d_placeholder_rotated->rotate_90(CLOCKWISE);
	for (int i = 0; i < 4; i++) {
		// Alternate checkerboard pattern on odd layers (by using a copy that is rotated 90 degrees).
		texture_3d_placeholder.push_back(i % 2 == 0 ? texture_2d_placeholder : texture_2d_placeholder_rotated);
	}
}

TextureStorage::~TextureStorage() {
	rt_sdf.shader.version_free(rt_sdf.shader_version);

	free_decal_data();

	if (decal_atlas.textures.size()) {
		PRINT_ERROR("Decal Atlas: " + itos(decal_atlas.textures.size()) + " textures were not removed from the atlas.");
	}

	if (decal_atlas.texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(decal_atlas.texture);
	}

	if (area_light_atlas.textures.size()) {
		PRINT_ERROR("Area Light Atlas: " + itos(area_light_atlas.textures.size()) + " textures were not removed from the atlas.");
	}

	if (area_light_atlas.texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(area_light_atlas.texture);
	}

	//def textures
	for (int i = 0; i < DEFAULT_RD_TEXTURE_MAX; i++) {
		if (default_rd_textures[i].is_valid()) {
			RenderingDevice::get_singleton()->free_rid(default_rd_textures[i]);
		}
	}

	singleton = nullptr;
}

// Has to be a separate call from TextureStorage initialization due to interacting with Material Storage
void TextureStorage::_tex_blit_shader_initialize() {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	{
		Vector<String> tex_blit_modes;
		tex_blit_modes.push_back(""); // Only 1 Output
		tex_blit_modes.push_back("\n#define USE_OUTPUT1\n"); // 2 Outputs
		tex_blit_modes.push_back("\n#define USE_OUTPUT1\n#define USE_OUTPUT2\n"); // 3 Outputs
		tex_blit_modes.push_back("\n#define USE_OUTPUT1\n#define USE_OUTPUT2\n#define USE_OUTPUT3\n"); // 4 Outputs
		String global_defines;
		global_defines += "\n#define SAMPLERS_BINDING_FIRST_INDEX " + itos(BLIT_TEXTURE_SAMPLERS_BINDING_FIRST_INDEX) + "\n";
		tex_blit_shader.shader.initialize(tex_blit_modes, global_defines);
	}
	material_storage->shader_set_data_request_function(MaterialStorage::SHADER_TYPE_TEXTURE_BLIT, MaterialStorage::_create_tex_blit_shader_funcs);
	material_storage->material_set_data_request_function(MaterialStorage::SHADER_TYPE_TEXTURE_BLIT, MaterialStorage::_create_tex_blit_material_funcs);

	{
		// Setup TextureBlit compiler
		ShaderCompiler::DefaultIdentifierActions actions;

		actions.renames["TIME"] = "data.time";
		actions.renames["PI"] = String::num(Math::PI);
		actions.renames["TAU"] = String::num(Math::TAU);
		actions.renames["E"] = String::num(Math::E);

		actions.renames["FRAGCOORD"] = "gl_FragCoord";

		actions.renames["UV"] = "uv";
		actions.renames["MODULATE"] = "data.modulate";

		actions.renames["COLOR0"] = "color0";
		actions.renames["COLOR1"] = "color1";
		actions.renames["COLOR2"] = "color2";
		actions.renames["COLOR3"] = "color3";

		actions.base_uniform_string = "material.";
		actions.base_texture_binding_index = 1;
		actions.texture_layout_set = 1;
		actions.global_buffer_array_variable = "global_shader_uniforms.data";

		tex_blit_shader.compiler.initialize(actions);
	}

	{
		// default material and shader for Texture Blit shader
		tex_blit_shader.default_shader = material_storage->shader_allocate();
		material_storage->shader_initialize(tex_blit_shader.default_shader);
		material_storage->shader_set_code(tex_blit_shader.default_shader, R"(
// Default Texture Blit shader.

shader_type texture_blit;
render_mode blend_mix;

uniform sampler2D source_texture0 : hint_blit_source0;
uniform sampler2D source_texture1 : hint_blit_source1;
uniform sampler2D source_texture2 : hint_blit_source2;
uniform sampler2D source_texture3 : hint_blit_source3;

void blit() {
	// Copies from each whole source texture to a rect on each output texture.
	COLOR0 = texture(source_texture0, UV) * MODULATE;
	COLOR1 = texture(source_texture1, UV) * MODULATE;
	COLOR2 = texture(source_texture2, UV) * MODULATE;
	COLOR3 = texture(source_texture3, UV) * MODULATE;
}
)");
		tex_blit_shader.default_material = material_storage->material_allocate();
		material_storage->material_initialize(tex_blit_shader.default_material);
		material_storage->material_set_shader(tex_blit_shader.default_material, tex_blit_shader.default_shader);
	}

	tex_blit_shader.initialized = true;
}

// Has to be a separate call from TextureStorage destruction due to interacting with Material Storage
void TextureStorage::_tex_blit_shader_free() {
	if (tex_blit_shader.initialized) {
		MaterialStorage *material_storage = MaterialStorage::get_singleton();

		print_verbose("Freeing Default Tex_Blit Shader");
		material_storage->material_free(tex_blit_shader.default_material);
		material_storage->shader_free(tex_blit_shader.default_shader);
	}
}

bool TextureStorage::free(RID in_rid) {
	if (owns_texture(in_rid)) {
		texture_free(in_rid);
		return true;
	} else if (owns_canvas_texture(in_rid)) {
		canvas_texture_free(in_rid);
		return true;
	} else if (owns_decal(in_rid)) {
		decal_free(in_rid);
		return true;
	} else if (owns_decal_instance(in_rid)) {
		decal_instance_free(in_rid);
		return true;
	} else if (owns_render_target(in_rid)) {
		render_target_free(in_rid);
		return true;
	}

	return false;
}

/* Canvas Texture API */

RID TextureStorage::canvas_texture_allocate() {
	return canvas_texture_owner.allocate_rid();
}

void TextureStorage::canvas_texture_initialize(RID in_rid) {
	canvas_texture_owner.initialize_rid(in_rid);
}

void TextureStorage::canvas_texture_free(RID in_rid) {
	canvas_texture_owner.free(in_rid);
}

void TextureStorage::canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	switch (in_channel) {
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE: {
			ct->diffuse = in_texture;
		} break;
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL: {
			ct->normal_map = in_texture;
		} break;
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR: {
			ct->specular = in_texture;
		} break;
	}
	ct->clear_cache();
}

void TextureStorage::canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_specular_color, float in_shininess) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->specular_color.r = in_specular_color.r;
	ct->specular_color.g = in_specular_color.g;
	ct->specular_color.b = in_specular_color.b;
	ct->specular_color.a = in_shininess;
}

void TextureStorage::canvas_texture_set_texture_filter(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->texture_filter = in_filter;
}

void TextureStorage::canvas_texture_set_texture_repeat(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->texture_repeat = in_repeat;
}

TextureStorage::CanvasTextureInfo TextureStorage::canvas_texture_get_info(RID in_texture, RenderingSystemEnums::CanvasItemTextureFilter in_base_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_base_repeat, bool in_use_srgb, bool in_texture_is_data) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	CanvasTexture *ct = nullptr;
	Texture *t = get_texture(in_texture);

	if (t) {
		//regular texture
		if (!t->canvas_texture) {
			t->canvas_texture = heap_new(CanvasTexture);
			t->canvas_texture->diffuse = in_texture;
		}

		ct = t->canvas_texture;
		if (t->render_target) {
			t->render_target->was_used = true;
		}
	} else {
		ct = canvas_texture_owner.get_or_null(in_texture);
	}

	if (!ct) {
		return CanvasTextureInfo(); //invalid texture RID
	}

	RenderingSystemEnums::CanvasItemTextureFilter filter = ct->texture_filter != RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT ? ct->texture_filter : in_base_filter;
	RETURN_VALUE_IF(filter == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT, CanvasTextureInfo());

	RenderingSystemEnums::CanvasItemTextureRepeat repeat = ct->texture_repeat != RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT ? ct->texture_repeat : in_base_repeat;
	RETURN_VALUE_IF(repeat == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT, CanvasTextureInfo());

	CanvasTextureCache &ctc = ct->info_cache[int(in_use_srgb)];
	if (!RenderingDevice::get_singleton()->texture_is_valid(ctc.diffuse) ||
			!RenderingDevice::get_singleton()->texture_is_valid(ctc.normal) ||
			!RenderingDevice::get_singleton()->texture_is_valid(ctc.specular)) {
		{ //diffuse
			t = get_texture(ct->diffuse);
			if (!t) {
				ctc.diffuse = texture_rd_get_default(DEFAULT_RD_TEXTURE_WHITE);
				ct->size_cache = Size2i(1, 1);
			} else {
				ctc.diffuse = t->rd_texture_srgb.is_valid() && in_use_srgb && !in_texture_is_data ? t->rd_texture_srgb : t->rd_texture;
				ct->size_cache = Size2i(t->width_2d, t->height_2d);
				if (t->render_target) {
					t->render_target->was_used = true;
				}
			}
		}
		{ //normal
			t = get_texture(ct->normal_map);
			if (!t) {
				ctc.normal = texture_rd_get_default(DEFAULT_RD_TEXTURE_NORMAL);
				ct->use_normal_cache = false;
			} else {
				ctc.normal = t->rd_texture;
				ct->use_normal_cache = true;
				if (t->render_target) {
					t->render_target->was_used = true;
				}
			}
		}
		{ //specular
			t = get_texture(ct->specular);
			if (!t) {
				ctc.specular = texture_rd_get_default(DEFAULT_RD_TEXTURE_WHITE);
				ct->use_specular_cache = false;
			} else {
				ctc.specular = t->rd_texture;
				ct->use_specular_cache = true;
				if (t->render_target) {
					t->render_target->was_used = true;
				}
			}
		}
	}

	CanvasTextureInfo res;
	res.diffuse = ctc.diffuse;
	res.normal = ctc.normal;
	res.specular = ctc.specular;
	res.sampler = material_storage->sampler_rd_get_default(filter, repeat);
	res.size = ct->size_cache;
	res.specular_color = ct->specular_color;
	res.use_normal = ct->use_normal_cache;
	res.use_specular = ct->use_specular_cache;

	return res;
}

void TextureStorage::canvas_texture_set_invalidation_callback(RID in_canvas_texture, InvalidationCallback in_callback, void *in_userdata) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	if (!ct) {
		return;
	}

	ct->invalidated_callback = in_callback;
	ct->invalidated_callback_userdata = in_userdata;
}

/* Texture API */

RID TextureStorage::texture_allocate() {
	return texture_owner.allocate_rid();
}

void TextureStorage::texture_free(RID in_texture) {
	Texture *t = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(t);
	RETURN_IF(t->is_render_target);

	t->cleanup();

	if (t->is_proxy && t->proxy_to.is_valid()) {
		Texture *proxy_to = texture_owner.get_or_null(t->proxy_to);
		if (proxy_to) {
			proxy_to->proxies.erase(in_texture);
		}
	}

	decal_atlas_remove_texture(in_texture);
	area_light_atlas_remove_texture(in_texture);

	for (int i = 0; i < t->proxies.size(); i++) {
		Texture *p = texture_owner.get_or_null(t->proxies[i]);
		CONTINUE_IF(!p);
		p->proxy_to = RID();
		p->rd_texture = RID();
		p->rd_texture_srgb = RID();
	}

	texture_owner.free(in_texture);
}

void TextureStorage::texture_2d_initialize(RID in_texture, const Ref<Image> &in_image_arg) {
	RETURN_IF(in_image_arg.is_null());

	TextureToRDFormat ret_format;
	Ref<Image> image = _validate_texture_format(in_image_arg, ret_format);

	Texture texture;

	texture.type = TextureStorage::TYPE_2D;

	texture.width = in_image_arg->get_width();
	texture.height = in_image_arg->get_height();
	texture.layers = 1;
	texture.mipmaps = in_image_arg->get_mipmap_count() + 1;
	texture.depth = 1;
	texture.format = in_image_arg->get_format();
	texture.validated_format = image->get_format();

	texture.rd_type = RenderingDevice::TEXTURE_TYPE_2D;
	texture.rd_format = ret_format.format;
	texture.rd_format_srgb = ret_format.format_srgb;

	RenderingDevice::TextureFormat rd_format;
	RenderingDevice::TextureView rd_view;
	{ //attempt register
		rd_format.format = texture.rd_format;
		rd_format.width = texture.width;
		rd_format.height = texture.height;
		rd_format.depth = 1;
		rd_format.array_layers = 1;
		rd_format.mipmaps = texture.mipmaps;
		rd_format.texture_type = texture.rd_type;
		rd_format.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		rd_format.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
			rd_format.shareable_formats.push_back(texture.rd_format);
			rd_format.shareable_formats.push_back(texture.rd_format_srgb);
		}
	}
	{
		rd_view.swizzle_r = ret_format.swizzle_r;
		rd_view.swizzle_g = ret_format.swizzle_g;
		rd_view.swizzle_b = ret_format.swizzle_b;
		rd_view.swizzle_a = ret_format.swizzle_a;
	}
	Vector<uint8_t> data = image->get_data(); //use image data
	Vector<Vector<uint8_t>> data_slices;
	data_slices.push_back(data);
	texture.rd_texture = RenderingDevice::get_singleton()->texture_create(rd_format, rd_view, data_slices);
	RETURN_IF(texture.rd_texture.is_null());
	if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		rd_view.format_override = texture.rd_format_srgb;
		texture.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, texture.rd_texture);
		if (texture.rd_texture_srgb.is_null()) {
			RenderingDevice::get_singleton()->free_rid(texture.rd_texture);
			RETURN_IF(texture.rd_texture_srgb.is_null());
		}
	}

	//used for 2D, overridable
	texture.width_2d = texture.width;
	texture.height_2d = texture.height;
	texture.is_render_target = false;
	texture.rd_view = rd_view;
	texture.is_proxy = false;

	texture_owner.initialize_rid(in_texture, texture);
}

void TextureStorage::texture_2d_layered_initialize(RID in_texture, const Vector<Ref<Image>> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	RETURN_IF(in_layers.is_empty());

	RETURN_IF(in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP && in_layers.size() != 6);
	RETURN_IF(in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY && (in_layers.size() < 6 || (in_layers.size() % 6) != 0));

	TextureToRDFormat ret_format;
	Vector<Ref<Image>> images;
	{
		int valid_width = 0;
		int valid_height = 0;
		bool valid_mipmaps = false;
		Image::Format valid_format = Image::FORMAT_MAX;

		for (int i = 0; i < in_layers.size(); i++) {
			RETURN_IF(in_layers[i]->is_empty());

			if (i == 0) {
				valid_width = in_layers[i]->get_width();
				valid_height = in_layers[i]->get_height();
				valid_format = in_layers[i]->get_format();
				valid_mipmaps = in_layers[i]->has_mipmaps();
			} else {
				RETURN_IF(in_layers[i]->get_width() != valid_width);
				RETURN_IF(in_layers[i]->get_height() != valid_height);
				RETURN_IF(in_layers[i]->get_format() != valid_format);
				RETURN_IF(in_layers[i]->has_mipmaps() != valid_mipmaps);
			}

			images.push_back(_validate_texture_format(in_layers[i], ret_format));
		}
	}

	Texture texture;

	texture.type = TextureStorage::TYPE_LAYERED;
	texture.layered_type = in_layered_type;

	texture.width = in_layers[0]->get_width();
	texture.height = in_layers[0]->get_height();
	texture.layers = in_layers.size();
	texture.mipmaps = in_layers[0]->get_mipmap_count() + 1;
	texture.depth = 1;
	texture.format = in_layers[0]->get_format();
	texture.validated_format = images[0]->get_format();

	switch (in_layered_type) {
		case RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY: {
			texture.rd_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
		} break;
		case RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP: {
			texture.rd_type = RenderingDevice::TEXTURE_TYPE_CUBE;
		} break;
		case RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY: {
			texture.rd_type = RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY;
		} break;
		default:
			RETURN_AFTER_ERROR(); // Shouldn't happen, silence warnings.
	}

	texture.rd_format = ret_format.format;
	texture.rd_format_srgb = ret_format.format_srgb;

	RenderingDevice::TextureFormat rd_format;
	RenderingDevice::TextureView rd_view;
	{ //attempt register
		rd_format.format = texture.rd_format;
		rd_format.width = texture.width;
		rd_format.height = texture.height;
		rd_format.depth = 1;
		rd_format.array_layers = texture.layers;
		rd_format.mipmaps = texture.mipmaps;
		rd_format.texture_type = texture.rd_type;
		rd_format.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		rd_format.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
			rd_format.shareable_formats.push_back(texture.rd_format);
			rd_format.shareable_formats.push_back(texture.rd_format_srgb);
		}
	}
	{
		rd_view.swizzle_r = ret_format.swizzle_r;
		rd_view.swizzle_g = ret_format.swizzle_g;
		rd_view.swizzle_b = ret_format.swizzle_b;
		rd_view.swizzle_a = ret_format.swizzle_a;
	}
	Vector<Vector<uint8_t>> data_slices;
	for (int i = 0; i < images.size(); i++) {
		Vector<uint8_t> data = images[i]->get_data(); //use image data
		data_slices.push_back(data);
	}
	texture.rd_texture = RenderingDevice::get_singleton()->texture_create(rd_format, rd_view, data_slices);
	RETURN_IF(texture.rd_texture.is_null());
	if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		rd_view.format_override = texture.rd_format_srgb;
		texture.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, texture.rd_texture);
		if (texture.rd_texture_srgb.is_null()) {
			RenderingDevice::get_singleton()->free_rid(texture.rd_texture);
			RETURN_IF(texture.rd_texture_srgb.is_null());
		}
	}

	//used for 2D, overridable
	texture.width_2d = texture.width;
	texture.height_2d = texture.height;
	texture.is_render_target = false;
	texture.rd_view = rd_view;
	texture.is_proxy = false;

	texture_owner.initialize_rid(in_texture, texture);
}

void TextureStorage::texture_3d_initialize(RID in_texture, Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());

	Image::Image3DValidateError verr = Image::validate_3d_image(in_format_arg, in_width_arg, in_height_arg, in_depth, in_mipmaps, in_data_arg);
	if (verr != Image::VALIDATE_3D_OK) {
		RETURN_AFTER_ERROR_MSG(Image::get_3d_image_validation_error_text(verr));
	}

	TextureToRDFormat ret_format;
	Image::Format validated_format = Image::FORMAT_MAX;
	Vector<uint8_t> all_data;
	uint32_t mipmap_count = 1;
	Vector<Texture::BufferSlice3D> slices;
	{
		Vector<Ref<Image>> images;
		uint32_t all_data_size = 0;
		images.resize(in_data_arg.size());
		for (int i = 0; i < in_data_arg.size(); i++) {
			TextureToRDFormat f;
			images.write[i] = _validate_texture_format(in_data_arg[i], f);
			if (i == 0) {
				ret_format = f;
				validated_format = images[0]->get_format();
			}

			all_data_size += images[i]->get_data().size();
		}

		all_data.resize(all_data_size); //consolidate all data here
		uint32_t offset = 0;
		for (int i = 0; i < in_data_arg.size(); i++) {
			uint32_t s = images[i]->get_data().size();

			memcpy(&all_data.write[offset], images[i]->get_data().ptr(), s);
			{
				Texture::BufferSlice3D slice;
				slice.size.width = images[i]->get_width();
				slice.size.height = images[i]->get_height();
				slice.offset = offset;
				slice.buffer_size = s;
				slices.push_back(slice);
			}
			offset += s;

			Size2i img_size(images[i]->get_width(), images[i]->get_height());
		}

		// Calculate the mipmap count again.
		if (in_mipmaps) {
			int mmw = in_width_arg;
			int mmh = in_height_arg;
			int mmd = in_depth;

			while (mmw > 1 || mmh > 1 || mmd > 1) {
				mipmap_count++;

				mmw = MAX(1, mmw >> 1);
				mmh = MAX(1, mmh >> 1);
				mmd = MAX(1, mmd >> 1);
			}
		}
	}

	Texture texture;

	texture.type = TextureStorage::TYPE_3D;
	texture.width = in_width_arg;
	texture.height = in_height_arg;
	texture.depth = in_depth;
	texture.mipmaps = mipmap_count;
	texture.format = in_data_arg[0]->get_format();
	texture.validated_format = validated_format;

	texture.buffer_size_3d = all_data.size();
	texture.buffer_slices_3d = slices;

	texture.rd_type = RenderingDevice::TEXTURE_TYPE_3D;
	texture.rd_format = ret_format.format;
	texture.rd_format_srgb = ret_format.format_srgb;

	RenderingDevice::TextureFormat rd_format;
	RenderingDevice::TextureView rd_view;
	{ //attempt register
		rd_format.format = texture.rd_format;
		rd_format.width = texture.width;
		rd_format.height = texture.height;
		rd_format.depth = texture.depth;
		rd_format.array_layers = 1;
		rd_format.mipmaps = texture.mipmaps;
		rd_format.texture_type = texture.rd_type;
		rd_format.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		rd_format.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;
		if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
			rd_format.shareable_formats.push_back(texture.rd_format);
			rd_format.shareable_formats.push_back(texture.rd_format_srgb);
		}
	}
	{
		rd_view.swizzle_r = ret_format.swizzle_r;
		rd_view.swizzle_g = ret_format.swizzle_g;
		rd_view.swizzle_b = ret_format.swizzle_b;
		rd_view.swizzle_a = ret_format.swizzle_a;
	}
	Vector<Vector<uint8_t>> data_slices;
	data_slices.push_back(all_data); //one slice

	texture.rd_texture = RenderingDevice::get_singleton()->texture_create(rd_format, rd_view, data_slices);
	RETURN_IF(texture.rd_texture.is_null());
	if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		rd_view.format_override = texture.rd_format_srgb;
		texture.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, texture.rd_texture);
		if (texture.rd_texture_srgb.is_null()) {
			RenderingDevice::get_singleton()->free_rid(texture.rd_texture);
			RETURN_IF(texture.rd_texture_srgb.is_null());
		}
	}

	//used for 2D, overridable
	texture.width_2d = texture.width;
	texture.height_2d = texture.height;
	texture.is_render_target = false;
	texture.rd_view = rd_view;
	texture.is_proxy = false;

	texture_owner.initialize_rid(in_texture, texture);
}

void TextureStorage::texture_external_initialize(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) {
}

void TextureStorage::texture_proxy_initialize(RID in_texture, RID in_base) {
	Texture *tex = texture_owner.get_or_null(in_base);
	RETURN_IF_NULL(tex);
	Texture proxy_tex = *tex;

	proxy_tex.rd_view.format_override = tex->rd_format;
	proxy_tex.rd_texture = RenderingDevice::get_singleton()->texture_create_shared(proxy_tex.rd_view, tex->rd_texture);
	if (proxy_tex.rd_texture_srgb.is_valid()) {
		proxy_tex.rd_view.format_override = tex->rd_format_srgb;
		proxy_tex.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(proxy_tex.rd_view, tex->rd_texture);
	}
	proxy_tex.proxy_to = in_base;
	proxy_tex.is_render_target = false;
	proxy_tex.is_proxy = true;
	proxy_tex.proxies.clear();

	texture_owner.initialize_rid(in_texture, proxy_tex);

	tex->proxies.push_back(in_texture);
}

void TextureStorage::texture_drawable_initialize(RID in_texture, int in_width_arg, int in_height_arg, RenderingSystemEnums::TextureDrawableFormat in_format_arg, const Color &in_color, bool in_with_mipmaps) {
	// Near identical to  Texture_2D_initialize, Generates an empty white image based on parameters

	// GUARDRAIL: Bad Widths/Heights
	RETURN_IF_MSG(in_width_arg <= 0 || in_height_arg <= 0, "Drawable Texture Width or Height cannot be less than 1.");
	RETURN_IF_MSG(in_width_arg >= 16384 || in_height_arg >= 16384, "Drawable Texture Width or Height cannot be greater than 16383.");

	Image::Format format;
	switch (in_format_arg) {
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8:
			format = Image::FORMAT_RGBA8;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8_SRGB:
			format = Image::FORMAT_RGBA8;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAH:
			format = Image::FORMAT_RGBAH;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAF:
			format = Image::FORMAT_RGBAF;
			break;
		default:
			format = Image::FORMAT_RGBA8;
	}

	Ref<Image> image = Image::create_empty(in_width_arg, in_height_arg, in_with_mipmaps, format);
	image->fill(in_color);
	TextureToRDFormat ret_format;

	Ref<Image> valid_image = _validate_texture_format(image, ret_format);
	Texture texture;

	texture.type = TextureStorage::TYPE_2D;

	texture.width = in_width_arg;
	texture.height = in_height_arg;
	texture.layers = 1;
	texture.mipmaps = image->get_mipmap_count() + 1;
	texture.depth = 1;
	texture.format = image->get_format();
	texture.validated_format = image->get_format();
	texture.drawable_type = in_format_arg;

	texture.rd_type = RenderingDevice::TEXTURE_TYPE_2D;
	texture.rd_format = ret_format.format;
	texture.rd_format_srgb = ret_format.format_srgb;

	RenderingDevice::TextureFormat rd_format;
	RenderingDevice::TextureView rd_view;
	{ //attempt register
		rd_format.format = texture.rd_format;
		rd_format.width = texture.width;
		rd_format.height = texture.height;
		rd_format.depth = 1;
		rd_format.array_layers = 1;
		rd_format.mipmaps = texture.mipmaps;
		rd_format.texture_type = texture.rd_type;
		rd_format.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		// The Color Attachment Usage bit here is what differentiates a DrawableTexture from a regular Texture2D
		rd_format.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
		if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
			rd_format.shareable_formats.push_back(texture.rd_format);
			rd_format.shareable_formats.push_back(texture.rd_format_srgb);
		}
	}
	{
		rd_view.swizzle_r = ret_format.swizzle_r;
		rd_view.swizzle_g = ret_format.swizzle_g;
		rd_view.swizzle_b = ret_format.swizzle_b;
		rd_view.swizzle_a = ret_format.swizzle_a;
	}

	Vector<uint8_t> data = image->get_data(); //use image data
	Vector<Vector<uint8_t>> data_slices;
	data_slices.push_back(data);
	texture.rd_texture = RenderingDevice::get_singleton()->texture_create(rd_format, rd_view, data_slices);
	RETURN_IF(texture.rd_texture.is_null());
	if (texture.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		rd_view.format_override = texture.rd_format_srgb;
		texture.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, texture.rd_texture);
		if (texture.rd_texture_srgb.is_null()) {
			RenderingDevice::get_singleton()->free_rid(texture.rd_texture);
			RETURN_IF(texture.rd_texture_srgb.is_null());
		}
	}

	// Used for Drawable Textures.
	for (int i = 0; i < texture.mipmaps; i++) {
		texture.cached_rd_slices.append(RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), texture.rd_texture, 0, i));
	}

	//used for 2D, overridable
	texture.width_2d = texture.width;
	texture.height_2d = texture.height;
	texture.is_render_target = false;
	texture.rd_view = rd_view;
	texture.is_proxy = false;

	texture_owner.initialize_rid(in_texture, texture);
}

// Note: We make some big assumptions about format and usage. If developers need more control,
// they should use RenderingDevice::texture_create_from_extension() instead.
RID TextureStorage::texture_create_from_native_handle(RenderingSystemEnums::TextureType in_type_arg, Image::Format in_format_arg, uint64_t in_native_handle, int in_width_arg, int in_height_arg, int in_depth, int in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	RenderingDevice::TextureType type;
	switch (in_type_arg) {
		case RenderingSystemEnums::TEXTURE_TYPE_2D:
			type = RenderingDevice::TEXTURE_TYPE_2D;
			break;

		case RenderingSystemEnums::TEXTURE_TYPE_3D:
			type = RenderingDevice::TEXTURE_TYPE_3D;
			break;

		case RenderingSystemEnums::TEXTURE_TYPE_LAYERED:
			if (in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) {
				type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
			} else if (in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP) {
				type = RenderingDevice::TEXTURE_TYPE_CUBE;
			} else if (in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY) {
				type = RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY;
			} else {
				// Arbitrary fallback.
				type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
			}
			break;

		default:
			// Arbitrary fallback.
			type = RenderingDevice::TEXTURE_TYPE_2D;
	}

	// Only a rough conversion - see note above.
	RenderingDevice::DataFormat format;
	switch (in_format_arg) {
		case Image::FORMAT_L8:
		case Image::FORMAT_R8:
			format = RenderingDevice::DATA_FORMAT_R8_UNORM;
			break;

		case Image::FORMAT_LA8:
		case Image::FORMAT_RG8:
			format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
			break;

		case Image::FORMAT_RGB8:
			format = RenderingDevice::DATA_FORMAT_R8G8B8_UNORM;
			break;

		case Image::FORMAT_RGBA8:
			format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
			break;

		case Image::FORMAT_RGBA4444:
			format = RenderingDevice::DATA_FORMAT_B4G4R4A4_UNORM_PACK16;
			break;

		case Image::FORMAT_RGB565:
			format = RenderingDevice::DATA_FORMAT_B5G6R5_UNORM_PACK16;
			break;

		case Image::FORMAT_RF:
			format = RenderingDevice::DATA_FORMAT_R32_SFLOAT;
			break;

		case Image::FORMAT_RGF:
			format = RenderingDevice::DATA_FORMAT_R32G32_SFLOAT;
			break;

		case Image::FORMAT_RGBF:
			format = RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT;
			break;

		case Image::FORMAT_RGBAF:
			format = RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT;
			break;

		case Image::FORMAT_RH:
			format = RenderingDevice::DATA_FORMAT_R16_SFLOAT;
			break;

		case Image::FORMAT_RGH:
			format = RenderingDevice::DATA_FORMAT_R16G16_SFLOAT;
			break;

		case Image::FORMAT_RGBH:
			format = RenderingDevice::DATA_FORMAT_R16G16B16_SFLOAT;
			break;

		case Image::FORMAT_RGBAH:
			format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
			break;

		case Image::FORMAT_RGBE9995:
			format = RenderingDevice::DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32;
			break;

		case Image::FORMAT_DXT1:
			format = RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK;
			break;

		case Image::FORMAT_DXT3:
			format = RenderingDevice::DATA_FORMAT_BC2_UNORM_BLOCK;
			break;

		case Image::FORMAT_DXT5:
			format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
			break;

		case Image::FORMAT_RGTC_R:
			format = RenderingDevice::DATA_FORMAT_BC4_UNORM_BLOCK;
			break;

		case Image::FORMAT_RGTC_RG:
			format = RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK;
			break;

		case Image::FORMAT_BPTC_RGBA:
			format = RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK;
			break;

		case Image::FORMAT_BPTC_RGBF:
			format = RenderingDevice::DATA_FORMAT_BC6H_SFLOAT_BLOCK;
			break;

		case Image::FORMAT_BPTC_RGBFU:
			format = RenderingDevice::DATA_FORMAT_BC6H_UFLOAT_BLOCK;
			break;

		case Image::FORMAT_ETC:
			format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_R11:
			format = RenderingDevice::DATA_FORMAT_EAC_R11_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_R11S:
			format = RenderingDevice::DATA_FORMAT_EAC_R11_SNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RG11:
			format = RenderingDevice::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RG11S:
			format = RenderingDevice::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RGB8:
			format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RGBA8:
			format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RGB8A1:
			format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
			break;

		case Image::FORMAT_ETC2_RA_AS_RG:
			format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
			break;

		case Image::FORMAT_DXT5_RA_AS_RG:
			format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
			break;

		case Image::FORMAT_ASTC_4x4:
			format = RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK;
			break;

		case Image::FORMAT_ASTC_4x4_HDR:
			format = RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK;
			break;

		case Image::FORMAT_ASTC_6x6:
			format = RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK;
			break;

		case Image::FORMAT_ASTC_6x6_HDR:
			format = RenderingDevice::DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK;
			break;

		case Image::FORMAT_ASTC_8x8:
			format = RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK;
			break;

		case Image::FORMAT_ASTC_8x8_HDR:
			format = RenderingDevice::DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK;
			break;

		default:
			// Arbitrary fallback.
			format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
	}

	// Assumed to be a color attachment - see note above.
	uint64_t usage_flags = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;

	RID rd_texture = RenderingDevice::get_singleton()->texture_create_from_extension(type, format, RenderingDevice::TEXTURE_SAMPLES_1, usage_flags, in_native_handle, in_width_arg, in_height_arg, in_depth, in_layers, 1);

	RID texture = texture_allocate();
	texture_rd_initialize(texture, rd_texture, in_layered_type);

	return texture;
}

void TextureStorage::_texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer, bool in_immediate) {
	RETURN_IF(in_image_arg.is_null() || in_image_arg->is_empty());

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->is_render_target);
	RETURN_IF(in_image_arg->get_width() != tex->width || in_image_arg->get_height() != tex->height);
	RETURN_IF(in_image_arg->get_format() != tex->format);

	if (tex->type == TextureStorage::TYPE_LAYERED) {
		RETURN_IF_BAD_INDEX(in_layer, tex->layers);
	}

#ifdef TOOLS_ENABLED
	tex->image_cache_2d.unref();
#endif
	TextureToRDFormat f;
	Ref<Image> validated = _validate_texture_format(in_image_arg, f);

	RenderingDevice::get_singleton()->texture_update(tex->rd_texture, in_layer, validated->get_data());
}

void TextureStorage::texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer) {
	_texture_2d_update(in_texture, in_image_arg, in_layer, false);
}

void TextureStorage::texture_3d_update(RID in_texture, const Vector<Ref<Image>> &in_data_arg) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->type != TextureStorage::TYPE_3D);

	Image::Image3DValidateError verr = Image::validate_3d_image(tex->format, tex->width, tex->height, tex->depth, tex->mipmaps > 1, in_data_arg);
	if (verr != Image::VALIDATE_3D_OK) {
		RETURN_AFTER_ERROR_MSG(Image::get_3d_image_validation_error_text(verr));
	}

	Vector<uint8_t> all_data;
	{
		Vector<Ref<Image>> images;
		uint32_t all_data_size = 0;
		images.resize(in_data_arg.size());
		for (int i = 0; i < in_data_arg.size(); i++) {
			Ref<Image> image = in_data_arg[i];
			if (image->get_format() != tex->validated_format) {
				image = image->duplicate();
				image->convert(tex->validated_format);
			}
			all_data_size += image->get_data().size();
			images.write[i] = image;
		}

		all_data.resize(all_data_size); //consolidate all data here
		uint32_t offset = 0;

		for (int i = 0; i < in_data_arg.size(); i++) {
			uint32_t s = images[i]->get_data().size();
			memcpy(&all_data.write[offset], images[i]->get_data().ptr(), s);
			offset += s;
		}
	}

	RenderingDevice::get_singleton()->texture_update(tex->rd_texture, 0, all_data);
}

void TextureStorage::texture_external_update(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) {
}

void TextureStorage::texture_proxy_update(RID in_texture, RID in_proxy_to) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(!tex->is_proxy);
	Texture *proxy_to = texture_owner.get_or_null(in_proxy_to);
	RETURN_IF_NULL(proxy_to);
	RETURN_IF(proxy_to->is_proxy);

	if (tex->proxy_to.is_valid()) {
		//unlink proxy
		if (RenderingDevice::get_singleton()->texture_is_valid(tex->rd_texture)) {
			RenderingDevice::get_singleton()->free_rid(tex->rd_texture);
			tex->rd_texture = RID();
		}
		if (RenderingDevice::get_singleton()->texture_is_valid(tex->rd_texture_srgb)) {
			RenderingDevice::get_singleton()->free_rid(tex->rd_texture_srgb);
			tex->rd_texture_srgb = RID();
		}
		Texture *prev_tex = texture_owner.get_or_null(tex->proxy_to);
		RETURN_IF_NULL(prev_tex);
		prev_tex->proxies.erase(in_texture);
	}

	// Copy canvas_texture so it doesn't leak.
	CanvasTexture *canvas_texture = tex->canvas_texture;

	*tex = *proxy_to;

	tex->proxy_to = in_proxy_to;
	tex->is_render_target = false;
	tex->is_proxy = true;
	tex->proxies.clear();
	proxy_to->proxies.push_back(in_texture);
	tex->canvas_texture = canvas_texture;

	tex->rd_view.format_override = tex->rd_format;
	tex->rd_texture = RenderingDevice::get_singleton()->texture_create_shared(tex->rd_view, proxy_to->rd_texture);
	if (tex->rd_texture_srgb.is_valid()) {
		tex->rd_view.format_override = tex->rd_format_srgb;
		tex->rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(tex->rd_view, proxy_to->rd_texture);
	}
}

// Output textures in in_textures must ALL BE THE SAME SIZE
void TextureStorage::texture_drawable_blit_rect(const TypedArray<RID> &in_textures, const Rect2i &in_rect_arg, RID in_material, const Color &in_modulate, const TypedArray<RID> &in_source_textures, int in_to_mipmap) {
	RETURN_IF_MSG(!tex_blit_shader.initialized, "Texture Blit shader & materials not yet initialized.");
	RETURN_IF_MSG(in_textures.is_empty() || in_source_textures.is_empty(), "Blit Rect texture output and source arrays must contain at least 1 texture.");
	const RID default_tex_rid = texture_rd_get_default(DEFAULT_RD_TEXTURE_WHITE);
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();

	RendererRD::MaterialStorage::TexBlitMaterialData *m = static_cast<RendererRD::MaterialStorage::TexBlitMaterialData *>(material_storage->material_get_data(in_material, RendererRD::MaterialStorage::SHADER_TYPE_TEXTURE_BLIT));
	if (!m) {
		m = static_cast<RendererRD::MaterialStorage::TexBlitMaterialData *>(material_storage->material_get_data(tex_blit_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_TEXTURE_BLIT));
	}
	// GUARDRAIL:: in_material MUST BE ShaderType TextureBlit
	RETURN_IF_NULL(m);

	RendererRD::MaterialStorage::TexBlitShaderData *shader_data = m->shader_data;
	RETURN_IF_NULL(shader_data);
	material_storage->_update_queued_materials();
	RID shaderRD = tex_blit_shader.shader.version_get_shader(shader_data->version, in_source_textures.size() - 1);

	RID tar_textures[4];
	Texture *src_textures[4];

	RID uniform_texture_set;
	int TEX_BLIT_MATERIAL_SET = 1;
	int TEX_BLIT_TEXTURE_SET = 0;
	int srgb_mask = 0;
	const int srgbMaskArray[4] = { 1, 2, 4, 8 };
	LocalVector<RenderingDevice::Uniform> uniforms;

	int i = 0;
	while (i < 4) {
		// Load Target Textures
		if (i < in_textures.size()) {
			Texture *tex = get_texture(in_textures[i]);
			RETURN_IF_NULL_MSG(tex, "Drawable Texture target cannot be null.");
			RETURN_IF_MSG(in_to_mipmap >= tex->mipmaps || in_to_mipmap >= tex->cached_rd_slices.size(), vformat("Drawable Texture Target does not have mipmap level %d.", in_to_mipmap));
			if (i > 0) {
				RETURN_IF_MSG(texture_2d_get_size(in_textures[i - 1]) != texture_2d_get_size(in_textures[i]), "All Blit_Rect output textures must be same size.");
			}
			srgb_mask += tex->drawable_type == RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8_SRGB ? srgbMaskArray[i] : 0;
			tar_textures[i] = tex->cached_rd_slices[in_to_mipmap];
		}

		// Load and bind source textures, load default Black if source is bad.
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.binding = i;
		if (i < in_source_textures.size()) {
			src_textures[i] = get_texture(in_source_textures[i]);
			if (!src_textures[i]) {
				u.append_id(default_tex_rid);
			} else {
				u.append_id(src_textures[i]->rd_texture);
			}
		} else {
			u.append_id(default_tex_rid);
		}
		uniforms.push_back(u);

		i += 1;
	}

	{
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
		u.binding = 4;
		u.append_id(RendererRD::MaterialStorage::get_singleton()->global_shader_uniforms_get_storage_buffer());
		uniforms.push_back(u);
	}

	// Calculates the Rects Offset & Size in UV space for Shader to scale Vertex Quad correctly
	Vector2i size = texture_2d_get_size(in_textures[0]);
	Vector2 offset = Vector2(float(in_rect_arg.position.x) / size.x, float(in_rect_arg.position.y) / size.y);
	Vector2 rect_size = Vector2(float(in_rect_arg.size.x) / size.x, float(in_rect_arg.size.y) / size.y);

	// Select Pipeline based on # of targets.
	RID tex_blit_fb;
	PipelineCacheRD *pipeline;
	switch (in_textures.size()) {
		case 1:
			tex_blit_fb = FramebufferCacheRD::get_singleton()->get_cache(tar_textures[0]);
			pipeline = &shader_data->pipelines[0];
			break;
		case 2:
			tex_blit_fb = FramebufferCacheRD::get_singleton()->get_cache(tar_textures[0], tar_textures[1]);
			pipeline = &shader_data->pipelines[1];
			break;
		case 3:
			tex_blit_fb = FramebufferCacheRD::get_singleton()->get_cache(tar_textures[0], tar_textures[1], tar_textures[2]);
			pipeline = &shader_data->pipelines[2];
			break;
		case 4:
			tex_blit_fb = FramebufferCacheRD::get_singleton()->get_cache(tar_textures[0], tar_textures[1], tar_textures[2], tar_textures[3]);
			pipeline = &shader_data->pipelines[3];
			break;
		default:
			tex_blit_fb = FramebufferCacheRD::get_singleton()->get_cache(tar_textures[0], tar_textures[1], tar_textures[2], tar_textures[3]);
			pipeline = &shader_data->pipelines[3];
	}

	// Bind uniforms via push_constant
	TexBlitPushConstant push_constant;
	memset(&push_constant, 0, sizeof(TexBlitPushConstant));

	push_constant.offset[0] = offset.x;
	push_constant.offset[1] = offset.y;
	push_constant.size[0] = rect_size.x;
	push_constant.size[1] = rect_size.y;
	push_constant.modulate[0] = in_modulate.r;
	push_constant.modulate[1] = in_modulate.g;
	push_constant.modulate[2] = in_modulate.b;
	push_constant.modulate[3] = in_modulate.a;
	push_constant.convert_to_srgb = srgb_mask;
	push_constant.time = RSG::rasterizer->get_total_time();

	Rect2i tex_blit_rr;

	RenderingDevice::get_singleton()->draw_command_begin_label("Blit Rect");
	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(tex_blit_fb, RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 1.0f, 0u, tex_blit_rr);

	RenderingDevice::FramebufferFormatID fb_format = RenderingDevice::get_singleton()->framebuffer_get_format(tex_blit_fb);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, pipeline->get_render_pipeline(RenderingDevice::INVALID_ID, fb_format, false, 0));

	material_storage->samplers_rd_get_default().append_uniforms(uniforms, BLIT_TEXTURE_SAMPLERS_BINDING_FIRST_INDEX);

	uniform_texture_set = UniformSetCacheRD::get_singleton()->get_cache_vec(shaderRD, TEX_BLIT_TEXTURE_SET, uniforms);

	{
		// Push Constants
		RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &push_constant, sizeof(TexBlitPushConstant));

		// Material Uniforms
		if (m->uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(m->uniform_set)) { // Material may not have a uniform set.
			RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, m->uniform_set, TEX_BLIT_MATERIAL_SET);
		}

		// Texture Uniforms
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_texture_set, TEX_BLIT_TEXTURE_SET);
	}

	// DRAW!!
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 6u);
	// Detect if any target is in Decal Atlas and also draw to Decal Atlas?

	RenderingDevice::get_singleton()->draw_list_end();
	RenderingDevice::get_singleton()->draw_command_end_label();
	i = 0;
	while (i < in_textures.size()) {
		decal_atlas_mark_draw_on_texture(in_textures[i]);
		i += 1;
	}
}

//these two APIs can be used together or in combination with the others.
void TextureStorage::texture_2d_placeholder_initialize(RID in_texture) {
	texture_2d_initialize(in_texture, texture_2d_placeholder);
}

void TextureStorage::texture_2d_layered_placeholder_initialize(RID in_texture, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	if (in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) {
		texture_2d_layered_initialize(in_texture, texture_2d_array_placeholder, in_layered_type);
	} else {
		texture_2d_layered_initialize(in_texture, cubemap_placeholder, in_layered_type);
	}
}

void TextureStorage::texture_3d_placeholder_initialize(RID in_texture) {
	texture_3d_initialize(in_texture, Image::FORMAT_RGBA8, 4, 4, 4, false, texture_3d_placeholder);
}

Ref<Image> TextureStorage::texture_2d_get(RID in_texture) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Ref<Image>());

#ifdef TOOLS_ENABLED
	if (tex->image_cache_2d.is_valid() && !tex->is_render_target) {
		return tex->image_cache_2d;
	}
#endif
	Vector<uint8_t> data = RenderingDevice::get_singleton()->texture_get_data(tex->rd_texture, 0);
	RETURN_VALUE_IF(data.is_empty(), Ref<Image>());
	Ref<Image> image;

	// Expand RGB10_A2 into RGBAH.
	if (tex->rd_format == RenderingDevice::DATA_FORMAT_A2B10G10R10_UNORM_PACK32) {
		Vector<uint8_t> new_data;
		new_data.resize(data.size() * 2);
		uint16_t *ndp = (uint16_t *)new_data.ptr();

		uint32_t *ptr = (uint32_t *)data.ptr();
		uint32_t num_pixels = data.size() / 4;

		for (uint32_t ofs = 0; ofs < num_pixels; ofs++) {
			uint32_t px = ptr[ofs];
			uint32_t r = (px & 0x3FF);
			uint32_t g = ((px >> 10) & 0x3FF);
			uint32_t b = ((px >> 20) & 0x3FF);
			uint32_t a = ((px >> 30) & 0x3);

			ndp[ofs * 4 + 0] = Math::make_half_float(float(r) / 1023.0);
			ndp[ofs * 4 + 1] = Math::make_half_float(float(g) / 1023.0);
			ndp[ofs * 4 + 2] = Math::make_half_float(float(b) / 1023.0);
			ndp[ofs * 4 + 3] = Math::make_half_float(float(a) / 3.0);
		}
		image = Image::create_from_data(tex->width, tex->height, tex->mipmaps > 1, tex->validated_format, new_data);
	} else {
		image = Image::create_from_data(tex->width, tex->height, tex->mipmaps > 1, tex->validated_format, data);
	}

	if (image->is_empty()) {
		const String &path_str = tex->path.is_empty() ? "with no path" : vformat("with path '%s'", tex->path);
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Texture %s has no data.", path_str));
	}

	if (tex->format != tex->validated_format) {
		image->convert(tex->format);
	}

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && !tex->is_render_target) {
		tex->image_cache_2d = image;
	}
#endif

	return image;
}

Ref<Image> TextureStorage::texture_2d_layer_get(RID in_texture, int in_layer) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Ref<Image>());

	Vector<uint8_t> data = RenderingDevice::get_singleton()->texture_get_data(tex->rd_texture, in_layer);
	RETURN_VALUE_IF(data.is_empty(), Ref<Image>());
	Ref<Image> image = Image::create_from_data(tex->width, tex->height, tex->mipmaps > 1, tex->validated_format, data);
	if (image->is_empty()) {
		const String &path_str = tex->path.is_empty() ? "with no path" : vformat("with path '%s'", tex->path);
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Texture %s has no data.", path_str));
	}
	if (tex->format != tex->validated_format) {
		image->convert(tex->format);
	}

	return image;
}

Vector<Ref<Image>> TextureStorage::texture_3d_get(RID in_texture) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Vector<Ref<Image>>());
	RETURN_VALUE_IF(tex->type != TextureStorage::TYPE_3D, Vector<Ref<Image>>());

	Vector<uint8_t> all_data = RenderingDevice::get_singleton()->texture_get_data(tex->rd_texture, 0);

	RETURN_VALUE_IF(all_data.size() != (int)tex->buffer_size_3d, Vector<Ref<Image>>());

	Vector<Ref<Image>> ret;

	for (int i = 0; i < tex->buffer_slices_3d.size(); i++) {
		const Texture::BufferSlice3D &bs = tex->buffer_slices_3d[i];
		RETURN_VALUE_IF(bs.offset >= (uint32_t)all_data.size(), Vector<Ref<Image>>());
		RETURN_VALUE_IF(bs.offset + bs.buffer_size > (uint32_t)all_data.size(), Vector<Ref<Image>>());
		Vector<uint8_t> sub_region = all_data.slice(bs.offset, bs.offset + bs.buffer_size);

		Ref<Image> img = Image::create_from_data(bs.size.width, bs.size.height, false, tex->validated_format, sub_region);
		RETURN_VALUE_IF(img->is_empty(), Vector<Ref<Image>>());
		if (img->is_empty()) {
			const String &path_str = tex->path.is_empty() ? "with no path" : vformat("with path '%s'", tex->path);
			RETURN_VALUE_AFTER_ERROR_MSG(Vector<Ref<Image>>(), vformat("Texture %s has no data.", path_str));
		}
		if (tex->format != tex->validated_format) {
			img->convert(tex->format);
		}

		ret.push_back(img);
	}

	return ret;
}

void TextureStorage::texture_drawable_generate_mipmaps(RID in_texture) {
	Texture *tex = get_texture(in_texture);
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	uint32_t mipmaps = tex->mipmaps;
	int width = tex->width;
	int height = tex->height;

	RID source = tex->rd_texture;
	RID dest = tex->cached_rd_slices[0];

	for (uint32_t m = 1; m < mipmaps; m++) {
		width = MAX(1, width >> 1);
		height = MAX(1, height >> 1);

		source = dest;
		dest = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), source, 0, m, 1, RenderingDevice::TEXTURE_SLICE_2D);

		if (copy_effects->get_raster_effects().has_flag(CopyEffects::RASTER_EFFECT_COPY)) {
			copy_effects->make_mipmap_raster(source, dest, Size2i(width, height));
		} else {
			copy_effects->make_mipmap(source, dest, Size2i(width, height));
		}
	}
}

RID TextureStorage::texture_drawable_get_default_material() const {
	// Return a material with a default Texture_Blit shader for DrawableTexture2D to use
	return tex_blit_shader.default_material;
}

void TextureStorage::texture_replace(RID in_texture, RID in_by_texture) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->proxy_to.is_valid()); //can't replace proxy
	Texture *by_tex = texture_owner.get_or_null(in_by_texture);
	RETURN_IF_NULL(by_tex);
	RETURN_IF(by_tex->proxy_to.is_valid()); //can't replace proxy

	if (tex == by_tex) {
		return;
	}

	if (tex->rd_texture_srgb.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(tex->rd_texture_srgb);
	}
	RenderingDevice::get_singleton()->free_rid(tex->rd_texture);

	if (tex->canvas_texture) {
		heap_delete(tex->canvas_texture);
		tex->canvas_texture = nullptr;
	}

	Vector<RID> proxies_to_update = tex->proxies;
	Vector<RID> proxies_to_redirect = by_tex->proxies;

	RID streaming_state = tex->streaming_state;

	*tex = *by_tex;

	tex->streaming_state = streaming_state; // restore streaming state

	tex->proxies = proxies_to_update; //restore proxies, so they can be updated

	if (tex->canvas_texture) {
		tex->canvas_texture->diffuse = in_texture; //update
	}

	for (int i = 0; i < proxies_to_update.size(); i++) {
		texture_proxy_update(proxies_to_update[i], in_texture);
	}
	for (int i = 0; i < proxies_to_redirect.size(); i++) {
		texture_proxy_update(proxies_to_redirect[i], in_texture);
	}
	//delete last, so proxies can be updated
	texture_owner.free(in_by_texture);

	decal_atlas_mark_dirty_on_texture(in_texture);
	area_light_atlas_mark_dirty_on_texture(in_texture);
}

void TextureStorage::texture_replace_compatible(RID in_texture, RID in_by_texture) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->proxy_to.is_valid()); //can't replace proxy
	Texture *by_tex = texture_owner.get_or_null(in_by_texture);
	RETURN_IF_NULL(by_tex);
	RETURN_IF(by_tex->proxy_to.is_valid()); //can't replace proxy

	if (tex == by_tex) {
		return;
	}

	RID old_rd_texture = tex->rd_texture;
	RID old_rd_texture_srgb = tex->rd_texture_srgb;
	RID new_rd_texture = by_tex->rd_texture;
	RID new_rd_texture_srgb = by_tex->rd_texture_srgb;

	if (tex->canvas_texture) {
		heap_delete(tex->canvas_texture);
		tex->canvas_texture = nullptr;
	}

	Vector<RID> proxies_to_update = tex->proxies;
	Vector<RID> proxies_to_redirect = by_tex->proxies;

	*tex = *by_tex;

	tex->proxies = proxies_to_update; //restore proxies, so they can be updated

	if (tex->canvas_texture) {
		tex->canvas_texture->diffuse = in_texture; //update
	}

	for (int i = 0; i < proxies_to_update.size(); i++) {
		texture_proxy_update(proxies_to_update[i], in_texture);
	}
	for (int i = 0; i < proxies_to_redirect.size(); i++) {
		texture_proxy_update(proxies_to_redirect[i], in_texture);
	}

	// Replace RenderingDevice-level textures: patches uniform sets and defers old resources.
	if (old_rd_texture_srgb.is_valid() && old_rd_texture_srgb != new_rd_texture_srgb) {
		if (new_rd_texture_srgb.is_valid()) {
			RenderingDevice::get_singleton()->texture_replace_rid(old_rd_texture_srgb, new_rd_texture_srgb);
		} else {
			RenderingDevice::get_singleton()->free_rid(old_rd_texture_srgb);
		}
	}
	if (old_rd_texture != new_rd_texture) {
		RenderingDevice::get_singleton()->texture_replace_rid(old_rd_texture, new_rd_texture);
	}

	//delete last, so proxies can be updated
	texture_owner.free(in_by_texture);

	decal_atlas_mark_dirty_on_texture(in_texture);
}

void TextureStorage::texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->type != TextureStorage::TYPE_2D);

	tex->width_2d = in_width_arg;
	tex->height_2d = in_height_arg;
}

void TextureStorage::texture_set_path(RID in_texture, const String &in_path) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);

	tex->path = in_path;
}

String TextureStorage::texture_get_path(RID in_texture) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, String());

	return tex->path;
}

Image::Format TextureStorage::texture_get_format(RID in_texture) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Image::FORMAT_MAX);

	return tex->format;
}

void TextureStorage::texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);

	tex->detect_3d_callback_ud = in_userdata;
	tex->detect_3d_callback = in_callback;
}

void TextureStorage::texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);

	tex->detect_normal_callback_ud = in_userdata;
	tex->detect_normal_callback = in_callback;
}

void TextureStorage::texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);

	tex->detect_roughness_callback_ud = in_userdata;
	tex->detect_roughness_callback = in_callback;
}

void TextureStorage::texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) {
	for (const RID &rid : texture_owner.get_owned_list()) {
		Texture *t = texture_owner.get_or_null(rid);
		if (!t) {
			continue;
		}
		RenderingSystemTypes::TextureInfo tinfo;
		tinfo.path = t->path;
		tinfo.format = t->format;
		tinfo.width = t->width;
		tinfo.height = t->height;
		tinfo.bytes = Image::get_image_data_size(t->width, t->height, t->format, t->mipmaps > 1);
		tinfo.type = static_cast<RenderingSystemEnums::TextureType>(t->type);

		switch (t->type) {
			case TextureType::TYPE_3D:
				tinfo.depth = t->depth;
				tinfo.bytes *= t->depth;
				break;

			case TextureType::TYPE_LAYERED:
				tinfo.depth = t->layers;
				tinfo.bytes *= t->layers;
				break;

			default:
				tinfo.depth = 0;
				break;
		}

		out_info_arg->push_back(tinfo);
	}
}

void TextureStorage::texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) {
}

Size2 TextureStorage::texture_size_with_proxy(RID in_proxy) {
	return texture_2d_get_size(in_proxy);
}

void TextureStorage::texture_rd_initialize(RID in_texture, const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type) {
	RETURN_IF(!RenderingDevice::get_singleton()->texture_is_valid(in_rd_texture));

	// TODO : investigate if we can support this, will need to be able to obtain the order and obtain the slice info
	RETURN_IF_MSG(RenderingDevice::get_singleton()->texture_is_shared(in_rd_texture), "Please create the texture object using the original texture");

	RenderingDevice::TextureFormat tf = RenderingDevice::get_singleton()->texture_get_format(in_rd_texture);
	RETURN_IF(!(tf.usage_bits & RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT));

	TextureFromRDFormat imfmt;
	_texture_format_from_rd(tf.format, imfmt);
	RETURN_IF(imfmt.image_format == Image::FORMAT_MAX);

	Texture texture;

	switch (tf.texture_type) {
		case RenderingDevice::TEXTURE_TYPE_2D: {
			RETURN_IF(tf.array_layers != 1);
			texture.type = TextureStorage::TYPE_2D;
		} break;
		case RenderingDevice::TEXTURE_TYPE_2D_ARRAY:
		case RenderingDevice::TEXTURE_TYPE_CUBE:
		case RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY: {
			// RenderingDevice doesn't distinguish between Array textures and Cube textures
			// this condition covers TextureArrays, TextureCube, and TextureCubeArray.
			RETURN_IF(tf.array_layers == 1);
			texture.type = TextureStorage::TYPE_LAYERED;
			texture.layered_type = in_layer_type;
		} break;
		case RenderingDevice::TEXTURE_TYPE_3D: {
			RETURN_IF(tf.array_layers != 1);
			texture.type = TextureStorage::TYPE_3D;
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("This RD texture can't be used as a render texture");
		} break;
	}

	texture.width = tf.width;
	texture.height = tf.height;
	texture.depth = tf.depth;
	texture.layers = tf.array_layers;
	texture.mipmaps = tf.mipmaps;
	texture.format = imfmt.image_format;
	texture.validated_format = texture.format; // ??

	RenderingDevice::TextureView rd_view;
	rd_view.format_override = imfmt.rd_format == tf.format ? RenderingDevice::DATA_FORMAT_MAX : imfmt.rd_format;
	rd_view.swizzle_r = imfmt.swizzle_r;
	rd_view.swizzle_g = imfmt.swizzle_g;
	rd_view.swizzle_b = imfmt.swizzle_b;
	rd_view.swizzle_a = imfmt.swizzle_a;

	texture.rd_type = tf.texture_type;
	texture.rd_format = imfmt.rd_format;
	texture.rd_format_srgb = imfmt.rd_format_srgb;
	texture.rd_view = rd_view;

	if (imfmt.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		// Allow creating a shared sRGB texture even if users didn't explicitly add them.
		RenderingDevice::get_singleton()->_texture_ensure_shareable_format(in_rd_texture, texture.rd_format);
		RenderingDevice::get_singleton()->_texture_ensure_shareable_format(in_rd_texture, texture.rd_format_srgb);
	}

	// We create a shared texture here even if our view matches, so we don't obtain ownership.
	texture.rd_texture = RenderingDevice::get_singleton()->texture_create_shared(rd_view, in_rd_texture);
	if (imfmt.rd_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
		// The texture supports sRGB override, create it for 3D usage.
		rd_view.format_override = imfmt.rd_format_srgb == tf.format ? RenderingDevice::DATA_FORMAT_MAX : imfmt.rd_format_srgb;
		texture.rd_format_srgb = imfmt.rd_format_srgb;
		texture.rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, in_rd_texture);
	}

	// TODO figure out what to do with slices

	texture.width_2d = texture.width;
	texture.height_2d = texture.height;
	texture.is_render_target = false;
	texture.is_proxy = false;

	texture_owner.initialize_rid(in_texture, texture);
}

RID TextureStorage::texture_get_rd_texture(RID in_texture, bool in_srgb) const {
	if (in_texture.is_null()) {
		return RID();
	}

	Texture *tex = texture_owner.get_or_null(in_texture);
	if (!tex) {
		return RID();
	}

	return (in_srgb && tex->rd_texture_srgb.is_valid()) ? tex->rd_texture_srgb : tex->rd_texture;
}

uint64_t TextureStorage::texture_get_native_handle(RID in_texture, bool in_srgb) const {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, 0);

	if (in_srgb && tex->rd_texture_srgb.is_valid()) {
		return RenderingDevice::get_singleton()->get_driver_resource(RenderingDevice::DRIVER_RESOURCE_TEXTURE, tex->rd_texture_srgb);
	} else {
		return RenderingDevice::get_singleton()->get_driver_resource(RenderingDevice::DRIVER_RESOURCE_TEXTURE, tex->rd_texture);
	}
}

static Ref<Image> duplicate_and_convert(const Ref<Image> &in_source_image, Image::Format in_format_arg) {
	Ref<Image> image = in_source_image->duplicate();
	image->convert(in_format_arg);
	return image;
}

static Ref<Image> duplicate_decompress_and_convert(const Ref<Image> &in_source_image, Image::Format in_format_arg) {
	Ref<Image> image = in_source_image->duplicate();
	image->decompress();
	image->convert(in_format_arg);
	return image;
}

Ref<Image> TextureStorage::_validate_texture_format(const Ref<Image> &in_image_arg, TextureToRDFormat &out_format) {
	const Image::Format original_format = in_image_arg->get_format();

	// Assume we have a supported format.  If the format is not supported it will be converted
	// to a supported format for only those cases.
	Ref<Image> image = in_image_arg;

	switch (original_format) {
		case Image::FORMAT_L8: {
			out_format.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //luminance
		case Image::FORMAT_LA8: {
			out_format.format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_G;
		} break; //luminance-alpha
		case Image::FORMAT_R8: {
			out_format.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RG8: {
			out_format.format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGB8: {
			//this format is not mandatory for specification, check if supported first
			if (false && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R8G8B8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT) && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R8G8B8_SRGB, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8_SRGB;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case Image::FORMAT_RGBA8: {
			out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
			out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_RGBA4444: {
			out_format.format = RenderingDevice::DATA_FORMAT_B4G4R4A4_UNORM_PACK16;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_B; //needs swizzle
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_RGB565: {
			out_format.format = RenderingDevice::DATA_FORMAT_B5G6R5_UNORM_PACK16;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_RF: {
			out_format.format = RenderingDevice::DATA_FORMAT_R32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //float
		case Image::FORMAT_RGF: {
			out_format.format = RenderingDevice::DATA_FORMAT_R32G32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGBF: {
			//this format is not mandatory for specification, check if supported first
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBAF);
			}

			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGBAF: {
			out_format.format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break;
		case Image::FORMAT_RH: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //half float
		case Image::FORMAT_RGH: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16G16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case Image::FORMAT_RGBH: {
			//this format is not mandatory for specification, check if supported first
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16B16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16_SFLOAT;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}

			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGBAH: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break;
		case Image::FORMAT_RGBE9995: {
			out_format.format = RenderingDevice::DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32;
			// TODO: Need to make a function in Image to swap bits for this.
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
		} break;
		case Image::FORMAT_DXT1: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_BC1_RGB_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //s3tc bc1
		case Image::FORMAT_DXT3: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC2_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC2_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_BC2_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; //bc2
		case Image::FORMAT_DXT5: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break; //bc3
		case Image::FORMAT_RGTC_R: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC4_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC4_UNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_R8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case Image::FORMAT_RGTC_RG: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RG8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case Image::FORMAT_BPTC_RGBA: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_BC7_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; //btpc bc7
		case Image::FORMAT_BPTC_RGBF: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC6H_SFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC6H_SFLOAT_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //float bc6h
		case Image::FORMAT_BPTC_RGBFU: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC6H_UFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC6H_UFLOAT_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //unsigned float bc6hu
		case Image::FORMAT_ETC2_R11: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_EAC_R11_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_EAC_R11_UNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_R8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //etc2
		case Image::FORMAT_ETC2_R11S: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_EAC_R11_SNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_EAC_R11_SNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8_SNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_R8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //signed: {} break; NOT srgb.
		case Image::FORMAT_ETC2_RG11: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RG8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_ETC2_RG11S: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8_SNORM;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RG8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_ETC:
		case Image::FORMAT_ETC2_RGB8: {
			//ETC2 is backwards compatible with ETC1, and all modern platforms support it
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case Image::FORMAT_ETC2_RGBA8: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_ETC2_RGB8A1: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_ETC2_RA_AS_RG: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
				out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_A;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_DXT5_RA_AS_RG: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK;
				out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_A;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_ASTC_4x4: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ASTC_4x4_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 4x4
		case Image::FORMAT_ASTC_4x4_HDR: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 4x4 HDR
		case Image::FORMAT_ASTC_6x6: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ASTC_6x6_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 6x6
		case Image::FORMAT_ASTC_6x6_HDR: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 8x8 HDR
		case Image::FORMAT_ASTC_8x8: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_ASTC_8x8_SRGB_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
				out_format.format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBA8);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 8x8
		case Image::FORMAT_ASTC_8x8_HDR: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
				image = duplicate_decompress_and_convert(in_image_arg, Image::FORMAT_RGBAH);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; // astc 8x8 HDR
		case Image::FORMAT_R16: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16_UNORM;
			} else {
				// Not supported, reconvert.
				out_format.format = RenderingDevice::DATA_FORMAT_R32_SFLOAT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RF);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; // unorm16
		case Image::FORMAT_RG16: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16_UNORM;
			} else {
				// Not supported, reconvert.
				out_format.format = RenderingDevice::DATA_FORMAT_R32G32_SFLOAT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGF);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGB16: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16B16_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16_UNORM;
			} else {
				// Not supported, reconvert.
				if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
					out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM;
					image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBA16);
				} else {
					out_format.format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT;
					image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBAF);
				}
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGBA16: {
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM;
			} else {
				// Not supported, reconvert.
				out_format.format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBAF);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case Image::FORMAT_R16I: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; // uint16
		case Image::FORMAT_RG16I: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16G16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGB16I: {
			//this format is not mandatory for specification, check if supported first
			if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_R16G16B16_UINT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT)) {
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16_UINT;
			} else {
				//not supported, reconvert
				out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UINT;
				image = duplicate_and_convert(in_image_arg, Image::FORMAT_RGBA16I);
			}
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case Image::FORMAT_RGBA16I: {
			out_format.format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;

		default: {
		}
	}

	// RGB formats are usually not supported, do not print warnings about them.
	const bool is_rgb_format = original_format == Image::FORMAT_RGB8 || original_format == Image::FORMAT_RGBH || original_format == Image::FORMAT_RGBF ||
			original_format == Image::FORMAT_RGB16 || original_format == Image::FORMAT_RGB16I;

	if (!is_rgb_format && original_format != image->get_format()) {
		PRINT_WARNING(vformat("Image format %s not supported by hardware, converting to %s.", Image::get_format_name(original_format), Image::get_format_name(image->get_format())));
	}

	return image;
}

void TextureStorage::_texture_format_from_rd(RenderingDevice::DataFormat in_rd_format, TextureFromRDFormat &out_format) {
	switch (in_rd_format) {
		case RenderingDevice::DATA_FORMAT_R8_UNORM: {
			out_format.image_format = Image::FORMAT_L8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //luminance
		case RenderingDevice::DATA_FORMAT_R8G8_UNORM: {
			out_format.image_format = Image::FORMAT_LA8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_G;
		} break; //luminance-alpha
		/* already maps to L8/LA8
		case RenderingDevice::DATA_FORMAT_R8_UNORM: {
			out_format.image_format = Image::FORMAT_R8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R8G8_UNORM: {
			out_format.image_format = Image::FORMAT_RG8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		*/
		case RenderingDevice::DATA_FORMAT_R8G8B8_UNORM:
		case RenderingDevice::DATA_FORMAT_R8G8B8_SRGB: {
			out_format.image_format = Image::FORMAT_RGB8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8G8B8_UNORM;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8_SRGB;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM:
		case RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB: {
			out_format.image_format = Image::FORMAT_RGBA8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_B8G8R8A8_UNORM:
		case RenderingDevice::DATA_FORMAT_B8G8R8A8_SRGB: {
			out_format.image_format = Image::FORMAT_RGBA8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_B8G8R8A8_UNORM;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_B8G8R8A8_SRGB;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_B4G4R4A4_UNORM_PACK16: {
			out_format.image_format = Image::FORMAT_RGBA4444;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_B4G4R4A4_UNORM_PACK16;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_B; //needs swizzle
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_B5G6R5_UNORM_PACK16: {
			out_format.image_format = Image::FORMAT_RGB565;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_B5G6R5_UNORM_PACK16;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_R32_SFLOAT: {
			out_format.image_format = Image::FORMAT_RF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //float
		case RenderingDevice::DATA_FORMAT_R32G32_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R32G32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGBF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R32G32B32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGBAF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break;
		case RenderingDevice::DATA_FORMAT_R16_SFLOAT: {
			out_format.image_format = Image::FORMAT_RH;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //half float
		case RenderingDevice::DATA_FORMAT_R16G16_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGH;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGBH;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT: {
			out_format.image_format = Image::FORMAT_RGBAH;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break;
		case RenderingDevice::DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32: {
			out_format.image_format = Image::FORMAT_RGBE9995;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32;
			// TODO: Need to make a function in Image to swap bits for this.
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_IDENTITY;
		} break;
		case RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_BC1_RGB_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_DXT1;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_BC1_RGB_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //s3tc bc1
		case RenderingDevice::DATA_FORMAT_BC2_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_BC2_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_DXT3;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC2_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_BC2_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; //bc2
		case RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_DXT5;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break; //bc3
		case RenderingDevice::DATA_FORMAT_BC4_UNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_RGTC_R;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC4_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_RGTC_RG;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_BC7_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_BPTC_RGBA;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_BC7_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break; //btpc bc7
		case RenderingDevice::DATA_FORMAT_BC6H_SFLOAT_BLOCK: {
			out_format.image_format = Image::FORMAT_BPTC_RGBF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC6H_SFLOAT_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //float bc6h
		case RenderingDevice::DATA_FORMAT_BC6H_UFLOAT_BLOCK: {
			out_format.image_format = Image::FORMAT_BPTC_RGBFU;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC6H_UFLOAT_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //unsigned float bc6hu
		case RenderingDevice::DATA_FORMAT_EAC_R11_UNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_R11;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_EAC_R11_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break; //etc2
		case RenderingDevice::DATA_FORMAT_EAC_R11_SNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_R11S;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_EAC_R11_SNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; //signed: {} break; NOT srgb.
		case RenderingDevice::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RG11;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RG11S;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RGB8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;

		} break;
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RGBA8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RGB8A1;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		/* already maps to FORMAT_ETC2_RGBA8
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ETC2_RA_AS_RG;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_A;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;*/
		/* already maps to FORMAT_DXT5
		case RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK:
		case RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_DXT5_RA_AS_RG;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_BC3_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_BC3_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_A;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		*/
		case RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK: {
			// Q: Do we do as we do below, just create the sRGB variant?
			out_format.image_format = Image::FORMAT_ASTC_4x4;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_4x4_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_4x4;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ASTC_4x4_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;

		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_4x4_HDR;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break; // astc 4x4
		case RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_6x6;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_6x6_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_6x6;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ASTC_6x6_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_6x6_HDR;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break; // astc 8x8
		case RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK: {
			// Q: Do we do as we do below, just create the sRGB variant?
			out_format.image_format = Image::FORMAT_ASTC_8x8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_8x8_SRGB_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_8x8;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK;
			out_format.rd_format_srgb = RenderingDevice::DATA_FORMAT_ASTC_8x8_SRGB_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK: {
			out_format.image_format = Image::FORMAT_ASTC_8x8_HDR;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break; // astc 8x8
		case RenderingDevice::DATA_FORMAT_D16_UNORM: {
			out_format.image_format = Image::FORMAT_R16;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_D16_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_D32_SFLOAT: {
			out_format.image_format = Image::FORMAT_RF;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_D32_SFLOAT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16_UNORM: {
			out_format.image_format = Image::FORMAT_R16;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; // unorm16
		case RenderingDevice::DATA_FORMAT_R16G16_UNORM: {
			out_format.image_format = Image::FORMAT_RG16;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16_UNORM: {
			out_format.image_format = Image::FORMAT_RGB16;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM: {
			out_format.image_format = Image::FORMAT_RGBA16;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UNORM;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;
		case RenderingDevice::DATA_FORMAT_R16_UINT: {
			out_format.image_format = Image::FORMAT_R16I;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break; // uint16
		case RenderingDevice::DATA_FORMAT_R16G16_UINT: {
			out_format.image_format = Image::FORMAT_RG16I;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_ZERO;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16_UINT: {
			out_format.image_format = Image::FORMAT_RGB16I;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_UINT: {
			out_format.image_format = Image::FORMAT_RGBA16I;
			out_format.rd_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_UINT;
			out_format.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			out_format.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			out_format.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			out_format.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		} break;

		default: {
			RETURN_AFTER_ERROR_MSG("Unsupported image format");
		}
	}
}

/* AREA LIGHT ATLAS API */

RID TextureStorage::area_light_atlas_get_texture() const {
	return area_light_atlas.texture;
}

void TextureStorage::area_light_atlas_mark_dirty_on_texture(RID in_texture) {
	if (area_light_atlas.textures.has(in_texture)) {
		//belongs to area light atlas..

		area_light_atlas.dirty = true; //mark it dirty since it was most likely modified
	}
}

void TextureStorage::area_light_atlas_remove_texture(RID in_texture) {
	if (area_light_atlas.textures.has(in_texture)) {
		area_light_atlas.textures.erase(in_texture);
	}
}

void TextureStorage::update_area_light_atlas() {
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!area_light_atlas.dirty) {
		return; //nothing to do
	}

	area_light_atlas.dirty = false;

	if (area_light_atlas.texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(area_light_atlas.texture);
		area_light_atlas.texture = RID();
		area_light_atlas.texture_mipmaps.clear();
	}

	int border = 1 << (area_light_atlas.mipmaps - 1);

	if (area_light_atlas.textures.size()) {
		//generate atlas
		Vector<AreaLightAtlas::SortItem> itemsv;
		itemsv.resize(area_light_atlas.textures.size());
		uint32_t base_size = 1;

		int idx = 0;

		for (const KeyValue<RID, AreaLightAtlas::Texture> &E : area_light_atlas.textures) {
			AreaLightAtlas::SortItem &si = itemsv.write[idx];

			Texture *src_tex = get_texture(E.key);
			Vector2i b_size = Vector2i(Math::ceil(float(src_tex->width) / border), Math::ceil(float(src_tex->height) / border));
			si.size.width = b_size.width + 1;
			si.size.height = b_size.height + 1;

			si.pixel_size = b_size * border; // components are either small powers of 2 or N * border
			if (src_tex->width < border) {
				si.pixel_size.width = Math::nearest_power_of_2_templated(src_tex->width);
			}
			if (src_tex->height < border) {
				si.pixel_size.height = Math::nearest_power_of_2_templated(src_tex->height);
			}

			if (base_size < (uint32_t)si.size.width) {
				base_size = Math::nearest_power_of_2_templated(si.size.width);
			}

			si.texture = E.key;
			idx++;
		}

		//sort items by size
		itemsv.sort();

		//attempt to create atlas
		int item_count = itemsv.size();
		AreaLightAtlas::SortItem *items = itemsv.ptrw();

		int atlas_height = 0;

		while (true) {
			Vector<int> v_offsetsv;
			v_offsetsv.resize(base_size);

			int *v_offsets = v_offsetsv.ptrw();
			memset(v_offsets, 0, sizeof(int) * base_size);

			int max_height = 0;

			for (int i = 0; i < item_count; i++) {
				//best fit
				AreaLightAtlas::SortItem &si = items[i];
				int best_idx = -1;
				int best_height = 0x7FFFFFFF;
				for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
					int height = 0;
					for (int k = 0; k < si.size.width; k++) {
						int h = v_offsets[k + j];
						if (h > height) {
							height = h;
							if (height > best_height) {
								break; //already bad
							}
						}
					}

					if (height < best_height) {
						best_height = height;
						best_idx = j;
					}
				}

				//update
				for (int k = 0; k < si.size.width; k++) {
					v_offsets[k + best_idx] = best_height + si.size.height;
				}

				si.pos.x = best_idx;
				si.pos.y = best_height;

				if (si.pos.y + si.size.height > max_height) {
					max_height = si.pos.y + si.size.height;
				}
			}

			if ((uint32_t)max_height <= base_size * 2) {
				atlas_height = max_height;
				break; //good ratio, break;
			}

			base_size *= 2;
		}

		area_light_atlas.size.width = base_size * border;
		area_light_atlas.size.height = Math::nearest_power_of_2_templated(atlas_height * border);

		for (int i = 0; i < item_count; i++) {
			AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(items[i].texture);
			t->uv_rect.position = items[i].pos * border;
			t->uv_rect.position /= Size2(area_light_atlas.size);
			t->uv_rect.size = items[i].pixel_size;
			t->uv_rect.size /= Size2(area_light_atlas.size);
		}
	} else {
		//use border as size, so it at least has enough mipmaps
		area_light_atlas.size.width = border;
		area_light_atlas.size.height = border;
	}

	//blit textures

	RenderingDevice::TextureFormat tformat;
	tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
	tformat.width = area_light_atlas.size.width;
	tformat.height = area_light_atlas.size.height;
	tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
	tformat.mipmaps = area_light_atlas.mipmaps;
	tformat.shareable_formats.push_back(RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM);

	area_light_atlas.texture = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());
	RenderingDevice::get_singleton()->texture_clear(area_light_atlas.texture, Color(0, 0, 0, 0), 0, area_light_atlas.mipmaps, 0, 1);

	{
		//create the framebuffer

		Size2i s = area_light_atlas.size;

		for (int i = 0; i < area_light_atlas.mipmaps; i++) {
			AreaLightAtlas::MipMap mm;
			mm.texture = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), area_light_atlas.texture, 0, i);
			Vector<RID> fb;
			fb.push_back(mm.texture);
			mm.fb = RenderingDevice::get_singleton()->framebuffer_create(fb);
			mm.size = s;
			area_light_atlas.texture_mipmaps.push_back(mm);

			s = Vector2i(s.width >> 1, s.height >> 1).maxi(1);
		}
	}

	Color clear_color(0, 0, 0, 0);
	if (area_light_atlas.textures.is_empty()) {
		for (int i = 0; i < area_light_atlas.texture_mipmaps.size(); i++) {
			const AreaLightAtlas::MipMap &mm = area_light_atlas.texture_mipmaps[i];
			RenderingDevice::get_singleton()->texture_clear(mm.texture, clear_color, 0, 1, 0, 1);
		}
	} else {
		// Copy to Mipmap 0 / framebuffer
		Vector<Color> cc;
		cc.push_back(clear_color);

		// Make area light MIPs
		const AreaLightAtlas::MipMap &mm0 = area_light_atlas.texture_mipmaps[0];
		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(mm0.fb, RenderingDevice::DRAW_CLEAR_ALL, cc);
		for (const KeyValue<RID, AreaLightAtlas::Texture> &E : area_light_atlas.textures) {
			AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(E.key);
			Texture *src_tex = get_texture(E.key);
			Rect2 uv_rect = t->uv_rect;

			copy_effects->copy_to_atlas_fb(src_tex->rd_texture_srgb, mm0.fb, uv_rect, draw_list);
		}
		RenderingDevice::get_singleton()->draw_list_end();

		// Copy blurred mipmaps
		for (const KeyValue<RID, AreaLightAtlas::Texture> &E : area_light_atlas.textures) {
			Vector<RID> blur_textures;
			RID prev_blur_texture;
			AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(E.key);
			Rect2 uv_rect = t->uv_rect;

			for (int i = 0; i < area_light_atlas.texture_mipmaps.size(); i++) {
				Vector2i mip_size = area_light_atlas.size / pow(2, i);
				Vector2i mip_tex_size = uv_rect.size * mip_size;
				if (MIN(mip_tex_size.x, mip_tex_size.y) < 1) {
					break; // already too small
				}
				Rect2i uv_recti = Rect2i(uv_rect.position * mip_size, uv_rect.size * mip_size);
				Texture *src_tex = get_texture(E.key);

				if (i == 0 && mip_tex_size.width == src_tex->width && mip_tex_size.height == src_tex->height) {
					prev_blur_texture = src_tex->rd_texture;
				} else {
					RenderingDevice::TextureFormat tf_blur;
					tf_blur.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
					tf_blur.width = mip_tex_size.width;
					tf_blur.height = mip_tex_size.height;
					tf_blur.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
					tf_blur.usage_bits = RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;
					RID blur_tex = RenderingDevice::get_singleton()->texture_create(tf_blur, RenderingDevice::TextureView());
					blur_textures.push_back(blur_tex);

					if (i == 0) {
						RID shared_tex = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), blur_tex, 0, 0);
						Vector<RID> fb_vec;
						fb_vec.push_back(shared_tex);
						RID fb = RenderingDevice::get_singleton()->framebuffer_create(fb_vec);
						RenderingDevice::DrawListID rescale_draw_list = RenderingDevice::get_singleton()->draw_list_begin(fb, RenderingDevice::DRAW_CLEAR_ALL, cc);
						copy_effects->copy_to_atlas_fb(src_tex->rd_texture, fb, Rect2(Vector2(0.0, 0.0), Vector2(1.0, 1.0)), rescale_draw_list);
						RenderingDevice::get_singleton()->draw_list_end();
						prev_blur_texture = blur_tex;

					} else {
						const AreaLightAtlas::MipMap &mm = area_light_atlas.texture_mipmaps[i];
						Rect2i copy_rect = Rect2i(Vector2i(0, 0), mip_tex_size);

						if (RendererSceneRenderRD::get_singleton()->_render_buffers_can_be_storage()) {
							copy_effects->gaussian_blur(prev_blur_texture, blur_tex, copy_rect, mip_tex_size, true);
						} else {
							copy_effects->gaussian_blur_raster(prev_blur_texture, blur_tex, copy_rect, mip_tex_size);
						}

						copy_effects->copy_to_fb_rect(blur_tex, mm.fb, uv_recti, false, false, false, false, RID(), false, false, true);
						prev_blur_texture = blur_tex;
					}
				}
			}
			for (int i = 0; i < blur_textures.size(); i++) { // start at one, don't free original texture
				RenderingDevice::get_singleton()->free_rid(blur_textures[i]);
			}
		}
	}
}

void TextureStorage::texture_add_to_area_light_atlas(RID in_texture) {
	if (!area_light_atlas.textures.has(in_texture)) {
		AreaLightAtlas::Texture t;
		t.users = 1;
		area_light_atlas.textures[in_texture] = t;
		area_light_atlas.dirty = true;
	} else {
		AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(in_texture);
		t->users++;
	}
}

void TextureStorage::texture_remove_from_area_light_atlas(RID in_texture) {
	AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(in_texture);
	RETURN_IF_NULL(t);
	t->users--;
	if (t->users == 0) {
		area_light_atlas.textures.erase(in_texture);
	}
}

/* DECAL API */

RID TextureStorage::decal_atlas_get_texture() const {
	return decal_atlas.texture;
}

RID TextureStorage::decal_atlas_get_texture_srgb() const {
	return decal_atlas.texture_srgb;
}

RID TextureStorage::decal_allocate() {
	return decal_owner.allocate_rid();
}

void TextureStorage::decal_initialize(RID in_decal) {
	decal_owner.initialize_rid(in_decal, Decal());
}

void TextureStorage::decal_free(RID in_rid) {
	Decal *decal = decal_owner.get_or_null(in_rid);
	for (int i = 0; i < RenderingSystemEnums::DECAL_TEXTURE_MAX; i++) {
		if (decal->textures[i].is_valid() && owns_texture(decal->textures[i])) {
			texture_remove_from_decal_atlas(decal->textures[i]);
		}
	}
	decal->dependency.deleted_notify(in_rid);
	decal_owner.free(in_rid);
}

void TextureStorage::decal_set_size(RID in_decal, const Vector3 &in_size_arg) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->size = in_size_arg;
	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void TextureStorage::decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	RETURN_IF_BAD_INDEX(in_type_arg, RenderingSystemEnums::DECAL_TEXTURE_MAX);

	if (decal->textures[in_type_arg] == in_texture) {
		return;
	}

	RETURN_IF(in_texture.is_valid() && !owns_texture(in_texture));

	if (decal->textures[in_type_arg].is_valid() && owns_texture(decal->textures[in_type_arg])) {
		texture_remove_from_decal_atlas(decal->textures[in_type_arg]);
	}

	decal->textures[in_type_arg] = in_texture;

	if (decal->textures[in_type_arg].is_valid()) {
		texture_add_to_decal_atlas(decal->textures[in_type_arg]);
	}

	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_DECAL);
}

void TextureStorage::decal_set_emission_energy(RID in_decal, float in_energy) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->emission_energy = in_energy;
}

void TextureStorage::decal_set_albedo_mix(RID in_decal, float in_mix) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->albedo_mix = in_mix;
}

void TextureStorage::decal_set_modulate(RID in_decal, const Color &in_modulate) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->modulate = in_modulate;
}

void TextureStorage::decal_set_cull_mask(RID in_decal, uint32_t in_layers) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->cull_mask = in_layers;
	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_CULL_MASK);
}

void TextureStorage::decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->distance_fade = in_enabled;
	decal->distance_fade_begin = in_begin;
	decal->distance_fade_length = in_length_arg;
}

void TextureStorage::decal_set_fade(RID in_decal, float in_above, float in_below) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->upper_fade = in_above;
	decal->lower_fade = in_below;
}

void TextureStorage::decal_set_normal_fade(RID in_decal, float in_fade) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->normal_fade = in_fade;
}

void TextureStorage::decal_atlas_mark_dirty_on_texture(RID in_texture) {
	if (decal_atlas.textures.has(in_texture)) {
		//belongs to decal atlas..

		decal_atlas.dirty = true; //mark it dirty since it was most likely modified
	}
}

void TextureStorage::decal_atlas_mark_draw_on_texture(RID in_texture) {
	if (decal_atlas.dirty) {
		return; // Don't mess with it while it's dirty anyway.
	}

	if (decal_atlas.textures.has(in_texture)) {
		// Belongs to `decal_atlas`.
		DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
		t->drawn = true;

		decal_atlas.draw_dirty = true;
	}
}

void TextureStorage::decal_atlas_remove_texture(RID in_texture) {
	if (decal_atlas.textures.has(in_texture)) {
		decal_atlas.textures.erase(in_texture);
		//there is not much a point of making it dirty, just let it be.
	}
}

void TextureStorage::decal_atlas_redraw_textures() {
	if (decal_atlas.dirty) {
		return; // Don't mess with it while it's dirty anyway.
	}

	if (!decal_atlas.draw_dirty) {
		return; // Nothing to do.
	}

	decal_atlas.draw_dirty = false;

	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);
	RETURN_IF(decal_atlas.texture.is_null());

	RID prev_texture;
	for (int i = 0; i < decal_atlas.texture_mipmaps.size(); i++) {
		const DecalAtlas::MipMap &mm = decal_atlas.texture_mipmaps[i];

		if (decal_atlas.textures.size()) {
			if (i == 0) {
				RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(mm.fb);
				for (const KeyValue<RID, DecalAtlas::Texture> &E : decal_atlas.textures) {
					DecalAtlas::Texture *t = decal_atlas.textures.getptr(E.key);
					if (t->drawn) {
						Texture *src_tex = get_texture(E.key);
						copy_effects->copy_to_atlas_fb(src_tex->rd_texture, mm.fb, t->uv_rect, draw_list, false, t->panorama_to_dp_users > 0);
						t->drawn = false;
					}
				}

				RenderingDevice::get_singleton()->draw_list_end();

				prev_texture = mm.texture;
			} else {
				copy_effects->copy_to_fb_rect(prev_texture, mm.fb, Rect2i(Point2i(), mm.size));
				prev_texture = mm.texture;
			}
		}
	}
}

AABB TextureStorage::decal_get_aabb(RID in_decal) const {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, AABB());

	return AABB(-decal->size / 2, decal->size);
}

uint32_t TextureStorage::decal_get_cull_mask(RID in_decal) const {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, 0);

	return decal->cull_mask;
}

Dependency *TextureStorage::decal_get_dependency(RID in_decal) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, nullptr);

	return &decal->dependency;
}

void TextureStorage::update_decal_atlas() {
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!decal_atlas.dirty) {
		return; //nothing to do
	}

	decal_atlas.dirty = false;
	decal_atlas.draw_dirty = false;

	if (decal_atlas.texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(decal_atlas.texture);
		decal_atlas.texture = RID();
		decal_atlas.texture_srgb = RID();
		decal_atlas.texture_mipmaps.clear();
	}

	int border = 1 << decal_atlas.mipmaps;

	if (decal_atlas.textures.size()) {
		//generate atlas
		Vector<DecalAtlas::SortItem> itemsv;
		itemsv.resize(decal_atlas.textures.size());
		uint32_t base_size = 8;

		int idx = 0;

		for (const KeyValue<RID, DecalAtlas::Texture> &E : decal_atlas.textures) {
			DecalAtlas::SortItem &si = itemsv.write[idx];

			Texture *src_tex = get_texture(E.key);

			si.size.width = (src_tex->width / border) + 1;
			si.size.height = (src_tex->height / border) + 1;
			si.pixel_size = Size2i(src_tex->width, src_tex->height);

			if (base_size < (uint32_t)si.size.width) {
				base_size = Math::nearest_power_of_2_templated(si.size.width);
			}

			si.texture = E.key;
			idx++;
		}

		//sort items by size
		itemsv.sort();

		//attempt to create atlas
		int item_count = itemsv.size();
		DecalAtlas::SortItem *items = itemsv.ptrw();

		int atlas_height = 0;

		while (true) {
			Vector<int> v_offsetsv;
			v_offsetsv.resize(base_size);

			int *v_offsets = v_offsetsv.ptrw();
			memset(v_offsets, 0, sizeof(int) * base_size);

			// Take border into account for minimum height.
			int max_height = 2;

			for (int i = 0; i < item_count; i++) {
				//best fit
				DecalAtlas::SortItem &si = items[i];
				int best_idx = -1; // ideal x position
				int best_height = 0x7FFFFFFF; // ideal y position
				for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
					int height = 0;
					for (int k = 0; k < si.size.width; k++) {
						int h = v_offsets[k + j];
						if (h > height) {
							height = h;
							if (height > best_height) {
								break; //already bad
							}
						}
					}

					if (height < best_height) {
						best_height = height;
						best_idx = j;
					}
				}

				//update
				for (int k = 0; k < si.size.width; k++) {
					v_offsets[k + best_idx] = best_height + si.size.height;
				}

				si.pos.x = best_idx;
				si.pos.y = best_height;

				if (si.pos.y + si.size.height > max_height) {
					max_height = si.pos.y + si.size.height;
				}
			}

			if ((uint32_t)max_height <= base_size * 2) {
				atlas_height = max_height;
				break; //good ratio, break;
			}

			base_size *= 2;
		}

		decal_atlas.size.width = base_size * border;
		decal_atlas.size.height = Math::nearest_power_of_2_templated(atlas_height * border);

		for (int i = 0; i < item_count; i++) {
			DecalAtlas::Texture *t = decal_atlas.textures.getptr(items[i].texture);
			t->uv_rect.position = items[i].pos * border + Vector2i(border / 2, border / 2);
			t->uv_rect.size = items[i].pixel_size;

			t->uv_rect.position /= Size2(decal_atlas.size);
			t->uv_rect.size /= Size2(decal_atlas.size);
		}
	} else {
		//use border as size, so it at least has enough mipmaps
		decal_atlas.size.width = border;
		decal_atlas.size.height = border;
	}

	//blit textures

	RenderingDevice::TextureFormat tformat;
	tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
	tformat.width = decal_atlas.size.width;
	tformat.height = decal_atlas.size.height;
	tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
	tformat.mipmaps = decal_atlas.mipmaps;
	tformat.shareable_formats.push_back(RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM);
	tformat.shareable_formats.push_back(RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB);

	decal_atlas.texture = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());
	RenderingDevice::get_singleton()->texture_clear(decal_atlas.texture, Color(0, 0, 0, 0), 0, decal_atlas.mipmaps, 0, 1);

	{
		//create the framebuffer

		Size2i s = decal_atlas.size;

		for (int i = 0; i < decal_atlas.mipmaps; i++) {
			DecalAtlas::MipMap mm;
			mm.texture = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), decal_atlas.texture, 0, i);
			Vector<RID> fb;
			fb.push_back(mm.texture);
			mm.fb = RenderingDevice::get_singleton()->framebuffer_create(fb);
			mm.size = s;
			decal_atlas.texture_mipmaps.push_back(mm);

			s = Vector2i(s.width >> 1, s.height >> 1).maxi(1);
		}
		{
			//create the SRGB variant
			RenderingDevice::TextureView rd_view;
			rd_view.format_override = RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB;
			decal_atlas.texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(rd_view, decal_atlas.texture);
		}
	}

	RID prev_texture;
	for (int i = 0; i < decal_atlas.texture_mipmaps.size(); i++) {
		const DecalAtlas::MipMap &mm = decal_atlas.texture_mipmaps[i];

		Color clear_color(0, 0, 0, 0);

		if (decal_atlas.textures.size()) {
			if (i == 0) {
				Vector<Color> cc;
				cc.push_back(clear_color);

				// Make area light MIPs
				RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(mm.fb, RenderingDevice::DRAW_CLEAR_ALL, cc);
				for (const KeyValue<RID, DecalAtlas::Texture> &E : decal_atlas.textures) {
					DecalAtlas::Texture *t = decal_atlas.textures.getptr(E.key);
					Texture *src_tex = get_texture(E.key);

					copy_effects->copy_to_atlas_fb(src_tex->rd_texture, mm.fb, t->uv_rect, draw_list, false, t->panorama_to_dp_users > 0);
					t->drawn = false;
				}

				RenderingDevice::get_singleton()->draw_list_end();

				prev_texture = mm.texture;
			} else {
				copy_effects->copy_to_fb_rect(prev_texture, mm.fb, Rect2i(Point2i(), mm.size));
				prev_texture = mm.texture;
			}
		} else {
			RenderingDevice::get_singleton()->texture_clear(mm.texture, clear_color, 0, 1, 0, 1);
		}
	}
}

void TextureStorage::texture_add_to_decal_atlas(RID in_texture, bool in_panorama_to_dp) {
#ifdef TOOLS_ENABLED
	// Decals and light projectors are 3D uses that no material reports.
	Texture *tex = get_texture(in_texture);
	if (tex && tex->detect_3d_callback) {
		tex->detect_3d_callback(tex->detect_3d_callback_ud);
	}
#endif
	if (!decal_atlas.textures.has(in_texture)) {
		DecalAtlas::Texture t;
		t.users = 1;
		t.panorama_to_dp_users = in_panorama_to_dp ? 1 : 0;
		decal_atlas.textures[in_texture] = t;
		decal_atlas.dirty = true;
	} else {
		DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
		t->users++;
		if (in_panorama_to_dp) {
			t->panorama_to_dp_users++;
		}
	}
}

void TextureStorage::texture_remove_from_decal_atlas(RID in_texture, bool in_panorama_to_dp) {
	DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
	RETURN_IF_NULL(t);
	t->users--;
	if (in_panorama_to_dp) {
		RETURN_IF(t->panorama_to_dp_users == 0);
		t->panorama_to_dp_users--;
	}
	if (t->users == 0) {
		decal_atlas.textures.erase(in_texture);
		//do not mark it dirty, there is no need to since it remains working
	}
}

/* DECAL INSTANCE API */

RID TextureStorage::decal_instance_create(RID in_decal) {
	DecalInstance di;
	di.decal = in_decal;
	di.forward_id = ForwardIDStorage::get_singleton()->allocate_forward_id(FORWARD_ID_TYPE_DECAL);
	return decal_instance_owner.make_rid(di);
}

void TextureStorage::decal_instance_free(RID in_decal_instance) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	ForwardIDStorage::get_singleton()->free_forward_id(FORWARD_ID_TYPE_DECAL, di->forward_id);
	decal_instance_owner.free(in_decal_instance);
}

void TextureStorage::decal_instance_set_transform(RID in_decal_instance, const Transform3D &in_transform) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	RETURN_IF_NULL(di);
	di->transform = in_transform;
}

void TextureStorage::decal_instance_set_sorting_offset(RID in_decal_instance, float in_sorting_offset) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	RETURN_IF_NULL(di);
	di->sorting_offset = in_sorting_offset;
}

/* DECAL DATA API */

void TextureStorage::free_decal_data() {
	if (decal_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(decal_buffer);
		decal_buffer = RID();
	}

	if (decals != nullptr) {
		heap_delete_array(decals);
		decals = nullptr;
	}

	if (decal_sort != nullptr) {
		heap_delete_array(decal_sort);
		decal_sort = nullptr;
	}
}

void TextureStorage::set_max_decals(const uint32_t in_max_decals) {
	max_decals = in_max_decals;
	uint32_t decal_buffer_size = max_decals * sizeof(DecalData);
	decals = heap_new_array(DecalData, max_decals);
	decal_sort = heap_new_array(DecalInstanceSort, max_decals);
	decal_buffer = RenderingDevice::get_singleton()->storage_buffer_create(decal_buffer_size);
}

void TextureStorage::update_decal_buffer(const PagedArray<RID> &in_decals, const Transform3D &in_camera_xform) {
	ForwardIDStorage *forward_id_storage = ForwardIDStorage::get_singleton();

	Transform3D uv_xform;
	uv_xform.basis.scale(Vector3(2.0, 1.0, 2.0));
	uv_xform.origin = Vector3(-1.0, 0.0, -1.0);

	uint32_t decals_size = in_decals.size();

	decal_count = 0;

	for (uint32_t i = 0; i < decals_size; i++) {
		if (decal_count == max_decals) {
			break;
		}

		DecalInstance *decal_instance = decal_instance_owner.get_or_null(in_decals[i]);
		if (!decal_instance) {
			continue;
		}
		Decal *decal = decal_owner.get_or_null(decal_instance->decal);

		Transform3D xform = decal_instance->transform;

		real_t distance = in_camera_xform.origin.distance_to(xform.origin);

		if (decal->distance_fade) {
			float fade_begin = decal->distance_fade_begin;
			float fade_length = decal->distance_fade_length;

			if (distance > fade_begin) {
				if (distance > fade_begin + fade_length) {
					continue; // do not use this decal, its invisible
				}
			}
		}

		decal_sort[decal_count].decal_instance = decal_instance;
		decal_sort[decal_count].decal = decal;
		decal_sort[decal_count].depth = distance - decal_instance->sorting_offset;
		decal_count++;
	}

	if (decal_count > 0) {
		SortArray<DecalInstanceSort> sort_array;
		sort_array.sort(decal_sort, decal_count);
	}

	bool using_forward_ids = forward_id_storage->uses_forward_ids();
	for (uint32_t i = 0; i < decal_count; i++) {
		DecalInstance *decal_instance = decal_sort[i].decal_instance;
		Decal *decal = decal_sort[i].decal;

		if (using_forward_ids) {
			forward_id_storage->map_forward_id(FORWARD_ID_TYPE_DECAL, decal_instance->forward_id, i, RSG::rasterizer->get_frame_number());
		}

		decal_instance->cull_mask = decal->cull_mask;

		float fade = 1.0;

		if (decal->distance_fade) {
			const real_t distance = decal_sort[i].depth + decal_instance->sorting_offset;
			const float fade_begin = decal->distance_fade_begin;
			const float fade_length = decal->distance_fade_length;

			if (distance > fade_begin) {
				// Use `smoothstep()` to make opacity changes more gradual and less noticeable to the player.
				fade = Math::smoothstep(0.0f, 1.0f, 1.0f - float(distance - fade_begin) / fade_length);
			}
		}

		DecalData &dd = decals[i];

		Vector3 decal_extents = decal->size / 2;

		Transform3D scale_xform;
		scale_xform.basis.scale(decal_extents);

		Transform3D xform = decal_instance->transform;

		Transform3D camera_inverse_xform = in_camera_xform.affine_inverse();

		Transform3D to_decal_xform = (camera_inverse_xform * xform * scale_xform * uv_xform).affine_inverse();
		MaterialStorage::store_transform(to_decal_xform, dd.xform);

		Vector3 normal = xform.basis.get_column(Vector3::AXIS_Y).normalized();
		normal = camera_inverse_xform.basis.xform(normal); //camera is normalized, so fine

		dd.normal[0] = normal.x;
		dd.normal[1] = normal.y;
		dd.normal[2] = normal.z;
		dd.normal_fade = decal->normal_fade;

		RID albedo_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_ALBEDO];
		RID emission_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_EMISSION];
		if (albedo_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(albedo_tex);
			dd.albedo_rect[0] = rect.position.x;
			dd.albedo_rect[1] = rect.position.y;
			dd.albedo_rect[2] = rect.size.x;
			dd.albedo_rect[3] = rect.size.y;
		} else {
			if (!emission_tex.is_valid()) {
				continue; //no albedo, no emission, no decal.
			}
			dd.albedo_rect[0] = 0;
			dd.albedo_rect[1] = 0;
			dd.albedo_rect[2] = 0;
			dd.albedo_rect[3] = 0;
		}

		RID normal_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_NORMAL];

		if (normal_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(normal_tex);
			dd.normal_rect[0] = rect.position.x;
			dd.normal_rect[1] = rect.position.y;
			dd.normal_rect[2] = rect.size.x;
			dd.normal_rect[3] = rect.size.y;

			Basis normal_xform = camera_inverse_xform.basis * xform.basis.orthonormalized();
			MaterialStorage::store_basis_3x4(normal_xform, dd.normal_xform);
		} else {
			dd.normal_rect[0] = 0;
			dd.normal_rect[1] = 0;
			dd.normal_rect[2] = 0;
			dd.normal_rect[3] = 0;
		}

		RID orm_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_ORM];
		if (orm_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(orm_tex);
			dd.orm_rect[0] = rect.position.x;
			dd.orm_rect[1] = rect.position.y;
			dd.orm_rect[2] = rect.size.x;
			dd.orm_rect[3] = rect.size.y;
		} else {
			dd.orm_rect[0] = 0;
			dd.orm_rect[1] = 0;
			dd.orm_rect[2] = 0;
			dd.orm_rect[3] = 0;
		}

		if (emission_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(emission_tex);
			dd.emission_rect[0] = rect.position.x;
			dd.emission_rect[1] = rect.position.y;
			dd.emission_rect[2] = rect.size.x;
			dd.emission_rect[3] = rect.size.y;
		} else {
			dd.emission_rect[0] = 0;
			dd.emission_rect[1] = 0;
			dd.emission_rect[2] = 0;
			dd.emission_rect[3] = 0;
		}

		Color modulate = decal->modulate.srgb_to_linear();
		dd.modulate[0] = modulate.r;
		dd.modulate[1] = modulate.g;
		dd.modulate[2] = modulate.b;
		dd.modulate[3] = modulate.a * fade;
		dd.emission_energy = decal->emission_energy * fade;
		dd.albedo_mix = decal->albedo_mix;
		dd.mask = decal->cull_mask;
		dd.upper_fade = decal->upper_fade;
		dd.lower_fade = decal->lower_fade;

		// hook for subclass to do further processing.
		RendererSceneRenderRD::get_singleton()->setup_added_decal(xform, decal_extents);
	}

	if (decal_count > 0) {
		RenderingDevice::get_singleton()->buffer_update(decal_buffer, 0, sizeof(DecalData) * decal_count, decals);
	}
}

/* RENDER TARGET API */

RID TextureStorage::RenderTarget::get_framebuffer() {
	// We can't resolve into our overridden buffer as it won't be marked as a resolve buffer.
	// This is only applicable when OpenXR is used and 2D rendering is skipped.

	if (msaa != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED && overridden.color.is_null()) {
		// Render into our MSAA buffer and resolve into our color buffer.
		return FramebufferCacheRD::get_singleton()->get_cache_multiview(view_count, color_multisample, color);
	} else {
		// Note that if we're using an overridden color buffer, we're likely cycling through a texture chain.
		// this is where our framebuffer cache comes in clutch..

		return FramebufferCacheRD::get_singleton()->get_cache_multiview(view_count, overridden.color.is_valid() ? overridden.color : color);
	}
}

void TextureStorage::_clear_render_target(RenderTarget *rt) {
	// clear overrides, we assume these are freed by the object that created them
	rt->overridden.color = RID();
	rt->overridden.depth = RID();
	rt->overridden.velocity = RID();
	rt->overridden.cached_slices.clear(); // these are automatically freed when their parent textures are freed so just clear

	// free in reverse dependency order
	if (rt->framebuffer_uniform_set.is_valid()) {
		rt->framebuffer_uniform_set = RID(); //chain deleted
	}

	if (rt->color.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->color);
	}
	rt->color_slices.clear(); // these are automatically freed.

	if (rt->color_multisample.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->color_multisample);
	}

	if (rt->backbuffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->backbuffer);
		rt->backbuffer = RID();
		rt->backbuffer_mipmaps.clear();
		rt->backbuffer_uniform_set = RID(); //chain deleted
	}

	_render_target_clear_sdf(rt);

	rt->color = RID();
	rt->color_multisample = RID();
	if (rt->texture.is_valid()) {
		Texture *tex = get_texture(rt->texture);
		tex->render_target = nullptr;
	}
}

void TextureStorage::_update_render_target(RenderTarget *rt) {
	if (rt->overridden.color.is_valid()) {
		return;
	}

	if (rt->texture.is_null()) {
		//create a placeholder until updated
		rt->texture = texture_allocate();
		texture_2d_placeholder_initialize(rt->texture);
		Texture *tex = get_texture(rt->texture);
		tex->is_render_target = true;
		tex->path = "Render Target (Internal)";
	}

	_clear_render_target(rt);

	if (rt->size.width == 0 || rt->size.height == 0) {
		return;
	}

	rt->color_format = render_target_get_color_format(rt->use_hdr, false);
	rt->color_format_srgb = render_target_get_color_format(rt->use_hdr, true);

	if (rt->use_hdr) {
		rt->image_format = rt->is_transparent ? Image::FORMAT_RGBAH : Image::FORMAT_RGBH;
	} else {
		rt->image_format = rt->is_transparent ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8;
	}

	RenderingDevice::TextureFormat rd_color_attachment_format;
	RenderingDevice::TextureView rd_view;
	{ //attempt register
		rd_color_attachment_format.format = rt->color_format;
		rd_color_attachment_format.width = rt->size.width;
		rd_color_attachment_format.height = rt->size.height;
		rd_color_attachment_format.depth = 1;
		rd_color_attachment_format.array_layers = rt->view_count; // for stereo we create two (or more) layers, need to see if we can make fallback work like this too if we don't have multiview
		rd_color_attachment_format.mipmaps = 1;
		if (rd_color_attachment_format.array_layers > 1) { // why are we not using rt->texture_type ??
			rd_color_attachment_format.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
		} else {
			rd_color_attachment_format.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
		}
		rd_color_attachment_format.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		rd_color_attachment_format.usage_bits = render_target_get_color_usage_bits(false);
		rd_color_attachment_format.shareable_formats.push_back(rt->color_format);
		rd_color_attachment_format.shareable_formats.push_back(rt->color_format_srgb);
		if (rt->msaa != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED) {
			rd_color_attachment_format.is_resolve_buffer = true;
		}
	}

	// TODO see if we can lazy create this once we actually use it as we may not need to create this if we have an overridden color buffer...
	rt->color = RenderingDevice::get_singleton()->texture_create(rd_color_attachment_format, rd_view);
	RETURN_IF(rt->color.is_null());

	if (rt->msaa != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED) {
		// Use the texture format of the color attachment for the multisample color attachment.
		RenderingDevice::TextureFormat rd_color_multisample_format = rd_color_attachment_format;
		const RenderingDevice::TextureSamples texture_samples[RenderingSystemEnums::VIEWPORT_MSAA_MAX] = {
			RenderingDevice::TEXTURE_SAMPLES_1,
			RenderingDevice::TEXTURE_SAMPLES_2,
			RenderingDevice::TEXTURE_SAMPLES_4,
			RenderingDevice::TEXTURE_SAMPLES_8,
		};
		rd_color_multisample_format.samples = texture_samples[rt->msaa];
		rd_color_multisample_format.usage_bits = render_target_get_color_usage_bits(true);
		RenderingDevice::TextureView rd_view_multisample;
		rd_color_multisample_format.is_resolve_buffer = false;
		rd_color_multisample_format.is_discardable = true;
		rt->color_multisample = RenderingDevice::get_singleton()->texture_create(rd_color_multisample_format, rd_view_multisample);
		RETURN_IF(rt->color_multisample.is_null());
	}

	{ //update texture

		Texture *tex = get_texture(rt->texture);

		//free existing textures
		if (RenderingDevice::get_singleton()->texture_is_valid(tex->rd_texture)) {
			RenderingDevice::get_singleton()->free_rid(tex->rd_texture);
		}
		if (RenderingDevice::get_singleton()->texture_is_valid(tex->rd_texture_srgb)) {
			RenderingDevice::get_singleton()->free_rid(tex->rd_texture_srgb);
		}

		tex->rd_texture = RID();
		tex->rd_texture_srgb = RID();
		tex->render_target = rt;

		//create shared textures to the color buffer,
		//so transparent can be supported
		RenderingDevice::TextureView view;
		view.format_override = rt->color_format;
		if (!rt->is_transparent) {
			view.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_ONE;
		}
		tex->rd_texture = RenderingDevice::get_singleton()->texture_create_shared(view, rt->color);
		if (rt->color_format_srgb != RenderingDevice::DATA_FORMAT_MAX) {
			view.format_override = rt->color_format_srgb;
			tex->rd_texture_srgb = RenderingDevice::get_singleton()->texture_create_shared(view, rt->color);
		}
		tex->rd_view = view;
		tex->width = rt->size.width;
		tex->height = rt->size.height;
		tex->width_2d = rt->size.width;
		tex->height_2d = rt->size.height;
		tex->rd_format = rt->color_format;
		tex->rd_format_srgb = rt->color_format_srgb;
		tex->format = rt->image_format;
		tex->validated_format = rt->use_hdr ? Image::FORMAT_RGBAH : Image::FORMAT_RGBA8;

		Vector<RID> proxies = tex->proxies; //make a copy, since update may change it
		for (int i = 0; i < proxies.size(); i++) {
			texture_proxy_update(proxies[i], rt->texture);
		}
	}
}

void TextureStorage::_create_render_target_backbuffer(RenderTarget *rt) {
	RETURN_IF(rt->backbuffer.is_valid());

	uint32_t mipmaps_required = Image::get_image_required_mipmaps(rt->size.width, rt->size.height, Image::FORMAT_RGBA8);
	RenderingDevice::TextureFormat tf;
	tf.format = rt->color_format;
	tf.width = rt->size.width;
	tf.height = rt->size.height;
	tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
	tf.usage_bits = RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;
	tf.mipmaps = mipmaps_required;

	rt->backbuffer = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
	RenderingDevice::get_singleton()->set_resource_name(rt->backbuffer, "Render Target Back Buffer");
	rt->backbuffer_mipmap0 = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), rt->backbuffer, 0, 0);
	RenderingDevice::get_singleton()->set_resource_name(rt->backbuffer_mipmap0, "Back Buffer slice mipmap 0");

	{
		Vector<RID> fb_tex;
		fb_tex.push_back(rt->backbuffer_mipmap0);
		rt->backbuffer_fb = RenderingDevice::get_singleton()->framebuffer_create(fb_tex);
	}

	if (rt->framebuffer_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(rt->framebuffer_uniform_set)) {
		//the new one will require the backbuffer.
		RenderingDevice::get_singleton()->free_rid(rt->framebuffer_uniform_set);
		rt->framebuffer_uniform_set = RID();
	}
	//create mipmaps
	for (uint32_t i = 1; i < mipmaps_required; i++) {
		RID mipmap = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), rt->backbuffer, 0, i);
		RenderingDevice::get_singleton()->set_resource_name(mipmap, "Back Buffer slice mip: " + itos(i));

		rt->backbuffer_mipmaps.push_back(mipmap);
	}
}

RID TextureStorage::render_target_create() {
	RenderTarget render_target;

	render_target.was_used = false;
	render_target.clear_requested = false;

	_update_render_target(&render_target);
	return render_target_owner.make_rid(render_target);
}

void TextureStorage::render_target_free(RID in_rid) {
	RenderTarget *rt = render_target_owner.get_or_null(in_rid);

	_clear_render_target(rt);

	if (rt->texture.is_valid()) {
		Texture *tex = get_texture(rt->texture);
		tex->is_render_target = false;
		texture_free(rt->texture);
	}

	render_target_owner.free(in_rid);
}

void TextureStorage::render_target_set_position(RID in_render_target, int in_x_arg, int in_y_arg) {
	//unused for this render target
}

Point2i TextureStorage::render_target_get_position(RID in_render_target) const {
	//unused for this render target
	return Point2i();
}

void TextureStorage::render_target_set_size(RID in_render_target, int in_width_arg, int in_height_arg, uint32_t in_view_count) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (rt->size.x != in_width_arg || rt->size.y != in_height_arg || rt->view_count != in_view_count) {
		rt->size.x = in_width_arg;
		rt->size.y = in_height_arg;
		rt->view_count = in_view_count;
		_update_render_target(rt);
	}
}

Size2i TextureStorage::render_target_get_size(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Size2i());

	return rt->size;
}

RID TextureStorage::render_target_get_texture(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->texture;
}

void TextureStorage::render_target_set_override(RID in_render_target, RID in_color_texture, RID in_depth_texture, RID in_velocity_texture, RID in_velocity_depth_texture) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->overridden.color = in_color_texture;
	rt->overridden.depth = in_depth_texture;
	rt->overridden.velocity = in_velocity_texture;
	rt->overridden.velocity_depth = in_velocity_depth_texture;
}

RID TextureStorage::render_target_get_override_color(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.color;
}

RID TextureStorage::render_target_get_override_depth(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.depth;
}

RID TextureStorage::render_target_get_override_depth_slice(RID in_render_target, const uint32_t in_layer) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->overridden.depth.is_null()) {
		return RID();
	} else if (rt->view_count == 1) {
		return rt->overridden.depth;
	} else {
		RenderTarget::RTOverridden::SliceKey key(rt->overridden.depth, in_layer);

		if (!rt->overridden.cached_slices.has(key)) {
			rt->overridden.cached_slices[key] = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), rt->overridden.depth, in_layer, 0);
		}

		return rt->overridden.cached_slices[key];
	}
}

RID TextureStorage::render_target_get_override_velocity(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.velocity;
}

RID TextureStorage::render_target_get_override_velocity_slice(RID in_render_target, const uint32_t in_layer) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->overridden.velocity.is_null()) {
		return RID();
	} else if (rt->view_count == 1) {
		return rt->overridden.velocity;
	} else {
		RenderTarget::RTOverridden::SliceKey key(rt->overridden.velocity, in_layer);

		if (!rt->overridden.cached_slices.has(key)) {
			rt->overridden.cached_slices[key] = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), rt->overridden.velocity, in_layer, 0);
		}

		return rt->overridden.cached_slices[key];
	}
}

RID TextureStorage::render_target_get_override_velocity_depth(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.velocity_depth;
}

void RendererRD::TextureStorage::render_target_set_render_region(RID in_render_target, const Rect2i &in_render_region) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->render_region = in_render_region;
}

Rect2i RendererRD::TextureStorage::render_target_get_render_region(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Rect2i());

	return rt->render_region;
}

void RendererRD::TextureStorage::render_target_set_subsampled_enabled(RID in_render_target, bool in_enabled) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->subsampled_enabled = in_enabled;
}

bool RendererRD::TextureStorage::render_target_is_subsampled_enabled(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->subsampled_enabled;
}

void RendererRD::TextureStorage::render_target_set_subsampled_allowed(RID in_render_target, bool in_allowed) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->subsampled_allowed = in_allowed;
}

bool RendererRD::TextureStorage::render_target_is_subsampled_allowed(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->subsampled_allowed;
}

void TextureStorage::render_target_set_transparent(RID in_render_target, bool in_is_transparent) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->is_transparent = in_is_transparent;
	_update_render_target(rt);
}

bool TextureStorage::render_target_get_transparent(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->is_transparent;
}

void TextureStorage::render_target_set_direct_to_screen(RID in_render_target, bool in_value) {
}

bool TextureStorage::render_target_get_direct_to_screen(RID in_render_target) const {
	return false;
}

bool TextureStorage::render_target_was_used(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);
	return rt->was_used;
}

void TextureStorage::render_target_set_as_unused(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->was_used = false;
}

void TextureStorage::render_target_set_msaa(RID in_render_target, RenderingSystemEnums::ViewportMSAA in_msaa) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (in_msaa == rt->msaa) {
		return;
	}

	rt->msaa = in_msaa;
	_update_render_target(rt);
}

RenderingSystemEnums::ViewportMSAA TextureStorage::render_target_get_msaa(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RenderingSystemEnums::VIEWPORT_MSAA_DISABLED);

	return rt->msaa;
}

void TextureStorage::render_target_set_msaa_needs_resolve(RID in_render_target, bool in_needs_resolve) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->msaa_needs_resolve = in_needs_resolve;
}

bool TextureStorage::render_target_get_msaa_needs_resolve(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->msaa_needs_resolve;
}

void TextureStorage::render_target_do_msaa_resolve(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (!rt->msaa_needs_resolve) {
		return;
	}
	RenderingDevice::get_singleton()->draw_list_begin(rt->get_framebuffer());
	RenderingDevice::get_singleton()->draw_list_end();
	rt->msaa_needs_resolve = false;
}

void TextureStorage::render_target_set_use_hdr(RID in_render_target, bool in_use_hdr) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	if (in_use_hdr == rt->use_hdr) {
		return;
	}

	rt->use_hdr = in_use_hdr;
	_update_render_target(rt);
}

bool TextureStorage::render_target_is_using_hdr(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->use_hdr;
}

void TextureStorage::render_target_set_use_debanding(RID in_render_target, bool in_use_debanding) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->use_debanding = in_use_debanding;
}

bool TextureStorage::render_target_is_using_debanding(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->use_debanding;
}

RID TextureStorage::render_target_get_rd_framebuffer(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->get_framebuffer();
}

RID TextureStorage::render_target_get_rd_texture(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->overridden.color.is_valid()) {
		return rt->overridden.color;
	} else {
		return rt->color;
	}
}

RID TextureStorage::render_target_get_rd_texture_slice(RID in_render_target, uint32_t in_layer) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->view_count == 1) {
		return rt->color;
	} else {
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_layer, rt->view_count, RID());
		if (rt->color_slices.is_empty()) {
			for (uint32_t v = 0; v < rt->view_count; v++) {
				RID slice = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), rt->color, v, 0);
				rt->color_slices.push_back(slice);
			}
		}
		return rt->color_slices[in_layer];
	}
}

RID TextureStorage::render_target_get_rd_texture_msaa(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->color_multisample;
}

RID TextureStorage::render_target_get_rd_backbuffer(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());
	return rt->backbuffer;
}

RID TextureStorage::render_target_get_rd_backbuffer_framebuffer(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (!rt->backbuffer.is_valid()) {
		_create_render_target_backbuffer(rt);
	}

	return rt->backbuffer_fb;
}

void TextureStorage::render_target_request_clear(RID in_render_target, const Color &in_clear_color) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->clear_requested = true;
	rt->clear_color = in_clear_color;
}

bool TextureStorage::render_target_is_clear_requested(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);
	return rt->clear_requested;
}

Color TextureStorage::render_target_get_clear_request_color(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Color());
	return rt->clear_color;
}

void TextureStorage::render_target_disable_clear_request(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->clear_requested = false;
}

void TextureStorage::render_target_do_clear_request(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (!rt->clear_requested) {
		return;
	}
	Vector<Color> clear_colors;
	clear_colors.push_back(rt->use_hdr ? rt->clear_color.srgb_to_linear() : rt->clear_color);
	RenderingDevice::get_singleton()->draw_list_begin(rt->get_framebuffer(), RenderingDevice::DRAW_CLEAR_COLOR_0, clear_colors);
	RenderingDevice::get_singleton()->draw_list_end();
	rt->clear_requested = false;
	rt->msaa_needs_resolve = false;
}

void TextureStorage::render_target_set_sdf_size_and_scale(RID in_render_target, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (rt->sdf_oversize == in_size_arg && rt->sdf_scale == in_scale) {
		return;
	}

	rt->sdf_oversize = in_size_arg;
	rt->sdf_scale = in_scale;

	_render_target_clear_sdf(rt);
}

Rect2i TextureStorage::_render_target_get_sdf_rect(const RenderTarget *rt) const {
	Size2i margin;
	int scale;
	switch (rt->sdf_oversize) {
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_100_PERCENT: {
			scale = 100;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_120_PERCENT: {
			scale = 120;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_150_PERCENT: {
			scale = 150;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_200_PERCENT: {
			scale = 200;
		} break;
		default: {
			PRINT_ERROR("Invalid viewport SDF oversize, defaulting to 100%.");
			scale = 100;
		} break;
	}

	margin = (rt->size * scale / 100) - rt->size;

	Rect2i r(Vector2i(), rt->size);
	r.position -= margin;
	r.size += margin * 2;

	return r;
}

Rect2i TextureStorage::render_target_get_sdf_rect(RID in_render_target) const {
	const RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Rect2i());

	return _render_target_get_sdf_rect(rt);
}

void TextureStorage::render_target_mark_sdf_enabled(RID in_render_target, bool in_enabled) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->sdf_enabled = in_enabled;
}

bool TextureStorage::render_target_is_sdf_enabled(RID in_render_target) const {
	const RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->sdf_enabled;
}

RID TextureStorage::render_target_get_sdf_texture(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());
	if (rt->sdf_buffer_read.is_null()) {
		// no texture, create a dummy one for the 2D uniform set
		RenderingDevice::TextureFormat tformat;
		tformat.format = RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
		tformat.width = 4;
		tformat.height = 4;
		tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
		tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

		Vector<uint8_t> pv;
		pv.resize(16 * 4);
		memset(pv.ptrw(), 0, 16 * 4);
		Vector<Vector<uint8_t>> vpv;
		vpv.push_back(pv);
		rt->sdf_buffer_read = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView(), vpv);
	}

	return rt->sdf_buffer_read;
}

void TextureStorage::_render_target_allocate_sdf(RenderTarget *rt) {
	RETURN_IF(rt->sdf_buffer_write_fb.is_valid());
	if (rt->sdf_buffer_read.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->sdf_buffer_read);
		rt->sdf_buffer_read = RID();
	}

	Size2i size = _render_target_get_sdf_rect(rt).size;

	RenderingDevice::TextureFormat tformat;
	tformat.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
	tformat.width = size.width;
	tformat.height = size.height;
	tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
	tformat.texture_type = RenderingDevice::TEXTURE_TYPE_2D;

	rt->sdf_buffer_write = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());

	{
		Vector<RID> write_fb;
		write_fb.push_back(rt->sdf_buffer_write);
		rt->sdf_buffer_write_fb = RenderingDevice::get_singleton()->framebuffer_create(write_fb);
	}

	int scale;
	switch (rt->sdf_scale) {
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_100_PERCENT: {
			scale = 100;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT: {
			scale = 50;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_25_PERCENT: {
			scale = 25;
		} break;
		default: {
			PRINT_ERROR("Invalid viewport SDF scale, defaulting to 100%.");
			scale = 100;
		} break;
	}

	rt->process_size = size * scale / 100;
	rt->process_size = rt->process_size.maxi(1);

	tformat.format = RenderingDevice::DATA_FORMAT_R16G16_SINT;
	tformat.width = rt->process_size.width;
	tformat.height = rt->process_size.height;
	tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;

	rt->sdf_buffer_process[0] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());
	rt->sdf_buffer_process[1] = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());

	tformat.format = RenderingDevice::DATA_FORMAT_R16_SNORM;
	tformat.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;

	rt->sdf_buffer_read = RenderingDevice::get_singleton()->texture_create(tformat, RenderingDevice::TextureView());

	{
		Vector<RenderingDevice::Uniform> uniforms;
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u.binding = 1;
			u.append_id(rt->sdf_buffer_write);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u.binding = 2;
			u.append_id(rt->sdf_buffer_read);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u.binding = 3;
			u.append_id(rt->sdf_buffer_process[0]);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u.binding = 4;
			u.append_id(rt->sdf_buffer_process[1]);
			uniforms.push_back(u);
		}

		rt->sdf_buffer_process_uniform_sets[0] = RenderingDevice::get_singleton()->uniform_set_create(uniforms, rt_sdf.shader.version_get_shader(rt_sdf.shader_version, 0), 0);
		RID aux2 = uniforms.write[2].get_id(0);
		RID aux3 = uniforms.write[3].get_id(0);
		uniforms.write[2].set_id(0, aux3);
		uniforms.write[3].set_id(0, aux2);
		rt->sdf_buffer_process_uniform_sets[1] = RenderingDevice::get_singleton()->uniform_set_create(uniforms, rt_sdf.shader.version_get_shader(rt_sdf.shader_version, 0), 0);
	}
}

void TextureStorage::_render_target_clear_sdf(RenderTarget *rt) {
	if (rt->sdf_buffer_read.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->sdf_buffer_read);
		rt->sdf_buffer_read = RID();
	}
	if (rt->sdf_buffer_write_fb.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(rt->sdf_buffer_write);
		RenderingDevice::get_singleton()->free_rid(rt->sdf_buffer_process[0]);
		RenderingDevice::get_singleton()->free_rid(rt->sdf_buffer_process[1]);
		rt->sdf_buffer_write = RID();
		rt->sdf_buffer_write_fb = RID();
		rt->sdf_buffer_process[0] = RID();
		rt->sdf_buffer_process[1] = RID();
		rt->sdf_buffer_process_uniform_sets[0] = RID();
		rt->sdf_buffer_process_uniform_sets[1] = RID();
	}
}

RID TextureStorage::render_target_get_sdf_framebuffer(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->sdf_buffer_write_fb.is_null()) {
		_render_target_allocate_sdf(rt);
	}

	return rt->sdf_buffer_write_fb;
}
void TextureStorage::render_target_sdf_process(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->sdf_buffer_write_fb.is_null());

	RenderTargetSDF::PushConstant push_constant;

	Rect2i r = _render_target_get_sdf_rect(rt);

	push_constant.size[0] = r.size.width;
	push_constant.size[1] = r.size.height;
	push_constant.stride = 0;
	push_constant.shift = 0;
	push_constant.base_size[0] = r.size.width;
	push_constant.base_size[1] = r.size.height;

	bool shrink = false;

	switch (rt->sdf_scale) {
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT: {
			push_constant.size[0] >>= 1;
			push_constant.size[1] >>= 1;
			push_constant.shift = 1;
			shrink = true;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_25_PERCENT: {
			push_constant.size[0] >>= 2;
			push_constant.size[1] >>= 2;
			push_constant.shift = 2;
			shrink = true;
		} break;
		default: {
		};
	}

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

	/* Load */

	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, rt_sdf.pipelines[shrink ? RenderTargetSDF::SHADER_LOAD_SHRINK : RenderTargetSDF::SHADER_LOAD]);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, rt->sdf_buffer_process_uniform_sets[1], 0); //fill [0]
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(RenderTargetSDF::PushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.size[0], push_constant.size[1], 1);

	/* Process */

	int stride = Math::nearest_power_of_2_templated(MAX(push_constant.size[0], push_constant.size[1]) / 2);

	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, rt_sdf.pipelines[RenderTargetSDF::SHADER_PROCESS]);

	RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);
	bool swap = false;

	//jumpflood
	while (stride > 0) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, rt->sdf_buffer_process_uniform_sets[swap ? 1 : 0], 0);
		push_constant.stride = stride;
		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(RenderTargetSDF::PushConstant));
		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.size[0], push_constant.size[1], 1);
		stride /= 2;
		swap = !swap;
		RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);
	}

	/* Store */

	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, rt_sdf.pipelines[shrink ? RenderTargetSDF::SHADER_STORE_SHRINK : RenderTargetSDF::SHADER_STORE]);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, rt->sdf_buffer_process_uniform_sets[swap ? 1 : 0], 0);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(RenderTargetSDF::PushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.size[0], push_constant.size[1], 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void TextureStorage::render_target_copy_to_back_buffer(RID in_render_target, const Rect2i &in_region_arg, bool in_gen_mipmaps) {
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (!rt->backbuffer.is_valid()) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		region.size = rt->size;
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
	}

	// TODO figure out stereo support here

	if (RendererSceneRenderRD::get_singleton()->_render_buffers_can_be_storage()) {
		copy_effects->copy_to_rect(rt->color, rt->backbuffer_mipmap0, region, false, false, false, !rt->use_hdr, true);
	} else {
		Rect2 src_rect = Rect2(region);
		src_rect.position /= Size2(rt->size);
		src_rect.size /= Size2(rt->size);
		copy_effects->copy_to_fb_rect(rt->color, rt->backbuffer_fb, region, false, false, false, false, RID(), false, true, false, false, src_rect);
	}

	if (!in_gen_mipmaps) {
		return;
	}
	RenderingDevice::get_singleton()->draw_command_begin_label("Gaussian Blur Mipmaps");
	//then mipmap blur
	RID prev_texture = rt->color; //use color, not backbuffer, as bb has mipmaps.

	Size2i texture_size = rt->size;

	for (int i = 0; i < rt->backbuffer_mipmaps.size(); i++) {
		region.position.x >>= 1;
		region.position.y >>= 1;
		region.size = Size2i(region.size.x >> 1, region.size.y >> 1).maxi(1);
		texture_size = Size2i(texture_size.x >> 1, texture_size.y >> 1).maxi(1);

		RID mipmap = rt->backbuffer_mipmaps[i];
		if (RendererSceneRenderRD::get_singleton()->_render_buffers_can_be_storage()) {
			copy_effects->gaussian_blur(prev_texture, mipmap, region, texture_size, !rt->use_hdr);
		} else {
			copy_effects->gaussian_blur_raster(prev_texture, mipmap, region, texture_size);
		}
		prev_texture = mipmap;
	}
	RenderingDevice::get_singleton()->draw_command_end_label();
}

void TextureStorage::render_target_clear_back_buffer(RID in_render_target, const Rect2i &in_region_arg, const Color &in_color) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!rt->backbuffer.is_valid()) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		region.size = rt->size;
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
	}

	// Single texture copy for backbuffer.
	if (RendererSceneRenderRD::get_singleton()->_render_buffers_can_be_storage()) {
		copy_effects->set_color(rt->backbuffer_mipmap0, in_color, region, !rt->use_hdr);
	} else {
		copy_effects->set_color_raster(rt->backbuffer_mipmap0, in_color, region);
	}
}

void TextureStorage::render_target_gen_back_buffer_mipmaps(RID in_render_target, const Rect2i &in_region_arg) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!rt->backbuffer.is_valid()) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		region.size = rt->size;
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
	}
	RenderingDevice::get_singleton()->draw_command_begin_label("Gaussian Blur Mipmaps Pass 2");
	//then mipmap blur
	RID prev_texture = rt->backbuffer_mipmap0;
	Size2i texture_size = rt->size;

	for (int i = 0; i < rt->backbuffer_mipmaps.size(); i++) {
		region.position.x >>= 1;
		region.position.y >>= 1;
		region.size = Size2i(region.size.x >> 1, region.size.y >> 1).maxi(1);
		texture_size = Size2i(texture_size.x >> 1, texture_size.y >> 1).maxi(1);

		RID mipmap = rt->backbuffer_mipmaps[i];

		if (RendererSceneRenderRD::get_singleton()->_render_buffers_can_be_storage()) {
			copy_effects->gaussian_blur(prev_texture, mipmap, region, texture_size, !rt->use_hdr);
		} else {
			copy_effects->gaussian_blur_raster(prev_texture, mipmap, region, texture_size);
		}
		prev_texture = mipmap;
	}
	RenderingDevice::get_singleton()->draw_command_end_label();
}

RID TextureStorage::render_target_get_framebuffer_uniform_set(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());
	return rt->framebuffer_uniform_set;
}
RID TextureStorage::render_target_get_backbuffer_uniform_set(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());
	return rt->backbuffer_uniform_set;
}

void TextureStorage::render_target_set_framebuffer_uniform_set(RID in_render_target, RID in_uniform_set) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->framebuffer_uniform_set = in_uniform_set;
}

void TextureStorage::render_target_set_backbuffer_uniform_set(RID in_render_target, RID in_uniform_set) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->backbuffer_uniform_set = in_uniform_set;
}

void TextureStorage::render_target_set_vrs_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSMode in_mode) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->vrs_mode = in_mode;
}

RenderingSystemEnums::ViewportVRSMode TextureStorage::render_target_get_vrs_mode(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RenderingSystemEnums::VIEWPORT_VRS_DISABLED);

	return rt->vrs_mode;
}

void TextureStorage::render_target_set_vrs_update_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->vrs_update_mode = in_mode;
}

RenderingSystemEnums::ViewportVRSUpdateMode TextureStorage::render_target_get_vrs_update_mode(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED);

	return rt->vrs_update_mode;
}

void TextureStorage::render_target_set_vrs_texture(RID in_render_target, RID in_texture) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->vrs_texture = in_texture;
}

RID TextureStorage::render_target_get_vrs_texture(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->vrs_texture;
}

RenderingDevice::DataFormat TextureStorage::render_target_get_color_format(bool in_use_hdr, bool in_srgb) {
	if (in_use_hdr) {
		return RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
	} else {
		return in_srgb ? RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB : RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM;
	}
}

uint32_t TextureStorage::render_target_get_color_usage_bits(bool in_msaa) {
	if (in_msaa) {
		return RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
	} else {
		// FIXME: Storage bit should only be requested when FSR is required.
		return RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	}
}

void TextureStorage::texture_2d_attach_streaming_state(RID in_texture, RID in_streaming_state) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL_MSG(tex, "Invalid texture RID.");
	tex->streaming_state = in_streaming_state;
}
