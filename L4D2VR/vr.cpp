#include "vr.h"
#include <chrono>
#include <Windows.h>
#include "sdk.h"
#include "game.h"
#include "hooks.h"
#include "trace.h"
#include <iostream>
#include <fstream>
#include <unordered_map>
#include <string>
#include <filesystem>
#include <thread>
#include <type_traits>
#include <algorithm>
#include <d3d9_vr.h>
#include "menu/settings_panel.h"
#include "mod_log.h"

VR::VR(Game *game) 
{
    m_Game = game;

    char errorString[MAX_STR_LEN];

    vr::HmdError error = vr::VRInitError_None;
    m_System = vr::VR_Init(&error, vr::VRApplication_Scene);

    if (error != vr::VRInitError_None) 
    {
        snprintf(errorString, MAX_STR_LEN, "VR_Init failed: %s", vr::VR_GetVRInitErrorAsEnglishDescription(error));
        Game::errorMsg(errorString);
        return;
    }

    vr::EVRInitError peError = vr::VRInitError_None;

    if (!vr::VRCompositor())
    {
        Game::errorMsg("Compositor initialization failed.");
        return;
    }

    m_Input = vr::VRInput();
    m_System = vr::OpenVRInternal_ModuleContext().VRSystem();

    m_System->GetRecommendedRenderTargetSize(&m_RenderWidth, &m_RenderHeight);
    m_AntiAliasing = 0;

    float l_left = 0.0f, l_right = 0.0f, l_top = 0.0f, l_bottom = 0.0f;
    m_System->GetProjectionRaw(vr::EVREye::Eye_Left, &l_left, &l_right, &l_top, &l_bottom);

    float r_left = 0.0f, r_right = 0.0f, r_top = 0.0f, r_bottom = 0.0f;
    m_System->GetProjectionRaw(vr::EVREye::Eye_Right, &r_left, &r_right, &r_top, &r_bottom);

    float tanHalfFov[2];

    tanHalfFov[0] = std::max({ -l_left, l_right, -r_left, r_right });
    tanHalfFov[1] = std::max({ -l_top, l_bottom, -r_top, r_bottom });

    m_TextureBounds[0].uMin = 0.5f + 0.5f * l_left / tanHalfFov[0];
    m_TextureBounds[0].uMax = 0.5f + 0.5f * l_right / tanHalfFov[0];
    m_TextureBounds[0].vMin = 0.5f - 0.5f * l_bottom / tanHalfFov[1];
    m_TextureBounds[0].vMax = 0.5f - 0.5f * l_top / tanHalfFov[1];

    m_TextureBounds[1].uMin = 0.5f + 0.5f * r_left / tanHalfFov[0];
    m_TextureBounds[1].uMax = 0.5f + 0.5f * r_right / tanHalfFov[0];
    m_TextureBounds[1].vMin = 0.5f - 0.5f * r_bottom / tanHalfFov[1];
    m_TextureBounds[1].vMax = 0.5f - 0.5f * r_top / tanHalfFov[1];

    m_Aspect = tanHalfFov[0] / tanHalfFov[1];
    m_Fov = 2.0f * atan(tanHalfFov[0]) * 360 / (3.14159265358979323846 * 2);

    InstallApplicationManifest("manifest.vrmanifest");
    SetActionManifest("action_manifest.json");

    std::thread configParser(&VR::WaitForConfigUpdate, this);
    configParser.detach();

    while (!g_D3DVR9) 
        Sleep(10);

    g_D3DVR9->GetBackBufferData(&m_VKBackBuffer);
    m_Overlay = vr::VROverlay();
    m_Overlay->CreateOverlay("MenuOverlayKey", "MenuOverlay", &m_MainMenuHandle);
    //m_Overlay->CreateOverlay("HUDOverlayKey", "HUDOverlay", &m_HUDHandle);
    m_Overlay->SetOverlayInputMethod(m_MainMenuHandle, vr::VROverlayInputMethod_Mouse);
   // m_Overlay->SetOverlayInputMethod(m_HUDHandle, vr::VROverlayInputMethod_Mouse);
    m_Overlay->SetOverlayFlag(m_MainMenuHandle, vr::VROverlayFlags_SendVRDiscreteScrollEvents, true);
    //m_Overlay->SetOverlayFlag(m_HUDHandle, vr::VROverlayFlags_SendVRDiscreteScrollEvents, true);

    int windowWidth, windowHeight;
    m_Game->m_MaterialSystem->GetRenderContext()->GetWindowSize(windowWidth, windowHeight);

    //const vr::HmdVector2_t mouseScaleHUD = {windowWidth, windowHeight};
    //m_Overlay->SetOverlayMouseScale(m_HUDHandle, &mouseScaleHUD);

    const vr::HmdVector2_t mouseScaleMenu = {m_RenderWidth, m_RenderHeight};
    m_Overlay->SetOverlayCurvature(m_MainMenuHandle, 0.15f);
    m_Overlay->SetOverlayMouseScale(m_MainMenuHandle, &mouseScaleMenu);

    InitSettingsPanel();
    m_Vgui.Init(m_Game->m_VguiSurface, m_Game->GetInterface("vgui2.dll", "VGUI_Panel009"));

    UpdatePosesAndActions();

    m_IsInitialized = true;
    m_IsVREnabled = true;
}

int VR::SetActionManifest(const char *fileName) 
{
    char currentDir[MAX_STR_LEN];
    GetCurrentDirectory(MAX_STR_LEN, currentDir);
    char path[MAX_STR_LEN];
    sprintf_s(path, MAX_STR_LEN, "%s\\VR\\SteamVRActionManifest\\%s", currentDir, fileName);

    if (m_Input->SetActionManifestPath(path) != vr::VRInputError_None) 
    {
        Game::errorMsg("SetActionManifestPath failed");
    }

    m_Input->GetActionHandle("/actions/main/in/ActivateVR", &m_ActionActivateVR);
    m_Input->GetActionHandle("/actions/main/in/Jump", &m_ActionJump);
    m_Input->GetActionHandle("/actions/main/in/PrimaryAttack", &m_ActionPrimaryAttack);
    m_Input->GetActionHandle("/actions/main/in/Reload", &m_ActionReload);
    m_Input->GetActionHandle("/actions/main/in/Use", &m_ActionUse);
    m_Input->GetActionHandle("/actions/main/in/Walk", &m_ActionWalk);
    m_Input->GetActionHandle("/actions/main/in/Turn", &m_ActionTurn);
    m_Input->GetActionHandle("/actions/main/in/SecondaryAttack", &m_ActionSecondaryAttack);
    m_Input->GetActionHandle("/actions/main/in/NextItem", &m_ActionNextItem);
    m_Input->GetActionHandle("/actions/main/in/PrevItem", &m_ActionPrevItem);
    m_Input->GetActionHandle("/actions/main/in/ResetPosition", &m_ActionResetPosition);
    m_Input->GetActionHandle("/actions/main/in/Crouch", &m_ActionCrouch);
    m_Input->GetActionHandle("/actions/main/in/Flashlight", &m_ActionFlashlight);
    m_Input->GetActionHandle("/actions/main/in/MenuSelect", &m_MenuSelect);
    m_Input->GetActionHandle("/actions/main/in/MenuBack", &m_MenuBack);
    m_Input->GetActionHandle("/actions/main/in/MenuUp", &m_MenuUp);
    m_Input->GetActionHandle("/actions/main/in/MenuDown", &m_MenuDown);
    m_Input->GetActionHandle("/actions/main/in/MenuLeft", &m_MenuLeft);
    m_Input->GetActionHandle("/actions/main/in/MenuRight", &m_MenuRight);
    m_Input->GetActionHandle("/actions/main/in/Spray", &m_Spray);
    m_Input->GetActionHandle("/actions/main/in/Scoreboard", &m_Scoreboard);
    m_Input->GetActionHandle("/actions/main/in/ShowHUD", &m_ShowHUD);
    m_Input->GetActionHandle("/actions/main/in/Pause", &m_Pause);
    m_Input->GetActionHandle("/actions/main/in/MenuClick", &m_MenuClick);

    m_Input->GetActionHandle("/actions/base/out/vibration_left", &m_HapticLeft);
    m_Input->GetActionHandle("/actions/base/out/vibration_right", &m_HapticRight);

    m_Input->GetActionSetHandle("/actions/main", &m_ActionSet);
    m_Input->GetActionSetHandle("/actions/base", &m_BaseActionSet);
    m_ActiveActionSets[0] = {};
    m_ActiveActionSets[0].ulActionSet = m_ActionSet;
    m_ActiveActionSets[1] = {};
    m_ActiveActionSets[1].ulActionSet = m_BaseActionSet;    // the vibration outputs live here

    return 0;
}

void VR::InstallApplicationManifest(const char *fileName)
{
    char currentDir[MAX_STR_LEN];
    GetCurrentDirectory(MAX_STR_LEN, currentDir);
    char path[MAX_STR_LEN];
    sprintf_s(path, MAX_STR_LEN, "%s\\VR\\%s", currentDir, fileName);

    vr::VRApplications()->AddApplicationManifest(path);
}

void VR::SetScreenSizeOverride(bool bState) {
    bool isOverriding = m_Game->m_VguiSurface->IsScreenSizeOverrideActive();

    if (bState && !isOverriding || !bState && isOverriding) {
        int iOldWidth, iOldHeight;
        m_Game->m_VguiSurface->GetScreenSize(iOldWidth, iOldHeight);
        m_Game->m_VguiSurface->ForceScreenSizeOverride(bState, m_RenderWidth, m_RenderHeight);
       /*int x = 0, y = 0, w = m_RenderWidth, h = m_RenderHeight;

        if (m_Game->m_ClientMode->GetViewport())
            m_Game->m_ClientMode->AdjustEngineViewport(x, y, w, h);*/

        if (bState) {
            /*IMatRenderContext* renderContext = m_Game->m_MaterialSystem->GetRenderContext();
            renderContext->Viewport(0, 0, m_RenderWidth, m_RenderHeight);
            renderContext->Release();*/
        }

        m_Game->m_VguiSurface->OnScreenSizeChanged(iOldWidth, iOldHeight);
    }
}

void VR::Update()
{
    if (!m_IsInitialized || !m_Game->m_Initialized)
        return;

    

    if (m_IsVREnabled && g_D3DVR9)
    {
        bool inGame = m_Game->m_EngineClient->IsInGame();

        //SetScreenSizeOverride(inGame);

        // Prevents crashing at menu
        if (!inGame)
        {
            IMatRenderContext *rndrContext = m_Game->m_MaterialSystem->GetRenderContext();
            rndrContext->SetRenderTarget(NULL);
            rndrContext->Release();

            m_Game->m_CachedArmsModel = false;
            m_CreatedVRTextures = false; // Have to recreate textures otherwise some workshop maps won't render
        } 
    }

    SubmitVRTextures();
    UpdatePosesAndActions();
    UpdateTracking();

    // A held object is normally drawn as a copy fixed to your view, so it turned with your head. The real one is
    // carried by your hand.
    if (m_IsVREnabled && m_Game->m_EngineClient->IsInGame())
        m_Game->SetConVar("player_held_object_use_view_model", 0);

    const bool menuOpen = m_Game->m_VguiSurface->IsCursorVisible();
    ObserveMenus();
    if (menuOpen) {
        HideVignette();
        HideAimDot();
        HideWallFade();
        m_RoomScaleHasReference = false;
        ReleaseHeldCommands();      // input stops here, so nothing may stay pressed
        StopGameRumble();
        // the settings panel sits in front of the menu, so a controller pointing at it wins
        if (!ProcessSettingsInput())
            ProcessMenuInput();
    } else {
        ProcessInput();
        // A looping effect must not outlive its level.
        if (m_Game->m_EngineClient->IsInGame())
            PlayGameRumble();
        else
            StopGameRumble();
    }
    UpdateSettingsPanel(menuOpen);
}

void VR::CreateVRTextures()
{
    int windowWidth, windowHeight;

    IMatRenderContext* rndrContext = m_Game->m_MaterialSystem->GetRenderContext();
    rndrContext->GetWindowSize(windowWidth, windowHeight);
    rndrContext->Release();


    m_Game->m_MaterialSystem->isGameRunning = false;
    m_Game->m_MaterialSystem->BeginRenderTargetAllocation();
    m_Game->m_MaterialSystem->isGameRunning = true;

    m_CreatingTextureID = Texture_LeftEye;
    m_LeftEyeTexture = m_Game->m_MaterialSystem->CreateNamedRenderTargetTextureEx("leftEye0", m_RenderWidth, m_RenderHeight, RT_SIZE_NO_CHANGE, m_Game->m_MaterialSystem->GetBackBufferFormat(), MATERIAL_RT_DEPTH_SEPARATE, TEXTUREFLAGS_NOMIP);
    
    m_CreatingTextureID = Texture_RightEye;
    m_RightEyeTexture = m_Game->m_MaterialSystem->CreateNamedRenderTargetTextureEx("rightEye0", m_RenderWidth, m_RenderHeight, RT_SIZE_NO_CHANGE, m_Game->m_MaterialSystem->GetBackBufferFormat(), MATERIAL_RT_DEPTH_SEPARATE, TEXTUREFLAGS_NOMIP);

    m_CreatingTextureID = Texture_HUD;
    m_HUDTexture = m_Game->m_MaterialSystem->CreateNamedRenderTargetTextureEx("vrHUD", m_RenderWidth, m_RenderHeight, RT_SIZE_NO_CHANGE, m_Game->m_MaterialSystem->GetBackBufferFormat(), MATERIAL_RT_DEPTH_SHARED, TEXTUREFLAGS_NOMIP);
    
    m_CreatingTextureID = Texture_Blank;
    m_BlankTexture = m_Game->m_MaterialSystem->CreateNamedRenderTargetTextureEx("blankTexture", 512, 512, RT_SIZE_NO_CHANGE, m_Game->m_MaterialSystem->GetBackBufferFormat(), MATERIAL_RT_DEPTH_SHARED, TEXTUREFLAGS_NOMIP);
    
    m_CreatingTextureID = Texture_None;

    m_Game->m_MaterialSystem->EndRenderTargetAllocation();

    m_CreatedVRTextures = true;
}

namespace
{
    // SteamVR draws on the same Vulkan queue as DXVK. Without the full GPU wait, DXVK's submission thread has to
    // be held off while SteamVR uses it.
    struct QueueGuard
    {
        const bool locked;
        explicit QueueGuard(bool lock) : locked(lock) { if (locked) g_D3DVR9->LockSubmissionQueue(); }
        ~QueueGuard() { if (locked) g_D3DVR9->UnlockSubmissionQueue(); }
    };
}

void VR::HideHudPanel()
{
    if (m_HudOverlay != vr::k_ulOverlayHandleInvalid)
        m_Overlay->HideOverlay(m_HudOverlay);
}

