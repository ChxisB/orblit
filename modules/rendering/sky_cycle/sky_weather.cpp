/**************************************************************************/
/*  sky_weather.cpp                                                       */

#include "sky_weather.h"

#include "core/object/class_registry.h"

namespace {

struct PresetRow {
	real_t cloud_coverage;
	real_t cloud_density;
	real_t cloud_thickness;
	real_t cirrus_coverage;
	real_t wind_x;
	real_t wind_z;
	real_t haze;
	real_t fog_density;
	real_t overcast;
	real_t rain = 0.0;
	real_t snow = 0.0;
	real_t wetness = 0.0;
	real_t snow_cover = 0.0;
	real_t lightning = 0.0;
};

// In the order of `SkyWeather::Preset`, from the one after custom.
constexpr PresetRow PRESET_ROWS[] = {
	{ 0.05, 0.8, 500, 0.0, 2, 1, 0.8, 0.0002, 0.0 }, // Clear.
	{ 0.3, 1.0, 800, 0.2, 4, 1.5, 1.0, 0.0003, 0.0 }, // Fair.
	{ 0.5, 1.0, 900, 0.3, 6, 2, 1.0, 0.0003, 0.05 }, // Partly cloudy.
	{ 0.7, 1.2, 1100, 0.4, 7, 2.5, 1.2, 0.0005, 0.35 }, // Cloudy.
	{ 0.95, 1.4, 700, 0.5, 6, 2, 1.5, 0.0008, 0.75 }, // Overcast.
	{ 0.2, 0.8, 500, 0.4, 2, 1, 3.5, 0.002, 0.15 }, // Hazy.
	{ 0.5, 1.0, 400, 0.2, 1, 0.5, 4.0, 0.008, 0.35, 0.0, 0.0, 0.2, 0.0 }, // Mist.
	{ 0.6, 1.0, 300, 0.0, 0.5, 0.2, 6.0, 0.04, 0.6 }, // Fog.
	{ 0.45, 1.0, 900, 0.5, 18, 7, 1.0, 0.0003, 0.0 }, // Windy.
	{ 0.85, 1.2, 800, 0.3, 5, 2, 2.5, 0.002, 0.7, 0.15, 0.0, 0.5, 0.0 }, // Drizzle.
	{ 0.95, 1.6, 1600, 0.3, 9, 3, 2.5, 0.003, 0.8, 0.5, 0.0, 0.85, 0.0 }, // Rain.
	{ 1.0, 2.2, 2200, 0.3, 12, 5, 3.0, 0.006, 0.9, 0.85, 0.0, 1.0, 0.0, 0.5 }, // Heavy rain.
	{ 1.0, 3.0, 2600, 0.5, 22, 9, 3.0, 0.006, 1.0, 1.0, 0.0, 1.0, 0.0, 8.0 }, // Storm.
	{ 0.8, 1.2, 900, 0.3, 3, 1, 2.0, 0.002, 0.55, 0.0, 0.2, 0.0, 0.35 }, // Light snow.
	{ 0.95, 1.4, 1100, 0.3, 4, 1.5, 2.5, 0.004, 0.7, 0.0, 0.5, 0.0, 0.7 }, // Snow.
	{ 1.0, 2.0, 1400, 0.3, 25, 8, 4.0, 0.03, 0.85, 0.0, 1.0, 0.0, 1.0 }, // Blizzard.
};
static_assert(sizeof(PRESET_ROWS) / sizeof(PRESET_ROWS[0]) == SkyWeather::PRESET_MAX - 1);

SkyWeatherValues values_of(const PresetRow &in_row) {
	SkyWeatherValues values;
	values.cloud_coverage = in_row.cloud_coverage;
	values.cloud_density = in_row.cloud_density;
	values.cloud_thickness = in_row.cloud_thickness;
	values.cirrus_coverage = in_row.cirrus_coverage;
	values.cloud_wind = Vector2(in_row.wind_x, in_row.wind_z);
	values.haze = in_row.haze;
	values.fog_density = in_row.fog_density;
	values.overcast = in_row.overcast;
	values.rain = in_row.rain;
	values.snow = in_row.snow;
	values.wetness = in_row.wetness;
	values.snow_cover = in_row.snow_cover;
	values.lightning = in_row.lightning;
	return values;
}

} // namespace

