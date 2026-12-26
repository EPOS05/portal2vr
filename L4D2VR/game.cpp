#include "game.h"
#include <Windows.h>
#include <iostream>
#include "mod_log.h"
#include "sdk.h"
#include "vr.h"
#include "hooks.h"
#include "offsets.h"
#include "sigscanner.h"

Game::Game()
{
    while (!(m_BaseClient = (uintptr_t)GetModuleHandle("client.dll")))
        Sleep(50);
    while (!(m_BaseEngine = (uintptr_t)GetModuleHandle("engine.dll")))
        Sleep(50);
    while (!(m_BaseMaterialSystem = (uintptr_t)GetModuleHandle("materialsystem.dll")))
        Sleep(50);
    while (!(m_BaseServer = (uintptr_t)GetModuleHandle("server.dll")))
        Sleep(50);
    while (!(m_BaseVgui2 = (uintptr_t)GetModuleHandle("vgui2.dll")))
        Sleep(50);

    m_ClientEntityList = (IClientEntityList *)GetInterface("client.dll", "VClientEntityList003");
    m_EngineTrace = (IEngineTrace *)GetInterface("engine.dll", "EngineTraceClient004");
    m_EngineTraceServer = (IEngineTrace *)GetInterface("engine.dll", "EngineTraceServer004");
    m_EngineClient = (IEngineClient *)GetInterface("engine.dll", "VEngineClient015");
    m_MaterialSystem = (IMaterialSystem *)GetInterface("MaterialSystem.dll", "VMaterialSystem080");
    m_ClientViewRender = (IViewRender *)GetInterface("client.dll", "VEngineRenderView013");
    m_EngineViewRender = (IViewRender *)GetInterface("engine.dll", "VEngineRenderView013");
    m_ModelInfo = (IModelInfo *)GetInterface("engine.dll", "VModelInfoClient004");
    m_ModelRender = (IModelRender *)GetInterface("engine.dll", "VEngineModel016");
    m_VguiInput = (IInput *)GetInterface("vgui2.dll", "VGUI_InputInternal001");
    m_VguiSurface = (ISurface *)GetInterface("vguimatsurface.dll", "VGUI_Surface031");

    m_Offsets = new Offsets();
    if (Offset::anyMissing)
    {
        // A game update moved something the mod needs. Leave the game untouched: it plays flat instead of crashing.
        errorMsg("This Portal 2 version is not supported yet, so VR is off.\nSee p2vr_mod.log in the Portal 2 folder.");
        return;
    }

    m_ClientMode = **(IClientMode***)(m_Offsets->g_pClientMode.address);

    m_VR = new VR(this);
    m_Hooks = new Hooks(this);

    m_Initialized = true;
}

void *Game::GetInterface(const char *dllname, const char *interfacename)
{
    tCreateInterface CreateInterface = (tCreateInterface)GetProcAddress(GetModuleHandle(dllname), "CreateInterface");

    int returnCode = 0;
    void *createdInterface = CreateInterface(interfacename, &returnCode);

    return createdInterface;
}

// The console variable itself (the parent, where its value is kept), or null.
static uint8_t *findConVar(Game *game, const char *name)
{
    static void *cvars = game->GetInterface("vstdlib.dll", "VEngineCvar007");
    if (!cvars)
        return nullptr;

    // ICvar::FindVar, at the place in its list the game's own code calls it from
    typedef uint8_t *(__thiscall *tFindVar)(void *, const char *);
    uint8_t *var = ((tFindVar)(*(void ***)cvars)[16])(cvars, name);
    if (!var)
        return nullptr;

    uint8_t *parent = *(uint8_t **)(var + 0x1C);     // ConVar::m_pParent
    return parent ? parent : var;
}

float Game::ConVarValue(const char *name, float fallback)
{
    uint8_t *var = findConVar(this, name);
    return var ? *(float *)(var + 0x2C) : fallback;        // ConVar::m_fValue
}

void Game::SetConVar(const char *name, int value)
{
    if (uint8_t *var = findConVar(this, name))
    {
        *(float *)(var + 0x2C) = (float)value;
        *(int *)(var + 0x30) = value;                      // ConVar::m_nValue
    }
}

void Game::errorMsg(const char *msg)
{
    modLog("mod", std::string("error: ") + msg);
    MessageBox(0, msg, "L4D2VR", MB_ICONERROR | MB_OK);
}

CBaseEntity *Game::GetClientEntity(int entityIndex)
{
    return (CBaseEntity *)(m_ClientEntityList->GetClientEntity(entityIndex));
}

char *Game::getNetworkName(uintptr_t *entity)
{
    uintptr_t *IClientNetworkableVtable = (uintptr_t *)*(entity + 0x8);
    uintptr_t *GetClientClassPtr = (uintptr_t *)*(IClientNetworkableVtable + 0x8);
    uintptr_t *ClientClassPtr = (uintptr_t *)*(GetClientClassPtr + 0x1);
    char *m_pNetworkName = (char *)*(ClientClassPtr + 0x8);
    return m_pNetworkName;
}

void Game::ClientCmd(const char *szCmdString)
{
    m_EngineClient->ClientCmd(szCmdString);
}

void Game::ClientCmd_Unrestricted(const char *szCmdString)
{
    m_EngineClient->ClientCmd_Unrestricted(szCmdString);
}


