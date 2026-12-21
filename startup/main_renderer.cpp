/**************************************************************************/
/*  main_renderer.cpp                                                     */

#include "startup/main_renderer.h"

#include "core/config/project_settings.h"
#include "systems/display/display_system.h"

namespace {

// The renderers this build was compiled with, and the one a handheld picks.
struct BuiltRenderers {
	String names;
	String handheld_default;
};

BuiltRenderers renderers_in_this_build() {
	BuiltRenderers built;
	// The rendering device backends come first, and GL compatibility after them.
#ifdef RD_ENABLED
#ifdef FORWARD_RD_ENABLED
	built.names = "forward_plus";
#endif
#ifdef MOBILE_RD_ENABLED
	built.names += built.names.is_empty() ? "mobile" : ",mobile";
	built.handheld_default = "mobile";
#endif
#endif
#ifdef GLES3_ENABLED
	built.names += built.names.is_empty() ? "gl_compatibility" : ",gl_compatibility";
	if (built.handheld_default.is_empty()) {
		built.handheld_default = "gl_compatibility";
	}
#endif
	return built;
}

Vector<String> drivers_for_method(const String &in_method) {
	Vector<String> drivers;
#ifdef RD_ENABLED
	if (in_method == "forward_plus" || in_method == "mobile") {
#ifdef VULKAN_ENABLED
		drivers.push_back("vulkan");
#endif
#ifdef D3D12_ENABLED
		drivers.push_back("d3d12");
#endif
#ifdef METAL_ENABLED
		drivers.push_back("metal");
#endif
#ifdef WEBGPU_ENABLED
		drivers.push_back("webgpu");
#endif
	}
#endif
#ifdef GLES3_ENABLED
	if (in_method == "gl_compatibility") {
		drivers.push_back("opengl3");
		drivers.push_back("opengl3_angle");
		drivers.push_back("opengl3_es");
	}
#endif
	if (in_method == "dummy") {
		drivers.push_back("dummy");
	}
	return drivers;
}

// The drivers every display system offers, without repeats. One driver can run under several display systems.
Vector<String> all_rendering_drivers() {
	Vector<String> drivers;
	for (int i = 0; i < DisplaySystem::get_create_function_count(); i++) {
		for (const String &driver : DisplaySystem::get_create_function_rendering_drivers(i)) {
			if (!drivers.has(driver)) {
				drivers.push_back(driver);
			}
		}
	}
	return drivers;
}

// Which drivers exist depends on the display system picked later, so any display system's driver will do here.
bool is_driver_offered(const String &in_driver) {
	return all_rendering_drivers().has(in_driver);
}

// The method to use when the command line names a driver and no method.
String method_for_driver(const String &in_driver) {
	if (in_driver == "dummy") {
		return "dummy";
	}
	if (in_driver == "opengl3" || in_driver == "opengl3_angle" || in_driver == "opengl3_es") {
		return "gl_compatibility";
	}
	// The project's own choice stands when this driver can run it.
	if (ProjectSettings::get_singleton()->has_setting("rendering/renderer/rendering_method")) {
		const String project_method = GET_PROJECT_SETTING("rendering/renderer/rendering_method");
		if (project_method == "forward_plus" || project_method == "mobile") {
			return project_method;
		}
	}
	return "forward_plus";
}

Error refuse(const String &in_message) {
	OS::get_singleton()->print("%s", in_message.utf8().get_data());
	return ERR_INVALID_PARAMETER;
}

Error check_method(const String &in_method, const String &in_built_names) {
	if (in_method.is_empty() || in_method == "forward_plus" || in_method == "mobile" || in_method == "gl_compatibility" || in_method == "dummy") {
		return OK;
	}
	Vector<String> choices = in_built_names.split(",");
	choices.push_back("dummy");
	return refuse("Unknown rendering method '" + in_method + "', aborting.\nValid options are " + describe_valid_choices(choices) + ".\n");
}

// Checks a driver from the command line and fills in the method when the command line gave none.
Error check_driver(StartupOptions &io_options) {
	const String &driver = io_options.rendering_driver;
	if (!is_driver_offered(driver)) {
		return refuse("Unknown rendering driver '" + driver + "', aborting.\nValid options are " + describe_valid_choices(all_rendering_drivers()) + ".\n");
	}
	if (io_options.rendering_method.is_empty()) {
		io_options.rendering_method = method_for_driver(driver);
	}

	const String &method = io_options.rendering_method;
	const Vector<String> drivers = drivers_for_method(method);
	if (drivers.is_empty()) {
		return refuse("Unknown renderer name '" + method + "', aborting.\n");
	}
	if (drivers.has(driver)) {
		return OK;
	}
	String message = "Invalid renderer/driver combination '" + method + "' and '" + driver + "', aborting. " + method + " only supports the following drivers ";
	for (const String &supported : drivers) {
		message += "'" + supported + "', ";
	}
	return refuse(message + ".\n");
}

void declare_renderer_settings(const String &in_names, const String &in_handheld_default) {
	const String desktop_default = in_names.get_slicec(',', 0);
	DEFINE_PROJECT_SETTING_RESTART_BASIC(PropertyInfo(Variant::STRING, "rendering/renderer/rendering_method", PROPERTY_HINT_ENUM, in_names), desktop_default);
	DEFINE_PROJECT_SETTING_RESTART_BASIC("rendering/renderer/rendering_method.mobile", in_handheld_default);
	// A mobile renderer needs a template built with WebGPU, so the web default is GL compatibility.
	DEFINE_PROJECT_SETTING_RESTART_BASIC(PropertyInfo(Variant::STRING, "rendering/renderer/rendering_method.web", PROPERTY_HINT_ENUM, "gl_compatibility,mobile"), "gl_compatibility");
}

// What the project settings say, for what the command line left open.
void fill_from_project_settings(StartupOptions &io_options) {
	if (io_options.rendering_method.is_empty()) {
		io_options.rendering_method = GET_PROJECT_SETTING("rendering/renderer/rendering_method");
		io_options.rendering_method_source = OS::RenderingSource::RENDERING_SOURCE_PROJECT_SETTING;
	}
	if (!io_options.rendering_driver.is_empty()) {
		return;
	}
	if (io_options.rendering_method == "dummy") {
		io_options.rendering_driver = "dummy";
		return;
	}
	io_options.rendering_driver_source = OS::RenderingSource::RENDERING_SOURCE_PROJECT_SETTING;
	const bool uses_gl = io_options.rendering_method == "gl_compatibility";
	io_options.rendering_driver = GET_PROJECT_SETTING(uses_gl ? "rendering/gl_compatibility/driver" : "rendering/rendering_device/driver");
}

} // namespace

