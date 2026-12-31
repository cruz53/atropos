#include "document.h"

#include <wx/filedlg.h>
#include <wx/filefn.h>
#include <wx/filename.h>

#include <algorithm>
#include <utility>

#include "files.h"
#include "frontend.h"
#include "theme.h"

namespace {

constexpr int kRefreshDelay = 200;  // Milliseconds after the last keystroke.
const char* const kByteOrderMark = "\xEF\xBB\xBF";

}  // namespace

Document::Document(wxWindow* parent, int textSize, Events events)
    : wxPanel(parent), events_(std::move(events)) {
    SetBackgroundColour(theme::panel());
    splitter_ = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                     wxSP_LIVE_UPDATE | wxSP_3DSASH);
    editor_ = new SourceEditor(splitter_, textSize);
    canvas_ = new DrawingCanvas(splitter_);
    splitter_->SetMinimumPaneSize(FromDIP(150));
    splitter_->SetSashGravity(0.45);
    splitter_->Initialize(editor_);
    canvas_->Hide();
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(splitter_, 1, wxEXPAND);
    SetSizer(layout);

    canvas_->onClicked = [this](atropos::SourcePos pos) { editor_->jumpTo(pos); };
    canvas_->onLayoutChanged = [this] { saveLayout(); };
    editor_->commandSetAt = [this](int line) { return commandSetAt(canvas_->file(), line); };

    refreshTimer_.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { analyze(); });
    editor_->Bind(wxEVT_STC_CHANGE, [this](wxStyledTextEvent& event) {
        refreshTimer_.StartOnce(kRefreshDelay);
        event.Skip();
    });
    editor_->Bind(wxEVT_STC_UPDATEUI, [this](wxStyledTextEvent& event) {
        canvas_->selectLine(editor_->caretLine());
        events_.caretMoved(*this);
        event.Skip();
    });
    for (auto type : {wxEVT_STC_SAVEPOINTLEFT, wxEVT_STC_SAVEPOINTREACHED}) {
        editor_->Bind(type, [this](wxStyledTextEvent& event) {
            events_.titleChanged(*this);
            event.Skip();
        });
    }
}

void Document::complain(const wxString& message) {
    wxMessageBox(message, "Atropos", wxOK | wxICON_ERROR, this);
}

// ---------------------------------------------------------------------------
// File

wxString Document::name() const {
    return path_.empty() ? wxString("Untitled") : wxFileName(path_).GetFullName();
}

void Document::load(const wxString& path, const std::string& text) {
    path_ = path;
    fileTime_ = path.empty() ? 0 : wxFileModificationTime(path);
    hasByteOrderMark_ = text.compare(0, 3, kByteOrderMark) == 0;
    editor_->setSource(hasByteOrderMark_ ? text.substr(3) : text);
    loadLayout();
    events_.titleChanged(*this);
    analyze();
}

bool Document::open(const wxString& path) {
    std::string text;
    const wxString problem = files::read(path, text);
    if (!problem.empty()) {
        events_.log("Could not open " + path + ": " + problem + ".");
        complain("Could not open\n" + path + "\n\nbecause " + problem + ".");
        return false;
    }
    load(path, text);
    events_.log("Opened " + path);
    return true;
}

void Document::startNew(const std::string& text) { load("", text); }

bool Document::save() {
    if (path_.empty()) return saveAs();

    if (fileTime_ != 0 && wxFileExists(path_) && wxFileModificationTime(path_) != fileTime_) {
        const int answer = wxMessageBox(
            name() + " was changed by another program after you opened it.\n\n"
                     "Replace those changes with yours?",
            "Atropos", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES) return false;
    }
    if (!files::write(path_, (hasByteOrderMark_ ? kByteOrderMark : "") + editor_->source())) {
        events_.log("Could not save " + path_);
        complain("Could not save\n" + path_ + "\n\nYour changes are still in the editor.");
        return false;
    }
    fileTime_ = wxFileModificationTime(path_);
    editor_->SetSavePoint();
    events_.titleChanged(*this);
    events_.log("Saved " + path_);
    return true;
}

bool Document::saveAs() {
    wxFileDialog dialog(this, "Save As", "", path_.empty() ? wxString("untitled.atp") : name(),
                        "Atropos source (*.atp)|*.atp|All files|*",
                        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) return false;
    const wxString previousPath = path_;
    const std::time_t previousTime = fileTime_;
    wxFileName chosen(dialog.GetPath());
    if (!chosen.HasExt()) chosen.SetExt("atp");
    path_ = chosen.GetFullPath();
    fileTime_ = 0;  // The dialog already asked about replacing an existing file.
    if (!save()) {
        path_ = previousPath;
        fileTime_ = previousTime;
        return false;
    }
    saveLayout();  // Boxes stay where they were put.
    return true;
}

