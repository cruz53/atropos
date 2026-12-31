#include "main_frame.h"

#include <wx/config.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/stopwatch.h>

#include <algorithm>
#include <map>
#include <utility>

#include "command_drop.h"
#include "examples.h"
#include "files.h"
#include "frontend.h"
#include "settings.h"
#include "settings_dialog.h"
#include "text.h"
#include "theme.h"

namespace {

const char* const kTextSizeKey = "TextSize";
const char* const kCommandsKey = "ShowCommands";
constexpr int kCommandsWidth = 270;

enum {
    idCompile = wxID_HIGHEST + 1,
    idSaveAll,
    idNextTab,
    idPreviousTab,
    idZoomIn,
    idZoomOut,
    idZoomReset,
    idResetLayout,
    idCommands,
    idNewExample,  // Followed by one more for each example, and then for each target.
                   // Keep it last.
};

wxString count(int number, const wxString& noun) {
    return wxString::Format("%d %s%s", number, noun, number == 1 ? "" : "s");
}

// Where the settings for a file are kept: the project file that already applies to it,
// or a new one in its own folder. Empty for a file that has not been saved.
wxString projectFileFor(const wxString& path) {
    if (path.empty()) return "";
    const std::string found = atropos::findProjectFile(path.utf8_string());
    if (!found.empty()) return wxString::FromUTF8(found.c_str());
    const std::string name(atropos::kProjectFileName);
    return wxFileName(wxFileName(path).GetPath(), wxString::FromUTF8(name.c_str())).GetFullPath();
}

}  // namespace

MainFrame::MainFrame() : wxFrame(nullptr, wxID_ANY, "Atropos") {
    textSize_ = static_cast<int>(wxConfig::Get()->ReadLong(kTextSizeKey, 10));
    if (textSize_ < 6 || textSize_ > 32) textSize_ = 10;

    CreateStatusBar(2);
    const int widths[] = {-1, FromDIP(160)};
    SetStatusWidths(2, widths);
    buildMenus();
    buildLayout();
    SetSize(FromDIP(wxSize(1280, 800)));
    Centre();

    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
        // Wait until the window has finished activating before showing a question.
        if (event.GetActive()) {
            CallAfter([this] {
                for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
                    documentAt(i)->checkForOutsideChange();
                }
            });
        }
        event.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
        if (event.CanVeto() && !closeAll()) {
            event.Veto();
            return;
        }
        Destroy();
    });

    log("Atropos started.");
    newFile(kExamples[0].source);
}

void MainFrame::buildMenus() {
    auto* examples = new wxMenu;
    int id = idNewExample;
    for (const Example& example : kExamples) {
        examples->Append(id, example.language);
        const std::string source = example.source;
        Bind(wxEVT_MENU, [this, source](wxCommandEvent&) { newFile(source); }, id++);
    }
    auto* hardware = new wxMenu;
    for (const atropos::HardwareTarget& target : atropos::hardwareTargets()) {
        hardware->Append(id, wxString::FromUTF8(target.title));
        Bind(wxEVT_MENU, [this, &target](wxCommandEvent&) { newHardware(target); }, id++);
    }
    auto* file = new wxMenu;
    file->Append(wxID_NEW, "&New\tCtrl+N");
    file->AppendSubMenu(examples, "New &From Example");
    file->AppendSubMenu(hardware, "New &Hardware File");
    file->Append(wxID_OPEN, "&Open...\tCtrl+O");
    file->Append(wxID_SAVE, "&Save\tCtrl+S");
    file->Append(wxID_SAVEAS, "Save &As...\tCtrl+Shift+S");
    file->Append(idSaveAll, "Save A&ll\tCtrl+Alt+S");
    file->Append(wxID_CLOSE, "&Close Tab\tCtrl+W");
    file->AppendSeparator();
    file->Append(wxID_PREFERENCES, "Se&ttings...\tCtrl+,");
    file->AppendSeparator();
    file->Append(wxID_EXIT, "E&xit");
    auto* build = new wxMenu;
    build->Append(idCompile, "&Compile\tF7");
    auto* view = new wxMenu;
    view->AppendCheckItem(idCommands, "&Commands\tF4");
    view->AppendSeparator();
    view->Append(idNextTab, "&Next Tab\tCtrl+PgDn");
    view->Append(idPreviousTab, "&Previous Tab\tCtrl+PgUp");
    view->AppendSeparator();
    view->Append(idZoomIn, "&Larger Drawing\tCtrl+=");
    view->Append(idZoomOut, "&Smaller Drawing\tCtrl+-");
    view->Append(idZoomReset, "N&ormal Size\tCtrl+0");
    view->AppendSeparator();
    view->Append(idResetLayout, "Place All Boxes &Automatically");
    auto* menus = new wxMenuBar;
    menus->Append(file, "&File");
    menus->Append(build, "&Build");
    menus->Append(view, "&View");
    SetMenuBar(menus);

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { newFile(kExamples[0].source); }, wxID_NEW);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { chooseFiles(); }, wxID_OPEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->save(); }, wxID_SAVE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->saveAs(); }, wxID_SAVEAS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { saveAll(); }, idSaveAll);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { editSettings(); }, wxID_PREFERENCES);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { compile(); }, idCompile);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { tabs_->AdvanceSelection(true); }, idNextTab);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { tabs_->AdvanceSelection(false); }, idPreviousTab);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->canvas().zoomIn(); }, idZoomIn);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->canvas().zoomOut(); }, idZoomOut);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->canvas().resetZoom(); }, idZoomReset);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { current()->resetLayout(); }, idResetLayout);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { closeTab(); }, wxID_CLOSE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { showCommands(!columns_->IsSplit()); }, idCommands);
}

