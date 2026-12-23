#ifndef PetBattlePackets_h__
#define PetBattlePackets_h__

#include "Packet.h"
#include "ObjectGuid.h"
#include "Position.h"
#include <vector>
#include <array>

namespace WorldPackets
{
    namespace PetBattle
    {
        struct PetBattleLocation
        {
            uint32 LocationResult = 0;
            Position BattleOrigin;
            float BattleFacing = 0.0f;
            std::array<std::array<Position, 3>, 2> PlayerPositions;
        };

        struct PetBattleAbility
        {
            uint32 AbilityID = 0;
            int16 CooldownRemaining = 0;
            int16 LockdownRemaining = 0;
            uint8 AbilityIndex = 0;
            uint8 Pboid = 0;
        };

        struct PetBattleActiveAura
        {
            uint32 AbilityID = 0;
            uint32 InstanceID = 0;
            int32 RoundsRemaining = 0;
            int32 CurrentRound = 0;
            uint8 CasterPBOID = 0;
        };

        struct PetBattleActiveState
        {
            uint32 StateID = 0;
            int32 StateValue = 0;
        };



        struct PetBattlePetUpdate
        {
            ObjectGuid JournalInfo_BattlePetGUID;
            uint32 JournalInfo_SpeciesID = 0;
            uint32 JournalInfo_DisplayID = 0;
            uint32 JournalInfo_CollarID = 0;
            uint16 JournalInfo_Level = 1;
            uint16 JournalInfo_Xp = 0;
            int32 CurHealth = 0;
            int32 MaxHealth = 0;
            int32 Power = 0;
            int32 Speed = 0;
            int32 NpcTeamMemberID = 0;
            uint16 BreedQuality = 0;
            uint16 StatusFlags = 0;
            int8 Slot = 0;
            std::string CustomName;
            std::vector<PetBattleAbility> Abilities;
            std::vector<PetBattleActiveAura> Auras;
            std::vector<PetBattleActiveState> States;
        };

        struct PetBattlePlayerUpdate
        {
            ObjectGuid CharacterID;
            int32 TrapAbilityID = 0;
            int32 TrapStatus = 0;
            uint16 RoundTimeSecs = 30;
            int8 FrontPet = 0;
            uint8 InputFlags = 0;
            std::vector<PetBattlePetUpdate> Pets;
        };

        struct PetBattleEnviroUpdate
        {
            std::vector<PetBattleActiveAura> Auras;
            std::vector<PetBattleActiveState> States;
        };

        struct PetBattleFullUpdate
        {
            std::array<PetBattlePlayerUpdate, 2> Players;
            std::array<PetBattleEnviroUpdate, 3> Enviros;
            ObjectGuid InitialWildPetGUID;
            uint32 NpcCreatureID = 0;
            uint32 NpcDisplayID = 0;
            int32 CurRound = 0;
            uint16 WaitingForFrontPetsMaxSecs = 30;
            uint16 PvpMaxRoundTime = 30;
            uint8 ForfeitPenalty = 0;
            bool IsPVP = false;
            bool CanAwardXP = true;
        };

        struct PetBattleEffectTarget
        {
            uint8 Type = 3; // 3 = Health update
            uint8 Petx = 0; // PBOID (0..2 игрок, 3..5 противник)
            int32 Health = 0;
        };

        struct PetBattleEffect
        {
            uint32 AbilityEffectID = 0;
            uint16 Flags = 0;
            uint16 SourceAuraInstanceID = 0;
            uint16 TurnInstanceID = 1;
            int8 PetBattleEffectType = 0;
            uint8 CasterPBOID = 0;
            uint8 StackDepth = 1;
            std::vector<PetBattleEffectTarget> Targets;
        };

        struct PetBattleRoundResult
        {
            int32 CurRound = 0;
            int8 NextPetBattleState = 0;
            std::array<uint8, 2> NextInputFlags = { 0, 0 };
            std::array<int8, 2> NextTrapStatus = { 0, 0 };
            std::array<uint16, 2> RoundTimeSecs = { 30, 30 };
            std::vector<PetBattleEffect> Effects;
            std::vector<PetBattleAbility> Ability;
            std::vector<uint8> PetXDied;
            // Эффекты раунда добавим на Шаге 3
        };

        class PetBattleInput final : public ClientPacket
        {
        public:
            PetBattleInput(WorldPacket&& packet) : ClientPacket(CMSG_PET_BATTLE_INPUT, std::move(packet)) { }

            void Read() override;

