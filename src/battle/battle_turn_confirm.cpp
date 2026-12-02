#include "battle/smooth/smooth_turn.h"
#include "core/log.h"
#include "game/game.h"
#include "item/item_list.h"
#include "platform/display.h"

namespace swd3
{

namespace
{

constexpr u16 kNoObjectKind = 0xFFFF;
constexpr i16 kRefusalMessageFrames = 0x14;
constexpr i32 kEscortOrder = 0xF;
constexpr i16 kEscortX = 0x12C;
constexpr i16 kFirstEscortY = 0x10E;

}  // namespace

// swd32.exe 0x00462740: the confirm key of the battle menu (while unk53BF5C), by battle state: 1 takes the menu
// command; 2, 4, 8, 0x1B and 0x1E take a list entry; 3 takes the aimed unit and ends the role's choice; 5 places an
// escort; 7 answers the talk; 0x62..0x71 step the end of the battle (the messages wait out endFrames frames);
// 0xC8 closes the menu.
void Game::MenuConfirm()
{
    BattleState& battle = this->battleState;

    if (battle.unk53BF5C != 1)
    {
        return;
    }

    battle.unk53BFB0 = 0;

    switch (battle.result)
    {
        case BattleState::MenuState:
            this->ConfirmCommand();
            return;

        case BattleState::ListState2:
            this->ConfirmSpell();
            return;

        case BattleState::TargetState:
            this->ConfirmTarget();
            return;

        case BattleState::ListState4:
            this->ConfirmItem();
            return;

        case BattleState::WaitState5:
            this->ConfirmEscort();
            return;

        case BattleState::TalkState:
            this->ConfirmTalk();
            return;

        case BattleState::SkillListState:
            this->ConfirmSpecial();
            return;

        case BattleState::ListState1B:
            this->ConfirmThrow();
            return;

        case BattleState::WaitState1E:
            this->ConfirmRefine();
            return;

        default:
            this->ConfirmEnd();
            return;
    }
}

// The order of the current role as its command sets it (inline in 0x00462740): the speed of its act, the act's flag 1
// (unk53BFF0 and the order's unk08); 1 when the act's flag 0 is set (the command aims at the party).
bool Game::PrepareOrder()
{
    BattleState& battle = this->battleState;
    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    BattleRole& role = this->battleRoles[unit];
    PendingOrder& order = battle.pendingOrders[unit];
    order.unk0C = static_cast<u16>(role.ActSpeed());
    order.unk0E = 0;
    battle.unk53BFF0 = 0;

    if (role.AllAtOnce() == 1)
    {
        battle.unk53BFF0 = 1;
        order.allAtOnce = 1;
    }

    battle.unk53BF88 = 0;
    return role.TargetsAll() == 1;
}

// The aim at the party of a chosen command (inline in 0x00462740): fewer than four party roles aim at the role
// itself (marked, unless the pointer aims), otherwise the next role in RoleCycle.
void Game::AimAtParty()
{
    BattleState& battle = this->battleState;
    const auto partyRoles = static_cast<i32>(battle.roleCount - battle.escortCount - battle.guestCount);

    if (partyRoles >= static_cast<i32>(Party::Roles))
    {
        this->NextRoleTurn();
        return;
    }

    battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);

    if (battle.mouseMode == 0)
    {
        BattleRole& role = this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
        role.SetAC0(1);
        UnitRect rect;
        role.GetShadowRect(this->battleServices, rect);
        battle.choiceReady = 1;
    }
}

// Battle state 3 opened from a list (inline in 0x00462740): the panels closed and the confirm held.
void Game::OpenTargets()
{
    BattleState& battle = this->battleState;
    battle.result = BattleState::TargetState;
    battle.listPanelFrames = 0;
    battle.menuGrow = 0;
    battle.listRows = BattleState::OpenListRows;
    this->controls.PressConfirm();
}

// The end of a role's choice (inline in 0x00462740): the choosing role becomes turnUnit and the menu closes.
void Game::EndChoice()
{
    BattleState& battle = this->battleState;
    battle.turnUnit = battle.currentUnit;
    battle.commandNames = {};
    battle.currentUnit = 0;
    battle.unk53BF60 = 1;
    battle.result = 0;
    battle.choiceReady = 0;
    battle.listedCommands = 0;
}

