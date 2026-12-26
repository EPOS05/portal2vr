#include <set>
#include "hooks.h"
#include "menu/settings_panel.h"
#include "mod_log.h"
#include "game.h"
#include "texture.h"
#include "sdk.h"
#include "sdk_server.h"
#include "vr.h"
#include "offsets.h"
#include "sigscanner.h"
#include <iostream>
#include <algorithm>
#include <cstring>
#include <vector>

QAngle TransformAnglesToWorldSpace(const QAngle &angles, const matrix3x4_t &parentMatrix);	// vr.cpp
void ConcatTransforms(const matrix3x4_t &in1, const matrix3x4_t &in2, matrix3x4_t &out);	// vr.cpp

Hooks::Hooks(Game *game)
{
	if (MH_Initialize() != MH_OK)
	{
		Game::errorMsg("Failed to init MinHook");
	}

	m_Game = game;
	m_VR = m_Game->m_VR;

	m_PushHUDStep = -999;
	m_PushedHud = true;

	initSourceHooks();
	initViewModelHooks();

	//hkGetRenderTarget.enableHook();
	hkCalcViewModelView.enableHook();

	hkProcessUsercmds.enableHook();
	hkReadUsercmd.enableHook();

	//hkWriteUsercmdDeltaToBuffer.enableHook();
	hkWriteUsercmd.enableHook();

	hkCreateMove.enableHook();
	hkEyePosition.enableHook();
	hkRenderView.enableHook();


	hkWeapon_ShootPosition.enableHook();
	hkTraceFirePortal.enableHook();
	hkCWeaponPortalgun_FirePortal.enableHook();

	hkDrawSelf.enableHook();
	hkPlayerPortalled.enableHook();

	//hkComputeError.enableHook();
	hkUpdateObject.enableHook();
	hkUpdateObjectVM.enableHook();
	//hkRotateObject.enableHook();
	hkEyeAngles.enableHook();

	hkGetDefaultFOV.enableHook();
	hkGetFOV.enableHook();
	hkGetViewModelFOV.enableHook();

	hkSetDrawOnlyForSplitScreenUser.enableHook();
	//kClientThink.enableHook();
	hkCHudCrosshair_ShouldDraw.enableHook();
	if (hkLocatorDrawKeyName.pTarget)
		hkLocatorDrawKeyName.enableHook();
	if (hkLocatorKeyIcon.pTarget)
		hkLocatorKeyIcon.enableHook();
	if (hkQuickInfo_ShouldDraw.pTarget)
		hkQuickInfo_ShouldDraw.enableHook();
	hkVgui_Paint.enableHook();

	if (m_Game->m_Offsets->RumbleEffect.address)
	{
		hkRumbleEffect.createHook((LPVOID)m_Game->m_Offsets->RumbleEffect.address, &dRumbleEffect);
		hkRumbleEffect.enableHook();
	}
}

Hooks::~Hooks()
{
	if (MH_Uninitialize() != MH_OK)
	{
		Game::errorMsg("Failed to uninitialize MinHook");
	}
}


int Hooks::initSourceHooks()
{
	/*LPVOID pGetRenderTargetVFunc = (LPVOID)(m_Game->m_Offsets->GetRenderTarget.address);
	hkGetRenderTarget.createHook(pGetRenderTargetVFunc, &dGetRenderTarget);*/

	LPVOID pRenderViewVFunc = (LPVOID)(m_Game->m_Offsets->RenderView.address);
	hkRenderView.createHook(pRenderViewVFunc, &dRenderView);

	LPVOID calcViewModelViewAddr = (LPVOID)(m_Game->m_Offsets->CalcViewModelView.address);
	hkCalcViewModelView.createHook(calcViewModelViewAddr, &dCalcViewModelView);

	LPVOID ProcessUsercmdsAddr = (LPVOID)(m_Game->m_Offsets->ProcessUsercmds.address);
	hkProcessUsercmds.createHook(ProcessUsercmdsAddr, &dProcessUsercmds);

	LPVOID ReadUserCmdAddr = (LPVOID)(m_Game->m_Offsets->ReadUserCmd.address);
	hkReadUsercmd.createHook(ReadUserCmdAddr, &dReadUsercmd);

	/*LPVOID WriteUsercmdDeltaToBufferAddr = (LPVOID)(m_Game->m_Offsets->WriteUsercmdDeltaToBuffer.address);
	hkWriteUsercmdDeltaToBuffer.createHook(WriteUsercmdDeltaToBufferAddr, &dWriteUsercmdDeltaToBuffer);*/

	LPVOID WriteUsercmdAddr = (LPVOID)(m_Game->m_Offsets->WriteUsercmd.address);
	hkWriteUsercmd.createHook(WriteUsercmdAddr, &dWriteUsercmd);

	/*LPVOID AdjustEngineViewportAddr = (LPVOID)(m_Game->m_Offsets->AdjustEngineViewport.address);
	hkAdjustEngineViewport.createHook(AdjustEngineViewportAddr, &dAdjustEngineViewport);

	LPVOID ViewportAddr = (LPVOID)(m_Game->m_Offsets->Viewport.address);
	hkViewport.createHook(ViewportAddr, &dViewport);

	LPVOID GetViewportAddr = (LPVOID)(m_Game->m_Offsets->GetViewport.address);
	hkGetViewport.createHook(GetViewportAddr, &dGetViewport);*/

	LPVOID EyePositionAddr = (LPVOID)(m_Game->m_Offsets->EyePosition.address);
	hkEyePosition.createHook(EyePositionAddr, &dEyePosition);

	/*LPVOID DrawModelExecuteAddr = (LPVOID)(m_Game->m_Offsets->DrawModelExecute.address);
	hkDrawModelExecute.createHook(DrawModelExecuteAddr, &dDrawModelExecute);*/

	LPVOID PushRenderTargetAddr = (LPVOID)(m_Game->m_Offsets->PushRenderTargetAndViewport.address);
	hkPushRenderTargetAndViewport.createHook(PushRenderTargetAddr, &dPushRenderTargetAndViewport);

	LPVOID PopRenderTargetAddr = (LPVOID)(m_Game->m_Offsets->PopRenderTargetAndViewport.address);
	hkPopRenderTargetAndViewport.createHook(PopRenderTargetAddr, &dPopRenderTargetAndViewport);

	LPVOID VGui_PaintAddr = (LPVOID)(m_Game->m_Offsets->VGui_Paint.address);
	hkVgui_Paint.createHook(VGui_PaintAddr, &dVGui_Paint);

	/*LPVOID IsSplitScreenAddr = (LPVOID)(m_Game->m_Offsets->IsSplitScreen.address);
	hkIsSplitScreen.createHook(IsSplitScreenAddr, &dIsSplitScreen);*/

	LPVOID PrePushRenderTargetAddr = (LPVOID)(m_Game->m_Offsets->PrePushRenderTarget.address);
	hkPrePushRenderTarget.createHook(PrePushRenderTargetAddr, &dPrePushRenderTarget);

	/*LPVOID GetFullScreenTextureAddr = (LPVOID)(m_Game->m_Offsets->GetFullScreenTexture.address);
	hkGetFullScreenTexture.createHook(GetFullScreenTextureAddr, &dGetFullScreenTexture);*/

	LPVOID Weapon_ShootPositionAddr = (LPVOID)(m_Game->m_Offsets->Weapon_ShootPosition.address);
	hkWeapon_ShootPosition.createHook(Weapon_ShootPositionAddr, &dWeapon_ShootPosition);
	
	LPVOID TraceFirePortalAddr = (LPVOID)(m_Game->m_Offsets->TraceFirePortalServer.address);
	hkTraceFirePortal.createHook(TraceFirePortalAddr, &dTraceFirePortal);

	hkCWeaponPortalgun_FirePortal.createHook((LPVOID)m_Game->m_Offsets->CWeaponPortalgun_FirePortal.address, &dCWeaponPortalgun_FirePortal);

	LPVOID DrawSelfAddr = (LPVOID)(m_Game->m_Offsets->DrawSelf.address);
	hkDrawSelf.createHook(DrawSelfAddr, &dDrawSelf);
	
	LPVOID ClipTransformAddr = (LPVOID)(m_Game->m_Offsets->ClipTransform.address);
	hkClipTransform.createHook(ClipTransformAddr, &dClipTransform);

	// Portalling
	LPVOID PlayerPortalledAddr = (LPVOID)(m_Game->m_Offsets->PlayerPortalled.address);
	hkPlayerPortalled.createHook(PlayerPortalledAddr, &dPlayerPortalled);

	UTIL_Portal_FirstAlongRay = (tUTIL_Portal_FirstAlongRay)m_Game->m_Offsets->UTIL_Portal_FirstAlongRay.address;
	UTIL_IntersectRayWithPortal = (tUTIL_IntersectRayWithPortal)m_Game->m_Offsets->UTIL_IntersectRayWithPortal.address;
	UTIL_Portal_AngleTransform = (tUTIL_Portal_AngleTransform)m_Game->m_Offsets->UTIL_Portal_AngleTransform.address;

	LPVOID CreateMoveAddr = (LPVOID)(m_Game->m_Offsets->CreateMove.address);
	hkCreateMove.createHook(CreateMoveAddr, &dCreateMove);

	// Grababbles
	hkComputeError.createHook((LPVOID)(m_Game->m_Offsets->ComputeError.address), &dComputeError);
	hkUpdateObject.createHook((LPVOID)(m_Game->m_Offsets->UpdateObject.address), &dUpdateObject);
	hkUpdateObjectVM.createHook((LPVOID)(m_Game->m_Offsets->UpdateObjectVM.address), &dUpdateObjectVM);
	hkRotateObject.createHook((LPVOID)(m_Game->m_Offsets->RotateObject.address), &dRotateObject);
	if (m_Game->m_Offsets->CarryAngles.address)
	{
		hkCarryAngles.createHook((LPVOID)m_Game->m_Offsets->CarryAngles.address, &dCarryAngles);
		hkCarryAngles.enableHook();
	}
	if (m_Game->m_Offsets->SetCarryTarget.address)
	{
		hkSetCarryTarget.createHook((LPVOID)m_Game->m_Offsets->SetCarryTarget.address, &dSetCarryTarget);
		hkSetCarryTarget.enableHook();
	}
	if (m_Game->m_Offsets->PreferredCarryAngles.address)
	{
		hkPreferredCarryAngles.createHook((LPVOID)m_Game->m_Offsets->PreferredCarryAngles.address, &dPreferredCarryAngles);
		hkPreferredCarryAngles.enableHook();
	}
	hkEyeAngles.createHook((LPVOID)(m_Game->m_Offsets->EyeAngles.address), &dEyeAngles);

	// Portal Gun VFX
	hkGetDefaultFOV.createHook((LPVOID)(m_Game->m_Offsets->GetDefaultFOV.address), &dGetDefaultFOV);
	hkGetFOV.createHook((LPVOID)(m_Game->m_Offsets->GetFOV.address), &dGetFOV);
	hkGetViewModelFOV.createHook((LPVOID)(m_Game->m_Offsets->GetViewModelFOV.address), &dGetViewModelFOV);
	
	// Laser Pointer
	GetPortalPlayer = (tGetPortalPlayer)m_Game->m_Offsets->GetPortalPlayer.address;
	CreatePingPointer = (tCreatePingPointer)m_Game->m_Offsets->CreatePingPointer.address;
	hkSetDrawOnlyForSplitScreenUser.createHook((LPVOID)m_Game->m_Offsets->SetDrawOnlyForSplitScreenUser.address, &dSetDrawOnlyForSplitScreenUser);
	hkCHudCrosshair_ShouldDraw.createHook((LPVOID)m_Game->m_Offsets->CHudCrosshair_ShouldDraw.address, &dCHudCrosshair_ShouldDraw);
	if (m_Game->m_Offsets->CHUDQuickInfo_ShouldDraw.address)
		hkQuickInfo_ShouldDraw.createHook((LPVOID)m_Game->m_Offsets->CHUDQuickInfo_ShouldDraw.address, &dQuickInfo_ShouldDraw);
	const uintptr_t updateBinding = m_Game->m_Offsets->Locator_UpdateBinding.address;
	if (m_Game->m_Offsets->Locator_KeyIcon.address && updateBinding)
	{
		// the call at +0x0E turns the binding's symbol into text
		SymbolString = reinterpret_cast<tSymbolString>(updateBinding + 0x13 + *reinterpret_cast<const int *>(updateBinding + 0x0F));
		hkLocatorKeyIcon.createHook((LPVOID)m_Game->m_Offsets->Locator_KeyIcon.address, &dLocatorKeyIcon);
		if (m_Game->m_Offsets->Locator_DrawKeyName.address)
			hkLocatorDrawKeyName.createHook((LPVOID)m_Game->m_Offsets->Locator_DrawKeyName.address, &dLocatorDrawKeyName);
	}

	//
	EntityIndex = (tEntindex)m_Game->m_Offsets->CBaseEntity_entindex.address;
	GetOwner = (tGetOwner)m_Game->m_Offsets->GetOwner.address;
	GetFullScreenTexture = (tGetFullScreenTexture)m_Game->m_Offsets->GetFullScreenTexture.address;
	return 1;
} 

