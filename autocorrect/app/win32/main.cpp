// The autocorrect program: a tray icon around textlib and the controller. It
// keeps no log and never shows or saves what is typed. Its only write is a word
// the user asks it to ignore.
#include <windows.h>

#include <shellapi.h>

#include <filesystem>
#include <optional>
#include <string>

#include <textlib/textlib.hpp>

#include "app/controller.hpp"
#include "app/settings.hpp"
#include "corrector/corrector.hpp"

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kWindowClass[] = L"autocorrect.tray";
constexpr wchar_t kTitle[] = L"autocorrect";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kIconId = 1;
enum Command : UINT { kPause = 1, kGuess, kIgnore, kOpenFolder, kQuit };

class SessionTyping final : public autocorrect::Typing {
 public:
  explicit SessionTyping(textlib::Session& session) : session_(session) {}
  textlib::Status apply(const textlib::Edit& edit) override {
    return session_.apply_edit(edit);
  }
  textlib::Snapshot snapshot() const override { return session_.snapshot(); }

 private:
  textlib::Session& session_;
};

struct App {
  textlib::Session* session = nullptr;
  autocorrect::Controller* controller = nullptr;
  fs::path folder;
  bool has_words = false;
  bool paused = false;
  UINT taskbar_created = 0;
};

fs::path settings_folder() {
  wchar_t data[MAX_PATH];
  const DWORD length = GetEnvironmentVariableW(L"APPDATA", data, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) return {};
  return fs::path(data) / L"native-autocorrector";
}

// The word lists sit in "data" next to the program. Empty if that is unknown.
fs::path words_folder() {
  wchar_t path[MAX_PATH];
  const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) return {};
  return fs::path(path).parent_path() / L"data";
}

NOTIFYICONDATAW icon_data(HWND window) {
  NOTIFYICONDATAW data{};
  data.cbSize = sizeof(data);
  data.hWnd = window;
  data.uID = kIconId;
  return data;
}

void show_icon(HWND window, const App& app, DWORD action) {
  NOTIFYICONDATAW data = icon_data(window);
  data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  data.uCallbackMessage = kTrayMessage;
  data.hIcon = LoadIconW(nullptr, app.paused ? IDI_WARNING : IDI_APPLICATION);
  lstrcpynW(data.szTip, app.paused ? L"autocorrect (paused)" : L"autocorrect",
            ARRAYSIZE(data.szTip));
  Shell_NotifyIconW(action, &data);
}

void warn(HWND window, const wchar_t* message) {
  MessageBoxW(window, message, kTitle, MB_OK | MB_ICONWARNING);
}

void run_command(HWND window, App& app, UINT command) {
  switch (command) {
    case kPause:
      app.paused = !app.paused;
      if (app.paused)
        app.session->pause();
      else
        app.session->resume();
      show_icon(window, app, NIM_MODIFY);
      break;
    case kGuess:
      app.controller->set_guessing(!app.controller->guessing());
      break;
    case kIgnore: {
      auto word = app.controller->ignore_last_undone();
      if (!word) break;
      if (app.folder.empty() || !autocorrect::save_ignored(app.folder, *word))
        warn(window, L"The word is ignored for now, but could not be saved.");
      autocorrect::wipe(*word);
      break;
    }
    case kOpenFolder: {
      std::error_code ec;
      fs::create_directories(app.folder, ec);
      ShellExecuteW(window, L"open", app.folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      break;
    }
    case kQuit:
      DestroyWindow(window);
      break;
  }
}

void show_menu(HWND window, App& app) {
  const HMENU menu = CreatePopupMenu();
  if (menu == nullptr) return;
  const auto counts = app.controller->counts();
  const std::wstring summary = L"Corrected " + std::to_wstring(counts.corrected) +
                               L", undone " + std::to_wstring(counts.undone);
  AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, summary.c_str());
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kPause, app.paused ? L"Resume" : L"Pause");
  const UINT guess_state = !app.has_words ? MF_GRAYED
                           : app.controller->guessing() ? MF_CHECKED
                                                        : MF_UNCHECKED;
  AppendMenuW(menu, MF_STRING | guess_state, kGuess, L"Guess unlisted typos");
  AppendMenuW(menu, MF_STRING, kIgnore, L"Always ignore the last undone word");
  AppendMenuW(menu, MF_STRING, kOpenFolder, L"Open settings folder");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kQuit, L"Quit");

  POINT cursor{};
  GetCursorPos(&cursor);
  SetForegroundWindow(window);  // so the menu closes when clicking elsewhere
  const auto command = static_cast<UINT>(TrackPopupMenu(
      menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, window, nullptr));
  PostMessageW(window, WM_NULL, 0, 0);
  DestroyMenu(menu);
  if (command != 0) run_command(window, app, command);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (app != nullptr) {
    if (message == kTrayMessage &&
        (LOWORD(lparam) == WM_RBUTTONUP || LOWORD(lparam) == WM_LBUTTONUP)) {
      show_menu(window, *app);
      return 0;
    }
    // Explorer restarted: the icon must be added again.
    if (message == app->taskbar_created) {
      show_icon(window, *app, NIM_ADD);
      return 0;
    }
  }
  if (message == WM_DESTROY) {
    NOTIFYICONDATAW data = icon_data(window);
    Shell_NotifyIconW(NIM_DELETE, &data);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
  // Two copies would both correct the same typing.
  const HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\native-autocorrector");
  if (single == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) {
    warn(nullptr, L"autocorrect is already running.");
    return 1;
  }

  App app;
  app.folder = settings_folder();
  autocorrect::TypoList typos;
  autocorrect::LoadResult loaded;
  if (app.folder.empty())
    typos.load(autocorrect::builtin_typos());
  else
    loaded = autocorrect::load_lists(typos, app.folder);
  if (!loaded.user_typos_ok)
    warn(nullptr, L"Your typos.txt could not be read, so it is not being used.");
  if (!loaded.user_ignored_ok)
    warn(nullptr, L"Your ignore.txt could not be read, so it is not being used.");

  autocorrect::Dictionary words;
  const fs::path lists = words_folder();
  app.has_words = !lists.empty() && autocorrect::load_dictionary(words, lists);
  if (!app.has_words)
    warn(nullptr, L"The word lists could not be read, so only listed typos are fixed.");

  std::optional<autocorrect::NoisyChannel> channel;
  if (app.has_words) channel.emplace(words);

  textlib::Session::Options options;
  options.denylist_extra = autocorrect::denied_programs();
  if (!app.folder.empty()) options.denylist_user = app.folder / L"denylist.ini";
  textlib::Session session(options);
  SessionTyping typing(session);
  autocorrect::Controller controller(typos, typing, channel ? &*channel : nullptr);
  app.session = &session;
  app.controller = &controller;

  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = &window_proc;
  window_class.hInstance = instance;
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&window_class)) return 1;
  // Hidden, but top-level, so that it hears the taskbar being recreated.
  const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, kTitle, WS_POPUP, 0,
                                      0, 0, 0, nullptr, nullptr, instance, nullptr);
  if (window == nullptr) return 1;
  app.taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));

  session.set_listener(&controller);
  if (!session.start().ok()) {
    warn(window, L"autocorrect could not start. If you edited denylist.ini, check it.");
    return 1;
  }
  show_icon(window, app, NIM_ADD);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  session.stop();
  return 0;
}
