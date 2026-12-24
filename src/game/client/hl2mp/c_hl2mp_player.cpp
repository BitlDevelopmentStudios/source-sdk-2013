//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose:		Player for HL2.
//
//=============================================================================//

#include "cbase.h"
#include "vcollide_parse.h"
#include "c_hl2mp_player.h"
#include "view.h"
#include "takedamageinfo.h"
#include "hl2mp_gamerules.h"
#include "in_buttons.h"
#include "iviewrender_beams.h"			// flashlight beam
#include "r_efx.h"
#include "dlight.h"
#include <game/client/iviewport.h>
#include "c_basetempentity.h"
#include "prediction.h"
#include "bone_setup.h"
#include "iviewrender.h"
#include "in_main.h"
#include "input.h"
#include "fx_blood.h"

// Don't alias here
#if defined( CHL2MP_Player )
#undef CHL2MP_Player	
#endif

#define CYCLELATCH_TOLERANCE		0.15f

// misyl: Can be set to Msg if you want some info for debugging prediction
#define MsgPredTest(...)
#define MsgPredTest2(...)

ConVar sv_infinite_aux_power( "sv_infinite_aux_power", "0", FCVAR_CHEAT | FCVAR_REPLICATED );

ConVar cl_combineoverlay("cl_combineoverlay", "1", FCVAR_ARCHIVE);
ConVar cl_freeman_hl2deathcamera("cl_freeman_hl2deathcamera", "1", FCVAR_ARCHIVE);
ConVar cl_ragdollblood("cl_ragdollblood", "1", FCVAR_ARCHIVE);
ConVar cl_ragdollblood_intensity("cl_ragdollblood_intensity", "1", FCVAR_ARCHIVE, "", true, 0, true, 2);

ConVar cl_freeman_priority("cl_freeman_priority", "1", FCVAR_ARCHIVE | FCVAR_USERINFO);

LINK_ENTITY_TO_CLASS( player, C_HL2MP_Player );

BEGIN_RECV_TABLE_NOBASE(C_HL2MP_Player, DT_HL2MPLocalPlayerExclusive)
	RecvPropVector(RECVINFO_NAME(m_vecNetworkOrigin, m_vecOrigin)),
	RecvPropFloat(RECVINFO(m_angEyeAngles[0])),
	//	RecvPropFloat( RECVINFO( m_angEyeAngles[1] ) ),
END_RECV_TABLE()

BEGIN_RECV_TABLE_NOBASE(C_HL2MP_Player, DT_HL2MPNonLocalPlayerExclusive)
	RecvPropVector(RECVINFO_NAME(m_vecNetworkOrigin, m_vecOrigin)),
	RecvPropFloat(RECVINFO(m_angEyeAngles[0])),
	RecvPropFloat(RECVINFO(m_angEyeAngles[1])),

	RecvPropInt(RECVINFO(m_cycleLatch), 0, &C_HL2MP_Player::RecvProxy_CycleLatch),
END_RECV_TABLE()

IMPLEMENT_CLIENTCLASS_DT(C_HL2MP_Player, DT_HL2MP_Player, CHL2MP_Player)

	RecvPropDataTable("hl2mplocaldata", 0, 0, &REFERENCE_RECV_TABLE(DT_HL2MPLocalPlayerExclusive)),
	RecvPropDataTable("hl2mpnonlocaldata", 0, 0, &REFERENCE_RECV_TABLE(DT_HL2MPNonLocalPlayerExclusive)),

	RecvPropInt(RECVINFO(m_iPlayerClass)),

	RecvPropInt(RECVINFO(m_iLives)),

	RecvPropFloat(RECVINFO(m_flNormalSpeed)),
	RecvPropFloat(RECVINFO(m_flSprintSpeed)),
	
	RecvPropEHandle(RECVINFO(m_hRagdoll)),
	RecvPropInt(RECVINFO(m_iSpawnInterpCounter)),
	RecvPropInt(RECVINFO(m_iPlayerSoundType)),

	RecvPropBool(RECVINFO(m_bFlipViewModels)),

	RecvPropBool(RECVINFO(m_fIsWalking)),
	RecvPropInt(RECVINFO(m_iSpawnCounter)),
END_RECV_TABLE()

BEGIN_PREDICTION_DATA(C_HL2MP_Player)
	DEFINE_PRED_FIELD(m_flCycle, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK),
	DEFINE_PRED_FIELD(m_fIsWalking, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE),
	DEFINE_PRED_FIELD(m_nSequence, FIELD_INTEGER, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK),
	DEFINE_PRED_FIELD(m_flPlaybackRate, FIELD_FLOAT, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK),
	DEFINE_PRED_ARRAY_TOL(m_flEncodedController, FIELD_FLOAT, MAXSTUDIOBONECTRLS, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE, 0.02f),
	DEFINE_PRED_FIELD(m_nNewSequenceParity, FIELD_INTEGER, FTYPEDESC_OVERRIDE | FTYPEDESC_PRIVATE | FTYPEDESC_NOERRORCHECK),
END_PREDICTION_DATA()

ConVar hl2_walkspeed( "hl2_walkspeed", "150", FCVAR_REPLICATED );
ConVar hl2_normspeed( "hl2_normspeed", "190", FCVAR_REPLICATED );
ConVar hl2_sprintspeed( "hl2_sprintspeed", "320", FCVAR_REPLICATED );

#define	HL2_WALK_SPEED hl2_walkspeed.GetFloat()
#define	HL2_NORM_SPEED hl2_normspeed.GetFloat()
#define	HL2_SPRINT_SPEED hl2_sprintspeed.GetFloat()

static ConVar cl_playermodel( "cl_playermodel", "none", FCVAR_USERINFO | FCVAR_ARCHIVE | FCVAR_SERVER_CAN_EXECUTE, "Default Player Model");
static ConVar cl_defaultweapon( "cl_defaultweapon", "weapon_physcannon", FCVAR_USERINFO | FCVAR_ARCHIVE, "Default Spawn Weapon");

void SpawnBlood (Vector vecSpot, const Vector &vecDir, int bloodColor, float flDamage);

void IN_ClassDown(const CCommand& args)
{
	C_HL2MP_Player* pPlayer = (C_HL2MP_Player*)C_BasePlayer::GetLocalPlayer();

	if (pPlayer == NULL)
		return;

	if (pPlayer->IsFreeman())
		return;

	gViewPortInterface->ShowPanel(PANEL_CLASS, true);
}

static ConCommand changeclass("changeclass", IN_ClassDown);

//
// SUIT POWER DEVICES
//
#define SUITPOWER_CHARGE_RATE	12.5											// 100 units in 8 seconds

CSuitPowerDevice SuitDeviceSprint( bits_SUIT_DEVICE_SPRINT, 12.5f );				// 100 units in 8 seconds

#ifdef HL2_EPISODIC
	CSuitPowerDevice SuitDeviceFlashlight( bits_SUIT_DEVICE_FLASHLIGHT, 1.111 );	// 100 units in 90 second
#else
	CSuitPowerDevice SuitDeviceFlashlight( bits_SUIT_DEVICE_FLASHLIGHT, 2.222 );	// 100 units in 45 second
#endif
CSuitPowerDevice SuitDeviceBreather( bits_SUIT_DEVICE_BREATHER, 6.7f );		// 100 units in 15 seconds (plus three padded seconds)

