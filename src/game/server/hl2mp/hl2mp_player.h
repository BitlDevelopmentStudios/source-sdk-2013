//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//
//=============================================================================//
#ifndef HL2MP_PLAYER_H
#define HL2MP_PLAYER_H
#pragma once

class CHL2MP_Player;

#include "basemultiplayerplayer.h"
#include "hl2_playerlocaldata.h"
#include "hl2_player.h"
#include "simtimer.h"
#include "soundenvelope.h"
#include "hl2mp_player_shared.h"
#include "hl2mp_gamerules.h"
#include "utldict.h"
#include "anticitizen_player_resource.h"
#include "player_sentence.h"
#include "hl2mp_playeranimstate.h"
#include "mp_shareddefs.h"
#include "SpriteTrail.h"
#include "Sprite.h"

//Eye states
enum assassinEyeState_t
{
	PLAYER_ASSASSIN_EYE_ACTIVE,			//Actively looking
	PLAYER_ASSASSIN_EYE_DEAD,				//Completely invisible
};

enum freemanPriority_t
{
	PLAYER_PRIORITY_LOW,
	PLAYER_PRIORITY_HIGH
};

//=============================================================================
// >> HL2MP_Player
//=============================================================================
class CHL2MPPlayerStateInfo
{
public:
	HL2MPPlayerState m_iPlayerState;
	const char *m_pStateName;

	void (CHL2MP_Player::*pfnEnterState)();	// Init and deinit the state.
	void (CHL2MP_Player::*pfnLeaveState)();

	void (CHL2MP_Player::*pfnPreThink)();	// Do a PreThink() in this state.
};

class CHL2MP_Player : public CHL2_Player
{
public:
	DECLARE_CLASS( CHL2MP_Player, CHL2_Player );

	CHL2MP_Player();
	~CHL2MP_Player( void );
	
	static CHL2MP_Player *CreatePlayer( const char *className, edict_t *ed )
	{
		CHL2MP_Player::s_PlayerEdict = ed;
		return (CHL2MP_Player*)CreateEntityByName( className );
	}

	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
	DECLARE_ENT_SCRIPTDESC();
	DECLARE_PREDICTABLE();

	// This passes the event to the client's and server's CHL2MPPlayerAnimState.
	void			DoAnimationEvent(PlayerAnimEvent_t event, int nData = 0);
	void			SetupBones(matrix3x4_t* pBoneToWorld, int boneMask);

	virtual void Precache( void );
	virtual void Spawn( void );
	virtual void PostThink( void );
	virtual void PreThink( void );
	virtual int ConsiderFreemanPriority(void);
	virtual void PlayerDeathThink( void );
	virtual bool HandleCommand_JoinTeam( int team );
	virtual bool HandleCommand_JoinClass(int iclass, bool brespawn = true);
	virtual bool ClientCommand( const CCommand &args );
	virtual void CreateViewModel( int viewmodelindex = 0 );
	virtual bool BecomeRagdollOnClient( const Vector &force );
	virtual void Event_Killed( const CTakeDamageInfo &info );
	virtual bool PassesDamageFilter(const CTakeDamageInfo& info);
	virtual void TraceAttack(const CTakeDamageInfo& inputInfo, const Vector& vecDir, trace_t* ptr, CDmgAccumulator* pAccumulator);
	virtual int OnTakeDamage( const CTakeDamageInfo &inputInfo );
	virtual int OnTakeDamage_Alive(const CTakeDamageInfo& info);
	virtual bool WantsLagCompensationOnEntity( const CBasePlayer *pPlayer, const CUserCmd *pCmd, const CBitVec<MAX_EDICTS> *pEntityTransmitBits ) const;
	virtual void FireBullets ( const FireBulletsInfo_t &info );
	virtual void OnMyWeaponFired( CBaseCombatWeapon* weapon );
	virtual bool Weapon_Switch( CBaseCombatWeapon *pWeapon, int viewmodelindex = 0);
	virtual bool BumpWeapon( CBaseCombatWeapon *pWeapon );
	virtual void ChangeTeam( int iTeam ) OVERRIDE;
	void LoadClass(int iClass);
	virtual void PickupObject ( CBaseEntity *pObject, bool bLimitMassAndSize );
	virtual void PlayStepSound( Vector &vecOrigin, surfacedata_t *psurface, float fvol, bool force );
	virtual void Weapon_Drop( CBaseCombatWeapon *pWeapon, const Vector *pvecTarget = NULL, const Vector *pVelocity = NULL );
	virtual void UpdateOnRemove( void );
	virtual void PainSound(const CTakeDamageInfo& info);
	virtual void DeathSound( const CTakeDamageInfo &info );
	int GetVoiceMode();
	virtual CBaseEntity* EntSelectSpawnPoint( void );
	CBaseEntity*	DropItem(const char* pszItemName, Vector vecPos, QAngle vecAng);

