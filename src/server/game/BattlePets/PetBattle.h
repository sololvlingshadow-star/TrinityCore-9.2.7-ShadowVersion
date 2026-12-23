#ifndef PetBattle_h__
#define PetBattle_h__

#include "Define.h"
#include "ObjectGuid.h"
#include "PetBattlePackets.h"
#include <array>
#include <vector>

class Creature;
class Player;
class WorldSession;

namespace BattlePets
{
    struct CombatPet
    {
        ObjectGuid Guid;
        uint32 Species = 0;
        uint32 DisplayID = 0;
        int8 PetType = 0;
        uint16 Level = 1;
        uint16 Xp = 0;
        uint16 Quality = 1;
        int32 Health = 100;
        int32 MaxHealth = 100;
        int32 Power = 10;
        int32 Speed = 10;
        bool SeenAction = false;
        std::array<uint32, 3> Abilities = { 0, 0, 0 };
        std::array<int16, 3> Cooldowns = { 0, 0, 0 };
    };

    class TC_GAME_API PetBattle
    {
    public:
        explicit PetBattle(WorldSession* session);

        bool IsActive() const { return _active; }
        void Reset();

        void StartWild(Creature* wildPet, WorldPackets::PetBattle::PetBattleLocation const* clientLoc = nullptr);
        void ProcessInput(WorldPackets::PetBattle::PetBattleInput const& packet);
        void ReplaceFrontPet(int8 frontPetSlot);
        void ForceFinish();

    private:
        void FinishBattle(bool abandoned, bool playerWon);
        void SendSwapEffect(WorldPackets::PetBattle::PetBattleRoundResult& roundResult, uint8 teamIndex, uint8 newPboid, int8 newSlot);

        WorldSession* _session = nullptr;
        bool _active = false;
        bool _trapUsed = false;

        ObjectGuid _wildCreatureGUID;
        uint32 _wildCreatureEntry = 0;
        int32 _curRound = 1;
        int32 _playerFrontPet = 0;
        int32 _wildFrontPet = 0;

        std::vector<CombatPet> _playerPets;
        std::vector<CombatPet> _wildPets;
    };
}

#endif // PetBattle_h__