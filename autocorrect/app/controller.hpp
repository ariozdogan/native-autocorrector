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
// was typed, and that occurrence is then left alone.
//
// Thread-safe: textlib calls the listener on its own thread.
class Controller final : public textlib::Listener {
 public:
  // Both must outlive the controller.
  Controller(TypoList& typos, Typing& typing);
  ~Controller() override;

  void on_text(std::u32string_view appended, std::u32string_view buffer,
               std::uint64_t version) override;
  void on_reset(textlib::ResetReason reason, std::uint64_t version) override;

  // Leaves the last undone word alone from now on, and returns it (lower case)
  // so that it can be saved. nullopt if there is none.
  std::optional<std::u32string> ignore_last_undone();
  Counts counts() const;

 private:
  struct Applied {  // a correction that Backspace can still undo
    std::uint64_t version = 0;
    std::u32string after;  // the buffer right after it
    std::size_t start = 0;
    std::u32string original;
    std::size_t replacement_length = 0;
  };
  struct Kept {  // an undone word that must not be corrected again
    std::size_t start = 0;
    std::u32string original;
  };

  void backspaced(std::u32string_view buffer, std::uint64_t version);
  void typed(std::u32string_view buffer, std::uint64_t version);
  void forget_applied();
  void forget_kept();

  TypoList& typos_;
  Typing& typing_;
  mutable std::mutex mutex_;
  std::optional<Applied> applied_;
  std::optional<Kept> kept_;
  std::u32string last_undone_;
  std::uint64_t skip_through_ = 0;  // notices this old predate our own edit
  Counts counts_;
};

}  // namespace autocorrect