	virtual void	HandleSpeedChanges(CMoveData* mv) OVERRIDE;
	virtual void	ReduceTimers(CMoveData* mv) OVERRIDE;
	virtual void	UpdateStepSound(surfacedata_t* psurface, const Vector& vecOrigin, const Vector& vecVelocity) OVERRIDE;

	virtual bool	CanSprint(void) OVERRIDE;
		
	int FlashlightIsOn( void );
	void FlashlightTurnOn( void );
	void FlashlightTurnOff( void );
	void	PrecacheFootStepSounds( void );
	void	PrecacheADSSounds(void);

	Vector GetAttackSpread( CBaseCombatWeapon *pWeapon, CBaseEntity *pTarget = NULL );
	virtual Vector GetAutoaimVector(float flDelta);

	void CheatImpulseCommands( int iImpulse );
	void CreateRagdollEntity( void );
	void GiveAllItems( void );
	void GiveFreemanWeapons(void);
	void ReplenishTroopAmmoAndHealth(void);

	void SayFreemanLowHealthLine(void);
	
	void SetAnimation(PLAYER_ANIM playerAnim);
	Activity TranslateTeamActivity( Activity ActToTranslate );

	virtual void EquipSuit(bool bPlayEffects = true);
	
	float GetNextModelChangeTime( void ) { return m_flNextModelChangeTime; }
	float GetNextTeamChangeTime( void ) { return m_flNextTeamChangeTime; }
	void  SetupPlayerSoundsByModel( const char *pModelName );
	const char *GetPlayerModelSoundPrefix( void );
	int	  GetPlayerModelType( void ) { return m_iPlayerSoundType;	}

	virtual bool	ShouldCollide(int collisionGroup, int contentsMask) const;

	int	GetMaxAmmo( int iAmmoIndex ) const;
	
	//void  DetonateTripmines( void );

	void Reset(bool gameend = false);

	bool IsReady();
	void SetReady( bool bReady );

	void SpawnEye();
	void KillEye();

	bool IsCurrentWeaponZoomed() 
	{ 
		CBaseCombatWeapon* pWeapon = GetActiveWeapon();

		if (pWeapon && pWeapon->IsWeaponZoomed())
		{
			return false;
		}

		return false;
	}

	void CheckChatText( char *p, int bufsize );

	void State_Transition( HL2MPPlayerState newState );
	void State_Enter( HL2MPPlayerState newState );
	void State_Leave();
	void State_PreThink();
	CHL2MPPlayerStateInfo *State_LookupInfo( HL2MPPlayerState state );

	void State_Enter_ACTIVE();
	void State_PreThink_ACTIVE();
	void State_Enter_OBSERVER_MODE();
	void State_PreThink_OBSERVER_MODE();


	virtual bool StartObserverMode( int mode );
	virtual void StopObserverMode( void );

	//classes
	void	SetPlayerClass(int playerclass);
	int		GetPlayerClass(void);
	const CAnticitizen_FilePlayerClassInfo_t& GetPlayerClassInfo(void);
	int GetClassMaxHealth(void) 
	{ 
		if (GetPlayerClass() > CLS_INVALID)
		{
			const CAnticitizen_FilePlayerClassInfo_t& pPlayerClassInfo = GetPlayerClassInfo();
			return pPlayerClassInfo.iHealth;
		}

		return GetMaxHealth();
	}

	int GetClassMaxArmor(void)
	{
		if (GetPlayerClass() > CLS_INVALID)
		{
			const CAnticitizen_FilePlayerClassInfo_t& pPlayerClassInfo = GetPlayerClassInfo();
			return pPlayerClassInfo.iSuitArmor;
		}

		return ArmorValue();
	}

	int GetClassType(void)
	{
		if (GetPlayerClass() > CLS_INVALID)
		{
			const CAnticitizen_FilePlayerClassInfo_t& pPlayerClassInfo = GetPlayerClassInfo();
			return pPlayerClassInfo.iClassType;
		}

		return CLS_TYPE_NONE;
	}

	bool IsClassWearingSuit(void)
	{
		if (GetPlayerClass() > CLS_INVALID)
		{
			const CAnticitizen_FilePlayerClassInfo_t& pPlayerClassInfo = GetPlayerClassInfo();
			return pPlayerClassInfo.bSuit;
		}

		return IsSuitEquipped();
	}

	int GetMaxLifeCount(void)
	{
		if (GetPlayerClass() > CLS_INVALID)
		{
			const CAnticitizen_FilePlayerClassInfo_t& pPlayerClassInfo = GetPlayerClassInfo();
			return pPlayerClassInfo.iLives;
		}

		return GetLifeCount();
	}

	bool IsFreeman(void);

	void	ScriptSetPlayerClass(int iclass) { HandleCommand_JoinClass(iclass, false); };

	void	SetChosenClass(bool val) { m_bChosenClass = val; }

