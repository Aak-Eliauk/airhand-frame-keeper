#include "privacy.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <cwctype>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace {
using Microsoft::WRL::ComPtr;
using winrt::check_hresult;
struct Apartment {
    HRESULT status{CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)};
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

WICBitmapTransformOptions orientation(IWICBitmapFrameDecode* frame) {
    ComPtr<IWICMetadataQueryReader> reader;
    if (FAILED(frame->GetMetadataQueryReader(&reader))) return WICBitmapTransformRotate0;
    PROPVARIANT val{};
    const auto hr = reader->GetMetadataByName(L"/app1/ifd/{ushort=274}", &val);
    const auto tag = SUCCEEDED(hr) && val.vt == VT_UI2 ? val.uiVal : 1;
    PropVariantClear(&val);
    constexpr unsigned transforms[]{0, 0, WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate180,
        WICBitmapTransformFlipVertical, WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal,
        WICBitmapTransformRotate90, WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal,
        WICBitmapTransformRotate270};
    return static_cast<WICBitmapTransformOptions>(tag < std::size(transforms) ? transforms[tag] : 0);
}

bool localFile(const std::wstring& file) {
    const auto drive = std::filesystem::path(file).root_name().wstring();
    if (drive.size() != 2 || drive[1] != L':' || !iswalpha(drive[0]) || file.size() < 3 ||
        (file[2] != L'\\' && file[2] != L'/')) return false;
    auto type = GetDriveTypeW((drive + L"\\").c_str());
    return type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK || type == DRIVE_CDROM;
}
}

std::shared_ptr<const PrivacyImage> loadPrivacyImage(const std::wstring& file, UINT maxSide) {
    if (!maxSide || !localFile(file)) return {};
    // Decode only the two supported local formats. Keep a small thumbnail at rest and one shared raster when shown.
    try {
        auto ext = std::filesystem::path(file).extension().wstring();
        for (auto& ch : ext) ch = static_cast<wchar_t>(towlower(ch));
        const bool jpeg = ext == L".jpg" || ext == L".jpeg";
        if (!jpeg && ext != L".png") return {};
        Apartment apartment;
        if (FAILED(apartment.status) && apartment.status != RPC_E_CHANGED_MODE) return {};
        ComPtr<IWICImagingFactory> factory;
        check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
        ComPtr<IWICStream> stream;
        check_hresult(factory->CreateStream(&stream));
        check_hresult(stream->InitializeFromFilename(file.c_str(), GENERIC_READ));
        STATSTG stat{};
        check_hresult(stream->Stat(&stat, STATFLAG_NONAME));
        if (!stat.cbSize.QuadPart || stat.cbSize.QuadPart > 128ull * 1024 * 1024) return {};
        ComPtr<IWICBitmapDecoder> decoder;
        const auto& clsid = jpeg ? CLSID_WICJpegDecoder : CLSID_WICPngDecoder;
        check_hresult(CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&decoder)));
        check_hresult(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand));
        ComPtr<IWICBitmapFrameDecode> frame;
        check_hresult(decoder->GetFrame(0, &frame));
        UINT width{}, height{};
        check_hresult(frame->GetSize(&width, &height));
        if (!width || !height || static_cast<uint64_t>(width) * height > 128'000'000) return {};
        ComPtr<IWICBitmapSource> source;
        check_hresult(frame.As(&source));
        const UINT longest = (std::max)(width, height);
        maxSide = (std::min)(maxSide, 4096u);
        if (longest > maxSide) {
            auto scale = [&](UINT n) { return (std::max)(1u, static_cast<UINT>(uint64_t(n) * maxSide / longest)); };
            ComPtr<IWICBitmapScaler> scaler;
            check_hresult(factory->CreateBitmapScaler(&scaler));
            check_hresult(scaler->Initialize(source.Get(), scale(width), scale(height), WICBitmapInterpolationModeFant));
            check_hresult(scaler.As(&source));
        }
        const auto transform = jpeg ? orientation(frame.Get()) : WICBitmapTransformRotate0;
        if (transform != WICBitmapTransformRotate0) {
            ComPtr<IWICBitmapFlipRotator> flip;
            check_hresult(factory->CreateBitmapFlipRotator(&flip));
            check_hresult(flip->Initialize(source.Get(), transform));
            check_hresult(flip.As(&source));
        }
        ComPtr<IWICFormatConverter> converter;
        check_hresult(factory->CreateFormatConverter(&converter));
        check_hresult(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                            nullptr, 0, WICBitmapPaletteTypeCustom));
        auto bitmap = std::make_shared<PrivacyImage>();
        check_hresult(converter->GetSize(&bitmap->width, &bitmap->height));
        const UINT stride = bitmap->width * 4, bytes = stride * bitmap->height;
        bitmap->pixels.resize(bytes);
        check_hresult(converter->CopyPixels(nullptr, stride, bytes, bitmap->pixels.data()));
        return bitmap;
    } catch (const winrt::hresult_error&) { return {}; }
      catch (const std::bad_alloc&) { return {}; }
}

void drawPrivacyImage(HDC dc, RECT rect, const PrivacyImage* image, bool thumbnail, bool unavailable) {
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width < 1 || height < 1) return;
    const auto saved = SaveDC(dc);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    if (image) {
        const auto scale = (std::min)(double(width) / image->width, double(height) / image->height);
        const int w = (std::max)(1, int(image->width * scale + .5));
        const int h = (std::max)(1, int(image->height * scale + .5));
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), static_cast<LONG>(image->width),
                        -static_cast<LONG>(image->height), 1, 32, BI_RGB};
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, rect.left + (width - w) / 2, rect.top + (height - h) / 2, w, h,
                      0, 0, image->width, image->height, image->pixels.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
    } else if (thumbnail && unavailable) {
        const int fontHeight = (std::clamp)(height / 6, 10, 22);
        auto font = CreateFontW(-fontHeight, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        auto old = SelectObject(dc, font ? static_cast<HGDIOBJ>(font) : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(221,235,228));
        DrawTextW(dc, L"图片不可用", -1, &rect,
                  DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
        SelectObject(dc, old);
        if (font) DeleteObject(font);
    }
    if (saved) RestoreDC(dc, saved);
}
