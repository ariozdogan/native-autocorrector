// Manual test program for password detection with UI Automation. It installs no
// hooks and captures no keys. About twenty times a second it asks what kind of
// control has focus and whether it is a password field, and prints a line when
// the answer changes. It never asks for a control's name or contents.
//
//   textlib_field_check [seconds]     (default 180)
#include <windows.h>

// WIN32_LEAN_AND_MEAN leaves out COM, which UI Automation's headers need.
#include <objbase.h>

#include <uiautomation.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

namespace {

// Longer than textlib would wait, so that slow answers can be seen.
constexpr DWORD kTimeoutMs = 1000;
constexpr DWORD kIntervalMs = 50;

std::wstring foreground_program() {
  DWORD id = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &id);
  const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
  if (process == nullptr) return L"(unknown)";
  wchar_t path[MAX_PATH];
  DWORD length = MAX_PATH;
  const bool got = QueryFullProcessImageNameW(process, 0, path, &length) != 0;
  CloseHandle(process);
  if (!got) return L"(unknown)";
  const wchar_t* name = std::wcsrchr(path, L'\\');
  return name != nullptr ? name + 1 : path;
}

const wchar_t* kind_name(CONTROLTYPEID type) {
  switch (type) {
    case UIA_EditControlTypeId: return L"text field";
    case UIA_DocumentControlTypeId: return L"document";
    case UIA_PaneControlTypeId: return L"pane";
    case UIA_WindowControlTypeId: return L"window";
    case UIA_ButtonControlTypeId: return L"button";
    case UIA_CheckBoxControlTypeId: return L"check box";
    case UIA_ComboBoxControlTypeId: return L"combo box";
    case UIA_HyperlinkControlTypeId: return L"link";
    case UIA_ListItemControlTypeId: return L"list item";
    case UIA_GroupControlTypeId: return L"group";
    case UIA_TabItemControlTypeId: return L"tab";
    default: return L"other control";
  }
}

struct Answer {
  HRESULT result = E_FAIL;
  bool password = false;
  CONTROLTYPEID kind = 0;
};

Answer ask(IUIAutomation* automation, IUIAutomationCacheRequest* wanted) {
  Answer answer;
  IUIAutomationElement* element = nullptr;
  answer.result = automation->GetFocusedElementBuildCache(wanted, &element);
  if (FAILED(answer.result) || element == nullptr) {
    if (SUCCEEDED(answer.result)) answer.result = E_POINTER;
    return answer;
  }
  BOOL password = FALSE;
  answer.result = element->get_CachedIsPassword(&password);
  if (SUCCEEDED(answer.result)) answer.result = element->get_CachedControlType(&answer.kind);
  answer.password = password != FALSE;
  element->Release();
  return answer;
}

}  // namespace

int main(int argc, char** argv) {
  const int seconds = argc > 1 ? std::max(1, std::atoi(argv[1])) : 180;
  std::setvbuf(stdout, nullptr, _IONBF, 0);

  if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
    std::puts("COM could not start.");
    return 1;
  }
  IUIAutomation2* automation = nullptr;
  IUIAutomationCacheRequest* wanted = nullptr;
  if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IUIAutomation2,
                              reinterpret_cast<void**>(&automation))) ||
      FAILED(automation->CreateCacheRequest(&wanted)) ||
      FAILED(wanted->AddProperty(UIA_IsPasswordPropertyId)) ||
      FAILED(wanted->AddProperty(UIA_ControlTypePropertyId)) ||
      FAILED(wanted->put_AutomationElementMode(AutomationElementMode_None))) {
    std::puts("UI Automation could not start.");
    return 1;
  }
  automation->put_ConnectionTimeout(kTimeoutMs);
  automation->put_TransactionTimeout(kTimeoutMs);

  std::printf("Watching for %d seconds. Click and Tab around other programs.\n", seconds);
  std::puts("No keys are captured, and nothing about a field's contents is read.\n");

  std::vector<double> times;  // milliseconds
  std::size_t failures = 0;
  std::wstring last;
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
  while (std::chrono::steady_clock::now() < end) {
    const std::wstring program = foreground_program();
    const auto before = std::chrono::steady_clock::now();
    const Answer answer = ask(automation, wanted);
    const double took = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - before)
                            .count();
    times.push_back(took);

    wchar_t line[160];
    if (FAILED(answer.result)) {
      ++failures;
      std::swprintf(line, 160, L"NO ANSWER     (error 0x%08lX)",
                    static_cast<unsigned long>(answer.result));
    } else {
      std::swprintf(line, 160, L"%ls  %ls",
                    answer.password ? L"PASSWORD    " : L"not password", kind_name(answer.kind));
    }
    const std::wstring now = program + L"  " + line;
    if (now != last) {
      std::printf("%-26ls %-34ls %6.1f ms\n", program.c_str(), line, took);
      last = now;
    }
    Sleep(kIntervalMs);
  }

  std::sort(times.begin(), times.end());
  const auto at = [&](double share) {
    return times.empty() ? 0.0 : times[static_cast<std::size_t>(share * (times.size() - 1))];
  };
  std::printf("\n%zu questions, %zu without an answer.\n", times.size(), failures);
  std::printf("Time to answer: half within %.1f ms, 95%% within %.1f ms, 99%% within %.1f ms, "
              "slowest %.1f ms.\n",
              at(0.5), at(0.95), at(0.99), at(1.0));

  wanted->Release();
  automation->Release();
  CoUninitialize();
  return 0;
}
