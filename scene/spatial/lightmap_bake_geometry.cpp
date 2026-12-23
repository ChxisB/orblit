/**************************************************************************/
/*  lightmap_bake_geometry.cpp                                            */

#include "lightmap_bake_geometry.h"

#include "systems/rendering/rendering_system.h"

namespace {

struct LightmapSurface {
	Vector<Vector3> vertices;
	Vector<Vector2> uv2;
	Vector<Vector3> normals;
	Vector<int> index;
	RID material;
};

LightmapSurface lightmap_read_surface(const Mesh &in_mesh, int in_surface) {
	const Array arrays = in_mesh.surface_get_arrays(in_surface);
	const Ref<Material> material = in_mesh.surface_get_material(in_surface);
	return {
		arrays[Mesh::ARRAY_VERTEX],
		arrays[Mesh::ARRAY_TEX_UV2],
		arrays[Mesh::ARRAY_NORMAL],
		arrays[Mesh::ARRAY_INDEX],
		material.is_valid() ? material->get_rid() : RID(),
	};
}

// Appends the surface's triangles in the baking node's space.
void lightmap_add_triangles(const LightmapSurface &in_surface, const Transform3D &in_xform, Lightmapper::MeshData &r_data, AABB &r_bounds) {
	const Basis normal_xform = in_xform.basis.inverse().transposed();
	const int *index = in_surface.index.is_empty() ? nullptr : in_surface.index.ptr();
	const int corners = (index ? in_surface.index.size() : in_surface.vertices.size()) / 3 * 3;

	for (int corner = 0; corner < corners; corner++) {
		const int vertex = index ? index[corner] : corner;
		const Vector3 position = in_xform.xform(in_surface.vertices[vertex]);
		// An empty box marks the first point.
		if (r_bounds == AABB()) {
			r_bounds.position = position;
		} else {
			r_bounds.expand_to(position);
		}
		r_data.points.push_back(position);
		r_data.uv2.push_back(in_surface.uv2[vertex]);
		r_data.normal.push_back(normal_xform.xform(in_surface.normals[vertex]).normalized());
		r_data.material.push_back(in_surface.material);
	}
}

// Converts the image where it is, so the caller's array sees the change.
Ref<Image> lightmap_image_as(const Variant &in_image, Image::Format in_format) {
	Ref<Image> image = in_image;
	if (image->get_format() != in_format) {
		image->convert(in_format);
	}
	return image;
}

// Metals bounce no diffuse light, so albedo fades out as metalness rises.
Ref<Image> lightmap_diffuse_albedo(const Variant &in_albedo, const Variant &in_orm, const Size2i &in_size) {
	Vector<uint8_t> texels = lightmap_image_as(in_albedo, Image::FORMAT_RGBA8)->get_data();
	const Vector<uint8_t> orm_texels = lightmap_image_as(in_orm, Image::FORMAT_RGBA8)->get_data();

	uint8_t *albedo_write = texels.ptrw();
	const uint32_t length = texels.size();
	for (uint32_t i = 0; i < length; i += 4) {
		const double kept = 1.0 - float(orm_texels[i + 2] / 255.0);
		for (int channel = 0; channel < 3; channel++) {
			albedo_write[i + channel] = uint8_t(CLAMP(float(albedo_write[i + channel]) * kept, 0, 255));
		}
	}

	Ref<Image> albedo;
	albedo.instantiate();
	albedo->set_data(in_size.width, in_size.height, false, Image::FORMAT_RGBA8, texels);
	return albedo;
}

} // namespace

Size2i lightmap_bake_size(Size2i in_hint, float in_mesh_scale, float in_texel_scale, double in_density) {
	// A mesh without a size hint still needs some texels.
	if (in_hint == Size2i(0, 0)) {
		in_hint = Size2i(64, 64);
	}
	// Fractional densities are cut to whole numbers here.
	return Size2i(Size2(in_hint) * in_mesh_scale * in_texel_scale) * static_cast<int32_t>(in_density);
}

TypedArray<Image> lightmap_render_uv2(const LightmapBakeMesh &in_mesh, const Size2i &in_size) {
	TypedArray<RID> overrides;
	overrides.resize(in_mesh.overrides.size());
	for (int i = 0; i < in_mesh.overrides.size(); i++) {
		if (in_mesh.overrides[i].is_valid()) {
			overrides[i] = in_mesh.overrides[i]->get_rid();
		}
	}
	return RS::get_singleton()->bake_render_uv2(in_mesh.mesh->get_rid(), overrides, in_size);
}

Lightmapper::MeshData lightmap_mesh_data(const LightmapBakeMesh &in_mesh, const TypedArray<Image> &in_images, const Size2i &in_size, AABB &r_bounds) {
	Lightmapper::MeshData data;

	// Comes back after the bake to say whose lightmap this is.
	Dictionary owner;
	owner["path"] = in_mesh.node_path;
	if (in_mesh.subindex >= 0) {
		owner["subindex"] = in_mesh.subindex;
	}
	data.userdata = owner;

	data.albedo_on_uv2 = lightmap_diffuse_albedo(in_images[RenderingSystemEnums::BAKE_CHANNEL_ALBEDO_ALPHA], in_images[RenderingSystemEnums::BAKE_CHANNEL_ORM], in_size);
	data.emission_on_uv2 = lightmap_image_as(in_images[RenderingSystemEnums::BAKE_CHANNEL_EMISSION], Image::FORMAT_RGBAH);

	for (int i = 0; i < in_mesh.mesh->get_surface_count(); i++) {
		if (in_mesh.mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const LightmapSurface surface = lightmap_read_surface(**in_mesh.mesh, i);
		const Vector<Vector2> &uv = surface.uv2;
		const Vector<Vector3> &normals = surface.normals;
		CONTINUE_IF(uv.is_empty());
		CONTINUE_IF(normals.is_empty());
		lightmap_add_triangles(surface, in_mesh.xform, data, r_bounds);
	}

	return data;
}
