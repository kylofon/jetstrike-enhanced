// launcher.cpp -- the launcher window.
#include "launcher.h"

#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/hyperlink.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/progdlg.h>
#include <wx/simplebook.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/statbmp.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <map>

#ifdef __WXMSW__
#include <wx/msw/wrapcctl.h>
#include <shellapi.h>
#endif

#include "icon.h"
#include "rip.h"
#include "settings.h"
#include "version.h"

const char* const APP_TITLE = "JetStrike Enhanced";

namespace {

const char* const WEBSITE = "https://kkania.com";
const char* const SUPPORT = "https://buymeacoffee.com/krzysztofkania";
const char* const SECTION = "Game";

const int ID_OPTIONS = wxID_HIGHEST + 1, ID_GRAPHICS = wxID_HIGHEST + 2, ID_SOUND = wxID_HIGHEST + 3,
          ID_KEY_BINDINGS = wxID_HIGHEST + 4, ID_ABOUT = wxID_HIGHEST + 5;
const int GAME_SETTINGS_ITEMS[] = {ID_OPTIONS, ID_GRAPHICS, ID_SOUND, ID_KEY_BINDINGS};

// The window's client width in DIPs: every page's, and the wide one of Key bindings (two columns).
const int PAGE_WIDTH = 520, WIDE_WIDTH = 780;

const int MIN_SCALE = 1, MAX_SCALE = 6, DEFAULT_SCALE = 3;

// View sizes (--view WxH: the whole mission screen including the HUD). The last choice is a custom size.
struct ViewPreset { int w, h; const wchar_t* label; };
const ViewPreset VIEWS[] = {
    {320, 240, L"320 × 240: the original"},
    {480, 270, L"480 × 270 (16:9)"},
    {640, 360, L"640 × 360 (16:9, recommended)"},
    {640, 480, L"640 × 480 (4:3)"},
    {960, 540, L"960 × 540 (16:9)"},
};
const int N_VIEWS = sizeof VIEWS / sizeof VIEWS[0], CUSTOM_VIEW = N_VIEWS, DEFAULT_VIEW = 2;
const int VIEW_MIN_W = 320, VIEW_MAX_W = 960, VIEW_MIN_H = 240, VIEW_MAX_H = 540;

#ifdef __WXMSW__
HRESULT CALLBACK AboutCallback(HWND hwnd, UINT msg, WPARAM, LPARAM lp, LONG_PTR) {
    if (msg == TDN_HYPERLINK_CLICKED)
        ShellExecuteW(hwnd, L"open", reinterpret_cast<LPCWSTR>(lp), nullptr, nullptr, SW_SHOWNORMAL);
    return S_OK;
}
#else
// A label and a link on one line, for the portable About box.
void AddLink(wxWindow* parent, wxSizer* sizer, const wxString& label, const wxString& text, const wxString& url) {
    auto* line = new wxBoxSizer(wxHORIZONTAL);
    line->Add(new wxStaticText(parent, wxID_ANY, label + " "), 0, wxALIGN_CENTER_VERTICAL);
    line->Add(new wxHyperlinkCtrl(parent, wxID_ANY, text, url), 0, wxALIGN_CENTER_VERTICAL);
    sizer->Add(line);
}
#endif

// The blue (i) whose tooltip explains the control or page it stands beside.
wxStaticBitmap* InfoIcon(wxWindow* parent, const wxString& text = wxEmptyString) {
    auto* icon = new wxStaticBitmap(parent, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_INFORMATION, wxART_MENU));
    icon->SetToolTip(text);
    return icon;
}

// A control with an (i) at the end of its row.
wxSizer* WithInfo(wxWindow* control, wxWindow* icon) {
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(control, 0, wxALIGN_CENTER_VERTICAL);
    row->Add(icon, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, control->FromDIP(6));
    return row;
}

