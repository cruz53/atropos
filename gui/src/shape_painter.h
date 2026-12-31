// Paints the symbols that drawings and command icons are made of.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/dcgraph.h>

#include "picture.h"

class ShapePainter {
public:
    ShapePainter();

    const wxFont& boldFont() const { return boldFont_; }  // The widest font used.
    // How a shape looks while the program is being simulated.
    struct Live {
        bool isLit = false;
        bool isWaiting = false;  // Lit dimly.
        wxString value;  // Written after a text.
    };
    // 'live' is null for an ordinary drawing.
    void draw(wxGCDC& dc, const atropos::Shape& shape, const Live* live = nullptr) const;

private:
    // Sized in drawing units, so that text grows and shrinks with everything else.
    wxFont font_;
    wxFont boldFont_;
};
