/**************************************************************************/
/*  fastnoise_lite.cpp                                                    */

#include "fastnoise_lite.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

_FastNoiseLite::FractalType FastNoiseLite::_convert_domain_warp_fractal_type_enum(DomainWarpFractalType in_domain_warp_fractal_type) {
	_FastNoiseLite::FractalType type;
	switch (in_domain_warp_fractal_type) {
		case DOMAIN_WARP_FRACTAL_NONE:
			type = _FastNoiseLite::FractalType_None;
			break;
		case DOMAIN_WARP_FRACTAL_PROGRESSIVE:
			type = _FastNoiseLite::FractalType_DomainWarpProgressive;
			break;
		case DOMAIN_WARP_FRACTAL_INDEPENDENT:
			type = _FastNoiseLite::FractalType_DomainWarpIndependent;
			break;
		default:
			type = _FastNoiseLite::FractalType_None;
	}
	return type;
}

FastNoiseLite::FastNoiseLite() {
	_noise.SetNoiseType((_FastNoiseLite::NoiseType)noise_type);
	_noise.SetSeed(seed);
	_noise.SetFrequency(frequency);

	_noise.SetFractalType((_FastNoiseLite::FractalType)fractal_type);
	_noise.SetFractalOctaves(fractal_octaves);
	_noise.SetFractalLacunarity(fractal_lacunarity);
	_noise.SetFractalGain(fractal_gain);
	_noise.SetFractalWeightedStrength(fractal_weighted_strength);
	_noise.SetFractalPingPongStrength(fractal_ping_pong_strength);

	_noise.SetCellularDistanceFunction((_FastNoiseLite::CellularDistanceFunction)cellular_distance_function);
	_noise.SetCellularReturnType((_FastNoiseLite::CellularReturnType)cellular_return_type);
	_noise.SetCellularJitter(cellular_jitter);

	_domain_warp_noise.SetDomainWarpType((_FastNoiseLite::DomainWarpType)domain_warp_type);
	_domain_warp_noise.SetSeed(seed);
	_domain_warp_noise.SetDomainWarpAmp(domain_warp_amplitude);
	_domain_warp_noise.SetFrequency(domain_warp_frequency);
	_domain_warp_noise.SetFractalType(_convert_domain_warp_fractal_type_enum(domain_warp_fractal_type));
	_domain_warp_noise.SetFractalOctaves(domain_warp_fractal_octaves);
	_domain_warp_noise.SetFractalLacunarity(domain_warp_fractal_lacunarity);
	_domain_warp_noise.SetFractalGain(domain_warp_fractal_gain);
}

FastNoiseLite::~FastNoiseLite() {
}

// General settings.

void FastNoiseLite::set_noise_type(NoiseType in_noise_type) {
	noise_type = in_noise_type;
	_noise.SetNoiseType((_FastNoiseLite::NoiseType)in_noise_type);
	emit_changed();
	notify_property_list_changed();
}

FastNoiseLite::NoiseType FastNoiseLite::get_noise_type() const {
	return noise_type;
}

void FastNoiseLite::set_seed(int in_seed) {
	seed = in_seed;
	_noise.SetSeed(in_seed);
	_domain_warp_noise.SetSeed(in_seed);
	emit_changed();
}

int FastNoiseLite::get_seed() const {
	return seed;
}

void FastNoiseLite::set_frequency(real_t in_freq) {
	frequency = in_freq;
	_noise.SetFrequency(in_freq);
	emit_changed();
}

real_t FastNoiseLite::get_frequency() const {
	return frequency;
}

void FastNoiseLite::set_offset(Vector3 in_offset_arg) {
	offset = in_offset_arg;
	emit_changed();
}

Vector3 FastNoiseLite::get_offset() const {
	return offset;
}

// Fractal.

void FastNoiseLite::set_fractal_type(FractalType in_type_arg) {
	fractal_type = in_type_arg;
	_noise.SetFractalType((_FastNoiseLite::FractalType)in_type_arg);
	emit_changed();
	notify_property_list_changed();
}

FastNoiseLite::FractalType FastNoiseLite::get_fractal_type() const {
	return fractal_type;
}

void FastNoiseLite::set_fractal_octaves(int in_octaves) {
	fractal_octaves = in_octaves;
	_noise.SetFractalOctaves(in_octaves);
	emit_changed();
}

int FastNoiseLite::get_fractal_octaves() const {
	return fractal_octaves;
}

