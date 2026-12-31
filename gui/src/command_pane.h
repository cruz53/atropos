// The list of everything that can be written in a language, with icons and tooltips.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/scrolwin.h>

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "commands.h"
#include "shape_painter.h"

class CommandPane : public wxScrolledCanvas {
public:
    explicit CommandPane(wxWindow* parent);

    // Shows these sets, one below the other.
    void show(const std::vector<atropos::CommandSet>& sets);

    // Called when a command is double-clicked.
    std::function<void(const atropos::Command&)> onChosen;

private:
    struct Row {
        enum class Kind { Title, Group, Command };
        Kind kind;
        wxString label;
        std::string key;  // Of a group, to remember whether it is closed.
        const atropos::Command* command = nullptr;
    };

    void rebuild();
    int rowHeight() const { return FromDIP(30); }
    int rowAt(const wxPoint& window) const;  // Index into rows_, or -1.
    void setHovered(int row);
    void onPaint(wxPaintEvent& event);

    std::vector<atropos::CommandSet> sets_;
    std::vector<Row> rows_;
    std::set<std::string> closedGroups_;
    int hovered_ = -1;
    wxPoint pressed_;  // Where the mouse button went down.
    const atropos::Command* held_ = nullptr;  // The command there, until it is dragged.
    ShapePainter painter_;
};
