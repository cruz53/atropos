include(wxwidgets.cmake)

add_executable(atropos WIN32
  src/ladder_canvas.cpp
  src/main.cpp
  src/main_frame.cpp
  src/source_editor.cpp
)
target_link_libraries(atropos PRIVATE atropos_warnings atropos_view wx::stc wx::core wx::base)
if(WIN32)
  target_sources(atropos PRIVATE src/atropos.rc)
endif()