void VR::ShowHudPanel()
{
    if (!m_HudCaptured || m_VrMenu != GameMenu::None || m_Game->m_VguiSurface->IsCursorVisible())
        return HideHudPanel();

    if (m_HudOverlay == vr::k_ulOverlayHandleInvalid)
    {
        if (m_Overlay->CreateOverlay("HudPanelOverlayKey", "HudPanelOverlay", &m_HudOverlay) != vr::VROverlayError_None)
        {
            m_HudOverlay = vr::k_ulOverlayHandleInvalid;
            return;
        }
        // Fixed to the head, a little below where you look.
        const vr::HmdMatrix34_t inFront = { 1, 0, 0, 0,   0, 1, 0, -0.12f,   0, 0, 1, -1.5f };
        m_Overlay->SetOverlayTransformTrackedDeviceRelative(m_HudOverlay, vr::k_unTrackedDeviceIndex_Hmd, &inFront);
        m_Overlay->SetOverlayWidthInMeters(m_HudOverlay, 1.6f);
    }

    // The HUD is laid out for the game window, so only that corner of the texture is used.
    int windowWidth, windowHeight;
    IMatRenderContext *context = m_Game->m_MaterialSystem->GetRenderContext();
    context->GetWindowSize(windowWidth, windowHeight);
    context->Release();
    const vr::VRTextureBounds_t bounds{ 0, 0, (float)windowWidth / m_RenderWidth, (float)windowHeight / m_RenderHeight };
    m_Overlay->SetOverlayTexelAspect(m_HudOverlay, 1.0f);
    m_Overlay->SetOverlayTextureBounds(m_HudOverlay, &bounds);
    m_Overlay->SetOverlayTexture(m_HudOverlay, &m_VKHUD.m_VRTexture);
    m_Overlay->ShowOverlay(m_HudOverlay);
}

void VR::SubmitVRTextures()
{
    if (!m_RenderedNewFrame)
    {
        if (!m_BlankTexture)
            CreateVRTextures();

        const QueueGuard queue(m_FastSubmit);
        HideHudPanel();
        if (m_VrMenu != GameMenu::Main && !vr::VROverlay()->IsOverlayVisible(m_MainMenuHandle))
            RepositionOverlays();

        // The VR main menu stands in for the game's: its flat picture stays hidden, the headset gets black.
        if (m_VrMenu == GameMenu::Main)
        {
            vr::VROverlay()->HideOverlay(m_MainMenuHandle);
            vr::VRCompositor()->Submit(vr::Eye_Left, &m_VKBlankTexture.m_VRTexture, NULL, vr::Submit_Default);
            vr::VRCompositor()->Submit(vr::Eye_Right, &m_VKBlankTexture.m_VRTexture, NULL, vr::Submit_Default);
            return;
        }

        vr::VRTextureBounds_t bounds{ 0, 0, 1, 1 };
        if (m_Game->m_EngineClient->IsInGame())
        {
            // menu only renders to the window portion of the texture. Until we figure out a proper fix,
            // as a workaround only show that portion of the texture
            int windowWidth, windowHeight;
            IMatRenderContext* rndrContext = m_Game->m_MaterialSystem->GetRenderContext();
            rndrContext->GetWindowSize(windowWidth, windowHeight);
            rndrContext->Release();

            bounds.uMax = (float)windowWidth / m_RenderWidth;
            bounds.vMax = (float)windowHeight / m_RenderHeight;
            vr::VROverlay()->SetOverlayTexelAspect(m_MainMenuHandle, bounds.vMax / bounds.uMax);
        }
        else
            vr::VROverlay()->SetOverlayTexelAspect(m_MainMenuHandle, 1.0f);

        vr::VROverlay()->SetOverlayTextureBounds(m_MainMenuHandle, &bounds);
        vr::VROverlay()->SetOverlayTexture(m_MainMenuHandle, &m_VKBackBuffer.m_VRTexture);
        vr::VROverlay()->ShowOverlay(m_MainMenuHandle);
        //vr::VROverlay()->HideOverlay(m_HUDHandle);

        //if (!m_Game->m_EngineClient->IsInGame())
        {
            vr::VRCompositor()->Submit(vr::Eye_Left, &m_VKBlankTexture.m_VRTexture, NULL, vr::Submit_Default);
            vr::VRCompositor()->Submit(vr::Eye_Right, &m_VKBlankTexture.m_VRTexture, NULL, vr::Submit_Default);
        }

        return;
    }
    const QueueGuard queue(m_FastSubmit);
    vr::VROverlay()->HideOverlay(m_MainMenuHandle);

    //vr::VROverlay()->SetOverlayTexture(m_HUDHandle, &m_VKHUD.m_VRTexture);

    if (m_Game->m_VguiSurface->IsCursorVisible())
    {
        // We're in the pause menu
        //vr::VROverlay()->ShowOverlay(m_HUDHandle);
    }

    vr::VRCompositor()->Submit(vr::Eye_Left, &m_VKLeftEye.m_VRTexture, &(m_TextureBounds)[0], vr::Submit_Default);
    vr::VRCompositor()->Submit(vr::Eye_Right, &m_VKRightEye.m_VRTexture, &(m_TextureBounds)[1], vr::Submit_Default);
    ShowHudPanel();
    m_HudCaptured = false;

    m_RenderedNewFrame = false;
}

void VR::GetPoseData(vr::TrackedDevicePose_t &poseRaw, TrackedDevicePoseData &poseOut)
{
    if (poseRaw.bPoseIsValid) 
    {
        vr::HmdMatrix34_t mat = poseRaw.mDeviceToAbsoluteTracking;
        Vector pos;
        Vector vel;
        QAngle ang;
        QAngle angvel;
        pos.x = -mat.m[2][3];
        pos.y = -mat.m[0][3];
        pos.z = mat.m[1][3];
        ang.x = asin(mat.m[1][2]) * (180.0 / 3.141592654);
        ang.y = atan2f(mat.m[0][2], mat.m[2][2]) * (180.0 / 3.141592654);
        ang.z = atan2f(-mat.m[1][0], mat.m[1][1]) * (180.0 / 3.141592654);
        vel.x = -poseRaw.vVelocity.v[2];
        vel.y = -poseRaw.vVelocity.v[0];
        vel.z = poseRaw.vVelocity.v[1];
        angvel.x = -poseRaw.vAngularVelocity.v[2] * (180.0 / 3.141592654);
        angvel.y = -poseRaw.vAngularVelocity.v[0] * (180.0 / 3.141592654);
        angvel.z = poseRaw.vAngularVelocity.v[1] * (180.0 / 3.141592654);

        poseOut.TrackedDevicePos = pos;
        poseOut.TrackedDeviceVel = vel;
        poseOut.TrackedDeviceAng = ang;
        poseOut.TrackedDeviceAngVel = angvel;
    }
}

void VR::RepositionOverlays()
{
    vr::TrackedDevicePose_t hmdPose = m_Poses[vr::k_unTrackedDeviceIndex_Hmd];
    vr::HmdMatrix34_t hmdMat = hmdPose.mDeviceToAbsoluteTracking;
    Vector hmdPosition = { hmdMat.m[0][3], hmdMat.m[1][3], hmdMat.m[2][3] };
    Vector hmdForward = { -hmdMat.m[0][2], 0, -hmdMat.m[2][2] };

    int windowWidth, windowHeight;
    m_Game->m_MaterialSystem->GetRenderContext()->GetWindowSize(windowWidth, windowHeight);

    vr::HmdMatrix34_t menuTransform = 
    {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 1.0f,
        0.0f, 0.0f, 1.0f, 1.0f
    };

    vr::ETrackingUniverseOrigin trackingOrigin = vr::VRCompositor()->GetTrackingSpace();

    // Reposition main menu overlay
    float renderWidth = m_VKBackBuffer.m_VulkanData.m_nWidth;
    float renderHeight = m_VKBackBuffer.m_VulkanData.m_nHeight;

    float widthRatio = windowWidth / renderWidth;
    float heightRatio = windowHeight / renderHeight;
    menuTransform.m[0][0] *= widthRatio;
    menuTransform.m[1][1] *= heightRatio;

    hmdForward[1] = 0;
    VectorNormalize(hmdForward);

    Vector menuDistance = hmdForward * 3;
    Vector menuNewPos = menuDistance + hmdPosition;

    menuTransform.m[0][3] = menuNewPos.x;
    menuTransform.m[1][3] = menuNewPos.y - 0.25;
    menuTransform.m[2][3] = menuNewPos.z;

    float xScale = menuTransform.m[0][0];
    float hmdRotationDegrees = atan2f(hmdMat.m[0][2], hmdMat.m[2][2]);

    menuTransform.m[0][0] *= cos(hmdRotationDegrees);
    menuTransform.m[0][2] = sin(hmdRotationDegrees);
    menuTransform.m[2][0] = -sin(hmdRotationDegrees) * xScale;
    menuTransform.m[2][2] *= cos(hmdRotationDegrees);

    vr::VROverlay()->SetOverlayTransformAbsolute(m_MainMenuHandle, trackingOrigin, &menuTransform);
    vr::VROverlay()->SetOverlayWidthInMeters(m_MainMenuHandle, 1.5 * (1.0 / heightRatio));

    // Reposition HUD overlay
    /*vr::HmdMatrix34_t hudTransform =
    {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    };

    Vector hudDistance = hmdForward * m_HudDistance;
    Vector hudNewPos = hudDistance + hmdPosition;

    hudTransform.m[0][3] = hudNewPos.x;
    hudTransform.m[1][3] = hudNewPos.y - 0.25;
    hudTransform.m[2][3] = hudNewPos.z;

    hudTransform.m[0][0] *= cos(hmdRotationDegrees);
    hudTransform.m[0][2] = sin(hmdRotationDegrees);
    hudTransform.m[2][0] = -sin(hmdRotationDegrees);
    hudTransform.m[2][2] *= cos(hmdRotationDegrees);

    vr::VROverlay()->SetOverlayTransformAbsolute(m_HUDHandle, trackingOrigin, &hudTransform);
    vr::VROverlay()->SetOverlayWidthInMeters(m_HUDHandle, m_HudSize);*/
}

void VR::GetPoses() 
{
    vr::TrackedDevicePose_t hmdPose = m_Poses[vr::k_unTrackedDeviceIndex_Hmd];

    vr::TrackedDeviceIndex_t leftControllerIndex = m_System->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
    vr::TrackedDeviceIndex_t rightControllerIndex = m_System->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);

    if (m_LeftHanded)
        std::swap(leftControllerIndex, rightControllerIndex);

    GetPoseData(hmdPose, m_HmdPose);

    // A controller that is off or asleep has no index: keep its last pose instead of reading past the array.
    if (leftControllerIndex < vr::k_unMaxTrackedDeviceCount)
        GetPoseData(m_Poses[leftControllerIndex], m_LeftControllerPose);
    if (rightControllerIndex < vr::k_unMaxTrackedDeviceCount)
        GetPoseData(m_Poses[rightControllerIndex], m_RightControllerPose);
}

void VR::UpdatePosesAndActions() 
{
    vr::VRCompositor()->WaitGetPoses(m_Poses, vr::k_unMaxTrackedDeviceCount, NULL, 0);
    m_Input->UpdateActionState(m_ActiveActionSets, sizeof(vr::VRActiveActionSet_t), 2);
}

void VR::GetViewParameters() 
{
    vr::HmdMatrix34_t eyeToHeadLeft = m_System->GetEyeToHeadTransform(vr::Eye_Left);
    vr::HmdMatrix34_t eyeToHeadRight = m_System->GetEyeToHeadTransform(vr::Eye_Right);
    m_EyeToHeadTransformPosLeft.x = eyeToHeadLeft.m[0][3];
    m_EyeToHeadTransformPosLeft.y = eyeToHeadLeft.m[1][3];
    m_EyeToHeadTransformPosLeft.z = eyeToHeadLeft.m[2][3];

    m_EyeToHeadTransformPosRight.x = eyeToHeadRight.m[0][3];
    m_EyeToHeadTransformPosRight.y = eyeToHeadRight.m[1][3];
    m_EyeToHeadTransformPosRight.z = eyeToHeadRight.m[2][3];
}

bool VR::PressedDigitalAction(vr::VRActionHandle_t &actionHandle, bool checkIfActionChanged)
{
    vr::InputDigitalActionData_t digitalActionData;
    vr::EVRInputError result = m_Input->GetDigitalActionData(actionHandle, &digitalActionData, sizeof(digitalActionData), vr::k_ulInvalidInputValueHandle);
    
    if (result == vr::VRInputError_None)
    {
        if (checkIfActionChanged)
            return digitalActionData.bState && digitalActionData.bChanged;
        else
            return digitalActionData.bState;
    }

    return false;
}

bool VR::GetAnalogActionData(vr::VRActionHandle_t &actionHandle, vr::InputAnalogActionData_t &analogDataOut)
{
    vr::EVRInputError result = m_Input->GetAnalogActionData(actionHandle, &analogDataOut, sizeof(analogDataOut), vr::k_ulInvalidInputValueHandle);

    if (result == vr::VRInputError_None)
        return true;

    return false;
}