// Hints name keyboard keys. Name the controller button that does the same instead.
const char *__fastcall Hooks::dLocatorKeyIcon(void *ecx, void *edx, char *iconName, int iconNameSize)
{
	const char *key = hkLocatorKeyIcon.fOriginal(ecx, iconName, iconNameSize);
	if (!m_VR->m_IsVREnabled)
		return key;

	// The hint holds a binding such as "+use" (or several, split by ';') and cycles through the keys for it.
	const uint8_t *hint = static_cast<const uint8_t *>(ecx);
	const char *binding = SymbolString(hint + 0x12C);      // (+0x11C is the caption)
	if (!binding)
		return key;
	const int keys = *reinterpret_cast<const int *>(hint + 0x38);
	const int current = keys > 0 ? *reinterpret_cast<const int *>(hint + 0x2C) % keys : 0;
	int skip = keys > 0 && current >= 0 && current < 8 ? *reinterpret_cast<const int *>(hint + 0x5C + current * 4) : 0;
	for (; skip > 0 && strchr(binding, ';'); --skip)
		binding = strchr(binding, ';') + 1;

	const std::string command(binding, strcspn(binding, ";"));
	static std::string lastLogged;
	if (command != lastLogged)
		modLog("mod", "Hint for '" + (lastLogged = command) + "'");
	const char *button = m_VR->HintButton(command);
	if (!button)
		return key;
	// No key cap behind it: the button's picture is drawn in place of the name (below).
	strncpy_s(iconName, iconNameSize, hkLocatorDrawKeyName.pTarget ? "icon_blank" : "icon_key_wide", _TRUNCATE);
	return button;
}

// Where a hint writes its key name: for a controller button, draw the button instead.
void __fastcall Hooks::dLocatorDrawKeyName(void *ecx, void *edx, void *hint, const char *name, int x, int y, int blank)
{
	bool ours = false;
	for (const auto &button : m_VR->m_HintButtons)
		ours = ours || (name && !button.second.empty() && name == button.second.c_str());
	if (!ours)
		return hkLocatorDrawKeyName.fOriginal(ecx, hint, name, x, y, blank);

	// The game's drawing surface, by the places in its method list that client.dll itself calls
	void *surface = m_Game->m_VguiSurface;
	void **methods = *reinterpret_cast<void ***>(surface);
	const auto setColor = reinterpret_cast<void(__thiscall *)(void *, int, int, int, int)>(methods[14]);
	const auto setPixels = reinterpret_cast<void(__thiscall *)(void *, int, const unsigned char *, int, int)>(methods[36]);
	const auto setTexture = reinterpret_cast<void(__thiscall *)(void *, int)>(methods[37]);
	const auto drawRect = reinterpret_cast<void(__thiscall *)(void *, int, int, int, int)>(methods[39]);
	const auto newTexture = reinterpret_cast<int(__thiscall *)(void *, bool)>(methods[41]);

	static std::map<std::string, int> textures;
	int &texture = textures[name];
	if (!texture)
	{
		menu::Canvas picture(menu::SettingsPanel::kHintIcon, menu::SettingsPanel::kHintIcon);
		menu::SettingsPanel::drawHintIcon(picture, name);
		texture = newTexture(surface, true);
		setPixels(surface, texture, picture.data(), picture.width(), picture.height());
	}

	const uint8_t *target = static_cast<const uint8_t *>(hint);
	const int half = *reinterpret_cast<const int *>(target + 0xD8) * 7 / 20;  // 70% of the hint's icon space
	const int alpha = std::clamp(*reinterpret_cast<const int *>(target + 0xE0), 0, 255);    // it fades
	setColor(surface, 255, 255, 255, alpha);
	setTexture(surface, texture);
	drawRect(surface, x - half, y - half, x + half, y + half);
}

// A crosshair stuck to your face is no use when you aim with your hand.
bool __fastcall Hooks::dQuickInfo_ShouldDraw(void *ecx, void *edx)
{
	return !m_VR->m_IsVREnabled && hkQuickInfo_ShouldDraw.fOriginal(ecx);
}

bool __fastcall Hooks::dCHudCrosshair_ShouldDraw(void* ecx, void* edx) {
	bool shouldDraw = hkCHudCrosshair_ShouldDraw.fOriginal(ecx);

	m_VR->m_DrawCrosshair = shouldDraw;

	return false;
}

// The model renderer's drawing function. It is taken from its place in the renderer's method list (19), and only
// used if it starts and returns the way the current Portal 2 build's does: hooking anything else would crash.
static void *FindDrawModelExecute(IModelRender *modelRender)
{
	if (!modelRender)
		return nullptr;
	void **vtable = *reinterpret_cast<void ***>(modelRender);
	if (IsBadReadPtr(vtable + 19, sizeof(void *)))
		return nullptr;

	uint8_t *code = static_cast<uint8_t *>(vtable[19]);
	static const uint8_t start[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x7C, 0x02, 0x00, 0x00, 0x53, 0x8B, 0x5D, 0x10, 0x8B, 0x43, 0x2C };
	if (IsBadReadPtr(code, sizeof(start)) || memcmp(code, start, sizeof(start)) != 0)
		return nullptr;

	// mov esp, ebp / pop ebp / ret 0x10: it takes four arguments, as our replacement does.
	for (int i = sizeof(start); i < 0x2000 && !IsBadReadPtr(code + i, 6); ++i)
	{
		if (code[i] == 0x8B && code[i + 1] == 0xE5 && code[i + 2] == 0x5D && code[i + 3] == 0xC2)
		{
			return code[i + 4] == 0x10 && code[i + 5] == 0x00 ? code : nullptr;
		}
	}
	return nullptr;
}

// The game also lets the gun trail behind where it points (C_BaseViewModel::CalcViewModelLag).
typedef void(__thiscall *tCalcViewModelLag)(void *, Vector &, QAngle &, QAngle &);
static Hook<tCalcViewModelLag> hkCalcViewModelLag;

static void __fastcall dCalcViewModelLag(void *viewModel, void *edx, Vector &origin, QAngle &angles, QAngle &originalAngles)
{
	const VR *vr = g_Game->m_VR;
	if (!vr->m_IsVREnabled)
		hkCalcViewModelLag.fOriginal(viewModel, origin, angles, originalAngles);
}

// Signatures from portal_reloaded_vr (bob) and the portal2vr dxvk 2.7.1 fork (attachments). A function that isn't
// found in this game version is left as it was.
void Hooks::initViewModelHooks()
{
	const auto install = [](auto &hook, const char *signature, auto detour)
	{
		void *target = SigScanner::FindUnique("client.dll", signature);
		if (target && !hook.createHook(target, reinterpret_cast<LPVOID>(detour)))
			hook.enableHook();
	};

	install(hkAddViewmodelBob,
		"55 8B EC 83 EC 7C 53 8B 5D 10 56 57 8D 45 E8 50 8B F1 8D 4D D0 51 8D 55 F4 52 53 E8 ? ? ? ? 8B 06 8B 90 C0 04 00 00",
		&dAddViewmodelBob);
	install(hkFormatViewModelAttachment,
		"55 8B EC 8B 45 08 83 EC 28 53 56 57 33 FF 85 C0",
		&dFormatViewModelAttachment);

	void *lag = SigScanner::FindUnique("client.dll",
		"53 8B DC 83 EC 08 83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 83 EC 1C 56 6A 00 6A 00 8D 45 F4 8B F1 8B 4B 0C 50 51 E8 ? ? ? ? 8B 15 ? ? ? ? F3 0F 10 42 10 83 C4 10 0F 2E 05 ? ? ? ? 9F F6 C4 44 0F 8B ? ? ? ? F3 0F 10 6D F8 F3 0F 10 75 FC F3 0F 5C AE BC 0D 00 00");
	if (lag && !hkCalcViewModelLag.createHook(lag, reinterpret_cast<LPVOID>(&dCalcViewModelLag)))
		hkCalcViewModelLag.enableHook();

	// Your own body while peeking through a portal: drawn where you stand, not at your eyes.
	void *skip = SigScanner::FindUnique("client.dll",
		"55 8B EC A1 ? ? ? ? 83 EC 20 83 78 30 00 56 8B F1 0F 84 ? ? ? ? 8B 0D ? ? ? ? 8B 11 8B 82 FC 01 00 00 6A 00 FF D0 50 56 68 AF 06 00 00");
	if (skip && !hkSkipOwnBody.createHook(skip, reinterpret_cast<LPVOID>(&dSkipOwnBody)))
	{
		// The function reads the portal renderer with "mov ecx, [address]" at byte 0x56.
		const uint8_t *code = static_cast<const uint8_t *>(hkSkipOwnBody.pTarget);
		m_PortalRender = *reinterpret_cast<uint8_t **const *>(code + 0x58);
		hkSkipOwnBody.enableHook();
	}
	void *worldGun = SigScanner::FindUnique("client.dll",
		"55 8B EC 83 EC 24 80 B9 6C 03 00 00 00 89 4D FC 75 08 33 C0 8B E5 5D C2 08 00 56 8D 71 FC 57 8B CE E8 ? ? ? ? 8B F8 85 FF 0F 84 80 00 00 00");
	void *inPortal = SigScanner::FindUnique("client.dll", "33 C0 39 81 08 0C 00 00 0F 95 C0 C3");
	if (worldGun && inPortal && !hkIsRenderingPortal.createHook(inPortal, reinterpret_cast<LPVOID>(&dIsRenderingPortal))
		&& !hkDrawWorldGun.createHook(worldGun, reinterpret_cast<LPVOID>(&dDrawWorldGun)))
	{
		hkIsRenderingPortal.enableHook();
		hkDrawWorldGun.enableHook();
	}
	install(hkViewModelAttachment,
		"55 8B EC 8B 01 8B 90 94 03 00 00 83 EC 0C 56 FF D2 8B F0 85 F6 74 14 8B 06 8B 90 54 02 00 00 8B CE FF D2 84 C0 74 04 8B C6 EB 02 33 C0 8B 75 0C F3 0F 10 46 0C",
		&dViewModelAttachment);
	if (hkViewModelAttachment.isEnabled)
		initHandGunEffects();

	// Keeps the copies of your body that must not show from being drawn.
	void *draw = FindDrawModelExecute(m_Game->m_ModelRender);
	if (draw && !hkDrawModelExecute.createHook(draw, reinterpret_cast<LPVOID>(&dDrawModelExecute)))
		hkDrawModelExecute.enableHook();
}

