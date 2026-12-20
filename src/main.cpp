
#define _UNICODE
#include <d3d9.h>
#include <dshow.h>
#include <dwmapi.h>
#include <vmr9.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
using namespace std;
template <class T>
using Ptr = Microsoft::WRL::ComPtr<T>;
template <class T>
HRESULT create(REFCLSID cls, Ptr<T>& obj) {
  return CoCreateInstance(cls, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(obj.ReleaseAndGetAddressOf()));
}
struct Device {
  wstring name;
  Ptr<IMoniker> mon;
};
vector<Device> devices;
int selected = -1;
void scan() {
  devices.clear();
  selected = -1;
  Ptr<ICreateDevEnum> sys;
  Ptr<IEnumMoniker> it;
  if (FAILED(create(CLSID_SystemDeviceEnum, sys)) ||
      sys->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &it, 0) !=
          S_OK)
    return;
  Ptr<IMoniker> m;
  while (it->Next(1, m.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
    Ptr<IPropertyBag> bag;
    VARIANT val;
    VariantInit(&val);
    if (SUCCEEDED(m->BindToStorage(nullptr, nullptr,
                                   IID_PPV_ARGS(bag.GetAddressOf()))) &&
        SUCCEEDED(bag->Read(L"FriendlyName", &val, nullptr)) &&
        val.vt == VT_BSTR) {
      if (!wcsicmp(val.bstrVal, L"USB Video")) selected = devices.size();
      devices.push_back({val.bstrVal, m});
    }
    VariantClear(&val);
  }
}
Ptr<IGraphBuilder> graph;
Ptr<ICaptureGraphBuilder2> builder;
Ptr<IBaseFilter> input, renderer;
Ptr<IAMStreamConfig> config;
Ptr<IVMRWindowlessControl9> display;
Ptr<IMediaControl> control;
struct Mode {
  int index, w, h, fps;
  wstring type;
  wstring label() const {
    return to_wstring(w) + L" × " + to_wstring(h) + L"    " + to_wstring(fps) +
           L" fps    " + type;
  }
};
vector<Mode> modes;
int capsize;
void releaseType(AM_MEDIA_TYPE* t) {
  if (!t) return;
  CoTaskMemFree(t->pbFormat);
  if (t->pUnk) t->pUnk->Release();
  CoTaskMemFree(t);
}
HRESULT prepare() {
  if (selected < 0) return E_FAIL;
  HRESULT hr = devices[selected].mon->BindToObject(
      nullptr, nullptr, IID_PPV_ARGS(input.GetAddressOf()));
  if (FAILED(hr)) return hr;
  if (FAILED(create(CLSID_FilterGraph, graph)) ||
      FAILED(create(CLSID_CaptureGraphBuilder2, builder)) ||
      FAILED(builder->SetFiltergraph(graph.Get())) ||
      FAILED(graph->AddFilter(input.Get(), L"Entrada")))
    return E_FAIL;
  modes.clear();
  if (SUCCEEDED(builder->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                                       input.Get(), IID_IAMStreamConfig,
                                       (void**)config.GetAddressOf()))) {
    int n = 0;
    if (SUCCEEDED(config->GetNumberOfCapabilities(&n, &capsize))) {
      vector<BYTE> buf(capsize);
      for (int i = 0; i < n; i++) {
        AM_MEDIA_TYPE* t = nullptr;
        if (config->GetStreamCaps(i, &t, buf.data()) != S_OK) continue;
        if (t->formattype == FORMAT_VideoInfo &&
            t->cbFormat >= sizeof(VIDEOINFOHEADER)) {
          auto v = (VIDEOINFOHEADER*)t->pbFormat;
          auto b = v->bmiHeader;
          wchar_t type[5] = {};
          for (int j = 0; j < 4; j++)
            type[j] = (b.biCompression >> (8 * j)) & 255;
          modes.push_back({i, (int)b.biWidth, (int)abs(b.biHeight),
                           v->AvgTimePerFrame > 0
                               ? int(10000000.0 / v->AvgTimePerFrame + 0.5)
                               : 0,
                           b.biCompression ? type : L"RGB"});
        }
        releaseType(t);
      }
    }
  }
  return S_OK;
}
HWND window;
#include <audioclient.h>
#include <commctrl.h>
#include <emmintrin.h>
#include <mmdeviceapi.h>
#include <qedit.h>