// A label, a text field and a Browse button in a row of a two-column grid.
wxTextCtrl* PathRow(wxWindow* parent, wxFlexGridSizer* grid, const wxString& label, const wxString& tip,
                    wxButton** browse) {
    grid->Add(new wxStaticText(parent, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* text = new wxTextCtrl(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(parent->FromDIP(200), -1));
    text->SetToolTip(tip);
    *browse = new wxButton(parent, wxID_ANY, "B&rowse...");
    row->Add(text, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(8));
    row->Add(*browse, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(row, 1, wxEXPAND);
    return text;
}

// "Press new key": waits for a key for `action`. Returns its set-1 scancode, or 0 if cancelled. Every key
// comes to the hook first, Tab and Enter too, so they can be chosen; Esc cancels. A key JS.CFG can't hold
// (Windows, Menu, Pause, Print Screen ...) is refused with a word why, and the prompt keeps waiting.
int AskKey(wxWindow* parent, const wxString& action, const wxString& current) {
    wxDialog dialog(parent, wxID_ANY, "Press new key");
    const int pad = dialog.FromDIP(12);
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* prompt = new wxStaticText(&dialog, wxID_ANY, "Press the new key for " + action + ".");
    prompt->SetFont(dialog.GetFont().Bold());
    all->Add(prompt, 0, wxLEFT | wxRIGHT | wxTOP, pad);
    all->Add(new wxStaticText(&dialog, wxID_ANY, wxString::Format("Now: %s. Esc cancels.", current)), 0,
             wxLEFT | wxRIGHT | wxTOP, dialog.FromDIP(6));
    auto* problem = new wxStaticText(&dialog, wxID_ANY, wxEmptyString);
    problem->SetForegroundColour(*wxRED);
    all->Add(problem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dialog.FromDIP(6));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    buttons->Add(new wxButton(&dialog, wxID_CANCEL));
    all->Add(buttons, 0, wxEXPAND | wxALL, pad);

    int result = 0;
    dialog.Bind(wxEVT_CHAR_HOOK, [&](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_ESCAPE) {
            dialog.EndModal(wxID_CANCEL);
            return;
        }
        const int code = ScancodeOf(event);
        if (code == 0) {
            problem->SetLabel("The game can't use that key: JS.CFG only keeps the keys of the PC keyboard.");
            problem->Wrap(dialog.FromDIP(360));
            dialog.Layout();
            dialog.Fit();
            return;
        }
        result = code;
        dialog.EndModal(wxID_OK);
    });

    dialog.SetSizerAndFit(all);
    dialog.SetSize(wxSize(wxMax(dialog.GetSize().x, dialog.FromDIP(380)), -1));
    dialog.CentreOnParent();
    dialog.ShowModal();
    return result;
}

}  // namespace

LauncherFrame::LauncherFrame()
    : wxFrame(nullptr, wxID_ANY, APP_TITLE, wxDefaultPosition, wxDefaultSize,
              wxDEFAULT_FRAME_STYLE & ~(wxRESIZE_BORDER | wxMAXIMIZE_BOX)) {
    SetIcons(AppIcons());
    cfg_ = DefaultCfg();
    edited_ = cfg_;

    // The launcher and, in its place while one is open, the Game settings pages (in Page order).
    book_ = new wxSimplebook(this);
    book_->AddPage(CreateMainPage(book_), "Game");
    book_->AddPage(CreateOptionsPage(book_), "Options");
    book_->AddPage(CreateGraphicsPage(book_), "Graphics");
    book_->AddPage(CreateSoundPage(book_), "Sound");
    book_->AddPage(CreateKeysPage(book_), "Key bindings");
    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(book_, 1, wxEXPAND);
    SetSizer(all);
    CreateMenus();

    // Settings from the last run.
    wxString dir = settings::GetString(SECTION, "GameFolder", "");
    wxString program = settings::GetString(SECTION, "Program", "");
    folder_->ChangeValue(dir.empty() ? DefaultGameDir() : dir);
    program_->ChangeValue(program.empty() ? DefaultProgram() : program);
    view_->SetSelection(wxMax(0, wxMin(CUSTOM_VIEW, settings::GetInt(SECTION, "View", DEFAULT_VIEW))));
    viewW_->SetValue(settings::GetInt(SECTION, "ViewW", 640));
    viewH_->SetValue(settings::GetInt(SECTION, "ViewH", 360));
    ViewChanged();
    scale_->SetSelection(
        wxMax(MIN_SCALE, wxMin(MAX_SCALE, settings::GetInt(SECTION, "Scale", DEFAULT_SCALE))) - MIN_SCALE);
    view_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { ViewChanged(); });
    viewW_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { ViewChanged(); });
    viewH_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { ViewChanged(); });
    viewW_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ViewChanged(); });
    viewH_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ViewChanged(); });
    fullscreen_->SetValue(settings::GetInt(SECTION, "Fullscreen", 0) != 0);
    noIntro_->SetValue(settings::GetInt(SECTION, "NoIntro", 0) != 0);
    loading_ = false;
    UpdateState();

    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
        if (event.GetActive()) UpdateState();  // files may have been copied in meanwhile
        event.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
        // A page left open counts as cancelled.
        if (book_->GetSelection() != MAIN_PAGE) CancelPage(static_cast<Page>(book_->GetSelection()));
        Save();
        Destroy();
    });
    // Esc on a Game settings page is Cancel.
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        const int page = book_->GetSelection();
        if (event.GetKeyCode() == WXK_ESCAPE && !event.HasAnyModifiers() && page != MAIN_PAGE) {
            CancelPage(static_cast<Page>(page));
            return;
        }
        event.Skip();
    });

    FitPage();
    if (!settings::RestoreWindowPosition(SECTION, this)) Centre();
}

wxWindow* LauncherFrame::CreateMainPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8), small = FromDIP(4);

    // Game files
    auto* filesBox = new wxStaticBoxSizer(wxVERTICAL, page, "Game files");
    wxWindow* fb = filesBox->GetStaticBox();
    auto* filesGrid = new wxFlexGridSizer(2, gap, gap);
    filesGrid->AddGrowableCol(1);
    wxButton* browseFolder = nullptr;
    wxButton* browseProgram = nullptr;
    folder_ = PathRow(fb, filesGrid, "&Folder:",
                      "The folder with the original game's files (JS_CDROM.EXE, INTRO, DATA, GFX, MAP, MISC, PLANE ...).",
                      &browseFolder);
    program_ = PathRow(fb, filesGrid, "&Program:", "jsenh, the game.", &browseProgram);
    auto* statusRow = new wxBoxSizer(wxHORIZONTAL);
    statusIcon_ = new wxStaticBitmap(fb, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    statusNote_ = new wxStaticText(fb, wxID_ANY, wxEmptyString);
    statusRow->Add(statusIcon_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, small);
    statusRow->Add(statusNote_, 1, wxALIGN_CENTER_VERTICAL);
    auto* musicRow = new wxBoxSizer(wxHORIZONTAL);
    musicIcon_ = new wxStaticBitmap(fb, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    musicNote_ = new wxStaticText(fb, wxID_ANY, wxEmptyString);
    rip_ = new wxButton(fb, wxID_ANY, "Rip CD &music...");
    rip_->SetToolTip("Writes the CD's music tracks to MUSIC\\TRACK02..15.WAV in the game folder, from a CD image: "
                     "a .cue file and the .img/.bin with raw 2352-byte sectors it names (as tools/cdrip.py does).");
    musicRow->Add(musicIcon_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, small);
    musicRow->Add(musicNote_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    musicRow->Add(rip_, 0, wxALIGN_CENTER_VERTICAL);
    filesBox->Add(filesGrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    filesBox->Add(statusRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    filesBox->Add(musicRow, 0, wxEXPAND | wxALL, gap);
    // The two lines wrap to what the page's width leaves them beside the icon (and the Rip button).
    int boxTop = 0, boxSide = 0;
    filesBox->GetStaticBox()->GetBordersForSizer(&boxTop, &boxSide);
    statusWidth_ = FromDIP(PAGE_WIDTH) - 2 * (margin + boxSide + gap) - statusIcon_->GetBestSize().x - small;
    musicWidth_ = statusWidth_ - gap - rip_->GetBestSize().x;
    folder_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        if (!loading_) UpdateState();
    });
    program_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        if (!loading_) UpdateState();
    });
    browseFolder->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { BrowseFolder(); });
    browseProgram->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { BrowseProgram(); });
    rip_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { RipMusic(); });

    // Buttons
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    play_ = new wxButton(page, wxID_ANY, "&Play");
    auto* close = new wxButton(page, wxID_CLOSE, "Close");
    buttons->AddStretchSpacer();
    buttons->Add(play_, 0, wxRIGHT, gap);
    buttons->Add(close);
    play_->SetDefault();
    play_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Play(); });
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(filesBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(buttons, 0, wxEXPAND | wxALL, margin);
    page->SetSizer(all);
    return page;
}