// In VR the gun stays where the hand is: no swinging while walking.
void __fastcall Hooks::dAddViewmodelBob(void *ecx, void *edx, void *viewModel, Vector &origin, QAngle &angles)
{
	if (!m_VR->m_IsVREnabled)
		hkAddViewmodelBob.fOriginal(ecx, viewModel, origin, angles);
}

// The game shifts effects on the gun to make up for a separate viewmodel field of view; VR has none.
void __cdecl Hooks::dFormatViewModelAttachment(void *player, Vector &origin, bool inverse)
{
	if (!m_VR->m_IsVREnabled)
		hkFormatViewModelAttachment.fOriginal(player, origin, inverse);
}

// The laser beam only shows if its particle system is in the level's "ParticleEffectNames" string table. The server
// has several identical helpers that add to a string table, each to a different one, so pick ours by the table's name.
void Hooks::PrecacheLaserParticle()
{
	static const std::vector<int> candidates = SigScanner::FindAll("server.dll",
		"55 8B EC 8B 0D ? ? ? ? 8B 55 08 8B 01 8B 40 20 6A 00 6A FF", 10);

	uint8_t *server = reinterpret_cast<uint8_t *>(GetModuleHandle("server.dll"));
	for (int offset : candidates)
	{
		uint8_t *function = server + offset;
		void **slot = *reinterpret_cast<void ***>(function + 5);		// the helper's global table pointer
		if (IsBadReadPtr(slot, sizeof(void *)) || !*slot || IsBadReadPtr(*slot, sizeof(void *)))
			continue;
		void **vtable = *reinterpret_cast<void ***>(*slot);
		if (IsBadReadPtr(vtable, 2 * sizeof(void *)))
			continue;

		// INetworkStringTable::GetTableName
		const char *name = reinterpret_cast<const char *(__thiscall *)(void *)>(vtable[1])(*slot);
		if (!name || IsBadStringPtrA(name, 64) || strcmp(name, "ParticleEffectNames") != 0)
			continue;

		PrecacheParticleSystem = reinterpret_cast<tPrecacheParticleSystem>(function);
		PrecacheParticleSystem("robot_point_beam");
		return;
	}

}

void __fastcall Hooks::dClientThink(void* ecx, void* edx) {
	hkClientThink.fOriginal(ecx);
}

void __fastcall Hooks::dSetDrawOnlyForSplitScreenUser(void* ecx, void* edx, int nSlot) {
	hkSetDrawOnlyForSplitScreenUser.fOriginal(ecx, -1);
}

ITexture *__fastcall Hooks::dGetFullScreenTexture()
{
	ITexture *result = hkGetFullScreenTexture.fOriginal();
	return result;
}

ITexture* __fastcall Hooks::dGetRenderTarget(void* ecx, void* edx)
{
	ITexture* result = hkGetRenderTarget.fOriginal(ecx);
	return result;
}

void __fastcall Hooks::dRenderView(void *ecx, void *edx, CViewSetup &setup, CViewSetup &hudViewSetup, int nClearFlags, int whatToDraw)
{
	if (!m_VR->m_CreatedVRTextures) {
		m_VR->CreateVRTextures();
	}

	// With the VR pause menu the paused world stays in both eyes, without the gun and the HUD.
	// Looked up here so that the frame that pauses already goes this way.
	m_VR->ObserveMenus();
	const bool pauseMenu = m_VR->MenuWanted() == GameMenu::Pause;
	if (m_Game->m_VguiSurface->IsCursorVisible() && !pauseMenu)
		return hkRenderView.fOriginal(ecx, setup, hudViewSetup, nClearFlags, whatToDraw);
	if (pauseMenu)
		whatToDraw &= ~(RENDERVIEW_DRAWVIEWMODEL | RENDERVIEW_DRAWHUD);

	//VPanel* g_pFullscreenRootPanel = *(VPanel**)(m_Game->m_Offsets->g_pFullscreenRootPanel.address);

	IMaterialSystem* matSystem = m_Game->m_MaterialSystem;

	hudViewSetup.width = m_VR->m_RenderWidth;
	hudViewSetup.height = m_VR->m_RenderHeight;
	hudViewSetup.fov = m_VR->m_Fov;
	//hudViewSetup.fovViewmodel = m_VR->m_Fov;
	hudViewSetup.m_flAspectRatio = m_VR->m_Aspect;

	hudViewSetup.m_nUnscaledWidth = m_VR->m_RenderWidth;
	hudViewSetup.m_nUnscaledHeight = m_VR->m_RenderHeight;

	Vector position = setup.origin;

	if (m_VR->m_ApplyPortalRotationOffset) {
		Vector vec = position - m_VR->m_SetupOrigin;
		float distance = sqrt(vec.x * vec.x + vec.y * vec.y + vec.z * vec.z);

		// Rudimentary portalling detection
		if (distance > m_VR->m_PortallingDetectionDistanceThreshold) {
			m_VR->m_RotationOffset.y += m_VR->m_PortalRotationOffset.y;

			// Optionally tilt with the exit portal; VR::ProcessInput turns the view upright again.
			if (m_VR->m_ApplyPitchAndRollPortalRotationOffset) {
				// shortest way round: 350 degrees of tilt is -10
				m_VR->m_RotationOffset.x = std::remainder(m_VR->m_RotationOffset.x + m_VR->m_PortalRotationOffset.x, 360.0f);
				m_VR->m_RotationOffset.z = std::remainder(m_VR->m_RotationOffset.z + m_VR->m_PortalRotationOffset.z, 360.0f);
			}

			m_VR->UpdateHMDAngles();

			m_VR->m_ApplyPortalRotationOffset = false;
			m_VR->m_RoomScaleLeftover = Vector(0, 0, 0);
		}
	}

	m_VR->m_SetupOrigin = position;

	Vector hmdAngle = m_VR->GetViewAngle();
	QAngle inGameAngle(hmdAngle.x, hmdAngle.y, hmdAngle.z);
	m_Game->m_EngineClient->SetViewAngles(inGameAngle);

	float aspect = setup.m_flAspectRatio;

	setup.x = 0;
	setup.y = 0;
	setup.width = m_VR->m_RenderWidth;
	setup.height = m_VR->m_RenderHeight;
	setup.m_nUnscaledWidth = m_VR->m_RenderWidth;
	setup.m_nUnscaledHeight = m_VR->m_RenderHeight;
	setup.fov = m_VR->m_Fov;
	setup.fovViewmodel = m_VR->m_Fov;
	setup.m_flAspectRatio = m_VR->m_Aspect;
	setup.zNear = 6;
	setup.zNearViewmodel = 2;
	setup.angles = hmdAngle;

	CViewSetup leftEyeView = setup;
	CViewSetup rightEyeView = setup;

	int playerIndex = m_Game->m_EngineClient->GetLocalPlayer();
	C_BasePlayer* localPlayer = (C_BasePlayer*)m_Game->GetClientEntity(playerIndex);

	// Each eye on its own: halfway into a portal, one eye is through and the other isn't. An eye that is through
	// moves and turns with the portal, in every direction (floor and ceiling too).
	const Vector leftEye = m_VR->GetViewOriginLeft(position), rightEye = m_VR->GetViewOriginRight(position);
	VMatrix leftMatrix, rightMatrix;
	const bool leftThrough = m_VR->PortalBetween(leftEye, leftMatrix);
	const bool rightThrough = m_VR->PortalBetween(rightEye, rightMatrix);
	if (leftThrough || rightThrough)
		m_VR->m_BodyAtView = (leftThrough ? leftMatrix : rightMatrix) * m_VR->m_SetupOrigin;

	// Left eye CViewSetup
	QAngle tempAngle = QAngle(setup.angles.x, setup.angles.y, setup.angles.z);
	if (leftThrough)
	{
		leftEyeView.origin = leftMatrix * leftEye;
		const QAngle turned = TransformAnglesToWorldSpace(tempAngle, leftMatrix.As3x4());
		leftEyeView.angles.Init(turned.x, turned.y, turned.z);
	}
	else if (m_VR->m_RoomScalePortals)
	{
		leftEyeView.origin = leftEye;
	}
	else
	{
		leftEyeView.origin = m_VR->TraceEye((uint32_t*)localPlayer, position, leftEye, tempAngle);
		leftEyeView.angles.y = tempAngle.y;
	}
	// Close to a portal the near clipping plane cuts through its surface, which shows as a flash.
	if (m_VR->EyeNearPortal(leftEye, leftThrough))
		leftEyeView.zNear = 1;
	// The gun's copy is compared with the level's depth, so both have to measure it the same way.
	if (m_VR->m_EffectsThroughPortal)
	{
		leftEyeView.zNearViewmodel = leftEyeView.zNear;
		leftEyeView.zFarViewmodel = leftEyeView.zFar;
	}
	// Per eye: halfway in, the eye still in the room is where your body is and must not see it below.
	m_VR->m_HideOwnModel = leftThrough;

	IMatRenderContext* rndrContext = matSystem->GetRenderContext();
	rndrContext->SetRenderTarget(m_VR->m_LeftEyeTexture);
	rndrContext->Release();
	m_CopyNear = leftEyeView.zNear;
	m_DrawingEyes = true;
	hkRenderView.fOriginal(ecx, leftEyeView, hudViewSetup, nClearFlags, whatToDraw);
	
	// Right eye CViewSetup
	tempAngle = QAngle(setup.angles.x, setup.angles.y, setup.angles.z);
	if (rightThrough)
	{
		rightEyeView.origin = rightMatrix * rightEye;
		const QAngle turned = TransformAnglesToWorldSpace(tempAngle, rightMatrix.As3x4());
		rightEyeView.angles.Init(turned.x, turned.y, turned.z);
	}
	else if (m_VR->m_RoomScalePortals)
	{
		rightEyeView.origin = rightEye;
	}
	else
	{
		rightEyeView.origin = m_VR->TraceEye((uint32_t*)localPlayer, position, rightEye, tempAngle);
		rightEyeView.angles.y = tempAngle.y;
	}
	// Close to a portal the near clipping plane cuts through its surface, which shows as a flash.
	if (m_VR->EyeNearPortal(rightEye, rightThrough))
		rightEyeView.zNear = 1;
	// The gun's copy is compared with the level's depth, so both have to measure it the same way.
	if (m_VR->m_EffectsThroughPortal)
	{
		rightEyeView.zNearViewmodel = rightEyeView.zNear;
		rightEyeView.zFarViewmodel = rightEyeView.zFar;
	}
	m_VR->m_HideOwnModel = rightThrough;

	rndrContext = matSystem->GetRenderContext();
	rndrContext->SetRenderTarget(m_VR->m_RightEyeTexture);
	rndrContext->Release();
	m_CopyNear = rightEyeView.zNear;
	hkRenderView.fOriginal(ecx, rightEyeView, hudViewSetup, nClearFlags, whatToDraw);
	m_DrawingEyes = false;
	if (!pauseMenu)
		CaptureHud();

	m_VR->m_HideOwnModel = false;
	m_PushedHud = false;



	rndrContext = matSystem->GetRenderContext();
	rndrContext->SetRenderTarget(NULL);
	rndrContext->Release();

	/*rndrContext = matSystem->GetRenderContext();

	ITexture* fullscreenTxt = rndrContext->GetRenderTarget();

	Rect_t srcRect;
	srcRect.x = setup.x;
	srcRect.y = setup.y;
	srcRect.width = 1920;
	srcRect.height = 1080;

	rndrContext->SetRenderTarget(m_VR->m_RightEyeTexture);
	rndrContext->CopyRenderTargetToTextureEx(fullscreenTxt, 0, &srcRect, &srcRect);

	rndrContext->SetRenderTarget(NULL);
	rndrContext->Release();*/

	if (m_VR->m_RenderWindow) {
		setup.m_flAspectRatio = aspect;

		//setup.width, setup.height
		hkRenderView.fOriginal(ecx, setup, hudViewSetup, nClearFlags, whatToDraw);
	}


	m_VR->m_RenderedNewFrame = true;
}