void MainFrame::buildLayout() {
    auto* root = new wxPanel(this);
    root->SetBackgroundColour(theme::panel());

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    const auto addButton = [&](const wxString& label, int command) {
        auto* button = new wxButton(root, wxID_ANY, label);
        button->Bind(wxEVT_BUTTON, [this, command](wxCommandEvent&) {
            wxCommandEvent event(wxEVT_MENU, command);
            ProcessWindowEvent(event);
            current()->editor().SetFocus();
        });
        buttons->Add(button, 0, wxALL, FromDIP(4));
    };
    addButton("Open", wxID_OPEN);
    addButton("Save", wxID_SAVE);
    addButton("Compile (F7)", idCompile);
    buttons->AddStretchSpacer();
    addButton("Commands (F4)", idCommands);
    addButton("Settings", wxID_PREFERENCES);

    auto* rows = new wxSplitterWindow(root, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                      wxSP_LIVE_UPDATE | wxSP_3DSASH);
    columns_ = new wxSplitterWindow(rows, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                    wxSP_LIVE_UPDATE | wxSP_3DSASH);
    commands_ = new CommandPane(columns_);
    commands_->onChosen = [this](const atropos::Command& command) {
        current()->insert(command);
    };
    tabs_ = new wxAuiNotebook(columns_, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                              wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE | wxAUI_NB_SCROLL_BUTTONS |
                                  wxAUI_NB_CLOSE_ON_ALL_TABS | wxAUI_NB_MIDDLE_CLICK_CLOSE |
                                  wxNO_BORDER);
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
    rows->SplitHorizontally(columns_, output_);
    columns_->SetMinimumPaneSize(FromDIP(150));
    columns_->SetSashGravity(1.0);
    columns_->Initialize(tabs_);
    commands_->Hide();
    // The panes have no real size until the window has been laid out.
    CallAfter([this, rows] {
        rows->SetSashPosition(rows->GetSize().y - FromDIP(190));
        showCommands(wxConfig::Get()->ReadBool(kCommandsKey, true));
    });

    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(buttons, 0, wxEXPAND);
    layout->Add(rows, 1, wxEXPAND);
    root->SetSizer(layout);

    tabs_->Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, [this](wxAuiNotebookEvent&) {
        showDocument();
        // There is no tab for a moment after the last one closes.
        if (current() != nullptr) current()->editor().SetFocus();
    });
    tabs_->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, [this](wxAuiNotebookEvent& event) {
        if (!documentAt(static_cast<std::size_t>(event.GetSelection()))->confirmClose()) {
            event.Veto();
        }
    });
    tabs_->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSED, [this](wxAuiNotebookEvent&) { afterClosingTab(); });
    problems_->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent& event) {
        const auto index = static_cast<std::size_t>(event.GetIndex());
        if (index < current()->diagnostics().size()) {
            current()->jumpTo(current()->diagnostics()[index].pos);
        }
    });
}