#include <atomic>
#include <thread>
namespace adjust {
const int defaults[] = {0, 100, 100, 0, 100};
const int lows[] = {-100, 0, 0, 0, 0}, highs[] = {100, 200, 200, 100, 100};
const wchar_t* names[] = {L"Brilho", L"Contraste", L"Saturação", L"Nitidez",
                          L"Volume mono"};
atomic<int> values[5];
wstring path;
void load() {
  wchar_t dir[32768] = {};
  GetEnvironmentVariableW(L"LOCALAPPDATA", dir, 32768);
  path = wstring(dir) + L"\\VisorUSB";
  CreateDirectoryW(path.c_str(), nullptr);
  path += L"\\ajustes.ini";
  for (int i = 0; i < 5; i++)
    values[i] = clamp((int)GetPrivateProfileIntW(L"Visor", names[i],
                                                 defaults[i], path.c_str()),
                      lows[i], highs[i]);
}
void save() {
  for (int i = 0; i < 5; i++)
    WritePrivateProfileStringW(L"Visor", names[i],
                               to_wstring(values[i]).c_str(), path.c_str());
}
struct Filter : ISampleGrabberCB {
  int width = 0, height = 0;

  vector<BYTE> original;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (id != IID_IUnknown && id != IID_ISampleGrabberCB) return E_NOINTERFACE;
    *object = static_cast<ISampleGrabberCB*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
  ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE BufferCB(double, BYTE*, LONG) override {
    return E_NOTIMPL;
  }
  bool format(const AM_MEDIA_TYPE& mt) {
    if (mt.subtype != MEDIASUBTYPE_RGB32 || mt.formattype != FORMAT_VideoInfo ||
        mt.cbFormat < sizeof(VIDEOINFOHEADER))
      return false;
    auto b = ((VIDEOINFOHEADER*)mt.pbFormat)->bmiHeader;
    width = b.biWidth;
    height = abs(b.biHeight);
    return width > 0 && width <= 16384 && height > 0 && height <= 16384;
  }
  HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample* sample) override {
    AM_MEDIA_TYPE* mt = nullptr;
    if (sample->GetMediaType(&mt) == S_OK) {
      if (!format(*mt)) width = 0;
      releaseType(mt);
    }
    BYTE* p = nullptr;
    if (width <= 0 || height <= 0 || FAILED(sample->GetPointer(&p)) ||
        sample->GetActualDataLength() < 4 * width * height)
      return S_OK;

    int brightness = values[0], contrast = values[1], sat = values[2],
        sharp = values[3];
    if (!brightness && contrast == 100 && sat == 100 && !sharp) return S_OK;
    int pitch = 4 * width;
    if (sharp) original.assign(p, p + pitch * height);
    const auto zero = _mm_setzero_si128(), mid = _mm_set1_epi16(128);
    const auto brightnessV = _mm_set1_epi16(128 + brightness * 128 / 100);
    const auto gain = _mm_set1_epi16(contrast * 64 / 100);
    const auto color = _mm_set1_epi16(sat * 64 / 100);
    const auto edge = _mm_set1_epi16(sharp);
    auto transform = [&](__m128i pix, __m128i blur) {
      if (sharp) {
        auto delta = _mm_sub_epi16(pix, blur);
        auto detail = _mm_srai_epi16(_mm_mullo_epi16(delta, edge), 6);
        pix = _mm_max_epi16(zero, _mm_min_epi16(_mm_set1_epi16(255),
                                                _mm_add_epi16(pix, detail)));
      }
      if (sat != 100) {
        auto gray =
            _mm_madd_epi16(pix, _mm_setr_epi16(29, 150, 77, 0, 29, 150, 77, 0));
        gray = _mm_add_epi32(gray,
                             _mm_shuffle_epi32(gray, _MM_SHUFFLE(2, 3, 0, 1)));
        gray = _mm_srli_epi32(gray, 8);
        gray = _mm_or_si128(gray, _mm_slli_epi32(gray, 16));
        auto delta = _mm_mullo_epi16(_mm_sub_epi16(pix, gray), color);
        pix = _mm_add_epi16(gray, _mm_srai_epi16(delta, 6));
        pix = _mm_max_epi16(zero, _mm_min_epi16(_mm_set1_epi16(255), pix));
      }
      auto adjusted = _mm_mullo_epi16(_mm_sub_epi16(pix, mid), gain);
      return _mm_add_epi16(brightnessV, _mm_srai_epi16(adjusted, 6));
    };
    auto read = [](BYTE* address) {
      return _mm_loadu_si128((__m128i*)address);
    };
    for (int row = 0; row < height; row++) {
      BYTE* dst = p + row * pitch;
      BYTE* src = sharp ? original.data() + row * pitch : dst;
      for (int j = 0; j + 16 <= pitch; j += 16) {
        auto in = read(src + j), blur = in;
        if (sharp && row && row + 1 < height && j && j + 16 < pitch) {
          auto vertical =
              _mm_avg_epu8(read(src + j - pitch), read(src + j + pitch));
          auto horizontal = _mm_avg_epu8(read(src + j - 4), read(src + j + 4));
          blur = _mm_avg_epu8(vertical, horizontal);
        }
        auto lo = transform(_mm_unpacklo_epi8(in, zero),
                            _mm_unpacklo_epi8(blur, zero));
        auto hi = transform(_mm_unpackhi_epi8(in, zero),
                            _mm_unpackhi_epi8(blur, zero));
        auto result =
            _mm_or_si128(_mm_packus_epi16(lo, hi), _mm_set1_epi32(0xff000000));
        _mm_storeu_si128((__m128i*)(dst + j), result);
      }
    }
    return S_OK;
  }
} filter;
HRESULT route() {
  Ptr<IBaseFilter> middle;
  Ptr<ISampleGrabber> grab;
  HRESULT hr = create(CLSID_SampleGrabber, middle);
  if (FAILED(hr) || FAILED(hr = middle.As(&grab)) ||
      FAILED(hr = graph->AddFilter(middle.Get(), L"Ajustes")))
    return hr;
  AM_MEDIA_TYPE fmt = {};
  fmt.majortype = MEDIATYPE_Video;
  fmt.subtype = MEDIASUBTYPE_RGB32;
  fmt.formattype = FORMAT_VideoInfo;
  if (FAILED(hr = grab->SetMediaType(&fmt))) return hr;
  Ptr<IBaseFilter> decoder;
  AM_MEDIA_TYPE* original = nullptr;
  if (config && config->GetFormat(&original) == S_OK) {
    bool compressed = original->subtype == MEDIASUBTYPE_MJPG;
    releaseType(original);
    if (compressed) {
      Ptr<IPin> from, to;
      if (FAILED(hr = create(CLSID_MjpegDec, decoder)) ||
          FAILED(hr = graph->AddFilter(decoder.Get(), L"MJPEG")) ||
          FAILED(hr = builder->FindPin(input.Get(), PINDIR_OUTPUT,
                                       &PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                                       TRUE, 0, from.GetAddressOf())) ||
          FAILED(hr = builder->FindPin(decoder.Get(), PINDIR_INPUT, nullptr,
                                       nullptr, TRUE, 0, to.GetAddressOf())) ||
          FAILED(hr = graph->ConnectDirect(from.Get(), to.Get(), nullptr)))
        return hr;
    }
  }
  if (decoder)
    hr = builder->RenderStream(nullptr, &MEDIATYPE_Video, decoder.Get(),
                               middle.Get(), renderer.Get());
  else
    hr = builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                               input.Get(), middle.Get(), renderer.Get());
  if (FAILED(hr)) return hr;
  AM_MEDIA_TYPE mt = {};
  if (FAILED(hr = grab->GetConnectedMediaType(&mt))) return hr;
  bool ok = filter.format(mt);
  CoTaskMemFree(mt.pbFormat);
  if (mt.pUnk) mt.pUnk->Release();
  if (!ok) return E_FAIL;
  return grab->SetCallback(&filter, 0);
}
}  // namespace adjust