void FastNoiseLite::set_fractal_lacunarity(real_t in_lacunarity) {
	fractal_lacunarity = in_lacunarity;
	_noise.SetFractalLacunarity(in_lacunarity);
	emit_changed();
}

real_t FastNoiseLite::get_fractal_lacunarity() const {
	return fractal_lacunarity;
}

void FastNoiseLite::set_fractal_gain(real_t in_gain) {
	fractal_gain = in_gain;
	_noise.SetFractalGain(in_gain);
	emit_changed();
}

real_t FastNoiseLite::get_fractal_gain() const {
	return fractal_gain;
}

void FastNoiseLite::set_fractal_weighted_strength(real_t in_weighted_strength) {
	fractal_weighted_strength = in_weighted_strength;
	_noise.SetFractalWeightedStrength(in_weighted_strength);
	emit_changed();
}
real_t FastNoiseLite::get_fractal_weighted_strength() const {
	return fractal_weighted_strength;
}

void FastNoiseLite::set_fractal_ping_pong_strength(real_t in_ping_pong_strength) {
	fractal_ping_pong_strength = in_ping_pong_strength;
	_noise.SetFractalPingPongStrength(in_ping_pong_strength);
	emit_changed();
}
real_t FastNoiseLite::get_fractal_ping_pong_strength() const {
	return fractal_ping_pong_strength;
}

// Cellular.

void FastNoiseLite::set_cellular_distance_function(CellularDistanceFunction in_func_arg) {
	cellular_distance_function = in_func_arg;
	_noise.SetCellularDistanceFunction((_FastNoiseLite::CellularDistanceFunction)in_func_arg);
	emit_changed();
}

FastNoiseLite::CellularDistanceFunction FastNoiseLite::get_cellular_distance_function() const {
	return cellular_distance_function;
}

void FastNoiseLite::set_cellular_jitter(real_t in_jitter) {
	cellular_jitter = in_jitter;
	_noise.SetCellularJitter(in_jitter);
	emit_changed();
}

real_t FastNoiseLite::get_cellular_jitter() const {
	return cellular_jitter;
}

void FastNoiseLite::set_cellular_return_type(CellularReturnType in_ret) {
	cellular_return_type = in_ret;
	_noise.SetCellularReturnType((_FastNoiseLite::CellularReturnType)in_ret);
	emit_changed();
}

FastNoiseLite::CellularReturnType FastNoiseLite::get_cellular_return_type() const {
	return cellular_return_type;
}

// Domain warp specific.

void FastNoiseLite::set_domain_warp_enabled(bool in_enabled) {
	if (domain_warp_enabled != in_enabled) {
		domain_warp_enabled = in_enabled;
		emit_changed();
		notify_property_list_changed();
	}
}

bool FastNoiseLite::is_domain_warp_enabled() const {
	return domain_warp_enabled;
}

void FastNoiseLite::set_domain_warp_type(DomainWarpType in_domain_warp_type) {
	domain_warp_type = in_domain_warp_type;
	_domain_warp_noise.SetDomainWarpType((_FastNoiseLite::DomainWarpType)in_domain_warp_type);
	emit_changed();
}

FastNoiseLite::DomainWarpType FastNoiseLite::get_domain_warp_type() const {
	return domain_warp_type;
}

void FastNoiseLite::set_domain_warp_amplitude(real_t in_amplitude) {
	domain_warp_amplitude = in_amplitude;
	_domain_warp_noise.SetDomainWarpAmp(in_amplitude);
	emit_changed();
}
real_t FastNoiseLite::get_domain_warp_amplitude() const {
	return domain_warp_amplitude;
}

void FastNoiseLite::set_domain_warp_frequency(real_t in_frequency) {
	domain_warp_frequency = in_frequency;
	_domain_warp_noise.SetFrequency(in_frequency);
	emit_changed();
}

real_t FastNoiseLite::get_domain_warp_frequency() const {
	return domain_warp_frequency;
}

void FastNoiseLite::set_domain_warp_fractal_type(DomainWarpFractalType in_domain_warp_fractal_type) {
	domain_warp_fractal_type = in_domain_warp_fractal_type;

	_domain_warp_noise.SetFractalType(_convert_domain_warp_fractal_type_enum(in_domain_warp_fractal_type));
	emit_changed();
}

FastNoiseLite::DomainWarpFractalType FastNoiseLite::get_domain_warp_fractal_type() const {
	return domain_warp_fractal_type;
}

