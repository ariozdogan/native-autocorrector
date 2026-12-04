// Manual test window: a normal text box and a classic password box, for checking
// password detection with the monitor. It never reads either box.
#include <windows.h>

namespace {

constexpr wchar_t kWindowClass[] = L"textlib.password_box";

HWND add(HWND parent, const wchar_t* type, const wchar_t* text, DWORD style, int y,
         int height) {
  const HWND child = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, 20, y,
                                     320, height, parent, nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
  if (child != nullptr)
    SendMessageW(child, WM_SETFONT,
                 reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
  return child;
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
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
      0, kWindowClass, L"textlib password box test",
      WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
      CW_USEDEFAULT, 380, 220, nullptr, nullptr, instance, nullptr);
  if (window == nullptr) return 1;

  constexpr DWORD edit = WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL;
  add(window, L"STATIC", L"Normal box", 0, 15, 20);
  const HWND normal = add(window, L"EDIT", L"", edit, 38, 24);
  add(window, L"STATIC", L"Password box (type nonsense, never a real password)", 0, 85, 20);
  add(window, L"EDIT", L"", edit | ES_PASSWORD, 108, 24);

  ShowWindow(window, show);
  SetFocus(normal);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (IsDialogMessageW(window, &message)) continue;  // Tab moves between boxes
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  return 0;
}
