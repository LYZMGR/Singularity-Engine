#pragma once

#include <Windows.h>
#include <span>
#include <vector>

namespace singularity {

struct Extent {
    unsigned width, height;
    bool operator==(const Extent&) const = default;
};

struct KeyPress {
    unsigned code;
    bool repeat;
};

class Window {
public:
    Window(const wchar_t* title, Extent requested);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND handle() const { return handle_; }
    bool poll();
    std::span<const KeyPress> keys() const { return keys_; }
    Extent clientSize() const;
    static void wait();

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    HWND handle_{};
    bool closing_ = false;
    std::vector<KeyPress> keys_;
};

} // namespace singularity
