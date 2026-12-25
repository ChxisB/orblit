/**************************************************************************/
/*  wind_3d.h                                                             */
/**************************************************************************/

#pragma once

#include "scene/spatial/entity_spatial.h"

// Blows the world's wind along its -Z axis. The first one in the stage wins.
class Wind3D final : public Entity3D {
	ORBLIT_CLASS(Wind3D, Entity3D);

	real_t speed = 4.0;
	real_t gustiness = 0.5;
	real_t gust_size = 12.0;
	real_t gust_offset = 0.0;

	bool _is_blowing() const;
	void _publish() const;
	void _advance(double in_delta);
	void _elect() const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_speed(real_t in_speed);
	real_t get_speed() const;
	void set_gustiness(real_t in_gustiness);
	real_t get_gustiness() const;
	void set_gust_size(real_t in_size);
	real_t get_gust_size() const;

	Vector3 get_wind_at(const Vector3 &in_point) const;
	PackedStringArray get_configuration_warnings() const override;

	Wind3D();
};