namespace sound {
atomic<bool> quit{false}, muted{false};

atomic<HRESULT> result{S_FALSE};
thread worker;
#define TRY_AUDIO(x)               \
  do {                             \
    HRESULT code = (x);            \
    if (FAILED(code)) return code; \
  } while (0)
HRESULT stream() {
  Ptr<IMMDeviceEnumerator> e;
  Ptr<IMMDeviceCollection> list;
  Ptr<IMMDevice> src, dest;
  TRY_AUDIO(create(__uuidof(MMDeviceEnumerator), e));
  TRY_AUDIO(e->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE,
                                  list.GetAddressOf()));
  UINT count = 0;
  TRY_AUDIO(list->GetCount(&count));
  const PROPERTYKEY nameKey = {
      {0xa45c254e,
       0xdf1c,
       0x4efd,
       {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}},
      14};
  for (UINT i = 0; i < count; i++) {
    Ptr<IMMDevice> d;
    Ptr<IPropertyStore> props;
    if (FAILED(list->Item(i, d.GetAddressOf())) ||
        FAILED(d->OpenPropertyStore(STGM_READ, props.GetAddressOf())))
      continue;
    PROPVARIANT val = {};
    if (SUCCEEDED(props->GetValue(nameKey, &val)) && val.vt == VT_LPWSTR &&
        wcsstr(val.pwszVal, L"USB Digital Audio"))
      src = d;
    PropVariantClear(&val);
    if (src) break;
  }
  if (!src) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
  TRY_AUDIO(
      e->GetDefaultAudioEndpoint(eRender, eMultimedia, dest.GetAddressOf()));
  Ptr<IAudioClient> in, out;
  TRY_AUDIO(src->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                          (void**)in.GetAddressOf()));
  TRY_AUDIO(dest->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                           (void**)out.GetAddressOf()));
  WAVEFORMATEX* fmt = nullptr;
  TRY_AUDIO(in->GetMixFormat(&fmt));
  int n = fmt->nChannels;
  DWORD hz = fmt->nSamplesPerSec;

  bool fp = fmt->wBitsPerSample == 32 &&
            (fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
             (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
              ((WAVEFORMATEXTENSIBLE*)fmt)->SubFormat.Data1 ==
                  WAVE_FORMAT_IEEE_FLOAT));
  HRESULT init = fp && n ? in->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 600000,
                                          0, fmt, nullptr)
                         : E_INVALIDARG;
  CoTaskMemFree(fmt);
  TRY_AUDIO(init);
  WAVEFORMATEX stereo = {WAVE_FORMAT_IEEE_FLOAT, 2, hz, hz * 8, 8, 32, 0};
  const DWORD autoConvert = 0x80000000u;
  TRY_AUDIO(out->Initialize(AUDCLNT_SHAREMODE_SHARED, autoConvert, 600000, 0,
                            &stereo, nullptr));
  Ptr<IAudioCaptureClient> reader;
  Ptr<IAudioRenderClient> writer;
  TRY_AUDIO(in->GetService(IID_PPV_ARGS(reader.GetAddressOf())));
  TRY_AUDIO(out->GetService(IID_PPV_ARGS(writer.GetAddressOf())));
  UINT32 capacity = 0;
  TRY_AUDIO(out->GetBufferSize(&capacity));
  TRY_AUDIO(in->Start());
  bool started = false;
  while (!quit) {
    UINT32 available = 0;
    TRY_AUDIO(reader->GetNextPacketSize(&available));
    if (!available) {
      Sleep(2);
      continue;
    }
    BYTE *data = nullptr, *buffer = nullptr;
    UINT32 len = 0, pad = 0;
    DWORD flags = 0;
    TRY_AUDIO(reader->GetBuffer(&data, &len, &flags, nullptr, nullptr));
    TRY_AUDIO(out->GetCurrentPadding(&pad));
    if (len && len <= capacity - pad) {
      TRY_AUDIO(writer->GetBuffer(len, &buffer));
      auto inputSamples = (float*)data, outputSamples = (float*)buffer;
      bool silent = muted || (flags & AUDCLNT_BUFFERFLAGS_SILENT);
      float gain = adjust::values[4].load() / 100.0f;
      for (UINT32 i = 0; i < len; i++) {
        float sample = 0;
        if (!silent)
          for (int c = 0; c < n; c++) sample += inputSamples[i * n + c];
        sample = sample * gain / n;

        outputSamples[2 * i] = outputSamples[2 * i + 1] = sample;
      }
      TRY_AUDIO(writer->ReleaseBuffer(len, 0));
      if (!started && pad + len >= min<DWORD>(capacity / 2, hz / 50)) {
        TRY_AUDIO(out->Start());
        started = true;
      }

      if (started && result != S_OK) {
        result = S_OK;
        PostMessage(window, WM_APP + 1, 0, 0);
      }
    }
    TRY_AUDIO(reader->ReleaseBuffer(len));
  }
  in->Stop();
  out->Stop();
  return S_OK;
}
void halt() {
  quit = true;
  if (worker.joinable()) worker.join();
}
void start() {
  halt();
  quit = false;
  result = S_FALSE;
  worker = thread([] {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
      hr = stream();
      CoUninitialize();
    }
    result = hr;
    if (!quit) PostMessage(window, WM_APP + 1, 0, 0);
  });
}
}  // namespace sound

