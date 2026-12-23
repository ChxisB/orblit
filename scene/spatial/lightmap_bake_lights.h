/**************************************************************************/
/*  lightmap_bake_lights.h                                                */

#pragma once

#include "scene/spatial/lightmap_area_atlas.h"
#include "scene/spatial/lightmapper.h"

// Describes the scene's lights to the lightmapper.
class LightmapLightFeed {
	struct Emitter {
		String name;
		bool is_static = false;
		Transform3D xform;
		Color color;
		float energy = 0.0;
		float indirect_energy = 0.0;

		Vector3 direction() const { return -xform.basis.get_column(Vector3::AXIS_Z).normalized(); }
	};

	Lightmapper &lightmapper;
	const LightmapAreaAtlas &atlas;
	bool physical_units = false;

	[[nodiscard]] Emitter _make_emitter(const LightmapBakeLight &in_light) const;
	void _add_directional(const Emitter &in_emitter, const DirectionalLight3D &in_light);
	void _add_omni(Emitter &r_emitter, const Light3D &in_light);
	void _add_spot(Emitter &r_emitter, const Light3D &in_light);
	void _add_area(Emitter &r_emitter, const AreaLight3D &in_light);

public:
	LightmapLightFeed(Lightmapper &r_lightmapper, const LightmapAreaAtlas &in_atlas, bool in_physical_units) :
			lightmapper(r_lightmapper), atlas(in_atlas), physical_units(in_physical_units) {}

	void add(const LightmapBakeLight &in_light);
};