bool __fastcall Hooks::dCreateMove(void *ecx, void *edx, float flInputSampleTime, CUserCmd *cmd)
{
	if (!cmd->command_number)
		return hkCreateMove.fOriginal(ecx, flInputSampleTime, cmd);

	if (m_VR->m_IsVREnabled)
	{
		cmd->viewangles = m_VR->m_HmdAngAbs;

		vr::InputAnalogActionData_t analogActionData;
		if (m_VR->GetAnalogActionData(m_VR->m_ActionWalk, analogActionData)) {
			// Run toward other guy
			cmd->buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT);

			cmd->forwardmove += analogActionData.y * MAX_LINEAR_SPEED;
			cmd->sidemove += analogActionData.x * MAX_LINEAR_SPEED;

			// We'll only be moving fwd or sideways
			cmd->upmove = 0.0f;

			if (cmd->forwardmove > 0.0f)
			{
				cmd->buttons |= IN_FORWARD;
			}
			else if (cmd->forwardmove < 0.0f)
			{
				cmd->buttons |= IN_BACK;
			}

			if (cmd->sidemove > 0.0f)
			{
				cmd->buttons |= IN_MOVERIGHT;
			}
			else if (cmd->sidemove < 0.0f)
			{
				cmd->buttons |= IN_MOVELEFT;
			}

		}

		// Room-scale: walk the body toward the head when it is held back (see MovePlayerWithHead).
		if (m_VR->m_RoomScalePushing && !m_VR->m_WalkStickActive && m_VR->IsRoomScaleDriving())
		{
			const Vector toHead = m_VR->m_RoomScaleLeftover;
			const float behind = sqrtf(toHead.x * toHead.x + toHead.y * toHead.y);
			if (behind > 0.1f)
			{
				const float yaw = cmd->viewangles.y * 3.14159265f / 180.0f;
				const float speed = std::clamp(behind * 10.0f, 100.0f, 175.0f);
				cmd->forwardmove += (toHead.x * cosf(yaw) + toHead.y * sinf(yaw)) / behind * speed;
				cmd->sidemove += (toHead.x * sinf(yaw) - toHead.y * cosf(yaw)) / behind * speed;
			}
		}

		// Use what the gun points at: while use is held, the game is told you look from your eyes to the aim
		// point. The headset view is not affected. Movement is turned so you keep walking the same way.
		VMatrix unused;
		if ((m_VR->m_HeldCommands & (1u << VR::Held_Use))
			&& !m_VR->PortalBetween(m_VR->GetRightControllerAbsPos(), unused))
		{
			const Vector to = m_VR->m_UseAimPos - m_VR->m_SetupOrigin;
			const float flat = sqrtf(to.x * to.x + to.y * to.y);
			if (flat > 0.1f || fabsf(to.z) > 0.1f)
			{
				constexpr float kDegrees = 180.0f / 3.14159265f;
				const float yaw = atan2f(to.y, to.x) * kDegrees;
				const float turn = (cmd->viewangles.y - yaw) / kDegrees;
				const float forward = cmd->forwardmove, side = cmd->sidemove;
				cmd->forwardmove = forward * cosf(turn) + side * sinf(turn);
				cmd->sidemove = side * cosf(turn) - forward * sinf(turn);
				cmd->viewangles.x = -atan2f(to.z, flat) * kDegrees;
				cmd->viewangles.y = yaw;
				cmd->viewangles.z = 0;
			}
		}
	}

	return false;
}

void __fastcall Hooks::dEndFrame(void *ecx, void *edx)
{
	return hkEndFrame.fOriginal(ecx);
}

void __fastcall Hooks::dCalcViewModelView(void *ecx, void *edx, const Vector &eyePosition, const QAngle &eyeAngles)
{
	Vector vecNewOrigin = eyePosition;
	QAngle vecNewAngles = eyeAngles;


	if (m_VR->m_IsVREnabled)
	{
		vecNewOrigin = m_VR->GetRecommendedViewmodelAbsPos(eyePosition);
		vecNewAngles = m_VR->GetRecommendedViewmodelAbsAngle();

		// Peeking with head and hand through a portal: the view is on the other side, so draw the gun there too.
		VMatrix head, hand;
		if (m_VR->PortalBetween(m_VR->GetViewOrigin(m_VR->m_SetupOrigin), head)
			&& m_VR->PortalBetween(m_VR->GetRightControllerAbsPos(eyePosition), hand))
		{
			Vector forward, right, up;
			QAngle::AngleVectors(vecNewAngles, &forward, &right, &up);
			const Vector moved = hand * vecNewOrigin;
			forward = hand * (vecNewOrigin + forward) - moved;
			up = hand * (vecNewOrigin + up) - moved;
			QAngle::VectorAngles(forward, up, vecNewAngles);
			vecNewOrigin = moved;
		}
	}


	return hkCalcViewModelView.fOriginal(ecx, vecNewOrigin, vecNewAngles);
}

float __fastcall Hooks::dProcessUsercmds(void *ecx, void *edx, edict_t *player, void *buf, int numcmds, int totalcmds, int dropped_packets, bool ignore, bool paused)
{
	Server_BaseEntity *pPlayer = (Server_BaseEntity*)player->m_pUnk->GetBaseEntity();

	int index = EntityIndex(pPlayer);
	m_Game->m_CurrentUsercmdID = index;

	// Room-scale: move the local player after the head before the game runs this tick's movement.
	if (pPlayer && index == m_Game->m_EngineClient->GetLocalPlayer()) {
		// A new player entity means a new level: its string tables start empty. Repeated now and then as well.
		static void *lastPlayer = nullptr;
		static int ticks = 0;
		if (pPlayer != lastPlayer || ++ticks >= 120) {
			if (pPlayer != lastPlayer)
				m_VR->m_RecreateBeam = true;	// a beam made before the precache stays invisible
			lastPlayer = pPlayer;
			ticks = 0;
			PrecacheLaserParticle();
		}

		m_VR->MovePlayerWithHead((uint8_t*)pPlayer, (uint8_t*)m_Game->GetClientEntity(index),
			(IHandleEntity*)player->m_pUnk);
	}

	return hkProcessUsercmds.fOriginal(ecx, player, buf, numcmds, totalcmds, dropped_packets, ignore, paused);
}

int Hooks::dWriteUsercmd(bf_write *buf, CUserCmd *to, CUserCmd *from)
{
	auto result =  hkWriteUsercmd.fOriginal(buf, to, from);

	// Let's write our stuff into the buffer
	if (m_VR->m_IsVREnabled)
	{
		Vector controllerPos = m_VR->GetRightControllerAbsPos();
		QAngle controllerAngles = m_VR->GetRightControllerAbsAngle();

		buf->WriteChar(-2);
		buf->WriteBitVec3Coord(controllerPos);
		buf->WriteBitAngles(controllerAngles);
	}

	return result;
}

int Hooks::dReadUsercmd(bf_read *buf, CUserCmd* move, CUserCmd* from)
{
	auto result = hkReadUsercmd.fOriginal(buf, move, from);

	int i = m_Game->m_CurrentUsercmdID;
	auto& vrPlayer = m_Game->m_PlayersVRInfo[i];

	auto pos = buf->Tell();
	int res = buf->ReadChar();

	// This means we got a VR player on the other side
	if (res == -2)
	{
		vrPlayer.isUsingVR = true;
		buf->ReadBitVec3Coord(vrPlayer.controllerPos);
		buf->ReadBitAngles(vrPlayer.controllerAngle);
	}
	else {
		vrPlayer.isUsingVR = false;
		buf->Seek(pos);
	}

	return result;
}


void Hooks::dAdjustEngineViewport(int &x, int &y, int &width, int &height)
{
	width = m_VR->m_RenderWidth;
	height = m_VR->m_RenderHeight;

	hkAdjustEngineViewport.fOriginal(x, y, width, height);
}

void Hooks::dGetViewport(void *ecx, void *edx, int &x, int &y, int &width, int &height)
{
	hkGetViewport.fOriginal(ecx, x, y, width, height);

	width = m_VR->m_RenderWidth;
	height = m_VR->m_RenderHeight;
}

int Hooks::dGetPrimaryAttackActivity(void *ecx, void *edx, void *meleeInfo)
{
	return hkGetPrimaryAttackActivity.fOriginal(ecx, meleeInfo);
}

Vector *Hooks::dEyePosition(void *ecx, void *edx, Vector *eyePos)
{
	Vector *result = hkEyePosition.fOriginal(ecx, eyePos);
	return result;
}

// Draws a model again on the other side of the portal, by moving each of its bones there.
void Hooks::DrawThroughPortal(void *ecx, void *renderContext, void *state, const ModelRenderInfo_t &info, void *pCustomBoneToWorld)
{
	constexpr int kMaxBones = 256;
	if (!state || !pCustomBoneToWorld)
		return;

	// DrawModelState_t starts with the model's studiohdr_t: "IDST" first, the number of bones at byte 156.
	const uint8_t *studio = *static_cast<const uint8_t *const *>(state);
	if (!studio || IsBadReadPtr(studio, 160) || memcmp(studio, "IDST", 4) != 0)
		return;
	const int count = *reinterpret_cast<const int *>(studio + 156);
	if (count < 1 || count > kMaxBones || IsBadReadPtr(pCustomBoneToWorld, count * sizeof(matrix3x4_t)))
		return;

	static matrix3x4_t moved[kMaxBones];
	const matrix3x4_t *bones = static_cast<const matrix3x4_t *>(pCustomBoneToWorld);
	for (int i = 0; i < count; ++i)
		ConcatTransforms(m_VR->m_EffectsPortal.As3x4(), bones[i], moved[i]);

	ModelRenderInfo_t there = info;
	there.origin = m_VR->m_EffectsPortal * info.origin;
	hkDrawModelExecute.fOriginal(ecx, renderContext, state, there, moved);
}

// Where an entity with this position and these angles puts its model.
static void PlaceMatrix(const Vector &origin, const QAngle &angles, matrix3x4_t &out)
{
	Vector forward, right, up;
	QAngle::AngleVectors(angles, &forward, &right, &up);
	const float axes[3][4] = {
		{ forward.x, -right.x, up.x, origin.x },
		{ forward.y, -right.y, up.y, origin.y },
		{ forward.z, -right.z, up.z, origin.z },
	};
	memcpy(&out, axes, sizeof(axes));
}

// The carried object. The real one is a physics body that follows your hand a few server ticks late and in uneven
// steps, which showed as trailing and stutter. Draw it where your hand has it now instead, by moving its bones.
void Hooks::DrawAtHand(void *ecx, void *renderContext, void *state, const ModelRenderInfo_t &info,
	const ModelRenderInfo_t &base, const Vector &target, const QAngle *turn, void *pCustomBoneToWorld)
{
	constexpr int kMaxBones = 256;
	const uint8_t *studio = state ? *static_cast<const uint8_t *const *>(state) : nullptr;
	const int count = studio && !IsBadReadPtr(studio, 160) && memcmp(studio, "IDST", 4) == 0
		? *reinterpret_cast<const int *>(studio + 156) : 0;
	if (!pCustomBoneToWorld || count < 1 || count > kMaxBones || IsBadReadPtr(pCustomBoneToWorld, count * sizeof(matrix3x4_t)))
		return hkDrawModelExecute.fOriginal(ecx, renderContext, state, info, pCustomBoneToWorld);

	// The change that takes the object from where the game has it to where your hand has it.
	matrix3x4_t from, to, back, change;
	PlaceMatrix(base.origin, base.angles, from);
	PlaceMatrix(target, turn ? *turn : base.angles, to);
	const float *f = reinterpret_cast<const float *>(&from);
	float *inverse = reinterpret_cast<float *>(&back);
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 3; ++column)
			inverse[row * 4 + column] = f[column * 4 + row];
		inverse[row * 4 + 3] = -(f[row] * f[3] + f[4 + row] * f[7] + f[8 + row] * f[11]);
	}
	ConcatTransforms(to, back, change);

	static matrix3x4_t moved[kMaxBones];
	const matrix3x4_t *bones = static_cast<const matrix3x4_t *>(pCustomBoneToWorld);
	for (int i = 0; i < count; ++i)
		ConcatTransforms(change, bones[i], moved[i]);

	static bool logged = false;
	if (!logged)
	{
		logged = true;
		modLog("mod", "Carried object is drawn at the hand");
	}

	ModelRenderInfo_t there = info;
	there.origin = target + (info.origin - base.origin);
	hkDrawModelExecute.fOriginal(ecx, renderContext, state, there, moved);
}