Error select_renderer(StartupOptions &io_options) {
	BuiltRenderers built = renderers_in_this_build();
#ifdef GLES3_ENABLED
	// The project manager is light, so it asks for GL compatibility.
	if (io_options.rendering_driver.is_empty() && io_options.rendering_method.is_empty() && io_options.project_manager) {
		io_options.rendering_driver = "opengl3";
		io_options.rendering_method = "gl_compatibility";
		built.handheld_default = "gl_compatibility";
	}
#endif

	Error err = check_method(io_options.rendering_method, built.names);
	if (err != OK) {
		return err;
	}
	if (built.names.is_empty()) {
		built.names = "dummy";
	}
	if (!io_options.rendering_driver.is_empty()) {
		err = check_driver(io_options);
		if (err != OK) {
			return err;
		}
	}

	declare_renderer_settings(built.names, built.handheld_default);
	fill_from_project_settings(io_options);
	io_options.rendering_driver = io_options.rendering_driver.to_lower();

	if (io_options.rendering_driver_source == OS::RenderingSource::RENDERING_SOURCE_PROJECT_SETTING && !is_driver_offered(io_options.rendering_driver)) {
		// Without this check a driver this build lacks leaves the renderer with no create function.
		return refuse("The rendering driver '" + io_options.rendering_driver + "' set in the project settings is not available in this build, aborting. Change the setting or pass --rendering-driver.\n");
	}

	OS::get_singleton()->set_current_rendering_driver_name(io_options.rendering_driver, io_options.rendering_driver_source);
	OS::get_singleton()->set_current_rendering_method(io_options.rendering_method, io_options.rendering_method_source);
	return OK;
}