void FastNoiseLite::set_domain_warp_fractal_octaves(int in_octaves) {
	domain_warp_fractal_octaves = in_octaves;
	_domain_warp_noise.SetFractalOctaves(in_octaves);
	emit_changed();
}

int FastNoiseLite::get_domain_warp_fractal_octaves() const {
	return domain_warp_fractal_octaves;
}

void FastNoiseLite::set_domain_warp_fractal_lacunarity(real_t in_lacunarity) {
	domain_warp_fractal_lacunarity = in_lacunarity;
	_domain_warp_noise.SetFractalLacunarity(in_lacunarity);
	emit_changed();
}

real_t FastNoiseLite::get_domain_warp_fractal_lacunarity() const {
	return domain_warp_fractal_lacunarity;
}

void FastNoiseLite::set_domain_warp_fractal_gain(real_t in_gain) {
	domain_warp_fractal_gain = in_gain;
	_domain_warp_noise.SetFractalGain(in_gain);
	emit_changed();
}

real_t FastNoiseLite::get_domain_warp_fractal_gain() const {
	return domain_warp_fractal_gain;
}

// Noise interface functions.

real_t FastNoiseLite::get_noise_1d(real_t in_x_arg) const {
	in_x_arg += offset.x;
	if (domain_warp_enabled) {
		// Needed since DomainWarp expects a reference.
		real_t y_dummy = 0;
		_domain_warp_noise.DomainWarp(in_x_arg, y_dummy);
	}
	return get_noise_2d(in_x_arg, 0.0);
}

real_t FastNoiseLite::get_noise_2dv(Vector2 in_v_arg) const {
	return get_noise_2d(in_v_arg.x, in_v_arg.y);
}

real_t FastNoiseLite::get_noise_2d(real_t in_x_arg, real_t in_y_arg) const {
	in_x_arg += offset.x;
	in_y_arg += offset.y;
	if (domain_warp_enabled) {
		_domain_warp_noise.DomainWarp(in_x_arg, in_y_arg);
	}
	return _noise.GetNoise(in_x_arg, in_y_arg);
}

real_t FastNoiseLite::get_noise_3dv(Vector3 in_v_arg) const {
	return get_noise_3d(in_v_arg.x, in_v_arg.y, in_v_arg.z);
}

real_t FastNoiseLite::get_noise_3d(real_t in_x_arg, real_t in_y_arg, real_t in_z) const {
	in_x_arg += offset.x;
	in_y_arg += offset.y;
	in_z += offset.z;
	if (domain_warp_enabled) {
		_domain_warp_noise.DomainWarp(in_x_arg, in_y_arg, in_z);
	}
	return _noise.GetNoise(in_x_arg, in_y_arg, in_z);
}

void FastNoiseLite::_changed() {
	emit_changed();
}

