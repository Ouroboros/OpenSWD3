#include "battle/smooth/smooth_turn.h"
#include "core/fault.h"
#include "core/log.h"
#include "game/game.h"
#include "item/item_list.h"
#include "org/fame.h"
#include "platform/system_info.h"

namespace swd3
{

namespace
{

constexpr i32 kTurnsRunning = 1;  // BattleState::result while no side has lost
constexpr i32 kTurnState = 3;

}  // namespace

// swd32.exe 0x00464CC0: role unit `unit` takes the turn (turnUnit, its unit turn and SetTarget 1); while an enemy
// stands, aimTarget picks one at random (1-based), going on past defeated ones for at most enemyCount tries.
void Game::StartRoleTurn(int unit)
{
    BattleState& battle = this->battleState;
    battle.turnUnit = unit;
    battle.turnCommand = 1;
    battle.unk53BF60 = 1;
    battle.turnTaken[static_cast<std::size_t>(unit)] = 1;
    this->battleRoles[static_cast<std::size_t>(unit - BattleState::FirstRoleUnit)].SetTarget(1);
    const auto count = static_cast<i32>(battle.enemyCount);

    if (battle.enemiesGone >= count)
    {
        return;
    }

    battle.aimTarget = static_cast<i32>(this->random.Below(battle.enemyCount)) + 1;
    int tries = 0;

    while (this->battleEnemies[static_cast<std::size_t>(battle.aimTarget - 1)].IsDefeated())
    {
        ++battle.aimTarget;

        if (battle.aimTarget > count)
        {
            battle.aimTarget = 1;
        }

        if (++tries >= count)
        {
            break;
        }
    }
}

// swd32.exe 0x0045ADF0: when `enemy` is unk4A7626 its turn is reset, and each role but `role` aiming at it turns to
// the first standing enemy other than it (retargeted set). With none and one enemy left, such a role's aim, command,
// target and turn are reset and the turn order is cleared.
void Game::RetargetRoles(int role, int enemy)
{
    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;

    if (battle.unk4A7626 != enemy)
    {
        return;
    }

    this->battleEnemies[static_cast<std::size_t>(enemy)].ResetTurn(services);

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        if (static_cast<int>(index) == role)
        {
            continue;
        }

        BattleRole& unit = this->battleRoles[index];
        const u16 aim = unit.GetWord29A2();

        if ((aim & BattleUnit::AimNone) != 0 || aim != battle.unk4A7626)
        {
            continue;
        }

        const auto count = static_cast<i32>(battle.enemyCount);
        bool turned = false;

        for (int other = 0; other < count; ++other)
        {
            if (battle.unk4A7626 != other && !this->battleEnemies[static_cast<std::size_t>(other)].IsDefeated())
            {
                unit.ClearWord29A2();
                this->battleEnemies[aim].DecreaseHits();
                unit.Retarget(static_cast<i16>(other));
                battle.retargeted = 1;
                turned = true;
                break;
            }
        }

        if (turned || battle.enemiesGone + 1 != count)
        {
            continue;
        }

        unit.ClearWord29A2();
        this->battleEnemies[aim].DecreaseHits();
        unit.SetCommand(0);
        unit.SetTarget(0);
        unit.ResetTurn(services);
        battle.roleActing = 0;
        battle.roleOrder = {};
        battle.turnUnit = 0;
        battle.currentUnit = 0;
        battle.actingUnit = -1;
        battle.WipeSlotRecords();
    }
}

// swd32.exe 0x0045AA00: one frame of the defeat of unit `index` (a role when `role` is 1, else an enemy, none for
// -1); 1 once it is over. An enemy adds its rewards (unk53BF14, unk53BF12, unk53BF16), its bestiary count and the
// defeated count; all down wins the battle, and a lone standing first enemy of a unk53BF28 battle ends the others. A
// role counts as defeated (a forced one as a defeated guest: once all are down their places go and the units are
// measured again), drops its command, slot record, turn and order; with no party role standing the battle is lost,
// else one with EffectFlag2 takes the next turn.
int Game::RemoveDefeated(int index, int role)
{
    constexpr u16 kBossReward = 0x14;  // unk53BF16 gained by an enemy of ObjectData::UnkKind20
    constexpr u16 kEnemyReward = 3;
    constexpr i16 kDefeatCount = 1;  // the bestiary count of a defeated enemy
    constexpr std::size_t kLastTurnUnit = BattleState::RoleUnits - 1;

    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;

    if (role != 1)
    {
        if (index == -1)
        {
            return 0;
        }

        BattleEnemy& enemy = this->battleEnemies[static_cast<std::size_t>(index)];

        if (enemy.DefeatFrame(services) != 1)
        {
            return 0;
        }

        u16 first = 0;
        u16 second = 0;
        enemy.Unk62And8A(first, second);
        battle.unk53BF14 = static_cast<u16>(battle.unk53BF14 + first);
        battle.unk53BF12 = static_cast<u16>(battle.unk53BF12 + second);
        battle.lastDefeatedObject = enemy.Data();
        const bool boss = (battle.lastDefeatedObject->data.kind & ObjectData::UnkKind20) != 0;
        battle.unk53BF16 = static_cast<u16>(battle.unk53BF16 + (boss ? kBossReward : kEnemyReward));
        AddCounterCapped(this->party.fame.lists[Fame::FameList], static_cast<i16>(enemy.ActId()), kDefeatCount);
        battle.RemoveSlotRecord(index);
        const auto count = static_cast<i32>(battle.enemyCount);

        if (index >= 0 && index <= count)
        {
            ++battle.enemiesGone;
        }

        if (battle.enemiesGone - battle.unk53BF02 >= count)
        {
            battle.result = BattleState::EndCheckState;
            battle.autoBattle = 0;
            battle.unk53BFC4 = 1;
            battle.unk53BFC0 = 1;
        }

        if (battle.unk53BF28 != 0 && !this->battleEnemies[0].IsDefeated() &&
            static_cast<i32>(battle.enemyCount) - battle.enemiesGone == 1)
        {
            battle.enemyCount = 1;
            battle.enemiesGone = 0;
            battle.unk53BF28 = 0;
            this->MeasureUnits();
            battle.SortDrawOrder();
            battle.ListEnemyOrder();
        }

        return 1;
    }

    BattleRole& unit = this->battleRoles[static_cast<std::size_t>(index)];

    if (unit.DefeatFrame(services) != 1)
    {
        return 0;
    }

    if (unit.autoControl == 1)
    {
        ++battle.unk53BF01;

        if (battle.unk53BF01 >= battle.escortCount)
        {
            const u16 guests = battle.escortCount;

            // The original clears the places from the end of the list down, before it when there are fewer.
            for (u16 cleared = 0; cleared < guests && cleared < battle.roleCount; ++cleared)
            {
                battle.rolePlaces[battle.roleCount - 1 - cleared] = UnitPlacement{};
            }

            battle.escortCount = 0;
            battle.roleCount -= guests;
        }

        this->MeasureUnits();
        battle.SortDrawOrder();
        battle.ListEnemyOrder();
    }
    else
    {
        ++battle.defeatedRoles;
    }

    unit.CancelCommand();
    const int unitId = index + BattleState::FirstRoleUnit;
    battle.RemoveSlotRecord(unitId);
    battle.unk524268[static_cast<std::size_t>(index)] = 0;

    if (battle.currentUnit == unitId)
    {
        for (u32 other = 0; other < battle.roleCount; ++other)
        {
            this->battleRoles[other].SetAC0(0);
        }

        for (u32 other = 0; other < battle.enemyCount; ++other)
        {
            this->battleEnemies[other].SetAC0(0);
        }

        battle.currentUnit = 0;
        battle.turnCommand = 0;
        battle.aimTarget = 1;
        battle.result = kTurnsRunning;
        battle.unk53BFC4 = 0;
        battle.unk53BFC0 = 0;
        battle.unk53BF74 = 0;
    }

    if (battle.actingUnit == unitId)
    {
        battle.actingUnit = -1;
        battle.unk53BF74 = 0;
    }

    for (std::size_t at = 0; static_cast<i32>(at) < static_cast<i32>(battle.roleCount); ++at)
    {
        if (battle.roleOrder[at] != unitId)
        {
            continue;
        }

        for (std::size_t next = at; next < kLastTurnUnit; ++next)
        {
            battle.roleOrder[next] = battle.roleOrder[next + 1];
        }

        battle.roleOrder[kLastTurnUnit] = 0;
        break;
    }

    if (battle.defeatedRoles >= battle.roleCount - battle.guestCount - battle.escortCount)
    {
        battle.WipeSlotRecords();
        battle.actingUnit = -1;
        battle.unk53BFC0 = 1;
        battle.unk53BFC4 = 1;
        battle.result = BattleState::BattleLostState;
        return 1;
    }

    if (unit.EffectFlag2() == 1)
    {
        battle.aimTarget = battle.actingUnit + 1;
        battle.turnUnit = unitId;
        unit.SetTarget(1);
        battle.turnCommand = 1;
        battle.turnTaken[static_cast<std::size_t>(unitId)] = 1;
        battle.unk53BF60 = 1;
        battle.pendingOrders[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)] = PendingOrder{};
    }

    return 1;
}