void VR::ProcessMenuInput()
{
    //vr::VROverlayHandle_t currentOverlay = m_Game->m_EngineClient->IsInGame() ? m_HUDHandle : m_MainMenuHandle;
    vr::VROverlayHandle_t currentOverlay = m_MainMenuHandle;

    // Check if left or right hand controller is pointing at the overlay
    const bool isHoveringOverlay = CheckOverlayIntersectionForController(currentOverlay, vr::TrackedControllerRole_LeftHand) ||
                                   CheckOverlayIntersectionForController(currentOverlay, vr::TrackedControllerRole_RightHand);

    // Overlays can't process action inputs if the laser is active, so
    // only activate laser if a controller is pointing at the overlay
    if (isHoveringOverlay)
    {
        vr::VROverlay()->SetOverlayFlag(currentOverlay, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);

        int windowWidth, windowHeight;
        m_Game->m_MaterialSystem->GetRenderContext()->GetWindowSize(windowWidth, windowHeight);

        vr::VREvent_t vrEvent;
        while (vr::VROverlay()->PollNextOverlayEvent(currentOverlay, &vrEvent, sizeof(vrEvent)))
        {
            INPUT input;
            switch (vrEvent.eventType)
            {
            case vr::VREvent_MouseMove:
            {
                float laserX = vrEvent.data.mouse.x;
                float laserY = vrEvent.data.mouse.y;

                if (m_Game->m_EngineClient->IsInGame())
                {
                    laserY -= (m_RenderHeight - windowHeight);
                    laserY = windowHeight - laserY;
                }
                else // main menu (uses render sized texture)
                {
                    laserX = (laserX / m_RenderWidth) * windowWidth;
                    laserY = ((-laserY + m_RenderHeight) / m_RenderHeight) * windowHeight;
                }

                m_Game->m_VguiInput->SetCursorPos(laserX, laserY);
                break;
            }

            case vr::VREvent_MouseButtonDown:
                // Don't allow holding down the mouse down in the pause menu. The resume button can be clicked before
                // the MouseButtonUp event is polled, which causes issues with the overlay.
                if (currentOverlay == m_MainMenuHandle)
                {
                    input.type = INPUT_MOUSE;
                    input.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                    SendInput(1, &input, sizeof(INPUT));
                }
                break;

            case vr::VREvent_MouseButtonUp:
                /*if (currentOverlay == m_HUDHandle)
                {
                    input.type = INPUT_MOUSE;
                    input.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                    SendInput(1, &input, sizeof(INPUT));
                }*/
                input.type = INPUT_MOUSE;
                input.mi.dwFlags = MOUSEEVENTF_LEFTUP;
                SendInput(1, &input, sizeof(INPUT));
                break;

            case vr::VREvent_ScrollDiscrete:
                m_Game->m_VguiInput->InternalMouseWheeled((int)vrEvent.data.scroll.ydelta);
                break;
            }
        }
    }
    else
    {
        vr::VROverlay()->SetOverlayFlag(currentOverlay, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);
        
        if (PressedDigitalAction(m_MenuSelect, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_RETURN;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
        if (PressedDigitalAction(m_MenuBack, true) || PressedDigitalAction(m_Pause, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_ESCAPE;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
        if (PressedDigitalAction(m_MenuUp, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_UP;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
        if (PressedDigitalAction(m_MenuDown, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_DOWN;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
        if (PressedDigitalAction(m_MenuLeft, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_LEFT;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
        if (PressedDigitalAction(m_MenuRight, true))
        {
            INPUT input {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_RIGHT;
            SendInput(1, &input, sizeof(INPUT));
            input.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &input, sizeof(INPUT));
        }
    }
}

// A held button as a console command: sent once when it goes down and once when it comes up, so the keyboard
// and mouse are not overruled every frame.
void VR::HoldCommand(HeldButton button, bool down)
{
    static const char *const kNames[Held_Count] = { "attack", "attack2", "jump", "duck", "use", "reload" };
    const unsigned int bit = 1u << button;
    if (down == ((m_HeldCommands & bit) != 0))
        return;
    m_HeldCommands ^= bit;
    m_Game->ClientCmd_Unrestricted((std::string(down ? "+" : "-") + kNames[button]).c_str());
}

void VR::ReleaseHeldCommands()
{
    for (int i = 0; i < Held_Count; ++i)
        HoldCommand(static_cast<HeldButton>(i), false);
}

// The controller button bound to a game command, named as SteamVR names it ("A", "Right Trigger"). Null if none.
const char *VR::HintButton(const std::string &command)
{
    std::string name = command.substr(command.find_first_not_of("+-") == std::string::npos ? 0 : command.find_first_not_of("+-"));
    for (char &c : name)                    // hints write both "+use" and "Use"
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    vr::VRActionHandle_t action = vr::k_ulInvalidActionHandle;
    if (name == "attack") action = m_LeftHanded ? m_ActionReload : m_ActionPrimaryAttack;
    else if (name == "attack2") action = m_LeftHanded ? m_ActionCrouch : m_ActionSecondaryAttack;
    else if (name == "reload") action = m_LeftHanded ? m_ActionPrimaryAttack : m_ActionReload;
    else if (name == "duck") action = m_LeftHanded ? m_ActionSecondaryAttack : m_ActionCrouch;
    else if (name == "use") action = m_ActionUse;
    else if (name == "jump") action = m_ActionJump;
    else if (name == "forward" || name == "back" || name == "moveleft" || name == "moveright") action = m_ActionWalk;

    vr::VRInputValueHandle_t origins[vr::k_unMaxActionOriginCount] = {};
    if (!m_Input || action == vr::k_ulInvalidActionHandle
        || m_Input->GetActionOrigins(m_ActionSet, action, origins, vr::k_unMaxActionOriginCount) != vr::VRInputError_None
        || origins[0] == vr::k_ulInvalidInputValueHandle)
    {
        if (!name.empty() && m_HintButtons.emplace(name, "").second)      // say so once
            modLog("mod", "Hint for '" + command + "': no controller button, keeping the key");
        return nullptr;
    }

    char part[128] = {}, hand[128] = {};
    m_Input->GetOriginLocalizedName(origins[0], part, sizeof(part), vr::VRInputString_InputSource);
    m_Input->GetOriginLocalizedName(origins[0], hand, sizeof(hand), vr::VRInputString_Hand);
    std::string label = part;
    const size_t suffix = label.rfind(" Button");
    if (suffix != std::string::npos)
        label.erase(suffix);
    if (label.empty())
        return nullptr;
    // "A" says enough; a trigger or grip needs to say which.
    if (label.size() > 2 && std::strstr(hand, "Left"))
        label = "Left " + label;
    else if (label.size() > 2 && std::strstr(hand, "Right"))
        label = "Right " + label;

    std::string &kept = m_HintButtons[name];       // the game holds on to the pointer
    if (kept != label)
        kept = label;
    return kept.c_str();
}

void VR::Pulse(bool gunHandOnly, float seconds, float strength)
{
    const float amplitude = std::clamp(strength * m_HapticStrength, 0.0f, 1.0f);
    static float logged = -1.0f;
    if (logged != m_HapticStrength)
        modLog("mod", "Vibration setting: " + std::to_string(logged = m_HapticStrength));
    if (!m_Input || m_HapticStrength < 0.01f || amplitude <= 0.0f)
        return;
    // Longer than the game's rumble steps: one of the mod's own kicks, which those steps must not cut off.
    if (seconds > 0.02f)
        m_EventPulseEnd = std::chrono::steady_clock::now()
            + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(seconds));
    const auto send = [&](vr::VRActionHandle_t action) {
        m_Input->TriggerHapticVibrationAction(action, 0.0f, seconds, 120.0f, amplitude, vr::k_ulInvalidInputValueHandle);
    };
    if (!gunHandOnly || m_LeftHanded)
        send(m_HapticLeft);
    if (!gunHandOnly || !m_LeftHanded)
        send(m_HapticRight);
}

// Feedback for the mod's own menus, in the hand that is using them. Follows the vibration setting.
void VR::MenuPulse(int hand, float seconds, float strength)
{
    const float amplitude = std::clamp(strength * m_HapticStrength, 0.0f, 1.0f);
    if (!m_Input || m_HapticStrength < 0.01f || amplitude <= 0.0f)
        return;
    // A new vibration replaces the one playing. Choosing something often puts a new item under the pointer on the
    // very next frame, whose light tap then cut the firm one short.
    const int side = hand ? 1 : 0;
    const auto now = std::chrono::steady_clock::now();
    if (now < m_MenuPulseEnd[side] && amplitude < m_MenuPulseStrength[side])
        return;
    m_MenuPulseStrength[side] = amplitude;
    m_MenuPulseEnd[side] = now
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(seconds));
    m_Input->TriggerHapticVibrationAction(hand ? m_HapticRight : m_HapticLeft, 0.0f, seconds, 120.0f, amplitude,
        vr::k_ulInvalidInputValueHandle);
}

namespace
{
    // How the game stores its patterns (CRumbleEffects in client.dll): per effect the strength of both gamepad
    // motors, ten samples a second.
    constexpr int kRumbleEffects = 28, kRumbleSamples = 30;
    constexpr int kPatternStride = 0xF4, kLeftMotor = 0x78, kRightMotor = 0xF0, kSampleCount = 0x168;
}

// The game asked for a vibration. Keeps track of it the way the game would for a gamepad.
void VR::OnGameRumble(const void *table, int effect, int data, int flags)
{
    constexpr int kStop = 0x1, kLoop = 0x2, kRestart = 0x4, kUpdateScale = 0x8, kOnlyOne = 0x10,
        kRandomScale = 0x20, kInitialScale = 0x40;
    if (effect < 0 || effect >= kRumbleEffects)
        return;
    if (effect == 0)                    // stop everything
        return StopGameRumble();

    const std::lock_guard<std::mutex> lock(m_RumbleLock);
    m_RumbleTable = static_cast<const uint8_t *>(table);

    static bool logged[kRumbleEffects] = {};
    if (!logged[effect])
    {
        logged[effect] = true;
        modLog("mod", "Game rumble: effect " + std::to_string(effect) + ", flags " + std::to_string(flags));
    }

    RumbleChannel *same = nullptr, *target = &m_Rumble[0];
    for (RumbleChannel &channel : m_Rumble)
    {
        if (channel.effect == effect)
            same = &channel;
        // a free channel, or else the one that has been playing longest
        if (target->effect && (!channel.effect || channel.start < target->start))
            target = &channel;
    }

    if (flags & kStop)
    {
        if (same)
            same->effect = 0;
        return;
    }
    if (flags & kUpdateScale)
    {
        if (same)
            same->scale = data * 0.01f;
        return;
    }
    if (same && (flags & kOnlyOne))
        return;
    if (same && (flags & kRestart))
        target = same;

    target->effect = effect;
    target->loop = (flags & kLoop) != 0;
    target->scale = (flags & kInitialScale) ? data * 0.01f
        : (flags & kRandomScale) ? 0.1f + 0.9f * (rand() / static_cast<float>(RAND_MAX)) : 1.0f;
    target->start = std::chrono::steady_clock::now();
}

void VR::StopGameRumble()
{
    const std::lock_guard<std::mutex> lock(m_RumbleLock);
    for (RumbleChannel &channel : m_Rumble)
        channel.effect = 0;
}

void VR::PlayGameRumble()
{
    float strength = 0.0f;
    {
        const std::lock_guard<std::mutex> lock(m_RumbleLock);
        const auto now = std::chrono::steady_clock::now();
        for (RumbleChannel &channel : m_Rumble)
        {
            if (!channel.effect || !m_RumbleTable)
                continue;
            const int pattern = channel.effect * kPatternStride;
            const int count = *reinterpret_cast<const int *>(m_RumbleTable + pattern + kSampleCount);
            int sample = static_cast<int>(std::chrono::duration<float>(now - channel.start).count() * 10.0f);
            if (count <= 0 || count > kRumbleSamples)
            {
                channel.effect = 0;
                continue;
            }
            if (sample >= count)
            {
                if (!channel.loop)
                {
                    channel.effect = 0;
                    continue;
                }
                channel.start = now;
                sample = 0;
            }
            const float left = reinterpret_cast<const float *>(m_RumbleTable + pattern + kLeftMotor)[sample];
            const float right = reinterpret_cast<const float *>(m_RumbleTable + pattern + kRightMotor)[sample];
            const float motors = (std::max)(left, right) * channel.scale;
            if (std::isfinite(motors))
                strength = (std::max)(strength, motors);
        }
    }
    // Soft effects stay in the hand with the gun, heavy ones are felt in both. The faintest tails of a pattern are
    // left out: on VR controllers they are a constant tickle.
    if (strength >= 0.05f && std::chrono::steady_clock::now() >= m_EventPulseEnd)
        Pulse(strength < 0.6f, 0.02f, strength);
}

// Ducking in real life ducks in the game. Your standing height is the highest the headset has been since the
// last recentre.
bool VR::UpdatePhysicalCrouch()
{
    if (!m_PhysicalCrouch || !m_6DOF || !m_Poses[vr::k_unTrackedDeviceIndex_Hmd].bPoseIsValid)
        return m_PhysicallyCrouched = false;

    const float height = m_HmdPose.TrackedDevicePos.z;
    m_StandingHeight = (std::max)(m_StandingHeight, height);
    const float drop = m_StandingHeight - height;
    // Two thresholds, so hovering at the edge doesn't flicker.
    if (drop > m_CrouchDepth)
        m_PhysicallyCrouched = m_CrouchCompensating = true;
    else if (drop < m_CrouchDepth - 0.1f)
        m_PhysicallyCrouched = false;
    return m_PhysicallyCrouched;
}

void VR::ProcessInput()
{
    if (!m_IsVREnabled)
        return;

    //vr::VROverlay()->SetOverlayFlag(m_HUDHandle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);

    typedef std::chrono::duration<float, std::milli> duration;
    auto currentTime = std::chrono::steady_clock::now();
    duration elapsed = currentTime - m_PrevFrameTime;
    float deltaTime = elapsed.count();
    m_PrevFrameTime = currentTime;

    vr::InputAnalogActionData_t analogActionData;

    if (GetAnalogActionData(m_ActionTurn, analogActionData))
    {
        if (m_SnapTurning)
        {
            if (!m_PressedTurn && analogActionData.x > 0.5)
            {
                m_RotationOffset.y -= m_SnapTurnAngle;
                m_PressedTurn = true;
            }
            else if (!m_PressedTurn && analogActionData.x < -0.5)
            {
                m_RotationOffset.y += m_SnapTurnAngle;
                m_PressedTurn = true;
            }
            else if (analogActionData.x < 0.3 && analogActionData.x > -0.3)
                m_PressedTurn = false;
        }
        // Smooth turning
        else
        {
            float deadzone = 0.2;
            // smoother turning
            float xNormalized = (abs(analogActionData.x) - deadzone) / (1 - deadzone);
            if (analogActionData.x > deadzone)
            {
                m_RotationOffset.y -= m_TurnSpeed * deltaTime * xNormalized;
            }
            if (analogActionData.x < -deadzone)
            {
                m_RotationOffset.y += m_TurnSpeed * deltaTime * xNormalized;
            }
        }

        // Wrap from 0 to 360
        m_RotationOffset.y -= 360 * std::floor(m_RotationOffset.y / 360);
    }

    // Turn the camera upright again after a portal tilted it. Independent of the frame rate.
    if (m_RotationOffset.x != 0.0f || m_RotationOffset.z != 0.0f)
    {
        const float speed = std::clamp(m_CameraUprightRecoverySpeed, 0.01f, 1.0f);
        const float keep = powf(1.0f - speed, (std::min)(deltaTime, 100.0f) / 11.1f);
        m_RotationOffset.x *= keep;
        m_RotationOffset.z *= keep;
        if (std::fabs(m_RotationOffset.x) < 0.05f) m_RotationOffset.x = 0;
        if (std::fabs(m_RotationOffset.z) < 0.05f) m_RotationOffset.z = 0;
    }

    vr::InputAnalogActionData_t walkData;
    float walkAmount = 0.0f;
    if (GetAnalogActionData(m_ActionWalk, walkData))
        walkAmount = (std::min)(1.0f, sqrtf(walkData.x * walkData.x + walkData.y * walkData.y));
    UpdateVignette(walkAmount < 0.15f ? 0.0f : walkAmount);
    m_WalkStickActive = walkAmount >= 0.15f;
    UpdateWallFade();

    // Left-handed: the gun's trigger and grip move to the left hand, reload and crouch take their places.
    // Read through the actions already bound there, so custom bindings keep working.
    vr::VRActionHandle_t &fireBlue = m_LeftHanded ? m_ActionReload : m_ActionPrimaryAttack;
    vr::VRActionHandle_t &fireOrange = m_LeftHanded ? m_ActionCrouch : m_ActionSecondaryAttack;
    vr::VRActionHandle_t &reload = m_LeftHanded ? m_ActionPrimaryAttack : m_ActionReload;
    vr::VRActionHandle_t &crouch = m_LeftHanded ? m_ActionSecondaryAttack : m_ActionCrouch;

    HoldCommand(Held_Attack, PressedDigitalAction(fireBlue));
    HoldCommand(Held_Attack2, PressedDigitalAction(fireOrange));
    HoldCommand(Held_Jump, PressedDigitalAction(m_ActionJump));
    const bool duckedForReal = UpdatePhysicalCrouch();      // every frame, also while the button is held
    HoldCommand(Held_Duck, PressedDigitalAction(crouch) || duckedForReal);
    HoldCommand(Held_Use, PressedDigitalAction(m_ActionUse));
    HoldCommand(Held_Reload, PressedDigitalAction(reload));

    // Co-op gesture: a wave straight away. The gesture wheel would be drawn on the HUD, which the headset
    // doesn't show.
    if (PressedDigitalAction(m_Scoreboard, true))
        m_Game->ClientCmd_Unrestricted("taunt smallWave");

    if (PressedDigitalAction(m_ActionPrevItem, true))
    {
        m_Game->ClientCmd_Unrestricted("invprev");
    }
    else if (PressedDigitalAction(m_ActionNextItem, true))
    {
        m_Game->ClientCmd_Unrestricted("invnext");
    }

    if (PressedDigitalAction(m_ActionResetPosition, true))
    {
        ResetPosition();
    }

    if (PressedDigitalAction(m_ActionFlashlight, true))
    {
        m_Game->ClientCmd_Unrestricted("impulse 100");
    }

    if (PressedDigitalAction(m_Spray, true))
    {
        m_Game->ClientCmd_Unrestricted("impulse 201");
    }
    
    /*bool isControllerVertical = m_RightControllerAngAbs.x > 60 || m_RightControllerAngAbs.x < -45;
    if ((PressedDigitalAction(m_ShowHUD) || PressedDigitalAction(m_Scoreboard) || isControllerVertical || m_HudAlwaysVisible)
        && m_RenderedHud)
    {
        if (!vr::VROverlay()->IsOverlayVisible(m_HUDHandle) || m_HudAlwaysVisible)
            RepositionOverlays();

        if (PressedDigitalAction(m_Scoreboard))
            m_Game->ClientCmd_Unrestricted("+showscores");
        else
            m_Game->ClientCmd_Unrestricted("-showscores");

        vr::VROverlay()->ShowOverlay(m_HUDHandle);
    }
    else
    {
        vr::VROverlay()->HideOverlay(m_HUDHandle);
    }*/

    m_RenderedHud = false;

    if (PressedDigitalAction(m_Pause, true))
    {
        m_Game->ClientCmd_Unrestricted("gameui_activate");
        RepositionOverlays();
    }
}

VMatrix VR::VMatrixFromHmdMatrix(const vr::HmdMatrix34_t &hmdMat)
{
    // VMatrix has a different implicit coordinate system than HmdMatrix34_t, but this function does not convert between them
    VMatrix vMat(
        hmdMat.m[0][0], hmdMat.m[1][0], hmdMat.m[2][0], 0.0f,
        hmdMat.m[0][1], hmdMat.m[1][1], hmdMat.m[2][1], 0.0f,
        hmdMat.m[0][2], hmdMat.m[1][2], hmdMat.m[2][2], 0.0f,
        hmdMat.m[0][3], hmdMat.m[1][3], hmdMat.m[2][3], 1.0f
    );

    return vMat;
}

vr::HmdMatrix34_t VR::VMatrixToHmdMatrix(const VMatrix &vMat)
{
    vr::HmdMatrix34_t hmdMat = {0};

    hmdMat.m[0][0] = vMat.m[0][0];
    hmdMat.m[1][0] = vMat.m[0][1];
    hmdMat.m[2][0] = vMat.m[0][2];

    hmdMat.m[0][1] = vMat.m[1][0];
    hmdMat.m[1][1] = vMat.m[1][1];
    hmdMat.m[2][1] = vMat.m[1][2];

    hmdMat.m[0][2] = vMat.m[2][0];
    hmdMat.m[1][2] = vMat.m[2][1];
    hmdMat.m[2][2] = vMat.m[2][2];

    hmdMat.m[0][3] = vMat.m[3][0];
    hmdMat.m[1][3] = vMat.m[3][1];
    hmdMat.m[2][3] = vMat.m[3][2];

    return hmdMat;
}

vr::HmdMatrix34_t VR::GetControllerTipMatrix(vr::ETrackedControllerRole controllerRole)
{
    vr::VRInputValueHandle_t inputValue = vr::k_ulInvalidInputValueHandle;

    if (controllerRole == vr::TrackedControllerRole_RightHand)
    {
        m_Input->GetInputSourceHandle("/user/hand/right", &inputValue);
    }
    else if (controllerRole == vr::TrackedControllerRole_LeftHand)
    {
        m_Input->GetInputSourceHandle("/user/hand/left", &inputValue);
    }

    if (inputValue != vr::k_ulInvalidInputValueHandle)
    {
        char buffer[vr::k_unMaxPropertyStringSize];

        m_System->GetStringTrackedDeviceProperty(vr::VRSystem()->GetTrackedDeviceIndexForControllerRole(controllerRole), vr::Prop_RenderModelName_String, 
                                                 buffer, vr::k_unMaxPropertyStringSize);

        vr::RenderModel_ControllerMode_State_t controllerState = {0};
        vr::RenderModel_ComponentState_t componentState = {0};

        if (vr::VRRenderModels()->GetComponentStateForDevicePath(buffer, vr::k_pch_Controller_Component_Tip, inputValue, &controllerState, &componentState))
        {
            return componentState.mTrackingToComponentLocal;
        }
    }

    // Not a hand controller role or tip lookup failed, return identity
    const vr::HmdMatrix34_t identity = 
    {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    };

    return identity;
}

// Where a controller points: the same ray SteamVR's own laser would use.
bool VR::ControllerRay(vr::ETrackedControllerRole role, float origin[3], float direction[3])
{
    const vr::TrackedDeviceIndex_t device = m_System->GetTrackedDeviceIndexForControllerRole(role);
    if (device == vr::k_unTrackedDeviceIndexInvalid || !m_Poses[device].bPoseIsValid)
        return false;

    VMatrix controller = VMatrixFromHmdMatrix(m_Poses[device].mDeviceToAbsoluteTracking);
    VMatrix tip = VMatrixFromHmdMatrix(GetControllerTipMatrix(role));
    tip.MatrixMul(controller, controller);
    for (int i = 0; i < 3; ++i)
    {
        origin[i] = controller.m[3][i];
        direction[i] = -controller.m[2][i];
    }
    return true;
}

// The trigger of one hand (0 left, 1 right) on a menu. The right hand can also use A.
bool VR::TriggerHeld(int hand)
{
    vr::VRInputValueHandle_t source = vr::k_ulInvalidInputValueHandle;
    m_Input->GetInputSourceHandle(hand ? "/user/hand/right" : "/user/hand/left", &source);
    auto held = [&](vr::VRActionHandle_t action) {
        vr::InputDigitalActionData_t data;
        return m_Input->GetDigitalActionData(action, &data, sizeof(data), source) == vr::VRInputError_None && data.bState;
    };
    // the game's own trigger actions too, for custom bindings that do not know "Menu Click" yet
    return held(m_MenuClick) || (hand && (held(m_ActionPrimaryAttack) || held(m_MenuSelect)));
}

bool VR::CheckOverlayIntersectionForController(vr::VROverlayHandle_t overlayHandle, vr::ETrackedControllerRole controllerRole)
{
    vr::TrackedDeviceIndex_t deviceIndex = m_System->GetTrackedDeviceIndexForControllerRole(controllerRole);

    if (deviceIndex == vr::k_unTrackedDeviceIndexInvalid)
        return false;

    vr::TrackedDevicePose_t &controllerPose = m_Poses[deviceIndex];

    if (!controllerPose.bPoseIsValid)
        return false;

    VMatrix controllerVMatrix = VMatrixFromHmdMatrix(controllerPose.mDeviceToAbsoluteTracking);
    VMatrix tipVMatrix        = VMatrixFromHmdMatrix(GetControllerTipMatrix(controllerRole));
    tipVMatrix.MatrixMul(controllerVMatrix, controllerVMatrix);

    vr::VROverlayIntersectionParams_t  params  = {0};
    vr::VROverlayIntersectionResults_t results = {0};

    params.eOrigin    = vr::VRCompositor()->GetTrackingSpace();
    params.vSource    = { controllerVMatrix.m[3][0],  controllerVMatrix.m[3][1],  controllerVMatrix.m[3][2]};
    params.vDirection = {-controllerVMatrix.m[2][0], -controllerVMatrix.m[2][1], -controllerVMatrix.m[2][2]};

    return m_Overlay->ComputeOverlayIntersection(overlayHandle, &params, &results);
}

QAngle VR::GetRightControllerAbsAngle()
{
    return m_RightControllerAngAbs;
}

QAngle& VR::GetRightControllerAbsAngleConst()
{
    return m_RightControllerAngAbs;
}

Vector VR::GetRightControllerAbsPos(Vector eyePosition)
{
    Vector offset = eyePosition;

    if (offset.x == 0 && offset.y == 0 && offset.z == 0) {
        /*int playerIndex = m_Game->m_EngineClient->GetLocalPlayer();
        C_BasePlayer* localPlayer = (C_BasePlayer*)m_Game->GetClientEntity(playerIndex);
        if (!localPlayer)
            return {0, 0, 0};

        offset = localPlayer->EyePosition();*/

        offset = m_SetupOrigin;
    }

    Vector position = offset + m_RightControllerPosRel + GetHeadOffset() + Vector(0, 0, m_CrouchLift) + m_GunPush;

    return position;
}

Vector VR::GetRecommendedViewmodelAbsPos(Vector eyePosition)
{
    Vector viewmodelPos = GetRightControllerAbsPos(eyePosition);
    viewmodelPos -= m_ViewmodelForward * m_ViewmodelPosOffset.x;
    viewmodelPos -= m_ViewmodelRight * m_ViewmodelPosOffset.y;
    viewmodelPos -= m_ViewmodelUp * m_ViewmodelPosOffset.z;

    return viewmodelPos;
}

QAngle VR::GetRecommendedViewmodelAbsAngle()
{
    QAngle result{};

    QAngle::VectorAngles(m_ViewmodelForward, m_ViewmodelUp, result);

    return result;
}

void VR::UpdateHMDAngles() {
    QAngle hmdAngLocal = m_HmdPose.TrackedDeviceAng;

    //hmdAngLocal += m_RotationOffset;
    hmdAngLocal.x += m_RotationOffset.x;
    hmdAngLocal.y += m_RotationOffset.y;
    hmdAngLocal.z += m_RotationOffset.z;

    //hmdAngLocal.Normalize();

    QAngle::AngleVectors(hmdAngLocal, &m_HmdForward, &m_HmdRight, &m_HmdUp);

    //hmdAngLocal.x = (hmdAngLocal.x > 180 ? 180)
    hmdAngLocal.Normalize();

    m_HmdAngAbs = hmdAngLocal;
}

void VR::ResetPosition()
{
    m_RoomScaleLeftover = Vector(0, 0, 0);
    m_Center = m_HmdPose.TrackedDevicePos;
    m_StandingHeight = m_Center.z;
}

void VR::UpdateTracking()
{
    GetPoses();

    int playerIndex = m_Game->m_EngineClient->GetLocalPlayer();
    C_BasePlayer* localPlayer = (C_BasePlayer*)m_Game->GetClientEntity(playerIndex);
    if (!localPlayer)
    {
        HideAimDot();
        HideVignette();
        HideWallFade();
        m_RoomScaleLeftover = Vector(0, 0, 0);
        m_GunPush = Vector(0, 0, 0);
        return;
    }

    // HMD tracking
    Vector hmdPosLocal = m_HmdPose.TrackedDevicePos;
    // Not while the VR pause menu is up: the player cannot move then, so re-centring would drag the paused world
    // along with your head.
    if (IsRoomScaleDriving() && m_VrMenu != GameMenu::Pause)
    {
        m_Center.x = hmdPosLocal.x;
        m_Center.y = hmdPosLocal.y;
    }
    Vector hmdPosCentered = hmdPosLocal - m_Center;

    m_HmdPosRelativeRaw = hmdPosCentered;


    Vector hmdPosCorrected = hmdPosCentered;
    VectorPivotXY(hmdPosCorrected, { 0, 0, 0 }, m_RotationOffset.y);
    
    UpdateHMDAngles();

    m_HmdPosRelative = hmdPosCorrected * m_VRScale;

    // Roomscale setup
    /*Vector cameraMovingDirection = m_Center - m_SetupOriginPrev;
    Vector cameraToPlayer = m_HmdPosAbsPrev - m_SetupOriginPrev;
    cameraMovingDirection.z = 0;
    cameraToPlayer.z = 0;
    float cameraFollowing = DotProduct(cameraMovingDirection, cameraToPlayer);
    float cameraDistance = VectorLength(cameraToPlayer);

    if (localPlayer->m_hGroundEntity != -1 && localPlayer->m_vecVelocity.IsZero())
        m_RoomscaleActive = true;

    // TODO: Get roomscale to work while using thumbstick
    if ((cameraFollowing < 0 && cameraDistance > 1) || (m_PushingThumbstick))
        m_RoomscaleActive = false;*/

    // Check if camera is clipping inside wall
    /*CGameTrace trace;
    Ray_t ray;
    CTraceFilterSkipNPCsAndPlayers tracefilter((IHandleEntity*)localPlayer, 0);

    Vector extendedHmdPos = m_HmdPosAbs - m_SetupOrigin;
    VectorNormalize(extendedHmdPos);
    extendedHmdPos = m_HmdPosAbs + (extendedHmdPos * 10);
    ray.Init(m_SetupOrigin, extendedHmdPos);

    m_Game->m_EngineTrace->TraceRay(ray, STANDARD_TRACE_MASK, &tracefilter, &trace);
    if (trace.fraction < 1 && trace.fraction > 0)
    {
        Vector distanceInsideWall = trace.endpos - extendedHmdPos;
        m_CameraAnchor += distanceInsideWall;
        m_HmdPosAbs = m_CameraAnchor - Vector(0, 0, 64) + m_HmdPosLocalInWorld;
    }

    // Reset camera if it somehow gets too far
    m_SetupOriginToHMD = m_HmdPosAbs - m_SetupOrigin;
    if (VectorLength(m_SetupOriginToHMD) > 150)
        ResetPosition();

    m_HmdPosAbsPrev = m_HmdPosAbs;
    m_SetupOriginPrev = m_SetupOrigin;*/

    GetViewParameters();
    m_Ipd = m_EyeToHeadTransformPosRight.x * 2;
    m_EyeZ = m_EyeToHeadTransformPosRight.z;

    // Hand tracking
    Vector leftControllerPosLocal = m_LeftControllerPose.TrackedDevicePos;
    QAngle leftControllerAngLocal = m_LeftControllerPose.TrackedDeviceAng;

    Vector rightControllerPosLocal = m_RightControllerPose.TrackedDevicePos;
    QAngle rightControllerAngLocal = m_RightControllerPose.TrackedDeviceAng;


    Vector hmdToController = rightControllerPosLocal - hmdPosLocal;
    //Vector rightControllerPosCorrected = hmdPosCorrected + hmdToController;

    // When using stick turning, pivot the controllers around the HMD
    VectorPivotXY(hmdToController, { 0, 0, 0 }, m_RotationOffset.y);

    m_RightControllerPosRel = hmdToController * m_VRScale;

    //rightControllerAngLocal += m_RotationOffset;
    rightControllerAngLocal.x += m_RotationOffset.x;
    rightControllerAngLocal.y += m_RotationOffset.y;
    rightControllerAngLocal.z += m_RotationOffset.z;

    // Wrap angle from -180 to 180
    //rightControllerAngLocal.Normalize();

    QAngle::AngleVectors(leftControllerAngLocal, &m_LeftControllerForward, &m_LeftControllerRight, &m_LeftControllerUp);
    QAngle::AngleVectors(rightControllerAngLocal, &m_RightControllerForward, &m_RightControllerRight, &m_RightControllerUp);

    const float offset = -30;

    // Adjust controller angle downward
    m_LeftControllerForward = VectorRotate(m_LeftControllerForward, m_LeftControllerRight, offset);
    m_LeftControllerUp = VectorRotate(m_LeftControllerUp, m_LeftControllerRight, offset);

    m_RightControllerForward = VectorRotate(m_RightControllerForward, m_RightControllerRight, offset);
    m_RightControllerUp = VectorRotate(m_RightControllerUp, m_RightControllerRight, offset);

    // controller angles
    QAngle::VectorAngles(m_LeftControllerForward, m_LeftControllerUp, m_LeftControllerAngAbs);
    QAngle::VectorAngles(m_RightControllerForward, m_RightControllerUp, m_RightControllerAngAbs);
    m_RightControllerAngAbs.Normalize();

    PositionAngle viewmodelOffset = PositionAngle{ {8, 0, 1}, {0,0,0} };   // Portal 2 gun in the hand, measured in the headset

    // Apply both hardcoded and custom (from config) viewmodel offsets here:
    m_ViewmodelPosOffset = viewmodelOffset.position + m_ViewmodelPosCustomOffset;
    m_ViewmodelAngOffset = viewmodelOffset.angle + m_ViewmodelAngCustomOffset;

    m_ViewmodelForward = m_RightControllerForward;
    m_ViewmodelUp = m_RightControllerUp;
    m_ViewmodelRight = m_RightControllerRight;

    // Viewmodel yaw offset
    m_ViewmodelForward = VectorRotate(m_ViewmodelForward, m_ViewmodelUp, m_ViewmodelAngOffset.y);
    m_ViewmodelRight = VectorRotate(m_ViewmodelRight, m_ViewmodelUp, m_ViewmodelAngOffset.y);

    // Viewmodel pitch offset
    m_ViewmodelForward = VectorRotate(m_ViewmodelForward, m_ViewmodelRight, m_ViewmodelAngOffset.x);
    m_ViewmodelUp = VectorRotate(m_ViewmodelUp, m_ViewmodelRight, m_ViewmodelAngOffset.x);

    // Viewmodel roll offset
    m_ViewmodelRight = VectorRotate(m_ViewmodelRight, m_ViewmodelForward, m_ViewmodelAngOffset.z);
    m_ViewmodelUp = VectorRotate(m_ViewmodelUp, m_ViewmodelForward, m_ViewmodelAngOffset.z);

    UpdateCrouchCompensation(localPlayer);
    if (m_VrMenu == GameMenu::None)
        UpdateEventHaptics(localPlayer);
    UpdateGunCollision(localPlayer);
    UpdateHeldObject(localPlayer);
    UpdateAim(localPlayer);
}

namespace
{
    // For the server's trace: skip only the player. The other filter asks entities what they are through the
    // client's method layout, which the server's entities don't share.
    class CTraceFilterSkipOne : public CTraceFilter
    {
    public:
        CTraceFilterSkipOne(IHandleEntity *passEntity) : CTraceFilter(passEntity, 0) {}
        bool ShouldHitEntity(IHandleEntity *entity, int contentsMask) override { return entity != m_pPassEnt; }
    };

    // The same, but blind to the level's own brushes.
    class CTraceFilterEntitiesSkipOne : public CTraceFilterSkipOne
    {
    public:
        using CTraceFilterSkipOne::CTraceFilterSkipOne;
        TraceType GetTraceType() const override { return TraceType::TRACE_ENTITIES_ONLY; }
    };

    // For the server's trace while you carry something: its copy of that object lags behind yours, so it could
    // turn up in front of the hand and count as a wall.
    template <class Base> class CTraceFilterSkipCarried : public Base
    {
    public:
        CTraceFilterSkipCarried(IHandleEntity *passEntity, const void *carried) : Base(passEntity), m_pCarried(carried) {}
        bool ShouldHitEntity(IHandleEntity *entity, int contentsMask) override
        {
            return entity != m_pCarried && Base::ShouldHitEntity(entity, contentsMask);
        }
    private:
        const void *m_pCarried;
    };
}

// ---------------------------------------------------------------- Gun against walls
// The controller can go where the gun can't. When it does, everything that starts at the controller (the gun, its
// laser and your shots) is held out in front of the wall, and slides along it as you move.
namespace
{
    // What the gun goes through: you, the thing you carry and your co-op partner. They are recognised by address,
    // because asking an entity what it is (IsNPC, IsPlayer) can't be trusted here: it may have let doors through.
    class CTraceFilterGun : public CTraceFilter
    {
    public:
        CTraceFilterGun(void *player, void *partner, void *held)
            : CTraceFilter((IHandleEntity*)player, 0), m_pPartner(partner), m_pHeld(held) {}
        bool Ignores(void *entity) const
        {
            return entity && (entity == m_pPassEnt || entity == m_pPartner || entity == m_pHeld);
        }
        bool ShouldHitEntity(IHandleEntity *entity, int contentsMask) override { return !Ignores(entity); }
    private:
        void *m_pPartner, *m_pHeld;
    };

    constexpr unsigned int kGunSolidMask = 0x200400B;   // MASK_SOLID
    constexpr float kHandRadius = 1.5f;

    // The outline of the gun: the outermost vertices of v_portalgun in its idle pose, in the model's own space
    // (forward, left, up). The last one is down the middle, for thin things that slip between the claws.
    const Vector kGunPoints[] = {
        {4.3f, 3.6f, -0.2f},  {2.8f, 2.8f, 0.8f},   {2.7f, 1.5f, 3.0f},   {2.7f, -1.8f, 0.7f},  {2.2f, -0.7f, 2.2f},
        {4.1f, -2.6f, -0.4f}, {28.1f, 6.4f, -1.9f}, {9.3f, 2.8f, 4.7f},   {27.8f, -6.4f, -2.3f}, {25.7f, -3.5f, 7.7f},
        {25.9f, -5.7f, 7.5f}, {29.8f, 5.2f, -0.9f}, {29.4f, -5.5f, -1.6f}, {28.8f, -3.6f, 7.3f}, {6.8f, -0.4f, 5.3f},
        {25.7f, -1.1f, 7.5f}, {5.4f, -2.4f, 3.2f},  {29.8f, -3.1f, 6.1f}, {8.4f, 4.4f, 1.7f},   {6.4f, 1.7f, 5.0f},
        {5.5f, 3.1f, 3.4f},   {24.0f, 0.0f, 2.0f},
    };
}

// What blocks the gun. Like TraceBody, this also asks the server, where parts of doors are the only solid ones.
// A server hit where the client has your carried cube or co-op partner in the way is dropped.
void VR::TraceGun(const Ray_t &ray, void *localPlayer, void *held, CGameTrace &trace)
{
    // Co-op has two players, in the first entity slots.
    void *partner = nullptr;
    for (int i = 1; i <= 2; ++i)
    {
        void *other = m_Game->GetClientEntity(i);
        if (other && other != localPlayer)
            partner = other;
    }
    CTraceFilterGun filter(localPlayer, partner, held);
    Ray_t copy = ray;
    m_Game->m_EngineTrace->TraceRay(copy, kGunSolidMask, &filter, &trace);

    if (!m_Game->m_EngineTraceServer || !m_ServerPlayer || GetTickCount() - m_ServerPlayerTick > 500)
        return;
    // In a moving elevator the server's walls run ahead of what you see, which made the gun jitter. Use only the
    // client's then. (Turning collision off altogether let the gun go through things and jump back.)
    if (GetTickCount() - m_VerticalMoveTick < 250)
        return;
    const void *carried = held ? Hooks::m_CarriedServer.load() : nullptr;
    CTraceFilterSkipCarried<CTraceFilterSkipOne> serverFilter((IHandleEntity*)m_ServerPlayer, carried);
    CGameTrace server;
    m_Game->m_EngineTraceServer->TraceRay(copy, kGunSolidMask, &serverFilter, &server);

    // A door may only block players (player clip), like the check for your head counts. Ask that of objects only,
    // so the level's invisible player walls don't stop the gun.
    CTraceFilterSkipCarried<CTraceFilterEntitiesSkipOne> objectFilter((IHandleEntity*)m_ServerPlayer, carried);
    CGameTrace object;
    m_Game->m_EngineTraceServer->TraceRay(copy, kGunSolidMask | 0x10000, &objectFilter, &object);
    if (!object.startsolid && (server.startsolid || object.fraction < server.fraction))
        server = object;

    if (server.startsolid || server.fraction >= trace.fraction)
        return;

    CTraceFilterSkipOne anything((IHandleEntity*)localPlayer);
    CGameTrace client;
    m_Game->m_EngineTrace->TraceRay(copy, kGunSolidMask, &anything, &client);
    const Vector apart = client.endpos - server.endpos;
    if (filter.Ignores(client.m_pEnt) && DotProduct(apart, apart) < 16.0f * 16.0f)
        return;
    trace = server;
}

QAngle TransformAnglesToWorldSpace(const QAngle& angles, const matrix3x4_t& parentMatrix);

void VR::UpdateHeldObject(void *localPlayer)
{
    void *held = Hooks::GetHeldObject ? Hooks::GetHeldObject(localPlayer) : nullptr;

    // The game's faster way of drawing models skips the hook that moves it, so leave that off while carrying.
    static bool fastPathOff = false;
    if ((held != nullptr) != fastPathOff)
    {
        fastPathOff = held != nullptr;
        m_Game->SetConVar("cl_modelfastpath", fastPathOff ? 0 : 1);
        m_Game->SetConVar("cl_tlucfastpath", fastPathOff ? 0 : 1);     // see-through parts, like a cube's glass
    }

    m_HeldRenderable = nullptr;
    m_HeldEntity = held;
    if (!held)
        m_HeldPortalValid = false;
    // Only while the server's carry code (yours: single player or hosting) is holding it out in front of the hand.
    if (!held || GetTickCount() - Hooks::m_CarryTick > 200)
        return;

    const Vector hand = GetRightControllerAbsPos();
    const QAngle pointing = GetRightControllerAbsAngle();
    Vector forward, right, up;
    QAngle::AngleVectors(pointing, &forward, &right, &up);
    Vector at = hand + forward * Hooks::m_CarryDistance.load();

    VMatrix unused;
    if (PortalBetween(hand, unused))
        return;

    VMatrix portal;
    m_HeldReachesPortal = PortalBetween(at, portal, held);
    if (m_HeldReachesPortal)
    {
        m_HeldPortal = portal;
        m_HeldPortalValid = true;
    }

    // Not into walls.
    const float half = std::clamp(Hooks::m_CarryRadius * 0.5f, 6.0f, 18.0f);
    Ray_t ray;
    ray.Init(hand, at, Vector(-half, -half, -half), Vector(half, half, half));
    CGameTrace trace;
    TraceGun(ray, localPlayer, held, trace);
    if (!m_HeldReachesPortal && !trace.startsolid && trace.fraction < 1.0f)
        at = trace.endpos;      // the wall behind a portal is no wall

    m_HeldDrawAt = at;
    m_HeldDrawTurned = Hooks::m_CarryAimed;
    m_HeldDrawAngles = QAngle(pointing.x, pointing.y, 0.0f);
    if (m_HeldPortalValid)
    {
        m_HeldFarAt = m_HeldPortal * at;
        m_HeldFarAngles = TransformAnglesToWorldSpace(m_HeldDrawAngles, m_HeldPortal.As3x4());
    }
    m_HeldRenderable = static_cast<uint8_t *>(held) + 4;    // C_BaseEntity's IClientRenderable
}

void VR::UpdateGunCollision(void *localPlayer)
{
    m_GunPush = Vector(0, 0, 0);    // so the positions below are the controller's own
    if (!m_GunCollision || !m_6DOF)
        return;
    // C_BasePlayer::GetActiveWeapon. Empty hands go where they like.
    if (!(*(int(__thiscall**)(void*))(*(uintptr_t*)localPlayer + 968))(localPlayer))
        return;

    const Vector hand = GetRightControllerAbsPos();

    // Where each point of the gun is, seen from the hand. Same placement as GetRecommendedViewmodelAbsPos.
    constexpr int count = sizeof(kGunPoints) / sizeof(kGunPoints[0]);
    Vector points[count];
    VMatrix unused;
    if (PortalBetween(hand, unused))
        return;
    for (int i = 0; i < count; ++i)
    {
        points[i] = m_ViewmodelForward * (kGunPoints[i].x - m_ViewmodelPosOffset.x)
            + m_ViewmodelRight * (-kGunPoints[i].y - m_ViewmodelPosOffset.y)
            + m_ViewmodelUp * (kGunPoints[i].z - m_ViewmodelPosOffset.z);
        // A gun reaching into a portal goes through the wall the portal is on.
        if (PortalBetween(hand + points[i], unused))
            return;
    }

    void *held = Hooks::GetHeldObject ? Hooks::GetHeldObject(localPlayer) : nullptr;
    Vector push(0, 0, 0);
    CGameTrace trace;

    // Is the hand itself behind a wall, seen from your head?
    const Vector head = GetViewOrigin(m_SetupOrigin);
    if (!PortalBetween(head, unused))
    {
        const Vector mins(-kHandRadius, -kHandRadius, -kHandRadius), maxs(kHandRadius, kHandRadius, kHandRadius);
        Ray_t ray;
        // Your head can lean into a door or past it, and a check starting there finds nothing. So first go from your
        // body, which the game keeps out of solid things, toward your head, and start where that stops.
        const Vector body = m_SetupOrigin + Vector(0, 0, m_HmdPosRelative.z);
        Vector from = head;
        ray.Init(body, head, mins, maxs);
        TraceGun(ray, localPlayer, held, trace);
        if (!trace.startsolid && trace.fraction < 1.0f)
            from = trace.endpos;
        ray.Init(from, hand, mins, maxs);
        TraceGun(ray, localPlayer, held, trace);
        if (!trace.startsolid && trace.fraction < 1.0f)
            push = trace.endpos - hand;
    }

    // Does part of the gun stick into one? Back the gun out along the wall's normal. Again for corners.
    for (int pass = 0; pass < 3; ++pass)
    {
        bool moved = false;
        for (const Vector &point : points)
        {
            const Vector from = hand + push;
            const Vector end = from + point;
            Ray_t ray;
            ray.Init(from, end);
            TraceGun(ray, localPlayer, held, trace);
            if (trace.startsolid || trace.fraction >= 1.0f)
                continue;

            const Vector normal = trace.plane.normal;
            const float depth = DotProduct(trace.endpos - end, normal);
            if (depth <= 0.05f)
                continue;
            push = push + normal * depth;
            moved = true;
        }
        if (!moved)
            break;
    }

    m_GunPush = push;
}

Vector VR::GetViewAngle()
{
    return Vector( m_HmdAngAbs.x, m_HmdAngAbs.y, m_HmdAngAbs.z );
}

// While you duck for real the game lowers its eyes as well. Give that drop back, or the view goes down twice.
void VR::UpdateCrouchCompensation(const void *localPlayer)
{
    constexpr float kStandingEyes = 64.0f, kDuckDrop = 36.0f;
    m_CrouchLift = 0.0f;
    if (!m_CrouchCompensating || !localPlayer)
        return;
    const Vector &feet = *reinterpret_cast<const Vector *>(static_cast<const uint8_t *>(localPlayer) + 0x12C);
    const float eyes = m_SetupOrigin.z - feet.z;
    if (eyes < 0.0f || eyes > 100.0f)       // not a sensible reading: leave the view alone
        return;
    m_CrouchLift = std::clamp(kStandingEyes - eyes, 0.0f, kDuckDrop);
    if (!m_PhysicallyCrouched && m_CrouchLift < 1.0f)
        m_CrouchCompensating = false;
}

Vector VR::GetViewOrigin(Vector setupOrigin)
{
    Vector center = setupOrigin + GetHeadOffset() + Vector(0, 0, m_CrouchLift);

    return center + (m_HmdForward * -(m_EyeZ * m_VRScale));
}

Vector VR::GetViewOriginLeft(Vector setupOrigin)
{
    Vector viewOriginLeft = GetViewOrigin(setupOrigin);
    viewOriginLeft -= m_HmdRight * ((m_Ipd * m_IpdScale * m_VRScale) / 2);

    return viewOriginLeft;
}

Vector VR::GetViewOriginRight(Vector setupOrigin)
{
    Vector viewOriginRight = GetViewOrigin(setupOrigin);
    viewOriginRight += m_HmdRight * ((m_Ipd * m_IpdScale * m_VRScale) / 2);

    return viewOriginRight;
}

// Is there a portal between the body and this point, i.e. has a hand or the head gone through it?
// If so, `matrix` takes positions on this side to the other side.
bool VR::PortalBetween(const Vector &point, VMatrix &matrix, const void *skip)
{
    if (!m_RoomScalePortals)
        return false;

    void *player = m_Game->GetClientEntity(m_Game->m_EngineClient->GetLocalPlayer());
    if (!player)
        return false;

    CTraceFilterSkipNPCsAndPlayers filter((IHandleEntity*)player, 0);
    CTraceFilterGun carrying(player, nullptr, const_cast<void *>(skip));    // the object in your hand is no wall
    CTraceFilter *used = skip ? static_cast<CTraceFilter *>(&carrying) : &filter;
    Ray_t ray;
    ray.Init(m_SetupOrigin, point);
    CGameTrace trace;
    m_Game->m_EngineTrace->TraceRay(ray, MASK_SHOT | MASK_SHOT_HULL, used, &trace);
    if (!trace.DidHit())
        return false;

    float limit = trace.fraction + 0.01f;
    CPortal_Base2D *portal = (CPortal_Base2D*)m_Game->m_Hooks->UTIL_Portal_FirstAlongRay(ray, limit);
    if (!portal)
        return false;

    matrix = portal->MatrixThisToLinked();
    return true;
}

// Is an eye within a few units of a portal, on either side of it?
bool VR::EyeNearPortal(const Vector &eye, bool through)
{
    VMatrix unused;
    Vector away = eye - m_SetupOrigin;
    const float length = sqrtf(away.x * away.x + away.y * away.y + away.z * away.z);
    if (length > 0.01f && PortalBetween(eye + away * (8.0f / length), unused) && !through)
        return true;
    // Just past the portal
    return through && length > 0.01f && !PortalBetween(eye - away * (8.0f / length), unused);
}

// Moves a shot that starts past a portal to the other side of it.
void VR::ShotThroughPortal(Vector &start, Vector &direction)
{
    VMatrix matrix;
    if (!PortalBetween(start, matrix))
        return;

    const Vector moved = matrix * start;
    direction = matrix * (start + direction) - moved;
    start = moved;
}

Vector VR::Trace(uint32_t* localPlayer, bool hitCreatures) {
    Vector vecStart = GetRightControllerAbsPos();
    Vector direction = m_RightControllerForward;
    ShotThroughPortal(vecStart, direction);
    Vector vecEnd = vecStart + direction * MAX_TRACE_LENGTH;

    CGameTrace trace;
    Ray_t ray;
    CTraceFilterSkipNPCsAndPlayers skipCreatures((IHandleEntity*)localPlayer, 0);
    CTraceFilterSkipSelf skipSelf((IHandleEntity*)localPlayer);
    CTraceFilter *tracefilter = hitCreatures ? static_cast<CTraceFilter *>(&skipSelf) : &skipCreatures;

    ray.Init(vecStart, vecEnd);

    // Not MASK_SHOT_HULL: that includes grates, which portal shots pass through.
    m_Game->m_EngineTrace->TraceRay(ray, MASK_SHOT, tracefilter, &trace);

    return trace.endpos;
}

void AngleMatrix(const QAngle& angles, matrix3x4_t& matrix)
{
    float sr, sp, sy, cr, cp, cy;

    SinCos(DEG2RAD(angles[YAW]), &sy, &cy);
    SinCos(DEG2RAD(angles[PITCH]), &sp, &cp);
    SinCos(DEG2RAD(angles[ROLL]), &sr, &cr);

    // matrix = (YAW * PITCH) * ROLL
    matrix[0][0] = cp * cy;
    matrix[1][0] = cp * sy;
    matrix[2][0] = -sp;

    // NOTE: Do not optimize this to reduce multiplies! optimizer bug will screw this up.
    matrix[0][1] = sr * sp * cy + cr * -sy;
    matrix[1][1] = sr * sp * sy + cr * cy;
    matrix[2][1] = sr * cp;
    matrix[0][2] = (cr * sp * cy + -sr * -sy);
    matrix[1][2] = (cr * sp * sy + -sr * cy);
    matrix[2][2] = cr * cp;

    matrix[0][3] = 0.0f;
    matrix[1][3] = 0.0f;
    matrix[2][3] = 0.0f;
}

void MatrixCopy(const matrix3x4_t& in, matrix3x4_t& out)
{
    memcpy(out.Base(), in.Base(), sizeof(float) * 3 * 4);
}


/*
================
R_ConcatTransforms
================
*/

void ConcatTransforms(const matrix3x4_t& in1, const matrix3x4_t& in2, matrix3x4_t& out)
{
    if (&in1 == &out)
    {
        matrix3x4_t in1b;
        MatrixCopy(in1, in1b);
        ConcatTransforms(in1b, in2, out);
        return;
    }
    if (&in2 == &out)
    {
        matrix3x4_t in2b;
        MatrixCopy(in2, in2b);
        ConcatTransforms(in1, in2b, out);
        return;
    }
    out[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] +
        in1[0][2] * in2[2][0];
    out[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] +
        in1[0][2] * in2[2][1];
    out[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] +
        in1[0][2] * in2[2][2];
    out[0][3] = in1[0][0] * in2[0][3] + in1[0][1] * in2[1][3] +
        in1[0][2] * in2[2][3] + in1[0][3];
    out[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] +
        in1[1][2] * in2[2][0];
    out[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] +
        in1[1][2] * in2[2][1];
    out[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] +
        in1[1][2] * in2[2][2];
    out[1][3] = in1[1][0] * in2[0][3] + in1[1][1] * in2[1][3] +
        in1[1][2] * in2[2][3] + in1[1][3];
    out[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] +
        in1[2][2] * in2[2][0];
    out[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] +
        in1[2][2] * in2[2][1];
    out[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] +
        in1[2][2] * in2[2][2];
    out[2][3] = in1[2][0] * in2[0][3] + in1[2][1] * in2[1][3] +
        in1[2][2] * in2[2][3] + in1[2][3];
}

void MatrixAngles(const matrix3x4_t& matrix, float* angles)
{
    float forward[3];
    float left[3];
    float up[3];

    //
    // Extract the basis vectors from the matrix. Since we only need the Z
    // component of the up vector, we don't get X and Y.
    //
    forward[0] = matrix[0][0];
    forward[1] = matrix[1][0];
    forward[2] = matrix[2][0];
    left[0] = matrix[0][1];
    left[1] = matrix[1][1];
    left[2] = matrix[2][1];
    up[2] = matrix[2][2];

    float xyDist = sqrtf(forward[0] * forward[0] + forward[1] * forward[1]);

    // enough here to get angles?
    if (xyDist > 0.001f)
    {
        // (yaw)	y = ATAN( forward.y, forward.x );		-- in our space, forward is the X axis
        angles[1] = RAD2DEG(atan2f(forward[1], forward[0]));

        // (pitch)	x = ATAN( -forward.z, sqrt(forward.x*forward.x+forward.y*forward.y) );
        angles[0] = RAD2DEG(atan2f(-forward[2], xyDist));

        // (roll)	z = ATAN( left.z, up.z );
        angles[2] = RAD2DEG(atan2f(left[2], up[2]));
    }
    else	// forward is mostly Z, gimbal lock-
    {
        // (yaw)	y = ATAN( -left.x, left.y );			-- forward is mostly z, so use right for yaw
        angles[1] = RAD2DEG(atan2f(-left[0], left[1]));

        // (pitch)	x = ATAN( -forward.z, sqrt(forward.x*forward.x+forward.y*forward.y) );
        angles[0] = RAD2DEG(atan2f(-forward[2], xyDist));

        // Assume no roll in this case as one degree of freedom has been lost (i.e. yaw == roll)
        angles[2] = 0;
    }
}

inline void MatrixAngles(const matrix3x4_t& matrix, QAngle& angles)
{
    MatrixAngles(matrix, &angles.x);
}



// transform a set of angles in the input space of parentMatrix to the output space
QAngle TransformAnglesToWorldSpace(const QAngle& angles, const matrix3x4_t& parentMatrix)
{
    matrix3x4_t angToParent, angToWorld;
    AngleMatrix(angles, angToParent);
    ConcatTransforms(parentMatrix, angToParent, angToWorld);
    QAngle out;
    MatrixAngles(angToWorld, out);
    return out;
}


Vector VR::TraceEye(uint32_t* localPlayer, Vector cameraPos, Vector eyePos, QAngle& eyeAngle) {
    CGameTrace trTestObstructionsNearPortals;
    Ray_t ray;
    CTraceFilterSkipNPCsAndPlayers tracefilter((IHandleEntity*)localPlayer, 0);

    ray.Init(cameraPos, eyePos);
    m_Game->m_EngineTrace->TraceRay(ray, MASK_SHOT | MASK_SHOT_HULL, &tracefilter, &trTestObstructionsNearPortals);

    float flWallHitFraction = trTestObstructionsNearPortals.fraction + 0.01f;
    CPortal_Base2D* pPortal = (CPortal_Base2D*)m_Game->m_Hooks->UTIL_Portal_FirstAlongRay(ray, flWallHitFraction);

    if (trTestObstructionsNearPortals.DidHit() && pPortal) {
        float flRayHitFraction = m_Game->m_Hooks->UTIL_IntersectRayWithPortal(ray, pPortal);
        //Vector vNewEye;
        Vector vHitPoint = ray.m_Start + ray.m_Delta * flRayHitFraction;
        //vNewEye = m_Game->m_Hooks->UTIL_Portal_PointTransform(pPortal->MatrixThisToLinked(), vHitPoint, vNewEye);

        //VMatrix matrix = *(VMatrix*)((uintptr_t)pPortal + 0x4C4);
        VMatrix matrix = pPortal->MatrixThisToLinked();

   
        /*QAngle newAngle;
        m_Game->m_Hooks->UTIL_Portal_AngleTransform(matrix, eyeAngle, newAngle);*/
        eyeAngle = TransformAnglesToWorldSpace(eyeAngle, matrix.As3x4());

        return matrix * (m_RoomScalePortals ? eyePos : vHitPoint);

        //return pPortal->MatrixThisToLinked() * vHitPoint;
    }

    return eyePos;
}

// ---------------------------------------------------------------- Room-scale
// Based on the collision-aware room-scale of the portal2vr room-scale fork, reworked: head movement is measured in
// tracking space (so turning and portals need no special handling) and memory is only written after checking it.

namespace
{
    // Offsets into the player entities of the current Portal 2 build (from the room-scale fork).
    constexpr int kServerAbsOrigin = 0x1CC;     // CBaseEntity::m_vecAbsOrigin (sdk_server.h)
    constexpr int kServerOrigin = 0x2BC;
    constexpr int kClientOrigin = 0x12C;

    constexpr unsigned int kPlayerSolidMask = 0x201400B;    // MASK_PLAYERSOLID
    constexpr float kMaxMovePerTick = 24.0f;    // more isn't walking (tracking glitch); stays below the portal threshold
    constexpr float kStepHeight = 18.0f;

    bool IsFiniteVector(const Vector &v)
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }

    float SquaredDistance(const Vector &a, const Vector &b)
    {
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        return x * x + y * y + z * z;
    }
}

Vector VR::GetHeadOffset() const
{
    if (!m_6DOF)
        return Vector(0, 0, 0);

    // While room-scale moves the player, the horizontal part is already in the player's position.
    if (IsRoomScaleDriving())
    {
        Vector offset(m_RoomScaleLeftover.x, m_RoomScaleLeftover.y, m_HmdPosRelative.z);
        // Paused, walking does not move the player, so the view follows the head from where it was.
        if (m_VrMenu == GameMenu::Pause)
        {
            offset.x += m_HmdPosRelative.x - m_PauseHeadAnchor.x;
            offset.y += m_HmdPosRelative.y - m_PauseHeadAnchor.y;
        }
        return offset;
    }

    return m_HmdPosRelative;
}

// What blocks your body. Some things, such as parts of doors, are only solid on the server: walking into those
// with the client's trace alone ends with the game pushing you back out.
void VR::TraceBody(const Ray_t &ray, unsigned int mask, IHandleEntity *passEntity, CGameTrace &trace)
{
    CTraceFilterSkipNPCsAndPlayers filter(passEntity, 0);
    Ray_t copy = ray;
    m_Game->m_EngineTrace->TraceRay(copy, mask, &filter, &trace);

    if (!m_Game->m_EngineTraceServer || !m_RoomScaleServerPlayer)
        return;
    CTraceFilterSkipOne serverFilter((IHandleEntity*)m_RoomScaleServerPlayer);
    CGameTrace server;
    m_Game->m_EngineTraceServer->TraceRay(copy, mask, &serverFilter, &server);
    if (!server.startsolid && server.fraction < trace.fraction)
        trace = server;
}

// Sweeps the player's box along delta: slides along walls and steps up onto low ledges.
Vector VR::SlideMove(IHandleEntity *passEntity, const Vector &start, const Vector &delta)
{
    Vector mins(-16, -16, 0);
    Vector maxs(16, 16, 72);

    auto sweep = [&](const Vector &from, const Vector &to, CGameTrace &trace)
    {
        Ray_t ray;
        ray.Init(from, to, mins, maxs);
        TraceBody(ray, kPlayerSolidMask, passEntity, trace);
    };

    CGameTrace trace;
    sweep(start, start, trace);
    if (trace.startsolid)
    {
        maxs.z = 36;            // ducked
        sweep(start, start, trace);
        if (trace.startsolid)
            return start;       // stuck: leave it to the game
    }

    Vector pos = start;
    Vector move = delta;
    for (int bump = 0; bump < 4; ++bump)
    {
        sweep(pos, pos + move, trace);
        if (trace.allsolid)
            break;

        pos = trace.endpos;
        if (trace.fraction >= 1.0f)
            break;

        move = move * (1.0f - trace.fraction);
        const Vector normal = trace.plane.normal;

        if (normal.z < 0.7f && normal.z > -0.7f)
        {
            // Try to step onto it: up, forward, down again.
            CGameTrace up, forward, down;
            sweep(pos, pos + Vector(0, 0, kStepHeight), up);
            if (!up.startsolid)
            {
                const Vector raised = up.endpos;
                sweep(raised, raised + move, forward);
                if (!forward.startsolid && forward.fraction > 0.01f)
                {
                    const Vector ahead = forward.endpos;
                    sweep(ahead, ahead - Vector(0, 0, raised.z - pos.z), down);
                    if (!down.startsolid && down.fraction < 1.0f && down.plane.normal.z > 0.7f)
                    {
                        pos = down.endpos;
                        move = move * (1.0f - forward.fraction);
                        continue;
                    }
                }
            }
        }

        const float into = DotProduct(move, normal);
        move = move - normal * (into * 1.001f);
        if (DotProduct(move, delta) <= 0.0f)
            break;              // don't bounce back out of a corner
    }

    return pos;
}

// Is the middle of the player, standing here, over the opening of a portal in the floor?
bool VR::OverFloorPortal(const Vector &origin)
{
    Ray_t down;
    down.Init(origin + Vector(0, 0, kStepHeight), origin - Vector(0, 0, 40.0f));
    float limit = 1.0f;
    return m_Game->m_Hooks->UTIL_Portal_FirstAlongRay(down, limit) != nullptr;
}

// Called once per server tick, before the game runs the player's commands.
void VR::MovePlayerWithHead(uint8_t *serverPlayer, uint8_t *clientPlayer, IHandleEntity *passEntity)
{
    // The gun's collision asks the server too, with or without room-scale.
    m_ServerPlayer = serverPlayer;
    m_ServerPlayerTick = GetTickCount();

    // Going up or down (an elevator), for the gun's collision.
    if (serverPlayer)
    {
        static float lastZ = 0.0f;
        const float z = reinterpret_cast<Vector *>(serverPlayer + kServerAbsOrigin)->z;
        const float change = fabsf(z - lastZ);
        if (change > 0.1f && change < 100.0f)
            m_VerticalMoveTick = m_ServerPlayerTick;

        lastZ = z;
    }

    if (!m_IsVREnabled || !m_RoomScale || !m_6DOF || !serverPlayer || !clientPlayer)
    {
        m_RoomScaleDriving = false;
        m_RoomScaleSuspended = false;
        m_RoomScaleHasReference = false;
        m_RoomScalePushing = false;
        m_RoomScaleLeftover = Vector(0, 0, 0);
        return;
    }

    Vector &absOrigin = *reinterpret_cast<Vector *>(serverPlayer + kServerAbsOrigin);
    Vector &serverOrigin = *reinterpret_cast<Vector *>(serverPlayer + kServerOrigin);
    Vector &clientOrigin = *reinterpret_cast<Vector *>(clientPlayer + kClientOrigin);

    // All three must describe the same place, otherwise the offsets don't fit this game build (or the player is
    // being flung and the client lags behind). Writing anyway would corrupt memory.
    const bool fieldsMatch = IsFiniteVector(absOrigin) && IsFiniteVector(serverOrigin) && IsFiniteVector(clientOrigin)
        && SquaredDistance(serverOrigin, absOrigin) < 8.0f * 8.0f
        && SquaredDistance(clientOrigin, absOrigin) < 64.0f * 64.0f;

    // In an elevator the game carries you, and positions written here are lost or lag behind: your head movement
    // disappeared and you sank into the floor. Until the ride is over, only the camera follows your head.
    const bool riding = GetTickCount() - m_VerticalMoveTick < 300;
    if (!fieldsMatch || riding)
    {
        if (m_RoomScaleDriving)
        {
            // Hand the head's offset over to the camera, so the view does not jump.
            Vector inTracking = m_RoomScaleLeftover * (1.0f / m_VRScale);
            VectorPivotXY(inTracking, { 0, 0, 0 }, -m_RotationOffset.y);
            m_Center.x = m_HmdPose.TrackedDevicePos.x - inTracking.x;
            m_Center.y = m_HmdPose.TrackedDevicePos.y - inTracking.y;
            m_HmdPosRelative.x = m_RoomScaleLeftover.x;
            m_HmdPosRelative.y = m_RoomScaleLeftover.y;
            m_RoomScaleSuspended = true;
        }
        m_RoomScaleDriving = false;
        m_RoomScaleServerPlayer = nullptr;
        m_RoomScaleHasReference = false;
        m_RoomScalePushing = false;
        m_RoomScaleCoasting = false;
        m_RoomScaleLeftover = Vector(0, 0, 0);
        m_RoomScaleLastBody = absOrigin;
        return;
    }
    m_RoomScaleDriving = true;
    m_RoomScaleServerPlayer = serverPlayer;
    if (m_RoomScaleSuspended)
    {
        // And back: what the camera was showing becomes the head's lead over the body.
        Vector lead(m_HmdPosRelative.x, m_HmdPosRelative.y, 0);
        const float length = sqrtf(lead.x * lead.x + lead.y * lead.y);
        m_RoomScaleLeftover = length > 40.0f ? lead * (40.0f / length) : lead;
        m_RoomScaleSuspended = false;
    }

    // Teleported (checkpoint, level change): forget the stuck part of a lean.
    if (SquaredDistance(absOrigin, m_RoomScaleLastBody) > 100.0f * 100.0f)
    {
        m_RoomScaleLeftover = Vector(0, 0, 0);
        m_RoomScalePushing = false;
        m_RoomScaleCoasting = false;
        m_RoomScaleLastBody = absOrigin;
    }

    float behind = sqrtf(m_RoomScaleLeftover.x * m_RoomScaleLeftover.x + m_RoomScaleLeftover.y * m_RoomScaleLeftover.y);

    // What the game's movement covered since the last tick comes off the head's lead, so the view stays put.
    // That includes the slide after a push ends, which otherwise carried you on past your own head.
    if ((m_RoomScalePushing || m_RoomScaleCoasting) && !m_WalkStickActive)
    {
        Vector moved = absOrigin - m_RoomScaleLastBody;
        // A slide is short and level. Jumping, falling or still moving later is something else.
        const bool slideOver = fabsf(moved.z) > 0.5f || GetTickCount() - m_RoomScaleCoastTick > 500;
        if (!m_RoomScalePushing && slideOver)
            moved = Vector(0, 0, 0);
        moved.z = 0;
        const Vector before = m_RoomScaleLeftover;
        m_RoomScaleLeftover = m_RoomScaleLeftover - moved;
        behind = sqrtf(m_RoomScaleLeftover.x * m_RoomScaleLeftover.x + m_RoomScaleLeftover.y * m_RoomScaleLeftover.y);
        if (behind > 40.0f)
        {
            m_RoomScaleLeftover = m_RoomScaleLeftover * (40.0f / behind);
            behind = 40.0f;
        }

        // Caught up or gone past: stop pushing, don't turn round and push back.
        if (m_RoomScalePushing && before.x * m_RoomScaleLeftover.x + before.y * m_RoomScaleLeftover.y <= 0.0f)
        {
            m_RoomScalePushing = false;
            m_RoomScaleCoasting = true;
            m_RoomScaleCoastTick = GetTickCount();
        }
        else if (!m_RoomScalePushing && moved.x * moved.x + moved.y * moved.y < 0.01f)
            m_RoomScaleCoasting = false;    // standing still again
    }
    else
        m_RoomScaleCoasting = false;
    m_RoomScaleLastBody = absOrigin;

    // Engine traces don't see the hole a portal cuts in a wall, but the game's movement does. Once the head is
    // well past the body, walk the body after it until it has caught up. Below that, the head can peek.
    constexpr float kPushStart = 24.0f, kPushStop = 2.0f;
    if (!m_RoomScalePortals || m_WalkStickActive || behind < kPushStop)
    {
        if (m_RoomScalePushing)
        {
            m_RoomScaleCoasting = true;
            m_RoomScaleCoastTick = GetTickCount();
        }
        m_RoomScalePushing = false;
    }
    else if (behind > kPushStart)
        m_RoomScalePushing = true;

    const Vector head = m_HmdPose.TrackedDevicePos;
    if (!m_RoomScaleHasReference)
    {
        m_RoomScalePrevHead = head;
        m_RoomScaleHasReference = true;
        return;
    }

    Vector move = head - m_RoomScalePrevHead;
    move.z = 0;
    VectorPivotXY(move, { 0, 0, 0 }, m_RotationOffset.y);
    move = move * m_VRScale;

    const float lengthSqr = move.x * move.x + move.y * move.y;
    if (lengthSqr < 0.01f)
        return;                 // keep the reference, so slow movement adds up

    m_RoomScalePrevHead = head;
    if (lengthSqr > kMaxMovePerTick * kMaxMovePerTick)
        return;

    // Where the head wants the body: this movement plus whatever a wall held back earlier. The view shows the
    // head there either way (GetHeadOffset), so the body catching up is invisible.
    Vector wanted = m_RoomScaleLeftover + move;
    wanted.z = 0;

    // Not while walking with the stick, or catching up would work against it.
    Vector step = m_WalkStickActive ? move : wanted;
    const float stepLength = sqrtf(step.x * step.x + step.y * step.y);
    if (stepLength > kMaxMovePerTick)
        step = step * (kMaxMovePerTick / stepLength);

    const Vector start = absOrigin;
    Vector target = SlideMove(passEntity, start, step);
    if (!IsFiniteVector(target))
        target = start;

    // Up to the edge of a floor portal this is ordinary floor. Over the opening, don't write the position (also
    // not while walking with the stick): a player put there directly can end up standing on the portal. Let the
    // game walk you in once your head is half a body width further, so your whole body goes over the hole.
    if (m_RoomScalePortals && OverFloorPortal(target))
    {
        const float length = sqrtf(wanted.x * wanted.x + wanted.y * wanted.y);
        m_RoomScaleLeftover = length > 40.0f ? wanted * (40.0f / length) : wanted;
        constexpr float kPortalPushStart = 16.0f;
        if (!m_WalkStickActive && length > kPortalPushStart)
            m_RoomScalePushing = true;
        return;
    }

    Vector leftover = wanted - (target - start);
    leftover.z = 0;
    constexpr float kMaxLeftover = 40.0f;
    const float leftoverLength = sqrtf(leftover.x * leftover.x + leftover.y * leftover.y);
    if (leftoverLength > kMaxLeftover)
        leftover = leftover * (kMaxLeftover / leftoverLength);
    m_RoomScaleLeftover = leftover;

    if (SquaredDistance(target, start) < 0.0001f)
        return;

    serverOrigin = target;
    clientOrigin = target;
    m_RoomScaleLastBody = target;
}

// ---------------------------------------------------------------- Fade when the head is in a wall
void VR::HideWallFade()
{
    if (m_WallFadeHandle != vr::k_ulOverlayHandleInvalid)
        m_Overlay->HideOverlay(m_WallFadeHandle);
}

void VR::UpdateWallFade()
{
    // Only when the head is somewhere the body couldn't follow: how far are your eyes (with a margin for the near
    // clipping plane) beyond the first wall between the two?
    float alpha = 0.0f;
    const Vector lean(m_RoomScaleLeftover.x, m_RoomScaleLeftover.y, 0);
    const int playerIndex = m_Game->m_EngineClient->GetLocalPlayer();
    void *player = m_Game->GetClientEntity(playerIndex);
    if (IsRoomScaleDriving() && lean.x * lean.x + lean.y * lean.y > 1.0f && player)
    {
        const Vector start = m_SetupOrigin + Vector(0, 0, m_HmdPosRelative.z);
        const Vector reach = GetViewOrigin(m_SetupOrigin) - start;     // the eyes sit ahead of the head's middle
        const float length = sqrtf(reach.x * reach.x + reach.y * reach.y + reach.z * reach.z);
        Ray_t ray;
        ray.Init(start, start + reach, Vector(-9, -9, -4), Vector(9, 9, 4));
        CGameTrace trace;
        TraceBody(ray, 0x4003, (IHandleEntity*)player, trace);     // solid, moving brushes, windows
        Ray_t line;
        line.Init(start, start + reach * (1.0f + 16.0f / (length + 0.01f)));    // past the head: the box touches first
        float limit = 1.0f;
        const bool throughPortal = m_RoomScalePortals && m_Game->m_Hooks->UTIL_Portal_FirstAlongRay(line, limit);
        if (!trace.startsolid && trace.fraction < 1.0f && !throughPortal)
            alpha = std::clamp((length * (1.0f - trace.fraction) + 1.0f) / 3.0f, 0.0f, 1.0f);
    }
    if (alpha <= 0.0f)
        return HideWallFade();

    if (m_WallFadeHandle == vr::k_ulOverlayHandleInvalid)
    {
        if (m_Overlay->CreateOverlay("WallFadeOverlayKey", "WallFadeOverlay", &m_WallFadeHandle) != vr::VROverlayError_None)
        {
            m_WallFadeHandle = vr::k_ulOverlayHandleInvalid;
            return;
        }
        std::vector<uint8_t> black(4 * 4 * 4, 0);
        for (size_t i = 3; i < black.size(); i += 4)
            black[i] = 255;
        const vr::HmdMatrix34_t inFront = { 1, 0, 0, 0,   0, 1, 0, 0,   0, 0, 1, -0.5f };
        m_Overlay->SetOverlayTransformTrackedDeviceRelative(m_WallFadeHandle, vr::k_unTrackedDeviceIndex_Hmd, &inFront);
        m_Overlay->SetOverlayWidthInMeters(m_WallFadeHandle, 4.0f);
        m_Overlay->SetOverlaySortOrder(m_WallFadeHandle, 2);
        m_Overlay->SetOverlayRaw(m_WallFadeHandle, black.data(), 4, 4, 4);
    }
    m_Overlay->SetOverlayAlpha(m_WallFadeHandle, alpha);
    m_Overlay->ShowOverlay(m_WallFadeHandle);
}

// ---------------------------------------------------------------- Vibration from what happens to you
void VR::UpdateEventHaptics(const void *localPlayer)
{
    // Picking something up, and letting it go.
    if (Hooks::GetHeldObject)
    {
        const bool holding = Hooks::GetHeldObject(const_cast<void *>(localPlayer)) != nullptr;
        if (holding != m_WasHolding)
            Pulse(true, holding ? 0.04f : 0.025f, holding ? 0.5f : 0.3f);
        m_WasHolding = holding;
    }

    // Landing: falling fast, then suddenly not. Harder landings buzz harder.
    const auto now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - m_FallSampleTime).count();
    if (seconds < 1.0f / 30.0f)     // longer than a server tick, or the speed reads as zero between ticks
        return;
    const float z = reinterpret_cast<const Vector *>(static_cast<const uint8_t *>(localPlayer) + 0x12C)->z;
    const float change = z - m_FallSampleZ;
    // A jump this big is a portal or a level load, not movement.
    const bool moved = seconds < 0.25f && std::fabs(change) < 300.0f;
    const float speed = moved ? change / seconds : 0.0f;
    if (moved && m_FallSpeed < -300.0f && speed > -50.0f && speed < 100.0f)     // flung upward isn't a landing
        Pulse(false, 0.08f, std::clamp(-m_FallSpeed / 900.0f, 0.3f, 1.0f));
    m_FallSpeed = speed;
    m_FallSampleZ = z;
    m_FallSampleTime = now;
}

// ---------------------------------------------------------------- Aim
void VR::UpdateAim(void *localPlayer)
{
    m_AimPos = Trace((uint32_t*)localPlayer);
    m_UseAimPos = Trace((uint32_t*)localPlayer, true);

    VMatrix head;
    m_EffectsThroughPortal = PortalBetween(GetRightControllerAbsPos(), m_EffectsPortal)
        && !PortalBetween(GetViewOrigin(m_SetupOrigin), head);

    C_Portal_Player *portalPlayer = (C_Portal_Player*)localPlayer;
    // C_BasePlayer::GetActiveWeapon
    auto activeWeaponAddr = (*(int(__thiscall**)(void*))(*(uintptr_t*)portalPlayer + 968))(portalPlayer);

    UpdateAimDot(activeWeaponAddr != 0);
    Hooks::UpdateHandGunEffects(localPlayer, (void*)activeWeaponAddr);

    if (m_RecreateBeam) {
        m_RecreateBeam = false;
        if (portalPlayer->m_PointLaser) {
            portalPlayer->m_PointLaser->StopEmission(false, true, false);
            portalPlayer->m_PointLaser = NULL;
        }
    }

    if (m_AimMode == 2 && activeWeaponAddr && m_DrawCrosshair) {
        CWeaponPortalBase *activeWeapon = (CWeaponPortalBase*)activeWeaponAddr;

        if (portalPlayer->m_PointLaser) {
            portalPlayer->m_PointLaser->SetControlPoint(1, m_AimPos);
            portalPlayer->m_PointLaser->SetControlPoint(2, m_Game->m_singlePlayerPortalColors[activeWeapon->m_iLastFiredPortal] * 0.5f);
        }
        else {
            m_Game->m_Hooks->CreatePingPointer(localPlayer, m_AimPos);
        }
    }
    else if (portalPlayer->m_PointLaser) {
        portalPlayer->m_PointLaser->StopEmission(false, true, false);
        portalPlayer->m_PointLaser = NULL;
    }

}

void VR::HideAimDot()
{
    if (m_AimDotHandle != vr::k_ulOverlayHandleInvalid)
        m_Overlay->HideOverlay(m_AimDotHandle);
}

// Adapted from portal_reloaded_vr (originally Portal: Revolution VR). Doesn't depend on any game particle.
void VR::UpdateAimDot(bool hasGun)
{
    if (!hasGun || m_AimMode != 1 || !m_Poses[vr::k_unTrackedDeviceIndex_Hmd].bPoseIsValid)
        return HideAimDot();

    if (m_AimDotHandle == vr::k_ulOverlayHandleInvalid)
    {
        // A white dot with a dark edge, visible on any background.
        constexpr int size = 32;
        constexpr float pixel = 2.0f / size;
        std::vector<uint8_t> pixels(size * size * 4);
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const float dx = (x + 0.5f) * pixel - 1, dy = (y + 0.5f) * pixel - 1;
                const float radius = sqrtf(dx * dx + dy * dy);
                uint8_t *rgba = &pixels[(y * size + x) * 4];
                rgba[0] = rgba[1] = rgba[2] = static_cast<uint8_t>(255 * std::clamp((0.7f - radius) / pixel + 0.5f, 0.0f, 1.0f));
                rgba[3] = static_cast<uint8_t>(255 * std::clamp((0.95f - radius) / pixel + 0.5f, 0.0f, 1.0f));
            }
        }
        if (m_Overlay->CreateOverlay("AimDotOverlayKey", "AimDotOverlay", &m_AimDotHandle) != vr::VROverlayError_None)
        {
            m_AimDotHandle = vr::k_ulOverlayHandleInvalid;
            return;
        }
        m_Overlay->SetOverlaySortOrder(m_AimDotHandle, 1);      // above the vignette

        // A picture of your own replaces the dot.
        std::error_code error;
        const std::filesystem::path image = std::filesystem::absolute("VR\\crosshair.png", error);
        m_AimDotIsImage = !error && std::filesystem::exists(image, error)
            && m_Overlay->SetOverlayFromFile(m_AimDotHandle, image.string().c_str()) == vr::VROverlayError_None;
        if (!m_AimDotIsImage)
            m_Overlay->SetOverlayRaw(m_AimDotHandle, pixels.data(), size, size, 4);
        m_Overlay->SetOverlayAlpha(m_AimDotHandle, m_AimDotIsImage ? 1.0f : 0.7f);
    }

    // The aim point as seen from between the eyes, in head coordinates (metres): x right, y up, z backward.
    const Vector delta = m_AimPos - GetViewOrigin(m_SetupOrigin);
    const float offset[3] = { DotProduct(delta, m_HmdRight) / m_VRScale, DotProduct(delta, m_HmdUp) / m_VRScale,
                              -DotProduct(delta, m_HmdForward) / m_VRScale };
    const float length = sqrtf(offset[0] * offset[0] + offset[1] * offset[1] + offset[2] * offset[2]);
    if (length < 0.05f)
        return HideAimDot();

    // Turned towards the eyes, and sized with the distance so it always looks the same size.
    const float distance = (std::min)(length, 100.0f);
    const float z[3] = { -offset[0] / length, -offset[1] / length, -offset[2] / length };
    const float flat = sqrtf(z[0] * z[0] + z[2] * z[2]);
    const float x[3] = { flat > 0.001f ? z[2] / flat : 1.0f, 0.0f, flat > 0.001f ? -z[0] / flat : 0.0f };
    const float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
    const float position[3] = { -z[0] * distance, -z[1] * distance, m_EyeZ - z[2] * distance };

    const vr::HmdMatrix34_t &head = m_Poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
    vr::HmdMatrix34_t transform;
    const float *columns[4] = { x, y, z, position };
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            const float *c = columns[column];
            transform.m[row][column] = head.m[row][0] * c[0] + head.m[row][1] * c[1] + head.m[row][2] * c[2];
        }
        transform.m[row][3] += head.m[row][3];
    }

    m_Overlay->SetOverlayTransformAbsolute(m_AimDotHandle, vr::VRCompositor()->GetTrackingSpace(), &transform);
    const float size = (m_AimDotIsImage ? 0.05f : 0.008f) * std::clamp(m_CrosshairSize, 0.1f, 5.0f);
    m_Overlay->SetOverlayWidthInMeters(m_AimDotHandle, distance * size);
    m_Overlay->ShowOverlay(m_AimDotHandle);
}

// ---------------------------------------------------------------- Comfort vignette
// Darkens the edge of the view. Idea and shape from Portal: Revolution VR, by way of portal_reloaded_vr.

void VR::HideVignette()
{
    if (m_VignetteAlpha > 0.0f)
        m_Overlay->HideOverlay(m_VignetteHandle);
    m_VignetteAlpha = 0.0f;
}

// walkAmount: how far the walk stick is pushed, 0..1. Called once per game frame.
void VR::UpdateVignette(float walkAmount)
{
    constexpr float fullTilt = 20.0f;   // degrees of camera tilt that give the full effect
    const float tilt = (std::min)(1.0f, (std::max)(std::fabs(m_RotationOffset.x), std::fabs(m_RotationOffset.z)) / fullTilt);
    const float alpha = std::clamp((std::max)(walkAmount * m_VignetteWalking, tilt * m_VignetteAfterPortal), 0.0f, 1.0f);

    if (alpha <= 0.01f)
        return HideVignette();

    if (m_VignetteHandle == vr::k_ulOverlayHandleInvalid)
    {
        // A black picture with a soft round opening, fixed in front of the head.
        constexpr int size = 256;
        constexpr float distance = 2.0f, clearAngle = 20.0f, softAngle = 16.0f;

        if (m_Overlay->CreateOverlay("VignetteOverlayKey", "VignetteOverlay", &m_VignetteHandle) != vr::VROverlayError_None)
        {
            m_VignetteHandle = vr::k_ulOverlayHandleInvalid;
            return;
        }

        const vr::HmdMatrix34_t inFront = { 1, 0, 0, 0,   0, 1, 0, 0,   0, 0, 1, -distance };
        m_Overlay->SetOverlayTransformTrackedDeviceRelative(m_VignetteHandle, vr::k_unTrackedDeviceIndex_Hmd, &inFront);

        const float tanHalfFov = tanf(DEG2RAD(m_Fov) / 2);
        const float tanHalfWidth = 1.2f * (std::max)(tanHalfFov, tanHalfFov / m_Aspect);
        m_Overlay->SetOverlayWidthInMeters(m_VignetteHandle, 2 * distance * tanHalfWidth);

        const float clearRadius = tanf(DEG2RAD(clearAngle)) / tanHalfWidth;
        const float opaqueRadius = tanf(DEG2RAD(clearAngle + softAngle)) / tanHalfWidth;
        std::vector<uint8_t> pixels(size * size * 4);
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const float dx = (x + 0.5f) * 2 / size - 1, dy = (y + 0.5f) * 2 / size - 1;
                const float t = std::clamp((sqrtf(dx * dx + dy * dy) - clearRadius) / (opaqueRadius - clearRadius), 0.0f, 1.0f);
                pixels[(y * size + x) * 4 + 3] = static_cast<uint8_t>(255 * t * t * (3 - 2 * t));
            }
        }
        m_Overlay->SetOverlayRaw(m_VignetteHandle, pixels.data(), size, size, 4);
    }

    m_Overlay->SetOverlayAlpha(m_VignetteHandle, alpha);
    if (m_VignetteAlpha == 0.0f)
        m_Overlay->ShowOverlay(m_VignetteHandle);
    m_VignetteAlpha = alpha;
}

