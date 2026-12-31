// The text side: a code editor for .atp source.
#pragma once

#include <wx/stc/stc.h>

#include <functional>
#include <string>
#include <vector>

#include "commands.h"
#include "diagnostic.h"
#include "drop.h"

class SourceEditor : public wxStyledTextCtrl {
public:
    SourceEditor(wxWindow* parent, int textSize);

    void setTextSize(int points);
    void useHardwareWords();  // Colors the words of a hardware file instead.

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
    // Makes the change that dropping a command on the drawing asks for.
    void apply(const atropos::Drop& drop, const atropos::Command& command);

    // Shows where a command dragged over the text would go. False if it cannot.
    bool dragOver(const wxPoint& window, const atropos::Command& command);
    void endDrag() { DoDragLeave(); }

    // Set by the owner: which commands explain the words on a line.
    std::function<atropos::CommandSet(int)> commandSetAt;

    // Set by the owner while a program is being simulated: the value of a name on a line.
    std::function<wxString(int, const std::string&)> valueOf;

    int caretLine() { return GetCurrentLine() + 1; }

private:
    int positionOf(atropos::SourcePos pos);
    void updateLineNumberWidth();
    void insertLines(const atropos::Command& command, int line);
    // Inserts text with the part to fill in between two backticks. Returns where that part
    // is, or -1 if there is none.
    int insertWithBlank(int position, std::string text, int& length);
    void finishInsert(int start, int length);
    void explain(int position);  // Shows a tooltip for what is there, if it is a command.
};
