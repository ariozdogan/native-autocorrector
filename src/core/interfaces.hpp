// What the core needs from a platform backend. No Win32 here.
#pragma once

#include <optional>
#include <string>

namespace textlib::core {

class ForegroundProcess {
 public:
  virtual ~ForegroundProcess() = default;
  // File name (or full path) of the focused process; nullopt if unknown.
  virtual std::optional<std::u32string> focused_process_name() = 0;
};

}  // namespace textlib::core