// Gun through a portal but head not: the points on the gun that its lights and the laser hang on move through with it,
// direction included. Only here: the game also adjusts particle positions while drawing them, which must not move twice.
void __fastcall Hooks::dViewModelAttachment(void *ecx, void *edx, int attachment, matrix3x4_t &matrix)
{
	hkViewModelAttachment.fOriginal(ecx, attachment, matrix);

	if (m_VR->m_IsVREnabled && m_VR->m_EffectsThroughPortal)
	{
		matrix3x4_t moved;
		ConcatTransforms(m_VR->m_EffectsPortal.As3x4(), matrix, moved);
		matrix = moved;
	}
}

// C_WeaponPortalgun's colour for a portal, as the game gives it to the gun's top light.
typedef Vector *(__thiscall *tGetGunColor)(void *, Vector *, int);
static tGetGunColor GetGunColor = nullptr;

// All or nothing: if any of these isn't found in this game version, the lights only show on the far copy of the gun.
void Hooks::initHandGunEffects()
{
	const auto find = [](const char *signature) { return SigScanner::FindUnique("client.dll", signature); };
	void *create = find("55 8B EC 8B 55 10 83 EC 0C 53 56 8B F1 8B 4D 08 8B 46 04 57 51 52 50 8B CE E8 ? ? ? ? 8B F8 83 FF FF 74 38");
	void *addPoint = find("55 8B EC 53 56 8B F1 8B 4D 08 57 85 C9 74 7E 8B 7D 18 83 CB FF 85 FF 74 16");
	void *pointEntity = find("55 8B EC 53 8B 5D 0C 56 8B F1 F6 86 B1 03 00 00 01 57 0F 84 A2 00 00 00");
	void *updatePoint = find("55 8B EC 8B 45 0C 81 EC B0 00 00 00 56 8B F0 6B F6 4C 57 8B 7D 08 8B 4F 14");
	void *getAttachment = find("55 8B EC 56 8B 75 08 57 8B F9 83 FE 01 7C 70 3B B7 70 0D 00 00 7F 68");
	void *getViewModel = find("55 8B EC 51 8B 45 08 53 57 8B F9 8B 8C 87 94 16 00 00 83 F9 FF 75 04");
	void *getHeld = find("55 8B EC 8B 4D 08 33 C0 85 C9 74 36 8B 81 F8 21 00 00 85 C0 75 2C 8B 89 D4 20 00 00");
	void *getColor = find("55 8B EC 51 8B 81 9C 0E 00 00 83 F8 01 75 1D");
	if (!create || !addPoint || !pointEntity || !updatePoint || !getAttachment || !getViewModel || !getHeld || !getColor)
		return;

	if (hkUpdateControlPoint.createHook(updatePoint, reinterpret_cast<LPVOID>(&dUpdateControlPoint))
		|| hkGetAttachment.createHook(getAttachment, reinterpret_cast<LPVOID>(&dGetAttachment)))
		return;
	hkUpdateControlPoint.enableHook();
	hkGetAttachment.enableHook();

	// Asked once, by the code that draws the view model, just before it wipes what it knows about the level's depth.
	// That is where the gun's copy at the other portal is drawn, so walls can hide any part of it.
	void *viewModelDepth = find("6A FF E8 ? ? ? ? 83 C4 04 80 B8 54 1F 00 00 00 75 2E 8B 88 58 1C 00 00 83 F9 FF 74 20");
	if (!viewModelDepth || hkViewModelDepth.createHook(viewModelDepth, reinterpret_cast<LPVOID>(&dViewModelDepth)))
		return;
	hkViewModelDepth.enableHook();

	// The gun's own lights at the other portal are drawn along with the copy.
	void *drawEffect = find("55 8B EC 83 EC 64 53 56 8B F1 8B 0D ? ? ? ? FF 15 ? ? ? ? 8A D8 88 5D FF 84 DB 74 1C 8B 0D ? ? ? ? 6A 04 6A 00 68 ? ? ? ? 6A 00 68");
	if (drawEffect && !hkDrawEffect.createHook(drawEffect, reinterpret_cast<LPVOID>(&dDrawEffect)))
		hkDrawEffect.enableHook();

	CreateParticle = reinterpret_cast<tCreateParticle>(create);
	AddControlPoint = reinterpret_cast<tAddControlPoint>(addPoint);
	SetControlPointEntity = reinterpret_cast<tSetControlPointEntity>(pointEntity);
	GetViewModel = reinterpret_cast<tGetViewModel>(getViewModel);
	GetHeldObject = reinterpret_cast<tGetHeldObject>(getHeld);
	GetGunColor = reinterpret_cast<tGetGunColor>(getColor);
}

// Is this effect still in the entity's list? The game deletes effects on its own, for example on a level change.
static bool HasEffect(const uint8_t *particles, const void *effect)
{
	const uint8_t *entries = *reinterpret_cast<const uint8_t *const *>(particles + 0x8);
	const int count = *reinterpret_cast<const int *>(particles + 0x14);
	for (int i = 0; effect && entries && i < count; ++i)
	{
		if (*reinterpret_cast<void *const *>(entries + i * 0x18 + 0x14) == effect)
			return true;
	}
	return false;
}

// The same effects the game puts on the view model (C_WeaponPortalgun), with the same control points.
void Hooks::UpdateHandGunEffects(void *player, void *weapon)
{
	if (!CreateParticle)
		return;

	uint8_t *viewModel = static_cast<uint8_t *>(GetViewModel(player, 0));
	if (viewModel != m_HandViewModel)
	{
		// The old view model took its effects with it.
		m_HandEffects[0] = HandEffect();
		m_HandEffects[1] = HandEffect();
		m_HandViewModel = viewModel;
	}
	if (!viewModel)
		return;
	uint8_t *particles = viewModel + 0x46C;

	// Where the weapon keeps its first-person top light and holding beams.
	static const int kOffsets[2] = { 0xEE8, 0xF00 };
	for (int i = 0; i < 2; ++i)
	{
		HandEffect &effect = m_HandEffects[i];
		void *original = weapon ? *reinterpret_cast<void **>(static_cast<uint8_t *>(weapon) + kOffsets[i]) : nullptr;
		if (!HasEffect(particles, original))		// also rules out any weapon but the portal gun
			original = nullptr;
		// The top light takes a moment to light up, so its copy is kept running all the time, out of sight until
		// it is needed (dGetAttachment). The beams flicker anyway and are only made when needed.
		const void *wanted = i == 0 || m_VR->m_EffectsThroughPortal ? original : nullptr;

		if (effect.copy && !HasEffect(particles, effect.copy))
			effect = HandEffect();
		if (effect.copy && effect.mirrored != wanted)
		{
			static_cast<CNewParticleEffect *>(effect.copy)->StopEmission(false, true, false);
			effect = HandEffect();
		}
		if (!wanted)
			continue;
		if (effect.copy)
		{
			// The top light's colour is control point 1. It follows the portal you fired last.
			if (i == 0)
			{
				Vector color;
				GetGunColor(weapon, &color, *reinterpret_cast<const int *>(static_cast<uint8_t *>(weapon) + 0xE9C));
				static_cast<CNewParticleEffect *>(effect.copy)->SetControlPoint(1, color);
			}
			continue;
		}

		const Vector none(0, 0, 0);
		m_UpdatingHandEffect = true;
		void *copy = CreateParticle(particles, i == 0 ? "portalgun_top_light_firstperson" : "portalgun_beam_holding_FP",
			5, i == 0 ? "Body_light" : "muzzle");
		if (copy && i == 0)
		{
			AddControlPoint(particles, copy, 2, player, 2, nullptr, none, nullptr);
			SetControlPointEntity(copy, 2, player);
			AddControlPoint(particles, copy, 3, viewModel, 5, "Beam_point1", none, nullptr);
			AddControlPoint(particles, copy, 4, viewModel, 5, "Beam_point5", none, nullptr);
		}
		else if (copy)
		{
			AddControlPoint(particles, copy, 1, viewModel, 5, "Arm1_attach3", none, nullptr);
			AddControlPoint(particles, copy, 2, viewModel, 5, "Arm2_attach3", none, nullptr);
			AddControlPoint(particles, copy, 3, viewModel, 5, "Arm3_attach3", none, nullptr);
			AddControlPoint(particles, copy, 4, player, 2, nullptr, none, nullptr);
			SetControlPointEntity(copy, 4, player);
			AddControlPoint(particles, copy, 5, GetHeldObject(player), 1, nullptr, none, nullptr);
		}
		m_UpdatingHandEffect = false;
		effect.mirrored = original;
		effect.copy = copy;
	}

}

int __fastcall Hooks::dDrawEffect(void *ecx, void *edx, int flags, const void *instance)
{
	// ecx is the effect's renderable, 8 bytes into the effect.
	const void *effect = static_cast<uint8_t *>(ecx) - 8;
	if (m_VR->m_EffectsThroughPortal && !m_DrawingCopy
		&& (effect == m_HandEffects[0].mirrored || effect == m_HandEffects[1].mirrored))
		return 0;	// already drawn by DrawExitCopy
	return hkDrawEffect.fOriginal(ecx, flags, instance);
}

// Some of the gun's glows ignore walls on purpose, which suits a gun held in front of you but not its copy out in the
// level. While that copy is drawn, the game is not allowed to switch the depth test off.
HRESULT __stdcall Hooks::dSetRenderState(IDirect3DDevice9 *device, D3DRENDERSTATETYPE state, DWORD value)
{
	if (m_ForceDepth && state == D3DRS_ZENABLE)
	{
		m_WantedZEnable = value;
		value = D3DZB_TRUE;
	}
	else if (m_ForceDepth && state == D3DRS_ZFUNC)
	{
		m_WantedZFunc = value;
		if (value == D3DCMP_ALWAYS)
			value = D3DCMP_LESSEQUAL;
	}
	return hkSetRenderState.fOriginal(device, state, value);
}

// Returns the device (to be passed on to nothing but Release) or null if it can't be done.
IDirect3DDevice9 *Hooks::ForceDepthTest(bool force)
{
	IDirect3DDevice9 *device = nullptr;
	if (!m_VR->m_D9LeftEyeSurface || FAILED(m_VR->m_D9LeftEyeSurface->GetDevice(&device)) || !device)
		return nullptr;

	if (!hkSetRenderState.fOriginal)
	{
		// SetRenderState is function 57 of the device.
		void *setRenderState = (*reinterpret_cast<void ***>(device))[57];
		if (hkSetRenderState.createHook(setRenderState, reinterpret_cast<LPVOID>(&dSetRenderState)))
		{
			device->Release();
			return nullptr;
		}
		hkSetRenderState.enableHook();
	}

	if (force)
	{
		device->GetRenderState(D3DRS_ZENABLE, &m_WantedZEnable);
		device->GetRenderState(D3DRS_ZFUNC, &m_WantedZFunc);
		m_ForceDepth = true;
		device->SetRenderState(D3DRS_ZENABLE, m_WantedZEnable);
		device->SetRenderState(D3DRS_ZFUNC, m_WantedZFunc);
	}
	else
	{
		m_ForceDepth = false;
		device->SetRenderState(D3DRS_ZENABLE, m_WantedZEnable);
		device->SetRenderState(D3DRS_ZFUNC, m_WantedZFunc);
	}
	return device;
}

