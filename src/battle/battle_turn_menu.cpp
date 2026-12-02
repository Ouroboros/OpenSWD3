#include "battle/smooth/smooth_turn.h"
#include "core/fault.h"
#include "font/text_font.h"
#include "game/game.h"
#include "item/item_list.h"

namespace swd3
{

namespace
{

constexpr i32 kFirstPanelUnit = BattleState::FirstRoleUnit;  // the four party roles have the panels
constexpr i32 kLastPanelUnit = BattleState::FirstRoleUnit + 3;
constexpr i32 kMenuStep = 5;
constexpr i32 kLastMenuCommand = 8;  // the up key

std::u8string_view AccessoryCommandName(u16 kind)
{
    const auto at = static_cast<std::size_t>(kind - BattleState::FirstAccessoryCommand);
    return at < BattleState::AccessoryCommandNames.size() ? BattleState::AccessoryCommandNames[at]
                                                          : std::u8string_view{};
}

}  // namespace

// swd32.exe 0x00461900: the back key in a list (SoundEffects::MoveSound): battle state 2 scrolls listScroll up by
// BattleState::ListRowsShown, states 4 and 0x1B roleListScroll (state 4 also keeps roleListRow and the scroll for role
// listRole); each first only marks its list (pageListRow, roleListRow) unless pressedScrollPart.
void Game::ScrollListBack()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    auto scroll = [](i32& top)
    {
        top -= BattleState::ListRowsShown;

        if (top < 0)
        {
            top = 0;
        }
    };

    if (battle.result == BattleState::ListState2)
    {
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);

        if (battle.pressedScrollPart == 0 && battle.pageListRow != 1)
        {
            battle.pageListRow = 1;
            return;
        }

        scroll(battle.listScroll);
        battle.choiceReady = 1;
        return;
    }

    if (battle.result != BattleState::ListState4)
    {
        if (battle.result != BattleState::ListState1B)
        {
            return;
        }

        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);

        if (battle.pressedScrollPart == 0 && battle.roleListRow != 1)
        {
            battle.roleListRow = 1;
            return;
        }

        scroll(battle.roleListScroll);
        battle.choiceReady = 1;
        return;
    }

    this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);

    if (battle.pressedScrollPart == 0 && battle.roleListRow != 1)
    {
        battle.roleListRow = 1;
        return;
    }

    scroll(battle.roleListScroll);
    battle.choiceReady = 1;
    const auto role = static_cast<std::size_t>(battle.listRole);
    battle.roleListRows[role] = battle.roleListRow;
    battle.roleListScrolls[role] = battle.roleListScroll;
}

// swd32.exe 0x00461A30: the forward key in a list (SoundEffects::MoveSound): battle state 2 scrolls listScroll down by
// BattleState::ListRowsShown within listEntries entries (nothing below a page), states 4 and 0x1B roleListScroll within
// roleListEntries; each first only marks the last row of its page (pageListRow, roleListRow, at most the entries)
// unless pressedScrollPart. A list shorter than a page goes back to 0 with the mark on its end. State 4, and the first
// mark of state 0x1B (the original shares that code), keep the mark and the scroll for role listRole.
void Game::ScrollListForward()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    auto keepForRole = [&battle](i32 mark)
    {
        const auto role = static_cast<std::size_t>(battle.listRole);
        battle.choiceReady = 1;
        battle.roleListRows[role] = mark;
        battle.roleListScrolls[role] = battle.roleListScroll;
    };

    auto markPageEnd = [&battle, &keepForRole]
    {
        battle.roleListRow = std::min<i32>(BattleState::ListRowsShown, battle.roleListEntries);
        keepForRole(battle.roleListRow);
    };

    if (battle.result == BattleState::ListState2)
    {
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);

        if (static_cast<i8>(battle.listEntries) < BattleState::ListRowsShown)
        {
            return;
        }

        if (battle.pressedScrollPart == 0 && battle.pageListRow != BattleState::ListRowsShown)
        {
            battle.pageListRow = BattleState::ListRowsShown;
            return;
        }

        battle.listScroll += BattleState::ListRowsShown;

        if (battle.listScroll + BattleState::ListRowsShown > static_cast<i8>(battle.listEntries))
        {
            battle.listScroll = static_cast<i8>(battle.listEntries) - BattleState::ListRowsShown;
        }

        if (battle.listScroll < 0)
        {
            battle.listScroll = 0;
            battle.pageListRow = static_cast<i8>(battle.listEntries);
        }

        battle.choiceReady = 1;
        return;
    }

    if (battle.result != BattleState::ListState4 && battle.result != BattleState::ListState1B)
    {
        return;
    }

    this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);

    if (battle.pressedScrollPart == 0 && battle.roleListRow != BattleState::ListRowsShown)
    {
        markPageEnd();
        return;
    }

    battle.roleListScroll += BattleState::ListRowsShown;

    if (battle.roleListScroll + BattleState::ListRowsShown > battle.roleListEntries)
    {
        battle.roleListScroll = battle.roleListEntries - BattleState::ListRowsShown;
    }

    if (battle.roleListScroll < 0)
    {
        battle.roleListScroll = 0;
        battle.roleListRow = battle.roleListEntries;
    }

    if (battle.result == BattleState::ListState1B)
    {
        battle.choiceReady = 1;
        return;
    }

    keepForRole(battle.roleListRow);
}

// swd32.exe 0x004624C0: whether role unit `unit` can take the current panel: it is in roleOrder (among the roleCount
// first) and not held
bool Game::CanSelectRole(int unit)
{
    BattleState& battle = this->battleState;

    for (u32 at = 0; at < battle.roleCount; ++at)
    {
        if (battle.roleOrder[at] == unit)
        {
            return this->battleRoles[static_cast<std::size_t>(unit - BattleState::FirstRoleUnit)].IsHeldOrHolding() ==
                   0;
        }
    }

    return false;
}

// The place of `unit` in PanelUnits for 0x00464DD0 and 0x00464E40 (inline in the original; past the end when absent).
std::size_t Game::PanelPlace(int unit)
{
    std::size_t place = 0;

    while (place < BattleState::PanelUnits.size() && BattleState::PanelUnits[place] != unit)
    {
        ++place;
    }

    return place;
}

