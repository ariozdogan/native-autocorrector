// Manual test program for edits. It fixes two fixed typos: "teh" when a space or
// punctuation follows it, and an earlier "adn " when a full stop is typed.
//
// By default it only edits its own box. Options:
//   --anywhere  also edit other programs
//   --delay     wait a second before editing, to leave time to keep typing
//
// It shows only counts and the last result. Never show, log or save typed text.
#include <windows.h>

#include <atomic>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

namespace {

constexpr wchar_t kWindowClass[] = L"textlib.autofix";
constexpr UINT_PTR kTimer = 1;

std::atomic<int> g_applied{0};
std::atomic<int> g_refused{0};
std::atomic<int> g_last{-1};

const wchar_t* name(int code) {
  using E = textlib::ErrorCode;
  if (code < 0) return L"none";
  switch (static_cast<E>(code)) {
    case E::Ok: return L"applied";
    case E::Paused: return L"paused";
    case E::StaleEdit: return L"stale edit";
    case E::InvalidEdit: return L"invalid edit";
    case E::EditTooLong: return L"edit too long";
    case E::KeysHeld: return L"keys held";
    case E::Interrupted: return L"interrupted";
    case E::InjectionFailed: return L"injection failed";
    default: return L"other error";
  }
}

std::optional<textlib::Edit> find_fix(std::u32string_view appended,
                                      std::u32string_view buffer, std::uint64_t version) {
  if (appended.empty() || buffer.empty()) return std::nullopt;  // e.g. backspace
  const char32_t typed = buffer.back();
  if (std::u32string_view(U" .,?!").find(typed) == std::u32string_view::npos)
    return std::nullopt;

  const auto starts_word = [&](std::size_t at) { return at == 0 || buffer[at - 1] == U' '; };
  if (buffer.size() >= 4) {
    const std::size_t at = buffer.size() - 4;
    if (buffer.substr(at, 3) == U"teh" && starts_word(at))
      return textlib::Edit{at, 3, U"the", version};
  }
  if (typed == U'.') {
    const std::size_t at = buffer.rfind(U"adn ");
    if (at != std::u32string_view::npos && starts_word(at))
      return textlib::Edit{at, 3, U"and", version};
  }
  return std::nullopt;
}

class Fixer final : public textlib::Listener {
 public:
  Fixer(textlib::Session& session, HWND window, bool anywhere, bool delay)
      : session_(session), window_(window), anywhere_(anywhere), delay_(delay) {}

  void on_text(std::u32string_view appended, std::u32string_view buffer,
               std::uint64_t version) override {
    const auto fix = find_fix(appended, buffer, version);
    if (!fix) return;
    if (delay_) Sleep(1000);
    if (!anywhere_ && GetForegroundWindow() != window_) return;
    const auto status = session_.apply_edit(*fix);
    ++(status.ok() ? g_applied : g_refused);
    g_last.store(static_cast<int>(status.code));
  }

  void on_reset(textlib::ResetReason, std::uint64_t) override {}

 private:
  textlib::Session& session_;
  HWND window_;
  bool anywhere_;
  bool delay_;
};

HWND add(HWND parent, const wchar_t* type, const wchar_t* text, DWORD style, int y,
         int height) {
  const HWND child = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, 20, y,
                                     420, height, parent, nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
  if (child != nullptr)
    SendMessageW(child, WM_SETFONT,
                 reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
  return child;
}

struct View {
  HWND box = nullptr;
  HWND report = nullptr;
  std::wstring mode;
  std::wstring shown;
};

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* view = reinterpret_cast<View*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (message == WM_TIMER && view != nullptr) {
    std::wstring report = view->mode;
    report += L"\nApplied: " + std::to_wstring(g_applied.load());
    report += L"\nNot applied: " + std::to_wstring(g_refused.load());
    report += L"\nLast result: ";
    report += name(g_last.load());
    if (report != view->shown) {
      view->shown = report;
      SetWindowTextW(view->report, report.c_str());
    }
    return 0;
  }
  if (message == WM_SETFOCUS && view != nullptr) SetFocus(view->box);
  if (message == WM_DESTROY) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR command_line, int show) {
  const bool anywhere = std::strstr(command_line, "--anywhere") != nullptr;
  const bool delay = std::strstr(command_line, "--delay") != nullptr;

  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = &window_proc;
  window_class.hInstance = instance;
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&window_class)) return 1;

  const HWND window = CreateWindowExW(
      0, kWindowClass, L"textlib autofix",
      WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
      CW_USEDEFAULT, 480, 250, nullptr, nullptr, instance, nullptr);
  if (window == nullptr) return 1;

  View view;
  view.mode = anywhere ? L"Editing: ANY PROGRAM" : L"Editing: this window only";
  if (delay) view.mode += L", after a one second delay";
  add(window, L"STATIC", L"Type test text. \"teh \" and \"adn ... .\" get fixed.", 0, 15, 20);
  view.box = add(window, L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 38, 24);
  view.report = add(window, L"STATIC", L"", 0, 80, 100);
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&view));

  ShowWindow(window, show);
  SetFocus(view.box);

  textlib::Session session;
  Fixer fixer(session, window, anywhere, delay);
  session.set_listener(&fixer);
  if (!session.start().ok()) {
    MessageBoxW(window, L"The library could not start.", L"textlib autofix",
                MB_OK | MB_ICONERROR);
    return 1;
  }
  SetTimer(window, kTimer, 100, nullptr);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  session.stop();
  return 0;
}
