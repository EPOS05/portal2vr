#pragma once
#include <mutex>
#include <map>
#include <string>
#include "openvr.h"
#include "vector.h"
#include "vgui_abi.h"
#include <chrono>
#include <atomic>
#include <string>

#define MAX_STR_LEN 256

class Game;
class IDirect3DTexture9;
class IDirect3DSurface9;
class ITexture;
class IHandleEntity;
class CGameTrace;
struct Ray_t;

namespace menu { class SettingsPanel; class SettingsHost; }


struct TrackedDevicePoseData 
{
	std::string TrackedDeviceName;
	Vector TrackedDevicePos;
	Vector TrackedDeviceVel;
	QAngle TrackedDeviceAng;
	QAngle TrackedDeviceAngVel;
};

struct SharedTextureHolder 
{
	vr::VRVulkanTextureData_t m_VulkanData;
	vr::Texture_t m_VRTexture;
};

class VR
{
public:
	Game *m_Game = nullptr;

	vr::IVRSystem *m_System = nullptr;
	vr::IVRInput *m_Input = nullptr;
	vr::IVROverlay *m_Overlay = nullptr;

	vr::VROverlayHandle_t m_MainMenuHandle;

	// In-game "VR SETTINGS" panel (menu/settings_panel.h). A small "VR SETTINGS" tab is shown next to the pause / main
	// menu; pointing at it opens the panel in front of the menu, BACK closes it. Every overlay exists twice (A/B):
	// new pixels go to the hidden one, which is then shown while the old one is hidden - uploading into a visible
	// overlay is what made the first version flicker.
	// The settings panel is several small overlays (see menu/settings_panel.h), each one twice so a new picture is
	// uploaded to the hidden copy and swapped in without a frame where nothing shows.
	static constexpr int kSettingsLayerCount = 35;		// = menu::SettingsPanel::kLayerCount (checked in vr_settings.cpp)
	vr::VROverlayHandle_t m_SettingsHandles[kSettingsLayerCount][2];
	int m_SettingsFront[kSettingsLayerCount] = {};
	bool m_SettingsShown[kSettingsLayerCount] = {};		// the layer's overlay is currently shown
	bool m_SettingsUploaded[kSettingsLayerCount] = {};	// the overlay holds a picture
	double m_SettingsLastUpload[kSettingsLayerCount] = {};	// seconds, steady clock
	int m_SettingsFails[kSettingsLayerCount] = {};
	vr::HmdMatrix34_t m_SettingsPose = {};
	vr::ETrackingUniverseOrigin m_SettingsSpace = vr::TrackingUniverseStanding;
	vr::VROverlayHandle_t m_TabHandles[2] = { vr::k_ulOverlayHandleInvalid, vr::k_ulOverlayHandleInvalid };   // idle / hovered
	menu::SettingsPanel *m_SettingsPanel = nullptr;
	menu::SettingsHost *m_SettingsHost = nullptr;
	bool m_SettingsOpen = false;		// the panel itself is up
	bool m_SettingsVisible = false;		// the panel is up
	bool m_SettingsHovered = false;
	bool m_TabVisible = false;
	bool m_TabHot = false;
	// Slide to another screen: waiting until its pictures are up, then animating. 0 = not.
	int m_NavSeen = 0;
	double m_NavWaiting = 0, m_NavStart = 0;
	float m_Slide = 1.f;				// 0 just started, 1 at rest
	// The mod's own laser for the menu (SteamVR's takes the controller buttons away while it is on a menu)
	vr::VROverlayHandle_t m_LaserHandle = vr::k_ulOverlayHandleInvalid;
	vr::VROverlayHandle_t m_LaserDotHandle = vr::k_ulOverlayHandleInvalid;
	vr::VRActionHandle_t m_MenuClick = vr::k_ulInvalidActionHandle;
	float m_Aim[2][6] = {};				// steadied pointer of each hand: origin, direction
	int m_MenuHand = 1;					// 0 left, 1 right: the hand that clicked last
	bool m_TriggerDown[2] = { true, true };	// true at first: a trigger still held from the game is not a click
	bool m_PressedPrevious = false;		// the trigger went down on the left panel

