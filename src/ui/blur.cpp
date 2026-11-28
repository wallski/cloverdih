#include "blur.h"

#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace Blur {

namespace {

    ID3D11Device* g_device = nullptr;
    ID3D11DeviceContext* g_ctx = nullptr;

    ID3D11VertexShader* g_vs = nullptr;
    ID3D11PixelShader* g_ps = nullptr;
    ID3D11SamplerState* g_smp = nullptr;
    ID3D11Buffer* g_cb = nullptr;
    ID3D11BlendState* g_blend = nullptr;
    ID3D11RasterizerState* g_rast = nullptr;
    ID3D11DepthStencilState* g_depth = nullptr;

    ID3D11Texture2D* g_srcTex = nullptr;
    ID3D11ShaderResourceView* g_srcSRV = nullptr;

    ID3D11Texture2D* g_aTex = nullptr;
    ID3D11RenderTargetView* g_aRTV = nullptr;
    ID3D11ShaderResourceView* g_aSRV = nullptr;

    ID3D11Texture2D* g_bTex = nullptr;
    ID3D11RenderTargetView* g_bRTV = nullptr;
    ID3D11ShaderResourceView* g_bSRV = nullptr;

    UINT g_width = 0;
    UINT g_height = 0;
    UINT g_blurW = 0;
    UINT g_blurH = 0;
    DXGI_FORMAT g_format = DXGI_FORMAT_R8G8B8A8_UNORM;
    bool g_ready = false;

    struct Params { float dirX; float dirY; float pad0; float pad1; };

    const char* kShaderSrc = R"(
cbuffer Params : register(b0) { float2 dir; float2 pad; };
Texture2D tex : register(t0);
SamplerState smp : register(s0);

struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.uv = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return o;
}

