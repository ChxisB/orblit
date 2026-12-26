/**************************************************************************/
/*  wind_3d.cpp                                                           */
/**************************************************************************/

#include "wind_3d.h"

#include "core/config/engine.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "scene/resources/world_wind.h"
#include "scene/stage/stage.h"

static const char *WIND_GROUP = "_wind_3d";

bool Wind3D::_is_blowing() const {
	return is_inside_stage() && get_stage()->get_first_entity_in_group(WIND_GROUP) == this;
}

void Wind3D::_publish() const {
	if (!_is_blowing()) {
		return;
	}
	WorldWind::State wind;
	wind.velocity = -get_global_basis().get_column(Vector3::AXIS_Z).normalized() * speed;
	wind.gustiness = gustiness;
	wind.gust_size = gust_size;
	wind.gust_offset = gust_offset;
	WorldWind::set_state(wind);
}

void Wind3D::_advance(double in_delta) {
	gust_offset = Math::fposmod(gust_offset + real_t(speed * in_delta), gust_size);
	_publish();
}

// The first Wind3D in the stage blows. Whoever that is now takes over at once, so the world is
// never left with a stale wind.
// shortcut: reordering nodes sends no signal here. A running game catches up next frame and the
// editor at the next enter or exit.
void Wind3D::_elect() const {
	Wind3D *first = Object::cast_to<Wind3D>(get_stage()->get_first_entity_in_group(WIND_GROUP));
	if (first) {
		first->_publish();
	} else {
		WorldWind::set_state(WorldWind::State());
	}
	get_stage()->call_group_flags(Stage::GROUP_CALL_DEFERRED, WIND_GROUP, "update_configuration_warnings");
}

void Wind3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			add_to_group(WIND_GROUP);
			_elect();
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			remove_from_group(WIND_GROUP);
			_elect();
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			_publish();
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			_advance(get_frame_delta());
		} break;
	}
}

void Wind3D::set_speed(real_t in_speed) {
	speed = MAX(in_speed, real_t(0));
	_publish();
}

real_t Wind3D::get_speed() const {
	return speed;
}

void Wind3D::set_gustiness(real_t in_gustiness) {
	gustiness = CLAMP(in_gustiness, real_t(0), real_t(1));
	_publish();
}

real_t Wind3D::get_gustiness() const {
	return gustiness;
}

void Wind3D::set_gust_size(real_t in_size) {
	gust_size = MAX(in_size, real_t(0.1));
	gust_offset = Math::fposmod(gust_offset, gust_size);
	_publish();
}

real_t Wind3D::get_gust_size() const {
	return gust_size;
}

Vector3 Wind3D::get_wind_at(const Vector3 &in_point) const {
	return WorldWind::velocity_at(in_point);
}

PackedStringArray Wind3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();
	if (is_inside_stage() && !_is_blowing()) {
		warnings.push_back(RTR("Only the first Wind3D in the scene blows. This one does nothing."));
	}
	return warnings;
}

void Wind3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_speed", "speed"), &Wind3D::set_speed);
	ClassRegistry::bind_method(D_METHOD("get_speed"), &Wind3D::get_speed);
	ClassRegistry::bind_method(D_METHOD("set_gustiness", "gustiness"), &Wind3D::set_gustiness);
	ClassRegistry::bind_method(D_METHOD("get_gustiness"), &Wind3D::get_gustiness);
	ClassRegistry::bind_method(D_METHOD("set_gust_size", "size"), &Wind3D::set_gust_size);
	ClassRegistry::bind_method(D_METHOD("get_gust_size"), &Wind3D::get_gust_size);
	ClassRegistry::bind_method(D_METHOD("get_wind_at", "point"), &Wind3D::get_wind_at);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater,suffix:m/s"), "set_speed", "get_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gustiness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_gustiness", "get_gustiness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gust_size", PROPERTY_HINT_RANGE, "1,100,0.1,or_greater,suffix:m"), "set_gust_size", "get_gust_size");
}

Wind3D::Wind3D() {
	set_notify_transform(true);
	// The editor shows the wind at rest, so the gusts only travel in a running game.
	set_internal_frame_enabled(!Engine::get_singleton()->is_editor_hint());
}
