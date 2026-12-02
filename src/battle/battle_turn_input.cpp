#include "battle/smooth/smooth_turn.h"
#include "core/log.h"
#include "game/game.h"
#include "pic/picture_ops.h"
#include "platform/display.h"
#include "platform/system_info.h"

namespace swd3
{

namespace
{

constexpr i32 kScrollUp = 1;  // BattleState::hoverScrollPart: the scroll part under the pointer
constexpr i32 kScrollDown = 2;
constexpr i32 kScrollAbove = 3;
constexpr i32 kScrollBelow = 4;
constexpr i32 kRepeatDelay = 0xF;  // the keys of the battle: held keys repeat from this frame
constexpr i32 kRepeatStep = 3;

}  // namespace

// swd32.exe 0x0045FC60: the pointer over the battle (only when it moved, or while mouseMode): the click regions of
// a talk choose Talk::choice; then by battle state: 0 and 1 (outside the menu) find the party panel under it
// (anyStateRole); 1 picks the menu command under it (an accessory command checked with the kind words after
// commandKinds, as in the original); 2, 4 and 0x1B pick a page tab and a list row, or the scroll arrows, track and
// thumb (hoverScrollPart 1..4); 3 aims at the unit whose picture is under it (or the party portrait); 5, 8 and 0x1E
// pick a row or a cell. 1 when something is under the pointer. The rebuild (deviations.md): the keyboard taken up
// (Input::KeyboardInUse) leaves the mouse mode, the pointer out of play letting go once of what was under it.
int Game::MouseHover()
{
    constexpr int kPanelsTop = 0x182;  // the pointer over the battle
    constexpr int kPanelLeftMargin = 0x18;
    constexpr int kPanelWidth = 0x74;
    constexpr int kMenuHitLeft = 0xA;
    constexpr int kMenuHitRight = 0x76;
    constexpr int kMenuHitTop = 0x28;
    constexpr int kMenuHitBottom = 0x88;
    constexpr int kMenuHitColumn = 0x36;
    constexpr int kTabsHitTop = 0x82;
    constexpr int kTabsHitBottom = 0xA0;
    constexpr int kTabsHitFirst = 0x10A;
    constexpr int kSpellTabsEnd = 0x188;
    constexpr int kItemTabsEnd = 0x1B2;
    constexpr int kListHitLeft = 0xE0;
    constexpr int kSpellListRight = 0x180;
    constexpr int kItemListRight = 0x19C;
    constexpr int kThrowListRight = 0x194;
    constexpr int kListHitFirst = 0xBE;
    constexpr int kListHitEnd = 0x14A;
    constexpr int kScrollUpTop = 0x9E;
    constexpr int kScrollUpBottom = 0xAE;
    constexpr int kSpellScrollLeft = 0x192;
    constexpr int kSpellScrollRight = 0x1A4;
    constexpr int kSpellScrollDownTop = 0x12A;
    constexpr int kSpellScrollDownBottom = 0x13A;
    constexpr int kItemScrollLeft = 0x19E;
    constexpr int kItemScrollRight = 0x1B0;
    constexpr int kItemScrollDownTop = 0x12E;
    constexpr int kItemScrollDownBottom = 0x13E;
    constexpr int kThrowScrollDownBottom = 0x140;
    constexpr int kEscortHitLeft = 0xC4;
    constexpr int kEscortHitRight = 0x178;
    constexpr int kEscortHitFirst = 0xEC;
    constexpr int kEscortHitEnd = 0x118;
    constexpr int kSpecialHitRight = 0x199;
    constexpr int kSpecialHitFirst = 0xBA;
    constexpr int kSpecialHitEnd = 0x162;

    BattleState& battle = this->battleState;
    const int x = this->state.pointerX;
    const int y = this->state.pointerY;

    if (this->input.KeyboardInUse())
    {
        if (battle.mouseMode == 0)
        {
            return 0;
        }

        battle.mouseMode = 0;
    }
    else if (battle.pointerX == x && battle.pointerY == y)
    {
        if (battle.mouseMode == 0)
        {
            return 0;
        }
    }
    else
    {
        battle.mouseMode = 1;
        battle.promptFrames = 0;
    }

    battle.pointerX = x;
    battle.pointerY = y;

    if (!this->state.clickRegions.regions.empty())
    {
        const int index = this->state.clickRegions.Find(x, y, battle.hoverRegion);

        if (battle.hoverRegion != nullptr)
        {
            this->talk.choice = index;
        }
    }

    // The pointer is compared unsigned throughout (jbe/jnb in the original).
    auto inside = [](int value, int low, int high)
    {
        return static_cast<u32>(value) > static_cast<u32>(low) && static_cast<u32>(value) < static_cast<u32>(high);
    };

    // The step of a hit test over bands (inline in the original): the band of `value` among `bands` bands of `size`
    // ending at `first`, `first` + `size`, ...; -1 outside them.
    auto band = [&inside](int value, int first, int size, int end)
    {
        int found = 0;

        for (int edge = first; edge < end; edge += size)
        {
            if (inside(value, edge - size, edge))
            {
                return found;
            }

            ++found;
        }

        return -1;
    };

    auto panelUnder = [&battle, x, y, &inside](bool lastWins)
    {
        if (!inside(y, kPanelsTop, Display::Height))
        {
            return false;
        }

        bool found = false;
        // The rebuild (deviations.md): the roles past the party roles have no panel (the original reads past
        // partyRoles for them).
        const u32 roles = std::min<u32>(battle.roleCount, Party::Roles);

        for (u32 index = 0; index < roles; ++index)
        {
            const int left = BattleState::PortraitX[static_cast<std::size_t>(battle.partyRoles[index])];

            if (inside(x, left - kPanelLeftMargin, left + kPanelWidth))
            {
                battle.anyStateRole = static_cast<u16>(index + BattleState::FirstRoleUnit);
                found = true;

                if (!lastWins)
                {
                    return true;
                }
            }
        }

        return found;
    };

    auto scrollParts = [this, &battle, x, y, &inside](int left, int right, int downTop, int downBottom)
    {
        const BattleHud& hud = this->battleHud;

        if (!inside(x, left, right))
        {
            battle.hoverScrollPart = 0;
            battle.pressedScrollPart = 0;
            battle.choiceReady = 0;
            return 0;
        }

        int part = 0;

        if (inside(y, kScrollUpTop, kScrollUpBottom))
        {
            part = kScrollUp;
        }
        else if (inside(y, downTop, downBottom))
        {
            part = kScrollDown;
        }
        else if (inside(y, hud.scrollTrackTop, hud.scrollThumbTop))
        {
            part = kScrollAbove;
        }
        else if (
            static_cast<u32>(x) < static_cast<u32>(right) && inside(y, hud.scrollThumbBottom, hud.scrollTrackBottom)
        )
        {
            part = kScrollBelow;
        }

        if (part == 0)
        {
            battle.hoverScrollPart = 0;
            battle.pressedScrollPart = 0;
            battle.choiceReady = 0;
            return 0;
        }

        battle.choiceReady = 1;
        battle.hoverScrollPart = part;
        return 1;
    };

    auto pickRow = [this, &battle](i32& cursor, int row)
    {
        if (cursor != row + 1)
        {
            this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
        }

        cursor = row + 1;
        battle.hoverScrollPart = 0;
        battle.choiceReady = 1;
        battle.mouseMode = 1;
        return 1;
    };

    auto leaveList = [this, &battle]
    {
        battle.choiceReady = 0;

        if (this->controls.buttons[static_cast<std::size_t>(Button::MouseLeft)].heldFrames >= 1)
        {
            return false;
        }

        battle.pressedScrollPart = 0;
        battle.thumbPressY = 0;
        battle.thumbDragOffset = 0;
        battle.thumbDragged = 0;
        return battle.roleListEntries > BattleState::ListRowsShown;
    };

    switch (battle.result)
    {
        case 0:
            if (battle.enemiesGone >= static_cast<i32>(battle.enemyCount))
            {
                return 0;
            }

            if (panelUnder(false))
            {
                return 1;
            }

            battle.anyStateRole = BattleState::NoUnit;
            return 0;

        case BattleState::MenuState:
        {
            if (battle.currentUnit == 0)
            {
                return 0;
            }

            const int left = battle.menuX;
            const int top = battle.menuY;

            if (inside(x, left + kMenuHitLeft, left + kMenuHitRight) &&
                inside(y, top + kMenuHitTop, top + kMenuHitBottom))
            {
                const auto index = static_cast<int>(
                    static_cast<u32>(y - top - kMenuHitTop) / BattleState::MenuRowHeight +
                    BattleState::MenuColumn * (static_cast<u32>(x - left - kMenuHitLeft) / kMenuHitColumn)
                );

                if (index < battle.listedCommands + BattleState::MenuFixedCommands)
                {
                    BattleRole& role =
                        this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];

                    if (battle.commandEnabled[static_cast<std::size_t>(index)] == 0 ||
                        (index >= BattleState::MenuColumn &&
                         (role.CanUseAccessory(battle.MenuKindWord(static_cast<std::size_t>(index))) == 0 ||
                          battle.commandEnabled[static_cast<std::size_t>(index)] == 0)))
                    {
                        return 0;
                    }

                    if (battle.menuCommand != index + 1)
                    {
                        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
                    }

                    battle.menuCommand = std::min(index + 1, battle.listedCommands + BattleState::MenuFixedCommands);
                    battle.mouseMode = 1;
                    battle.choiceReady = 1;
                    return 1;
                }
            }

            battle.choiceReady = 0;
            battle.anyStateRole = BattleState::NoUnit;
            panelUnder(true);
            return 0;
        }

        case BattleState::ListState2:
        {
            battle.hoverPageTab = -1;

            if (inside(y, kTabsHitTop, kTabsHitBottom))
            {
                const int tab = band(x, kTabsHitFirst, BattleState::TabWidth, kSpellTabsEnd);

                if (tab >= 0)
                {
                    battle.hoverPageTab = tab;
                    battle.mouseMode = 1;
                }
            }

            if (inside(x, kListHitLeft, kSpellListRight))
            {
                const int row = band(y, kListHitFirst, BattleState::ListRowHeight, kListHitEnd);

                if (row >= 0 && battle.listScroll + row + 1 <= static_cast<i8>(battle.listEntries))
                {
                    return pickRow(battle.pageListRow, row);
                }
            }

            return scrollParts(kSpellScrollLeft, kSpellScrollRight, kSpellScrollDownTop, kSpellScrollDownBottom);
        }

        case BattleState::TargetState:
            return this->HoverTarget();

        case BattleState::ListState4:
        {
            battle.hoverRoleTab = -1;

            if (inside(y, kTabsHitTop, kTabsHitBottom))
            {
                const int tab = band(x, kTabsHitFirst, BattleState::TabWidth, kItemTabsEnd);

                if (tab >= 0)
                {
                    if (battle.listRole != tab)
                    {
                        battle.hoverRoleTab = tab;
                    }

                    battle.mouseMode = 1;
                }
            }

            if (inside(x, kListHitLeft, kItemListRight))
            {
                const int row = band(y, kListHitFirst, BattleState::ListRowHeight, kListHitEnd);

                if (row >= 0 && battle.roleListScroll + row + 1 <= battle.roleListEntries)
                {
                    return pickRow(battle.roleListRow, row);
                }
            }

            if (!leaveList())
            {
                return 0;
            }

            return scrollParts(kItemScrollLeft, kItemScrollRight, kItemScrollDownTop, kItemScrollDownBottom);
        }

        case BattleState::WaitState5:
        {
            if (!inside(x, kEscortHitLeft, kEscortHitRight))
            {
                battle.choiceReady = 0;
                return 0;
            }

            const int row = band(y, kEscortHitFirst, BattleState::SpecialRowHeight, kEscortHitEnd);

            if (row < 0)
            {
                battle.choiceReady = 0;
                return 0;
            }

            if (battle.guardCursor != row + 1)
            {
                this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
            }

            battle.guardCursor = row + 1;
            battle.choiceReady = 1;
            battle.mouseMode = 1;
            return 1;
        }

        case BattleState::SkillListState:
        {
            if (!inside(x, kListHitLeft, kSpecialHitRight))
            {
                battle.choiceReady = 0;
                return 0;
            }

            const int row = band(y, kSpecialHitFirst, BattleState::ListBarHeight, kSpecialHitEnd);

            if (row < 0 || row + 1 > static_cast<i8>(battle.specialCount))
            {
                battle.choiceReady = 0;
                return 0;
            }

            if (battle.specialRow != row + 1)
            {
                this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
            }

            battle.specialRow = row + 1;
            battle.choiceReady = 1;
            battle.mouseMode = 1;
            return 1;
        }

        case BattleState::ListState1B:
        {
            if (inside(x, kListHitLeft, kThrowListRight))
            {
                const int row = band(y, kListHitFirst, BattleState::ListRowHeight, kListHitEnd);

                if (row >= 0 && battle.roleListScroll + row + 1 <= battle.roleListEntries)
                {
                    return pickRow(battle.roleListRow, row);
                }
            }

            if (!leaveList())
            {
                return 0;
            }

            return scrollParts(kSpellScrollLeft, kSpellScrollRight, kItemScrollDownTop, kThrowScrollDownBottom);
        }

        case BattleState::WaitState1E:
            return this->HoverRefineCell();

        default:
            return 0;
    }
}

