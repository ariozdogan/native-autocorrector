#include "uia_probe.hpp"

#include <windows.h>

// WIN32_LEAN_AND_MEAN leaves out COM, which UI Automation's headers need.
#include <objbase.h>

#include <uiautomation.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace textlib::win32 {

// Shared with the asking thread, which may outlive the probe if a program never
// answers.
struct UiaFieldProbe::Shared {
  std::mutex mutex;
  std::condition_variable changed;
  std::uint64_t asked = 0, answered = 0;  // question numbers
  core::FieldKind answer = core::FieldKind::Unknown;
  bool ready = false, working = false, quit = false, finished = false;
};

namespace {

constexpr auto kStartWait = std::chrono::seconds(5);
constexpr auto kStopWait = std::chrono::seconds(2);

class Automation {
 public:
  Automation() {
    initialized_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    if (!initialized_) return;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IUIAutomation2,
                                reinterpret_cast<void**>(&automation_))))
      return;
    automation_->put_ConnectionTimeout(UiaFieldProbe::kWaitMs);
    automation_->put_TransactionTimeout(UiaFieldProbe::kWaitMs);
    // One property of the element, and no reference through which to ask more.
    if (FAILED(automation_->CreateCacheRequest(&wanted_))) return;
    ok_ = SUCCEEDED(wanted_->AddProperty(UIA_IsPasswordPropertyId)) &&
          SUCCEEDED(wanted_->put_AutomationElementMode(AutomationElementMode_None));
  }

  ~Automation() {
    if (wanted_ != nullptr) wanted_->Release();
    if (automation_ != nullptr) automation_->Release();
    if (initialized_) CoUninitialize();
  }

  Automation(const Automation&) = delete;
  Automation& operator=(const Automation&) = delete;

  bool ok() const { return ok_; }

  core::FieldKind ask() {
    IUIAutomationElement* element = nullptr;
    if (FAILED(automation_->GetFocusedElementBuildCache(wanted_, &element)) ||
        element == nullptr)
      return core::FieldKind::Unknown;
    BOOL password = FALSE;
    const HRESULT result = element->get_CachedIsPassword(&password);
    element->Release();
    if (FAILED(result)) return core::FieldKind::Unknown;
    return password != FALSE ? core::FieldKind::Password : core::FieldKind::Other;
  }

 private:
  IUIAutomation2* automation_ = nullptr;
  IUIAutomationCacheRequest* wanted_ = nullptr;
  bool initialized_ = false;
  bool ok_ = false;
};

template <class Shared>
void answer_questions(std::shared_ptr<Shared> shared) {
  {
    Automation automation;
    std::unique_lock lock(shared->mutex);
    shared->working = automation.ok();
    shared->ready = true;
    shared->changed.notify_all();
    while (automation.ok()) {
      shared->changed.wait(
          lock, [&] { return shared->quit || shared->asked != shared->answered; });
      if (shared->quit) break;
      const auto question = shared->asked;
      lock.unlock();
      const core::FieldKind answer = automation.ask();
      lock.lock();
      shared->answer = answer;
      shared->answered = question;
      shared->changed.notify_all();
    }
  }
  const std::lock_guard lock(shared->mutex);
  shared->finished = true;
  shared->changed.notify_all();
}

bool own_window_in_front() {
  DWORD process = 0;
  const HWND window = GetForegroundWindow();
  return window != nullptr && GetWindowThreadProcessId(window, &process) != 0 &&
         process == GetCurrentProcessId();
}

}  // namespace

UiaFieldProbe::~UiaFieldProbe() { stop(); }

bool UiaFieldProbe::start() {
  stop();
  auto shared = std::make_shared<Shared>();
  std::thread(&answer_questions<Shared>, shared).detach();
  std::unique_lock lock(shared->mutex);
  shared->changed.wait_for(lock, kStartWait, [&] { return shared->ready; });
  const bool working = shared->ready && shared->working;
  if (!working) shared->quit = true;
  lock.unlock();
  shared->changed.notify_all();
  if (working) shared_ = std::move(shared);
  return working;
}

void UiaFieldProbe::stop() {
  if (!shared_) return;
  {
    std::unique_lock lock(shared_->mutex);
    shared_->quit = true;
    shared_->changed.notify_all();
    shared_->changed.wait_for(lock, kStopWait, [&] { return shared_->finished; });
  }
  shared_.reset();
}

core::FieldKind UiaFieldProbe::focused_field() {
  if (!shared_) return core::FieldKind::Unknown;
  if (own_window_in_front()) return core::FieldKind::Other;
  std::unique_lock lock(shared_->mutex);
  // Still busy with an earlier question that took too long.
  if (shared_->asked != shared_->answered) return core::FieldKind::Unknown;
  const auto question = ++shared_->asked;
  shared_->changed.notify_all();
  const bool in_time =
      shared_->changed.wait_for(lock, std::chrono::milliseconds(kWaitMs),
                                [&] { return shared_->answered == question; });
  return in_time ? shared_->answer : core::FieldKind::Unknown;
}

}  // namespace textlib::win32
