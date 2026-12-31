#include "settings_dialog.h"

#include <wx/notebook.h>

using atropos::IntegerOverflow;

namespace {

struct OverflowChoice {
    IntegerOverflow value;
    const char* label;
};

constexpr OverflowChoice kOverflowChoices[] = {
    {IntegerOverflow::Wrap, "Wrap around, and record a fault"},
    {IntegerOverflow::Hold, "Hold at the largest or smallest value, and record a fault"},
    {IntegerOverflow::Fault, "Stop the program with a fault"},
};

}  // namespace

SettingsDialog::SettingsDialog(wxWindow* parent, const wxString& projectFile,
                               const atropos::ProjectSettings& settings, int textSize)
    : wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
    auto* pages = new wxNotebook(this, wxID_ANY);
    pages->AddPage(makeExecutionPage(pages, projectFile, settings), "Execution");
    pages->AddPage(makeEditorPage(pages, textSize), "Editor");
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(pages, 1, wxEXPAND | wxALL, FromDIP(10));
    layout->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(layout);
    SetMinSize(GetSize());
    CentreOnParent();
}

wxWindow* SettingsDialog::makeExecutionPage(wxWindow* parent, const wxString& projectFile,
                                            const atropos::ProjectSettings& settings) {
    auto* page = new wxPanel(parent);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    const int gap = FromDIP(8);

    auto* title = new wxStaticText(page, wxID_ANY, "When a whole number overflows");
    title->SetFont(title->GetFont().Bold());
    layout->Add(title, 0, wxALL, gap);
    for (const OverflowChoice& choice : kOverflowChoices) {
        const long style = overflowButtons_.empty() ? wxRB_GROUP : 0;
        auto* button = new wxRadioButton(page, wxID_ANY, choice.label, wxDefaultPosition,
                                         wxDefaultSize, style);
        button->SetValue(choice.value == settings.integerOverflow);
        button->Enable(!projectFile.empty());
        overflowButtons_.push_back(button);
        layout->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);
    }

    const wxString note =
        projectFile.empty()
            ? wxString("These are saved with the project. Save the open file first, so that\n"
                       "there is a folder to keep them in.")
            : "These change how the program runs, so they are saved with the project in\n" +
                  projectFile;
    layout->Add(new wxStaticText(page, wxID_ANY, note), 0, wxALL, gap);
    page->SetSizer(layout);
    return page;
}

wxWindow* SettingsDialog::makeEditorPage(wxWindow* parent, int textSize) {
    auto* page = new wxPanel(parent);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    const int gap = FromDIP(8);
    textSize_ = new wxSpinCtrl(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                               wxSP_ARROW_KEYS, 6, 32, textSize);
    row->Add(new wxStaticText(page, wxID_ANY, "Text size"), 0, wxALL | wxALIGN_CENTER_VERTICAL,
             gap);
    row->Add(textSize_, 0, wxALL, gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(row);
    page->SetSizer(layout);
    return page;
}

atropos::ProjectSettings SettingsDialog::projectSettings() const {
    atropos::ProjectSettings settings;
    for (std::size_t i = 0; i < overflowButtons_.size(); ++i) {
        if (overflowButtons_[i]->GetValue()) settings.integerOverflow = kOverflowChoices[i].value;
    }
    return settings;
}
