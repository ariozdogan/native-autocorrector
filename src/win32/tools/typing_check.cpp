// Manual test window for key translation: runs the library and compares its
// buffer with this window's own text box. It shows only whether they agree,
// their lengths and the last reset reason. Never show, log or save either text.
#include <windows.h>

#include <atomic>
#include <string>

#include <textlib/textlib.hpp>

namespace {

constexpr wchar_t kWindowClass[] = L"textlib.typing_check";
constexpr UINT_PTR kTimer = 1;

std::atomic<int> g_last_reset{-1};

const wchar_t* name(int reason) {
  using R = textlib::ResetReason;
  if (reason < 0) return L"none";
  switch (static_cast<R>(reason)) {
    case R::Manual: return L"manual";
    case R::MouseClick: return L"mouse click";
    case R::FocusChange: return L"focus change";
    case R::Navigation: return L"navigation key";
    case R::Shortcut: return L"shortcut";
    case R::PasswordField: return L"password field";
    case R::Ime: return L"input method";
    case R::SessionLock: return L"locked or asleep";
    case R::Interrupted: return L"interrupted";
    case R::DeniedProcess: return L"denied program";
    case R::InjectedInput: return L"input from another program";
    case R::EventsLost: return L"events lost";
    case R::UnsupportedInput: return L"unsupported input";
    case R::UnverifiedField: return L"field not checkable (paused)";
  }
  return L"unknown";
}

class Reporter final : public textlib::Listener {
 public:
  // The arguments are typed text, so they are deliberately ignored.
  void on_text(std::u32string_view, std::u32string_view, std::uint64_t) override {}
  void on_reset(textlib::ResetReason reason, std::uint64_t) override {
    g_last_reset.store(static_cast<int>(reason));
  }
};

struct App {
  textlib::Session session;
  HWND box = nullptr;
  HWND report = nullptr;
  std::wstring shown;
  int differences = 0;  // checks in a row that disagreed
  bool differed = false;
};

template <class String>
void wipe(String& s) {
  if (!s.empty()) SecureZeroMemory(s.data(), s.size() * sizeof(s[0]));
}

// The buffer should be the end of the text before the caret.
void check(App& app) {
  std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(app.box)) + 1, L'\0');
  const int length = GetWindowTextW(app.box, text.data(), static_cast<int>(text.size()));
  DWORD caret = 0;
  SendMessageW(app.box, EM_GETSEL, reinterpret_cast<WPARAM>(&caret), 0);
  const std::size_t before =
      caret < static_cast<DWORD>(length) ? caret : static_cast<std::size_t>(length);

  textlib::Snapshot snapshot = app.session.snapshot();
  std::u16string buffer = textlib::to_utf16(snapshot.text);
  bool match = buffer.size() <= before;
  for (std::size_t i = 0; match && i < buffer.size(); ++i)
    match = static_cast<char16_t>(text[before - buffer.size() + i]) == buffer[i];

  // Typing can be a moment ahead of the library, so one disagreement is not kept.
  app.differences = match ? 0 : app.differences + 1;
  if (app.differences >= 3) app.differed = true;
  if (length == 0) app.differed = false;

  std::wstring report = match ? L"Buffer: match" : L"Buffer: DIFFERS";
  report += L"\nBuffer length: " + std::to_wstring(snapshot.text.size());
  report += L"\nBox length before the cursor: " + std::to_wstring(before);
  report += L"\nDiffered since the box was last empty: ";
  report += app.differed ? L"YES" : L"no";
  report += L"\nLast reset: ";
  report += name(g_last_reset.load());
  report += app.session.stats().paused ? L"\nPaused" : L"\nCapturing";
  if (report != app.shown) {
    app.shown = report;
    SetWindowTextW(app.report, report.c_str());
  }

  wipe(text);
  wipe(buffer);
  wipe(snapshot.text);
}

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

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (message == WM_TIMER && app != nullptr) {
    check(*app);
    return 0;
  }
  if (message == WM_SETFOCUS && app != nullptr) SetFocus(app->box);
  if (message == WM_DESTROY) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = &window_proc;
  window_class.hInstance = instance;
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&window_class)) return 1;

  const HWND window = CreateWindowExW(
      0, kWindowClass, L"textlib typing check",
      WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
      CW_USEDEFAULT, 480, 260, nullptr, nullptr, instance, nullptr);
  if (window == nullptr) return 1;

  Reporter reporter;
  App app;
  add(window, L"STATIC", L"Type test text here (nothing private):", 0, 15, 20);
  app.box = add(window, L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 38, 24);
  app.report = add(window, L"STATIC", L"", 0, 80, 120);
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));

  ShowWindow(window, show);
  SetFocus(app.box);

  app.session.set_listener(&reporter);
  if (!app.session.start().ok()) {
    MessageBoxW(window, L"The library could not start.",
                L"textlib typing check", MB_OK | MB_ICONERROR);
    return 1;
  }
  SetTimer(window, kTimer, 100, nullptr);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  app.session.stop();
  return 0;
}