// Battle state 1 of MenuConfirm (once the menu has opened, menuGrow at least 6): the command (an accessory command
// its kind) opens its list, aims, or acts at once.
void Game::ConfirmCommand()
{
    constexpr i32 kFirstAccessoryMenuCommand = 6;
    constexpr int kListPointerX = 0x108;
    constexpr int kListPointerY = 0xB0;
    constexpr int kListMouseX = 0xF0;
    constexpr int kListMouseY = 0xC6;
    constexpr i32 kAimedCommand17 = 0x17;
    constexpr i32 kAimedCommand1D = 0x1D;
    constexpr i32 kAimedCommand1F = 0x1F;
    constexpr i32 kAimedCommand21 = 0x21;
    constexpr i32 kSelfCommand = 0x16;
    constexpr i32 kPartyAimCommand = 0x18;
    constexpr i32 kControlMark = 0x10;
    constexpr i32 kStealCommand = 0x1A;
    constexpr i32 kOnceCommand1C = 0x1C;
    constexpr i32 kOnceCommand20 = 0x20;
    constexpr i32 kOnceCommand22 = 0x22;
    constexpr i32 kOnceCommand23 = 0x23;
    constexpr i32 kOnceCommand24 = 0x24;

    BattleState& battle = this->battleState;

    if (battle.choiceReady == 0 || battle.menuGrow < BattleState::MenuOpened)
    {
        return;
    }

    i32 command = battle.menuCommand;
    // Diagnostics (auto combo)
    LogDiagnostic(
        u8"COMBODIAG confirm command: unit=%d menu=%d kind=%d auto=%d mouse=%d",
        battle.currentUnit,
        command,
        command >= kFirstAccessoryMenuCommand &&
                static_cast<std::size_t>(command - kFirstAccessoryMenuCommand) < battle.commandKinds.size()
            ? static_cast<i32>(battle.commandKinds[static_cast<std::size_t>(command - kFirstAccessoryMenuCommand)])
            : -1,
        battle.autoBattle,
        this->input.KeyboardInUse() ? 0 : 1
    );
    battle.choiceReady = 0;
    battle.unk53BF88 = 0;
    battle.unk53BFF0 = 0;
    battle.unk53C49C = 1;
    battle.listReturnCommand = command;

    if (command >= kFirstAccessoryMenuCommand)
    {
        const auto at = static_cast<std::size_t>(command - kFirstAccessoryMenuCommand);

        if (at < battle.commandKinds.size() && battle.commandKinds[at] != 0)
        {
            command = battle.commandKinds[at];
            battle.menuCommand = command;
        }
    }

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    BattleRole& role = this->battleRoles[unit];

    auto aimedEnemy = [&battle]
    {
        return battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)];
    };

    auto openList = [this, &battle, &aimedEnemy](i32 state)
    {
        battle.result = state;
        battle.choiceReady = 1;
        this->display.WarpPointer(kListPointerX, kListPointerY);
        battle.actingEnemy = aimedEnemy();
        this->input.SetMousePosition(kListMouseX, kListMouseY);
    };

    auto actAtOnce = [this, &battle, &role, unit](i32 order)
    {
        battle.turnCommand = order;
        battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = order;
        role.SetTarget(1);
        battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);
        battle.pendingOrders[unit].atParty = 1;
        this->EndChoice();
    };

    switch (command)
    {
        case BattleState::AttackCommand:
            battle.result = BattleState::TargetState;
            battle.actingEnemy = aimedEnemy();
            break;

        case BattleState::SpellCommand:
            battle.listPanelFrames = 0;
            battle.menuGrow = 0;
            battle.listRows = BattleState::OpenListRows;
            battle.listScroll = 0;
            openList(BattleState::ListState2);
            break;

        case BattleState::ItemCommand:
            battle.roleListRow = 1;
            battle.roleListScroll = 0;
            openList(BattleState::ListState4);
            break;

        case BattleState::SkillCommand:
            battle.specialRow = 1;
            openList(BattleState::SkillListState);
            break;

        case BattleState::GuardCommand:
            battle.turnCommand = command;
            battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = command;
            role.ResetAfterGuard();
            role.SetTarget(1);
            battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);
            battle.pendingOrders[unit].atParty = 1;
            this->EndChoice();
            break;

        case BattleState::RefineMenuCommand:
        case BattleState::AimedCommand15:
        case kAimedCommand17:
        case kAimedCommand1D:
        case kAimedCommand1F:
        case kAimedCommand21:
            battle.result = BattleState::TargetState;
            break;

        case BattleState::LeaveCommand:
            battle.turnUnit = battle.currentUnit;
            battle.currentUnit = 0;
            battle.result = BattleState::LeaveState;
            break;

        case kSelfCommand:
            battle.turnCommand = command;
            battle.result = 0;
            battle.choiceReady = 1;
            battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = command;
            role.SetTarget(1);
            battle.commandNames[0] = {};
            battle.turnUnit = battle.currentUnit;
            battle.commandNames[1] = {};
            battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);
            battle.currentUnit = 0;
            battle.unk53BF60 = 1;
            battle.choiceReady = 0;
            battle.commandNames[2] = {};
            battle.listedCommands = 0;
            break;

        case kPartyAimCommand:
            battle.result = BattleState::TargetState;
            battle.choiceReady = 1;
            battle.unk53BF88 = 1;
            break;

        case BattleState::ControlCommand:
            battle.unk53BCDC |= kControlMark;
            battle.result = BattleState::TargetState;
            break;

        case kStealCommand:
            battle.result = BattleState::TargetState;
            battle.timingPress = 0;
            break;

        case BattleState::ListState1B:
            battle.result = BattleState::ListState1B;
            battle.roleListRow = 1;
            battle.roleListScroll = 0;
            this->input.SetMousePosition(kListMouseX, kListMouseY);
            break;

        case kOnceCommand1C:
        case kOnceCommand20:
        case kOnceCommand22:
        case kOnceCommand23:
        case kOnceCommand24:
            actAtOnce(command);
            break;

        case BattleState::WaitState1E:
            battle.result = BattleState::WaitState1E;
            battle.roleListRow = 1;
            this->input.SetMousePosition(kListMouseX, kListMouseY);
            break;

        default:
            break;
    }

    if (battle.mouseMode == 0 && battle.result == BattleState::TargetState)
    {
        this->NextEnemyTurn();
    }

    this->controls.PressConfirm();
    battle.listRows = BattleState::OpenListRows;
    battle.listPanelFrames = 0;
    battle.menuGrow = 0;
}