float4 PSBlur(VSOut i) : SV_Target {
    const float w[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };
    float4 c = tex.Sample(smp, i.uv) * w[0];
    [unroll] for (int k = 1; k < 5; ++k) {
        c += tex.Sample(smp, i.uv + dir * (float)k) * w[k];
        c += tex.Sample(smp, i.uv - dir * (float)k) * w[k];
    }
    return c;
}
)";

    void ReleaseSized()
    {
        if (g_srcSRV) { g_srcSRV->Release(); g_srcSRV = nullptr; }
        if (g_srcTex) { g_srcTex->Release(); g_srcTex = nullptr; }
        if (g_aSRV) { g_aSRV->Release(); g_aSRV = nullptr; }
        if (g_aRTV) { g_aRTV->Release(); g_aRTV = nullptr; }
        if (g_aTex) { g_aTex->Release(); g_aTex = nullptr; }
        if (g_bSRV) { g_bSRV->Release(); g_bSRV = nullptr; }
        if (g_bRTV) { g_bRTV->Release(); g_bRTV = nullptr; }
        if (g_bTex) { g_bTex->Release(); g_bTex = nullptr; }
        g_width = g_height = g_blurW = g_blurH = 0;
    }

    bool MakeColorTarget(UINT w, UINT h, DXGI_FORMAT format,
        ID3D11Texture2D** tex, ID3D11RenderTargetView** rtv, ID3D11ShaderResourceView** srv)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        if (FAILED(g_device->CreateTexture2D(&desc, nullptr, tex))) return false;
        if (rtv && FAILED(g_device->CreateRenderTargetView(*tex, nullptr, rtv))) return false;
        if (srv && FAILED(g_device->CreateShaderResourceView(*tex, nullptr, srv))) return false;
        return true;
    }

    bool Resize(UINT width, UINT height, DXGI_FORMAT format)
    {
        ReleaseSized();
        if (width == 0 || height == 0) return false;

        g_format = format;
        g_width = width;
        g_height = height;
        g_blurW = width / 2; if (g_blurW < 1) g_blurW = 1;
        g_blurH = height / 2; if (g_blurH < 1) g_blurH = 1;

        D3D11_TEXTURE2D_DESC srcDesc{};
        srcDesc.Width = g_width;
        srcDesc.Height = g_height;
        srcDesc.MipLevels = 1;
        srcDesc.ArraySize = 1;
        srcDesc.Format = g_format;
        srcDesc.SampleDesc.Count = 1;
        srcDesc.Usage = D3D11_USAGE_DEFAULT;
        srcDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        if (FAILED(g_device->CreateTexture2D(&srcDesc, nullptr, &g_srcTex))) return false;
        if (FAILED(g_device->CreateShaderResourceView(g_srcTex, nullptr, &g_srcSRV))) return false;

        if (!MakeColorTarget(g_blurW, g_blurH, DXGI_FORMAT_R8G8B8A8_UNORM,
            &g_aTex, &g_aRTV, &g_aSRV)) return false;
        if (!MakeColorTarget(g_blurW, g_blurH, DXGI_FORMAT_R8G8B8A8_UNORM,
            &g_bTex, &g_bRTV, &g_bSRV)) return false;

        return true;
    }

    void DrawPass(ID3D11RenderTargetView* target, ID3D11ShaderResourceView* source,
        UINT w, UINT h, float dirX, float dirY)
    {
        D3D11_VIEWPORT vp{};
        vp.Width = (float)w;
        vp.Height = (float)h;
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;

        Params params{ dirX, dirY, 0.0f, 0.0f };
        g_ctx->UpdateSubresource(g_cb, 0, nullptr, &params, 0, 0);

        g_ctx->OMSetRenderTargets(1, &target, nullptr);
        g_ctx->RSSetViewports(1, &vp);
        g_ctx->OMSetBlendState(g_blend, nullptr, 0xffffffff);
        g_ctx->OMSetDepthStencilState(g_depth, 0);
        g_ctx->RSSetState(g_rast);

        g_ctx->IASetInputLayout(nullptr);
        g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        g_ctx->VSSetShader(g_vs, nullptr, 0);
        g_ctx->PSSetShader(g_ps, nullptr, 0);
        g_ctx->PSSetConstantBuffers(0, 1, &g_cb);
        g_ctx->PSSetShaderResources(0, 1, &source);
        g_ctx->PSSetSamplers(0, 1, &g_smp);

        g_ctx->Draw(3, 0);

        ID3D11ShaderResourceView* nullSRV = nullptr;
        g_ctx->PSSetShaderResources(0, 1, &nullSRV);
    }

}

    bool Initialize(ID3D11Device* device)
    {
        if (!device) return false;
        g_device = device;
        device->GetImmediateContext(&g_ctx);
        if (!g_ctx) return false;

        ID3DBlob* vsBlob = nullptr;
        ID3DBlob* psBlob = nullptr;
        ID3DBlob* err = nullptr;

        if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr,
            "VSMain", "vs_4_0", 0, 0, &vsBlob, &err))) {
            if (err) err->Release();
            return false;
        }
        if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr,
            "PSBlur", "ps_4_0", 0, 0, &psBlob, &err))) {
            if (err) err->Release();
            vsBlob->Release();
            return false;
        }

        bool ok = true;
        ok = ok && SUCCEEDED(g_device->CreateVertexShader(vsBlob->GetBufferPointer(),
            vsBlob->GetBufferSize(), nullptr, &g_vs));
        ok = ok && SUCCEEDED(g_device->CreatePixelShader(psBlob->GetBufferPointer(),
            psBlob->GetBufferSize(), nullptr, &g_ps));

        vsBlob->Release();
        psBlob->Release();
        if (!ok) return false;

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(g_device->CreateSamplerState(&sd, &g_smp))) return false;

        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(Params);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(g_device->CreateBuffer(&bd, nullptr, &g_cb))) return false;

        D3D11_BLEND_DESC blendDesc{};
        blendDesc.RenderTarget[0].BlendEnable = FALSE;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(g_device->CreateBlendState(&blendDesc, &g_blend))) return false;

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        if (FAILED(g_device->CreateRasterizerState(&rd, &g_rast))) return false;

        D3D11_DEPTH_STENCIL_DESC dsDesc{};
        dsDesc.DepthEnable = FALSE;
        dsDesc.StencilEnable = FALSE;
        if (FAILED(g_device->CreateDepthStencilState(&dsDesc, &g_depth))) return false;

        g_ready = true;
        return true;
    }

    void Shutdown()
    {
        if (g_ctx) {
            ID3D11ShaderResourceView* nullSRV = nullptr;
            g_ctx->PSSetShaderResources(0, 1, &nullSRV);
        }
        ReleaseSized();

        if (g_vs) { g_vs->Release(); g_vs = nullptr; }
        if (g_ps) { g_ps->Release(); g_ps = nullptr; }
        if (g_smp) { g_smp->Release(); g_smp = nullptr; }
        if (g_cb) { g_cb->Release(); g_cb = nullptr; }
        if (g_blend) { g_blend->Release(); g_blend = nullptr; }
        if (g_rast) { g_rast->Release(); g_rast = nullptr; }
        if (g_depth) { g_depth->Release(); g_depth = nullptr; }
        if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }

        g_device = nullptr;
        g_ready = false;
    }

    void Capture(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swapChain)
    {
        if (!g_ready || !device || !context || !swapChain) return;
        if (!g_vs || !g_ps) return;

        ID3D11Texture2D* backbuffer = nullptr;
        if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer)) || !backbuffer)
            return;

        D3D11_TEXTURE2D_DESC bd{};
        backbuffer->GetDesc(&bd);

        if (bd.Width != g_width || bd.Height != g_height || g_format != bd.Format) {
            if (!Resize(bd.Width, bd.Height, bd.Format)) {
                backbuffer->Release();
                return;
            }
        }

        context->CopyResource(g_srcTex, backbuffer);
        backbuffer->Release();

        ID3D11RenderTargetView* oldRTV = nullptr;
        ID3D11DepthStencilView* oldDSV = nullptr;
        context->OMGetRenderTargets(1, &oldRTV, &oldDSV);
        UINT vpCount = 1;
        D3D11_VIEWPORT oldVP{};
        context->RSGetViewports(&vpCount, &oldVP);

        DrawPass(g_aRTV, g_srcSRV, g_blurW, g_blurH, 1.0f / (float)g_width, 0.0f);
        DrawPass(g_bRTV, g_aSRV, g_blurW, g_blurH, 0.0f, 1.0f / (float)g_blurH);

        context->OMSetRenderTargets(1, &oldRTV, oldDSV);
        if (vpCount > 0) context->RSSetViewports(vpCount, &oldVP);

        if (oldRTV) oldRTV->Release();
        if (oldDSV) oldDSV->Release();
    }

    ID3D11ShaderResourceView* SRV() { return g_bSRV; }
    bool Ready() { return g_ready && g_bSRV != nullptr; }

}