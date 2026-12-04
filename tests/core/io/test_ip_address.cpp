/**************************************************************************/
/*  test_ip_address.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ip_address)

#include "core/io/ip_address.h"

namespace TestIPAddress {

// The parsers are protected, so this subclass is the way in.
struct IPProbe : public IPAddress {
	static bool parses_as_v4(const char *in_text) {
		uint8_t octets[4];
		return _parse_ipv4(String::utf8(in_text), 0, octets);
	}

	static bool parses_as_v6(const char *in_text) {
		IPAddress scratch;
		return _parse_ipv6(String::utf8(in_text), scratch);
	}
};

// INCONSISTENT means the parsers and the validity queries disagree about the text.
enum class AddressKind {
	INVALID,
	IPV4,
	IPV6,
	WILDCARD,
	INCONSISTENT,
};

// Asks every way the class has to judge a text and folds the answers into one kind.
AddressKind classify(const char *in_text) {
	MUTE_ERROR_PRINTING;
	const bool as_v4 = IPProbe::parses_as_v4(in_text);
	const bool as_v6 = IPProbe::parses_as_v6(in_text);
	const bool listed_valid = IPAddress::is_valid_ip_address(String::utf8(in_text));
	const IPAddress address(in_text);
	UNMUTE_ERROR_PRINTING;

	const bool valid = listed_valid && address.is_valid();
	if (address.is_wildcard()) {
		return (!as_v4 && !as_v6 && !listed_valid && !address.is_valid()) ? AddressKind::WILDCARD : AddressKind::INCONSISTENT;
	}
	if (as_v4 && !as_v6 && valid) {
		return AddressKind::IPV4;
	}
	if (as_v6 && !as_v4 && valid) {
		return AddressKind::IPV6;
	}
	if (!as_v4 && !as_v6 && !listed_valid && !address.is_valid()) {
		return AddressKind::INVALID;
	}
	return AddressKind::INCONSISTENT;
}

struct KindRow {
	const char *text;
	AddressKind kind;
};

void expect_kinds(std::initializer_list<KindRow> in_rows) {
	for (const KindRow &row : in_rows) {
		CHECK_MESSAGE((classify(row.text) == row.kind), vformat("The text '%s' is judged wrongly.", row.text));
	}
}

// Octets in the order they are written. An address stores them as bytes, so no byte swap is involved.
struct OctetRow {
	const char *text;
	uint8_t octets[4];
};

// Groups in the order they are written. The address stores each group big endian.
struct GroupRow {
	const char *text;
	uint16_t groups[8];
};

TEST_CASE("[IPAddress] A star is the wildcard and no other text is") {
	expect_kinds({
			{ "*", AddressKind::WILDCARD },
			{ "", AddressKind::INVALID },
			{ " ", AddressKind::INVALID },
			{ "not an ip", AddressKind::INVALID },
			{ "surely.not:an:ip", AddressKind::INVALID },
	});
}

TEST_CASE("[IPAddress] The all-zero addresses are valid and not wildcards") {
	expect_kinds({
			{ "::", AddressKind::IPV6 },
			{ "0.0.0.0", AddressKind::IPV4 },
	});
}

TEST_CASE("[IPAddress] Dotted quads with four octets from 0 to 255 are IPv4") {
	expect_kinds({
			{ "127.0.0.1", AddressKind::IPV4 },
			{ "10.20.30.40", AddressKind::IPV4 },
			{ "192.168.1.254", AddressKind::IPV4 },
			{ "255.255.255.255", AddressKind::IPV4 },
	});
}

TEST_CASE("[IPAddress] Dotted text with spaces, bad octets or wrong counts is not IPv4") {
	expect_kinds({
			{ " 127.0.0.1", AddressKind::INVALID },
			{ "127.0.0.1 ", AddressKind::INVALID },
			{ " 127.0.0.1 ", AddressKind::INVALID },
			{ "127.0.0.-1", AddressKind::INVALID },
			{ "127.0.0.256", AddressKind::INVALID },
			{ "300.0.0.1", AddressKind::INVALID },
			{ "127.0.0.", AddressKind::INVALID },
			{ "127.0.1", AddressKind::INVALID },
			{ ".0.0.1", AddressKind::INVALID },
			{ "127.0.0.1.", AddressKind::INVALID },
			{ ".127.0.0.1", AddressKind::INVALID },
			{ "0.127.0.0.1", AddressKind::INVALID },
			{ "127.0.0.1.0", AddressKind::INVALID },
			{ ".....", AddressKind::INVALID },
			{ "....", AddressKind::INVALID },
			{ "...", AddressKind::INVALID },
			{ "..", AddressKind::INVALID },
			{ ".", AddressKind::INVALID },
	});
}

TEST_CASE("[IPAddress] An IPv4 address keeps its octets in written order") {
	const OctetRow rows[] = {
		{ "127.0.0.1", { 127, 0, 0, 1 } },
		{ "10.20.30.40", { 10, 20, 30, 40 } },
		{ "255.0.0.0", { 255, 0, 0, 0 } },
		{ "0.255.0.0", { 0, 255, 0, 0 } },
		{ "0.0.255.0", { 0, 0, 255, 0 } },
		{ "0.0.0.255", { 0, 0, 0, 255 } },
		{ "1.0.0.0", { 1, 0, 0, 0 } },
		{ "0.0.1.0", { 0, 0, 1, 0 } },
	};

	for (const OctetRow &row : rows) {
		CHECK_MESSAGE((classify(row.text) == AddressKind::IPV4), vformat("The text '%s' is not seen as IPv4.", row.text));
		CHECK_MESSAGE((memcmp(IPAddress(row.text).get_ipv4(), row.octets, 4) == 0), vformat("The octets of '%s' are wrong.", row.text));
	}
}

TEST_CASE("[IPAddress] Colon groups that fit in eight places are IPv6") {
	expect_kinds({
			{ "::", AddressKind::IPV6 },
			{ "::1", AddressKind::IPV6 },
			{ "::1:1", AddressKind::IPV6 },
			{ "::1:1:1", AddressKind::IPV6 },
			{ "::1:1:1:1", AddressKind::IPV6 },
			{ "::1:1:1:1:1", AddressKind::IPV6 },
			{ "::1:1:1:1:1:1", AddressKind::IPV6 },
			{ "::1:1:1:1:1:1:1", AddressKind::IPV6 },
			{ "1:1:1:1:1:1:1:1", AddressKind::IPV6 },
			{ "1:1:1:1:1:1:1::", AddressKind::IPV6 },
			{ "1:1:1:1:1:1::", AddressKind::IPV6 },
			{ "1:1:1:1:1::", AddressKind::IPV6 },
			{ "1:1:1:1::", AddressKind::IPV6 },
			{ "1:1:1::", AddressKind::IPV6 },
			{ "1:1::", AddressKind::IPV6 },
			{ "1::", AddressKind::IPV6 },
	});
}

TEST_CASE("[IPAddress] The double colon may sit anywhere inside the groups") {
	expect_kinds({
			{ "1::1:1:1:1:1:1", AddressKind::IPV6 },
			{ "1:1::1:1:1:1:1", AddressKind::IPV6 },
			{ "1:1:1::1:1:1:1", AddressKind::IPV6 },
			{ "1:1:1:1::1:1:1", AddressKind::IPV6 },
			{ "1:1:1:1:1::1:1", AddressKind::IPV6 },
			{ "1:1:1:1:1:1::1", AddressKind::IPV6 },
	});
}

TEST_CASE("[IPAddress] IPv6 digits are valid in either letter case") {
	expect_kinds({
			{ "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", AddressKind::IPV6 },
			{ "FFFF:FFFF:FFFF:FFFF:FFFF:FFFF:FFFF:FFFF", AddressKind::IPV6 },
			{ "aBcD:0:0:0:0:0:0:ef01", AddressKind::IPV6 },
			{ "::ffff", AddressKind::IPV6 },
			{ "::FFFF", AddressKind::IPV6 },
			{ "ffff::", AddressKind::IPV6 },
			{ "FFFF::", AddressKind::IPV6 },
	});
}

TEST_CASE("[IPAddress] An IPv4 tail after ffff is accepted when the leading groups are zero") {
	expect_kinds({
			{ "::ffff:127.0.0.1", AddressKind::IPV6 },
			{ "::FFFF:127.0.0.1", AddressKind::IPV6 },
			{ "0::ffff:127.0.0.1", AddressKind::IPV6 },
			{ "0:0::ffff:127.0.0.1", AddressKind::IPV6 },
			{ "0:0:0::ffff:127.0.0.1", AddressKind::IPV6 },
			{ "0:0:0:0::ffff:127.0.0.1", AddressKind::IPV6 },
			{ "0:0:0:0:0:ffff:127.0.0.1", AddressKind::IPV6 },
	});
}

TEST_CASE("[IPAddress] A last group without dots is read as hex, not as a mapped address") {
	expect_kinds({ { "::ffff:127", AddressKind::IPV6 } });
}

TEST_CASE("[IPAddress] Colon text with spaces, bad digits or wrong counts is not IPv6") {
	expect_kinds({
			{ " ::", AddressKind::INVALID },
			{ ":: ", AddressKind::INVALID },
			{ "::-0", AddressKind::INVALID },
			{ "1:1:1:1:1:1:1:g", AddressKind::INVALID },
			{ "12345::", AddressKind::INVALID },
			{ " 1:1:1:1:1:1:1:1", AddressKind::INVALID },
			{ "1:1:1:1:1:1:1:1 ", AddressKind::INVALID },
			{ " 1:1:1:1:1:1:1:1 ", AddressKind::INVALID },
			{ "1:1:1:1:1:1:1:1:1", AddressKind::INVALID },
			{ "1:1:1:1:1:1:1:1::", AddressKind::INVALID },
			{ "::1:1:1:1:1:1:1:1", AddressKind::INVALID },
			{ "::1::1", AddressKind::INVALID },
			{ ":", AddressKind::INVALID },
			{ ":::", AddressKind::INVALID },
			{ "::::", AddressKind::INVALID },
			{ ":::::", AddressKind::INVALID },
			{ "::::::", AddressKind::INVALID },
			{ ":::::::", AddressKind::INVALID },
			{ "::::::::", AddressKind::INVALID },
	});
}

TEST_CASE("[IPAddress] An IPv4 tail is rejected unless it follows ffff after zero groups") {
	expect_kinds({
			{ "1::ffff:127.0.0.1", AddressKind::INVALID },
			{ "::1:ffff:127.0.0.1", AddressKind::INVALID },
			{ "::ffff:127.0.256.1", AddressKind::INVALID },
			{ "::ffff:127.0.0.256", AddressKind::INVALID },
			{ "::ffff:256.0.0.1", AddressKind::INVALID },
			{ "::ffff:127.0.0.1.1", AddressKind::INVALID },
			{ "::ffff:127.0.0.1.", AddressKind::INVALID },
			{ "::ffff:127.0.0.", AddressKind::INVALID },
			{ "::ffff:127.0.0", AddressKind::INVALID },
			{ "::ffff:127.0.", AddressKind::INVALID },
			{ "::ffff:127.0", AddressKind::INVALID },
			{ "::ffff:127.", AddressKind::INVALID },
			{ "::ffff:", AddressKind::INVALID },
	});
}

TEST_CASE("[IPAddress] An IPv6 address keeps its groups in written order") {
	const GroupRow rows[] = {
		{ "::1", { 0, 0, 0, 0, 0, 0, 0, 1 } },
		{ "::2:3", { 0, 0, 0, 0, 0, 0, 2, 3 } },
		{ "::1:1:1:1:1:1:1", { 0, 1, 1, 1, 1, 1, 1, 1 } },
		{ "1:2:3:4:5:6:7:8", { 1, 2, 3, 4, 5, 6, 7, 8 } },
		{ "1:1:1:1:1:1:1::", { 1, 1, 1, 1, 1, 1, 1, 0 } },
		{ "1:1::", { 1, 1, 0, 0, 0, 0, 0, 0 } },
		{ "1::", { 1, 0, 0, 0, 0, 0, 0, 0 } },
		{ "1::1", { 1, 0, 0, 0, 0, 0, 0, 1 } },
		{ "1:1:1:1:1::1", { 1, 1, 1, 1, 1, 0, 0, 1 } },
		{ "1:1:1::1:1:1", { 1, 1, 1, 0, 0, 1, 1, 1 } },
		{ "1::1:1:1:1:1", { 1, 0, 0, 1, 1, 1, 1, 1 } },
		{ "ffff::", { 0xFFFF, 0, 0, 0, 0, 0, 0, 0 } },
		{ "::ffff", { 0, 0, 0, 0, 0, 0, 0, 0xFFFF } },
		{ "::fffe:0", { 0, 0, 0, 0, 0, 0, 0xFFFE, 0 } },
		{ "0:fffe::", { 0, 0xFFFE, 0, 0, 0, 0, 0, 0 } },
		{ "::ffff:127.0.0.1", { 0, 0, 0, 0, 0, 0xFFFF, 0x7F00, 1 } },
		{ "0:0:0:0::ffff:10.20.30.40", { 0, 0, 0, 0, 0, 0xFFFF, 0x0A14, 0x1E28 } },
		{ "0:0:0:0:0:ffff:127.0.0.1", { 0, 0, 0, 0, 0, 0xFFFF, 0x7F00, 1 } },
	};

	for (const GroupRow &row : rows) {
		uint8_t expected[16];
		for (int i = 0; i < 8; i++) {
			expected[2 * i] = uint8_t(row.groups[i] >> 8);
			expected[2 * i + 1] = uint8_t(row.groups[i] & 0xFF);
		}
		CHECK_MESSAGE((classify(row.text) == AddressKind::IPV6), vformat("The text '%s' is not seen as IPv6.", row.text));
		CHECK_MESSAGE((memcmp(IPAddress(row.text).get_ipv6(), expected, 16) == 0), vformat("The groups of '%s' are wrong.", row.text));
	}
}

} // namespace TestIPAddress
