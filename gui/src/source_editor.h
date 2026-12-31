// The text side: a code editor for .atp source.
#pragma once

#include <wx/stc/stc.h>

#include <string>
#include <vector>

#include "diagnostic.h"

class SourceEditor : public wxStyledTextCtrl {
public:
    SourceEditor(wxWindow* parent, int textSize);

    void setTextSize(int points);

    // The text as UTF-8, which is what the compiler reads.
    std::string source();
    // Replaces everything and clears the undo history.
    void setSource(const std::string& source);

    // Underlines the places the diagnostics point at.
    void showDiagnostics(const std::vector<atropos::Diagnostic>& diagnostics);

    void jumpTo(atropos::SourcePos pos);
    int caretLine() { return GetCurrentLine() + 1; }

private:
    int positionOf(atropos::SourcePos pos);
    void updateLineNumberWidth();
};
