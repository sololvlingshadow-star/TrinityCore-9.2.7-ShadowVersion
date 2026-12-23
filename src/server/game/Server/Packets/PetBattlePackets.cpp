#include "PetBattlePackets.h"

ByteBuffer& operator>>(ByteBuffer& data, WorldPackets::PetBattle::PetBattleLocation& loc)
{
    data >> loc.LocationResult;
    data >> loc.BattleOrigin.PositionXYZStream();
    data >> loc.BattleFacing;
    for (uint8 i = 0; i < 2; ++i)
        for (uint8 j = 0; j < 3; ++j)
            data >> loc.PlayerPositions[i][j].PositionXYZStream();

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleLocation const& loc)
{
    data << uint32(loc.LocationResult);
    data << loc.BattleOrigin.PositionXYZStream();
    data << float(loc.BattleFacing);
    for (uint8 i = 0; i < 2; ++i)
        for (uint8 j = 0; j < 3; ++j)
            data << loc.PlayerPositions[i][j].PositionXYZStream();

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleAbility const& ability)
{
    data << uint32(ability.AbilityID);
    data << int16(ability.CooldownRemaining);
    data << int16(ability.LockdownRemaining);
    data << uint8(ability.AbilityIndex);
    data << uint8(ability.Pboid);
    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleActiveAura const& aura)
{
    data << uint32(aura.AbilityID);
    data << uint32(aura.InstanceID);
    data << int32(aura.RoundsRemaining);
    data << int32(aura.CurrentRound);
    data << uint8(aura.CasterPBOID);
    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleActiveState const& state)
{
    data << uint32(state.StateID);
    data << int32(state.StateValue);
    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattlePetUpdate const& pet)
{
    data << pet.JournalInfo_BattlePetGUID;
    data << uint32(pet.JournalInfo_SpeciesID);
    data << uint32(pet.JournalInfo_DisplayID);
    data << uint32(pet.JournalInfo_CollarID);
    data << uint16(pet.JournalInfo_Level);
    data << uint16(pet.JournalInfo_Xp);
    data << int32(pet.CurHealth);
    data << int32(pet.MaxHealth);
    data << int32(pet.Power);
    data << int32(pet.Speed);
    data << int32(pet.NpcTeamMemberID);
    data << uint16(pet.BreedQuality);
    data << uint16(pet.StatusFlags);
    data << int8(pet.Slot);

    data << uint32(pet.Abilities.size());
    data << uint32(pet.Auras.size());
    data << uint32(pet.States.size());

    for (auto const& ability : pet.Abilities)
        data << ability;

    for (auto const& aura : pet.Auras)
        data << aura;

    for (auto const& state : pet.States)
        data << state;

    data.WriteBits(pet.CustomName.size(), 7);
    data.FlushBits();
    data.WriteString(pet.CustomName);

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattlePlayerUpdate const& player)
{
    data << player.CharacterID;
    data << int32(player.TrapAbilityID);
    data << int32(player.TrapStatus);
    data << uint16(player.RoundTimeSecs);
    data << int8(player.FrontPet);
    data << uint8(player.InputFlags);

    data.WriteBits(player.Pets.size(), 2);
    data.FlushBits();

    for (auto const& pet : player.Pets)
        data << pet;

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleEnviroUpdate const& enviro)
{
    data << uint32(enviro.Auras.size());
    data << uint32(enviro.States.size());

    for (auto const& aura : enviro.Auras)
        data << aura;

    for (auto const& state : enviro.States)
        data << state;

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleEffectTarget const& target)
{
    data.WriteBits(target.Type, 4);
    data.FlushBits();
    data << uint8(target.Petx);

    if (target.Type == 3)
        data << int32(target.Health);
    else if (target.Type == 4)
        data << int8(target.Health);

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleEffect const& effect)
{
    data << uint32(effect.AbilityEffectID);
    data << uint16(effect.Flags);
    data << uint16(effect.SourceAuraInstanceID);
    data << uint16(effect.TurnInstanceID);
    data << int8(effect.PetBattleEffectType);
    data << uint8(effect.CasterPBOID);
    data << uint8(effect.StackDepth);

    data << uint32(effect.Targets.size());
    for (auto const& target : effect.Targets)
        data << target;

    return data;
}