// swd32.exe 0x0045B280: the draw order with the acting unit (actingUnit) drawn right after the unit it aims at (none
// while unk53C4C0, atParty or unk53AE80 is set or no unit acts): a role aims at an enemy, an enemy at a role.
void Game::SortActingDrawOrder()
{
    BattleState& battle = this->battleState;

    if (battle.unk53C4C0 == 1 || battle.atParty == 1 || battle.unk53AE80 == 1 || battle.actingUnit == -1)
    {
        return;
    }

    const i32 acting = battle.actingUnit;
    i32 target = 0;

    if (acting >= BattleState::FirstRoleUnit)
    {
        const auto role = static_cast<std::size_t>(acting - BattleState::FirstRoleUnit);
        target = static_cast<i16>(this->battleRoles[role].GetWord29A2());

        // Never so here (the original returned above).
        if (battle.atParty == 1)
        {
            target += BattleState::FirstRoleUnit;
        }
    }
    else
    {
        target = static_cast<i16>(this->battleEnemies[static_cast<std::size_t>(acting)].GetWord29A2());

        if (battle.unk53AE80 == 0)
        {
            target += BattleState::FirstRoleUnit;
        }
    }

    battle.SortDrawOrderAround(acting, target);
}

// swd32.exe 0x0045BD10: one frame of the field fading to black: the frame's pixels shifted by the fade (blackFade,
// also the painter's tint), 2 darker a frame; 1 once past -32 (the fade reset to 0).
int Game::FadeFieldOut()
{
    smooth::Scene scene;
    const auto result = smooth::TurnFrame(*this).FadeFieldOutAdvance(scene);
    scene.Show(this->battleServices);
    return result;
}

// swd32.exe 0x0045E9C0: the objects held back in the battle given to the inventory: givenBack[1] and [2], and one
// BattleState::ThrownObject for each still thrown (unk53C4B0); the counts and escortCount are cleared.
void Game::ReturnBattleItems()
{
    BattleState& battle = this->battleState;

    for (std::size_t at = 1; at < battle.givenBack.size(); ++at)
    {
        if (battle.givenBack[at] != 0)
        {
            AddOneItem(this->party.inventory, battle.givenBack[at], 0, this->database);
        }
    }

    for (i32 thrown = 0; thrown < battle.unk53C4B0; ++thrown)
    {
        AddOneItem(this->party.inventory, BattleState::ThrownObject, 0, this->database);
    }

    battle.escortCount = 0;
    battle.unk53C4B0 = 0;
    battle.givenBack[1] = 0;
    battle.givenBack[2] = 0;
}

// swd32.exe 0x0045E580: with every party role down (unk53BF5C set) the field fades out (endFade), then the music
// stops, the objects return and frameResult becomes 2 (0 for a battle state of 0x68 or UnkPanel8); with every enemy
// down or wonByTalk set it fades out too, the objects return and frameResult becomes 0.
void Game::CheckBattleEnd()
{
    constexpr i32 kLostEnd = 2;  // frameResult when the party is down

    BattleState& battle = this->battleState;

    if (battle.defeatedRoles >= battle.roleCount - battle.escortCount - battle.guestCount)
    {
        battle.unk53BF5C = 1;

        if (battle.endFade == 1 && this->FadeFieldOut() == 1)
        {
            this->audio.StopMusic();
            this->ReturnBattleItems();
            battle.frameResult = kLostEnd;

            if (battle.result == BattleState::LostQuietly)
            {
                battle.frameResult = 0;
            }

            if ((battle.panelFlags & BattleState::UnkPanel8) != 0)
            {
                battle.frameResult = 0;
            }
        }
    }

    if (battle.enemiesGone - battle.unk53BF02 >= static_cast<i32>(battle.enemyCount) || this->fightTalk.wonByTalk == 1)
    {
        battle.unk53BF5C = 1;

        if (battle.endFade == 1 && this->FadeFieldOut() == 1)
        {
            this->ReturnBattleItems();
            battle.frameResult = 0;
        }
    }
}

