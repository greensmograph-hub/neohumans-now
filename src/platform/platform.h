// Everything the game needs from the operating system. Each OS has one file behind this:
// window_mac.mm (Cocoa), window_linux.cpp (X11 + GLX), window_win32.cpp (Win32 + WGL).
// To port to another system, implement this header and nothing else.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace neo {

enum class Key : int {
  None = 0,
  A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
  Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
  Space, Tab, Enter, Escape, Left, Right, Up, Down, LBracket, RBracket, Minus, Equals, Comma, Period, Backspace, Quote,
  F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
  CapsLock, Shift, Ctrl, Alt, Cmd,
  Count
};

enum class MouseButton : int { Left = 0, Right, Middle };

struct InputEvent {
  enum Type { KeyDown, KeyUp, MouseDown, MouseUp, MouseMove, Wheel } type;
  Key key = Key::None;
  MouseButton button = MouseButton::Left;
  float x = 0, y = 0;     // mouse position in framebuffer pixels from the top left, or wheel amount in y
  float wheelX = 0;       // sideways two-finger scroll
  bool shift = false, ctrl = false, alt = false;  // ctrl is Cmd or Ctrl on a Mac
  int clicks = 1;
};

struct InputState {
  std::vector<InputEvent> events;  // since the last poll, in order
  bool down[int(Key::Count)] = {};
  bool buttons[3] = {};
  float mouseX = 0, mouseY = 0;
  bool mouseInside = true, focused = true, quit = false;
};

class Window {
 public:
  virtual ~Window() = default;
  virtual void poll(InputState& in) = 0;
  virtual void swap() = 0;
  virtual void framebufferSize(int& w, int& h) const = 0;  // real pixels, so Retina is 2x
  virtual float contentScale() const = 0;
  virtual void setVsync(bool on) = 0;
  virtual void toggleFullscreen() = 0;
};

// Opens a window with an OpenGL 3.3 core context made current. Returns null and sets error on failure.
Window* createWindow(const char* title, int w, int h, std::string& error);
void* glProc(const char* name);
double timeSeconds();
void sleepSeconds(double s);
std::string executableDir();
// A folder of this game's own in the player's profile, for saved heroes and settings. Not created here.
std::filesystem::path userDataDir();
void showError(const std::string& message);   // a box on Windows, where a game has no console

// Pull-based stereo float32 audio stream. Callback fills frames * 2 interleaved samples in [-1, 1].
using AudioCallback = void (*)(float* out, int frames, int sampleRate, void* user);

class AudioStream {
 public:
  virtual ~AudioStream() = default;
  virtual int sampleRate() const = 0;
};

// Opens the default audio output device. Returns null and sets error if unavailable (e.g. headless).
AudioStream* createAudioStream(int sampleRate, AudioCallback cb, void* user, std::string& error);

// Shared by the backends.
void pushKey(InputState& in, Key k, bool down);
void pushMouse(InputState& in, InputEvent::Type t, MouseButton b, float x, float y, int clicks = 1);
void releaseAll(InputState& in);

}  // namespace neo
