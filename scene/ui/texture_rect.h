/**************************************************************************/
/*  texture_rect.h                                                        */

#pragma once

#include "scene/ui/control.h"

class TextureRect : public Control {
	ORBLIT_CLASS(TextureRect, Control);

public:
	enum ExpandMode {
		EXPAND_KEEP_SIZE,
		EXPAND_IGNORE_SIZE,
		EXPAND_FIT_WIDTH,
		EXPAND_FIT_WIDTH_PROPORTIONAL,
		EXPAND_FIT_HEIGHT,
		EXPAND_FIT_HEIGHT_PROPORTIONAL,
	};

	enum StretchMode {
		STRETCH_SCALE,
		STRETCH_TILE,
		STRETCH_KEEP,
		STRETCH_KEEP_CENTERED,
		STRETCH_KEEP_ASPECT,
		STRETCH_KEEP_ASPECT_CENTERED,
		STRETCH_KEEP_ASPECT_COVERED,
	};

private:
	bool hflip = false;
	bool vflip = false;
	Ref<Texture2D> texture;
	ExpandMode expand_mode = EXPAND_KEEP_SIZE;
	StretchMode stretch_mode = STRETCH_SCALE;

	void _texture_changed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	virtual Size2 get_minimum_size() const override;

	void set_texture(const Ref<Texture2D> &in_tex);
	Ref<Texture2D> get_texture() const;

	void set_expand_mode(ExpandMode in_mode);
	ExpandMode get_expand_mode() const;

	void set_stretch_mode(StretchMode in_mode);
	StretchMode get_stretch_mode() const;

	void set_flip_h(bool in_flip);
	bool is_flipped_h() const;

	void set_flip_v(bool in_flip);
	bool is_flipped_v() const;

	PackedStringArray get_configuration_warnings() const override;

	TextureRect();
	~TextureRect();
};

DECLARE_VARIANT_ENUM(TextureRect::ExpandMode);
DECLARE_VARIANT_ENUM(TextureRect::StretchMode);
