#pragma once

#include <string>
#include <string_view>

namespace Caeliverse::Base::Detail {

// UTF-16 -> UTF-8 (非法代理对替换为 U+FFFD)
std::string Utf16ToUtf8(std::wstring_view text);

// UTF-8 -> UTF-16 (非法字节序列替换为 U+FFFD)
std::wstring Utf8ToUtf16(std::string_view text);

// 追加一个 Unicode 码点到 UTF-8 字符串 (非法码点写 U+FFFD)
void AppendUtf8CodePoint(std::string& out, char32_t codePoint);

} // namespace Caeliverse::Base::Detail
