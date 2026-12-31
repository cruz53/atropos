#include "variables_pane.h"

#include <algorithm>

#include "theme.h"

using atropos::Simulation;
using Kind = atropos::Simulation::Item::Kind;

namespace {

wxString toWx(const std::string& text) { return wxString::FromUTF8(text.c_str()); }

const char* nameOfKind(Kind kind) {
    switch (kind) {
        case Kind::Input: return "Input";
        case Kind::Output: return "Output";
        case Kind::Status: return "Device status";
        case Kind::Variable: return "Variable";
        case Kind::Block: return "Function block";
        case Kind::Step: return "Chart step";
    }
    return "";
}

bool isBool(const Simulation& simulation, int item) {
    return simulation.items()[static_cast<std::size_t>(item)].type ==
           atropos::ElementaryType::Bool;
}

}  // namespace

// Asks for each cell when it is about to be drawn, so the number of variables does not
// matter.
class VariablesPane::List : public wxListCtrl {
public:
    explicit List(VariablesPane* pane)
        : wxListCtrl(pane, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                     wxLC_REPORT | wxLC_VIRTUAL | wxLC_SINGLE_SEL),
          pane_(pane) {
        on_.SetTextColour(theme::powered());
        forced_.SetTextColour(theme::warning());
    }

private:
    int itemAt(long row) const { return pane_->rows_[static_cast<std::size_t>(row)]; }

    wxString OnGetItemText(long row, long column) const override {
        if (pane_->simulation_ == nullptr) return "";
        const int number = itemAt(row);
        const Simulation& simulation = *pane_->simulation_;
        const Simulation::Item& item = simulation.items()[static_cast<std::size_t>(number)];
        switch (column) {
            case 0: return toWx(item.name);
            case 1: return toWx(simulation.text(number));
            case 2: return toWx(std::string(nameOf(item.type)));
            case 3: return toWx(item.program);
            default: break;
        }
        if (simulation.isForced(number)) return "Forced";
        const int input = simulation.inputOf(number);
        if (input >= 0) {
            return "Follows " + toWx(simulation.items()[static_cast<std::size_t>(input)].name);
        }
        return nameOfKind(item.kind);
    }

    wxListItemAttr* OnGetItemAttr(long row) const override {
        if (pane_->simulation_ == nullptr) return nullptr;
        const int number = itemAt(row);
        if (pane_->simulation_->isForced(number)) return &forced_;
        const bool isOn =
            isBool(*pane_->simulation_, number) && pane_->simulation_->value(number).whole != 0;
        return isOn ? &on_ : nullptr;
    }

    VariablesPane* pane_;
    mutable wxListItemAttr on_;
    mutable wxListItemAttr forced_;
};

VariablesPane::VariablesPane(wxWindow* parent) : wxPanel(parent) {
    SetBackgroundColour(theme::panel());
    filter_ = new wxTextCtrl(this, wxID_ANY);
    filter_->SetHint("Find...");
    list_ = new List(this);
    list_->AppendColumn("Name", wxLIST_FORMAT_LEFT, FromDIP(230));
    list_->AppendColumn("Value", wxLIST_FORMAT_LEFT, FromDIP(170));
    list_->AppendColumn("Type", wxLIST_FORMAT_LEFT, FromDIP(80));
    list_->AppendColumn("Program", wxLIST_FORMAT_LEFT, FromDIP(150));
    list_->AppendColumn("", wxLIST_FORMAT_LEFT, FromDIP(260));
    for (wxWindow* part : {static_cast<wxWindow*>(filter_), static_cast<wxWindow*>(list_)}) {
        part->SetBackgroundColour(theme::background());
        part->SetForegroundColour(theme::text());
    }
    // Beside the list, because there are only a few rows of height to spare.
    filter_->SetMinSize(FromDIP(wxSize(200, -1)));
    auto* layout = new wxBoxSizer(wxHORIZONTAL);
    layout->Add(list_, 1, wxEXPAND);
    layout->Add(filter_, 0, wxALL, FromDIP(6));
    SetSizer(layout);

    // The last column takes what is left.
    list_->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        int width = list_->GetClientSize().x;
        for (int i = 0; i < 4; ++i) width -= list_->GetColumnWidth(i);
        list_->SetColumnWidth(4, std::max(width, FromDIP(150)));
        event.Skip();
    });
    filter_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { applyFilter(); });
    list_->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) {
        const int item = selectedItem();
        if (item < 0) return;
        const wxString hint = isBool(*simulation_, item) ? toggle(item) : askForValue(item);
        if (!hint.empty()) onHint(hint);
    });
    list_->Bind(wxEVT_LIST_ITEM_RIGHT_CLICK, [this](wxListEvent& event) {
        if (simulation_ == nullptr || event.GetIndex() < 0) return;
        list_->SetItemState(event.GetIndex(), wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        showMenu(rows_[static_cast<std::size_t>(event.GetIndex())]);
    });
}

