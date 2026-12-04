/**************************************************************************/
/*  foundation_helpers.mm                                                 */

#import "foundation_helpers.h"

#import "core/containers/span.h"
#import "core/string/ustring.h"

#import <CoreFoundation/CFString.h>

namespace NS {
class String;
}

namespace conv {

NSString *to_nsstring(const String &in_str) {
	return [[NSString alloc] initWithBytes:(const void *)in_str.ptr()
									length:in_str.length() * sizeof(char32_t)
								  encoding:NSUTF32LittleEndianStringEncoding];
}

NSString *to_nsstring(Span<char> in_str) {
	return [[NSString alloc] initWithBytes:(const void *)in_str.ptr()
									length:in_str.size()
								  encoding:NSASCIIStringEncoding];
}

NSString *to_nsstring(const CharString &in_str) {
	return [[NSString alloc] initWithBytes:(const void *)in_str.ptr()
									length:in_str.length()
								  encoding:NSUTF8StringEncoding];
}

String to_string(NSString *in_str) {
	CFStringRef str = (__bridge CFStringRef)in_str;
	CFStringEncoding fastest = CFStringGetFastestEncoding(str);
	// Sometimes, CFString will return a pointer to it's encoded data,
	// so we can create the string without allocating intermediate buffers.
	const char *p = CFStringGetCStringPtr(str, fastest);
	if (p) {
		switch (fastest) {
			case kCFStringEncodingASCII:
				return String::ascii(Span(p, CFStringGetLength(str)));
			case kCFStringEncodingUTF8:
				return String::utf8(p);
			case kCFStringEncodingUTF32LE:
				return String::utf32(Span((char32_t *)p, CFStringGetLength(str)));
			default:
				break;
		}
	}

	CFRange range = CFRangeMake(0, CFStringGetLength(str));
	CFIndex byte_len = 0;
	// Try to losslessly convert the string directly into a String's buffer to avoid intermediate allocations.
	CFIndex n = CFStringGetBytes(str, range, kCFStringEncodingUTF32LE, 0, NO, nil, 0, &byte_len);
	if (n == range.length) {
		String res;
		res.resize_uninitialized((byte_len / sizeof(char32_t)) + 1);
		res[n] = 0;
		n = CFStringGetBytes(str, range, kCFStringEncodingUTF32LE, 0, NO, (UInt8 *)res.ptrw(), res.length() * sizeof(char32_t), nil);
		return res;
	}

	return String::utf8(in_str.UTF8String);
}

String to_string(NS::String *in_str) {
	NSString *str = (__bridge NSString *)in_str;
	return to_string(str);
}

} //namespace conv
