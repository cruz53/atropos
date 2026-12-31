// Every color the application uses, in one place. The theme is dark.
#pragma once

#include <wx/colour.h>

namespace theme {

inline wxColour background() { return wxColour(0x1E, 0x1E, 0x1E); }  // Editor and drawing.
inline wxColour panel() { return wxColour(0x2B, 0x2B, 0x2B); }       // Around the buttons.
inline wxColour text() { return wxColour(0xD6, 0xD6, 0xD6); }        // Also wires and symbols.
inline wxColour dimText() { return wxColour(0x8C, 0x8C, 0x8C); }
inline wxColour powered() { return wxColour(0x4A, 0xD6, 0x7D); }     // While simulating.
inline wxColour waiting() { return wxColour(0x4E, 0x8A, 0x63); }     // TRUE, but not in effect.
inline wxColour unpowered() { return wxColour(0x7C, 0x80, 0x86); }
inline wxColour activeStep() { return wxColour(0x1E, 0x4A, 0x30); }
inline wxColour box() { return wxColour(0x2A, 0x2D, 0x31); }         // Inside a function block.
inline wxColour currentLine() { return wxColour(0x29, 0x2B, 0x2F); }
inline wxColour selection() { return wxColour(0x25, 0x35, 0x47); }     // In the drawing.
inline wxColour selectedText() { return wxColour(0x2F, 0x4F, 0x73); }

inline wxColour keyword() { return wxColour(0x6C, 0xB2, 0xF5); }     // Also headings.
inline wxColour comment() { return wxColour(0x7D, 0xB0, 0x72); }
inline wxColour number() { return wxColour(0xE0, 0xA4, 0x6E); }
inline wxColour error() { return wxColour(0xFF, 0x75, 0x75); }
inline wxColour warning() { return wxColour(0xE8, 0xB9, 0x4F); }

}  // namespace theme
