#include "source_editor.h"

#include <wx/fontenum.h>

#include <algorithm>
#include <cctype>

#include "theme.h"

namespace {

constexpr int kErrorIndicator = 8;
constexpr int kWarningIndicator = 9;

const char* const kKeywords =
    "program end_program var end_var ladder end_ladder rung st end_st fbd end_fbd sfc end_sfc "
    "true false if then elsif else end_if case of end_case for to by do end_for while "
    "end_while repeat until end_repeat exit continue and or xor not mod network wire step "
    "end_step initial transition from when action end_action reset clear hold entry";
// The lexer has one keyword list, so types and standard elements share it.
const char* const kStandardNames =
    " bool sint int dint lint usint uint udint ulint real lreal time"
    " ton tof tp ctu ctd ctud r_trig f_trig sr rs move gt ge eq le lt ne";

const char* const kHardwareWords =
    "hardware end_hardware task end_task run ethernet end_ethernet serial end_serial module "
    "end_module device end_device io end_io in out at scale to else true false local "
    "bool int dint uint udint real modbus_tcp modbus_rtu digital_in digital_out digital_io "
    "analog_in analog_out temperature_in coil discrete_input input_register holding_register";

}  // namespace

SourceEditor::SourceEditor(wxWindow* parent, int textSize) : wxStyledTextCtrl(parent, wxID_ANY) {
    wxFontInfo font = wxFontInfo(textSize).Family(wxFONTFAMILY_TELETYPE);
    if (wxFontEnumerator::IsValidFacename("Consolas")) font.FaceName("Consolas");
    StyleSetFont(wxSTC_STYLE_DEFAULT, wxFont(font));
    StyleSetForeground(wxSTC_STYLE_DEFAULT, theme::text());
    StyleSetBackground(wxSTC_STYLE_DEFAULT, theme::background());
    StyleClearAll();

    // Pascal has the same comments, strings, and case rules as Atropos.
    SetLexer(wxSTC_LEX_PASCAL);
    SetKeyWords(0, wxString(kKeywords) + kStandardNames);
    for (int style : {wxSTC_PAS_COMMENT, wxSTC_PAS_COMMENT2, wxSTC_PAS_COMMENTLINE}) {
        StyleSetForeground(style, theme::comment());
    }
    StyleSetForeground(wxSTC_PAS_WORD, theme::keyword());
    StyleSetBold(wxSTC_PAS_WORD, true);
    StyleSetForeground(wxSTC_PAS_NUMBER, theme::number());

    SetTabWidth(4);
    SetIndent(4);
    SetUseTabs(false);
    SetScrollWidth(1);
    SetScrollWidthTracking(true);
    SetCaretLineVisible(true);
    SetCaretLineBackground(theme::currentLine());
    SetCaretForeground(theme::text());
    SetSelBackground(true, theme::selectedText());
    SetYCaretPolicy(wxSTC_CARET_SLOP | wxSTC_CARET_EVEN, 4);

    StyleSetForeground(wxSTC_STYLE_LINENUMBER, theme::dimText());
    StyleSetBackground(wxSTC_STYLE_LINENUMBER, theme::background());
    SetMarginType(0, wxSTC_MARGIN_NUMBER);
    SetMarginWidth(1, 0);
    SetMarginLeft(FromDIP(6));

    IndicatorSetStyle(kErrorIndicator, wxSTC_INDIC_SQUIGGLE);
    IndicatorSetForeground(kErrorIndicator, theme::error());
    IndicatorSetStyle(kWarningIndicator, wxSTC_INDIC_SQUIGGLE);
    IndicatorSetForeground(kWarningIndicator, theme::warning());

    CallTipSetBackground(theme::panel());
    CallTipSetForeground(theme::text());
    SetMouseDwellTime(500);
    Bind(wxEVT_STC_DWELLSTART, [this](wxStyledTextEvent& event) { explain(event.GetPosition()); });
    Bind(wxEVT_STC_DWELLEND, [this](wxStyledTextEvent&) { CallTipCancel(); });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& event) {
        CallTipCancel();
        event.Skip();
    });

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

void SourceEditor::setTextSize(int points) {
    for (int style = 0; style <= wxSTC_STYLE_MAX; ++style) StyleSetSize(style, points);
    updateLineNumberWidth();
}