// Battle state 2 of MenuConfirm: a page tab under the pointer opens its page; otherwise the chosen spell (affordable)
// becomes the command and its target is chosen: the party (a spell of the act's flag 0 aims at the whole party),
// or the enemies.
void Game::ConfirmSpell()
{
    BattleState& battle = this->battleState;

    if (battle.hoverPageTab != -1)
    {
        battle.listPage = battle.hoverPageTab;
        battle.hoverPageTab = -1;
        battle.pageListRow = 1;
        battle.listScroll = 0;
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
        return;
    }

    if (battle.choiceReady == 0)
    {
        return;
    }

    battle.choiceReady = 0;

    if (battle.pressedScrollPart != 0 || battle.hoverScrollPart != 0 || battle.specialCursor == 0 ||
        battle.currentUnit == 0)
    {
        return;
    }

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    BattleRole& role = this->battleRoles[unit];

    if (role.CanPaySkill(this->battleServices, battle.listPage, battle.specialCursor) == 0)
    {
        return;
    }

    u32 act = static_cast<u32>(battle.unk4FE5D4[unit]);
    const u16 kind = role.SelectSkill(this->database, battle.listPage, 0, battle.specialCursor, act);
    battle.unk4FE5D4[unit] = static_cast<i32>(act);
    PendingOrder& order = battle.pendingOrders[unit];

    if (this->PrepareOrder())
    {
        battle.unk53BF88 = 1;
        battle.choiceReady = 1;
        battle.aimTarget = static_cast<i32>(battle.enemyCount);

        if (battle.listPage == BattleState::HealPage || kind == 0)
        {
            battle.gathersParty = 1;
            order.atParty = 1;
        }

        this->OpenTargets();
        return;
    }

    if (battle.listPage != 0)
    {
        order.atParty = kind == 0 ? 1 : 0;

        if (order.atParty == 1)
        {
            this->AimAtParty();
            this->OpenTargets();
            return;
        }
    }

    if (battle.mouseMode == 0)
    {
        this->NextEnemyTurn();
    }

    this->OpenTargets();
}

