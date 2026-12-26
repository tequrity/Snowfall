// Direct3D 11 drawing of flakes and drifts into the overlays' swap chains. Same look as the KWin renderer:
// flakes are soft round sprites, drifts use the shared drift shader (src/effect/snowshader.h, compiled as HLSL).
#pragma once

#include "look.h"
#include "simulation.h"

#include <QString>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <vector>

namespace Snowfall::Win
{

using Microsoft::WRL::ComPtr;

class D3DRenderer
{
public:
    /// Creates the device (hardware, or WARP if there is no usable GPU) and the shaders.
    bool init(QString *error);
    bool isSoftware() const
    {
        return m_warp;
    }
    ID3D11Device *device() const
    {
        return m_device.Get();
    }
    IDXGIFactory2 *factory() const
    {
        return m_factory.Get();
    }
    IDCompositionDevice *composition() const
    {
        return m_dcomp.Get();
    }

    /// Start drawing into a target of the given size whose top-left is (originX, originY) on the desktop.
    void begin(ID3D11RenderTargetView *target, int width, int height, double originX, double originY);
    /// Flakes with the colour, glow and pulsing of `look` at `time` seconds (look.h).
    void drawFlakes(const std::vector<Flake> &flakes, const Settings &look, double time);
    /// A drift lying on a horizontal edge whose left end is at (x, y), desktop coordinates. `visible` limits it to
    /// the uncovered parts of the edge (nullptr = draw it whole).
    void drawDrift(const Drift &drift, double x, double y, const std::vector<Segment> *visible, const Settings &look, double time);

private:
    static constexpr int HeightTexels = 4096;
    struct FlakeVertex {
        float x, y, u, v, r, g, b, a; // a < 0: a halo
    };
    struct DriftVertex {
        float x, y, lx, ly;
    };
    bool createShaders(QString *error);
    void setScissor(double left, double right);

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGIFactory2> m_factory;
    ComPtr<IDCompositionDevice> m_dcomp;
    ComPtr<ID3D11VertexShader> m_flakeVs, m_driftVs;
    ComPtr<ID3D11PixelShader> m_flakePs, m_driftPs;
    ComPtr<ID3D11InputLayout> m_flakeLayout, m_driftLayout;
    ComPtr<ID3D11Buffer> m_flakeVb, m_driftVb, m_frameCb, m_driftCb;
    UINT m_flakeVbCapacity = 0;
    ComPtr<ID3D11Texture2D> m_heights;
    ComPtr<ID3D11ShaderResourceView> m_heightsView;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11BlendState> m_blend;
    ComPtr<ID3D11RasterizerState> m_raster;
    bool m_warp = false;
    int m_width = 0, m_height = 0;
    double m_originX = 0, m_originY = 0;
    std::vector<FlakeVertex> m_flakeScratch;
    std::vector<Look::Sprite> m_sprites;
};

} // namespace Snowfall::Win
