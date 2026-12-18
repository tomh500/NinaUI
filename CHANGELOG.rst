NinaUI 1.0.1
============

2026-12-18
----------

* Windows 自绘窗口使用缓冲绘制，减少重绘闪烁。
* 新增 ``redraw(window, area)`` 和 ``window.redraw(area)``。GTK 4 与 Direct2D 仍可绘制整帧。
* 升级时请一起替换静态库和头文件并重新构建应用。本次发行未运行测试。

NinaUI 1.0.0
============

2026-12-18
----------

这是面向 Windows x64 和 Linux GTK 4 的首个桌面发行版，采用 MIT。
源码包可直接打开 ``NinaUI.sln``，选择 ``Greeting`` 运行。已有 Visual Studio 项目
可从 Windows SDK 包导入 ``NinaUI.props``，使用自绘按钮时导入 ``NinaModern.props``。

* 使用 ``#include <NinaUI>`` 和 ``namespace ui = NinaUI;``。自由函数、对象成员和配置对象
  使用同一组窗口和控件。事件循环支持按次读取点击、编辑和文件投放。
* 控件使用系统窗口和输入机制。支持菜单、长表单纵向滚动、网格、拖动和可绘制按钮。
  可选 Modern 扩展提供按钮状态、焦点和过渡动画。
* 支持 GDI、GDI+、Direct2D 和 Cairo。路径、裁剪和画布变换共用一套接口。
  经典 GDI 不支持渐变。不同后端的透明度插值可能有差异。
* MSVC 项目使用 UTF-8，提供 C++17 和 C++20 的静态库。请整套更新头文件和库，
  不要混用开发版文件。应用不需要随附 NinaUI DLL。

已知限制与 TODO
-----------------

* 纵向滚动用于窗口布局。Win32 超长表单仍受物理坐标范围限制。缩小窗口后若焦点
  没有变化，可调用 ``ui::scroll_into_view(field)`` 再次显示目标输入框。
* 独立 Ubuntu 桌面、跨屏 DPI、真实设备丢失、输入法与读屏器仍待实机验证。
  Linux 的现有记录来自 WSLg。Android 尚无原生界面后端。
* `覆盖记录 <docs/coverage.zh-CN.rst>`_ 来自开发期间的分批验证。最终包未完整复测。
  目前没有充分证据声明达到 95% 原生能力覆盖率。NinaUI 是独立项目，未纳入 ISO C++。
* vcpkg 使用项目内的 ``ports/ninaui``，尚未提交官方注册表。