// swd32.exe 0x0045E660: the pointer prompt of the battle state for its first 300 frames (always while timerAttack is
// negative): kWaitPointer in states 1, 2, 4, 5, 8, 0x1B and 0x1E; in state 3 (with mouseMode) BattleState::TurnPointer
// or BattleState::NoTurnPointer by turnPointer; otherwise kUnitPointer with a current unit, else kNoUnitPointer, or
// with a negative timerAttack the effect kMarkEffect at (unk53BF50, unk53BF52) (unk53BF58 cleared once it ends).
void Game::DrawBattlePrompt()
{
    constexpr i32 kPromptFrames = 0x12C;
    constexpr i32 kWaitState1 = 1;  // the battle states of the wait pointer
    constexpr i32 kWaitState2 = 2;
    constexpr i32 kWaitState4 = 4;
    constexpr i32 kWaitState8 = 8;
    constexpr i32 kWaitState1B = 0x1B;
    constexpr int kNoUnitPointer = 0x238C;
    constexpr int kUnitPointer = 0x238D;
    constexpr int kWaitPointer = 0x238E;
    constexpr int kMarkEffect = 0x23A0;

    BattleState& battle = this->battleState;
    BattleHud& hud = this->battleHud;
    const int x = this->state.pointerX;
    const int y = this->state.pointerY;
    ++battle.promptFrames;

    if (battle.promptFrames >= kPromptFrames && battle.timerAttack >= 0)
    {
        return;
    }

    switch (battle.result)
    {
        case kWaitState1:
        case kWaitState2:
        case kWaitState4:
        case BattleState::WaitState5:
        case kWaitState8:
        case kWaitState1B:
        case BattleState::WaitState1E:
        {
            const smooth::Scene::Pointer following(this->battleServices);
            hud.DrawEffectAt(kWaitPointer, 0, x, y, 0);
            break;
        }

        case kTurnState:
            if (battle.mouseMode == 1)
            {
                const smooth::Scene::Pointer following(this->battleServices);
                hud.DrawEffectAt(
                    battle.turnPointer != 0 ? BattleState::TurnPointer : BattleState::NoTurnPointer,
                    0,
                    x,
                    y,
                    0
                );
            }

            break;

        default:
            if (battle.timerAttack >= 0)
            {
                const smooth::Scene::Pointer following(this->battleServices);
                hud.DrawEffectAt(battle.currentUnit != 0 ? kUnitPointer : kNoUnitPointer, 0, x, y, 0);
            }
            else if (
                hud.DrawEffectAt(
                    kMarkEffect,
                    battle.unk53BF58,
                    battle.unk53BF50,
                    battle.unk53BF52,
                    battle.mirrored != 0 ? 1 : 0
                ) == 1
            )
            {
                battle.unk53BF58 = 0;
            }

            break;
    }
}

// swd32.exe 0x0045D2F0: one frame of the field fade (while any step is set): `counting` counts its frames down; while
// frames are left (not negative) the levels move by the steps, otherwise the steps take the fade's end levels (the
// original copies them into the steps, not the levels). The field rows of the frame are tinted by the levels.
void Game::FieldFadeFrame(int counting)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).FieldFadeFrameAdvance(counting, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x0045EC80: while no unit acts, a side that is all down or turned to stone (UnkStatus4) loses: the party
// (forced units left out; the count against the roles less the guests, in 8 bits) unless endFade, the stone roles
// counted as defeated and the battle state 0x67; then, unless unk53C048, the enemies, counted as defeated, unk53C048
// set, the auto battle off and the battle state 0x63. 1 when a side lost.
int Game::CheckStoneSides()
{
    BattleState& battle = this->battleState;

    if (battle.actingUnit != -1)
    {
        return 0;
    }

    u8 stoneRoles = 0;

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        BattleRole& role = this->battleRoles[index];

        if (role.autoControl != 1 && role.guestControl != 1 && role.HasEffectBits(BattleUnit::UnkStatus4) == 1)
        {
            ++stoneRoles;
        }
    }

    const auto partyRoles = static_cast<u8>(
        static_cast<u8>(battle.roleCount) - static_cast<u8>(battle.escortCount) - static_cast<u8>(battle.guestCount)
    );

    if (stoneRoles != 0 && battle.defeatedRoles + stoneRoles >= partyRoles && battle.endFade == 0)
    {
        battle.defeatedRoles = static_cast<u8>(battle.defeatedRoles + stoneRoles);
        battle.result = BattleState::BattleLostState;
        return 1;
    }

    if (battle.unk53C048 != 0)
    {
        return 0;
    }

    u8 stoneEnemies = 0;

    for (u32 index = 0; index < battle.enemyCount; ++index)
    {
        if (this->battleEnemies[index].HasEffectBits(BattleUnit::UnkStatus4) == 1)
        {
            ++stoneEnemies;
        }
    }

    if (stoneEnemies == 0 || battle.enemiesGone + stoneEnemies < static_cast<i32>(battle.enemyCount) ||
        battle.endFade != 0)
    {
        return 0;
    }

    battle.enemiesGone = static_cast<u8>(battle.enemiesGone + stoneEnemies);
    battle.unk53C048 = 1;
    battle.autoBattle = 0;
    battle.result = BattleState::EndCheckState;
    return 1;
}

// swd32.exe 0x0045F020: the next slot record taken into `taken`: the records of held roles (IsHeldOrHolding) at the
// front are passed over; a used record taken is removed (the later ones move up, the free ones after the used ones
// cleared). The original also takes unit 7 for a role (the one before the first) and reads past the records when all
// are held; both stop the search here.
void Game::TakeSlotRecord(BattleSlotRecord& taken)
{
    BattleState& battle = this->battleState;
    std::size_t at = 0;

    while (at < battle.slotRecords.size())
    {
        const i32 unit = battle.slotRecords[at].unit;

        if (unit < BattleState::FirstRoleUnit ||
            this->battleRoles[static_cast<std::size_t>(unit - BattleState::FirstRoleUnit)].IsHeldOrHolding() != 1)
        {
            break;
        }

        ++at;
    }

    battle.TakeSlotRecordAt(at, taken);
}

// swd32.exe 0x0045A980: one frame of the damage numbers of role `index` (`role` 1) or enemy `index`; 1 once they are
// done (the original tests unk53BF80 first, both ways alike).
int Game::DamageNumbersFrame(int index, int role)
{
    BattleServices& services = this->battleServices;
    const auto at = static_cast<std::size_t>(index);
    BattleUnit& unit =
        role == 1 ? static_cast<BattleUnit&>(this->battleRoles[at]) : static_cast<BattleUnit&>(this->battleEnemies[at]);
    return unit.DrawDamageNumbers(services) == 1 ? 1 : 0;
}

// swd32.exe 0x0045EB40: the units in draw order show their guard text and their damage numbers (once done damageShown
// is set and their slotTargets entry cleared: a role by its role index, so a role and the enemy of the same index share
// it), then take their pending damage: a unit that does has its unk502984 entry set to its index and the slot record
// of that index removed (a role's index, as in the original).
void Game::ApplyHits()
{
    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;
    const auto units = static_cast<std::size_t>(battle.roleCount + battle.enemyCount);

    for (std::size_t order = 0; order < units; ++order)
    {
        const i32 unitId = battle.drawOrder[order];
        const bool isRole = unitId >= BattleState::FirstRoleUnit;
        const int index = isRole ? unitId - BattleState::FirstRoleUnit : unitId;
        const auto at = static_cast<std::size_t>(index);
        BattleUnit& unit = isRole ? static_cast<BattleUnit&>(this->battleRoles[at])
                                  : static_cast<BattleUnit&>(this->battleEnemies[at]);
        unit.DrawGuardText(services);

        if (this->DamageNumbersFrame(index, isRole ? 1 : 0) == 1)
        {
            battle.damageShown = 1;
            battle.slotTargets[at] = -1;
        }

        if (!unit.ApplyPendingDamage(services))
        {
            continue;
        }

        battle.unk502984[at] = index;
        battle.RemoveSlotRecord(index);
    }
}

