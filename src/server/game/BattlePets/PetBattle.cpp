#include "PetBattle.h"
#include "BattlePetMgr.h"
#include "Creature.h"
#include "DB2Stores.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Random.h"
#include "WorldSession.h"
#include "Log.h"
#include <algorithm>
#include <cmath>

namespace BattlePets
{
    namespace
    {
        uint32 FindAbilityEffect(uint32 abilityId, int32& outBasePoints)
        {
            outBasePoints = 0;
            uint32 bestEffId = 0;

            // Способности-баффы без прямого урона
            bool isPureBuff = (abilityId == 536); // Крадущийся зверь

            for (BattlePetAbilityTurnEntry const* turn : sBattlePetAbilityTurnStore)
            {
                if (turn->BattlePetAbilityID == abilityId)
                {
                    for (BattlePetAbilityEffectEntry const* eff : sBattlePetAbilityEffectStore)
                    {
                        if (eff->BattlePetAbilityTurnID == turn->ID)
                        {
                            bool isAuraWithDuration = (eff->Param[1] > 0);
                            if (!isPureBuff && !isAuraWithDuration && eff->Param[0] > 0)
                            {
                                // Ограничиваем базовый урон (15..35), чтобы процентные параметры не давали ваншотов
                                outBasePoints = std::clamp<int32>(int32(eff->Param[0]), 15, 35);
                                bestEffId = eff->ID;
                            }
                            else if (bestEffId == 0)
                                bestEffId = eff->ID;
                        }
                    }
                }
            }
            return bestEffId;
        }

        // 0:Humanoid, 1:Dragonkin, 2:Flying, 3:Undead, 4:Critter, 5:Magic, 6:Elemental, 7:Beast, 8:Aquatic, 9:Mechanical
        float GetTypeMultiplier(int8 attackType, int8 targetType)
        {
            if (attackType < 0 || attackType > 9 || targetType < 0 || targetType > 9)
                return 1.0f;

            static constexpr int8 StrongAgainst[10] = { 1, 5, 8, 0, 3, 2, 9, 4, 6, 7 };
            static constexpr int8 WeakAgainst[10]   = { 7, 3, 1, 8, 0, 9, 4, 2, 5, 6 };

            if (StrongAgainst[attackType] == targetType)
                return 1.5f;
            if (WeakAgainst[attackType] == targetType)
                return 0.67f;
            return 1.0f;
        }

        int32 CalculateDamage(int32 basePoints, int32 attackerPower, int8 attackType, int8 targetType)
        {
            float powerMult = 1.0f + (float(attackerPower) * 0.02f);
            float typeMult = GetTypeMultiplier(attackType, targetType);
            float variance = frand(0.9f, 1.1f);
            return std::max(1, int32(std::round(float(basePoints) * powerMult * typeMult * variance)));
        }
    }

    PetBattle::PetBattle(WorldSession* session) : _session(session) { }

    void PetBattle::Reset()
    {
        _active = false;
        _trapUsed = false;
        _wildCreatureGUID.Clear();
        _wildCreatureEntry = 0;
        _curRound = 1;
        _playerFrontPet = 0;
        _wildFrontPet = 0;
        _playerPets.clear();
        _wildPets.clear();
    }

    void PetBattle::SendSwapEffect(WorldPackets::PetBattle::PetBattleRoundResult& /*roundResult*/, uint8 /*teamIndex*/, uint8 /*newPboid*/, int8 /*newSlot*/)
    {
        // В 9.2.7 Target.Type = 4 в PetBattleEffect вызывает ACCESS_VIOLATION в клиенте.
        // Смена активного питомца на сервере обрабатывается через _playerFrontPet / _wildFrontPet.
    }

