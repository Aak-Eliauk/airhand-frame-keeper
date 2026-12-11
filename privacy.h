#pragma once
#include "keeper.h"
#include "privacy_guard.h"
#include <memory>

struct PrivacyImage {
    UINT width{}, height{};
    std::vector<BYTE> pixels;
};

std::shared_ptr<const PrivacyImage> loadPrivacyImage(const std::wstring& file, UINT maxSide);
void drawPrivacyImage(HDC dc, RECT bounds, const PrivacyImage* image, bool thumbnail, bool unavailable = false);

enum class PrivacyState { Off, Preview, Session };

class PrivacyScreen {
public:
    using Closed = std::function<void(const wchar_t*)>;
    explicit PrivacyScreen(std::wstring iniPath, Closed closed = {});
    ~PrivacyScreen();
    PrivacyScreen(const PrivacyScreen&) = delete;
    PrivacyScreen& operator=(const PrivacyScreen&) = delete;
    static constexpr int escapeId = PrivacyGuard::escapeId;
    static constexpr UINT_PTR previewTimer = 71;
    static constexpr UINT_PTR presentationTimer = 72;
    static constexpr UINT_PTR settleTimer = 73;
    static constexpr UINT presentationMsg = WM_APP + 48;

    void prepareThumbnail();
    const std::shared_ptr<const PrivacyImage>& thumbnail() const { return thumbImage; }
    std::wstring imageName() const;
    bool customImage() const { return !path.empty(); }
    bool guardLocalInput() const { return preventInput; }
    void setGuardLocalInput(bool on, std::wstring& message);
    bool hideCursor() const { return preferHiddenCursor; }
    bool cursorHidden() const { return guard.cursorHidden(); }
    void setHideCursor(bool hide, std::wstring& message);
    bool pick(HWND parent, std::wstring& message);
    bool selectImage(const std::wstring& file, std::wstring& message);
    PrivacyState state() const { return mode; }
    bool start(HWND owner, PrivacyState requested, const std::vector<Display>& screens,
               const HostView& host, uint64_t observation, std::wstring& message);
    void sessionChanged(const HostView& host, uint64_t observation);
    bool displaysChanged(const std::vector<Display>& screens, std::wstring& message);
    bool checkPresentation(std::wstring& message);
    bool expirePreview();
    void localShortcut(UINT key, DWORD guardPid);
    void stop(const wchar_t* reason = nullptr);

private:
    std::wstring ini, path;
    Closed onClosed;
    bool triedThumbnail{}, hotkey{}, notifications{}, preventInput{true}, preferHiddenCursor{}, stackQueued{};
    PrivacyGuard guard;
    HWINEVENTHOOK windowEvents{}, foregroundEvents{}, uncloakEvents{};
    ULONGLONG lastStackCheck{};
    std::shared_ptr<const PrivacyImage> thumbImage, screenImage;
    PrivacyState mode{PrivacyState::Off};
    HWND owner{};
    uint64_t period{}, observedAtStart{}, deadline{};
    std::vector<HWND> covers;
    bool arrange(const std::vector<Display>& screens, std::wstring& message);
    static void CALLBACK windowEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
};
