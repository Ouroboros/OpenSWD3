#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "core/format.h"
#include "crt/msvc.h"
#include "draw/painter.h"
#include "font/text_font.h"
#include "game/game.h"
#include "menu/menu.h"
#include "menu/menu_text.h"
#include "platform/display.h"
#include "text/big5.h"
#include "text/text_input.h"
#include "ui/ui_draw.h"

namespace swd3
{

namespace
{

constexpr i32 kInGameFade = -0x78;
constexpr i32 kTitleFade = -6;
constexpr i32 kHiddenGlow = -0x10;
constexpr int kTitleMusic = 0xA;
constexpr int kNameBoxX = 300;
constexpr int kNameBoxY = 0xE6;
constexpr int kNameLength = 8;

constexpr u32 kEntryLeft = 0x6E;  // the entries are clicked between these x
constexpr u32 kEntryRight = 0x104;
constexpr int kEntryX = 0x7D;
constexpr i32 kChosenFade = 4;  // the chosen entry dims by this a frame down to kChosenGlow
constexpr i32 kChosenGlow = -0x20;
constexpr i32 kGlowRise = 2;  // the others brighten to kEntryGlow
constexpr i32 kEntryGlow = -0xC;
constexpr i32 kFadeInStep = 5;     // the screen fades in from black by this a frame
constexpr i32 kFadeOutEnd = 0x68;  // a chosen entry fades the screen out until this row
constexpr i32 kFadeOutStep = 8;
constexpr int kWithMap = 1;  // Game::StartStory: the first map is entered

// The settings rows (Menu::systemRow); a row is kRowHeight high from kRowsTop. The rebuild adds the launcher switch
// above the original six and the display and battle setups below them (deviations.md): the box grows two rows up and
// one down, the original rows a row higher than they were (from 0xF0).
constexpr i32 kDisplayRow = 7;
constexpr i32 kBattleRow = 8;
constexpr u32 kRowsTop = 0xB0;
constexpr u32 kRowHeight = 0x20;
constexpr u32 kBarsLeft = 0xA8;  // a click between these x sets a bar
constexpr u32 kBarsRight = 0x1C0;
constexpr int kStepsLeft = 0x100;  // the steps of a bar, Menu::StepWidth wide
constexpr int kStepShift = 4;
constexpr int kStepsRight = 0x1B0;
constexpr i32 kMusicFallback = Config::MaxVolume - 1;  // past the maximum the music volume falls back here
constexpr int kVolumeLabelX = 0xC4;
constexpr int kLabelX = 0x98;
constexpr int kLineX = 0x168;  // the cache, effects and speed lines
constexpr int kSampleX = 0x19E;
constexpr int kLabelRed = 0x15;
constexpr int kLabelGreen = 0xF;
constexpr int kLabelBlue = 8;
constexpr int kSampleRed = 0xF;
constexpr int kSampleGreen = 9;
constexpr int kSampleBlue = 2;
constexpr int kBoxX = 0x98;
constexpr int kBoxTop = 0xAC;  // four pixels above the first row
constexpr int kBoxWidth = 0x190;
constexpr int kSettingsRows = 9;  // the box is as high as its rows (the original's six: 0xC0)
constexpr int kHighlightX = 0x93;
constexpr int kHighlightWidth = 0x19A;
constexpr i32 kSpeeds = 5;

// The name entry.
constexpr u32 kConfirmLeft = 0x162;  // the confirm button
constexpr u32 kConfirmRight = 0x198;
constexpr u32 kConfirmTop = 0x101;
constexpr u32 kConfirmBottom = 0x112;
constexpr u32 kCoin = 2;
constexpr int kFirstRoleAct = 1;  // the faces of the two names
constexpr int kSecondRoleAct = 2;
constexpr i32 kFaceIdle = 0x46;
constexpr i32 kFaceSmile = 0x3A;
constexpr std::array<i32, 3> kFirstReplies = {0x1C, 0x4D, 0x1E};
constexpr std::array<i32, 3> kSecondReplies = {0x22, 0x39, 0xE};
constexpr i32 kReplyFrames = 0x28;
constexpr i32 kReplyEnd = 2;  // the face goes back to idle when this many frames are left
constexpr int kFaceX = 0xDC;
constexpr int kFaceY = 0xFE;
constexpr int kQuitFadeMode = 0x10;
constexpr int kQuitFadeLength = 0x19;

// In game (modes 1 and 2) the page fades over the saved screen.
constexpr i32 kGrayEnd = -0x5A;  // mode 1: darkened until here, plain, then darkened again from kRedarken
constexpr i32 kRedarken = -0xA;
constexpr i32 kRedarkenStep = 3;
constexpr i32 kInGameFrameAction = 0x44;
constexpr i32 kDarkenEvery = 3;  // mode 2 darkens the saved screen every third frame
constexpr int kDarkenTint = -1;

// Whether `y` is inside settings row `row`.
bool InRow(u32 y, i32 row)
{
    const u32 top = kRowsTop + kRowHeight * static_cast<u32>(row);
    return y < top + kRowHeight - 1 && y > top;
}

// The top of settings row `row`.
int RowY(i32 row)
{
    return static_cast<int>(kRowsTop + kRowHeight * static_cast<u32>(row));
}

}  // namespace

// swd32.exe 0x00448700: the entries hidden, fading in from -6 (in game, mode 1 and 2, the page fades over a copy of the
// screen; mode 3 goes straight to the name entry); the title music in mode 0 when no music plays
void Menu::SystemEnter()
{
    Game& owner = this->game;
    this->glow = {kHiddenGlow, kHiddenGlow, kHiddenGlow, kHiddenGlow};
    this->systemCursor = 0;
    this->systemRow = kTitleFade;
    this->systemState = 0;
    this->savedScreen.clear();

    if (this->mode == Menu::GameModeA || this->mode == Menu::GameModeB)
    {
        this->systemState = Menu::SystemInGame;
        this->systemRow = kInGameFade;
        this->savedScreen.assign(owner.drawSurface, owner.drawSurface + Display::Pixels);
    }

    if (this->mode == Menu::NameEntryMode)
    {
        this->systemState = Menu::SystemEntries;
        this->systemCursor = Menu::NewGameEntry;
        this->SystemSelect();
    }

    owner.unk4A9484 = 0;

    if (this->mode == Menu::TitleMode && owner.audio.IsMusicStopped())
    {
        owner.audio.StopMusic();
        owner.PlayMusic(owner.MusicPath(kTitleMusic));
        owner.audio.SetMusicVolume(owner.config.musicVolume);
    }

    this->sampleDelay = 0;
    this->sampleLength = 0;
    this->textSpeedShown = owner.config.textSpeed;
}

// swd32.exe 0x00448840: the mouse on the page: the confirm button and the right button of the name entry, the four
// entries (a click chooses), the bars of the settings (a right click or a click elsewhere leaves them)
void Menu::SystemFrame()
{
    Game& owner = this->game;
    const ButtonState& leftButton = owner.controls.At(Button::MouseLeft);
    const ButtonState& rightButton = owner.controls.At(Button::MouseRight);
    const auto x = static_cast<u32>(owner.state.pointerX);
    const auto y = static_cast<u32>(owner.state.pointerY);

    if (this->systemState == Menu::SystemSettings || this->systemState == Menu::SystemSetupSettings)
    {
        this->StoreChangedSettings();
    }

    if (this->systemState == Menu::SystemChosen)
    {
        if (this->systemRow >= Menu::SystemNameEntry)
        {
            if (leftButton.heldFrames == 1 && leftButton.press == 1 && y < kConfirmBottom && y > kConfirmTop &&
                x < kConfirmRight && x > kConfirmLeft)
            {
                this->systemClick = Menu::ClickConfirm;
            }
            else if (rightButton.heldFrames == 1 && rightButton.press == 1)
            {
                this->systemClick = Menu::ClickCancel;
            }
        }

        return;
    }

    if (this->systemState == Menu::SystemEntries)
    {
        constexpr std::array<std::pair<u32, u32>, 4> kRows = {
            {{0xD2, 0xE8}, {0x107, 0x11D}, {0x140, 0x156}, {0x179, 0x18F}}
        };

        for (std::size_t entry = 0; entry < kRows.size(); ++entry)
        {
            if (y < kRows[entry].second && y > kRows[entry].first && x < kEntryRight && x > kEntryLeft)
            {
                this->systemCursor = static_cast<i32>(entry);

                if ((this->clicks & Menu::LeftClicks) != 0)
                {
                    this->SystemSelect();
                }
            }
        }

        return;
    }

    if (this->systemState == Menu::SystemSetupSettings)
    {
        this->SetupSettingsMouse();
        return;
    }

    if (this->systemState != Menu::SystemSettings)
    {
        return;
    }

    // The rebuild's rows (deviations.md): the launcher switch takes the choice clicked, a click on a setup opens it.
    if (leftButton.press != 0 && x > kBarsLeft && x < static_cast<u32>(kBoxX + kBoxWidth))
    {
        if (InRow(y, Menu::LauncherRow))
        {
            this->systemRow = Menu::LauncherRow;
            const std::vector<int> lefts = Menu::ChoiceLefts(Menu::OnOffChoices(), owner.largeFont, kStepsLeft);

            for (std::size_t at = 0; at + 1 < lefts.size(); ++at)
            {
                if (x >= static_cast<u32>(lefts[at]) && x < static_cast<u32>(lefts[at + 1]))
                {
                    this->OptionsSetLauncher(at == 0);
                }
            }

            return;
        }

        for (const i32 row : {kDisplayRow, kBattleRow})
        {
            if (InRow(y, row))
            {
                this->systemRow = row;
                this->SystemSelect();
                return;
            }
        }
    }

    if (leftButton.press == 0 || x >= kBarsRight || x <= kBarsLeft)
    {
        if (rightButton.press != 0)
        {
            this->SystemCancel();
        }

        return;
    }

    u32 step = (x - kStepsLeft) >> kStepShift;
    const bool onBar = HighWord(step) == 0;
    Config& settings = owner.config;

    if (InRow(y, Menu::SoundRow))
    {
        this->systemRow = Menu::SoundRow;

        if (onBar)
        {
            settings.soundVolume = static_cast<i32>(std::min<u32>(step, Config::MaxVolume));
            owner.audio.PlaySound(SoundEffects::MoveSound, settings.soundVolume);
        }

        return;
    }

    if (InRow(y, Menu::MusicRow))
    {
        this->systemRow = Menu::MusicRow;

        if (onBar)
        {
            settings.musicVolume = static_cast<i32>(std::min<u32>(step, Config::MaxVolume));
            owner.audio.SetMusicVolume(settings.musicVolume);
        }

        return;
    }

    if (InRow(y, Menu::CacheRow))
    {
        this->systemRow = Menu::CacheRow;

        if (onBar)
        {
            settings.cacheSize = static_cast<i32>(
                Menu::CacheStep * static_cast<i32>(std::min<u32>(step, static_cast<u32>(Menu::CacheSteps))) +
                Menu::MinCache
            );
        }

        return;
    }

    if (InRow(y, Menu::EffectsRow))
    {
        this->systemRow = Menu::EffectsRow;

        if (onBar)
        {
            owner.state.SetGameFlag(GameState::PlainScreen);

            if (step != 0)
            {
                owner.state.ClearGameFlag(GameState::PlainScreen);
            }
        }

        return;
    }

    if (InRow(y, Menu::TextSpeedRow))
    {
        this->systemRow = Menu::TextSpeedRow;

        if (onBar)
        {
            step = std::min<u32>(step, Menu::SlowestText);
            settings.textSpeed = Menu::SlowestText - static_cast<i32>(step);
            this->textSpeedShown = Menu::SlowestText - static_cast<i32>(step);
        }

        return;
    }

    if (InRow(y, Menu::BattleSpeedRow))
    {
        this->systemRow = Menu::BattleSpeedRow;

        if (onBar)
        {
            settings.battleSpeed = static_cast<i32>(std::min<u32>(step, Config::MaxVolume));
        }

        return;
    }

    if (rightButton.press != 0)
    {
        this->SystemCancel();
    }
}

// swd32.exe 0x00448BB0: on the settings a step past the last row falls back to row 4 (the rebuild goes round to the
// first)
void Menu::SystemDown()
{
    if (this->systemState == Menu::SystemEntries)
    {
        if (++this->systemCursor > Menu::QuitEntry)
        {
            this->systemCursor = Menu::QuitEntry;
        }
    }
    else if (this->systemState == Menu::SystemSettings)
    {
        // The original falls back to the row before its last, so a held key swings between the last two; the rebuild
        // goes round to the first (deviations.md).
        if (++this->systemRow > kBattleRow)
        {
            this->systemRow = Menu::LauncherRow;
        }
    }
    else if (
        this->systemState == Menu::SystemSetupSettings && ++this->systemRow > Menu::SetupBackRow(this->systemSetup)
    )
    {
        this->systemRow = 0;
    }

    this->SettingsMoveSound();
}

// swd32.exe 0x00448C00 (on the settings the rebuild goes round from the first row to the last)
void Menu::SystemUp()
{
    if (this->systemState == Menu::SystemEntries)
    {
        if (--this->systemCursor < 0)
        {
            this->systemCursor = 0;
        }
    }
    else if (this->systemState == Menu::SystemSettings)
    {
        if (--this->systemRow < 0)
        {
            this->systemRow = kBattleRow;
        }
    }
    else if (this->systemState == Menu::SystemSetupSettings && --this->systemRow < 0)
    {
        this->systemRow = Menu::SetupBackRow(this->systemSetup);
    }

    this->SettingsMoveSound();
}

// The rebuild (deviations.md): moving on the settings sounds as on the settings of the system tab (the original's
// title page is silent).
void Menu::SettingsMoveSound()
{
    if (this->systemState == Menu::SystemSettings || this->systemState == Menu::SystemSetupSettings)
    {
        this->game.audio.PlaySound(SoundEffects::MoveSound, this->game.config.soundVolume);
    }
}

// swd32.exe 0x00448C40
void Menu::SystemLast()
{
    if (this->systemState == Menu::SystemEntries)
    {
        this->systemCursor = Menu::QuitEntry;
    }
    else if (this->systemState == Menu::SystemSettings)
    {
        this->systemRow = kBattleRow;
    }
    else if (this->systemState == Menu::SystemSetupSettings)
    {
        this->systemRow = Menu::SetupBackRow(this->systemSetup);
    }
}

// swd32.exe 0x00448C70
void Menu::SystemFirst()
{
    if (this->systemState == Menu::SystemEntries)
    {
        this->systemCursor = 0;
    }
    else if (this->systemState == Menu::SystemSettings || this->systemState == Menu::SystemSetupSettings)
    {
        this->systemRow = 0;
    }
}

// swd32.exe 0x00448CA0: on the settings: sound volume down (with sound 0x2E), music volume down, cache size down to
// 60 MB, effects off, text slower (up to 4), battle speed down
void Menu::SystemLeft()
{
    Game& owner = this->game;
    Config& settings = owner.config;

    if (this->systemState == Menu::SystemEntries)
    {
        if (--this->systemCursor < 0)
        {
            this->systemCursor = 0;
        }

        return;
    }

    if (this->systemState == Menu::SystemSetupSettings)
    {
        this->SetupStep(this->systemSetup, this->systemRow, false, false);
        return;
    }

    if (this->systemState != Menu::SystemSettings)
    {
        return;
    }

    switch (this->systemRow)
    {
        case Menu::LauncherRow:
            this->OptionsSetLauncher(true);
            break;

        case Menu::SoundRow:
        {
            int volume = --settings.soundVolume;

            if (settings.soundVolume <= 0)
            {
                volume = 0;
                settings.soundVolume = 0;
            }

            owner.audio.PlaySound(SoundEffects::MoveSound, volume);
            break;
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
            break;
        }

        case Menu::CacheRow:
            settings.cacheSize -= Menu::CacheStep;

            if (settings.cacheSize <= Menu::MinCache)
            {
                settings.cacheSize = Menu::MinCache;
            }

            break;

        case Menu::EffectsRow:
            owner.state.SetGameFlag(GameState::PlainScreen);
            break;

        case Menu::TextSpeedRow:
        {
            int level = ++settings.textSpeed;

            if (settings.textSpeed > Menu::SlowestText)
            {
                level = Menu::SlowestText;
                settings.textSpeed = Menu::SlowestText;
            }

            this->textSpeedShown = level;
            break;
        }

        case Menu::BattleSpeedRow:
            if (--settings.battleSpeed < 0)
            {
                settings.battleSpeed = 0;
            }

            break;

        default:
            break;
    }
}

// swd32.exe 0x00448DA0: on the settings: sound volume up to 11, music volume (past 11 it falls back to 10), cache size
// up to 140 MB, effects on, text faster (down to 0), battle speed up to 11
void Menu::SystemRight()
{
    Game& owner = this->game;
    Config& settings = owner.config;

    if (this->systemState == Menu::SystemEntries)
    {
        if (++this->systemCursor > Menu::QuitEntry)
        {
            this->systemCursor = Menu::QuitEntry;
        }

        return;
    }

    if (this->systemState == Menu::SystemSetupSettings)
    {
        this->SetupStep(this->systemSetup, this->systemRow, true, false);
        return;
    }

    if (this->systemState != Menu::SystemSettings)
    {
        return;
    }

    switch (this->systemRow)
    {
        case Menu::LauncherRow:
            this->OptionsSetLauncher(false);
            break;

        case Menu::SoundRow:
        {
            int volume = ++settings.soundVolume;

            if (settings.soundVolume > Config::MaxVolume)
            {
                volume = Config::MaxVolume;
                settings.soundVolume = Config::MaxVolume;
            }

            owner.audio.PlaySound(SoundEffects::MoveSound, volume);
            break;
        }

        case Menu::MusicRow:
        {
            int volume = ++settings.musicVolume;

            if (settings.musicVolume > Config::MaxVolume)
            {
                volume = kMusicFallback;
                settings.musicVolume = kMusicFallback;
            }

            owner.audio.SetMusicVolume(volume);
            break;
        }

        case Menu::CacheRow:
            settings.cacheSize += Menu::CacheStep;

            if (settings.cacheSize >= Menu::MaxCache)
            {
                settings.cacheSize = Menu::MaxCache;
            }

            break;

        case Menu::EffectsRow:
            owner.state.ClearGameFlag(GameState::PlainScreen);
            break;

        case Menu::TextSpeedRow:
        {
            int level = --settings.textSpeed;

            if (settings.textSpeed <= 0)
            {
                level = 0;
                settings.textSpeed = 0;
            }

            this->textSpeedShown = level;
            break;
        }

        case Menu::BattleSpeedRow:
            if (++settings.battleSpeed > Config::MaxVolume)
            {
                settings.battleSpeed = Config::MaxVolume;
            }

            break;

        default:
            break;
    }
}

// swd32.exe 0x00448EB0
void Menu::SystemEnd()
{
    if (this->systemState == Menu::SystemEntries)
    {
        if (++this->systemCursor > Menu::QuitEntry)
        {
            this->systemCursor = Menu::QuitEntry;
        }
    }
}

// swd32.exe 0x00448EE0: the chosen entry fades out; entry 1 first asks for the two names (flag 0x50 routes the
// keyboard to a name box), entry 2 opens the settings, entry 3 also fades the music out
// swd32.exe 0x00498310 (EH unwind: the new object freed (operator delete))
// swd32.exe 0x0049831B (EH handler of 0x00448EE0)
void Menu::SystemSelect()
{
    Game& owner = this->game;

    // The rebuild's rows (deviations.md): Enter switches the launcher, opens a setup; there it steps a row's choice
    // round, or goes back.
    if (this->systemState == Menu::SystemSettings && this->systemRow == Menu::LauncherRow)
    {
        this->OptionsSetLauncher(!owner.config.showLauncher);
        return;
    }

    if (this->systemState == Menu::SystemSettings && (this->systemRow == kDisplayRow || this->systemRow == kBattleRow))
    {
        this->systemSetup = this->systemRow == kDisplayRow ? Setup::Display : Setup::Battle;
        this->systemState = Menu::SystemSetupSettings;
        this->systemRow = 0;
        owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
        return;
    }

    if (this->systemState == Menu::SystemSetupSettings)
    {
        if (this->systemRow == Menu::SetupBackRow(this->systemSetup))
        {
            this->SystemCancel();
            return;
        }

        this->SetupStep(this->systemSetup, this->systemRow, true, true);
        return;
    }

    if (this->systemState != Menu::SystemEntries)
    {
        return;
    }

    this->systemRow = Menu::SystemFadeOut;
    this->systemState = Menu::SystemChosen;

    if (this->systemCursor == Menu::NewGameEntry)
    {
        this->systemRow = Menu::SystemNameEntry;
        owner.state.SetGameFlag(GameState::TextBox);
        this->face.id = kFirstRoleAct;
        this->face.action = kFaceIdle;
        this->face.direction = 0;
        this->nameReply = 0;
        this->enteredNames.assign(2 * Party::NameBytes, 0);
        ++this->systemRow;
        owner.textInput = std::make_unique<TextInput>(Party::RoleNames[0], kNameLength, kNameBoxX, kNameBoxY);
    }
    else if (this->systemCursor == Menu::SettingsEntry)
    {
        owner.acts.Run(owner.battleMessages.panelAct);
        this->systemState = Menu::SystemSettings;
        this->systemRow = Menu::LauncherRow;
        this->gauge.id = Scene::InterfaceAct;
        this->gauge.action = Menu::StepOff;
    }
    else if (this->systemCursor == Menu::QuitEntry)
    {
        owner.audio.SetMusicFade(kQuitFadeMode, kQuitFadeLength);
        owner.audio.PollMusicFade();
    }
}

// swd32.exe 0x00449050: Escape on the entries points at the last entry; on the settings it goes back and writes them
// (to [game], Env.dat in the original)
void Menu::SystemCancel()
{
    Game& owner = this->game;

    if (this->systemState == Menu::SystemEntries)
    {
        this->systemCursor = Menu::QuitEntry;
        return;
    }

    if (this->systemState == Menu::SystemSetupSettings)
    {
        this->systemState = Menu::SystemSettings;
        this->systemRow = this->systemSetup == Setup::Display ? kDisplayRow : kBattleRow;
        owner.audio.PlaySound(SoundEffects::MoveSound, owner.config.soundVolume);
        return;
    }

    if (this->systemState == Menu::SystemSettings)
    {
        this->systemState = Menu::SystemEntries;
        owner.config.Update(this->CurrentSettings());
        this->storedSettings.reset();
    }
}

// swd32.exe 0x004490C0: the page. The entries glow in over the background (the chosen one brighter) while the screen
// fades in from black; a chosen entry fades the screen out and acts (0: continue the newest save, 1: a new game after
// the names, 2: the settings, 3: quit). The name entry shows the box with the face's reply to a key; the settings
// show the six rows with their bars; in game the page fades over the saved screen and back.
// swd32.exe 0x00498330 (EH unwind: the new object freed (operator delete))
// swd32.exe 0x0049833B (EH handler of 0x004490C0)
void Menu::SystemDraw()
{
    Game& owner = this->game;
    Painter& painter = owner.painter;

    if (this->systemState <= Menu::SystemChosen)
    {
        owner.actDrawer.Draw(this->background, 0, 0);
        const auto chosen = static_cast<std::size_t>(this->systemCursor);
        this->glow[chosen] -= kChosenFade;

        if (this->glow[chosen] < kChosenGlow)
        {
            this->glow[chosen] = kChosenGlow;
        }

        for (i32& level : this->glow)
        {
            level += kGlowRise;

            if (level > kEntryGlow)
            {
                level = kEntryGlow;
            }
        }

        constexpr std::array<int, 4> kEntryY = {0xD2, 0x107, 0x140, 0x179};

        for (std::size_t entry = 0; entry < this->items.size(); ++entry)
        {
            owner.actDrawer.DrawGlow(this->items[entry], kEntryX, kEntryY[entry], this->glow[entry]);
        }

        if (this->systemRow < 0)
        {
            if (++this->systemRow >= 0)
            {
                this->systemRow = 0;
                this->systemState = Menu::SystemEntries;
                this->systemClick = 0;
                return;
            }

            const int level = kFadeInStep * this->systemRow;
            painter.TintPixels(std::span<u16>(owner.drawSurface, Display::Pixels), level, level, level);
        }
    }

    if (this->systemState == Menu::SystemChosen)
    {
        if (this->systemRow < Menu::SystemFadeOut)
        {
            if (!this->DrawNameEntry())
            {
                return;
            }
        }
        else if (++this->systemRow <= kFadeOutEnd)
        {
            const int level = kFadeOutStep * (Menu::SystemFadeOut - this->systemRow);
            painter.TintPixels(std::span<u16>(owner.drawSurface, Display::Pixels), level, level, level);
        }
        else
        {
            this->ActOnEntry();
            std::memset(owner.drawSurface, 0, Display::FrameBytes);
        }
    }

    if (this->systemState == Menu::SystemSettings)
    {
        this->DrawSettings();
    }
    else if (this->systemState == Menu::SystemSetupSettings)
    {
        this->DrawSetupSettings();
    }

    if (this->systemState != Menu::SystemInGame)
    {
        this->systemClick = 0;
        return;
    }

    i32 row = this->systemRow;

    if (this->mode == Menu::GameModeA && row == kInGameFade)
    {
        painter.GrayPixels(this->savedScreen);
    }

    if (this->mode == Menu::GameModeA)
    {
        if (row >= kInGameFade)
        {
            if (row < kGrayEnd)
            {
                this->tint = row - kGrayEnd;
            }
            else if (row < kRedarken)
            {
                this->tint = 0;
            }
            else if (row <= 0)
            {
                this->tint = kRedarkenStep * (kRedarken - row);
            }
        }

        this->gauge.id = Scene::InterfaceAct;
        this->gauge.action = kInGameFrameAction;
        owner.actDrawer.Draw(this->gauge, 0, 0);
    }
    else if (this->mode == Menu::GameModeB)
    {
        std::copy(this->savedScreen.begin(), this->savedScreen.end(), owner.drawSurface);

        if (row % kDarkenEvery == 0)
        {
            painter.TintPixels(this->savedScreen, kDarkenTint, kDarkenTint, kDarkenTint);
        }
    }

    this->systemRow = row + 1;

    if (row + 1 < 0)
    {
        this->systemClick = 0;
        return;
    }

    owner.menuState = Game::TitleMenu;
    owner.storyState = Game::StoryRunning;
    owner.saveScreenPage = 0;
    owner.slotsLoad = 0;
    owner.menuMode = Menu::NoSlotsMode;
    owner.scene.playerHold = 0;
    this->savedScreen.clear();
    std::memset(owner.drawSurface, 0, Display::FrameBytes);
}

// The name entry of the system page (part of 0x004490C0): a key makes the face reply (at random) for 40 frames; Enter
// or the confirm button keeps a name and asks for the next, Escape or the right button gives up. False once the step
// is done for the frame.
bool Menu::DrawNameEntry()
{
    Game& owner = this->game;
    const bool keyDown = owner.input.FirstKeyDown() != 0;

    if (keyDown)
    {
        if (this->nameReply == 0)
        {
            if (this->systemRow == Menu::SystemFirstName)
            {
                this->face.action = kFirstReplies[static_cast<std::size_t>(owner.random.Below(kFirstReplies.size()))];
            }
            else
            {
                this->face.action = kSecondReplies[static_cast<std::size_t>(owner.random.Below(kSecondReplies.size()))];
            }
        }

        this->nameReply = kReplyFrames;
    }
    else
    {
        if (this->nameReply > 0)
        {
            --this->nameReply;
        }

        if (this->nameReply == kReplyEnd)
        {
            if (this->systemRow == Menu::SystemFirstName && owner.random.Below(kCoin) == 0)
            {
                this->face.action = kFaceSmile;
            }
            else
            {
                this->face.action = kFaceIdle;
            }
        }
    }

    owner.DrawTextInput(*owner.textInput);
    owner.actDrawer.Draw(this->face, kFaceX, kFaceY);
    int result = owner.textInput->GetResult();

    if (result == 0 && this->systemClick != 0)
    {
        result = this->systemClick;
    }

    this->systemClick = 0;

    if (result == TextInput::Enter)
    {
        owner.party.names = Party::DefaultNames();
        const std::string name = owner.textInput->CopyText(Party::NameBytes);
        const auto at = Party::NameBytes * static_cast<std::size_t>(this->systemRow - Menu::SystemFirstName);
        std::copy_n(
            name.begin(),
            std::min<std::size_t>(name.size(), Party::NameBytes),
            this->enteredNames.begin() + static_cast<std::ptrdiff_t>(at)
        );
        owner.textInput.reset();

        if (++this->systemRow == Menu::SystemSecondName)
        {
            owner.textInput = std::make_unique<TextInput>(Party::RoleNames[1], kNameLength, kNameBoxX, kNameBoxY);
            this->face.id = kSecondRoleAct;
            this->face.action = kFaceIdle;
        }

        if (this->systemRow == Menu::SystemFadeOut)
        {
            std::copy_n(this->enteredNames.begin(), Party::NameBytes, owner.party.names[0].begin());
            std::copy_n(this->enteredNames.begin() + Party::NameBytes, Party::NameBytes, owner.party.names[1].begin());
            this->enteredNames.clear();
            owner.state.ClearGameFlag(GameState::TextBox);
        }

        return false;
    }

    if (result == TextInput::Escape)
    {
        this->enteredNames.clear();
        this->systemState = Menu::SystemEntries;
        owner.state.ClearGameFlag(GameState::TextBox);
        return false;
    }

    return true;
}

// What a faded out entry does (part of 0x004490C0).
void Menu::ActOnEntry()
{
    Game& owner = this->game;

    switch (this->systemCursor)
    {
        case Menu::ContinueEntry:
            owner.menuState = Game::NoMenu;
            owner.storyState = Game::SaveSlotsState;
            owner.saveScreenPage = 1;
            owner.slotsLoad = 1;
            owner.menuMode = Menu::TitleLoadMode;
            owner.ResetSaveSlots();
            // The rebuild (deviations.md): the load starts on the newest save, as the launcher's continue does.
            owner.saveSlots.FindNewest(owner.config.SaveDirectory(), owner.painter);
            break;

        case Menu::NewGameEntry:
            owner.playSeconds = 0;
            owner.playClockStart = crt::Time();
            this->systemState = Menu::SystemSettings;
            std::memset(owner.drawSurface, 0, Display::FrameBytes);
            owner.StartStory(kWithMap);
            owner.menuState = Game::NoMenu;
            owner.storyState = Game::StoryRunning;
            owner.saveScreenPage = 1;
            owner.slotsLoad = 1;
            owner.ResetSaveSlots();
            owner.party.ApplyNameCheats();
            owner.LoadFameFile();
            break;

        case Menu::SettingsEntry:
            this->systemState = Menu::SystemEntries;
            break;

        case Menu::QuitEntry:
            owner.systemFlags |= Game::QuitRequested;
            break;

        default:
            break;
    }
}

// The settings of the system page (part of 0x004490C0): the box, the six labels (with the rebuild's two around them),
// a bar of steps for each (the current value lit), the cache line, the effects line, the speed with its sample text
// typing out, and the row highlight.
void Menu::DrawSettings()
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    Config& settings = owner.config;
    auto color = static_cast<Pixel>(painter.MakeColor(kLabelRed, kLabelGreen, kLabelBlue));
    owner.actDrawer.Draw(this->background, 0, 0);
    this->DrawBox(
        kBoxX,
        kBoxTop,
        kBoxWidth,
        kSettingsRows * static_cast<int>(kRowHeight),
        static_cast<int>(FillMode::Eighth),
        0,
        0,
        0
    );
    this->gauge.id = Scene::InterfaceAct;
    this->gauge.action = Menu::StepOff;
    TextFont& large = owner.largeFont;
    TextFont& medium = owner.mediumFont;
    u16* pixels = painter.Target();
    // The rebuild's rows (deviations.md): the launcher switch with its choices (the one in use bright), the display
    // and battle setups.
    large.DrawText(pixels, kLabelX, RowY(Menu::LauncherRow), Menu::LauncherSetup, color, TextFont::BoldShadow);
    this->DrawSystemChoices(Menu::LauncherRow, Menu::OnOffChoices(), owner.config.showLauncher ? 0 : 1, true);
    large.DrawText(pixels, kLabelX, RowY(kDisplayRow), Menu::DisplaySetup, color, TextFont::BoldShadow);
    large.DrawText(pixels, kLabelX, RowY(kBattleRow), Menu::BattleSetup, color, TextFont::BoldShadow);
    large.DrawText(pixels, kVolumeLabelX, RowY(Menu::SoundRow), menu_text::kSoundVolume, color, TextFont::BoldShadow);
    large.DrawText(pixels, kVolumeLabelX, RowY(Menu::MusicRow), menu_text::kMusicVolume, color, TextFont::BoldShadow);
    large.DrawText(pixels, kLabelX, RowY(Menu::CacheRow), menu_text::kCacheSize, color, TextFont::BoldShadow);
    large.DrawText(pixels, kLabelX, RowY(Menu::EffectsRow), menu_text::kMapEffects, color, TextFont::BoldShadow);
    large.DrawText(pixels, kLabelX, RowY(Menu::TextSpeedRow), menu_text::kTextSpeed, color, TextFont::BoldShadow);
    large.DrawText(pixels, kLabelX, RowY(Menu::BattleSpeedRow), menu_text::kBattleSpeed, color, TextFont::BoldShadow);