// The 煉符 grid of MouseHover (inline in the original): the column whose right edge is the first past the pointer
// (from kRefineHitLeft), then the row; a column without a row under the pointer passes to the next. The cell is
// 5 * column + row + 1, at most 10.
int Game::HoverRefineCell()
{
    constexpr int kRefineHitLeft = 0xEA;
    constexpr int kRefineHitFirst = 0x15A;
    constexpr int kRefineHitEnd = 0x23A;
    constexpr int kRefineRowFirst = 0xBA;
    constexpr int kRefineRowEnd = 0x11E;

    BattleState& battle = this->battleState;
    const int x = this->state.pointerX;
    const int y = this->state.pointerY;
    int column = 0;

    for (int right = kRefineHitFirst;; right += BattleState::RefineColumnWidth, ++column)
    {
        if (right >= kRefineHitEnd)
        {
            battle.choiceReady = 0;
            battle.anyStateRole = BattleState::NoUnit;
            return 0;
        }

        if (static_cast<u32>(x) <= static_cast<u32>(kRefineHitLeft) || static_cast<u32>(x) >= static_cast<u32>(right))
        {
            continue;
        }

        int row = 0;
        int bottom = kRefineRowFirst;

        while (static_cast<u32>(y) <= static_cast<u32>(bottom - BattleState::ListRowHeight) ||
               static_cast<u32>(y) >= static_cast<u32>(bottom))
        {
            bottom += BattleState::ListRowHeight;
            ++row;

            if (bottom >= kRefineRowEnd)
            {
                row = -1;
                break;
            }
        }

        if (row < 0)
        {
            continue;
        }

        const int cell = BattleState::RefineRows * column + row + 1;

        if (battle.roleListRow != cell)
        {
            this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
        }

        battle.roleListRow = std::min(cell, BattleState::MenuStepMost);
        battle.mouseMode = 1;
        battle.choiceReady = 1;
        return 1;
    }
}

