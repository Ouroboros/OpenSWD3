#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <vector>

#include "core/format.h"
#include "draw/painter.h"
#include "font/text_font.h"
#include "game/game.h"
#include "menu/menu.h"
#include "menu/menu_text.h"
#include "text/big5.h"
#include "ui/ui_draw.h"

namespace swd3
{

namespace
{

constexpr int kChoiceGap = 12;  // between the choices of a row

constexpr i32 kQuitRows = 2;

constexpr i32 kKeyRows = 0x13;
constexpr i32 kLastKeyRow = 0xF;  // Page Down on the key setup: the last key row
constexpr i32 kNoKey = 0xFF;      // a key row emptied by a swap
constexpr int kBackspace = 0xE;   // DirectInput DIK_BACK: cancels the key wait
// Keys that cannot be set (DirectInput codes: Caps Lock, Num Lock, Scroll Lock, F9..F12, F13..F15, SysRq, the Windows
// keys, the menu key and P).
constexpr std::array<i32, 15> kReservedKeys =
    {0x3A, 0x45, 0x46, 0x43, 0x44, 0x57, 0x58, 0x64, 0x65, 0x66, 0xB7, 0xDB, 0xDC, 0xDD, 0x19};

// The notes.
constexpr i32 kFirstNoteFlag = 0xE75;
constexpr i32 kNoteFlagsEnd = 0xFA0;
constexpr i32 kNoteBase = 0xE74;  // a note's number is its flag less this
constexpr i32 kNotesPerPage = 5;
constexpr u8 kNoteMark = '%';  // a note starting with it gets a mark before it
constexpr i32 kNoteMarkAction = 0x17;
constexpr int kNoteMarkLeft = 0x1C;
constexpr int kNoteLines = 2;
constexpr int kNoteWidth = 0x154;
constexpr u32 kDownArrowStep = 0x10;

// The frame rates the display setup offers (0: automatic, no limit besides the refresh with vertical sync).
constexpr std::array<i64, 4> kFrameRates = {0, 60, 144, 240};

// The quit fade.
constexpr i32 kQuitFadeFrom = 0x1E;
constexpr i32 kQuitFadeEnd = 0x3C;
constexpr int kQuitMusicFade = 0x1E;

// The sounds.
constexpr int kSwapSound = 0xB8;
constexpr int kKeyRowSound = 0x107;

// The mouse areas.
constexpr u32 kTabsLeft = 0xD4;
constexpr u32 kTabsRight = 0x200;
constexpr u32 kTabsTop = 0x3A;
constexpr u32 kTabsBottom = 0x50;
constexpr u32 kTabWidth = 0x3C;
constexpr u32 kBarLeft = 0x264;
constexpr u32 kBarRight = 0x274;
constexpr u32 kUpArrowTop = 0x74;
constexpr u32 kUpArrowBottom = 0x82;
constexpr u32 kDownArrowTop = 0x1C0;
constexpr u32 kDownArrowBottom = 0x1CE;
constexpr u32 kKeyRowsTop = 0x68;
constexpr u32 kKeyRowsBottom = 0x1A7;
constexpr u32 kKeyRowsLeft = 0x142;
constexpr u32 kKeyRowsRight = 0x200;
constexpr u32 kKeyRowHeight = 0x14;
constexpr u32 kButtonsTop = 0x1BC;
constexpr u32 kButtonsBottom = 0x1D4;
constexpr std::array<std::pair<u32, u32>, 3> kButtonAreas = {{{0x189, 0x1B5}, {0x1B6, 0x1E2}, {0x1E3, 0x245}}};
constexpr u32 kChoicesLeft = 0x1E3;
constexpr u32 kChoicesRight = 0x267;
constexpr u32 kChoicesTop = 0xE0;
constexpr u32 kChoicesBottom = 0xFE;
constexpr u32 kChoiceWidth = 0x42;
constexpr u32 kQuitLeft = 0x1DC;
constexpr u32 kQuitRight = 0x248;
constexpr u32 kQuitTop = 0x68;
constexpr u32 kQuitBottom = 0x9C;
constexpr u32 kQuitRowHeight = 0x1A;
constexpr u32 kSettingsRight = 0x1FC;
constexpr u32 kStepsFrom = 0xD6;  // left of this only the key setup row is clicked
constexpr int kStepsLeft = 0x13D;
constexpr u32 kKeysRowFrom = 0x5E;
// The rows of the settings between these y (the first one the launcher switch's, the last one the display setup's).
constexpr std::array<std::pair<u32, u32>, 10> kSettingsRows = {
    {{0x82, 0xA1},
     {0xA2, 0xC1},
     {0xC2, 0xE1},
     {0xE2, 0x101},
     {0x102, 0x121},
     {0x122, 0x141},
     {0x142, 0x161},
     {0x162, 0x181},
     {0x182, 0x1A1},
     {0x1A2, 0x1C1}}
};

// The drawing.
constexpr int kOtherTabTint = -4;
constexpr int kSampleTint = -6;
// The tab labels of swd32.exe 0x004A73B8, 0x004A73B0, 0x004A73A8, 0x004A73A0 and 0x004A7398.
constexpr std::array<std::u8string_view, 5> kTabLabels = {u8"存檔", u8"讀取", u8"記載", u8"設定", u8"離開"};
constexpr std::u8string_view kCannotSaveText = u8"目前無法存檔";        // swd32.exe 0x004A7388
constexpr std::u8string_view kKeySetup = u8"按鍵設定";                  // swd32.exe 0x004A737C
constexpr std::string_view kVersion = "v1.02DVD";                       // swd32.exe 0x004A7374
constexpr std::u8string_view kEndGameText = u8"結束遊戲";               // swd32.exe 0x004A7364
constexpr std::u8string_view kRestartText = u8"重新開始";               // swd32.exe 0x004A7358
constexpr std::u8string_view kProgressLost = u8"目前進度將會消失";      // swd32.exe 0x004A7344
constexpr std::u8string_view kEndQuestion = u8" 確定要結束嗎?";         // swd32.exe 0x004A7334
constexpr std::u8string_view kRestartQuestion = u8" 要重新開始嗎?";     // swd32.exe 0x004A7324
constexpr std::u8string_view kConfirm = u8"確定";                       // swd32.exe 0x004A731C
constexpr std::u8string_view kGiveUp = u8"放棄";                        // swd32.exe 0x004A7314
constexpr std::u8string_view kKeyButtons = u8" 設定 放棄 恢復預設值 ";  // swd32.exe 0x004A72FC
constexpr std::u8string_view kPressKey = u8"請按一個鍵";                // swd32.exe 0x004A72F0

constexpr std::u8string_view kAutomatic = u8"自動";
constexpr int kTabsBoxX = 0xD0;
constexpr int kTabsBoxY = 0x36;
constexpr int kTabsBoxWidth = 0x13C;
constexpr int kTabsBoxHeight = 0x1E;
constexpr int kTabsBoxRed = 0x10;
constexpr int kTabsBoxGreen = 0x10;
constexpr int kTabsBoxBlue = 0x6C;
constexpr int kTabsFrameLeft = 0xD8;
constexpr int kTabsFrameTop = 0x3E;
constexpr int kTabsFrameRight = 0x204;
constexpr int kTabsFrameBottom = 0x50;
constexpr int kTabX = 0xE0;
constexpr int kTabY = 0x3E;
constexpr int kTabStep = 0x3C;
constexpr int kRaised = -1;  // the current tab is drawn a pixel up and left
constexpr int kMessageX = 0xDC;
constexpr int kMessageY = 0x68;
constexpr int kMessageWidth = 0x84;
constexpr int kMessageHeight = 0x16;
constexpr int kListBoxX = 0xD4;
constexpr int kListBoxY = 0x74;
constexpr int kListBoxWidth = 0x190;
constexpr int kNotesBoxHeight = 0x15E;
constexpr int kSettingsBoxHeight = 0xF8;
constexpr int kDisplayRowHeight = 0x20;  // a row of the rebuild's, which grows the settings box
constexpr int kAddedRows = 3;            // the launcher switch, the display setup and the battle setup
// A setup's box: its rows and this much more (the frame this much below its rows).
constexpr int kSetupBoxPad = 0x18;
constexpr int kSetupFramePad = 0x10;
constexpr int kListFrameLeft = 0xD8;
constexpr int kListFrameTop = 0x78;
constexpr int kListFrameRight = 0x25C;
constexpr int kNotesFrameBottom = 0x1CA;
constexpr int kSettingsFrameBottom = 0x168;
constexpr int kNotesBarX = 0x264;
constexpr int kNotesBarY = 0x84;
constexpr int kNotesBarHeight = 0x139;
constexpr int kNoteX = 0xF0;
constexpr int kNotesTop = 0x84;
constexpr int kNoteHeight = 0x41;
constexpr int kVolumeLabelX = 0x108;
constexpr int kLabelX = 0xDC;
constexpr std::array<int, 10> kRowY = {0x82, 0xA2, 0xC2, 0xE2, 0x102, 0x122, 0x142, 0x162, 0x182, 0x1A2};
constexpr int kVersionX = 0x20C;
constexpr int kVersionY = 0x159;
constexpr int kBarStepsLeft = 0x13C;
constexpr int kBarStepsRight = 0x1EC;
constexpr int kTextStepsRight = 0x17C;
constexpr int kLineX = 0x1A4;
constexpr int kSampleX = 0x1DA;
constexpr int kHighlightX = 0xD3;
constexpr int kHighlightTop = 0x7E;
constexpr int kHighlightWidth = 0x18E;
constexpr int kHighlightHeight = 0x20;
// The setup rows take clicks up to the end of the highlight.
constexpr u32 kSetupRight = kHighlightX + kHighlightWidth;
constexpr int kQuitBoxX = 0x1DC;
constexpr int kQuitBoxY = 0x60;
constexpr int kQuitBoxWidth = 0x6C;
constexpr int kQuitBoxHeight = 0x40;
constexpr int kQuitFrameLeft = 0x1E0;
constexpr int kQuitFrameTop = 0x64;
constexpr int kQuitFrameRight = 0x244;
constexpr int kQuitFrameBottom = 0x9A;
constexpr int kQuitTextX = 0x1E4;
constexpr int kEndTextY = 0x68;
constexpr int kRestartTextY = 0x82;
constexpr int kQuitHighlightTop = 0x66;
constexpr int kConfirmBoxX = 0x114;
constexpr int kConfirmBoxY = 0xC4;
constexpr int kConfirmBoxWidth = 0x156;
constexpr int kConfirmBoxHeight = 0x38;
constexpr int kConfirmFrameLeft = 0x118;
constexpr int kConfirmFrameTop = 0xC8;
constexpr int kConfirmFrameRight = 0x266;
constexpr int kConfirmFrameBottom = 0xF8;
constexpr int kQuestionX = 0x11C;
constexpr int kQuestionY = 0xCA;
constexpr int kConfirmX = 0x1EE;
constexpr int kGiveUpX = 0x230;
constexpr int kChoicesY = 0xE4;
constexpr int kChoiceHighlightY = 0xE2;
constexpr int kChoiceHighlightHeight = 0x18;
constexpr int kKeysBoxX = 0xD8;
constexpr int kKeysBoxY = 0x78;
constexpr int kKeysBoxWidth = 0x20;
constexpr int kKeysBoxHeight = 0xF0;
constexpr int kKeyListX = 0xE0;
constexpr int kKeyListY = 0x68;
constexpr int kKeyListWidth = 0x184;
constexpr int kKeyListHeight = 0x140;
constexpr int kButtonsLeft = 0x184;
constexpr int kButtonsY = 0x1BE;
constexpr int kButtonsWidth = 0xC6;
constexpr int kButtonsHeight = 0x12;
constexpr int kKeyLabelX = 0xE8;
constexpr int kKeyNameX = 0x142;
constexpr int kKeyRowsY = 0x68;
constexpr int kPressKeyX = 0x1E4;
// The highlight of each button (x and width).
constexpr std::array<std::pair<int, int>, 3> kButtonHighlights = {{{0x189, 0x2C}, {0x1B6, 0x2C}, {0x1E3, 0x62}}};
constexpr int kKeyHighlightX = 0x139;
constexpr int kKeyHighlightWidth = 0xA2;
constexpr int kWaitHighlightWidth = 0x6C;
constexpr int kKeyHighlightUp = 1;

// Whether `value` is strictly between the edges of `range`.
bool Inside(u32 value, std::pair<u32, u32> range)
{
    return value < range.second && value > range.first;
}

// The name of DirectInput key `code` (swd32.exe 0x0049E470); the table ends at 0xDD.
std::u8string_view KeyName(i32 code)
{
    if (code < 0 || static_cast<std::size_t>(code) >= menu_text::kKeyNames.size())
    {
        return {};
    }

    return menu_text::kKeyNames[static_cast<std::size_t>(code)];
}

}  // namespace

std::vector<std::string> Menu::OnOffChoices()
{
    return {WinFormat(menu_text::kOn, {}), WinFormat(menu_text::kOff, {})};
}

std::vector<int> Menu::ChoiceLefts(const std::vector<std::string>& choices, const TextFont& font, int left)
{
    std::vector<int> lefts;
    int x = left;

    for (const std::string& choice : choices)
    {
        lefts.push_back(x);
        x += static_cast<int>(choice.size()) * font.Advance() / 2 + kChoiceGap;
    }

    lefts.push_back(x - kChoiceGap);
    return lefts;
}

// The rebuild's launcher switch (deviations.md): the launcher shown at the start or not, written at once.
void Menu::OptionsSetLauncher(bool shown)
{
    Game& owner = this->game;

    if (owner.config.showLauncher == shown)
    {
        return;
    }

    owner.config.showLauncher = shown;
    owner.config.StoreLauncher(shown);
    owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
}

// The rebuild's auto combo (deviations.md): the auto battle attacks with 連擊 when it can, or not, written at once.
void Menu::OptionsSetAutoCombo(bool on)
{
    Game& owner = this->game;

    if (owner.config.autoCombo == on)
    {
        return;
    }

    owner.config.autoCombo = on;
    owner.config.StoreAutoCombo(on);
    owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
}

// The choices of row `row` of `setup` (Big5), and the one in use in `chosen` (-1 for none).
std::vector<std::string> Menu::SetupChoices(Setup setup, i32 row, i32& chosen) const
{
    const Game& owner = this->game;

    const auto text = [](std::u8string_view words)
    {
        return WinFormat(words, {});
    };

    std::vector<std::string> choices;
    chosen = -1;

    if (setup == Setup::Battle)
    {
        if (row == Menu::AutoComboRow)
        {
            choices = OnOffChoices();
            chosen = owner.config.autoCombo ? 0 : 1;
        }

        return choices;
    }

    switch (row)
    {
        case Menu::SmoothRow:
        case Menu::VSyncRow:
        case Menu::WideMapRow:
        case Menu::ItemHintsRow:
        {
            const bool on = row == Menu::SmoothRow    ? owner.smoothMotion
                            : row == Menu::VSyncRow   ? owner.vsync
                            : row == Menu::WideMapRow ? owner.wideMap
                                                      : owner.itemHints;
            choices = OnOffChoices();
            chosen = on ? 0 : 1;
            break;
        }

        case Menu::FrameRateRow:
            for (std::size_t at = 0; at < kFrameRates.size(); ++at)
            {
                const auto rate = static_cast<i32>(kFrameRates[at]);
                choices.push_back(rate == 0 ? text(kAutomatic) : WinFormat("%d", {rate}));

                if (kFrameRates[at] == owner.frameRate)
                {
                    chosen = static_cast<i32>(at);
                }
            }

            break;

        case Menu::RenderScaleRow:
            choices.push_back(text(kAutomatic));

            for (int scale = 1; scale <= static_cast<int>(DisplaySettings::MaximumRenderScale); ++scale)
            {
                choices.push_back(WinFormat("%d", {static_cast<i32>(scale)}));
            }

            chosen = owner.renderScaleSetting == Game::AutoRenderScale ? 0 : owner.renderScaleSetting;
            break;

        default:
            break;
    }

    return choices;
}

// Choice `choice` of row `row` of `setup` taken, put to use and written.
void Menu::SetupChoose(Setup setup, i32 row, i32 choice)
{
    Game& owner = this->game;

    if (setup == Setup::Battle)
    {
        if (row == Menu::AutoComboRow)
        {
            this->OptionsSetAutoCombo(choice == 0);
        }

        return;
    }

    switch (row)
    {
        case Menu::SmoothRow:
            owner.smoothMotion = choice == 0;
            break;

        case Menu::VSyncRow:
            owner.vsync = choice == 0;
            break;

        case Menu::FrameRateRow:
            owner.frameRate = kFrameRates[static_cast<std::size_t>(choice)];
            break;

        case Menu::RenderScaleRow:
            owner.renderScaleSetting = choice == 0 ? Game::AutoRenderScale : choice;
            break;

        case Menu::WideMapRow:
            owner.wideMap = choice == 0;
            break;

        case Menu::ItemHintsRow:
            owner.itemHints = choice == 0;
            break;

        default:
            return;
    }

    owner.ApplyDisplay();
    owner.StoreDisplay();
    owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
}

// The choice of row `row` of `setup` moved right (`up`) or left, past the last back to the first when `wrap`.
void Menu::SetupStep(Setup setup, i32 row, bool up, bool wrap)
{
    i32 chosen = -1;
    const auto count = static_cast<i32>(this->SetupChoices(setup, row, chosen).size());

    if (count == 0)
    {
        return;
    }

    i32 next = chosen < 0 ? 0 : chosen + (up ? 1 : -1);

    if (next >= count)
    {
        next = wrap ? 0 : count - 1;
    }

    next = std::max(next, 0);

    if (next != chosen)
    {
        this->SetupChoose(setup, row, next);
    }
}

// swd32.exe 0x0044AF30: the system tab opened: the notes are the flags 0xE75..0xF9F set (their numbers from 1), the
// scroll bars cleared
void Menu::OptionsEnter()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    this->roleTab = Menu::NoTab;
    page.entry = 0;
    page.stage = OptionsPage::OnTabs;
    page.locked = 0;
    page.notes.clear();

