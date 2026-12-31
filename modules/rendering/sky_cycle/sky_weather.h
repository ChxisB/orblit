/**************************************************************************/
/*  sky_weather.h                                                         */

#pragma once

#include "core/io/resource.h"
#include "core/math/vector2.h"

// The values one weather gives a sky.
struct SkyWeatherValues {
	real_t cloud_coverage = 0.5;
	real_t cloud_density = 1.0;
	// Meters from the base of the cumulus to its tallest top.
	real_t cloud_thickness = 900.0;
	real_t cirrus_coverage = 0.3;
	Vector2 cloud_wind = Vector2(6, 2);
	real_t haze = 1.0;
	real_t fog_density = 0.0003;
	real_t overcast = 0.0;
	real_t rain = 0.0;
	real_t snow = 0.0;
	real_t wetness = 0.0;
	real_t snow_cover = 0.0;
	// Strikes a minute.
	real_t lightning = 0.0;

	static constexpr real_t CLOUD_THICKNESS_MIN = 100.0;
	static constexpr real_t CLOUD_THICKNESS_MAX = 6000.0;

	[[nodiscard]] SkyWeatherValues lerp(const SkyWeatherValues &in_to, real_t in_amount) const;
	bool operator==(const SkyWeatherValues &in_other) const;
};

// A change from one weather to another over `length` seconds.
struct SkyWeatherChange {
	SkyWeatherValues from;
	SkyWeatherValues to;
	double done = 0.0;
	double length = 0.0;

	bool is_running() const { return done < length; }
	void advance(double in_seconds) { done = CLAMP(done + in_seconds, 0.0, length); }
	// The end is given exactly, not as the last blend.
	SkyWeatherValues get_values() const { return is_running() ? from.lerp(to, done / length) : to; }
};

// A weather a sky can change to. A preset fills every value, and a value changed
// by hand makes the preset custom.
class SkyWeather final : public Resource {
	ORBLIT_CLASS(SkyWeather, Resource);

public:
	enum Preset {
		PRESET_CUSTOM,
		PRESET_CLEAR,
		PRESET_FAIR,
		PRESET_PARTLY_CLOUDY,
		PRESET_CLOUDY,
		PRESET_OVERCAST,
		PRESET_HAZY,
		PRESET_MIST,
		PRESET_FOG,
		PRESET_WINDY,
		PRESET_DRIZZLE,
		PRESET_RAIN,
		PRESET_HEAVY_RAIN,
		PRESET_STORM,
		PRESET_LIGHT_SNOW,
		PRESET_SNOW,
		PRESET_BLIZZARD,
		PRESET_MAX,
	};

private:
	Preset preset = PRESET_CUSTOM;
	SkyWeatherValues values;

	void set_value(real_t &r_field, real_t in_value);

protected:
	static void register_members();

public:
	void set_preset(Preset in_preset);
	Preset get_preset() const;

	void set_cloud_coverage(real_t in_coverage);
	real_t get_cloud_coverage() const;
	void set_cloud_density(real_t in_density);
	real_t get_cloud_density() const;
	void set_cloud_thickness(real_t in_meters);
	real_t get_cloud_thickness() const;
	void set_cirrus_coverage(real_t in_coverage);
	real_t get_cirrus_coverage() const;
	void set_cloud_wind(const Vector2 &in_meters_per_second);
	Vector2 get_cloud_wind() const;
	void set_haze(real_t in_haze);
	real_t get_haze() const;
	void set_fog_density(real_t in_density);
	real_t get_fog_density() const;
	void set_overcast(real_t in_overcast);
	real_t get_overcast() const;
	void set_rain(real_t in_rain);
	real_t get_rain() const;
	void set_snow(real_t in_snow);
	real_t get_snow() const;
	void set_wetness(real_t in_wetness);
	real_t get_wetness() const;
	void set_snow_cover(real_t in_cover);
	real_t get_snow_cover() const;
	void set_lightning(real_t in_per_minute);
	real_t get_lightning() const;

	const SkyWeatherValues &get_values() const;
};

DECLARE_VARIANT_ENUM(SkyWeather::Preset);
