/**************************************************************************/
/*  sky.h                                                                 */

#pragma once

#include "core/io/resource.h"
#include "scene/resources/material.h"

class Sky : public Resource {
	ORBLIT_CLASS(Sky, Resource);

public:
	enum RadianceSize {
		RADIANCE_SIZE_32,
		RADIANCE_SIZE_64,
		RADIANCE_SIZE_128,
		RADIANCE_SIZE_256,
		RADIANCE_SIZE_512,
		RADIANCE_SIZE_1024,
		RADIANCE_SIZE_2048,
		RADIANCE_SIZE_MAX
	};

	enum ProcessMode {
		PROCESS_MODE_AUTOMATIC,
		PROCESS_MODE_QUALITY,
		PROCESS_MODE_INCREMENTAL,
		PROCESS_MODE_REALTIME
	};

private:
	RID sky;
	ProcessMode mode = PROCESS_MODE_AUTOMATIC;
	RadianceSize radiance_size = RADIANCE_SIZE_256;
	Ref<Material> sky_material;

protected:
	static void register_members();

public:
	void set_radiance_size(RadianceSize in_size_arg);
	RadianceSize get_radiance_size() const;

	void set_process_mode(ProcessMode in_mode);
	ProcessMode get_process_mode() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	virtual RID get_rid() const override;

	Sky();
	~Sky();
};

DECLARE_VARIANT_ENUM(Sky::RadianceSize)
DECLARE_VARIANT_ENUM(Sky::ProcessMode)
