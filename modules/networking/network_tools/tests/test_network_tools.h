/**************************************************************************/
/*  test_network_tools.h                                                  */

#pragma once

#include "../clock_sync.h"
#include "../network_clock.h"
#include "../network_condition.h"
#include "../network_simulator.h"
#include "../remote_interpolator.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestNetworkTools {

constexpr int PORT = 48722;
constexpr uint64_t MS = 1000;

NetworkConditionConfig make_config(int in_latency, int in_jitter, float in_loss) {
	NetworkConditionConfig config;
	config.latency_ms = in_latency;
	config.jitter_ms = in_jitter;
	config.loss_percent = in_loss;
	return config;
}

NetworkCondition::Packet make_packet(int in_from, MultiplayerPeer::TransferMode in_mode, const uint8_t *in_bytes_arg, int in_size_arg) {
	NetworkCondition::Packet packet;
	packet.from = in_from;
	packet.mode = in_mode;
	packet.data.resize(in_size_arg);
	memcpy(packet.data.ptrw(), in_bytes_arg, size_t(in_size_arg));
	return packet;
}

// Sends one byte, the index of the packet, so a test can see the order.
void submit_index(NetworkCondition &out_condition, uint64_t in_now, MultiplayerPeer::TransferMode in_mode, int in_index) {
	const uint8_t byte = uint8_t(in_index);
	out_condition.submit(in_now, make_packet(1, in_mode, &byte, 1));
}

TEST_CASE("[NetworkTools][Condition] The settings are checked") {
	CHECK_EQ(NetworkConditionConfig::validate(make_config(0, 0, 0)), OK);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(5000, 5000, 100)), OK);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(-1, 0, 0)), ERR_INVALID_PARAMETER);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(5001, 0, 0)), ERR_INVALID_PARAMETER);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(0, -1, 0)), ERR_INVALID_PARAMETER);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(0, 5001, 0)), ERR_INVALID_PARAMETER);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(0, 0, -0.5f)), ERR_INVALID_PARAMETER);
	CHECK_EQ(NetworkConditionConfig::validate(make_config(0, 0, 100.5f)), ERR_INVALID_PARAMETER);
}

TEST_CASE("[NetworkTools][Condition] A packet waits for the latency and arrives whole") {
	NetworkCondition condition;
	condition.set_config(make_config(50, 0, 0));
	const uint8_t bytes[3] = { 7, 8, 9 };
	NetworkCondition::Packet sent = make_packet(4, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED, bytes, 3);
	sent.channel = 2;
	condition.submit(1000 * MS, sent);
	CHECK_EQ(condition.get_held_count(), 1);
	CHECK_EQ(condition.get_due_count(1000 * MS + 49999), 0);
	CHECK_EQ(condition.peek(1000 * MS + 49999), nullptr);

	const NetworkCondition::Packet *packet = condition.peek(1050 * MS);
	REQUIRE_NE(packet, nullptr);
	CHECK_EQ(condition.get_due_count(1050 * MS), 1);
	CHECK_EQ(packet->from, 4);
	CHECK_EQ(packet->channel, 2);
	CHECK_EQ(packet->mode, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED);
	REQUIRE_EQ(packet->data.size(), 3);
	CHECK_EQ(packet->data[0], 7);
	CHECK_EQ(packet->data[2], 9);
	condition.pop();
	CHECK_EQ(condition.get_held_count(), 0);
	CHECK_EQ(condition.peek(5000 * MS), nullptr);
	// Taking from an empty queue is harmless.
	condition.pop();
}

TEST_CASE("[NetworkTools][Condition] Jitter stays inside its bounds and does spread the packets") {
	NetworkCondition condition;
	condition.set_config(make_config(10, 30, 0));
	for (int i = 0; i < 500; i++) {
		submit_index(condition, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, i % 200);
	}
	uint64_t lowest = UINT64_MAX;
	uint64_t highest = 0;
	uint64_t previous = 0;
	for (int i = 0; i < 500; i++) {
		const NetworkCondition::Packet *packet = condition.peek(UINT64_MAX);
		REQUIRE_NE(packet, nullptr);
		CHECK_GE(packet->due, previous);
		previous = packet->due;
		lowest = MIN(lowest, packet->due);
		highest = MAX(highest, packet->due);
		condition.pop();
	}
	CHECK_GE(lowest, 10 * MS);
	CHECK_LE(highest, 40 * MS);
	CHECK_GT(highest - lowest, 10 * MS);
}

