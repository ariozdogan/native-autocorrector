# The autocorrect program. It uses only textlib's public header, and textlib
# never depends on anything here.

# Embed data/typos.txt so the program needs no data files.
set(typos_file "${CMAKE_CURRENT_SOURCE_DIR}/data/typos.txt")
set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${typos_file}")
file(READ "${typos_file}" typos_hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," typos_bytes "${typos_hex}")
file(CONFIGURE OUTPUT "${generated_dir}/builtin_typos.inc"
     CONTENT "@typos_bytes@\n" @ONLY)

# Decides fixes. No Windows, no textlib.
add_library(autocorrect_corrector STATIC
  corrector/corrector.cpp
  corrector/dictionary.cpp
  corrector/noisy_channel.cpp
  corrector/typo_list.cpp)
target_include_directories(autocorrect_corrector PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
textlib_set_options(autocorrect_corrector)

# The app's behaviour, testable without Windows.
add_library(autocorrect_logic STATIC
  app/controller.cpp
  app/settings.cpp)
target_include_directories(autocorrect_logic PRIVATE "${generated_dir}")
target_link_libraries(autocorrect_logic PUBLIC autocorrect_corrector textlib::textlib)
textlib_set_options(autocorrect_logic)

if(TEXTLIB_BUILD_TESTS)
  add_subdirectory(tests)
endif()

add_executable(autocorrect_evaluate tools/evaluate.cpp)
target_link_libraries(autocorrect_evaluate PRIVATE autocorrect_logic)
target_compile_definitions(autocorrect_evaluate PRIVATE
  AUTOCORRECT_WORDS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/words"
  AUTOCORRECT_UNCHANGED="${CMAKE_CURRENT_SOURCE_DIR}/tools/unchanged_words.txt"
  AUTOCORRECT_UNCHANGED_FINAL="${CMAKE_CURRENT_SOURCE_DIR}/tools/unchanged_final.txt")
textlib_set_options(autocorrect_evaluate)

if(WIN32)
  add_executable(autocorrect_app WIN32 app/win32/main.cpp)
  set_target_properties(autocorrect_app PROPERTIES OUTPUT_NAME autocorrect)
  target_compile_definitions(autocorrect_app PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(autocorrect_app PRIVATE autocorrect_logic user32 shell32)
  textlib_set_options(autocorrect_app)

  # The word lists and their notices go in "data" next to the program.
  set(words_dir "${CMAKE_CURRENT_SOURCE_DIR}/data/words")
  set(words_out "$<TARGET_FILE_DIR:autocorrect_app>/data")
  add_custom_target(autocorrect_data ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${words_out}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${words_dir}/frequency.txt" "${words_dir}/suggest.txt"
      "${words_dir}/real.txt" "${words_dir}/leave_alone.txt"
      "${words_dir}/NOTICE.txt" "${words_out}"
    VERBATIM)
  add_dependencies(autocorrect_app autocorrect_data)
endif()
