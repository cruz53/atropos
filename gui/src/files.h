// Reading and writing files, with problems given as text instead of as dialogs.
#pragma once

#include <wx/string.h>

#include <string>

namespace files {

// Returns an empty string if it worked, or a reason such as "it could not be opened".
wxString read(const wxString& path, std::string& text);

// Writes to a temporary file first, so that a failure cannot damage the original.
bool write(const wxString& path, const std::string& text);

}  // namespace files
