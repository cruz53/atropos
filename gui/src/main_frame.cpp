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
#include "generate.h"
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
    idSimulate,
    idPause,
    idStep,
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
        stopSimulation();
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
    auto* simulate = new wxMenu;
    simulate->Append(idSimulate, "&Start or Stop\tF5");
    simulate->Append(idPause, "&Pause or Continue\tF6");
    simulate->Append(idStep, "Run One &Scan\tF10");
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
    menus->Append(simulate, "&Simulate");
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
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { toggleSimulation(); }, idSimulate);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { togglePause(); }, idPause);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { stepSimulation(); }, idStep);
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
        return button;
    };
    addButton("Open", wxID_OPEN);
    addButton("Save", wxID_SAVE);
    addButton("Compile (F7)", idCompile);
    simulateButton_ = addButton("Simulate (F5)", idSimulate);
    pauseButton_ = addButton("Continue (F6)", idPause);  // The longest it will say.
    stepButton_ = addButton("Scan (F10)", idStep);
    state_ = new wxStaticText(root, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                              wxST_NO_AUTORESIZE);
    state_->SetFont(state_->GetFont().Bold());
    buttons->Add(state_, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(12));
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
    variables_ = new VariablesPane(output_);
    variables_->onHint = [this](const wxString& text) { SetStatusText(text); };
    variables_->onChanged = [this] { showSimulation(); };
    output_->AddPage(variables_, "Variables");

    simulator_.onChanged = [this] {
        if (current() != nullptr) current()->canvas().refreshLive();
        variables_->refreshValues();
        showState();
    };
    simulator_.onFault = [this](const atropos::RuntimeFault& fault) { showFault(fault); };
    showState();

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
        Document* document = documentAt(static_cast<std::size_t>(event.GetSelection()));
        if (!document->confirmClose()) event.Veto();
        else if (document == simulated_) stopSimulation();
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
    events.loading = [this](Document& document) {
        if (document.isLive()) stopSimulation();
    };
    events.variableChosen = [this](const atropos::VariableSpot& variable) {
        const int item = simulator_.simulation()->find(variable.program, variable.name);
        if (item < 0) return;
        const bool isFlag = simulator_.simulation()->items()[static_cast<std::size_t>(item)].type ==
                            atropos::ElementaryType::Bool;
        SetStatusText(isFlag ? variables_->toggle(item) : variables_->askForValue(item));
    };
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
        atropos::SourceFile file = atropos::analyze(source, ignored);
        for (auto& program :
             atropos::programInterfaces(file, document.name().utf8_string())) {
            // Two examples can have the same name. The first one is used.
            const bool isNew = std::none_of(
                open.programs.begin(), open.programs.end(),
                [&](const auto& other) { return atropos::sameName(other.name, program.name); });
            if (isNew) open.programs.push_back(std::move(program));
        }
        open.sources.push_back({"", std::move(file)});
    }
    if (folder.empty()) return open;
    return atropos::readProjectPrograms(folder.utf8_string(), saved);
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
    if (current() == simulated_) stopSimulation();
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
    if (simulator_.isActive() && !document->isLive() && isSimulated(*document)) showSimulation();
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
    const atropos::ProjectSettings settings = readSettings(document, errors);
    log("  Integer overflow: " + wxString(std::string(nameOf(settings.integerOverflow))));

    for (const atropos::Diagnostic& diagnostic : document.diagnostics()) {
        log("  " + wxString::FromUTF8(
                       atropos::format(document.name().utf8_string(), diagnostic).c_str()));
    }
    const wxString totals =
        count(errors, "error") + ", " + count(document.warningCount(), "warning");
    if (errors > 0) {
        log(wxString::Format("Compile failed: %s (%ld ms)", totals, elapsed));
    } else {
        log(wxString::Format("Source is valid: %s (%ld ms).", totals, elapsed));
        if (document.isHardware()) {
            writeCode(document, settings);
        } else {
            log("  To make code for a controller, compile the hardware file. F5 simulates.");
        }
    }
    output_->SetSelection(1);
    document.editor().SetFocus();  // On Windows, choosing a tab takes the focus with it.
}

