/**************************************************************************/
/*  systems_debugger.cpp                                                  */

#include "systems_debugger.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/engine_profiler.h"
#include "core/io/resource_loader.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

#define CHECK_SIZE(arr, expected, what) RETURN_VALUE_IF_MSG((uint32_t)arr.size() < (uint32_t)(expected), false, String("Malformed ") + what + " message from script debugger, message too short. Expected size: " + itos(expected) + ", actual size: " + itos(arr.size()))
#define CHECK_END(arr, expected, what) RETURN_VALUE_IF_MSG((uint32_t)arr.size() > (uint32_t)expected, false, String("Malformed ") + what + " message from script debugger, message too long. Expected size: " + itos(expected) + ", actual size: " + itos(arr.size()))

Array SystemsDebugger::ResourceUsage::serialize() {
	infos.sort();

	Array arr = { infos.size() * 4 };
	for (const ResourceInfo &E : infos) {
		arr.push_back(E.path);
		arr.push_back(E.format);
		arr.push_back(E.type);
		arr.push_back(E.vram);
	}
	return arr;
}

bool SystemsDebugger::ResourceUsage::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 1, "ResourceUsage");
	uint32_t size = in_arr[0];
	RETURN_VALUE_IF(size % 4, false);
	CHECK_SIZE(in_arr, 1 + size, "ResourceUsage");
	uint32_t idx = 1;
	while (idx < 1 + size) {
		ResourceInfo info;
		info.path = in_arr[idx];
		info.format = in_arr[idx + 1];
		info.type = in_arr[idx + 2];
		info.vram = in_arr[idx + 3];
		infos.push_back(info);
		idx += 4;
	}
	CHECK_END(in_arr, idx, "ResourceUsage");
	return true;
}

Array SystemsDebugger::ScriptFunctionSignature::serialize() {
	return Array{ name, id };
}

bool SystemsDebugger::ScriptFunctionSignature::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 2, "ScriptFunctionSignature");
	name = in_arr[0];
	id = in_arr[1];
	CHECK_END(in_arr, 2, "ScriptFunctionSignature");
	return true;
}

Array SystemsDebugger::SystemsProfilerFrame::serialize() {
	Array arr = { frame_number, frame_time, process_time, physics_time, physics_frame_time, script_time };

	arr.push_back(servers.size());
	for (const ServerInfo &s : servers) {
		arr.push_back(s.name);
		arr.push_back(s.functions.size() * 2);
		for (const ServerFunctionInfo &f : s.functions) {
			arr.push_back(f.name);
			arr.push_back(f.time);
		}
	}

	arr.push_back(script_functions.size() * 5);
	for (int i = 0; i < script_functions.size(); i++) {
		arr.push_back(script_functions[i].sig_id);
		arr.push_back(script_functions[i].call_count);
		arr.push_back(script_functions[i].self_time);
		arr.push_back(script_functions[i].total_time);
		arr.push_back(script_functions[i].internal_time);
	}
	return arr;
}

bool SystemsDebugger::SystemsProfilerFrame::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 7, "SystemsProfilerFrame");
	frame_number = in_arr[0];
	frame_time = in_arr[1];
	process_time = in_arr[2];
	physics_time = in_arr[3];
	physics_frame_time = in_arr[4];
	script_time = in_arr[5];
	int systems_size = in_arr[6];
	int idx = 7;
	while (systems_size) {
		CHECK_SIZE(in_arr, idx + 2, "SystemsProfilerFrame");
		systems_size--;
		ServerInfo si;
		si.name = in_arr[idx];
		int sub_data_size = in_arr[idx + 1];
		idx += 2;
		CHECK_SIZE(in_arr, idx + sub_data_size, "SystemsProfilerFrame");
		for (int j = 0; j < sub_data_size / 2; j++) {
			ServerFunctionInfo sf;
			sf.name = in_arr[idx];
			sf.time = in_arr[idx + 1];
			idx += 2;
			si.functions.push_back(sf);
		}
		servers.push_back(si);
	}
	CHECK_SIZE(in_arr, idx + 1, "SystemsProfilerFrame");
	int func_size = in_arr[idx];
	idx += 1;
	CHECK_SIZE(in_arr, idx + func_size, "SystemsProfilerFrame");
	for (int i = 0; i < func_size / 5; i++) {
		ScriptFunctionInfo fi;
		fi.sig_id = in_arr[idx];
		fi.call_count = in_arr[idx + 1];
		fi.self_time = in_arr[idx + 2];
		fi.total_time = in_arr[idx + 3];
		fi.internal_time = in_arr[idx + 4];
		script_functions.push_back(fi);
		idx += 5;
	}
	CHECK_END(in_arr, idx, "SystemsProfilerFrame");
	return true;
}

