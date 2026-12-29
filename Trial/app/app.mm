// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The app that carries the plug-in.
#import <AppKit/AppKit.h>

int main()
{
	@autoreleasepool {
		[NSApplication sharedApplication];
		NSAlert* alert = [[NSAlert alloc] init];
		alert.messageText = @"The OpenGrip trial's effects are registered.";
		[alert runModal];
	}
}
