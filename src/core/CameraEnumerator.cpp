#include "core/CameraEnumerator.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>

#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>
#include <algorithm>

using Microsoft::WRL::ComPtr;

namespace hpb {

namespace {

/// RAII for MFStartup/MFShutdown.
struct MfSession {
    bool ok = false;
    MfSession()  { ok = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)); }
    ~MfSession() { if (ok) MFShutdown(); }
};

QString readString(IMFActivate* dev, const GUID& key)
{
    WCHAR* value = nullptr;
    UINT32 len = 0;
    QString out;
    if (SUCCEEDED(dev->GetAllocatedString(key, &value, &len))) {
        out = QString::fromWCharArray(value, static_cast<int>(len));
        CoTaskMemFree(value);
    }
    return out;
}

} // namespace

QVector<CameraDevice> CameraEnumerator::enumerate()
{
    QVector<CameraDevice> result;

    MfSession mf;
    if (!mf.ok)
        return result;

    ComPtr<IMFAttributes> attr;
    if (FAILED(MFCreateAttributes(&attr, 1)))
        return result;
    attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                  MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (FAILED(MFEnumDeviceSources(attr.Get(), &devices, &count)))
        return result;

    for (UINT32 i = 0; i < count; ++i) {
        CameraDevice dev;
        dev.index        = static_cast<int>(i);
        dev.friendlyName = readString(devices[i], MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME);
        dev.symbolicLink = readString(devices[i],
                              MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
        if (dev.friendlyName.isEmpty())
            dev.friendlyName = QStringLiteral("Camera %1").arg(i);
        result.push_back(dev);
        devices[i]->Release();
    }
    CoTaskMemFree(devices);
    return result;
}

QVector<CameraFormat> CameraEnumerator::formatsFor(const QString& symbolicLink)
{
    QVector<CameraFormat> result;
    if (symbolicLink.isEmpty())
        return result;

    MfSession mf;
    if (!mf.ok)
        return result;

    ComPtr<IMFAttributes> attr;
    if (FAILED(MFCreateAttributes(&attr, 1)))
        return result;
    attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                  MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (FAILED(MFEnumDeviceSources(attr.Get(), &devices, &count)))
        return result;

    ComPtr<IMFMediaSource> source;
    for (UINT32 i = 0; i < count; ++i) {
        if (!source) {
            const QString link =
                readString(devices[i], MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
            if (link.compare(symbolicLink, Qt::CaseInsensitive) == 0)
                devices[i]->ActivateObject(IID_PPV_ARGS(&source));
        }
        devices[i]->Release();
    }
    CoTaskMemFree(devices);

    if (!source)
        return result;

    ComPtr<IMFSourceReader> reader;
    if (SUCCEEDED(MFCreateSourceReaderFromMediaSource(source.Get(), nullptr, &reader))) {
        // resolution -> set of fps (descending)
        std::map<std::pair<int, int>, std::set<int, std::greater<int>>> formats;
        for (DWORD ti = 0; ; ++ti) {
            ComPtr<IMFMediaType> mt;
            const HRESULT hr = reader->GetNativeMediaType(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), ti, &mt);
            if (hr == MF_E_NO_MORE_TYPES || FAILED(hr))
                break;

            UINT32 w = 0, h = 0;
            MFGetAttributeSize(mt.Get(), MF_MT_FRAME_SIZE, &w, &h);
            UINT32 num = 0, den = 0;
            MFGetAttributeRatio(mt.Get(), MF_MT_FRAME_RATE, &num, &den);
            const int fps = (den > 0) ? static_cast<int>(std::llround(double(num) / den)) : 0;

            if (w > 0 && h > 0)
                formats[{static_cast<int>(w), static_cast<int>(h)}].insert(fps > 0 ? fps : 30);
        }

        std::vector<std::pair<std::pair<int, int>, std::set<int, std::greater<int>>>>
            sorted(formats.begin(), formats.end());
        std::sort(sorted.begin(), sorted.end(),
                  [](const auto& a, const auto& b) {
                      const long long aArea = 1LL * a.first.first * a.first.second;
                      const long long bArea = 1LL * b.first.first * b.first.second;
                      return aArea > bArea;
                  });

        for (const auto& [res, rates] : sorted) {
            CameraFormat f;
            f.width  = res.first;
            f.height = res.second;
            for (int r : rates)
                f.frameRates.push_back(r);
            result.push_back(f);
        }
    }

    source->Shutdown();
    return result;
}

} // namespace hpb