void VariablesPane::show(Simulation* simulation) {
    simulation_ = simulation;
    filter_->ChangeValue("");  // It was about another program.
    applyFilter();
}

void VariablesPane::applyFilter() {
    rows_.clear();
    if (simulation_ != nullptr) {
        const wxString wanted = filter_->GetValue().Lower();
        for (std::size_t i = 0; i < simulation_->items().size(); ++i) {
            const Simulation::Item& item = simulation_->items()[i];
            if (toWx(item.program + "." + item.name).Lower().Contains(wanted)) {
                rows_.push_back(static_cast<int>(i));
            }
        }
    }
    list_->SetItemCount(static_cast<long>(rows_.size()));
    list_->Refresh();
}

void VariablesPane::refreshValues() {
    if (rows_.empty() || !IsShownOnScreen()) return;
    const long top = list_->GetTopItem();
    const long last = std::min(top + list_->GetCountPerPage(), static_cast<int>(rows_.size()) - 1L);
    list_->RefreshItems(top, last);
}

int VariablesPane::selectedItem() const {
    const long row = list_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    const bool isRow = row >= 0 && row < static_cast<long>(rows_.size());
    return simulation_ != nullptr && isRow ? rows_[static_cast<std::size_t>(row)] : -1;
}

// ---------------------------------------------------------------------------
// Changing values

wxString VariablesPane::toggle(int item) {
    const int input = simulation_->isForced(item) ? -1 : simulation_->inputOf(item);
    const int target = input >= 0 ? input : item;
    return change(target, simulation_->value(target).whole != 0 ? "FALSE" : "TRUE");
}

wxString VariablesPane::askForValue(int item) {
    const Simulation::Item& source = simulation_->items()[static_cast<std::size_t>(item)];
    wxString message = "Value of " + toWx(source.name) + " (" +
                       toWx(std::string(nameOf(source.type))) + ")";
    const std::string before = simulation_->text(item);
    wxString text = toWx(before);
    for (;;) {
        wxTextEntryDialog dialog(this, message, "Set Value", text);
        if (dialog.ShowModal() != wxID_OK || simulation_ == nullptr) return "";
        text = dialog.GetValue();
        if (text.utf8_string() == before) return "";
        const std::string problem = simulation_->setText(item, text.utf8_string());
        if (problem.empty()) return change(item, text.utf8_string());
        message = toWx(problem);
    }
}

wxString VariablesPane::change(int item, const std::string& text) {
    simulation_->setText(item, text);
    onChanged();
    refreshValues();
    const Simulation::Item& target = simulation_->items()[static_cast<std::size_t>(item)];
    if (simulation_->isForced(item)) return "";
    const int input = simulation_->inputOf(item);
    if (input >= 0) {
        return toWx(target.name) + " follows " +
               toWx(simulation_->items()[static_cast<std::size_t>(input)].name) +
               ". Change that instead, or force " + toWx(target.name) + ".";
    }
    if (target.isWritten) {
        return "The program writes " + toWx(target.name) +
               ", so it may change right back. Right-click it in Variables to force it.";
    }
    return "";
}

void VariablesPane::force(int item, bool isForced, const std::string& value) {
    simulation_->force(item, isForced);
    if (!value.empty()) simulation_->setText(item, value);
    onChanged();
    refreshValues();
}

void VariablesPane::showMenu(int item) {
    enum { idSet = 1, idForceTrue, idForceFalse, idForce, idRelease };
    const Simulation::Item& target = simulation_->items()[static_cast<std::size_t>(item)];
    const bool isFlag = isBool(*simulation_, item);
    wxMenu menu;
    menu.Append(idSet, isFlag ? "Change" : "Set Value...");
    if (target.slot >= 0) {  // A channel is only ever changed by hand.
        menu.AppendSeparator();
        if (isFlag) {
            menu.Append(idForceTrue, "Force TRUE");
            menu.Append(idForceFalse, "Force FALSE");
        } else {
            menu.Append(idForce, "Force to This Value");
        }
        menu.Append(idRelease, "Release");
        menu.Enable(idRelease, simulation_->isForced(item));
    }
    const int choice = GetPopupMenuSelectionFromUser(menu);
    if (simulation_ == nullptr) return;
    if (choice == idSet) {
        const wxString hint = isFlag ? toggle(item) : askForValue(item);
        if (!hint.empty()) onHint(hint);
    } else if (choice == idForceTrue || choice == idForceFalse) {
        force(item, true, choice == idForceTrue ? "TRUE" : "FALSE");
    } else if (choice == idForce || choice == idRelease) {
        force(item, choice == idForce, "");
    }
}
