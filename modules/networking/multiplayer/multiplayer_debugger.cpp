/**************************************************************************/
/*  multiplayer_debugger.cpp                                              */

#include "multiplayer_debugger.h"

#include "multiplayer_synchronizer.h"
#include "scene_replication_config.h"

#include "core/debugger/engine_debugger.h"
#include "core/os/os.h"
#include "scene/stage/entity.h"

List<Ref<EngineProfiler>> multiplayer_profilers;

void MultiplayerDebugger::initialize() {
	Ref<BandwidthProfiler> bandwidth;
	bandwidth.instantiate();
	bandwidth->bind("multiplayer:bandwidth");
	multiplayer_profilers.push_back(bandwidth);

	Ref<RPCProfiler> rpc_profiler;
	rpc_profiler.instantiate();
	rpc_profiler->bind("multiplayer:rpc");
	multiplayer_profilers.push_back(rpc_profiler);

	Ref<ReplicationProfiler> replication_profiler;
	replication_profiler.instantiate();
	replication_profiler->bind("multiplayer:replication");
	multiplayer_profilers.push_back(replication_profiler);

	EngineDebugger::register_message_capture("multiplayer", EngineDebugger::Capture(nullptr, &_capture));
}

void MultiplayerDebugger::deinitialize() {
	multiplayer_profilers.clear();
}

Error MultiplayerDebugger::_capture(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	if (in_msg_arg == "cache") {
		Array out;
		for (int i = 0; i < in_args.size(); i++) {
			ObjectID id = in_args[i].operator ObjectID();
			Object *obj = ObjectRegistry::get_instance(id);
			CONTINUE_IF(!obj);
			if (Object::cast_to<SceneReplicationConfig>(obj)) {
				out.push_back(id);
				out.push_back(obj->get_class());
				out.push_back(((SceneReplicationConfig *)obj)->get_path());
			} else if (Object::cast_to<Entity>(obj)) {
				out.push_back(id);
				out.push_back(obj->get_class());
				out.push_back(String(((Entity *)obj)->get_path()));
			} else {
				RETURN_VALUE_AFTER_ERROR(FAILED);
			}
		}
		EngineDebugger::get_singleton()->send_message("multiplayer:cache", out);
		return OK;
	}
	RETURN_VALUE_AFTER_ERROR(FAILED);
}

// BandwidthProfiler

int MultiplayerDebugger::BandwidthProfiler::bandwidth_usage(const Vector<BandwidthFrame> &in_buffer_arg, int in_pointer) {
	RETURN_VALUE_IF(in_buffer_arg.is_empty(), 0);
	int total_bandwidth = 0;

	uint64_t timestamp = OS::get_singleton()->get_ticks_msec();
	uint64_t final_timestamp = timestamp - 1000;

	int i = (in_pointer + in_buffer_arg.size() - 1) % in_buffer_arg.size();

	while (i != in_pointer && in_buffer_arg[i].packet_size > 0) {
		if (in_buffer_arg[i].timestamp < final_timestamp) {
			return total_bandwidth;
		}
		total_bandwidth += in_buffer_arg[i].packet_size;
		i = (i + in_buffer_arg.size() - 1) % in_buffer_arg.size();
	}

	RETURN_VALUE_IF_MSG(i == in_pointer, total_bandwidth, "Reached the end of the bandwidth profiler buffer, values might be inaccurate.");
	return total_bandwidth;
}

void MultiplayerDebugger::BandwidthProfiler::toggle(bool in_enable, const Array &in_opts) {
	if (!in_enable) {
		bandwidth_in.clear();
		bandwidth_out.clear();
	} else {
		bandwidth_in_ptr = 0;
		bandwidth_in.resize(16384); // ~128kB
		for (int i = 0; i < bandwidth_in.size(); ++i) {
			bandwidth_in.write[i].packet_size = -1;
		}
		bandwidth_out_ptr = 0;
		bandwidth_out.resize(16384); // ~128kB
		for (int i = 0; i < bandwidth_out.size(); ++i) {
			bandwidth_out.write[i].packet_size = -1;
		}
	}
}

