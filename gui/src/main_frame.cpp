#include "main_frame.h"

#include <wx/dnd.h>
#include <wx/ffile.h>
#include <wx/filedlg.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/splitter.h>
#include <wx/stopwatch.h>

#include <utility>

#include "frontend.h"
#include "theme.h"

namespace {

constexpr int kRefreshDelay = 200;  // Milliseconds after the last keystroke.
const char* const kFileTypes = "Atropos source (*.atp)|*.atp|All files|*";

const char* const kNewFile = R"(PROGRAM Main

VAR
    StartPB, StopPB, MotorRun, Motor : BOOL;
    StartDelay : TON;
END_VAR

LADDER MotorControl

    RUNG MotorSeal
        (StartPB | MotorRun) & !StopPB -> MotorRun;

    RUNG DelayedStart
        MotorRun & StartDelay:TON(PT := T#3s) -> Motor;

END_LADDER

END_PROGRAM
)";

enum { idCompile = wxID_HIGHEST + 1, idZoomIn, idZoomOut, idZoomReset };

wxString count(int number, const wxString& noun) {
    return wxString::Format("%d %s%s", number, noun, number == 1 ? "" : "s");
}

class DropTarget : public wxFileDropTarget {
public:
    explicit DropTarget(MainFrame* frame) : frame_(frame) {}
    bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& files) override {
        if (files.size() != 1) return false;
        frame_->openFile(files[0]);
        return true;
    }

private:
    MainFrame* frame_;
};

}  // namespace

MainFrame::MainFrame() : wxFrame(nullptr, wxID_ANY, "Atropos") {
    buildMenus();
    buildLayout();
    CreateStatusBar(2);
    const int widths[] = {-1, FromDIP(160)};
    SetStatusWidths(2, widths);
    SetSize(FromDIP(wxSize(1280, 800)));
    Centre();

    refreshTimer_.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { refresh(); });
    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
        // Wait until the window has finished activating before showing a question.
        if (event.GetActive()) CallAfter([this] { checkForOutsideChange(); });
        event.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
        if (event.CanVeto() && !confirmDiscard()) {
            event.Veto();
            return;
        }
        Destroy();
    });

    log("Atropos started.");
    loadIntoEditor("", kNewFile);
}

void MainFrame::buildMenus() {
    auto* file = new wxMenu;
    file->Append(wxID_NEW, "&New\tCtrl+N");
    file->Append(wxID_OPEN, "&Open...\tCtrl+O");
    file->Append(wxID_SAVE, "&Save\tCtrl+S");
    file->Append(wxID_SAVEAS, "Save &As...\tCtrl+Shift+S");
    file->AppendSeparator();
    file->Append(wxID_EXIT, "E&xit");
    auto* build = new wxMenu;
    build->Append(idCompile, "&Compile\tF7");
    auto* view = new wxMenu;
    view->Append(idZoomIn, "Larger Ladder\tCtrl+=");
    view->Append(idZoomOut, "Smaller Ladder\tCtrl+-");
    view->Append(idZoomReset, "Normal Size\tCtrl+0");
    auto* menus = new wxMenuBar;
    menus->Append(file, "&File");
    menus->Append(build, "&Build");
    menus->Append(view, "&View");
    SetMenuBar(menus);

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { newFile(); }, wxID_NEW);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { chooseFile(); }, wxID_OPEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { save(); }, wxID_SAVE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { saveAs(); }, wxID_SAVEAS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { compile(); }, idCompile);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { canvas_->zoomIn(); }, idZoomIn);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { canvas_->zoomOut(); }, idZoomOut);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { canvas_->resetZoom(); }, idZoomReset);
}

