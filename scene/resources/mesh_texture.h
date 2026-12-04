/**************************************************************************/
/*  mesh_texture.h                                                        */

#pragma once

#include "scene/resources/texture.h"

class Mesh;

class MeshTexture : public Texture2D {
	ORBLIT_CLASS(MeshTexture, Texture2D);
	RES_BASE_EXTENSION("meshtex");

	Ref<Texture2D> base_texture;
	Ref<Mesh> mesh;
	Size2i size;

protected:
	static void register_members();

public:
	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual RID get_rid() const override;

	virtual bool has_alpha() const override;

	void set_mesh(const Ref<Mesh> &in_mesh);
	Ref<Mesh> get_mesh() const;

	void set_image_size(const Size2 &in_size_arg);
	Size2 get_image_size() const;

	void set_base_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_base_texture() const;

	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;
	virtual bool get_rect_region(const Rect2 &in_rect_arg, const Rect2 &in_src_rect, Rect2 &out_rect_arg, Rect2 &out_src_rect) const override;

	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	MeshTexture();
};
