#pragma once

#include <Windows.h>

namespace singularity {

struct Extent {
    unsigned width, height;
    bool operator==(const Extent&) const = default;
};

class Window {
public:
    Window(const wchar_t* title, Extent requested);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND handle() const { return handle_; }
    bool poll();
    Extent clientSize() const;
    static void wait();

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    HWND handle_{};
    bool closing_ = false;
};

} // namespace singularity