	// VR pause menu: the same panel, instead of Portal 2's pause screen, with the paused world in both eyes.
	VguiAbi m_Vgui;
	bool m_PauseMenuVR = true;			// config "PauseMenuVR": the VR pause and main menus
	float m_MenuDistance = 1.3f;		// config "MenuDistance", metres
	GameMenu m_VrMenu = GameMenu::None;		// which of the VR menus is up
	GameMenu m_GameMenu = GameMenu::None;	// which of Portal 2's menus is up (see ObserveMenus)
	bool m_MenuClassic = false;			// "Portal 2 menu" was chosen
	bool m_TabToMenu = false;			// the tab next to Portal 2's menu leads back to the VR menu
	int m_TabDrawnToMenu = 0;			// what the tab's pictures say at the moment
	int m_ExitSteps = 0;				// frames until the game's UI is brought back after leaving a level
	double m_PanelLostSince = 0;		// since when the menu has been out of view
	Vector m_PauseHeadAnchor = { 0,0,0 };	// head position when the menu opened
	std::atomic<long long> m_LastOwnWriteMs{ -1000000 };	// steady-clock ms of the panel's last write to config.txt (file changes right after it are its own)
	std::atomic<bool> m_SettingsReload{ false };		// config.txt was edited from outside: the panel redraws on the game thread
	std::atomic<long long> m_OwnConfigWriteStamp{ 0 };	// mtime of the last config.txt the panel wrote itself (no reload needed)
	//vr::VROverlayHandle_t m_HUDHandle;

	float m_HorizontalOffsetLeft;
	float m_VerticalOffsetLeft;
	float m_HorizontalOffsetRight;
	float m_VerticalOffsetRight;

	uint32_t m_RenderWidth;
	uint32_t m_RenderHeight;
	uint32_t m_AntiAliasing;
	uint32_t m_RenderWindow;
	float m_Aspect;
	float m_Fov;

	vr::VRTextureBounds_t m_TextureBounds[2];
	vr::TrackedDevicePose_t m_Poses[vr::k_unMaxTrackedDeviceCount];

	Vector m_EyeToHeadTransformPosLeft = { 0,0,0 };
	Vector m_EyeToHeadTransformPosRight = { 0,0,0 };

	Vector m_HmdForward;
	Vector m_HmdRight;
	Vector m_HmdUp;

	Vector m_HmdPosLocalInWorld = { 0,0,0 };

	Vector m_LeftControllerForward;
	Vector m_LeftControllerRight;
	Vector m_LeftControllerUp;

	Vector m_RightControllerForward;
	Vector m_RightControllerRight;
	Vector m_RightControllerUp;

	Vector m_ViewmodelForward;
	Vector m_ViewmodelRight;
	Vector m_ViewmodelUp;

	QAngle m_HmdAngAbs;

	Vector m_HmdPosRelativeRaw = { 0,0,0 };
	Vector m_HmdPosRelativeRawPrev = { 0,0,0 };

	Vector m_HmdPosRelative = { 0,0,0 };
	Vector m_HmdPosRelativePrev = { 0,0,0 };

	Vector m_AimPos = { 0, 0, 0 };
	bool m_Traced = false;

	Vector m_Center = { 0,0,0 };
	Vector m_SetupOrigin = { 0,0,0 };

	float m_HeightOffset = 0.0;