// swd32.exe 0x00464DD0: the first role unit from `unit` on in PanelUnits (wrapping, four tries) that can take the
// panel; 0 when none can
int Game::NextSelectableRole(int unit)
{
    std::size_t place = Game::PanelPlace(unit);

    // Never so: the callers pass panel units (the original reads past the table).
    if (place == BattleState::PanelUnits.size())
    {
        return 0;
    }

    int candidate = BattleState::PanelUnits[place];

    if (this->CanSelectRole(candidate))
    {
        return candidate;
    }

    ++place;

    for (int tries = 1; tries < static_cast<int>(BattleState::PanelUnits.size()); ++tries)
    {
        if (place == BattleState::PanelUnits.size())
        {
            place = 0;
        }

        candidate = BattleState::PanelUnits[place];
        ++place;

        if (this->CanSelectRole(candidate))
        {
            return candidate;
        }
    }

    return 0;
}

// swd32.exe 0x00464E40: the first role unit from `unit` back in PanelUnits (wrapping, four tries) that can take the
// panel; 0 when none can
int Game::PreviousSelectableRole(int unit)
{
    auto place = static_cast<int>(Game::PanelPlace(unit));

    // Never so: the callers pass panel units (the original reads past the table).
    if (place == static_cast<int>(BattleState::PanelUnits.size()))
    {
        return 0;
    }

    for (int tries = 0; tries < static_cast<int>(BattleState::PanelUnits.size()); ++tries)
    {
        const int candidate = BattleState::PanelUnits[static_cast<std::size_t>(place)];

        if (--place < 0)
        {
            place = static_cast<int>(BattleState::PanelUnits.size()) - 1;
        }

        if (this->CanSelectRole(candidate))
        {
            return candidate;
        }
    }

    return 0;
}

// swd32.exe 0x00462420: role unit `unit` takes the current panel (in battle state 0, or with anyStateRole set): when it
// is among the first roleCount - 1 of roleOrder and not held, it trades places with the current unit; the inputs of
// the panel (commandNames, listedCommands) are cleared either way.
void Game::SelectRoleUnit(int unit)
{
    BattleState& battle = this->battleState;

    if (battle.result != 0 && battle.anyStateRole == BattleState::NoUnit)
    {
        return;
    }

    if (battle.roleCount != 1)
    {
        for (u32 at = 0; at < battle.roleCount - 1; ++at)
        {
            const i32 listed = battle.roleOrder[at];

            if (listed != 0 && listed == unit &&
                this->battleRoles[static_cast<std::size_t>(listed - BattleState::FirstRoleUnit)].IsHeldOrHolding() != 1)
            {
                battle.roleOrder[at] = battle.currentUnit;
                battle.currentUnit = listed;
                break;
            }
        }
    }

    battle.commandNames = {};
    battle.listedCommands = 0;
}

// swd32.exe 0x00462320: the panel goes from the current role unit (8..11) to the one numbered before it (11 before 8)
// or, past it, the next in PanelUnits that can take the panel
void Game::SelectPreviousRole()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;
    const i32 unit = battle.currentUnit;

    if (unit < kFirstPanelUnit || unit > kLastPanelUnit)
    {
        return;
    }

    this->SelectRoleUnit(this->NextSelectableRole(unit == kFirstPanelUnit ? kLastPanelUnit : unit - 1));
}

// swd32.exe 0x004623A0: the panel goes from the current role unit (8..11) to the one numbered after it (8 after 11)
// or, before it, the previous in PanelUnits that can take the panel
void Game::SelectNextRole()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;
    const i32 unit = battle.currentUnit;

    if (unit < kFirstPanelUnit || unit > kLastPanelUnit)
    {
        return;
    }

    this->SelectRoleUnit(this->PreviousSelectableRole(unit == kLastPanelUnit ? kFirstPanelUnit : unit + 1));
}

// swd32.exe 0x00462510: the right key in the command menu (SoundEffects::MoveSound): state 1 moves the command
// (menuCommand, 1-based) a column on within listedCommands + 5 entries, back when that one is not enabled; state 2
// turns the page of the list (listPage, 0..2) to its top; state 4 goes to the next party role's list (listRole, its
// kept mark and scroll); state 0x1E raises roleListRow by 5 up to 10.
void Game::MenuRight()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    if (battle.result == BattleState::MenuState)
    {
        i32 command = battle.menuCommand;

        if (command + BattleState::MenuColumn <= battle.listedCommands + BattleState::MenuFixedCommands)
        {
            command += BattleState::MenuColumn;
            battle.menuCommand = command;
        }

        if (battle.commandEnabled[static_cast<std::size_t>(command - 1)] == 0)
        {
            battle.menuCommand = command - BattleState::MenuColumn;
        }

        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::ListState2)
    {
        if (++battle.listPage >= BattleState::ListPages)
        {
            battle.listPage = 0;
        }

        battle.pageListRow = 1;
        battle.listScroll = 0;
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::ListState4)
    {
        if (++battle.listRole >= static_cast<i32>(Party::Roles))
        {
            battle.listRole = 0;
        }

        const auto role = static_cast<std::size_t>(battle.listRole);
        battle.roleListRow = battle.roleListRows[role];
        battle.roleListScroll = battle.roleListScrolls[role];
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::WaitState1E)
    {
        battle.roleListRow = std::min(battle.roleListRow + kMenuStep, BattleState::MenuStepMost);
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }
}

// swd32.exe 0x00462630: the left key in the command menu: state 1 moves the command a column back down to 1 (on again
// when that one is not enabled); state 2 turns the page back (wrapping to 2, the scroll kept); state 4 goes to the
// previous party role's list; state 0x1E lowers roleListRow by 5 down to 1.
void Game::MenuLeft()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    if (battle.result == BattleState::MenuState)
    {
        i32 command = battle.menuCommand;

        if (command - BattleState::MenuColumn >= 1)
        {
            command -= BattleState::MenuColumn;
            battle.menuCommand = command;
        }

        if (battle.commandEnabled[static_cast<std::size_t>(command - 1)] == 0)
        {
            battle.menuCommand = command + BattleState::MenuColumn;
        }

        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::ListState2)
    {
        if (--battle.listPage < 0)
        {
            battle.listPage = BattleState::ListPages - 1;
        }

        battle.pageListRow = 1;
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::ListState4)
    {
        if (--battle.listRole < 0)
        {
            battle.listRole = static_cast<i32>(Party::Roles) - 1;
        }

        const auto role = static_cast<std::size_t>(battle.listRole);
        battle.roleListRow = battle.roleListRows[role];
        battle.roleListScroll = battle.roleListScrolls[role];
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }

    if (battle.result == BattleState::WaitState1E)
    {
        battle.roleListRow = std::max(battle.roleListRow - kMenuStep, 1);
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    }
}