Array SystemsDebugger::VisualProfilerFrame::serialize() {
	Array arr = { frame_number, areas.size() * 3 };
	for (int i = 0; i < areas.size(); i++) {
		arr.push_back(areas[i].name);
		arr.push_back(areas[i].cpu_msec);
		arr.push_back(areas[i].gpu_msec);
	}
	return arr;
}

bool SystemsDebugger::VisualProfilerFrame::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 2, "VisualProfilerFrame");
	frame_number = in_arr[0];
	int size = in_arr[1];
	CHECK_SIZE(in_arr, size, "VisualProfilerFrame");
	int idx = 2;
	areas.resize(size / 3);
	RenderingSystemTypes::FrameProfileArea *w = areas.ptrw();
	for (int i = 0; i < size / 3; i++) {
		w[i].name = in_arr[idx];
		w[i].cpu_msec = in_arr[idx + 1];
		w[i].gpu_msec = in_arr[idx + 2];
		idx += 3;
	}
	CHECK_END(in_arr, idx, "VisualProfilerFrame");
	return true;
}
class SystemsDebugger::ScriptsProfiler : public EngineProfiler {
	typedef SystemsDebugger::ScriptFunctionSignature FunctionSignature;
	typedef SystemsDebugger::ScriptFunctionInfo FunctionInfo;
	struct ProfileInfoSort {
		bool operator()(ScriptLanguage::ProfilingInfo *A, ScriptLanguage::ProfilingInfo *B) const {
			return A->total_time > B->total_time;
		}
	};
	Vector<ScriptLanguage::ProfilingInfo> info;
	Vector<ScriptLanguage::ProfilingInfo *> ptrs;
	HashMap<StringName, int> sig_map;
	int max_frame_functions = 16;

public:
	void toggle(bool in_enable, const Array &in_opts) {
		if (in_enable) {
			sig_map.clear();
			for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
				ScriptSystem::get_language(i)->profiling_start();
				if (in_opts.size() == 2 && in_opts[1].get_type() == Variant::BOOL) {
					ScriptSystem::get_language(i)->profiling_set_save_native_calls(in_opts[1]);
				}
			}
			if (in_opts.size() > 0 && in_opts[0].get_type() == Variant::INT) {
				max_frame_functions = MAX(0, int(in_opts[0]));
			}
		} else {
			for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
				ScriptSystem::get_language(i)->profiling_stop();
			}
		}
	}

	void write_frame_data(Vector<FunctionInfo> &out_funcs, uint64_t &out_total_arg, bool in_accumulated) {
		int ofs = 0;
		for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
			if (in_accumulated) {
				ofs += ScriptSystem::get_language(i)->profiling_get_accumulated_data(&info.write[ofs], info.size() - ofs);
			} else {
				ofs += ScriptSystem::get_language(i)->profiling_get_frame_data(&info.write[ofs], info.size() - ofs);
			}
		}

		for (int i = 0; i < ofs; i++) {
			ptrs.write[i] = &info.write[i];
		}

		SortArray<ScriptLanguage::ProfilingInfo *, ProfileInfoSort> sa;
		sa.sort(ptrs.ptrw(), ofs);

		int to_send = MIN(ofs, max_frame_functions);

		// Check signatures first, and compute total time.
		out_total_arg = 0;
		for (int i = 0; i < to_send; i++) {
			if (!sig_map.has(ptrs[i]->signature)) {
				int idx = sig_map.size();
				FunctionSignature sig;
				sig.name = ptrs[i]->signature;
				sig.id = idx;
				EngineDebugger::get_singleton()->send_message("servers:function_signature", sig.serialize());
				sig_map[ptrs[i]->signature] = idx;
			}
			out_total_arg += ptrs[i]->self_time;
		}

		// Send frame, script time, functions information then
		out_funcs.resize(to_send);

		FunctionInfo *w = out_funcs.ptrw();
		for (int i = 0; i < to_send; i++) {
			if (sig_map.has(ptrs[i]->signature)) {
				w[i].sig_id = sig_map[ptrs[i]->signature];
			}
			w[i].call_count = ptrs[i]->call_count;
			w[i].total_time = ptrs[i]->total_time / 1000000.0;
			w[i].self_time = ptrs[i]->self_time / 1000000.0;
			w[i].internal_time = ptrs[i]->internal_time / 1000000.0;
		}
	}

	ScriptsProfiler() {
		info.resize(GET_PROJECT_SETTING("debug/settings/profiler/max_functions"));
		ptrs.resize(info.size());
	}
};

