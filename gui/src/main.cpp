// The Atropos development environment. Arguments are files to open.
#include <wx/wx.h>

#include "main_frame.h"

class Application : public wxApp {
public:
    bool OnInit() override {
        SetAppName("Atropos");
        // Menus, title bar, scroll bars, and dialogs. Must come before any window. If the
        // system does not support it, the rest of the application is still dark.
        SetAppearance(Appearance::Dark);
        auto* frame = new MainFrame();
        frame->Show();
        for (int i = 1; i < argc; ++i) frame->openFile(argv[i]);
        return true;
    }
};

wxIMPLEMENT_APP(Application);
