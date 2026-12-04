add_executable(textlib_monitor monitor/main.cpp)
target_link_libraries(textlib_monitor PRIVATE textlib::textlib)
textlib_set_options(textlib_monitor)
