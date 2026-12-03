#include "battle/smooth/smooth_turn.h"

#include <algorithm>
#include <array>
#include <string>

#include "battle/smooth/smooth_messages.h"
#include "core/format.h"
#include "draw/painter.h"
#include "font/text_font.h"
#include "game/game.h"
#include "item/item_list.h"
#include "org/fame.h"
#include "text/big5.h"
#include "ui/ui_draw.h"

namespace swd3::smooth
{

namespace
{

constexpr int kVictoryShadeExtra = 0x28;  // the 戰鬥勝利 panel
constexpr int kVictoryGrowDivisor = 2;
constexpr int kVictoryTextX = 0xD0;
constexpr int kLevelUpGrowDivisor = 3;
constexpr u16 kLearnedSkillColor = 0xF000;

}  // namespace

// What Game::DrawVictoryPanel decides of the frame; the draws into `scene`.
void TurnFrame::DrawVictoryPanelAdvance(Scene& scene)
{
    constexpr int kVictoryTitleX = 0xF8;
    static constexpr std::u8string_view kVictoryTitle = u8"戰鬥勝利";  // swd32.exe 0x004A7A2C
    constexpr u16 kGoldGiven = 0x8000;  // BattleState::unk53BF12: the gold of the battle is given
    constexpr u16 kGoldMask = 0x7FFF;
    constexpr u32 kManyEnemies = 3;
    constexpr int kVictoryBodyBottom = 0x11C;
    constexpr int kVictoryExperienceY = 0xDC;
    constexpr int kVictoryGoldY = 0xF0;
    constexpr int kVictoryProficiencyY = 0x104;
    static constexpr std::u8string_view kExperienceLine = u8"每人得到經驗值:%d";   // swd32.exe 0x004A7A18
    static constexpr std::u8string_view kGoldLine = u8"得到銀幣:%d";               // swd32.exe 0x004A7A0C
    static constexpr std::u8string_view kProficiencyLine = u8"得到法寶經驗值:%d";  // swd32.exe 0x004A79F8

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleServices& services = game.battleServices;
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        TurnFrame::EscortShadeX,
        TurnFrame::EscortShadeY,
        TurnFrame::EscortShadeWidth,
        messages.panelHeight + kVictoryShadeExtra,
        0,
        TurnFrame::ListShade,
        TurnFrame::ListShade,
        FillMode::Blend,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        TurnFrame::EscortFrameLeft,
        TurnFrame::EscortTitleTop,
        TurnFrame::EscortFrameRight,
        TurnFrame::EscortTitleBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    font.DrawText(
        game.drawSurface,
        kVictoryTitleX,
        TurnFrame::EscortTitleTop,
        Big5(kVictoryTitle),
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        TurnFrame::EscortFrameLeft,
        TurnFrame::EscortBodyTop,
        TurnFrame::EscortFrameRight,
        messages.panelHeight + TurnFrame::EscortBodyTop,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );

    if ((battle.unk53BF12 & kGoldGiven) == 0)
    {
        game.audio.StopMusic();
        game.audio.StopAllSounds();
        game.audio.PlaySound(SoundEffects::VictorySound, game.config.soundVolume);

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            const u16 drop = game.battleEnemies[index].RollDrop(services);

            if (drop == 0)
            {
                continue;
            }

            const auto known = std::find(battle.lootIds.begin(), battle.lootIds.end(), drop);

            if (known != battle.lootIds.end())
            {
                AddOneItem(game.party.inventory, drop, 1, game.database);
                ++messages.lootCounts[static_cast<std::size_t>(known - battle.lootIds.begin())];
                continue;
            }

            // The original appends past its ten slots when more objects drop.
            const std::size_t slot = messages.lootCount;
            ObjectRecord* record = AddOneItem(game.party.inventory, drop, 1, game.database);

            if (slot >= battle.lootIds.size())
            {
                continue;
            }

            ++messages.lootCounts[slot];
            ++messages.lootCount;
            messages.lootNames[slot] = record != nullptr
                                           ? std::string_view(record->data.name.data(), ObjectName(*record).size())
                                           : std::string_view();
            battle.lootIds[slot] = drop;
        }

        for (u32 index = 0; index < battle.roleCount; ++index)
        {
            BattleRole& role = game.battleRoles[index];

            if (role.autoControl == 1 || role.guestControl == 1 || role.IsDefeated())
            {
                continue;
            }

            const auto partyRole = static_cast<std::size_t>(battle.partyRoles[index]);
            RoleRecord& record = game.party.roles[partyRole];

            if (record.level < battle.timingWindow)
            {
                record.totalExperience += battle.unk53BF14;
            }

            if (role.StepWornCounters(game.party.fame.lists[Fame::ProficiencyList], battle.unk53BF16) == 1)
            {
                battle.accessoryGained = 1;
            }

            i32& battles = game.party.battleBlocks[partyRole].values[RoleBattleBlock::SpecialPoints];
            ++battles;

            if (battle.enemyCount >= kManyEnemies)
            {
                ++battles;
            }

            role.ExpireEffects(services, 1);
            role.RestartMainAct(1, 1);
        }

        battle.endFrames = 0;
        battle.unk53BF12 = static_cast<u16>(battle.unk53BF12 | kGoldGiven);
        game.party.variables[Party::Gold] += battle.unk53BF12 & kGoldMask;
    }

