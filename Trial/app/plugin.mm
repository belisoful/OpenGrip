// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The entry point of the plug-in bundle. FxGrip's dynamic registrar finds the effects.
#import <FxGrip/FxGrip.h>

int main()
{
	[FxPrincipal startServicePrincipalWithDelegate:FxGripPrincipalDelegate.sharedInstance];
}
