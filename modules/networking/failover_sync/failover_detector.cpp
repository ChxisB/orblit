/**************************************************************************/
/*  failover_detector.cpp                                                 */

#include "failover_detector.h"

void FailoverDetector::hear(int in_seat, int64_t in_now_ms) {
	if (in_seat < 0 || in_seat >= config.players) {
		return;
	}
	heard[in_seat] = true;
	heard_ms[in_seat] = in_now_ms;
}

void FailoverDetector::report(int in_voter, int64_t in_now_ms, int in_host_silence_ms, int in_shadow_silence_ms) {
	if (in_voter < 0 || in_voter >= config.players) {
		return;
	}
	Report &slot = reports[in_voter];
	slot.valid = true;
	slot.arrived_ms = in_now_ms;
	slot.host_silence_ms = MAX(0, in_host_silence_ms);
	slot.shadow_silence_ms = MAX(0, in_shadow_silence_ms);
}

int64_t FailoverDetector::get_silence(int in_seat, int64_t in_now_ms) const {
	if (in_seat < 0 || in_seat >= config.players || !heard[in_seat]) {
		return NEVER_HEARD;
	}
	return MAX<int64_t>(0, in_now_ms - heard_ms[in_seat]);
}

int64_t FailoverDetector::get_aged_silence(const Report &in_report, int64_t in_age_ms, Subject in_subject) {
	const int silence = in_subject == Subject::HOST ? in_report.host_silence_ms : MIN(in_report.host_silence_ms, in_report.shadow_silence_ms);
	return silence + in_age_ms;
}

FailoverDetector::Votes FailoverDetector::count_votes(int64_t in_now_ms, int in_threshold_ms, Subject in_subject) const {
	Votes votes;
	int64_t newest_age_ms = INT64_MAX;
	for (int i = 0; i < config.players; i++) {
		const int64_t age_ms = MAX<int64_t>(0, in_now_ms - reports[i].arrived_ms);
		if (!reports[i].valid || age_ms > config.report_fresh_ms) {
			continue;
		}
		votes.voters++;
		newest_age_ms = MIN(newest_age_ms, age_ms);
		// A voter must have been quiet for half the threshold itself, so one stale
		// report cannot out-vote players that just heard the authority.
		if (get_aged_silence(reports[i], age_ms, in_subject) * 2 >= in_threshold_ms) {
			votes.yes++;
		}
	}
	votes.fresh = votes.voters > 0 && newest_age_ms < config.hearing_ms;
	return votes;
}
