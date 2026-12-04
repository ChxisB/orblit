/**************************************************************************/
/*  portable_compressed_texture.h                                         */

#pragma once

#include "scene/resources/texture.h"

class BitMap;

class PortableCompressedTexture2D : public Texture2D {
	ORBLIT_CLASS(PortableCompressedTexture2D, Texture2D);

public:
	enum DataFormat {
		DATA_FORMAT_UNDEFINED,
		DATA_FORMAT_IMAGE,
		DATA_FORMAT_PNG,
		DATA_FORMAT_WEBP,
		DATA_FORMAT_BASIS_UNIVERSAL,
	};

	enum CompressionMode {
		COMPRESSION_MODE_LOSSLESS,
		COMPRESSION_MODE_LOSSY,
		COMPRESSION_MODE_BASIS_UNIVERSAL,
		COMPRESSION_MODE_S3TC,
		COMPRESSION_MODE_ETC2,
		COMPRESSION_MODE_BPTC,
		COMPRESSION_MODE_ASTC,
	};

private:
	CompressionMode compression_mode = COMPRESSION_MODE_LOSSLESS;
	static bool keep_all_compressed_buffers;
	bool keep_compressed_buffer = false;
	Vector<uint8_t> compressed_buffer;
	Size2 size;
	Size2 size_override;
	bool mipmaps = false;
	Image::Format format = Image::FORMAT_L8;

	mutable RID texture;
	mutable Ref<BitMap> alpha_cache;

	bool image_stored = false;

	Image::BasisUniversalPackerParams basisu_params;

protected:
	Vector<uint8_t> _get_data() const;
	void _set_data(const Vector<uint8_t> &in_data_arg);

	static void register_members();

public:
	CompressionMode get_compression_mode() const;
	void create_from_image(const Ref<Image> &in_image_arg, CompressionMode in_compression_mode, bool in_normal_map = false, float in_lossy_quality = 0.8);

	virtual Image::Format get_format() const override;

	void update(const Ref<Image> &in_image_arg);
	Ref<Image> get_image() const override;

	int get_width() const override;
	int get_height() const override;

	virtual RID get_rid() const override;

	bool has_alpha() const override;
	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	virtual void set_path(const String &in_path, bool in_take_over = false) override;

	void set_size_override(const Size2 &in_size_arg);
	Size2 get_size_override() const;

	void set_keep_compressed_buffer(bool in_keep);
	bool is_keeping_compressed_buffer() const;

	void set_basisu_compressor_params(int in_uastc_level, float in_rdo_quality_loss);

	static void set_keep_all_compressed_buffers(bool in_keep);
	static bool is_keeping_all_compressed_buffers();

	~PortableCompressedTexture2D();
};

DECLARE_VARIANT_ENUM(PortableCompressedTexture2D::CompressionMode)