TEST_CASE("[NetworkTools][Condition] Loss hits unreliable packets only and follows the seed") {
	NetworkCondition condition(5);
	condition.set_config(make_config(0, 0, 25));
	for (int i = 0; i < 10000; i++) {
		submit_index(condition, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, 0);
	}
	CHECK_GT(condition.get_dropped_count(), 2300);
	CHECK_LT(condition.get_dropped_count(), 2700);
	CHECK_EQ(condition.get_dropped_count() + condition.get_held_count() + condition.get_overflow_count(), 10000);

	NetworkCondition same(5);
	same.set_config(make_config(0, 0, 25));
	for (int i = 0; i < 10000; i++) {
		submit_index(same, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, 0);
	}
	CHECK_EQ(same.get_dropped_count(), condition.get_dropped_count());

	NetworkCondition other(6);
	other.set_config(make_config(0, 0, 25));
	for (int i = 0; i < 10000; i++) {
		submit_index(other, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, 0);
	}
	CHECK_NE(other.get_dropped_count(), condition.get_dropped_count());

	NetworkCondition everything;
	everything.set_config(make_config(0, 0, 100));
	for (int i = 0; i < 100; i++) {
		submit_index(everything, 0, MultiplayerPeer::TRANSFER_MODE_RELIABLE, 0);
		submit_index(everything, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED, 0);
	}
	CHECK_EQ(everything.get_dropped_count(), 100);
	CHECK_EQ(everything.get_held_count(), 100);

	NetworkCondition nothing;
	nothing.set_config(make_config(0, 0, 0));
	for (int i = 0; i < 1000; i++) {
		submit_index(nothing, 0, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, 0);
	}
	CHECK_EQ(nothing.get_dropped_count(), 0);
}

TEST_CASE("[NetworkTools][Condition] Reliable packets keep their order and unreliable ones may not") {
	NetworkCondition reliable;
	reliable.set_config(make_config(0, 200, 0));
	NetworkCondition unreliable;
	unreliable.set_config(make_config(0, 200, 0));
	for (int i = 0; i < 100; i++) {
		submit_index(reliable, uint64_t(i) * MS, MultiplayerPeer::TRANSFER_MODE_RELIABLE, i);
		submit_index(unreliable, uint64_t(i) * MS, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE, i);
	}
	int expected = 0;
	bool in_order = true;
	while (const NetworkCondition::Packet *packet = reliable.peek(UINT64_MAX)) {
		in_order = in_order && packet->data[0] == expected++;
		reliable.pop();
	}
	CHECK(in_order);
	CHECK_EQ(expected, 100);

	int previous = -1;
	bool reordered = false;
	while (const NetworkCondition::Packet *packet = unreliable.peek(UINT64_MAX)) {
		reordered = reordered || packet->data[0] < previous;
		previous = packet->data[0];
		unreliable.pop();
	}
	CHECK(reordered);
}

TEST_CASE("[NetworkTools][Condition] A reliable stream keeps its order for each sender") {
	NetworkCondition condition;
	condition.set_config(make_config(0, 100, 0));
	// Sender 1 sends slowly and sender 2 sends fast, in the same queue.
	for (int i = 0; i < 50; i++) {
		const uint8_t byte = uint8_t(i);
		condition.submit(uint64_t(i) * MS, make_packet(1, MultiplayerPeer::TRANSFER_MODE_RELIABLE, &byte, 1));
		condition.submit(uint64_t(i) * MS, make_packet(2, MultiplayerPeer::TRANSFER_MODE_RELIABLE, &byte, 1));
	}
	int next[3] = { 0, 0, 0 };
	bool in_order = true;
	while (const NetworkCondition::Packet *packet = condition.peek(UINT64_MAX)) {
		in_order = in_order && packet->data[0] == next[packet->from]++;
		condition.pop();
	}
	CHECK(in_order);
	CHECK_EQ(next[1], 50);
	CHECK_EQ(next[2], 50);
}

TEST_CASE("[NetworkTools][Condition] The queue is bounded and clearing empties it") {
	NetworkCondition condition;
	for (int i = 0; i < NetworkCondition::MAX_HELD + 10; i++) {
		submit_index(condition, 0, MultiplayerPeer::TRANSFER_MODE_RELIABLE, 0);
	}
	CHECK_EQ(condition.get_held_count(), NetworkCondition::MAX_HELD);
	CHECK_EQ(condition.get_overflow_count(), 10);
	condition.clear();
	CHECK_EQ(condition.get_held_count(), 0);
	CHECK_EQ(condition.peek(UINT64_MAX), nullptr);
}