    for (i32 flag = kFirstNoteFlag; flag < kNoteFlagsEnd; ++flag)
    {
        if (owner.state.GameFlag(flag))
        {
            page.notes.push_back(static_cast<u16>(flag - kNoteBase));
        }
    }

    page.noteCount = static_cast<i32>(page.notes.size());
    this->scrollBar = MenuScrollBar{};
    this->townBar = MenuScrollBar{};
    page.sampleDelay = 0;
    page.sampleLength = 0;
    page.arrows = 0;
    page.textSpeedShown = owner.config.textSpeed;
}

// swd32.exe 0x0044D010: the notes shown from the top one: up to five, to the end of the list
void Menu::CountNotes()
{
    OptionsPage& page = this->options;
    page.notesShown = 0;
    auto at = static_cast<std::size_t>(page.noteTop);

    while (at < page.notes.size() && page.notes[at] != 0)
    {
        if (page.notesShown >= kNotesPerPage)
        {
            break;
        }

        ++page.notesShown;
        ++at;
    }
}

// swd32.exe 0x0044D050: the place of note `index` in the list (kept, never read)
void Menu::FindNote(int index)
{
    this->options.noteAt = static_cast<std::size_t>(std::max(index, 0));
}

// swd32.exe 0x0044D070: note `index` (table 0x11 of maps.dat) wrapped in two lines at (x, y); one starting with '%'
// gets a mark before it
void Menu::DrawNote(int index, int x, int y)
{
    Game& owner = this->game;
    const std::vector<u8>& maps = owner.databases.mapsData;
    const std::size_t number = this->options.notes[static_cast<std::size_t>(index)];
    std::size_t at = MapsDword(maps, MapsTable(maps, MapsDataTable::Notes) + sizeof(u32) * number);
    const std::string_view all(reinterpret_cast<const char*>(maps.data()), maps.size());

    if (at < maps.size() && maps[at] == kNoteMark)
    {
        this->gauge.id = Scene::InterfaceAct;
        this->gauge.action = kNoteMarkAction;
        owner.actDrawer.Draw(this->gauge, x - kNoteMarkLeft, y);
        ++at;
    }

    owner.DrawWrappedText(at < all.size() ? all.substr(at) : std::string_view(), x, y, kNoteLines, kNoteWidth);
}