void MainFrame::buildLayout() {
    auto* root = new wxPanel(this);
    root->SetBackgroundColour(theme::panel());

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto addButton = [&](const wxString& label, void (MainFrame::*action)()) {
        auto* button = new wxButton(root, wxID_ANY, label);
        button->Bind(wxEVT_BUTTON, [this, action](wxCommandEvent&) {
            (this->*action)();
            editor_->SetFocus();
        });
        buttons->Add(button, 0, wxALL, FromDIP(4));
    };
    addButton("Open", &MainFrame::chooseFile);
    auto* saveButton = new wxButton(root, wxID_ANY, "Save");
    saveButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        save();
        editor_->SetFocus();
    });
    buttons->Add(saveButton, 0, wxALL, FromDIP(4));
    addButton("Compile (F7)", &MainFrame::compile);

    auto* rows = new wxSplitterWindow(root, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                      wxSP_LIVE_UPDATE | wxSP_3DSASH);
    auto* columns = new wxSplitterWindow(rows, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                         wxSP_LIVE_UPDATE | wxSP_3DSASH);
    editor_ = new SourceEditor(columns);
    canvas_ = new LadderCanvas(columns);
    columns->SetMinimumPaneSize(FromDIP(150));
    columns->SetSashGravity(0.45);
    columns->SplitVertically(editor_, canvas_);

    output_ = new wxNotebook(rows, wxID_ANY);
    problems_ = new wxListCtrl(output_, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                               wxLC_REPORT | wxLC_SINGLE_SEL);
    problems_->AppendColumn("Line", wxLIST_FORMAT_RIGHT, FromDIP(60));
    problems_->AppendColumn("Type", wxLIST_FORMAT_LEFT, FromDIP(80));
    problems_->AppendColumn("ID", wxLIST_FORMAT_LEFT, FromDIP(90));
    problems_->AppendColumn("Message", wxLIST_FORMAT_LEFT, FromDIP(900));
    log_ = new wxTextCtrl(output_, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    log_->SetFont(wxFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE)));
    for (wxWindow* pane : {static_cast<wxWindow*>(problems_), static_cast<wxWindow*>(log_)}) {
        pane->SetBackgroundColour(theme::background());
        pane->SetForegroundColour(theme::text());
    }
    output_->AddPage(problems_, "Problems");
    output_->AddPage(log_, "Log");

    rows->SetMinimumPaneSize(FromDIP(80));
    rows->SetSashGravity(1.0);  // The output keeps its height when the window grows.
    rows->SplitHorizontally(columns, output_);
    // The panes have no real size until the window has been laid out.
    CallAfter([this, rows, columns] {
        rows->SetSashPosition(rows->GetSize().y - FromDIP(190));
        columns->SetSashPosition(columns->GetSize().x * 45 / 100);
    });

    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(buttons, 0, wxEXPAND);
    layout->Add(rows, 1, wxEXPAND);
    root->SetSizer(layout);

    // The editor would otherwise insert a dropped file's name as text.
    editor_->SetDropTarget(new DropTarget(this));
    canvas_->SetDropTarget(new DropTarget(this));

    canvas_->onRungClicked = [this](atropos::SourcePos pos) { editor_->jumpTo(pos); };
    problems_->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent& event) {
        editor_->jumpTo(diagnostics_.at(static_cast<std::size_t>(event.GetIndex())).pos);
        editor_->SetFocus();
    });
    editor_->Bind(wxEVT_STC_CHANGE, [this](wxStyledTextEvent& event) {
        refreshTimer_.StartOnce(kRefreshDelay);
        event.Skip();
    });
    editor_->Bind(wxEVT_STC_UPDATEUI, [this](wxStyledTextEvent& event) {
        canvas_->selectLine(editor_->caretLine());
        SetStatusText(wxString::Format("Line %d, column %d", editor_->caretLine(),
                                       editor_->GetColumn(editor_->GetCurrentPos()) + 1),
                      1);
        event.Skip();
    });
    for (auto type : {wxEVT_STC_SAVEPOINTLEFT, wxEVT_STC_SAVEPOINTREACHED}) {
        editor_->Bind(type, [this](wxStyledTextEvent& event) {
            updateTitle();
            event.Skip();
        });
    }
}

