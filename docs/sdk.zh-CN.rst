NinaUI 1.0.2 · Windows x64
================================

将整个目录解压到本地。使用 Visual Studio 的 MSVC x64 工具集，在“属性管理器”中
为应用的 Debug 和 Release 配置各添加一次 ``NinaUI.props``。使用 Modern 外观的项目
可直接选 ``NinaModern.props``。属性表默认使用 C++20，启用 ``/utf-8``，并按工具集和
配置匹配静态库。先检查 ``lib/x64`` 下是否有当前工具集。

若使用 C++17，请在导入属性表前把项目属性 ``NinaLanguageStandard`` 设为 ``stdcpp17``。
仅在 C/C++ 页切换语言标准不会更改库目录。普通 Release 配置选用静态运行库 ``/MT`` 时，
还需提前设置 ``NinaLibraryConfiguration`` 为 ``ReleaseMT``。也可按下方步骤手工选择目录。

手工接入
----------------

1. 选择 x64，将 ``include`` 添加到 VC++ 包含目录。
2. 将 ``lib/x64/工具集/标准/配置`` 添加到库目录。例如 VS 2022 使用
   ``lib/x64/v143/stdcpp20/Release``。VS 2026 的默认工具集为 ``v145``。
   C++17 应用选 ``stdcpp17``。Debug、Release 和 ReleaseMT 分别匹配 ``/MDd``、
   ``/MD`` 和 ``/MT``。
3. 源码保存成 UTF-8。在“C/C++ → 命令行 → 其他选项”添加 ``/utf-8``。
4. 用 ``#include <NinaUI>``，再写 ``namespace ui = NinaUI;``。MSVC 会自动链接。
   如需手动链接，请定义 ``NINA_NO_AUTOLINK``，并在附加依赖项填写 ``NinaUI.lib``。
   使用 ``<NinaModern>`` 时手动模式还需添加 ``NinaModern.lib``。

从 ``examples/greeting/main.cpp`` 开始。完整教学见 ``output/pdf/NinaUI-Guide-zh-CN.pdf``。
想在 Visual Studio 直接编译库和所有演示时，打开配套源码包的 ``NinaUI.sln``。
预编译库已映射调试路径，单步进入库代码时可能需要指定源码位置。

发布应用
----------------

发布使用 ReleaseMT 的问候示例时，只需分发生成的 EXE。Release 使用动态 MSVC 运行库，
需在目标电脑上确认其可用。自己的图片、数据和第三方依赖请随应用提供。
NinaUI 静态链接到应用，无需随 EXE 提供 NinaUI DLL、静态库或头文件。
分发时请保留适用的 MIT 许可和说明，详见 ``LICENSE``。