// Game settings > Options: the joystick (JS.CFG) and skipping the intro (jsenh's option, settings.ini).
wxWindow* LauncherFrame::CreateOptionsPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int gap = FromDIP(8);

    joystick_ = new wxCheckBox(page, wxID_ANY, "&Joystick on");
    joystick_->SetToolTip("The port reads the first SDL gamepad: stick or D-pad steers, the south button (A / Cross) "
                          "fires the guns. It works with this off as well. No calibration is needed: the launcher "
                          "keeps the calibration words of JS.CFG at usable neutral values.");
    cfgControls_.push_back(joystick_);
    noIntro_ = new wxCheckBox(page, wxID_ANY, "&Skip the intro");
    noIntro_->SetToolTip("The intro (INTRO.EXE, which JS.BAT ran before the game) is skipped (--no-intro). "
                         "In the intro, Esc ends it.");

    auto* body = new wxBoxSizer(wxVERTICAL);
    body->Add(WithInfo(joystick_,
                       CfgNote(page, "Joystick on", "The joystick, and whether the game starts with its intro.")));
    body->Add(noIntro_, 0, wxTOP, gap);
    first_[OPTIONS_PAGE] = joystick_;
    // One section: no heading.
    LayOutPage(page, OPTIONS_PAGE, wxEmptyString, wxEmptyString, body, "Keep these settings and go back.",
               "Go back without changing the settings.");
    return page;
}