// The aim of MouseHover in battle state 3 (inline in the original): with an order on the party, the party roles
// (through RoleCycle with four or more, else every role from the last) not forced nor guarding whose idle picture is
// under the pointer (sampled every pixel of an 8 x 8 square; the current role only for menu commands 2 and 3), or
// whose portrait is; otherwise the standing enemies from the last whose picture is under it (every second pixel; a
// small machine clears turnPointer for menu command 6). The unit aimed at is marked.
int Game::HoverTarget()
{
    constexpr int kHitSquare = 8;
    constexpr int kEnemyHitStep = 2;
    constexpr int kPortraitHitTop = 0x16A;
    constexpr int kPortraitHitBottom = 0x1B6;
    constexpr int kPortraitHitWidth = 0x7C;
    constexpr int kNoPicture = -1;
    constexpr int kPictureMissed = 0;
    constexpr int kPictureHit = 1;

    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;
    const int x = this->state.pointerX;
    const int y = this->state.pointerY;

    if (battle.unk53BF88 == 1 || battle.unk53C4C0 == 1 || battle.unk53BF2A != 0)
    {
        return 0;
    }

    // The picture of `unit` under the pointer, sampled from it by `step` over kHitSquare (inline in the original):
    // kNoPicture without picture data.
    auto under = [&services, x, y](BattleUnit& unit, int step)
    {
        UnitRect rect;
        unit.GetShadowRect(services, rect);
        const Picture* picture = unit.StepIdleAction(services);

        // A missing picture is read through a null pointer in the original (for the roles).
        if (picture == nullptr || picture->data.empty())
        {
            return kNoPicture;
        }

        for (int down = 0; down < kHitSquare; down += step)
        {
            for (int across = 0; across < kHitSquare; across += step)
            {
                const int pointX = unit.Mirrored() == 1 ? picture->width + 2 * rect.x - x - across : across + x;

                if (PictureHitTest(*picture, pointX, down + y, rect.x, rect.y) != 0)
                {
                    return kPictureHit;
                }
            }
        }

        return kPictureMissed;
    };

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);

    if (battle.pendingOrders[unit].atParty == 0)
    {
        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            this->battleEnemies[index].SetAC0(0);
        }

        for (i32 index = static_cast<i32>(battle.enemyCount) - 1; index >= 0; --index)
        {
            BattleEnemy& enemy = this->battleEnemies[static_cast<std::size_t>(index)];

            if (enemy.IsDefeated())
            {
                continue;
            }

            const int hit = under(enemy, kEnemyHitStep);

            if (hit != kNoPicture)
            {
                battle.turnPointer = 1;
            }

            if (hit != kPictureHit)
            {
                if (hit == kPictureMissed)
                {
                    battle.choiceReady = 0;
                }

                continue;
            }

            battle.aimTarget = index + 1;
            battle.hoverUnit = index;
            enemy.SetAC0(1);

            if (battle.menuCommand == BattleState::RefineMenuCommand && !enemy.IsSmallMachine())
            {
                battle.turnPointer = 0;
            }

            battle.choiceReady = 1;
            battle.mouseMode = 1;
            return 1;
        }

        return 0;
    }

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        this->battleRoles[index].SetAC0(0);
    }

    this->battleRoles[static_cast<std::size_t>(battle.hoverUnit)].SetAC0(0);
    auto& portraits = this->battleHud.portraitHighlight;
    const auto partyRoles = static_cast<i32>(battle.roleCount - battle.escortCount - battle.guestCount);

    auto chooses = [&battle](i32 role)
    {
        return battle.currentUnit - BattleState::FirstRoleUnit != role ||
               battle.menuCommand == BattleState::SpellCommand || battle.menuCommand == BattleState::ItemCommand;
    };

    auto aim = [this, &battle](i32 role)
    {
        battle.aimTarget = role + 1;
        battle.hoverUnit = role;
        this->battleRoles[static_cast<std::size_t>(role)].SetAC0(1);
        battle.choiceReady = 1;
        battle.mouseMode = 1;
    };

    // The pointer is compared unsigned (jb/ja in the original).
    auto overPortraitRow = [y]
    {
        return static_cast<u32>(y) >= static_cast<u32>(kPortraitHitTop) &&
               static_cast<u32>(y) <= static_cast<u32>(kPortraitHitBottom);
    };

    auto overPortraitAt = [x](int left)
    {
        return static_cast<u32>(x) >= static_cast<u32>(left) &&
               static_cast<u32>(x) <= static_cast<u32>(left + kPortraitHitWidth);
    };

    auto overPortrait = [&overPortraitRow, &overPortraitAt](i32 role)
    {
        return overPortraitRow() && overPortraitAt(BattleState::PortraitX[static_cast<std::size_t>(role)]);
    };

    if (partyRoles >= static_cast<i32>(Party::Roles))
    {
        for (i32 place = partyRoles - 1; place >= 0; --place)
        {
            const i32 role = BattleState::RoleCycle[static_cast<std::size_t>(place + 1)];
            BattleRole& checked = this->battleRoles[static_cast<std::size_t>(role)];

            if (checked.autoControl == 1 || checked.guestControl == 1 || checked.IsGuarding())
            {
                continue;
            }

            if (under(checked, 1) == kPictureHit)
            {
                if (chooses(role))
                {
                    aim(role);
                    return 1;
                }
            }

            portraits[static_cast<std::size_t>(battle.hoverUnit)] = 0;

            if (overPortrait(role))
            {
                portraits[static_cast<std::size_t>(role)] = 1;
                battle.aimTarget = role + 1;
                battle.hoverUnit = role;
                battle.choiceReady = 1;
                battle.mouseMode = 1;
                return 1;
            }

            battle.choiceReady = 0;
        }

        return 0;
    }

    for (i32 role = static_cast<i32>(battle.roleCount) - 1; role >= 0; --role)
    {
        BattleRole& checked = this->battleRoles[static_cast<std::size_t>(role)];

        if (checked.autoControl == 1 || checked.guestControl == 1 || checked.IsGuarding())
        {
            continue;
        }

        if (under(checked, 1) == kPictureHit && chooses(role))
        {
            aim(role);
            std::fill_n(portraits.begin(), Party::Roles, u8{0});
            return 1;
        }
    }

    portraits[static_cast<std::size_t>(battle.hoverUnit)] = 0;

    if (!overPortraitRow())
    {
        battle.choiceReady = 0;
        return 0;
    }

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        BattleRole& checked = this->battleRoles[index];

        if (checked.autoControl == 1 || checked.guestControl == 1 || checked.IsGuarding())
        {
            continue;
        }

        if (overPortraitAt(BattleState::PortraitX[static_cast<std::size_t>(battle.partyRoles[index])]))
        {
            battle.hoverUnit = battle.partyRoles[index];
            portraits[static_cast<std::size_t>(battle.hoverUnit)] = 1;
            battle.choiceReady = 1;
            battle.mouseMode = 1;
            battle.aimTarget = static_cast<i32>(index) + 1;
            return 1;
        }
    }

    battle.choiceReady = 0;
    return 0;
}