void FastNoiseLite::register_members() {
	// General settings.

	ClassRegistry::bind_method(D_METHOD("set_noise_type", "type"), &FastNoiseLite::set_noise_type);
	ClassRegistry::bind_method(D_METHOD("get_noise_type"), &FastNoiseLite::get_noise_type);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &FastNoiseLite::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &FastNoiseLite::get_seed);

	ClassRegistry::bind_method(D_METHOD("set_frequency", "freq"), &FastNoiseLite::set_frequency);
	ClassRegistry::bind_method(D_METHOD("get_frequency"), &FastNoiseLite::get_frequency);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &FastNoiseLite::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &FastNoiseLite::get_offset);

	// Fractal.

	ClassRegistry::bind_method(D_METHOD("set_fractal_type", "type"), &FastNoiseLite::set_fractal_type);
	ClassRegistry::bind_method(D_METHOD("get_fractal_type"), &FastNoiseLite::get_fractal_type);

	ClassRegistry::bind_method(D_METHOD("set_fractal_octaves", "octave_count"), &FastNoiseLite::set_fractal_octaves);
	ClassRegistry::bind_method(D_METHOD("get_fractal_octaves"), &FastNoiseLite::get_fractal_octaves);

	ClassRegistry::bind_method(D_METHOD("set_fractal_lacunarity", "lacunarity"), &FastNoiseLite::set_fractal_lacunarity);
	ClassRegistry::bind_method(D_METHOD("get_fractal_lacunarity"), &FastNoiseLite::get_fractal_lacunarity);

	ClassRegistry::bind_method(D_METHOD("set_fractal_gain", "gain"), &FastNoiseLite::set_fractal_gain);
	ClassRegistry::bind_method(D_METHOD("get_fractal_gain"), &FastNoiseLite::get_fractal_gain);

	ClassRegistry::bind_method(D_METHOD("set_fractal_weighted_strength", "weighted_strength"), &FastNoiseLite::set_fractal_weighted_strength);
	ClassRegistry::bind_method(D_METHOD("get_fractal_weighted_strength"), &FastNoiseLite::get_fractal_weighted_strength);

	ClassRegistry::bind_method(D_METHOD("set_fractal_ping_pong_strength", "ping_pong_strength"), &FastNoiseLite::set_fractal_ping_pong_strength);
	ClassRegistry::bind_method(D_METHOD("get_fractal_ping_pong_strength"), &FastNoiseLite::get_fractal_ping_pong_strength);

	// Cellular.

	ClassRegistry::bind_method(D_METHOD("set_cellular_distance_function", "func"), &FastNoiseLite::set_cellular_distance_function);
	ClassRegistry::bind_method(D_METHOD("get_cellular_distance_function"), &FastNoiseLite::get_cellular_distance_function);

	ClassRegistry::bind_method(D_METHOD("set_cellular_jitter", "jitter"), &FastNoiseLite::set_cellular_jitter);
	ClassRegistry::bind_method(D_METHOD("get_cellular_jitter"), &FastNoiseLite::get_cellular_jitter);

	ClassRegistry::bind_method(D_METHOD("set_cellular_return_type", "ret"), &FastNoiseLite::set_cellular_return_type);
	ClassRegistry::bind_method(D_METHOD("get_cellular_return_type"), &FastNoiseLite::get_cellular_return_type);

	// Domain warp.

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_enabled", "domain_warp_enabled"), &FastNoiseLite::set_domain_warp_enabled);
	ClassRegistry::bind_method(D_METHOD("is_domain_warp_enabled"), &FastNoiseLite::is_domain_warp_enabled);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_type", "domain_warp_type"), &FastNoiseLite::set_domain_warp_type);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_type"), &FastNoiseLite::get_domain_warp_type);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_amplitude", "domain_warp_amplitude"), &FastNoiseLite::set_domain_warp_amplitude);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_amplitude"), &FastNoiseLite::get_domain_warp_amplitude);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_frequency", "domain_warp_frequency"), &FastNoiseLite::set_domain_warp_frequency);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_frequency"), &FastNoiseLite::get_domain_warp_frequency);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_fractal_type", "domain_warp_fractal_type"), &FastNoiseLite::set_domain_warp_fractal_type);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_fractal_type"), &FastNoiseLite::get_domain_warp_fractal_type);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_fractal_octaves", "domain_warp_octave_count"), &FastNoiseLite::set_domain_warp_fractal_octaves);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_fractal_octaves"), &FastNoiseLite::get_domain_warp_fractal_octaves);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_fractal_lacunarity", "domain_warp_lacunarity"), &FastNoiseLite::set_domain_warp_fractal_lacunarity);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_fractal_lacunarity"), &FastNoiseLite::get_domain_warp_fractal_lacunarity);

	ClassRegistry::bind_method(D_METHOD("set_domain_warp_fractal_gain", "domain_warp_gain"), &FastNoiseLite::set_domain_warp_fractal_gain);
	ClassRegistry::bind_method(D_METHOD("get_domain_warp_fractal_gain"), &FastNoiseLite::get_domain_warp_fractal_gain);

	ClassRegistry::bind_method(D_METHOD("_changed"), &FastNoiseLite::_changed);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "noise_type", PROPERTY_HINT_ENUM, "Simplex,Simplex Smooth,Cellular,Perlin,Value Cubic,Value"), "set_noise_type", "get_noise_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "frequency", PROPERTY_HINT_RANGE, ".0001,1,.0001,exp"), "set_frequency", "get_frequency");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "offset", PROPERTY_HINT_RANGE, "-1000,1000,0.01,or_less,or_greater"), "set_offset", "get_offset");

	ADD_GROUP("Fractal", "fractal_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fractal_type", PROPERTY_HINT_ENUM, "None,FBM,Ridged,Ping-Pong"), "set_fractal_type", "get_fractal_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fractal_octaves", PROPERTY_HINT_RANGE, "1,10,1"), "set_fractal_octaves", "get_fractal_octaves");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fractal_lacunarity"), "set_fractal_lacunarity", "get_fractal_lacunarity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fractal_gain"), "set_fractal_gain", "get_fractal_gain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fractal_weighted_strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_fractal_weighted_strength", "get_fractal_weighted_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fractal_ping_pong_strength"), "set_fractal_ping_pong_strength", "get_fractal_ping_pong_strength");

	ADD_GROUP("Cellular", "cellular_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cellular_distance_function", PROPERTY_HINT_ENUM, "Euclidean,Euclidean Squared,Manhattan,Hybrid"), "set_cellular_distance_function", "get_cellular_distance_function");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cellular_jitter"), "set_cellular_jitter", "get_cellular_jitter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cellular_return_type", PROPERTY_HINT_ENUM, "Cell Value,Distance,Distance2,Distance2Add,Distance2Sub,Distance2Mul,Distance2Div"), "set_cellular_return_type", "get_cellular_return_type");

	ADD_GROUP("Domain Warp", "domain_warp_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "domain_warp_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_domain_warp_enabled", "is_domain_warp_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "domain_warp_type", PROPERTY_HINT_ENUM, "Simplex,Simplex Reduced,Basic Grid"), "set_domain_warp_type", "get_domain_warp_type");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "domain_warp_amplitude"), "set_domain_warp_amplitude", "get_domain_warp_amplitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "domain_warp_frequency"), "set_domain_warp_frequency", "get_domain_warp_frequency");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "domain_warp_fractal_type", PROPERTY_HINT_ENUM, "None,Progressive,Independent"), "set_domain_warp_fractal_type", "get_domain_warp_fractal_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "domain_warp_fractal_octaves", PROPERTY_HINT_RANGE, "1,10,1"), "set_domain_warp_fractal_octaves", "get_domain_warp_fractal_octaves");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "domain_warp_fractal_lacunarity"), "set_domain_warp_fractal_lacunarity", "get_domain_warp_fractal_lacunarity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "domain_warp_fractal_gain"), "set_domain_warp_fractal_gain", "get_domain_warp_fractal_gain");

	BIND_ENUM_VALUE(TYPE_VALUE);
	BIND_ENUM_VALUE(TYPE_VALUE_CUBIC);
	BIND_ENUM_VALUE(TYPE_PERLIN);
	BIND_ENUM_VALUE(TYPE_CELLULAR);
	BIND_ENUM_VALUE(TYPE_SIMPLEX);
	BIND_ENUM_VALUE(TYPE_SIMPLEX_SMOOTH);

	BIND_ENUM_VALUE(FRACTAL_NONE);
	BIND_ENUM_VALUE(FRACTAL_FBM);
	BIND_ENUM_VALUE(FRACTAL_RIDGED);
	BIND_ENUM_VALUE(FRACTAL_PING_PONG);

	BIND_ENUM_VALUE(DISTANCE_EUCLIDEAN);
	BIND_ENUM_VALUE(DISTANCE_EUCLIDEAN_SQUARED);
	BIND_ENUM_VALUE(DISTANCE_MANHATTAN);
	BIND_ENUM_VALUE(DISTANCE_HYBRID);

	BIND_ENUM_VALUE(RETURN_CELL_VALUE);
	BIND_ENUM_VALUE(RETURN_DISTANCE);
	BIND_ENUM_VALUE(RETURN_DISTANCE2);
	BIND_ENUM_VALUE(RETURN_DISTANCE2_ADD);
	BIND_ENUM_VALUE(RETURN_DISTANCE2_SUB);
	BIND_ENUM_VALUE(RETURN_DISTANCE2_MUL);
	BIND_ENUM_VALUE(RETURN_DISTANCE2_DIV);

	BIND_ENUM_VALUE(DOMAIN_WARP_SIMPLEX);
	BIND_ENUM_VALUE(DOMAIN_WARP_SIMPLEX_REDUCED);
	BIND_ENUM_VALUE(DOMAIN_WARP_BASIC_GRID);

	BIND_ENUM_VALUE(DOMAIN_WARP_FRACTAL_NONE);
	BIND_ENUM_VALUE(DOMAIN_WARP_FRACTAL_PROGRESSIVE);
	BIND_ENUM_VALUE(DOMAIN_WARP_FRACTAL_INDEPENDENT);
}

void FastNoiseLite::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name.begins_with("cellular")) {
		if (get_noise_type() != TYPE_CELLULAR) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
		return;
	}

	if (in_property.name != "fractal_type" && in_property.name.begins_with("fractal")) {
		if (get_fractal_type() == FRACTAL_NONE) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
		return;
	}

	if (in_property.name == "fractal_ping_pong_strength") {
		if (get_fractal_type() != FRACTAL_PING_PONG) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
		return;
	}
}
