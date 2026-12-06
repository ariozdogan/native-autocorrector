// Manual test program for the hooks. It shows only counts, states and reset
// reasons: never keys, text or program names. Keep it that way.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <mutex>
#include <thread>

#include <textlib/textlib.hpp>

namespace {

constexpr auto kRunFor = std::chrono::minutes(5);

std::atomic<bool> g_interrupted{false};
extern "C" void on_interrupt(int) { g_interrupted.store(true); }

const char* name(textlib::ResetReason reason) {
  using R = textlib::ResetReason;
  switch (reason) {
    case R::Manual: return "manual";
    case R::MouseClick: return "mouse click";
    case R::FocusChange: return "focus change";
    case R::Navigation: return "navigation key";
    case R::Shortcut: return "shortcut";
    case R::PasswordField: return "password field (paused)";
    case R::Ime: return "input method";
    case R::SessionLock: return "locked or asleep";
    case R::Interrupted: return "interrupted";
    case R::DeniedProcess: return "denied program (paused)";
    case R::InjectedInput: return "input from another program";
    case R::EventsLost: return "events lost";
    case R::UnsupportedInput: return "unsupported input";
    case R::UnverifiedField: return "field not checkable (paused)";
  }
  return "unknown";
}

std::mutex g_output;

class Reporter final : public textlib::Listener {
 public:
  // The arguments are typed text, so they are deliberately ignored.
  void on_text(std::u32string_view, std::u32string_view, std::uint64_t) override {}

  void on_reset(textlib::ResetReason reason, std::uint64_t) override {
    const std::lock_guard lock(g_output);
    std::printf("reset: %s\n", name(reason));
    std::fflush(stdout);
  }
};

bool same(const textlib::Session::Stats& a, const textlib::Session::Stats& b) {
  return a.events == b.events && a.text_keys == b.text_keys &&
         a.backspaces == b.backspaces && a.resets == b.resets &&
         a.hook_reinstalls == b.hook_reinstalls && a.paused == b.paused;
}

void print(const textlib::Session::Stats& s) {
  const std::lock_guard lock(g_output);
  std::printf("%s  events=%llu text_keys=%llu backspaces=%llu resets=%llu reinstalls=%llu\n",
              s.paused ? "PAUSED " : "running",
              static_cast<unsigned long long>(s.events),
              static_cast<unsigned long long>(s.text_keys),
              static_cast<unsigned long long>(s.backspaces),
              static_cast<unsigned long long>(s.resets),
              static_cast<unsigned long long>(s.hook_reinstalls));
  std::fflush(stdout);
}

}  // namespace

int main() {
  std::signal(SIGINT, on_interrupt);

  Reporter reporter;
  textlib::Session session;
  session.set_listener(&reporter);
  if (const auto status = session.start(); !status.ok()) {
    std::printf("start failed (error %d)\n", static_cast<int>(status.code));
    return 1;
  }
  std::printf("Monitoring input. Shows counts only. Ctrl+C to stop; stops by itself "
              "after five minutes.\n");

  const auto end = std::chrono::steady_clock::now() + kRunFor;
  textlib::Session::Stats last;
  while (!g_interrupted.load() && std::chrono::steady_clock::now() < end) {
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const auto now = session.stats();
    if (same(now, last)) continue;
    print(now);
    last = now;
  }

  session.stop();
  std::printf("Stopped.\n");
  return 0;
}