bool full = false, live = false;
WINDOWPLACEMENT placement = {sizeof(placement)};
wstring status = L"Procurando USB Video…", choice = L"USB Video";
int mode = -2;
void stop() {
  sound::halt();
  live = false;
  if (control) control->Stop();
  control.Reset();
  display.Reset();
  renderer.Reset();
  config.Reset();
  input.Reset();
  builder.Reset();
  graph.Reset();
}
void resizeVideo() {
  RECT r;
  GetClientRect(window, &r);
  if (display && r.right && r.bottom) display->SetVideoPosition(nullptr, &r);
}
HRESULT play() {
  HRESULT hr = prepare();
  if (FAILED(hr)) return hr;
  if (mode == -2) {
    mode = -1;
    for (auto& m : modes)
      if (m.w == 1920 && m.h == 1080 && m.type == L"MJPG") {
        mode = m.index;
        break;
      }
  }
  if (mode >= 0 && config) {
    vector<BYTE> buf(capsize);
    AM_MEDIA_TYPE* t = nullptr;
    if (config->GetStreamCaps(mode, &t, buf.data()) != S_OK) return E_FAIL;
    hr = config->SetFormat(t);
    releaseType(t);
    if (FAILED(hr)) return hr;
  }
  Ptr<IVMRFilterConfig9> vm;
  if (FAILED(hr = create(CLSID_VideoMixingRenderer9, renderer)) ||
      FAILED(hr = graph->AddFilter(renderer.Get(), L"Visor")) ||
      FAILED(hr = renderer.As(&vm)) ||
      FAILED(hr = vm->SetRenderingMode(VMR9Mode_Windowless)) ||
      FAILED(hr = renderer.As(&display)) ||
      FAILED(hr = display->SetVideoClippingWindow(window)))
    return hr;
  display->SetAspectRatioMode(VMR9ARMode_LetterBox);
  hr = adjust::route();
  if (FAILED(hr)) return hr;
  resizeVideo();
  Ptr<IMediaFilter> filter;
  if (SUCCEEDED(graph.As(&filter))) filter->SetSyncSource(nullptr);
  if (FAILED(hr = graph.As(&control))) return hr;
  return control->Run();
}
void connectVideo() {
  stop();
  modes.clear();
  scan();
  selected = -1;
  for (int i = 0; i < (int)devices.size(); i++)
    if (!wcsicmp(choice.c_str(), devices[i].name.c_str())) {
      selected = i;
      break;
    }
  status = L"Conecte " + choice +
           L" e pressione R.\nBotão direito para escolher outra entrada.";
  if (selected >= 0) {
    auto hr = play();
    if (FAILED(hr) && mode >= 0 &&
        hr != HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES)) {
      stop();
      mode = -1;
      hr = play();
    }
    live = SUCCEEDED(hr);
    if (!live) {
      stop();
      if (hr == HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES))
        status =
            L"Não foi possível iniciar o vídeo.\nDesative a entrada no OBS ou "
            L"em outro aplicativo e pressione R.\nSe continuar, tente outra "
            L"porta USB.";
      else
        status = L"Não foi possível abrir " + choice +
                 L".\nFeche outros aplicativos que usam a placa e pressione R.";
    }
  }
  if (live) sound::start();
  PostMessage(window, WM_APP + 1, 0, 0);
}
void refreshTitle() {
  long w = 0, h = 0;
  if (display) display->GetNativeVideoSize(&w, &h, nullptr, nullptr);
  wstring title =
      L"LumaDeck   •   " + choice +
      (live ? L"   " + to_wstring(w) + L" × " + to_wstring(h) : L"") +
      (live ? (sound::muted                   ? L"   •   Mudo"
               : FAILED(sound::result.load()) ? L"   •   Áudio indisponível (R)"
               : sound::result == S_OK
                   ? (L"   •   Mono " + to_wstring(adjust::values[4]) + L"%")
                   : L"   •   Iniciando áudio")
            : L"") +
      L"      |      A  Imagem e som    •    F11  Tela cheia    •    Botão "
      L"direito  Menu";
  SetWindowTextW(window, title.c_str());
  InvalidateRect(window, nullptr, TRUE);
}
namespace adjust {
HWND panel = nullptr;
void update(int i) {
  if (!panel) return;
  SendDlgItemMessage(panel, 200 + i, TBM_SETPOS, TRUE, values[i]);
  SetDlgItemText(panel, 300 + i, (to_wstring(values[i]) + L"%").c_str());
}
void volume(int change) {
  values[4] = clamp(values[4].load() + change, 0, 100);
  update(4);
  save();
  refreshTitle();
}
INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_INITDIALOG: {
      panel = h;
      for (int i = 0; i < 5; i++) {
        SendDlgItemMessage(h, 200 + i, TBM_SETRANGE, TRUE,
                           MAKELPARAM(lows[i], highs[i]));
        SendDlgItemMessage(h, 200 + i, TBM_SETPAGESIZE, 0, 5);
        update(i);
      }
      CheckDlgButton(h, 401, sound::muted ? BST_CHECKED : BST_UNCHECKED);
      RECT r, d;
      GetWindowRect(window, &r);
      GetWindowRect(h, &d);
      MONITORINFO m = {sizeof(m)};
      GetMonitorInfo(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m);
      int x = min(r.right + 6, m.rcWork.right - (d.right - d.left) - 8);
      int y = min(r.top + 24, m.rcWork.bottom - (d.bottom - d.top) - 8);
      SetWindowPos(h, nullptr, max((LONG)x, m.rcWork.left),
                   max((LONG)y, m.rcWork.top), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
      return TRUE;
    }
    case WM_HSCROLL: {
      int i = GetDlgCtrlID((HWND)l) - 200;
      if (i < 0 || i >= 5) return FALSE;
      values[i] = (int)SendMessage((HWND)l, TBM_GETPOS, 0, 0);
      update(i);
      if (LOWORD(w) != TB_THUMBTRACK) save();
      if (i == 4) refreshTitle();
      return TRUE;
    }
    case WM_COMMAND:
      switch (LOWORD(w)) {
        case 401:
          sound::muted = IsDlgButtonChecked(h, 401) == BST_CHECKED;
          refreshTitle();
          return TRUE;
        case 402:
          for (int i = 0; i < 5; i++) {
            values[i] = defaults[i];
            update(i);
          }
          save();
          refreshTitle();
          return TRUE;
        case IDOK:
        case IDCANCEL:
          DestroyWindow(h);
          return TRUE;
      }
      break;
    case WM_CLOSE:
      DestroyWindow(h);
      return TRUE;
    case WM_DESTROY:
      save();
      panel = nullptr;
      return TRUE;
  }
  return FALSE;
}
void open() {
  if (!panel)
    panel = CreateDialog(GetModuleHandle(nullptr), MAKEINTRESOURCE(101), window,
                         dialog);
  if (panel) {
    ShowWindow(panel, SW_SHOW);
    SetForegroundWindow(panel);
  }
}
}  // namespace adjust