// swd32.exe 0x00464E90: the command menu of the current role: the four commands and guard enabled; then the accessory
// commands (kinds BattleState::FirstAccessoryCommand..kLastAccessoryCommand of the two accessory slots, named by
// AccessoryCommandNames) after them, for battle role 0 in the party first the spirit pact (kSpiritPact, with
// UnkPanel2) of the first party role's slots, otherwise of its own party role's. A role without MarkBit8Clear loses
// command 2, one without HasBlock38 command 4; a MarkBit1 role keeps command 2 and guard only (the cursor on 2 unless
// its command is enabled).
void Game::BuildCommandMenu()
{
    constexpr std::size_t kAccessorySlots = 2;
    constexpr std::size_t kFirstAccessorySlot = 7;  // the equipment slots of the accessories
    constexpr u16 kLastAccessoryCommand = 0x31;
    constexpr u16 kSpiritPact = 6;
    constexpr i32 kGuardedCommand = 2;

    BattleState& battle = this->battleState;
    battle.commandEnabled = {1, 1, 1, 1, 1, 0, 0, 0};
    battle.commandNames = {};
    battle.listedCommands = 0;
    const int index = battle.currentUnit - BattleState::FirstRoleUnit;
    std::size_t listed = 0;

    auto add = [&battle, &listed](u16 kind, std::u8string_view name)
    {
        battle.commandEnabled[BattleState::FixedCommands + listed] = 1;
        battle.commandKinds[listed] = kind;
        battle.commandNames[listed] = name;
        ++listed;
        battle.listedCommands = static_cast<u16>(listed);
    };

    auto addAccessories = [this, &add](std::size_t role)
    {
        for (std::size_t slot = 0; slot < kAccessorySlots; ++slot)
        {
            const std::unique_ptr<ItemNode>& node =
                this->party.equipment[role * Party::SlotsPerRole + kFirstAccessorySlot + slot];

            // An empty slot holds the empty entry; a missing one is read through a null pointer in the original.
            const u16 kind = node != nullptr ? node->record.data.actionKind : u16{0};

            if (kind >= BattleState::FirstAccessoryCommand && kind <= kLastAccessoryCommand)
            {
                add(kind, AccessoryCommandName(kind));
            }
        }
    };

    if (battle.currentUnit == BattleState::FirstRoleUnit && battle.inParty[0] == 1)
    {
        if ((battle.panelFlags & BattleState::UnkPanel2) != 0)
        {
            add(kSpiritPact, BattleState::SpiritPactName);
        }

        addAccessories(0);
    }
    else
    {
        addAccessories(static_cast<std::size_t>(battle.partyRoles[static_cast<std::size_t>(index)]));
    }

    BattleRole& role = this->battleRoles[static_cast<std::size_t>(index)];

    if (!role.MarkBit8Clear())
    {
        battle.commandEnabled[1] = 0;
    }

    if (role.HasBlock38() == 0)
    {
        battle.commandEnabled[3] = 0;
    }

    if (role.MarkBit1() == 1)
    {
        battle.commandEnabled = {0, 1, 0, 0, 1, 0, 0, 0};

        if (!this->CommandEnabled(battle.menuCommand))
        {
            battle.menuCommand = kGuardedCommand;
        }
    }
}