// ---------------------------------------------------------------------------
// Files

wxString MainFrame::displayName() const {
    return path_.empty() ? wxString("Untitled") : wxFileName(path_).GetFullName();
}

void MainFrame::updateTitle() {
    SetTitle((editor_->IsModified() ? "*" : "") + displayName() + " - Atropos");
}

void MainFrame::loadIntoEditor(const wxString& path, const std::string& text) {
    path_ = path;
    fileTime_ = path.empty() ? 0 : wxFileModificationTime(path);
    hasByteOrderMark_ = text.compare(0, 3, "\xEF\xBB\xBF") == 0;
    editor_->setSource(hasByteOrderMark_ ? text.substr(3) : text);
    updateTitle();
    refresh();
}

void MainFrame::newFile() {
    if (confirmDiscard()) loadIntoEditor("", kNewFile);
}

void MainFrame::chooseFile() {
    wxFileDialog dialog(this, "Open", "", "", kFileTypes, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) openFile(dialog.GetPath());
}

bool MainFrame::readFile(const wxString& path, std::string& text) {
    wxString problem;
    wxLogNull quiet;  // Report problems here instead of in a separate wxWidgets dialog.
    wxFFile file(path, "rb");
    if (!file.IsOpened()) {
        problem = "it could not be opened";
    } else {
        text.resize(static_cast<std::size_t>(file.Length()));
        if (file.Read(&text[0], text.size()) != text.size()) {
            problem = "it could not be read";
        } else if (text.find('\0') != std::string::npos ||
                   (!text.empty() && wxString::FromUTF8(text.data(), text.size()).empty())) {
            problem = "it is not UTF-8 text";
        }
    }
    if (problem.empty()) return true;
    log("Could not open " + path + ": " + problem + ".");
    wxMessageBox("Could not open\n" + path + "\n\nbecause " + problem + ".", "Atropos",
                 wxOK | wxICON_ERROR, this);
    return false;
}

void MainFrame::openFile(const wxString& path) {
    if (!confirmDiscard()) return;
    wxFileName name(path);
    name.MakeAbsolute();
    std::string text;
    if (!readFile(name.GetFullPath(), text)) return;
    loadIntoEditor(name.GetFullPath(), text);
    log("Opened " + path_);
}

bool MainFrame::save() {
    if (path_.empty()) return saveAs();

    if (fileTime_ != 0 && wxFileExists(path_) && wxFileModificationTime(path_) != fileTime_) {
        const int answer = wxMessageBox(
            displayName() + " was changed by another program after you opened it.\n\n"
                            "Replace those changes with yours?",
            "Atropos", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES) return false;
    }

    std::string text = editor_->source();
    if (hasByteOrderMark_) text.insert(0, "\xEF\xBB\xBF");
    bool written = false;
    {
        // Written to a temporary file first, so a failure cannot damage the original.
        wxLogNull quiet;
        wxTempFile file(path_);
        written = file.IsOpened() && file.Write(text.data(), text.size()) && file.Commit();
    }
    if (!written) {
        log("Could not save " + path_);
        wxMessageBox("Could not save\n" + path_ + "\n\nYour changes are still in the editor.",
                     "Atropos", wxOK | wxICON_ERROR, this);
        return false;
    }
    fileTime_ = wxFileModificationTime(path_);
    editor_->SetSavePoint();
    updateTitle();
    log("Saved " + path_);
    return true;
}

bool MainFrame::saveAs() {
    wxFileDialog dialog(this, "Save As", "", path_.empty() ? wxString("untitled.atp") : displayName(),
                        kFileTypes, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) return false;
    const wxString previousPath = path_;
    const std::time_t previousTime = fileTime_;
    wxFileName name(dialog.GetPath());
    if (!name.HasExt()) name.SetExt("atp");
    path_ = name.GetFullPath();
    fileTime_ = 0;  // The dialog already asked about replacing an existing file.
    if (save()) return true;
    path_ = previousPath;
    fileTime_ = previousTime;
    return false;
}

