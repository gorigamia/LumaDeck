#include "../src/media.h"

#include <cassert>
#include <cstdio>
int main() {
  VIDEOINFOHEADER legacy = {};
  VIDEOINFOHEADER2 extended = {};
  AM_MEDIA_TYPE t = {};
  Mode m;
  assert(!describe(t, 1, m));
  t.formattype = FORMAT_VideoInfo;
  t.pbFormat = (BYTE*)&legacy;
  t.cbFormat = sizeof legacy;
  legacy.bmiHeader.biWidth = 640;
  legacy.bmiHeader.biHeight = -480;
  legacy.bmiHeader.biCompression = MAKEFOURCC('M', 'J', 'P', 'G');
  legacy.AvgTimePerFrame = 333333;
  assert(describe(t, 11, m) && m.index == 11 && m.h == 480 &&
         m.type == L"MJPG");
  t.formattype = FORMAT_VideoInfo2;
  t.pbFormat = (BYTE*)&extended;
  t.cbFormat = sizeof extended;
  extended.bmiHeader.biWidth = 3840;
  extended.bmiHeader.biHeight = 2160;
  extended.bmiHeader.biCompression = MAKEFOURCC('N', 'V', '1', '2');
  extended.AvgTimePerFrame = 166833;
  assert(describe(t, 1, m) && m.w == 3840 && m.h == 2160 && m.type == L"NV12" &&
         m.label().find(L"59.94") != std::wstring::npos);
  extended.bmiHeader.biCompression = MAKEFOURCC('P', '0', '1', '0');
  extended.AvgTimePerFrame = 83333;
  assert(describe(t, 1, m) && m.type == L"P010" &&
         m.label().find(L"120 fps") != std::wstring::npos);
  t.cbFormat = sizeof extended - 1;
  assert(!describe(t, 1, m));
  WAVEFORMATEXTENSIBLE ext = {};
  auto& f = ext.Format;
  f.nChannels = 2;
  f.nSamplesPerSec = 48000;
  f.wFormatTag = WAVE_FORMAT_PCM;
  for (int bits : {16, 24, 32}) {
    f.wBitsPerSample = bits;
    f.nBlockAlign = bits / 4;
    auto e = encoding(f);
    assert(e != Encoding::Unsupported);
    BYTE raw[4] = {};
    raw[bits / 8 - 1] = 128;
    assert(readSample(raw, e) == -1.f);
    raw[bits / 8 - 1] = 64;
    assert(readSample(raw, e) == .5f);
  }
  f.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
  assert(encoding(f) == Encoding::Unsupported);
  f.cbSize = sizeof(ext) - sizeof(f);
  ext.SubFormat = MEDIASUBTYPE_IEEE_FLOAT;
  assert(encoding(f) == Encoding::Float32);
  float x = -.7f;
  assert(readSample((BYTE*)&x, encoding(f)) == x);
  ext.SubFormat = MEDIASUBTYPE_PCM;
  assert(encoding(f) == Encoding::PCM32);
  f.nChannels = 0;
  assert(encoding(f) == Encoding::Unsupported);
  puts(
      "PASS: VideoInfo, VideoInfo2, MJPG, NV12, P010, fractional fps, "
      "PCM16/24/32, float32, malformed headers");
}