	void	ResetPlayerClass(void) 
	{ 
		m_bChosenClass = false; 
		m_iPlayerClass = CLS_INVALID; 
	}

	float	GetNormalSpeed(void) { return m_flNormalSpeed; }
	float	GetSprintSpeed(void) { return m_flSprintSpeed; }

	void	SetLifeCount(int val) { m_iLives = val; }
	int		GetLifeCount(void)	  { return m_iLives; }

	Vector m_vecTotalBulletForce;	//Accumulator for bullet force in a single frame

	// Tracks our ragdoll entity.
	CNetworkHandle( CBaseEntity, m_hRagdoll );	// networked entity handle 

	virtual bool	CanHearAndReadChatFrom( CBasePlayer *pPlayer );

	bool IsThreatAimingTowardMe( CBaseEntity* threat, float cosTolerance = 0.8f ) const;
	bool IsThreatFiringAtMe( CBaseEntity* threat ) const;

	const char* SentenceForConcept(int iConcept, int iVoiceMode);
	int CheckSentenceGroups(int iConcept, int iVoiceMode);
	void SpeakSentence(const char *pSentence, SentencePriority_t nSoundPriority = SENTENCE_PRIORITY_NORMAL, SentenceCriteria_t nCriteria = SENTENCE_CRITERIA_NORMAL);

	void SpeakSentenceForConcept(int iConcept, SentencePriority_t nSoundPriority = SENTENCE_PRIORITY_NORMAL, SentenceCriteria_t nCriteria = SENTENCE_CRITERIA_NORMAL)
	{ 
		if (GetVoiceMode() > VOICE_TYPE_NONE)
		{
			int concept = CheckSentenceGroups(iConcept, GetVoiceMode());
			SpeakSentence(SentenceForConcept(concept, GetVoiceMode()), nSoundPriority, nCriteria);

			m_iLastConcept = concept;
			m_bBotNotifier = true;
		}
	}

	//version for vscript
	void ScriptSpeakSentence(int iConcept)
	{
		SpeakSentenceForConcept(iConcept, SENTENCE_PRIORITY_NORMAL, SENTENCE_CRITERIA_NORMAL);
	}

	bool IsSentencePlaying(void) 
	{ 
		bool bPlaying = (m_flNextSentenceTime > gpGlobals->curtime);
		return bPlaying;
	}

	virtual bool	CanSpeakVoiceCommand(void) { return (IsAlive() && !IsSentencePlaying()); }

protected:
	CPlayer_Sentence< CHL2MP_Player >* GetSentences() { return &m_Sentences; }

public:
	bool m_bInitialSpawn;
	bool m_bFreemanAtLowHealth;
	bool m_bChosenToSpectate;
	int m_iFreemanPriority;

private:
	CPlayer_Sentence< CHL2MP_Player > m_Sentences;
	float			m_flNextPainSoundTime;
	float			m_flNextSentenceTime;

	bool m_bBotNotifier;
	int m_iLastConcept;

	CHL2MPPlayerAnimState* m_PlayerAnimState;

	CNetworkQAngle( m_angEyeAngles );

	CNetworkVar(int, m_iPlayerClass);
	CNetworkVar(float, m_flNormalSpeed);
	CNetworkVar(float, m_flSprintSpeed);

	CNetworkVar(int, m_iLives);

	int m_iModelType;
	CNetworkVar( int, m_iSpawnInterpCounter );
	CNetworkVar( int, m_iPlayerSoundType );
	CNetworkVar(bool, m_iSpawnCounter);

	float m_flNextModelChangeTime;
	float m_flNextTeamChangeTime;

	HL2MPPlayerState m_iPlayerState;
	CHL2MPPlayerStateInfo *m_pCurStateInfo;

	bool ShouldRunRateLimitedCommand( const CCommand &args );

	// This lets us rate limit the commands the players can execute so they don't overflow things like reliable buffers.
	CUtlDict<float,int>	m_RateLimitLastCommandTimes;

    bool m_bEnterObserver;
	bool m_bReady;
	bool m_bChosenClass;
	bool m_bAllowSpawnProtection;
	CountdownTimer m_SpawnProtectTimer;

public:
	CNetworkVar(bool, m_bFlipViewModels);

private:
	CNetworkVar(int, m_cycleLatch); // Network the cycle to clients periodically
	CountdownTimer m_cycleLatchTimer;
	CountdownTimer m_grenadeReloadTimer;
	CountdownTimer m_ballReloadTimer;
	CountdownTimer m_hackReloadTimer;
	CSpriteTrail* m_pEyeTrail;
};

inline CHL2MP_Player *ToHL2MPPlayer( CBaseEntity *pEntity )
{
	if ( !pEntity || !pEntity->IsPlayer() )
		return NULL;

	return dynamic_cast<CHL2MP_Player*>( pEntity );
}

#endif //HL2MP_PLAYER_H