void MultiplayerDebugger::BandwidthProfiler::add(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() < 3);
	const String inout = in_data_arg[0];
	int time = in_data_arg[1];
	int size = in_data_arg[2];
	if (inout == "in") {
		bandwidth_in.write[bandwidth_in_ptr].timestamp = time;
		bandwidth_in.write[bandwidth_in_ptr].packet_size = size;
		bandwidth_in_ptr = (bandwidth_in_ptr + 1) % bandwidth_in.size();
	} else if (inout == "out") {
		bandwidth_out.write[bandwidth_out_ptr].timestamp = time;
		bandwidth_out.write[bandwidth_out_ptr].packet_size = size;
		bandwidth_out_ptr = (bandwidth_out_ptr + 1) % bandwidth_out.size();
	}
}

void MultiplayerDebugger::BandwidthProfiler::tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
	uint64_t pt = OS::get_singleton()->get_ticks_msec();
	if (pt - last_bandwidth_time > 200) {
		last_bandwidth_time = pt;
		int incoming_bandwidth = bandwidth_usage(bandwidth_in, bandwidth_in_ptr);
		int outgoing_bandwidth = bandwidth_usage(bandwidth_out, bandwidth_out_ptr);

		Array arr = { incoming_bandwidth, outgoing_bandwidth };
		EngineDebugger::get_singleton()->send_message("multiplayer:bandwidth", arr);
	}
}

// RPCProfiler

Array MultiplayerDebugger::RPCFrame::serialize() {
	Array arr = { infos.size() * 6 };
	for (int i = 0; i < infos.size(); ++i) {
		arr.push_back(uint64_t(infos[i].node));
		arr.push_back(infos[i].node_path);
		arr.push_back(infos[i].incoming_rpc);
		arr.push_back(infos[i].incoming_size);
		arr.push_back(infos[i].outgoing_rpc);
		arr.push_back(infos[i].outgoing_size);
	}
	return arr;
}

bool MultiplayerDebugger::RPCFrame::deserialize(const Array &in_arr) {
	RETURN_VALUE_IF(in_arr.is_empty(), false);
	uint32_t size = in_arr[0];
	RETURN_VALUE_IF(size % 6, false);
	RETURN_VALUE_IF((uint32_t)in_arr.size() != size + 1, false);
	infos.resize(size / 6);
	int idx = 1;
	for (uint32_t i = 0; i < size / 6; i++) {
		infos.write[i].node = uint64_t(in_arr[idx]);
		infos.write[i].node_path = in_arr[idx + 1];
		infos.write[i].incoming_rpc = in_arr[idx + 2];
		infos.write[i].incoming_size = in_arr[idx + 3];
		infos.write[i].outgoing_rpc = in_arr[idx + 4];
		infos.write[i].outgoing_size = in_arr[idx + 5];
		idx += 6;
	}
	return true;
}

void MultiplayerDebugger::RPCProfiler::init_node(const ObjectID in_node_arg) {
	if (rpc_node_data.has(in_node_arg)) {
		return;
	}
	rpc_node_data.insert(in_node_arg, RPCNodeInfo());
	rpc_node_data[in_node_arg].node = in_node_arg;
	rpc_node_data[in_node_arg].node_path = String(ObjectRegistry::get_instance<Entity>(in_node_arg)->get_path());
}

void MultiplayerDebugger::RPCProfiler::toggle(bool in_enable, const Array &in_opts) {
	rpc_node_data.clear();
}

void MultiplayerDebugger::RPCProfiler::add(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 3);
	const String what = in_data_arg[0];
	const ObjectID id = in_data_arg[1];
	const int size = in_data_arg[2];
	init_node(id);
	RPCNodeInfo &info = rpc_node_data[id];
	if (what == "rpc_in") {
		info.incoming_rpc++;
		info.incoming_size += size;
	} else if (what == "rpc_out") {
		info.outgoing_rpc++;
		info.outgoing_size += size;
	}
}

