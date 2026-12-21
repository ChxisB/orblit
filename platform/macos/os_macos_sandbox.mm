/**************************************************************************/
/*  os_macos_sandbox.mm                                                   */

#import "os_macos_sandbox.h"

static NSString *const bookmarks_key = @"sec_bookmarks";

NSArray *macos_stored_bookmarks() {
	return [[NSUserDefaults standardUserDefaults] arrayForKey:bookmarks_key];
}

void macos_store_bookmarks(NSArray *in_bookmarks) {
	[[NSUserDefaults standardUserDefaults] setObject:in_bookmarks forKey:bookmarks_key];
}

NSURL *macos_resolve_bookmark(id in_bookmark) {
	NSError *error = nil;
	BOOL stale = NO;
	NSURL *url = [NSURL URLByResolvingBookmarkData:in_bookmark options:NSURLBookmarkResolutionWithSecurityScope relativeToURL:nil bookmarkDataIsStale:&stale error:&error];
	return (error || stale) ? nil : url;
}