// swd32.exe 0x0044B070: the mouse on the system tab: the notes' scroll bar (while the left button repeats), a right
// click goes back (on the key wait it presses Backspace first), the key rows and buttons, the tabs, the quit choices,
// the quit rows and the steps of the settings (while the left button is down)
void Menu::OptionsFrame()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    Config& settings = owner.config;
    this->StoreChangedSettings();

    if (page.locked != 0)
    {
        return;
    }

    const bool repeating = owner.controls.Repeating(Button::MouseLeft);
    const auto x = static_cast<u32>(owner.state.pointerX);
    const auto y = static_cast<u32>(owner.state.pointerY);

    if (repeating && (page.stage == OptionsPage::Opened || page.stage == OptionsPage::Confirming) &&
        page.entry == OptionsPage::NotesEntry && page.noteCount > kNotesPerPage && x < kBarRight && x > kBarLeft)
    {
        const MenuScrollBar& bar = this->scrollBar;
        const auto at = static_cast<i32>(y);

        if (y < kUpArrowBottom && y > kUpArrowTop)
        {
            this->OptionsUp();
            return;
        }

        if (y < kDownArrowBottom && y > kDownArrowTop)
        {
            this->OptionsDown();
            return;
        }

        if (at < bar.thumbTop && at > bar.top)
        {
            this->OptionsPageUp();
            return;
        }

        if (at < bar.bottom && at > bar.thumbBottom)
        {
            this->OptionsPageDown();
            return;
        }
    }

    if ((this->clicks & Menu::RightClicks) != 0)
    {
        if (page.stage == OptionsPage::KeyWaiting)
        {
            owner.input.PressKey(kBackspace);
        }

        this->OptionsCancel();
        return;
    }

    if (page.stage == OptionsPage::CannotSave)
    {
        if ((this->clicks & Menu::AnyClicks) != 0)
        {
            this->OptionsSelect();
        }

        return;
    }

    if (page.stage == OptionsPage::Keys)
    {
        if (y < kKeyRowsBottom && y > kKeyRowsTop && x < kKeyRowsRight && x > kKeyRowsLeft)
        {
            if ((this->clicks & Menu::LeftClicks) != 0)
            {
                page.keyRow = static_cast<i32>((y - kKeyRowsTop) / kKeyRowHeight);
                this->OptionsSelect();
            }

            return;
        }

        for (std::size_t button = 0; button < kButtonAreas.size(); ++button)
        {
            if (Inside(x, kButtonAreas[button]) && y < kButtonsBottom && y > kButtonsTop)
            {
                page.keyRow = OptionsPage::ApplyButton + static_cast<i32>(button);

                if ((this->clicks & Menu::LeftClicks) != 0)
                {
                    this->OptionsSelect();
                }

                return;
            }
        }
    }

    if ((this->clicks & Menu::LeftClicks) != 0 && x < kTabsRight && x > kTabsLeft && y < kTabsBottom && y > kTabsTop)
    {
        page.stage = OptionsPage::OnTabs;
        page.entry = static_cast<i32>((x - kTabsLeft) / kTabWidth);
        this->OptionsSelect();
        owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
        return;
    }

    if (page.stage == OptionsPage::SetupStage)
    {
        const i32 backRow = Menu::SetupBackRow(page.setup);

        for (i32 row = 0; row <= backRow; ++row)
        {
            if (x > kStepsFrom && x < kSetupRight && Inside(y, kSettingsRows[static_cast<std::size_t>(row)]))
            {
                page.setupRow = row;

                if ((this->clicks & Menu::LeftClick) == 0)
                {
                    return;
                }

                if (row == backRow)
                {
                    this->OptionsSelect();
                    return;
                }

                // A click on a choice takes it.
                i32 chosen = -1;
                const std::vector<std::string> choices = this->SetupChoices(page.setup, row, chosen);
                const std::vector<int> lefts = ChoiceLefts(choices, owner.largeFont, kBarStepsLeft);

                for (std::size_t at = 0; at < choices.size(); ++at)
                {
                    const auto left = static_cast<u32>(lefts[at]);
                    const auto right = static_cast<u32>(lefts[at + 1]);

                    if (x >= left && x < right && static_cast<i32>(at) != chosen)
                    {
                        this->SetupChoose(page.setup, row, static_cast<i32>(at));
                    }
                }

                return;
            }
        }

        return;
    }

    if (page.stage != OptionsPage::Opened)
    {
        if (page.stage != OptionsPage::Confirming || page.entry < OptionsPage::SettingsEntry)
        {
            return;
        }

        if (x < kChoicesRight && x > kChoicesLeft && y < kChoicesBottom && y > kChoicesTop)
        {
            page.choice = static_cast<i32>((x - kChoicesLeft) / kChoiceWidth);

            if ((this->clicks & Menu::LeftClick) != 0)
            {
                this->OptionsSelect();
            }
        }

        return;
    }

    if (page.entry == OptionsPage::QuitEntry)
    {
        if (x < kQuitRight && x > kQuitLeft && y < kQuitBottom && y > kQuitTop)
        {
            page.entry = OptionsPage::QuitEntry;
            page.row = static_cast<i32>((y - kQuitTop) / kQuitRowHeight);

            if ((this->clicks & Menu::LeftClick) != 0)
            {
                this->OptionsSelect();
            }
        }

        return;
    }

    if (page.entry != OptionsPage::SettingsEntry)
    {
        return;
    }

    if (owner.controls.At(Button::MouseLeft).press == 0 || x >= kSettingsRight)
    {
        return;
    }

    // The rebuild's launcher switch (deviations.md): the choice under the pointer taken.
    if (x > kStepsFrom && Inside(y, kSettingsRows[Menu::LauncherRow]))
    {
        page.row = Menu::LauncherRow;
        const std::vector<int> lefts = ChoiceLefts(OnOffChoices(), owner.largeFont, kBarStepsLeft);

        for (std::size_t at = 0; at + 1 < lefts.size(); ++at)
        {
            if (x >= static_cast<u32>(lefts[at]) && x < static_cast<u32>(lefts[at + 1]))
            {
                this->OptionsSetLauncher(at == 0);
            }
        }

        return;
    }

    if (x > kStepsFrom)
    {
        int step = (static_cast<int>(x) - kStepsLeft) / Menu::StepWidth;
        const std::array<i32, 6> rows = {
            Menu::SoundRow,
            Menu::MusicRow,
            Menu::CacheRow,
            Menu::EffectsRow,
            Menu::TextSpeedRow,
            Menu::BattleSpeedRow
        };

        for (const i32 row : rows)
        {
            if (!Inside(y, kSettingsRows[static_cast<std::size_t>(row)]))
            {
                continue;
            }

            page.row = row;

            if (step < 0)
            {
                return;
            }

            switch (row)
            {
                case Menu::SoundRow:
                    step = std::min(step, Config::MaxVolume);
                    settings.soundVolume = step;
                    owner.audio.PlaySound(SoundEffects::MoveSound, step);
                    break;

                case Menu::MusicRow:
                    step = std::min(step, Config::MaxVolume);
                    settings.musicVolume = step;
                    owner.audio.SetMusicVolume(step);
                    break;

                case Menu::CacheRow:
                    settings.cacheSize = Menu::CacheStep * std::min(step, Menu::CacheSteps) + Menu::MinCache;
                    break;

                case Menu::EffectsRow:
                    owner.state.SetGameFlag(GameState::PlainScreen);

                    if (step != 0)
                    {
                        owner.state.ClearGameFlag(GameState::PlainScreen);
                    }

                    break;

                case Menu::TextSpeedRow:
                    step = std::min(step, Menu::SlowestText);
                    settings.textSpeed = Menu::SlowestText - step;
                    page.textSpeedShown = Menu::SlowestText - step;
                    break;

                default:
                    settings.battleSpeed = std::min(step, Config::MaxVolume);
                    break;
            }

            return;
        }
    }

    if (x > kKeysRowFrom && Inside(y, kSettingsRows[OptionsPage::KeysRow]))
    {
        page.row = OptionsPage::KeysRow;
        this->OptionsSelect();
    }
    else if (x > kKeysRowFrom && Inside(y, kSettingsRows[OptionsPage::DisplayRow]))
    {
        page.row = OptionsPage::DisplayRow;
        this->OptionsSelect();
    }
    else if (x > kKeysRowFrom && Inside(y, kSettingsRows[OptionsPage::BattleRow]))
    {
        page.row = OptionsPage::BattleRow;
        this->OptionsSelect();
    }
}

