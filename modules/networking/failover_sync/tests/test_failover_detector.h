/**************************************************************************/
/*  test_failover_detector.h                                              */

#pragma once

#include "../failover_detector.h"

#include "tests/test_macros.h"

namespace TestFailoverDetector {

constexpr int THRESHOLD = 170;

TEST_CASE("[Failover][Detector] Silence counts from the arrival of a packet") {
	FailoverDetector detector{ FailoverConfig() };
	detector.hear(1, 100);
	CHECK(detector.get_silence(1, 100) == 0);
	CHECK(detector.get_silence(1, 270) == 170);
	detector.hear(1, 250);
	CHECK(detector.get_silence(1, 270) == 20);
}

TEST_CASE("[Failover][Detector] A seat never heard has the largest silence") {
	FailoverDetector detector{ FailoverConfig() };
	CHECK(detector.get_silence(2, 0) == FailoverDetector::NEVER_HEARD);
	CHECK(detector.get_silence(-1, 0) == FailoverDetector::NEVER_HEARD);
	CHECK(detector.get_silence(FailoverConfig().players, 0) == FailoverDetector::NEVER_HEARD);
	detector.hear(FailoverConfig().players, 10);
	detector.hear(-1, 10);
	CHECK(detector.get_silence(0, 10) == FailoverDetector::NEVER_HEARD);
}

TEST_CASE("[Failover][Detector] Nobody reporting is no vote at all") {
	const FailoverDetector detector{ FailoverConfig() };
	const FailoverDetector::Votes votes = detector.count_votes(500, THRESHOLD, FailoverDetector::Subject::HOST);
	CHECK(votes.yes == 0);
	CHECK(votes.voters == 0);
	CHECK_FALSE(votes.fresh);
}

TEST_CASE("[Failover][Detector] A report older than the limit is dropped") {
	const FailoverConfig config;
	FailoverDetector detector{ config };
	detector.report(1, 100, 300, 0);
	const int64_t edge = 100 + config.report_fresh_ms;
	CHECK(detector.count_votes(edge, THRESHOLD, FailoverDetector::Subject::HOST).voters == 1);
	CHECK(detector.count_votes(edge + 1, THRESHOLD, FailoverDetector::Subject::HOST).voters == 0);
}

TEST_CASE("[Failover][Detector] A report ages by the time since it arrived") {
	FailoverDetector detector{ FailoverConfig() };
	detector.report(1, 100, 50, 0);
	CHECK(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).yes == 0);
	CHECK(detector.count_votes(134, THRESHOLD, FailoverDetector::Subject::HOST).yes == 0);
	CHECK(detector.count_votes(135, THRESHOLD, FailoverDetector::Subject::HOST).yes == 1);
}

TEST_CASE("[Failover][Detector] A voter that heard the host recently votes no but is counted") {
	FailoverDetector detector{ FailoverConfig() };
	detector.report(1, 100, 84, 0);
	detector.report(2, 100, 200, 0);
	const FailoverDetector::Votes votes = detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST);
	CHECK(votes.voters == 2);
	CHECK(votes.yes == 1);
}

TEST_CASE("[Failover][Detector] A new report from a seat replaces the old one") {
	FailoverDetector detector{ FailoverConfig() };
	detector.report(1, 100, 300, 0);
	detector.report(1, 110, 0, 0);
	const FailoverDetector::Votes votes = detector.count_votes(110, THRESHOLD, FailoverDetector::Subject::HOST);
	CHECK(votes.voters == 1);
	CHECK(votes.yes == 0);
}

TEST_CASE("[Failover][Detector] Nothing is decided unless the newest report is fresh") {
	const FailoverConfig config;
	FailoverDetector detector{ config };
	detector.report(1, 100, 300, 0);
	detector.report(2, 90, 300, 0);
	CHECK(detector.count_votes(100 + config.hearing_ms - 1, THRESHOLD, FailoverDetector::Subject::HOST).fresh);
	CHECK_FALSE(detector.count_votes(100 + config.hearing_ms, THRESHOLD, FailoverDetector::Subject::HOST).fresh);
}

TEST_CASE("[Failover][Detector] Hearing neither is one vote for the standby") {
	FailoverDetector detector{ FailoverConfig() };
	detector.report(0, 100, 300, 300);
	detector.report(1, 100, 300, 10);
	detector.report(2, 100, 10, 300);
	const FailoverDetector::Votes both = detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST_AND_SHADOW);
	CHECK(both.voters == 3);
	CHECK(both.yes == 1);
	const FailoverDetector::Votes host = detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST);
	CHECK(host.yes == 2);
}

TEST_CASE("[Failover][Detector] A report from a seat out of range or with a negative silence is safe") {
	FailoverDetector detector{ FailoverConfig() };
	detector.report(-1, 100, 300, 300);
	detector.report(FailoverConfig().players, 100, 300, 300);
	CHECK(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).voters == 0);
	detector.report(1, 100, -500, -500);
	const FailoverDetector::Votes votes = detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST);
	CHECK(votes.voters == 1);
	CHECK(votes.yes == 0);
}

TEST_CASE("[Failover][Detector] A majority needs voters, more yes than no, and a fresh report") {
	const FailoverConfig config;
	FailoverDetector detector{ config };
	CHECK_FALSE(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).has_majority());
	detector.report(1, 100, 300, 0);
	CHECK(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).has_majority());
	detector.report(2, 100, 0, 0);
	CHECK_FALSE(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).has_majority());
	detector.report(0, 100, 300, 0);
	CHECK(detector.count_votes(100, THRESHOLD, FailoverDetector::Subject::HOST).has_majority());
	CHECK_FALSE(detector.count_votes(100 + config.hearing_ms, THRESHOLD, FailoverDetector::Subject::HOST).has_majority());
}

} // namespace TestFailoverDetector