TEST_CASE("[NetworkTools][Clock] A message survives the wire and a bad one is refused") {
	uint8_t buffer[ClockMessage::PONG_SIZE];
	ClockMessage ping;
	ping.kind = ClockMessage::PING;
	ping.sent = 0x0102030405060708ULL;
	REQUIRE_EQ(ping.write(buffer), ClockMessage::PING_SIZE);

	ClockMessage read;
	REQUIRE(ClockMessage::read(buffer, ClockMessage::PING_SIZE, read));
	CHECK_EQ(read.kind, ClockMessage::PING);
	CHECK_EQ(read.sent, ping.sent);
	CHECK_EQ(read.server, 0);

	ClockMessage pong;
	pong.kind = ClockMessage::PONG;
	pong.sent = 11;
	pong.server = 0xFFFFFFFFFFFFFFF0ULL;
	REQUIRE_EQ(pong.write(buffer), ClockMessage::PONG_SIZE);
	REQUIRE(ClockMessage::read(buffer, ClockMessage::PONG_SIZE, read));
	CHECK_EQ(read.kind, ClockMessage::PONG);
	CHECK_EQ(read.sent, 11);
	CHECK_EQ(read.server, pong.server);

	// Nothing below changes `read`.
	CHECK_FALSE(ClockMessage::read(buffer, ClockMessage::PONG_SIZE - 1, read));
	CHECK_FALSE(ClockMessage::read(buffer, ClockMessage::PONG_SIZE + 1, read));
	CHECK_FALSE(ClockMessage::read(buffer, 0, read));
	CHECK_FALSE(ClockMessage::read(buffer, ClockMessage::PING_SIZE, read));
	buffer[1] = 9;
	CHECK_FALSE(ClockMessage::read(buffer, ClockMessage::PONG_SIZE, read));
	buffer[1] = ClockMessage::PONG;
	buffer[0] = 0xB7;
	CHECK_FALSE(ClockMessage::read(buffer, ClockMessage::PONG_SIZE, read));
	CHECK_EQ(read.kind, ClockMessage::PONG);
	CHECK_EQ(read.server, pong.server);
}

TEST_CASE("[NetworkTools][Clock] The offset comes from the quickest trip") {
	// The server's clock is five seconds ahead of the local one.
	constexpr int64_t AHEAD = 5000000;
	ClockEstimator estimator;
	CHECK_FALSE(estimator.is_synced());
	CHECK_EQ(estimator.get_offset(), 0);
	CHECK_EQ(estimator.get_rtt(), 0);

	// A trip of 20 ms each way.
	for (int i = 0; i < ClockEstimator::MIN_SAMPLES; i++) {
		CHECK_FALSE(estimator.is_synced());
		const uint64_t sent = 1000000 + uint64_t(i) * 500000;
		estimator.add_sample(sent, sent + 40000, sent + 20000 + AHEAD);
	}
	CHECK(estimator.is_synced());
	CHECK_EQ(estimator.get_rtt(), 40000);
	CHECK_EQ(estimator.get_offset(), AHEAD);

	// A slow trip, which waited 200 ms on the way back, must not win.
	estimator.add_sample(9000000, 9240000, 9020000 + AHEAD);
	CHECK_EQ(estimator.get_rtt(), 40000);
	CHECK_EQ(estimator.get_offset(), AHEAD);

	// A reply that is stamped before it was sent is dropped.
	const int before = estimator.get_sample_count();
	estimator.add_sample(10000000, 9999999, AHEAD);
	CHECK_EQ(estimator.get_sample_count(), before);
}

TEST_CASE("[NetworkTools][Clock] Old samples fall out of the estimate") {
	ClockEstimator estimator;
	estimator.add_sample(0, 20000, 10000);
	for (int i = 0; i < ClockEstimator::SAMPLES; i++) {
		estimator.add_sample(1000000, 1100000, 1050000);
	}
	// The quick sample has been pushed out by eight slower ones.
	CHECK_EQ(estimator.get_sample_count(), ClockEstimator::SAMPLES);
	CHECK_EQ(estimator.get_rtt(), 100000);
	estimator.clear();
	CHECK_FALSE(estimator.is_synced());
	CHECK_EQ(estimator.get_sample_count(), 0);
}

// Counts the signals it receives.
class Counter final : public Object {
	ORBLIT_CLASS(Counter, Object);

public:
	int connected = 0;
	int disconnected = 0;
	int synced = 0;

	void on_connected(int) { connected++; }
	void on_disconnected(int) { disconnected++; }
	void on_synced() { synced++; }
};

