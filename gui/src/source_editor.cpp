#include "source_editor.h"

#include <wx/fontenum.h>

#include <algorithm>

namespace {

constexpr int kErrorIndicator = 8;
constexpr int kWarningIndicator = 9;

const char* const kKeywords =
    "program end_program var end_var ladder end_ladder rung st end_st fbd end_fbd sfc end_sfc "
    "true false";
// The lexer has one keyword list, so types and standard elements share it.
const char* const kStandardNames =
    " bool sint int dint lint usint uint udint ulint real lreal time"
    " ton tof tp ctu ctd ctud r_trig f_trig sr rs move gt ge eq le lt ne";

}  // namespace

SourceEditor::SourceEditor(wxWindow* parent) : wxStyledTextCtrl(parent, wxID_ANY) {
    wxFontInfo font = wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE);
    if (wxFontEnumerator::IsValidFacename("Consolas")) font.FaceName("Consolas");
    StyleSetFont(wxSTC_STYLE_DEFAULT, wxFont(font));
    StyleSetForeground(wxSTC_STYLE_DEFAULT, wxColour(0x20, 0x20, 0x20));
    StyleSetBackground(wxSTC_STYLE_DEFAULT, *wxWHITE);
    StyleClearAll();

    // Pascal has the same comments, strings, and case rules as Atropos.
    SetLexer(wxSTC_LEX_PASCAL);
    SetKeyWords(0, wxString(kKeywords) + kStandardNames);
    const wxColour comment(0x2E, 0x7D, 0x32);
    for (int style : {wxSTC_PAS_COMMENT, wxSTC_PAS_COMMENT2, wxSTC_PAS_COMMENTLINE}) {
        StyleSetForeground(style, comment);
    }
    StyleSetForeground(wxSTC_PAS_WORD, wxColour(0x15, 0x4F, 0xA8));
    StyleSetBold(wxSTC_PAS_WORD, true);
    StyleSetForeground(wxSTC_PAS_NUMBER, wxColour(0x9A, 0x4B, 0x00));

    SetTabWidth(4);
    SetIndent(4);
    SetUseTabs(false);
    SetScrollWidth(1);
    SetScrollWidthTracking(true);
    SetCaretLineVisible(true);
    SetCaretLineBackground(wxColour(0xF1, 0xF5, 0xFB));
    SetYCaretPolicy(wxSTC_CARET_SLOP | wxSTC_CARET_EVEN, 4);

    StyleSetForeground(wxSTC_STYLE_LINENUMBER, wxColour(0x80, 0x80, 0x80));
    StyleSetBackground(wxSTC_STYLE_LINENUMBER, wxColour(0xF7, 0xF7, 0xF7));
    SetMarginType(0, wxSTC_MARGIN_NUMBER);
    SetMarginWidth(1, FromDIP(6));

    IndicatorSetStyle(kErrorIndicator, wxSTC_INDIC_SQUIGGLE);
    IndicatorSetForeground(kErrorIndicator, wxColour(0xD0, 0x1F, 0x1F));
    IndicatorSetStyle(kWarningIndicator, wxSTC_INDIC_SQUIGGLE);
    IndicatorSetForeground(kWarningIndicator, wxColour(0xC7, 0x7C, 0x00));

    updateLineNumberWidth();
    Bind(wxEVT_STC_CHANGE, [this](wxStyledTextEvent& event) {
        updateLineNumberWidth();
        event.Skip();
    });
    // Keep the indentation of the line above.
    Bind(wxEVT_STC_CHARADDED, [this](wxStyledTextEvent& event) {
        if (event.GetKey() == '\n' && GetCurrentLine() > 0) {
            const int line = GetCurrentLine();
            SetLineIndentation(line, GetLineIndentation(line - 1));
            GotoPos(GetLineIndentPosition(line));
        }
        event.Skip();
    });
}

void SourceEditor::updateLineNumberWidth() {
    const int digits = std::max<int>(3, static_cast<int>(std::to_string(GetLineCount()).size()));
    const int width = TextWidth(wxSTC_STYLE_LINENUMBER, wxString('9', digits + 1));
    if (GetMarginWidth(0) != width) SetMarginWidth(0, width);
}

std::string SourceEditor::source() {
    const wxCharBuffer text = GetTextRaw();
    return std::string(text.data(), text.length());
}

void SourceEditor::setSource(const std::string& source) {
    // New lines should match the file. Files in the repository use LF.
    SetEOLMode(source.find("\r\n") != std::string::npos ? wxSTC_EOL_CRLF : wxSTC_EOL_LF);
    SetTextRaw(source.c_str());
    EmptyUndoBuffer();
    SetSavePoint();
    GotoPos(0);
}

int SourceEditor::positionOf(atropos::SourcePos pos) {
    // The compiler counts characters and the editor counts bytes.
    const int line = std::min(pos.line - 1, GetLineCount() - 1);
    const int start = PositionFromLine(line);
    return pos.column <= 1 ? start : PositionRelative(start, pos.column - 1);
}

void SourceEditor::showDiagnostics(const std::vector<atropos::Diagnostic>& diagnostics) {
    for (int indicator : {kErrorIndicator, kWarningIndicator}) {
        SetIndicatorCurrent(indicator);
        IndicatorClearRange(0, GetLength());
    }
    for (const atropos::Diagnostic& diagnostic : diagnostics) {
        int start = positionOf(diagnostic.pos);
        if (start <= 0 && diagnostic.pos.line > 1) start = GetLength();
        int end = std::max(WordEndPosition(start, true), start + 1);
        // At the end of a line there is nothing to underline, so mark what is before it.
        if (start >= GetLineEndPosition(LineFromPosition(start)) && start > 0) {
            end = start;
            --start;
        }
        SetIndicatorCurrent(diagnostic.severity == atropos::Severity::Error ? kErrorIndicator
                                                                            : kWarningIndicator);
        IndicatorFillRange(start, end - start);
    }
}

void SourceEditor::jumpTo(atropos::SourcePos pos) {
    GotoPos(positionOf(pos));
    VerticalCentreCaret();
}
