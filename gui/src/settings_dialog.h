// The settings window: how programs run, saved with the project, and how the editor
// looks, saved for this user.
#pragma once

#include <wx/spinctrl.h>
#include <wx/wx.h>

#include <vector>

#include "settings.h"

class SettingsDialog : public wxDialog {
public:
    // projectFile: where the execution settings are kept, or will be. Empty if there is
    // no saved file open, so that there is no project to keep them with.
    SettingsDialog(wxWindow* parent, const wxString& projectFile,
                   const atropos::ProjectSettings& settings, int textSize);

    atropos::ProjectSettings projectSettings() const;
    int textSize() const { return textSize_->GetValue(); }

private:
    wxWindow* makeExecutionPage(wxWindow* parent, const wxString& projectFile,
                                const atropos::ProjectSettings& settings);
    wxWindow* makeEditorPage(wxWindow* parent, int textSize);

    std::vector<wxRadioButton*> overflowButtons_;  // In the order of the choices.
    wxSpinCtrl* textSize_ = nullptr;
};