int __cdecl Hooks::dViewModelDepth()
{
	if (m_VR->m_IsVREnabled && m_VR->m_EffectsThroughPortal && m_GunDrawn)
		DrawExitCopy();
	m_GunDrawn = false;
	return hkViewModelDepth.fOriginal();
}

// The gun and its lights where they come out, drawn while the level can still be in front of them.
void Hooks::DrawExitCopy()
{
	void *player = m_Game->GetClientEntity(m_Game->m_EngineClient->GetLocalPlayer());
	uint8_t *viewModel = player ? static_cast<uint8_t *>(GetViewModel(player, 0)) : nullptr;
	if (!viewModel)
		return;

	const uint8_t instance[4] = { 255, 0, 0, 0 };	// fully opaque
	m_DrawingCopy = true;
	IDirect3DDevice9 *device = ForceDepthTest(true);

	// An entity's renderable is 4 bytes in; DrawModel is the 10th function of it.
	void *renderable = viewModel + 4;
	typedef int(__thiscall *tDrawModel)(void *, int, const void *);
	(*reinterpret_cast<tDrawModel **>(renderable))[9](renderable, 1, instance);

	// Without the top bit the game only queues an effect for later, and nothing would empty that queue here.
	const int now = static_cast<int>(0x80000001);
	if (viewModel == m_HandViewModel && hkDrawEffect.fOriginal)
	{
		// The round glows sit in the gun itself. Pull them a couple of units towards you, or the gun would cut them.
		const Vector toGun = m_VR->m_EffectsPortal * m_VR->GetRightControllerAbsPos() - m_VR->GetViewOrigin(m_VR->m_SetupOrigin);
		const float distance = std::max(sqrtf(toGun.x * toGun.x + toGun.y * toGun.y + toGun.z * toGun.z), 8.0f);
		const float pull = std::min(m_CopyNear * 2.0f / (distance * distance), 0.01f);
		IMatRenderContext *context = m_Game->m_MaterialSystem->GetRenderContext();
		context->DepthRange(0.0f, 1.0f - pull);

		for (const HandEffect &effect : m_HandEffects)
		{
			if (effect.mirrored && HasEffect(viewModel + 0x46C, effect.mirrored))
				hkDrawEffect.fOriginal(static_cast<uint8_t *>(effect.mirrored) + 8, now, instance);
		}
		context->DepthRange(0.0f, 1.0f);
		context->Release();
	}
	if (device)
	{
		ForceDepthTest(false)->Release();
		device->Release();
	}
	m_DrawingCopy = false;
}

void __fastcall Hooks::dUpdateControlPoint(void *ecx, void *edx, void *entry, int point, bool initial)
{
	const void *effect = *reinterpret_cast<void **>(static_cast<uint8_t *>(entry) + 0x14);
	const bool before = m_UpdatingHandEffect;
	if (effect && (effect == m_HandEffects[0].copy || effect == m_HandEffects[1].copy))
		m_UpdatingHandEffect = true;
	hkUpdateControlPoint.fOriginal(ecx, entry, point, initial);
	m_UpdatingHandEffect = before;
}

// The view model's attachments were moved to the other portal (above); for the lights in your hand, move them back.
bool __fastcall Hooks::dGetAttachment(void *ecx, void *edx, int attachment, matrix3x4_t &matrix)
{
	const bool result = hkGetAttachment.fOriginal(ecx, attachment, matrix);

	// ecx is the entity's renderable, 4 bytes into the entity.
	if (result && m_UpdatingHandEffect && static_cast<uint8_t *>(ecx) - 4 == m_HandViewModel)
	{
		// Not needed right now: keep it far below the level, or it would double the game's own light.
		if (!m_VR->m_EffectsThroughPortal)
		{
			matrix[2][3] -= 100000.0f;
			return result;
		}

		const matrix3x4_t &portal = m_VR->m_EffectsPortal.As3x4();
		matrix3x4_t back;		// the inverse of a rotation and a shift
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 3; ++column)
				back[row][column] = portal[column][row];
			back[row][3] = -(portal[0][row] * portal[0][3] + portal[1][row] * portal[1][3] + portal[2][row] * portal[2][3]);
		}
		matrix3x4_t unmoved;
		ConcatTransforms(back, matrix, unmoved);
		matrix = unmoved;
	}
	return result;
}

// 0 while drawing what you see directly, 1 or more while drawing a view seen through a portal. -1 if unknown.
int Hooks::PortalViewDepth()
{
	if (!m_PortalRender || !*m_PortalRender)
		return -1;
	return *reinterpret_cast<const int *>(*m_PortalRender + 0xBA0);
}

// The game leaves your own body out of what you see directly. With only your head through a portal you are still
// standing across the room, so it has to be drawn there.
bool __fastcall Hooks::dSkipOwnBody(void *ecx, void *edx)
{
	if (m_VR->m_HideOwnModel && PortalViewDepth() == 0
		&& ecx == m_Game->GetClientEntity(m_Game->m_EngineClient->GetLocalPlayer()))
		return false;
	return hkSkipOwnBody.fOriginal(ecx);
}

// The same for the gun your body holds: the game only draws it in views through a portal, so it is told this is one.
int __fastcall Hooks::dDrawWorldGun(void *ecx, void *edx, int flags, const void *instance)
{
	m_DrawingOwnGun = m_VR->m_HideOwnModel && PortalViewDepth() == 0;
	const int result = hkDrawWorldGun.fOriginal(ecx, flags, instance);
	m_DrawingOwnGun = false;
	return result;
}

bool __fastcall Hooks::dIsRenderingPortal(void *ecx, void *edx)
{
	return m_DrawingOwnGun || hkIsRenderingPortal.fOriginal(ecx);
}

void Hooks::dDrawModelExecute(void *ecx, void *edx, void *renderContext, void *state, const ModelRenderInfo_t &info, void *pCustomBoneToWorld)
{
	const char *name = info.pModel ? m_Game->m_ModelInfo->GetModelName(info.pModel) : nullptr;
	if (name && IsBadStringPtrA(name, 260))
		name = nullptr;

	// From DrawExitCopy: only the gun, and only where it comes out.
	if (m_DrawingCopy)
	{
		if (name && strstr(name, "v_portalgun"))
			DrawThroughPortal(ecx, renderContext, state, info, pCustomBoneToWorld);
		return;
	}

	// Looking through a portal with your head, your body is drawn only where you see it directly and really stand.
	// The copy at your eyes and the ones seen through portals are left out.
	if (m_VR->m_HideOwnModel)
	{
		const bool own = info.entity_index == m_Game->m_EngineClient->GetLocalPlayer()
			|| (name && (strstr(name, "w_portalgun") || strstr(name, "player/chell")));
		if (own)
		{
			if (PortalViewDepth() != 0)
				return;

			// The copy at the other portal may report your own position, so go by where its first bone is.
			Vector at = info.origin;
			const float *bone = static_cast<const float *>(pCustomBoneToWorld);
			if (bone && !IsBadReadPtr(bone, 12 * sizeof(float)))
				at = Vector(bone[3], bone[7], bone[11]);

			const Vector toView = at - m_VR->m_BodyAtView, toBody = at - m_VR->m_SetupOrigin;
			if (toView.x * toView.x + toView.y * toView.y + toView.z * toView.z
				<= toBody.x * toBody.x + toBody.y * toBody.y + toBody.z * toBody.z)
				return;
		}
	}

	if (name && strstr(name, "v_portalgun"))
		m_GunDrawn = true;

	if (m_VR->m_HeldRenderable)
	{
		// Where the game has the carried object, to recognise parts of it that are models of their own.
		static Vector carriedAt;
		static const void *carried = nullptr;
		const auto squaredTo = [](const Vector &a, const Vector &b) {
			const Vector d = a - b;
			return d.x * d.x + d.y * d.y + d.z * d.z;
		};
		static const model_t *carriedModel = nullptr;
		static bool carriedFar = false;		// the game has it on the other side of the portal from your hand

		// Draws it on this side of the portal, or where this side comes out.
		const auto draw = [&](const ModelRenderInfo_t &base, bool beyond) {
			const Vector &to = beyond ? m_VR->m_HeldFarAt : m_VR->m_HeldDrawAt;
			const QAngle *turn = !m_VR->m_HeldDrawTurned ? nullptr
				: beyond ? &m_VR->m_HeldFarAngles : &m_VR->m_HeldDrawAngles;
			DrawAtHand(ecx, renderContext, state, info, base, to, turn, pCustomBoneToWorld);
		};

		if (info.pRenderable == m_VR->m_HeldRenderable)
		{
			carriedAt = info.origin;
			carried = m_VR->m_HeldRenderable;
			carriedModel = info.pModel;
			carriedFar = m_VR->m_HeldPortalValid
				&& squaredTo(info.origin, m_VR->m_HeldFarAt) < squaredTo(info.origin, m_VR->m_HeldDrawAt);
			if (!carriedFar && !m_VR->m_HeldReachesPortal)
				m_VR->m_HeldPortalValid = false;	// back on your side
			return draw(info, carriedFar);
		}
		// The game's second copy of an object that is halfway through a portal: exactly where the portal puts it.
		if (carried == m_VR->m_HeldRenderable && m_VR->m_HeldPortalValid && info.pModel == carriedModel)
		{
			const Vector there = m_VR->m_HeldPortal * carriedAt;
			const bool fromHere = squaredTo(info.origin, there) < 8.0f * 8.0f;
			if (fromHere || squaredTo(m_VR->m_HeldPortal * info.origin, carriedAt) < 8.0f * 8.0f)
				return draw(info, !carriedFar);
		}
		if (carried == m_VR->m_HeldRenderable)
		{
			const Vector apart = info.origin - carriedAt;
			const float squared = apart.x * apart.x + apart.y * apart.y + apart.z * apart.z;
			// Noted once per model in the log, in case a part is still left behind.
			static std::set<std::string> noted;
			if (name && squared < 40.0f * 40.0f && noted.size() < 30 && noted.insert(name).second)
				modLog("mod", "Near the carried object: " + std::string(name) + ", " + std::to_string(sqrtf(squared)));
			if (squared < 1.0f)     // sits exactly on it, so it belongs to it
			{
				ModelRenderInfo_t base = info;
				base.origin = carriedAt;
				return draw(base, carriedFar);
			}
		}
	}

	hkDrawModelExecute.fOriginal(ecx, renderContext, state, info, pCustomBoneToWorld);
}

void Hooks::dPushRenderTargetAndViewport(void *ecx, void *edx, ITexture *pTexture, ITexture *pDepthTexture, int nViewX, int nViewY, int nViewW, int nViewH)
{
	if (m_VR->m_CreatedVRTextures && !m_PushedHud)
	{
		pTexture = m_VR->m_HUDTexture;

		//pTexture = m_VR->m_RightEyeTexture;

		IMatRenderContext *renderContext = m_Game->m_MaterialSystem->GetRenderContext();
		renderContext->ClearBuffers(false, true, true);
		renderContext->Release();

		hkPushRenderTargetAndViewport.fOriginal(ecx, pTexture, pDepthTexture, nViewX, nViewY, nViewW, nViewH);

		renderContext = m_Game->m_MaterialSystem->GetRenderContext();
		renderContext->OverrideAlphaWriteEnable(true, true);
		renderContext->ClearColor4ub(0, 0, 0, 0);
		renderContext->ClearBuffers(true, false);
		renderContext->Release();

		m_VR->m_RenderedHud = true;
		m_PushedHud = true;
	}
	else
	{
		hkPushRenderTargetAndViewport.fOriginal(ecx, pTexture, pDepthTexture, nViewX, nViewY, nViewW, nViewH);
	}
}

