#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "platform/platform.h"

namespace neo {

double timeSeconds() {
  static const auto t0 = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}
#ifdef _WIN32
void showError(const std::string& m) { std::fprintf(stderr, "%s\n", m.c_str()); MessageBoxA(nullptr, m.c_str(), "Neohumans", MB_OK | MB_ICONERROR); }
#else
void showError(const std::string& m) { std::fprintf(stderr, "%s\n", m.c_str()); }
#endif
void sleepSeconds(double s) { if (s > 0) std::this_thread::sleep_for(std::chrono::duration<double>(s)); }

std::filesystem::path userDataDir() {
  namespace fs = std::filesystem;
#if defined(_WIN32)
  // The wide version, so that a user name in any script works.
  if (const wchar_t* d = _wgetenv(L"APPDATA"); d && *d) return fs::path(d) / "Neohumans";
#elif defined(__APPLE__)
  if (const char* d = std::getenv("HOME"); d && *d) return fs::path(d) / "Library" / "Application Support" / "Neohumans";
#else
  if (const char* d = std::getenv("XDG_DATA_HOME"); d && *d) return fs::path(d) / "neohumans";
  if (const char* d = std::getenv("HOME"); d && *d) return fs::path(d) / ".local" / "share" / "neohumans";
#endif
  return "saved";
}

static void modifiers(const InputState& in, InputEvent& e) {
  e.shift = in.down[int(Key::Shift)];
  e.ctrl = in.down[int(Key::Ctrl)] || in.down[int(Key::Cmd)];
  e.alt = in.down[int(Key::Alt)];
}
void pushKey(InputState& in, Key k, bool down) {
  if (k == Key::None || in.down[int(k)] == down) return;  // also drops auto-repeat
  in.down[int(k)] = down;
  InputEvent e{down ? InputEvent::KeyDown : InputEvent::KeyUp};
  e.key = k;
  modifiers(in, e);
  in.events.push_back(e);
}
void pushMouse(InputState& in, InputEvent::Type t, MouseButton b, float x, float y, int clicks) {
  InputEvent e{t};
  e.button = b; e.x = x; e.y = y; e.clicks = clicks;
  modifiers(in, e);
  if (t != InputEvent::Wheel) { in.mouseX = x; in.mouseY = y; }
  if (t == InputEvent::MouseDown) in.buttons[int(b)] = true;
  if (t == InputEvent::MouseUp) in.buttons[int(b)] = false;
  in.events.push_back(e);
}
void releaseAll(InputState& in) {
  for (int k = 1; k < int(Key::Count); k++) pushKey(in, Key(k), false);
  for (int b = 0; b < 3; b++) if (in.buttons[b]) pushMouse(in, InputEvent::MouseUp, MouseButton(b), in.mouseX, in.mouseY);
}

}  // namespace neo
