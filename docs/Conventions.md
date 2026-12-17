# 代码规范与协作约定

> 适用范围：整个 Caeliverse 仓库。新增或修改代码前先读本文件；本文与 `docs/Target.md`、各模块 `API.md` 共同构成 AI 协作时的必备上下文。

## 1. 命名规范

| 类别 | 规则 | 示例 |
|---|---|---|
| 类 / 结构体 / 枚举类 | 大驼峰（PascalCase） | `Window`、`Event`、`NativeWindowHandle`、`EventType` |
| 函数 / 成员函数（含静态函数、自由函数） | 大驼峰 | `Window::Create`、`PollEvent`、`HasModifier` |
| 命名空间 | 大驼峰 | `Caeliverse::Base` |
| 私有数据成员 | `_` + 小驼峰（camelCase） | `_impl`、`_hwnd`、`_logicalWidth` |
| 公有数据成员 / 字段、局部变量、函数参数 | 小驼峰 | `deltaX`、`textInputEnabled`、`desc` |
| 编译期常量 | `k` + 大驼峰 | `kWindowClassName`、`kBaseDpi` |
| 枚举值 | 大驼峰 | `EventType::CloseRequested`、`Key::Escape` |
| 宏 | 全大写下划线 | `CAELIVERSE_BUILD_TESTS` |
| 源文件 / 头文件 | 以主要类型或主题命名的大驼峰 | `Window.hpp`、`Win32Window.cpp`、`Utf.hpp` |

补充规则：

- 私有数据成员包括类/结构体内部的实现状态；`struct Impl` 虽然是 struct，但其字段属于私有实现，一律使用 `_` + 小驼峰。
- 构造函数参数与同名私有成员区分时，可以同名（`std::unique_ptr<Impl> impl` 赋给 `_impl`），不需要匈牙利前缀。
- 不新增 camelCase 或 snake_case 的函数名；标识符统一使用英文。

## 2. 模块 API 文档（强制）

大型模块（例如 `CaeliverseBase/`）**必须**在模块根目录放置 `API.md`，作为该模块公共 API 的唯一权威文档，要求：

1. **严格记录每个公共函数的输入、返回值、用途和行为**：参数类型与含义、返回值及其所有错误情况、副作用（会推送哪些事件 / 修改哪些状态）、线程与生命周期约束。
2. **记录所有公共类型**：类、结构体字段、枚举值、别名及其默认值。
3. **记录内部结构与扩展方式**：源文件职责、关键实现不变量、平台后端需要实现的契约，使维护者只读文档就能定位和修改代码。
4. **文档与代码同步**：任何公共接口或可观察行为的修改，都必须在同一次改动中更新对应 `API.md`；文档与代码不一致视为 bug。
5. 头文件里只保留简短说明并指向 `API.md`，详细内容不重复维护。

> 目的：控制上下文占用。项目扩大后，AI / 协作者应先读 `README.md` → `docs/Current.md` → 目标模块 `API.md`，再按需打开最少的源文件，而不是全仓库扫描。

当前模块文档索引：

| 文档 | 内容 |
|---|---|
| `README.md` | 项目简介、构建方法、文档入口（英文） |
| `docs/Target.md` | 项目目标与设计决策 |
| `docs/Current.md` | 当前进度与下一步 |
| `docs/Question.md` | 待决问题、未完成事项、遇到的问题 |
| `docs/portability.md` | 跨平台结构、原生句柄与图形 API、Android APK 导出设计 |
| `docs/Conventions.md` | 本文件 |
| `CaeliverseBase/API.md` | CaeliverseBase 公共 API 与内部实现说明 |
| `CaeliverseRHI/API.md` | CaeliverseRHI（WebGPU 设备层）公共 API、wgpu-native 接入与内部实现说明 |

## 3. C++ 风格与边界

- 标准：C++26（MSVC 使用 `/std:c++latest` 与 `/utf-8`，其余编译器 `CMAKE_CXX_STANDARD 26`）。
- 头文件使用 `#pragma once`；公共头文件不得包含平台头文件或平台类型；平台头文件只在 `src/platform/<platform>/` 中包含。
- 平台相关实现放 `src/platform/<platform>/`，平台无关实现放 `src/shared/`；命名空间为 `Caeliverse::<Module>`，内部工具放 `Caeliverse::<Module>::Detail` 或匿名命名空间。
- API 边界不抛异常：可失败的创建用 `Result<T>`（`std::expected<T, Error>`）；普通操作失败时安全地 no-op。
- 只读查询函数加 `[[nodiscard]]`；不抛异常的查询 / 简单操作加 `noexcept`。
- 事件轮询与所有窗口 API 不得阻塞。
- 4 空格缩进，空格而非 Tab；左花括号不换行；控制流 if/for/switch 的花括号按仓库现有风格（单语句可省略）。
- 代码标识符用英文；代码注释可以使用中文（与现有代码一致）。`README.md` 用英文，其余文档用中文。
- 仅因平台宏与公共 API 重名时才允许在公共头文件中做最小化的 `#undef` 保护（例如 Windows `<windowsx.h>` 的 `IsMinimized` / `IsMaximized`），并在注释里说明原因。
- 不引入未使用的依赖；第三方库放 `thirdparty/`，公共 API 不暴露其类型。

## 4. Git 与提交约定

- 远程仓库（origin）使用 SSH：`git@github.com:ST-Trace/Caeliverse.git`。
- **不要每次改完都自动提交或推送。** 只在用户明确要求提交（例如“提交 / commit / push”）时才执行 `git add`、`git commit`、`git push`。
- 提交时使用清晰的英文提交说明，概括本次功能（例：`feat: add CaeliverseBase windowing layer with Win32 backend`）。
- 不执行 `--amend` 修改已推送历史，不强制推送（除非用户明确要求）。
- 不提交 `build/`、`CMakeUserPresets.json`、`.workbuddy/`（已在 `.gitignore`）。
- 构建产物和中间文件只留在本地；提交前确认 `git status` 不含构建产物。

## 5. AI 协作流程建议

1. 读 `README.md` → `docs/Current.md` → `docs/Question.md` 了解目标、进度与未决项。
2. 修改某模块前先读该模块 `API.md`（如 `CaeliverseBase/API.md`）与 `docs/Conventions.md`。
3. 改动公共 API 或行为时同步更新 `API.md`、`docs/Current.md`；解决或新增问题更新 `docs/Question.md`。
4. 构建并运行对应测试（见 `API.md` 的构建 / 测试命令）后再汇报。
5. 除非用户要求，否则不要主动 commit / push。