bool MainFrame::confirmDiscard() {
    if (!editor_->IsModified()) return true;
    const int answer = wxMessageBox("Save changes to " + displayName() + "?", "Atropos",
                                    wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    if (answer == wxCANCEL) return false;
    return answer == wxNO || save();
}

// Another editor, or git, may change the file while it is open here.
void MainFrame::checkForOutsideChange() {
    if (path_.empty() || !wxFileExists(path_)) return;
    const std::time_t now = wxFileModificationTime(path_);
    if (now == fileTime_) return;

    if (editor_->IsModified()) {
        fileTime_ = now;  // Ask once per change.
        const int answer = wxMessageBox(
            displayName() + " was changed by another program.\n\n"
                            "Reload it and lose the changes you have not saved?",
            "Atropos", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES) return;
    }
    std::string text;
    fileTime_ = now;
    if (!readFile(path_, text)) return;
    const int line = editor_->caretLine();
    loadIntoEditor(path_, text);
    editor_->jumpTo({line, 1});
    log("Reloaded " + path_ + ", which was changed by another program.");
}

// ---------------------------------------------------------------------------
// Compiler

void MainFrame::analyzeSource() {
    refreshTimer_.Stop();
    atropos::Diagnostics diagnostics;
    atropos::SourceFile file = atropos::analyze(editor_->source(), diagnostics);
    diagnostics_ = diagnostics.sorted();
    errors_ = diagnostics.errorCount();
    warnings_ = diagnostics.warningCount();
    canvas_->show(std::move(file));
}

void MainFrame::refresh() {
    analyzeSource();
    showProblems();
}

void MainFrame::showProblems() {
    editor_->showDiagnostics(diagnostics_);
    problems_->Freeze();
    problems_->DeleteAllItems();
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
        const atropos::Diagnostic& diagnostic = diagnostics_[i];
        const bool isError = diagnostic.severity == atropos::Severity::Error;
        const long row = problems_->InsertItem(static_cast<long>(i),
                                               wxString::Format("%d", diagnostic.pos.line));
        problems_->SetItem(row, 1, isError ? "Error" : "Warning");
        problems_->SetItem(row, 2, diagnostic.id);
        problems_->SetItem(row, 3, wxString::FromUTF8(diagnostic.message.c_str()));
        problems_->SetItemTextColour(row, isError ? theme::error()
                                                  : theme::warning());
    }
    problems_->Thaw();
    output_->SetPageText(0, diagnostics_.empty()
                                ? wxString("Problems")
                                : wxString::Format("Problems (%zu)", diagnostics_.size()));
    SetStatusText(diagnostics_.empty()
                      ? wxString("No problems")
                      : count(errors_, "error") + ", " + count(warnings_, "warning"));
}

void MainFrame::compile() {
    wxStopWatch timer;
    analyzeSource();
    const long elapsed = timer.Time();
    showProblems();

    log("Compiling " + displayName() + (editor_->IsModified() ? " (with unsaved changes)" : ""));
    for (const atropos::Diagnostic& diagnostic : diagnostics_) {
        log("  " + wxString::FromUTF8(
                       atropos::format(displayName().utf8_string(), diagnostic).c_str()));
    }
    const wxString totals = count(errors_, "error") + ", " + count(warnings_, "warning");
    if (errors_ > 0) {
        log(wxString::Format("Compile failed: %s (%ld ms)", totals, elapsed));
    } else {
        log(wxString::Format("Source is valid: %s (%ld ms). No program was built: code "
                             "generation is not available yet.",
                             totals, elapsed));
    }
    output_->SetSelection(1);
    editor_->SetFocus();  // On Windows, choosing a tab takes the focus with it.
}

void MainFrame::log(const wxString& line) {
    log_->AppendText(wxDateTime::Now().FormatISOTime() + "  " + line + "\n");
}