// Makes the C++ for the controller, and says how to put it on the board.
void MainFrame::writeCode(Document& document, const atropos::ProjectSettings& settings) {
    if (document.folder().empty()) {
        log("  Save the hardware file to make code. It goes in a folder beside it.");
        return;
    }
    const atropos::ProjectPrograms project = readPrograms(document.folder());
    atropos::Diagnostics ignored;  // The tab already has them.
    const atropos::HardwareFile hardware =
        atropos::analyzeHardware(document.editor().source(), &project.programs, ignored);
    std::vector<const atropos::SourceFile*> files;
    for (const auto& source : project.sources) files.push_back(&source.file);
    const atropos::GeneratedProject code = atropos::generateProject(files, hardware, settings);
    for (const auto& problem : code.problems) {
        log(wxString::Format("  No code was made. Line %d: ", problem.pos.line) +
            wxString::FromUTF8(problem.message.c_str()) + ".");
    }
    if (!code.problems.empty()) return;
    std::string folder;
    const std::string problem =
        atropos::writeProject(code, document.folder().utf8_string(), folder);
    if (!problem.empty()) {
        log("  No code was made: " + wxString::FromUTF8(problem.c_str()) + ".");
        return;
    }
    const wxString path = "\"" + wxString::FromUTF8(folder.c_str()) + "\"";
    log("  The code is in " + path);
    log("  To build it:    arduino-cli compile " + path);
    log("  To load it:     arduino-cli upload -p PORT " + path);
    log("  Loading it starts it, and its outputs can move something. arduino-cli board list "
        "shows the PORT.");
}

atropos::ProjectSettings MainFrame::readSettings(const Document& document, int& errors) {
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
    return settings;
}

void MainFrame::log(const wxString& line) {
    log_->AppendText(wxDateTime::Now().FormatISOTime() + "  " + line + "\n");
}

// ---------------------------------------------------------------------------
// Simulator

// From a hardware file, everything in its folder runs together, with its I/O. From a
// program file, only that file runs.
void MainFrame::startSimulation() {
    Document& document = *current();
    document.analyze();
    int errors = document.errorCount();
    for (const auto& problem : document.programProblems()) {
        log("Fix " + wxString::FromUTF8(problem.fileName.c_str()) + " first: " +
            wxString::FromUTF8(problem.message.c_str()) + ".");
        ++errors;
    }
    const atropos::ProjectSettings settings = readSettings(document, errors);
    const std::string source = document.editor().source();
    atropos::Diagnostics ignored;  // The tab already has them.
    atropos::ProjectPrograms project;
    atropos::HardwareFile hardware;
    if (document.isHardware()) {
        project = readPrograms(document.folder());
        hardware = atropos::analyzeHardware(source, &project.programs, ignored);
    } else {
        project.sources.push_back({document.path().utf8_string(),
                                   atropos::analyze(source, ignored)});
        if (errors == 0 && project.sources.front().file.programs.empty()) {
            log("There is no program to simulate.");
            ++errors;
        }
    }
    if (errors > 0) {
        log("Not started. Fix the errors first.");
        output_->SetSelection(document.errorCount() > 0 ? 0 : 1);
        return;
    }

    std::vector<const atropos::SourceFile*> files;
    simulatedPaths_.clear();
    for (const atropos::ProjectPrograms::Source& part : project.sources) {
        files.push_back(&part.file);
        simulatedPaths_.push_back(part.path);
    }
    simulated_ = &document;
    log("Simulating " + document.name() +
        (document.isHardware() ? " and the programs in its folder." : ". Its I/O is not included; "
                                 "for that, start from the hardware file."));
    auto simulation = std::make_unique<atropos::Simulation>(
        files, document.isHardware() ? &hardware : nullptr, settings);
    variables_->show(simulation.get());
    output_->SetSelection(2);
    simulator_.start(std::move(simulation));
    showSimulation();
    document.editor().SetFocus();
    SetStatusText("Double-click a contact in the drawing, or a row in Variables, to change it.");
}

