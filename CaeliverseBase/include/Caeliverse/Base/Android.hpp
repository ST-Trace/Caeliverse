#pragma once

// Android 专用扩展入口 (其余平台不提供定义)。
// Base 不绑定任何 Activity 外壳: 宿主在 android_main 中把 NativeActivity / GameActivity
// 提供的 android_app* 交给本函数, 之后再由 UI 线程调用 Window::Create。
// 具体契约见 CaeliverseBase/API.md。

namespace Caeliverse::Base {

// 关联当前进程的 android_app (以 void* 传入, 内部按 android_app* 解释); 传 nullptr 解除关联。
// 必须在 UI 线程调用; 仅 Android 后端实现, 其他平台无此符号。
void SetAndroidApp(void* androidApp) noexcept;

} // namespace Caeliverse::Base