// ---------------------------------------------------------------------------
// Tabs

Document* MainFrame::documentAt(std::size_t index) const {
    return static_cast<Document*>(tabs_->GetPage(index));
}

Document* MainFrame::current() const {
    const int selection = tabs_->GetSelection();
    return selection < 0 ? nullptr : documentAt(static_cast<std::size_t>(selection));
}

Document* MainFrame::addDocument() {
    Document::Events events;
    events.log = [this](const wxString& line) { log(line); };
    events.titleChanged = [this](Document& document) { updateTitle(document); };
    events.analyzed = [this](Document& document) {
        if (&document != current()) return;
        showProblems();
        commands_->show(document.commandSets());
    };
    events.caretMoved = [this](Document& document) {
        if (&document == current()) showCaret();
    };
    events.hint = [this](const wxString& text) {
        SetStatusText(text);
        wxBell();
    };
    events.readPrograms = [this](const wxString& folder) { return readPrograms(folder); };
    auto* document = new Document(tabs_, textSize_, events);

    CommandDropTarget::Handlers onText;
    onText.openFiles = [this](const wxArrayString& files) {
        for (const wxString& file : files) openFile(file);
    };
    CommandDropTarget::Handlers onDrawing = onText;
    onText.over = [document](const wxPoint& point, const atropos::Command& command) {
        return document->editor().dragOver(point, command);
    };
    onText.leave = [document] { document->editor().endDrag(); };
    onText.drop = [document](const wxPoint& point, const atropos::Command& command) {
        document->dropOnText(point, command);
    };
    onDrawing.over = [this, document](const wxPoint& point, const atropos::Command& command) {
        const atropos::Drop drop = document->canvas().dragOver(point, command);
        SetStatusText(drop.reason);
        return drop.kind != atropos::Drop::Kind::Refused;
    };
    onDrawing.leave = [document] { document->canvas().endDrag(); };
    onDrawing.drop = [document](const wxPoint& point, const atropos::Command& command) {
        document->dropOnDrawing(point, command);
    };
    document->editor().SetDropTarget(new CommandDropTarget(onText));
    document->canvas().SetDropTarget(new CommandDropTarget(onDrawing));
    // The height of the tabs is measured here, so the name must not be empty.
    tabs_->AddPage(document, document->name(), true);
    return document;
}

void MainFrame::newFile(const std::string& text) {
    Document* document = addDocument();
    document->startNew(text);
    document->editor().SetFocus();
}

void MainFrame::newHardware(const atropos::HardwareTarget& target) {
    const wxString folder = current()->folder();
    const std::string text =
        atropos::hardwareTemplate(target, "Machine", readPrograms(folder).programs);
    Document* document = addDocument();
    document->startHardware(text, folder);
    document->editor().SetFocus();
    log("New hardware file for " + wxString::FromUTF8(target.title) +
        ". Its I/O links are suggestions: check them, then remove the \"//\".");
}

atropos::ProjectPrograms MainFrame::readPrograms(const wxString& folder) const {
    std::map<std::string, std::string> saved;
    atropos::ProjectPrograms open;
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        Document& document = *documentAt(i);
        if (document.isHardware()) continue;
        const std::string source = document.editor().source();
        if (!document.path().empty()) saved.emplace(document.path().utf8_string(), source);
        if (!folder.empty()) continue;
        atropos::Diagnostics ignored;  // Shown in its own tab.
        for (auto& program : atropos::programInterfaces(atropos::analyze(source, ignored),
                                                        document.name().utf8_string())) {
            // Two examples can have the same name. The first one is used.
            const bool isNew = std::none_of(
                open.programs.begin(), open.programs.end(),
                [&](const auto& other) { return atropos::sameName(other.name, program.name); });
            if (isNew) open.programs.push_back(std::move(program));
        }
    }
    return folder.empty() ? open : atropos::readProjectPrograms(folder.utf8_string(), saved);
}

