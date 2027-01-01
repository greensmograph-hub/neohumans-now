#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include "platform/platform.h"

namespace neo {
namespace {

Key mapKey(WPARAM v) {
  if (v >= 'A' && v <= 'Z') return Key(int(Key::A) + int(v - 'A'));
  if (v >= '0' && v <= '9') return Key(int(Key::Num0) + int(v - '0'));
  if (v >= VK_F1 && v <= VK_F12) return Key(int(Key::F1) + int(v - VK_F1));
  switch (v) {
    case VK_SPACE: return Key::Space; case VK_TAB: return Key::Tab; case VK_RETURN: return Key::Enter; case VK_ESCAPE: return Key::Escape;
    case VK_LEFT: return Key::Left; case VK_RIGHT: return Key::Right; case VK_UP: return Key::Up; case VK_DOWN: return Key::Down;
    case VK_OEM_4: return Key::LBracket; case VK_OEM_6: return Key::RBracket;
    case VK_OEM_MINUS: case VK_SUBTRACT: return Key::Minus; case VK_OEM_PLUS: case VK_ADD: return Key::Equals;
    case VK_OEM_COMMA: return Key::Comma; case VK_OEM_PERIOD: return Key::Period;
    case VK_BACK: return Key::Backspace; case VK_OEM_7: return Key::Quote;
    case VK_CAPITAL: return Key::CapsLock; case VK_SHIFT: return Key::Shift; case VK_CONTROL: return Key::Ctrl; case VK_MENU: return Key::Alt;
  }
  return Key::None;
}

class WinWindow final : public Window {
 public:
  HWND hwnd = nullptr;
  HDC dc = nullptr;
  HGLRC rc = nullptr;
  InputState* in = nullptr;
  InputState scratch;  // receives messages sent outside poll()
  BOOL(WINAPI* swapInterval)(int) = nullptr;
  int clicks = 1;
  bool full = false;
  WINDOWPLACEMENT placement{};

