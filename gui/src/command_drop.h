// Accepts what is dragged onto the text or the drawing: files from the desktop, and
// commands from the command pane.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/dnd.h>

#include <functional>

#include "commands.h"

// Starts dragging a command. Returns when it has been dropped.
void dragCommand(wxWindow* from, const atropos::Command& command);

class CommandDropTarget : public wxDropTarget {
public:
    struct Handlers {
        std::function<void(const wxArrayString&)> openFiles;
        // The mouse is over this point of the window. False if it cannot be dropped there.
        std::function<bool(const wxPoint&, const atropos::Command&)> over;
        std::function<void()> leave;
        std::function<void(const wxPoint&, const atropos::Command&)> drop;
    };
    explicit CommandDropTarget(Handlers handlers);

    wxDragResult OnDragOver(wxCoord x, wxCoord y, wxDragResult suggested) override;
    void OnLeave() override;
    wxDragResult OnData(wxCoord x, wxCoord y, wxDragResult suggested) override;

private:
    Handlers handlers_;
    wxFileDataObject* files_ = nullptr;  // Belongs to the data object of the base class.
};