// Game settings > Graphics: the window (jsenh's options, settings.ini) and the detail (JS.CFG).
wxWindow* LauncherFrame::CreateGraphicsPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int gap = FromDIP(8);

    auto* grid = new wxFlexGridSizer(2, gap, gap);
    grid->Add(new wxStaticText(page, wxID_ANY, "&View size:"), 0, wxALIGN_CENTER_VERTICAL);
    view_ = new wxChoice(page, wxID_ANY);
    for (const ViewPreset& v : VIEWS) view_->Append(v.label);
    view_->Append(L"Custom…");
    view_->SetToolTip("How much of the map you see around the plane (--view). The game draws its original pixels "
                      "at 1:1; a larger view shows more. In the front end the original 320 × 240 screens are used.");
    grid->Add(WithInfo(view_, InfoIcon(page, "The game's window and picture.")), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(new wxStaticText(page, wxID_ANY, "Custom size:"), 0, wxALIGN_CENTER_VERTICAL);
    auto* custom = new wxBoxSizer(wxHORIZONTAL);
    viewW_ = new wxSpinCtrl(page, wxID_ANY, "640", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, VIEW_MIN_W,
                            VIEW_MAX_W, 640);
    viewH_ = new wxSpinCtrl(page, wxID_ANY, "360", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, VIEW_MIN_H,
                            VIEW_MAX_H, 360);
    viewW_->SetToolTip("Width: a multiple of 16, 320 to 960.");
    viewH_->SetToolTip("Height: 240 to 540, the HUD included.");
    custom->Add(viewW_, 0, wxALIGN_CENTER_VERTICAL);
    custom->Add(new wxStaticText(page, wxID_ANY, L" × "), 0, wxALIGN_CENTER_VERTICAL);
    custom->Add(viewH_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(custom, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(new wxStaticText(page, wxID_ANY, "&Window size:"), 0, wxALIGN_CENTER_VERTICAL);
    scale_ = new wxChoice(page, wxID_ANY);
    scale_->SetToolTip("The window's size when the game starts: the view times a whole number. A window that "
                       "doesn't fit the desktop is made smaller. Alt+Enter switches to full screen.");
    grid->Add(scale_, 0, wxALIGN_CENTER_VERTICAL);
    fullscreen_ = new wxCheckBox(page, wxID_ANY, "Start in f&ull screen (Alt+Enter switches)");
    detail_ = new wxCheckBox(page, wxID_ANY, "&Detail (parallax scrolling)");
    detail_->SetToolTip("CONFIG.EXE recommended it only with a VESA local bus graphics card; no cost in the port.");
    cfgControls_.push_back(detail_);

    auto* body = new wxBoxSizer(wxVERTICAL);
    body->Add(grid);
    body->Add(fullscreen_, 0, wxTOP, gap);
    body->Add(WithInfo(detail_, CfgNote(page, "Detail")), 0, wxTOP, gap);
    first_[GRAPHICS_PAGE] = view_;
    // One section: no heading.
    LayOutPage(page, GRAPHICS_PAGE, wxEmptyString, wxEmptyString, body, "Keep these settings and go back.",
               "Go back without changing the settings.");
    return page;
}

// Game settings > Sound: the CD music and the effects (JS.CFG).
wxWindow* LauncherFrame::CreateSoundPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int gap = FromDIP(8);

    music_ = new wxCheckBox(page, wxID_ANY, "CD &music");
    music_->SetToolTip("The CD's music tracks (MUSIC\\TRACKnn.WAV in the port).");
    sfx_ = new wxCheckBox(page, wxID_ANY, "Sound &effects");
    sfx_->SetToolTip("The Sound Blaster's effects.");
    cfgControls_.push_back(music_);
    cfgControls_.push_back(sfx_);

    auto* body = new wxBoxSizer(wxVERTICAL);
    body->Add(WithInfo(music_, CfgNote(page, "CD music and sound effects", "The CD music and the sound effects.")));
    body->Add(sfx_, 0, wxTOP, gap);
    first_[SOUND_PAGE] = music_;
    // One section: no heading.
    LayOutPage(page, SOUND_PAGE, wxEmptyString, wxEmptyString, body, "Keep these settings and go back.",
               "Go back without changing the settings.");
    return page;
}

wxStaticBitmap* LauncherFrame::CfgNote(wxWindow* page, const wxString& what, const wxString& intro) {
    wxStaticBitmap* icon = InfoIcon(page);
    cfgNotes_.push_back({icon, what, intro});
    return icon;
}

wxWindow* LauncherFrame::CreateKeysPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8), small = FromDIP(4);

    // Keys (JS.CFG): a label and a key button per action.
    auto* keysBox = new wxStaticBoxSizer(wxVERTICAL, page, "Keys (JS.CFG)");
    wxWindow* kb = keysBox->GetStaticBox();
    auto* keyGrid = new wxFlexGridSizer(2, small, gap);
    keyGrid->AddGrowableCol(1);
    keys_.reserve(KEY_SLOT_COUNT);
    for (int i = 0; i < KEY_SLOT_COUNT; ++i) {
        const KeySlot& slot = KEY_SLOTS[i];
        auto* label = new wxStaticText(kb, wxID_ANY, slot.action);
        label->SetToolTip(slot.tip);
        auto* button = new wxButton(kb, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(130), -1));
        keys_.push_back({slot.word, button});
        keyGrid->Add(label, 0, wxALIGN_CENTER_VERTICAL);
        keyGrid->Add(button, 0, wxEXPAND);
        button->Bind(wxEVT_BUTTON, [this, i](wxCommandEvent&) { ChangeKey(i); });
        cfgControls_.push_back(button);
    }
    keysBox->Add(keyGrid, 0, wxEXPAND | wxALL, gap);
    auto* keysRow = new wxBoxSizer(wxHORIZONTAL);
    keysIcon_ = new wxStaticBitmap(kb, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    keysNote_ = new wxStaticText(kb, wxID_ANY, wxEmptyString);
    keysRow->Add(keysIcon_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, small);
    keysRow->Add(keysNote_, 1, wxALIGN_CENTER_VERTICAL);
    keysBox->Add(keysRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);  // shown when a key does two things

    // Keys that can't be changed
    auto* helpBox = new wxStaticBoxSizer(wxVERTICAL, page, "Keys that keep their job");
    wxWindow* hb = helpBox->GetStaticBox();
    auto* help = new wxFlexGridSizer(2, small, FromDIP(16));
    const char* const HELP[][2] = {
        {"Space  Enter", "confirm in menus and on every screen"},
        {"1 ... 9  0", "throttle setting (0 = full)"},
        {"F1 ... F10", "save / load slot (at the briefing)"},
        {"F12", "weapon select"},
        {"Esc", "ends the intro"},
        {"Alt+Enter", "full screen (the port)"},
        {"Gamepad", "stick or D-pad steers, A / Cross fires"},
    };
    for (const auto& k : HELP) {
        help->Add(new wxStaticText(hb, wxID_ANY, k[0]));
        help->Add(new wxStaticText(hb, wxID_ANY, k[1]));
    }
    helpBox->Add(help, 0, wxALL, gap);

    auto* columns = new wxBoxSizer(wxHORIZONTAL);
    // The two columns share the wide page's width.
    columns->Add(keysBox, 1, wxEXPAND);
    columns->Add(helpBox, 1, wxEXPAND | wxLEFT, margin);

    auto* defaults = new wxButton(page, wxID_ANY, "&Default");
    defaults->SetToolTip("Put every key back as the game has it (the shipped JS.CFG).");
    cfgControls_.push_back(defaults);
    defaults->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        const JsCfg original = DefaultCfg();
        for (KeyRow& row : keys_) edited_[row.word] = original[row.word];
        ShowEditedKeys();
    });

    first_[KEYS_PAGE] = keys_.front().button;
    LayOutPage(page, KEYS_PAGE, "Key bindings",
               "Click a key to change it, then press the new key. Keys in bold differ from the game's own. Apply "
               "writes them to JS.CFG in the game folder. Hover over an action for what it does.",
               columns, "Write these keys to JS.CFG and go back.", "Go back without changing the keys.", defaults);
    return page;
}

