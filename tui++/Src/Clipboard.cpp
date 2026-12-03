#include <tui++/Clipboard.h>

#include <cstring>
#include <optional>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <cwchar>
#endif

namespace tui {

namespace {

#ifdef _WIN32
bool system_enabled = true;

bool set_system_text(std::string_view utf8) {
  auto const size = int(utf8.size());
  auto wide_length = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, nullptr, 0);
  if (wide_length <= 0) {
    return false;
  }
  auto wide = std::wstring(std::size_t(wide_length), L'\0');
  if (::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, wide.data(), wide_length) <= 0) {
    return false;
  }

  auto const bytes = (wide.size() + 1) * sizeof(wchar_t);
  auto handle = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (not handle) {
    return false;
  }
  auto *destination = static_cast<wchar_t *>(::GlobalLock(handle));
  if (not destination) {
    ::GlobalFree(handle);
    return false;
  }
  std::memcpy(destination, wide.c_str(), bytes);
  ::GlobalUnlock(handle);

  if (not ::OpenClipboard(nullptr)) {
    ::GlobalFree(handle);
    return false;
  }
  ::EmptyClipboard();
  if (not ::SetClipboardData(CF_UNICODETEXT, handle)) {
    ::GlobalFree(handle);
    ::CloseClipboard();
    return false;
  }
  ::CloseClipboard();
  return true;
}

// nullopt when the clipboard cannot be read (busy, no access); an empty string
// is a readable but empty clipboard.
std::optional<std::string> get_system_text() {
  if (not ::OpenClipboard(nullptr)) {
    return std::nullopt;
  }
  auto handle = ::GetClipboardData(CF_UNICODETEXT);
  if (not handle) {
    ::CloseClipboard();
    return std::string { };
  }
  auto *wide = static_cast<const wchar_t *>(::GlobalLock(handle));
  if (not wide) {
    ::CloseClipboard();
    return std::nullopt;
  }

  auto const length = int(std::wcslen(wide));
  auto utf8_length = ::WideCharToMultiByte(CP_UTF8, 0, wide, length, nullptr, 0, nullptr, nullptr);
  auto text = std::string(std::size_t(utf8_length), '\0');
  if (utf8_length > 0) {
    ::WideCharToMultiByte(CP_UTF8, 0, wide, length, text.data(), utf8_length, nullptr, nullptr);
  }
  ::GlobalUnlock(handle);
  ::CloseClipboard();
  return text;
}
#else
bool system_enabled = false;
#endif

}

std::string &Clipboard::holder() {
  static std::string text;
  return text;
}

void Clipboard::set_text(std::string const &text) {
  holder() = text;
#ifdef _WIN32
  if (system_enabled) {
    set_system_text(text);
  }
#endif
}

std::string const &Clipboard::get_text() {
#ifdef _WIN32
  if (system_enabled) {
    if (auto text = get_system_text()) {
      holder() = std::move(*text);
    }
  }
#endif
  return holder();
}

bool Clipboard::has_text() {
  return not get_text().empty();
}

void Clipboard::set_system_enabled(bool value) {
#ifdef _WIN32
  system_enabled = value;
#else
  (void) value;
#endif
}

bool Clipboard::is_system_enabled() {
#ifdef _WIN32
  return system_enabled;
#else
  return false;
#endif
}

}
