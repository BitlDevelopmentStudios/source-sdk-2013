//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//
//=============================================================================//
#include "cbase.h"
#include "physdll_alt.h"
#include "filesystem.h"
#include "tier0/icommandline.h"

static CSysModule *pPhysicsModule = NULL;
CreateInterfaceFn GetAltPhysicsFactory( CreateInterfaceFn orgPhysicsFactory )
{
	CreateInterfaceFn physLibFactory = orgPhysicsFactory;

	if (CommandLine()->CheckParm("-altvphysics"))
	{
#ifdef GAME_DLL
		const char* pPrefix = "[SERVER]";
#elif CLIENT_DLL
		const char* pPrefix = "[CLIENT]";
#else
		const char* pPrefix = "";
#endif

		//create our own factory with the vphysics included with the mod.
		pPhysicsModule = g_pFullFileSystem->LoadModule("vphysics_alt", "GAMEBIN", false);
		if (!pPhysicsModule)
		{
			Warning("%s Cannot find vphysics_alt. Loaded original vphysics.\n", pPrefix);
			return orgPhysicsFactory;
		}
		else
		{
			Msg("%s Successfully loaded alternate vphysics module.\n", pPrefix);
			physLibFactory = Sys_GetFactory(pPhysicsModule);

			if ((physics = (IPhysics*)physLibFactory(VPHYSICS_INTERFACE_VERSION, NULL)) == NULL)
			{
				Warning("%s Cannot load VPHYSICS_INTERFACE from vphysics_alt. Loaded original vphysics.\n", pPrefix);
				return orgPhysicsFactory;
			}
			else
			{
				Msg("%s Loaded VPHYSICS_INTERFACE from vphysics_alt.\n", pPrefix);
			}

			if ((physprops = (IPhysicsSurfaceProps*)physLibFactory(VPHYSICS_SURFACEPROPS_INTERFACE_VERSION, NULL)) == NULL)
			{
				Warning("%s Cannot load VPHYSICS_SURFACEPROPS_INTERFACE from vphysics_alt. Loaded original vphysics.\n", pPrefix);
				return orgPhysicsFactory;
			}
			else
			{
				Msg("%s Loaded VPHYSICS_SURFACEPROPS_INTERFACE from vphysics_alt.\n", pPrefix);
			}

			if ((physcollision = (IPhysicsCollision*)physLibFactory(VPHYSICS_COLLISION_INTERFACE_VERSION, NULL)) == NULL)
			{
				Warning("%s Cannot load VPHYSICS_COLLISION_INTERFACE from vphysics_alt.dll. Loaded original vphysics.\n", pPrefix);
				return orgPhysicsFactory;
			}
			else
			{
				Msg("%s Loaded VPHYSICS_COLLISION_INTERFACE from vphysics_alt.\n", pPrefix);
			}

			Msg("%s Successfully loaded alternate vphysics interfaces.\n", pPrefix);
		}
	}

	return physLibFactory;
}