void SourceEditor::useHardwareWords() {
    SetKeyWords(0, kHardwareWords);
    StyleSetForeground(wxSTC_PAS_STRING, theme::number());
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

void SourceEditor::explain(int position) {
    if (position < 0 || !commandSetAt) return;
    // The mouse may have left since it stopped moving.
    if (!GetClientRect().Contains(ScreenToClient(wxGetMousePosition()))) return;
    for (int style : {wxSTC_PAS_COMMENT, wxSTC_PAS_COMMENT2, wxSTC_PAS_COMMENTLINE}) {
        if (GetStyleAt(position) == style) return;
    }
    const int line = LineFromPosition(position);
    const wxCharBuffer text = GetLineRaw(line);
    if (valueOf) {
        const auto isPart = [&text](std::size_t i) {
            const char c = text[i];
            return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.';
        };
        std::size_t start = static_cast<std::size_t>(position - PositionFromLine(line));
        std::size_t end = start;
        while (start > 0 && isPart(start - 1)) --start;
        while (end < text.length() && isPart(end)) ++end;
        const std::string name(text.data() + start, end - start);
        const wxString value = name.empty() ? wxString() : valueOf(line + 1, name);
        if (!value.empty()) {
            CallTipShow(position, value);
            return;
        }
    }
    const std::string symbol =
        atropos::symbolAt(std::string(text.data(), text.length()),
                          static_cast<std::size_t>(position - PositionFromLine(line)));
    const atropos::Command* command = atropos::findCommand(commandSetAt(line + 1), symbol);
    if (command != nullptr) {
        CallTipShow(position, wxString::FromUTF8(command->tooltip().c_str()));
    }
}

bool SourceEditor::insert(const atropos::Command& command) {
    if (command.hasOwnLine()) {
        insertLines(command, caretLine());
        return true;
    }
    if (!atropos::belongsAt(source(), caretLine(), command)) return false;
    BeginUndoAction();
    std::string text = command.insert;
    ReplaceSelection("");
    const int position = GetCurrentPos();
    const int before = position > 0 ? GetCharAt(position - 1) : ' ';
    const int after = position < GetLength() ? GetCharAt(position) : ' ';
    if (!wxIsspace(before) && before != '(') text = " " + text;
    if (!wxIsspace(after) && after != ')' && after != ';' && after != ',') text += " ";
    int length = 0;
    const int start = insertWithBlank(position, text, length);
    EndUndoAction();
    finishInsert(start, length);
    return true;
}

void SourceEditor::insertLines(const atropos::Command& command, int line) {
    const atropos::Insertion insertion = atropos::placeCommand(source(), line, command);
    wxString text = wxString::FromUTF8(insertion.text.c_str());
    if (GetEOLMode() == wxSTC_EOL_CRLF) text.Replace("\n", "\r\n");
    const wxString lineEnd = GetEOLMode() == wxSTC_EOL_CRLF ? "\r\n" : "\n";
    const int first = insertion.afterLine;  // From 0, as the editor counts.
    BeginUndoAction();
    if (insertion.replacesNext) {
        SetTargetRange(PositionFromLine(first), GetLineEndPosition(first));
        ReplaceTarget(text);
    } else if (first < GetLineCount()) {
        InsertText(PositionFromLine(first), text + lineEnd);
    } else {
        InsertText(GetLength(), lineEnd + text);
    }
    EndUndoAction();
    finishInsert(PositionFromLine(first + insertion.selectLine) + insertion.selectColumn,
                 insertion.selectLength);
}

int SourceEditor::insertWithBlank(int position, std::string text, int& length) {
    int start = -1;
    const std::size_t open = text.find('`');
    if (open != std::string::npos) {
        const std::size_t close = text.find('`', open + 1);
        start = position + static_cast<int>(open);
        length = static_cast<int>(close - open) - 1;
        text.erase(close, 1);
        text.erase(open, 1);
    }
    InsertText(position, wxString::FromUTF8(text.c_str()));
    return start;
}

void SourceEditor::finishInsert(int start, int length) {
    CallTipCancel();
    SetSelection(start, start + length);
    EnsureCaretVisible();
    SetFocus();
}

void SourceEditor::apply(const atropos::Drop& drop, const atropos::Command& command) {
    if (drop.kind == atropos::Drop::Kind::OwnLines) {
        insertLines(command, drop.caretLine);
    } else if (drop.kind == atropos::Drop::Kind::InsideLine) {
        const int before = positionOf(drop.pos);
        const int after = positionOf(drop.end);
        const int oldLength = GetLength();
        int length = 0;
        BeginUndoAction();
        int start = insertWithBlank(after, drop.after, length);
        const int added = GetLength() - oldLength;
        const int startBefore = insertWithBlank(before, drop.before, length);
        EndUndoAction();
        if (startBefore >= 0) start = startBefore;
        else start += GetLength() - oldLength - added;  // Moved by what went in before it.
        finishInsert(start, length);
    }
}

bool SourceEditor::dragOver(const wxPoint& window, const atropos::Command& command) {
    DoDragOver(window.x, window.y, wxDragCopy);  // Shows a caret under the mouse.
    if (command.hasOwnLine() || command.place == atropos::Command::Place::ChartHeading) return true;
    const int line = LineFromPosition(PositionFromPoint(window)) + 1;
    return atropos::belongsAt(source(), line, command);
}
