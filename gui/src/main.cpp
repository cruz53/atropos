// The Atropos development environment. An optional argument is a file to open.
#include <wx/wx.h>

#include "main_frame.h"

class Application : public wxApp {
public:
    bool OnInit() override {
        SetAppName("Atropos");
        auto* frame = new MainFrame();
        frame->Show();
        if (argc > 1) frame->openFile(argv[1]);
        return true;
    }
};

wxIMPLEMENT_APP(Application);
