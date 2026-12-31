// What happens when a command is dropped on a drawing.
#pragma once

#include <string>

#include "ast.h"
#include "commands.h"
#include "picture.h"

namespace atropos {

struct Drop {
    enum class Kind {
        Refused,     // It does not belong there. See 'reason'.
        OwnLines,    // Use placeCommand with caretLine.
        InsideLine,  // Put 'before' at 'pos', and 'after' at 'end'.
    };
    Kind kind = Kind::Refused;
    std::string reason;  // "Drop it on a contact."

    int caretLine = 0;

    SourcePos pos;
    SourcePos end;
    // One of these has the part to fill in between two backticks.
    std::string before;
    std::string after;

    // What to highlight in the drawing: the thing that it goes in, beside, or after.
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// 'file' and 'picture' are what was made from the source.
Drop dropOnPicture(const SourceFile& file, const Picture& picture, int x, int y,
                   const Command& command);

// Where a RESET, CLEAR, or HOLD condition goes in the first line of a chart, for a
// line anywhere in the chart.
Drop placeChartHeading(const SourceFile& file, int line, const Command& command);

}  // namespace atropos
