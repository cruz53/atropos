#include "shape_painter.h"

#include <cmath>

#include "theme.h"

using atropos::Shape;

namespace {

// Solid line with square ends, so pieces of the rails meet without a visible joint.
wxPen makePen(const wxColour& color, int width) {
    wxPen pen(color, width);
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

ShapePainter::ShapePainter()
    : font_(wxFontInfo(wxSize(0, 13)).Family(wxFONTFAMILY_SWISS)), boldFont_(font_.Bold()) {}

void ShapePainter::draw(wxGCDC& dc, const Shape& shape, const Live* live) const {
    // What is on is thicker as well as green, for those who cannot tell the colors apart.
    const bool isLit = live != nullptr && live->isLit;
    const wxColour line = isLit             ? theme::powered()
                          : live != nullptr && live->isWaiting ? theme::waiting()
                          : live == nullptr ? theme::text()
                                            : theme::unpowered();
    const wxPen thin = makePen(line, isLit ? 2 : 1);
    const wxPen symbol = makePen(line, isLit ? 3 : 2);
    const int half = atropos::kSymbolHalfHeight;

    switch (shape.kind) {
        case Shape::Kind::Wire:
            dc.SetPen(thin);
            dc.DrawLine(shape.x, shape.y, shape.x2, shape.y2);
            break;
        case Shape::Kind::Rail:
            dc.SetPen(makePen(line, 3));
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
                dc.SetTextForeground(line);
                const wxString letter = wxString::FromUTF8(shape.text.c_str());
                const wxSize size = dc.GetTextExtent(letter);
                dc.DrawText(letter, shape.x - size.x / 2, shape.y - size.y / 2);
            }
            break;
        }
        case Shape::Kind::Box:
            dc.SetPen(thin);
            dc.SetBrush(wxBrush(isLit ? theme::activeStep() : theme::box()));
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
            dc.SetBrush(wxBrush(line));
            dc.DrawCircle(shape.x, shape.y, 3);
            break;
        case Shape::Kind::Arrow: {
            const wxPoint corners[] = {
                {shape.x - 5, shape.y - 7}, {shape.x + 5, shape.y - 7}, {shape.x, shape.y + 1}};
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(line));
            dc.DrawPolygon(3, corners);
            break;
        }
        case Shape::Kind::Bar:
            dc.SetPen(makePen(line, isLit ? 6 : 4));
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
            if (isLit && shape.isAlert) color = theme::warning();
            dc.SetFont(isBold || (isLit && shape.isAlert) ? boldFont_ : font_);
            dc.SetTextForeground(color);
            const wxString content = wxString::FromUTF8(shape.text.c_str());
            const wxSize size = dc.GetTextExtent(content);
            const wxString value = live != nullptr ? live->value : wxString();
            const int width = size.x + (value.empty() ? 0 : dc.GetTextExtent(value).x);
            int x = shape.x;
            if (shape.align == Shape::Align::Center) x -= width / 2;
            if (shape.align == Shape::Align::Right) x -= width;
            dc.DrawText(content, x, shape.y - size.y / 2);
            if (!value.empty()) {
                dc.SetTextForeground(theme::number());
                dc.DrawText(value, x + size.x, shape.y - size.y / 2);
            }
            break;
        }
    }
}
