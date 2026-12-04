/**************************************************************************/
/*  lightmap_raycaster_embree.h                                           */

#pragma once

#ifdef TOOLS_ENABLED

#include "core/io/image.h"
#include "core/object/object.h"
#include "scene/spatial/lightmapper.h"

#include <embree4/rtcore.h>

class LightmapRaycasterEmbree : public LightmapRaycaster {
	ORBLIT_CLASS(LightmapRaycasterEmbree, LightmapRaycaster);

private:
	struct AlphaTextureData {
		Vector<uint8_t> data;
		Vector2i size;

		uint8_t sample(float u, float v) const;
	};

	RTCDevice embree_device;
	RTCScene embree_scene;

	static void filter_function(const struct RTCFilterFunctionNArguments *in_args);

	HashMap<unsigned int, AlphaTextureData> alpha_textures;
	HashSet<int> filter_meshes;

public:
	virtual bool intersect(Ray &in_ray) override;

	virtual void intersect(Vector<Ray> &out_rays) override;

	virtual void add_mesh(const Vector<Vector3> &in_vertices, const Vector<Vector3> &in_normals, const Vector<Vector2> &in_uv2s, unsigned int in_id_arg) override;
	virtual void set_mesh_alpha_texture(Ref<Image> in_alpha_texture, unsigned int in_id_arg) override;
	virtual void commit() override;

	virtual void set_mesh_filter(const HashSet<int> &in_mesh_ids) override;
	virtual void clear_mesh_filter() override;

	static Ref<LightmapRaycaster> create_embree_raycaster();
	static void make_default_raycaster();

	LightmapRaycasterEmbree();
	~LightmapRaycasterEmbree();
};

#endif // TOOLS_ENABLED
