#include "software_scene.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

namespace Caeliverse::Examples {
namespace {

constexpr int kReferencePixelSize = 64;

// 0 -> 1 -> 0 的三角波, phase 以 1 为周期。
double TriangleWave(double phase) {
    const double p = phase - std::floor(phase);
    return p < 0.5 ? p * 2.0 : 2.0 - p * 2.0;
}

std::uint8_t ChannelFromUnit(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    return static_cast<std::uint8_t>(std::lround(clamped * 255.0));
}

struct TextMetrics {
    long advance26Dot6 = 0; // 总前进宽度 (26.6 定点像素)
    long top26Dot6 = 0;     // 相对基线向上 (26.6, 正数)
    long bottom26Dot6 = 0;  // 相对基线向下 (26.6, 负数)
};

TextMetrics MeasureText(FT_Face face, std::string_view text) {
    TextMetrics metrics{};
    bool first = true;
    long pen = 0;
    for (const char raw : text) {
        const auto ch = static_cast<unsigned char>(raw);
        if (FT_Load_Char(face, ch, FT_LOAD_DEFAULT) != 0) continue;
        const FT_GlyphSlot slot = face->glyph;
        const long top = slot->metrics.horiBearingY;
        const long bottom = slot->metrics.horiBearingY - static_cast<long>(slot->metrics.height);
        if (first) {
            metrics.top26Dot6 = top;
            metrics.bottom26Dot6 = bottom;
            first = false;
        } else {
            metrics.top26Dot6 = std::max(metrics.top26Dot6, top);
            metrics.bottom26Dot6 = std::min(metrics.bottom26Dot6, bottom);
        }
        pen += slot->advance.x;
    }
    metrics.advance26Dot6 = pen;
    return metrics;
}

void SetError(std::string* error, std::string message) {
    if (error != nullptr) *error = std::move(message);
}

std::string FreeTypeError(FT_Error code) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "FreeType error 0x%X", static_cast<unsigned>(code));
    return buffer;
}

// 当前字号下某个字符的灰度覆盖位图缓存 (行紧凑排列, 宽 = width 字节)。
struct CachedGlyph {
    int bitmapLeft = 0;
    int bitmapTop = 0;
    long advance26Dot6 = 0;
    unsigned int width = 0;
    unsigned int height = 0;
    std::vector<unsigned char> coverage;
};

} // namespace

SoftwareSceneStyle EvaluateSoftwareScene(double seconds) {
    if (!(seconds >= 0.0)) seconds = 0.0; // 负数 / NaN 归零

    // ---- 背景: 6 段 x 10s = 60s 循环 ----
    constexpr double kSegmentSeconds = kSoftwareSceneBackgroundCycleSeconds / 6.0;
    const double cycle = std::fmod(seconds, kSoftwareSceneBackgroundCycleSeconds);
    const int segment = static_cast<int>(std::floor(cycle / kSegmentSeconds)) % 6;
    const double local = cycle / kSegmentSeconds - std::floor(cycle / kSegmentSeconds); // 0..1

    Rgba8 background{0, 0, 0, 255};
    switch (segment) {
    case 0: // 黑 -> 红
        background.r = ChannelFromUnit(local);
        break;
    case 1: // 红 -> 黑
        background.r = ChannelFromUnit(1.0 - local);
        break;
    case 2: // 黑 -> 绿
        background.g = ChannelFromUnit(local);
        break;
    case 3: // 绿 -> 黑
        background.g = ChannelFromUnit(1.0 - local);
        break;
    case 4: // 黑 -> 蓝
        background.b = ChannelFromUnit(local);
        break;
    default: // 蓝 -> 黑
        background.b = ChannelFromUnit(1.0 - local);
        break;
    }

    // ---- 文字: 5s 循环, 尺寸与灰度同步三角波 ----
    const double triangle = TriangleWave(seconds / kSoftwareSceneTextCycleSeconds);
    const double ratio = (1.0 / 3.0) + (1.0 / 3.0) * triangle; // 1/3 .. 2/3
    const std::uint8_t gray = ChannelFromUnit(1.0 - triangle); // 白(255) .. 黑(0)

    SoftwareSceneStyle style;
    style.background = background;
    style.textColor = Rgba8{gray, gray, gray, 255};
    style.textWidthRatio = ratio;
    return style;
}

