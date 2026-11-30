/**************************************************************************/
/*  sky_cycle.h                                                           */

#pragma once

#include "sky_calendar.h"
#include "sky_ephemeris.h"

#include "scene/spatial/world_environment.h"

// A clock, a place on Earth and the sun and moon that follow from them.
// The clock is local time. `utc_offset` says how far local time is ahead of
// UTC, and the sun is found from UTC. The clock runs in a game, one day in
// `day_length` seconds, and stays where the inspector puts it in the editor.
// Directions are in the world frame. North is -Z until `north_offset` turns it.
// The sky is solved when the entity is made and when the time or the place
// changes, and at no other time.
// Properties save in the order the date is checked, so a day is checked
// against its own month.
class SkyCycle : public WorldEnvironment {
	ORBLIT_CLASS(SkyCycle, WorldEnvironment);

	SkyCalendar calendar{ 2024, 6, 21, 12.0 };
	SkyPlace place{ 45.0, 0.0 };
	double day_length = 600.0;
	double utc_offset = 0.0;
	double north_offset = 0.0;
	SkySolution solution;
	uint32_t solve_count = 0;

	void set_date(int p_year, int p_month, int p_day, double p_hours);
	void set_place(double p_latitude, double p_longitude);
	void solve();
	bool is_clock_running() const;
	void update_clock_processing();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	void set_year(int p_year);
	int get_year() const;
	void set_month(int p_month);
	int get_month() const;
	void set_day(int p_day);
	int get_day() const;
	void set_time_of_day(double p_hours);
	double get_time_of_day() const;

	void set_day_length(double p_seconds);
	double get_day_length() const;
	void set_utc_offset(double p_hours);
	double get_utc_offset() const;

	void set_latitude(double p_degrees);
	double get_latitude() const;
	void set_longitude(double p_degrees);
	double get_longitude() const;
	void set_north_offset(double p_degrees);
	double get_north_offset() const;

	// Moves the clock on by real seconds. Does nothing while `day_length` is 0.
	void advance_clock(double p_seconds);

	Vector3 get_sun_direction() const;
	Vector3 get_moon_direction() const;
	real_t get_moon_illumination() const;
	bool is_day() const;
	uint32_t get_solve_count() const;

	SkyCycle();
};
