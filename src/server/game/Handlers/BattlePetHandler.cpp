#include "WorldSession.h"
#include "BattlePetMgr.h"
#include "BattlePetPackets.h"
#include "PetBattle.h"
#include "PetBattlePackets.h"
#include "Creature.h"
#include "DB2Stores.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "TemporarySummon.h"
#include "Random.h"
#include <cmath>

void WorldSession::HandleBattlePetRequestJournal(WorldPackets::BattlePet::BattlePetRequestJournal& /*battlePetRequestJournal*/)
{
    GetBattlePetMgr()->SendJournal();
}

void WorldSession::HandleBattlePetRequestJournalLock(WorldPackets::BattlePet::BattlePetRequestJournalLock& /*battlePetRequestJournalLock*/)
{
    GetBattlePetMgr()->SendJournalLockStatus();

    if (GetBattlePetMgr()->HasJournalLock())
        GetBattlePetMgr()->SendJournal();
}

void WorldSession::HandleBattlePetSetBattleSlot(WorldPackets::BattlePet::BattlePetSetBattleSlot& battlePetSetBattleSlot)
{
    if (BattlePets::BattlePet* pet = GetBattlePetMgr()->GetPet(battlePetSetBattleSlot.PetGuid))
        if (WorldPackets::BattlePet::BattlePetSlot* slot = GetBattlePetMgr()->GetSlot(BattlePets::BattlePetSlot(battlePetSetBattleSlot.Slot)))
            slot->Pet = pet->PacketInfo;
    }

    void WorldSession::HandleBattlePetModifyName(WorldPackets::BattlePet::BattlePetModifyName& battlePetModifyName)
    {
        GetBattlePetMgr()->ModifyName(battlePetModifyName.PetGuid, battlePetModifyName.Name, std::move(battlePetModifyName.DeclinedNames));
    }

    void WorldSession::HandleQueryBattlePetName(WorldPackets::BattlePet::QueryBattlePetName& queryBattlePetName)
    {
        WorldPackets::BattlePet::QueryBattlePetNameResponse response;
        response.BattlePetID = queryBattlePetName.BattlePetID;

        Creature* summonedBattlePet = ObjectAccessor::GetCreatureOrPetOrVehicle(*_player, queryBattlePetName.UnitGUID);
        if (!summonedBattlePet || !summonedBattlePet->IsSummon())
        {
            SendPacket(response.Write());
            return;
        }

        response.CreatureID = summonedBattlePet->GetEntry();
        response.Timestamp = summonedBattlePet->GetBattlePetCompanionNameTimestamp();

        Unit* petOwner = summonedBattlePet->ToTempSummon()->GetSummonerUnit();
        if (!petOwner->IsPlayer())
        {
            SendPacket(response.Write());
            return;
        }

        BattlePets::BattlePet const* battlePet = petOwner->ToPlayer()->GetSession()->GetBattlePetMgr()->GetPet(queryBattlePetName.BattlePetID);
        if (!battlePet)
        {
            SendPacket(response.Write());
            return;
        }

        response.Name = battlePet->PacketInfo.Name;
        if (battlePet->DeclinedName)
        {
            response.HasDeclined = true;
            response.DeclinedNames = *battlePet->DeclinedName;
        }

        response.Allow = !response.Name.empty();

        SendPacket(response.Write());
    }

    void WorldSession::HandleBattlePetDeletePet(WorldPackets::BattlePet::BattlePetDeletePet& battlePetDeletePet)
    {
        GetBattlePetMgr()->RemovePet(battlePetDeletePet.PetGuid);
    }

    void WorldSession::HandleBattlePetSetFlags(WorldPackets::BattlePet::BattlePetSetFlags& battlePetSetFlags)
    {
        if (!GetBattlePetMgr()->HasJournalLock())
            return;

        if (BattlePets::BattlePet* pet = GetBattlePetMgr()->GetPet(battlePetSetFlags.PetGuid))
        {
            if (battlePetSetFlags.ControlType == BattlePets::FLAGS_CONTROL_TYPE_APPLY)
                pet->PacketInfo.Flags |= battlePetSetFlags.Flags;
            else
                pet->PacketInfo.Flags &= ~battlePetSetFlags.Flags;

            if (pet->SaveInfo != BattlePets::BATTLE_PET_NEW)
                pet->SaveInfo = BattlePets::BATTLE_PET_CHANGED;
        }
    }

    void WorldSession::HandleBattlePetClearFanfare(WorldPackets::BattlePet::BattlePetClearFanfare& battlePetClearFanfare)
    {
        GetBattlePetMgr()->ClearFanfare(battlePetClearFanfare.PetGuid);
    }

    void WorldSession::HandleCageBattlePet(WorldPackets::BattlePet::CageBattlePet& cageBattlePet)
    {
        GetBattlePetMgr()->CageBattlePet(cageBattlePet.PetGuid);
    }

    void WorldSession::HandleBattlePetSummon(WorldPackets::BattlePet::BattlePetSummon& battlePetSummon)
    {
        if (*_player->m_activePlayerData->SummonedBattlePetGUID != battlePetSummon.PetGuid)
            GetBattlePetMgr()->SummonPet(battlePetSummon.PetGuid);
        else
            GetBattlePetMgr()->DismissPet();
    }

    void WorldSession::HandleBattlePetUpdateNotify(WorldPackets::BattlePet::BattlePetUpdateNotify& battlePetUpdateNotify)
    {
        GetBattlePetMgr()->UpdateBattlePetData(battlePetUpdateNotify.PetGuid);
    }
    namespace
    {
        void WorldSession::StartWildPetBattle(Creature* wildPet, WorldPackets::PetBattle::PetBattleLocation const* clientLoc /*= nullptr*/)
        {
            if (_petBattle)
                _petBattle->StartWild(wildPet, clientLoc);
        }

        void WorldSession::HandlePetBattleRequestWild(WorldPackets::PetBattle::PetBattleRequestWild& packet)
        {
            Creature* wildPet = ObjectAccessor::GetCreature(*_player, packet.TargetGUID);
            StartWildPetBattle(wildPet, nullptr);
        }

        void WorldSession::HandlePetBattleInput(WorldPackets::PetBattle::PetBattleInput& packet)
        {
            if (_petBattle)
                _petBattle->ProcessInput(packet);
        }

        void WorldSession::HandlePetBattleReplaceFrontPet(WorldPackets::PetBattle::PetBattleReplaceFrontPet& packet)
        {
            if (_petBattle)
                _petBattle->ReplaceFrontPet(packet.FrontPet);
        }

        void WorldSession::HandlePetBattleQuitNotify(WorldPackets::PetBattle::PetBattleQuitNotify& /*packet*/)
        {
            if (_petBattle)
                _petBattle->ForceFinish();
        }

        void WorldSession::HandlePetBattleFinalNotify(WorldPackets::PetBattle::PetBattleFinalNotify& /*packet*/)
        {
            if (_petBattle)
                _petBattle->ForceFinish();
        }
    }


    // Стандартная таблица преимуществ стихий WoW Pet Battles (0..9)
    // 0:Humanoid, 1:Dragonkin, 2:Flying, 3:Undead, 4:Critter, 5:Magic, 6:Elemental, 7:Beast, 8:Aquatic, 9:Mechanical
        float GetPetTypeDamageMultiplier(int8 attackType, int8 targetType)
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

        int32 CalculatePetBattleDamage(int32 basePoints, int32 attackerPower, int8 attackType, int8 targetType)
        {
            float powerMult = 1.0f + (float(attackerPower) * 0.05f);
            float typeMult = GetPetTypeDamageMultiplier(attackType, targetType);
            float variance = frand(0.9f, 1.1f);
            return std::max(1, int32(std::round(float(basePoints) * powerMult * typeMult * variance)));
        }
    }