// [CONFIG PARSING UTILITY FUNCTION]
// Generates an error message by stringifying and concatenating 'args...'.
template <typename... Ts>
static void concatErrorMsg(Game& game, const Ts&... args)
{
    std::ostringstream oss;
    (oss << ... << args);
    game.errorMsg(oss.str().c_str());
}

// [CONFIG PARSING UTILITY FUNCTION]
// Attempts to parse an entry with key 'key' from the provided 'userConfig'. If the key is
// missing or if the parsing fails, 'defaultValue' is returned and an error message is
// generated.
template <typename T>
static T parseConfigEntry(
    const std::unordered_map<std::string, std::string>& userConfig, Game& game,
    const char* key, const T& defaultValue)
try
{
    const auto itr = userConfig.find(key);

    if (itr == userConfig.end())
    {
        concatErrorMsg(game, "Config entry with key '", key,
            "' missing -- reverting to default value of '", defaultValue, "'");

        return defaultValue;
    }

    const std::string& configValue = itr->second;

    if constexpr (std::is_same_v<T, bool>)
    {
        return configValue == "true";
    }
    else if constexpr(std::is_floating_point_v<T>)
    {
        return std::stof(configValue);
    }
    else if constexpr(std::is_integral_v<T>)
    {
        return std::stol(configValue);
    }
    else
    {
        // Just a way of generating a compilation failure in case this branch is taken.
        struct invalid_type;
        return invalid_type{};
    }
}
catch (const std::logic_error& e)
{
    concatErrorMsg(game, "Error parsing config entry with key '", key,
        "' -- reverting to default value of '", defaultValue, "' -- error: (", e.what(), ")");

    throw;
}