    void PetBattle::StartWild(Creature* wildPet, WorldPackets::PetBattle::PetBattleLocation const* clientLoc /*= nullptr*/)
    {
        Player* player = _session ? _session->GetPlayer() : nullptr;
        if (!player || !wildPet || !wildPet->IsAlive())
            return;

        BattlePetSpeciesEntry const* wildSpecies = BattlePetMgr::GetBattlePetSpeciesByCreature(wildPet->GetEntry());
        if (!wildSpecies)
            return;

        Reset();
        _active = true;
        _wildCreatureGUID = wildPet->GetGUID();
        _wildCreatureEntry = wildPet->GetEntry();

        WorldPackets::PetBattle::PetBattleInitialUpdate initUpdate;
        auto& playerTeam = initUpdate.MsgData.Players[0];
        playerTeam.CharacterID = player->GetGUID();
        playerTeam.TrapAbilityID = 427;
        playerTeam.TrapStatus = 0;
        playerTeam.RoundTimeSecs = 30;
        playerTeam.FrontPet = 0;
        playerTeam.InputFlags = 0;

        uint16 totalPlayerLevel = 0;
        for (uint8 i = 0; i < 3; ++i)
        {
            WorldPackets::BattlePet::BattlePetSlot const* slot = _session->GetBattlePetMgr()->GetSlot(BattlePetSlot(i));
            if (!slot || slot->Pet.Guid.IsEmpty())
                continue;

            BattlePetSpeciesEntry const* spEntry = sBattlePetSpeciesStore.LookupEntry(slot->Pet.Species);

            CombatPet cPet;
            cPet.Guid = slot->Pet.Guid;
            cPet.Species = slot->Pet.Species;
            cPet.DisplayID = slot->Pet.DisplayID;
            cPet.PetType = spEntry ? spEntry->PetTypeEnum : 0;
            cPet.Level = slot->Pet.Level;
            cPet.Xp = slot->Pet.Exp;
            cPet.Quality = slot->Pet.Quality;
            cPet.MaxHealth = slot->Pet.MaxHealth;
            cPet.Health = slot->Pet.Health > 0 ? slot->Pet.Health : slot->Pet.MaxHealth;
            cPet.Power = slot->Pet.Power;
            cPet.Speed = slot->Pet.Speed;
            totalPlayerLevel += cPet.Level;

            WorldPackets::PetBattle::PetBattlePetUpdate petInfo;
            petInfo.JournalInfo_BattlePetGUID = slot->Pet.Guid;
            petInfo.JournalInfo_SpeciesID = slot->Pet.Species;
            petInfo.JournalInfo_DisplayID = slot->Pet.DisplayID;
            petInfo.JournalInfo_CollarID = slot->CollarID;
            petInfo.JournalInfo_Level = slot->Pet.Level;
            petInfo.JournalInfo_Xp = slot->Pet.Exp;
            petInfo.CurHealth = cPet.Health;
            petInfo.MaxHealth = cPet.MaxHealth;
            petInfo.Power = cPet.Power;
            petInfo.Speed = cPet.Speed;
            petInfo.BreedQuality = cPet.Quality;
            petInfo.Slot = int8(playerTeam.Pets.size());
            petInfo.CustomName = slot->Pet.Name;

            for (BattlePetSpeciesXAbilityEntry const* xAbility : sBattlePetSpeciesXAbilityStore)
            {
                if (xAbility->BattlePetSpeciesID == slot->Pet.Species && xAbility->RequiredLevel <= slot->Pet.Level)
                {
                    if (xAbility->SlotEnum >= 0 && xAbility->SlotEnum < 3)
                    {
                        WorldPackets::PetBattle::PetBattleAbility ab;
                        ab.AbilityID = xAbility->BattlePetAbilityID;
                        ab.AbilityIndex = uint8(xAbility->SlotEnum);
                        ab.Pboid = petInfo.Slot;
                        petInfo.Abilities.push_back(ab);
                        cPet.Abilities[xAbility->SlotEnum] = xAbility->BattlePetAbilityID;
                    }
                }
            }

            petInfo.States.push_back({ 1, 0 });
            petInfo.States.push_back({ 18, petInfo.Power });
            petInfo.States.push_back({ 19, petInfo.MaxHealth });
            petInfo.States.push_back({ 20, petInfo.Speed });

            playerTeam.Pets.push_back(std::move(petInfo));
            _playerPets.push_back(std::move(cPet));
        }

        if (_playerPets.empty())
        {
            Reset();
            return;
        }

        _playerPets[0].SeenAction = true;

        WorldPackets::PetBattle::PetBattleFinalizeLocation finalizeLoc;
        if (clientLoc)
        {
            finalizeLoc.Location = *clientLoc;
            finalizeLoc.Location.LocationResult = 0;
        }
        else
        {
            Position origin((player->GetPositionX() + wildPet->GetPositionX()) * 0.5f,
                (player->GetPositionY() + wildPet->GetPositionY()) * 0.5f,
                wildPet->GetPositionZ());
            float facing = player->GetAbsoluteAngle(wildPet);
            finalizeLoc.Location.LocationResult = 0;
            finalizeLoc.Location.BattleOrigin = origin;
            finalizeLoc.Location.BattleFacing = facing;

            for (uint8 i = 0; i < 3; ++i)
            {
                float sideOffset = (i == 0) ? 0.0f : ((i == 1) ? -2.0f : 2.0f);
                finalizeLoc.Location.PlayerPositions[0][i] = Position(
                    origin.GetPositionX() - std::cos(facing) * 4.0f - std::sin(facing) * sideOffset,
                    origin.GetPositionY() - std::sin(facing) * 4.0f + std::cos(facing) * sideOffset,
                    origin.GetPositionZ());

                finalizeLoc.Location.PlayerPositions[1][i] = Position(
                    origin.GetPositionX() + std::cos(facing) * 4.0f + std::sin(facing) * sideOffset,
                    origin.GetPositionY() + std::sin(facing) * 4.0f - std::cos(facing) * sideOffset,
                    origin.GetPositionZ());
            }
        }
        _session->SendPacket(finalizeLoc.Write());

        initUpdate.MsgData.InitialWildPetGUID = wildPet->GetGUID();
        initUpdate.MsgData.NpcCreatureID = wildPet->GetEntry();
        initUpdate.MsgData.NpcDisplayID = wildPet->GetDisplayId();
        initUpdate.MsgData.CurRound = 0;
        initUpdate.MsgData.WaitingForFrontPetsMaxSecs = 30;
        initUpdate.MsgData.PvpMaxRoundTime = 30;
        initUpdate.MsgData.ForfeitPenalty = 10;
        initUpdate.MsgData.IsPVP = false;
        initUpdate.MsgData.CanAwardXP = true;

        auto& wildTeam = initUpdate.MsgData.Players[1];
        wildTeam.RoundTimeSecs = 30;
        wildTeam.FrontPet = 0;

        // Подбираем уровень диких питомцев под уровень команды игрока (но не ниже уровня моба)
        uint16 avgPlayerLevel = std::max<uint16>(1, totalPlayerLevel / uint16(_playerPets.size()));
        uint16 wildLevel = std::max<uint16>(wildPet->GetLevel(), avgPlayerLevel);
        uint8 wildTeamSize = std::min<uint8>(3, uint8(_playerPets.size()));
        for (uint8 wSlot = 0; wSlot < wildTeamSize; ++wSlot)
        {
            CombatPet wPet;
            wPet.Guid.Clear();
            wPet.Species = wildSpecies->ID;
            wPet.DisplayID = wildPet->GetDisplayId();
            wPet.PetType = wildSpecies->PetTypeEnum;
            wPet.Level = wildLevel;
            wPet.MaxHealth = 100 + wildLevel * 35;
            wPet.Health = wPet.MaxHealth;
            wPet.Power = 10 + wildLevel * 8;
            wPet.Speed = 10 + wildLevel * 7;
            wPet.Quality = 1;
            WorldPackets::PetBattle::PetBattlePetUpdate wildInfo;
            wildInfo.JournalInfo_BattlePetGUID = wPet.Guid;
            wildInfo.JournalInfo_SpeciesID = wPet.Species;
            wildInfo.JournalInfo_DisplayID = wPet.DisplayID;
            wildInfo.JournalInfo_Level = wPet.Level;
            wildInfo.MaxHealth = wPet.MaxHealth;
            wildInfo.CurHealth = wPet.Health;
            wildInfo.Power = wPet.Power;
            wildInfo.Speed = wPet.Speed;
            wildInfo.BreedQuality = wPet.Quality;
            wildInfo.Slot = int8(wSlot);
            for (BattlePetSpeciesXAbilityEntry const* xAbility : sBattlePetSpeciesXAbilityStore)
            {
                if (xAbility->BattlePetSpeciesID == wildSpecies->ID && xAbility->RequiredLevel <= wildLevel)
                {
                    if (xAbility->SlotEnum >= 0 && xAbility->SlotEnum < 3)
                    {
                        WorldPackets::PetBattle::PetBattleAbility ab;
                        ab.AbilityID = xAbility->BattlePetAbilityID;
                        ab.AbilityIndex = uint8(xAbility->SlotEnum);
                        ab.Pboid = 3 + wSlot;
                        wildInfo.Abilities.push_back(ab);
                        wPet.Abilities[xAbility->SlotEnum] = xAbility->BattlePetAbilityID;
                    }
                }
            }
            wildInfo.States.push_back({ 1, 0 });
            wildInfo.States.push_back({ 18, wildInfo.Power });
            wildInfo.States.push_back({ 19, wildInfo.MaxHealth });
            wildInfo.States.push_back({ 20, wildInfo.Speed });
            wildTeam.Pets.push_back(std::move(wildInfo));
            _wildPets.push_back(std::move(wPet));
        }
        _session->SendPacket(initUpdate.Write());
        WorldPackets::PetBattle::PetBattleFirstRound firstRound;
        firstRound.MsgData.CurRound = 1;
        firstRound.MsgData.NextPetBattleState = 2;
        _session->SendPacket(firstRound.Write());
    }
    void PetBattle::ProcessInput(WorldPackets::PetBattle::PetBattleInput const& packet)
    {
        if (!_active || _playerPets.empty() || _wildPets.empty())
            return;
// 4 = Сдаться
        if (packet.MoveType == 4)
        {
            FinishBattle(true, false);
            return;
        }
        WorldPackets::PetBattle::PetBattleRoundResultPacket roundPkt;
        roundPkt.MsgData.CurRound = _curRound;
        roundPkt.MsgData.NextPetBattleState = 2;
// 2 = Ручная смена питомца
        if (packet.MoveType == 2 && packet.NewFrontPet >= 0 && packet.NewFrontPet < int8(_playerPets.size()))
        {
            if (_playerPets[packet.NewFrontPet].Health > 0 && packet.NewFrontPet != _playerFrontPet)
            {
                _playerFrontPet = packet.NewFrontPet;
                _playerPets[_playerFrontPet].SeenAction = true;
                SendSwapEffect(roundPkt.MsgData, 0, uint8(_playerFrontPet), int8(_playerFrontPet));
            }
        }
        auto& pPet = _playerPets[_playerFrontPet];
        auto& wPet = _wildPets[_wildFrontPet];
        uint8 playerPboid = uint8(_playerFrontPet);
        uint8 wildPboid = uint8(3 + _wildFrontPet);
// 3 = Поимка в ловушку
        if (packet.MoveType == 3 && !_trapUsed && wPet.Health > 0 && wPet.Health * 100 <= wPet.MaxHealth * 35)
        {
            _trapUsed = true;
            uint16 breed = BattlePetMgr::RollPetBreed(wPet.Species);
            BattlePetBreedQuality quality = BattlePetBreedQuality(wPet.Quality);
            _session->GetBattlePetMgr()->AddPet(wPet.Species, wPet.DisplayID, breed, quality, wPet.Level);
            wPet.Health = 0;
            roundPkt.MsgData.PetXDied.push_back(wildPboid);
            int32 nextWildAfterCatch = -1;
            for (size_t i = 0; i < _wildPets.size(); ++i)
            {
                if (_wildPets[i].Health > 0)
                {
                    nextWildAfterCatch = int32(i);
                    break;
                }
            }
            if (nextWildAfterCatch == -1)
            {
                roundPkt.MsgData.NextPetBattleState = 4;
                _session->SendPacket(roundPkt.Write());
                FinishBattle(false, true);
                return;
            }
            _wildFrontPet = nextWildAfterCatch;
            SendSwapEffect(roundPkt.MsgData, 1, uint8(3 + _wildFrontPet), int8(_wildFrontPet));
            roundPkt.MsgData.NextTrapStatus[0] = 2;
            _curRound++;
            _session->SendPacket(roundPkt.Write());
            return;
        }
        uint16 turnInstance = 1;
        auto executeAttack = [&](CombatPet& attacker, uint8 attackerPboid,
            CombatPet& defender, uint8 defenderPboid,
            uint32 abilityId)
        {
            if (attacker.Health <= 0 || defender.Health <= 0)
                return;
            if (abilityId == 0)
                abilityId = attacker.Abilities[0];
            int32 basePoints = 0;
            uint32 effId = FindAbilityEffect(abilityId, basePoints);
            if (effId == 0)
                effId = 110;
            WorldPackets::PetBattle::PetBattleEffect eff;
            eff.AbilityEffectID = effId;
            eff.TurnInstanceID = turnInstance++;
            eff.PetBattleEffectType = 0;
            eff.CasterPBOID = attackerPboid;
            if (basePoints > 0)
            {
                int32 dmg = CalculateDamage(basePoints, attacker.Power, attacker.PetType, defender.PetType);
                defender.Health = std::max(0, defender.Health - dmg);
                TC_LOG_INFO("server.worldserver", "PetBattle: attacker={} defender={} ability={} base={} dmg={} newHP={}",
                    attackerPboid, defenderPboid, abilityId, basePoints, dmg, defender.Health);
                eff.Targets.push_back({ 3, defenderPboid, defender.Health });

                if (defender.Health == 0)
                    roundPkt.MsgData.PetXDied.push_back(defenderPboid);
            }
            else
            {
                eff.Targets.push_back({ 0, attackerPboid, 0 });
            }
            roundPkt.MsgData.Effects.push_back(std::move(eff));
        };
        uint32 playerAbilityId = 0;
        if (packet.MoveType == 1 && packet.AbilityID >= 0 && packet.AbilityID < 3)
            playerAbilityId = pPet.Abilities[packet.AbilityID];
        uint32 wildAbilityId = wPet.Abilities[0];
        if (packet.MoveType == 1)
        {
            if (pPet.Speed >= wPet.Speed)
            {
                executeAttack(pPet, playerPboid, wPet, wildPboid, playerAbilityId);
                executeAttack(wPet, wildPboid, pPet, playerPboid, wildAbilityId);
            }
            else
            {
                executeAttack(wPet, wildPboid, pPet, playerPboid, wildAbilityId);
                executeAttack(pPet, playerPboid, wPet, wildPboid, playerAbilityId);
            }
        }
        else
        {
            executeAttack(wPet, wildPboid, pPet, playerPboid, wildAbilityId);
        }
        auto findNextAlive = [](std::vector<CombatPet> const& team) -> int32
        {
            for (size_t i = 0; i < team.size(); ++i)
                if (team[i].Health > 0)
                    return int32(i);
                return -1;
            };
            int32 nextWild = findNextAlive(_wildPets);
            int32 nextPlayer = findNextAlive(_playerPets);
            if (nextWild == -1 || nextPlayer == -1)
            {
                roundPkt.MsgData.NextPetBattleState = 4;
                _session->SendPacket(roundPkt.Write());
                FinishBattle(false, nextWild == -1);
                return;
            }
// Если погиб дикий питомец — автоматически выпускаем следующего
            if (_wildPets[_wildFrontPet].Health <= 0)
            {
                _wildFrontPet = nextWild;
                SendSwapEffect(roundPkt.MsgData, 1, uint8(3 + _wildFrontPet), int8(_wildFrontPet));
            }
// Если погиб питомец игрока — открываем окно выбора замены (WaitingForFrontPets = 1)
            if (_playerPets[_playerFrontPet].Health <= 0)
            {
                roundPkt.MsgData.NextPetBattleState = 1;
                _curRound++;
                _session->SendPacket(roundPkt.Write());
                return;
            }
            auto const& curWild = _wildPets[_wildFrontPet];
            if (!_trapUsed && curWild.Health > 0 && curWild.Health * 100 <= curWild.MaxHealth * 35)
                roundPkt.MsgData.NextTrapStatus[0] = 1;
            else if (_trapUsed)
                roundPkt.MsgData.NextTrapStatus[0] = 2;
            _curRound++;
            _session->SendPacket(roundPkt.Write());
        }
        void PetBattle::ReplaceFrontPet(int8 frontPetSlot)
        {
            if (!_active)
                return;
            if (frontPetSlot >= 0 && frontPetSlot < int8(_playerPets.size()) && _playerPets[frontPetSlot].Health > 0)
            {
                _playerFrontPet = frontPetSlot;
                _playerPets[_playerFrontPet].SeenAction = true;
            }
            WorldPackets::PetBattle::PetBattleReplacementsMade rep;
            rep.MsgData.CurRound = _curRound;
            rep.MsgData.NextPetBattleState = 2;
            SendSwapEffect(rep.MsgData, 0, uint8(_playerFrontPet), int8(_playerFrontPet));
            _session->SendPacket(rep.Write());
        }
        void PetBattle::ForceFinish()
        {
            Reset();
            WorldPackets::PetBattle::PetBattleFinished finished;
            _session->SendPacket(finished.Write());
        }
        void PetBattle::FinishBattle(bool abandoned, bool playerWon)
        {
            Player* player = _session ? _session->GetPlayer() : nullptr;
            std::vector<std::reference_wrapper<BattlePet>> updatedPets;
            for (auto const& cPet : _playerPets)
            {
                if (BattlePet* jPet = _session->GetBattlePetMgr()->GetPet(cPet.Guid))
                {
                    uint16 oldLevel = jPet->PacketInfo.Level;
                    if (playerWon && cPet.Health > 0 && cPet.SeenAction)
                    {
                        uint16 xpGain = 50 + cPet.Level * 10;
                        _session->GetBattlePetMgr()->GrantBattlePetExperience(cPet.Guid, xpGain, BattlePetXpSource::PetBattle);
                    }
                    if (jPet->PacketInfo.Level == oldLevel)
                        jPet->PacketInfo.Health = cPet.Health;
                    if (jPet->SaveInfo != BATTLE_PET_NEW)
                        jPet->SaveInfo = BATTLE_PET_CHANGED;
                    updatedPets.push_back(*jPet);
                }
            }
            if (!updatedPets.empty())
                _session->GetBattlePetMgr()->SendUpdates(updatedPets, false);
            if ((playerWon || _trapUsed) && player)
            {
                if (Creature* wildCreature = ObjectAccessor::GetCreature(*player, _wildCreatureGUID))
                    wildCreature->DespawnOrUnsummon();
            }
            WorldPackets::PetBattle::PetBattleFinalRoundPacket finalPkt;
            finalPkt.MsgData.Abandoned = abandoned;
            finalPkt.MsgData.Winner[0] = playerWon ? 1 : 0;
            finalPkt.MsgData.Winner[1] = playerWon ? 0 : 1;
            _session->SendPacket(finalPkt.Write());
            Reset();
        }
    }