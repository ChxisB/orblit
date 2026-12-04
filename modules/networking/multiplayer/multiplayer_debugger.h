/**************************************************************************/
/*  multiplayer_debugger.h                                                */

#pragma once

#include "core/debugger/engine_profiler.h"

class MultiplayerSynchronizer;

class MultiplayerDebugger {
public:
	struct RPCNodeInfo {
		ObjectID node;
		String node_path;
		int incoming_rpc = 0;
		int incoming_size = 0;
		int outgoing_rpc = 0;
		int outgoing_size = 0;
	};

	struct RPCFrame {
		Vector<RPCNodeInfo> infos;

		Array serialize();
		bool deserialize(const Array &in_arr);
	};

	struct SyncInfo {
		ObjectID synchronizer;
		ObjectID config;
		ObjectID root_node;
		int incoming_syncs = 0;
		int incoming_size = 0;
		int outgoing_syncs = 0;
		int outgoing_size = 0;

		void write_to_array(Array &out_arr) const;
		bool read_from_array(const Array &in_arr, int in_offset_arg);

		SyncInfo() {}
		SyncInfo(MultiplayerSynchronizer *in_sync);
	};

	struct ReplicationFrame {
		HashMap<ObjectID, SyncInfo> infos;

		Array serialize();
		bool deserialize(const Array &in_arr);
	};

private:
	class BandwidthProfiler : public EngineProfiler {
		ORBLIT_SOFTCLASS(BandwidthProfiler, EngineProfiler);

	protected:
		struct BandwidthFrame {
			uint32_t timestamp;
			int packet_size;
		};

		int bandwidth_in_ptr = 0;
		Vector<BandwidthFrame> bandwidth_in;
		int bandwidth_out_ptr = 0;
		Vector<BandwidthFrame> bandwidth_out;
		uint64_t last_bandwidth_time = 0;

		int bandwidth_usage(const Vector<BandwidthFrame> &in_buffer_arg, int in_pointer);

	public:
		void toggle(bool in_enable, const Array &in_opts) override;
		void add(const Array &in_data_arg) override;
		void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) override;
	};

	class RPCProfiler : public EngineProfiler {
		ORBLIT_SOFTCLASS(RPCProfiler, EngineProfiler);

	private:
		HashMap<ObjectID, RPCNodeInfo> rpc_node_data;
		uint64_t last_profile_time = 0;

		void init_node(const ObjectID in_node_arg);

	public:
		void toggle(bool in_enable, const Array &in_opts) override;
		void add(const Array &in_data_arg) override;
		void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) override;
	};

	class ReplicationProfiler : public EngineProfiler {
		ORBLIT_SOFTCLASS(ReplicationProfiler, EngineProfiler);

	private:
		HashMap<ObjectID, SyncInfo> sync_data;
		uint64_t last_profile_time = 0;

	public:
		void toggle(bool in_enable, const Array &in_opts) override;
		void add(const Array &in_data_arg) override;
		void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) override;
	};

	static Error _capture(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured);

public:
	static void initialize();
	static void deinitialize();
};