// Battle state 3 of MenuConfirm: the aimed unit taken (not for menu command 6 when turnPointer refuses: the refusal
// sound): the order is the menu command, the role's choice ends, every unit is unmarked and the lists reset. Command
// 0x1E throws the chosen object (state 0xD when it lands, a talisman paper back otherwise); a guard command takes
// its stamina; the auto battle remembers the aim.
void Game::ConfirmTarget()
{
    constexpr i32 kThrowOrder = 0xD;

    BattleState& battle = this->battleState;

    if (battle.aimTarget == -1 || (battle.currentUnit == 0 && battle.autoBattle == 0))
    {
        return;
    }

    if (battle.menuCommand == BattleState::RefineMenuCommand && battle.turnPointer == 0)
    {
        this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
        return;
    }

    if (battle.choiceReady == 0)
    {
        battle.choiceReady = battle.mouseMode == 0 ? 1 : 0;
        return;
    }

    // Diagnostics (auto combo)
    LogDiagnostic(
        u8"COMBODIAG confirm target: unit=%d menu=%d auto=%d aim=%d",
        battle.currentUnit,
        battle.menuCommand,
        battle.autoBattle,
        battle.aimTarget
    );

    // The rebuild's auto combo (deviations.md): an attack aimed in the auto battle by a role that can use 連擊 (the
    // aim may have been opened by the auto battle's key before the role's turn came).
    if (battle.autoBattle == 1 && battle.menuCommand == 1 && this->AutoCombo(battle.currentUnit))
    {
        battle.menuCommand = BattleState::AimedCommand15;
    }

    battle.turnCommand = battle.menuCommand;
    battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = battle.menuCommand;
    battle.turnUnit = battle.currentUnit;
    battle.currentUnit = 0;
    battle.unk53BF60 = 1;

    // In the auto battle without a current unit the original works on the role 8 before the first and its order
    // before the orders: those calls and writes are left out, the rest done.
    const bool hasRole = battle.turnUnit >= BattleState::FirstRoleUnit;
    const auto unit = hasRole ? static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit) : 0;
    BattleRole* role = hasRole ? &this->battleRoles[unit] : nullptr;

    if (role != nullptr)
    {
        role->SetTarget(1);
    }

    battle.result = 0;
    battle.mouseMode = 0;
    battle.choiceReady = 0;

    if (battle.unk53BF88 == 1)
    {
        if (role != nullptr)
        {
            battle.pendingOrders[unit].targetsAll = 1;
            battle.pendingOrders[unit].targetCount = 0;
        }

        battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = battle.turnCommand;
    }

    if (battle.menuCommand == BattleState::WaitState1E)
    {
        battle.turnCommand = BattleState::ItemCommand;
        battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = BattleState::ItemCommand;

        if (role != nullptr)
        {
            role->UseSelectedItem();
        }

        if (role != nullptr && role->Word2A86Bit13() == 1)
        {
            battle.turnCommand = kThrowOrder;
            battle.unk53C01C = 1;
            battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = kThrowOrder;
            ++battle.unk53C4B0;
        }
        else
        {
            AddOneItem(this->party.inventory, BattleState::ThrownObject, 0, this->database);
        }
    }
    else if (battle.turnCommand == BattleState::SkillCommand && role != nullptr)
    {
        role->TakeCommand2F18();
    }

    if (battle.menuCommand == BattleState::ListState1B)
    {
        battle.roleListRow = 1;
        battle.roleListScroll = 0;
    }

    for (u32 index = 0; index < battle.enemyCount; ++index)
    {
        this->battleEnemies[index].SetAC0(0);
    }

    for (std::size_t panel = 0; panel < static_cast<std::size_t>(Party::Roles); ++panel)
    {
        this->battleRoles[panel].SetAC0(0);
        this->battleHud.portraitHighlight[panel] = 0;
    }

    battle.listPanelFrames = 0;
    battle.menuGrow = 0;
    this->battleHud.scrollCount = 0;
    battle.roleListRow = 1;
    battle.unk53BFC0 = 0;
    battle.unk53BFC4 = 0;
    battle.unk53BFC8 = 0;
    this->controls.PressConfirm();

    if (battle.autoBattle == 1)
    {
        if (role != nullptr && role->MarkBit1() == 1)
        {
            battle.turnCommand = BattleState::GuardCommand;
            battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = BattleState::GuardCommand;
            role->ResetAfterGuard();
            role->SetTarget(1);
            battle.pendingOrders[unit].atParty = 1;
        }

        battle.autoTarget = battle.aimTarget;
    }

    battle.commandNames = {};
    battle.listedCommands = 0;
}

// Battle state 4 of MenuConfirm: a role tab under the pointer opens its list; otherwise the chosen object becomes the
// command: an escort object calls its escort (refused while one is being called; with escorts out it opens the 佈置護駕
// panel; else the escort comes at once), others choose their target as ConfirmSpell; a refused object shows
// 體力點數不夠!! (categories 0, 2, 3) with the refusal sound.
void Game::ConfirmItem()
{
    constexpr i32 kItemCategory3 = 3;
    static constexpr std::u8string_view kStaminaShort = u8"體力點數不夠!!";  // swd32.exe 0x004A7990

    BattleState& battle = this->battleState;

    if (battle.hoverRoleTab != -1)
    {
        battle.listRole = battle.hoverRoleTab;
        battle.hoverRoleTab = -1;
        battle.roleListRow = 1;
        battle.roleListScroll = 0;
        this->audio.PlaySound(SoundEffects::MoveSound, this->config.soundVolume);
        return;
    }

    if (battle.choiceReady == 0)
    {
        return;
    }

    battle.choiceReady = 0;

    if (battle.pressedScrollPart != 0 || battle.hoverScrollPart != 0 || battle.currentUnit == 0)
    {
        return;
    }

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    BattleRole& role = this->battleRoles[unit];
    u16 kind = kNoObjectKind;
    u32 act = static_cast<u32>(battle.unk4FE5D4[unit]);
    const int chosen = role.SelectObject(this->database, this->errors, battle.listRole, battle.listCursor, act, kind);
    battle.unk4FE5D4[unit] = static_cast<i32>(act);

    if (chosen == 0)
    {
        const i32 category = battle.listRole;

        if (category == kItemCategory3 || category == 0 || category == BattleState::HealPage)
        {
            if (kind == kNoObjectKind)
            {
                return;
            }

            this->battleMessages.Add(
                BattleState::RefusalMessageX,
                BattleState::RefusalMessageY,
                kRefusalMessageFrames,
                kStaminaShort,
                BattleState::RefusalMessageFlags
            );
        }

        this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
        return;
    }

    if (role.Word2A86Bit12() == 1)
    {
        this->CallEscort(role);
        return;
    }

    PendingOrder& order = battle.pendingOrders[unit];

    if (this->PrepareOrder())
    {
        battle.aimTarget = static_cast<i32>(battle.enemyCount);
        battle.unk53BF88 = 1;
        battle.choiceReady = 1;
        order.atParty = 0;

        if (battle.listRole == BattleState::HealPage)
        {
            order.atParty = 1;
            battle.gathersParty = 1;
        }

        if (kind == 0)
        {
            order.atParty = 1;
        }

        battle.result = BattleState::TargetState;
        this->controls.PressConfirm();
        return;
    }

    if (battle.listRole != 0)
    {
        order.atParty = kind == 0 ? 1 : 0;

        if (order.atParty == 1)
        {
            const auto partyRoles = static_cast<i32>(battle.roleCount - battle.escortCount - battle.guestCount);

            if (partyRoles >= static_cast<i32>(Party::Roles))
            {
                this->NextRoleTurn();
            }
            else
            {
                battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);

                if (battle.mouseMode == 0)
                {
                    role.SetAC0(1);
                    UnitRect rect;
                    role.GetShadowRect(this->battleServices, rect);
                    battle.choiceReady = 1;
                }
            }

            battle.result = BattleState::TargetState;
            this->controls.PressConfirm();
            return;
        }
    }

    if (battle.mouseMode == 0)
    {
        this->NextEnemyTurn();
    }

    battle.result = BattleState::TargetState;
    this->controls.PressConfirm();
}