// swd32.exe 0x0044B560: on the tabs the next one; the next page of notes (the down arrow pressed for three frames);
// the next settings row (the key setup the last); the restart row; the "give up" choice; the next key row (past the
// buttons back to the first)
void Menu::OptionsDown()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (++page.entry > OptionsPage::QuitEntry)
            {
                page.entry = OptionsPage::QuitEntry;
                return;
            }

            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                page.noteTop += kNotesPerPage;

                if (page.noteTop < page.noteCount)
                {
                    this->FindNote(page.noteTop);
                    this->CountNotes();

                    if (page.noteRow > page.notesShown - 1)
                    {
                        page.noteRow = page.notesShown - 1;
                    }
                }
                else
                {
                    page.noteTop -= kNotesPerPage;
                    page.noteRow = page.notesShown - 1;
                }

                page.arrows |= Menu::ScrollDown;
                return;
            }

            if (page.entry == OptionsPage::SettingsEntry)
            {
                // The rebuild goes round to the first row (the original stops at the last; deviations.md).
                if (++page.row > OptionsPage::BattleRow)
                {
                    page.row = Menu::LauncherRow;
                }

                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
                return;
            }

            if (page.entry == OptionsPage::QuitEntry)
            {
                if (++page.row >= kQuitRows)
                {
                    page.row = OptionsPage::RestartRow;
                }

                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }

            return;

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && ++page.choice >= kQuitRows)
            {
                page.choice = 1;
            }

            return;

        case OptionsPage::Keys:
            if (++page.keyRow >= kKeyRows)
            {
                page.keyRow = 0;
            }

            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        case OptionsPage::SetupStage:
            if (++page.setupRow > Menu::SetupBackRow(page.setup))
            {
                page.setupRow = 0;
            }

            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        default:
            return;
    }
}

// swd32.exe 0x0044B6E0: on the tabs the one before; the page of notes before (the up arrow pressed for three
// frames); the row before; the "confirm" choice; the key row before (from the first to the last button)
void Menu::OptionsUp()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (--page.entry < 0)
            {
                page.entry = 0;
                return;
            }

            break;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                page.noteTop -= kNotesPerPage;

                if (page.noteTop >= 0)
                {
                    this->FindNote(page.noteTop);
                }
                else
                {
                    page.noteRow = 0;
                    page.noteTop = 0;
                    this->FindNote(0);
                }

                this->CountNotes();
                page.arrows |= Menu::ScrollUp;
                return;
            }

            if (page.entry != OptionsPage::SettingsEntry && page.entry != OptionsPage::QuitEntry)
            {
                return;
            }

            // The rebuild goes round from the first settings row to the last (the original stops; deviations.md).
            if (page.entry == OptionsPage::SettingsEntry && page.row == Menu::LauncherRow)
            {
                page.row = OptionsPage::BattleRow;
            }
            else if (--page.row <= 0)
            {
                page.row = 0;
            }

            break;

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && --page.choice < 0)
            {
                page.choice = 0;
            }

            return;

        case OptionsPage::Keys:
            if (--page.keyRow < 0)
            {
                page.keyRow = OptionsPage::DefaultsButton;
            }

            break;

        case OptionsPage::SetupStage:
            if (--page.setupRow < 0)
            {
                page.setupRow = Menu::SetupBackRow(page.setup);
            }

            break;

        default:
            return;
    }

    owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
}

// swd32.exe 0x0044B840: Page Down: the last tab; the next page of notes; the key setup row; on the quit box row 2
// (past the two rows); the "confirm" choice; the last key row
void Menu::OptionsPageDown()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (page.entry != OptionsPage::QuitEntry)
            {
                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }

            page.entry = OptionsPage::QuitEntry;
            return;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                this->OptionsDown();
            }
            else if (page.entry == OptionsPage::SettingsEntry)
            {
                page.row = OptionsPage::BattleRow;
                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }
            else if (page.entry == OptionsPage::QuitEntry)
            {
                // The original sets row 2 here, below the two rows of the box.
                page.row = kQuitRows;
                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }

            return;

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && --page.choice < 0)
            {
                page.choice = 0;
            }

            return;

        case OptionsPage::Keys:
            page.keyRow = kLastKeyRow;
            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        case OptionsPage::SetupStage:
            page.setupRow = Menu::SetupBackRow(page.setup);
            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        default:
            return;
    }
}

// swd32.exe 0x0044B930: Page Up: the first tab; the page of notes before; the first row; the "give up" choice; the
// first key row
void Menu::OptionsPageUp()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (page.entry != 0)
            {
                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }

            page.entry = 0;
            return;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                this->OptionsUp();
            }
            else if (page.entry == OptionsPage::SettingsEntry || page.entry == OptionsPage::QuitEntry)
            {
                page.row = 0;
                owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            }

            return;

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && ++page.choice >= kQuitRows)
            {
                page.choice = 1;
            }

            return;

        case OptionsPage::Keys:
            page.keyRow = 0;
            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        case OptionsPage::SetupStage:
            page.setupRow = 0;
            owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
            return;

        default:
            return;
    }
}

