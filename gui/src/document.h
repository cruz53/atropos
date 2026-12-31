// One open file: its text, its drawing, and what the compiler says about it. Each tab
// of the main window holds one.
#pragma once

#include <wx/splitter.h>
#include <wx/wx.h>

#include <ctime>
#include <functional>
#include <string>
#include <vector>

#include "commands.h"
#include "diagnostic.h"
#include "drawing_canvas.h"
#include "source_editor.h"

class Document : public wxPanel {
public:
    // What a document tells the main window.
    struct Events {
        std::function<void(const wxString&)> log;
        std::function<void(Document&)> analyzed;      // The problems may have changed.
        std::function<void(Document&)> titleChanged;
        std::function<void(Document&)> caretMoved;
    };

    Document(wxWindow* parent, int textSize, Events events);

    // ----- File

    bool open(const wxString& path);         // Shows a message and returns false if it fails.
    void startNew(const std::string& text);  // An untitled file.
    bool save();
    bool saveAs();
    bool confirmClose();  // False if the user wants to keep it open.
    void checkForOutsideChange();

    const wxString& path() const { return path_; }  // Empty until it has been saved.
    wxString name() const;
    bool isModified() const { return editor_->IsModified(); }
    bool isUntouched() const { return path_.empty() && !isModified(); }

    // ----- Compiler

    void analyze();
    const std::vector<atropos::Diagnostic>& diagnostics() const { return diagnostics_; }
    int errorCount() const { return errors_; }
    int warningCount() const { return warnings_; }

    // ----- View

    SourceEditor& editor() { return *editor_; }
    DrawingCanvas& canvas() { return *canvas_; }
    void jumpTo(atropos::SourcePos pos);
    // What can be written where the caret is, and then what else the file uses.
    std::vector<atropos::CommandSet> commandSets() const;
    void resetLayout();  // Puts moved boxes back to automatic placement.

private:
    void load(const wxString& path, const std::string& text);
    void showDrawing(bool isShown);
    wxString layoutPath() const { return path_ + ".layout"; }
    void loadLayout();
    void saveLayout();
    void complain(const wxString& message);

    Events events_;
    wxSplitterWindow* splitter_ = nullptr;
    SourceEditor* editor_ = nullptr;
    DrawingCanvas* canvas_ = nullptr;
    wxTimer refreshTimer_;

    wxString path_;
    std::time_t fileTime_ = 0;  // When the file on disk last changed, as far as we know.
    bool hasByteOrderMark_ = false;
    std::vector<atropos::Diagnostic> diagnostics_;
    int errors_ = 0;
    int warnings_ = 0;
};