// An escort object of ConfirmItem (inline in the original); see ConfirmItem. The escort comes at once: the order 0xF
// and the role's choice ends, its object held back (returned item 1) and the escort placed after the roles.
void Game::CallEscort(BattleRole& role)
{
    static constexpr std::u8string_view kEscortCalling = u8"護駕召喚中!!";  // swd32.exe 0x004A7980

    BattleState& battle = this->battleState;

    if (battle.callingEscort != 0)
    {
        this->battleMessages.Add(
            BattleState::RefusalMessageX,
            BattleState::RefusalMessageY,
            kRefusalMessageFrames,
            kEscortCalling,
            BattleState::RefusalMessageFlags
        );
        this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
        return;
    }

    if (battle.escortCount != 0)
    {
        battle.result = BattleState::WaitState5;
        battle.guardCursor = battle.escortCount == BattleState::EscortRows ? 1 : BattleState::EscortRows;
        return;
    }

    battle.turnCommand = kEscortOrder;
    battle.turnUnit = battle.currentUnit;
    battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = kEscortOrder;
    battle.currentUnit = 0;
    battle.unk53BF60 = 1;
    this->battleRoles[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)].SetTarget(1);
    battle.result = 0;
    battle.mouseMode = 0;
    battle.choiceReady = 0;
    battle.listPanelFrames = 0;
    battle.menuGrow = 0;
    battle.unk53BFC0 = 0;
    battle.pendingOrders[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)].atParty = 1;
    battle.unk53BFC4 = 0;
    this->controls.PressConfirm();

    if (battle.autoBattle == 1)
    {
        battle.autoTarget = battle.aimTarget;
    }

    battle.commandNames = {};
    battle.listedCommands = 0;
    battle.callingEscort = role.UseSelectedItem();
    battle.SetReturnedItem(1, battle.callingEscort);

    // With every place taken the original writes the escort past the places.
    if (battle.roleCount >= battle.rolePlaces.size())
    {
        battle.callingEscort = static_cast<u16>(battle.roleCount);
        battle.escortCalled[static_cast<std::size_t>(battle.turnUnit)] = static_cast<u16>(battle.roleCount);
        return;
    }

    UnitPlacement& place = battle.rolePlaces[battle.roleCount];
    place.x = kEscortX;
    place.y = kFirstEscortY;
    place.actId = battle.callingEscort;
    place.kind = 1;

    if (battle.mirrored == 1)
    {
        place.x = static_cast<i16>(Display::Width - place.x);
    }

    battle.callingEscort = static_cast<u16>(battle.roleCount);
    battle.escortCalled[static_cast<std::size_t>(battle.turnUnit)] = static_cast<u16>(battle.roleCount);
}

// Battle state 5 of MenuConfirm: the escort object used takes the place of escort row guardCursor (an escort there
// gives its object back and marks UnkPanel4): row 1 the first place, row 2 the second; the order 0xF ends the
// role's choice and the units are measured again.
void Game::ConfirmEscort()
{
    constexpr i16 kSecondEscortY = 0x154;

    BattleState& battle = this->battleState;

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    battle.callingEscort = role.UseSelectedItem();
    battle.turnUnit = battle.currentUnit;
    battle.turnCommand = kEscortOrder;
    battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = kEscortOrder;
    battle.currentUnit = 0;
    battle.unk53BF60 = 1;
    role.SetTarget(1);
    battle.result = 0;
    battle.mouseMode = 0;
    battle.choiceReady = 0;
    battle.listPanelFrames = 0;
    battle.menuGrow = 0;
    battle.unk53BFC0 = 0;
    battle.pendingOrders[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)].atParty = 1;
    battle.unk53BFC4 = 0;
    this->controls.PressConfirm();
    const auto row =
        static_cast<std::size_t>(battle.guardCursor - battle.escortCount + static_cast<i32>(battle.roleCount) - 1);
    UnitPlacement& place = battle.rolePlaces[row];
    u16 placed = battle.callingEscort;

    auto replace = [this, &battle, &place](i16 y)
    {
        if (place.actId != 0)
        {
            AddOneItem(this->party.inventory, place.actId, 0, this->database);
            battle.panelFlags |= BattleState::UnkPanel4;
        }

        place.x = kEscortX;
        place.y = y;
        place.actId = battle.callingEscort;
        place.kind = 1;

        if (battle.mirrored == 1)
        {
            place.x = static_cast<i16>(Display::Width - place.x);
        }
    };

    if (battle.guardCursor == 1)
    {
        replace(kFirstEscortY);
        battle.SetReturnedItem(1, battle.callingEscort);
        placed = static_cast<u16>(row);
        battle.callingEscort = static_cast<u16>(row);
    }

    if (battle.guardCursor == BattleState::EscortRows)
    {
        replace(kSecondEscortY);
        battle.SetReturnedItem(BattleState::EscortRows, battle.callingEscort);
        placed = static_cast<u16>(row);
    }

    battle.commandNames = {};
    battle.callingEscort = 0;
    battle.escortCalled[static_cast<std::size_t>(battle.turnUnit)] = placed;
    battle.listedCommands = 0;
    this->MeasureUnits();
}

