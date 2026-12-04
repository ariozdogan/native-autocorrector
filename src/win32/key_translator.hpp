// Win32: turns a key press into characters using the focused control's keyboard
// layout. Only English layouts are translated.
#pragma once

#include "core/interfaces.hpp"

namespace textlib::win32 {

class Win32Translator final : public core::KeyTranslator {
 public:
  // `focus` must outlive the translator.
  explicit Win32Translator(core::FocusProbe& focus);

  core::Translation translate(const core::InputEvent& event,
                              const core::ModifierState& modifiers) override;

 private:
  core::FocusProbe& focus_;
};

}  // namespace textlib::win32