SkyWeatherValues SkyWeatherValues::lerp(const SkyWeatherValues &in_to, real_t in_amount) const {
	SkyWeatherValues mixed;
	mixed.cloud_coverage = Math::lerp(cloud_coverage, in_to.cloud_coverage, in_amount);
	mixed.cloud_density = Math::lerp(cloud_density, in_to.cloud_density, in_amount);
	mixed.cloud_thickness = Math::lerp(cloud_thickness, in_to.cloud_thickness, in_amount);
	mixed.cirrus_coverage = Math::lerp(cirrus_coverage, in_to.cirrus_coverage, in_amount);
	mixed.cloud_wind = cloud_wind.lerp(in_to.cloud_wind, in_amount);
	mixed.haze = Math::lerp(haze, in_to.haze, in_amount);
	mixed.fog_density = Math::lerp(fog_density, in_to.fog_density, in_amount);
	mixed.overcast = Math::lerp(overcast, in_to.overcast, in_amount);
	mixed.rain = Math::lerp(rain, in_to.rain, in_amount);
	mixed.snow = Math::lerp(snow, in_to.snow, in_amount);
	mixed.wetness = Math::lerp(wetness, in_to.wetness, in_amount);
	mixed.snow_cover = Math::lerp(snow_cover, in_to.snow_cover, in_amount);
	mixed.lightning = Math::lerp(lightning, in_to.lightning, in_amount);
	return mixed;
}

bool SkyWeatherValues::operator==(const SkyWeatherValues &in_other) const {
	return cloud_coverage == in_other.cloud_coverage && cloud_density == in_other.cloud_density && cloud_thickness == in_other.cloud_thickness &&
			cirrus_coverage == in_other.cirrus_coverage &&
			cloud_wind == in_other.cloud_wind && haze == in_other.haze && fog_density == in_other.fog_density && overcast == in_other.overcast &&
			rain == in_other.rain && snow == in_other.snow && wetness == in_other.wetness && snow_cover == in_other.snow_cover &&
			lightning == in_other.lightning;
}

// A value equal to the one held keeps the preset, so a load after `preset` does too.
void SkyWeather::set_value(real_t &r_field, real_t in_value) {
	if (Math::is_equal_approx(r_field, in_value)) {
		return;
	}
	r_field = in_value;
	preset = PRESET_CUSTOM;
	emit_changed();
}

void SkyWeather::set_preset(Preset in_preset) {
	RETURN_IF_BAD_INDEX(in_preset, PRESET_MAX);
	preset = in_preset;
	if (preset != PRESET_CUSTOM) {
		values = values_of(PRESET_ROWS[preset - 1]);
	}
	emit_changed();
}

SkyWeather::Preset SkyWeather::get_preset() const {
	return preset;
}

void SkyWeather::set_cloud_coverage(real_t in_coverage) {
	RETURN_IF(!Math::is_finite(in_coverage));
	set_value(values.cloud_coverage, CLAMP(in_coverage, real_t(0), real_t(1)));
}

real_t SkyWeather::get_cloud_coverage() const {
	return values.cloud_coverage;
}

void SkyWeather::set_cloud_density(real_t in_density) {
	RETURN_IF(!Math::is_finite(in_density));
	set_value(values.cloud_density, MAX(in_density, real_t(0)));
}

real_t SkyWeather::get_cloud_density() const {
	return values.cloud_density;
}

void SkyWeather::set_cloud_thickness(real_t in_meters) {
	RETURN_IF(!Math::is_finite(in_meters));
	set_value(values.cloud_thickness, CLAMP(in_meters, SkyWeatherValues::CLOUD_THICKNESS_MIN, SkyWeatherValues::CLOUD_THICKNESS_MAX));
}

real_t SkyWeather::get_cloud_thickness() const {
	return values.cloud_thickness;
}

void SkyWeather::set_cirrus_coverage(real_t in_coverage) {
	RETURN_IF(!Math::is_finite(in_coverage));
	set_value(values.cirrus_coverage, CLAMP(in_coverage, real_t(0), real_t(1)));
}

real_t SkyWeather::get_cirrus_coverage() const {
	return values.cirrus_coverage;
}