	// Room-scale: walking in your room moves the player (with collision) instead of only the camera.
	bool m_RoomScale = true;				// config "RoomScale"
	bool m_RoomScaleDriving = false;		// the last server tick could move the player; if not, the camera follows the head as before
	bool m_RoomScaleHasReference = false;
	bool m_RoomScaleSuspended = false;		// riding an elevator: the camera follows the head until it stops
	Vector m_RoomScalePrevHead = { 0,0,0 };	// head position (tracking space) already turned into player movement
	Vector m_RoomScaleLeftover = { 0,0,0 };	// how far the head is past where the body could go (walls), game units
	Vector m_RoomScaleLastBody = { 0,0,0 };
	bool m_WalkStickActive = false;
	bool m_RoomScalePortals = true;			// config "RoomScalePortals": walk and peek through portals
	bool m_RoomScaleCoasting = false;	// a push just ended and the body is still sliding
	unsigned long m_RoomScaleCoastTick = 0;	// when that slide began
	bool m_RoomScalePushing = false;		// the body is blocked: let the game's own movement follow the head
	vr::VROverlayHandle_t m_WallFadeHandle = vr::k_ulOverlayHandleInvalid;
	void UpdateWallFade();
	void HideWallFade();

	bool m_RecreateBeam = false;
	bool m_GunCollision = true;			// config "GunCollision": walls stop the gun in your hand
	Vector m_GunPush = { 0,0,0 };		// how far walls currently hold the gun away from the controller
	void *m_ServerPlayer = nullptr;		// the server's copy of you, and when it was last seen
	unsigned long m_ServerPlayerTick = 0;
	unsigned long m_VerticalMoveTick = 0;	// when you last went up or down
	void TraceGun(const Ray_t &ray, void *localPlayer, void *held, CGameTrace &trace);
	void UpdateGunCollision(void *localPlayer);
	float m_CrosshairSize = 1.0f;
	bool m_AimDotIsImage = false;

	// Portals
	float m_PortallingDetectionDistanceThreshold = 35.0f;
	bool m_ApplyPitchAndRollPortalRotationOffset = false;
	float m_CameraUprightRecoverySpeed = 0.2f;	// share of the remaining tilt removed every 1/90 s

	// Comfort vignette
	float m_VignetteWalking = 0.0f;			// 0 = off, 1 = black
	float m_VignetteAfterPortal = 1.0f;
	vr::VROverlayHandle_t m_VignetteHandle = vr::k_ulOverlayHandleInvalid;
	float m_VignetteAlpha = 0.0f;

	Vector m_LeftControllerPosAbs;											
	QAngle m_LeftControllerAngAbs;
	Vector m_RightControllerPosRel;											
	QAngle m_RightControllerAngAbs;

	Vector m_ViewmodelPosOffset;
	QAngle m_ViewmodelAngOffset;

	Vector m_ViewmodelPosCustomOffset; // Custom (from config) viewmodel position offset applied on top of hardcoded ones
    QAngle m_ViewmodelAngCustomOffset; // Custom (from config) viewmodel angle offset applied on top of hardcoded ones

	float m_Ipd;																	
	float m_EyeZ;

	Vector m_IntendedPositionOffset = { 0,0,0 };

	enum TextureID
	{
		Texture_None = -1,
		Texture_LeftEye,
		Texture_RightEye,
		Texture_HUD,
		Texture_Blank
	};

	ITexture *m_LeftEyeTexture;
	ITexture *m_RightEyeTexture;
	ITexture *m_HUDTexture;
	ITexture *m_BlankTexture = nullptr;

	IDirect3DSurface9 *m_D9LeftEyeSurface = nullptr;
	IDirect3DSurface9 *m_D9RightEyeSurface;
	IDirect3DSurface9 *m_D9HUDSurface;
	IDirect3DSurface9 *m_D9BlankSurface;

	SharedTextureHolder m_VKLeftEye;
	SharedTextureHolder m_VKRightEye;
	SharedTextureHolder m_VKBackBuffer;
	SharedTextureHolder m_VKHUD;
	SharedTextureHolder m_VKBlankTexture;

	bool m_IsVREnabled = false;
	bool m_IsInitialized = false;
	bool m_RenderedNewFrame = false;
	bool m_RenderedHud = false;
	bool m_CreatedVRTextures = false;
	bool m_DrawCrosshair = false;
	TextureID m_CreatingTextureID = Texture_None;