    auto bar = [this, &owner](int y, auto lit)
    {
        int step = 0;

        for (int x = kStepsLeft; x <= kStepsRight; x += Menu::StepWidth)
        {
            this->gauge.action = lit(step) ? Menu::StepOn : Menu::StepOff;
            owner.actDrawer.Draw(this->gauge, x, y);
            ++step;
        }
    };

    bar(RowY(Menu::SoundRow),
        [&settings](int step)
        {
            return step <= settings.soundVolume;
        });

    bar(RowY(Menu::MusicRow),
        [&settings](int step)
        {
            return step <= settings.musicVolume;
        });

    int size = Menu::MinCache;

    for (int x = kStepsLeft; x < kStepsLeft + static_cast<int>(Menu::CacheSteps + 1) * Menu::StepWidth;
         x += Menu::StepWidth)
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
            color = static_cast<Pixel>(painter.MakeColor(kLabelRed, kLabelGreen, kLabelBlue));
            medium.DrawText(pixels, kLineX, RowY(Menu::CacheRow) + Menu::LineDrop, line, color, TextFont::BoldShadow);
        }

        owner.actDrawer.Draw(this->gauge, x, RowY(Menu::CacheRow));
        size += Menu::CacheStep;
    }

    const int effectsOff = owner.state.GameFlag(GameState::PlainScreen) ? 1 : 0;

    for (int step = 0, x = kStepsLeft; x < kStepsLeft + 2 * Menu::StepWidth; x += Menu::StepWidth, ++step)
    {
        this->gauge.action = step == effectsOff ? Menu::StepOff : Menu::StepOn;
        owner.actDrawer.Draw(this->gauge, x, RowY(Menu::EffectsRow));
    }

    const std::string effects =
        WinFormat(menu_text::kEffectsLine, {effectsOff != 0 ? menu_text::kOff : menu_text::kOn});
    medium.DrawText(pixels, kLineX, RowY(Menu::EffectsRow) + Menu::LineDrop, effects, color, TextFont::BoldShadow);

    for (int step = 0, x = kStepsLeft + Menu::SlowestText * Menu::StepWidth; step < kSpeeds;
         ++step, x -= Menu::StepWidth)
    {
        this->gauge.action = step == settings.textSpeed ? Menu::StepOn : Menu::StepOff;
        owner.actDrawer.Draw(this->gauge, x, RowY(Menu::TextSpeedRow));
    }

    const std::string speed =
        menu_text::SpeedSample(settings.textSpeed, static_cast<std::size_t>(std::max(this->sampleLength, 0)));
    const std::string sample = Big5(menu_text::kSample);
    medium.DrawText(
        pixels,
        kSampleX,
        RowY(Menu::TextSpeedRow) + Menu::LineDrop,
        sample,
        static_cast<Pixel>(painter.MakeColor(kSampleRed, kSampleGreen, kSampleBlue)),
        TextFont::BoldShadow
    );

    if (--this->sampleDelay <= 0)
    {
        ++this->sampleLength;
        this->sampleDelay = Menu::SampleDelayFactor * this->textSpeedShown + 1;
    }

    medium.DrawText(pixels, kLineX, RowY(Menu::TextSpeedRow) + Menu::LineDrop, speed, color, TextFont::BoldShadow);

    if (menu_text::SampleEnds(static_cast<std::size_t>(std::max(this->sampleLength, 0))))
    {
        this->sampleLength = 0;
    }

    bar(RowY(Menu::BattleSpeedRow),
        [&settings](int step)
        {
            return step <= settings.battleSpeed;
        });

    FillBox(
        painter,
        kHighlightX,
        static_cast<int>(kRowHeight) * this->systemRow + kBoxTop,
        kHighlightWidth,
        static_cast<int>(kRowHeight),
        Menu::HighlightRed,
        Menu::HighlightGreen,
        0,
        FillMode::Gradient
    );
}

