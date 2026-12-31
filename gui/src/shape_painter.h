// Paints the symbols that drawings and command icons are made of.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/dcgraph.h>

#include "picture.h"

class ShapePainter {
public:
    ShapePainter();

    const wxFont& boldFont() const { return boldFont_; }  // The widest font used.
    void draw(wxGCDC& dc, const atropos::Shape& shape) const;

private:
    // Sized in drawing units, so that text grows and shrinks with everything else.
    wxFont font_;
    wxFont boldFont_;
};
