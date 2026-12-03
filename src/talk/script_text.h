#pragma once

#include <climits>
#include <cstddef>
#include <span>

#include "core/types.h"

namespace swd3
{

// The control codes of a talk/event text (read as little-endian words).
struct ScriptText
{
    enum Code : u16
    {
        End = 0x5125,           // "%Q": ends the texts of the event scripts and the names of maps.dat
        NewLine = 0x4E25,       // "%N"
        Line = 0x4C25,          // "%L"
        Page = 0x5025,          // "%P"
        Speed = 0x5325,         // "%S" and a digit
        Color = 0x4325,         // "%C" and a digit
        Shade = 0x4425,         // "%D" and a digit (as the measuring sees it)
        SwappedShade = 0x2544,  // the window drawing tests "D%", so it never sees "%D" (an original bug)
        Style = 0x4725,         // "%G" and a digit
        Choice = 0x4225,        // "%B" text "." (made "%b" once its click area is added)
        ChoiceSeen = 0x6225,
        Sound = 0x4125,  // "%A" number "." (made "%a" once its sound played)
        SoundSeen = 0x6125,
        Key = 0x4B25,  // "%K"
        KeySeen = 0x6B25,
        ItemName = 0x5425,  // "%T" number ".": the name of an object of mon.dat
    };

    static constexpr std::size_t CodeBytes = 2;       // a control code
    static constexpr std::size_t CodeDigitBytes = 3;  // a control code and its digit
};

// The little-endian word at `at` (0 past the end).
inline u16 TextWord(std::span<const u8> bytes, std::size_t at)
{
    return at + 1 < bytes.size() ? static_cast<u16>(bytes[at] | bytes[at + 1] << CHAR_BIT) : u16{0};
}

// Where the "%Q" of the text starting at `from` lies, read a byte at a time (the end of `bytes` when it is missing).
inline std::size_t TextEndAt(std::span<const u8> bytes, std::size_t from)
{
    std::size_t at = from;

    while (at + 1 < bytes.size() && TextWord(bytes, at) != ScriptText::End)
    {
        ++at;
    }

    return at;
}

}  // namespace swd3
