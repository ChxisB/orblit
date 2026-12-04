/**************************************************************************/
/*  gradient_texture.h                                                    */

#pragma once

#include "scene/resources/gradient.h"
#include "scene/resources/texture.h"

class GradientTexture1D : public Texture2D {
	ORBLIT_CLASS(GradientTexture1D, Texture2D);

private:
	Ref<Gradient> gradient;
	mutable bool update_pending = false;
	mutable RID texture;
	int width = 256;
	bool use_hdr = false;

	void _queue_update();
	void _update() const;

protected:
	static void register_members();

public:
	void set_gradient(Ref<Gradient> in_gradient);
	Ref<Gradient> get_gradient() const;

	void set_width(int in_width_arg);
	int get_width() const override;

	void set_use_hdr(bool in_enabled);
	bool is_using_hdr() const;

	virtual RID get_rid() const override;
	virtual int get_height() const override { return 1; }
	virtual bool has_alpha() const override { return true; }

	virtual Ref<Image> get_image() const override;
	void update_now() const;

	GradientTexture1D();
	virtual ~GradientTexture1D();
};

class GradientTexture2D : public Texture2D {
	ORBLIT_CLASS(GradientTexture2D, Texture2D);

public:
	enum Fill {
		FILL_LINEAR,
		FILL_RADIAL,
		FILL_SQUARE,
		FILL_CONIC,
	};
	enum Repeat {
		REPEAT_NONE,
		REPEAT,
		REPEAT_MIRROR,
	};

private:
	Ref<Gradient> gradient;
	mutable RID texture;

	int width = 64;
	int height = 64;

	bool use_hdr = false;

	Vector2 fill_from;
	Vector2 fill_to = Vector2(1, 0);

	Fill fill = FILL_LINEAR;
	Repeat repeat = REPEAT_NONE;

	float _get_gradient_offset_at(int x, int y) const;

	mutable bool update_pending = false;
	void _queue_update();
	void _update() const;

protected:
	static void register_members();

public:
	void set_gradient(Ref<Gradient> in_gradient);
	Ref<Gradient> get_gradient() const;

	void set_width(int in_width_arg);
	virtual int get_width() const override;
	void set_height(int in_height_arg);
	virtual int get_height() const override;

	void set_use_hdr(bool in_enabled);
	bool is_using_hdr() const;

	void set_fill(Fill in_fill);
	Fill get_fill() const;
	void set_fill_from(Vector2 in_fill_from);
	Vector2 get_fill_from() const;
	void set_fill_to(Vector2 in_fill_to);
	Vector2 get_fill_to() const;

	void set_repeat(Repeat in_repeat);
	Repeat get_repeat() const;

	virtual RID get_rid() const override;
	virtual bool has_alpha() const override { return true; }
	virtual Ref<Image> get_image() const override;
	void update_now() const;

	GradientTexture2D();
	virtual ~GradientTexture2D();
};

DECLARE_VARIANT_ENUM(GradientTexture2D::Fill);
DECLARE_VARIANT_ENUM(GradientTexture2D::Repeat);
