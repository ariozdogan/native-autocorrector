// The copy of config/denylist.ini embedded at build time.
#pragma once

#include <string_view>

namespace textlib::core {

std::string_view default_denylist_text();

}  // namespace textlib::core
