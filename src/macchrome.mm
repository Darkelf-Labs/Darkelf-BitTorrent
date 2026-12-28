// SPDX-License-Identifier: LGPL-3.0-only
#import <Cocoa/Cocoa.h>
#include <QWidget>

void darkelfWindowChrome(QWidget *window)
{
    @try {
        NSView *view = reinterpret_cast<NSView *>(window->winId());
        NSWindow *native = view.window;
        if (!native) return;
        native.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        native.titlebarAppearsTransparent = YES;
        native.titleVisibility = NSWindowTitleHidden;
        native.backgroundColor = [NSColor colorWithSRGBRed:0.063 green:0.051 blue:0.082 alpha:1.0];
    } @catch (NSException *exception) {
        NSLog(@"Darkelf window appearance unavailable: %@", exception.name);
    }
}
