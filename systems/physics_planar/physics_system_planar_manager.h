/**************************************************************************/
/*  physics_system_planar_manager.h                                           */

#pragma once

#include "core/object/object.h"

class PhysicsSystem2D;

class PhysicsSystem2DManager : public Object {
	ORBLIT_CLASS(PhysicsSystem2DManager, Object);

	static PhysicsSystem2DManager *singleton;

	struct ClassInfo {
		String name;
		Callable create_callback;

		ClassInfo() {}

		ClassInfo(String in_name_arg, Callable in_create_callback) :
				name(in_name_arg),
				create_callback(in_create_callback) {}

		ClassInfo(const ClassInfo &in_ci) :
				name(in_ci.name),
				create_callback(in_ci.create_callback) {}

		void operator=(const ClassInfo &in_ci) {
			name = in_ci.name;
			create_callback = in_ci.create_callback;
		}
	};

	Vector<ClassInfo> physics_2d_systems;
	int default_system_id = -1;
	int default_system_priority = -1;

	void on_systems_changed();

protected:
	static void register_members();

public:
	static const String setting_property_name;

	static PhysicsSystem2DManager *get_singleton();

	void register_system(const String &in_name_arg, const Callable &in_create_callback);
	void set_default_system(const String &in_name_arg, int in_priority = 0);
	int find_system_id(const String &in_name_arg);
	int get_systems_count();
	String get_system_name(int in_id_arg);
	PhysicsSystem2D *new_default_system();
	PhysicsSystem2D *new_system(const String &in_name_arg);

	static void initialize_system();
	static void finalize_system();

	static void initialize_system_manager();
	static void finalize_system_manager();
};