C_HL2MP_Player::C_HL2MP_Player() : m_iv_angEyeAngles( "C_HL2MP_Player::m_iv_angEyeAngles" )
{
	m_iIDEntIndex = 0;
	m_iSpawnInterpCounterCache = 0;

	AddVar( &m_angEyeAngles, &m_iv_angEyeAngles, LATCH_SIMULATION_VAR );

	//	m_EntClientFlags |= ENTCLIENTFLAG_DONTUSEIK;
	m_PlayerAnimState = CreateHL2MPPlayerAnimState(this);
	m_blinkTimer.Invalidate();

	m_pFlashlightBeam = NULL;

	m_flServerCycle = -1.0f;

	SuitPower_Initialize();
}

C_HL2MP_Player::~C_HL2MP_Player( void )
{
	ReleaseFlashlight();
	m_PlayerAnimState->Release();
}

void C_HL2MP_Player::ClientPlayerRespawn(void)
{
	m_iIDEntIndex = 0;

	if (IsLocalPlayer())
	{
		// Release the duck toggle key
		KeyUp(&in_ducktoggle, NULL);

		IGameEvent* event = gameeventmanager->CreateEvent("localplayer_respawn");
		if (event)
		{
			gameeventmanager->FireEventClientSide(event);
		}
	}
}

int C_HL2MP_Player::GetIDTarget() const
{
	return m_iIDEntIndex;
}

//-----------------------------------------------------------------------------
// Purpose: Update this client's target entity
//-----------------------------------------------------------------------------
void C_HL2MP_Player::UpdateIDTarget()
{
	C_HL2MP_Player* pLocalPlayer = C_HL2MP_Player::GetLocalHL2MPPlayer();

	if (!pLocalPlayer || !IsLocalPlayer())
		return;

	// don't show IDs if mp_fadetoblack is on
	if (GetTeamNumber() > TEAM_SPECTATOR && mp_fadetoblack.GetBool() && !IsAlive())
	{
		m_iIDEntIndex = 0;
		return;
	}

	// If we're in deathcam, ID our killer
	if ((GetObserverMode() == OBS_MODE_DEATHCAM || GetObserverMode() == OBS_MODE_CHASE) && GetObserverTarget() && GetObserverTarget() != GetLocalHL2MPPlayer())
	{
		m_iIDEntIndex = GetObserverTarget()->entindex();
		return;
	}

	// Clear old target and find a new one
	m_iIDEntIndex = 0;

	trace_t tr;
	Vector vecStart, vecEnd;
	VectorMA(MainViewOrigin(), MAX_TRACE_LENGTH, MainViewForward(), vecEnd);
	VectorMA(MainViewOrigin(), 10, MainViewForward(), vecStart);

	if (IsObserver())
	{
		UTIL_TraceLine(vecStart, vecEnd, MASK_SOLID, GetObserverTarget(), COLLISION_GROUP_NONE, &tr);
	}
	else
	{
		UTIL_TraceLine(vecStart, vecEnd, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr);
	}

	bool bIsEnemyPlayer = false;

	C_BaseEntity* pEntity = tr.m_pEnt;

	if (pEntity && pEntity->IsPlayer())
	{
		trace_t trShot;
		// use the shot mask to replicate the medigun's trace
		UTIL_TraceLine(vecStart, vecEnd, MASK_SHOT, this, COLLISION_GROUP_NONE, &trShot);

		if (trShot.fraction != 1.0 && trShot.m_pEnt && trShot.m_pEnt->IsPlayer() && (!tr.startsolid || pEntity != trShot.m_pEnt))
		{
			tr = trShot;
		}

		// It's okay to start solid against enemies because we sometimes press right against them
		bIsEnemyPlayer = GetTeamNumber() != pEntity->GetTeamNumber();
	}

	if ( (!tr.startsolid || bIsEnemyPlayer) && tr.DidHitNonWorldEntity() )
	{
		if ( pEntity && (pEntity != this) )
		{
			m_iIDEntIndex = pEntity->entindex();
		}
	}
}

void C_HL2MP_Player::TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr, CDmgAccumulator *pAccumulator )
{
	Vector vecOrigin = ptr->endpos - vecDir * 4;

	float flDistance = 0.0f;
	
	if ( info.GetAttacker() )
	{
		flDistance = (ptr->endpos - info.GetAttacker()->GetAbsOrigin()).Length();
	}

	if ( m_takedamage )
	{
		AddMultiDamage( info, this );

		int blood = BloodColor();
		
		CBaseEntity *pAttacker = info.GetAttacker();

		if ( pAttacker )
		{
			if (pAttacker->InSameTeam(this) == true)
			{
				if (!friendlyfire.GetInt() && HL2MPRules()->PlayerRelationship(this, info.GetAttacker()) == GR_TEAMMATE)
					return;
			}
		}

		if ( blood != DONT_BLEED )
		{
			SpawnBlood( vecOrigin, vecDir, blood, flDistance );// a little surface blood.
			TraceBleed( flDistance, vecDir, ptr, info.GetDamageType() );
		}
	}
}


C_HL2MP_Player* C_HL2MP_Player::GetLocalHL2MPPlayer()
{
	return (C_HL2MP_Player*)C_BasePlayer::GetLocalPlayer();
}

void C_HL2MP_Player::Initialize( void )
{
	m_headYawPoseParam = LookupPoseParameter( "head_yaw" );
	GetPoseParameterRange( m_headYawPoseParam, m_headYawMin, m_headYawMax );

	m_headPitchPoseParam = LookupPoseParameter( "head_pitch" );
	GetPoseParameterRange( m_headPitchPoseParam, m_headPitchMin, m_headPitchMax );

	CStudioHdr *hdr = GetModelPtr();
	for ( int i = 0; i < hdr->GetNumPoseParameters() ; i++ )
	{
		SetPoseParameter( hdr, i, 0.0 );
	}
}

CStudioHdr *C_HL2MP_Player::OnNewModel( void )
{
	CStudioHdr *hdr = BaseClass::OnNewModel();
	
	Initialize( );

	// Reset the players animation states, gestures
	if (m_PlayerAnimState)
	{
		m_PlayerAnimState->OnNewModel();
	}

	return hdr;
}

//-----------------------------------------------------------------------------
/**
 * Orient head and eyes towards m_lookAt.
 */
void C_HL2MP_Player::UpdateLookAt( void )
{
	// head yaw
	if (m_headYawPoseParam < 0 || m_headPitchPoseParam < 0)
		return;

	// orient eyes
	m_viewtarget = m_vLookAtTarget;

	// blinking
	if (m_blinkTimer.IsElapsed())
	{
		m_blinktoggle = !m_blinktoggle;
		m_blinkTimer.Start( RandomFloat( 1.5f, 4.0f ) );
	}

	// Figure out where we want to look in world space.
	QAngle desiredAngles;
	Vector to = m_vLookAtTarget - EyePosition();
	VectorAngles( to, desiredAngles );

	// Figure out where our body is facing in world space.
	QAngle bodyAngles( 0, 0, 0 );
	bodyAngles[YAW] = GetLocalAngles()[YAW];


	float flBodyYawDiff = bodyAngles[YAW] - m_flLastBodyYaw;
	m_flLastBodyYaw = bodyAngles[YAW];
	

	// Set the head's yaw.
	float desired = AngleNormalize( desiredAngles[YAW] - bodyAngles[YAW] );
	desired = clamp( desired, m_headYawMin, m_headYawMax );
	m_flCurrentHeadYaw = ApproachAngle( desired, m_flCurrentHeadYaw, 130 * gpGlobals->frametime );

	// Counterrotate the head from the body rotation so it doesn't rotate past its target.
	m_flCurrentHeadYaw = AngleNormalize( m_flCurrentHeadYaw - flBodyYawDiff );
	desired = clamp( desired, m_headYawMin, m_headYawMax );
	
	SetPoseParameter( m_headYawPoseParam, m_flCurrentHeadYaw );

	
	// Set the head's yaw.
	desired = AngleNormalize( desiredAngles[PITCH] );
	desired = clamp( desired, m_headPitchMin, m_headPitchMax );
	
	m_flCurrentHeadPitch = ApproachAngle( desired, m_flCurrentHeadPitch, 130 * gpGlobals->frametime );
	m_flCurrentHeadPitch = AngleNormalize( m_flCurrentHeadPitch );
	SetPoseParameter( m_headPitchPoseParam, m_flCurrentHeadPitch );
}

