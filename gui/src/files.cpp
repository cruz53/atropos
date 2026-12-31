#include "files.h"

#include <wx/ffile.h>
#include <wx/file.h>
#include <wx/log.h>

namespace files {

wxString read(const wxString& path, std::string& text) {
    wxLogNull quiet;  // wxWidgets would otherwise show its own message.
    wxFFile file(path, "rb");
    if (!file.IsOpened()) return "it could not be opened";
    text.resize(static_cast<std::size_t>(file.Length()));
    if (file.Read(&text[0], text.size()) != text.size()) return "it could not be read";
    const bool isText = text.find('\0') == std::string::npos &&
                        (text.empty() || !wxString::FromUTF8(text.data(), text.size()).empty());
    return isText ? "" : "it is not UTF-8 text";
}

bool write(const wxString& path, const std::string& text) {
    wxLogNull quiet;
    wxTempFile file(path);
    return file.IsOpened() && file.Write(text.data(), text.size()) && file.Commit();
}

}  // namespace files
