include(wxwidgets.cmake)

add_executable(atropos WIN32
  src/command_drop.cpp
  src/command_pane.cpp
  src/document.cpp
  src/drawing_canvas.cpp
  src/files.cpp
  src/main.cpp
  src/main_frame.cpp
  src/settings_dialog.cpp
  src/shape_painter.cpp
  src/source_editor.cpp
)
target_link_libraries(atropos PRIVATE atropos_warnings atropos_view
  wx::stc wx::aui wx::core wx::base)
if(WIN32)
  target_sources(atropos PRIVATE src/atropos.rc)
endif()
