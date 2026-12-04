/**************************************************************************/
/*  ip_address.h                                                          */

#pragma once

#include "core/string/ustring.h"

struct [[nodiscard]] _WARN_UNUSED_ IPAddress {
private:
	union {
		uint8_t field8[16];
		uint16_t field16[8];
		uint32_t field32[4];
	};

	enum {
		IPV4_MAX_STRING_LENGTH = 16,
		IPV6_MAX_STRING_LENGTH = 40,
	};

	bool valid;
	bool wildcard;

protected:
	static bool _parse_ipv6(const String &in_string_arg, IPAddress &out_ip);
	static bool _parse_ipv4(const String &in_string_arg, int in_start, uint8_t *out_dest);

public:
	//operator Variant() const;
	bool operator==(const IPAddress &in_ip) const {
		if (in_ip.valid != valid) {
			return false;
		}
		if (!valid) {
			return false;
		}
		for (int i = 0; i < 4; i++) {
			if (field32[i] != in_ip.field32[i]) {
				return false;
			}
		}
		return true;
	}

	bool operator!=(const IPAddress &in_ip) const {
		if (in_ip.valid != valid) {
			return true;
		}
		if (!valid) {
			return true;
		}
		for (int i = 0; i < 4; i++) {
			if (field32[i] != in_ip.field32[i]) {
				return true;
			}
		}
		return false;
	}

	static bool is_valid_ip_address(const String &in_string_arg);

	void clear();
	bool is_wildcard() const { return wildcard; }
	bool is_valid() const { return valid; }
	bool is_ipv4() const;
	const uint8_t *get_ipv4() const;
	void set_ipv4(const uint8_t *in_ip);

	const uint8_t *get_ipv6() const;
	void set_ipv6(const uint8_t *in_buf_arg);

	explicit operator String() const;
	IPAddress(const String &in_string_arg);
	IPAddress(uint32_t in_a_arg, uint32_t in_b_arg, uint32_t in_c, uint32_t in_d, bool in_is_v6 = false);
	IPAddress() { clear(); }
};

// Zero-constructing IPAddress initializes field, valid, and wildcard to 0 (and thus empty).
template <>
struct is_zero_constructible<IPAddress> : std::true_type {};