// swd32.exe 0x0044BA20: on the tabs the one before; the page of notes before; on the settings the row's value down
// (sound and music volume, cache size to 60 MB, effects off, text slower); the quit row before (no sound); the
// "confirm" choice; the key row before
void Menu::OptionsLeft()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    Config& settings = owner.config;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (--page.entry < 0)
            {
                page.entry = 0;
                return;
            }

            break;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                this->OptionsUp();
                return;
            }

            if (page.entry == OptionsPage::QuitEntry)
            {
                if (--page.row <= 0)
                {
                    page.row = 0;
                }

                return;
            }

            if (page.entry != OptionsPage::SettingsEntry)
            {
                return;
            }

            switch (page.row)
            {
                case Menu::LauncherRow:
                    this->OptionsSetLauncher(true);
                    return;

                case Menu::SoundRow:
                {
                    int volume = --settings.soundVolume;

                    if (settings.soundVolume <= 0)
                    {
                        volume = 0;
                        settings.soundVolume = 0;
                    }

                    owner.audio.PlaySound(SoundEffects::MoveSound, volume);
                    return;
                }

                case Menu::MusicRow:
                {
                    int volume = --settings.musicVolume;

                    if (settings.musicVolume <= 0)
                    {
                        volume = 0;
                        settings.musicVolume = 0;
                    }

                    owner.audio.SetMusicVolume(volume);
                    return;
                }

                case Menu::CacheRow:
                    settings.cacheSize -= Menu::CacheStep;

                    if (settings.cacheSize <= Menu::MinCache)
                    {
                        settings.cacheSize = Menu::MinCache;
                    }

                    return;

                case Menu::EffectsRow:
                    owner.state.SetGameFlag(GameState::PlainScreen);
                    return;

                case Menu::TextSpeedRow:
                {
                    int level = ++settings.textSpeed;

                    if (settings.textSpeed > Menu::SlowestText)
                    {
                        level = Menu::SlowestText;
                        settings.textSpeed = Menu::SlowestText;
                    }

                    page.textSpeedShown = level;
                    return;
                }

                case Menu::BattleSpeedRow:
                    if (--settings.battleSpeed < 0)
                    {
                        settings.battleSpeed = 0;
                    }

                    return;

                default:
                    return;
            }

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && --page.choice < 0)
            {
                page.choice = 0;
            }

            return;

        case OptionsPage::Keys:
            if (--page.keyRow < 0)
            {
                page.keyRow = OptionsPage::DefaultsButton;
            }

            break;

        case OptionsPage::SetupStage:
            this->SetupStep(page.setup, page.setupRow, false, false);
            return;

        default:
            return;
    }

    owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
}

// swd32.exe 0x0044BBD0: on the tabs the next one; the next page of notes; on the settings the row's value up (sound
// and music volume to 11, cache size to 140 MB, effects on, text faster); the restart row (no sound); the "give up"
// choice; the next key row
void Menu::OptionsRight()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    Config& settings = owner.config;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            if (++page.entry > OptionsPage::QuitEntry)
            {
                page.entry = OptionsPage::QuitEntry;
                return;
            }

            break;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::NotesEntry)
            {
                this->OptionsDown();
                return;
            }

            if (page.entry == OptionsPage::QuitEntry)
            {
                if (++page.row >= kQuitRows)
                {
                    page.row = OptionsPage::RestartRow;
                }

                return;
            }

            if (page.entry != OptionsPage::SettingsEntry)
            {
                return;
            }

            switch (page.row)
            {
                case Menu::LauncherRow:
                    this->OptionsSetLauncher(false);
                    return;

                case Menu::SoundRow:
                {
                    int volume = ++settings.soundVolume;

                    if (settings.soundVolume > Config::MaxVolume)
                    {
                        volume = Config::MaxVolume;
                        settings.soundVolume = Config::MaxVolume;
                    }

                    owner.audio.PlaySound(SoundEffects::MoveSound, volume);
                    return;
                }

                case Menu::MusicRow:
                {
                    int volume = ++settings.musicVolume;

                    if (settings.musicVolume > Config::MaxVolume)
                    {
                        volume = Config::MaxVolume;
                        settings.musicVolume = Config::MaxVolume;
                    }

                    owner.audio.SetMusicVolume(volume);
                    return;
                }

                case Menu::CacheRow:
                    settings.cacheSize += Menu::CacheStep;

                    if (settings.cacheSize >= Menu::MaxCache)
                    {
                        settings.cacheSize = Menu::MaxCache;
                    }

                    return;

                case Menu::EffectsRow:
                    owner.state.ClearGameFlag(GameState::PlainScreen);
                    return;

                case Menu::TextSpeedRow:
                    if (--settings.textSpeed < 0)
                    {
                        settings.textSpeed = 0;
                    }

                    page.textSpeedShown = settings.textSpeed;
                    return;

                case Menu::BattleSpeedRow:
                    if (++settings.battleSpeed > Config::MaxVolume)
                    {
                        settings.battleSpeed = Config::MaxVolume;
                    }

                    return;

                default:
                    return;
            }

        case OptionsPage::Confirming:
            if (page.entry == OptionsPage::QuitEntry && ++page.choice >= kQuitRows)
            {
                page.choice = 1;
            }

            return;

        case OptionsPage::Keys:
            if (++page.keyRow >= kKeyRows)
            {
                page.keyRow = 0;
            }

            break;

        case OptionsPage::SetupStage:
            this->SetupStep(page.setup, page.setupRow, true, false);
            return;

        default:
            return;
    }

    owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
}

// swd32.exe 0x0044BDA0: Enter: a tab opens (saving is refused while the timer event runs, on a map with an exit warp
// and on map 0x16; saving and loading open the save slots); the key setup opens on a copy of the keys; a quit row
// asks for confirmation (none after a save); confirming fades the music and starts the quit fade; on the key setup
// the buttons apply (and write) the keys, give up, or restore the defaults, a key row waits for a key
void Menu::OptionsSelect()
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    Config& settings = owner.config;

    if (page.locked != 0)
    {
        return;
    }

    auto startQuit = [this, &page](i32 kind)
    {
        ++page.stage;
        page.quitKind = kind;
        page.choice = 0;

        if ((this->flags & Menu::GameSavedFlag) != 0)
        {
            page.locked = 1;
            page.choice = kQuitFadeFrom;
        }
    };

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            page.row = 0;
            ++page.stage;

            if (page.entry == OptionsPage::SaveEntry)
            {
                if (owner.state.GameFlag(GameState::TimerEvent) || this->FindExitWarp(owner.currentMap) != 0 ||
                    owner.currentMap == Field::DemonRefiningPot)
                {
                    page.stage = OptionsPage::CannotSave;
                    owner.audio.PlaySound(SoundEffects::ChosenSound, settings.soundVolume);
                    return;
                }

                owner.slotsLoad = 0;
                owner.menuMode = Menu::KeySaveMode;
                owner.saveScreenPage = 1;
                owner.storyState = Game::SaveSlotsState;
                owner.ResetSaveSlots();
                --page.stage;
                return;
            }

            if (page.entry == OptionsPage::LoadEntry)
            {
                owner.menuMode = Menu::KeyLoadMode;
                owner.slotsLoad = 1;
                owner.saveScreenPage = 1;
                owner.storyState = Game::SaveSlotsState;
                owner.ResetSaveSlots();
                --page.stage;
                return;
            }

            if (page.entry == OptionsPage::NotesEntry)
            {
                page.notesShown = 0;
                page.noteRow = 0;
                page.noteTop = 0;
                this->CountNotes();
            }

            return;

        case OptionsPage::Opened:
            if (page.entry == OptionsPage::SettingsEntry)
            {
                if (page.row == Menu::LauncherRow)
                {
                    this->OptionsSetLauncher(!settings.showLauncher);
                }
                else if (page.row == OptionsPage::KeysRow)
                {
                    page.keyRow = 0;
                    page.stage = OptionsPage::Keys;
                    page.keys = settings.keys;
                    owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
                }
                else if (page.row == OptionsPage::DisplayRow || page.row == OptionsPage::BattleRow)
                {
                    page.setup = page.row == OptionsPage::BattleRow ? Setup::Battle : Setup::Display;
                    page.setupRow = 0;
                    page.stage = OptionsPage::SetupStage;
                    owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
                }

                return;
            }

            if (page.entry == OptionsPage::QuitEntry)
            {
                if (page.row == OptionsPage::EndRow)
                {
                    startQuit(OptionsPage::EndGame);
                }
                else if (page.row == OptionsPage::RestartRow)
                {
                    startQuit(OptionsPage::Restart);
                }
            }

            return;

        case OptionsPage::Confirming:
            if (page.entry != OptionsPage::QuitEntry)
            {
                return;
            }

            if (page.choice != 0)
            {
                page.stage = OptionsPage::Opened;
                return;
            }

            page.locked = 1;
            page.choice = kQuitFadeFrom;
            owner.audio.SetMusicFade(AudioManager::FadeOverLength, kQuitMusicFade);
            owner.audio.UpdateMusicFade();
            owner.scene.musicTunes = {};
            return;

        case OptionsPage::Keys:
            if (page.keyRow == OptionsPage::ApplyButton)
            {
                settings.keys = page.keys;
                settings.SaveKeys();
            }
            else if (page.keyRow == OptionsPage::DefaultsButton)
            {
                settings.keys = {};
                settings.SetDefaultKeys();
                page.keys = settings.keys;
                owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
                return;
            }
            else if (page.keyRow != OptionsPage::DiscardButton)
            {
                owner.audio.PlaySound(kKeyRowSound, settings.soundVolume);
                page.stage = OptionsPage::KeyChosen;
                return;
            }

            page.stage = OptionsPage::Opened;
            owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
            return;

        case OptionsPage::KeyChosen:
            page.stage = OptionsPage::KeyWaiting;
            owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
            return;

        case OptionsPage::SetupStage:
            if (page.setupRow == Menu::SetupBackRow(page.setup))
            {
                page.stage = OptionsPage::Opened;
                owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
                return;
            }

            this->SetupStep(page.setup, page.setupRow, true, true);
            return;

        case OptionsPage::CannotSave:
            page.stage = OptionsPage::OnTabs;
            return;

        default:
            return;
    }
}

