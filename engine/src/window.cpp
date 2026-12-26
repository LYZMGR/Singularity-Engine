#include <singularity/window.hpp>
#include <singularity/diagnostics.hpp>

#include <algorithm>

namespace singularity {

Window::Window(const wchar_t* title, Extent requested) {
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = procedure;
    type.lpszClassName = L"SingularityEngineWindow";
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "RegisterClassW");
    }

    constexpr DWORD style = WS_OVERLAPPEDWINDOW;
    RECT bounds{0, 0, static_cast<LONG>(requested.width), static_cast<LONG>(requested.height)};
    if (!AdjustWindowRectExForDpi(&bounds, style, FALSE, 0, GetDpiForSystem())) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "AdjustWindowRectExForDpi");
    }
    RECT work{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "SPI_GETWORKAREA");
    }
    const auto width = bounds.right - bounds.left;
    const auto height = bounds.bottom - bounds.top;
    const auto x = work.left + std::max(0L, (work.right - work.left - width) / 2);
    const auto y = work.top + std::max(0L, (work.bottom - work.top - height) / 2);
    handle_ = CreateWindowExW(0, type.lpszClassName, title, style, x, y, width, height,
                              nullptr, nullptr, type.hInstance, this);
    if (!handle_) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "CreateWindowExW");
    }
}

Window::~Window() {
    if (handle_) {
        DestroyWindow(handle_);
    }
}

LRESULT CALLBACK Window::procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_CLOSE && window) {
        // Let the render loop release the swap chain before destroying its HWND.
        window->closing_ = true;
        return 0;
    }
    if (message == WM_GETMINMAXINFO) {
        // The system title-bar minimum would otherwise widen small test captures.
        auto* limits = reinterpret_cast<MINMAXINFO*>(lparam);
        RECT minimum{0, 0, 64, 64};
        if (AdjustWindowRectExForDpi(&minimum, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(hwnd))) {
            limits->ptMinTrackSize = {minimum.right - minimum.left, minimum.bottom - minimum.top};
            return 0;
        }
    }
    if (message == WM_DPICHANGED) {
        const auto* rect = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(hwnd, nullptr, rect->left, rect->top, rect->right - rect->left,
                     rect->bottom - rect->top, SWP_NOACTIVATE | SWP_NOZORDER);
        return 0;
    }
    if (message == WM_NCDESTROY && window) {
        window->handle_ = nullptr;
        window->closing_ = true;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

bool Window::poll() {
    keys_.clear();
    MSG msg{};
    while (!closing_ && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            return false;
        }
        if (msg.hwnd == handle_ && msg.message == WM_KEYDOWN) {
            keys_.push_back({static_cast<unsigned>(msg.wParam), (msg.lParam & (1L << 30)) != 0});
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return !closing_;
}

Extent Window::clientSize() const {
    if (IsIconic(handle_)) {
        return {};
    }
    RECT rect{};
    if (!GetClientRect(handle_, &rect)) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "GetClientRect");
    }
    return {static_cast<unsigned>(rect.right), static_cast<unsigned>(rect.bottom)};
}

void Window::wait() {
    if (MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_FAILED) {
        checkHr(HRESULT_FROM_WIN32(GetLastError()), "Wait for window event");
    }
}

} // namespace singularity
