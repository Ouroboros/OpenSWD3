#pragma once

#include "battle/battle_message.h"
#include "battle/smooth/smooth_draw.h"
#include "core/types.h"

namespace swd3
{

class Game;

}  // namespace swd3

// The rebuild's smooth battle (deviations.md): the menus, lists and panels of the battle's turns (battle_turn.cpp)
// split into the part deciding the frame and the part drawing it.
namespace swd3::smooth
{

class TurnFrame
{
public:
    explicit TurnFrame(Game& game);

    int FadeFieldOutAdvance(Scene& scene);

    void FieldFadeFrameAdvance(int counting, Scene& scene);

    void DrawListTabsAdvance(int x, int y, Scene& scene);

    void DrawCommandMenuAdvance(int x, int y, int cursor, Scene& scene);

    void DrawThrowListAdvance(int x, int y, int cursor, int top, Scene& scene);

    void DrawRefineListAdvance(int x, int y, int cursor, Scene& scene);

    void DrawSpecialListAdvance(int x, int y, int cursor, Scene& scene);

    void DrawEscortListAdvance(int x, int y, Scene& scene);

    void DrawTargetTagAdvance(int x, int y, Scene& scene);

    void DrawControlMenuAdvance(int x, int y, int cursor, Scene& scene);

    void DrawSpellListAdvance(int x, int y, int cursor, int top, Scene& scene);

    void DrawItemListAdvance(int x, int y, int cursor, int top, Scene& scene);

    void DrawVictoryPanelAdvance(Scene& scene);

    void DrawLevelUpPanelAdvance(Scene& scene);

    void DrawLearnedBoxAdvance(std::u8string_view line, bool sound, Scene& scene);

    void DrawLevelUpStatsAdvance(Scene& scene);

    void DrawBattleDebugAdvance(Scene& scene);

    void DrawCommandPanelAdvance(i32 nameIndex, Scene& scene);

private:
    // Shared style and layout constants across smooth_turn*.cpp.
    static constexpr u16 HighlightBackground = 0xF000;
    static constexpr int ListShade = 4;
    static constexpr int ListFrameBorder = BattleMessage::Frame | 8;
    static constexpr int ThrowShade = -8;
    static constexpr u16 TitleColor = 0xFFC0;
    static constexpr int ListAdvance = 0x10;
    static constexpr int ListBarRed = 0x1F;
    static constexpr int ListBarGreen = 0x14;
    static constexpr int EscortShadeX = 0xC4;
    static constexpr int EscortShadeY = 0xB0;
    static constexpr int EscortShadeWidth = 0xBC;
    static constexpr int EscortFrameLeft = 0xC8;
    static constexpr int EscortFrameRight = 0x178;
    static constexpr int EscortTitleTop = 0xB4;
    static constexpr int EscortTitleBottom = 0xC4;
    static constexpr int EscortBodyTop = 0xD4;
    static constexpr int TagCharWidth = 0x14;
    static constexpr int TagMargin = 4;

    Game& game;
};

}  // namespace swd3::smooth
