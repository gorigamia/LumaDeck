#pragma once
#include <windows.h>
#include <mmreg.h>
#include <dshow.h>
#include <dvdmedia.h>

#include <cmath>
#include <cstring>
#include <string>

struct Mode {
  int index = 0, w = 0, h = 0;
  REFERENCE_TIME interval = 0;
  std::wstring type;
  bool extended=false;
  std::wstring label() const {
    std::wstring label =
        std::to_wstring(w) + L" × " + std::to_wstring(h) + L"    ";
    if (interval > 0) {
      wchar_t fps[40];
      swprintf(fps, 40, L"%.2f", 10000000.0 / interval);
      std::wstring rate = fps;
      if (rate.size() > 3 && rate.substr(rate.size() - 3) == L".00")
        rate.resize(rate.size() - 3);
      label += rate + L" fps    ";
    }
    return label + type + (extended ? L"  ·  VI2" : L"");
  }
};
inline bool describe(const AM_MEDIA_TYPE& t, int index, Mode& m) {
  if (!t.pbFormat) return false;
  BITMAPINFOHEADER b = {};
  REFERENCE_TIME duration = 0;
  if (t.formattype == FORMAT_VideoInfo &&
      t.cbFormat >= sizeof(VIDEOINFOHEADER)) {
    auto* v = (VIDEOINFOHEADER*)t.pbFormat;
    b = v->bmiHeader;
    duration = v->AvgTimePerFrame;
  } else if (t.formattype == FORMAT_VideoInfo2 &&
             t.cbFormat >= sizeof(VIDEOINFOHEADER2)) {
    auto* v = (VIDEOINFOHEADER2*)t.pbFormat;
    b = v->bmiHeader;
    duration = v->AvgTimePerFrame;
  } else
    return false;
  if (b.biWidth <= 0 || b.biWidth > 16384 || !b.biHeight ||
      b.biHeight < -16384 || b.biHeight > 16384)
    return false;
  std::wstring type;
  if (b.biCompression == BI_RGB || b.biCompression == BI_BITFIELDS)
    type = L"RGB" + std::to_wstring(b.biBitCount);
  else {
    for (int j = 0; j < 4; j++) {
      unsigned code = (b.biCompression >> (8 * j)) & 255;
      if (code < 32 || code > 126) {
        type = L"Formato " + std::to_wstring(index + 1);
        break;
      }
      type += wchar_t(code);
    }
  }
  m = {index, (int)b.biWidth, (int)std::abs(b.biHeight), duration, type,t.formattype==FORMAT_VideoInfo2};
  return true;
}
enum class Encoding { Unsupported, Float32, PCM16, PCM24, PCM32 };
inline Encoding encoding(const WAVEFORMATEX& f) {
  if (f.nChannels == 0 || f.nChannels > 64 || !f.nSamplesPerSec ||
      f.nBlockAlign * 8 != f.nChannels * f.wBitsPerSample)
    return Encoding::Unsupported;
  DWORD kind = f.wFormatTag;
  if (kind == WAVE_FORMAT_EXTENSIBLE) {
    if (f.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
      return Encoding::Unsupported;
    auto& sub = ((const WAVEFORMATEXTENSIBLE*)&f)->SubFormat;
    if (sub == MEDIASUBTYPE_PCM)
      kind = WAVE_FORMAT_PCM;
    else if (sub == MEDIASUBTYPE_IEEE_FLOAT)
      kind = WAVE_FORMAT_IEEE_FLOAT;
    else
      return Encoding::Unsupported;
  }
  if (kind == WAVE_FORMAT_IEEE_FLOAT && f.wBitsPerSample == 32)
    return Encoding::Float32;
  if (kind == WAVE_FORMAT_PCM) {
    if (f.wBitsPerSample == 16) return Encoding::PCM16;
    if (f.wBitsPerSample == 24) return Encoding::PCM24;
    if (f.wBitsPerSample == 32) return Encoding::PCM32;
  }
  return Encoding::Unsupported;
}
inline float readSample(const BYTE* p, Encoding enc) {
  switch (enc) {
    case Encoding::PCM16: {
      short i;
      std::memcpy(&i, p, 2);
      return i / 32768.f;
    }
    case Encoding::PCM24: {
      int i = p[0] | (p[1] << 8) | (p[2] << 16);
      return (i - (i & 0x800000) * 2) / 8388608.f;
    }
    case Encoding::PCM32: {
      int i;
      std::memcpy(&i, p, 4);
      return i / 2147483648.f;
    }
    case Encoding::Float32: {
      float f;
      std::memcpy(&f, p, 4);
      return std::isfinite(f) ? f : 0.f;
    }
    default:
      return 0;
  }
}