void MultiplayerDebugger::RPCProfiler::tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
	uint64_t pt = OS::get_singleton()->get_ticks_msec();
	if (pt - last_profile_time > 100) {
		last_profile_time = pt;
		RPCFrame frame;
		for (const KeyValue<ObjectID, RPCNodeInfo> &E : rpc_node_data) {
			frame.infos.push_back(E.value);
		}
		rpc_node_data.clear();
		EngineDebugger::get_singleton()->send_message("multiplayer:rpc", frame.serialize());
	}
}

// ReplicationProfiler

MultiplayerDebugger::SyncInfo::SyncInfo(MultiplayerSynchronizer *in_sync) {
	RETURN_IF_NULL(in_sync);
	synchronizer = in_sync->get_instance_id();
	if (in_sync->get_replication_config_ptr()) {
		config = in_sync->get_replication_config_ptr()->get_instance_id();
	}
	if (in_sync->get_root_node()) {
		root_node = in_sync->get_root_node()->get_instance_id();
	}
}

void MultiplayerDebugger::SyncInfo::write_to_array(Array &out_arr) const {
	out_arr.push_back(synchronizer);
	out_arr.push_back(config);
	out_arr.push_back(root_node);
	out_arr.push_back(incoming_syncs);
	out_arr.push_back(incoming_size);
	out_arr.push_back(outgoing_syncs);
	out_arr.push_back(outgoing_size);
}

bool MultiplayerDebugger::SyncInfo::read_from_array(const Array &in_arr, int in_offset_arg) {
	RETURN_VALUE_IF(in_arr.size() - in_offset_arg < 7, false);
	synchronizer = int64_t(in_arr[in_offset_arg]);
	config = int64_t(in_arr[in_offset_arg + 1]);
	root_node = int64_t(in_arr[in_offset_arg + 2]);
	incoming_syncs = in_arr[in_offset_arg + 3];
	incoming_size = in_arr[in_offset_arg + 4];
	outgoing_syncs = in_arr[in_offset_arg + 5];
	outgoing_size = in_arr[in_offset_arg + 6];
	return true;
}

Array MultiplayerDebugger::ReplicationFrame::serialize() {
	Array arr = { infos.size() * 7 };
	for (const KeyValue<ObjectID, SyncInfo> &E : infos) {
		E.value.write_to_array(arr);
	}
	return arr;
}

bool MultiplayerDebugger::ReplicationFrame::deserialize(const Array &in_arr) {
	RETURN_VALUE_IF(in_arr.is_empty(), false);
	uint32_t size = in_arr[0];
	RETURN_VALUE_IF(size % 7, false);
	RETURN_VALUE_IF((uint32_t)in_arr.size() != size + 1, false);
	int idx = 1;
	for (uint32_t i = 0; i < size / 7; i++) {
		SyncInfo info;
		if (!info.read_from_array(in_arr, idx)) {
			return false;
		}
		infos[info.synchronizer] = info;
		idx += 7;
	}
	return true;
}

void MultiplayerDebugger::ReplicationProfiler::toggle(bool in_enable, const Array &in_opts) {
	sync_data.clear();
}

void MultiplayerDebugger::ReplicationProfiler::add(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 3);
	const String what = in_data_arg[0];
	const ObjectID id = in_data_arg[1];
	const uint64_t size = in_data_arg[2];
	MultiplayerSynchronizer *sync = ObjectRegistry::get_instance<MultiplayerSynchronizer>(id);
	RETURN_IF_NULL(sync);
	if (!sync_data.has(id)) {
		sync_data[id] = SyncInfo(sync);
	}
	SyncInfo &info = sync_data[id];
	if (what == "sync_in") {
		info.incoming_syncs++;
		info.incoming_size += size;
	} else if (what == "sync_out") {
		info.outgoing_syncs++;
		info.outgoing_size += size;
	}
}

void MultiplayerDebugger::ReplicationProfiler::tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
	uint64_t pt = OS::get_singleton()->get_ticks_msec();
	if (pt - last_profile_time > 100) {
		last_profile_time = pt;
		ReplicationFrame frame;
		for (const KeyValue<ObjectID, SyncInfo> &E : sync_data) {
			frame.infos[E.key] = E.value;
		}
		sync_data.clear();
		EngineDebugger::get_singleton()->send_message("multiplayer:syncs", frame.serialize());
	}
}
