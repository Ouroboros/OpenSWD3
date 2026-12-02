#include "battle/smooth/smooth_turn.h"

#include <array>
#include <string>

#include "battle/smooth/smooth_hud.h"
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

// What Game::DrawEscortList decides of the frame; the draws into `scene`.
void TurnFrame::DrawEscortListAdvance(int x, int y, Scene& scene)
{
    constexpr int kEscortShadeHeight = 0x58;
    constexpr int kEscortTitleX = 0xFC;
    static constexpr std::u8string_view kEscortTitle = u8"佈置護駕";  // swd32.exe 0x004A79D0
    constexpr int kEscortBodyBottom = 0x104;
    constexpr int kEscortBarLeft = 2;
    constexpr int kEscortBarUp = 0x12;
    constexpr int kEscortAdvance = 0x12;
    constexpr int kEscortRowTop = 8;
    constexpr int kEscortNameX = 0xC;
    constexpr int kEscortNoneTop = 0x1E;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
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
        kEscortShadeHeight,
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
        kEscortTitleX,
        TurnFrame::EscortTitleTop,
        Big5(kEscortTitle),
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
        kEscortBodyBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    Box(game.painter,
        x - kEscortBarLeft,
        y + BattleState::SpecialRowHeight * battle.guardCursor - kEscortBarUp,
        TurnFrame::EscortShadeWidth,
        BattleState::ListBarHeight,
        TurnFrame::ListBarRed,
        TurnFrame::ListBarGreen,
        0,
        FillMode::Gradient,
        scene);

    for (int left = battle.escortCount; left > 0; --left)
    {
        font.SetAdvance(kEscortAdvance);
        const BattleRole& escort = game.battleRoles[battle.roleCount - static_cast<u32>(left)];
        const int rowY = y + BattleState::SpecialRowHeight * (battle.escortCount - left) + kEscortRowTop;
        font.DrawText(
            game.drawSurface,
            x + kEscortNameX,
            rowY,
            ObjectName(*escort.Data()),
            Painter::WhitePixel,
            TextFont::BoldOutline
        );
    }

    if (battle.escortCount == 1)
    {
        font.DrawText(
            game.drawSurface,
            x + kEscortNameX,
            y + kEscortNoneTop,
            Big5(ItemNode::EmptyName),
            Painter::WhitePixel,
            TextFont::BoldOutline
        );
    }

    font.SetAdvance(TurnFrame::ListAdvance);
}

// What Game::DrawTargetTag decides of the frame; the draws into `scene`.
void TurnFrame::DrawTargetTagAdvance(int x, int y, Scene& scene)
{
    constexpr int kTagMirrorRight = 0x276;  // the name tag of the aimed enemy
    constexpr int kTagFrameHeight = 0x10;
    constexpr int kTagNameX = 2;
    constexpr u16 kKnownHitPoints = 10;  // bestiary counts that show the hit points and the gauge
    constexpr u16 kKnownGauge = 0xF;
    static constexpr std::u8string_view kHitPointsFormat = u8"生命:%d/%d";  // swd32.exe 0x004A79DC
    constexpr int kTagHitPointsLeft = 0x8C;
    constexpr int kTagHitPointsGap = 0xA;
    constexpr int kTagHitPointsUp = 2;
    constexpr int kTagGaugeTop = 0x11;
    constexpr int kTagGaugeHeight = 3;
    constexpr u32 kTagGaugeRed = 0x18;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleServices& services = game.battleServices;
    ScenePainter painter(services, scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);
    // Without a current unit (the auto battle) the original reads the order before the first: taken as not set.
    const bool partyOrder =
        battle.currentUnit >= BattleState::FirstRoleUnit &&
        battle.pendingOrders[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)].atParty == 1;

    if (partyOrder || battle.unk53BF88 == 1 || battle.aimTarget <= 0 ||
        battle.aimTarget > static_cast<i32>(battle.enemyCount))
    {
        return;
    }

    BattleEnemy& enemy = game.battleEnemies[static_cast<std::size_t>(battle.aimTarget - 1)];
    const std::string name = ObjectName(*enemy.Data());
    const int halves = static_cast<int>(name.size()) / 2;
    const int left = battle.mirrored == 1 ? kTagMirrorRight - TurnFrame::TagCharWidth * halves - x : x;
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    const int width = TurnFrame::TagCharWidth * halves;
    Box(game.painter,
        left - TurnFrame::TagMargin,
        y - TurnFrame::TagMargin,
        width + 2 * TurnFrame::TagMargin,
        BattleState::ListBarHeight,
        0,
        TurnFrame::ThrowShade,
        TurnFrame::ThrowShade,
        FillMode::Tint,
        scene);
    const int right = left + width;
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        left,
        y,
        right,
        y + kTagFrameHeight,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    font.SetAdvance(TurnFrame::TagCharWidth);
    font.DrawText(game.drawSurface, left + kTagNameX, y, name, Painter::WhitePixel, TextFont::BoldOutline);
    font.SetAdvance(TurnFrame::ListAdvance);
    const u16 known =
        static_cast<u16>(FindCounterValue(game.party.fame.lists[Fame::FameList], static_cast<i16>(enemy.ActId())));

    if (known >= kKnownHitPoints)
    {
        i32 hitPoints = 0;
        i32 maximum = 0;
        enemy.GetHitPoints(hitPoints, maximum);
        const std::string text = WinFormat(kHitPointsFormat, {hitPoints, maximum});
        const int textX = battle.mirrored != 0 ? left - kTagHitPointsLeft : right + kTagHitPointsGap;
        font.DrawText(game.drawSurface, textX, y - kTagHitPointsUp, text, Painter::WhitePixel, TextFont::BoldOutline);
    }

    if (known < kKnownGauge)
    {
        return;
    }

    const auto gauge = static_cast<u16>(enemy.GaugeLength(game.battleServices));

    if (gauge == 0)
    {
        return;
    }

    const int barX = battle.mirrored != 0 ? left - kTagHitPointsLeft : right + kTagHitPointsGap;
    HudFrame(game.battleHud)
        .FillColor(barX, y + kTagGaugeTop, gauge, kTagGaugeHeight, painter.MakeColor(kTagGaugeRed, 0, 0), scene);
}