    if (messages.GrowPanel(TurnFrame::EscortBodyTop, kVictoryBodyBottom, kVictoryGrowDivisor) != 1)
    {
        return;
    }

    font.DrawText(
        game.drawSurface,
        kVictoryTextX,
        kVictoryExperienceY,
        WinFormat(kExperienceLine, {static_cast<i32>(battle.unk53BF14)}),
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    font.DrawText(
        game.drawSurface,
        kVictoryTextX,
        kVictoryGoldY,
        WinFormat(kGoldLine, {static_cast<i32>(battle.unk53BF12 & kGoldMask)}),
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    font.DrawText(
        game.drawSurface,
        kVictoryTextX,
        kVictoryProficiencyY,
        WinFormat(kProficiencyLine, {static_cast<i32>(battle.unk53BF16)}),
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
}

// What Game::DrawLevelUpPanel decides of the frame; the draws into `scene`.
void TurnFrame::DrawLevelUpPanelAdvance(Scene& scene)
{
    constexpr int kLevelUpTitleX = 0x108;
    static constexpr std::u8string_view kLevelUpTitle = u8"升級";  // swd32.exe 0x004A7A44
    static constexpr std::u8string_view kLevelUpLine =
        u8"%s升第%d級";  // swd32.exe 0x004A7A38: the name and the new level
    constexpr int kLevelUpBodyBottom = 0xF4;
    constexpr int kLevelUpTextY = 0xDC;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.levelUpRole != BattleState::NoLevelUp || battle.learnedPending == 1)
    {
        messages.panelAct.id = BattleMessages::PanelAct;
        messages.panelAct.action = 0;
        game.acts.Run(messages.panelAct);
        Box(game.painter,
            TurnFrame::EscortShadeX,
            TurnFrame::EscortShadeY,
            TurnFrame::EscortShadeWidth,
            messages.panelHeight + kVictoryShadeExtra,
            0,
            TurnFrame::ListShade,
            TurnFrame::ListShade,
            FillMode::Blend,
            scene);
        WindowFrame(
            game.painter,
            game.archive,
            messages.panelAct.frame,
            TurnFrame::EscortFrameLeft,
            TurnFrame::EscortTitleTop,
            TurnFrame::EscortFrameRight,
            TurnFrame::EscortTitleBottom,
            0,
            TurnFrame::ListFrameBorder,
            scene
        );
        font.DrawText(
            game.drawSurface,
            kLevelUpTitleX,
            TurnFrame::EscortTitleTop,
            Big5(kLevelUpTitle),
            TurnFrame::TitleColor,
            TextFont::BoldOutline
        );
        WindowFrame(
            game.painter,
            game.archive,
            messages.panelAct.frame,
            TurnFrame::EscortFrameLeft,
            TurnFrame::EscortBodyTop,
            TurnFrame::EscortFrameRight,
            messages.panelHeight + TurnFrame::EscortBodyTop,
            0,
            TurnFrame::ListFrameBorder,
            scene
        );
    }

    if (messages.GrowPanel(TurnFrame::EscortBodyTop, kLevelUpBodyBottom, kLevelUpGrowDivisor) != 1 ||
        battle.levelUpRole == BattleState::NoLevelUp)
    {
        return;
    }

    const auto role = static_cast<std::size_t>(battle.partyRoles[battle.levelUpRole]);
    const Party::Name& name = game.party.names[role];
    const std::string roleName(name.data(), std::find(name.begin(), name.end(), '\0') - name.begin());
    const std::string text = WinFormat(kLevelUpLine, {roleName, static_cast<i32>(game.party.roles[role].level)});
    font.DrawText(game.drawSurface, kVictoryTextX, kLevelUpTextY, text, TurnFrame::TitleColor, TextFont::BoldOutline);
}

// What Game::DrawLearnedBox decides of the frame; the draws into `scene`.
void TurnFrame::DrawLearnedBoxAdvance(std::u8string_view line, bool sound, Scene& scene)
{
    static constexpr std::string_view kBracketFormat = "[%s]";  // swd32.exe 0x004A7AAC
    constexpr int kLearnedShadeX = 0xF6;
    constexpr int kLearnedFrameLeft = 0xFA;
    constexpr int kLearnedBodyBottom = 0xEC;
    constexpr int kLearnedTextX = 0x104;
    constexpr int kLearnedTextY = 0xBC;
    constexpr int kLearnedSkillY = 0xD2;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.learnedPending != 1)
    {
        return;
    }

    if (sound && messages.panelHeight == 0)
    {
        game.audio.PlaySound(SoundEffects::LearnedSound, game.config.soundVolume);
    }

    const auto role = static_cast<std::size_t>(battle.partyRoles[battle.levelUpRole]);
    const Party::Name& roleName = game.party.names[role];
    const std::string name(roleName.data(), std::find(roleName.begin(), roleName.end(), '\0') - roleName.begin());
    const std::string text = WinFormat(line, {name});
    const int halves = static_cast<int>(text.size()) / 2;
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        kLearnedShadeX,
        TurnFrame::EscortShadeY,
        TurnFrame::TagCharWidth * halves + 2 * TurnFrame::TagMargin,
        messages.panelHeight + 2 * TurnFrame::TagMargin,
        0,
        TurnFrame::ListShade,
        TurnFrame::ListShade,
        FillMode::Blend,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        kLearnedFrameLeft,
        TurnFrame::EscortTitleTop,
        TurnFrame::TagCharWidth * halves + kLearnedFrameLeft,
        messages.panelHeight + TurnFrame::EscortTitleTop,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );

