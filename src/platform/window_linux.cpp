#if defined(__linux__)
#include "platform/platform.h"  // before X11, whose macros clash with Key::None
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>
#include <unistd.h>
#include <climits>
#include <cmath>
#undef None

// GLX is loaded by hand so that building needs only the X11 headers.
typedef struct __GLXcontextRec* GLXContext;
typedef struct __GLXFBConfigRec* GLXFBConfig;
namespace {
struct Glx {
  void* lib = nullptr;
  void* (*getProc)(const unsigned char*) = nullptr;
  GLXFBConfig* (*chooseFB)(Display*, int, const int*, int*) = nullptr;
  XVisualInfo* (*visual)(Display*, GLXFBConfig) = nullptr;
  int (*makeCurrent)(Display*, XID, GLXContext) = nullptr;
  void (*swap)(Display*, XID) = nullptr;
  GLXContext (*createAttribs)(Display*, GLXFBConfig, GLXContext, int, const int*) = nullptr;
  void (*swapInterval)(Display*, XID, int) = nullptr;
  template <class F> void sym(F& f, const char* n) { f = reinterpret_cast<F>(dlsym(lib, n)); }
  template <class F> void ext(F& f, const char* n) { f = reinterpret_cast<F>(getProc(reinterpret_cast<const unsigned char*>(n))); }
} glx;
}  // namespace

namespace neo {
namespace {

Key mapKey(KeySym s) {
  if (s >= XK_a && s <= XK_z) return Key(int(Key::A) + int(s - XK_a));
  if (s >= XK_0 && s <= XK_9) return Key(int(Key::Num0) + int(s - XK_0));
  if (s >= XK_F1 && s <= XK_F12) return Key(int(Key::F1) + int(s - XK_F1));
  switch (s) {
    case XK_space: return Key::Space; case XK_Tab: case XK_ISO_Left_Tab: return Key::Tab;
    case XK_Return: case XK_KP_Enter: return Key::Enter; case XK_Escape: return Key::Escape;
    case XK_Left: return Key::Left; case XK_Right: return Key::Right; case XK_Up: return Key::Up; case XK_Down: return Key::Down;
    case XK_bracketleft: return Key::LBracket; case XK_bracketright: return Key::RBracket;
    case XK_minus: case XK_KP_Subtract: return Key::Minus; case XK_equal: case XK_KP_Add: return Key::Equals;
    case XK_comma: return Key::Comma; case XK_period: return Key::Period;
    case XK_BackSpace: return Key::Backspace; case XK_apostrophe: return Key::Quote;
    case XK_Caps_Lock: return Key::CapsLock;
    case XK_Shift_L: case XK_Shift_R: return Key::Shift; case XK_Control_L: case XK_Control_R: return Key::Ctrl;
    case XK_Alt_L: case XK_Alt_R: return Key::Alt; case XK_Super_L: case XK_Super_R: return Key::Cmd;
  }
  return Key::None;
}

class LinuxWindow final : public Window {
 public:
  Display* d = nullptr;
  ::Window w = 0;
  GLXContext ctx = nullptr;
  Atom wmDelete = 0;
  int width = 0, height = 0;
  Time lastClick = 0;
  int clickCount = 0;
  float lastX = 0, lastY = 0;
  bool full = false;