// Battle state 7 of MenuConfirm: the last answer (controlRows) ends the role's choice with order 0x63; the others aim
// at the enemies with command 0x19 (state 1 when every enemy is down).
void Game::ConfirmTalk()
{
    BattleState& battle = this->battleState;

    if (battle.controlCursor == battle.controlRows)
    {
        battle.turnCommand = BattleState::TalkOrder;
        this->controls.PressConfirm();
        this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)].SetTarget(1);
        battle.commandNames[0] = {};
        battle.unk53BF60 = 1;
        battle.aimTarget = battle.currentUnit - (BattleState::FirstRoleUnit - 1);
        battle.commandNames[1] = {};
        battle.turnUnit = battle.currentUnit;
        battle.currentUnit = 0;
        battle.choiceReady = 0;
        battle.result = 0;
        battle.listPanelFrames = 0;
        battle.menuGrow = 0;
        battle.listedCommands = 0;
        battle.listRows = BattleState::OpenListRows;
        battle.commandNames[2] = {};
        return;
    }

    battle.result = BattleState::TargetState;
    battle.menuCommand = BattleState::ControlCommand;

    if (this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
    {
        int tries = 0;

        while (true)
        {
            if (++battle.orderStep > static_cast<i32>(battle.enemyCount))
            {
                battle.orderStep = 1;
            }

            battle.actingEnemy = battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)];

            if (++tries >= static_cast<int>(battle.enemyCount))
            {
                break;
            }

            if (!this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
            {
                battle.choiceReady = 1;
                return;
            }
        }

        battle.result = BattleState::MenuState;
    }

    battle.choiceReady = 1;
}

// Battle state 8 of MenuConfirm: the chosen special skill becomes the command (aiming at the party with the act's
// flag 0, otherwise at the enemies).
void Game::ConfirmSpecial()
{
    BattleState& battle = this->battleState;

    if (battle.choiceReady == 0 || battle.currentUnit == 0)
    {
        return;
    }

    battle.choiceReady = 0;
    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    u32 act = static_cast<u32>(battle.unk4FE5D4[unit]);
    const u16 kind = this->battleRoles[unit].SelectSkill(this->database, 0, 1, battle.specialCursor, act);
    battle.unk4FE5D4[unit] = static_cast<i32>(act);

    if (kind == kNoObjectKind)
    {
        return;
    }

    if (this->PrepareOrder())
    {
        battle.unk53BF88 = 1;
        battle.choiceReady = 1;
        battle.aimTarget = static_cast<i32>(battle.enemyCount);
    }
    else if (battle.mouseMode == 0)
    {
        this->NextEnemyTurn();
    }

    this->OpenTargets();
}

// Battle state 0x1B of MenuConfirm: the chosen object of the 投擲 list becomes the command, aiming at the enemies.
void Game::ConfirmThrow()
{
    BattleState& battle = this->battleState;

    if (battle.choiceReady == 0)
    {
        return;
    }

    battle.choiceReady = 0;

    if (battle.pressedScrollPart != 0 || battle.hoverScrollPart != 0 || battle.currentUnit == 0)
    {
        return;
    }

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    u16 kind = 0;
    u32 act = static_cast<u32>(battle.unk4FE5D4[unit]);
    const int chosen =
        this->battleRoles[unit]
            .SelectObject(this->database, this->errors, BattleState::ThrowCategory, battle.listCursor, act, kind);
    battle.unk4FE5D4[unit] = static_cast<i32>(act);

    if (chosen == 0)
    {
        return;
    }

    if (battle.mouseMode == 0)
    {
        this->NextEnemyTurn();
    }

    battle.result = BattleState::TargetState;
    this->controls.PressConfirm();
}

