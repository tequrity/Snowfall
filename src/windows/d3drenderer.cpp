#include "d3drenderer.h"
#include "i18n.h"

#include "snowshader.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstring>
#include <string>

namespace Snowfall::Win
{

namespace
{
// Flake sprites: the shared Shader::FlakeBody (same look as the KWin and Linux renderers), premultiplied.
// POSITION = (x, y, u, v) in overlay pixels, COLOR = (r, g, b, alpha); alpha < 0 marks a halo.
const char *FlakeHlslHead = R"(
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
cbuffer Frame : register(b0) { float2 viewportSize; float2 pad; };
struct VsIn { float4 pos : POSITION; float4 color : COLOR0; };
struct VsOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR0; };
VsOut vsMain(VsIn v)
{
    VsOut o;
    float2 ndc = v.pos.xy / viewportSize * 2.0 - 1.0;
    o.pos = float4(ndc.x, -ndc.y, 0.0, 1.0);
    o.uv = v.pos.zw;
    o.color = v.color;
    return o;
}
)";
const char *FlakeHlslMain = R"(
float4 psMain(VsOut i) : SV_Target
{
    float halo = i.color.a < 0.0 ? 1.0 : 0.0;
    return flakeColor(i.uv, i.color.rgb, abs(i.color.a), halo);
}
)";

struct FrameConstants {
    float viewportW, viewportH, pad0, pad1;
};
struct DriftConstants { // layout of cbuffer DriftParams in Shader::HlslHead
    float viewportW, viewportH, texWidth, width, seed, time, opacity, pad0;
    float tintR, tintG, tintB, emission;
};

QString hr(const char *what, HRESULT h)
{
    return QStringLiteral("%1 (0x%2)").arg(QString::fromLatin1(what)).arg(quint32(h), 8, 16, QLatin1Char('0'));
}

bool compile(const std::string &src, const char *name, const char *entry, const char *target, ComPtr<ID3DBlob> &out, QString *error)
{
    ComPtr<ID3DBlob> errors;
    const HRESULT h = D3DCompile(src.data(), src.size(), name, nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                 &out, &errors);
    if (FAILED(h)) {
        *error = I18n::tr("Shader %1 did not compile: %2")
                     .arg(QString::fromLatin1(name),
                          errors ? QString::fromLatin1(static_cast<const char *>(errors->GetBufferPointer()), int(errors->GetBufferSize()))
                                 : hr("D3DCompile", h));
        return false;
    }
    return true;
}
} // namespace

bool D3DRenderer::init(QString *error)
{
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT h = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, UINT(std::size(levels)), D3D11_SDK_VERSION,
                                  &m_device, nullptr, &m_context);
    if (FAILED(h)) {
        // No usable GPU (virtual machine, remote desktop): Windows' software rasteriser draws the same picture.
        m_warp = true;
        h = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, UINT(std::size(levels)), D3D11_SDK_VERSION,
                              &m_device, nullptr, &m_context);
    }
    if (FAILED(h)) {
        *error = I18n::tr("Direct3D 11 is not available: %1").arg(hr("D3D11CreateDevice", h));
        return false;
    }
    ComPtr<IDXGIDevice> dxgiDevice;
    m_device.As(&dxgiDevice);
    ComPtr<IDXGIAdapter> adapter;
    dxgiDevice->GetAdapter(&adapter);
    adapter->GetParent(IID_PPV_ARGS(&m_factory));
    if (!m_factory) {
        *error = I18n::tr("DXGI 1.2 is not available (Windows 10 or newer is required)");
        return false;
    }
    h = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&m_dcomp));
    if (FAILED(h)) {
        *error = I18n::tr("DirectComposition is not available: %1").arg(hr("DCompositionCreateDevice", h));
        return false;
    }
    if (!createShaders(error)) {
        return false;
    }

    D3D11_BLEND_DESC blend{};
    auto &rt = blend.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = rt.SrcBlendAlpha = D3D11_BLEND_ONE; // premultiplied alpha, like glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)
    rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    m_device->CreateBlendState(&blend, &m_blend);

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.ScissorEnable = TRUE; // drifts are cut to the uncovered parts of their edge
    raster.DepthClipEnable = TRUE;
    m_device->CreateRasterizerState(&raster, &m_raster);

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    m_device->CreateSamplerState(&sampler, &m_sampler);

    D3D11_TEXTURE2D_DESC tex{};
    tex.Width = HeightTexels;
    tex.Height = 1;
    tex.MipLevels = 1;
    tex.ArraySize = 1;
    tex.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    tex.SampleDesc.Count = 1;
    tex.Usage = D3D11_USAGE_DYNAMIC;
    tex.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    tex.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    h = m_device->CreateTexture2D(&tex, nullptr, &m_heights);
    if (FAILED(h) || FAILED(m_device->CreateShaderResourceView(m_heights.Get(), nullptr, &m_heightsView))) {
        *error = hr("heights texture", h);
        return false;
    }

    auto makeBuffer = [this](UINT size, UINT bind, ComPtr<ID3D11Buffer> &out) {
        D3D11_BUFFER_DESC d{};
        d.ByteWidth = size;
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = bind;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        return SUCCEEDED(m_device->CreateBuffer(&d, nullptr, &out));
    };
    if (!makeBuffer(sizeof(FrameConstants), D3D11_BIND_CONSTANT_BUFFER, m_frameCb)
        || !makeBuffer(sizeof(DriftConstants), D3D11_BIND_CONSTANT_BUFFER, m_driftCb)
        || !makeBuffer(sizeof(DriftVertex) * 6, D3D11_BIND_VERTEX_BUFFER, m_driftVb)) {
        *error = I18n::tr("Could not create Direct3D buffers");
        return false;
    }
    return true;
}

