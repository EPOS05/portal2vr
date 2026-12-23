// The moving picture for an overlay, handed to SteamVR the same way as the eye and menu pictures: a texture of the
// game's own Direct3D 9 device (which is our Vulkan one). No flicker, and no copy through SteamVR's message queue as
// with SetOverlayRaw.
#pragma once
#include <d3d9_vr.h>
#include <cstring>
#include "openvr.h"
#include "tga.h"

namespace menu {

class VideoTexture
{
    IDirect3DSurface9 *staging_ = nullptr;      // written by the processor
    IDirect3DTexture9 *texture_ = nullptr;      // read by SteamVR
    IDirect3DSurface9 *surface_ = nullptr;
    vr::VRVulkanTextureData_t vulkan_ = {};
    vr::Texture_t shared_ = {};
    int width_ = 0, height_ = 0;

    void release()
    {
        if (surface_) surface_->Release();
        if (texture_) texture_->Release();
        if (staging_) staging_->Release();
        surface_ = staging_ = nullptr;
        texture_ = nullptr;
    }

    bool create(IDirect3DDevice9 *device, int width, int height)
    {
        release();
        if (FAILED(device->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging_, nullptr))
            || FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                            &texture_, nullptr))
            || FAILED(texture_->GetSurfaceLevel(0, &surface_)))
        {
            release();
            return false;
        }
        D3D9_TEXTURE_VR_DESC desc = {};
        if (FAILED(g_D3DVR9->GetVRDesc(surface_, &desc)))
        {
            release();
            return false;
        }
        std::memcpy(&vulkan_, &desc, sizeof(vulkan_));      // the two structures match
        shared_ = { &vulkan_, vr::TextureType_Vulkan, vr::ColorSpace_Auto };
        width_ = width;
        height_ = height;
        return true;
    }

public:
    // `p` holds blue first (as Direct3D 9 wants it). nullptr if the texture cannot be made.
    const vr::Texture_t *upload(IDirect3DDevice9 *device, const Picture &p)
    {
        if (!device || !g_D3DVR9) return nullptr;
        if ((!surface_ || width_ != p.width || height_ != p.height) && !create(device, p.width, p.height))
            return nullptr;
        D3DLOCKED_RECT locked;
        if (FAILED(staging_->LockRect(&locked, nullptr, 0))) return nullptr;
        for (int y = 0; y < p.height; ++y)
            std::memcpy(static_cast<uint8_t *>(locked.pBits) + (size_t)y * locked.Pitch,
                        p.rgba.data() + (size_t)y * p.width * 4, (size_t)p.width * 4);
        staging_->UnlockRect();
        if (FAILED(device->UpdateSurface(staging_, nullptr, surface_, nullptr))) return nullptr;
        g_D3DVR9->WaitDeviceIdle();                         // the copy is done before SteamVR reads
        return &shared_;
    }
};

} // namespace menu