// "true # comment" and CRLF line endings used to leave stray spaces / '\r' behind, which made bools read as false
static std::string trimConfigText(const std::string &text)
{
    const char *ws = " \t\r\n";
    size_t b = text.find_first_not_of(ws);
    if (b == std::string::npos)
        return "";
    return text.substr(b, text.find_last_not_of(ws) - b + 1);
}

void VR::ParseConfigFile()
{
    std::ifstream configStream("VR\\config.txt");
    std::unordered_map<std::string, std::string> userConfig;

    std::string line;
    while (std::getline(configStream, line))
    {
        std::istringstream sLine(line);
        std::string key;
        if (std::getline(sLine, key, '='))
        {
            std::string value;
            if (!std::getline(sLine, value, '#'))
                std::getline(sLine, value);
            userConfig[trimConfigText(key)] = trimConfigText(value);
        }
    }

    if (userConfig.empty())
        return;

    // Parse a single entry with key 'key' from the config into 'target'.
    // If the entry does not exist, or if the parsing fails, sets 'target' to
    // 'defaultValue'.
    const auto parseOrDefault = [&](const char* key, auto& target,
                                    const auto& defaultValue) 
    { 
        target = parseConfigEntry(userConfig, *m_Game, key, defaultValue);
    };

    // Parses a vector or angle from the config into 'target'. The XYZ coordinates
    // are read from three separate config entries with key 'keyPrefix' + 'X'/'Y'/'Z'.
    // If any entry does not exist, or if the parsing fails, sets the corresponding
    // coordinate in 'target' to zero.
    const auto parseXYZOrDefaultZero = [&](std::string keyPrefix, auto& target)
    {
        parseOrDefault((keyPrefix + "X").c_str(), target.x, 0.f);
        parseOrDefault((keyPrefix + "Y").c_str(), target.y, 0.f);
        parseOrDefault((keyPrefix + "Z").c_str(), target.z, 0.f);
    };

    parseOrDefault("SnapTurning", m_SnapTurning, true);
    parseOrDefault("SnapTurnAngle", m_SnapTurnAngle, 45.0f);
    parseOrDefault("TurnSpeed", m_TurnSpeed, 0.15f);
    parseOrDefault("LeftHanded", m_LeftHanded, false);
    parseOrDefault("VRScale", m_VRScale, 43.2f);
    parseOrDefault("IPDScale", m_IpdScale, 1.0f);
    parseOrDefault("6DOF", m_6DOF, true);
    /*parseOrDefault("HudDistance", m_HudDistance, 1.3f);
    parseOrDefault("HudSize", m_HudSize, 4.0f);
    parseOrDefault("HudAlwaysVisible", m_HudAlwaysVisible, false);*/
    parseOrDefault("AimMode", m_AimMode, 2);
    parseOrDefault("AntiAliasing", m_AntiAliasing, 0);
    parseOrDefault("RenderWindow", m_RenderWindow, 0);
    parseXYZOrDefaultZero("ViewmodelPosCustomOffset", m_ViewmodelPosCustomOffset);
    parseXYZOrDefaultZero("ViewmodelAngCustomOffset", m_ViewmodelAngCustomOffset);

    // Added later: silently use the default when an older config.txt doesn't have them.
    const auto parseOptional = [&](const char *key, auto &target, const auto &defaultValue)
    {
        if (userConfig.count(key))
            parseOrDefault(key, target, defaultValue);
        else
            target = defaultValue;
    };
    parseOptional("RoomScale", m_RoomScale, true);
    parseOptional("RoomScalePortals", m_RoomScalePortals, true);
    parseOptional("PortallingDetectionDistanceThreshold", m_PortallingDetectionDistanceThreshold, 35.0f);
    parseOptional("ApplyPitchAndRollPortalRotationOffset", m_ApplyPitchAndRollPortalRotationOffset, false);
    parseOptional("CameraUprightRecoverySpeed", m_CameraUprightRecoverySpeed, 0.2f);
    parseOptional("VignetteWalking", m_VignetteWalking, 0.0f);
    parseOptional("VignetteAfterPortal", m_VignetteAfterPortal, 1.0f);
    parseOptional("GunCollision", m_GunCollision, true);
    parseOptional("PauseMenuVR", m_PauseMenuVR, true);
    parseOptional("MenuDistance", m_MenuDistance, 1.3f);
    parseOptional("CrosshairSize", m_CrosshairSize, 1.0f);
    parseOptional("HapticStrength", m_HapticStrength, 1.0f);
    parseOptional("HeldObjectGap", m_HeldObjectGap, 20.0f);
    parseOptional("PhysicalCrouch", m_PhysicalCrouch, true);
    parseOptional("CrouchDepth", m_CrouchDepth, 0.35f);
    parseOptional("FastSubmit", m_FastSubmit, true);
    modLog("mod", m_FastSubmit ? "FastSubmit on" : "FastSubmit off");
}

