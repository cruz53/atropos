// The main window: a tab for each open file, with the problems and the log below.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/aui/auibook.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/splitter.h>

#include <string>
#include <vector>

#include "command_pane.h"
#include "document.h"
#include "settings.h"
#include "simulator.h"
#include "variables_pane.h"

class MainFrame : public wxFrame {
public:
    MainFrame();

    void openFile(const wxString& path);

private:
    void buildMenus();
    void buildLayout();

    // Tabs
    Document* current() const;  // Null only until the last tab closed is replaced.
    Document* documentAt(std::size_t index) const;
    Document* addDocument();
    void newFile(const std::string& text);
    void newHardware(const atropos::HardwareTarget& target);
    atropos::ProjectPrograms readPrograms(const wxString& folder) const;
    void chooseFiles();
    void saveAll();
    bool closeAll();  // False if the user wants to keep something open.
    void closeTab();
    void afterClosingTab();
    void showDocument();  // Brings the window up to date with the current tab.
    void showCaret();
    void updateTitle(Document& document);

    // Simulator
    void toggleSimulation();
    void startSimulation();
    void stopSimulation();
    void togglePause();
    void stepSimulation();
    void showSimulation();  // Brings every tab and button up to date.
    void showState();       // The time and the buttons.
    void showFault(const atropos::RuntimeFault& fault);
    bool isSimulated(Document& document) const;

    // Compiler
    void compile();
    void writeCode(Document& document, const atropos::ProjectSettings& settings);
    // The settings that apply to a document. Adds the number of errors in them.
    atropos::ProjectSettings readSettings(const Document& document, int& errors);
    void showProblems();
    void log(const wxString& line);

    void editSettings();
    void showCommands(bool isShown);  // Shows or hides the command pane.

    wxSplitterWindow* columns_ = nullptr;  // The tabs, and the command pane.
    wxAuiNotebook* tabs_ = nullptr;
    CommandPane* commands_ = nullptr;
    wxNotebook* output_ = nullptr;
    wxListCtrl* problems_ = nullptr;
    wxTextCtrl* log_ = nullptr;
    VariablesPane* variables_ = nullptr;
    wxButton* simulateButton_ = nullptr;
    wxButton* pauseButton_ = nullptr;
    wxButton* stepButton_ = nullptr;
    wxStaticText* state_ = nullptr;
    Simulator simulator_;
    // What is being simulated: the tab that it was started from, and the files.
    Document* simulated_ = nullptr;
    std::vector<std::string> simulatedPaths_;
    int textSize_ = 10;
};
