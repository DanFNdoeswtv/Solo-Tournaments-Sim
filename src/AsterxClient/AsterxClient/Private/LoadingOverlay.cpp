#include "pch.h"
#include "../Public/LoadingOverlay.h"
#include "../Public/Overlay.h"
#include "../../../Asterx/Asterx/Public/Configuration.h"
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winhttp.lib")

namespace
{
using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
PresentFn PresentOG = nullptr;

std::atomic<bool> bInitialized{ false };
std::atomic<bool> bShowOverlay{ false };
std::atomic<bool> bUseFncs{ false };

std::mutex ImageMutex;
std::vector<uint8_t> FncsJpg;
std::vector<uint8_t> CashCupJpg;
std::atomic<bool> bImagesFetched{ false };

ID3D11Device* Device = nullptr;
ID3D11DeviceContext* Context = nullptr;
ID3D11VertexShader* VS = nullptr;
ID3D11PixelShader* PS = nullptr;
ID3D11SamplerState* Sampler = nullptr;
ID3D11BlendState* Blend = nullptr;
ID3D11RasterizerState* Rast = nullptr;
ID3D11DepthStencilState* Depth = nullptr;
ID3D11ShaderResourceView* FncsSRV = nullptr;
ID3D11ShaderResourceView* CashCupSRV = nullptr;

bool FetchUrl(const wchar_t* Path, std::vector<uint8_t>& Out)
{
    Out.clear();
    HINTERNET Session = WinHttpOpen(L"AsterxClient/24.20", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!Session) return false;
    WinHttpSetTimeouts(Session, 1000, 1000, 2000, 3000);
    HINTERNET Connect = WinHttpConnect(Session, FConfiguration::BackendHost, (INTERNET_PORT)FConfiguration::BackendPort, 0);
    if (!Connect) { WinHttpCloseHandle(Session); return false; }
    HINTERNET Request = WinHttpOpenRequest(Connect, L"GET", Path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!Request) { WinHttpCloseHandle(Connect); WinHttpCloseHandle(Session); return false; }

    bool bOk = false;
    if (WinHttpSendRequest(Request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(Request, nullptr))
    {
        DWORD Status = 0, Size = sizeof(Status);
        WinHttpQueryHeaders(Request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &Status, &Size, WINHTTP_NO_HEADER_INDEX);
        if (Status == 200)
        {
            DWORD Avail = 0;
            while (WinHttpQueryDataAvailable(Request, &Avail) && Avail > 0)
            {
                size_t OldSize = Out.size();
                Out.resize(OldSize + Avail);
                DWORD Read = 0;
                if (!WinHttpReadData(Request, Out.data() + OldSize, Avail, &Read) || Read == 0)
                {
                    Out.resize(OldSize);
                    break;
                }
                Out.resize(OldSize + Read);
            }
            bOk = !Out.empty();
        }
    }
    WinHttpCloseHandle(Request);
    WinHttpCloseHandle(Connect);
    WinHttpCloseHandle(Session);
    return bOk;
}

void ImageFetchThread()
{
    std::vector<uint8_t> Fncs, CashCup;
    FetchUrl(L"/images/fncs_loading_screen.jpg", Fncs);
    FetchUrl(L"/images/cashcup_red_banner.jpg", CashCup);
    {
        std::lock_guard<std::mutex> Lock(ImageMutex);
        FncsJpg = std::move(Fncs);
        CashCupJpg = std::move(CashCup);
    }
    bImagesFetched.store(true);
}

ID3D11ShaderResourceView* CreateTextureFromMemory(const std::vector<uint8_t>& Bytes)
{
    if (!Device || Bytes.empty()) return nullptr;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    IWICImagingFactory* Factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Factory))) || !Factory)
        return nullptr;

    IStream* Stream = SHCreateMemStream(Bytes.data(), (UINT)Bytes.size());
    if (!Stream) { Factory->Release(); return nullptr; }

    IWICBitmapDecoder* Decoder = nullptr;
    ID3D11ShaderResourceView* SRV = nullptr;
    if (SUCCEEDED(Factory->CreateDecoderFromStream(Stream, nullptr, WICDecodeMetadataCacheOnLoad, &Decoder)) && Decoder)
    {
        IWICBitmapFrameDecode* Frame = nullptr;
        if (SUCCEEDED(Decoder->GetFrame(0, &Frame)) && Frame)
        {
            IWICFormatConverter* Converter = nullptr;
            if (SUCCEEDED(Factory->CreateFormatConverter(&Converter)) && Converter)
            {
                if (SUCCEEDED(Converter->Initialize(Frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
                {
                    UINT W = 0, H = 0;
                    Converter->GetSize(&W, &H);
                    if (W > 0 && H > 0)
                    {
                        std::vector<uint8_t> Pixels((size_t)W * H * 4);
                        if (SUCCEEDED(Converter->CopyPixels(nullptr, W * 4, (UINT)Pixels.size(), Pixels.data())))
                        {
                            D3D11_TEXTURE2D_DESC Desc{};
                            Desc.Width = W;
                            Desc.Height = H;
                            Desc.MipLevels = 1;
                            Desc.ArraySize = 1;
                            Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                            Desc.SampleDesc.Count = 1;
                            Desc.Usage = D3D11_USAGE_IMMUTABLE;
                            Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                            D3D11_SUBRESOURCE_DATA Init{};
                            Init.pSysMem = Pixels.data();
                            Init.SysMemPitch = W * 4;

                            ID3D11Texture2D* Tex = nullptr;
                            if (SUCCEEDED(Device->CreateTexture2D(&Desc, &Init, &Tex)) && Tex)
                            {
                                Device->CreateShaderResourceView(Tex, nullptr, &SRV);
                                Tex->Release();
                            }
                        }
                    }
                }
                Converter->Release();
            }
            Frame->Release();
        }
        Decoder->Release();
    }
    Stream->Release();
    Factory->Release();
    return SRV;
}

bool EnsureD3DResources(IDXGISwapChain* SwapChain)
{
    if (!Device)
    {
        if (FAILED(SwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&Device)) || !Device)
            return false;
        Device->GetImmediateContext(&Context);
    }
    if (!VS)
    {
        static const char* VsSrc =
            "struct Out { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };"
            "Out main(uint id : SV_VertexID) {"
            "  Out o;"
            "  o.uv = float2((id << 1) & 2, id & 2);"
            "  o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);"
            "  return o;"
            "}";
        static const char* PsSrc =
            "Texture2D tex : register(t0);"
            "SamplerState samp : register(s0);"
            "float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target {"
            "  return tex.Sample(samp, uv);"
            "}";
        ID3DBlob *VsBlob = nullptr, *PsBlob = nullptr;
        if (SUCCEEDED(D3DCompile(VsSrc, strlen(VsSrc), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &VsBlob, nullptr)) && VsBlob)
        {
            Device->CreateVertexShader(VsBlob->GetBufferPointer(), VsBlob->GetBufferSize(), nullptr, &VS);
            VsBlob->Release();
        }
        if (SUCCEEDED(D3DCompile(PsSrc, strlen(PsSrc), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &PsBlob, nullptr)) && PsBlob)
        {
            Device->CreatePixelShader(PsBlob->GetBufferPointer(), PsBlob->GetBufferSize(), nullptr, &PS);
            PsBlob->Release();
        }
        D3D11_SAMPLER_DESC SDesc{};
        SDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        SDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        SDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        SDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Device->CreateSamplerState(&SDesc, &Sampler);

        D3D11_BLEND_DESC BDesc{};
        BDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        Device->CreateBlendState(&BDesc, &Blend);

        D3D11_RASTERIZER_DESC RDesc{};
        RDesc.FillMode = D3D11_FILL_SOLID;
        RDesc.CullMode = D3D11_CULL_NONE;
        Device->CreateRasterizerState(&RDesc, &Rast);

        D3D11_DEPTH_STENCIL_DESC DDesc{};
        DDesc.DepthEnable = FALSE;
        Device->CreateDepthStencilState(&DDesc, &Depth);
    }
    if (bImagesFetched.load())
    {
        if (!FncsSRV && !FncsJpg.empty())
        {
            std::lock_guard<std::mutex> Lock(ImageMutex);
            if (!FncsSRV) FncsSRV = CreateTextureFromMemory(FncsJpg);
        }
        if (!CashCupSRV && !CashCupJpg.empty())
        {
            std::lock_guard<std::mutex> Lock(ImageMutex);
            if (!CashCupSRV) CashCupSRV = CreateTextureFromMemory(CashCupJpg);
        }
    }
    return VS && PS && Sampler;
}

HRESULT __stdcall PresentHook(IDXGISwapChain* SwapChain, UINT SyncInterval, UINT Flags)
{
    if (bShowOverlay.load() && EnsureD3DResources(SwapChain))
    {
        ID3D11ShaderResourceView* SRV = bUseFncs.load() ? FncsSRV : CashCupSRV;
        if (!SRV) SRV = FncsSRV ? FncsSRV : CashCupSRV;
        if (SRV)
        {
            ID3D11Texture2D* BackBuffer = nullptr;
            if (SUCCEEDED(SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&BackBuffer)) && BackBuffer)
            {
                ID3D11RenderTargetView* RTV = nullptr;
                if (SUCCEEDED(Device->CreateRenderTargetView(BackBuffer, nullptr, &RTV)) && RTV)
                {
                    D3D11_TEXTURE2D_DESC BBDesc{};
                    BackBuffer->GetDesc(&BBDesc);

                    ID3D11RenderTargetView* OldRTV = nullptr;
                    ID3D11DepthStencilView* OldDSV = nullptr;
                    Context->OMGetRenderTargets(1, &OldRTV, &OldDSV);

                    D3D11_VIEWPORT VP{};
                    VP.Width = (float)BBDesc.Width;
                    VP.Height = (float)BBDesc.Height;
                    VP.MaxDepth = 1.0f;

                    Context->OMSetRenderTargets(1, &RTV, nullptr);
                    Context->RSSetViewports(1, &VP);
                    Context->RSSetState(Rast);
                    Context->OMSetBlendState(Blend, nullptr, 0xFFFFFFFF);
                    Context->OMSetDepthStencilState(Depth, 0);
                    Context->IASetInputLayout(nullptr);
                    Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                    Context->VSSetShader(VS, nullptr, 0);
                    Context->PSSetShader(PS, nullptr, 0);
                    Context->PSSetShaderResources(0, 1, &SRV);
                    Context->PSSetSamplers(0, 1, &Sampler);
                    Context->Draw(3, 0);

                    ID3D11ShaderResourceView* NullSRV = nullptr;
                    Context->PSSetShaderResources(0, 1, &NullSRV);
                    Context->OMSetRenderTargets(1, &OldRTV, OldDSV);
                    if (OldRTV) OldRTV->Release();
                    if (OldDSV) OldDSV->Release();
                    RTV->Release();
                }
                BackBuffer->Release();
            }
        }
    }
    return PresentOG(SwapChain, SyncInterval, Flags);
}
}

