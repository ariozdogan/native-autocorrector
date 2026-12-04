// Pure core: the raw input events the hooks hand to the worker. No Win32.
//
// Events hold key codes, so treat them like typed text: never log or persist.
#pragma once

#include <cstdint>

namespace textlib::core {

// The last three are notifications from the platform, queued with the input so
// that they stay in order.
enum class EventKind : std::uint8_t {
  KeyDown,
  KeyUp,
  MouseDown,
  FocusChanged,
  SessionLocked,
  SessionUnlocked,
  // For the editor; `scan` holds the edit's number.
  EditStarted,  // our start marker arrived: keys are now being held
  EditDone,     // the last event of our edit arrived
  HoldBroken,   // holding had to end early
};

enum class Origin : std::uint8_t {
  User,          // real hardware input
  Self,          // injected by this library (carries our tag)
  OtherProgram,  // injected by anything else
};

// `injected` is the hook's injected flag, `extra` the event's dwExtraInfo.
Origin origin_of(bool injected, std::uintptr_t extra, std::uintptr_t own_tag);

struct InputEvent {
  EventKind kind = EventKind::KeyDown;
  Origin origin = Origin::User;
  std::uint16_t vk = 0;    // Windows virtual-key code
  std::uint16_t scan = 0;
  bool extended = false;
  std::uint32_t time_ms = 0;
  std::uintptr_t window = 0;  // foreground window when the event happened
};

// Windows virtual-key numbers, repeated here so the core needs no windows.h.
namespace vk {
inline constexpr std::uint16_t Back = 0x08, Tab = 0x09, Return = 0x0D, Shift = 0x10,
    Control = 0x11, Menu = 0x12, Capital = 0x14, Escape = 0x1B, Space = 0x20,
    Prior = 0x21, Next = 0x22, End = 0x23, Home = 0x24, Left = 0x25, Up = 0x26,
    Right = 0x27, Down = 0x28, Insert = 0x2D, Delete = 0x2E, Digit0 = 0x30,
    Digit9 = 0x39, A = 0x41, Z = 0x5A, LWin = 0x5B, RWin = 0x5C, Numpad0 = 0x60,
    Divide = 0x6F, F1 = 0x70, F24 = 0x87, LShift = 0xA0, RShift = 0xA1,
    LControl = 0xA2, RControl = 0xA3, LMenu = 0xA4, RMenu = 0xA5, VolumeMute = 0xAD,
    VolumeUp = 0xAF, Oem1 = 0xBA, Oem3 = 0xC0, AbntC1 = 0xC1, AbntC2 = 0xC2,
    Oem4 = 0xDB, Oem8 = 0xDF, Oem102 = 0xE2, ProcessKey = 0xE5, Packet = 0xE7;
}  // namespace vk

}  // namespace textlib::core