void LauncherFrame::LayOutPage(wxWindow* page, Page id, const wxString& heading, const wxString& intro,
                               wxSizer* body, const wxString& applyTip, const wxString& cancelTip, wxButton* left) {
    const int margin = FromDIP(12), gap = FromDIP(8);

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* apply = new wxButton(page, wxID_APPLY, "&Apply");
    apply->SetToolTip(applyTip);
    auto* cancel = new wxButton(page, wxID_CANCEL, "Cancel");
    cancel->SetToolTip(cancelTip);
    if (left) buttons->Add(left);
    buttons->AddStretchSpacer();
    buttons->Add(apply, 0, wxRIGHT, gap);
    buttons->Add(cancel);
    apply_[id] = apply;
    apply->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) { ApplyPage(id); });
    cancel->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) { CancelPage(id); });

    auto* all = new wxBoxSizer(wxVERTICAL);
    if (!heading.empty()) {
        auto* title = new wxStaticText(page, wxID_ANY, heading);
        title->SetFont(GetFont().Bold().Scaled(1.2f));
        auto* titleRow = new wxBoxSizer(wxHORIZONTAL);
        titleRow->Add(title, 0, wxALIGN_CENTER_VERTICAL);
        if (!intro.empty()) titleRow->Add(InfoIcon(page, intro), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(6));
        all->Add(titleRow, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    }
    all->Add(body, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(buttons, 0, wxEXPAND | wxALL, margin);
    page->SetSizer(all);
}

void LauncherFrame::CreateMenus() {
    auto* file = new wxMenu;
    file->Append(wxID_EXIT, "E&xit\tAlt+F4");
    auto* settingsMenu = new wxMenu;
    settingsMenu->Append(ID_OPTIONS, wxString::FromUTF8("&Options…"));
    settingsMenu->Append(ID_GRAPHICS, wxString::FromUTF8("&Graphics…"));
    settingsMenu->Append(ID_SOUND, wxString::FromUTF8("&Sound…"));
    settingsMenu->Append(ID_KEY_BINDINGS, wxString::FromUTF8("&Key bindings…"));

    auto* bar = new wxMenuBar;
    bar->Append(file, "&File");
    bar->Append(settingsMenu, "&Game settings");
#ifndef __WXMSW__
    auto* about = new wxMenu;
    about->Append(ID_ABOUT, wxString::FromUTF8("&About ") + APP_TITLE + wxString::FromUTF8("…"));
    bar->Append(about, "A&bout");
#endif
    SetMenuBar(bar);
#ifdef __WXMSW__
    // A top-level About item that acts straight away, which wxWidgets menus
    // can't express; MSWWindowProc handles its command.
    const HMENU native = static_cast<HMENU>(bar->GetHMenu());
    AppendMenuW(native, MF_STRING, ID_ABOUT, L"A&bout");
    DrawMenuBar(static_cast<HWND>(GetHWND()));
#endif

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(OPTIONS_PAGE); }, ID_OPTIONS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(GRAPHICS_PAGE); }, ID_GRAPHICS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(SOUND_PAGE); }, ID_SOUND);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(KEYS_PAGE); }, ID_KEY_BINDINGS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { About(); }, ID_ABOUT);
}

#ifdef __WXMSW__
WXLRESULT LauncherFrame::MSWWindowProc(WXUINT msg, WXWPARAM wParam, WXLPARAM lParam) {
    if (msg == WM_COMMAND && LOWORD(wParam) == ID_ABOUT && lParam == 0) {
        CallAfter([this] { About(); });
        return 0;
    }
    return wxFrame::MSWWindowProc(msg, wParam, lParam);
}
#endif

void LauncherFrame::LoadCfg() {
    cfgError_.clear();
    cfg_ = DefaultCfg();
    if (game_.haveCfg) {
        JsCfg read;
        if (ReadCfg(game_.cfgPath, read, cfgError_)) cfg_ = read;
    }
    ShowCfg();
}

void LauncherFrame::ShowCfg() {
    ShowCfgOptions();
    edited_ = cfg_;
    ShowEditedKeys();
}

void LauncherFrame::ShowCfgOptions() {
    music_->SetValue(cfg_[CFG_MUSIC] != 0);
    sfx_->SetValue(cfg_[CFG_SFX] != 0);
    detail_->SetValue(cfg_[CFG_DETAIL] != 0);
    joystick_->SetValue(cfg_[CFG_JOY] != 0);
}

bool LauncherFrame::CfgOptionsChanged() const {
    return music_->GetValue() != (cfg_[CFG_MUSIC] != 0) || sfx_->GetValue() != (cfg_[CFG_SFX] != 0) ||
           detail_->GetValue() != (cfg_[CFG_DETAIL] != 0) || joystick_->GetValue() != (cfg_[CFG_JOY] != 0);
}

void LauncherFrame::CfgChanged() {
    cfg_[CFG_MUSIC] = music_->GetValue() ? 1 : 0;
    cfg_[CFG_SFX] = sfx_->GetValue() ? 1 : 0;
    cfg_[CFG_DETAIL] = detail_->GetValue() ? 1 : 0;
    cfg_[CFG_JOY] = joystick_->GetValue() ? 1 : 0;
    if (cfg_[CFG_JOY]) FixCalibration(cfg_);
    if (WriteCfgNow()) UpdateState();
}

bool LauncherFrame::WriteCfgNow() {
    if (!game_.missing.empty() || game_.cfgPath.empty()) return false;
    wxString error;
    if (!WriteCfg(game_.cfgPath, cfg_, error)) {
        wxMessageBox(error, APP_TITLE, wxOK | wxICON_ERROR, this);
        return false;
    }
    cfgError_.clear();
    return true;
}

