// launcher.h -- the launcher window: the game folder and jsenh, the CD music (and ripping it), then Play.
// The Game settings menu shows, in the window's place, the options, the graphics, the sound and the keys (the
// settings CONFIG.EXE kept in JS.CFG among them), to change them.
#pragma once

#include <wx/frame.h>

#include <utility>
#include <vector>

#include "game.h"
#include "jscfg.h"

class wxButton;
class wxCheckBox;
class wxChoice;
class wxSimplebook;
class wxSpinCtrl;
class wxStaticBitmap;
class wxStaticText;
class wxTextCtrl;

extern const char* const APP_TITLE;

class LauncherFrame : public wxFrame {
public:
    LauncherFrame();

private:
    // The pages of the book: the launcher, and in its place while one is open, a Game settings page.
    enum Page { MAIN_PAGE, OPTIONS_PAGE, GRAPHICS_PAGE, SOUND_PAGE, KEYS_PAGE, PAGE_COUNT };

    // The settings.ini settings as they were when a page was opened (Cancel puts them back).
    struct PortValues {
        int view = 0, viewW = 0, viewH = 0, scale = 0;
        bool fullscreen = false, noIntro = false;
    };

    struct KeyRow {
        int word = 0;               // the JS.CFG word
        wxButton* button = nullptr; // shows the key; a click asks for a new one
    };

    wxWindow* CreateMainPage(wxWindow* parent);
    wxWindow* CreateOptionsPage(wxWindow* parent);
    wxWindow* CreateGraphicsPage(wxWindow* parent);
    wxWindow* CreateSoundPage(wxWindow* parent);
    // The (i) beside a page's JS.CFG setting (`what`) whose tooltip says where it is kept, after the page's
    // `intro` if given.
    wxStaticBitmap* CfgNote(wxWindow* page, const wxString& what, const wxString& intro = wxEmptyString);
    wxWindow* CreateKeysPage(wxWindow* parent);
    // The bold heading with the intro in an (i) after it (only on a page of several sections: pass no heading
    // for one section), the page's controls, then Apply and Cancel (and `left`, if given).
    void LayOutPage(wxWindow* page, Page id, const wxString& heading, const wxString& intro, wxSizer* body,
                    const wxString& applyTip, const wxString& cancelTip, wxButton* left = nullptr);
    void CreateMenus();
#ifdef __WXMSW__
    WXLRESULT MSWWindowProc(WXUINT msg, WXWPARAM wParam, WXLPARAM lParam) override;
#endif

    // Checks the folder and the program again, reads JS.CFG if the folder changed, and enables Play and
    // the controls to match.
    void UpdateState();
    void LoadCfg();
    // JS.CFG -> the controls.
    void ShowCfg();
    void ShowCfgOptions();
    // The JS.CFG checkboxes -> cfg_ -> JS.CFG; called on Apply only when something changed.
    bool CfgOptionsChanged() const;
    void CfgChanged();
    bool WriteCfgNow();
    void RipMusic();
    void BrowseFolder();
    void BrowseProgram();
    void Play();
    void About();
    void Save();
    void ViewChanged();             // custom fields on/off, window sizes in the scale list
    void CurrentView(int& w, int& h) const;

    // The window fits the page shown: FitWidth is its width, the main page's or the wide one (Key bindings).
    int FitWidth(wxWindow* page, bool wide) const;
    void FitPage();
    // A Game settings page in place of the launcher (its values noted for Cancel), and back. Apply keeps and
    // saves the page's values, Cancel (or Esc) puts them back.
    void OpenPage(Page page);
    void ClosePage();
    void ApplyPage(Page page);
    void CancelPage(Page page);
    // Key bindings: a new key for a slot (KEY_SLOTS index), the buttons from edited_, the note on keys used
    // twice.
    void ChangeKey(int slot);
    void ShowEditedKeys();
    void UpdateKeysNote();

    wxSimplebook* book_ = nullptr;
    wxTextCtrl* folder_ = nullptr;
    wxTextCtrl* program_ = nullptr;
    wxStaticBitmap* statusIcon_ = nullptr;
    wxStaticText* statusNote_ = nullptr;
    wxStaticBitmap* musicIcon_ = nullptr;
    wxStaticText* musicNote_ = nullptr;
    wxButton* rip_ = nullptr;
    int statusWidth_ = 0, musicWidth_ = 0;  // the widths the two lines wrap to

    wxCheckBox* music_ = nullptr;
    wxCheckBox* sfx_ = nullptr;
    wxCheckBox* detail_ = nullptr;
    wxCheckBox* joystick_ = nullptr;
    struct CfgInfo {
        wxStaticBitmap* icon = nullptr;
        wxString what, intro;
    };
    std::vector<CfgInfo> cfgNotes_;  // CfgNote's (i)s
    std::vector<wxWindow*> cfgControls_;  // enabled only with a complete game folder

    wxChoice* view_ = nullptr;
    wxSpinCtrl* viewW_ = nullptr;
    wxSpinCtrl* viewH_ = nullptr;
    wxStaticText* viewNote_ = nullptr;
    wxChoice* scale_ = nullptr;
    wxCheckBox* fullscreen_ = nullptr;
    wxCheckBox* noIntro_ = nullptr;
    PortValues portBefore_;
    wxButton* play_ = nullptr;
    wxButton* apply_[PAGE_COUNT] = {};    // each Game settings page's default button
    wxWindow* first_[PAGE_COUNT] = {};    // and the control that gets the focus

    // The Key bindings page: one row per key slot.
    std::vector<KeyRow> keys_;
    wxStaticBitmap* keysIcon_ = nullptr;
    wxStaticText* keysNote_ = nullptr;

    GameFolder game_;
    JsCfg cfg_;            // as in JS.CFG
    JsCfg edited_;         // on the Key bindings page: only its key words count
    wxString cfgFolder_;   // the folder cfg_ belongs to
    wxString cfgError_;    // why JS.CFG couldn't be read, if it couldn't
    bool loading_ = true;  // no edits are recorded while the window is built
};
