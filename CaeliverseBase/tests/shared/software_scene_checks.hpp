// 软件渲染场景的公共断言 (Win32 / Web 窗口测试共用; 需 doctest 与 examples/software_scene.hpp)。
// 时间线为纯 CPU 计算, 与具体窗口后端无关; 帧检查只看 CPU 生成的 RGBA8 缓冲。

#pragma once

#include "software_scene.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Caeliverse::Tests {

inline void CheckSoftwareSceneTimeline() {
    using namespace Caeliverse::Examples;

    // 背景 60s 循环: 黑->红->黑->绿->黑->蓝->黑, 每段 10s; 文字 5s 循环: 白/小 -> 黑/大 -> 白/小
    struct Sample {
        double t;
        std::uint8_t r, g, b;
        std::uint8_t gray;
        double ratio;
    };
    const Sample samples[] = {
        {0.0, 0, 0, 0, 255, 1.0 / 3.0},
        {2.5, 64, 0, 0, 0, 2.0 / 3.0},
        {5.0, 128, 0, 0, 255, 1.0 / 3.0},
        {10.0, 255, 0, 0, 255, 1.0 / 3.0},
        {15.0, 128, 0, 0, 255, 1.0 / 3.0},
        {20.0, 0, 0, 0, 255, 1.0 / 3.0},
        {25.0, 0, 128, 0, 255, 1.0 / 3.0},
        {30.0, 0, 255, 0, 255, 1.0 / 3.0},
        {35.0, 0, 128, 0, 255, 1.0 / 3.0},
        {40.0, 0, 0, 0, 255, 1.0 / 3.0},
        {45.0, 0, 0, 128, 255, 1.0 / 3.0},
        {50.0, 0, 0, 255, 255, 1.0 / 3.0},
        {55.0, 0, 0, 128, 255, 1.0 / 3.0},
        {60.0, 0, 0, 0, 255, 1.0 / 3.0},
    };
    for (const Sample& sample : samples) {
        const SoftwareSceneStyle style = EvaluateSoftwareScene(sample.t);
        CHECK_MESSAGE((style.background.r == sample.r && style.background.g == sample.g &&
                       style.background.b == sample.b && style.background.a == 255),
                      "background mismatch at t=" << sample.t << ": got (" << static_cast<int>(style.background.r)
                                                  << "," << static_cast<int>(style.background.g) << ","
                                                  << static_cast<int>(style.background.b) << ")");
        CHECK_MESSAGE((style.textColor.r == sample.gray && style.textColor.g == sample.gray &&
                       style.textColor.b == sample.gray),
                      "text color mismatch at t=" << sample.t << ": got " << static_cast<int>(style.textColor.r));
        CHECK_MESSAGE(std::fabs(style.textWidthRatio - sample.ratio) < 1e-6,
                      "text ratio mismatch at t=" << sample.t << ": got " << style.textWidthRatio);
    }

    // 5s 周期的中点: 颜色灰 (白->黑过半), 大小处于 1/3..2/3 中点
    {
        const SoftwareSceneStyle style = EvaluateSoftwareScene(1.25);
        CHECK(style.textColor.r == 128);
        CHECK(std::fabs(style.textWidthRatio - 0.5) < 1e-6);
        CHECK(style.background.r == 32); // 黑->红 1/8 处
    }

    // 负数 / NaN 安全归零
    {
        const SoftwareSceneStyle zero = EvaluateSoftwareScene(0.0);
        const SoftwareSceneStyle negative = EvaluateSoftwareScene(-3.0);
        const SoftwareSceneStyle nan = EvaluateSoftwareScene(std::nan(""));
        CHECK(negative.background.r == zero.background.r);
        CHECK(negative.background.g == zero.background.g);
        CHECK(negative.background.b == zero.background.b);
        CHECK(nan.background.r == zero.background.r);
        CHECK(nan.background.g == zero.background.g);
        CHECK(nan.background.b == zero.background.b);
    }
}

// 检查 CPU 渲染出的一帧: 四角为底色, 文字墨迹包围盒宽度符合 textWidthRatio * min(width, height),
// 且包围盒中心位于画布中心。
inline void CheckSoftwareSceneFrame(const std::uint8_t* rgba, int width, int height, double seconds) {
    using namespace Caeliverse::Examples;
    // 注意: Web (Emscripten, 无异常) 下 REQUIRE 不会中断函数, 这里显式早退避免空指针/越界
    if (rgba == nullptr || width <= 0 || height <= 0) {
        CHECK_MESSAGE(false, "invalid frame buffer or size: " << width << "x" << height);
        return;
    }

    const SoftwareSceneStyle style = EvaluateSoftwareScene(seconds);
    auto pixelAt = [&](int x, int y) -> const std::uint8_t* {
        return rgba + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
    };
    auto isBackground = [&](const std::uint8_t* p) {
        return p[0] == style.background.r && p[1] == style.background.g && p[2] == style.background.b && p[3] == 255;
    };

    // 四角应为纯底色 (居中文字不会覆盖到角落)
    CHECK(isBackground(pixelAt(0, 0)));
    CHECK(isBackground(pixelAt(width - 1, 0)));
    CHECK(isBackground(pixelAt(0, height - 1)));
    CHECK(isBackground(pixelAt(width - 1, height - 1)));

    int minX = width;
    int maxX = -1;
    int minY = height;
    int maxY = -1;
    int textPixels = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (isBackground(pixelAt(x, y))) continue;
            ++textPixels;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    CHECK_MESSAGE(textPixels > 0, "no text pixels rendered at t=" << seconds);
    if (textPixels == 0) return;

    const double textWidth = static_cast<double>(maxX - minX + 1);
    const double textHeight = static_cast<double>(maxY - minY + 1);
    const double shortestSide = static_cast<double>(std::min(width, height));
    const double expectedWidth = style.textWidthRatio * shortestSide;
    // 字号按总前进宽度缩放, 墨迹包围盒略窄于前进宽度 (左右留白), 因此给 8% 或 10px 容差
    CHECK_MESSAGE(std::fabs(textWidth - expectedWidth) <= std::max(10.0, expectedWidth * 0.08),
                  "text ink width " << textWidth << " vs expected " << expectedWidth << " at t=" << seconds);
    CHECK_MESSAGE((textHeight > 0.0 && textHeight < shortestSide),
                  "unexpected text ink height " << textHeight << " at t=" << seconds);

    const double centerX = (static_cast<double>(minX) + static_cast<double>(maxX)) / 2.0;
    const double centerY = (static_cast<double>(minY) + static_cast<double>(maxY)) / 2.0;
    const double canvasCenterX = (static_cast<double>(width) - 1.0) / 2.0;
    const double canvasCenterY = (static_cast<double>(height) - 1.0) / 2.0;
    const double toleranceX = std::max(6.0, static_cast<double>(width) * 0.03);
    const double toleranceY = std::max(6.0, static_cast<double>(height) * 0.03);
    CHECK_MESSAGE(std::fabs(centerX - canvasCenterX) <= toleranceX,
                  "text not centered horizontally: " << centerX << " vs " << canvasCenterX << " at t=" << seconds);
    CHECK_MESSAGE(std::fabs(centerY - canvasCenterY) <= toleranceY,
                  "text not centered vertically: " << centerY << " vs " << canvasCenterY << " at t=" << seconds);
}

} // namespace Caeliverse::Tests