void VR::WaitForConfigUpdate()
{
    char currentDir[MAX_STR_LEN];
    GetCurrentDirectory(MAX_STR_LEN, currentDir);
    char configDir[MAX_STR_LEN];
    sprintf_s(configDir, MAX_STR_LEN, "%s\\VR\\", currentDir);
    HANDLE fileChangeHandle = FindFirstChangeNotificationA(configDir, false, FILE_NOTIFY_CHANGE_LAST_WRITE);

    std::filesystem::file_time_type configLastModified;
    while (1)
    {
        try 
        {
            // Windows only notifies of change within a directory, so extra check here for just config.txt
            auto configModifiedTime = std::filesystem::last_write_time("VR\\config.txt");
            if (configModifiedTime != configLastModified)
            {
                configLastModified = configModifiedTime;

                // The settings panel already applied what it wrote; reloading would only undo clicks made since, and
                // would read the file while the panel is still writing it. Anything that changes right after the
                // panel's own write is that write.
                const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                const bool ownWrite = configModifiedTime.time_since_epoch().count() == m_OwnConfigWriteStamp.load();
                if (!ownWrite && nowMs - m_LastOwnWriteMs.load() > 1500)
                {
                    ParseConfigFile();
                    m_SettingsReload = true;        // the panel is redrawn from the game thread, not from here

                }
            }
        }
        catch (const std::invalid_argument &e)
        {
            concatErrorMsg(
                *m_Game, "Failed to parse 'config.txt' (", e.what(), ")");
        }
        catch (const std::filesystem::filesystem_error &e)
        {
            concatErrorMsg(
                *m_Game, "'config.txt' not found. (", e.what(), ")");
            
            return;
        }
        
        FindNextChangeNotification(fileChangeHandle);
        WaitForSingleObject(fileChangeHandle, INFINITE);
        Sleep(100); // Sometimes the thread tries to read config.txt before it's finished writing
    }
}