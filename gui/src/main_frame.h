// The main window: text on the left, ladder on the right, problems and log below.
#pragma once

#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/wx.h>

#include <ctime>
#include <string>
#include <vector>

#include "diagnostic.h"
#include "ladder_canvas.h"
#include "source_editor.h"

class MainFrame : public wxFrame {
public:
    MainFrame();

    void openFile(const wxString& path);

private:
    void buildMenus();
    void buildLayout();

    // Files
    void newFile();
    void chooseFile();
    bool save();
    bool saveAs();
    bool confirmDiscard();  // False if the user wants to keep editing.
    bool readFile(const wxString& path, std::string& text);
    void loadIntoEditor(const wxString& path, const std::string& text);
    void checkForOutsideChange();
    void updateTitle();

    // Compiler
    void refresh();   // Runs shortly after each edit; updates the picture and problems.
    void compile();   // Runs on request; also writes to the log.
    void analyzeSource();
    void showProblems();
    void log(const wxString& line);
    wxString displayName() const;

    SourceEditor* editor_ = nullptr;
    LadderCanvas* canvas_ = nullptr;
    wxNotebook* output_ = nullptr;
    wxListCtrl* problems_ = nullptr;
    wxTextCtrl* log_ = nullptr;

    wxTimer refreshTimer_;
    wxString path_;               // Empty until the file has been saved.
    std::time_t fileTime_ = 0;    // When the file on disk last changed, as far as we know.
    bool hasByteOrderMark_ = false;
    std::vector<atropos::Diagnostic> diagnostics_;
    int errors_ = 0;
    int warnings_ = 0;
};
