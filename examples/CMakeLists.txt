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

add_executable(textlib_typing_check WIN32
  "${PROJECT_SOURCE_DIR}/src/win32/tools/typing_check.cpp")
target_compile_definitions(textlib_typing_check PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(textlib_typing_check PRIVATE textlib::textlib user32 gdi32)
textlib_set_options(textlib_typing_check)

add_executable(textlib_autofix WIN32
  "${PROJECT_SOURCE_DIR}/src/win32/tools/autofix.cpp")
target_compile_definitions(textlib_autofix PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(textlib_autofix PRIVATE textlib::textlib user32 gdi32)
textlib_set_options(textlib_autofix)