class SystemsDebugger::SystemsProfiler : public EngineProfiler {
	bool skip_profile_frame = false;
	typedef SystemsDebugger::ServerInfo ServerInfo;
	typedef SystemsDebugger::ServerFunctionInfo ServerFunctionInfo;

	HashMap<StringName, ServerInfo> server_data;
	ScriptsProfiler scripts_profiler;

	double frame_time = 0;
	double process_time = 0;
	double physics_time = 0;
	double physics_frame_time = 0;

	void _send_frame_data(bool in_final) {
		SystemsDebugger::SystemsProfilerFrame frame;
		frame.frame_number = Engine::get_singleton()->get_process_frames();
		frame.frame_time = frame_time;
		frame.process_time = process_time;
		frame.physics_time = physics_time;
		frame.physics_frame_time = physics_frame_time;
		HashMap<StringName, ServerInfo>::Iterator E = server_data.begin();
		while (E) {
			if (!in_final) {
				frame.servers.push_back(E->value);
			}
			E->value.functions.clear();
			++E;
		}
		uint64_t time = 0;
		scripts_profiler.write_frame_data(frame.script_functions, time, in_final);
		frame.script_time = USEC_TO_SEC(time);
		if (skip_profile_frame) {
			skip_profile_frame = false;
			return;
		}
		if (in_final) {
			EngineDebugger::get_singleton()->send_message("servers:profile_total", frame.serialize());
		} else {
			EngineDebugger::get_singleton()->send_message("servers:profile_frame", frame.serialize());
		}
	}

public:
	void toggle(bool in_enable, const Array &in_opts) {
		skip_profile_frame = false;
		if (in_enable) {
			server_data.clear(); // Clear old profiling data.
		} else {
			_send_frame_data(true); // Send final frame.
		}
		scripts_profiler.toggle(in_enable, in_opts);
	}

	void add(const Array &in_data_arg) {
		String name = in_data_arg[0];
		if (!server_data.has(name)) {
			ServerInfo info;
			info.name = name;
			server_data[name] = info;
		}
		ServerInfo &srv = server_data[name];

		for (int idx = 1; idx < in_data_arg.size() - 1; idx += 2) {
			ServerFunctionInfo fi;
			fi.name = in_data_arg[idx];
			fi.time = in_data_arg[idx + 1];
			srv.functions.push_back(fi);
		}
	}

	void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
		frame_time = in_frame_time;
		process_time = in_process_time;
		physics_time = in_physics_time;
		physics_frame_time = in_physics_frame_time;
		_send_frame_data(false);
	}

	void skip_frame() {
		skip_profile_frame = true;
	}
};

class SystemsDebugger::VisualProfiler : public EngineProfiler {
	typedef SystemsDebugger::ServerInfo ServerInfo;
	typedef SystemsDebugger::ServerFunctionInfo ServerFunctionInfo;

	HashMap<StringName, ServerInfo> server_data;

public:
	void toggle(bool in_enable, const Array &in_opts) {
		RS::get_singleton()->set_frame_profiling_enabled(in_enable);

		// Send hardware information from the remote device so that it's accurate for remote debugging.
		Array hardware_info = {
			OS::get_singleton()->get_processor_name(),
			RenderingSystem::get_singleton()->get_video_adapter_name()
		};
		EngineDebugger::get_singleton()->send_message("visual:hardware_info", hardware_info);
	}

	void add(const Array &in_data_arg) {}

	void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
		Vector<RenderingSystemTypes::FrameProfileArea> profile_areas = RS::get_singleton()->get_frame_profile();
		SystemsDebugger::VisualProfilerFrame frame;
		if (!profile_areas.size()) {
			return;
		}

		frame.frame_number = RS::get_singleton()->get_frame_profile_frame();
		frame.areas.append_array(profile_areas);
		EngineDebugger::get_singleton()->send_message("visual:profile_frame", frame.serialize());
	}
};

SystemsDebugger *SystemsDebugger::singleton = nullptr;

void SystemsDebugger::initialize() {
	if (EngineDebugger::is_active()) {
		heap_new(SystemsDebugger);
	}
}

void SystemsDebugger::deinitialize() {
	heap_delete(singleton);
}