// SoftwareSceneRenderer 的缓存实现: FreeType library/face 只初始化一次,
// 参考字号 (64px) 下的文字宽度只测量一次, 每个字号的字形只光栅化一次并缓存。
struct SoftwareSceneRenderer::Impl {
    FT_Library _library = nullptr;
    FT_Face _face = nullptr;
    std::string _facePath;

    bool _referenceValid = false;
    TextMetrics _reference{};

    bool _glyphsValid = false;
    long _glyphPixelSize = 0;
    std::vector<CachedGlyph> _glyphs;
    TextMetrics _glyphMetrics{};
    long _glyphAdvancePx = 0;
    long _glyphTopPx = 0;
    long _glyphBottomPx = 0;

    ~Impl() {
        ReleaseFace();
        if (_library != nullptr) {
            FT_Done_FreeType(_library);
            _library = nullptr;
        }
    }

    void ReleaseFace() {
        if (_face != nullptr) {
            FT_Done_Face(_face);
            _face = nullptr;
        }
        _facePath.clear();
        _referenceValid = false;
        _glyphsValid = false;
        _glyphPixelSize = 0;
        _glyphs.clear();
    }

    bool EnsureLibrary(std::string* error) {
        if (_library != nullptr) return true;
        const FT_Error code = FT_Init_FreeType(&_library);
        if (code != 0) {
            _library = nullptr;
            SetError(error, "FT_Init_FreeType failed: " + FreeTypeError(code));
            return false;
        }
        return true;
    }

    bool EnsureFace(const char* fontPath, std::string* error) {
        if (_face != nullptr && _facePath == fontPath) return true;
        ReleaseFace();
        if (!EnsureLibrary(error)) return false;
        const FT_Error code = FT_New_Face(_library, fontPath, 0, &_face);
        if (code != 0) {
            _face = nullptr;
            SetError(error, std::string("FT_New_Face failed for '") + fontPath + "': " + FreeTypeError(code));
            return false;
        }
        _facePath = fontPath;
        _referenceValid = false;
        _glyphsValid = false;
        return true;
    }

    bool EnsureReference(std::string* error) {
        if (_referenceValid) return true;
        const FT_Error code = FT_Set_Pixel_Sizes(_face, 0, static_cast<FT_UInt>(kReferencePixelSize));
        if (code != 0) {
            SetError(error, "FT_Set_Pixel_Sizes failed: " + FreeTypeError(code));
            return false;
        }
        _reference = MeasureText(_face, kSoftwareSceneText);
        if ((_reference.advance26Dot6 + 32) / 64 <= 0) {
            SetError(error, "font produced zero text width");
            return false;
        }
        _referenceValid = true;
        return true;
    }

