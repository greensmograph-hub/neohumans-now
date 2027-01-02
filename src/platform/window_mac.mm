#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#import <Cocoa/Cocoa.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include "platform/platform.h"

// The only Objective-C++ file in the project: macOS offers no C++ way to open a window.

@interface NeoDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property(assign) BOOL quit;
@property(assign) BOOL lostFocus;
@end
@implementation NeoDelegate
- (BOOL)windowShouldClose:(NSWindow*)w { self.quit = YES; return NO; }
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)a { self.quit = YES; return NSTerminateCancel; }
- (void)windowDidResignKey:(NSNotification*)n { self.lostFocus = YES; }
@end

@interface NeoView : NSOpenGLView
@end
@implementation NeoView
- (BOOL)acceptsFirstResponder { return YES; }
- (void)keyDown:(NSEvent*)e {}  // handled in poll(); this stops the system beep
@end

namespace neo {
namespace {

Key mapKey(unsigned short c) {
  static const struct { unsigned short c; Key k; } t[] = {
      {0, Key::A}, {11, Key::B}, {8, Key::C}, {2, Key::D}, {14, Key::E}, {3, Key::F}, {5, Key::G}, {4, Key::H}, {34, Key::I}, {38, Key::J},
      {40, Key::K}, {37, Key::L}, {46, Key::M}, {45, Key::N}, {31, Key::O}, {35, Key::P}, {12, Key::Q}, {15, Key::R}, {1, Key::S}, {17, Key::T},
      {32, Key::U}, {9, Key::V}, {13, Key::W}, {7, Key::X}, {16, Key::Y}, {6, Key::Z}, {29, Key::Num0}, {18, Key::Num1}, {19, Key::Num2},
      {20, Key::Num3}, {21, Key::Num4}, {23, Key::Num5}, {22, Key::Num6}, {26, Key::Num7}, {28, Key::Num8}, {25, Key::Num9}, {49, Key::Space},
      {48, Key::Tab}, {36, Key::Enter}, {76, Key::Enter}, {53, Key::Escape}, {123, Key::Left}, {124, Key::Right}, {126, Key::Up}, {125, Key::Down},
      {33, Key::LBracket}, {30, Key::RBracket}, {27, Key::Minus}, {24, Key::Equals}, {43, Key::Comma}, {47, Key::Period}, {51, Key::Backspace}, {39, Key::Quote}, {122, Key::F1},
      {120, Key::F2}, {99, Key::F3}, {118, Key::F4}, {96, Key::F5}, {97, Key::F6}, {98, Key::F7}, {100, Key::F8}, {101, Key::F9}, {109, Key::F10},
      {103, Key::F11}, {111, Key::F12}};
  for (auto& e : t) if (e.c == c) return e.k;
  return Key::None;
}

class MacWindow final : public Window {
 public:
  NSWindow* win = nil;
  NeoView* view = nil;
  NeoDelegate* delegate = nil;
  int fbW = 0, fbH = 0;

