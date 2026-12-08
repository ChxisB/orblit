/**************************************************************************/
/*  failover_detector.h                                                   */

#pragma once

#include "failover_config.h"

// Measures how long each seat has been quiet and counts the players who
// say the authority is dead. Time is passed in, so a test can drive it.
class FailoverDetector final {
public:
	// Whose silence a vote is about.
	enum class Subject : uint8_t {
		HOST,
		HOST_AND_SHADOW,
	};

	struct Votes {
		int yes = 0;
		// Players whose report is still young enough to count.
		int voters = 0;
		// The newest counted report is young enough to decide on.
		bool fresh = false;

		// More than half of the voters say yes, and the newest report is fresh.
		// No voters is not a majority, because nothing is fresh, and a tie is not one either.
		bool has_majority() const { return fresh && yes * 2 > voters; }
	};

	// The silence of a seat that was never heard. It is larger than any real one.
	static constexpr int64_t NEVER_HEARD = INT64_MAX / 2;

private:
	struct Report {
		bool valid = false;
		int64_t arrived_ms = 0;
		int host_silence_ms = 0;
		int shadow_silence_ms = 0;
	};

	FailoverConfig config;
	bool heard[FailoverConfig::MAX_PLAYERS] = {};
	int64_t heard_ms[FailoverConfig::MAX_PLAYERS] = {};
	Report reports[FailoverConfig::MAX_PLAYERS];

	static int64_t get_aged_silence(const Report &in_report, int64_t in_age_ms, Subject in_subject);

public:
	explicit FailoverDetector(const FailoverConfig &in_config) :
			config(in_config) {}

	// A packet from `in_seat` arrived. Silence counts from this moment, never
	// from the time it was sent, so a delayed packet cannot hide a quiet seat.
	void hear(int in_seat, int64_t in_now_ms);
	// A player says how long it has heard nothing from the host and the shadow.
	void report(int in_voter, int64_t in_now_ms, int in_host_silence_ms, int in_shadow_silence_ms);

	int64_t get_silence(int in_seat, int64_t in_now_ms) const;
	// Counts the players who say the subject is silent for at least half of
	// `in_threshold_ms` by now. The caller picks what a majority means.
	[[nodiscard]] Votes count_votes(int64_t in_now_ms, int in_threshold_ms, Subject in_subject) const;
};
