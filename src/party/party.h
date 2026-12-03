#pragma once

#include <array>
#include <memory>
#include <span>
#include <string_view>

#include "core/types.h"
#include "item/item_list.h"
#include "org/fame.h"

namespace swd3
{

class Database;
struct ObjectData;

// A party member (0x38 bytes in the original, four of them at 0x004AB790). The attribute names follow the status
// screen (attack and defence shown with their equipment bonus) and the battle checks of spirit and stamina costs;
// those marked inferred are not yet confirmed by a label.
struct RoleRecord
{
    static constexpr u16 Defeated = 0x8000;  // in `condition`: the role starts the battle defeated

    i32 totalExperience = 0;             // +0x00 總經驗, raised by a won battle and checked against the next level
    i16 hitPoints = 0;                   // +0x04 生命
    i16 spirit = 0;                      // +0x06 靈力
    i16 stamina = 0;                     // +0x08 體力
    i16 maxHitPoints = 0;                // +0x0A
    i16 maxSpirit = 0;                   // +0x0C
    i16 maxStamina = 0;                  // +0x0E
    i16 strength = 0;                    // +0x10 力量
    i16 endurance = 0;                   // +0x12 耐力
    i16 wisdom = 0;                      // +0x14 智慧
    i16 agility = 0;                     // +0x16 (inferred)
    i16 rapport = 0;                     // +0x18 默契
    i16 reaction = 0;                    // +0x1A 反應力
    i16 ailmentChance = 0;               // +0x1C an ailment lands on a roll of 1..10 up to it
    i16 evasion = 0;                     // +0x1E 閃躲
    i32 experience = 0;                  // +0x20 (inferred: the level.dat dword)
    u16 condition = 0;                   // +0x24 Defeated
    u16 attackBonus = 0;                 // +0x26 from the equipment, cleared in the save
    u16 defenseBonus = 0;                // +0x28 from the equipment, cleared in the save
    u16 unk2A = 0;                       // +0x2A
    u8 level = 0;                        // +0x2C
    std::array<u8, 9> resistances = {};  // +0x2D by element, in tenths
    std::array<u8, 2> unk36 = {};        // +0x36

    void Load(std::span<const u8> record);
};

static_assert(sizeof(RoleRecord) == 0x38);

// The 0x60-byte battle block of a party role (four of them at 0x004ACF50).
struct RoleBattleBlock
{
    static constexpr std::size_t SpecialPoints = 1;  // battles fought / special skill points
    static constexpr std::size_t NextSpecial = 3;    // the next special skill with bit 31, NoSpecial: none
    static constexpr i32 NoSpecial = -1;

    std::array<i32, 0x18> values = {};  // by the battle's constants (the special points, the next special, ...)
};

// The data of the party saved with the game.
class Party
{
public:
    // The eleven equipment slots of a role (within SlotsPerRole).
    enum EquipSlot : std::size_t
    {
        WeaponSlot = 0,
        HeadSlot = 1,
        BodySlot = 2,
        HandSlot = 3,
        FootSlot = 4,
        FirstOrnamentSlot = 5,
        SecondOrnamentSlot = 6,
        ArmourSlots = 7,         // slots below it give the bonus words and resistances
        FirstAccessorySlot = 7,  // battle accessory/talisman slots
        SecondAccessorySlot = 8,
        ResistanceSlots = 9,  // slots below it show resistances on the equip screen
        FirstEscortSlot = 9,  // escort/guard slots (no resistances)
        SecondEscortSlot = 0xA,
    };

    // swd32.exe 0x0049E344: the object kind of each equipment slot (the kinds match in all of their bits).
    static constexpr std::array<u32, 11> SlotKinds =
        {0x100, 0x10000200, 0x40000200, 0x20000200, 0x80000200, 0x400, 0x400, 0x40, 0x40, 0x800, 0x800};
    static constexpr int Roles = 4;
    static constexpr std::size_t NameBytes = 0x10;
    using Name = std::array<char, NameBytes>;
    // swd32.exe 0x0049E188: the names a new game offers (the first two can be changed).
    static constexpr std::array<std::u8string_view, Roles> RoleNames = {u8"賽特", u8"妮可", u8"卡瑪", u8"李靖"};

    // A name buffer holding a Big5 text (cut to keep its NUL).
    static Name MakeName(std::string_view text);
    // The default names as the Big5 name buffers.
    static std::array<Name, Roles> DefaultNames();

    static constexpr int SlotsPerRole = 16;
    static constexpr int Variables = 64;
    // Party::SetRoleStat and RoleStat fields: the words of RoleRecord from hitPoints (the first SignedStats
    // signed), then the experience, the total experience and the level.
    static constexpr int SignedStats = 6;
    static constexpr int WordStats = 0xE;
    static constexpr int ExperienceStat = 0xE;
    static constexpr int TotalExperienceStat = 0xF;
    static constexpr int LevelStat = 0x10;
    static constexpr std::size_t Gold = 0;      // the variable that holds the gold
    static constexpr int FirstRoleFlag = 0x1E;  // story flag FirstRoleFlag + n: party role n has joined
    // The variables talk command VariableNamePlate may name a plate by.
    static constexpr u16 FirstNameVariable = 0xB;
    static constexpr u16 SecondNameVariable = 0xC;

    std::array<RoleRecord, Roles> roles;                                    // 0x004AB790
    ItemLink inventory;                                                     // 0x004A9940
    std::array<std::unique_ptr<ItemNode>, Roles> skills;                    // 0x004A9490 each headed by "無"
    std::array<std::unique_ptr<ItemNode>, Roles * SlotsPerRole> equipment;  // 0x004C8AD0
    static constexpr u32 ClockLimit = 1000;                                 // the clock goes back to 0 past it
    i32 clock = 0;  // 0x004ACDB0 the game clock: a tick every Game::ClockFrames + 1 frames on the map (talk commands
                    // 0x22..0x25)
    std::array<i32, Variables> variables = {};  // 0x004ACBD0 [0]: the gold
    Fame fame;
    std::array<Name, Roles> names = Party::DefaultNames();  // 0x0049E148

    void ApplyNameCheats();
    static constexpr int LastStat = 0x10;  // the attributes SetRoleStat and RoleStat know
    void SetRoleStat(int field, int value, int role, Database& database);
    int RoleStat(int field, int role) const;
    std::array<RoleBattleBlock, Roles> battleBlocks;  // 0x004ACF50
};

void ApplyObject(RoleRecord& record, const ObjectData& object, Database& database);

}  // namespace swd3
