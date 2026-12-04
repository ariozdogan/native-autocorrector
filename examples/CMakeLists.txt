add_executable(textlib_monitor monitor/main.cpp)
target_link_libraries(textlib_monitor PRIVATE textlib::textlib)
textlib_set_options(textlib_monitor)

# The source lives under src/win32, the only place windows.h is allowed.
add_executable(textlib_password_box WIN32
  "${PROJECT_SOURCE_DIR}/src/win32/tools/password_box.cpp")
target_compile_definitions(textlib_password_box PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(textlib_password_box PRIVATE user32 gdi32)
textlib_set_options(textlib_password_box)