// swd32.exe 0x0044C0E0: Escape: from the tabs the menu goes back a page; an opened tab or the confirmation closes;
// on the key setup the "give up" button; the refusal to save closes
void Menu::OptionsCancel()
{
    OptionsPage& page = this->options;

    if (page.locked != 0)
    {
        return;
    }

    switch (page.stage)
    {
        case OptionsPage::OnTabs:
            --this->code;
            this->OptionsLeave();
            this->SetPage(this->code);
            return;

        case OptionsPage::Opened:
        case OptionsPage::Confirming:
            --page.stage;
            return;

        case OptionsPage::Keys:
            page.keyRow = OptionsPage::DiscardButton;
            return;

        case OptionsPage::CannotSave:
            page.stage = OptionsPage::OnTabs;
            return;

        case OptionsPage::SetupStage:
            page.stage = OptionsPage::Opened;
            return;

        default:
            return;
    }
}

// The settings of the system tab (part of 0x0044C160): the labels, a bar of steps for each (the cache line, the
// effects line, the speed with its sample typing out), the version and the row highlight.
void Menu::OptionsDrawSettings(Pixel color)
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    OptionsPage& page = this->options;
    Config& settings = owner.config;
    ActState& panel = owner.battleMessages.panelAct;
    TextFont& large = owner.largeFont;
    TextFont& medium = owner.mediumFont;
    this->gauge.id = Scene::InterfaceAct;
    this->gauge.action = Menu::StepOff;
    FillBox(
        painter,
        kListBoxX,
        kListBoxY,
        kListBoxWidth,
        kSettingsBoxHeight + kAddedRows * kDisplayRowHeight,
        0,
        0,
        0,
        FillMode::Quarter
    );
    DrawWindowFrame(
        painter,
        owner.archive,
        panel.frame,
        kListFrameLeft,
        kListFrameTop,
        kListFrameRight,
        kSettingsFrameBottom + kAddedRows * kDisplayRowHeight,
        0,
        Menu::FrameBorder
    );
    // The rebuild's launcher switch (deviations.md): its choices, the one in use bright.
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[Menu::LauncherRow],
        Menu::LauncherSetup,
        color,
        TextFont::BoldShadow
    );
    Pixel unchosen = color;
    painter.TintPixels(std::span<u16>(&unchosen, 1), Menu::UnchosenTint, Menu::UnchosenTint, Menu::UnchosenTint);
    const std::vector<std::string> launcher = OnOffChoices();
    const std::vector<int> launcherLefts = ChoiceLefts(launcher, large, kBarStepsLeft);
    const std::size_t launcherChosen = settings.showLauncher ? 0 : 1;

    for (std::size_t at = 0; at < launcher.size(); ++at)
    {
        large.DrawText(
            owner.drawSurface,
            launcherLefts[at],
            kRowY[Menu::LauncherRow],
            launcher[at],
            at == launcherChosen ? color : unchosen,
            TextFont::BoldShadow
        );
    }

    large.DrawText(
        owner.drawSurface,
        kVolumeLabelX,
        kRowY[Menu::SoundRow],
        menu_text::kSoundVolume,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kVolumeLabelX,
        kRowY[Menu::MusicRow],
        menu_text::kMusicVolume,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[Menu::CacheRow],
        menu_text::kCacheSize,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[Menu::EffectsRow],
        menu_text::kMapEffects,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[Menu::TextSpeedRow],
        menu_text::kTextSpeed,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[Menu::BattleSpeedRow],
        menu_text::kBattleSpeed,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(owner.drawSurface, kLabelX, kRowY[OptionsPage::KeysRow], kKeySetup, color, TextFont::BoldShadow);
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[OptionsPage::DisplayRow],
        Menu::DisplaySetup,
        color,
        TextFont::BoldShadow
    );
    large.DrawText(
        owner.drawSurface,
        kLabelX,
        kRowY[OptionsPage::BattleRow],
        Menu::BattleSetup,
        color,
        TextFont::BoldShadow
    );
    medium.DrawText(
        owner.drawSurface,
        kVersionX,
        kVersionY + kAddedRows * kDisplayRowHeight,
        kVersion,
        color,
        TextFont::BoldShadow
    );

    auto bar = [this, &owner](int y, i32 value)
    {
        int step = 0;

        for (int x = kBarStepsLeft; x <= kBarStepsRight; x += Menu::StepWidth)
        {
            this->gauge.action = step > value ? Menu::StepOff : Menu::StepOn;
            owner.actDrawer.Draw(this->gauge, x, y);
            ++step;
        }
    };

    bar(kRowY[Menu::SoundRow], settings.soundVolume);
    bar(kRowY[Menu::MusicRow], settings.musicVolume);
    int size = Menu::MinCache;

    for (int x = kBarStepsLeft; x < kBarStepsLeft + (Menu::CacheSteps + 1) * Menu::StepWidth; x += Menu::StepWidth)
    {
        this->gauge.action = Menu::StepOff;

        if (size == settings.cacheSize)
        {
            this->gauge.action = Menu::StepOn;
            const std::string line = WinFormat(
                menu_text::kCacheLine,
                {static_cast<i32>(
                     static_cast<u8>(settings.installDirectory.empty() ? 0 : settings.installDirectory[0])
                 ),
                 settings.cacheSize}
            );
            medium.DrawText(
                owner.drawSurface,
                kLineX,
                kRowY[Menu::CacheRow] + Menu::LineDrop,
                line,
                color,
                TextFont::BoldShadow
            );
        }

        owner.actDrawer.Draw(this->gauge, x, kRowY[Menu::CacheRow]);
        size = static_cast<u16>(size + Menu::CacheStep);
    }

    const int effectsOff = owner.state.GameFlag(GameState::PlainScreen) ? 1 : 0;

    for (int step = 0, x = kBarStepsLeft; x < kBarStepsLeft + 2 * Menu::StepWidth; x += Menu::StepWidth, ++step)
    {
        this->gauge.action = step == effectsOff ? Menu::StepOff : Menu::StepOn;
        owner.actDrawer.Draw(this->gauge, x, kRowY[Menu::EffectsRow]);
    }

    const std::string effects =
        WinFormat(menu_text::kEffectsLine, {effectsOff != 0 ? menu_text::kOff : menu_text::kOn});
    medium.DrawText(
        owner.drawSurface,
        kLineX,
        kRowY[Menu::EffectsRow] + Menu::LineDrop,
        effects,
        color,
        TextFont::BoldShadow
    );

    for (int step = 0, x = kTextStepsRight; x > kBarStepsLeft - Menu::StepWidth; x -= Menu::StepWidth, ++step)
    {
        this->gauge.action = step == settings.textSpeed ? Menu::StepOn : Menu::StepOff;
        owner.actDrawer.Draw(this->gauge, x, kRowY[Menu::TextSpeedRow]);
    }

    auto sampleColor = color;
    painter.TintPixels(std::span<u16>(&sampleColor, 1), kSampleTint, kSampleTint, kSampleTint);
    medium.DrawText(
        owner.drawSurface,
        kSampleX,
        kRowY[Menu::TextSpeedRow] + Menu::LineDrop,
        menu_text::kSample,
        sampleColor,
        TextFont::BoldShadow
    );
    const std::string speed =
        menu_text::SpeedSample(settings.textSpeed, static_cast<std::size_t>(std::max(page.sampleLength, 0)));

    if (--page.sampleDelay <= 0)
    {
        ++page.sampleLength;
        page.sampleDelay = Menu::SampleDelayFactor * page.textSpeedShown + 1;
    }

    medium.DrawText(
        owner.drawSurface,
        kLineX,
        kRowY[Menu::TextSpeedRow] + Menu::LineDrop,
        speed,
        color,
        TextFont::BoldShadow
    );

    if (menu_text::SampleEnds(static_cast<std::size_t>(std::max(page.sampleLength, 0))))
    {
        page.sampleLength = 0;
    }

    bar(kRowY[Menu::BattleSpeedRow], settings.battleSpeed);
    FillBox(
        painter,
        kHighlightX,
        kHighlightHeight * page.row + kHighlightTop,
        kHighlightWidth,
        kHighlightHeight,
        Menu::HighlightRed,
        Menu::HighlightGreen,
        0,
        FillMode::Gradient
    );
}

