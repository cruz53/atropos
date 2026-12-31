#include "command_pane.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/tooltip.h>

#include <cstdlib>
#include <utility>

#include "command_drop.h"
#include "theme.h"

using atropos::Command;

CommandPane::CommandPane(wxWindow* parent) : wxScrolledCanvas(parent, wxID_ANY) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(theme::background());
    SetScrollRate(0, FromDIP(10));
    wxToolTip::SetAutoPop(30000);  // Long enough to read. Windows allows about 32 seconds.

    Bind(wxEVT_PAINT, &CommandPane::onPaint, this);
    Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
        const wxPoint moved = event.GetPosition() - pressed_;
        if (held_ != nullptr && event.LeftIsDown() &&
            std::abs(moved.x) + std::abs(moved.y) > FromDIP(6)) {
            const Command& command = *std::exchange(held_, nullptr);
            setHovered(-1);  // The tooltip would be in the way.
            dragCommand(this, command);
            return;
        }
        setHovered(rowAt(event.GetPosition()));
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) { held_ = nullptr; });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { setHovered(-1); });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
        const int index = rowAt(event.GetPosition());
        held_ = nullptr;
        if (index < 0) return;
        const Row row = rows_[static_cast<std::size_t>(index)];
        pressed_ = event.GetPosition();
        held_ = row.command;
        if (row.kind != Row::Kind::Group) return;
        if (closedGroups_.erase(row.key) == 0) closedGroups_.insert(row.key);
        rebuild();
    });
    Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
        const int index = rowAt(event.GetPosition());
        if (index < 0) return;
        const Command* command = rows_[static_cast<std::size_t>(index)].command;
        if (command != nullptr && onChosen) onChosen(*command);
    });
}

void CommandPane::show(const std::vector<atropos::CommandSet>& sets) {
    if (sets == sets_) return;
    sets_ = sets;
    rebuild();
    Scroll(0, 0);
}

void CommandPane::rebuild() {
    rows_.clear();
    for (atropos::CommandSet set : sets_) {
        const std::string title = titleOf(set);
        rows_.push_back({Row::Kind::Title, wxString::FromUTF8(title.c_str()), "", nullptr});
        std::string key;
        for (const Command& command : commandsOf(set)) {
            if (title + command.group != key) {
                key = title + command.group;
                rows_.push_back({Row::Kind::Group, wxString::FromUTF8(command.group.c_str()), key,
                                 nullptr});
            }
            if (closedGroups_.count(key) != 0) continue;
            rows_.push_back({Row::Kind::Command, wxString::FromUTF8(command.name.c_str()), "",
                             &command});
        }
    }
    hovered_ = -1;
    UnsetToolTip();
    SetVirtualSize(0, static_cast<int>(rows_.size()) * rowHeight());
    Refresh();
}

int CommandPane::rowAt(const wxPoint& window) const {
    const int row = CalcUnscrolledPosition(window).y / rowHeight();
    return row >= 0 && row < static_cast<int>(rows_.size()) ? row : -1;
}

void CommandPane::setHovered(int row) {
    if (row == hovered_) return;
    hovered_ = row;
    const Command* command = row < 0 ? nullptr : rows_[static_cast<std::size_t>(row)].command;
    if (command == nullptr) {
        UnsetToolTip();
    } else {
        SetToolTip(wxString::FromUTF8(command->tooltip().c_str()) + "\n\nDrag it to where it goes, or double-click to insert it.");
    }
    Refresh();
}

void CommandPane::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC paint(this);
    paint.SetBackground(wxBrush(theme::background()));
    paint.Clear();
    wxGCDC dc(paint);
    const int offset = CalcUnscrolledPosition(wxPoint(0, 0)).y;
    const wxSize size = GetClientSize();
    const int height = rowHeight();
    const int gap = FromDIP(8);
    const double scale = FromDIP(100) / 100.0;

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const Row& row = rows_[i];
        const int top = static_cast<int>(i) * height - offset;
        if (top + height < 0 || top > size.y) continue;
        const bool isTitle = row.kind == Row::Kind::Title;
        const bool isGroup = row.kind == Row::Kind::Group;

        dc.SetPen(*wxTRANSPARENT_PEN);
        if (isTitle || (static_cast<int>(i) == hovered_ && !isTitle)) {
            dc.SetBrush(wxBrush(isTitle ? theme::panel() : theme::selection()));
            dc.DrawRectangle(0, top, size.x, height);
        }
        int x = gap;
        if (isGroup) {
            // A triangle: down when open, right when closed.
            const int middle = top + height / 2;
            const int d = FromDIP(4);
            const bool isOpen = closedGroups_.count(row.key) == 0;
            const wxPoint open[] = {{x, middle - d / 2}, {x + 2 * d, middle - d / 2},
                                    {x + d, middle + d / 2}};
            const wxPoint closed[] = {{x + d / 2, middle - d}, {x + d / 2 + d, middle},
                                      {x + d / 2, middle + d}};
            dc.SetBrush(wxBrush(theme::dimText()));
            dc.DrawPolygon(3, isOpen ? open : closed);
            x += 2 * d + gap;
        }
        if (row.command != nullptr) {
            const int iconTop = top + (height - static_cast<int>(atropos::kIconHeight * scale)) / 2;
            dc.SetDeviceOrigin(x, iconTop);
            dc.SetUserScale(scale, scale);
            for (const atropos::Shape& shape : row.command->icon) painter_.draw(dc, shape);
            dc.SetUserScale(1, 1);
            dc.SetDeviceOrigin(0, 0);
            x += static_cast<int>(atropos::kIconWidth * scale) + gap;
        }
        const wxFont font = GetFont();
        dc.SetFont(row.command != nullptr ? font : font.Bold());
        dc.SetTextForeground(isTitle ? theme::keyword() : isGroup ? theme::dimText()
                                                                  : theme::text());
        dc.DrawText(row.label, x, top + (height - dc.GetCharHeight()) / 2);
    }
}