void MainFrame::openFile(const wxString& path) {
    wxFileName name(path);
    name.MakeAbsolute();
    const wxString fullPath = name.GetFullPath();
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        const wxString& other = documentAt(i)->path();
        if (!other.empty() && wxFileName(other).SameAs(name)) {
            tabs_->SetSelection(i);
            return;
        }
    }
    // Use the current tab if it only holds an example that was never touched.
    Document* document = current();
    const bool isReused = document != nullptr && document->isUntouched();
    if (!isReused) document = addDocument();
    if (!document->open(fullPath) && !isReused) {
        tabs_->DeletePage(static_cast<std::size_t>(tabs_->GetPageIndex(document)));
    }
    showDocument();
}

void MainFrame::chooseFiles() {
    wxFileDialog dialog(this, "Open", "", "",
                        "Atropos files (*.atp;*.hardware)|*.atp;*.hardware|All files|*",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
    if (dialog.ShowModal() != wxID_OK) return;
    wxArrayString paths;
    dialog.GetPaths(paths);
    for (const wxString& path : paths) openFile(path);
}

void MainFrame::saveAll() {
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        if (documentAt(i)->isModified() && !documentAt(i)->save()) return;
    }
}

bool MainFrame::closeAll() {
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        if (!documentAt(i)->isModified()) continue;
        tabs_->SetSelection(i);  // Show what the question is about.
        if (!documentAt(i)->confirmClose()) return false;
    }
    return true;
}

void MainFrame::closeTab() {
    if (!current()->confirmClose()) return;
    tabs_->DeletePage(static_cast<std::size_t>(tabs_->GetSelection()));
    afterClosingTab();
}

void MainFrame::afterClosingTab() {
    if (tabs_->GetPageCount() == 0) newFile(kExamples[0].source);
    showDocument();
}

void MainFrame::showDocument() {
    Document* document = current();
    if (document == nullptr) return;
    // The programs that it refers to may have changed in another tab.
    if (document->isHardware()) document->analyze();
    updateTitle(*document);
    showProblems();
    showCaret();
}

void MainFrame::showCaret() {
    commands_->show(current()->commandSets());
    SourceEditor& editor = current()->editor();
    SetStatusText(wxString::Format("Line %d, column %d", editor.caretLine(),
                                   editor.GetColumn(editor.GetCurrentPos()) + 1),
                  1);
}

void MainFrame::updateTitle(Document& document) {
    const wxString name = (document.isModified() ? "*" : "") + document.name();
    const int index = tabs_->GetPageIndex(&document);
    if (index != wxNOT_FOUND) {
        tabs_->SetPageText(static_cast<std::size_t>(index), name);
        tabs_->SetPageToolTip(static_cast<std::size_t>(index), document.path());
    }
    if (&document == current()) SetTitle(name + " - Atropos");
}

// ---------------------------------------------------------------------------
// Compiler

void MainFrame::showProblems() {
    const Document& document = *current();
    const std::vector<atropos::Diagnostic>& diagnostics = document.diagnostics();
    problems_->Freeze();
    problems_->DeleteAllItems();
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        const atropos::Diagnostic& diagnostic = diagnostics[i];
        const bool isError = diagnostic.severity == atropos::Severity::Error;
        const long row = problems_->InsertItem(static_cast<long>(i),
                                               wxString::Format("%d", diagnostic.pos.line));
        problems_->SetItem(row, 1, isError ? "Error" : "Warning");
        problems_->SetItem(row, 2, diagnostic.id);
        problems_->SetItem(row, 3, wxString::FromUTF8(diagnostic.message.c_str()));
        problems_->SetItemTextColour(row, isError ? theme::error() : theme::warning());
    }
    problems_->Thaw();
    output_->SetPageText(0, diagnostics.empty()
                                ? wxString("Problems")
                                : wxString::Format("Problems (%zu)", diagnostics.size()));
    SetStatusText(diagnostics.empty() ? wxString("No problems")
                                      : count(document.errorCount(), "error") + ", " +
                                            count(document.warningCount(), "warning"));
}