  void point(NSEvent* e, float& x, float& y) {
    NSPoint p = [view convertPointToBacking:[view convertPoint:e.locationInWindow fromView:nil]];
    x = float(p.x);
    y = float(fbH - p.y);
  }
  void poll(InputState& in) override {
    @autoreleasepool {
      in.events.clear();
      for (;;) {
        NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (!e) break;
        bool forward = true;
        float x = 0, y = 0;
        switch (e.type) {
          case NSEventTypeKeyDown:
            // Cmd+Q and friends still belong to macOS; other keys are ours.
            if (e.modifierFlags & NSEventModifierFlagCommand) { if (e.keyCode == 12) in.quit = true; }
            pushKey(in, mapKey(e.keyCode), true);
            forward = false;
            break;
          case NSEventTypeKeyUp: pushKey(in, mapKey(e.keyCode), false); forward = false; break;
          case NSEventTypeFlagsChanged: {
            NSEventModifierFlags f = e.modifierFlags;
            pushKey(in, Key::CapsLock, (f & NSEventModifierFlagCapsLock) != 0);
            pushKey(in, Key::Shift, (f & NSEventModifierFlagShift) != 0);
            pushKey(in, Key::Ctrl, (f & NSEventModifierFlagControl) != 0);
            pushKey(in, Key::Alt, (f & NSEventModifierFlagOption) != 0);
            pushKey(in, Key::Cmd, (f & NSEventModifierFlagCommand) != 0);
            break;
          }
          case NSEventTypeMouseMoved: case NSEventTypeLeftMouseDragged: case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged:
            point(e, x, y);
            pushMouse(in, InputEvent::MouseMove, MouseButton::Left, x, y);
            break;
          case NSEventTypeLeftMouseDown: case NSEventTypeRightMouseDown: case NSEventTypeOtherMouseDown:
          case NSEventTypeLeftMouseUp: case NSEventTypeRightMouseUp: case NSEventTypeOtherMouseUp: {
            point(e, x, y);
            bool down = e.type == NSEventTypeLeftMouseDown || e.type == NSEventTypeRightMouseDown || e.type == NSEventTypeOtherMouseDown;
            MouseButton b = MouseButton(std::min<NSInteger>(e.buttonNumber, 2));
            // A press in the title bar belongs to the window; a release always reaches the game.
            bool inside = x >= 0 && y >= 0 && x < fbW && y < fbH;
            if (e.window == win && (inside ? down || in.buttons[int(b)] : !down && in.buttons[int(b)]))
              pushMouse(in, down ? InputEvent::MouseDown : InputEvent::MouseUp, b, x, y, int(e.clickCount));
            break;
          }
          case NSEventTypeScrollWheel: {
            float s = e.hasPreciseScrollingDeltas ? .05f : 1.f;
            pushMouse(in, InputEvent::Wheel, MouseButton::Left, 0, float(e.scrollingDeltaY) * s);
            in.events.back().wheelX = float(e.scrollingDeltaX) * s;
            break;
          }
          case NSEventTypeMagnify: pushMouse(in, InputEvent::Wheel, MouseButton::Left, 0, float(e.magnification) * 8); break;
          default: break;
        }
        if (forward) [NSApp sendEvent:e];
      }
      if (delegate.quit) in.quit = true;
      if (delegate.lostFocus) { delegate.lostFocus = NO; releaseAll(in); }
      in.focused = win.isKeyWindow;
      resize();
      in.mouseInside = in.mouseX >= 0 && in.mouseY >= 0 && in.mouseX < fbW && in.mouseY < fbH;
    }
  }
  void resize() {
    NSRect r = [view convertRectToBacking:view.bounds];
    int w = int(r.size.width), h = int(r.size.height);
    if (w != fbW || h != fbH) { fbW = w; fbH = h; [view.openGLContext update]; }
  }
  void swap() override { @autoreleasepool { [view.openGLContext flushBuffer]; } }
  void framebufferSize(int& w, int& h) const override { w = fbW; h = fbH; }
  float contentScale() const override { return float(win.backingScaleFactor); }
  void setVsync(bool on) override {
    GLint v = on ? 1 : 0;
    [view.openGLContext setValues:&v forParameter:NSOpenGLContextParameterSwapInterval];
  }
  void toggleFullscreen() override { [win toggleFullScreen:nil]; }
};
}  // namespace

void* glProc(const char* name) {
  static void* lib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
  return dlsym(lib, name);
}

Window* createWindow(const char* title, int w, int h, std::string& error) {
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    static NeoDelegate* delegate = [NeoDelegate new];
    [NSApp setDelegate:delegate];

    NSMenu* bar = [NSMenu new];
    NSMenuItem* item = [NSMenuItem new];
    [bar addItem:item];
    NSMenu* menu = [NSMenu new];
    [menu addItemWithTitle:@"Quit NeoHumans" action:@selector(terminate:) keyEquivalent:@"q"];
    item.submenu = menu;
    NSApp.mainMenu = bar;

    NSOpenGLPixelFormatAttribute attrs[] = {NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core, NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat* fmt = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
    if (!fmt) { error = "OpenGL 3.3 is not available"; return nullptr; }

    auto self = new MacWindow;
    self->delegate = delegate;
    self->win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
    self->win.releasedWhenClosed = NO;
    self->win.title = [NSString stringWithUTF8String:title];
    self->win.delegate = delegate;
    self->win.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
    self->view = [[NeoView alloc] initWithFrame:NSMakeRect(0, 0, w, h) pixelFormat:fmt];
    if (!self->view.openGLContext) { error = "could not create an OpenGL context"; delete self; return nullptr; }
    self->view.wantsBestResolutionOpenGLSurface = YES;
    self->win.contentView = self->view;
    self->win.acceptsMouseMovedEvents = YES;
    [self->win center];
    [self->win makeKeyAndOrderFront:nil];
    [self->win makeFirstResponder:self->view];
    [NSApp finishLaunching];
    [NSApp activateIgnoringOtherApps:YES];
    [self->view.openGLContext makeCurrentContext];
    self->resize();
    return self;
  }
}

std::string executableDir() {
  char buf[4096];
  uint32_t n = sizeof buf;
  if (_NSGetExecutablePath(buf, &n) != 0) return ".";
  std::string s(buf);
  return s.substr(0, s.rfind('/'));
}

}  // namespace neo
#endif