void LoadingOverlay::Init()
{
    if (bInitialized.exchange(true))
        return;

    CreateThread(nullptr, 0, [](LPVOID) -> DWORD { ImageFetchThread(); return 0; }, nullptr, 0, nullptr);

    WNDCLASSEXW WC{ sizeof(WC), CS_CLASSDC, DefWindowProcW, 0, 0, GetModuleHandleW(nullptr), nullptr, nullptr, nullptr, nullptr, L"AsterxDummyDX11", nullptr };
    RegisterClassExW(&WC);
    HWND DummyWnd = CreateWindowW(WC.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, WC.hInstance, nullptr);

    DXGI_SWAP_CHAIN_DESC SD{};
    SD.BufferCount = 1;
    SD.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    SD.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    SD.OutputWindow = DummyWnd;
    SD.SampleDesc.Count = 1;
    SD.Windowed = TRUE;

    IDXGISwapChain* DummySC = nullptr;
    ID3D11Device* DummyDev = nullptr;
    D3D_FEATURE_LEVEL FL{};
    if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &SD, &DummySC, &DummyDev, &FL, nullptr)) && DummySC)
    {
        void** VTable = *(void***)DummySC;
        Hooking::Hook((uintptr_t)VTable[8], PresentHook, (void*&)PresentOG);
        ClientLog("[LoadingOverlay] D3D11 Present hooked\n");
        DummySC->Release();
        if (DummyDev) DummyDev->Release();
    }
    else
    {
        ClientLog("[LoadingOverlay] D3D11 dummy swapchain failed\n");
    }

    if (DummyWnd) DestroyWindow(DummyWnd);
    UnregisterClassW(WC.lpszClassName, WC.hInstance);
}

void LoadingOverlay::SetState(bool bShow, bool bFncs)
{
    bUseFncs.store(bFncs);
    bShowOverlay.store(bShow);
}
