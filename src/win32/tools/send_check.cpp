// Manual test program for how another program takes injected typing. It installs
// no hooks and reads nothing: it only types made-up lines into a blank document.
//
// Turn the program's spell check and autocorrect off, or on to see their effect:
// with them on, Windows 11 Notepad damaged lines whichever way they were sent.
//
// Each line is typed as "N becuase " and then corrected to "N because " using
// method N, three times per method. With --keys, only method 5 (ordinary key
// presses) runs, twenty times. With --pacing, methods 5 to 9
// run, ten times each: all send key presses, in smaller or slower pieces. With
// --text, methods 1 to 4 (text characters) run, ten times each. Notepad only,
// unless started with --anywhere.
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string_view>
#include <vector>

namespace {

enum class Method {
  OneBatch = 1,       // text characters, all at once
  TwoBatches,         // text characters, deletions first
  PerCharacter,       // text characters, one at a time
  PerCharacterPaced,  // the same with pauses
  Keys,               // key presses, all at once
  KeysTwoBatches,     // key presses, deletions first
  KeysEach,           // key presses, one at a time
  KeysShortPause,     // the same with short pauses
  KeysLongPause,      // the same with longer pauses
};

constexpr std::string_view kWrong = "becuase ";
constexpr std::string_view kRight = "because ";

void add_key(std::vector<INPUT>& inputs, WORD vk) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = vk;
  input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
  inputs.push_back(input);
  input.ki.dwFlags = KEYEVENTF_KEYUP;
  inputs.push_back(input);
}

void add_unicode(std::vector<INPUT>& inputs, char c) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wScan = static_cast<WORD>(c);
  input.ki.dwFlags = KEYEVENTF_UNICODE;
  inputs.push_back(input);
  input.ki.dwFlags |= KEYEVENTF_KEYUP;
  inputs.push_back(input);
}

// Lower-case letters, digits and spaces only.
WORD virtual_key(char c) {
  if (c == ' ') return VK_SPACE;
  if (c >= 'a' && c <= 'z') return static_cast<WORD>(c - 'a' + 'A');
  return static_cast<WORD>(c);
}

bool send(std::vector<INPUT>& inputs) {
  const auto count = static_cast<UINT>(inputs.size());
  const bool ok = SendInput(count, inputs.data(), sizeof(INPUT)) == count;
  inputs.clear();
  return ok;
}

// Types slowly, one key at a time, to set up a line.
bool type_slowly(std::string_view text) {
  std::vector<INPUT> inputs;
  for (char c : text) {
    add_key(inputs, virtual_key(c));
    if (!send(inputs)) return false;
    Sleep(30);
  }
  return true;
}

bool correct(Method method) {
  const bool keys = method >= Method::Keys;
  const bool split = method == Method::TwoBatches || method == Method::KeysTwoBatches;
  const bool each = method == Method::PerCharacter || method == Method::PerCharacterPaced ||
                    method >= Method::KeysEach;
  const DWORD pause = method == Method::PerCharacterPaced || method == Method::KeysShortPause
                          ? 5
                      : method == Method::KeysLongPause ? 30
                                                        : 0;
  std::vector<INPUT> inputs;
  const auto next = [&] {
    if (!each) return true;
    const bool ok = send(inputs);
    if (pause != 0) Sleep(pause);
    return ok;
  };
  for (std::size_t i = 0; i < kWrong.size(); ++i) {
    add_key(inputs, VK_BACK);
    if (!next()) return false;
  }
  if (split) {
    if (!send(inputs)) return false;
    Sleep(30);
  }
  for (char c : kRight) {
    if (keys)
      add_key(inputs, virtual_key(c));
    else
      add_unicode(inputs, c);
    if (!next()) return false;
  }
  return inputs.empty() || send(inputs);
}

bool is_notepad(HWND window) {
  DWORD id = 0;
  GetWindowThreadProcessId(window, &id);
  const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
  if (process == nullptr) return false;
  wchar_t path[MAX_PATH];
  DWORD length = MAX_PATH;
  const bool got = QueryFullProcessImageNameW(process, 0, path, &length) != 0;
  CloseHandle(process);
  if (!got) return false;
  const wchar_t* name = std::wcsrchr(path, L'\\');
  return name != nullptr && _wcsicmp(name + 1, L"notepad.exe") == 0;
}

}  // namespace

int main(int argc, char** argv) {
  bool anywhere = false, keys_only = false, pacing = false, text = false;
  for (int i = 1; i < argc; ++i) {
    anywhere = anywhere || std::strcmp(argv[i], "--anywhere") == 0;
    keys_only = keys_only || std::strcmp(argv[i], "--keys") == 0;
    pacing = pacing || std::strcmp(argv[i], "--pacing") == 0;
    text = text || std::strcmp(argv[i], "--text") == 0;
  }
  const int first = keys_only || pacing ? 5 : 1;
  const int last = pacing ? 9 : text ? 4 : 5;
  const int repeats = pacing || text ? 10 : keys_only ? 20 : 3;
  std::puts("Quit autocorrect and turn Caps Lock off.");
  std::puts("Click into a BLANK document within 5 seconds, then do not touch anything.");
  Sleep(5000);
  const HWND target = GetForegroundWindow();
  if (!anywhere && !is_notepad(target)) {
    std::puts("That is not Notepad, so nothing was typed.");
    return 1;
  }
  for (int number = first; number <= last; ++number) {
    for (int repeat = 0; repeat < repeats; ++repeat) {
      if (GetForegroundWindow() != target) {
        std::puts("Stopped: another window came to the front.");
        return 1;
      }
      const char label[] = {static_cast<char>('0' + number), ' ', '\0'};
      bool ok = type_slowly(label) && type_slowly(kWrong);
      Sleep(700);
      ok = ok && GetForegroundWindow() == target &&
           correct(static_cast<Method>(number));
      Sleep(700);
      std::vector<INPUT> enter;
      add_key(enter, VK_RETURN);
      if (!ok || GetForegroundWindow() != target || !send(enter)) {
        std::puts("Stopped: typing failed or another window came to the front.");
        return 1;
      }
      Sleep(300);
    }
  }
  std::puts("Done. Every line should read \"N because\".");
  return 0;
}