// Battle state 0x1E of MenuConfirm: a 煉符 cell past the objects refuses; otherwise the chosen throwable becomes the
// command (as ConfirmSpecial); a refused one sounds the refusal.
void Game::ConfirmRefine()
{
    constexpr int kRefineCategory = 5;

    BattleState& battle = this->battleState;

    if (battle.choiceReady == 0 || battle.currentUnit == 0)
    {
        return;
    }

    battle.choiceReady = 0;

    if (battle.roleListRow > battle.roleListEntries)
    {
        this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
        return;
    }

    const auto unit = static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit);
    u16 kind = 0;
    u32 act = static_cast<u32>(battle.unk4FE5D4[unit]);
    const int chosen = this->battleRoles[unit]
                           .SelectObject(this->database, this->errors, kRefineCategory, battle.listCursor, act, kind);
    battle.unk4FE5D4[unit] = static_cast<i32>(act);

    if (chosen == 0)
    {
        this->audio.PlaySound(SoundEffects::RefusedSound, this->config.soundVolume);
        return;
    }

    if (this->PrepareOrder())
    {
        battle.unk53BF88 = 1;
        battle.choiceReady = 1;
        battle.aimTarget = static_cast<i32>(battle.enemyCount);
        battle.result = BattleState::TargetState;
        this->controls.PressConfirm();
        return;
    }

    if (battle.mouseMode == 0)
    {
        this->NextEnemyTurn();
    }

    battle.result = BattleState::TargetState;
    this->controls.PressConfirm();
}

// The end states of MenuConfirm (0x62..0x71, 0xC8): the messages of the end wait out endFrames frames, the level-up
// steps (0x65: a level-up shows 0x6E, a learned skill 0x6F; none ends), 0xC8 closes the menu and unmarks every unit.
void Game::ConfirmEnd()
{
    constexpr i32 kCloseMenuState = 0xC8;
    constexpr i32 kEndLevelUpFrames = 0x1E;
    constexpr u16 kLevelUpPanelSound = 0x2C;

    BattleState& battle = this->battleState;
    BattleMessages& messages = this->battleMessages;

    switch (battle.result)
    {
        case BattleState::EndCraft:
            battle.pendingActionRow = 0;
            battle.pendingAction = 0;
            messages.panelHeight = 0;
            battle.endFrames = 0;
            messages.craftSucceeded = 0;
            battle.result = BattleState::EndCheckState;
            battle.levelUpRole = BattleState::NoLevelUp;
            return;

        case BattleState::EndVictory:
            if (battle.endFrames >= BattleState::EndMessageFrames)
            {
                battle.endFrames = 0;
                messages.panelHeight = 0;
                battle.result = BattleState::EndLevelUps;
            }

            return;

        case BattleState::EndLevelUps:
            battle.levelUpFrames = 0;

            if (battle.levelUpPending != 0 && battle.endFrames >= kEndLevelUpFrames)
            {
                messages.panelHeight = 0;

                if (battle.levelUpRole == BattleState::NoLevelUp)
                {
                    if (messages.lootCount != 0)
                    {
                        this->audio.PlaySound(BattleState::LearnedSound, this->config.soundVolume);
                    }

                    battle.endFrames = 0;
                    battle.unk53BF5C = 0;
                    battle.levelUpPending = 0;
                    battle.result = BattleState::EndLoot;
                }
                else
                {
                    this->audio.PlaySound(kLevelUpPanelSound, this->config.soundVolume);
                    battle.levelUpPending = 0;
                    battle.endFrames = 0;
                    battle.result = BattleState::EndStats;
                }
            }

            return;

        case BattleState::EndLoot:
            if (battle.endFrames >= BattleState::EndMessageFrames)
            {
                battle.endFade = 1;
                battle.result = 0;
                battle.endFrames = 0;
                battle.unk53BF5C = 0;
                messages.panelHeight = 0;
            }

            return;

        case BattleState::BattleLostState:
            if (battle.endFrames >= BattleState::EndMessageFrames)
            {
                battle.endFade = 1;
                messages.panelHeight = 0;
                battle.result = 0;
                battle.endFrames = 0;
            }

            return;

        case BattleState::LostQuietly:
            battle.endFade = 1;
            messages.panelHeight = 0;
            return;

        case BattleState::EndStats:
            messages.panelHeight = 0;

            if (battle.learnedPending == 1)
            {
                if (!this->battleRoles[static_cast<std::size_t>(static_cast<i8>(battle.levelUpRole))].IsDefeated())
                {
                    this->battleRoles[static_cast<std::size_t>(static_cast<i8>(battle.levelUpRole))].RestartMainAct(
                        BattleState::LearnedPose,
                        1
                    );
                }

                this->audio.PlaySound(BattleState::LearnedSound, this->config.soundVolume);
                battle.endFrames = 0;
                battle.result = BattleState::EndNewSpell;
            }
            else
            {
                battle.levelUpPending = 0;
                battle.endFrames = 0;
                battle.levelUpRole = BattleState::NoLevelUp;
                battle.result = BattleState::EndLevelUps;
            }

            return;

        case BattleState::EndNewSpell:
            if (battle.endFrames > BattleState::EndMessageFrames)
            {
                messages.panelHeight = 0;
                battle.levelUpPending = 0;
                battle.learnedPending = 0;
                battle.endFrames = 0;
                battle.levelUpRole = BattleState::NoLevelUp;
                battle.result = BattleState::EndLevelUps;
            }

            return;

        case BattleState::EndSpecials:
        case BattleState::EndMastery:
            if (battle.endFrames > BattleState::EndMessageFrames)
            {
                messages.panelHeight = 0;
                battle.learnedPending = 0;
                battle.endFrames = 0;
                battle.levelUpRole = BattleState::NoLevelUp;
            }

            return;

        case kCloseMenuState:
        {
            battle.turnCommand = 0;
            battle.menuCommand = 1;
            battle.currentUnit = 0;
            battle.turnUnit = 0;
            battle.result = 0;
            battle.mouseMode = 0;
            battle.choiceReady = 0;

            for (u32 index = 0; index < battle.enemyCount; ++index)
            {
                this->battleEnemies[index].SetAC0(0);
            }

            for (u32 index = 0; index < battle.roleCount; ++index)
            {
                this->battleRoles[index].SetAC0(0);
            }

            battle.listPanelFrames = 0;
            battle.menuGrow = 0;
            battle.unk53BFC0 = 0;
            battle.unk53BFC4 = 0;
            battle.unk53BF5C = 0;
            this->controls.PressConfirm();

            if (battle.autoBattle == 1)
            {
                battle.autoTarget = battle.aimTarget;
            }

            battle.commandNames = {};
            battle.listedCommands = 0;
            return;
        }

        default:
            return;
    }
}

