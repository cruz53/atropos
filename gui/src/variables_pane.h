// The Variables tab: what every input, output, and variable is while a program is being
// simulated, and a place to change them.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/listctrl.h>

#include <functional>
#include <vector>

#include "simulation.h"

class VariablesPane : public wxPanel {
public:
    explicit VariablesPane(wxWindow* parent);

    void show(atropos::Simulation* simulation);  // Null when nothing is running.
    void refreshValues();

    // Changes something as a person at the machine would. A variable that follows an input
    // changes that input. Returns something to tell the user, if there is a catch.
    wxString toggle(int item);
    wxString askForValue(int item);

    std::function<void(const wxString&)> onHint;
    std::function<void()> onChanged;

private:
    class List;

    void applyFilter();
    void showMenu(int item);
    int selectedItem() const;
    wxString change(int item, const std::string& text);
    void force(int item, bool isForced, const std::string& value);

    wxTextCtrl* filter_ = nullptr;
    List* list_ = nullptr;
    atropos::Simulation* simulation_ = nullptr;
    std::vector<int> rows_;  // Numbers of items.
};
