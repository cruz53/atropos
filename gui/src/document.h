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
#include "project.h"
#include "simulation.h"
#include "source_editor.h"

class Document : public wxPanel {
public:
    // What a document tells the main window.
    struct Events {
        std::function<void(const wxString&)> log;
        std::function<void(Document&)> analyzed;      // The problems may have changed.
        std::function<void(Document&)> titleChanged;
        std::function<void(Document&)> caretMoved;
        std::function<void(const wxString&)> hint;  // Something short for the status bar.
        // The programs in a folder. If it is empty, those that are open.
        std::function<atropos::ProjectPrograms(const wxString&)> readPrograms;
        std::function<void(Document&)> loading;  // Its text is about to be replaced.
        std::function<void(const atropos::VariableSpot&)> variableChosen;  // In a live drawing.
    };

    Document(wxWindow* parent, int textSize, Events events);

    // ----- File

    bool open(const wxString& path);         // Shows a message and returns false if it fails.
    void startNew(const std::string& text);  // An untitled file.
    // An untitled hardware file for the programs in a folder, or for those that are open.
    void startHardware(const std::string& text, const wxString& folder);
    bool save();
    bool saveAs();
    bool confirmClose();  // False if the user wants to keep it open.
    void checkForOutsideChange();

    const wxString& path() const { return path_; }  // Empty until it has been saved.
    wxString name() const;
    bool isModified() const { return editor_->IsModified(); }
    bool isUntouched() const { return path_.empty() && !isModified() && !isHardware_; }
    bool isHardware() const { return isHardware_; }
    // Where it is, or will probably be saved. Empty if there is no telling.
    wxString folder() const;

    // ----- Compiler

    void analyze();
    const std::vector<atropos::Diagnostic>& diagnostics() const { return diagnostics_; }
    int errorCount() const { return errors_; }
    int warningCount() const { return warnings_; }
    // For a hardware file: programs beside it that have to be fixed first.
    const std::vector<atropos::ProjectPrograms::Problem>& programProblems() const {
        return programProblems_;
    }

    // ----- View

    SourceEditor& editor() { return *editor_; }
    DrawingCanvas& canvas() { return *canvas_; }
    void jumpTo(atropos::SourcePos pos);
    // Puts a command at the caret, or in the drawing. If it cannot go there, says why.
    void insert(const atropos::Command& command);
    void dropOnText(const wxPoint& window, const atropos::Command& command);
    void dropOnDrawing(const wxPoint& window, const atropos::Command& command);
    // What can be written where the caret is, and then what else the file uses.
    std::vector<atropos::CommandSet> commandSets() const;
    void resetLayout();  // Puts moved boxes back to automatic placement.

    // ----- Simulator

    // Shows a running program, or an ordinary one again if 'simulation' is null. While it
    // runs, the text cannot be changed.
    void showLive(const atropos::Simulation* simulation, const atropos::LiveValues& values);
    bool isLive() const { return isLive_; }

private:
    void load(const wxString& path, const std::string& text);
    void setHardware(bool isHardware);
    void refreshNow();  // If typing has not been looked at yet.
    void showDrawing(bool isShown);
    wxString layoutPath() const { return path_ + ".layout"; }
    void loadLayout();
    void saveLayout();
    void complain(const wxString& message);
    void explainReadOnly();

    Events events_;
    wxSplitterWindow* splitter_ = nullptr;
    SourceEditor* editor_ = nullptr;
    DrawingCanvas* canvas_ = nullptr;
    wxTimer refreshTimer_;

    wxString path_;
    std::time_t fileTime_ = 0;  // When the file on disk last changed, as far as we know.
    bool hasByteOrderMark_ = false;
    bool isHardware_ = false;
    bool isLive_ = false;
    wxString hardwareFolder_;  // For an untitled hardware file.
    std::vector<atropos::ProjectPrograms::Problem> programProblems_;
    std::vector<atropos::Diagnostic> diagnostics_;
    int errors_ = 0;
    int warnings_ = 0;
};