  ~LinuxWindow() override {
    if (d) { glx.makeCurrent(d, 0, nullptr); if (w) XDestroyWindow(d, w); XCloseDisplay(d); }
  }
  void poll(InputState& in) override {
    in.events.clear();
    while (XPending(d)) {
      XEvent e;
      XNextEvent(d, &e);
      switch (e.type) {
        case ConfigureNotify: width = e.xconfigure.width; height = e.xconfigure.height; break;
        case ClientMessage: if (Atom(e.xclient.data.l[0]) == wmDelete) in.quit = true; break;
        case KeyPress: case KeyRelease: pushKey(in, mapKey(XkbKeycodeToKeysym(d, KeyCode(e.xkey.keycode), 0, 0)), e.type == KeyPress); break;
        case MotionNotify: pushMouse(in, InputEvent::MouseMove, MouseButton::Left, float(e.xmotion.x), float(e.xmotion.y)); in.mouseInside = true; break;
        case ButtonPress: case ButtonRelease: {
          float x = float(e.xbutton.x), y = float(e.xbutton.y);
          unsigned b = e.xbutton.button;
          if (b >= 4 && b <= 7) {
            if (e.type == ButtonPress) { pushMouse(in, InputEvent::Wheel, MouseButton::Left, 0, b == 4 ? 1.f : b == 5 ? -1.f : 0.f); in.events.back().wheelX = b == 6 ? -1.f : b == 7 ? 1.f : 0.f; }
            break;
          }
          if (b < 1 || b > 3) break;
          MouseButton mb = b == 1 ? MouseButton::Left : b == 3 ? MouseButton::Right : MouseButton::Middle;
          if (e.type == ButtonPress) {
            bool near = e.xbutton.time - lastClick < 350 && std::abs(x - lastX) < 6 && std::abs(y - lastY) < 6;
            clickCount = near ? clickCount + 1 : 1;
            lastClick = e.xbutton.time; lastX = x; lastY = y;
          }
          pushMouse(in, e.type == ButtonPress ? InputEvent::MouseDown : InputEvent::MouseUp, mb, x, y, clickCount);
          break;
        }
        case EnterNotify: in.mouseInside = true; break;
        case LeaveNotify: in.mouseInside = false; break;
        case FocusIn: in.focused = true; break;
        case FocusOut: in.focused = false; releaseAll(in); break;
      }
    }
  }
  void swap() override { glx.swap(d, w); }
  void framebufferSize(int& ww, int& hh) const override { ww = width; hh = height; }
  float contentScale() const override { return 1; }
  void setVsync(bool on) override { if (glx.swapInterval) glx.swapInterval(d, w, on ? 1 : 0); }
  void toggleFullscreen() override {
    full = !full;
    XEvent e{};
    e.type = ClientMessage;
    e.xclient.window = w;
    e.xclient.message_type = XInternAtom(d, "_NET_WM_STATE", False);
    e.xclient.format = 32;
    e.xclient.data.l[0] = full;
    e.xclient.data.l[1] = long(XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False));
    XSendEvent(d, DefaultRootWindow(d), False, SubstructureNotifyMask | SubstructureRedirectMask, &e);
  }
};
}  // namespace

void* glProc(const char* name) { return glx.getProc(reinterpret_cast<const unsigned char*>(name)); }

Window* createWindow(const char* title, int w, int h, std::string& error) {
  glx.lib = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
  if (!glx.lib) { error = "libGL.so.1 not found; install your graphics driver"; return nullptr; }
  glx.sym(glx.getProc, "glXGetProcAddressARB");
  glx.sym(glx.chooseFB, "glXChooseFBConfig");
  glx.sym(glx.visual, "glXGetVisualFromFBConfig");
  glx.sym(glx.makeCurrent, "glXMakeCurrent");
  glx.sym(glx.swap, "glXSwapBuffers");
  if (!glx.getProc || !glx.chooseFB) { error = "libGL has no GLX 1.3"; return nullptr; }
  glx.ext(glx.createAttribs, "glXCreateContextAttribsARB");
  glx.ext(glx.swapInterval, "glXSwapIntervalEXT");

  auto win = new LinuxWindow;
  Display* d = win->d = XOpenDisplay(nullptr);
  if (!d) { error = "cannot open the X display"; delete win; return nullptr; }
  const int fb[] = {0x8012, True, 0x8010, 1, 0x8011, 1, 5, True, 8, 8, 9, 8, 10, 8, 0};  // X_RENDERABLE, DRAWABLE=WINDOW, RENDER=RGBA, DOUBLEBUFFER, 8:8:8
  int n = 0;
  GLXFBConfig* cfg = glx.chooseFB(d, DefaultScreen(d), fb, &n);
  if (!cfg || !n) { error = "no suitable display mode"; delete win; return nullptr; }
  XVisualInfo* vi = glx.visual(d, cfg[0]);
  XSetWindowAttributes a{};
  a.colormap = XCreateColormap(d, RootWindow(d, vi->screen), vi->visual, AllocNone);
  a.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | EnterWindowMask | LeaveWindowMask | FocusChangeMask;
  win->w = XCreateWindow(d, RootWindow(d, vi->screen), 0, 0, unsigned(w), unsigned(h), 0, vi->depth, InputOutput, vi->visual, CWColormap | CWEventMask, &a);
  win->width = w; win->height = h;
  XStoreName(d, win->w, title);
  win->wmDelete = XInternAtom(d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(d, win->w, &win->wmDelete, 1);
  XMapWindow(d, win->w);
  XkbSetDetectableAutoRepeat(d, True, nullptr);
  const int attr[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};  // 3.3 core
  if (glx.createAttribs) win->ctx = glx.createAttribs(d, cfg[0], nullptr, True, attr);
  XFree(vi);
  XFree(cfg);
  if (!win->ctx) { error = "OpenGL 3.3 is not available"; delete win; return nullptr; }
  glx.makeCurrent(d, win->w, win->ctx);
  return win;
}

std::string executableDir() {
  char buf[PATH_MAX];
  ssize_t n = readlink("/proc/self/exe", buf, sizeof buf);
  std::string s(buf, n > 0 ? size_t(n) : 0);
  return s.substr(0, s.rfind('/'));
}

}  // namespace neo
#endif
