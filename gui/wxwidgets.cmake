# Downloads and configures wxWidgets, the GUI library.
include(FetchContent)

# Date the downloaded files when they are unpacked, as newer CMake versions prefer.
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

set(wxBUILD_SHARED OFF CACHE BOOL "" FORCE)
set(wxBUILD_INSTALL OFF CACHE BOOL "" FORCE)
# Leave out image formats and extras the application does not use.
foreach(feature LIBTIFF LIBJPEG LIBSDL LIBLZMA LIBMSPACK WEBVIEW OPENGL)
  set(wxUSE_${feature} OFF CACHE BOOL "" FORCE)
endforeach()
set(wxUSE_STC ON CACHE BOOL "" FORCE)

FetchContent_Declare(wxwidgets
  URL https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.10/wxWidgets-3.2.10.tar.bz2
  URL_HASH SHA256=d66e929569947a4a5920699539089a9bda83a93e5f4917fb313a61f0c344b896
  SOURCE_SUBDIR do-not-add-automatically
)
FetchContent_MakeAvailable(wxwidgets)
# EXCLUDE_FROM_ALL builds only the parts of the library that are linked.
add_subdirectory(${wxwidgets_SOURCE_DIR} ${wxwidgets_BINARY_DIR} EXCLUDE_FROM_ALL)

# The editor component uses std::fill without including <algorithm>, which recent
# versions of Clang's C++ library no longer include indirectly.
target_compile_options(wxscintilla PRIVATE "SHELL:-include algorithm")