  ~WinWindow() override { if (rc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(rc); } if (hwnd) DestroyWindow(hwnd); }
  void poll(InputState& state) override {
    state.events.clear();
    in = &state;
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    in = nullptr;
  }
  void swap() override { SwapBuffers(dc); }
  void framebufferSize(int& w, int& h) const override { RECT r; GetClientRect(hwnd, &r); w = r.right; h = r.bottom; }
  float contentScale() const override { return float(GetDeviceCaps(dc, LOGPIXELSY)) / 96.f; }
  void setVsync(bool on) override { if (swapInterval) swapInterval(on ? 1 : 0); }
  void toggleFullscreen() override {
    full = !full;
    DWORD style = DWORD(GetWindowLongW(hwnd, GWL_STYLE));
    if (full) {
      placement.length = sizeof placement;
      GetWindowPlacement(hwnd, &placement);
      MONITORINFO mi{};
      mi.cbSize = sizeof mi;
      GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
      SetWindowLongW(hwnd, GWL_STYLE, LONG(style & ~DWORD(WS_OVERLAPPEDWINDOW)));
      SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
      SetWindowLongW(hwnd, GWL_STYLE, LONG(style | WS_OVERLAPPEDWINDOW));
      SetWindowPlacement(hwnd, &placement);
      SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
  }
  LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
    InputState& s = in ? *in : scratch;
    float x = float(GET_X_LPARAM(lp)), y = float(GET_Y_LPARAM(lp));
    auto button = [&](bool down, MouseButton b, int n) {
      if (down) SetCapture(hwnd); else ReleaseCapture();
      pushMouse(s, down ? InputEvent::MouseDown : InputEvent::MouseUp, b, x, y, n);
    };
    switch (msg) {
      case WM_CLOSE: s.quit = true; return 0;
      case WM_KEYDOWN: case WM_SYSKEYDOWN: pushKey(s, mapKey(wp), true); if (wp == VK_MENU || wp == VK_F10) return 0; break;
      case WM_KEYUP: case WM_SYSKEYUP: pushKey(s, mapKey(wp), false); if (wp == VK_MENU || wp == VK_F10) return 0; break;
      case WM_MOUSEMOVE: s.mouseInside = true; pushMouse(s, InputEvent::MouseMove, MouseButton::Left, x, y); return 0;
      case WM_LBUTTONDOWN: clicks = 1; button(true, MouseButton::Left, 1); return 0;
      case WM_LBUTTONDBLCLK: clicks = 2; button(true, MouseButton::Left, 2); return 0;
      case WM_LBUTTONUP: button(false, MouseButton::Left, clicks); return 0;
      case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: button(true, MouseButton::Right, 1); return 0;
      case WM_RBUTTONUP: button(false, MouseButton::Right, 1); return 0;
      case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: button(true, MouseButton::Middle, 1); return 0;
      case WM_MBUTTONUP: button(false, MouseButton::Middle, 1); return 0;
      case WM_MOUSEWHEEL: pushMouse(s, InputEvent::Wheel, MouseButton::Left, 0, float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA); return 0;
      case WM_SETFOCUS: s.focused = true; break;
      case WM_KILLFOCUS: s.focused = false; releaseAll(s); break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }
};

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto self = reinterpret_cast<WinWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  return self ? self->handle(m, w, l) : DefWindowProcW(h, m, w, l);
}
}  // namespace

void* glProc(const char* name) {
  void* p = reinterpret_cast<void*>(wglGetProcAddress(name));
  if (p && p != reinterpret_cast<void*>(1) && p != reinterpret_cast<void*>(2) && p != reinterpret_cast<void*>(3) && p != reinterpret_cast<void*>(-1)) return p;
  static HMODULE gl = LoadLibraryA("opengl32.dll");
  return reinterpret_cast<void*>(GetProcAddress(gl, name));
}

Window* createWindow(const char* title, int w, int h, std::string& error) {
  SetProcessDPIAware();
  timeBeginPeriod(1);
  WNDCLASSW wc{};
  wc.style = CS_OWNDC | CS_DBLCLKS;
  wc.lpfnWndProc = proc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
  wc.lpszClassName = L"neohumans";
  RegisterClassW(&wc);
  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize = sizeof pfd; pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.cColorBits = 24;
  // A throwaway 1.1 context is needed to reach the call that makes a 3.3 one.
  using CreateAttribs = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
  CreateAttribs create = nullptr;
  {
    HWND tmp = CreateWindowW(L"neohumans", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    HDC dc = GetDC(tmp);
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pfd), &pfd);
    HGLRC rc = wglCreateContext(dc);
    wglMakeCurrent(dc, rc);
    create = reinterpret_cast<CreateAttribs>(reinterpret_cast<void*>(wglGetProcAddress("wglCreateContextAttribsARB")));
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    DestroyWindow(tmp);
  }
  if (!create) { error = "OpenGL 3.3 is not available; update your graphics driver"; return nullptr; }
  RECT r{0, 0, w, h};
  AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  std::wstring t(title, title + strlen(title));
  auto win = new WinWindow;
  win->hwnd = CreateWindowW(L"neohumans", t.c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
  SetWindowLongPtrW(win->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(win));
  win->dc = GetDC(win->hwnd);
  SetPixelFormat(win->dc, ChoosePixelFormat(win->dc, &pfd), &pfd);
  const int attr[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
  win->rc = create(win->dc, nullptr, attr);
  if (!win->rc) { error = "OpenGL 3.3 is not available; update your graphics driver"; delete win; return nullptr; }
  wglMakeCurrent(win->dc, win->rc);
  win->swapInterval = reinterpret_cast<BOOL(WINAPI*)(int)>(reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
  return win;
}

std::string executableDir() {
  char buf[MAX_PATH];
  GetModuleFileNameA(nullptr, buf, MAX_PATH);
  std::string s(buf);
  return s.substr(0, s.find_last_of("\\/"));
}

}  // namespace neo
#endif
