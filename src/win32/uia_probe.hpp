// Win32: asks UI Automation whether the focused field is a password field, which
// finds those that browsers and modern apps draw themselves. It asks for that
// one property and nothing else: never a field's name or contents.
#pragma once

#include <memory>

#include "core/interfaces.hpp"

namespace textlib::win32 {

// The question is put on a thread of its own, which owns no window. A program
// slow to answer costs the caller at most kWaitMs and gives Unknown.
//
// Windows of this process answer Other without being asked: asking could wait on
// the very thread that is waiting for us. Their classic password boxes are still
// found by the window check.
class UiaFieldProbe final : public core::FieldProbe {
 public:
  static constexpr unsigned kWaitMs = 150;

  UiaFieldProbe() = default;
  ~UiaFieldProbe() override;
  UiaFieldProbe(const UiaFieldProbe&) = delete;
  UiaFieldProbe& operator=(const UiaFieldProbe&) = delete;

  // False if UI Automation is not available.
  bool start();
  void stop();

  core::FieldKind focused_field() override;

 private:
  struct Shared;
  std::shared_ptr<Shared> shared_;
};

}  // namespace textlib::win32