void SkyWeather::set_cloud_wind(const Vector2 &in_meters_per_second) {
	RETURN_IF(!in_meters_per_second.is_finite());
	if (values.cloud_wind.is_equal_approx(in_meters_per_second)) {
		return;
	}
	values.cloud_wind = in_meters_per_second;
	preset = PRESET_CUSTOM;
	emit_changed();
}

Vector2 SkyWeather::get_cloud_wind() const {
	return values.cloud_wind;
}

void SkyWeather::set_haze(real_t in_haze) {
	RETURN_IF(!Math::is_finite(in_haze));
	set_value(values.haze, MAX(in_haze, real_t(0)));
}

real_t SkyWeather::get_haze() const {
	return values.haze;
}

void SkyWeather::set_fog_density(real_t in_density) {
	RETURN_IF(!Math::is_finite(in_density));
	set_value(values.fog_density, MAX(in_density, real_t(0)));
}

real_t SkyWeather::get_fog_density() const {
	return values.fog_density;
}

void SkyWeather::set_overcast(real_t in_overcast) {
	RETURN_IF(!Math::is_finite(in_overcast));
	set_value(values.overcast, CLAMP(in_overcast, real_t(0), real_t(1)));
}

real_t SkyWeather::get_overcast() const {
	return values.overcast;
}

void SkyWeather::set_rain(real_t in_rain) {
	RETURN_IF(!Math::is_finite(in_rain));
	set_value(values.rain, CLAMP(in_rain, real_t(0), real_t(1)));
}

real_t SkyWeather::get_rain() const {
	return values.rain;
}

void SkyWeather::set_snow(real_t in_snow) {
	RETURN_IF(!Math::is_finite(in_snow));
	set_value(values.snow, CLAMP(in_snow, real_t(0), real_t(1)));
}

real_t SkyWeather::get_snow() const {
	return values.snow;
}

void SkyWeather::set_wetness(real_t in_wetness) {
	RETURN_IF(!Math::is_finite(in_wetness));
	set_value(values.wetness, CLAMP(in_wetness, real_t(0), real_t(1)));
}

real_t SkyWeather::get_wetness() const {
	return values.wetness;
}

void SkyWeather::set_snow_cover(real_t in_cover) {
	RETURN_IF(!Math::is_finite(in_cover));
	set_value(values.snow_cover, CLAMP(in_cover, real_t(0), real_t(1)));
}

real_t SkyWeather::get_snow_cover() const {
	return values.snow_cover;
}

void SkyWeather::set_lightning(real_t in_per_minute) {
	RETURN_IF(!Math::is_finite(in_per_minute));
	set_value(values.lightning, CLAMP(in_per_minute, real_t(0), real_t(60)));
}

real_t SkyWeather::get_lightning() const {
	return values.lightning;
}

const SkyWeatherValues &SkyWeather::get_values() const {
	return values;
}

