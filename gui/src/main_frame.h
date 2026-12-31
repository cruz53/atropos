// The main window: a tab for each open file, with the problems and the log below.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/aui/auibook.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/splitter.h>

#include <string>

#include "command_pane.h"
#include "document.h"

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

    // Compiler
    void compile();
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
    int textSize_ = 10;
};