	bool m_PressedTurn = false;
	bool m_PushingThumbstick = false;
	bool m_PointerCreated = false;

	// action sets: the buttons, and the hidden one with the vibration outputs
	vr::VRActionSetHandle_t m_ActionSet;
	vr::VRActionSetHandle_t m_BaseActionSet;
	vr::VRActiveActionSet_t m_ActiveActionSets[2];

	// Console commands held down by a button (see HoldCommand)
	enum HeldButton { Held_Attack, Held_Attack2, Held_Jump, Held_Duck, Held_Use, Held_Reload, Held_Count };
	unsigned int m_HeldCommands = 0;
	void HoldCommand(HeldButton button, bool down);
	void ReleaseHeldCommands();

	// Vibration
	vr::VRActionHandle_t m_HapticLeft = vr::k_ulInvalidActionHandle;
	vr::VRActionHandle_t m_HapticRight = vr::k_ulInvalidActionHandle;
	float m_HapticStrength = 1.0f;			// config "HapticStrength": 0 = off
	void Pulse(bool gunHandOnly, float seconds, float strength);
	void MenuPulse(int hand, float seconds, float strength);	// 0 left, 1 right
	std::chrono::steady_clock::time_point m_MenuPulseEnd[2];	// per hand, so a weaker tap can't cut one off
	float m_MenuPulseStrength[2] = {};
	// The carried object is drawn at your hand, set each frame by UpdateHeldObject.
	void UpdateHeldObject(void *localPlayer);
	void *m_HeldRenderable = nullptr;
	void *m_HeldEntity = nullptr;
	Vector m_HeldDrawAt;
	QAngle m_HeldDrawAngles;
	// The same place seen from the other side of a portal the object is going through.
	VMatrix m_HeldPortal;
	bool m_HeldPortalValid = false;
	bool m_HeldReachesPortal = false;		// the hand holds it past a portal's surface right now
	Vector m_HeldFarAt;
	QAngle m_HeldFarAngles;
	bool m_HeldDrawTurned = false;			// also turned with the hand (redirection cube)
	float m_HeldObjectGap = 20.0f;			// config "HeldObjectGap": carried objects sit their own size plus this away

	// Controller button names for the game's hints
	const char *HintButton(const std::string &command);
	std::map<std::string, std::string> m_HintButtons;


	// The game's own vibrations, played on the controllers from the game's patterns.
	struct RumbleChannel
	{
		int effect = 0;						// 0 = free
		float scale = 1.0f;
		bool loop = false;
		std::chrono::steady_clock::time_point start;
	};
	static constexpr int kRumbleChannels = 4;
	RumbleChannel m_Rumble[kRumbleChannels];
	const uint8_t *m_RumbleTable = nullptr;	// the game's rumble object, which holds the patterns
	std::mutex m_RumbleLock;
	void OnGameRumble(const void *table, int effect, int data, int flags);
	void PlayGameRumble();
	std::chrono::steady_clock::time_point m_EventPulseEnd;	// a short kick of the mod's own is playing
	void StopGameRumble();

	bool m_WasHolding = false;
	float m_FallSampleZ = 0.0f;
	float m_FallSpeed = 0.0f;
	std::chrono::steady_clock::time_point m_FallSampleTime;
	void UpdateEventHaptics(const void *localPlayer);

	// Subtitles and hints: the game's HUD painted into its own texture, shown as a panel in front of you.
	// Portal 2's own settings, offered in the VR menu so you don't need the game's menus. -10 = not chosen
	// here, leave the game's setting alone.
	bool m_HudCaptured = false;				// this frame's HUD is in m_HUDTexture
	vr::VROverlayHandle_t m_HudOverlay = vr::k_ulOverlayHandleInvalid;
	void ShowHudPanel();
	void HideHudPanel();