void MainFrame::compile() {
    Document& document = *current();
    wxStopWatch timer;
    document.analyze();
    const long elapsed = timer.Time();

    log("Compiling " + document.name() + (document.isModified() ? " (with unsaved changes)" : ""));

    int errors = document.errorCount();
    for (const auto& problem : document.programProblems()) {
        log("  Fix " + wxString::FromUTF8(problem.fileName.c_str()) + " first: " +
            wxString::FromUTF8(problem.message.c_str()) + ".");
        ++errors;
    }
    const wxString projectFile = projectFileFor(document.path());
    std::string settingsText;
    if (!projectFile.empty() && wxFileExists(projectFile)) {
        const wxString problem = files::read(projectFile, settingsText);
        if (!problem.empty()) log("  Could not read " + projectFile + ": " + problem + ".");
    }
    atropos::Diagnostics settingsDiagnostics;
    const atropos::ProjectSettings settings =
        atropos::parseSettings(settingsText, settingsDiagnostics);
    errors += settingsDiagnostics.errorCount();
    for (const atropos::Diagnostic& diagnostic : settingsDiagnostics.sorted()) {
        log("  " + wxString::FromUTF8(
                       atropos::format(projectFile.utf8_string(), diagnostic).c_str()));
    }
    const std::string overflow(nameOf(settings.integerOverflow));
    log("  Integer overflow: " + wxString(overflow) +
        (settingsText.empty() ? " (the default)" : " (from " + projectFile + ")"));

    for (const atropos::Diagnostic& diagnostic : document.diagnostics()) {
        log("  " + wxString::FromUTF8(
                       atropos::format(document.name().utf8_string(), diagnostic).c_str()));
    }
    const wxString totals =
        count(errors, "error") + ", " + count(document.warningCount(), "warning");
    if (errors > 0) {
        log(wxString::Format("Compile failed: %s (%ld ms)", totals, elapsed));
    } else {
        log(wxString::Format("Source is valid: %s (%ld ms). No program was built: code "
                             "generation is not available yet.",
                             totals, elapsed));
    }
    output_->SetSelection(1);
    document.editor().SetFocus();  // On Windows, choosing a tab takes the focus with it.
}

void MainFrame::log(const wxString& line) {
    log_->AppendText(wxDateTime::Now().FormatISOTime() + "  " + line + "\n");
}

// ---------------------------------------------------------------------------
// Settings

void MainFrame::showCommands(bool isShown) {
    if (isShown && !columns_->IsSplit()) {
        commands_->Show();
        columns_->SplitVertically(tabs_, commands_, -FromDIP(kCommandsWidth));
    } else if (!isShown && columns_->IsSplit()) {
        columns_->Unsplit(commands_);
    }
    GetMenuBar()->Check(idCommands, isShown);
    wxConfig::Get()->Write(kCommandsKey, isShown);
}

void MainFrame::editSettings() {
    const wxString projectFile = projectFileFor(current()->path());
    std::string text;
    if (!projectFile.empty() && wxFileExists(projectFile)) {
        const wxString problem = files::read(projectFile, text);
        if (!problem.empty()) {
            wxMessageBox("Could not read\n" + projectFile + "\n\nbecause " + problem + ".",
                         "Atropos", wxOK | wxICON_ERROR, this);
            return;
        }
    }
    atropos::Diagnostics ignored;  // Reported when compiling.
    const atropos::ProjectSettings before = atropos::parseSettings(text, ignored);

    SettingsDialog dialog(this, projectFile, before, textSize_);
    if (dialog.ShowModal() != wxID_OK) return;

    const atropos::ProjectSettings after = dialog.projectSettings();
    if (!projectFile.empty() && after.integerOverflow != before.integerOverflow) {
        const std::string value(nameOf(after.integerOverflow));
        if (files::write(projectFile,
                         atropos::withSetting(text, "execution", "integer_overflow", value))) {
            log("Set integer overflow to " + wxString(value) + " in " + projectFile);
        } else {
            wxMessageBox("Could not save\n" + projectFile, "Atropos", wxOK | wxICON_ERROR, this);
        }
    }
    if (dialog.textSize() != textSize_) {
        textSize_ = dialog.textSize();
        wxConfig::Get()->Write(kTextSizeKey, textSize_);
        wxConfig::Get()->Flush();
        for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
            documentAt(i)->editor().setTextSize(textSize_);
        }
    }
}
