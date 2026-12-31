#include "ladder_canvas.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cmath>
#include <utility>

using atropos::Shape;

namespace {

// Solid line with square ends, so pieces of the rails meet without a visible joint.
wxPen makePen(int width) {
    wxPen pen(wxColour(0x20, 0x20, 0x20), width);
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

LadderCanvas::LadderCanvas(wxWindow* parent) : wxScrolledCanvas(parent, wxID_ANY) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    // Sized in drawing units, so that text grows and shrinks with everything else.
    font_ = wxFont(wxFontInfo(wxSize(0, 13)).Family(wxFONTFAMILY_SWISS));
    boldFont_ = font_.Bold();
    SetScrollRate(kScrollStep, kScrollStep);

    Bind(wxEVT_PAINT, &LadderCanvas::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &LadderCanvas::onClick, this);
    Bind(wxEVT_MOUSEWHEEL, &LadderCanvas::onWheel, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        redraw();  // The right rail follows the edge of the window.
        event.Skip();
    });
}

double LadderCanvas::scale() const { return zoom_ * FromDIP(100) / 100.0; }

void LadderCanvas::setZoom(double zoom) {
    zoom_ = std::clamp(zoom, 0.4, 4.0);
    redraw();
}

void LadderCanvas::show(atropos::SourceFile file) {
    file_ = std::move(file);
    redraw();
}

void LadderCanvas::redraw() {
    wxBitmap bitmap(1, 1);
    wxMemoryDC memory(bitmap);
    wxGCDC dc(memory);
    dc.SetFont(boldFont_);  // The widest font used, so nothing can overflow.
    const auto measure = [&dc](const std::string& text) {
        return dc.GetTextExtent(wxString::FromUTF8(text.c_str())).x;
    };
    const int visibleWidth = static_cast<int>(GetClientSize().x / scale()) - 2;
    picture_ = atropos::drawLadder(file_, measure, visibleWidth);

    SetVirtualSize(static_cast<int>(std::ceil(picture_.width * scale())),
                   static_cast<int>(std::ceil(picture_.height * scale())));
    selected_ = -1;
    for (std::size_t i = 0; i < picture_.rungs.size(); ++i) {
        const auto& rung = picture_.rungs[i];
        if (selectedLine_ >= rung.pos.line && selectedLine_ <= rung.end.line) {
            selected_ = static_cast<int>(i);
        }
    }
    Refresh();
}

void LadderCanvas::selectLine(int line) {
    if (line == selectedLine_) return;
    selectedLine_ = line;
    const int before = selected_;
    selected_ = -1;
    for (std::size_t i = 0; i < picture_.rungs.size(); ++i) {
        const auto& rung = picture_.rungs[i];
        if (line >= rung.pos.line && line <= rung.end.line) selected_ = static_cast<int>(i);
    }
    if (selected_ == before) return;
    Refresh();
    if (selected_ < 0) return;

    // Scroll only if the rung is not already in full view.
    const auto& rung = picture_.rungs[static_cast<std::size_t>(selected_)];
    const int top = static_cast<int>(rung.top * scale());
    const int bottom = static_cast<int>((rung.top + rung.height) * scale());
    const int viewTop = GetViewStart().y * kScrollStep;
    const int viewHeight = GetClientSize().y;
    if (top < viewTop || bottom - top > viewHeight) {
        Scroll(-1, top / kScrollStep);
    } else if (bottom > viewTop + viewHeight) {
        Scroll(-1, (bottom - viewHeight) / kScrollStep + 1);
    }
}

void LadderCanvas::onClick(wxMouseEvent& event) {
    SetFocus();
    const int y = static_cast<int>(CalcUnscrolledPosition(event.GetPosition()).y / scale());
    for (const auto& rung : picture_.rungs) {
        if (y >= rung.top && y < rung.top + rung.height) {
            if (onRungClicked) onRungClicked(rung.pos);
            return;
        }
    }
}

void LadderCanvas::onWheel(wxMouseEvent& event) {
    if (!event.ControlDown()) {
        event.Skip();  // Ordinary scrolling.
    } else if (event.GetWheelRotation() > 0) {
        zoomIn();
    } else {
        zoomOut();
    }
}

void LadderCanvas::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC paint(this);
    paint.SetBackground(*wxWHITE_BRUSH);
    paint.Clear();
    const int offsetX = GetViewStart().x * kScrollStep;
    const int offsetY = GetViewStart().y * kScrollStep;

    wxGCDC dc(paint);  // Smooth lines and text.
    dc.SetDeviceOrigin(-offsetX, -offsetY);
    dc.SetUserScale(scale(), scale());

    const int viewTop = static_cast<int>(offsetY / scale());
    const int viewBottom = static_cast<int>((offsetY + GetClientSize().y) / scale()) + 1;

    for (const Shape& shape : picture_.headings) drawShape(dc, shape);
    for (std::size_t i = 0; i < picture_.rungs.size(); ++i) {
        const auto& rung = picture_.rungs[i];
        if (rung.top > viewBottom || rung.top + rung.height < viewTop) continue;
        if (static_cast<int>(i) == selected_) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(wxColour(0xE6, 0xEF, 0xFB)));
            dc.DrawRectangle(0, rung.top, picture_.width, rung.height);
        }
        for (const Shape& shape : rung.shapes) drawShape(dc, shape);
    }
}

void LadderCanvas::drawShape(wxGCDC& dc, const Shape& shape) const {
    const wxColour ink(0x20, 0x20, 0x20);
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
                dc.SetTextForeground(ink);
                const wxString letter = wxString::FromUTF8(shape.text.c_str());
                const wxSize size = dc.GetTextExtent(letter);
                dc.DrawText(letter, shape.x - size.x / 2, shape.y - size.y / 2);
            }
            break;
        }
        case Shape::Kind::Box:
            dc.SetPen(thin);
            dc.SetBrush(wxBrush(wxColour(0xFA, 0xFA, 0xFA)));
            dc.DrawRectangle(shape.x, shape.y, shape.x2 - shape.x, shape.y2 - shape.y);
            break;
        case Shape::Kind::Text: {
            const bool isBold = shape.role == Shape::Role::Title ||
                                shape.role == Shape::Role::Heading ||
                                shape.role == Shape::Role::RungName;
            wxColour color = ink;
            if (shape.role == Shape::Role::Heading) color = wxColour(0x15, 0x4F, 0xA8);
            if (shape.role == Shape::Role::RungName) color = wxColour(0x60, 0x60, 0x60);
            if (shape.role == Shape::Role::Error) color = wxColour(0xD0, 0x1F, 0x1F);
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
