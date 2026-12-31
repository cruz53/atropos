#include "drawing_canvas.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "theme.h"

using atropos::Shape;

namespace {

// Solid line with square ends, so pieces of the rails meet without a visible joint.
wxPen makePen(int width) {
    wxPen pen(theme::text(), width);
    pen.SetCap(wxCAP_BUTT);
    return pen;
}

// One side of a coil: the part of a circle within 55 degrees of the wire.
// Drawn as short lines because the library's own arcs differ between systems.
void drawCoilSide(wxGCDC& dc, int centerX, int centerY, int direction) {
    constexpr int kSteps = 12;
    constexpr double kHalfAngle = 55 * 3.14159265358979 / 180;
    constexpr int kRadius = atropos::kCoilHalfWidth;
    wxGraphicsContext* context = dc.GetGraphicsContext();
    wxGraphicsPath path = context->CreatePath();
    for (int i = 0; i <= kSteps; ++i) {
        const double angle = -kHalfAngle + 2 * kHalfAngle * i / kSteps;
        const double x = centerX + direction * kRadius * std::cos(angle);
        const double y = centerY + kRadius * std::sin(angle);
        if (i == 0) path.MoveToPoint(x, y);
        else path.AddLineToPoint(x, y);
    }
    context->StrokePath(path);
}

}  // namespace

DrawingCanvas::DrawingCanvas(wxWindow* parent) : wxScrolledCanvas(parent, wxID_ANY) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(theme::background());
    // Sized in drawing units, so that text grows and shrinks with everything else.
    font_ = wxFont(wxFontInfo(wxSize(0, 13)).Family(wxFONTFAMILY_SWISS));
    boldFont_ = font_.Bold();
    SetScrollRate(kScrollStep, kScrollStep);

    Bind(wxEVT_PAINT, &DrawingCanvas::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &DrawingCanvas::onMouseDown, this);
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

void DrawingCanvas::redraw() {
    wxBitmap bitmap(1, 1);
    wxMemoryDC memory(bitmap);
    wxGCDC dc(memory);
    dc.SetFont(boldFont_);  // The widest font used, so nothing can overflow.
    const auto measure = [&dc](const std::string& text) {
        return dc.GetTextExtent(wxString::FromUTF8(text.c_str())).x;
    };
    const int visibleWidth = static_cast<int>(GetClientSize().x / scale()) - 2;
    picture_ = atropos::drawPicture(file_, measure, visibleWidth, layout_);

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

    for (const Shape& shape : picture_.headings) drawShape(dc, shape);
    if (selected_ >= 0) {
        const auto& spot = picture_.spots[static_cast<std::size_t>(selected_)];
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(theme::selection()));
        dc.DrawRectangle(spot.x, spot.y, spot.width, spot.height);
    }
    for (const auto& item : picture_.items) {
        if (item.top > viewBottom || item.top + item.height < viewTop) continue;
        for (const Shape& shape : item.shapes) drawShape(dc, shape);
    }
}

void DrawingCanvas::drawShape(wxGCDC& dc, const Shape& shape) const {
    const wxPen thin = makePen(1);
    const wxPen symbol = makePen(2);
    const int half = atropos::kSymbolHalfHeight;

    switch (shape.kind) {
        case Shape::Kind::Wire:
            dc.SetPen(thin);
            dc.DrawLine(shape.x, shape.y, shape.x2, shape.y2);
            break;
        case Shape::Kind::Rail:
            dc.SetPen(makePen(3));
            dc.DrawLine(shape.x, shape.y, shape.x2, shape.y2);
            break;
        case Shape::Kind::OpenContact:
        case Shape::Kind::ClosedContact: {
            const int left = shape.x - atropos::kContactHalfWidth;
            const int right = shape.x + atropos::kContactHalfWidth;
            dc.SetPen(symbol);
            dc.DrawLine(left, shape.y - half, left, shape.y + half);
            dc.DrawLine(right, shape.y - half, right, shape.y + half);
            if (shape.kind == Shape::Kind::ClosedContact) {
                dc.DrawLine(left - 3, shape.y + half, right + 3, shape.y - half);
            }
            break;
        }
        case Shape::Kind::Coil: {
            dc.SetPen(symbol);
            drawCoilSide(dc, shape.x, shape.y, -1);
            drawCoilSide(dc, shape.x, shape.y, 1);
            if (!shape.text.empty()) {
                dc.SetFont(boldFont_);
                dc.SetTextForeground(theme::text());
                const wxString letter = wxString::FromUTF8(shape.text.c_str());
                const wxSize size = dc.GetTextExtent(letter);
                dc.DrawText(letter, shape.x - size.x / 2, shape.y - size.y / 2);
            }
            break;
        }
        case Shape::Kind::Box:
            dc.SetPen(thin);
            dc.SetBrush(wxBrush(theme::box()));
            dc.DrawRectangle(shape.x, shape.y, shape.x2 - shape.x, shape.y2 - shape.y);
            break;
        case Shape::Kind::Circle: {
            const int radius = atropos::kCircleRadius;
            dc.SetPen(thin);
            dc.SetBrush(wxBrush(theme::background()));
            dc.DrawCircle(shape.x, shape.y, radius);
            break;
        }
        case Shape::Kind::Dot:
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(theme::text()));
            dc.DrawCircle(shape.x, shape.y, 3);
            break;
        case Shape::Kind::Arrow: {
            const wxPoint corners[] = {
                {shape.x - 5, shape.y - 7}, {shape.x + 5, shape.y - 7}, {shape.x, shape.y + 1}};
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(theme::text()));
            dc.DrawPolygon(3, corners);
            break;
        }
        case Shape::Kind::Bar:
            dc.SetPen(makePen(4));
            dc.DrawLine(shape.x, shape.y, shape.x2, shape.y2);
            break;
        case Shape::Kind::Text: {
            const bool isBold = shape.role == Shape::Role::Title ||
                                shape.role == Shape::Role::Heading ||
                                shape.role == Shape::Role::RungName;
            wxColour color = theme::text();
            if (shape.role == Shape::Role::Heading) color = theme::keyword();
            if (shape.role == Shape::Role::RungName) color = theme::dimText();
            if (shape.role == Shape::Role::Error) color = theme::error();
            dc.SetFont(isBold ? boldFont_ : font_);
            dc.SetTextForeground(color);
            const wxString content = wxString::FromUTF8(shape.text.c_str());
            const wxSize size = dc.GetTextExtent(content);
            int x = shape.x;
            if (shape.align == Shape::Align::Center) x -= size.x / 2;
            if (shape.align == Shape::Align::Right) x -= size.x;
            dc.DrawText(content, x, shape.y - size.y / 2);
            break;
        }
    }
}