ByteBuffer& operator<<(ByteBuffer& data, WorldPackets::PetBattle::PetBattleRoundResult const& res)
{
    data << int32(res.CurRound);
    data << int8(res.NextPetBattleState);
    data << uint32(res.Effects.size());

    for (uint8 i = 0; i < 2; ++i)
    {
        data << uint8(res.NextInputFlags[i]);
        data << int8(res.NextTrapStatus[i]);
        data << uint16(res.RoundTimeSecs[i]);
    }

    data << uint32(res.Ability.size());
    for (auto const& ab : res.Ability)
        data << ab;

    data.WriteBits(res.PetXDied.size(), 3);
    data.FlushBits();

    for (auto const& eff : res.Effects)
        data << eff;

    for (uint8 pboid : res.PetXDied)
        data << int8(pboid);

    return data;
}

void WorldPackets::PetBattle::PetBattleRequestWild::Read()
{
    _worldPacket >> TargetGUID;
    _worldPacket.rfinish(); // Пропускаем клиентские координаты локации, сервер сам рассчитает арену!
}

WorldPacket const* WorldPackets::PetBattle::PetBattleFinalizeLocation::Write()
{
    _worldPacket << Location;
    return &_worldPacket;
}

WorldPacket const* WorldPackets::PetBattle::PetBattleInitialUpdate::Write()
{
    for (uint8 i = 0; i < 2; ++i)
        _worldPacket << MsgData.Players[i];

    for (uint8 i = 0; i < 3; ++i)
        _worldPacket << MsgData.Enviros[i];

    _worldPacket << MsgData.InitialWildPetGUID;
    _worldPacket << uint32(MsgData.NpcCreatureID);
    _worldPacket << uint32(MsgData.NpcDisplayID);
    _worldPacket << int32(MsgData.CurRound);
    _worldPacket << uint16(MsgData.WaitingForFrontPetsMaxSecs);
    _worldPacket << uint16(MsgData.PvpMaxRoundTime);
    _worldPacket << uint8(MsgData.ForfeitPenalty);

    _worldPacket.WriteBit(MsgData.IsPVP);
    _worldPacket.WriteBit(MsgData.CanAwardXP);
    _worldPacket.FlushBits();

    return &_worldPacket;
}

WorldPacket const* WorldPackets::PetBattle::PetBattleFirstRound::Write()
{
    _worldPacket << MsgData;
    return &_worldPacket;
}
void WorldPackets::PetBattle::PetBattleInput::Read()
{
    _worldPacket >> MoveType;
    _worldPacket >> NewFrontPet;
    _worldPacket >> DebugFlags;
    _worldPacket >> BattleInterrupted;
    _worldPacket >> AbilityID;
    _worldPacket >> Round;
    IgnoreAbandonPenalty = _worldPacket.ReadBit();
}

void WorldPackets::PetBattle::PetBattleReplaceFrontPet::Read()
{
    _worldPacket >> FrontPet;
}

WorldPacket const* WorldPackets::PetBattle::PetBattleRoundResultPacket::Write()
{
    _worldPacket << MsgData;
    return &_worldPacket;
}

WorldPacket const* WorldPackets::PetBattle::PetBattleFinalRoundPacket::Write()
{
    _worldPacket.WriteBit(MsgData.Abandoned);
    _worldPacket.WriteBit(MsgData.PvP);
    _worldPacket.FlushBits();

    for (uint8 i = 0; i < 2; ++i)
        _worldPacket << int8(MsgData.Winner[i]);

    _worldPacket << uint32(0); // Pets.size() = 0 (без выделения памяти JamPetBattleFinalPet)

    return &_worldPacket;
}
WorldPacket const* WorldPackets::PetBattle::PetBattleReplacementsMade::Write()
{
    _worldPacket << MsgData;
    return &_worldPacket;
}