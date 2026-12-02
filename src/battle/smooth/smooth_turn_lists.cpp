#include "battle/smooth/smooth_turn.h"

#include <algorithm>
#include <array>
#include <string>

#include "battle/smooth/smooth_hud.h"
#include "battle/smooth/smooth_messages.h"
#include "core/format.h"
#include "draw/painter.h"
#include "font/text_font.h"
#include "game/game.h"
#include "item/item_list.h"
#include "platform/display.h"
#include "text/big5.h"
#include "ui/ui_draw.h"

namespace swd3::smooth
{

namespace
{

constexpr int kTabEffect = 0x2394;  // the page tabs of the list of state 2
constexpr int kTabsDrop = 0x20;
constexpr int kOpenTabFrame = 4;
constexpr int kListBoxDrop = 0x24;
constexpr int kListBoxWidth = 0xBE;
constexpr int kListBoxHeight = 0x98;
constexpr int kListFrameInset = 6;
constexpr int kListFrameTop = 0x28;
constexpr int kListFrameRight = 0xBA;
constexpr int kListFrameBottom = 0xB8;
constexpr int kThrowTitleTop = 8;
constexpr int kThrowTitleBottom = 0x18;
constexpr int kThrowTitleX = 0x50;
constexpr int kListRowTop = 0x2C;
constexpr int kListNameX = 0x10;
constexpr int kListCountX = 0x90;
constexpr std::string_view kCountFormat = "%2d";  // swd32.exe 0x004A79CC
constexpr int kListBarTop = 0x28;
constexpr u16 kSkillListEnd = 0xFFFF;
constexpr int kSpecialBarWidth = 0xC0;
constexpr int kDescriptionTop = 0x15E;
constexpr int kDescriptionHeight = 0x28;
constexpr int kDescriptionGreen = 5;
constexpr int kDescriptionBlue = 0x1F;
constexpr int kDescriptionCentre = 0x140;
constexpr int kDescriptionTextTop = 0x168;

}  // namespace

// What Game::DrawListTabs decides of the frame; the draws into `scene`.
void TurnFrame::DrawListTabsAdvance(int x, int y, Scene& scene)
{
    constexpr i32 kListPanelFrames = 0xA;
    constexpr i32 kListGrowStep = 2;
    constexpr i32 kListGrowMost = 7;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    const int tabsY = y + kTabsDrop;
    int tabX = x + BattleState::TabWidth * (BattleState::ListPages - 1);

    for (int tab = BattleState::ListPages - 1; tab >= 0; --tab)
    {
        HudFrame(game.battleHud).DrawEffectAtAdvance(kTabEffect, tab, tabX, tabsY, 0, scene);
        tabX -= BattleState::TabWidth;
    }

    HudFrame(game.battleHud)
        .DrawEffectAtAdvance(
            kTabEffect,
            battle.listPage + kOpenTabFrame,
            x + BattleState::TabWidth * battle.listPage,
            tabsY,
            0,
            scene
        );
    game.mediumFont.SetBackground(TurnFrame::HighlightBackground);
    game.mediumFont.SetBackground(TextFont::NoBackground);
    messages.panelAct = ActState{};
    battle.listPanelFrames = kListPanelFrames;
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        x,
        y + kListBoxDrop,
        kListBoxWidth,
        kListBoxHeight,
        0,
        TurnFrame::ListShade,
        TurnFrame::ListShade,
        FillMode::Quarter,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kListFrameTop,
        x + kListFrameRight,
        y + kListFrameBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    battle.menuGrow = std::min(battle.menuGrow + kListGrowStep, kListGrowMost);
}

// What Game::DrawThrowList decides of the frame; the draws into `scene`.
void TurnFrame::DrawThrowListAdvance(int x, int y, int cursor, int top, Scene& scene)
{
    constexpr int kThrowBoxHeight = 0xBC;                        // the 投擲 list
    static constexpr std::u8string_view kThrowTitle = u8"投擲";  // swd32.exe 0x004A76A0
    constexpr int kListBarWidth = 0xC2;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    messages.panelAct = ActState{};
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        x,
        y,
        kListBoxWidth,
        kThrowBoxHeight,
        0,
        TurnFrame::ThrowShade,
        TurnFrame::ThrowShade,
        FillMode::Tint,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kThrowTitleTop,
        x + kListFrameRight,
        y + kThrowTitleBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kListFrameTop,
        x + kListFrameRight,
        y + kListFrameBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    font.DrawText(
        game.drawSurface,
        x + kThrowTitleX,
        y + kThrowTitleTop,
        kThrowTitle,
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    font.SetAdvance(TurnFrame::ListAdvance);
    battle.roleListEntries = 0;
    role.CountObjects(BattleState::ThrowCategory, battle.roleListEntries);
    role.ShowAllItems();
    int entry = top;
    int row = 0;

    while (true)
    {
        const int next = entry + 1;
        std::string name;
        u16 count = 0;

        if (role.ListedObject(next, name, count) == 0)
        {
            break;
        }

        if (row >= BattleState::ListRowsShown)
        {
            font.SetBackground(TextFont::NoBackground);
            return;
        }

        const int rowY = y + BattleState::ListRowHeight * row;
        font.DrawText(
            game.drawSurface,
            x + kListNameX,
            rowY + kListRowTop,
            name,
            battle.lightColor,
            TextFont::BoldOutline
        );
        const std::string number = WinFormat(kCountFormat, {static_cast<i32>(static_cast<i16>(count))});
        font.DrawText(
            game.drawSurface,
            x + kListCountX,
            rowY + kListRowTop,
            number,
            battle.lightColor,
            TextFont::BoldOutline
        );

        if (cursor == row + 1)
        {
            font.DrawText(
                game.drawSurface,
                x + kListNameX - 1,
                rowY + kListRowTop - 1,
                name,
                battle.lightColor,
                TextFont::BoldOutline
            );
            font.SetBackground(TextFont::NoBackground);
            Box(game.painter,
                x,
                rowY + kListBarTop,
                kListBarWidth,
                BattleState::ListBarHeight,
                TurnFrame::ListBarRed,
                TurnFrame::ListBarGreen,
                0,
                FillMode::Gradient,
                scene);
            battle.listCursor = next;
            battle.choiceReady = 1;
        }

        font.SetBackground(TextFont::NoBackground);
        entry = next;
        ++row;
    }

    role.ShowAllItems();
    font.SetBackground(TextFont::NoBackground);
}

// What Game::DrawRefineList decides of the frame; the draws into `scene`.
void TurnFrame::DrawRefineListAdvance(int x, int y, int cursor, Scene& scene)
{
    constexpr int kRefineBoxWidth = 0xF2;  // the 煉符 grid
    constexpr int kRefineBoxHeight = 0x9C;
    constexpr int kRefineFrameRight = 0xEE;
    constexpr int kRefineFrameBottom = 0x98;
    constexpr int kRefineTitleX = 0x6A;
    constexpr u16 kRefineCommand = 0x1E;
    constexpr int kRefineColumns = 2;
    constexpr int kRefineBarLeft = 4;
    constexpr int kRefineBarUp = 3;
    constexpr int kRefineBarWidth = 0x6A;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    messages.panelAct = ActState{};
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        x,
        y,
        kRefineBoxWidth,
        kRefineBoxHeight,
        0,
        TurnFrame::ThrowShade,
        TurnFrame::ThrowShade,
        FillMode::Tint,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kThrowTitleTop,
        x + kRefineFrameRight,
        y + kThrowTitleBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kListFrameTop,
        x + kRefineFrameRight,
        y + kRefineFrameBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    const std::string title =
        Big5(BattleState::AccessoryCommandNames[kRefineCommand - BattleState::FirstAccessoryCommand]);
    font.DrawText(
        game.drawSurface,
        x + kRefineTitleX,
        y + kThrowTitleTop,
        title,
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    font.SetAdvance(TurnFrame::ListAdvance);
    std::string name;
    u16 count = 0;
    int object = 1;
    int piece = 0;
    role.ThrowableObject(0, 1, name, count);
    battle.roleListEntries = count;
    role.ShowAllItems();
    u16 pieces = 0;
    role.CountUsableObjects(pieces);
    role.ShowAllItems();
    count = 0;
    battle.listCursor = 1;
    int cell = 1;
    int columnX = x + kListNameX;

    for (int column = 0; column < kRefineColumns; ++column)
    {
        int rowY = y + kListRowTop;

        for (int row = 0; row < BattleState::RefineRows; ++row)
        {
            if (cell > battle.roleListEntries)
            {
                if (cell <= battle.roleListEntries + pieces)
                {
                    role.ThrowableObject(1, object, name, count);

                    if (++piece == static_cast<i16>(count))
                    {
                        ++object;
                        piece = 0;
                    }
                }
                else
                {
                    name = Big5(ItemNode::EmptyName);
                }
            }

            if (cursor == cell)
            {
                Box(game.painter,
                    columnX - kRefineBarLeft,
                    rowY - kRefineBarUp,
                    kRefineBarWidth,
                    BattleState::ListBarHeight,
                    TurnFrame::ListBarRed,
                    TurnFrame::ListBarGreen,
                    0,
                    FillMode::Gradient,
                    scene);
                font.DrawText(game.drawSurface, columnX, rowY, name, battle.lightColor, TextFont::BoldOutline);
                font.SetBackground(TextFont::NoBackground);
                battle.choiceReady = 1;
                battle.listCursor = piece == 1 ? object + 1 : object;

                if (battle.roleListEntries == 0)
                {
                    --battle.listCursor;
                }
            }

            font.DrawText(game.drawSurface, columnX, rowY, name, battle.lightColor, TextFont::BoldOutline);
            font.SetBackground(TextFont::NoBackground);
            ++cell;
            rowY += BattleState::ListRowHeight;
        }

        columnX += BattleState::RefineColumnWidth;
    }

    font.SetBackground(TextFont::NoBackground);
    battle.roleListEntries = static_cast<u16>(battle.roleListEntries + pieces);
}

// What Game::DrawSpecialList decides of the frame; the draws into `scene`.
void TurnFrame::DrawSpecialListAdvance(int x, int y, int cursor, Scene& scene)
{
    constexpr int kSpecialBoxHeight = 0xAC;  // the 絕招 list
    constexpr int kSpecialFrameBottom = 0xA8;
    constexpr std::size_t kSpecialCommandName = 3;
    constexpr int kSpecialBarTop = 0x25;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        x,
        y,
        kListBoxWidth,
        kSpecialBoxHeight,
        0,
        TurnFrame::ThrowShade,
        TurnFrame::ThrowShade,
        FillMode::Tint,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kThrowTitleTop,
        x + kListFrameRight,
        y + kThrowTitleBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kListFrameTop,
        x + kListFrameRight,
        y + kSpecialFrameBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    const std::string title = Big5(BattleState::FixedCommandNames[kSpecialCommandName]);
    font.DrawText(
        game.drawSurface,
        x + kThrowTitleX,
        y + kThrowTitleTop,
        title,
        TurnFrame::TitleColor,
        TextFont::BoldOutline
    );
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    font.SetAdvance(TurnFrame::ListAdvance);
    battle.specialCount = 0;
    role.CountSkills(0, 1, battle.specialCount);
    role.ShowAllSkills();
    int row = 0;

    for (int index = 1;; ++index)
    {
        std::string name;
        u16 cost = 0;
        role.ListSkill(game.database, 0, 1, index, name, cost);

        if (cost == kSkillListEnd)
        {
            break;
        }

        if (cost != 0)
        {
            battle.listName = {};
            std::copy_n(name.begin(), std::min(name.size(), battle.listName.size() - 1), battle.listName.begin());
            const std::string_view shown(battle.listName.data());
            const int rowY = y + BattleState::SpecialRowHeight * row;
            font.DrawText(
                game.drawSurface,
                x + kListNameX,
                rowY + kListFrameTop,
                shown,
                battle.lightColor,
                TextFont::BoldOutline
            );

            if (cursor == row + 1)
            {
                font.DrawText(
                    game.drawSurface,
                    x + kListNameX - 1,
                    rowY + kListFrameTop - 1,
                    shown,
                    battle.lightColor,
                    TextFont::BoldOutline
                );
                Box(game.painter,
                    x,
                    rowY + kSpecialBarTop,
                    kSpecialBarWidth,
                    BattleState::ListBarHeight,
                    TurnFrame::ListBarRed,
                    TurnFrame::ListBarGreen,
                    0,
                    FillMode::Gradient,
                    scene);
                font.SetBackground(TextFont::NoBackground);
                battle.choiceReady = 1;
                battle.specialCursor = index;
            }

            ++row;
        }

        if (row >= BattleState::ListRowsShown)
        {
            font.SetBackground(TextFont::NoBackground);
            return;
        }
    }

    role.ShowAllSkills();
    font.SetBackground(TextFont::NoBackground);
}

// What Game::DrawSpellList decides of the frame; the draws into `scene`.
void TurnFrame::DrawSpellListAdvance(int x, int y, int cursor, int top, Scene& scene)
{
    constexpr u16 kStaminaCostBit = 0x8000;  // the spell list
    constexpr int kElementIcons = 0x241C;
    constexpr int kSpellIconLeft = 4;
    constexpr int kSpellRowTop = 0x25;
    constexpr int kSpellNameX = 0xC;
    static constexpr std::string_view kCostFormat = "%3d";
    constexpr int kSpellBarLeft = 8;
    constexpr int kSpellBarUp = 4;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    SceneFont font(game.mediumFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    font.SetAdvance(TurnFrame::ListAdvance);
    battle.listEntries = 0;
    role.CountSkills(battle.listPage, 0, battle.listEntries);
    role.ShowAllSkills();
    int row = 0;

    for (int index = top + 1;; ++index)
    {
        std::string name;
        u16 cost = 0;
        const u16 icon = role.ListSkill(game.database, battle.listPage, 0, index, name, cost);

        if (cost == kSkillListEnd)
        {
            break;
        }

        battle.listName = {};
        std::copy_n(name.begin(), std::min(name.size(), battle.listName.size() - 1), battle.listName.begin());
        const std::string_view shown(battle.listName.data());
        u16 maximum = 0;
        u16 have = 0;

        if ((cost & kStaminaCostBit) != 0)
        {
            role.GetStamina(maximum, have);
            cost = static_cast<u16>(cost & ~kStaminaCostBit);
        }
        else
        {
            role.GetSpirit(maximum, have);
        }

        const int rowY = y + BattleState::ListRowHeight * row + kSpellRowTop;

        if (icon != kSkillListEnd)
        {
            HudFrame(game.battleHud).DrawPictureFrameAdvance(kElementIcons, icon - 1, x - kSpellIconLeft, rowY, scene);
        }

        const bool isShort = static_cast<i16>(have) < static_cast<i16>(cost);
        const u16 color = isShort ? battle.darkColor : battle.lightColor;
        font.DrawText(game.drawSurface, x + kSpellNameX, rowY, shown, color, TextFont::BoldOutline);
        const std::string number = WinFormat(kCostFormat, {static_cast<i32>(static_cast<i16>(cost))});
        font.DrawText(game.drawSurface, x + kListCountX, rowY, number, color, TextFont::BoldOutline);

        if (cursor == row + 1)
        {
            font.DrawText(game.drawSurface, x + kSpellNameX - 1, rowY - 1, shown, color, TextFont::BoldOutline);
            Box(game.painter,
                x - kSpellBarLeft,
                rowY - kSpellBarUp,
                kSpecialBarWidth,
                BattleState::ListBarHeight,
                TurnFrame::ListBarRed,
                TurnFrame::ListBarGreen,
                0,
                FillMode::Gradient,
                scene);
            Box(game.painter,
                0,
                kDescriptionTop,
                Display::Width,
                kDescriptionHeight,
                0,
                kDescriptionGreen,
                kDescriptionBlue,
                FillMode::Gradient,
                scene);
            const std::string description =
                role.skills != nullptr ? ObjectDescription(game.databases.mapsData, role.skills->id) : std::string();
            const auto halves = static_cast<int>(description.size()) >> 1;
            font.DrawText(
                game.drawSurface,
                kDescriptionCentre - ((TurnFrame::ListAdvance * halves) >> 1),
                kDescriptionTextTop,
                description,
                Painter::WhitePixel,
                TextFont::BoldOutline
            );
            font.SetBackground(TextFont::NoBackground);
            battle.choiceReady = 1;
            battle.specialCursor = index;
        }

        if (++row >= BattleState::ListRowsShown)
        {
            font.SetBackground(TextFont::NoBackground);
            return;
        }
    }

    role.ShowAllSkills();
    font.SetBackground(TextFont::NoBackground);
}

// What Game::DrawItemList decides of the frame; the draws into `scene`.
void TurnFrame::DrawItemListAdvance(int x, int y, int cursor, int top, Scene& scene)
{
    constexpr int kItemPages = 4;  // the object list
    constexpr int kItemBoxWidth = 0xCC;
    constexpr int kItemFrameRight = 0xC8;
    constexpr u16 kShownItem = 0x8000;
    constexpr u16 kCostlyItem = 0x4000;
    constexpr int kItemBarWidth = 0xCE;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    BattleMessages& messages = game.battleMessages;
    SceneFont font(game.mediumFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];
    const int tabsY = y + kTabsDrop;
    int tabX = x + BattleState::TabWidth * (kItemPages - 1);

    for (int tab = kItemPages - 1; tab >= 0; --tab)
    {
        HudFrame(game.battleHud).DrawEffectAtAdvance(kTabEffect, tab, tabX, tabsY, 0, scene);
        tabX -= BattleState::TabWidth;
    }

    HudFrame(game.battleHud)
        .DrawEffectAtAdvance(
            kTabEffect,
            battle.listRole + kOpenTabFrame,
            x + BattleState::TabWidth * battle.listRole,
            tabsY,
            0,
            scene
        );
    font.SetBackground(TurnFrame::HighlightBackground);
    font.SetBackground(TextFont::NoBackground);
    messages.panelAct = ActState{};
    messages.panelAct.id = BattleMessages::PanelAct;
    messages.panelAct.action = 0;
    game.acts.Run(messages.panelAct);
    Box(game.painter,
        x,
        y + kListBoxDrop,
        kItemBoxWidth,
        kListBoxHeight,
        0,
        TurnFrame::ListShade,
        TurnFrame::ListShade,
        FillMode::Quarter,
        scene);
    WindowFrame(
        game.painter,
        game.archive,
        messages.panelAct.frame,
        x + kListFrameInset,
        y + kListFrameTop,
        x + kItemFrameRight,
        y + kListFrameBottom,
        0,
        TurnFrame::ListFrameBorder,
        scene
    );
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    font.SetAdvance(TurnFrame::ListAdvance);
    battle.roleListEntries = 0;
    role.CountObjects(battle.listRole, battle.roleListEntries);
    role.ShowAllItems();
    int row = 0;

    for (int index = top + 1;; ++index)
    {
        std::string name;
        u16 flags = 0;
        u16 count = 0;

        if (role.ListObject(battle.listRole, index, name, flags, count) == 0)
        {
            break;
        }

        if ((flags & kShownItem) != 0)
        {
            const std::string number = WinFormat(kCountFormat, {static_cast<i32>(static_cast<i16>(count))});
            const u16 color = (flags & kCostlyItem) != 0 ? battle.darkColor : battle.lightColor;
            const int rowY = y + BattleState::ListRowHeight * row;
            font.DrawText(game.drawSurface, x + kListCountX, rowY + kListRowTop, number, color, TextFont::BoldOutline);
            font.DrawText(game.drawSurface, x + kListNameX, rowY + kListRowTop, name, color, TextFont::BoldOutline);

            if (cursor == row + 1)
            {
                font.DrawText(
                    game.drawSurface,
                    x + kListNameX - 1,
                    rowY + kListRowTop - 1,
                    name,
                    color,
                    TextFont::BoldOutline
                );
                font.SetBackground(TextFont::NoBackground);
                Box(game.painter,
                    x,
                    rowY + kListBarTop,
                    kItemBarWidth,
                    BattleState::ListBarHeight,
                    TurnFrame::ListBarRed,
                    TurnFrame::ListBarGreen,
                    0,
                    FillMode::Gradient,
                    scene);
                battle.listCursor = index;
                battle.choiceReady = 1;
                Box(game.painter,
                    0,
                    kDescriptionTop,
                    Display::Width,
                    kDescriptionHeight,
                    0,
                    kDescriptionGreen,
                    kDescriptionBlue,
                    FillMode::Gradient,
                    scene);
                const std::string description = role.inventoryNode != nullptr
                                                    ? ObjectDescription(game.databases.mapsData, role.inventoryNode->id)
                                                    : std::string();
                const auto halves = static_cast<int>(description.size()) >> 1;
                font.DrawText(
                    game.drawSurface,
                    kDescriptionCentre - ((TurnFrame::ListAdvance * halves) >> 1),
                    kDescriptionTextTop,
                    description,
                    Painter::WhitePixel,
                    TextFont::BoldOutline
                );
            }

            font.SetBackground(TextFont::NoBackground);
            ++row;
        }

        if (row >= BattleState::ListRowsShown)
        {
            font.SetBackground(TextFont::NoBackground);
            return;
        }
    }

    role.ShowAllItems();
    font.SetBackground(TextFont::NoBackground);
}

}  // namespace swd3::smooth
