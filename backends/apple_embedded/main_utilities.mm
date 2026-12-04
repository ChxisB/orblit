/**************************************************************************/
/*  main_utilities.mm                                                     */

#include "core/string/ustring.h"

#import <UIKit/UIKit.h>
#include <unistd.h>

#include <cstdio>

void change_to_launch_dir(char **in_args) {
	size_t len = strlen(in_args[0]);

	while (len--) {
		if (in_args[0][len] == '/') {
			break;
		}
	}

	if (len >= 0) {
		char path[512];
		memcpy(path, in_args[0], len > sizeof(path) ? sizeof(path) : len);
		path[len] = 0;
		chdir(path);
	}
}

int add_cmdline(int in_argc, char **in_args) {
	NSArray *arr = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"orblit_cmdline"];
	if (!arr) {
		return in_argc;
	}

	for (NSUInteger i = 0; i < [arr count]; i++) {
		NSString *str = [arr objectAtIndex:i];
		if (!str) {
			continue;
		}
		in_args[in_argc++] = (char *)[str cStringUsingEncoding:NSUTF8StringEncoding];
	}

	in_args[in_argc] = nullptr;

	return in_argc;
}

int process_args(int in_argc, char **in_args, char **out_args_arg) {
	for (int i = 0; i < in_argc; i++) {
		out_args_arg[i] = in_args[i];
	}
	out_args_arg[in_argc] = nullptr;
	in_argc = add_cmdline(in_argc, out_args_arg);
	return in_argc;
}