bool D3DRenderer::createShaders(QString *error)
{
    ComPtr<ID3DBlob> vs, ps;
    const std::string flake = std::string(FlakeHlslHead) + Shader::FlakeBody + FlakeHlslMain;
    if (!compile(flake, "flake", "vsMain", "vs_4_0", vs, error) || !compile(flake, "flake", "psMain", "ps_4_0", ps, error)) {
        return false;
    }
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_flakeVs);
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &m_flakePs);
    const D3D11_INPUT_ELEMENT_DESC flakeLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    m_device->CreateInputLayout(flakeLayout, 2, vs->GetBufferPointer(), vs->GetBufferSize(), &m_flakeLayout);

    const std::string drift = std::string(Shader::HlslHead) + Shader::Body + Shader::HlslMain;
    if (!compile(drift, "drift", "vsMain", "vs_4_0", vs, error) || !compile(drift, "drift", "psMain", "ps_4_0", ps, error)) {
        return false;
    }
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_driftVs);
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &m_driftPs);
    const D3D11_INPUT_ELEMENT_DESC driftLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    m_device->CreateInputLayout(driftLayout, 2, vs->GetBufferPointer(), vs->GetBufferSize(), &m_driftLayout);
    if (!m_flakeVs || !m_flakePs || !m_driftVs || !m_driftPs || !m_flakeLayout || !m_driftLayout) {
        *error = I18n::tr("Could not create Direct3D shaders");
        return false;
    }
    return true;
}

void D3DRenderer::begin(ID3D11RenderTargetView *target, int width, int height, double originX, double originY)
{
    m_width = width;
    m_height = height;
    m_originX = originX;
    m_originY = originY;
    const float clear[4] = {0, 0, 0, 0};
    m_context->OMSetRenderTargets(1, &target, nullptr);
    m_context->ClearRenderTargetView(target, clear);
    D3D11_VIEWPORT vp{0, 0, float(width), float(height), 0, 1};
    m_context->RSSetViewports(1, &vp);
    m_context->RSSetState(m_raster.Get());
    const float factor[4] = {0, 0, 0, 0};
    m_context->OMSetBlendState(m_blend.Get(), factor, 0xffffffff);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    setScissor(originX, originX + width);
}

void D3DRenderer::setScissor(double left, double right)
{
    D3D11_RECT r;
    r.left = LONG(std::clamp(std::floor(left - m_originX), 0.0, double(m_width)));
    r.right = LONG(std::clamp(std::ceil(right - m_originX), 0.0, double(m_width)));
    r.top = 0;
    r.bottom = m_height;
    m_context->RSSetScissorRects(1, &r);
}

