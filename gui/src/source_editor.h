// The text side: a code editor for .atp source.
#pragma once

#include <wx/stc/stc.h>

#include <functional>
#include <string>
#include <vector>

#include "commands.h"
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

    // Puts a command where it belongs near the caret, and selects the part to fill in.
    // Returns false if it needs a place that the caret is not in.
    bool insert(const atropos::Command& command);

    // Set by the owner: which commands explain the words on a line.
    std::function<atropos::CommandSet(int)> commandSetAt;

    int caretLine() { return GetCurrentLine() + 1; }

private:
    int positionOf(atropos::SourcePos pos);
    void updateLineNumberWidth();
    void explain(int position);  // Shows a tooltip for what is there, if it is a command.
};