TEST_CASE("[NetworkTools][Simulator] A simulator without a peer is a closed link") {
	Ref<NetworkSimulator> simulator;
	simulator.instantiate();
	CHECK_EQ(simulator->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK_EQ(simulator->get_unique_id(), 0);
	CHECK_FALSE(simulator->is_server());
	CHECK_EQ(simulator->get_available_packet_count(), 0);
	CHECK_EQ(simulator->get_max_packet_size(), 0);
	CHECK_EQ(simulator->get_packet_peer(), 0);
	simulator->poll();
	simulator->close();

	const uint8_t byte = 1;
	const uint8_t *buffer = nullptr;
	int size = 0;
	MUTE_ERROR_PRINTING;
	CHECK_EQ(simulator->put_packet(&byte, 1), ERR_UNCONFIGURED);
	CHECK_EQ(simulator->get_packet(&buffer, size), ERR_UNAVAILABLE);
	simulator->set_peer(simulator);
	UNMUTE_ERROR_PRINTING;
	CHECK(simulator->get_peer().is_null());
}

TEST_CASE("[NetworkTools][Simulator] The settings are kept and bad ones are refused") {
	Ref<NetworkSimulator> simulator;
	simulator.instantiate();
	CHECK_EQ(simulator->get_latency_ms(), 0);
	CHECK_EQ(simulator->get_jitter_ms(), 0);
	CHECK_EQ(simulator->get_loss_percent(), 0);

	simulator->set_latency_ms(80);
	simulator->set_jitter_ms(20);
	simulator->set_loss_percent(2.5f);
	simulator->set_seed(99);
	CHECK_EQ(simulator->get_latency_ms(), 80);
	CHECK_EQ(simulator->get_jitter_ms(), 20);
	CHECK_EQ(simulator->get_loss_percent(), 2.5f);
	CHECK_EQ(simulator->get_seed(), 99);

	MUTE_ERROR_PRINTING;
	simulator->set_latency_ms(-5);
	simulator->set_latency_ms(6000);
	simulator->set_jitter_ms(6000);
	simulator->set_loss_percent(101);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(simulator->get_latency_ms(), 80);
	CHECK_EQ(simulator->get_jitter_ms(), 20);
	CHECK_EQ(simulator->get_loss_percent(), 2.5f);

	CHECK(ClassRegistry::class_exists("NetworkSimulator"));
	CHECK(ClassRegistry::class_exists("NetworkClock"));
}

// Two ENet peers on this machine, each wrapped in a simulator.
struct Link {
	Ref<SceneMultiplayer> server;
	Ref<SceneMultiplayer> client;
	Ref<MultiplayerPeer> server_peer;
	Ref<MultiplayerPeer> client_peer;
	Ref<NetworkSimulator> server_sim;
	Ref<NetworkSimulator> client_sim;

	static Ref<SceneMultiplayer> make_multiplayer() {
		Ref<SceneMultiplayer> multiplayer;
		multiplayer.instantiate();
		multiplayer->set_root_path(EntityPath("/root"));
		return multiplayer;
	}

	void pump() {
		server->poll();
		client->poll();
	}

	// Connects both, with `in_latency` ms on every packet each side receives.
	void open(int in_latency, Counter *out_client_counter = nullptr) {
		server = make_multiplayer();
		client = make_multiplayer();
		server_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		client_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		server_sim.instantiate();
		client_sim.instantiate();
		server_sim->set_peer(server_peer);
		client_sim->set_peer(client_peer);
		server_sim->set_latency_ms(in_latency);
		client_sim->set_latency_ms(in_latency);
		if (out_client_counter) {
			client_sim->connect("peer_connected", member_callable(out_client_counter, &Counter::on_connected));
			client_sim->connect("peer_disconnected", member_callable(out_client_counter, &Counter::on_disconnected));
		}
		REQUIRE_EQ(int(server_peer->call("create_server", PORT, 2)), OK);
		REQUIRE_EQ(int(client_peer->call("create_client", "127.0.0.1", PORT)), OK);
		server->set_multiplayer_peer(server_sim);
		client->set_multiplayer_peer(client_sim);

		bool connected = false;
		for (int i = 0; i < 600 && !connected; i++) {
			pump();
			connected = client_sim->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED && server->get_peer_ids().size() == 1;
			OS::get_singleton()->delay_usec(5000);
		}
		REQUIRE(connected);
	}

	void close() {
		server->set_multiplayer_peer(Ref<MultiplayerPeer>());
		client->set_multiplayer_peer(Ref<MultiplayerPeer>());
		server_sim->set_peer(Ref<MultiplayerPeer>());
		client_sim->set_peer(Ref<MultiplayerPeer>());
	}
};

TEST_CASE("[NetworkTools][Simulator] A packet reaches the other end late and unchanged") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		Link link;
		Counter counter;
		link.open(60, &counter);
		CHECK_EQ(counter.connected, 1);
		CHECK_EQ(link.client_sim->get_unique_id(), link.client_peer->get_unique_id());
		CHECK_FALSE(link.client_sim->is_server());
		CHECK(link.server_sim->is_server());
		CHECK_GT(link.client_sim->get_max_packet_size(), 0);

		// Straight through the simulator, with no multiplayer in between.
		const uint8_t message[4] = { 1, 2, 3, 4 };
		link.server_peer->set_target_peer(link.client_peer->get_unique_id());
		link.server_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		REQUIRE_EQ(link.server_peer->put_packet(message, 4), OK);

		const uint64_t start = OS::get_singleton()->get_ticks_usec();
		uint64_t arrived = 0;
		bool held_seen = false;
		for (int i = 0; i < 2000 && !arrived; i++) {
			link.server_peer->poll();
			link.client_sim->poll();
			held_seen = held_seen || (link.client_sim->get_held_count() == 1 && link.client_sim->get_available_packet_count() == 0);
			if (link.client_sim->get_available_packet_count() > 0) {
				arrived = OS::get_singleton()->get_ticks_usec();
			}
			OS::get_singleton()->delay_usec(1000);
		}
		REQUIRE_NE(arrived, 0);
		CHECK(held_seen);
		CHECK_GE(arrived - start, 60 * MS);
		CHECK_LT(arrived - start, 600 * MS);

		CHECK_EQ(link.client_sim->get_packet_peer(), 1);
		CHECK_EQ(link.client_sim->get_packet_mode(), MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		const uint8_t *buffer = nullptr;
		int size = 0;
		REQUIRE_EQ(link.client_sim->get_packet(&buffer, size), OK);
		REQUIRE_EQ(size, 4);
		CHECK_EQ(buffer[0], 1);
		CHECK_EQ(buffer[3], 4);
		CHECK_EQ(link.client_sim->get_available_packet_count(), 0);

		// What a simulator sends goes out at once.
		link.client_sim->set_target_peer(1);
		link.client_sim->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		REQUIRE_EQ(link.client_sim->put_packet(message, 4), OK);
		bool reached = false;
		for (int i = 0; i < 2000 && !reached; i++) {
			link.client_peer->poll();
			link.server_sim->poll();
			reached = link.server_sim->get_held_count() > 0;
			OS::get_singleton()->delay_usec(1000);
		}
		CHECK(reached);

		link.close();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

TEST_CASE("[NetworkTools][Simulator] Closing drops what is held and a new peer starts clean") {
	Link link;
	link.open(500);
	const uint8_t message[1] = { 5 };
	link.server_peer->set_target_peer(link.client_peer->get_unique_id());
	REQUIRE_EQ(link.server_peer->put_packet(message, 1), OK);
	for (int i = 0; i < 300 && link.client_sim->get_held_count() == 0; i++) {
		link.server_peer->poll();
		link.client_sim->poll();
		OS::get_singleton()->delay_usec(1000);
	}
	CHECK_EQ(link.client_sim->get_held_count(), 1);
	link.client_sim->close();
	CHECK_EQ(link.client_sim->get_held_count(), 0);
	CHECK_EQ(link.client_sim->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	link.close();
}

TEST_CASE("[NetworkTools][Clock] Settings are checked and a clock starts and stops") {
	Ref<SceneMultiplayer> multiplayer = Link::make_multiplayer();
	NetworkClock *clock = heap_new(NetworkClock);
	CHECK_EQ(clock->get_tick_rate(), 60);
	CHECK_EQ(clock->get_sync_interval(), 0.5);
	CHECK_FALSE(clock->is_running());
	CHECK_FALSE(clock->is_synced());
	CHECK_EQ(clock->get_time(), 0.0);
	CHECK_EQ(clock->get_tick(), 0);

	MUTE_ERROR_PRINTING;
	clock->set_tick_rate(0);
	clock->set_tick_rate(241);
	clock->set_sync_interval(0.05);
	clock->set_sync_interval(11);
	CHECK_EQ(clock->start(), ERR_UNCONFIGURED);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(clock->get_tick_rate(), 60);
	CHECK_EQ(clock->get_sync_interval(), 0.5);

	clock->set_tick_rate(120);
	clock->set_sync_interval(0.25);
	clock->use_multiplayer(multiplayer);
	REQUIRE_EQ(clock->start(), OK);
	CHECK(clock->is_running());
	MUTE_ERROR_PRINTING;
	CHECK_EQ(clock->start(), ERR_ALREADY_IN_USE);
	clock->set_tick_rate(30);
	clock->set_sync_interval(1);
	clock->use_multiplayer(Ref<SceneMultiplayer>());
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(clock->get_tick_rate(), 120);
	CHECK_EQ(clock->get_sync_interval(), 0.25);

	clock->stop();
	CHECK_FALSE(clock->is_running());
	CHECK_FALSE(clock->is_synced());
	CHECK_EQ(clock->get_time(), 0.0);
	// A second stop does nothing.
	clock->stop();
	heap_delete(clock);
}

TEST_CASE("[NetworkTools][Clock] A server clock starts at zero and counts ticks") {
	Ref<SceneMultiplayer> multiplayer = Link::make_multiplayer();
	NetworkClock *clock = heap_new(NetworkClock);
	Counter counter;
	clock->connect("synced", member_callable(&counter, &Counter::on_synced));
	clock->use_multiplayer(multiplayer);
	clock->set_tick_rate(100);
	REQUIRE_EQ(clock->start(), OK);
	// The offline peer is the server, so it needs no answers.
	CHECK(clock->is_synced());
	CHECK_EQ(clock->get_rtt_ms(), 0.0);
	CHECK_LT(clock->get_time(), 1.0);

	OS::get_singleton()->delay_usec(120 * MS);
	const double time = clock->get_time();
	const int64_t tick = clock->get_tick();
	CHECK_GE(time, 0.12);
	CHECK_LT(time, 2.0);
	CHECK_GE(tick, 12);
	CHECK_LE(tick, int64_t(clock->get_time() * 100.0) + 1);

	CHECK_EQ(counter.synced, 0);
	clock->notification(Entity::NOTIFICATION_INTERNAL_STEP);
	CHECK_EQ(counter.synced, 1);
	clock->notification(Entity::NOTIFICATION_INTERNAL_STEP);
	CHECK_EQ(counter.synced, 1);

	// Starting again begins from zero.
	clock->stop();
	REQUIRE_EQ(clock->start(), OK);
	CHECK_LT(clock->get_time(), time);
	heap_delete(clock);
}

TEST_CASE("[NetworkTools][Clock] A client finds the server's time over a slow link") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		Link link;
		link.open(25);
		NetworkClock *server_clock = heap_new(NetworkClock);
		NetworkClock *client_clock = heap_new(NetworkClock);
		Counter counter;
		client_clock->connect("synced", member_callable(&counter, &Counter::on_synced));
		server_clock->use_multiplayer(link.server);
		client_clock->use_multiplayer(link.client);
		client_clock->set_sync_interval(0.1);
		REQUIRE_EQ(server_clock->start(), OK);
		REQUIRE_EQ(client_clock->start(), OK);

		CHECK_FALSE(client_clock->is_synced());
		CHECK_EQ(client_clock->get_time(), 0.0);
		for (int i = 0; i < 3000 && client_clock->get_sample_count() < 5; i++) {
			link.pump();
			server_clock->notification(Entity::NOTIFICATION_INTERNAL_STEP);
			client_clock->notification(Entity::NOTIFICATION_INTERNAL_STEP);
			OS::get_singleton()->delay_usec(1000);
		}
		CHECK_GE(client_clock->get_sample_count(), 5);
		CHECK(client_clock->is_synced());
		CHECK_EQ(counter.synced, 1);

		// 25 ms in each direction is a round trip of about 50 ms.
		CHECK_GE(client_clock->get_rtt_ms(), 50.0);
		CHECK_LT(client_clock->get_rtt_ms(), 250.0);
		// Both clocks read the same machine, so the true difference is nothing.
		CHECK_LT(Math::abs(client_clock->get_time() - server_clock->get_time()), 0.05);
		CHECK_LE(Math::abs(client_clock->get_tick() - server_clock->get_tick()), 4);

		client_clock->stop();
		server_clock->stop();
		heap_delete(client_clock);
		heap_delete(server_clock);
		link.close();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

TEST_CASE("[NetworkTools][Clock] Packets of another kind are ignored") {
	Link link;
	link.open(0);
	NetworkClock *client_clock = heap_new(NetworkClock);
	client_clock->use_multiplayer(link.client);
	REQUIRE_EQ(client_clock->start(), OK);

	// A rollback packet, a short packet and a pong from nobody are all dropped.
	Vector<uint8_t> rollback;
	rollback.resize(ClockMessage::PONG_SIZE);
	rollback.fill(0);
	rollback.write[0] = 0xB7;
	link.server->send_bytes(rollback, link.server->get_peer_ids()[0], MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	Vector<uint8_t> shorter;
	shorter.resize(3);
	shorter.fill(ClockMessage::MAGIC);
	link.server->send_bytes(shorter, link.server->get_peer_ids()[0], MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	for (int i = 0; i < 60; i++) {
		link.pump();
		OS::get_singleton()->delay_usec(1000);
	}
	CHECK_EQ(client_clock->get_sample_count(), 0);
	CHECK_FALSE(client_clock->is_synced());

	client_clock->stop();
	heap_delete(client_clock);
	link.close();
}

Ref<RemoteInterpolator> make_interpolator(double in_delay) {
	Ref<RemoteInterpolator> interpolator;
	interpolator.instantiate();
	interpolator->set_delay(in_delay);
	return interpolator;
}

TEST_CASE("[NetworkTools][Interpolator] The settings are checked") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.1);
	CHECK_EQ(interpolator->get_delay(), doctest::Approx(0.1));
	CHECK_EQ(interpolator->get_snap_distance(), doctest::Approx(10.0));

	MUTE_ERROR_PRINTING;
	interpolator->set_delay(-0.001);
	interpolator->set_delay(5.001);
	interpolator->set_delay(Math::NaN);
	interpolator->set_snap_distance(0.0);
	interpolator->set_snap_distance(-1.0);
	interpolator->set_snap_distance(Math::INF);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(interpolator->get_delay(), doctest::Approx(0.1));
	CHECK_EQ(interpolator->get_snap_distance(), doctest::Approx(10.0));

	interpolator->set_delay(0.0);
	interpolator->set_delay(RemoteInterpolator::MAX_DELAY);
	interpolator->set_snap_distance(0.5);
	CHECK_EQ(interpolator->get_delay(), doctest::Approx(RemoteInterpolator::MAX_DELAY));
	CHECK_EQ(interpolator->get_snap_distance(), doctest::Approx(0.5));
}

TEST_CASE("[NetworkTools][Interpolator] It draws the position the delay ago, between two heard ones") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.1);
	CHECK(interpolator->is_empty());
	CHECK_EQ(interpolator->sample(5.0), Vector3());

	interpolator->push(Vector3(0, 0, 0), 1.0);
	interpolator->push(Vector3(4, 2, -2), 1.2);
	interpolator->push(Vector3(8, 2, -2), 1.4);
	CHECK_EQ(interpolator->get_sample_count(), 3);

	// 1.2 minus the delay of 0.1 is halfway between the first two.
	const Vector3 half = interpolator->sample(1.2);
	CHECK(half.is_equal_approx(Vector3(2, 1, -1)));
	// A heard time is drawn exactly, one delay later.
	CHECK(interpolator->sample(1.3).is_equal_approx(Vector3(4, 2, -2)));
	CHECK(interpolator->sample(1.4).is_equal_approx(Vector3(6, 2, -2)));
	// The glide is the same whatever the gaps are.
	interpolator->push(Vector3(8, 2, 6), 2.4);
	CHECK(interpolator->sample(2.0).is_equal_approx(Vector3(8, 2, 2)));
}

TEST_CASE("[NetworkTools][Interpolator] It holds the ends and never guesses past what it heard") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.1);
	interpolator->push(Vector3(1, 0, 0), 2.0);
	interpolator->push(Vector3(3, 0, 0), 2.2);

	CHECK(interpolator->sample(0.0).is_equal_approx(Vector3(1, 0, 0)));
	CHECK(interpolator->sample(2.1).is_equal_approx(Vector3(1, 0, 0)));
	CHECK(interpolator->sample(2.3).is_equal_approx(Vector3(3, 0, 0)));
	CHECK(interpolator->sample(60.0).is_equal_approx(Vector3(3, 0, 0)));

	// With no delay the newest position is drawn at once.
	interpolator->set_delay(0.0);
	CHECK(interpolator->sample(2.2).is_equal_approx(Vector3(3, 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] A late or repeated update changes nothing") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.0);
	interpolator->push(Vector3(1, 0, 0), 1.0);
	interpolator->push(Vector3(2, 0, 0), 2.0);
	interpolator->push(Vector3(9, 0, 0), 2.0);
	interpolator->push(Vector3(9, 0, 0), 1.5);
	interpolator->push(Vector3(9, 0, 0), -4.0);
	CHECK_EQ(interpolator->get_sample_count(), 2);
	CHECK(interpolator->sample(2.0).is_equal_approx(Vector3(2, 0, 0)));
	CHECK(interpolator->sample(1.5).is_equal_approx(Vector3(1.5, 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] A position or time that is not finite is refused") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.0);
	interpolator->push(Vector3(1, 0, 0), 1.0);

	MUTE_ERROR_PRINTING;
	interpolator->push(Vector3(real_t(Math::NaN), 0, 0), 2.0);
	interpolator->push(Vector3(0, real_t(Math::INF), 0), 2.0);
	interpolator->push(Vector3(2, 0, 0), Math::NaN);
	interpolator->push(Vector3(2, 0, 0), Math::INF);
	const Vector3 held = interpolator->sample(Math::NaN);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(interpolator->get_sample_count(), 1);
	CHECK(held.is_equal_approx(Vector3(1, 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] A jump past the snap distance is a teleport") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.1);
	interpolator->set_snap_distance(5.0);
	interpolator->push(Vector3(0, 0, 0), 1.0);
	interpolator->push(Vector3(4, 0, 0), 1.2);
	// Exactly the snap distance is a move, not a teleport.
	interpolator->push(Vector3(9, 0, 0), 1.4);
	CHECK_EQ(interpolator->get_sample_count(), 3);

	interpolator->push(Vector3(100, 0, 0), 1.6);
	CHECK_EQ(interpolator->get_sample_count(), 1);
	// It shows the new place at once and does not slide there.
	CHECK(interpolator->sample(1.4).is_equal_approx(Vector3(100, 0, 0)));
	CHECK(interpolator->sample(1.6).is_equal_approx(Vector3(100, 0, 0)));

	interpolator->push(Vector3(102, 0, 0), 1.8);
	CHECK(interpolator->sample(1.8).is_equal_approx(Vector3(101, 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] The oldest position goes when the ring is full") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.0);
	const int total = RemoteInterpolator::CAPACITY * 2 + 5;
	for (int i = 0; i < total; i++) {
		interpolator->push(Vector3(real_t(i), 0, 0), double(i));
	}
	CHECK_EQ(interpolator->get_sample_count(), RemoteInterpolator::CAPACITY);
	// The ring wrapped twice. The oldest position held is the one that came CAPACITY pushes ago.
	const int oldest = total - RemoteInterpolator::CAPACITY;
	CHECK(interpolator->sample(0.0).is_equal_approx(Vector3(real_t(oldest), 0, 0)));
	CHECK(interpolator->sample(double(oldest) + 0.5).is_equal_approx(Vector3(real_t(oldest) + 0.5f, 0, 0)));
	CHECK(interpolator->sample(double(total) - 1.5).is_equal_approx(Vector3(real_t(total) - 1.5f, 0, 0)));
	CHECK(interpolator->sample(1000.0).is_equal_approx(Vector3(real_t(total - 1), 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] Clearing forgets every position and the ring starts again") {
	Ref<RemoteInterpolator> interpolator = make_interpolator(0.0);
	for (int i = 0; i < 40; i++) {
		interpolator->push(Vector3(real_t(i), 0, 0), double(i));
	}
	interpolator->clear();
	CHECK(interpolator->is_empty());
	CHECK_EQ(interpolator->sample(10.0), Vector3());

	// An older time is welcome again, because nothing newer is held.
	interpolator->push(Vector3(7, 0, 0), 0.5);
	CHECK_EQ(interpolator->get_sample_count(), 1);
	CHECK(interpolator->sample(0.5).is_equal_approx(Vector3(7, 0, 0)));
}

TEST_CASE("[NetworkTools][Interpolator] A script can use it") {
	Ref<RemoteInterpolator> interpolator = Object::cast_to<RemoteInterpolator>(ClassRegistry::instantiate("RemoteInterpolator"));
	REQUIRE(interpolator.is_valid());
	interpolator->call("set_delay", 0.0);
	interpolator->call("push", Vector3(0, 0, 0), 0.0);
	interpolator->call("push", Vector3(2, 0, 0), 1.0);
	const Vector3 position = interpolator->call("sample", 0.5);
	CHECK(position.is_equal_approx(Vector3(1, 0, 0)));
	CHECK_EQ(int(interpolator->call("get_sample_count")), 2);
	CHECK_FALSE(bool(interpolator->call("is_empty")));
	CHECK_EQ(double(interpolator->get("delay")), doctest::Approx(0.0));
}

} // namespace TestNetworkTools