void LauncherFrame::ChangeKey(int slot) {
    const int word = keys_[slot].word;
    const wxString action = KEY_SLOTS[slot].action;
    const int key = AskKey(this, action, KeyName(edited_[word]));
    if (key == 0 || key == edited_[word]) return;
    // JS.CFG has no "no key", so a key taken from another action swaps with this one's.
    for (int other = 0; other < KEY_SLOT_COUNT; ++other) {
        const int otherWord = keys_[other].word;
        if (other == slot || edited_[otherWord] != key) continue;
        const wxString question = wxString::Format(
            "%s is already the key for %s.\n\nUse it for %s instead? %s will get %s.", KeyName(key),
            KEY_SLOTS[other].action, action, KEY_SLOTS[other].action, KeyName(edited_[word]));
        if (wxMessageBox(question, "Key bindings", wxYES_NO | wxICON_QUESTION, this) != wxYES) return;
        edited_[otherWord] = edited_[word];
    }
    edited_[word] = static_cast<uint16_t>(key);
    ShowEditedKeys();
}

void LauncherFrame::ShowEditedKeys() {
    const JsCfg original = DefaultCfg();
    for (int i = 0; i < KEY_SLOT_COUNT; ++i) {
        const KeyRow& row = keys_[i];
        const wxString name = KeyName(edited_[row.word]);
        // Buttons treat '&' as a mnemonic marker.
        wxString label = name;
        label.Replace("&", "&&");
        row.button->SetLabel(label);
        row.button->SetToolTip(wxString::Format("%s: %s. Click to change it.\n%s", KEY_SLOTS[i].action, name,
                                                KEY_SLOTS[i].tip));
        // A key that differs from the game's own stands out.
        wxFont font = row.button->GetParent()->GetFont();
        if (edited_[row.word] != original[row.word]) font.MakeBold();
        row.button->SetFont(font);
    }
    UpdateKeysNote();
}

void LauncherFrame::UpdateKeysNote() {
    std::map<int, std::vector<wxString>> users;
    for (int i = 0; i < KEY_SLOT_COUNT; ++i) users[edited_[keys_[i].word]].push_back(KEY_SLOTS[i].action);
    wxString note;
    for (const auto& entry : users)
        if (entry.second.size() > 1) {
            note = wxString::Format("%s does two things: %s and %s.", KeyName(entry.first), entry.second[0],
                                    entry.second[1]);
            break;
        }
    keysIcon_->Show(!note.empty());
    keysNote_->Show(!note.empty());
    keysNote_->SetLabel(note);
    keysNote_->Wrap(FromDIP(320));
    book_->GetPage(KEYS_PAGE)->Layout();
}

void LauncherFrame::UpdateState() {
    const wxString dir = folder_->GetValue(), program = program_->GetValue();
    game_ = ReadGameFolder(dir);
    const bool haveProgram = wxFileName::FileExists(program);
    const bool haveGame = game_.missing.empty();

    // JS.CFG: read again whenever the folder changes.
    const wxString canonical = wxFileName(dir).GetFullPath();
    if (canonical != cfgFolder_) {
        cfgFolder_ = canonical;
        LoadCfg();
    }
    for (wxWindow* w : cfgControls_) w->Enable(haveGame);
    wxString cfgState;
    if (!haveGame)
        cfgState = "Choose the game folder first.";
    else if (!cfgError_.empty())
        cfgState = wxString::Format("JS.CFG %s: the original settings are shown.", cfgError_);
    else if (game_.haveCfg)
        cfgState = "Apply writes a change to it.";
    else
        cfgState = "No JS.CFG yet: the original settings. It is written when you apply a change or play.";
    for (const CfgInfo& info : cfgNotes_)
        info.icon->SetToolTip((info.intro.empty() ? wxString() : info.intro + "\n\n") + info.what +
                              ": kept in JS.CFG in the game folder, the file CONFIG.EXE wrote. " + cfgState);

    wxString note;
    if (!haveGame)
        note = game_.missing == "the folder" ? wxString("This folder isn't there.")
                                             : wxString::Format("This folder needs the game's files: %s is missing.",
                                                                game_.missing);
    else if (!haveProgram)
        note = wxString::Format("%s isn't there.", wxFileName(program).GetFullName());
    else
        note = "Found JetStrike (CD version).";
    const bool ok = haveProgram && haveGame;
    statusIcon_->Show(!ok);
    statusNote_->SetLabel(note);
    statusNote_->Wrap(statusWidth_);

    const int total = LAST_TRACK - FIRST_TRACK + 1;
    musicIcon_->Show(haveGame && game_.tracks < total);
    rip_->Enable(haveGame);
    if (!haveGame)
        musicNote_->SetLabel(wxEmptyString);
    else if (game_.tracks == total)
        musicNote_->SetLabel("CD music: all 14 tracks are in MUSIC.");
    else
        musicNote_->SetLabel(wxString::Format(
            "CD music: %s%s isn't in MUSIC, so the game plays without music. Rip the tracks from a CD image (.cue).",
            game_.tracks == 0 ? wxString("TRACK02..15.WAV") : game_.firstMissingTrack,
            game_.tracks == 0 ? wxString(" (14 tracks)") : wxString::Format(" (%d of 14 there)", game_.tracks)));
    musicNote_->Wrap(musicWidth_);
    play_->Enable(ok);
    book_->GetPage(MAIN_PAGE)->Layout();
    FitPage();
}