void SkyWeather::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_preset", "preset"), &SkyWeather::set_preset);
	ClassRegistry::bind_method(D_METHOD("get_preset"), &SkyWeather::get_preset);
	ClassRegistry::bind_method(D_METHOD("set_cloud_coverage", "coverage"), &SkyWeather::set_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cloud_coverage"), &SkyWeather::get_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("set_cloud_density", "density"), &SkyWeather::set_cloud_density);
	ClassRegistry::bind_method(D_METHOD("get_cloud_density"), &SkyWeather::get_cloud_density);
	ClassRegistry::bind_method(D_METHOD("set_cloud_thickness", "meters"), &SkyWeather::set_cloud_thickness);
	ClassRegistry::bind_method(D_METHOD("get_cloud_thickness"), &SkyWeather::get_cloud_thickness);
	ClassRegistry::bind_method(D_METHOD("set_cirrus_coverage", "coverage"), &SkyWeather::set_cirrus_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cirrus_coverage"), &SkyWeather::get_cirrus_coverage);
	ClassRegistry::bind_method(D_METHOD("set_cloud_wind", "meters_per_second"), &SkyWeather::set_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("get_cloud_wind"), &SkyWeather::get_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("set_haze", "haze"), &SkyWeather::set_haze);
	ClassRegistry::bind_method(D_METHOD("get_haze"), &SkyWeather::get_haze);
	ClassRegistry::bind_method(D_METHOD("set_fog_density", "density"), &SkyWeather::set_fog_density);
	ClassRegistry::bind_method(D_METHOD("get_fog_density"), &SkyWeather::get_fog_density);
	ClassRegistry::bind_method(D_METHOD("set_overcast", "overcast"), &SkyWeather::set_overcast);
	ClassRegistry::bind_method(D_METHOD("get_overcast"), &SkyWeather::get_overcast);
	ClassRegistry::bind_method(D_METHOD("set_rain", "rain"), &SkyWeather::set_rain);
	ClassRegistry::bind_method(D_METHOD("get_rain"), &SkyWeather::get_rain);
	ClassRegistry::bind_method(D_METHOD("set_snow", "snow"), &SkyWeather::set_snow);
	ClassRegistry::bind_method(D_METHOD("get_snow"), &SkyWeather::get_snow);
	ClassRegistry::bind_method(D_METHOD("set_wetness", "wetness"), &SkyWeather::set_wetness);
	ClassRegistry::bind_method(D_METHOD("get_wetness"), &SkyWeather::get_wetness);
	ClassRegistry::bind_method(D_METHOD("set_snow_cover", "cover"), &SkyWeather::set_snow_cover);
	ClassRegistry::bind_method(D_METHOD("get_snow_cover"), &SkyWeather::get_snow_cover);
	ClassRegistry::bind_method(D_METHOD("set_lightning", "per_minute"), &SkyWeather::set_lightning);
	ClassRegistry::bind_method(D_METHOD("get_lightning"), &SkyWeather::get_lightning);

	// The preset comes first, so a loaded value is set after the preset that would fill it.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, "Custom,Clear,Fair,Partly Cloudy,Cloudy,Overcast,Hazy,Mist,Fog,Windy,Drizzle,Rain,Heavy Rain,Storm,Light Snow,Snow,Blizzard"), "set_preset", "get_preset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cloud_coverage", "get_cloud_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_density", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_cloud_density", "get_cloud_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_thickness", PROPERTY_HINT_RANGE, "100,6000,1,suffix:m"), "set_cloud_thickness", "get_cloud_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cirrus_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cirrus_coverage", "get_cirrus_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "cloud_wind", PROPERTY_HINT_NONE, "suffix:m/s"), "set_cloud_wind", "get_cloud_wind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "haze", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_haze", "get_haze");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fog_density", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "set_fog_density", "get_fog_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "overcast", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_overcast", "get_overcast");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rain", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rain", "get_rain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow", "get_snow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wetness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wetness", "get_wetness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow_cover", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow_cover", "get_snow_cover");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lightning", PROPERTY_HINT_RANGE, "0,60,0.1,suffix:/min"), "set_lightning", "get_lightning");

	// The editor undoes a preset with the values it filled, and a value with the
	// preset it cleared.
	for (const char *value : { "cloud_coverage", "cloud_density", "cloud_thickness", "cirrus_coverage", "cloud_wind", "haze", "fog_density", "overcast", "rain", "snow", "wetness", "snow_cover", "lightning" }) {
		ADD_LINKED_PROPERTY("preset", value);
		ADD_LINKED_PROPERTY(value, "preset");
	}

	BIND_ENUM_VALUE(PRESET_CUSTOM);
	BIND_ENUM_VALUE(PRESET_CLEAR);
	BIND_ENUM_VALUE(PRESET_FAIR);
	BIND_ENUM_VALUE(PRESET_PARTLY_CLOUDY);
	BIND_ENUM_VALUE(PRESET_CLOUDY);
	BIND_ENUM_VALUE(PRESET_OVERCAST);
	BIND_ENUM_VALUE(PRESET_HAZY);
	BIND_ENUM_VALUE(PRESET_MIST);
	BIND_ENUM_VALUE(PRESET_FOG);
	BIND_ENUM_VALUE(PRESET_WINDY);
	BIND_ENUM_VALUE(PRESET_DRIZZLE);
	BIND_ENUM_VALUE(PRESET_RAIN);
	BIND_ENUM_VALUE(PRESET_HEAVY_RAIN);
	BIND_ENUM_VALUE(PRESET_STORM);
	BIND_ENUM_VALUE(PRESET_LIGHT_SNOW);
	BIND_ENUM_VALUE(PRESET_SNOW);
	BIND_ENUM_VALUE(PRESET_BLIZZARD);
}