void WorldSession::StartWildPetBattle(Creature* wildPet, WorldPackets::PetBattle::PetBattleLocation const* clientLoc /*= nullptr*/)
    {
        if (!wildPet || !wildPet->IsAlive())
            return;

        BattlePetSpeciesEntry const* wildSpecies = BattlePets::BattlePetMgr::GetBattlePetSpeciesByCreature(wildPet->GetEntry());
        if (!wildSpecies)
            return;

        _wildPetBattle = ActiveWildPetBattle();
        _wildPetBattle.Active = true;
        _wildPetBattle.WildCreatureGUID = wildPet->GetGUID();
        _wildPetBattle.WildCreatureEntry = wildPet->GetEntry();
        _wildPetBattle.CurRound = 1;
        _wildPetBattle.PlayerFrontPet = 0;
        _wildPetBattle.WildFrontPet = 0;

        WorldPackets::PetBattle::PetBattleInitialUpdate initUpdate;
        auto& playerTeam = initUpdate.MsgData.Players[0];
        playerTeam.CharacterID = _player->GetGUID();
        playerTeam.TrapAbilityID = 427;
        playerTeam.TrapStatus = 0;
        playerTeam.RoundTimeSecs = 30;
        playerTeam.FrontPet = 0;
        playerTeam.InputFlags = 0;

        for (uint8 i = 0; i < 3; ++i)
        {
            WorldPackets::BattlePet::BattlePetSlot const* slot = GetBattlePetMgr()->GetSlot(BattlePets::BattlePetSlot(i));
            if (!slot || slot->Pet.Guid.IsEmpty())
                continue;

            BattlePetSpeciesEntry const* spEntry = sBattlePetSpeciesStore.LookupEntry(slot->Pet.Species);

            ActiveWildPetBattle::CombatPet cPet;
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
            _wildPetBattle.PlayerPets.push_back(std::move(cPet));
            _wildPetBattle.PlayerPets[0].SeenAction = true;

        }

        if (playerTeam.Pets.empty())
        {
            _wildPetBattle.Active = false;
            return;
        }

        WorldPackets::PetBattle::PetBattleFinalizeLocation finalizeLoc;
        if (clientLoc)
        {
            finalizeLoc.Location = *clientLoc;
            finalizeLoc.Location.LocationResult = 0;
        }
        else
        {
            Position origin((_player->GetPositionX() + wildPet->GetPositionX()) * 0.5f,
                (_player->GetPositionY() + wildPet->GetPositionY()) * 0.5f,
                wildPet->GetPositionZ());
            float facing = _player->GetAbsoluteAngle(wildPet);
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
        SendPacket(finalizeLoc.Write());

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

        uint16 wildLevel = std::max<uint16>(1, wildPet->GetLevel());
    // Формируем команду диких питомцев (1 основной + до 2 компаньонов, если у игрока больше 1 питомца)
        uint8 wildTeamSize = std::min<uint8>(3, uint8(playerTeam.Pets.size()));
        for (uint8 wSlot = 0; wSlot < wildTeamSize; ++wSlot)
        {
            ActiveWildPetBattle::CombatPet wPet;
            wPet.Guid = ObjectGuid::Create<HighGuid::BattlePet>(1 + wSlot);
            wPet.Species = wildSpecies->ID;
            wPet.DisplayID = wildPet->GetDisplayId();
            wPet.PetType = wildSpecies->PetTypeEnum;
            wPet.Level = wildLevel;
            wPet.MaxHealth = 100 + wildLevel * 20;
            wPet.Health = wPet.MaxHealth;
            wPet.Power = 10 + wildLevel * 5;
            wPet.Speed = 10 + wildLevel * 5;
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
            _wildPetBattle.WildPets.push_back(std::move(wPet));
        }
        SendPacket(initUpdate.Write());
        WorldPackets::PetBattle::PetBattleFirstRound firstRound;
        firstRound.MsgData.CurRound = 1;
        firstRound.MsgData.NextPetBattleState = 2;
        SendPacket(firstRound.Write());
    }
    void WorldSession::HandlePetBattleRequestWild(WorldPackets::PetBattle::PetBattleRequestWild& packet)
    {
        Creature* wildPet = ObjectAccessor::GetCreature(*_player, packet.TargetGUID);
        StartWildPetBattle(wildPet, nullptr);
    }

    void WorldSession::HandlePetBattleInput(WorldPackets::PetBattle::PetBattleInput& packet)
    {
        if (!_wildPetBattle.Active || _wildPetBattle.PlayerPets.empty() || _wildPetBattle.WildPets.empty())
            return;

        auto sendFinal = [&](bool abandoned, bool playerWon, bool captured = false)
        {
            std::vector<std::reference_wrapper<BattlePets::BattlePet>> updatedPets;
            for (auto const& cPet : _wildPetBattle.PlayerPets)
            {
                if (BattlePets::BattlePet* jPet = GetBattlePetMgr()->GetPet(cPet.Guid))
                {
                    uint16 oldLevel = jPet->PacketInfo.Level;
                    if (playerWon && cPet.Health > 0 && cPet.SeenAction)
                    {
                        uint16 xpGain = 50 + cPet.Level * 10;
                        GetBattlePetMgr()->GrantBattlePetExperience(cPet.Guid, xpGain, BattlePets::BattlePetXpSource::PetBattle);
                    }

                    if (jPet->PacketInfo.Level == oldLevel)
                        jPet->PacketInfo.Health = cPet.Health;

                    if (jPet->SaveInfo != BattlePets::BATTLE_PET_NEW)
                        jPet->SaveInfo = BattlePets::BATTLE_PET_CHANGED;

                    updatedPets.push_back(*jPet);
                }
            }

            if (!updatedPets.empty())
                GetBattlePetMgr()->SendUpdates(updatedPets, false);

            if (captured)
            {
                auto const& caughtPet = _wildPetBattle.WildPets[_wildPetBattle.WildFrontPet];
                uint16 breed = BattlePets::BattlePetMgr::RollPetBreed(caughtPet.Species);
                BattlePets::BattlePetBreedQuality quality = BattlePets::BattlePetBreedQuality(caughtPet.Quality);
                GetBattlePetMgr()->AddPet(caughtPet.Species, caughtPet.DisplayID, breed, quality, caughtPet.Level);
            }

            if (playerWon || captured)
            {
                if (Creature* wildCreature = ObjectAccessor::GetCreature(*_player, _wildPetBattle.WildCreatureGUID))
                    wildCreature->DespawnOrUnsummon();
            }

            WorldPackets::PetBattle::PetBattleFinalRoundPacket finalPkt;
            finalPkt.MsgData.Abandoned = abandoned;
            finalPkt.MsgData.Winner[0] = playerWon ? 1 : 0;
            finalPkt.MsgData.Winner[1] = playerWon ? 0 : 1;
            SendPacket(finalPkt.Write());
            _wildPetBattle.Active = false;
        };

        if (packet.MoveType == 4)
        {
            sendFinal(true, false, false);
            return;
        }

        WorldPackets::PetBattle::PetBattleRoundResultPacket roundPkt;
        roundPkt.MsgData.CurRound = _wildPetBattle.CurRound;
        roundPkt.MsgData.NextPetBattleState = 2;

        // PetBattleEffectType = 3 (FRONT_PET), Petx = индекс команды (0 игрок, 1 противник), Health = новый слот (0..2)
        auto sendSwapEffect = [&](uint8 /*newPboid*/) {};

        if (packet.MoveType == 2 && packet.NewFrontPet >= 0 && packet.NewFrontPet < int8(_wildPetBattle.PlayerPets.size()))
        {
            if (_wildPetBattle.PlayerPets[packet.NewFrontPet].Health > 0 && packet.NewFrontPet != _wildPetBattle.PlayerFrontPet)
            {
                _wildPetBattle.PlayerFrontPet = packet.NewFrontPet;
                _wildPetBattle.PlayerPets[_wildPetBattle.PlayerFrontPet].SeenAction = true;
                sendSwapEffect(uint8(_wildPetBattle.PlayerFrontPet));
            }
        }

        auto& pPet = _wildPetBattle.PlayerPets[_wildPetBattle.PlayerFrontPet];
        auto& wPet = _wildPetBattle.WildPets[_wildPetBattle.WildFrontPet];
        uint8 playerPboid = uint8(_wildPetBattle.PlayerFrontPet);
        uint8 wildPboid = uint8(3 + _wildPetBattle.WildFrontPet);

        // 3 = Поимка в ловушку
        if (packet.MoveType == 3 && wPet.Health > 0 && wPet.Health * 100 <= wPet.MaxHealth * 35)
        {
            uint16 breed = BattlePets::BattlePetMgr::RollPetBreed(wPet.Species);
            BattlePets::BattlePetBreedQuality quality = BattlePets::BattlePetBreedQuality(wPet.Quality);
            GetBattlePetMgr()->AddPet(wPet.Species, wPet.DisplayID, breed, quality, wPet.Level);

            wPet.Health = 0;
            roundPkt.MsgData.PetXDied.push_back(wildPboid);

            int32 nextWildAfterCatch = -1;
            for (size_t i = 0; i < _wildPetBattle.WildPets.size(); ++i)
            {
                if (_wildPetBattle.WildPets[i].Health > 0)
                {
                    nextWildAfterCatch = int32(i);
                    break;
                }
            }

            if (nextWildAfterCatch == -1)
            {
                roundPkt.MsgData.NextPetBattleState = 4;
                SendPacket(roundPkt.Write());
                sendFinal(false, true, false);
                return;
            }

            _wildPetBattle.WildFrontPet = nextWildAfterCatch;
            sendSwapEffect(uint8(3 + _wildPetBattle.WildFrontPet));
            roundPkt.MsgData.NextTrapStatus[0] = 2; // Ловушка использована в этом бою
            _wildPetBattle.CurRound++;
            SendPacket(roundPkt.Write());
            return;
        }

        uint16 turnInstance = 1;
        auto executeAttack = [&](ActiveWildPetBattle::CombatPet& attacker, uint8 attackerPboid,
         ActiveWildPetBattle::CombatPet& defender, uint8 defenderPboid,
         uint32 abilityId)
        {
            if (attacker.Health <= 0 || defender.Health <= 0)
                return;

            if (abilityId == 0)
                abilityId = attacker.Abilities[0];

            int32 basePoints = 0;
            uint32 effId = FindFirstAbilityEffectId(abilityId, basePoints);
            if (effId == 0)
                effId = 110;

            WorldPackets::PetBattle::PetBattleEffect eff;
            eff.AbilityEffectID = effId;
            eff.TurnInstanceID = turnInstance++;
            eff.PetBattleEffectType = 0;
            eff.CasterPBOID = attackerPboid;

            if (basePoints > 0)
            {
                int32 dmg = CalculatePetBattleDamage(basePoints, attacker.Power, attacker.PetType, defender.PetType);
                defender.Health = std::max(0, defender.Health - dmg);
                eff.Targets.push_back({ 3, defenderPboid, defender.Health });

                if (defender.Health == 0)
                    roundPkt.MsgData.PetXDied.push_back(defenderPboid);
            }
            else
            {
                // Для баффов/аур на себя (например, Крадущийся зверь) цель — сам кастер (Type = 0)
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

        auto findNextAlive = [](std::vector<ActiveWildPetBattle::CombatPet> const& team) -> int32
        {
            for (size_t i = 0; i < team.size(); ++i)
                if (team[i].Health > 0)
                    return int32(i);
                return -1;
            };

            int32 nextWild = findNextAlive(_wildPetBattle.WildPets);
            int32 nextPlayer = findNextAlive(_wildPetBattle.PlayerPets);

            if (nextWild == -1 || nextPlayer == -1)
            {
                roundPkt.MsgData.NextPetBattleState = 4;
                SendPacket(roundPkt.Write());
                sendFinal(false, nextWild == -1, false);
                return;
            }

            if (_wildPetBattle.WildPets[_wildPetBattle.WildFrontPet].Health <= 0)
            {
                _wildPetBattle.WildFrontPet = nextWild;
                sendSwapEffect(uint8(3 + _wildPetBattle.WildFrontPet));
            }

            if (_wildPetBattle.PlayerPets[_wildPetBattle.PlayerFrontPet].Health <= 0)
            {
                _wildPetBattle.PlayerFrontPet = nextPlayer;
                _wildPetBattle.PlayerPets[_wildPetBattle.PlayerFrontPet].SeenAction = true;
                sendSwapEffect(uint8(_wildPetBattle.PlayerFrontPet));
            }


            auto const& curWild = _wildPetBattle.WildPets[_wildPetBattle.WildFrontPet];
            if (curWild.Health > 0 && curWild.Health * 100 <= curWild.MaxHealth * 35)
                roundPkt.MsgData.NextTrapStatus[0] = 1;

            _wildPetBattle.CurRound++;
            SendPacket(roundPkt.Write());
        }

        void WorldSession::HandlePetBattleReplaceFrontPet(WorldPackets::PetBattle::PetBattleReplaceFrontPet& packet)
        {
            if (!_wildPetBattle.Active)
                return;

            if (packet.FrontPet >= 0 && packet.FrontPet < int8(_wildPetBattle.PlayerPets.size()) &&
                _wildPetBattle.PlayerPets[packet.FrontPet].Health > 0)
            {
                _wildPetBattle.PlayerFrontPet = packet.FrontPet;
            }

            WorldPackets::PetBattle::PetBattleReplacementsMade rep;
            rep.MsgData.CurRound = _wildPetBattle.CurRound;
            rep.MsgData.NextPetBattleState = 2;
            SendPacket(rep.Write());
        }

void WorldSession::HandlePetBattleQuitNotify(WorldPackets::PetBattle::PetBattleQuitNotify& /*packet*/)
        {
            _wildPetBattle.Active = false;
            WorldPackets::PetBattle::PetBattleFinished finished;
            SendPacket(finished.Write());
        }

void WorldSession::HandlePetBattleFinalNotify(WorldPackets::PetBattle::PetBattleFinalNotify& /*packet*/)
        {
            _wildPetBattle.Active = false;
            WorldPackets::PetBattle::PetBattleFinished finished;
            SendPacket(finished.Write());
        }