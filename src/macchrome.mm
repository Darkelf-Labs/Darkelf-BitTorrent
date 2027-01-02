// SPDX-License-Identifier: LGPL-3.0-only
#import <Cocoa/Cocoa.h>
#include <QWidget>
#include <QColor>
#include <QPointer>
#include <QTimer>
#include <QEvent>

namespace {
class ChromeController final : public QObject {
    QPointer<QWidget> window_;
    QColor chrome_;
    QTimer settled_;
    bool transitioning_ = false;
    bool repaintPending_ = false;
    NSWindow *observed_ = nil;
    NSMutableArray *tokens_ = [[NSMutableArray alloc] init];

    void removeObservers() {
        NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
        for (id token in tokens_) [center removeObserver:token];
        [tokens_ removeAllObjects];
        [observed_ release];
        observed_ = nil;
        transitioning_ = false;
    }

    void observe(NSWindow *native) {
        if (native == observed_) return;
        removeObservers();
        observed_ = [native retain];
        if (!native) return;
        NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
        NSArray *names = @[
            NSWindowWillEnterFullScreenNotification,
            NSWindowWillExitFullScreenNotification,
            NSWindowDidEnterFullScreenNotification,
            NSWindowDidExitFullScreenNotification,
            NSWindowDidDeminiaturizeNotification,
            NSWindowDidBecomeKeyNotification,
            NSWindowDidEndLiveResizeNotification,
            NSWindowDidChangeScreenNotification
        ];
        for (NSString *name in names) {
            id token = [center addObserverForName:name object:native queue:nil
                                       usingBlock:^(NSNotification *note) {
                if ([note.name isEqualToString:NSWindowWillEnterFullScreenNotification] ||
                    [note.name isEqualToString:NSWindowWillExitFullScreenNotification]) {
                    transitioning_ = true;
                    settled_.stop();
                    refresh();
                    return;
                }
                if ([note.name isEqualToString:NSWindowDidEnterFullScreenNotification] ||
                    [note.name isEqualToString:NSWindowDidExitFullScreenNotification])
                    transitioning_ = false;
                refresh();
                schedule();
            }];
            [tokens_ addObject:token];
        }
    }

    void refresh() {
        if (!window_ || !window_->isVisible() || window_->isMinimized() ||
            !window_->effectiveWinId() || !chrome_.isValid()) return;
        @try {
            NSView *view = reinterpret_cast<NSView *>(window_->effectiveWinId());
            NSWindow *native = view.window;
            observe(native);
            if (!native) return;

            if (transitioning_ || window_->isFullScreen() ||
                (native.styleMask & NSWindowStyleMaskFullScreen)) {
                [NSAnimationContext beginGrouping];
                @try {
                    [NSAnimationContext currentContext].duration = 0;
                    [NSAnimationContext currentContext].allowsImplicitAnimation = NO;
                    native.backgroundColor = [NSColor blackColor];
                    native.titlebarAppearsTransparent = YES;
                    [native.contentView.superview setNeedsDisplay:YES];
                } @finally {
                    [NSAnimationContext endGrouping];
                }
                return;
            }
            // The color update must not animate or modify the frame. AppKit
            // owns native window geometry and Qt owns the client layout.
            NSColor *next = [NSColor colorWithSRGBRed:chrome_.redF()
                          green:chrome_.greenF() blue:chrome_.blueF() alpha:1.0];
            const bool needsAppearance = ![native.appearance.name isEqualToString:NSAppearanceNameDarkAqua];
            const bool needsTitle = native.titleVisibility != NSWindowTitleHidden;
            const bool needsTransparency = !native.titlebarAppearsTransparent;
            const bool needsColor = ![native.backgroundColor isEqual:next];
            const bool forceRepaint = repaintPending_;
            repaintPending_ = false;
            if (!needsAppearance && !needsTitle && !needsTransparency && !needsColor) {
                if (forceRepaint) [native.contentView.superview setNeedsDisplay:YES];
                return;
            }
            [NSAnimationContext beginGrouping];
            @try {
                NSAnimationContext *context = [NSAnimationContext currentContext];
                context.duration = 0;
                context.allowsImplicitAnimation = NO;
                if (needsAppearance)
                    native.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
                if (needsTitle) native.titleVisibility = NSWindowTitleHidden;
                if (needsTransparency) native.titlebarAppearsTransparent = YES;
                if (needsColor || needsAppearance || needsTransparency)
                    native.backgroundColor = next;
                [native.contentView.superview setNeedsDisplay:YES];
            } @finally {
                [NSAnimationContext endGrouping];
            }
        } @catch (NSException *exception) {
            NSLog(@"Darkelf window appearance unavailable: %@", exception.name);
        }
    }