// The rebuild's setups on the title page (deviations.md): the rows of the setup opened in the settings box, each with
// its choices (the one in use bright; a row without effect all dim), and the row highlight.
void Menu::DrawSetupSettings()
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    const auto color = static_cast<Pixel>(painter.MakeColor(kLabelRed, kLabelGreen, kLabelBlue));
    owner.actDrawer.Draw(this->background, 0, 0);
    const Setup setup = this->systemSetup;
    const std::span<const std::u8string_view> labels = Menu::SetupLabels(setup);
    const auto rows = static_cast<int>(labels.size());
    this->DrawBox(
        kBoxX,
        kBoxTop,
        kBoxWidth,
        rows * static_cast<int>(kRowHeight),
        static_cast<int>(FillMode::Eighth),
        0,
        0,
        0
    );

    for (i32 row = 0; row < rows; ++row)
    {
        owner.largeFont.DrawText(
            painter.Target(),
            kLabelX,
            RowY(row),
            labels[static_cast<std::size_t>(row)],
            color,
            TextFont::BoldShadow
        );

        if (row != Menu::SetupBackRow(setup))
        {
            i32 chosen = -1;
            const std::vector<std::string> choices = this->SetupChoices(setup, row, chosen);
            this->DrawSystemChoices(row, choices, chosen, Menu::SetupRowCounts(setup, row, owner.smoothMotion));
        }
    }

    FillBox(
        painter,
        kHighlightX,
        static_cast<int>(kRowHeight) * this->systemRow + kBoxTop,
        kHighlightWidth,
        static_cast<int>(kRowHeight),
        Menu::HighlightRed,
        Menu::HighlightGreen,
        0,
        FillMode::Gradient
    );
}