Error SystemsDebugger::_capture(void *in_user, const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
	RETURN_VALUE_IF_NULL(singleton, ERR_BUG);
	out_captured = true;
	if (in_cmd == "memory") {
		singleton->_send_resource_usage();
	} else if (in_cmd == "draw") { // Forced redraw.
		// For camera override to stay live when the game is paused from the editor.
		double delta = 0.0;
		if (singleton->last_draw_time) {
			delta = (OS::get_singleton()->get_ticks_usec() - singleton->last_draw_time) / 1000000.0;
		}
		singleton->last_draw_time = OS::get_singleton()->get_ticks_usec();
		RenderingSystem::get_singleton()->sync();
		if (RenderingSystem::get_singleton()->has_changed()) {
			RenderingSystem::get_singleton()->draw(true, delta);
		}
		EngineDebugger::get_singleton()->send_message("servers:drawn", Array());
	} else if (in_cmd == "foreground") {
		singleton->last_draw_time = 0.0;
		DisplaySystem::get_singleton()->window_move_to_foreground();
		singleton->systems_profiler->skip_frame();
	} else {
		out_captured = false;
	}
	return OK;
}

void SystemsDebugger::_send_resource_usage() {
	SystemsDebugger::ResourceUsage usage;

	List<RenderingSystemTypes::TextureInfo> tinfo;
	RS::get_singleton()->texture_debug_usage(&tinfo);

	for (const RenderingSystemTypes::TextureInfo &E : tinfo) {
		SystemsDebugger::ResourceInfo info;
		info.path = E.path;
		info.vram = E.bytes;
		info.id = E.texture;

		switch (E.type) {
			case RenderingSystemEnums::TextureType::TEXTURE_TYPE_2D:
				info.type = "Texture2D";
				break;
			case RenderingSystemEnums::TextureType::TEXTURE_TYPE_3D:
				info.type = "Texture3D";
				break;
			case RenderingSystemEnums::TextureType::TEXTURE_TYPE_LAYERED:
				info.type = "TextureLayered";
				break;
		}

		String possible_type = _get_resource_type_from_path(E.path);
		if (!possible_type.is_empty()) {
			info.type = possible_type;
		}

		if (E.depth == 0) {
			info.format = itos(E.width) + "x" + itos(E.height) + " " + Image::get_format_name(E.format);
		} else {
			info.format = itos(E.width) + "x" + itos(E.height) + "x" + itos(E.depth) + " " + Image::get_format_name(E.format);
		}
		usage.infos.push_back(info);
	}

	List<RenderingSystemTypes::MeshInfo> mesh_info;
	RS::get_singleton()->mesh_debug_usage(&mesh_info);

	for (const RenderingSystemTypes::MeshInfo &E : mesh_info) {
		SystemsDebugger::ResourceInfo info;
		info.path = E.path;
		// We use 64-bit integers to avoid overflow, if for whatever reason, the sum is bigger than 4GB.
		uint64_t vram = E.vertex_buffer_size + E.attribute_buffer_size + E.skin_buffer_size + E.index_buffer_size + E.blend_shape_buffer_size + E.lod_index_buffers_size;
		// But can info.vram even hold that, and why is it an int instead of an uint?
		info.vram = vram;

		// Even though these empty meshes can be indicative of issues somewhere else
		// for UX reasons, we don't want to show them.
		if (vram == 0 && E.path.is_empty()) {
			continue;
		}

		info.id = E.mesh;
		info.type = "Mesh";
		String possible_type = _get_resource_type_from_path(E.path);
		if (!possible_type.is_empty()) {
			info.type = possible_type;
		}

		info.format = itos(E.vertex_count) + " Vertices";
		usage.infos.push_back(info);
	}

	EngineDebugger::get_singleton()->send_message("servers:memory_usage", usage.serialize());
}

// Done on a best-effort basis.
String SystemsDebugger::_get_resource_type_from_path(const String &in_path) {
	if (in_path.is_empty()) {
		return "";
	}

	if (!ResourceLoader::exists(in_path)) {
		return "";
	}

	if (ResourceCache::has(in_path)) {
		Ref<Resource> resource = ResourceCache::get_ref(in_path);
		return resource->get_class();
	} else {
		// This doesn't work all the time for embedded resources.
		String resource_type = ResourceLoader::get_resource_type(in_path);
		if (resource_type != "") {
			return resource_type;
		}
	}

	return "";
}

SystemsDebugger::SystemsDebugger() {
	singleton = this;

	// Generic servers profiler (audio/physics/...)
	systems_profiler.instantiate();
	systems_profiler->bind("servers");

	// Visual Profiler (cpu/gpu times)
	visual_profiler.instantiate();
	visual_profiler->bind("visual");

	EngineDebugger::Capture systems_cap(nullptr, &_capture);
	EngineDebugger::register_message_capture("servers", systems_cap);
}

SystemsDebugger::~SystemsDebugger() {
	EngineDebugger::unregister_message_capture("servers");
	singleton = nullptr;
}