// swd32.exe 0x004651D0: the command menu of the current role at (x, y): the five commands (FixedCommandNames) in
// columns of four, light when enabled and dark otherwise, then the accessory commands in the second column below the
// first (dark, and disabled, when CanUseAccessory refuses); the entry `cursor` (1-based) is drawn again over a dark
// box. The original first enables command 4 for a role whose fury is full (BuildCommandMenu then sets it anew).
void Game::DrawCommandMenu(int x, int y, int cursor)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawCommandMenuAdvance(x, y, cursor, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00461C10: the cancel key of the battle menu. In the auto battle it ends it (the aimed enemy unmarked,
// the menu closed). Otherwise by battle state: 1 closes the menu; 2 (a list) and 0x1B, 0x1E, 8 go back to the menu
// (its name buffer cleared, the role's command cancelled); 3 (choosing a target) goes back to the list the menu
// command opened (state 2, 4, 0x1B, 0x1E or 8 for commands 2, 3, 0x1B, 0x1E, 4; to the menu with command
// listReturnCommand for others), every unit unmarked and the portraits plain, the role's order cleared; 4 goes back to
// the menu; 5 to state 4; 7 closes the menu with the command back on 1.
void Game::MenuCancel()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;
    battle.choiceReady = 1;

    auto role = [this, &battle]() -> BattleRole&
    {
        return this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    };

    auto closePanels = [&battle]
    {
        battle.listPanelFrames = 0;
        battle.menuGrow = 0;
    };

    auto clearList = [&battle]
    {
        battle.unk53BFC4 = 0;
        battle.unk53BFC0 = 0;
        battle.unk53BFC8 = 0;
        battle.unk53BFB0 = 0;
        battle.listName = {};
        battle.unk53C49C = 1;
        battle.listRows = BattleState::ListRows;
    };

    if (battle.autoBattle == 1)
    {
        battle.result = 0;
        battle.choiceReady = 0;
        this->battleEnemies[static_cast<std::size_t>(battle.aimTarget - 1)].SetAC0(0);
        battle.unk53BFC4 = 0;
        battle.commandNames[0] = {};
        battle.unk53BFC0 = 0;
        battle.commandNames[1] = {};
        battle.autoBattle = 0;
        battle.listedCommands = 0;
        battle.autoTarget = -1;
        battle.commandNames[2] = {};
        return;
    }

    switch (battle.result)
    {
        case BattleState::MenuState:
            battle.result = 0;
            battle.commandNames[0] = {};
            battle.unk53BFB0 = 0;
            battle.commandNames[1] = {};
            battle.listedCommands = 0;
            battle.choiceReady = 0;
            closePanels();
            battle.listRows = BattleState::ListRows;
            battle.commandNames[2] = {};
            return;

        case BattleState::ListState2:
            battle.result = BattleState::MenuState;
            battle.pageListRow = 1;
            clearList();
            role().CancelCommand();
            closePanels();
            return;

        case BattleState::TargetState:
        {
            if (battle.talkRole == BattleState::NoUnit)
            {
                battle.result = BattleState::MenuState;
                battle.listRows = BattleState::ListRows;
                battle.unk53BFB0 = 0;
            }
            else
            {
                battle.orderedSkill = 0;
                battle.unk53BD48 = 0;
                battle.result = BattleState::TalkState;
            }

            battle.turnPointer = 1;
            battle.unk53C02C = 0;
            role().CancelCommand();

            for (u32 enemy = 0; enemy < battle.enemyCount; ++enemy)
            {
                this->battleEnemies[enemy].SetAC0(0);
            }

            for (std::size_t panel = 0; panel < static_cast<std::size_t>(Party::Roles); ++panel)
            {
                this->battleRoles[panel].SetAC0(0);
                this->battleHud.portraitHighlight[panel] = 0;
            }

            i32 list = 0;

            switch (battle.menuCommand)
            {
                case BattleState::SpellCommand:
                    battle.unk53BF94 = 0;
                    list = BattleState::ListState2;
                    break;

                case BattleState::ItemCommand:
                    list = BattleState::ListState4;
                    break;

                case BattleState::ListState1B:
                    list = BattleState::ListState1B;
                    break;

                case BattleState::WaitState1E:
                    list = BattleState::WaitState1E;
                    break;

                case BattleState::SkillCommand:
                    list = BattleState::SkillListState;
                    break;

                default:
                    closePanels();
                    battle.menuCommand = battle.listReturnCommand;
                    return;
            }

            battle.result = list;
            battle.unk53BF88 = 0;
            battle.unk53BFF0 = 0;
            battle.gathersParty = 0;
            const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
            battle.unk4FE5D4[unit] = 0;
            closePanels();
            battle.pendingOrders[unit].allAtOnce = 0;
            battle.pendingOrders[unit].atParty = 0;
            return;
        }

        case BattleState::ListState4:
            battle.result = BattleState::MenuState;
            battle.roleListScroll = 0;
            battle.listRows = BattleState::ListRows;
            battle.unk53BFC4 = 0;
            battle.unk53BFC0 = 0;
            battle.unk53BFC8 = 0;
            battle.unk53BFB0 = 0;
            role().CancelCommand();
            closePanels();
            return;

        case BattleState::WaitState5:
            battle.result = BattleState::ListState4;
            role().CancelCommand();
            closePanels();
            return;

        case BattleState::TalkState:
            battle.result = 0;
            battle.unk53BFC0 = 0;
            battle.unk53BFC4 = 0;
            closePanels();
            battle.controlRows = 2;
            battle.controlCursor = 1;
            battle.menuCommand = 1;
            return;

        case BattleState::SkillListState:
            battle.result = BattleState::MenuState;
            battle.roleListRow = 1;
            battle.specialRow = 1;
            clearList();
            role().CancelCommand();
            closePanels();
            return;

        case BattleState::ListState1B:
            battle.result = BattleState::MenuState;
            battle.roleListRow = 1;
            battle.menuCommand = battle.listReturnCommand;
            battle.roleListScroll = 0;
            clearList();
            role().CancelCommand();
            closePanels();
            return;

        case BattleState::WaitState1E:
            battle.result = BattleState::MenuState;
            battle.menuCommand = battle.listReturnCommand;
            battle.roleListRow = 1;
            clearList();
            role().CancelCommand();
            closePanels();
            return;

        default:
            closePanels();
            return;
    }
}

// swd32.exe 0x00465480: the list of battle state 2 at (x, y): its three page tabs (kTabEffect, frames 2..0 right to
// left) and the open page's tab over them (frame 4 + page), the panel act restarted (listPanelFrames 10), a
// quarter-dark box with the panel frame below the tabs; menuGrow grows by 2 a call up to 7.
void Game::DrawListTabs(int x, int y)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawListTabsAdvance(x, y, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00465E50: the 投擲 list of the current role at (x, y): a darkened box with a title frame (投擲) and a
// body frame, then up to 7 listed objects from entry `top` + 1 with their counts ("%2d"); roleListEntries counts them.
// Row `cursor` (from 1) is drawn again a pixel up and left under a gradient bar, and its entry becomes listCursor.
void Game::DrawThrowList(int x, int y, int cursor, int top)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawThrowListAdvance(x, y, cursor, top, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00466190: the 煉符 grid of the current role at (x, y): two columns of five cells. The first cells, one
// per talisman paper (BattleState::ThrownObject, their count kept in roleListEntries), show its name; then each
// throwable object once per piece; the rest 無. Cell `cursor` (from 1) gets a gradient bar and sets listCursor to the
// object under it (less 1 without paper). roleListEntries then adds the throwable pieces.
void Game::DrawRefineList(int x, int y, int cursor)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawRefineListAdvance(x, y, cursor, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00466500: the 絕招 list of the current role at (x, y): the panel act run on (not restarted), a darkened
// box with a title and a body frame, then up to 7 skills of type 1 (their names kept in listName, cut to its bytes:
// the original copies the whole name over what follows); specialCount counts them. Row `cursor` (from 1) is drawn again
// a pixel up and left under a gradient bar, and its skill index becomes specialCursor.
void Game::DrawSpecialList(int x, int y, int cursor)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawSpecialListAdvance(x, y, cursor, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x004667B0: the 佈置護駕 panel: the panel act run on, a shade with a title frame (佈置護駕) and a body
// frame, a gradient bar on row guardCursor at (x, y), and the names of the escorts (the last escortCount battle roles)
// in white at an 18-pixel advance, with 無 below a lone escort.
void Game::DrawEscortList(int x, int y)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawEscortListAdvance(x, y, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00466950: the name tag of the aimed enemy (aimTarget, 1-based) at (x, y), unless the current role's
// order is taken or unk53BF88: a darkened box and a frame as wide as the name (20 pixels per two bytes; from the right
// edge when the sides are swapped), the name in white. Once the bestiary counts 10 of it its hit points follow
// ("生命:%d/%d", to the left when swapped); from 15 its action gauge as a dark red bar below.
void Game::DrawTargetTag(int x, int y)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawTargetTagAdvance(x, y, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00466C00: the 控制 menu of the controlled enemy (controlledEnemy) at (x, y): a tile box with the title, a
// tile box of controlRows rows, then 攻擊, its objects by name, its skills as 特殊1 and 特殊2, and 釋放, 20 pixels a
// row. Entry `cursor` (from 1) is drawn again over a dark background; an object sets orderedSkill to its id (always the
// first object's, see ItemName) and a skill unk53BD48 to its number.
void Game::DrawControlMenu(int x, int y, int cursor)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawControlMenuAdvance(x, y, cursor, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x004655B0: the spells of the current role's open page (listPage) from entry `top` + 1 at (x, y), up to
// 7 rows (listEntries counts them): each with its element icon, its name (kept in listName) and its cost ("%3d"; with
// bit 15 a stamina cost), dark when the role has less than it. Row `cursor` (from 1) is drawn again a pixel up and
// left under a gradient bar, with the spell's description centred in a bar at the bottom; its index becomes
// specialCursor.
void Game::DrawSpellList(int x, int y, int cursor, int top)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawSpellListAdvance(x, y, cursor, top, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x004659C0: the object list of category listRole at (x, y): its four page tabs (frames 3..0 right to
// left, the open one frame 4 + category), the panel act restarted, a quarter-dark box and a frame; then from entry
// `top` + 1 up to 7 shown objects (roleListEntries counts them) with their counts ("%2d"), dark when too costly. Row
// `cursor` (from 1) is drawn again a pixel up and left under a gradient bar, its entry becomes listCursor, and the
// object's description is centred in a bar at the bottom.
void Game::DrawItemList(int x, int y, int cursor, int top)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawItemListAdvance(x, y, cursor, top, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00460C40: the up key of the battle menu, by battle state: 1 moves the command up (skipping disabled
// ones, wrapping to the last accessory command; past 8 it restarts at 1); 2 and 0x1B move the list cursor up, then
// scroll; 4 too, keeping the list for role listRole; 5 cycles 2..1; 7 and 8 cycle their entries; 0x1E cycles 10..1.
// 3 (choosing a target, unless unk53BF88) moves the aim: an order on the party goes back through RoleCycle (four
// party roles or more) or the 1-based roles (fewer), skipping forced and guarding roles; otherwise back through the
// standing enemies. The aimed unit is marked, the others unmarked.
void Game::MenuUp()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    auto tick = [this]
    {
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    };

    switch (battle.result)
    {
        case BattleState::MenuState:
        {
            if (battle.menuCommand > kLastMenuCommand)
            {
                battle.menuCommand = 1;
                return;
            }

            tick();
            i32 command = battle.menuCommand - 1;
            battle.menuCommand = command;

            if (this->CommandEnabled(command))
            {
                battle.choiceReady = 1;
                return;
            }

            do
            {
                if (--command < 1)
                {
                    command = battle.listedCommands + BattleState::MenuFixedCommands;
                }
            } while (!this->CommandEnabled(command));

            battle.choiceReady = 1;
            battle.menuCommand = command;
            return;
        }

        case BattleState::ListState2:
            if (--battle.pageListRow >= 1)
            {
                tick();
                battle.choiceReady = 1;
                return;
            }

            battle.pageListRow = 1;

            if (battle.listScroll > 0)
            {
                tick();
            }

            battle.choiceReady = 1;

            if (--battle.listScroll < 0)
            {
                battle.listScroll = 0;
            }

            return;

        case BattleState::TargetState:
            if (battle.unk53BF88 == 1)
            {
                return;
            }

            tick();
            this->AimStep(-1);
            return;

        case BattleState::ListState4:
            if (--battle.roleListRow < 1)
            {
                battle.roleListRow = battle.roleListEntries != 0 ? 1 : 0;

                if (--battle.roleListScroll < 0)
                {
                    battle.roleListScroll = 0;
                }
            }

            tick();
            battle.choiceReady = 1;
            battle.roleListRows[static_cast<std::size_t>(battle.listRole)] = battle.roleListRow;
            battle.roleListScrolls[static_cast<std::size_t>(battle.listRole)] = battle.roleListScroll;
            return;

        case BattleState::WaitState5:
            tick();

            if (--battle.guardCursor < 1)
            {
                battle.guardCursor = BattleState::EscortRows;
            }

            return;

        case BattleState::TalkState:
            battle.orderedSkill = 0;
            battle.unk53BD48 = 0;
            tick();

            if (--battle.controlCursor < 1)
            {
                battle.controlCursor = battle.controlRows;
            }

            return;

        case BattleState::SkillListState:
            if (battle.specialCount == 0)
            {
                return;
            }

            if (--battle.specialRow < 1)
            {
                battle.specialRow = static_cast<i8>(battle.specialCount);
            }

            tick();
            battle.choiceReady = 1;
            return;

        case BattleState::ListState1B:
            if (--battle.roleListRow >= 1)
            {
                tick();
                battle.choiceReady = 1;
                return;
            }

            battle.roleListRow = battle.roleListEntries != 0 ? 1 : 0;
            battle.choiceReady = 1;

            if (--battle.roleListScroll < 0)
            {
                battle.roleListScroll = 0;
            }

            return;

        case BattleState::WaitState1E:
            if (--battle.roleListRow < 1)
            {
                battle.roleListRow = BattleState::MenuStepMost;
            }

            tick();
            battle.choiceReady = 1;
            return;

        default:
            return;
    }
}

// The command `command` (1-based) of the menu is enabled; command 0 reads the byte before the table in the original
// (taken as disabled here).
bool Game::CommandEnabled(i32 command) const
{
    const auto at = static_cast<std::size_t>(command - 1);
    return command >= 1 && at < this->battleState.commandEnabled.size() && this->battleState.commandEnabled[at] != 0;
}

// A 1-based place moved by `step`, wrapping at the end it moves towards only (0x00460C40: below 1 to `count`;
// 0x00461240: past `count` to 1). A place left past the other end by another count stays there.
void Game::StepWrapped(i32& place, int step, i32 count)
{
    place += step;

    if (step < 0 && place < 1)
    {
        place = count;
    }
    else if (step > 0 && place > count)
    {
        place = 1;
    }
}

// The aim of MenuUp (`step` -1) and MenuDown (1) in battle state 3 (inline in each); see MenuUp.
void Game::AimStep(int step)
{
    constexpr int kHangTries = 2;  // full cycles after which a search of the original would never end

    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;
    UnitRect rect;
    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);

    auto markRole = [this, &battle]
    {
        for (std::size_t panel = 0; panel < static_cast<std::size_t>(Party::Roles); ++panel)
        {
            this->battleRoles[panel].SetAC0(0);
            this->battleHud.portraitHighlight[panel] = 0;
        }

        this->battleRoles[static_cast<std::size_t>(battle.aimTarget - 1)].SetAC0(1);
        battle.choiceReady = 1;
        battle.unk53C49C = 1;
    };

    // The original checks role `role` - 1 (role 0: the memory before the roles; here neither forced nor guarding).
    auto selectable = [this](i32 role)
    {
        if (role < 1)
        {
            return true;
        }

        const BattleRole& checked = this->battleRoles[static_cast<std::size_t>(role - 1)];
        return checked.autoControl != 1 && checked.guestControl != 1 && !checked.IsGuarding();
    };

    if (battle.pendingOrders[unit].atParty != 0)
    {
        const auto partyRoles = static_cast<i32>(battle.roleCount - battle.escortCount - battle.guestCount);

        if (partyRoles >= static_cast<i32>(Party::Roles))
        {
            int tries = 0;

            while (true)
            {
                StepWrapped(battle.orderStep, step, partyRoles);

                if (++tries > static_cast<int>(BattleState::RoleCycle.size()) * kHangTries ||
                    battle.orderStep >= static_cast<i32>(BattleState::RoleCycle.size()))
                {
                    Hang();
                }

                battle.actingEnemy = BattleState::RoleCycle[static_cast<std::size_t>(battle.orderStep)];

                if (selectable(battle.actingEnemy))
                {
                    break;
                }
            }

            this->battleRoles[static_cast<std::size_t>(battle.actingEnemy)].GetShadowRect(services, rect);
            battle.aimTarget = battle.actingEnemy + 1;
            battle.actingEnemy = 0;
            markRole();
            return;
        }

        int tries = 0;

        do
        {
            StepWrapped(battle.aimTarget, step, static_cast<i32>(battle.roleCount));

            if (++tries > static_cast<int>(BattleState::RoleUnits) * kHangTries)
            {
                Hang();
            }
        } while (!selectable(battle.aimTarget));

        this->battleRoles[static_cast<std::size_t>(battle.aimTarget - 1)].GetShadowRect(services, rect);
        markRole();
        return;
    }

    StepWrapped(battle.orderStep, step, static_cast<i32>(battle.enemyCount));
    int tries = 0;

    for (battle.actingEnemy = battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)];
         this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated();
         battle.actingEnemy = battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)])
    {
        StepWrapped(battle.orderStep, step, static_cast<i32>(battle.enemyCount));

        // The original loops for ever when every enemy is down.
        if (++tries > BattleState::Enemies)
        {
            Hang();
        }
    }

    this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].GetShadowRect(services, rect);

    for (u32 enemy = 0; enemy < battle.enemyCount; ++enemy)
    {
        this->battleEnemies[enemy].SetAC0(0);
    }

    this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].SetAC0(1);
    battle.choiceReady = 1;
    battle.unk53C49C = 1;
    battle.aimTarget = battle.actingEnemy + 1;
}

// swd32.exe 0x00461240: the down key of the battle menu, as MenuUp the other way: 1 moves the command down (past the
// last accessory command to 1); 2, 4 and 0x1B move the list cursor down to the seventh row, then scroll, stopping at
// the end of the list (state 4 keeps the list for role listRole); 5 cycles 1..2; 7, 8 and 0x1E cycle forward;
// 3 moves the aim forward.
void Game::MenuDown()
{
    BattleState& battle = this->battleState;
    battle.mouseMode = 0;

    auto tick = [this]
    {
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
    };

    // The list cursor of states 2, 4 and 0x1B (inline in the original): false when it stopped at the end.
    auto listDown = [](i32& cursor, i32& scroll, i32 entries)
    {
        if (++cursor <= BattleState::ListRowsShown)
        {
            if (cursor <= entries)
            {
                return true;
            }

            cursor = entries;
            return false;
        }

        cursor = BattleState::ListRowsShown;

        if (++scroll + BattleState::ListRowsShown <= entries)
        {
            return true;
        }

        scroll = entries - BattleState::ListRowsShown;

        return false;
    };

    switch (battle.result)
    {
        case BattleState::MenuState:
        {
            if (battle.menuCommand > kLastMenuCommand)
            {
                battle.menuCommand = 1;
                return;
            }

            tick();
            i32 command = battle.menuCommand + 1;
            battle.menuCommand = command;

            if (this->CommandEnabled(command))
            {
                battle.choiceReady = 1;
                return;
            }

            do
            {
                if (++command > battle.listedCommands + BattleState::MenuFixedCommands)
                {
                    command = 1;
                }
            } while (!this->CommandEnabled(command));

            battle.choiceReady = 1;
            battle.menuCommand = command;
            return;
        }

        case BattleState::ListState2:
            if (listDown(battle.pageListRow, battle.listScroll, static_cast<i8>(battle.listEntries)))
            {
                tick();
            }

            battle.choiceReady = 1;
            return;

        case BattleState::TargetState:
            if (battle.unk53BF88 == 1)
            {
                return;
            }

            tick();
            this->AimStep(1);
            return;

        case BattleState::ListState4:
            if (listDown(battle.roleListRow, battle.roleListScroll, battle.roleListEntries))
            {
                tick();
            }

            battle.roleListRows[static_cast<std::size_t>(battle.listRole)] = battle.roleListRow;
            battle.roleListScrolls[static_cast<std::size_t>(battle.listRole)] = battle.roleListScroll;
            battle.choiceReady = 1;
            return;

        case BattleState::WaitState5:
            tick();

            if (++battle.guardCursor > BattleState::EscortRows)
            {
                battle.guardCursor = 1;
            }

            return;

        case BattleState::TalkState:
            battle.orderedSkill = 0;
            battle.unk53BD48 = 0;
            tick();

            if (++battle.controlCursor > battle.controlRows)
            {
                battle.controlCursor = 1;
            }

            return;

        case BattleState::SkillListState:
            if (battle.specialCount == 0)
            {
                return;
            }

            if (++battle.specialRow > static_cast<i8>(battle.specialCount))
            {
                battle.specialRow = 1;
            }

            tick();
            battle.choiceReady = 1;
            return;

        case BattleState::ListState1B:
            if (listDown(battle.roleListRow, battle.roleListScroll, battle.roleListEntries))
            {
                tick();
            }

            battle.choiceReady = 1;
            return;

        case BattleState::WaitState1E:
            if (++battle.roleListRow > BattleState::MenuStepMost)
            {
                battle.roleListRow = 1;
            }

            tick();
            battle.choiceReady = 1;
            return;

        default:
            return;
    }
}

// swd32.exe 0x00464270: the battle menu of a frame (not in battle state 0x67; without a current unit only in the auto
// battle). A held current role drops its command and gives the panel to the next role in roleOrder not held; one
// that may not act (StatusBit5Or8) takes its turn at once. By battle state: 1 the command menu with the role's name
// over the tall gauge (grown for six frames at the pointer, or at kMenuHome after kMenuIdleFrames or with the pointer
// near the edge), 2, 4, 8, 0x1B and 0x1E the lists (with a scroll bar past seven rows), 3 the aim pointers, 5 the
// 佈置護駕 panel, 6 the retreat, 7 the 控制 menu.
void Game::DrawBattleMenu()
{
    constexpr int kListX = 0xE0;
    constexpr int kListY = 0x7E;
    constexpr int kSpellListX = 0xE8;
    constexpr int kSpellListY = 0x86;
    constexpr i32 kListGrown = 7;
    constexpr i32 kListOpened = 0xA;
    constexpr u16 kListScrollBar = 0x232A;
    constexpr int kSpellScrollX = 0x190;
    constexpr int kItemScrollX = 0x19E;
    constexpr int kThrowScrollX = 0x192;
    constexpr int kListScrollY = 0x9E;
    constexpr int kListScrollRows = 4;
    constexpr int kEscortListX = 0xC4;
    constexpr int kEscortListY = 0xCE;
    constexpr int kControlMenuX = 0xC;
    constexpr int kControlMenuY = 8;

    BattleState& battle = this->battleState;
    BattleHud& hud = this->battleHud;

    if (battle.result == BattleState::BattleLostState || (battle.currentUnit == 0 && battle.autoBattle != 1))
    {
        return;
    }

    // Without a current unit (the auto battle) the original reads the role 8 before the first: taken as neither held
    // nor kept from acting.
    auto currentRole = [this, &battle]() -> BattleRole*
    {
        if (battle.currentUnit < BattleState::FirstRoleUnit)
        {
            return nullptr;
        }

        return &this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    };

    i32 nameIndex = battle.currentUnit - BattleState::FirstRoleUnit;

    if (BattleRole* role = currentRole(); role != nullptr && role->IsHeldOrHolding() == 1)
    {
        battle.listName = {};
        battle.result = 0;
        battle.unk53BFC4 = 0;
        battle.unk53BFC0 = 0;
        battle.unk53BFC8 = 0;
        battle.unk53BFB0 = 0;
        battle.unk53C49C = 1;
        battle.listRows = BattleState::ListRows;
        role->CancelCommand();

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            this->battleEnemies[index].SetAC0(0);
        }

        nameIndex = 0;

        for (; nameIndex < static_cast<i32>(battle.roleCount) - 1; ++nameIndex)
        {
            i32& next = battle.roleOrder[static_cast<std::size_t>(nameIndex)];
            const i32 unit = next;

            if (unit == 0)
            {
                next = battle.currentUnit;
                battle.currentUnit = 0;
                break;
            }

            if (this->battleRoles[static_cast<std::size_t>(unit - BattleState::FirstRoleUnit)].IsHeldOrHolding() != 1)
            {
                next = battle.currentUnit;
                battle.currentUnit = unit;
                break;
            }
        }
    }

    if (BattleRole* role = currentRole(); role != nullptr && role->StatusBit5Or8() == 1)
    {
        this->StartRoleTurn(battle.currentUnit);
        battle.currentUnit = 0;
    }

    battle.unk53BF5C = 1;

    auto listDrawn = [&battle]
    {
        battle.unk53BFC4 = 1;
        battle.unk53BFC0 = 1;
    };

    auto scrollBar = [&battle, &hud](i32 count, i32 first, int x)
    {
        hud.scrollCount = count;
        hud.scrollFirst = first;

        if (count > BattleState::ListRowsShown)
        {
            hud.DrawScrollBar(
                kListScrollBar,
                x,
                kListScrollY,
                kListScrollRows,
                battle.thumbDragOffset,
                battle.pressedScrollPart
            );
        }
    };

    switch (battle.result)
    {
        case BattleState::MenuState:
            if (battle.currentUnit != 0)
            {
                this->DrawCommandPanel(nameIndex);
            }

            return;

        case BattleState::ListState2:
            battle.unk53BFC8 = 1;
            this->DrawListTabs(kListX, kListY);

            if (battle.menuGrow == kListGrown && battle.listPanelFrames == kListOpened)
            {
                this->DrawSpellList(kSpellListX, kSpellListY, battle.pageListRow, battle.listScroll);
                scrollBar(static_cast<i8>(battle.listEntries), battle.listScroll, kSpellScrollX);
            }

            listDrawn();
            return;

        case BattleState::TargetState:
            this->DrawAimPointers();
            return;

        case BattleState::ListState4:
            battle.unk53BFC8 = 1;
            this->DrawItemList(kListX, kListY, battle.roleListRow, battle.roleListScroll);
            scrollBar(battle.roleListEntries, battle.roleListScroll, kItemScrollX);
            listDrawn();
            return;

        case BattleState::WaitState5:
            this->DrawEscortList(kEscortListX, kEscortListY);
            return;

        case BattleState::LeaveState:
            if (battle.roleActing == 0 && battle.hitsAllRoles == 0)
            {
                battle.unk53BF1C |= BattleState::RetreatMark;
                battle.unk53BFC0 = 1;
                battle.unk53BFC4 = 1;
                battle.result = 0;
                battle.currentUnit = 0;
            }

            return;

        case BattleState::TalkState:
            this->DrawControlMenu(battle.menuX + kControlMenuX, battle.menuY + kControlMenuY, battle.controlCursor);
            listDrawn();
            return;

        case BattleState::SkillListState:
            battle.unk53BFC8 = 1;
            this->DrawSpecialList(kListX, kListY, battle.specialRow);
            listDrawn();
            return;

        case BattleState::ListState1B:
            battle.unk53BFC8 = 1;
            this->DrawThrowList(kListX, kListY, battle.roleListRow, battle.roleListScroll);
            scrollBar(battle.roleListEntries, battle.roleListScroll, kThrowScrollX);
            listDrawn();
            return;

        case BattleState::WaitState1E:
            battle.unk53BFC8 = 1;
            this->DrawRefineList(kListX, kListY, battle.roleListRow);
            listDrawn();
            return;

        default:
            return;
    }
}

// Battle state 1 of DrawBattleMenu (inline in the original): the tall gauge grows for six frames (menuGrow) from
// the pointer, then the name of party role nameIndex (the role whose panel it is, or the step of the panel handed
// on) and the command menu.
void Game::DrawCommandPanel(i32 nameIndex)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawCommandPanelAdvance(nameIndex, scene);
    scene.Show(this->battleServices);
}

// Battle state 3 of DrawBattleMenu (inline in the original). Aiming at every unit (unk53BF88), a pointer over each
// role standing (for a command at the party) or each enemy standing (the rebuild: at its middle). Otherwise a
// defeated aimed enemy passes the aim on through enemyOrder (state 1 when none stands), and the pointer marks the
// aimed role or enemy (turnPointer 0: the refusing pointer; command 6 refuses an enemy not a small machine), with the
// name tag while choiceReady.
void Game::DrawAimPointers()
{
    constexpr int kRoleAimDrop = 0xA;
    constexpr int kTargetTagX = 0xC;
    constexpr int kTargetTagY = 0xE;

    BattleState& battle = this->battleState;
    BattleHud& hud = this->battleHud;
    this->mediumFont.SetAdvance(TextFont::DefaultGlyphSize);

    // Without a current unit (the auto battle) the original reads the order before the first: taken as aiming at
    // the enemies.
    const bool atParty =
        battle.currentUnit >= BattleState::FirstRoleUnit &&
        battle.pendingOrders[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)].atParty != 0;
    UnitRect rect;

    if (battle.unk53BF88 == 1)
    {
        if (atParty)
        {
            for (u32 index = 0; index < battle.roleCount; ++index)
            {
                BattleRole& role = this->battleRoles[index];

                if (role.autoControl != 1 && role.guestControl != 1 && role.StatusBit13() == 0)
                {
                    role.GetShadowRect(this->battleServices, rect);
                    role.SetAC0(1);
                    hud.DrawSlotAnimation(
                        BattleState::TurnPointer,
                        static_cast<int>(index),
                        rect.x + (rect.width >> 1),
                        rect.y + (rect.height >> 1)
                    );
                }
            }

            return;
        }

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            BattleEnemy& enemy = this->battleEnemies[index];

            if (enemy.IsDefeated())
            {
                continue;
            }

            enemy.GetShadowRect(this->battleServices, rect);
            enemy.SetAC0(1);
            enemy.GetOffset(battle.unk53BF4A, battle.unk53BF4E);
            // The original draws the pointer at the enemy's anchor when it has one, off the enemy for some (below a
            // floating one); the rebuild draws it at the middle as for a single enemy (deviations.md).
            hud.DrawSlotAnimation(
                BattleState::TurnPointer,
                static_cast<int>(index),
                rect.x + (rect.width >> 1),
                rect.y + (rect.height >> 1)
            );
        }

        return;
    }

    if (!atParty && this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
    {
        u32 tries = 0;

        while (true)
        {
            if (++battle.orderStep > static_cast<i32>(battle.enemyCount))
            {
                battle.orderStep = 1;
            }

            battle.actingEnemy = battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)];
            battle.aimTarget = battle.actingEnemy + 1;

            if (++tries >= battle.enemyCount)
            {
                battle.result = BattleState::MenuState;
                break;
            }

            if (!this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
            {
                break;
            }
        }
    }

    if (battle.aimTarget == -1)
    {
        return;
    }

    if (battle.mouseMode == 0)
    {
        battle.unk53BF4E = 0;
        battle.unk53BF4A = 0;

        if (atParty)
        {
            const auto aimed = static_cast<std::size_t>(battle.aimTarget - 1);

            if (aimed < this->battleRoles.size())
            {
                BattleRole& role = this->battleRoles[aimed];
                role.GetShadowRect(this->battleServices, rect);
                role.GetOffset(battle.unk53BF4A, battle.unk53BF4E);
                role.SetAC0(1);
                battle.unk53BF4E = static_cast<u16>(battle.unk53BF4E + kRoleAimDrop);
            }
        }
        else
        {
            BattleEnemy& enemy = this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)];
            enemy.SetAC0(1);
            enemy.GetShadowRect(this->battleServices, rect);
            enemy.GetOffset(battle.unk53BF4A, battle.unk53BF4E);
            battle.aimTarget = battle.actingEnemy + 1;

            if (battle.menuCommand == BattleState::RefineMenuCommand)
            {
                battle.turnPointer = enemy.IsSmallMachine() ? 1 : 0;
            }
        }

        hud.DrawSlotAnimation(
            battle.turnPointer == 0 ? BattleState::NoTurnPointer : BattleState::TurnPointer,
            0,
            rect.x + (rect.width >> 1),
            rect.y + (rect.height >> 1)
        );
    }

    if (battle.choiceReady == 1)
    {
        this->DrawTargetTag(kTargetTagX, kTargetTagY);
    }
}

}  // namespace swd3