// swd32.exe 0x00465090: the next enemy takes its turn: enemy actingEnemy (0 past the enemies); a defeated one passes
// on through orderStep (1-based in enemyOrder, wrapping) for at most enemyCount tries, after which the battle state
// is 1. The enemy is marked (SetAC0 1) and aimed at (aimTarget, 1-based).
void Game::NextEnemyTurn()
{
    BattleState& battle = this->battleState;
    const auto count = static_cast<i32>(battle.enemyCount);

    if (battle.actingEnemy >= count)
    {
        battle.actingEnemy = 0;
    }

    if (this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
    {
        int tries = 0;

        while (true)
        {
            if (++battle.orderStep > count)
            {
                battle.orderStep = 1;
            }

            battle.actingEnemy = battle.enemyOrder[static_cast<std::size_t>(battle.orderStep - 1)];

            if (++tries >= count)
            {
                battle.result = kTurnsRunning;
                break;
            }

            if (!this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].IsDefeated())
            {
                break;
            }
        }
    }

    this->battleEnemies[static_cast<std::size_t>(battle.actingEnemy)].SetAC0(1);
    battle.choiceReady = 1;
    battle.aimTarget = battle.actingEnemy + 1;
}

// swd32.exe 0x00465170: the party role whose turn follows: orderStep steps (1-based, wrapping over the party roles)
// through RoleCycle until it names the current unit's role, which aimTarget then aims at (1-based). The original
// loops for ever when the cycle never names it.
void Game::NextRoleTurn()
{
    BattleState& battle = this->battleState;
    const auto roles = static_cast<i32>(battle.roleCount - battle.escortCount - battle.guestCount);
    i32 at = battle.orderStep;
    i32 role = 0;
    int steps = 0;

    do
    {
        if (++at > roles)
        {
            at = 1;
        }

        if (++steps > static_cast<int>(BattleState::RoleCycle.size()) ||
            at >= static_cast<i32>(BattleState::RoleCycle.size()))
        {
            Hang();
        }

        role = BattleState::RoleCycle[static_cast<std::size_t>(at)];
    } while (role != battle.currentUnit - BattleState::FirstRoleUnit);

    battle.orderStep = at;
    battle.aimTarget = role + 1;
    battle.actingEnemy = 0;
    battle.choiceReady = 1;
}

// The rebuild's auto combo (deviations.md): whether role unit `unit` attacks with 連擊 in the auto battle (the setting
// on, the role wearing its accessory with the stamina for it), as when it is chosen from the menu.
bool Game::AutoCombo(i32 unit)
{
    const i32 index = unit - BattleState::FirstRoleUnit;

    if (!this->config.autoCombo || index < 0 || static_cast<std::size_t>(index) >= this->battleRoles.size())
    {
        return false;
    }

    BattleRole& role = this->battleRoles[static_cast<std::size_t>(index)];
    const bool wears = std::any_of(
        role.accessories.begin(),
        role.accessories.end(),
        [](const ObjectRecord& accessory)
        {
            return accessory.data.actionKind == BattleState::AimedCommand15;
        }
    );

    // Diagnostics (auto combo)
    if constexpr (BuildOptions::Diagnostics)
    {
        LogDiagnostic(
            u8"auto combo of unit %d: wears=%d can=%d stamina=%d",
            unit,
            wears ? 1 : 0,
            role.CanUseAccessory(BattleState::AimedCommand15),
            static_cast<i32>(role.roleRecord->stamina)
        );
    }

    return wears && role.CanUseAccessory(BattleState::AimedCommand15) == 1;
}

// swd32.exe 0x0045D490: the auto battle takes the current role's turn (unless in battle state 3): with no remembered
// enemy (autoTarget) the state becomes 3; otherwise the role acts on it (aimTarget), or guards with MarkBit1 (its
// order taken as 1); a defeated enemy gives way to the first standing one, and with none the auto battle ends. The
// rebuild's auto combo attacks with 連擊 instead when it can (deviations.md).
void Game::AutoBattleTurn()
{
    constexpr i32 kGuardOrder = 5;  // the order of a role that guards in the auto battle

    BattleState& battle = this->battleState;

    if (battle.autoBattle != 1 || battle.currentUnit == 0 || battle.result == kTurnState)
    {
        return;
    }

    battle.turnCommand = 1;
    battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = 1;

    // Diagnostics (auto combo)
    LogDiagnostic(
        u8"auto turn of unit %d: remembered aim %d, menu command %d",
        battle.currentUnit,
        battle.autoTarget,
        battle.menuCommand
    );

    if (battle.autoTarget == -1)
    {
        // The rebuild's auto combo (deviations.md): the attack aimed now with 連擊 when it can (the aim taken
        // in battle state 3 takes the menu's command).
        if (this->AutoCombo(battle.currentUnit))
        {
            battle.turnCommand = BattleState::AimedCommand15;
            battle.turnTaken[static_cast<std::size_t>(battle.currentUnit)] = BattleState::AimedCommand15;
            battle.menuCommand = BattleState::AimedCommand15;
        }

        battle.choiceReady = 1;
        battle.result = kTurnState;
        return;
    }

    battle.turnUnit = battle.currentUnit;
    battle.currentUnit = 0;
    battle.unk53BF60 = 1;
    BattleRole& role = this->battleRoles[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)];
    role.SetTarget(1);
    battle.aimTarget = battle.autoTarget;
    battle.result = 0;
    battle.mouseMode = 0;
    battle.choiceReady = 0;

    if (role.MarkBit1() == 1)
    {
        battle.turnCommand = kGuardOrder;
        battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = kGuardOrder;
        role.ResetAfterGuard();
        role.SetTarget(1);
        battle.pendingOrders[static_cast<std::size_t>(battle.turnUnit - BattleState::FirstRoleUnit)].atParty = 1;
        return;
    }

    if (this->AutoCombo(battle.turnUnit))
    {
        battle.turnCommand = BattleState::AimedCommand15;
        battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = BattleState::AimedCommand15;
    }

    if (!this->battleEnemies[static_cast<std::size_t>(battle.aimTarget - 1)].IsDefeated())
    {
        return;
    }

    for (u32 enemy = 0; enemy < battle.enemyCount; ++enemy)
    {
        if (!this->battleEnemies[enemy].IsDefeated())
        {
            battle.aimTarget = static_cast<i32>(enemy) + 1;
            return;
        }
    }

    role.SetTarget(0);
    battle.turnCommand = 0;
    battle.aimTarget = 1;
    battle.autoTarget = -1;
    battle.turnTaken[static_cast<std::size_t>(battle.turnUnit)] = 0;
    battle.autoBattle = 0;
}

// swd32.exe 0x00468FF0: the first party role (not forced, standing) whose accessory proficiency has just filled
// (FinishProficiency): its object read into lastObject (the description freed), its name kept in lastLearned for the
// message, learnedPending set and levelUpRole the role
void Game::AnnounceMastery()
{
    BattleState& battle = this->battleState;

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        BattleRole& role = this->battleRoles[index];

        if (role.autoControl == 1 || role.guestControl == 1 || role.IsDefeated())
        {
            continue;
        }

        const u16 finished = role.FinishProficiency(this->party.fame.lists[Fame::ProficiencyList]);

        if (finished == 0)
        {
            continue;
        }

        this->database.LoadObject(battle.lastObject, finished);
        Database::FreeDescription(battle.lastObject);
        battle.learnedPending = 1;
        battle.lastLearned.name = ObjectName(battle.lastObject);
        battle.levelUpRole = static_cast<u8>(index);
        return;
    }
}