	// Don't wait for the GPU to finish before handing the frame to SteamVR (config "FastSubmit").
	bool m_FastSubmit = true;

	// Physical crouch
	bool m_PhysicalCrouch = true;			// config "PhysicalCrouch"
	float m_CrouchDepth = 0.35f;			// config "CrouchDepth": metres below standing height
	float m_StandingHeight = -1000.0f;
	bool m_PhysicallyCrouched = false;
	bool m_CrouchCompensating = false;
	float m_CrouchLift = 0.0f;				// game units added back to the view while crouched
	bool UpdatePhysicalCrouch();
	void UpdateCrouchCompensation(const void *localPlayer);

	// actions
	vr::VRActionHandle_t m_ActionJump;
	vr::VRActionHandle_t m_ActionPrimaryAttack;
	vr::VRActionHandle_t m_ActionSecondaryAttack;
	vr::VRActionHandle_t m_ActionReload;
	vr::VRActionHandle_t m_ActionWalk;
	vr::VRActionHandle_t m_ActionTurn;
	vr::VRActionHandle_t m_ActionUse;
	vr::VRActionHandle_t m_ActionNextItem;
	vr::VRActionHandle_t m_ActionPrevItem;
	vr::VRActionHandle_t m_ActionResetPosition;
	vr::VRActionHandle_t m_ActionCrouch;
	vr::VRActionHandle_t m_ActionFlashlight;
	vr::VRActionHandle_t m_ActionActivateVR;
	vr::VRActionHandle_t m_MenuSelect;
	vr::VRActionHandle_t m_MenuBack;
	vr::VRActionHandle_t m_MenuUp;
	vr::VRActionHandle_t m_MenuDown;
	vr::VRActionHandle_t m_MenuLeft;
	vr::VRActionHandle_t m_MenuRight;
	vr::VRActionHandle_t m_Spray; 
	vr::VRActionHandle_t m_Scoreboard;
	vr::VRActionHandle_t m_ShowHUD;
	vr::VRActionHandle_t m_Pause;

	TrackedDevicePoseData m_HmdPose;
	TrackedDevicePoseData m_LeftControllerPose;
	TrackedDevicePoseData m_RightControllerPose;

	bool m_ApplyPortalRotationOffset = false;
	QAngle m_PortalRotationOffset = {0, 0, 0};
	QAngle m_RotationOffset = { 0, 0, 0 };
	bool m_OverrideEyeAngles = false;
	std::chrono::steady_clock::time_point m_PrevFrameTime;

	float m_TurnSpeed = 0.15;
	bool m_SnapTurning = true;
	float m_SnapTurnAngle = 45.0;
	bool m_LeftHanded = false;
	float m_VRScale = 43.2;
	float m_IpdScale = 1.0;
	bool m_6DOF = true;
	float m_HudDistance = 1.3;
	float m_HudSize = 4.0;
	bool m_HudAlwaysVisible = false;
	int m_AimMode = 2;