// The choices of a rebuild's row of the title page from the steps' left: `chosen` bright (unless the row has no
// effect, `counts` false), the others dim.
void Menu::DrawSystemChoices(i32 row, const std::vector<std::string>& choices, i32 chosen, bool counts)
{
    Game& owner = this->game;
    Painter& painter = owner.painter;
    const auto color = static_cast<Pixel>(painter.MakeColor(kLabelRed, kLabelGreen, kLabelBlue));
    Pixel unchosen = color;
    painter.TintPixels(std::span<u16>(&unchosen, 1), Menu::UnchosenTint, Menu::UnchosenTint, Menu::UnchosenTint);
    const std::vector<int> lefts = Menu::ChoiceLefts(choices, owner.largeFont, kStepsLeft);

    for (std::size_t at = 0; at < choices.size(); ++at)
    {
        const bool shown = counts && static_cast<i32>(at) == chosen;
        owner.largeFont.DrawText(
            painter.Target(),
            lefts[at],
            RowY(row),
            choices[at],
            shown ? color : unchosen,
            TextFont::BoldShadow
        );
    }
}

// The mouse on the title page's setups (deviations.md): a click on a row's choice takes it, on its last row goes back;
// a right click goes back.
void Menu::SetupSettingsMouse()
{
    Game& owner = this->game;
    const Setup setup = this->systemSetup;
    const i32 backRow = Menu::SetupBackRow(setup);
    const ButtonState& leftButton = owner.controls.At(Button::MouseLeft);
    const auto x = static_cast<u32>(owner.state.pointerX);
    const auto y = static_cast<u32>(owner.state.pointerY);

    if (owner.controls.At(Button::MouseRight).press != 0)
    {
        this->SystemCancel();
        return;
    }

    if (leftButton.press == 0 || x <= static_cast<u32>(kBoxX) || x >= static_cast<u32>(kBoxX + kBoxWidth))
    {
        return;
    }

    for (i32 row = 0; row <= backRow; ++row)
    {
        if (!InRow(y, row))
        {
            continue;
        }

        this->systemRow = row;

        if (row == backRow)
        {
            this->SystemCancel();
            return;
        }

        i32 chosen = -1;
        const std::vector<std::string> choices = this->SetupChoices(setup, row, chosen);
        const std::vector<int> lefts = Menu::ChoiceLefts(choices, owner.largeFont, kStepsLeft);

        for (std::size_t at = 0; at + 1 < lefts.size(); ++at)
        {
            if (x >= static_cast<u32>(lefts[at]) && x < static_cast<u32>(lefts[at + 1]) &&
                static_cast<i32>(at) != chosen)
            {
                this->SetupChoose(setup, row, static_cast<i32>(at));
            }
        }

        return;
    }
}
}  // namespace swd3
