// mp4 <out.mp4> <width> <height> <frames per second> <megabits> : raw BGR frames from standard input to H.264, with the encoder that Windows has
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <cstdio>
#include <cstdlib>
#include <io.h>
#include <fcntl.h>
#include <string>
#include <vector>
#define CK(x) do { HRESULT h_ = (x); if (FAILED(h_)) { printf("FAILED %s %08lx\n", #x, h_); return 1; } } while (0)
int main(int c, char** v) {
    if (c < 6) return 1; UINT W = atoi(v[2]), H = atoi(v[3]), fps = atoi(v[4]); std::string a = v[1]; std::wstring out(a.begin(), a.end()); _setmode(0, _O_BINARY);
    CK(CoInitializeEx(0, COINIT_MULTITHREADED)); CK(MFStartup(MF_VERSION)); IMFAttributes* at; CK(MFCreateAttributes(&at, 2)); at->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE); at->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
    IMFSinkWriter* w; CK(MFCreateSinkWriterFromURL(out.c_str(), nullptr, at, &w)); IMFMediaType *o, *i; DWORD s; CK(MFCreateMediaType(&o)); CK(MFCreateMediaType(&i));
    for (auto* t : { o, i }) { t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); MFSetAttributeSize(t, MF_MT_FRAME_SIZE, W, H); MFSetAttributeRatio(t, MF_MT_FRAME_RATE, fps, 1); MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1); }
    o->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264); o->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)(atof(v[5]) * 1e6)); o->SetUINT32(MF_MT_MPEG2_PROFILE, 100); i->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12); i->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); o->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    CK(w->AddStream(o, &s)); CK(w->SetInputMediaType(s, i, nullptr)); CK(w->BeginWriting()); std::vector<BYTE> f(W * H * 3); LONGLONG n = 0;
    while (fread(f.data(), 1, f.size(), stdin) == f.size()) {
        IMFMediaBuffer* b; CK(MFCreateMemoryBuffer(W * H * 3 / 2, &b)); BYTE* p; CK(b->Lock(&p, nullptr, nullptr)); BYTE* uv = p + W * H;
        for (UINT y = 0; y < H; y++) for (UINT x = 0; x < W; x++) { const BYTE* q = &f[(y * W + x) * 3]; p[y * W + x] = (BYTE)(16.5f + .0620f * q[0] + .6142f * q[1] + .1825f * q[2]); }
        for (UINT y = 0; y < H; y += 2) for (UINT x = 0; x < W; x += 2) { const BYTE *q = &f[(y * W + x) * 3], *k = q + W * 3; float B = (q[0] + q[3] + k[0] + k[3]) * .25f, G = (q[1] + q[4] + k[1] + k[4]) * .25f, R = (q[2] + q[5] + k[2] + k[5]) * .25f; uv[y / 2 * W + x] = (BYTE)(128.5f + .4392f * B - .3386f * G - .1006f * R); uv[y / 2 * W + x + 1] = (BYTE)(128.5f - .0403f * B - .3989f * G + .4392f * R); }
        b->Unlock(); b->SetCurrentLength(W * H * 3 / 2); IMFSample* m; CK(MFCreateSample(&m)); m->AddBuffer(b); m->SetSampleTime(n * 10000000 / fps); m->SetSampleDuration(10000000 / fps); CK(w->WriteSample(s, m)); m->Release(); b->Release(); n++;
    }
    CK(w->Finalize()); printf("%lld frames written\n", n); return 0;
}