    if (messages.GrowPanel(TurnFrame::EscortTitleTop, kLearnedBodyBottom, kLevelUpGrowDivisor) != 1)
    {
        return;
    }

    font.DrawText(game.drawSurface, kLearnedTextX, kLearnedTextY, text, Painter::WhitePixel, TextFont::BoldOutline);
    const std::string skill = WinFormat(kBracketFormat, {battle.lastLearned.name});
    const int quarters = static_cast<int>(skill.size()) >> 2;
    const int skillX = ((TurnFrame::ListAdvance * halves) >> 1) - TurnFrame::ListAdvance * quarters + kLearnedFrameLeft;
    font.DrawText(game.drawSurface, skillX, kLearnedSkillY, skill, kLearnedSkillColor, TextFont::BoldOutline);
}

// What Game::DrawLevelUpStats decides of the frame; the draws into `scene`.
void TurnFrame::DrawLevelUpStatsAdvance(Scene& scene)
{
    constexpr std::size_t kStatLines = 7;
    constexpr u16 kRollSound = 0x125;
    constexpr std::size_t kStatRolls = 9;  // the stats of a level-up
    constexpr int kStatsShadeY = 0x4C;
    constexpr int kStatsShadeWidth = 0xD4;
    constexpr int kStatsTitleTop = 0x50;
    constexpr int kStatsTitleBottom = 0x60;
    constexpr int kStatsFrameRight = 0x190;
    constexpr int kStatsTitleX = 0x118;
    constexpr int kStatsBodyTop = 0x70;
    constexpr int kStatsBodyBottom = 0x10C;
    constexpr int kStatsTextX = 0xD8;
    constexpr int kStatsFirstY = 0x78;
    constexpr int kStatsLineHeight = 0x14;
    static constexpr std::array<std::u8string_view, kStatLines> kStatLabels = {
        u8"生命力:%4d",  // swd32.exe 0x004A7AA0
        u8"魔法力:%4d",  // swd32.exe 0x004A7A94
        u8"體  力:%4d",  // swd32.exe 0x004A7A88
        u8"力  量:%4d",  // swd32.exe 0x004A7A7C
        u8"耐  力:%4d",  // swd32.exe 0x004A7A70
        u8"智  慧:%4d",  // swd32.exe 0x004A7A64
        u8"敏  捷:%4d",  // swd32.exe 0x004A7A58
    };

    static constexpr std::string_view kArrow = " ==> ";         // swd32.exe 0x004A7A50
    static constexpr std::string_view kNewValueFormat = "%4d";  // swd32.exe 0x004A7A4C
    constexpr int kStatsArrowX = 0x136;
    constexpr int kStatsNewX = 0x158;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.levelUpRole == BattleState::NoLevelUp)
    {
        return;
    }

    const auto partyRole = static_cast<std::size_t>(battle.partyRoles[battle.levelUpRole]);
    const RoleRecord& now = game.party.roles[partyRole];
    const RoleRecord& before = battle.levelUpBefore;
    std::array<i16, kStatRolls>& rolls = battle.statRolls;
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        TurnFrame::EscortShadeX,
        kStatsShadeY,
        kStatsShadeWidth,
        messages.panelHeight + kVictoryShadeExtra,
        0,
        TurnFrame::ListShade,
        TurnFrame::ListShade,
        FillMode::Blend,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        TurnFrame::EscortFrameLeft,
        kStatsTitleTop,
        kStatsFrameRight,
        kStatsTitleBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    const Party::Name& name = game.party.names[partyRole];
    const std::string roleName(name.data(), std::find(name.begin(), name.end(), '\0') - name.begin());
    font.DrawText(
        game.drawSurface,
        kStatsTitleX,
        kStatsTitleTop,
        roleName,
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        TurnFrame::EscortFrameLeft,
        kStatsBodyTop,
        kStatsFrameRight,
        messages.panelHeight + kStatsBodyTop,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );

    if (messages.GrowPanel(kStatsBodyTop, kStatsBodyBottom, kVictoryGrowDivisor) != 1)
    {
        return;
    }

    const std::array<i32, kStatLines> old = {
        before.maxHitPoints,
        before.maxSpirit,
        before.maxStamina,
        static_cast<u16>(before.strength),
        static_cast<u16>(before.endurance),
        static_cast<u16>(before.wisdom),
        static_cast<u16>(before.agility),
    };

    for (std::size_t line = 0; line < kStatLines; ++line)
    {
        const int y = kStatsFirstY + kStatsLineHeight * static_cast<int>(line);
        font.DrawText(
            game.drawSurface,
            kStatsTextX,
            y,
            WinFormat(kStatLabels[line], {old[line]}),
            Painter::WhitePixel,
            TextFont::BoldOutline
        );
    }

    const bool showNow = battle.levelUpFrames == BattleState::ShowNow;

    if (showNow)
    {
        rolls = {};
    }
    else
    {
        if (battle.levelUpFrames == BattleState::RollStart - 1)
        {
            rolls[0] = static_cast<i16>(now.maxHitPoints - before.maxHitPoints);
            rolls[1] = static_cast<i16>(now.maxSpirit - before.maxSpirit);
            rolls[2] = static_cast<i16>(now.maxStamina - before.maxStamina);
            rolls[3] = static_cast<i16>(now.strength - before.strength);
            rolls[4] = static_cast<i16>(now.endurance - before.endurance);
            rolls[5] = static_cast<i16>(now.wisdom - before.wisdom);
            rolls[6] = static_cast<i16>(now.agility - before.agility);
            rolls[7] = static_cast<i16>(now.rapport - before.rapport);
            rolls[8] = static_cast<i16>(now.reaction - before.reaction);
        }

        if (battle.levelUpFrames < BattleState::RollStart && ++battle.levelUpFrames < BattleState::RollStart)
        {
            return;
        }
    }

    auto rise = [&game, &font](int y, i32 value)
    {
        font.DrawText(game.drawSurface, kStatsArrowX, y, kArrow, Painter::WhitePixel, TextFont::BoldOutline);
        font.DrawText(
            game.drawSurface,
            kStatsNewX,
            y,
            WinFormat(kNewValueFormat, {value}),
            kLearnedSkillColor,
            TextFont::BoldOutline
        );
    };

    auto tick = [&game]
    {
        game.audio.PlaySound(kRollSound, game.config.soundVolume);
    };

    auto lineY = [](int line)
    {
        return kStatsFirstY + kStatsLineHeight * line;
    };

    if (now.maxHitPoints > before.maxHitPoints)
    {
        rise(lineY(0), now.maxHitPoints - rolls[0]);

        if (rolls[0] > 0)
        {
            --rolls[0];
            tick();
        }
    }

    if (now.maxSpirit > before.maxSpirit)
    {
        rise(lineY(1), now.maxSpirit - rolls[1]);

        if (rolls[0] == 0 && rolls[1] > 0)
        {
            --rolls[1];
            tick();
        }
    }

    if (now.maxStamina > before.maxStamina)
    {
        rise(lineY(2), now.maxStamina - rolls[2]);

        if (rolls[1] == 0 && rolls[2] > 0)
        {
            --rolls[2];
            tick();
        }
    }

    // The attributes compare and count unsigned.
    auto attribute = [&](std::size_t line, i16 newValue, i16 oldValue, std::size_t roll, bool ready)
    {
        if (static_cast<u16>(newValue) <= static_cast<u16>(oldValue))
        {
            return;
        }

        rise(lineY(static_cast<int>(line)), static_cast<u16>(newValue) - static_cast<u16>(rolls[roll]));

        if (ready && rolls[roll] != 0)
        {
            rolls[roll] = static_cast<i16>(rolls[roll] - 1);
            tick();
        }
    };

    attribute(3, now.strength, before.strength, 3, true);
    attribute(4, now.endurance, before.endurance, 4, rolls[3] == 0);
    attribute(5, now.wisdom, before.wisdom, 5, rolls[4] == 0);
    attribute(6, now.agility, before.agility, 6, rolls[5] == 0);
}

}  // namespace swd3::smooth