            int8 MoveType = 0;     // 0 = Pass, 1 = Ability, 2 = SwapPet, 3 = Trap, 4 = Forfeit
            int8 NewFrontPet = 0;
            int8 DebugFlags = 0;
            int8 BattleInterrupted = 0;
            int8 AbilityID = 0;     // Индекс способности (0, 1, 2)
            int8 Round = 0;
            bool IgnoreAbandonPenalty = false;
        };

        class PetBattleReplaceFrontPet final : public ClientPacket
        {
        public:
            PetBattleReplaceFrontPet(WorldPacket&& packet) : ClientPacket(CMSG_PET_BATTLE_REPLACE_FRONT_PET, std::move(packet)) { }

            void Read() override;

            int8 FrontPet = 0;
        };

        class PetBattleRoundResultPacket final : public ServerPacket
        {
        public:
            PetBattleRoundResultPacket() : ServerPacket(SMSG_PET_BATTLE_ROUND_RESULT) { }

            WorldPacket const* Write() override;

            PetBattleRoundResult MsgData;
        };

        struct PetBattleFinalPet
        {
            ObjectGuid Guid;
            uint16 Level = 1;
            uint16 Xp = 0;
            int32 Health = 0;
            int32 MaxHealth = 0;
            int32 InitialLevel = 1;
            uint16 BreedQuality = 1;
            int8 Slot = 0;
            bool Captured = false;
            bool Caged = false;
            bool SeenAction = true;
            bool AwardXP = true;
            int32 NpcTeamMemberID = 0;
        };

        struct PetBattleFinalRound
        {
            bool Abandoned = false;
            bool PvP = false;
            std::array<int8, 2> Winner = { 0, 0 }; // 1 = победил, 0 = проиграл
            std::array<uint32, 2> NpcCreatureID = { 0, 0 };
            std::vector<PetBattleFinalPet> Pets;
        };

        class PetBattleReplacementsMade final : public ServerPacket
        {
        public:
            PetBattleReplacementsMade() : ServerPacket(SMSG_PET_BATTLE_REPLACEMENTS_MADE) { }

            WorldPacket const* Write() override;

            PetBattleRoundResult MsgData;
        };

        class PetBattleFinalRoundPacket final : public ServerPacket
        {
        public:
            PetBattleFinalRoundPacket() : ServerPacket(SMSG_PET_BATTLE_FINAL_ROUND) { }

            WorldPacket const* Write() override;

            PetBattleFinalRound MsgData;
        };

        class PetBattleRequestWild final : public ClientPacket
        {
        public:
            PetBattleRequestWild(WorldPacket&& packet) : ClientPacket(CMSG_PET_BATTLE_REQUEST_WILD, std::move(packet)) { }

            void Read() override;

            ObjectGuid TargetGUID;
            PetBattleLocation Location;
        };

        class PetBattleFinalizeLocation final : public ServerPacket
        {
        public:
            PetBattleFinalizeLocation() : ServerPacket(SMSG_PET_BATTLE_FINALIZE_LOCATION) { }

            WorldPacket const* Write() override;

            PetBattleLocation Location;
        };

        class PetBattleInitialUpdate final : public ServerPacket
        {
        public:
            PetBattleInitialUpdate() : ServerPacket(SMSG_PET_BATTLE_INITIAL_UPDATE) { }

            WorldPacket const* Write() override;

            PetBattleFullUpdate MsgData;
        };

        class PetBattleFirstRound final : public ServerPacket
        {
        public:
            PetBattleFirstRound() : ServerPacket(SMSG_PET_BATTLE_FIRST_ROUND) { }

            WorldPacket const* Write() override;

            PetBattleRoundResult MsgData;
        };

        class PetBattleQuitNotify final : public ClientPacket
        {
        public:
            PetBattleQuitNotify(WorldPacket&& packet) : ClientPacket(CMSG_PET_BATTLE_QUIT_NOTIFY, std::move(packet)) { }

            void Read() override { }
        };

        class PetBattleFinalNotify final : public ClientPacket
        {
        public:
            PetBattleFinalNotify(WorldPacket&& packet) : ClientPacket(CMSG_PET_BATTLE_FINAL_NOTIFY, std::move(packet)) { }

            void Read() override { }
        };

        class PetBattleFinished final : public ServerPacket
        {
        public:
            PetBattleFinished() : ServerPacket(SMSG_PET_BATTLE_FINISHED, 0) { }

            WorldPacket const* Write() override { return &_worldPacket; }
        };
    }
}

#endif // PetBattlePackets_h__