// What Game::DrawControlMenu decides of the frame; the draws into `scene`.
void TurnFrame::DrawControlMenuAdvance(int x, int y, int cursor, Scene& scene)
{
    constexpr int kControlTiles = 0x234E;  // the 控制 menu
    constexpr int kControlBoxLeft = 8;
    constexpr int kControlTitleUp = 0x28;
    constexpr int kControlTitleTextUp = 0x20;
    constexpr int kControlColumns = 4;
    constexpr int kControlTitleRows = 2;
    constexpr i8 kControlFill = 0x48;
    static constexpr std::u8string_view kSpecialFormat = u8"特殊%d";  // swd32.exe 0x004A79F0
    static constexpr std::u8string_view kReleaseName = u8"釋放";      // swd32.exe 0x004A79E8

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    SceneFont font(game.mediumFont, scene);
    BattleEnemy& enemy = game.battleEnemies[static_cast<std::size_t>(static_cast<i16>(battle.controlledEnemy))];

    auto entry = [&game, &font, x](int top, const std::string& text, bool chosen)
    {
        font.SetBackground(TextFont::NoBackground);
        font.DrawText(game.drawSurface, x, top, text, Painter::WhitePixel, TextFont::BoldOutline);

        if (chosen)
        {
            font.SetBackground(TurnFrame::HighlightBackground);
            font.DrawText(game.drawSurface, x, top, text, Painter::WhitePixel, TextFont::BoldOutline);
        }
    };

    HudFrame(game.battleHud)
        .DrawTileBoxAdvance(
            kControlTiles,
            x - kControlBoxLeft,
            y - kControlTitleUp,
            kControlColumns,
            kControlTitleRows,
            kControlFill,
            scene
        );
    font.DrawText(
        game.drawSurface,
        x,
        y - kControlTitleTextUp,
        Big5(BattleState::AccessoryCommandNames[BattleState::ControlCommand - BattleState::FirstAccessoryCommand]),
        Painter::WhitePixel,
        TextFont::BoldOutline
    );
    HudFrame(game.battleHud)
        .DrawTileBoxAdvance(
            kControlTiles,
            x - kControlBoxLeft,
            y - kControlBoxLeft,
            kControlColumns,
            battle.controlRows,
            kControlFill,
            scene
        );
    font.SetShadow(0);
    entry(y, Big5(BattleState::FixedCommandNames[0]), cursor == 1);
    int shown = 0;
    int number = 1;
    int top = y;

    for (int choice = 0; choice < BattleState::ControlObjects; ++choice)
    {
        std::string name;
        u32 id = 0;

        if (enemy.ItemName(game.database, choice, name, id) != 1)
        {
            continue;
        }

        ++shown;
        ++number;
        top += BattleState::ListRowHeight;
        entry(top, name, cursor == number);

        if (cursor == number)
        {
            battle.unk53BD48 = 0;
            battle.orderedSkill = static_cast<i32>(id);
        }
    }

    number = shown + 1;
    top = y + BattleState::ListRowHeight * shown;

    for (int choice = 0; choice < BattleState::ControlSkills; ++choice)
    {
        std::string name;

        if (enemy.SkillName(game.database, choice, name) != 1)
        {
            continue;
        }

        ++shown;
        ++number;
        top += BattleState::ListRowHeight;
        entry(top, WinFormat(kSpecialFormat, {choice + 1}), cursor == number);

        if (cursor == number)
        {
            battle.orderedSkill = 0;
            battle.unk53BD48 = choice + 1;
        }
    }

    const int last = shown + 1;
    entry(y + BattleState::ListRowHeight * last, Big5(kReleaseName), cursor == last + 1);
    font.SetBackground(TextFont::NoBackground);
}

}  // namespace swd3::smooth