void LauncherFrame::RipMusic() {
    wxString cueDir = settings::GetString(SECTION, "CueFolder", "");
    wxFileDialog choose(this, "Choose the CD image's .cue file", cueDir, wxEmptyString,
                        "CD images (*.cue)|*.cue;*.CUE|All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (choose.ShowModal() != wxID_OK) return;
    const wxString cue = choose.GetPath();
    settings::SetString(SECTION, "CueFolder", wxFileName(cue).GetPath());

    wxString image, error;
    std::vector<CueTrack> tracks;
    if (!ParseCue(cue, image, tracks, error)) {
        wxMessageBox(error, APP_TITLE, wxOK | wxICON_ERROR, this);
        return;
    }
    int audio = 0;
    for (const CueTrack& t : tracks) audio += t.type == "AUDIO";
    if (audio == 0) {
        wxMessageBox("This CD image has no music tracks.", APP_TITLE, wxOK | wxICON_ERROR, this);
        return;
    }
    if (game_.tracks > 0 &&
        wxMessageBox(wxString::Format("Replace the music tracks in %s?", game_.musicDir), APP_TITLE,
                     wxYES_NO | wxICON_QUESTION, this) != wxYES)
        return;

    wxProgressDialog progress("Ripping the CD music", wxString::Format("Writing %d tracks to %s", audio, game_.musicDir),
                              1000, this,
                              wxPD_APP_MODAL | wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME);
    std::vector<wxString> written;
    const bool ok = RipCue(
        cue, game_.musicDir,
        [&](int track, double done) {
            return progress.Update(static_cast<int>(done * 999),
                                   wxString::Format("Track %d of %d: TRACK%02d.WAV", track - 1, audio, track));
        },
        error, &written);
    progress.Hide();
    if (ok)
        wxMessageBox(wxString::Format("%zu music tracks written to %s.", written.size(), game_.musicDir), APP_TITLE,
                     wxOK | wxICON_INFORMATION, this);
    else if (!error.empty())
        wxMessageBox(error, APP_TITLE, wxOK | wxICON_ERROR, this);
    UpdateState();
}

void LauncherFrame::BrowseFolder() {
    wxDirDialog dialog(this, "Choose the folder with the game's files", folder_->GetValue(),
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) folder_->SetValue(dialog.GetPath());  // raises wxEVT_TEXT
}

void LauncherFrame::BrowseProgram() {
    wxFileName current(program_->GetValue());
#ifdef __WXMSW__
    const char* const filter = "Programs (*.exe)|*.exe|All files (*.*)|*.*";
#else
    const char* const filter = "All files|*";
#endif
    wxFileDialog dialog(this, "Choose jsenh", current.GetPath(), current.GetFullName(), filter,
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) program_->SetValue(dialog.GetPath());  // raises wxEVT_TEXT
}

void LauncherFrame::Play() {
    Save();
    UpdateState();
    // The game stops at once without JS.CFG ("Please run config program first").
    if (!game_.haveCfg || !cfgError_.empty()) {
        if (!WriteCfgNow()) return;
        UpdateState();
    }
    GameOptions options;
    options.program = wxFileName(program_->GetValue()).GetFullPath();
    options.gameDir = wxFileName(folder_->GetValue()).GetFullPath();
    CurrentView(options.viewW, options.viewH);
    options.scale = scale_->GetSelection() + MIN_SCALE;
    options.fullscreen = fullscreen_->GetValue();
    options.noIntro = noIntro_->GetValue();
    wxString error;
    if (!LaunchGame(options, error)) wxMessageBox(error, APP_TITLE, wxOK | wxICON_ERROR, this);
}

void LauncherFrame::Save() {
    // A folder or program left at its default is stored empty, so it follows the launcher if it moves.
    const wxString dir = folder_->GetValue(), program = program_->GetValue();
    settings::SetString(SECTION, "GameFolder",
                        wxFileName(dir).SameAs(wxFileName(DefaultGameDir())) ? wxString() : dir);
    settings::SetString(SECTION, "Program",
                        wxFileName(program).SameAs(wxFileName(DefaultProgram())) ? wxString() : program);
    settings::SetInt(SECTION, "View", view_->GetSelection());
    settings::SetInt(SECTION, "ViewW", viewW_->GetValue());
    settings::SetInt(SECTION, "ViewH", viewH_->GetValue());
    settings::SetInt(SECTION, "Scale", scale_->GetSelection() + MIN_SCALE);
    settings::SetInt(SECTION, "Fullscreen", fullscreen_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "NoIntro", noIntro_->GetValue() ? 1 : 0);
    settings::SaveWindowPosition(SECTION, this);
}

// The view the choice stands for; a custom width is rounded to a multiple of 16 and both are kept in range.
void LauncherFrame::CurrentView(int& w, int& h) const {
    const int sel = view_->GetSelection();
    if (sel >= 0 && sel < N_VIEWS) {
        w = VIEWS[sel].w;
        h = VIEWS[sel].h;
        return;
    }
    w = wxMax(VIEW_MIN_W, wxMin(VIEW_MAX_W, (viewW_->GetValue() + 8) / 16 * 16));
    h = wxMax(VIEW_MIN_H, wxMin(VIEW_MAX_H, viewH_->GetValue()));
}

void LauncherFrame::ViewChanged() {
    const bool custom = view_->GetSelection() == CUSTOM_VIEW;
    viewW_->Enable(custom);
    viewH_->Enable(custom);
    int w, h;
    CurrentView(w, h);
    int keep = scale_->GetSelection();
    if (keep == wxNOT_FOUND) keep = DEFAULT_SCALE - MIN_SCALE;
    scale_->Clear();
    for (int s = MIN_SCALE; s <= MAX_SCALE; ++s)
        scale_->Append(wxString::Format(L"%d × %d  (%d×)", w * s, h * s, s));
    scale_->SetSelection(keep);
}

// A page's width: the main page's, or the wide one; a page that needs more gets what it needs.
int LauncherFrame::FitWidth(wxWindow* page, bool wide) const {
    return wxMax(FromDIP(wide ? WIDE_WIDTH : PAGE_WIDTH), page->GetBestSize().x);
}

// The window takes the height of the page shown (the book on its own would take the largest page's) and keeps
// its width, except on the wide Key bindings page.
void LauncherFrame::FitPage() {
    wxWindow* page = book_->GetCurrentPage();
    SetClientSize(FitWidth(page, book_->GetSelection() == KEYS_PAGE), page->GetBestSize().y);
}

void LauncherFrame::OpenPage(Page page) {
    if (book_->GetSelection() != MAIN_PAGE || page <= MAIN_PAGE || page >= PAGE_COUNT) return;
    // What Cancel puts back: JS.CFG's settings and keys are in cfg_ already, the settings.ini ones are noted.
    if (page == KEYS_PAGE) {
        edited_ = cfg_;
        ShowEditedKeys();
    } else {
        ShowCfgOptions();
        portBefore_.view = view_->GetSelection();
        portBefore_.viewW = viewW_->GetValue();
        portBefore_.viewH = viewH_->GetValue();
        portBefore_.scale = scale_->GetSelection();
        portBefore_.fullscreen = fullscreen_->GetValue();
        portBefore_.noIntro = noIntro_->GetValue();
    }
    book_->ChangeSelection(page);
    FitPage();
    for (int id : GAME_SETTINGS_ITEMS) GetMenuBar()->Enable(id, false);
    SetDefaultItem(apply_[page]);
    if (first_[page]->IsEnabled())
        first_[page]->SetFocus();
    else
        apply_[page]->SetFocus();
}

void LauncherFrame::ClosePage() {
    book_->ChangeSelection(MAIN_PAGE);
    FitPage();
    for (int id : GAME_SETTINGS_ITEMS) GetMenuBar()->Enable(id, true);
    SetDefaultItem(play_);
    play_->SetFocus();
}

void LauncherFrame::ApplyPage(Page page) {
    if (book_->GetSelection() != page) return;
    bool changed = false;
    if (page == KEYS_PAGE) {
        // Only the keys come from edited_.
        for (KeyRow& row : keys_) {
            changed |= cfg_[row.word] != edited_[row.word];
            cfg_[row.word] = edited_[row.word];
        }
    } else {
        // JS.CFG is written only if one of its settings changed: Apply on its own never creates it. The rest
        // goes to settings.ini.
        changed = CfgOptionsChanged();
        Save();
    }
    ClosePage();
    if (changed) CfgChanged();
}

void LauncherFrame::CancelPage(Page page) {
    if (book_->GetSelection() != page) return;
    if (page != KEYS_PAGE) {  // the keys were only changed in edited_
        ShowCfgOptions();
        view_->SetSelection(portBefore_.view);
        viewW_->SetValue(portBefore_.viewW);
        viewH_->SetValue(portBefore_.viewH);
        ViewChanged();  // the window sizes for that view
        scale_->SetSelection(portBefore_.scale);
        fullscreen_->SetValue(portBefore_.fullscreen);
        noIntro_->SetValue(portBefore_.noIntro);
    }
    ClosePage();
}

void LauncherFrame::About() {
    const wxString title = wxString("About ") + APP_TITLE;
    const wxString heading = wxString(APP_TITLE) + " " + APP_VERSION_TEXT;
    const wxString blurb = "Starts jsenh, JetStrike Enhanced: the SDL3 port of JetStrike (PC CD version, 1994, "
                           "converted by Team Hoi Games) with a larger view, and replaces its CONFIG.EXE.";
#ifdef __WXMSW__
    // The Windows task dialog.
    const wxString content = wxString::Format(
        "%s\n\n"
        "Author: Krzysztof Kania\n"
        "Website: <a href=\"%s\">kkania.com</a>\n"
        "Support: <a href=\"%s\">buymeacoffee.com/krzysztofkania</a>",
        blurb, WEBSITE, SUPPORT);
    wxIcon icon;
    icon.CopyFromBitmap(AppBitmap(FromDIP(32)));
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof dialog;
    dialog.hwndParent = static_cast<HWND>(GetHWND());
    dialog.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_USE_HICON_MAIN | TDF_ALLOW_DIALOG_CANCELLATION |
                     TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.dwCommonButtons = TDCBF_OK_BUTTON;
    dialog.pszWindowTitle = title.wc_str();
    dialog.hMainIcon = static_cast<HICON>(icon.GetHICON());
    dialog.pszMainInstruction = heading.wc_str();
    dialog.pszContent = content.wc_str();
    dialog.pfCallback = AboutCallback;
    TaskDialogIndirect(&dialog, nullptr, nullptr, nullptr);
#else
    wxDialog dialog(this, wxID_ANY, title);
    auto* body = new wxBoxSizer(wxHORIZONTAL);
    body->Add(new wxStaticBitmap(&dialog, wxID_ANY, AppBitmap(dialog.FromDIP(48))), 0, wxALL, dialog.FromDIP(12));

    auto* text = new wxBoxSizer(wxVERTICAL);
    auto* headingText = new wxStaticText(&dialog, wxID_ANY, heading);
    headingText->SetFont(dialog.GetFont().Bold().Scaled(1.3f));
    text->Add(headingText, 0, wxBOTTOM, dialog.FromDIP(8));
    text->Add(new wxStaticText(&dialog, wxID_ANY, blurb), 0, wxBOTTOM, dialog.FromDIP(12));
    text->Add(new wxStaticText(&dialog, wxID_ANY, "Author: Krzysztof Kania"));
    AddLink(&dialog, text, "Website:", "kkania.com", WEBSITE);
    AddLink(&dialog, text, "Support:", "buymeacoffee.com/krzysztofkania", SUPPORT);
    body->Add(text, 1, wxTOP | wxRIGHT | wxBOTTOM, dialog.FromDIP(12));

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(body, 1, wxEXPAND);
    all->Add(dialog.CreateStdDialogButtonSizer(wxOK), 0, wxEXPAND | wxALL, dialog.FromDIP(8));
    dialog.SetSizerAndFit(all);
    dialog.CentreOnParent();
    dialog.ShowModal();
#endif
}
