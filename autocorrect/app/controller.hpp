// Connects the corrector to the typing library: applies fixes and undoes them.
// No Windows code. Holds typed words only briefly, and never writes them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

#include "corrector/noisy_channel.hpp"
#include "corrector/typo_list.hpp"

namespace autocorrect {

// What the controller needs from textlib::Session.
class Typing {
 public:
  virtual ~Typing() = default;
  virtual textlib::Status apply(const textlib::Edit& edit) = 0;
  virtual textlib::Snapshot snapshot() const = 0;
};

struct Counts {
  std::uint64_t corrected = 0, undone = 0, failed = 0;
};

// Corrects a finished word. A Backspace straight after a correction restores what
// was typed, and that word is then left alone until the program exits.
//
// Thread-safe: textlib calls the listener on its own thread.
class Controller final : public textlib::Listener {
 public:
  // All must outlive the controller. Without a channel only listed typos are
  // fixed.
  Controller(TypoList& typos, Typing& typing, const NoisyChannel* channel = nullptr);
  ~Controller() override;

  void on_text(std::u32string_view appended, std::u32string_view buffer,
               std::uint64_t version) override;
  void on_reset(textlib::ResetReason reason, std::uint64_t version) override;

  // Leaves the last undone word alone from now on, and returns it (lower case)
  // so that it can be saved. nullopt if there is none.
  std::optional<std::u32string> ignore_last_undone();
  Counts counts() const;
  // Whether unlisted typos are guessed. On from the start if there is a channel.
  void set_guessing(bool on);
  bool guessing() const;

 private:
  struct Applied {  // a correction that Backspace can still undo
    std::uint64_t version = 0;
    std::u32string after;  // the buffer right after it
    std::size_t start = 0;
    std::u32string original;
    std::size_t replacement_length = 0;
  };
  void backspaced(std::u32string_view buffer, std::uint64_t version);
  void typed(std::u32string_view buffer, std::uint64_t version);
  void forget_applied();

  TypoList& typos_;
  Typing& typing_;
  const NoisyChannel* channel_;
  bool guessing_;
  mutable std::mutex mutex_;
  std::optional<Applied> applied_;
  std::u32string last_undone_;
  std::uint64_t skip_through_ = 0;  // notices this old predate our own edit
  Counts counts_;
};

}  // namespace autocorrect