// A key that repeats (inline in the original): the first frame held, then every third frame from the fifteenth.
bool Game::KeyRepeats(const ButtonState& button)
{
    return button.heldFrames == 1 || (button.heldFrames >= kRepeatDelay && button.heldFrames % kRepeatStep == 1);
}

// swd32.exe 0x0045F2A0: the keys of the battle (not while paused). In the menu (battle state 0 or 1, no talk window)
// the digit keys 1..8 take that command (guard at once); right Shift moves the panel to the previous role, G
// retreats (無法撤退!! when the role is marked or the party cannot), A starts the auto battle. The right mouse button
// and right Ctrl press Escape; the left button takes the role under the pointer or the scroll part under it and
// presses Space; Enter presses Space; Space confirms (every sixth frame when held). The arrow keys move the menu, the
// panel and the talk choice, Page Up and Page Down scroll the lists, Escape cancels.
void Game::BattleKeys()
{
    constexpr i32 kConfirmRepeatStep = 6;
    constexpr int kDigitCommands = 8;
    constexpr int kDigitKey1 = 2;  // the scan code of 1
    constexpr i32 kSpaceMark = 1;
    constexpr u32 kRefusedPause = 0x14;
    constexpr u32 kRetreatPause = 0x32;
    constexpr i16 kRetreatMessageFrames = 5;
    static constexpr std::u8string_view kNoRetreatText = u8"無法撤退!!";  // swd32.exe 0x004A7954
    constexpr i32 kThumbPart = 5;
    constexpr i32 kConfirmIdle = 0x12C;
    constexpr i32 kChoiceSignBit = 0x8000;

    BattleState& battle = this->battleState;
    Controls& controls = this->controls;
    battle.pressedScrollPart = 0;

    if (battle.paused == 1)
    {
        return;
    }

    i32 unit = battle.currentUnit;

    if (battle.result <= BattleState::MenuState && battle.currentUnit != 0 && this->scene.talkWindows == nullptr)
    {
        auto takeCommand = [this, &battle](i32 command)
        {
            if (battle.result == 0)
            {
                battle.result = BattleState::MenuState;
            }

            this->BuildCommandMenu();

            if (battle.commandEnabled[static_cast<std::size_t>(command - 1)] == 1)
            {
                battle.menuGrow = BattleState::MenuOpened;
                battle.choiceReady = 1;
                battle.menuCommand = command;
                this->ConfirmKey();
            }
        };

        for (int command = 1; command <= kDigitCommands; ++command)
        {
            if (this->input.IsKeyDown(kDigitKey1 + command - 1) == 0)
            {
                continue;
            }

            if (command != BattleState::GuardCommand)
            {
                takeCommand(command);
                return;
            }

            if (battle.menuCommand != BattleState::GuardCommand)
            {
                if (battle.result == 0)
                {
                    battle.result = BattleState::MenuState;
                }

                battle.menuGrow = BattleState::MenuOpened;
                battle.choiceReady = 1;
                battle.menuCommand = BattleState::GuardCommand;
                this->ConfirmKey();
            }

            battle.result = 0;
            battle.choiceReady = 0;
            battle.menuCommand = 1;
            return;
        }

        unit = battle.currentUnit;
    }

    const ButtonState& space = controls.At(Button::Space);

    if (battle.timingBarShown == 1 && space.heldFrames == 1 && space.press != 0)
    {
        battle.timingPress |= kSpaceMark;
    }

    const ButtonState& rightControl = controls.At(Button::RightControl);

    if (rightControl.press != 0 && rightControl.heldFrames >= 1)
    {
        controls.At(Button::Escape).press = 1;
        controls.At(Button::Escape).heldFrames = rightControl.heldFrames;
    }

    auto panelTaken = [this, &battle]
    {
        if (battle.result == BattleState::MenuState)
        {
            this->ConfirmKey();
        }

        battle.anyStateRole = BattleState::NoUnit;
    };

    if (controls.At(Button::RightShift).press != 0 && Game::KeyRepeats(controls.At(Button::RightShift)))
    {
        if (battle.result > BattleState::MenuState)
        {
            return;
        }

        battle.anyStateRole = 0;
        battle.menuCommand = 1;
        this->SelectPreviousRole();
        panelTaken();
        return;
    }

    if (controls.At(Button::KeyG).press != 0 && Game::KeyRepeats(controls.At(Button::KeyG)))
    {
        if (battle.unk53BF1C != 0 || battle.hitsAllRoles == 1 || battle.roleActing == 1 ||
            battle.result == BattleState::TalkOrder || battle.result == BattleState::EndVictory ||
            this->scene.talkWindows != nullptr)
        {
            return;
        }

        // Without a current unit the original reads the role 8 before the first: taken as not held.
        const bool held =
            unit >= BattleState::FirstRoleUnit &&
            this->battleRoles[static_cast<std::size_t>(unit - BattleState::FirstRoleUnit)].IsHeldOrHolding() == 1;

        if (held ||
            (static_cast<i32>(battle.enemyCount) - battle.enemiesGone == 1 && battle.unk4A7626 != BattleState::NoUnit))
        {
            return;
        }

        unit = battle.currentUnit;

        if (battle.currentUnit != 0)
        {
            BattleRole& role =
                this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];

            if (!role.MarkBit11Clear() || (battle.panelFlags & BattleState::NoRetreat) != 0)
            {
                SleepMilliseconds(kRefusedPause);
                this->battleMessages.Add(
                    BattleState::RefusalMessageX,
                    BattleState::RefusalMessageY,
                    kRetreatMessageFrames,
                    kNoRetreatText,
                    BattleState::RefusalMessageFlags
                );
                this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
                return;
            }

            SleepMilliseconds(kRetreatPause);
            battle.turnCommand = BattleState::LeaveCommand;
            battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = BattleState::LeaveCommand;
            role.SetTarget(1);
            battle.unk53BF60 = 1;
            battle.turnUnit = battle.currentUnit;
            battle.result = 0;
            battle.sweptUnits = 0;
            battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);
            unit = 0;
            battle.unk53BF1C |= BattleState::RetreatMark;
            battle.currentUnit = 0;
            battle.choiceReady = 0;
            battle.unk53BFC0 = 1;
            battle.unk53BFC4 = 1;
            battle.listPanelFrames = 0;
            battle.menuGrow = 0;
            battle.listRows = BattleState::OpenListRows;
        }
    }

    if (controls.At(Button::KeyA).press != 0 && Game::KeyRepeats(controls.At(Button::KeyA)))
    {
        if (battle.result <= BattleState::MenuState && battle.roleCount != 0 && this->scene.talkWindows == nullptr)
        {
            // The rebuild's auto combo (deviations.md): the first aimed attack with 連擊 when it can.
            const i32 command = this->AutoCombo(unit) ? BattleState::AimedCommand15 : 1;
            // Diagnostics (auto combo)
            LogDiagnostic(
                u8"auto battle started: unit=%d current=%d turn=%d state=%d command=%d",
                unit,
                battle.currentUnit,
                battle.turnUnit,
                battle.result,
                command
            );
            battle.mouseMode = 0;
            battle.autoBattle = 1;
            battle.turnCommand = command;
            battle.turnTaken[static_cast<std::size_t>(unit)] = command;
            battle.choiceReady = 1;
            battle.menuCommand = command;
            battle.result = BattleState::TargetState;
            return;
        }
    }

    const ButtonState& mouseRight = controls.At(Button::MouseRight);

    if (mouseRight.press != 0 && mouseRight.heldFrames >= 1)
    {
        battle.promptFrames = 0;
        battle.mouseMode = 1;
        controls.At(Button::Escape).press = 1;
        controls.At(Button::Escape).heldFrames = mouseRight.heldFrames;
    }

    ButtonState& mouseLeft = controls.At(Button::MouseLeft);

    if (mouseLeft.press != 0 && Game::KeyRepeats(mouseLeft))
    {
        battle.mouseMode = 1;

        if (battle.anyStateRole != BattleState::NoUnit)
        {
            this->SelectRoleUnit(static_cast<i16>(battle.anyStateRole));
            panelTaken();
            return;
        }

        battle.promptFrames = 0;

        if (battle.hoverScrollPart == kScrollUp)
        {
            battle.pressedScrollPart = kScrollUp;
            this->MenuUp();
        }

        if (battle.hoverScrollPart == kScrollDown)
        {
            battle.pressedScrollPart = kScrollDown;
            this->MenuDown();
        }

        if (battle.hoverScrollPart == kScrollAbove)
        {
            battle.pressedScrollPart = kScrollAbove;
            this->ScrollListBack();
        }

        if (battle.hoverScrollPart == kScrollBelow)
        {
            battle.pressedScrollPart = kScrollBelow;
            this->ScrollListForward();
        }

        const i32 held = mouseLeft.heldFrames;
        const auto pointerY = static_cast<u32>(this->state.pointerY);

        if (pointerY > static_cast<u32>(this->battleHud.scrollThumbTop) &&
            pointerY < static_cast<u32>(this->battleHud.scrollThumbBottom) && held == 1)
        {
            battle.thumbPressY = this->state.pointerY;
            battle.thumbDragOffset = 0;
        }

        if (battle.thumbDragged == 1 && held >= 1)
        {
            battle.pressedScrollPart = kThumbPart;
        }

        controls.At(Button::Space).press = 1;
        controls.At(Button::Space).heldFrames = held;
        battle.mouseMode = 1;
    }

    const ButtonState& enter = controls.At(Button::Enter);
    bool confirm = true;

    if (enter.press != 0 && enter.heldFrames % kRepeatStep == 1)
    {
        battle.mouseMode = 0;
        controls.At(Button::Space).press = 1;
        controls.At(Button::Space).heldFrames = enter.heldFrames;
    }
    else if (controls.At(Button::Space).press == 0)
    {
        confirm = false;
    }

    const i32 spaceHeld = controls.At(Button::Space).heldFrames;

    if (confirm && (spaceHeld == 1 || (spaceHeld >= kRepeatDelay && spaceHeld % kConfirmRepeatStep == 1)))
    {
        if (battle.timerAttack < 0)
        {
            battle.timerAttack |= 1;
        }

        if ((battle.mouseMode == 1 && battle.hoverRegion != nullptr) ||
            (battle.mouseMode != 1 && !this->state.clickRegions.regions.empty()))
        {
            this->state.clickRegions.Free();
        }

        if (mouseLeft.press == 0)
        {
            battle.mouseMode = 0;
            battle.promptFrames = kConfirmIdle;
            battle.choiceReady = 1;
            battle.hoverScrollPart = 0;
        }

        battle.panelFlags &= ~BattleState::ResistancePanel;
        this->ConfirmKey();
    }

    if (controls.At(Button::Up).press != 0 && Game::KeyRepeats(controls.At(Button::Up)) &&
        this->scene.talkWindows == nullptr)
    {
        this->MenuUp();
        this->SelectPreviousRole();
        battle.pressedScrollPart = kScrollUp;
    }

    if (controls.At(Button::Down).press != 0 && Game::KeyRepeats(controls.At(Button::Down)) &&
        this->scene.talkWindows == nullptr)
    {
        this->MenuDown();
        this->SelectNextRole();
        battle.pressedScrollPart = kScrollDown;
    }

    if (controls.At(Button::Left).press != 0 && Game::KeyRepeats(controls.At(Button::Left)))
    {
        ClickRegions& regions = this->state.clickRegions;

        if (!regions.regions.empty())
        {
            --this->talk.choice;

            if ((this->talk.choice & kChoiceSignBit) != 0)
            {
                this->talk.choice = regions.Count() - 1;
            }
        }

        if (this->scene.talkWindows == nullptr)
        {
            if (battle.result == BattleState::TargetState)
            {
                this->MenuUp();
            }

            this->SelectNextRole();
            this->MenuLeft();
        }
    }

    if (controls.At(Button::Right).press != 0 && Game::KeyRepeats(controls.At(Button::Right)))
    {
        ClickRegions& regions = this->state.clickRegions;

        if (!regions.regions.empty())
        {
            ++this->talk.choice;

            if (this->talk.choice > regions.Count() - 1)
            {
                this->talk.choice = 0;
            }
        }

        if (this->scene.talkWindows == nullptr)
        {
            if (battle.result == BattleState::TargetState)
            {
                this->MenuDown();
            }

            this->MenuRight();
            this->SelectPreviousRole();
        }
    }

    if (controls.At(Button::PageUp).press != 0 && controls.At(Button::PageUp).heldFrames % kRepeatStep == 1)
    {
        this->ScrollListBack();
    }

    if (controls.At(Button::PageDown).press != 0 && controls.At(Button::PageDown).heldFrames % kRepeatStep == 1)
    {
        this->ScrollListForward();
    }

    if (controls.At(Button::Escape).press != 0 && Game::KeyRepeats(controls.At(Button::Escape)))
    {
        this->MenuCancel();
        battle.autoBoxStep = 0;
        battle.autoBoxX = 0;
    }
}

}  // namespace swd3