// swd32.exe 0x00467710: the 戰鬥勝利 panel. The first time (the gold not yet given, bit 15 of unk53BF12): the music
// and the sounds stop, BattleState::VictorySound plays; each enemy's drop is added to the inventory as pending and to
// the loot list (a new object at the end, at most LootSlots of them); each party role standing (not forced) below the
// level cap (timingWindow) gains unk53BF14 experience, every worn accessory unk53BF16 proficiency (accessoryGained when
// one counts), its battle count 1 (2 against three enemies or more), its effects end and its main act restarts; then
// the gold is given. Once the panel has grown, the experience, the gold and the proficiency are shown.
void Game::DrawVictoryPanel()
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawVictoryPanelAdvance(scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00467AC0: the 升級 panel while a role levels up (levelUpRole) or a skill was learned (learnedPending): a
// shade with a title and a body frame; once the panel has grown, "<name>升第<level>級" of the role that levelled up.
void Game::DrawLevelUpPanel()
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawLevelUpPanelAdvance(scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00467C50: the first party role standing (not forced) with the experience of its next level (below the
// level cap) levels up: the record is kept in levelUpBefore, the next level's maxima and attributes (LevelUp of both
// levels; a skill learned sets learnedPending) are added to it as the difference, hit points, spirit and stamina
// refilled, its level and experience mark taken; levelUpRole becomes the role and the level-up sound plays. Otherwise
// levelUpRole is BattleState::NoLevelUp. unk53C4C8 is set either way.
void Game::CheckLevelUps()
{
    constexpr u16 kLevelUpSound = 0x12B;

    BattleState& battle = this->battleState;

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        const BattleRole& unit = this->battleRoles[index];

        if (unit.autoControl == 1 || unit.guestControl == 1)
        {
            continue;
        }

        const auto role = battle.partyRoles[index];
        RoleRecord& record = this->party.roles[static_cast<std::size_t>(role)];
        const int next = record.level + 1;
        u32 needed = 0;

        if (record.level >= battle.timingWindow ||
            (this->database.LoadLevelEntry(role + 1, next, needed), record.totalExperience < static_cast<i32>(needed)))
        {
            battle.levelUpRole = BattleState::NoLevelUp;
            continue;
        }

        RoleRecord before;
        RoleRecord after;
        battle.levelUpBefore = record;
        LevelUp(
            before,
            role + 1,
            record.level,
            battle.learnedPending,
            this->party,
            this->database,
            battle.lastLearned,
            this->errors
        );
        LevelUp(
            after,
            role + 1,
            next,
            battle.learnedPending,
            this->party,
            this->database,
            battle.lastLearned,
            this->errors
        );
        record.level = after.level;
        record.experience = after.experience;
        record.maxHitPoints = static_cast<i16>(record.maxHitPoints + after.maxHitPoints - before.maxHitPoints);
        record.hitPoints = record.maxHitPoints;
        record.maxSpirit = static_cast<i16>(record.maxSpirit + after.maxSpirit - before.maxSpirit);
        record.spirit = record.maxSpirit;
        record.maxStamina = static_cast<i16>(record.maxStamina + after.maxStamina - before.maxStamina);
        record.stamina = record.maxStamina;
        record.strength = static_cast<i16>(record.strength + after.strength - before.strength);
        record.endurance = static_cast<i16>(record.endurance + after.endurance - before.endurance);
        record.wisdom = static_cast<i16>(record.wisdom + after.wisdom - before.wisdom);
        record.agility = static_cast<i16>(record.agility + after.agility - before.agility);
        record.rapport = static_cast<i16>(record.rapport + after.rapport - before.rapport);
        record.reaction = static_cast<i16>(record.reaction + after.reaction - before.reaction);
        record.ailmentChance = static_cast<i16>(record.ailmentChance + after.ailmentChance - before.ailmentChance);
        record.evasion = static_cast<i16>(record.evasion + after.evasion - before.evasion);
        battle.levelUpRole = static_cast<u8>(index);
        this->audio.StopSound(BattleState::VictorySound);
        this->audio.PlaySound(kLevelUpSound, this->config.soundVolume);
        break;
    }

    battle.unk53C4C8 = 1;
}

// swd32.exe 0x00468930: the box of a new spell (%s學到新魔法) of the role that levelled up
void Game::DrawNewSpell()
{
    static constexpr std::u8string_view kNewSpellLine = u8"%s學到新魔法";  // swd32.exe 0x004A7AB4

    this->DrawLearnedBox(kNewSpellLine, false);
}

// swd32.exe 0x00468AD0: the box of a new special skill (%s學到新絕招), with BattleState::LearnedSound as it opens
void Game::DrawNewSpecial()
{
    static constexpr std::u8string_view kNewSpecialLine = u8"%s學到新絕招";  // swd32.exe 0x004A7AC4

    this->DrawLearnedBox(kNewSpecialLine, true);
}

// The box of 0x00468930 and 0x00468AD0 (inline in each): while a skill was learned (learnedPending), the line with the
// role's name in a box as wide as it (20 pixels per two bytes), grown open; then the line in white and the skill's
// name in brackets, centred below it on a dark background.
void Game::DrawLearnedBox(std::u8string_view line, bool sound)
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawLearnedBoxAdvance(line, sound, scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00468C80: each battle role standing (not forced) whose next special skill is not exhausted (battle
// block [3] not -1) learns it once it has fought enough battles: its type 1 skills (from Party::skills by battle role
// index, as in the original) set the battle block's needed battles ([2], the skill's counterMax) and next special
// ([3], its masteryValue with bit 31). With [1] battles at least [2] and a next special (not 0x665 or 0x669 while game
// flag kSpecialsFlag is set), the special is appended to the list, its name kept for the message (learnedPending,
// levelUpRole the role) and the block restarted from it (-1 without a further one).
void Game::LearnSpecials()
{
    constexpr std::size_t kNeededBattles = 2;  // RoleBattleBlock::unk00: the battles the next special needs
    constexpr u32 kSpecialMark = 0x80000000u;
    constexpr u32 kSpecialIdMask = 0x7FFFFFFF;
    constexpr u16 kSpecialType = 0x1F;
    constexpr int kSpecialsFlag = 0x1BB0;
    constexpr u32 kBarredSpecialA = 0x665;
    constexpr u32 kBarredSpecialB = 0x669;

    BattleState& battle = this->battleState;

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        BattleRole& role = this->battleRoles[index];
        RoleBattleBlock& block = this->party.battleBlocks[static_cast<std::size_t>(battle.partyRoles[index])];
        std::unique_ptr<ItemNode>& list = this->party.skills[index];

        if (role.autoControl == 1 || role.guestControl == 1 || role.IsDefeated() ||
            block.values[RoleBattleBlock::NextSpecial] == RoleBattleBlock::NoSpecial || list == nullptr)
        {
            continue;
        }

        auto takeNext = [this, &battle, &block](u16 id)
        {
            this->database.LoadObject(battle.lastObject, id);
            Database::FreeDescription(battle.lastObject);
            block.values[kNeededBattles] = battle.lastObject.data.counterMax;
            block.values[RoleBattleBlock::NextSpecial] =
                static_cast<i32>(battle.lastObject.data.masteryValue | kSpecialMark);
        };

        for (ItemNode* node = list->next.get(); node != nullptr; node = node->next.get())
        {
            if (node->record.data.category == kSpecialType)
            {
                takeNext(node->id);
            }
        }

        const auto next = static_cast<u32>(block.values[RoleBattleBlock::NextSpecial]) & kSpecialIdMask;

        if (block.values[RoleBattleBlock::SpecialPoints] < block.values[kNeededBattles] || next == 0)
        {
            continue;
        }

        if (this->state.GameFlag(kSpecialsFlag) && (next == kBarredSpecialA || next == kBarredSpecialB))
        {
            continue;
        }

        const auto id = static_cast<u16>(block.values[RoleBattleBlock::NextSpecial]);
        this->database.LoadObject(battle.lastObject, id);
        Database::FreeDescription(battle.lastObject);
        ItemNode* last = list.get();

        while (last->next != nullptr)
        {
            last = last->next.get();
        }

        last->next = std::make_unique<ItemNode>();
        ItemNode& learned = *last->next;
        learned.id = id;
        this->database.LoadObject(learned.record, id);
        battle.learnedPending = 1;
        battle.lastLearned.name = ObjectName(learned.record);
        battle.levelUpRole = static_cast<u8>(index);
        block.values[RoleBattleBlock::SpecialPoints] = 0;
        block.values[kNeededBattles] = battle.lastObject.data.counterMax;
        block.values[RoleBattleBlock::NextSpecial] =
            static_cast<i32>(battle.lastObject.data.masteryValue | kSpecialMark);

        if (battle.lastObject.data.masteryValue == 0)
        {
            block.values[RoleBattleBlock::NextSpecial] = RoleBattleBlock::NoSpecial;
        }
    }
}

// swd32.exe 0x00467F00: the stats of the role that levelled up (levelUpRole): its name over a frame of the seven values
// before the level-up (levelUpBefore); once grown, after BattleState::RollStart frames (levelUpFrames,
// BattleState::ShowNow shows at once) each value that rose shows " ==> " and the new value less a roll that counts down
// a point a frame (kRollSound each point), one after another: the maxima first, then the attributes (strength does not
// wait for the maxima, as in the original).
void Game::DrawLevelUpStats()
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawLevelUpStatsAdvance(scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x0045D8F0: the debug keys of the battle (with the debug mode). With a Ctrl key: F3 stops the music, F1
// and X toggle unk5244E0 and unk53AF68, K starts a strong attack (強攻擊), Z refills the roles (vitals, fury and
// strong attributes), D and F hurt the roles, V the enemies, F9 toggles skipping the talk, E ends the frame (0), C
// ends the spell and the acting unit (the original then resets the turn of role actingUnit - 8 with actingUnit just set
// to -1: not done here), F5 restarts the battle music, F2 toggles the absolute spirit pact, W defeats the enemies.
// Without Ctrl: H and J move every unit and the background 10 pixels. P toggles the snapshot in any mode. 1 otherwise.
int Game::BattleDebugKeys()
{
    constexpr u32 kDebugPause = 0xC8;  // the debug keys
    constexpr u32 kDebugShortPause = 0x64;
    constexpr int kDebugMessageX = 0x208;
    constexpr int kDebugMessageY = 0xA;
    constexpr i16 kDebugMessageFrames = 0x1E;
    static constexpr std::u8string_view kStrongAttack = u8"強攻擊";    // swd32.exe 0x004A7838
    static constexpr std::u8string_view kNormalPact = u8"正常靈契";    // swd32.exe 0x004A782C
    static constexpr std::u8string_view kAbsolutePact = u8"絕對靈契";  // swd32.exe 0x004A7820
    constexpr i16 kRefill = -1;
    constexpr i16 kDebugAttack = 0x26AC;
    constexpr i16 kDebugDefense = 0x9B;
    constexpr i16 kDebugAgility = 0xC8;
    constexpr int kSmallHurt = 0x50;
    constexpr i16 kSmallDrain = -10;
    constexpr int kBigHurt = 0x1F4;
    constexpr i16 kBigDrain = -5;
    constexpr int kEnemyHurt = 10;
    constexpr int kDefeatHurt = 0x7530;
    constexpr int kToggleStates = 2;
    constexpr i16 kDebugStep = 10;

    BattleState& battle = this->battleState;
    BattleServices& services = this->battleServices;
    Input& input = this->input;

    auto pressed = [&input](int key)
    {
        return input.IsKeyDown(key) != 0;
    };

    auto pause = []
    {
        SleepMilliseconds(kDebugPause);
    };

    if (this->config.debugMode == 1)
    {
        if (pressed(Input::LeftControl) || pressed(Input::RightControl))
        {
            if (pressed(Input::F3))
            {
                this->audio.StopMusic();
            }

            if (pressed(Input::F1))
            {
                pause();
                battle.unk5244E0 = battle.unk5244E0 == 0 ? 1 : 0;
            }

            if (pressed(Input::X))
            {
                pause();
                battle.unk53AF68 = battle.unk53AF68 == 0 ? 1 : 0;
            }

            if (pressed(Input::K))
            {
                if (battle.criticalAttack == 0)
                {
                    battle.criticalAttack = 1;
                }

                this->battleMessages
                    .Add(kDebugMessageX, kDebugMessageY, kDebugMessageFrames, kStrongAttack, BattleMessage::Centered);
            }

            if (pressed(Input::Z))
            {
                pause();

                for (u32 index = 0; index < battle.roleCount; ++index)
                {
                    BattleRole& role = this->battleRoles[index];
                    role.SetVitals(kRefill, kRefill, kRefill);
                    role.AddFury(services, BattleState::FillFury);
                }

                for (u32 index = 0; index < battle.roleCount; ++index)
                {
                    this->battleRoles[index].SetAttributes(kDebugAttack, kDebugDefense, kDebugAgility);
                }
            }

            auto hurtRoles = [this, &battle, &services](int hitPoints, i16 drain)
            {
                for (u32 index = 0; index < battle.roleCount; ++index)
                {
                    BattleRole& role = this->battleRoles[index];

                    if (role.autoControl != 1 && role.guestControl != 1)
                    {
                        role.Damage(services, hitPoints, drain, drain);
                    }
                }
            };

            if (pressed(Input::D))
            {
                pause();
                hurtRoles(kSmallHurt, kSmallDrain);
            }

            if (pressed(Input::F))
            {
                SleepMilliseconds(kDebugShortPause);
                hurtRoles(kBigHurt, kBigDrain);
            }

            if (pressed(Input::V))
            {
                pause();

                for (u32 index = 0; index < battle.enemyCount; ++index)
                {
                    this->battleEnemies[index].Damage(services, kEnemyHurt, 0, 0);
                }
            }

            if (pressed(Input::F9))
            {
                pause();
                this->talk.skipAll = (this->talk.skipAll + 1) % kToggleStates;
            }

            if (pressed(Input::E))
            {
                return 0;
            }

            if (pressed(Input::C))
            {
                battle.spellStage = static_cast<u16>(battle.spellStage | BattleState::SpellOver);
                battle.unk53BF74 = 0;
                battle.ClearActing();
                battle.unk53BFC0 = 0;
                battle.unk53BFC4 = 0;
                battle.actingUnit = -1;

                if (battle.roleActing == 1)
                {
                    battle.roleActing = 0;
                }

                if (battle.hitsAllRoles == 1)
                {
                    battle.hitsAllRoles = 0;
                }
            }

            if (pressed(Input::F5))
            {
                this->audio.StopMusic();
                this->PlayMusic(battle.battleMusic);
            }

            if (pressed(Input::F2))
            {
                pause();

                if (battle.unk53C02C == 1)
                {
                    battle.panelFlags &= ~BattleState::UnkPanel2;
                    battle.unk53C02C = 0;
                    this->battleMessages
                        .Add(kDebugMessageX, kDebugMessageY, kDebugMessageFrames, kNormalPact, BattleMessage::Centered);
                }
                else
                {
                    battle.panelFlags |= BattleState::UnkPanel2;
                    battle.unk53C02C = 1;
                    this->battleMessages.Add(
                        kDebugMessageX,
                        kDebugMessageY,
                        kDebugMessageFrames,
                        kAbsolutePact,
                        BattleMessage::Centered
                    );
                }
            }

            if (pressed(Input::W))
            {
                for (u32 index = 0; index < battle.enemyCount; ++index)
                {
                    BattleEnemy& enemy = this->battleEnemies[index];

                    if (!enemy.IsDefeated())
                    {
                        battle.unk502984[index] = static_cast<i32>(index);
                        battle.slotDamage[index] = 0;
                        enemy.Damage(services, kDefeatHurt, 0, 0);
                    }
                }

                battle.unk53BD88 = static_cast<i32>(battle.enemyCount);
                battle.unk53BF80 = 1;
                battle.unk53BFC0 = 1;
                battle.unk53BFC4 = 1;
                battle.roleOrder = {};
                battle.unk53AF30 = 0;
                battle.unk53AF34 = 0;
                std::fill_n(battle.turnTaken.begin(), BattleState::ClearedTurnUnits, 0);
                battle.slotRecords.fill(BattleSlotRecord{});
                battle.unk4A7626 = BattleState::NoUnit;
                battle.unk53BD80 = 0;
                battle.roleActing = 0;
                battle.unk53BF5C = 0;
                battle.turnUnit = 0;
                battle.currentUnit = 0;
                battle.actingUnit = -1;
                battle.result = 0;
            }
        }

        auto moveAll = [this, &battle](i16 step)
        {
            for (u32 index = 0; index < battle.roleCount; ++index)
            {
                this->battleRoles[index].Move(step, 0);
            }

            for (u32 index = 0; index < battle.enemyCount; ++index)
            {
                this->battleEnemies[index].Move(step, 0);
            }

            battle.shake = step;
        };

        if (pressed(Input::H))
        {
            moveAll(kDebugStep);
        }

        if (pressed(Input::J))
        {
            moveAll(-kDebugStep);
        }
    }

    if (pressed(Input::P))
    {
        battle.snapNext = battle.snapNext != 1 ? 1 : 0;
    }

    return 1;
}

// swd32.exe 0x0045DEE0: the debug overlay (unk5244E0): each enemy's hit points, lock (GetWord2A74), command and
// level, each role's lock and command, the slot records (攻擊順序), the party order (我方等待順序) and the draw order
// (排列順序), the acting and current units, each enemy's action gauge as a two-row bar of kGaugePixel at its place,
// and the state values (無敵, UM, 戰鬥, the menu, the counts, the aim, the locks, the picture cache, the frame).
void Game::DrawBattleDebug()
{
    smooth::Scene scene;
    smooth::TurnFrame(*this).DrawBattleDebugAdvance(scene);
    scene.Show(this->battleServices);
}

// swd32.exe 0x00466F70: the frame of the battle end states (not while a talk window or a battle message shows):
// 0x60 back to state 0; 0x61 the glow of the unit after the roles (a level-up role 1 once over); 0x62 the 煉符 result;
// 0x63 the end checked (every enemy down, unless the talk or unk53C048 ended it): a waiting refine (pendingAction)
// refines its enemy into a talisman (state 0x62 when its role is down or nothing came), otherwise 0x64; 0x64 the
// victory panel; 0x65 the level-ups one role at a time (0x70 once none is left); 0x66 the loot; 0x67 the defeat;
// 0x68 a pause; 0x6E the level-up stats; 0x6F the new spell; 0x70 the new special skills (0x71 after); 0x71 the
// masteries (0x66 after). The panels confirm themselves after BattleState::EndPanelFrames.
void Game::BattleEndFrame()
{
    constexpr i32 kEndBack = 0x60;  // BattleEndFrame
    constexpr i32 kEndGlow = 0x61;
    constexpr i32 kEndCheck = 0x63;
    constexpr i32 kEndQuietFrames = 0x1E;
    constexpr i16 kLevelUpPose = 2;
    constexpr i16 kStatsPose = 4;

    BattleState& battle = this->battleState;
    BattleMessages& messages = this->battleMessages;

    if (this->scene.talkWindows != nullptr || messages.messages != nullptr)
    {
        return;
    }

    auto levelRole = [this, &battle]() -> BattleRole&
    {
        return this->battleRoles[static_cast<std::size_t>(static_cast<i8>(battle.levelUpRole))];
    };

    auto noLevelRole = [&battle]
    {
        return battle.levelUpRole == BattleState::NoLevelUp;
    };

    switch (battle.result)
    {
        case kEndBack:
            battle.unk53BFC4 = 0;
            battle.choiceReady = 0;
            battle.result = 0;
            return;

        case kEndGlow:
        {
            // The original reads the unit after the roles even with every place taken.
            if (battle.roleCount >= this->battleRoles.size())
            {
                return;
            }

            const UnitPlacement& place = battle.rolePlaces[battle.roleCount];

            if (this->battleRoles[battle.roleCount].GlowAct(this->battleServices, place.x, place.y) == 1)
            {
                battle.levelUpRole = 1;
            }

            return;
        }

        case BattleState::EndCraft:
            battle.unk53BFC0 = 1;
            messages.DrawCraftResultPanel();
            return;

        case kEndCheck:
            this->EndCheckFrame();
            return;

        case BattleState::EndVictory:
            if (battle.victoryWithoutPanel == 1)
            {
                battle.endFade = 1;
                return;
            }

            this->DrawVictoryPanel();
            battle.roleActing = 0;
            battle.unk53BFC0 = 1;
            battle.unk53BFC4 = 1;
            battle.unk53BF74 = 1;
            battle.currentUnit = 0;

            if (++battle.endFrames >= BattleState::EndPanelFrames)
            {
                this->ConfirmKey();
            }

            return;

        case BattleState::EndLevelUps:
            if (noLevelRole())
            {
                this->CheckLevelUps();

                if (noLevelRole())
                {
                    battle.endFrames = 0;
                    battle.result = BattleState::EndSpecials;
                    return;
                }
            }

            if (battle.levelUpPending == 0)
            {
                if (!levelRole().IsDefeated())
                {
                    battle.levelUpPending = levelRole().RestartMainAct(kLevelUpPose, 0) ? 1 : 0;
                }

                if (battle.levelUpPending == 0)
                {
                    return;
                }
            }

            if (noLevelRole())
            {
                battle.endFrames = 0;
                battle.result = BattleState::EndSpecials;
            }
            else
            {
                this->DrawLevelUpPanel();
                ++battle.endFrames;
            }

            return;

        case BattleState::EndLoot:
            if (messages.lootCount == 0)
            {
                battle.endFade = 1;
                return;
            }

            if (++battle.endFrames >= BattleState::EndPanelFrames)
            {
                this->ConfirmKey();
            }

            messages.DrawLootPanel();
            return;

        case BattleState::BattleLostState:
            battle.unk53BFC0 = 1;
            battle.unk53BFC4 = 1;

            if ((battle.panelFlags & BattleState::UnkPanel8) != 0)
            {
                if (++battle.endFrames >= kEndQuietFrames)
                {
                    battle.endFrames = 0;
                    battle.endFade = 1;
                }

                return;
            }

            messages.DrawDefeatPanel();

            if (++battle.endFrames >= BattleState::EndPanelFrames)
            {
                this->ConfirmKey();
            }

            return;

        case BattleState::LostQuietly:
            battle.unk53BFC0 = 1;
            battle.unk53BFC4 = 1;

            if (++battle.endFrames > BattleState::EndMessageFrames)
            {
                this->ConfirmKey();
            }

            return;

        case BattleState::EndStats:
            if (battle.levelUpPending == 0 && !levelRole().IsDefeated())
            {
                battle.levelUpPending = levelRole().RestartMainAct(kStatsPose, 0) ? 1 : 0;
            }

            if (battle.levelUpPending != 0)
            {
                this->DrawLevelUpStats();
            }

            return;

        case BattleState::EndNewSpell:
            this->DrawNewSpell();
            ++battle.endFrames;
            return;

        case BattleState::EndSpecials:
            if (noLevelRole())
            {
                this->LearnSpecials();

                if (!noLevelRole())
                {
                    this->audio.PlaySound(BattleState::LearnedSound, this->config.soundVolume);

                    if (!levelRole().IsDefeated())
                    {
                        levelRole().RestartMainAct(BattleState::LearnedPose, 1);
                    }
                }

                if (noLevelRole())
                {
                    battle.endFrames = 0;
                    battle.result = BattleState::EndMastery;
                    return;
                }
            }

            this->DrawNewSpecial();
            ++battle.endFrames;
            return;

        case BattleState::EndMastery:
            if (noLevelRole())
            {
                this->AnnounceMastery();

                if (!noLevelRole())
                {
                    this->audio.PlaySound(BattleState::LearnedSound, this->config.soundVolume);

                    if (!levelRole().IsDefeated())
                    {
                        levelRole().RestartMainAct(BattleState::LearnedPose, 1);
                    }
                }

                if (noLevelRole())
                {
                    battle.result = BattleState::EndLoot;
                    battle.endFrames = 0;

                    if (messages.lootCount != 0)
                    {
                        this->audio.PlaySound(BattleState::LearnedSound, this->config.soundVolume);
                    }

                    return;
                }
            }

            messages.DrawMastery();
            ++battle.endFrames;
            return;

        default:
            return;
    }
}

// Battle state 0x63 of BattleEndFrame (inline in the original); see there. The refine: every role's turn reset, its
// command dropped and its effects cleared, the slot records and the acting unit cleared, the role of pendingActionRow
// set on command 0xE at the enemy pendingAction (1-based), and the talisman it refines added to the inventory as the
// first loot.
void Game::EndCheckFrame()
{
    constexpr u8 kCraftFailed = 2;
    constexpr i32 kRefineOrder = 0xE;

    BattleState& battle = this->battleState;
    BattleMessages& messages = this->battleMessages;
    battle.unk53BF1C = 0;
    battle.autoBattle = 0;
    battle.unk53C4C0 = 1;

    if (this->fightTalk.wonByTalk == 0 && battle.unk53C048 == 0)
    {
        u32 defeated = 0;

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            BattleEnemy& enemy = this->battleEnemies[index];
            enemy.SetAC0(0);

            if (enemy.IsDefeated())
            {
                ++defeated;
            }
        }

        if (defeated != battle.enemyCount)
        {
            battle.result = 0;
            return;
        }
    }

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        this->battleRoles[index].SetAC0(0);
    }

    battle.TakePendingAction();

    if (battle.pendingActionRow == 0 && battle.pendingAction == 0)
    {
        messages.craftSucceeded = 0;
        battle.result = BattleState::EndVictory;
        return;
    }

    if (messages.craftSucceeded != 0)
    {
        return;
    }

    const auto row = static_cast<std::size_t>(static_cast<u16>(battle.pendingActionRow));
    BattleRole& role = this->battleRoles[row];

    if (role.IsDefeated())
    {
        battle.result = BattleState::EndCraft;
        messages.craftSucceeded = kCraftFailed;
        return;
    }

    for (u32 index = 0; index < battle.roleCount; ++index)
    {
        BattleRole& each = this->battleRoles[index];
        each.ResetTurn(this->battleServices);
        each.CancelCommand();
        each.ExpireEffects(this->battleServices, 1);
    }

    battle.slotRecords.fill(BattleSlotRecord{});
    battle.ClearActing();
    battle.turnCommand = kRefineOrder;
    battle.actingUnit = -1;
    battle.turnTaken[row + static_cast<std::size_t>(BattleState::FirstRoleUnit)] = kRefineOrder;
    role.Retarget(0);
    role.SetCommand(battle.turnCommand);
    battle.gathersParty = 1;
    battle.unk53BF60 = 0;
    battle.unk53BF5C = 0;
    battle.unk53BF74 = 0;
    battle.actingUnit = static_cast<i32>(row) + BattleState::FirstRoleUnit;
    battle.turnUnit = static_cast<i32>(row) + BattleState::FirstRoleUnit;
    battle.pendingOrders[row].atParty = 1;
    battle.choiceReady = 0;
    battle.aimTarget = static_cast<u16>(battle.pendingAction);
    battle.unk53BFC4 = 0;
    battle.unk53BFC0 = 0;
    battle.currentUnit = 0;
    const u16 proficiency = role.Unk1EProficiency(this->battleServices);
    const u8 level = this->party.roles[static_cast<std::size_t>(battle.partyRoles[row])].level;
    const auto aimed = static_cast<std::size_t>(static_cast<u16>(battle.pendingAction)) - 1;

    // An enemy 0 is read before the first enemy by the original: taken as refining nothing.
    const u16 talisman =
        aimed < this->battleEnemies.size()
            ? this->battleEnemies[aimed].RefineTalisman(this->battleServices, this->database, proficiency, level)
            : 0;

    if (talisman == 0)
    {
        messages.craftSucceeded = kCraftFailed;
        return;
    }

    ObjectRecord* record = AddOneItem(this->party.inventory, talisman, 1, this->database);
    messages.lootNames[0] =
        record != nullptr ? std::string_view(record->data.name.data(), ObjectName(*record).size()) : std::string_view();
    messages.craftSucceeded = 1;
    --battle.unk53C4B0;
}

}  // namespace swd3