void C_HL2MP_Player::DrawOverlay(void)
{
	if (!cl_combineoverlay.GetBool())
		return;

	if (IsLocalPlayer())
	{
		if (GetTeamNumber() == TEAM_SPECTATOR)
		{
			view->SetScreenOverlayMaterial(NULL);
			return;
		}

		if ((GetPlayerClass() > CLS_INVALID) && IsAlive())
		{
			const CAnticitizen_FilePlayerClassInfo_t& info = GetPlayerClassInfo();

			if (info.bOverlay)
			{
				// Bring up the current overlay
				IMaterial* pMaterial = materials->FindMaterial("effects/combine_binocoverlay_muted", TEXTURE_GROUP_CLIENT_EFFECTS, false);
				if (!IsErrorMaterial(pMaterial))
				{
					view->SetScreenOverlayMaterial(pMaterial);
				}
			}
			else
			{
				view->SetScreenOverlayMaterial(NULL);
			}
		}
		else
		{
			view->SetScreenOverlayMaterial(NULL);
		}
	}
}

void C_HL2MP_Player::ClientThink( void )
{
	bool bFoundViewTarget = false;
	
	Vector vForward;
	AngleVectors( GetLocalAngles(), &vForward );

	for( int iClient = 1; iClient <= gpGlobals->maxClients; ++iClient )
	{
		CBaseEntity *pEnt = UTIL_PlayerByIndex( iClient );
		if(!pEnt || !pEnt->IsPlayer())
			continue;

		if ( pEnt->entindex() == entindex() )
			continue;

		Vector vTargetOrigin = pEnt->GetAbsOrigin();
		Vector vMyOrigin =  GetAbsOrigin();

		Vector vDir = vTargetOrigin - vMyOrigin;
		
		if ( vDir.Length() > 128 ) 
			continue;

		VectorNormalize( vDir );

		if ( DotProduct( vForward, vDir ) < 0.0f )
			 continue;

		m_vLookAtTarget = pEnt->EyePosition();
		bFoundViewTarget = true;
		break;
	}

	if ( bFoundViewTarget == false )
	{
		m_vLookAtTarget = GetAbsOrigin() + vForward * 512;
	}

	m_viewtarget = m_vLookAtTarget;

	UpdateIDTarget();

	DrawOverlay();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int C_HL2MP_Player::DrawModel( int flags )
{
	if ( !m_bReadyToDraw )
		return 0;

    return BaseClass::DrawModel(flags);
}

//-----------------------------------------------------------------------------
// Should this object receive shadows?
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::ShouldReceiveProjectedTextures( int flags )
{
	Assert( flags & SHADOW_FLAGS_PROJECTED_TEXTURE_TYPE_MASK );

	if ( IsEffectActive( EF_NODRAW ) )
		 return false;

	if( flags & SHADOW_FLAGS_FLASHLIGHT )
	{
		return true;
	}

	return BaseClass::ShouldReceiveProjectedTextures( flags );
}

void C_HL2MP_Player::DoImpactEffect( trace_t &tr, int nDamageType )
{
	if ( GetActiveWeapon() )
	{
		GetActiveWeapon()->DoImpactEffect( tr, nDamageType );
		return;
	}

	BaseClass::DoImpactEffect( tr, nDamageType );
}

void C_HL2MP_Player::PreThink( void )
{
	BaseClass::PreThink();

	DrawOverlay();
}

const QAngle &C_HL2MP_Player::EyeAngles()
{
	if( IsLocalPlayer() )
	{
		return BaseClass::EyeAngles();
	}
	else
	{
		return m_angEyeAngles;
	}
}

//-----------------------------------------------------------------------------
// Charge battery fully, turn off all devices.
//-----------------------------------------------------------------------------
void C_HL2MP_Player::SuitPower_Initialize( void )
{
	m_HL2Local.m_bitsActiveDevices = 0x00000000;
	m_HL2Local.m_flSuitPower = 100.0;
	m_HL2Local.m_flSuitPowerLoad = 0.0;
}


//-----------------------------------------------------------------------------
// Purpose: Interface to drain power from the suit's power supply.
// Input:	Amount of charge to remove (expressed as percentage of full charge)
// Output:	Returns TRUE if successful, FALSE if not enough power available.
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::SuitPower_Drain( float flPower )
{
	// Suitpower cheat on?
	if ( sv_infinite_aux_power.GetBool() )
		return true;

	m_HL2Local.m_flSuitPower -= flPower;

	if ( m_HL2Local.m_flSuitPower < 0.01 )
	{
		// Power is depleted!
		// Clamp and fail
		m_HL2Local.m_flSuitPower = 0.0;
		return false;
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Interface to add power to the suit's power supply
// Input:	Amount of charge to add
//-----------------------------------------------------------------------------
void C_HL2MP_Player::SuitPower_Charge( float flPower )
{
	m_HL2Local.m_flSuitPower += flPower;

	if( m_HL2Local.m_flSuitPower > 100.0 )
	{
		// Full charge, clamp.
		m_HL2Local.m_flSuitPower = 100.0;
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::SuitPower_IsDeviceActive( const CSuitPowerDevice &device )
{
	return (m_HL2Local.m_bitsActiveDevices & device.GetDeviceID()) != 0;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::SuitPower_AddDevice( const CSuitPowerDevice &device )
{
	// Make sure this device is NOT active!!
	if( m_HL2Local.m_bitsActiveDevices & device.GetDeviceID() )
		return false;

	if( !IsSuitEquipped() )
		return false;

	m_HL2Local.m_bitsActiveDevices |= device.GetDeviceID();
	m_HL2Local.m_flSuitPowerLoad += device.GetDeviceDrainRate();
	return true;
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::SuitPower_RemoveDevice( const CSuitPowerDevice &device )
{
	// Make sure this device is active!!
	if( ! (m_HL2Local.m_bitsActiveDevices & device.GetDeviceID()) )
		return false;

	if( !IsSuitEquipped() )
		return false;

	// Take a little bit of suit power when you disable a device. If the device is shutting off
	// because the battery is drained, no harm done, the battery charge cannot go below 0. 
	// This code in combination with the delay before the suit can start recharging are a defense
	// against exploits where the player could rapidly tap sprint and never run out of power.
	MsgPredTest2( "[Client %d] [A REMOVE] m_HL2Local.m_flSuitPower: %f\n", gpGlobals->tickcount, m_HL2Local.m_flSuitPower );
	SuitPower_Drain( device.GetDeviceDrainRate() * 0.1f );
	MsgPredTest2( "[Client %d] [B REMOVE] m_HL2Local.m_flSuitPower: %f\n", gpGlobals->tickcount, m_HL2Local.m_flSuitPower );

	m_HL2Local.m_bitsActiveDevices &= ~device.GetDeviceID();
	m_HL2Local.m_flSuitPowerLoad -= device.GetDeviceDrainRate();

	if( m_HL2Local.m_bitsActiveDevices == 0x00000000 )
	{
		// With this device turned off, we can set this timer which tells us when the
		// suit power system entered a no-load state.
		m_HL2Local.m_flTimeAllSuitDevicesOff = gpGlobals->curtime;
	}

	return true;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
#define SUITPOWER_BEGIN_RECHARGE_DELAY	0.5f
bool C_HL2MP_Player::SuitPower_ShouldRecharge( void )
{
	// Make sure all devices are off.
	if( m_HL2Local.m_bitsActiveDevices != 0x00000000 )
		return false;

	// Is the system fully charged?
	if( m_HL2Local.m_flSuitPower >= 100.0f )
		return false; 

	// Has the system been in a no-load state for long enough
	// to begin recharging?
	if( gpGlobals->curtime < m_HL2Local.m_flTimeAllSuitDevicesOff + SUITPOWER_BEGIN_RECHARGE_DELAY )
		return false;

	return true;
}

void C_HL2MP_Player::SuitPower_Update( void )
{
	if( SuitPower_ShouldRecharge() )
	{
		SuitPower_Charge( SUITPOWER_CHARGE_RATE * gpGlobals->frametime );
	}
	else if( m_HL2Local.m_bitsActiveDevices )
	{
		float flPowerLoad = m_HL2Local.m_flSuitPowerLoad;

		//Since stickysprint quickly shuts off sprint if it isn't being used, this isn't an issue.
		// misyl: no sticky sprint for hl2mp.
		//if ( !sv_stickysprint.GetBool() )
		{
			if( SuitPower_IsDeviceActive(SuitDeviceSprint) )
			{
				if( CloseEnough(fabs(GetAbsVelocity().x), 0.0f) && CloseEnough(fabs(GetAbsVelocity().y), 0.0f) )
				{
					if ( CloseEnough( m_HL2Local.m_flSuitPowerLoad, SuitDeviceSprint.GetDeviceDrainRate() ) )
					{
						flPowerLoad = 0.0f;
					}
					else
					{
						// If player's not moving, don't drain sprint juice.
						flPowerLoad -= SuitDeviceSprint.GetDeviceDrainRate();
					}
				}
			}
		}

		if( SuitPower_IsDeviceActive(SuitDeviceFlashlight) )
		{
			//float factor;

			//factor = 1.0f / m_flFlashlightPowerDrainScale;

			float factor = 1.0f;

			flPowerLoad -= ( SuitDeviceFlashlight.GetDeviceDrainRate() * (1.0f - factor) );
		}

		SuitPower_Drain( flPowerLoad * gpGlobals->frametime );

	}
	MsgPredTest2( "[Client %d] m_HL2Local.m_flSuitPower: %f m_fIsSprinting: %d\n", gpGlobals->tickcount, m_HL2Local.m_flSuitPower, m_fIsSprinting ? 1 : 0 );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_HL2MP_Player::AddEntity( void )
{
	BaseClass::AddEntity();

	// Zero out model pitch, blending takes care of all of it.
	SetLocalAnglesDim( X_INDEX, 0 );

	if( this != C_BasePlayer::GetLocalPlayer() )
	{
		if ( IsEffectActive( EF_DIMLIGHT ) )
		{
			int iAttachment = LookupAttachment( "anim_attachment_RH" );

			if ( iAttachment < 0 )
				return;

			Vector vecOrigin;
			QAngle eyeAngles = m_angEyeAngles;
	
			GetAttachment( iAttachment, vecOrigin, eyeAngles );

			Vector vForward;
			AngleVectors( eyeAngles, &vForward );
				
			trace_t tr;
			UTIL_TraceLine( vecOrigin, vecOrigin + (vForward * 200), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );

			if( !m_pFlashlightBeam )
			{
				BeamInfo_t beamInfo;
				beamInfo.m_nType = TE_BEAMPOINTS;
				beamInfo.m_vecStart = tr.startpos;
				beamInfo.m_vecEnd = tr.endpos;
				beamInfo.m_pszModelName = "sprites/glow01.vmt";
				beamInfo.m_pszHaloName = "sprites/glow01.vmt";
				beamInfo.m_flHaloScale = 3.0;
				beamInfo.m_flWidth = 8.0f;
				beamInfo.m_flEndWidth = 35.0f;
				beamInfo.m_flFadeLength = 300.0f;
				beamInfo.m_flAmplitude = 0;
				beamInfo.m_flBrightness = 60.0;
				beamInfo.m_flSpeed = 0.0f;
				beamInfo.m_nStartFrame = 0.0;
				beamInfo.m_flFrameRate = 0.0;
				beamInfo.m_flRed = 255.0;
				beamInfo.m_flGreen = 255.0;
				beamInfo.m_flBlue = 255.0;
				beamInfo.m_nSegments = 8;
				beamInfo.m_bRenderable = true;
				beamInfo.m_flLife = 0.5;
				beamInfo.m_nFlags = FBEAM_FOREVER | FBEAM_ONLYNOISEONCE | FBEAM_NOTILE | FBEAM_HALOBEAM;
				
				m_pFlashlightBeam = beams->CreateBeamPoints( beamInfo );
			}

			if( m_pFlashlightBeam )
			{
				BeamInfo_t beamInfo;
				beamInfo.m_vecStart = tr.startpos;
				beamInfo.m_vecEnd = tr.endpos;
				beamInfo.m_flRed = 255.0;
				beamInfo.m_flGreen = 255.0;
				beamInfo.m_flBlue = 255.0;

				beams->UpdateBeamInfo( m_pFlashlightBeam, beamInfo );

				dlight_t *el = effects->CL_AllocDlight( 0 );
				el->origin = tr.endpos;
				el->radius = 50; 
				el->color.r = 200;
				el->color.g = 200;
				el->color.b = 200;
				el->die = gpGlobals->curtime + 0.1;
			}
		}
		else if ( m_pFlashlightBeam )
		{
			ReleaseFlashlight();
		}
	}
}

ConVar cl_blobbyshadows("cl_blobbyshadows", "0", FCVAR_CLIENTDLL);
ShadowType_t C_HL2MP_Player::ShadowCastType( void ) 
{
	if ( !IsVisible())
		 return SHADOWS_NONE;

	// we shouldn't see the floating torso as a shadow.
	if (ShouldDrawFirstPersonBody())
		return SHADOWS_NONE;

	if (IsEffectActive(EF_NODRAW | EF_NOSHADOW))
		return SHADOWS_NONE;

	// If in ragdoll mode.
	if (m_nRenderFX == kRenderFxRagdoll)
		return SHADOWS_NONE;

	if (!ShouldDrawThisPlayer())
	{
		// First-person with viewmodels.
		return SHADOWS_NONE;
	}

	if (cl_blobbyshadows.GetBool())
		return SHADOWS_SIMPLE;

	return SHADOWS_RENDER_TO_TEXTURE_DYNAMIC;
}


const QAngle& C_HL2MP_Player::GetRenderAngles()
{
	if ( IsRagdoll() )
	{
		return vec3_angle;
	}
	else
	{
		return m_PlayerAnimState->GetRenderAngles();
	}
}

bool C_HL2MP_Player::ShouldDraw( void )
{
	// If we're dead, our ragdoll will be drawn for us instead.
	if ( !IsAlive() )
		return false;

//	if( GetTeamNumber() == TEAM_SPECTATOR )
//		return false;

	if( IsLocalPlayer() && IsRagdoll() )
		return true;
	
	if ( IsRagdoll() )
		return false;

	return BaseClass::ShouldDraw();
}

ConVar cl_first_person_legs("cl_first_person_legs", "0", FCVAR_ARCHIVE, "Draw your legs in first person. 1 = combine only. 2 = all classes.");
ConVar cl_first_person_legs_offset("cl_first_person_legs_offset", "16", FCVAR_ARCHIVE);
ConVar cl_first_person_legs_height("cl_first_person_legs_height", "0", FCVAR_ARCHIVE);
ConVar cl_first_person_legs_lean("cl_first_person_legs_lean", "60", FCVAR_ARCHIVE);

//-----------------------------------------------------------------------------
// Purpose: Get child bones from a specified bone index
// from TFPlayer
//-----------------------------------------------------------------------------
void AppendChildren_R(CUtlVector< const mstudiobone_t* >* pChildBones, const studiohdr_t* pHdr, int nBone)
{
	if (!pChildBones || !pHdr)
		return;

	// Child bones have to have a larger bone index than their parent, so start searching from nBone + 1
	for (int i = nBone + 1; i < pHdr->numbones; ++i)
	{
		const mstudiobone_t* pBone = pHdr->pBone(i);
		if (pBone->parent == nBone)
		{
			pChildBones->AddToTail(pBone);
			// If you just want immediate children don't recurse, this will do a depth first traversal, could do
			// breadth first by adding all children first and then looping through the added bones and recursing
			AppendChildren_R(pChildBones, pHdr, i);
		}
	}
}

bool C_HL2MP_Player::IsGlowEnabled()
{
	if (!IsAlive())
		return false;

	if (IsLocalPlayer())
	{
		if (ShouldDrawFirstPersonBody())
			return false;

		// so outlines don't show in thirdperson. these should only show up to other players.
		if (!InFirstPersonView() || ShouldDrawThisPlayer())
			return false;
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
bool C_HL2MP_Player::ShouldDrawFirstPersonBody()
{
	if (cl_first_person_legs.GetInt() <= 0)
		return false;

	if (IsFreeman() && (cl_first_person_legs.GetInt() <= 1))
		return false;

	if (!IsLocalPlayer() || !IsAlive())
		return false;

	if (!InFirstPersonView() || ShouldDrawThisPlayer())
		return false;

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: How far the body is pushed back, scaled relative to the old default FOV of 75
//-----------------------------------------------------------------------------
static float GetFirstPersonLegsOffset(C_HL2MP_Player* pPlayer)
{
	float flOffset = cl_first_person_legs_offset.GetFloat();
	float flFOV = pPlayer->GetFOV();
	if (flFOV > 0.0f)
	{
		flOffset *= tanf(DEG2RAD(flFOV * 0.5f)) / tanf(DEG2RAD(75.0f * 0.5f));
	}

	return flOffset;
}

//-----------------------------------------------------------------------------
// Purpose: Cut the model off at the waist when drawing first person legs
//-----------------------------------------------------------------------------
float* C_HL2MP_Player::GetRenderClipPlane(void)
{
	if (!ShouldDrawFirstPersonBody())
		return BaseClass::GetRenderClipPlane();


	int iBone = LookupBone("ValveBiped.Bip01_Spine1");
	if (iBone == -1)
		return BaseClass::GetRenderClipPlane();

	Vector vBonePos;
	QAngle angBone;
	GetBonePosition(iBone, vBonePos, angBone);

	// Use the rendered view, which can differ from EyePosition() while moving
	Vector vEye = MainViewOrigin();
	float flCutDepth = vEye.z - (vBonePos.z + cl_first_person_legs_height.GetFloat());
	if (flCutDepth <= 1.0f)
		return BaseClass::GetRenderClipPlane();

	// Slope the cut so it passes through the eye and the waist (which sits
	// flOffset behind the eye). The opening is then edge-on to the camera.
	float flOffset = GetFirstPersonLegsOffset(this);

	Vector vForward;
	AngleVectors(QAngle(0.0f, MainViewAngles()[YAW], 0.0f), &vForward);

	Vector vNormal = vForward * flCutDepth - Vector(0.0f, 0.0f, 1.0f) * flOffset;
	VectorNormalize(vNormal);

	m_fRenderingClipPlane[0] = vNormal.x;
	m_fRenderingClipPlane[1] = vNormal.y;
	m_fRenderingClipPlane[2] = vNormal.z;
	// Keep the camera slightly in front of the cut so bone lag while moving
	// doesn't let it see into the opening
	m_fRenderingClipPlane[3] = DotProduct(vNormal, vEye) - 2.0f;
	return m_fRenderingClipPlane;
}

//-----------------------------------------------------------------------------
// Purpose: Hide the arms and head and move the body behind the camera
//-----------------------------------------------------------------------------
static void BuildFirstPersonLegsTransformations(C_HL2MP_Player* pPlayer, CStudioHdr* hdr)
{
	const studiohdr_t* pHdr = modelinfo->GetStudiomodel(pPlayer->GetModel());
	if (!pHdr)
		return;

	float flOffset = GetFirstPersonLegsOffset(pPlayer);

	Vector vForward, vRight;
	AngleVectors(QAngle(0.0f, pPlayer->EyeAngles()[YAW], 0.0f), &vForward, &vRight, NULL);

	// Lean the upper body back so it ends up behind the clip plane. Classes that
	// hunch forward would otherwise have their chest and collar in view.
	int iWaist = pPlayer->LookupBone("ValveBiped.Bip01_Spine1");
	int iUpperBody = pPlayer->LookupBone("ValveBiped.Bip01_Spine2");
	if (iWaist != -1 && iUpperBody != -1 && cl_first_person_legs_lean.GetFloat() != 0.0f)
	{
		Vector vPivot;
		MatrixGetTranslation(pPlayer->GetBone(iWaist), vPivot);

		matrix3x4_t matLean;
		MatrixBuildRotationAboutAxis(vRight, cl_first_person_legs_lean.GetFloat(), matLean);

		CUtlVector< const mstudiobone_t* > vecChildBones;
		AppendChildren_R(&vecChildBones, pHdr, iUpperBody);

		CUtlVector< int > vecLeanBones;
		vecLeanBones.AddToTail(iUpperBody);
		FOR_EACH_VEC(vecChildBones, i)
		{
			int iChildBone = pPlayer->LookupBone(vecChildBones[i]->pszName());
			if (iChildBone != -1)
			{
				vecLeanBones.AddToTail(iChildBone);
			}
		}

		FOR_EACH_VEC(vecLeanBones, i)
		{
			matrix3x4_t& transform = pPlayer->GetBoneForWrite(vecLeanBones[i]);

			Vector vPos;
			MatrixGetTranslation(transform, vPos);

			Vector vNewPos;
			VectorRotate(vPos - vPivot, matLean, vNewPos);

			matrix3x4_t matOld = transform;
			ConcatTransforms(matLean, matOld, transform);
			MatrixSetTranslation(vPivot + vNewPos, transform);
		}
	}

	// The waist clip plane takes care of the torso. Collapse the arms and head
	// into the upper chest so hands held low don't poke below the cut.
	int iHideBone = pPlayer->LookupBone("ValveBiped.Bip01_Spine4");
	if (iHideBone != -1)
	{
		Vector vCollapsePos;
		MatrixGetTranslation(pPlayer->GetBone(iHideBone), vCollapsePos);

		CUtlVector< const mstudiobone_t* > vecChildBones;
		AppendChildren_R(&vecChildBones, pHdr, iHideBone);

		FOR_EACH_VEC(vecChildBones, i)
		{
			int iChildBone = pPlayer->LookupBone(vecChildBones[i]->pszName());
			if (iChildBone == -1)
				continue;

			matrix3x4_t& transform = pPlayer->GetBoneForWrite(iChildBone);
			MatrixScaleByZero(transform);
			MatrixSetTranslation(vCollapsePos, transform);
		}
	}

	if (flOffset != 0.0f)
	{
		Vector vShift = vForward * -flOffset;

		for (int i = 0; i < hdr->numbones(); ++i)
		{
			matrix3x4_t& transform = pPlayer->GetBoneForWrite(i);
			Vector vPos;
			MatrixGetTranslation(transform, vPos);
			MatrixSetTranslation(vPos + vShift, transform);
		}
	}
}

void C_HL2MP_Player::BuildTransformations(CStudioHdr* hdr, Vector* pos, Quaternion q[], const matrix3x4_t& cameraTransform, int boneMask, CBoneBitList& boneComputed)
{
	BaseClass::BuildTransformations(hdr, pos, q, cameraTransform, boneMask, boneComputed);

	if (ShouldDrawFirstPersonBody())
	{
		BuildFirstPersonLegsTransformations(this, hdr);
	}
}

void C_HL2MP_Player::NotifyShouldTransmit( ShouldTransmitState_t state )
{
	if ( state == SHOULDTRANSMIT_END )
	{
		if( m_pFlashlightBeam != NULL )
		{
			ReleaseFlashlight();
		}
	}

	BaseClass::NotifyShouldTransmit( state );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_HL2MP_Player::OnPreDataChanged(DataUpdateType_t updateType)
{
	BaseClass::OnPreDataChanged(updateType);

	m_iOldSpawnCounter = m_iSpawnCounter;
}

void C_HL2MP_Player::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );

	if ( type == DATA_UPDATE_CREATED )
	{
		SetNextClientThink( CLIENT_THINK_ALWAYS );
	}

	DrawOverlay();

	if (m_iOldSpawnCounter != m_iSpawnCounter)
	{
		//we respawned. call the respawn function.
		ClientPlayerRespawn();
	}

	UpdateVisibility();
}

void C_HL2MP_Player::PostDataUpdate( DataUpdateType_t updateType )
{
	if ( m_iSpawnInterpCounter != m_iSpawnInterpCounterCache )
	{
		MoveToLastReceivedPosition( true );
		ResetLatched();
		m_iSpawnInterpCounterCache = m_iSpawnInterpCounter;
	}

	BaseClass::PostDataUpdate( updateType );
}

void C_HL2MP_Player::RecvProxy_CycleLatch(const CRecvProxyData* pData, void* pStruct, void* pOut)
{
	C_HL2MP_Player* pPlayer = static_cast<C_HL2MP_Player*>(pStruct);

	float flServerCycle = (float)pData->m_Value.m_Int / 16.0f;
	float flCurCycle = pPlayer->GetCycle();
	// The cycle is way out of sync.
	if (fabs(flCurCycle - flServerCycle) > CYCLELATCH_TOLERANCE)
	{
		pPlayer->SetServerIntendedCycle(flServerCycle);
	}
}

void C_HL2MP_Player::ReleaseFlashlight( void )
{
	if( m_pFlashlightBeam )
	{
		m_pFlashlightBeam->flags = 0;
		m_pFlashlightBeam->die = gpGlobals->curtime - 1;

		m_pFlashlightBeam = NULL;
	}
}

float C_HL2MP_Player::GetFOV( void )
{
	//Find our FOV with offset zoom value
	float flFOVOffset = C_BasePlayer::GetFOV() + GetZoom();

	// Clamp FOV in MP
	int min_fov = GetMinFOV();
	
	// Don't let it go too low
	flFOVOffset = MAX( min_fov, flFOVOffset );

	return flFOVOffset;
}

//=========================================================
// Autoaim
// set crosshair position to point to enemey
//=========================================================
Vector C_HL2MP_Player::GetAutoaimVector( float flDelta )
{
	// Never autoaim a predicted weapon (for now)
	Vector	forward;
	AngleVectors( EyeAngles() + m_Local.m_vecPunchAngle, &forward );
	return	forward;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void C_HL2MP_Player::StartWalking( void )
{
	SetMaxSpeed( HL2_WALK_SPEED );
	m_fIsWalking = true;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void C_HL2MP_Player::StopWalking( void )
{
	SetMaxSpeed( HL2_NORM_SPEED );
	m_fIsWalking = false;
}

void C_HL2MP_Player::ItemPreFrame( void )
{
	if ( GetFlags() & FL_FROZEN )
		 return;

	// Disallow shooting while zooming
	if ( m_nButtons & IN_ZOOM )
	{
		//FIXME: Held weapons like the grenade get sad when this happens
		m_nButtons &= ~(IN_ATTACK|IN_ATTACK2);
	}

	BaseClass::ItemPreFrame();

}
	
void C_HL2MP_Player::ItemPostFrame( void )
{
	if ( GetFlags() & FL_FROZEN )
		 return;

	BaseClass::ItemPostFrame();
}

C_BaseAnimating *C_HL2MP_Player::BecomeRagdollOnClient()
{
	// Let the C_CSRagdoll entity do this.
	// m_builtRagdoll = true;
	return NULL;
}

void C_HL2MP_Player::CalcView( Vector &eyeOrigin, QAngle &eyeAngles, float &zNear, float &zFar, float &fov )
{
	bool bCanUseSPDeathCam = (cl_freeman_hl2deathcamera.GetBool() && 
							(IsFreeman()));

	if ( m_lifeState != LIFE_ALIVE && !IsObserver() && !bCanUseSPDeathCam)
	{
		Vector origin = EyePosition();			

		IRagdoll *pRagdoll = GetRepresentativeRagdoll();

		if ( pRagdoll )
		{
			origin = pRagdoll->GetRagdollOrigin();
			origin.z += VEC_DEAD_VIEWHEIGHT_SCALED( this ).z; // look over ragdoll, not through
		}

		BaseClass::CalcView( eyeOrigin, eyeAngles, zNear, zFar, fov );

		eyeOrigin = origin;
		
		Vector vForward; 
		AngleVectors( eyeAngles, &vForward );

		VectorNormalize( vForward );
		VectorMA( origin, -CHASE_CAM_DISTANCE_MAX, vForward, eyeOrigin );

		Vector WALL_MIN( -WALL_OFFSET, -WALL_OFFSET, -WALL_OFFSET );
		Vector WALL_MAX( WALL_OFFSET, WALL_OFFSET, WALL_OFFSET );

		trace_t trace; // clip against world
		C_BaseEntity::PushEnableAbsRecomputations( false ); // HACK don't recompute positions while doing RayTrace
		UTIL_TraceHull( origin, eyeOrigin, WALL_MIN, WALL_MAX, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &trace );
		C_BaseEntity::PopEnableAbsRecomputations();

		if (trace.fraction < 1.0)
		{
			eyeOrigin = trace.endpos;
		}
		
		return;
	}

	BaseClass::CalcView( eyeOrigin, eyeAngles, zNear, zFar, fov );
}

IRagdoll* C_HL2MP_Player::GetRepresentativeRagdoll() const
{
	if ( m_hRagdoll.Get() )
	{
		C_HL2MPRagdoll *pRagdoll = (C_HL2MPRagdoll*)m_hRagdoll.Get();

		return pRagdoll->GetIRagdoll();
	}
	else
	{
		return NULL;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_HL2MP_Player::DispatchTraceAttack(const CTakeDamageInfo& info, const Vector& vecDir, trace_t* ptr, CDmgAccumulator* pAccumulator)
{
	if (info.GetAttacker())
	{
		if (!friendlyfire.GetInt() && HL2MPRules()->PlayerRelationship(this, info.GetAttacker()) == GR_TEAMMATE)
			return;
	}

	BaseClass::DispatchTraceAttack(info, vecDir, ptr, pAccumulator);
}

//HL2MPRAGDOLL


IMPLEMENT_CLIENTCLASS_DT_NOBASE( C_HL2MPRagdoll, DT_HL2MPRagdoll, CHL2MPRagdoll )
	RecvPropVector( RECVINFO(m_vecRagdollOrigin) ),
	RecvPropEHandle( RECVINFO( m_hPlayer ) ),
	RecvPropInt( RECVINFO( m_nModelIndex ) ),
	RecvPropInt( RECVINFO(m_nForceBone) ),
	RecvPropVector( RECVINFO(m_vecForce) ),
	RecvPropVector( RECVINFO( m_vecRagdollVelocity ) )
END_RECV_TABLE()



C_HL2MPRagdoll::C_HL2MPRagdoll()
{

}

C_HL2MPRagdoll::~C_HL2MPRagdoll()
{
	PhysCleanupFrictionSounds( this );

	if ( m_hPlayer )
	{
		m_hPlayer->CreateModelInstance();
	}
}

void C_HL2MPRagdoll::Interp_Copy( C_BaseAnimatingOverlay *pSourceEntity )
{
	if ( !pSourceEntity )
		return;
	
	VarMapping_t *pSrc = pSourceEntity->GetVarMapping();
	VarMapping_t *pDest = GetVarMapping();
    	
	// Find all the VarMapEntry_t's that represent the same variable.
	for ( int i = 0; i < pDest->m_Entries.Count(); i++ )
	{
		VarMapEntry_t *pDestEntry = &pDest->m_Entries[i];
		const char *pszName = pDestEntry->watcher->GetDebugName();
		for ( int j=0; j < pSrc->m_Entries.Count(); j++ )
		{
			VarMapEntry_t *pSrcEntry = &pSrc->m_Entries[j];
			if ( !Q_strcmp( pSrcEntry->watcher->GetDebugName(), pszName ) )
			{
				pDestEntry->watcher->Copy( pSrcEntry->watcher );
				break;
			}
		}
	}
}

void C_HL2MPRagdoll::ImpactTrace( trace_t *pTrace, int iDamageType, const char *pCustomImpactName )
{
	IPhysicsObject *pPhysicsObject = VPhysicsGetObject();

	if( !pPhysicsObject )
		return;

	Vector dir = pTrace->endpos - pTrace->startpos;

	if ( iDamageType == DMG_BLAST )
	{
		dir *= 4000;  // adjust impact strenght
				
		// apply force at object mass center
		pPhysicsObject->ApplyForceCenter( dir );
	}
	else
	{
		Vector hitpos;  
	
		VectorMA( pTrace->startpos, pTrace->fraction, dir, hitpos );
		VectorNormalize( dir );

		dir *= 4000;  // adjust impact strenght

		// apply force where we hit it
		pPhysicsObject->ApplyForceOffset( dir, hitpos );	

		// Blood spray!
//		FX_CS_BloodSpray( hitpos, dir, 10 );
		
		if (cl_ragdollblood.GetBool() && (g_Language.GetInt() != LANGUAGE_GERMAN) && (BloodColor() != DONT_BLEED))
		{
			// color definition is hacky

			float intensity = 0.0f;

			if (cl_ragdollblood_intensity.GetInt() == 0)
			{
				intensity = 5.0f;
			}
			else if (cl_ragdollblood_intensity.GetInt() == 1)
			{
				intensity = 15.0f;
			}
			else if (cl_ragdollblood_intensity.GetInt() == 2)
			{
				intensity = 25.0f;
			}

			SpawnBlood(hitpos, dir, BloodColor(), intensity);// a little surface blood.
			TraceBleed(intensity, dir, pTrace, iDamageType);
		}
	}

	m_pRagdoll->ResetRagdollSleepAfterTime();
}


void C_HL2MPRagdoll::CreateHL2MPRagdoll( void )
{
	// First, initialize all our data. If we have the player's entity on our client,
	// then we can make ourselves start out exactly where the player is.
	C_HL2MP_Player *pPlayer = dynamic_cast< C_HL2MP_Player* >( m_hPlayer.Get() );
	
	if ( pPlayer && !pPlayer->IsDormant() )
	{
		// move my current model instance to the ragdoll's so decals are preserved.
		pPlayer->SnatchModelInstance( this );

		VarMapping_t *varMap = GetVarMapping();

		// Copy all the interpolated vars from the player entity.
		// The entity uses the interpolated history to get bone velocity.
		bool bRemotePlayer = (pPlayer != C_BasePlayer::GetLocalPlayer());			
		if ( bRemotePlayer )
		{
			Interp_Copy( pPlayer );
			
			Vector closestDist = ( ( ( pPlayer->GetRenderOrigin() - m_vecRagdollOrigin ).Length() <= 0 ) ? pPlayer->GetRenderOrigin() : m_vecRagdollOrigin );

			SetNetworkOrigin( closestDist );
			SetAbsOrigin( closestDist );

			SetAbsAngles( pPlayer->GetRenderAngles() );
			GetRotationInterpolator().Reset();

			m_flAnimTime = pPlayer->m_flAnimTime;
			SetSequence( pPlayer->GetSequence() );
			m_flPlaybackRate = pPlayer->GetPlaybackRate();
		}
		else
		{
			// This is the local player, so set them in a default
			// pose and slam their velocity, angles and origin
			SetAbsOrigin( /* m_vecRagdollOrigin : */ pPlayer->GetRenderOrigin() );
			
			SetAbsAngles( pPlayer->GetRenderAngles() );

			SetAbsVelocity( m_vecRagdollVelocity );

			int iSeq = pPlayer->GetSequence();
			if ( iSeq == -1 )
			{
				Assert( false );	// missing walk_lower?
				iSeq = 0;
			}
			
			SetSequence( iSeq );	// walk_lower, basic pose
			SetCycle( 0.0 );

			Interp_Reset( varMap );
		}		
	}
	else
	{
		// overwrite network origin so later interpolation will
		// use this position
		SetNetworkOrigin( m_vecRagdollOrigin );

		SetAbsOrigin( m_vecRagdollOrigin );
		SetAbsVelocity( m_vecRagdollVelocity );

		Interp_Reset( GetVarMapping() );
		
	}

	SetModelIndex( m_nModelIndex );

	// Make us a ragdoll..
	m_nRenderFX = kRenderFxRagdoll;

	matrix3x4_t boneDelta0[MAXSTUDIOBONES];
	matrix3x4_t boneDelta1[MAXSTUDIOBONES];
	matrix3x4_t currentBones[MAXSTUDIOBONES];
	const float boneDt = 0.05f;

	if ( pPlayer && !pPlayer->IsDormant() )
	{
		pPlayer->GetRagdollInitBoneArrays( boneDelta0, boneDelta1, currentBones, boneDt );
	}
	else
	{
		GetRagdollInitBoneArrays( boneDelta0, boneDelta1, currentBones, boneDt );
	}

	InitAsClientRagdoll( boneDelta0, boneDelta1, currentBones, boneDt );
}


void C_HL2MPRagdoll::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );

	if ( type == DATA_UPDATE_CREATED )
	{
		CreateHL2MPRagdoll();
	}
}

IRagdoll* C_HL2MPRagdoll::GetIRagdoll() const
{
	return m_pRagdoll;
}

void C_HL2MPRagdoll::UpdateOnRemove( void )
{
	VPhysicsSetObject( NULL );

	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
// Purpose: clear out any face/eye values stored in the material system
//-----------------------------------------------------------------------------
void C_HL2MPRagdoll::SetupWeights( const matrix3x4_t *pBoneToWorld, int nFlexWeightCount, float *pFlexWeights, float *pFlexDelayedWeights )
{
	BaseClass::SetupWeights( pBoneToWorld, nFlexWeightCount, pFlexWeights, pFlexDelayedWeights );

	static float destweight[128];
	static bool bIsInited = false;

	CStudioHdr *hdr = GetModelPtr();
	if ( !hdr )
		return;

	int nFlexDescCount = hdr->numflexdesc();
	if ( nFlexDescCount )
	{
		Assert( !pFlexDelayedWeights );
		memset( pFlexWeights, 0, nFlexWeightCount * sizeof(float) );
	}

	if ( m_iEyeAttachment > 0 )
	{
		matrix3x4_t attToWorld;
		if (GetAttachment( m_iEyeAttachment, attToWorld ))
		{
			Vector local, tmp;
			local.Init( 1000.0f, 0.0f, 0.0f );
			VectorTransform( local, attToWorld, tmp );
			modelrender->SetViewTarget( GetModelPtr(), GetBody(), tmp );
		}
	}
}

void C_HL2MP_Player::UpdateClientSideAnimation()
{
	m_PlayerAnimState->Update(EyeAngles()[YAW], EyeAngles()[PITCH]);

	BaseClass::UpdateClientSideAnimation();
}

// -------------------------------------------------------------------------------- //
// Player animation event. Sent to the client when a player fires, jumps, reloads, etc..
// -------------------------------------------------------------------------------- //

class C_TEPlayerAnimEvent : public C_BaseTempEntity
{
public:
	DECLARE_CLASS(C_TEPlayerAnimEvent, C_BaseTempEntity);
	DECLARE_CLIENTCLASS();

	virtual void PostDataUpdate(DataUpdateType_t updateType)
	{
		// Create the effect.
		C_HL2MP_Player* pPlayer = dynamic_cast<C_HL2MP_Player*>(m_hPlayer.Get());
		if (pPlayer && !pPlayer->IsDormant())
		{
			pPlayer->DoAnimationEvent((PlayerAnimEvent_t)m_iEvent.Get(), m_nData);
		}
	}

public:
	CNetworkHandle(CBasePlayer, m_hPlayer);
	CNetworkVar(int, m_iEvent);
	CNetworkVar(int, m_nData);
};

IMPLEMENT_CLIENTCLASS_EVENT(C_TEPlayerAnimEvent, DT_TEPlayerAnimEvent, CTEPlayerAnimEvent);

BEGIN_RECV_TABLE_NOBASE(C_TEPlayerAnimEvent, DT_TEPlayerAnimEvent)
RecvPropEHandle(RECVINFO(m_hPlayer)),
RecvPropInt(RECVINFO(m_iEvent)),
RecvPropInt(RECVINFO(m_nData))
END_RECV_TABLE()

void C_HL2MP_Player::DoAnimationEvent(PlayerAnimEvent_t event, int nData)
{
	if (IsLocalPlayer())
	{
		if ((prediction->InPrediction() && !prediction->IsFirstTimePredicted()))
			return;
	}

	MDLCACHE_CRITICAL_SECTION();
	m_PlayerAnimState->DoAnimationEvent(event, nData);
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_HL2MP_Player::CalculateIKLocks(float currentTime)
{
	if (!m_pIk)
		return;

	int targetCount = m_pIk->m_target.Count();
	if (targetCount == 0)
		return;

	// In TF, we might be attaching a player's view to a walking model that's using IK. If we are, it can
	// get in here during the view setup code, and it's not normally supposed to be able to access the spatial
	// partition that early in the rendering loop. So we allow access right here for that special case.
	SpatialPartitionListMask_t curSuppressed = partition->GetSuppressedLists();
	partition->SuppressLists(PARTITION_ALL_CLIENT_EDICTS, false);
	CBaseEntity::PushEnableAbsRecomputations(false);

	for (int i = 0; i < targetCount; i++)
	{
		trace_t trace;
		CIKTarget* pTarget = &m_pIk->m_target[i];

		if (!pTarget->IsActive())
			continue;

		switch (pTarget->type)
		{
		case IK_GROUND:
		{
			pTarget->SetPos(Vector(pTarget->est.pos.x, pTarget->est.pos.y, GetRenderOrigin().z));
			pTarget->SetAngles(GetRenderAngles());
		}
		break;

		case IK_ATTACHMENT:
		{
			C_BaseEntity* pEntity = NULL;
			float flDist = pTarget->est.radius;

			// FIXME: make entity finding sticky!
			// FIXME: what should the radius check be?
			for (CEntitySphereQuery sphere(pTarget->est.pos, 64); (pEntity = sphere.GetCurrentEntity()) != NULL; sphere.NextEntity())
			{
				C_BaseAnimating* pAnim = pEntity->GetBaseAnimating();
				if (!pAnim)
					continue;

				int iAttachment = pAnim->LookupAttachment(pTarget->offset.pAttachmentName);
				if (iAttachment <= 0)
					continue;

				Vector origin;
				QAngle angles;
				pAnim->GetAttachment(iAttachment, origin, angles);

				// debugoverlay->AddBoxOverlay( origin, Vector( -1, -1, -1 ), Vector( 1, 1, 1 ), QAngle( 0, 0, 0 ), 255, 0, 0, 0, 0 );

				float d = (pTarget->est.pos - origin).Length();

				if (d >= flDist)
					continue;

				flDist = d;
				pTarget->SetPos(origin);
				pTarget->SetAngles(angles);
				// debugoverlay->AddBoxOverlay( pTarget->est.pos, Vector( -pTarget->est.radius, -pTarget->est.radius, -pTarget->est.radius ), Vector( pTarget->est.radius, pTarget->est.radius, pTarget->est.radius), QAngle( 0, 0, 0 ), 0, 255, 0, 0, 0 );
			}

			if (flDist >= pTarget->est.radius)
			{
				// debugoverlay->AddBoxOverlay( pTarget->est.pos, Vector( -pTarget->est.radius, -pTarget->est.radius, -pTarget->est.radius ), Vector( pTarget->est.radius, pTarget->est.radius, pTarget->est.radius), QAngle( 0, 0, 0 ), 0, 0, 255, 0, 0 );
				// no solution, disable ik rule
				pTarget->IKFailed();
			}
		}
		break;
		}
	}

	CBaseEntity::PopEnableAbsRecomputations();
	partition->SuppressLists(curSuppressed, true);
}