void MainFrame::stopSimulation() {
    if (!simulator_.isActive()) return;
    simulated_ = nullptr;
    variables_->show(nullptr);
    // Before it is gone, because the tabs still use it.
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        if (documentAt(i)->isLive()) documentAt(i)->showLive(nullptr, {});
    }
    simulator_.stop();
    showState();
    SetStatusText("");
    log("Simulation stopped.");
}

void MainFrame::toggleSimulation() {
    if (simulator_.isActive()) stopSimulation();
    else startSimulation();
}

void MainFrame::togglePause() {
    if (!simulator_.isActive() || simulator_.simulation()->hasStopped()) return;
    simulator_.setPaused(!simulator_.isPaused());
    showState();
}

void MainFrame::stepSimulation() {
    if (!simulator_.isActive()) return;
    if (simulator_.isPaused()) simulator_.step();
    else togglePause();  // The first press only stops the clock.
}

bool MainFrame::isSimulated(Document& document) const {
    if (&document == simulated_) return true;
    if (document.isHardware()) return false;
    if (document.path().empty()) {
        // Untitled programs belong to an untitled hardware file.
        return simulated_ != nullptr && simulated_->isHardware() && simulated_->folder().empty();
    }
    return std::any_of(simulatedPaths_.begin(), simulatedPaths_.end(),
                       [&document](const std::string& path) {
                           return !path.empty() && wxFileName(wxString::FromUTF8(path.c_str()))
                                                       .SameAs(wxFileName(document.path()));
                       });
}

void MainFrame::showSimulation() {
    if (!simulator_.isActive()) return;
    const atropos::LiveValues values = simulator_.liveValues();
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        Document& document = *documentAt(i);
        if (!document.isLive() && isSimulated(document)) {
            document.showLive(simulator_.simulation(), values);
        }
    }
    current()->canvas().refreshLive();
    showState();
}

void MainFrame::showState() {
    const bool isActive = simulator_.isActive();
    const bool isFaulted = isActive && simulator_.simulation()->hasStopped();
    simulateButton_->SetLabel(isActive ? "Stop (F5)" : "Simulate (F5)");
    pauseButton_->SetLabel(simulator_.isPaused() && !isFaulted ? "Continue (F6)" : "Pause (F6)");
    pauseButton_->Enable(isActive && !isFaulted);
    stepButton_->Enable(isActive && !isFaulted);
    wxString text;
    if (isActive) {
        const std::int64_t tenths = simulator_.simulation()->time() / 100'000'000;
        text = isFaulted               ? "STOPPED BY A FAULT"
               : simulator_.isPaused() ? "PAUSED"
                                       : "SIMULATING";
        text += wxString::Format("   %lld.%lld s", static_cast<long long>(tenths / 10),
                                 static_cast<long long>(tenths % 10));
    }
    if (text == state_->GetLabel()) return;
    state_->SetForegroundColour(isFaulted               ? theme::error()
                                : simulator_.isPaused() ? theme::warning()
                                                        : theme::powered());
    state_->SetLabel(text);
}

void MainFrame::showFault(const atropos::RuntimeFault& fault) {
    const std::string& program = simulator_.simulation()->programName(fault.program);
    log("Fault in " + wxString::FromUTF8(program.c_str()) +
        wxString::Format(", line %d: ", fault.pos.line) +
        wxString::FromUTF8(fault.message.c_str()) +
        (fault.isStopping ? ". All programs stopped. The outputs are off, or at their ELSE value."
                          : ". The programs go on. This is logged once."));
    if (!fault.isStopping) return;
    output_->SetSelection(1);
    for (std::size_t i = 0; i < tabs_->GetPageCount(); ++i) {
        Document& document = *documentAt(i);
        if (!isSimulated(document)) continue;
        for (const atropos::Program& other : document.canvas().file().programs) {
            if (!atropos::sameName(other.name, program)) continue;
            tabs_->SetSelection(i);
            document.jumpTo(fault.pos);
            return;
        }
    }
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