void Hooks::dPopRenderTargetAndViewport(void *ecx, void *edx)
{
	if (!m_VR->m_CreatedVRTextures)
		return hkPopRenderTargetAndViewport.fOriginal(ecx);


	m_PushHUDStep = 0;

	if (m_PushedHud)
	{
		IMatRenderContext* renderContext = m_Game->m_MaterialSystem->GetRenderContext();
		renderContext->OverrideAlphaWriteEnable(false, true);
		renderContext->ClearColor4ub(0, 0, 0, 255);
		renderContext->Release();
	}

	hkPopRenderTargetAndViewport.fOriginal(ecx);
}

void __fastcall Hooks::dVGui_Paint(void *ecx, void *edx, int mode)
{
	m_EngineVGui = ecx;
	// Painted into an eye, the HUD ends up small in its top left corner. CaptureHud paints it properly.
	if (m_DrawingEyes && !m_Game->m_VguiSurface->IsCursorVisible())
		return;
	hkVgui_Paint.fOriginal(ecx, mode);
}

// Every vibration the game asks for passes here, gamepad or not (the server sends its own too). In VR the mod plays
// them on the controllers itself and the game keeps quiet: its gamepad rumble can reach the controllers as well,
// doubling everything, ignoring the vibration setting and buzzing on if a looping one was running.
void __fastcall Hooks::dRumbleEffect(void *ecx, void *edx, int userID, int effect, int data, int flags)
{
	if (!m_VR->m_IsVREnabled)
		return hkRumbleEffect.fOriginal(ecx, userID, effect, data, flags);
	// The game only fills the low byte of the last three.
	if (userID == 0)
		m_VR->OnGameRumble(ecx, effect & 0xFF, data & 0xFF, flags & 0xFF);
}

// Paints the HUD into its own texture, which SteamVR shows as a panel (VR::ShowHudPanel).
void Hooks::CaptureHud()
{
	if (!m_EngineVGui || !m_VR->m_HUDTexture || m_Game->m_VguiSurface->IsCursorVisible())
		return;

	IMatRenderContext *context = m_Game->m_MaterialSystem->GetRenderContext();
	int width, height;
	context->GetWindowSize(width, height);
	context->OverrideAlphaWriteEnable(true, true);
	context->ClearColor4ub(0, 0, 0, 0);

	// The game's own functions, through the trampolines of the (never enabled) hooks.
	// The whole texture is cleared, not only the window-sized corner the HUD uses: SteamVR blends in the pixels just
	// past that corner, which showed as a thin line along the panel's right and bottom edges.
	hkPushRenderTargetAndViewport.fOriginal(context, m_VR->m_HUDTexture, nullptr, 0, 0, m_VR->m_RenderWidth, m_VR->m_RenderHeight);
	context->ClearBuffers(true, false);
	hkPopRenderTargetAndViewport.fOriginal(context);
	hkPushRenderTargetAndViewport.fOriginal(context, m_VR->m_HUDTexture, nullptr, 0, 0, width, height);

	m_CapturingHud = true;
	hkVgui_Paint.fOriginal(m_EngineVGui, PAINT_UIPANELS | PAINT_INGAMEPANELS);
	m_CapturingHud = false;

	context->OverrideAlphaWriteEnable(false, true);
	context->ClearColor4ub(0, 0, 0, 255);
	hkPopRenderTargetAndViewport.fOriginal(context);
	context->Release();
	m_VR->m_HudCaptured = true;
}

int Hooks::dIsSplitScreen()
{

	if (m_PushHUDStep == 0)
		++m_PushHUDStep;
	else
		m_PushHUDStep = -999;

	return hkIsSplitScreen.fOriginal();
}

DWORD *Hooks::dPrePushRenderTarget(void *ecx, void *edx, int a2)
{

	if (m_PushHUDStep == 1)
		++m_PushHUDStep;
	else
		m_PushHUDStep = -999;

	return hkPrePushRenderTarget.fOriginal(ecx, a2);
}

Vector* Hooks::dWeapon_ShootPosition(void* ecx, void* edx, Vector* eyePos)
{
	Vector* result = hkWeapon_ShootPosition.fOriginal(ecx, eyePos);

	// Where the game carries objects and starts portal shots from. Only while it does that: many kinds of object
	// share this function, and for players it doubles as where they hear from.
	if (!m_VR->m_OverrideEyeAngles)
		return result;

	const int index = EntityIndex(ecx);
	if (index <= 0 || index >= static_cast<int>(m_Game->m_PlayersVRInfo.size()))
		return result;

	const auto &vrPlayer = m_Game->m_PlayersVRInfo[index];
	if (m_VR->m_IsVREnabled && index == m_Game->m_EngineClient->GetLocalPlayer())
	{
		// With the hand past a portal the game's carry logic, which starts at your head, is left alone.
		VMatrix unused;
		const Vector hand = m_VR->GetRightControllerAbsPos();
		if (!m_VR->PortalBetween(hand, unused))
			*result = hand;
	}
	else if (vrPlayer.isUsingVR)
	{
		*result = vrPlayer.controllerPos;
	}

	return result;
}

void* Hooks::dCWeaponPortalgun_FirePortal(void* ecx, void* edx, bool bPortal2, Vector* pVector) {
	bool wasTrue = m_VR->m_OverrideEyeAngles;

	m_VR->m_OverrideEyeAngles = true;

	auto result = hkCWeaponPortalgun_FirePortal.fOriginal(ecx, bPortal2, pVector);

	// A kick in the gun hand for your own shot (not your co-op partner's).
	void *owner = GetOwner(ecx);
	if (m_VR->m_IsVREnabled && owner && EntityIndex(owner) == m_Game->m_EngineClient->GetLocalPlayer())
		m_VR->Pulse(true, 0.06f, 0.8f);

	if (!wasTrue)
		m_VR->m_OverrideEyeAngles = false;

	return result;
}

bool __fastcall Hooks::dTraceFirePortal(void* ecx, void* edx, const Vector& vTraceStart, const Vector& vDirection, bool bPortal2, int iPlacedBy, void* tr) //trace_tx& tr, Vector& vFinalPosition //  , Vector& vFinalPosition, QAngle& qFinalAngles, int iPlacedBy, bool bTest /*= false*/
{
	Vector vNewTraceStart = vTraceStart;
	Vector vNewDirection = vDirection;

	if (iPlacedBy == 2) {
		int localIndex = m_Game->m_EngineClient->GetLocalPlayer();

		auto owner = GetOwner(ecx);

		if (owner) {
			int index = EntityIndex(owner);

			auto vrPlayer = m_Game->m_PlayersVRInfo[index];

			if (m_VR->m_IsVREnabled && localIndex == index) {
				vNewTraceStart = m_VR->GetRightControllerAbsPos();
				vNewDirection = m_VR->m_RightControllerForward;
				m_VR->ShotThroughPortal(vNewTraceStart, vNewDirection);
			}
			else if (vrPlayer.isUsingVR)
			{
				vNewTraceStart = vrPlayer.controllerPos;
				Vector fwd, rt, up;
				QAngle::AngleVectors(vrPlayer.controllerAngle, &fwd, &rt, &up);
				vNewDirection = fwd;
			}
		}
	}

	return hkTraceFirePortal.fOriginal(ecx, vNewTraceStart, vNewDirection, bPortal2, iPlacedBy, tr);
}

void __fastcall Hooks::dPlayerPortalled(void* ecx, void* edx, void* a2, __int64 a3)
{
	CBaseEntity* pBaseEntity = (CBaseEntity*)ecx;

	QAngle angAbsRotationBefore;
	m_Game->m_EngineClient->GetViewAngles(angAbsRotationBefore);

	hkPlayerPortalled.fOriginal(ecx, a2, a3);

	QAngle angAbsRotationAfter;
	m_Game->m_EngineClient->GetViewAngles(angAbsRotationAfter);

	if (m_VR->m_IsVREnabled && ecx == m_Game->GetClientEntity(m_Game->m_EngineClient->GetLocalPlayer()))
		m_VR->Pulse(false, 0.08f, 0.35f);

	if (angAbsRotationBefore != angAbsRotationAfter) {
		m_VR->m_PortalRotationOffset = angAbsRotationAfter - angAbsRotationBefore;
		m_VR->m_ApplyPortalRotationOffset = true;
	}

	return;
}

int Hooks::dGetModeHeight(void* ecx, void* edx) {
	return m_VR->m_RenderHeight;
}

bool Hooks::dClipTransform(const Vector& point, Vector* pScreen)
{
	return hkClipTransform.fOriginal(point, pScreen);
}

bool Hooks::ScreenTransform(const Vector& point, Vector* pScreen, int width, int height)
{
	bool retval = hkClipTransform.fOriginal(point, pScreen);

	pScreen->x = 0.5f * (pScreen->x + 1.0f) * width;
	pScreen->y = 0.5f * (-pScreen->y + 1.0f) * height;

	return retval;
}

int __fastcall Hooks::dDrawSelf(void* ecx, void* edx, int x, int y, int w, int h, const void* clr, float flApparentZ) {
	// The HUD isn't shown in the headset; what these draws leave there is the game's crosshair, stuck in a corner.
	if (m_VR->m_IsVREnabled && !m_Game->m_VguiSurface->IsCursorVisible() && !m_CapturingHud)
		return 0;

	return hkDrawSelf.fOriginal(ecx, x, y, w, h, clr, flApparentZ);
}

void __cdecl Hooks::dVGui_GetHudBounds(int slot, int& x, int& y, int& w, int& h) {
	if (m_VR->m_IsVREnabled && !m_Game->m_VguiSurface->IsCursorVisible())
	{
		x = y = 0;
		w = m_VR->m_RenderWidth;
		h = m_VR->m_RenderHeight;
	} else {
		hkVGui_GetHudBounds.fOriginal(slot, x, y, w, h);
	}

}

void __cdecl Hooks::dVGui_GetPanelBounds(int slot, int& x, int& y, int& w, int& h) {
	if (m_VR->m_IsVREnabled && !m_Game->m_VguiSurface->IsCursorVisible())
	{
		x = y = 0;
		w = m_VR->m_RenderWidth;
		h = m_VR->m_RenderHeight;
	}
	else {
		hkVGui_GetPanelBounds.fOriginal(slot, x, y, w, h);
	}

}

void __cdecl Hooks::dVGUI_UpdateScreenSpaceBounds(int nNumSplits, int sx, int sy, int sw, int sh) {
	hkVGUI_UpdateScreenSpaceBounds.fOriginal(nNumSplits, sx, sy, m_VR->m_RenderWidth, m_VR->m_RenderHeight);
}

void __cdecl Hooks::dVGui_GetTrueScreenSize(int &w, int &h) {
	w = m_VR->m_RenderWidth;
	h = m_VR->m_RenderHeight;
}

void __fastcall Hooks::dGetScreenSize(void* ecx, void* edx, int& wide, int& tall) {
	//hkGetScreenSize.fOriginal(ecx, wide, tall);
	wide = m_VR->m_RenderWidth;
	tall = m_VR->m_RenderHeight;
}

void __cdecl Hooks::dGetHudSize(int& w, int& h) {
	w = m_VR->m_RenderWidth;
	h = m_VR->m_RenderHeight;
}