// swd32.exe 0x004620D0: the confirm key of the battle (not while unk53BF1C, timingBarShown, the fade out or a negative
// timerAttack): with one standing enemy left and a talk role, the menu closes (unless won); the level-up stats skip to
// their end (0x1D, then all at once); a talk window moves on; outside the menu MenuConfirm takes it; a role taking
// the panel (not held) opens the menu (kOpenSound): the command menu, or the talk menu of the talk role with its
// answers (攻擊, the enemy's objects and skills, 釋放).
void Game::ConfirmKey()
{
    constexpr u16 kOpenSound = 0x2D;
    constexpr i32 kTalkFixedAnswers = 2;  // 攻擊 and 釋放

    BattleState& battle = this->battleState;

    if (battle.unk53BF1C != 0 || battle.timingBarShown == 1 || battle.endFade == 1 || battle.timerAttack < 0)
    {
        return;
    }

    if (battle.unk53C4C0 == 0 && static_cast<i32>(battle.enemyCount) - battle.enemiesGone <= 1 &&
        battle.unk4A7626 != BattleState::NoUnit && battle.result != BattleState::EndCheckState)
    {
        battle.result = 0;
        return;
    }

    if (battle.result == BattleState::EndStats)
    {
        if (battle.levelUpFrames < BattleState::RollStart)
        {
            battle.levelUpFrames = BattleState::RollStart - 1;
            return;
        }

        if (battle.levelUpFrames == BattleState::RollStart)
        {
            battle.levelUpFrames = BattleState::ShowNow;
            return;
        }
    }

    if (this->scene.talkWindows != nullptr)
    {
        this->talk.advance = 1;
        return;
    }

    if (battle.unk53BF5C != 1 || battle.currentUnit == 0 ||
        (battle.result != 0 && battle.anyStateRole == BattleState::NoUnit))
    {
        this->MenuConfirm();
        return;
    }

    battle.anyStateRole = BattleState::NoUnit;
    BattleRole& role = this->battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];

    if (role.IsHeldOrHolding() == 1)
    {
        return;
    }

    this->audio.PlaySound(kOpenSound, this->config.soundVolume);
    battle.choiceReady = 1;
    battle.unk53C49C = 1;
    battle.listRows = BattleState::ListRows;
    role.GetPosition(battle.unk53BF4A, battle.unk53BF4E);

    if (battle.controlledEnemy == BattleState::NoUnit ||
        battle.talkRole != battle.currentUnit - BattleState::FirstRoleUnit)
    {
        battle.result = BattleState::MenuState;
        battle.menuCommand = 1;
        this->BuildCommandMenu();
        return;
    }

    battle.result = BattleState::TalkState;
    battle.controlRows = kTalkFixedAnswers;
    BattleEnemy& enemy = this->battleEnemies[static_cast<std::size_t>(static_cast<i16>(battle.controlledEnemy))];
    std::string name;

    for (int choice = 0; choice < BattleState::ControlObjects; ++choice)
    {
        u32 id = static_cast<u32>(battle.orderedSkill);

        if (enemy.ItemName(this->database, choice, name, id) == 1)
        {
            ++battle.controlRows;
        }

        battle.orderedSkill = static_cast<i32>(id);
    }

    for (int choice = 0; choice < BattleState::ControlSkills; ++choice)
    {
        if (enemy.SkillName(this->database, choice, name) == 1)
        {
            ++battle.controlRows;
        }
    }

    battle.orderedSkill = 0;
}

}  // namespace swd3
