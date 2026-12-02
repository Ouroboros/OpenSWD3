#include "battle/smooth/smooth_turn.h"

#include <algorithm>
#include <array>
#include <span>
#include <string>

#include "battle/smooth/smooth_hud.h"
#include "core/format.h"
#include "crt/msvc.h"
#include "draw/painter.h"
#include "font/text_font.h"
#include "game/game.h"
#include "platform/display.h"
#include "text/big5.h"
#include "ui/ui_draw.h"

namespace swd3::smooth
{

TurnFrame::TurnFrame(Game& game)
    : game(game)
{
}

// What Game::FadeFieldOut decides of the frame; the draws into `scene`.
int TurnFrame::FadeFieldOutAdvance(Scene& scene)
{
    constexpr i32 kFieldFadeStep = 2;
    constexpr i32 kFieldFadeEnd = -0x20;

    Game& game = this->game;
    BattleServices& services = game.battleServices;
    ScenePainter painter(services, scene);
    BattleState& battle = game.battleState;
    DrawOptions& options = painter.Options();
    options.tintRed = battle.blackFade;
    options.tintGreen = battle.blackFade;
    options.tintBlue = battle.blackFade;
    const std::span<u16> frame(game.drawSurface, static_cast<std::size_t>(Display::Width * Display::Height));
    painter.ShiftRed(frame, battle.blackFade);
    painter.ShiftGreenPairs(frame, options.tintGreen);
    painter.ShiftBluePairs(frame, options.tintBlue);
    battle.blackFade -= kFieldFadeStep;

    if (battle.blackFade > kFieldFadeEnd)
    {
        return 0;
    }

    battle.blackFade = 0;
    return 1;
}

// What Game::FieldFadeFrame decides of the frame; the draws into `scene`.
void TurnFrame::FieldFadeFrameAdvance(int counting, Scene& scene)
{
    Game& game = this->game;
    BattleServices& services = game.battleServices;
    ScenePainter painter(services, scene);
    ColorFade& fade = game.battleState.fieldFade;

    if (fade.stepRed == 0 && fade.stepGreen == 0 && fade.stepBlue == 0)
    {
        return;
    }

    bool moving = true;

    if (counting != 0)
    {
        if (fade.frames < 0)
        {
            moving = false;
        }
        else
        {
            --fade.frames;
        }
    }

    if (moving && fade.frames >= 0)
    {
        fade.red += fade.stepRed;
        fade.green += fade.stepGreen;
        fade.blue += fade.stepBlue;
    }
    else
    {
        fade.stepRed = fade.startRed;
        fade.stepGreen = fade.startGreen;
        fade.stepBlue = fade.startBlue;
    }

    const auto blue = static_cast<int>(crt::Ftol(fade.blue));
    const auto green = static_cast<int>(crt::Ftol(fade.green));
    const auto red = static_cast<int>(crt::Ftol(fade.red));
    const std::span<u16> field(game.drawSurface, static_cast<std::size_t>(Display::Width * BattleState::FieldHeight));
    painter.TintPixels(field, red, green, blue);
}

// What Game::DrawCommandMenu decides of the frame; the draws into `scene`.
void TurnFrame::DrawCommandMenuAdvance(int x, int y, int cursor, Scene& scene)
{
    constexpr i32 kFuryFullBlock = 0x38;  // roleBlock[0] of a full fury gauge
    constexpr int kMenuColumnWidth = 0x30;

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleState& battle = game.battleState;
    SceneFont font(game.largeFont, scene);

    if (battle.currentUnit == 0)
    {
        return;
    }

    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    BattleRole& role = game.battleRoles[static_cast<std::size_t>(battle.currentUnit - BattleState::FirstRoleUnit)];

    if (role.roleBlock[0] == kFuryFullBlock && role.MarkBit1() == 0)
    {
        battle.commandEnabled[3] = 1;
    }

    game.BuildCommandMenu();

    auto highlight = [&game, &font, &battle](int left, int top, std::u8string_view name)
    {
        font.SetBackground(TurnFrame::HighlightBackground);
        font.DrawText(game.drawSurface, left, top, name, battle.lightColor, TextFont::BoldOutline);
        font.SetBackground(TextFont::NoBackground);
    };

    for (std::size_t command = 0; command < BattleState::FixedCommandNames.size(); ++command)
    {
        const std::u8string_view name = BattleState::FixedCommandNames[command];
        const u16 color = battle.commandEnabled[command] == 1 ? battle.lightColor : battle.darkColor;
        const auto row = static_cast<int>(command % static_cast<std::size_t>(BattleState::MenuColumn));
        const auto column = static_cast<int>(command / static_cast<std::size_t>(BattleState::MenuColumn));
        const int top = y + BattleState::MenuRowHeight * row;
        font.DrawText(game.drawSurface, x + kMenuColumnWidth * column, top, name, color, TextFont::BoldShadow);

        if (static_cast<int>(command) + 1 == cursor)
        {
            highlight(kMenuColumnWidth * column + x - 1, top - 1, name);
        }
    }

    for (std::size_t extra = 0; extra < battle.commandNames.size(); ++extra)
    {
        const std::u8string_view name = battle.commandNames[extra];
        const int top = y + BattleState::MenuRowHeight * (static_cast<int>(extra) + 1);

        if (name.empty())
        {
            continue;
        }

        u8& enabled = battle.commandEnabled[BattleState::FixedCommands + extra];

        if (role.CanUseAccessory(battle.commandKinds[extra]) == 1 && enabled == 1)
        {
            font.DrawText(game.drawSurface, x + kMenuColumnWidth, top, name, battle.lightColor, TextFont::BoldShadow);
        }
        else
        {
            enabled = 0;
            font.DrawText(game.drawSurface, x + kMenuColumnWidth, top, name, battle.darkColor, TextFont::BoldShadow);
        }

        if (static_cast<int>(BattleState::FixedCommands + extra) + 1 == cursor)
        {
            highlight(x + kMenuColumnWidth - 1, top - 1, name);
        }
    }

    font.SetBackground(TextFont::NoBackground);
}

// What Game::DrawBattleDebug decides of the frame; the draws into `scene`.
void TurnFrame::DrawBattleDebugAdvance(Scene& scene)
{
    constexpr u16 kGaugePixel = 0xEEEE;
    constexpr int kDebugTop = 0xA;  // the debug overlay
    constexpr int kDebugRolesX = 0x208;
    constexpr int kDebugListX = 0x64;
    constexpr int kDebugPartyX = 0x78;
    constexpr int kDebugPartyRow = 0x1E;
    constexpr int kDebugDrawRow = 0x32;
    constexpr int kDebugStateX = 0xF0;
    constexpr int kDebugRightX = 0x1A4;
    constexpr int kDebugFarX = 0x1C2;
    constexpr int kDebugFlagsY = 0x1E;
    constexpr int kDebugMenuY = 0x32;
    constexpr int kDebugUnitsY = 0x46;
    constexpr int kDebugCountsY = 0x5A;
    constexpr int kDebugAimY = 0x6E;
    constexpr int kKilobyte = 1000;
    constexpr i32 kMillisecondsPerSecond = 1000;
    static constexpr std::string_view kDebugNumber = "%d";
    static constexpr std::u8string_view kEnemyDebugLine =
        u8"生命:%-3d 鎖定:%-1d 命令:%-1d lv:%-2d";                                    // swd32.exe 0x004A792C
    static constexpr std::u8string_view kRoleDebugLine = u8"鎖定:%d 命令:%-3d";       // swd32.exe 0x004A7918
    static constexpr std::u8string_view kAttackOrder = u8"攻擊順序:";                 // swd32.exe 0x004A790C
    static constexpr std::u8string_view kPartyOrder = u8"我方等待順序:";              // swd32.exe 0x004A78FC
    static constexpr std::u8string_view kDrawOrder = u8"排列順序:";                   // swd32.exe 0x004A78F0
    static constexpr std::u8string_view kUnitsDebugLine = u8"目前角色:%d SEL:%d";     // swd32.exe 0x004A78DC
    static constexpr std::u8string_view kFlagsDebugLine = u8"無敵:%d UM:%d 戰鬥:%d";  // swd32.exe 0x004A78C4
    static constexpr std::string_view kMenuDebugLine = "fMenu:%d mMove%d";
    static constexpr std::string_view kCountsDebugLine = "MsD:%d dRole1:%d CanS:%d";
    static constexpr std::string_view kAimDebugLine = "MS:%d Stop:%d mStop%d";
    static constexpr std::string_view kLockDebugLine = "A.Lockc:%d ";
    static constexpr std::string_view kCacheDebugLine = "TswMem:%dK";
    static constexpr std::string_view kLevelUpDebugLine = "w"
                                                          "Ll:%d iMn:%d";  // swd32.exe 0x004A7854 (one string)
    static constexpr std::string_view kBfDebugLine = "bf:%d";
    static constexpr std::string_view kFrameDebugLine = "FRAME:%d";

    Game& game = this->game;
    // The menus and lists stay where they are: a highlight jumps to its entry, as in the original.
    const Scene::Still still(scene);
    BattleServices& services = game.battleServices;
    BattleState& battle = game.battleState;
    SceneFont font(game.mediumFont, scene);

    auto text = [&game, &font](int x, int y, const std::string& line)
    {
        font.DrawText(game.drawSurface, x, y, line, Painter::WhitePixel, TextFont::BoldOutline);
    };

    if (battle.unk5244E0 == 1)
    {
        font.SetBackground(TextFont::NoBackground);
        font.SetShadow(0);
        int y = kDebugTop;

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            BattleEnemy& enemy = game.battleEnemies[index];
            battle.lastDefeatedObject = enemy.Data();
            i32 hitPoints = 0;
            i32 maximum = 0;
            enemy.GetHitPoints(hitPoints, maximum);
            const i32 level = battle.lastDefeatedObject->data.level;
            text(
                kDebugTop,
                y,
                WinFormat(
                    kEnemyDebugLine,
                    {hitPoints, static_cast<i32>(enemy.GetWord2A74()), static_cast<i32>(enemy.GetCommandA()), level}
                )
            );
            y += BattleState::ListRowHeight;
        }

        y = kDebugTop;

        for (u32 index = 0; index < battle.roleCount; ++index)
        {
            BattleRole& role = game.battleRoles[index];
            text(
                kDebugRolesX,
                y,
                WinFormat(kRoleDebugLine, {static_cast<i32>(role.GetWord2A74()), static_cast<i32>(role.GetCommandA())})
            );
            y += BattleState::ListRowHeight;
        }

        const auto enemies = static_cast<int>(battle.enemyCount);
        const auto units = static_cast<int>(battle.enemyCount + battle.roleCount);
        const int recordsY = BattleState::ListRowHeight * enemies + kDebugTop;
        text(kDebugTop, recordsY, Big5(kAttackOrder));

        for (int at = 0; at < units; ++at)
        {
            text(
                kDebugListX + BattleState::ListRowHeight * at,
                recordsY,
                WinFormat(kDebugNumber, {battle.slotRecords[static_cast<std::size_t>(at)].unit})
            );
        }

        const int partyY = BattleState::ListRowHeight * enemies + kDebugPartyRow;
        text(kDebugTop, partyY, Big5(kPartyOrder));

        for (u32 at = 0; at < battle.roleCount; ++at)
        {
            text(
                kDebugPartyX + BattleState::ListRowHeight * static_cast<int>(at),
                partyY,
                WinFormat(kDebugNumber, {battle.roleOrder[at]})
            );
        }

        const int drawY = BattleState::ListRowHeight * enemies + kDebugDrawRow;
        text(kDebugTop, drawY, Big5(kDrawOrder));

        for (int at = 0; at < units; ++at)
        {
            text(
                kDebugListX + BattleState::ListRowHeight * at,
                drawY,
                WinFormat(kDebugNumber, {battle.drawOrder[static_cast<std::size_t>(at)]})
            );
        }

        text(kDebugStateX, kDebugUnitsY, WinFormat(kUnitsDebugLine, {battle.actingUnit, battle.currentUnit}));

        for (u32 index = 0; index < battle.enemyCount; ++index)
        {
            BattleEnemy& enemy = game.battleEnemies[index];
            enemy.GetPosition(battle.unk53BF4A, battle.unk53BF4E);
            const int row = Display::Width * static_cast<i16>(battle.unk53BF4E);
            const int gauge = enemy.GaugeLength(services);

            // The original writes the pixels wherever the place puts them.
            for (int pixel = 0; pixel < gauge; ++pixel)
            {
                for (const int at :
                     {row + pixel + static_cast<i16>(battle.unk53BF4A),
                      row + pixel + Display::Width + static_cast<i16>(battle.unk53BF4A)})
                {
                    if (at >= 0 && at < Display::Width * Display::Height)
                    {
                        game.drawSurface[at] = kGaugePixel;
                    }
                }
            }
        }

        text(
            kDebugStateX,
            kDebugFlagsY,
            WinFormat(
                kFlagsDebugLine,
                {battle.unk53AF68, static_cast<i32>(battle.darkenUnit), game.fightTalk.battleRuns}
            )
        );
        text(kDebugStateX, kDebugMenuY, WinFormat(kMenuDebugLine, {battle.result, battle.mouseMode}));
        text(
            kDebugStateX,
            kDebugCountsY,
            WinFormat(
                kCountsDebugLine,
                {static_cast<i32>(battle.enemiesGone),
                 static_cast<i32>(battle.unk4A7626),
                 static_cast<i32>(battle.sweptUnits)}
            )
        );
        text(
            kDebugStateX,
            kDebugAimY,
            WinFormat(kAimDebugLine, {battle.aimTarget, battle.unk53BFC0, battle.unk53BFC4})
        );
        text(kDebugRightX, kDebugFlagsY, WinFormat(kLockDebugLine, {battle.sweepTotal}));
        text(kDebugRightX, kDebugMenuY, WinFormat(kCacheDebugLine, {game.archive.CacheBytes() / kKilobyte}));
        text(
            kDebugRightX,
            kDebugUnitsY,
            WinFormat(
                kLevelUpDebugLine,
                {static_cast<i32>(static_cast<i8>(battle.levelUpRole)),
                 static_cast<i32>(static_cast<i16>(battle.anyStateRole))}
            )
        );
        text(kDebugFarX, kDebugCountsY, WinFormat(kBfDebugLine, {battle.hoverScrollPart}));
        text(kDebugStateX, kDebugTop, WinFormat(kFrameDebugLine, {kMillisecondsPerSecond / battle.frameMilliseconds}));
    }

    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
}

