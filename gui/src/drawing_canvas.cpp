#include "drawing_canvas.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "commands.h"
#include "theme.h"

using atropos::Shape;

DrawingCanvas::DrawingCanvas(wxWindow* parent) : wxScrolledCanvas(parent, wxID_ANY) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(theme::background());
    SetScrollRate(kScrollStep, kScrollStep);

    Bind(wxEVT_PAINT, &DrawingCanvas::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &DrawingCanvas::onMouseDown, this);
    Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
        const atropos::VariableSpot* variable = variableAt(event.GetPosition());
        if (variable != nullptr) onVariableChosen(*variable);
    });
    Bind(wxEVT_MOTION, &DrawingCanvas::onMouseMove, this);
    Bind(wxEVT_LEFT_UP, &DrawingCanvas::onMouseUp, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { drag_ = Drag{}; });
    Bind(wxEVT_MOUSEWHEEL, &DrawingCanvas::onWheel, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        redraw();  // The right rail of a ladder follows the edge of the window.
        event.Skip();
    });
}

double DrawingCanvas::scale() const { return zoom_ * FromDIP(100) / 100.0; }

void DrawingCanvas::setZoom(double zoom) {
    zoom_ = std::clamp(zoom, 0.4, 4.0);
    redraw();
}

void DrawingCanvas::show(atropos::SourceFile file) {
    file_ = std::move(file);
    redraw();
}

void DrawingCanvas::showLive(const atropos::LiveValues* values) {
    if (values == nullptr && !isLive_) return;
    isLive_ = values != nullptr;
    live_ = isLive_ ? *values : atropos::LiveValues{};
    redraw();
}

void DrawingCanvas::refreshLive() {
    if (!isLive_) return;
    Refresh();
    // The tooltip has a value in it too.
    const wxPoint mouse = ScreenToClient(wxGetMousePosition());
    if (!tooltip_.empty() && GetClientRect().Contains(mouse)) showTooltip(mouse);
}

void DrawingCanvas::redraw() {
    wxBitmap bitmap(1, 1);
    wxMemoryDC memory(bitmap);
    wxGCDC dc(memory);
    dc.SetFont(painter_.boldFont());  // The widest, so nothing can overflow.
    const auto measure = [&dc](const std::string& text) {
        return dc.GetTextExtent(wxString::FromUTF8(text.c_str())).x;
    };
    const int visibleWidth = static_cast<int>(GetClientSize().x / scale()) - 2;
    picture_ = atropos::drawPicture(file_, measure, visibleWidth, layout_, isLive_);
    variables_.clear();
    if (isLive_) variables_ = variableSpots(picture_, measure);

    SetVirtualSize(static_cast<int>(std::ceil(picture_.width * scale())),
                   static_cast<int>(std::ceil(picture_.height * scale())));
    selected_ = spotAtLine(selectedLine_);
    Refresh();
}

void DrawingCanvas::setLayout(atropos::Layout layout) {
    layout_ = std::move(layout);
    redraw();
}

// If parts are inside one another, the smallest one is meant.
int DrawingCanvas::spotAtLine(int line) const {
    int best = -1;
    int bestSize = 0;
    for (std::size_t i = 0; i < picture_.spots.size(); ++i) {
        const auto& spot = picture_.spots[i];
        if (line < spot.pos.line || line > spot.end.line) continue;
        const int size = spot.end.line - spot.pos.line;
        if (best >= 0 && size >= bestSize) continue;
        best = static_cast<int>(i);
        bestSize = size;
    }
    return best;
}

wxPoint DrawingCanvas::toDrawing(const wxPoint& window) const {
    const wxPoint point = CalcUnscrolledPosition(window);
    return {static_cast<int>(point.x / scale()), static_cast<int>(point.y / scale())};
}