void __fastcall Hooks::dPush2DView(void* ecx, void* edx, IMatRenderContext* pRenderContext, const CViewSetup& view, int nFlags, ITexture* pRenderTarget, void* frustumPlanes) {
	m_PushedHud = false;

	return hkPush2DView.fOriginal(ecx, pRenderContext, view, nFlags, pRenderTarget, frustumPlanes);
}

void __fastcall Hooks::dRender(void* ecx, void* edx, vrect_t* rect) {

	return hkRender.fOriginal(ecx, rect);
}

void __fastcall Hooks::dSetBounds(void* ecx, void* edx, int x, int y, int w, int h) {

	hkSetBounds.fOriginal(ecx, x, y, m_VR->m_RenderWidth, m_VR->m_RenderHeight);
}

void __fastcall Hooks::dSetSize(void* ecx, void* edx, int wide, int tall) {
	hkSetSize.fOriginal(ecx, wide, tall);

}

void __fastcall Hooks::dGetClipRect(void* ecx, void* edx, int& x0, int& y0, int& x1, int& y1) {
	hkGetClipRect.fOriginal(ecx, x0, y0, x1, y1);

}

double __fastcall Hooks::dComputeError(void* ecx, void* edx) {
	bool wasTrue = m_VR->m_OverrideEyeAngles;

	m_VR->m_OverrideEyeAngles = true;

	double computedError = hkComputeError.fOriginal(edx);

	if (!wasTrue)
		m_VR->m_OverrideEyeAngles = false;

	return computedError;
}

// The player whose carried object is being moved right now, the object, and whether it is one you aim with
// (a redirection cube). The last two are learnt while the game works out which way the object faces.
static thread_local void *s_Carrier = nullptr;
static thread_local const uint8_t *s_Carried = nullptr;
static thread_local bool s_CarriedIsAimed = false;

// Where the carrying player's hand is and where it points. False when the game's own carry logic should be left
// alone: not a VR player, or the hand is past a portal.
bool Hooks::CarryHand(void *pPlayer, Vector &position, QAngle &angles)
{
	const int index = EntityIndex(pPlayer);
	if (!m_VR->m_IsVREnabled || index <= 0 || index >= static_cast<int>(m_Game->m_PlayersVRInfo.size()))
		return false;

	if (index == m_Game->m_EngineClient->GetLocalPlayer())
	{
		VMatrix unused;
		position = m_VR->GetRightControllerAbsPos();
		angles = m_VR->GetRightControllerAbsAngle();
		return !m_VR->PortalBetween(position, unused);
	}

	const auto &vrPlayer = m_Game->m_PlayersVRInfo[index];
	position = vrPlayer.controllerPos;
	angles = vrPlayer.controllerAngle;
	return vrPlayer.isUsingVR;
}

// Turns a carried object by the difference between where the hand points and where the body faces.
void Hooks::TurnWithHand(void *pPlayer, QAngle &angles)
{
	Vector position;
	QAngle hand;
	if (!CarryHand(pPlayer, position, hand))
		return;

	// The hand's compass heading, which stays steady when it points far up or down.
	Vector forward, right, up;
	QAngle::AngleVectors(hand, &forward, &right, &up);
	const float handYaw = atan2f(forward.y - up.y * forward.z, forward.x - up.x * forward.z);

	// The body's heading, from the player's transform (brought up to date by the game just before this).
	const uint8_t *transform = static_cast<const uint8_t *>(pPlayer) + 0x184;
	const float bodyYaw = atan2f(*reinterpret_cast<const float *>(transform + 16), *reinterpret_cast<const float *>(transform));

	angles.y += (handYaw - bodyYaw) * (180.0f / 3.14159265f);
}

// The game holds an object at a distance that changes with where you look and how your body stands, which in VR
// reads as it drifting to and from your hand. Here it stays a fixed distance along the hand instead.
void __fastcall Hooks::dSetCarryTarget(void *ecx, void *edx, const Vector *position, const QAngle *angles, bool bIsTeleport)
{
	Vector target = *position;
	QAngle facing = *angles;

	Vector hand;
	QAngle pointing;
	if (s_Carrier && CarryHand(s_Carrier, hand, pointing))
	{
		Vector forward, right, up;
		QAngle::AngleVectors(pointing, &forward, &right, &up);

		const float x = target.x - hand.x, y = target.y - hand.y, z = target.z - hand.z;
		const float distance = sqrtf(x * x + y * y + z * z);
		const float along = x * forward.x + y * forward.y + z * forward.z;
		// The game's own target lies out in front of the hand. It doesn't when you look elsewhere, or when the
		// object is on the far side of a portal.
		const bool ahead = distance > 0.1f && distance < 250.0f && along > distance * 0.7f;

		// The object's size (its collision radius), so big things are held further out than small ones.
		float radius = s_Carried ? *reinterpret_cast<const float *>(s_Carried + 0x10C) : 34.0f;
		if (!(radius > 8.0f && radius < 80.0f))
			radius = 34.0f;
		float held = (std::max)(radius + m_VR->m_HeldObjectGap, 8.0f);
		if (ahead)
			held = (std::min)(held, distance);	// closer only when the game pulled it in, for a wall in the way
		const Vector inHand(hand.x + forward.x * held, hand.y + forward.y * held, hand.z + forward.z * held);

		// The portal the object is going through, kept while it is on the far side.
		static thread_local const uint8_t *portalObject = nullptr;
		static thread_local VMatrix portal;
		if (portalObject != s_Carried)
			portalObject = nullptr;
		VMatrix found;
		const bool reaches = s_Carried && m_VR->PortalBetween(inHand, found, m_VR->m_HeldEntity);
		if (reaches)
		{
			portal = found;
			portalObject = s_Carried;
		}

		// Where the object really is, from its transform.
		Vector object = inHand;
		if (s_Carried)
		{
			const float *transform = reinterpret_cast<const float *>(s_Carried + 0x184);
			object = Vector(transform[3], transform[7], transform[11]);
		}
		const auto squaredTo = [&object](const Vector &point) {
			const Vector d = point - object;
			return d.x * d.x + d.y * d.y + d.z * d.z;
		};

		const Vector farSide = portalObject ? portal * inHand : inHand;
		const bool beyond = portalObject && squaredTo(farSide) < squaredTo(inHand);
		if (!beyond && !reaches)
			portalObject = nullptr;

		if (beyond || reaches || ahead || squaredTo(inHand) < 100.0f * 100.0f)
		{
			target = beyond ? farSide : inHand;
			if (beyond)
				facing = TransformAnglesToWorldSpace(facing, portal.As3x4());

			// A redirection cube sends the laser exactly where the hand points.
			if (s_CarriedIsAimed)
			{
				facing = QAngle(pointing.x, pointing.y, 0.0f);
				if (beyond)
					facing = TransformAnglesToWorldSpace(facing, portal.As3x4());
			}

			if (EntityIndex(s_Carrier) == m_Game->m_EngineClient->GetLocalPlayer())
			{
				m_CarryDistance = held;
				m_CarryRadius = radius;
				m_CarryAimed = s_CarriedIsAimed;
				m_CarriedServer = s_Carried;
				m_CarryTick = GetTickCount();
			}

			static const uint8_t *logged = nullptr;
			if (s_Carried && s_Carried != logged)
			{
				logged = s_Carried;
				modLog("mod", "Carrying: radius " + std::to_string(radius) + ", game distance "
					+ std::to_string(distance) + ", held at " + std::to_string(held)
					+ (s_CarriedIsAimed ? ", aimed by hand" : ""));
			}
		}
	}

	hkSetCarryTarget.fOriginal(ecx, &target, &facing, bIsTeleport);
}

void* __fastcall Hooks::dCarryAngles(void* ecx, void* edx, QAngle* out, const QAngle* relative, void* pPlayer) {
	void *result = hkCarryAngles.fOriginal(ecx, out, relative, pPlayer);

	// Objects flagged at +0x2049 are already turned from EyeAngles, which is the hand while carrying.
	if (s_Carrier && s_Carrier == pPlayer && !*(static_cast<const uint8_t *>(ecx) + 0x2049))
		TurnWithHand(pPlayer, *out);

	return result;
}

bool __cdecl Hooks::dPreferredCarryAngles(void* entity, void* pPlayer, const void* playerMatrix, QAngle* out) {
	const bool preferred = hkPreferredCarryAngles.fOriginal(entity, pPlayer, playerMatrix, out);

	if (s_Carrier && s_Carrier == pPlayer)
	{
		s_Carried = static_cast<const uint8_t *>(entity);
		// m_iClassname is at +0x60. The only cube with a way of its own to be held is the redirection cube.
		const char *name = *reinterpret_cast<const char *const *>(s_Carried + 0x60);
		s_CarriedIsAimed = preferred && name && !strcmp(name, "prop_weighted_cube");
		if (preferred)
			TurnWithHand(pPlayer, *out);
	}

	return preferred;
}

bool __fastcall Hooks::dUpdateObject(void* ecx, void* edx, void* pPlayer, float flError, bool bIsTeleport) {
	bool wasTrue = m_VR->m_OverrideEyeAngles;

	m_VR->m_OverrideEyeAngles = true;
	s_Carrier = pPlayer;
	s_Carried = nullptr;
	s_CarriedIsAimed = false;

	bool value = hkUpdateObject.fOriginal(ecx, pPlayer, flError, bIsTeleport);

	s_Carrier = nullptr;
	if (!wasTrue)
		m_VR->m_OverrideEyeAngles = false;

	return value;
}

bool __fastcall Hooks::dUpdateObjectVM(void* ecx, void* edx, void* pPlayer, float flError) {
	bool wasTrue = m_VR->m_OverrideEyeAngles;

	m_VR->m_OverrideEyeAngles = true;

	bool value = hkUpdateObjectVM.fOriginal(ecx, pPlayer, flError);

	if (!wasTrue)
		m_VR->m_OverrideEyeAngles = false;

	return value;
}

// This function is apparently not used by Portal 2, remove?
void __fastcall Hooks::dRotateObject(void* ecx, void* edx, void* pPlayer, float fRotAboutUp, float fRotAboutRight, bool bUseWorldUpInsteadOfPlayerUp) {
	bool wasTrue = m_VR->m_OverrideEyeAngles;

	m_VR->m_OverrideEyeAngles = true;

	hkRotateObject.fOriginal(ecx, pPlayer, fRotAboutUp, fRotAboutRight, bUseWorldUpInsteadOfPlayerUp);

	if (!wasTrue)
		m_VR->m_OverrideEyeAngles = false;
}

// This is CPlayerBase, do we also need to hook CPortalPlayer? can the same function be used by both?
// This works for release, but why was it crashing before??? TODO: buy a c++ book...
QAngle& __fastcall Hooks::dEyeAngles(void* ecx, void* edx) {
	if (m_VR->m_OverrideEyeAngles) {
		int localIndex = m_Game->m_EngineClient->GetLocalPlayer();
		int index = EntityIndex(ecx);
		if (index <= 0 || index >= static_cast<int>(m_Game->m_PlayersVRInfo.size()))
			return hkEyeAngles.fOriginal(ecx);

		auto& vrPlayer = m_Game->m_PlayersVRInfo[index];

		if (m_VR->m_IsVREnabled && localIndex == index) {
			return m_VR->GetRightControllerAbsAngleConst();
		}
		else if (vrPlayer.isUsingVR)
		{
			return vrPlayer.controllerAngle;
		}
	}

	return hkEyeAngles.fOriginal(ecx);
}

int __fastcall Hooks::dGetDefaultFOV(void* ecx, void* edx) {
	return m_VR->m_Fov;
}

double __fastcall Hooks::dGetFOV(void* ecx, void* edx) {
	return m_VR->m_Fov;
}

double __fastcall Hooks::dGetViewModelFOV(void* ecx, void* edx) {
	return m_VR->m_Fov;
}