// What Game::DrawCommandPanel decides of the frame; the draws into `scene`.
void TurnFrame::DrawCommandPanelAdvance(i32 nameIndex, Scene& scene)
{
    constexpr i32 kMenuIdleFrames = 0x96;
    constexpr int kMenuPointerShiftX = 0x10;
    constexpr int kMenuPointerShiftY = 0x30;
    constexpr int kMenuHomeX = 0x122;
    constexpr int kMenuHomeY = 0xA0;
    constexpr i32 kMenuPointerLeft = 0x32;
    constexpr i32 kMenuPointerRight = 0x23A;
    constexpr i32 kMenuPointerTop = 0x1E;
    constexpr i32 kMenuPointerBottom = 0x168;
    constexpr int kMenuNameStep = 8;
    constexpr int kMenuNameCenter = 5;
    constexpr int kMenuNameShift = 2;
    constexpr int kMenuNameY = 0xE;
    constexpr int kCommandMenuX = 0xE;
    constexpr int kCommandMenuY = 0x2A;

    Game& game = this->game;
    BattleState& battle = game.battleState;
    i32 grown = battle.menuGrow;

    if (grown != BattleState::MenuOpened)
    {
        if (battle.unk53BFB0 == 0)
        {
            battle.menuX = game.state.pointerX - kMenuPointerShiftX;
            battle.menuY = game.state.pointerY - kMenuPointerShiftY;
            battle.unk53BFB0 = 1;
        }

        // The rebuild (deviations.md): with the keyboard in use the menu opens at its place, whatever the pointer did.
        if (battle.promptFrames >= kMenuIdleFrames || game.input.KeyboardInUse())
        {
            battle.menuX = kMenuHomeX;
            battle.menuY = kMenuHomeY;
        }

        if (battle.pointerX < kMenuPointerLeft || battle.pointerX > kMenuPointerRight ||
            battle.pointerY < kMenuPointerTop || battle.pointerY > kMenuPointerBottom)
        {
            battle.menuX = kMenuHomeX;
            battle.menuY = kMenuHomeY;
            game.input.SetMousePosition(kMenuHomeX, kMenuHomeY);
            grown = battle.menuGrow;
        }
    }

    if (grown >= BattleState::MenuOpened)
    {
        grown = BattleState::MenuOpened;
        battle.menuGrow = BattleState::MenuOpened;
    }

    if (battle.listRows < 0)
    {
        battle.listRows = 0;
    }

    HudFrame(game.battleHud).DrawTallGaugeAdvance(battle.menuX, battle.menuY, grown, scene);

    if (battle.menuGrow < BattleState::MenuOpened)
    {
        ++battle.menuGrow;
        --battle.listRows;
        return;
    }

    SceneFont font(game.mediumFont, scene);
    font.SetShadow(0);
    font.SetBackground(TextFont::NoBackground);
    const Party::Name& name =
        game.party.names[static_cast<std::size_t>(battle.partyRoles[static_cast<std::size_t>(nameIndex)])];
    const std::string text(name.data(), std::find(name.begin(), name.end(), '\0') - name.begin());
    const int halfLength = static_cast<int>(text.size()) >> 1;
    const int x = battle.menuX + kMenuNameStep * (kMenuNameCenter - (halfLength - kMenuNameShift));
    font.DrawText(game.drawSurface, x, battle.menuY + kMenuNameY, text, TurnFrame::TitleColor, TextFont::BoldOutline);
    this->DrawCommandMenuAdvance(battle.menuX + kCommandMenuX, battle.menuY + kCommandMenuY, battle.menuCommand, scene);
}

}  // namespace swd3::smooth