int DrawingCanvas::spotAt(const wxPoint& window) const {
    const wxPoint point = toDrawing(window);
    // The last one drawn is on top.
    for (std::size_t i = picture_.spots.size(); i-- > 0;) {
        const auto& spot = picture_.spots[i];
        if (wxRect(spot.x, spot.y, spot.width, spot.height).Contains(point)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void DrawingCanvas::selectLine(int line) {
    if (line == selectedLine_) return;
    selectedLine_ = line;
    const int before = selected_;
    selected_ = spotAtLine(line);
    if (selected_ == before) return;
    Refresh();
    if (selected_ >= 0 && drag_.boxKey.empty()) scrollToSelection();
}

// Scrolls only as far as needed, and not at all if the part is in full view.
void DrawingCanvas::scrollToSelection() {
    const auto& spot = picture_.spots[static_cast<std::size_t>(selected_)];
    const auto target = [this](int start, int length, int viewStart, int viewLength) {
        const int first = static_cast<int>(start * scale());
        const int last = static_cast<int>((start + length) * scale());
        const int view = viewStart * kScrollStep;
        if (first < view || last - first > viewLength) return first / kScrollStep;
        if (last > view + viewLength) return (last - viewLength) / kScrollStep + 1;
        return -1;  // Stay.
    };
    const bool isFullWidth = spot.width >= picture_.width;
    Scroll(isFullWidth ? -1 : target(spot.x, spot.width, GetViewStart().x, GetClientSize().x),
           target(spot.y, spot.height, GetViewStart().y, GetClientSize().y));
}

// ---------------------------------------------------------------------------
// Mouse

void DrawingCanvas::onMouseDown(wxMouseEvent& event) {
    SetFocus();
    const int index = spotAt(event.GetPosition());
    if (index < 0) return;
    const atropos::Spot spot = picture_.spots[static_cast<std::size_t>(index)];
    if (!spot.boxKey.empty()) {
        drag_.boxKey = spot.boxKey;
        drag_.start = toDrawing(event.GetPosition());
        drag_.from = {spot.x - spot.originX, spot.y - spot.originY};
        drag_.hasMoved = false;
        tooltip_.clear();
        UnsetToolTip();  // It would be in the way.
        CaptureMouse();
    }
    if (onClicked) onClicked(spot.pos);
}

void DrawingCanvas::onMouseMove(wxMouseEvent& event) {
    if (drag_.boxKey.empty()) {
        const int index = spotAt(event.GetPosition());
        const bool canMove =
            index >= 0 && !picture_.spots[static_cast<std::size_t>(index)].boxKey.empty();
        SetCursor(canMove ? wxCursor(wxCURSOR_SIZING) : wxNullCursor);
        showTooltip(event.GetPosition());
        return;
    }
    const wxPoint moved = toDrawing(event.GetPosition()) - drag_.start;
    // A small movement is an unsteady click, not a drag.
    if (!drag_.hasMoved && std::abs(moved.x) < 4 && std::abs(moved.y) < 4) return;
    drag_.hasMoved = true;
    constexpr int kGrid = 10;
    const auto snap = [](int value) { return (value + kGrid / 2) / kGrid * kGrid; };
    layout_.set(drag_.boxKey, {snap(std::max(0, drag_.from.x + moved.x)),
                               snap(std::max(0, drag_.from.y + moved.y))});
    redraw();
}

void DrawingCanvas::showTooltip(const wxPoint& window) {
    const wxPoint point = toDrawing(window);
    const atropos::VariableSpot* variable = variableAt(window);
    wxString text = variable != nullptr ? describe(*variable) : wxString();
    if (text.empty()) {
        const atropos::Command* command = atropos::commandAt(picture_, point.x, point.y);
        if (command != nullptr) text = wxString::FromUTF8(command->tooltip().c_str());
    }
    if (text == tooltip_) return;
    tooltip_ = text;
    if (text.empty()) UnsetToolTip();
    else SetToolTip(text);
}

const atropos::VariableSpot* DrawingCanvas::variableAt(const wxPoint& window) const {
    const wxPoint point = toDrawing(window);
    for (const atropos::VariableSpot& spot : variables_) {
        if (spot.contains(point.x, point.y)) return &spot;
    }
    return nullptr;
}

wxString DrawingCanvas::describe(const atropos::VariableSpot& variable) const {
    const atropos::LivePoint point{variable.name, {}, 0};
    std::string value = live_.text(variable.program, point);
    if (value.empty()) value = live_.isOn(variable.program, point) ? "TRUE" : "FALSE";
    return wxString::FromUTF8((variable.name + " = " + value).c_str()) +
           "\nDouble-click to change it.";
}

void DrawingCanvas::onMouseUp(wxMouseEvent&) {
    if (HasCapture()) ReleaseMouse();
    const bool hasMoved = drag_.hasMoved;
    drag_ = Drag{};
    if (hasMoved && onLayoutChanged) onLayoutChanged();
}

void DrawingCanvas::onWheel(wxMouseEvent& event) {
    if (!event.ControlDown()) {
        event.Skip();  // Ordinary scrolling.
    } else if (event.GetWheelRotation() > 0) {
        zoomIn();
    } else {
        zoomOut();
    }
}

atropos::Drop DrawingCanvas::dragOver(const wxPoint& window, const atropos::Command& command) {
    const wxPoint point = toDrawing(window);
    const atropos::Drop drop =
        atropos::dropOnPicture(file_, picture_, point.x, point.y, command);
    const wxRect mark = drop.kind == atropos::Drop::Kind::Refused
                            ? wxRect()
                            : wxRect(drop.x, drop.y, drop.width, drop.height);
    if (mark != dropMark_) {
        dropMark_ = mark;
        Refresh();
    }
    return drop;
}

void DrawingCanvas::endDrag() {
    dropMark_ = wxRect();
    Refresh();
}

void DrawingCanvas::drawItem(wxGCDC& dc, const atropos::PictureItem& item) const {
    if (!isLive_) {
        for (const Shape& shape : item.shapes) painter_.draw(dc, shape);
        return;
    }
    // What is on goes on top, where it meets something that is off.
    for (bool isLit : {false, true}) {
        for (const Shape& shape : item.shapes) {
            ShapePainter::Live live;
            live.isLit = isOn(item, shape.power, live_);
            live.isWaiting = !live.isLit && isOn(item, shape.waiting, live_);
            // Boxes have a background, so they come first.
            const bool isFirst = shape.kind == Shape::Kind::Box || !live.isLit;
            if (isFirst == isLit) continue;
            if (shape.showsValue) {
                live.value = wxString::FromUTF8(live_.text(item.program, shape.live).c_str());
            }
            painter_.draw(dc, shape, &live);
        }
    }
}

void DrawingCanvas::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC paint(this);
    paint.SetBackground(wxBrush(theme::background()));
    paint.Clear();
    const int offsetX = GetViewStart().x * kScrollStep;
    const int offsetY = GetViewStart().y * kScrollStep;

    wxGCDC dc(paint);  // Smooth lines and text.
    dc.SetDeviceOrigin(-offsetX, -offsetY);
    dc.SetUserScale(scale(), scale());

    const int viewTop = static_cast<int>(offsetY / scale());
    const int viewBottom = static_cast<int>((offsetY + GetClientSize().y) / scale()) + 1;

    for (const Shape& shape : picture_.headings) painter_.draw(dc, shape);
    if (selected_ >= 0) {
        const auto& spot = picture_.spots[static_cast<std::size_t>(selected_)];
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(theme::selection()));
        dc.DrawRectangle(spot.x, spot.y, spot.width, spot.height);
    }
    for (const auto& item : picture_.items) {
        if (item.top > viewBottom || item.top + item.height < viewTop) continue;
        drawItem(dc, item);
    }
    if (!dropMark_.IsEmpty()) {
        dc.SetPen(wxPen(theme::keyword(), 2));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        if (dropMark_.width <= 8) dc.SetBrush(wxBrush(theme::keyword()));  // Beside something.
        dc.DrawRectangle(dropMark_);
    }
}
