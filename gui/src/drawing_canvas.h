// The picture side: shows the drawing, reports clicks, and lets FBD boxes be moved.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/dcgraph.h>
#include <wx/scrolwin.h>

#include <functional>
#include <string>
#include <vector>

#include "ast.h"
#include "commands.h"
#include "drop.h"
#include "picture.h"
#include "shape_painter.h"

class DrawingCanvas : public wxScrolledCanvas {
public:
    explicit DrawingCanvas(wxWindow* parent);

    void show(atropos::SourceFile file);
    const atropos::SourceFile& file() const { return file_; }

    // Highlights the part that contains this source line, and scrolls to it.
    void selectLine(int line);

    // Shows a running program, or an ordinary drawing again if it is null.
    void showLive(const atropos::LiveValues* values);
    void refreshLive();  // Some values have changed.

    void zoomIn() { setZoom(zoom_ * 1.15); }
    void zoomOut() { setZoom(zoom_ / 1.15); }
    void resetZoom() { setZoom(1.0); }

    const atropos::Layout& layout() const { return layout_; }
    void setLayout(atropos::Layout layout);

    // Shows where a dragged command would go. Returns what dropping it there does.
    atropos::Drop dragOver(const wxPoint& window, const atropos::Command& command);
    void endDrag();

    // Called with a position in the source when that part of the drawing is clicked.
    std::function<void(atropos::SourcePos)> onClicked;
    // Called after a box has been moved.
    std::function<void()> onLayoutChanged;
    // Called when a variable is double-clicked in a live drawing.
    std::function<void(const atropos::VariableSpot&)> onVariableChosen;

private:
    static constexpr int kScrollStep = 10;

    double scale() const;  // From drawing units to pixels.
    void setZoom(double zoom);
    void redraw();
    const atropos::VariableSpot* variableAt(const wxPoint& window) const;  // Or null.
    wxString describe(const atropos::VariableSpot& variable) const;
    void drawItem(wxGCDC& dc, const atropos::PictureItem& item) const;
    int spotAtLine(int line) const;            // Index into picture_.spots, or -1.
    int spotAt(const wxPoint& window) const;   // The same, for a point in the window.
    wxPoint toDrawing(const wxPoint& window) const;
    void scrollToSelection();
    void showTooltip(const wxPoint& window);
    void onPaint(wxPaintEvent& event);
    void onMouseDown(wxMouseEvent& event);
    void onMouseMove(wxMouseEvent& event);
    void onMouseUp(wxMouseEvent& event);
    void onWheel(wxMouseEvent& event);

    // A box that is being moved, or may be about to be.
    struct Drag {
        std::string boxKey;  // Empty if nothing is held.
        wxPoint start;       // Of the mouse, in drawing units.
        atropos::BoxPosition from;
        bool hasMoved = false;
    };

    atropos::SourceFile file_;
    atropos::Layout layout_;
    atropos::Picture picture_;
    double zoom_ = 1.0;
    int selected_ = -1;  // Index into picture_.spots, or -1.
    int selectedLine_ = 0;
    Drag drag_;
    wxRect dropMark_;  // Where a command would go, in drawing units. Empty if nowhere.
    wxString tooltip_;
    ShapePainter painter_;
    bool isLive_ = false;
    atropos::LiveValues live_;
    std::vector<atropos::VariableSpot> variables_;  // Only while live.
};