void D3DRenderer::drawFlakes(const std::vector<Flake> &flakes, const Settings &look, double time)
{
    Look::sprites(flakes, time, look, m_sprites);
    m_flakeScratch.clear();
    for (const Look::Sprite &sp : m_sprites) {
        const float x0 = float(sp.x - sp.half - m_originX), x1 = float(sp.x + sp.half - m_originX);
        const float y0 = float(sp.y - sp.half - m_originY), y1 = float(sp.y + sp.half - m_originY);
        if (x1 < 0 || y1 < 0 || x0 > m_width || y0 > m_height) {
            continue;
        }
        const float r = sp.color.r, g = sp.color.g, b = sp.color.b, a = sp.halo ? -sp.alpha : sp.alpha;
        m_flakeScratch.insert(m_flakeScratch.end(), {{x0, y0, 0, 0, r, g, b, a}, {x1, y0, 1, 0, r, g, b, a}, {x1, y1, 1, 1, r, g, b, a},
                                                     {x0, y0, 0, 0, r, g, b, a}, {x1, y1, 1, 1, r, g, b, a}, {x0, y1, 0, 1, r, g, b, a}});
    }
    if (m_flakeScratch.empty()) {
        return;
    }
    const UINT bytes = UINT(m_flakeScratch.size() * sizeof(FlakeVertex));
    if (bytes > m_flakeVbCapacity) {
        m_flakeVb.Reset();
        D3D11_BUFFER_DESC d{};
        d.ByteWidth = std::max<UINT>(bytes * 2, 64 * 1024);
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(m_device->CreateBuffer(&d, nullptr, &m_flakeVb))) {
            m_flakeVbCapacity = 0;
            return;
        }
        m_flakeVbCapacity = d.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(m_context->Map(m_flakeVb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        return;
    }
    std::memcpy(map.pData, m_flakeScratch.data(), bytes);
    m_context->Unmap(m_flakeVb.Get(), 0);
    if (SUCCEEDED(m_context->Map(m_frameCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        const FrameConstants c{float(m_width), float(m_height), 0, 0};
        std::memcpy(map.pData, &c, sizeof c);
        m_context->Unmap(m_frameCb.Get(), 0);
    }
    const UINT stride = sizeof(FlakeVertex), offset = 0;
    m_context->IASetVertexBuffers(0, 1, m_flakeVb.GetAddressOf(), &stride, &offset);
    m_context->IASetInputLayout(m_flakeLayout.Get());
    m_context->VSSetShader(m_flakeVs.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_frameCb.GetAddressOf());
    m_context->PSSetShader(m_flakePs.Get(), nullptr, 0);
    setScissor(m_originX, m_originX + m_width);
    m_context->Draw(UINT(m_flakeScratch.size()), 0);
}

void D3DRenderer::drawDrift(const Drift &drift, double x, double y, const std::vector<Segment> *visible, const Settings &look,
                            double time)
{
    const auto &h = drift.columns();
    const int n = static_cast<int>(h.size());
    if (n == 0 || drift.empty() || n > HeightTexels) {
        return;
    }
    const double x1 = x + drift.width();
    if (x1 < m_originX || x > m_originX + m_width || y < m_originY - 64 || y > m_originY + m_height + 64) {
        return; // not on this monitor
    }
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(m_context->Map(m_heights.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        return;
    }
    // Column heights as (R*255 + G)/2 px: exact under linear filtering, the same encoding as the KWin renderer.
    auto *px = static_cast<unsigned char *>(map.pData);
    double maxH = 0;
    for (int i = 0; i < n; ++i) {
        const double v = std::clamp(h[i] * 2.0, 0.0, 255.99);
        px[i * 4 + 0] = static_cast<unsigned char>(std::floor(v));
        px[i * 4 + 1] = static_cast<unsigned char>((v - std::floor(v)) * 255.0);
        px[i * 4 + 2] = 0;
        px[i * 4 + 3] = 255;
        maxH = std::max(maxH, double(h[i]));
    }
    std::memset(px + n * 4, 0, size_t(HeightTexels - n) * 4);
    m_context->Unmap(m_heights.Get(), 0);

    if (SUCCEEDED(m_context->Map(m_driftCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        const Look::DriftLook dl = Look::driftLook(look, time);
        const DriftConstants c{float(m_width), float(m_height), float(HeightTexels), float(drift.width()),
                               float(std::fmod(x * 0.0137 + y * 0.0071, 97.0)), float(std::fmod(time, 3600.0)), 1.0f, 0,
                               dl.tint.r, dl.tint.g, dl.tint.b, dl.emission};
        std::memcpy(map.pData, &c, sizeof c);
        m_context->Unmap(m_driftCb.Get(), 0);
    }
    // Quad covering the lumpy crest above and the overhang + contact shadow below the edge (as in the KWin renderer).
    const double above = maxH + 5.0, below = std::min(9.0, 0.32 * maxH) + 2.0 + 0.4 * maxH + 3.0;
    const float ax = float(x - m_originX), bx = float(x1 - m_originX);
    const float top = float(y - above - m_originY), bottom = float(y + below - m_originY);
    const float w = float(x1 - x), up = float(above), down = float(-below);
    const DriftVertex verts[6] = {{ax, top, 0, up}, {bx, top, w, up}, {bx, bottom, w, down},
                                  {ax, top, 0, up}, {bx, bottom, w, down}, {ax, bottom, 0, down}};
    if (FAILED(m_context->Map(m_driftVb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        return;
    }
    std::memcpy(map.pData, verts, sizeof verts);
    m_context->Unmap(m_driftVb.Get(), 0);

    const UINT stride = sizeof(DriftVertex), offset = 0;
    m_context->IASetVertexBuffers(0, 1, m_driftVb.GetAddressOf(), &stride, &offset);
    m_context->IASetInputLayout(m_driftLayout.Get());
    m_context->VSSetShader(m_driftVs.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_driftCb.GetAddressOf());
    m_context->PSSetShader(m_driftPs.Get(), nullptr, 0);
    m_context->PSSetConstantBuffers(0, 1, m_driftCb.GetAddressOf());
    m_context->PSSetShaderResources(0, 1, m_heightsView.GetAddressOf());
    m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    if (!visible) {
        setScissor(x - 8, x1 + 8);
        m_context->Draw(6, 0);
        return;
    }
    // A window on top hides parts of this edge: in KWin it simply paints over them, an overlay has to cut them out.
    for (const Segment &s : *visible) {
        setScissor(s.left, s.right);
        m_context->Draw(6, 0);
    }
}

} // namespace Snowfall::Win