void toggle() {
  full = !full;
  if (full) {
    GetWindowPlacement(window, &placement);
    MONITORINFO info = {sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    RECT r = info.rcMonitor;
    SetWindowLongPtr(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left,
                 r.bottom - r.top, SWP_FRAMECHANGED);
  } else {
    SetWindowLongPtr(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    SetWindowPlacement(window, &placement);
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
  }
}
bool pinned = false;
void menu() {
  HMENU root = CreatePopupMenu(), sources = CreatePopupMenu(),
        formats = CreatePopupMenu();
  AppendMenu(root, 0, 7, L"Imagem e som…\tA");
  AppendMenu(root, MF_STRING, 1,
             full ? L"Sair da tela cheia\tEsc" : L"Tela cheia\tF11");
  AppendMenu(root, pinned ? MF_CHECKED : 0, 2, L"Sempre no topo\tT");
  AppendMenu(root, MF_SEPARATOR, 0, nullptr);
  for (size_t i = 0; i < devices.size(); i++)
    AppendMenu(sources, i == selected ? MF_CHECKED : 0, 100 + i,
               devices[i].name.c_str());
  AppendMenu(root, MF_POPUP | (devices.empty() ? MF_GRAYED : 0),
             (UINT_PTR)sources, L"Entrada de vídeo");
  AppendMenu(formats, mode == -1 ? MF_CHECKED : 0, 4, L"Automático");
  for (size_t i = 0; i < modes.size(); i++)
    AppendMenu(formats, modes[i].index == mode ? MF_CHECKED : 0, 1000 + i,
               modes[i].label().c_str());
  AppendMenu(root, MF_POPUP | (modes.empty() ? MF_GRAYED : 0),
             (UINT_PTR)formats, L"Resolução e formato");
  AppendMenu(root, sound::muted ? MF_CHECKED : 0, 6,
             L"Silenciar áudio mono\tM");
  AppendMenu(root, 0, 3, L"Reconectar\tR");
  AppendMenu(root, MF_SEPARATOR, 0, nullptr);
  AppendMenu(root, 0, 5, L"Fechar\tAlt+F4");
  POINT p;
  GetCursorPos(&p);
  int cmd = TrackPopupMenu(root, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0,
                           window, nullptr);
  DestroyMenu(root);
  if (cmd == 7) adjust::open();
  if (cmd == 1) toggle();
  if (cmd == 2) SendMessage(window, WM_KEYDOWN, 'T', 0);
  if (cmd == 6) SendMessage(window, WM_KEYDOWN, 'M', 0);
  if (cmd == 5) DestroyWindow(window);
  if (cmd >= 1000)
    mode = modes[cmd - 1000].index;
  else if (cmd >= 100) {
    choice = devices[cmd - 100].name;
    mode = -2;
  }
  if (cmd == 4) mode = -1;
  if (cmd >= 100 || cmd == 3 || cmd == 4) connectVideo();
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_APP + 1:
      refreshTitle();
      return 0;
    case WM_APP:
      connectVideo();
      SetTimer(h, 1, 1500, nullptr);
      return 0;
    case WM_TIMER: {
      if (live) {
        Ptr<IMediaEvent> events;
        if (SUCCEEDED(graph->QueryInterface(IID_IMediaEvent,
                                            (void**)events.GetAddressOf()))) {
          long code;
          LONG_PTR a, b;
          bool lost = false;
          while (events->GetEvent(&code, &a, &b, 0) == S_OK) {
            if (code == EC_ERRORABORT || (code == EC_DEVICE_LOST && !b))
              lost = true;
            events->FreeEventParams(code, a, b);
          }
          if (lost) {
            stop();
            status =
                L"Sinal de vídeo interrompido. Reconecte a placa e pressione "
                L"R.";
            InvalidateRect(h, nullptr, TRUE);
          }
        }
      }
      return 0;
    }
    case WM_MOUSEWHEEL:
      adjust::volume(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 5 : -5);
      return 0;
    case WM_KEYDOWN:
      if (wp == VK_UP || wp == VK_DOWN) {
        adjust::volume(wp == VK_UP ? 5 : -5);
        return 0;
      }
      if (wp == 'A') {
        adjust::open();
        return 0;
      }
      if (lp & (1 << 30)) return 0;
      if (wp == VK_F11 || (wp == VK_ESCAPE && full)) toggle();
      if (wp == 'M') {
        sound::muted = !sound::muted;
        if (adjust::panel)
          CheckDlgButton(adjust::panel, 401,
                         sound::muted ? BST_CHECKED : BST_UNCHECKED);
        refreshTitle();
      }
      if (wp == 'R') connectVideo();
      if (wp == 'T') {
        pinned = !pinned;
        SetWindowPos(h, pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE);
      }
      return 0;
    case WM_CONTEXTMENU:
      menu();
      return 0;
    case WM_LBUTTONDBLCLK:
      toggle();
      return 0;
    case WM_SIZE:
      if (window) resizeVideo();
      return 0;
    case WM_DISPLAYCHANGE:
      if (display) display->DisplayModeChanged();
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(h, &ps);
      RECT r;
      GetClientRect(h, &r);
      if (!live || !display || FAILED(display->RepaintVideo(h, dc))) {
        HBRUSH brush = CreateSolidBrush(RGB(15, 19, 26));
        FillRect(dc, &r, brush);
        DeleteObject(brush);
        if (!live) {
          HFONT font = CreateFontW(-20, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET,
                                   0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
          auto old = SelectObject(dc, font);
          SetBkMode(dc, TRANSPARENT);
          SetTextColor(dc, RGB(230, 237, 247));
          r.top = max(0L, r.bottom / 2 - 30);
          DrawTextW(dc, status.c_str(), -1, &r, DT_CENTER | DT_WORDBREAK);
          SelectObject(dc, old);
          DeleteObject(font);
        }
      }
      EndPaint(h, &ps);
      return 0;
    }
    case WM_DESTROY:
      KillTimer(h, 1);
      stop();
      devices.clear();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProc(h, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int) {
  SetProcessDPIAware();
  adjust::load();
  INITCOMMONCONTROLSEX ctrls = {sizeof(ctrls), ICC_BAR_CLASSES};
  InitCommonControlsEx(&ctrls);
  CoInitialize(nullptr);
  WNDCLASS wc = {};
  wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
  wc.hInstance = inst;
  wc.lpfnWndProc = proc;
  wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(100));
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = L"LumaDeckWindow";
  RegisterClass(&wc);
  RECT r;
  SystemParametersInfo(SPI_GETWORKAREA, 0, &r, 0);
  int w = min(1280L, (r.right - r.left) * 4 / 5), height = w * 9 / 16;
  RECT frame = {0, 0, w, height};
  AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
  window =
      CreateWindow(wc.lpszClassName, L"LumaDeck", WS_OVERLAPPEDWINDOW,
                   (r.left + r.right - w) / 2, (r.top + r.bottom - height) / 2,
                   frame.right - frame.left, frame.bottom - frame.top, nullptr,
                   nullptr, inst, nullptr);
  if (!window) return 1;
  BOOL dark = TRUE;
  DwmSetWindowAttribute(window, 20, &dark, sizeof(dark));
  ShowWindow(window, SW_SHOW);
  UpdateWindow(window);
  PostMessage(window, WM_APP, 0, 0);
  MSG msg;
  while (GetMessage(&msg, nullptr, 0, 0) > 0) {
    if (adjust::panel && IsDialogMessage(adjust::panel, &msg)) continue;
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  CoUninitialize();
  return 0;
}