bool Document::confirmClose() {
    if (!isModified()) return true;
    const int answer = wxMessageBox("Save changes to " + name() + "?", "Atropos",
                                    wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    if (answer == wxCANCEL) return false;
    return answer == wxNO || save();
}

// Another editor, or git, may change the file while it is open here.
void Document::checkForOutsideChange() {
    if (path_.empty() || !wxFileExists(path_)) return;
    const std::time_t now = wxFileModificationTime(path_);
    if (now == fileTime_) return;
    fileTime_ = now;  // Ask once per change.

    if (isModified()) {
        const int answer = wxMessageBox(
            name() + " was changed by another program.\n\n"
                     "Reload it and lose the changes you have not saved?",
            "Atropos", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES) return;
    }
    std::string text;
    const wxString problem = files::read(path_, text);
    if (!problem.empty()) {
        events_.log("Could not reload " + path_ + ": " + problem + ".");
        return;
    }
    const int line = editor_->caretLine();
    load(path_, text);
    editor_->jumpTo({line, 1});
    events_.log("Reloaded " + path_ + ", which was changed by another program.");
}

// ---------------------------------------------------------------------------
// Compiler

void Document::analyze() {
    refreshTimer_.Stop();
    atropos::Diagnostics diagnostics;
    atropos::SourceFile file = atropos::analyze(editor_->source(), diagnostics);
    diagnostics_ = diagnostics.sorted();
    errors_ = diagnostics.errorCount();
    warnings_ = diagnostics.warningCount();

    // Structured Text has no drawing, so a file with nothing else gets the full width.
    // A file with no bodies, perhaps because it is being typed, is left as it is.
    bool hasText = false;
    bool hasDrawing = false;
    for (const atropos::Program& program : file.programs) {
        for (const atropos::Body& body : program.bodies) {
            (std::holds_alternative<atropos::StBody>(body) ? hasText : hasDrawing) = true;
        }
    }
    if (hasDrawing || hasText) showDrawing(hasDrawing);

    canvas_->show(std::move(file));
    editor_->showDiagnostics(diagnostics_);
    events_.analyzed(*this);
}

// ---------------------------------------------------------------------------
// View

void Document::showDrawing(bool isShown) {
    if (isShown == splitter_->IsSplit()) return;
    if (isShown) {
        canvas_->Show();
        const int width = splitter_->GetSize().x;
        splitter_->SplitVertically(editor_, canvas_, width * 45 / 100);
        // On a new tab, the size is not known until the tab has been laid out.
        CallAfter([this] {
            if (splitter_->IsSplit()) {
                splitter_->SetSashPosition(splitter_->GetSize().x * 45 / 100);
            }
        });
    } else {
        splitter_->Unsplit(canvas_);
    }
}

std::vector<atropos::CommandSet> Document::commandSets() const {
    constexpr auto structure = atropos::CommandSet::Structure;
    const atropos::SourceFile& file = canvas_->file();
    const atropos::CommandSet here = commandSetAt(file, editor_->caretLine());
    if (here != structure) return {here, structure};
    for (const atropos::Program& program : file.programs) {
        if (program.bodies.empty()) continue;
        const atropos::SourcePos first =
            std::visit([](const auto& body) { return body.pos; }, program.bodies.front());
        const atropos::CommandSet language = commandSetAt(file, first.line);
        // Variables come first only while they are being declared.
        const bool isDeclaring = !program.declarations.empty() &&
                                 editor_->caretLine() >= program.declarations[0].typePos.line - 1;
        if (isDeclaring) return {structure, language};
        return {language, structure};
    }
    return {structure};
}

void Document::jumpTo(atropos::SourcePos pos) {
    editor_->jumpTo(pos);
    editor_->SetFocus();
}

void Document::loadLayout() {
    std::string text;
    if (!path_.empty() && wxFileExists(layoutPath())) files::read(layoutPath(), text);
    canvas_->setLayout(atropos::Layout::parse(text));
}

// Saved right away, and apart from the source: moving a box does not change the program.
void Document::saveLayout() {
    if (path_.empty()) return;  // Saved together with the file.
    if (canvas_->layout().isEmpty()) {
        if (wxFileExists(layoutPath())) wxRemoveFile(layoutPath());
    } else if (!files::write(layoutPath(), canvas_->layout().toText())) {
        events_.log("Could not save " + layoutPath());
    }
}

void Document::resetLayout() {
    if (canvas_->layout().isEmpty()) return;
    canvas_->setLayout({});
    saveLayout();
    events_.log("All boxes in " + name() + " are placed automatically again.");
}