    void schedule() {
        if (transitioning_) return;
        // One coalesced refresh after the native transition settles.
        repaintPending_ = true;
        settled_.start(0);
    }
protected:
    bool eventFilter(QObject *watched,QEvent *event) override {
        if (watched == window_.data()) {
            switch (event->type()) {
            case QEvent::Show:
            case QEvent::WindowActivate:
            case QEvent::WindowStateChange:
                schedule();
                break;
            case QEvent::WinIdChange:
                // A recreated NSWindow needs to be observed even if a
                // transition notification from the old window was lost.
                repaintPending_ = true;
                settled_.start(0);
                break;
            default: break;
            }
        }
        return QObject::eventFilter(watched,event);
    }
public:
    explicit ChromeController(QWidget *window) : QObject(window),window_(window) {
        settled_.setSingleShot(true);
        connect(&settled_,&QTimer::timeout,this,[this]{refresh();});
        window->installEventFilter(this);
    }
    ~ChromeController() override {
        removeObservers();
        [tokens_ release];
    }
    void setColor(const QColor &color) {
        if (chrome_ == color) return;
        chrome_ = color;
        refresh();
        // Qt applies the palette and stylesheet in this same event.
        // Check once on the next event-loop pass, not with repeated timers.
        if(!transitioning_)settled_.start(0);
    }
};
}

void darkelfWindowChrome(QWidget *window,const QColor &chrome) {
    static QPointer<ChromeController> controller;
    if (!window) return;
    if (!controller || controller->parent() != window) {
        if (controller) delete controller.data();
        controller = new ChromeController(window);
    }
    controller->setColor(chrome);
}

// Copyright Darkelf Shadow CE contributors.
// Adapted for Darkelf BitTorrent (LGPL-3.0-only).
// SPDX-License-Identifier: LGPL-3.0-only

