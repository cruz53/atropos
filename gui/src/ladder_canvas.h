// The picture side: shows the ladder drawing and reports clicks on rungs.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/dcgraph.h>
#include <wx/scrolwin.h>

#include <functional>

#include "ast.h"
#include "ladder_picture.h"

class LadderCanvas : public wxScrolledCanvas {
public:
    explicit LadderCanvas(wxWindow* parent);

    void show(atropos::SourceFile file);

    // Highlights the rung that contains this source line, and scrolls to it.
    void selectLine(int line);

    void zoomIn() { setZoom(zoom_ * 1.15); }
    void zoomOut() { setZoom(zoom_ / 1.15); }
    void resetZoom() { setZoom(1.0); }

    // Called with the rung's position in the source when a rung is clicked.
    std::function<void(atropos::SourcePos)> onRungClicked;

private:
    static constexpr int kScrollStep = 10;

    double scale() const;  // From drawing units to pixels.
    void setZoom(double zoom);
    void redraw();
    void drawShape(wxGCDC& dc, const atropos::Shape& shape) const;
    void onPaint(wxPaintEvent& event);
    void onClick(wxMouseEvent& event);
    void onWheel(wxMouseEvent& event);

    atropos::SourceFile file_;
    atropos::LadderPicture picture_;
    double zoom_ = 1.0;
    int selected_ = -1;  // Index into picture_.rungs, or -1.
    int selectedLine_ = 0;
    wxFont font_;
    wxFont boldFont_;
};