	VR() {};
	VR(Game *game);
	int SetActionManifest(const char *fileName);
	void InstallApplicationManifest(const char *fileName);
	void Update();
	void SetScreenSizeOverride(bool bState);
	void CreateVRTextures();
	void SubmitVRTextures();
	void RepositionOverlays();
	void GetPoses();
	void UpdatePosesAndActions();
	void GetViewParameters();
	void ProcessMenuInput();
	void InitSettingsPanel();
	void UpdateSettingsPanel(bool menuOpen);
	bool ProcessSettingsInput();
	void ObserveMenus();
	GameMenu MenuWanted() const;
	void SetVrMenu(GameMenu menu);
	void FollowSettingsPanel();
	void DrawSettingsTab();
	void InitMenuLaser();
	void ShowMenuLaser(const float origin[3], const float direction[3], float length);
	void HideMenuLaser();
	void PlaceSettingsLayers();
	void AnimateSettingsPanel();
	void BeginReturn();
	bool ControllerRay(vr::ETrackedControllerRole role, float origin[3], float direction[3]);
	bool TriggerHeld(int hand);
	void PlayMenuCue();
	void RepositionSettingsPanel();
	void HideSettingsOverlays();
	void HideSettingsLayers();
	void PrepareSettingsLayers();
	void CreateSettingsLayer(int l);
	void HideSettingsLayer(int l, bool forgetPicture = true);
	void UploadSettingsLayers();
	void ProcessInput();
	VMatrix VMatrixFromHmdMatrix(const vr::HmdMatrix34_t &hmdMat);
	vr::HmdMatrix34_t VMatrixToHmdMatrix(const VMatrix &vMat);
	vr::HmdMatrix34_t GetControllerTipMatrix(vr::ETrackedControllerRole controllerRole);
	bool CheckOverlayIntersectionForController(vr::VROverlayHandle_t overlayHandle, vr::ETrackedControllerRole controllerRole);
	QAngle GetRightControllerAbsAngle();
	QAngle& GetRightControllerAbsAngleConst();
	Vector GetRightControllerAbsPos(Vector eyePosition = {0, 0, 0});
	Vector GetRecommendedViewmodelAbsPos(Vector eyePosition);
	QAngle GetRecommendedViewmodelAbsAngle();
	void UpdateHMDAngles();
	void UpdateTracking();
	Vector GetViewAngle();
	Vector GetViewOrigin(Vector setupOrigin);
	bool PortalBetween(const Vector &point, VMatrix &matrix, const void *skip = nullptr);
	void ShotThroughPortal(Vector &start, Vector &direction);
	bool EyeNearPortal(const Vector &eye, bool through);
	bool m_HideOwnModel = false;			// set while drawing a view that looks through a portal
	Vector m_BodyAtView;					// where the copy of your body next to your eyes would be
	bool m_EffectsThroughPortal = false;	// gun through a portal, head not: gun and its effects show at the other portal
	VMatrix m_EffectsPortal;
	void *m_RoomScaleServerPlayer = nullptr;
	void TraceBody(const Ray_t &ray, unsigned int mask, IHandleEntity *passEntity, CGameTrace &trace);
	Vector GetViewOriginLeft(Vector setupOrigin);
	Vector GetViewOriginRight(Vector setupOrigin);
	bool PressedDigitalAction(vr::VRActionHandle_t &actionHandle, bool checkIfActionChanged = false);
	bool GetAnalogActionData(vr::VRActionHandle_t &actionHandle, vr::InputAnalogActionData_t &analogDataOut);
	void ResetPosition();
	bool IsRoomScaleDriving() const { return m_RoomScale && m_6DOF && m_RoomScaleDriving; }
	Vector GetHeadOffset() const;		// what the head's position adds to the camera and the controllers
	bool OverFloorPortal(const Vector &origin);
	void MovePlayerWithHead(uint8_t *serverPlayer, uint8_t *clientPlayer, IHandleEntity *passEntity);
	Vector SlideMove(IHandleEntity *passEntity, const Vector &start, const Vector &delta);
	void UpdateVignette(float walkAmount);

	// Aim: a dot drawn by SteamVR where the shot would land, plus the game's beam in AimMode 2.
	vr::VROverlayHandle_t m_AimDotHandle = vr::k_ulOverlayHandleInvalid;
	void UpdateAim(void *localPlayer);
	void UpdateAimDot(bool hasGun);
	void HideAimDot();
	void HideVignette();
	void GetPoseData(vr::TrackedDevicePose_t &poseRaw, TrackedDevicePoseData &poseOut);
	void ParseConfigFile();
	void WaitForConfigUpdate();
	Vector Trace(uint32_t* localPlayer, bool hitCreatures = false);
	Vector m_UseAimPos = { 0, 0, 0 };		// like m_AimPos, but turrets and the like count
	Vector TraceEye(uint32_t* localPlayer, Vector cameraPos, Vector eyePos, QAngle& eyeAngle);
};