// The rebuild's setup of the system tab (deviations.md), in a box as high as its rows: the labels, the choices of each
// row (the one in use bright), and the row highlight.
void Menu::OptionsDrawSetup(Pixel color)
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    TextFont& large = owner.largeFont;
    const Setup setup = this->options.setup;
    const std::span<const std::u8string_view> labels = Menu::SetupLabels(setup);
    const int rowsHeight = kDisplayRowHeight * static_cast<int>(labels.size());
    FillBox(painter, kListBoxX, kListBoxY, kListBoxWidth, rowsHeight + kSetupBoxPad, 0, 0, 0, FillMode::Quarter);
    DrawWindowFrame(
        painter,
        owner.archive,
        owner.battleMessages.panelAct.frame,
        kListFrameLeft,
        kListFrameTop,
        kListFrameRight,
        kListFrameTop + rowsHeight + kSetupFramePad,
        0,
        Menu::FrameBorder
    );

    for (std::size_t row = 0; row < labels.size(); ++row)
    {
        large.DrawText(owner.drawSurface, kLabelX, kRowY[row], labels[row], color, TextFont::BoldShadow);
    }

    Pixel unchosen = color;
    painter.TintPixels(std::span<u16>(&unchosen, 1), Menu::UnchosenTint, Menu::UnchosenTint, Menu::UnchosenTint);

    for (i32 row = 0; row < Menu::SetupBackRow(setup); ++row)
    {
        const bool counts = Menu::SetupRowCounts(setup, row, owner.smoothMotion);
        i32 chosen = -1;
        const std::vector<std::string> choices = this->SetupChoices(setup, row, chosen);
        const std::vector<int> lefts = ChoiceLefts(choices, large, kBarStepsLeft);

        for (std::size_t at = 0; at < choices.size(); ++at)
        {
            const bool shown = counts && static_cast<i32>(at) == chosen;
            large.DrawText(
                owner.drawSurface,
                lefts[at],
                kRowY[static_cast<std::size_t>(row)],
                choices[at],
                shown ? color : unchosen,
                TextFont::BoldShadow
            );
        }
    }

    FillBox(
        painter,
        kHighlightX,
        kHighlightHeight * this->options.setupRow + kHighlightTop,
        kHighlightWidth,
        kHighlightHeight,
        Menu::HighlightRed,
        Menu::HighlightGreen,
        0,
        FillMode::Gradient
    );
}

// The key setup of the system tab (part of 0x0044C160): the sixteen key rows with the keys of the copy, the buttons,
// the highlight; while waiting for a key the first key down is taken: Backspace gives up (on a row holding a key),
// a key held from before is let go first, Enter counts only on the frame it went down, the same key gives up, the
// reserved keys are refused, a key of another row moves there (that row is emptied and chosen next)
void Menu::OptionsDrawKeys(Pixel color)
{
    Game& owner = this->game;
    OptionsPage& page = this->options;
    Config& settings = owner.config;
    TextFont& medium = owner.mediumFont;
    this->DrawBox(kKeysBoxX, kKeysBoxY, kKeysBoxWidth, kKeysBoxHeight, static_cast<int>(FillMode::Eighth), 0, 0, 0);
    this->DrawBox(kKeyListX, kKeyListY, kKeyListWidth, kKeyListHeight, static_cast<int>(FillMode::Eighth), 0, 0, 0);
    this->DrawBox(kButtonsLeft, kButtonsY, kButtonsWidth, kButtonsHeight, static_cast<int>(FillMode::Eighth), 0, 0, 0);
    medium.DrawText(owner.drawSurface, kButtonsLeft, kButtonsY, kKeyButtons, color, TextFont::BoldShadow);

    for (std::size_t row = 0; row < Menu::KeyRowSlots.size(); ++row)
    {
        const int y = kKeyRowsY + static_cast<int>(kKeyRowHeight) * static_cast<int>(row);
        medium.DrawText(owner.drawSurface, kKeyLabelX, y, menu_text::kKeyRows[row], color, TextFont::BoldShadow);
        i32 key = page.keys[Menu::KeyRowSlots[row]];

        if (key == kNoKey)
        {
            key = 0;
        }

        medium.DrawText(owner.drawSurface, kKeyNameX, y, KeyName(key), color, TextFont::BoldShadow);
    }

    if (page.keyRow >= OptionsPage::ApplyButton)
    {
        const auto& [x, width] = kButtonHighlights[static_cast<std::size_t>(page.keyRow - OptionsPage::ApplyButton)];
        FillBox(
            owner.painter,
            x,
            kButtonsY,
            width,
            static_cast<int>(kKeyRowHeight),
            Menu::HighlightRed,
            Menu::HighlightGreen,
            0,
            FillMode::Gradient
        );
    }
    else
    {
        const int y = static_cast<int>(kKeyRowHeight) * page.keyRow + kKeyRowsY;

        if (page.stage == OptionsPage::KeyWaiting)
        {
            medium.DrawText(owner.drawSurface, kPressKeyX, y, kPressKey, color, TextFont::BoldShadow);
        }

        const int left = page.stage == OptionsPage::KeyWaiting ? kKeyHighlightWidth : 0;
        const int width = page.stage == OptionsPage::KeyWaiting ? kWaitHighlightWidth : kKeyHighlightWidth;
        FillBox(
            owner.painter,
            left + kKeyHighlightX,
            y - kKeyHighlightUp,
            width,
            static_cast<int>(kKeyRowHeight),
            Menu::HighlightRed,
            Menu::HighlightGreen,
            0,
            FillMode::Gradient
        );
    }

    if (page.stage != OptionsPage::KeyWaiting)
    {
        if (page.stage == OptionsPage::KeyChosen)
        {
            page.stage = OptionsPage::KeyWaiting;
        }

        return;
    }

    i32 key = owner.input.FirstKeyDown();
    const std::size_t slot = Menu::KeyRowSlots[static_cast<std::size_t>(page.keyRow)];

    if (owner.input.IsKeyDown(kBackspace) != 0)
    {
        if (page.keys[slot] != kNoKey)
        {
            page.stage = OptionsPage::Keys;
            owner.audio.PlaySound(SoundEffects::ChosenSound, settings.soundVolume);
            return;
        }

        key = 0;
    }

    if (page.heldKey != 0)
    {
        page.heldKey = key;
        return;
    }

    if (key == settings.keys[static_cast<std::size_t>(Button::Enter)] &&
        owner.controls.At(Button::Enter).heldFrames != 1)
    {
        return;
    }

    if (key == page.keys[slot])
    {
        page.stage = OptionsPage::Keys;
        return;
    }

    if (key != 0)
    {
        if (std::find(kReservedKeys.begin(), kReservedKeys.end(), key) != kReservedKeys.end())
        {
            owner.audio.PlaySound(SoundEffects::RefusedSound, settings.soundVolume);
            owner.audio.PlaySound(SoundEffects::RefusedSound, settings.soundVolume);
        }
        else
        {
            std::size_t other = 0;

            while (other == static_cast<std::size_t>(page.keyRow) || page.keys[Menu::KeyRowSlots[other]] != key)
            {
                if (++other >= Menu::KeyRowSlots.size())
                {
                    break;
                }
            }

            if (other >= Menu::KeyRowSlots.size())
            {
                page.keys[slot] = key;
                page.stage = OptionsPage::Keys;
                owner.audio.PlaySound(SoundEffects::ChosenSound, settings.soundVolume);
            }
            else
            {
                page.keyRow = static_cast<i32>(other);
                const std::size_t otherSlot = Menu::KeyRowSlots[other];
                page.heldKey = key;
                page.swappedKey = page.keys[otherSlot];
                page.keys[otherSlot] = kNoKey;
                page.keys[slot] = key;
                owner.audio.PlaySound(kSwapSound, settings.soundVolume);
                return;
            }
        }
    }

    page.heldKey = key;
}