    bool BuildGlyphCache(long pixelSize, std::string* error) {
        if (_glyphsValid && _glyphPixelSize == pixelSize) return true;
        const FT_Error sizeError = FT_Set_Pixel_Sizes(_face, 0, static_cast<FT_UInt>(pixelSize));
        if (sizeError != 0) {
            SetError(error, "FT_Set_Pixel_Sizes failed: " + FreeTypeError(sizeError));
            return false;
        }

        std::vector<CachedGlyph> built;
        const std::string_view text = kSoftwareSceneText;
        built.reserve(text.size());

        TextMetrics metrics{};
        bool first = true;
        long pen = 0;
        for (const char raw : text) {
            const auto ch = static_cast<unsigned char>(raw);
            CachedGlyph glyph;
            if (FT_Load_Char(_face, ch, FT_LOAD_RENDER) == 0) {
                const FT_GlyphSlot slot = _face->glyph;
                const FT_Bitmap& bitmap = slot->bitmap;
                glyph.bitmapLeft = slot->bitmap_left;
                glyph.bitmapTop = slot->bitmap_top;
                glyph.advance26Dot6 = slot->advance.x;
                if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY && bitmap.buffer != nullptr && bitmap.width > 0 &&
                    bitmap.rows > 0) {
                    glyph.width = bitmap.width;
                    glyph.height = bitmap.rows;
                    glyph.coverage.resize(static_cast<std::size_t>(glyph.width) * glyph.height);
                    for (unsigned int row = 0; row < glyph.height; ++row) {
                        const unsigned char* srcRow = bitmap.buffer + static_cast<std::ptrdiff_t>(row) * bitmap.pitch;
                        std::memcpy(glyph.coverage.data() + static_cast<std::size_t>(row) * glyph.width, srcRow,
                                    glyph.width);
                    }
                }
                const long top = slot->metrics.horiBearingY;
                const long bottom = slot->metrics.horiBearingY - static_cast<long>(slot->metrics.height);
                if (first) {
                    metrics.top26Dot6 = top;
                    metrics.bottom26Dot6 = bottom;
                    first = false;
                } else {
                    metrics.top26Dot6 = std::max(metrics.top26Dot6, top);
                    metrics.bottom26Dot6 = std::min(metrics.bottom26Dot6, bottom);
                }
                pen += slot->advance.x;
            }
            built.push_back(std::move(glyph));
        }

        metrics.advance26Dot6 = pen;
        _glyphs = std::move(built);
        _glyphMetrics = metrics;
        _glyphAdvancePx = (metrics.advance26Dot6 + 32) / 64;
        _glyphTopPx = (metrics.top26Dot6 + 32) / 64;
        _glyphBottomPx = (metrics.bottom26Dot6 + 32) / 64;
        _glyphPixelSize = pixelSize;
        _glyphsValid = true;
        return true;
    }
};

SoftwareSceneRenderer::SoftwareSceneRenderer() : _impl(std::make_unique<Impl>()) {}

SoftwareSceneRenderer::~SoftwareSceneRenderer() = default;

SoftwareSceneRenderer::SoftwareSceneRenderer(SoftwareSceneRenderer&& other) noexcept = default;

SoftwareSceneRenderer& SoftwareSceneRenderer::operator=(SoftwareSceneRenderer&& other) noexcept = default;

