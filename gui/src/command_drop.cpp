#include "command_drop.h"

#include <utility>

namespace {

// Commands are only dragged within this program, so the data itself does not matter.
const atropos::Command* draggedCommand = nullptr;

wxDataFormat commandFormat() { return wxDataFormat("AtroposCommand"); }

}  // namespace

void dragCommand(wxWindow* from, const atropos::Command& command) {
    wxCustomDataObject data(commandFormat());
    data.SetData(1, "x");
    wxDropSource source(data, from);
    draggedCommand = &command;
    source.DoDragDrop(wxDrag_CopyOnly);
    draggedCommand = nullptr;
}

CommandDropTarget::CommandDropTarget(Handlers handlers) : handlers_(std::move(handlers)) {
    auto* data = new wxDataObjectComposite;
    files_ = new wxFileDataObject;
    data->Add(files_, true);
    data->Add(new wxCustomDataObject(commandFormat()));
    SetDataObject(data);
}

wxDragResult CommandDropTarget::OnDragOver(wxCoord x, wxCoord y, wxDragResult) {
    if (draggedCommand == nullptr) return wxDragCopy;  // Files can be dropped anywhere.
    return handlers_.over({x, y}, *draggedCommand) ? wxDragCopy : wxDragNone;
}

void CommandDropTarget::OnLeave() { handlers_.leave(); }

wxDragResult CommandDropTarget::OnData(wxCoord x, wxCoord y, wxDragResult suggested) {
    handlers_.leave();
    if (!GetData()) return wxDragNone;
    if (draggedCommand != nullptr) {
        handlers_.drop({x, y}, *draggedCommand);
    } else {
        // Opening a file may ask something, which has to wait until the drop is over.
        const wxArrayString files = files_->GetFilenames();
        wxTheApp->CallAfter([open = handlers_.openFiles, files] { open(files); });
    }
    return suggested;
}