// swd32.exe 0x0044C160: the system tab: the five tabs (the current one raised and brighter), the refusal to save, the
// notes with their scroll bar, the settings, the quit box with its confirmation and the quit fade (the game ends, or
// the title opens), the key setup
void Menu::OptionsDraw()
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    OptionsPage& page = this->options;
    ActState& panel = owner.battleMessages.panelAct;
    const auto color = static_cast<Pixel>(painter.MakeColor(Menu::TextRed, Menu::TextGreen, Menu::TextBlue));
    owner.acts.Run(panel);
    FillBox(
        painter,
        kTabsBoxX,
        kTabsBoxY,
        kTabsBoxWidth,
        kTabsBoxHeight,
        kTabsBoxRed,
        kTabsBoxGreen,
        kTabsBoxBlue,
        FillMode::Quarter
    );
    DrawWindowFrame(
        painter,
        owner.archive,
        panel.frame,
        kTabsFrameLeft,
        kTabsFrameTop,
        kTabsFrameRight,
        kTabsFrameBottom,
        0,
        Menu::FrameBorder
    );
    Pixel tabColor = color;

    for (std::size_t tab = 0; tab < kTabLabels.size(); ++tab)
    {
        int raise = kRaised;
        tabColor = color;

        if (static_cast<i32>(tab) != page.entry)
        {
            painter.TintPixels(std::span<u16>(&tabColor, 1), kOtherTabTint, kOtherTabTint, kOtherTabTint);
            raise = 0;
        }

        owner.mediumFont.DrawText(
            owner.drawSurface,
            kTabStep * static_cast<int>(tab) + raise + kTabX,
            raise + kTabY,
            kTabLabels[tab],
            tabColor,
            TextFont::BoldShadow
        );
    }

    if (page.stage == OptionsPage::CannotSave)
    {
        this->DrawBox(
            kMessageX,
            kMessageY,
            kMessageWidth,
            kMessageHeight,
            static_cast<int>(FillMode::Quarter),
            0,
            0,
            0
        );
        // The original draws it in the colour of the last tab.
        owner.largeFont
            .DrawText(owner.drawSurface, kMessageX, kMessageY, kCannotSaveText, tabColor, TextFont::BoldShadow);
        return;
    }

    if (page.stage == OptionsPage::Opened || page.stage == OptionsPage::Confirming)
    {
        if (page.entry == OptionsPage::NotesEntry)
        {
            FillBox(painter, kListBoxX, kListBoxY, kListBoxWidth, kNotesBoxHeight, 0, 0, 0, FillMode::Quarter);
            DrawWindowFrame(
                painter,
                owner.archive,
                panel.frame,
                kListFrameLeft,
                kListFrameTop,
                kListFrameRight,
                kNotesFrameBottom,
                0,
                Menu::FrameBorder
            );

            if (page.noteCount > kNotesPerPage)
            {
                int arrows = 0;

                if ((page.arrows & Menu::ScrollUpMask) != 0)
                {
                    page.arrows = (page.arrows & ~Menu::ScrollUpMask) | ((page.arrows & Menu::ScrollUpMask) - 1);
                    arrows = Menu::UpArrowPressed;
                }

                if ((page.arrows & Menu::ScrollDownMask) != 0)
                {
                    page.arrows -= kDownArrowStep;
                    arrows |= Menu::DownArrowPressed;
                }

                const auto count = static_cast<double>(page.noteCount);
                const auto to = static_cast<float>(static_cast<double>(page.noteTop + page.notesShown) / count);
                const auto from = static_cast<float>(static_cast<double>(page.noteTop) / count);
                this->DrawScrollBar(kNotesBarX, kNotesBarY, kNotesBarHeight, arrows, from, to, this->scrollBar);
            }

            for (int shown = 0; shown < page.notesShown; ++shown)
            {
                this->DrawNote(shown + page.noteTop, kNoteX, kNotesTop + kNoteHeight * shown);
            }
        }

        if (page.entry == OptionsPage::SettingsEntry)
        {
            this->OptionsDrawSettings(color);
        }

        if (page.entry == OptionsPage::QuitEntry)
        {
            FillBox(painter, kQuitBoxX, kQuitBoxY, kQuitBoxWidth, kQuitBoxHeight, 0, 0, 0, FillMode::Quarter);
            DrawWindowFrame(
                painter,
                owner.archive,
                panel.frame,
                kQuitFrameLeft,
                kQuitFrameTop,
                kQuitFrameRight,
                kQuitFrameBottom,
                0,
                Menu::FrameBorder
            );
            owner.largeFont
                .DrawText(owner.drawSurface, kQuitTextX, kEndTextY, kEndGameText, color, TextFont::BoldShadow);
            owner.largeFont
                .DrawText(owner.drawSurface, kQuitTextX, kRestartTextY, kRestartText, color, TextFont::BoldShadow);
            FillBox(
                painter,
                kQuitBoxX,
                static_cast<int>(kQuitRowHeight) * page.row + kQuitHighlightTop,
                kQuitBoxWidth,
                static_cast<int>(kQuitRowHeight),
                Menu::HighlightRed,
                Menu::HighlightGreen,
                0,
                FillMode::Gradient
            );
        }

        if (page.stage == OptionsPage::Confirming)
        {
            if (page.entry != OptionsPage::QuitEntry)
            {
                return;
            }

            if ((this->flags & Menu::GameSavedFlag) == 0)
            {
                FillBox(
                    painter,
                    kConfirmBoxX,
                    kConfirmBoxY,
                    kConfirmBoxWidth,
                    kConfirmBoxHeight,
                    0,
                    0,
                    0,
                    FillMode::Quarter
                );
                DrawWindowFrame(
                    painter,
                    owner.archive,
                    panel.frame,
                    kConfirmFrameLeft,
                    kConfirmFrameTop,
                    kConfirmFrameRight,
                    kConfirmFrameBottom,
                    0,
                    Menu::FrameBorder
                );
                std::string question = Big5(kProgressLost);
                question += Big5(page.quitKind == OptionsPage::EndGame ? kEndQuestion : kRestartQuestion);
                owner.largeFont
                    .DrawText(owner.drawSurface, kQuestionX, kQuestionY, question, color, TextFont::BoldShadow);
                owner.largeFont
                    .DrawText(owner.drawSurface, kConfirmX, kChoicesY, kConfirm, color, TextFont::BoldShadow);
                owner.largeFont.DrawText(owner.drawSurface, kGiveUpX, kChoicesY, kGiveUp, color, TextFont::BoldShadow);
                FillBox(
                    painter,
                    static_cast<int>(kChoiceWidth) * page.choice + static_cast<int>(kChoicesLeft),
                    kChoiceHighlightY,
                    static_cast<int>(kChoiceWidth),
                    kChoiceHighlightHeight,
                    Menu::HighlightRed,
                    Menu::HighlightGreen,
                    0,
                    FillMode::Gradient
                );
            }

            if (page.choice >= kQuitFadeFrom)
            {
                // The rebuild's continuous motion: the fade ends by leaving the game, which is not painted again.
                this->KeepFrameFrom(false);
                this->tint = kQuitFadeFrom - page.choice++;

                if (page.choice >= kQuitFadeEnd)
                {
                    this->OptionsLeave();

                    if (page.quitKind == OptionsPage::EndGame)
                    {
                        owner.state.ClearFrameInterval();
                        owner.menuState = Game::NoMenu;
                        owner.inactive = 1;
                        owner.state.ClearGameFlag(GameState::Running);
                        owner.systemFlags |= Game::QuitRequested;
                        return;
                    }

                    if (page.quitKind == OptionsPage::Restart)
                    {
                        owner.menuState = Game::TitleMenu;
                        owner.storyState = 0;
                        owner.saveScreenPage = 0;
                        owner.slotsLoad = 0;
                    }
                }
            }
        }
    }

    if (page.stage == OptionsPage::Keys || page.stage == OptionsPage::KeyChosen ||
        page.stage == OptionsPage::KeyWaiting)
    {
        this->OptionsDrawKeys(color);
    }

    if (page.stage == OptionsPage::SetupStage)
    {
        this->OptionsDrawSetup(color);
    }
}

}  // namespace swd3