bool SoftwareSceneRenderer::Render(std::uint8_t* rgba, int width, int height, double seconds, const char* fontPath,
                                   std::string* error) {
    if (_impl == nullptr) {
        SetError(error, "renderer is not initialized");
        return false;
    }
    if (rgba == nullptr || width <= 0 || height <= 0) {
        SetError(error, "invalid canvas size or null buffer");
        return false;
    }
    if (fontPath == nullptr || *fontPath == '\0') {
        SetError(error, "font path is empty");
        return false;
    }

    Impl& impl = *_impl;
    const SoftwareSceneStyle style = EvaluateSoftwareScene(seconds);

    // ---- 背景填充: 4 字节对齐时按 32 位像素写 (小端), 否则逐字节回退 ----
    const std::size_t pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    bool filledFast = false;
#if !defined(__BYTE_ORDER__) || (__BYTE_ORDER__ != __ORDER_BIG_ENDIAN__)
    if ((reinterpret_cast<std::uintptr_t>(rgba) & (alignof(std::uint32_t) - 1u)) == 0) {
        const std::uint32_t packed = static_cast<std::uint32_t>(style.background.r) |
                                     (static_cast<std::uint32_t>(style.background.g) << 8) |
                                     (static_cast<std::uint32_t>(style.background.b) << 16) |
                                     (static_cast<std::uint32_t>(255) << 24);
        std::fill_n(reinterpret_cast<std::uint32_t*>(rgba), pixelCount, packed);
        filledFast = true;
    }
#endif
    if (!filledFast) {
        std::uint8_t* dst = rgba;
        for (std::size_t i = 0; i < pixelCount; ++i, dst += 4) {
            dst[0] = style.background.r;
            dst[1] = style.background.g;
            dst[2] = style.background.b;
            dst[3] = 255;
        }
    }

    // ---- 文字: 复用 face / 参考字宽 / 当前字号字形缓存 ----
    if (!impl.EnsureFace(fontPath, error)) return false;
    if (!impl.EnsureReference(error)) return false;

    const long referenceWidth = (impl._reference.advance26Dot6 + 32) / 64;
    const double shortestSide = static_cast<double>(std::min(width, height));
    const double targetWidth = style.textWidthRatio * shortestSide;
    const long pixelSize =
        std::max<long>(4, std::lround(kReferencePixelSize * targetWidth / static_cast<double>(referenceWidth)));
    if (!impl.BuildGlyphCache(pixelSize, error)) return false;

    const long startX = (static_cast<long>(width) - impl._glyphAdvancePx) / 2;
    const long baselineY = static_cast<long>(height) / 2 + (impl._glyphTopPx + impl._glyphBottomPx) / 2;
    const std::uint8_t tr = style.textColor.r;
    const std::uint8_t tg = style.textColor.g;
    const std::uint8_t tb = style.textColor.b;

    long pen = 0;
    for (const CachedGlyph& glyph : impl._glyphs) {
        if (glyph.width > 0 && glyph.height > 0) {
            const long glyphX = startX + (pen >> 6) + glyph.bitmapLeft;
            const long glyphY = baselineY - glyph.bitmapTop;
            const unsigned char* coverage = glyph.coverage.data();
            for (unsigned int row = 0; row < glyph.height; ++row) {
                const long dstY = glyphY + static_cast<long>(row);
                if (dstY < 0 || dstY >= height) continue;
                const unsigned char* srcRow = coverage + static_cast<std::size_t>(row) * glyph.width;
                std::uint8_t* dstRow =
                    rgba + static_cast<std::size_t>(dstY) * static_cast<std::size_t>(width) * 4;
                for (unsigned int col = 0; col < glyph.width; ++col) {
                    const long dstX = glyphX + static_cast<long>(col);
                    if (dstX < 0 || dstX >= width) continue;
                    const unsigned int alpha = srcRow[col];
                    if (alpha == 0) continue;
                    std::uint8_t* pixel = dstRow + static_cast<std::size_t>(dstX) * 4;
                    if (alpha == 255) {
                        pixel[0] = tr;
                        pixel[1] = tg;
                        pixel[2] = tb;
                        pixel[3] = 255;
                        continue;
                    }
                    const unsigned int inverse = 255u - alpha;
                    pixel[0] = static_cast<std::uint8_t>((tr * alpha + pixel[0] * inverse + 127u) / 255u);
                    pixel[1] = static_cast<std::uint8_t>((tg * alpha + pixel[1] * inverse + 127u) / 255u);
                    pixel[2] = static_cast<std::uint8_t>((tb * alpha + pixel[2] * inverse + 127u) / 255u);
                    pixel[3] = 255;
                }
            }
        }
        pen += glyph.advance26Dot6;
    }
    return true;
}

bool RenderSoftwareScene(std::uint8_t* rgba, int width, int height, double seconds, const char* fontPath,
                         std::string* error) {
    SoftwareSceneRenderer renderer;
    return renderer.Render(rgba, width, height, seconds, fontPath, error);
}

const char* DefaultSoftwareSceneFontPath() {
#ifdef CAELIVERSE_SOFTWARE_SCENE_FONT
    return CAELIVERSE_SOFTWARE_SCENE_FONT;
#else
    return nullptr;
#endif
}

} // namespace Caeliverse::Examples