#import <AppKit/AppKit.h>
#include <QtGui/QColor>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <cmath>
#define API extern "C" __attribute__((visibility("default")))
using MenuCallback = void (*)(int);
static MenuCallback callback = nullptr;
static NSMenu *bitTorrentMenu = nil;
static NSMenu *originalMenu = nil;
static NSMenuItem *installedItem = nil;
static NSString *originalTitle = nil;
static NSColor *accent = nil;
static bool ready() { auto *app = QApplication::instance(); return app && QThread::currentThread() == app->thread() && [NSThread isMainThread]; }
@interface BitTorrentMenuTarget : NSObject
- (void)activate:(id)sender;
@end
@implementation BitTorrentMenuTarget
- (void)activate:(id)sender { NSInteger tag = [sender tag]; if (tag == 8) [NSApp hide:nil]; else if (tag == 9) [NSApp hideOtherApplications:nil]; else if (callback) callback((int)tag); }
@end
static BitTorrentMenuTarget *target = nil;
@interface BitTorrentAccentRow : NSView {
    NSString *label;
    BOOL hovered;
}
- (instancetype)initWithTitle:(NSString *)title;
- (void)clearHover;
@end
static BitTorrentAccentRow *activeRow = nil;
@implementation BitTorrentAccentRow
- (instancetype)initWithTitle:(NSString *)title {
    if ((self = [super initWithFrame:NSMakeRect(0,0,270,29)])) { label = [title copy]; hovered = NO; [self setAccessibilityLabel:title]; [self setAccessibilityRole:NSAccessibilityButtonRole]; }
    return self;
}
- (void)dealloc { if (activeRow == self) activeRow = nil; [label release]; [super dealloc]; }
- (BOOL)isFlipped { return YES; }
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea *area in [[self.trackingAreas copy] autorelease]) [self removeTrackingArea:area];
    NSTrackingArea *area = [[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseEnteredAndExited|NSTrackingMouseMoved|NSTrackingActiveAlways|NSTrackingInVisibleRect owner:self userInfo:nil];
    [self addTrackingArea:area]; [area release];
}
- (void)clearHover { hovered = NO; if (activeRow == self) activeRow = nil; [self setNeedsDisplay:YES]; }
- (void)activateHover { if (activeRow && activeRow != self) [activeRow clearHover]; activeRow = self; hovered = YES; [self setNeedsDisplay:YES]; }
- (void)mouseEntered:(NSEvent *)event { (void)event; [self activateHover]; }
- (void)mouseMoved:(NSEvent *)event { (void)event; [self activateHover]; }
- (void)mouseExited:(NSEvent *)event { (void)event; [self clearHover]; }
- (void)viewWillMoveToWindow:(NSWindow *)window { [self clearHover]; [super viewWillMoveToWindow:window]; }
- (void)drawRect:(NSRect)rect {
    (void)rect;
    if (hovered) { [(accent ? accent : NSColor.controlAccentColor) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds,5,2) xRadius:7 yRadius:7] fill]; }
    NSColor *fg = NSColor.labelColor;
    if (hovered) { NSColor *rgb = [(accent ? accent : NSColor.controlAccentColor) colorUsingColorSpace:NSColorSpace.sRGBColorSpace]; auto linear = [](CGFloat value) -> double { return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4); }; const double luminance = 0.2126*linear(rgb.redComponent)+0.7152*linear(rgb.greenComponent)+0.0722*linear(rgb.blueComponent); fg = luminance > 0.179 ? NSColor.blackColor : NSColor.whiteColor; }
    [label drawAtPoint:NSMakePoint(15,6) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:14],NSForegroundColorAttributeName:fg}];
    NSMenuItem *item = self.enclosingMenuItem;
    NSString *key = item.keyEquivalent;
    if (key.length) {
        NSString *prefix = (item.keyEquivalentModifierMask & NSEventModifierFlagOption) ? @"⌥⌘" : @"⌘";
        NSString *shortcut = [prefix stringByAppendingString:key.uppercaseString];
        NSDictionary *attrs = @{NSFontAttributeName:[NSFont systemFontOfSize:12],NSForegroundColorAttributeName:hovered ? fg : NSColor.secondaryLabelColor};
        [shortcut drawAtPoint:NSMakePoint(self.bounds.size.width-15-[shortcut sizeWithAttributes:attrs].width,7) withAttributes:attrs];
    }
}
- (BOOL)accessibilityPerformPress { NSMenuItem *item = self.enclosingMenuItem; if (!item || !item.enabled) return NO; NSInteger tag = item.tag; [self clearHover]; [item.menu cancelTracking]; if (tag == 8) [NSApp performSelector:@selector(hide:) withObject:nil afterDelay:0]; else if (tag == 9) [NSApp performSelector:@selector(hideOtherApplications:) withObject:nil afterDelay:0]; else if (callback) callback((int)tag); return YES; }
- (void)mouseUp:(NSEvent *)event { if (NSPointInRect([self convertPoint:event.locationInWindow fromView:nil],self.bounds)) [self accessibilityPerformPress]; }
@end
static void restoreMenu() {
    if (installedItem && installedItem.submenu == bitTorrentMenu) { installedItem.submenu = originalMenu; installedItem.title = originalTitle; }
    [installedItem release]; installedItem = nil;
    [originalMenu release]; originalMenu = nil;
    [originalTitle release]; originalTitle = nil;
}
static void addItem(NSString *title, int tag, NSString *key, bool custom) {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:@selector(activate:) keyEquivalent:key];
    item.target = target; item.tag = tag;
    if (custom) { BitTorrentAccentRow *row = [[BitTorrentAccentRow alloc] initWithTitle:title]; item.view = row; [row release]; }
    [bitTorrentMenu addItem:item]; [item release];
}
API int darkelfBtAppMenu_install(MenuCallback cb) noexcept {
    @autoreleasepool { @try {
        if (!ready() || !cb || !NSApp.mainMenu || NSApp.mainMenu.numberOfItems == 0) return 0;
        callback = cb;
        NSMenuItem *item = [NSApp.mainMenu itemAtIndex:0];
        if (item == installedItem && item.submenu == bitTorrentMenu) return 1;
        restoreMenu();
        if (!bitTorrentMenu) {
            target = [[BitTorrentMenuTarget alloc] init];
            bitTorrentMenu = [[NSMenu alloc] initWithTitle:@"Darkelf BitTorrent"];
            bitTorrentMenu.autoenablesItems = NO;
            addItem(@"About Darkelf BitTorrent",1,@"",true);
            addItem(@"Settings…",2,@",",true);
            [bitTorrentMenu addItem:NSMenuItem.separatorItem];
            addItem(@"License & Attribution",3,@"",true);
            addItem(@"GitHub Repository",5,@"",true);
            [bitTorrentMenu addItem:NSMenuItem.separatorItem];
            addItem(@"Hide Darkelf BitTorrent",8,@"h",true);
            addItem(@"Hide Others",9,@"h",true);
            [bitTorrentMenu.itemArray.lastObject setKeyEquivalentModifierMask:NSEventModifierFlagCommand|NSEventModifierFlagOption];
            [bitTorrentMenu addItem:NSMenuItem.separatorItem];
            addItem(@"Quit Darkelf BitTorrent",6,@"q",true);
        }
        installedItem = [item retain]; originalMenu = [item.submenu retain]; originalTitle = [item.title copy];
        item.title = @"Darkelf BitTorrent"; item.submenu = bitTorrentMenu;
        return 1;
    } @catch (NSException *e) { (void)e; return 0; } }
}
API int darkelfBtAppMenu_accent(const char *hex) noexcept {
    @autoreleasepool { @try {
        if (!ready() || !hex) return 0;
        QColor c(QString::fromUtf8(hex)); if (!c.isValid()) return 0;
        NSColor *next = [NSColor colorWithSRGBRed:c.redF() green:c.greenF() blue:c.blueF() alpha:1];
        [next retain]; [accent release]; accent = next;
        for (NSMenuItem *item in bitTorrentMenu.itemArray) [item.view setNeedsDisplay:YES];
        return 1;
    } @catch (NSException *e) { (void)e; return 0; } }
}
API int darkelfBtAppMenu_count() noexcept { return ready() && installedItem.submenu == bitTorrentMenu && bitTorrentMenu ? (int)bitTorrentMenu.numberOfItems : 0; }
API void darkelfBtAppMenu_uninstall() noexcept {
    @autoreleasepool { @try { if (!ready()) return; callback = nullptr; if (activeRow) [activeRow clearHover]; restoreMenu(); [bitTorrentMenu release]; bitTorrentMenu = nil; [target release]; target = nil; [accent release]; accent = nil; } @catch (NSException *e) { (void)e; } }
}
