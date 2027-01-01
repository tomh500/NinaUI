NinaUI 中文使用指南
=========================

本指南涵盖 1.1.0 和标注的 1.2 开发版功能。示例使用 C++17 和 UTF-8，
在 Windows 上使用系统控件，在 Ubuntu 上使用 GTK 4。

升级时请同时更换头文件和静态库并重新编译。遇到 ABI 修订不一致或找不到版本化符号时，
请检查包含目录与库目录是否来自同一份 SDK。

项目采用 `MIT 许可证 <../LICENSE>`_。

.. contents:: 本页导航
   :local:
   :depth: 1

字符串转换与旧版 SDK
--------------------

``is_valid_utf8(text)`` 检查 UTF-8 字节是否合法，``to_utf8`` 支持
UTF-16、系统宽字符串、C++17 和 C++20 的 u8 字面量。``to_utf16`` 可转换为 UTF-16。
``local_to_utf8`` 只用于明确来自 Windows ANSI 代码页或 Linux 当前 locale 的字节。
普通 UI 文本拒绝内嵌零字节和非法 Unicode，避免字符串截断。

MSVC 请用 ``/utf-8`` 编译。把 UTF-8 的 ``std::string`` 交给 NinaUI，
调用 Win32 的 W 系列函数时才用 ``to_wide`` 得到 ``std::wstring``。
从原生接口读回的宽字符串用 ``to_utf8`` 转回。直接强转指针会误读字节。
Windows 的 ``wchar_t`` 为 16 位，Ubuntu 上为 32 位，含 emoji 时长度也会不同。

Ubuntu 下先用 ``locale charmap`` 确认环境编码，再用
``fc-match ':charset=4e2d'`` 查看中文字体匹配结果。若 UTF-8 往返一致却出现方框，
检查字体是否覆盖该字符。用户字体放在 ``~/.local/share/fonts`` 后可用
``fc-cache -f`` 刷新缓存，再重新打开应用。

.. code-block:: cpp

    auto title = NinaUI::to_utf8(u"星系调试台");
    auto native = NinaUI::to_utf16(title);
    auto wide = NinaUI::to_wide(title);
    auto restored = NinaUI::to_utf8(wide);
    auto valid = NinaUI::is_valid_utf8(title);

Legacy 默认关闭。CMake 工程可在 add_subdirectory 之前开启
``NINA_LEGACY=ON``、指定 ``NINA_LEGACY_VERSION``（例如实际安装的 1.0.3），
并将 ``NINA_LEGACY_SDK_DIR`` 指向包含旧版 NinaUIConfig.cmake 的目录。
核心及 Modern 目标会使用同一旧 SDK 的完整头文件和库。切换 ABI 请使用独立构建目录。
若 Visual Studio 全局集成了 vcpkg，为消费目标设置
``VS_GLOBAL_VcpkgEnabled 为 false``，防止另一套 NinaUI 被自动加入。
原生 VS 工程可直接选择配套旧 SDK 的包含目录、库目录和运行库。

用 Visual Studio 直接构建
----------------------------------

有源码时，安装带 MSVC 和 Windows SDK 的“使用 C++ 的桌面开发”工作负载，双击根目录的
``NinaUI.sln``。选 ``Debug | x64``，按 Ctrl+Shift+B 生成。将 ``Greeting`` 设为启动项目，
按 F5 运行，编辑 ``examples/greeting/main.cpp`` 即可开始写自己的应用。此流程无需 CMake。
``Procedural``、``Object``、``Configured`` 展示同一个计数器的三种写法。
``Layout`` 展示会随窗口伸缩的随手记，``ModernDemo`` 展示可拖动的自绘原生按钮，
``Drawing`` 可切换绘图后端。

解决方案自动选用当前 VS 的 MSVC 工具集，默认 C++20。库在
``build/vs/<工具集>/x64/stdcpp20/lib/<配置>``。同一标准目录下，``include`` 存放配套头文件，
``bin/<配置>`` 存放程序。工具集目录常见为 ``v143`` 和 ``v145``。
需要 C++17 时，在 VS 开发者命令行运行
``msbuild NinaUI.sln /p:Configuration=Release /p:Platform=x64 /p:NinaLanguageStandard=stdcpp17``。
输出目录中的 ``stdcpp20`` 会改为 ``stdcpp17``。

接入已有的 VS 项目
-----------------------------

预编译 SDK 使用 ``include`` 和 ``lib/x64/<工具集>/<标准>/<配置>``，例如
``lib/x64/v145/stdcpp20/Release``。从源码接入时，先生成对应配置的
静态库。在应用项目属性中选 x64，保留各目录已有的继承值。

1. 在“VC++ 目录 → 包含目录”添加 ``include``，其中直接包含无后缀的 ``NinaUI``。
2. 在“VC++ 目录 → 库目录”添加放置 ``NinaUI.lib`` 的文件夹。按下表匹配运行库。
3. 应用以 UTF-8 保存代码。在“C/C++ → 命令行 → 其他选项”添加 ``/utf-8``，
   让中文字符串在使用不同系统代码页的电脑上编译时仍生成 UTF-8 字节。
   解决方案、属性表和 CMake 目标已配置此选项。
4. 写 ``#include <NinaUI>``。MSVC 自动链接静态库，Windows 后端带入绘图等系统库。
   如需手动指定，在预处理器定义中添加 ``NINA_NO_AUTOLINK``，再在
   “链接器 → 输入 → 附加依赖项”填写 ``NinaUI.lib``。若使用 ``<NinaModern>``，手动模式再加
   ``NinaModern.lib``。直接用源码时，Modern 的包含目录还需加 ``addons/modern/include``。

.. list-table:: 应用和库要使用一致的运行库及语言标准
   :header-rows: 1

   * - 配置
     - 运行库
     - 用途
   * - Debug
     - ``/MDd``
     - 本机调试
   * - Release
     - ``/MD``
     - 目标电脑需要兼容的 MSVC 运行库
   * - ReleaseMT
     - ``/MT``
     - 静态链接 MSVC 运行库，适合独立分发示例 EXE

如希望由 VS 自动填写路径，在“属性管理器”下为相应配置添加 SDK 或源码根目录的
``NinaUI.props``，或包含 Modern 的 ``NinaModern.props``。属性表按工具集、平台、标准和
配置名查找静态库。使用 C++17 时，导入前设置 ``NinaLanguageStandard=stdcpp17``。
普通 Release 配置搭配 ``/MT`` 时，导入前设置 ``NinaLibraryConfiguration=ReleaseMT``，
也可手工选择对应的 ReleaseMT 目录。

开发时，静态库包含事件循环、编码转换、资源生命周期和绘图适配代码。链接器把所需代码
并入应用。分发成品时无需附带 NinaUI 头文件、``.lib`` 或 NinaUI DLL。系统提供 Win32
控件、GDI+ 和 Direct2D。应用自己的资源、插件和其他依赖仍按需分发。

使用 Nightly
-------------------------

主分支的 C++ 或构建配置更新后，GitHub Actions 自动构建并更新 ``nightly`` 预发布。
在源码根目录执行以下命令，从 ``nightly-builds`` 获取已发布的开发版。每次升级请换用新的安装目录。
此 overlay 仅用于 Nightly，必须指定 ``--head``。Nightly 只构建，未运行测试。

.. code-block:: powershell

    vcpkg install 'tomh500-ninaui[modern]:x64-windows' --classic --head --overlay-ports=ports --x-install-root=build/nightly-installed

在本地尝试 vcpkg
-------------------------

NinaUI 源码树带有可独立使用的本地 port。下面的 PowerShell 命令在源码根目录执行，
使用独立的安装目录。修改源码后换一个新的安装目录，避免继续使用旧库。

.. code-block:: powershell

    vcpkg install 'ninaui[modern]:x64-windows' --classic --editable --overlay-ports=ports --x-install-root=build/my-installed

只使用核心时去掉 ``[modern]``。在 ``build/my-installed/x64-windows`` 下使用
``include``、``lib`` 和 ``debug/lib``。此 triplet 的应用分别用 ``/MD`` 和 ``/MDd``。
这些命令使用本地 overlay，不依赖官方 registry 收录。

第一个桌面应用
--------------------

下面是完整的 `问候程序 <../examples/greeting/main.cpp>`_。所有 UI 操作都用自由函数，
无需接触平台头、原生句柄或系统回调。

.. code-block:: cpp

    #include <NinaUI>

    namespace ui = NinaUI;

    int main() {
        ui::init();
        auto window = ui::create_window("我的第一个应用", {360, 180});
        auto name = ui::create_text_box(window, "Nina");
        auto greet = ui::create_button(window, "打个招呼");
        auto result = ui::create_label(window, "请输入名字");
        ui::column(window, {name, greet, result});
        ui::show(window);

        while (ui::wait_event()) {
            if (ui::clicked(greet)) {
                ui::set_text(result, "你好，" + ui::get_text(name) + "！");
            }
        }
        ui::shutdown();
    }

使用 CMake 构建应用
---------------------------

使用上面的 Visual Studio 方案时可以跳过这一节。采用 CMake 时，把 NinaUI 源码放入应用
目录的 ``NinaUI`` 子目录，将上面的程序保存为应用目录里的 ``main.cpp``。

应用的 ``CMakeLists.txt`` 如下。选择 C++20 时把标准值改成 20，使应用和库使用同一标准。

.. code-block:: cmake

    cmake_minimum_required(VERSION 3.21)
    project(Greeting LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    add_subdirectory(NinaUI)
    add_executable(greeting main.cpp)
    target_link_libraries(greeting PRIVATE NinaUI::NinaUI)

Windows
~~~~~~~

使用带 C++ 桌面开发工具和 Windows SDK 的 MSVC x64 环境。可以在 Visual Studio
中打开应用目录，选择 x64 配置和 ``greeting`` 启动项。使用 Visual Studio 生成器时，
也可以在应用目录执行下列 PowerShell 命令。

.. code-block:: powershell

    cmake -S . -B build -A x64
    cmake --build build --config Release
    .\build\Release\greeting.exe

如果要选择特定的 Visual Studio 生成器，可用 ``cmake --help`` 查看本机可用名称，
并在首次配置时通过 ``-G`` 指定。切换生成器时使用新的构建目录。
使用 Ninja 时，请先进入 x64 的 MSVC 开发者命令行，改用
``cmake -S . -B build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release``，
再运行 ``cmake --build build-ninja``。可执行文件在 ``build-ninja`` 目录。

Ubuntu
~~~~~~

需要带图形会话的桌面、C++ 编译器、CMake、pkg-config、GTK 4.10 或更高版本、
Cairo 和 Pango。若系统缺少开发包，可先安装依赖，随后在应用目录构建。

.. code-block:: sh

    sudo apt install build-essential cmake pkg-config libgtk-4-dev
    pkg-config --modversion gtk4 cairo pangocairo
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ./build/greeting

启动后将 Nina 改成“小明”，单击“打个招呼”，下方应显示“你好，小明！”。
拖宽窗口，三个控件会一起变宽。关闭窗口后程序结束。

理解窗口和事件
--------------------

同一进程同时只能有一个活动会话。用 ``ui::init()`` 开始，用 ``ui::shutdown()`` 结束。
窗口创建后先隐藏，控件和布局准备好再调用 ``ui::show(window)``。只隐藏窗口不会结束循环。

``ui::wait_event()`` 等待下一条点击、修改或菜单命令，等待期间仍处理重绘、定时器和窗口消息。
``ui::clicked(greet)`` 和 ``ui::changed(name)`` 只判断刚取出的通知。程序主动设置文本不会
产生用户编辑通知。最后一个窗口销毁或请求退出后，等待返回假。

如果偏好对象写法，用 ``ui::Application app;`` 替代初始化，循环用 ``app.wait_event()``，
离开作用域后自动清理，省去 ``ui::shutdown()``。同一会话只选一种管理方式。
窗口、控件和菜单可以混用两种写法。比如 ``ui::set_text(result, name.text())``
会读取同一个输入框的文字。参照 `过程式 <../examples/styles/procedural.cpp>`_ 与
`对象式 <../examples/styles/object.cpp>`_ 计数器。

如需回调，可将第一个示例里的等待循环和最后的 ``ui::shutdown()`` 换成下面的代码。

.. code-block:: cpp

    ui::on_click(greet, [&] {
        ui::set_text(result, "你好，" + ui::get_text(name) + "！");
    });
    const int code = ui::run();
    ui::shutdown();
    return code;

* 同一事件再次注册会替换旧函数。``greet.on_click({})`` 解除注册。
  若同一个按钮同时使用点击回调和等待循环，注意同一次点击可能让两处逻辑都执行。
* 回调在 UI 线程运行。不要在其中启动第二个事件循环。需要退出时调用 ``app.quit(code)``
  或函数式会话对应的 ``ui::quit(code)``，等循环返回后再清理。
* 用户请求关闭窗口时会调用 ``window.on_close(...)`` 注册的函数。正常返回后窗口销毁。
  ``window.destroy()`` 可直接销毁窗口。``quit()`` 本身会保留仍存活的窗口。
* 保留每个控件的变量。单独写 ``ui::Button(window, "确定");`` 会在该行末尾销毁临时按钮。
  窗口和控件不可复制，移动会转移销毁权。父窗口销毁后子控件立即失效，访问属性前可用
  ``valid()`` 检查。即使之后重用相同的 ID，旧变量也不会指向新对象。
* 在同一 UI 主线程上创建、使用、移动和销毁对象。不要将控件移动到工作线程。
  回调引用的 C++ 变量必须活到回调结束，移动对象也不会自动修改旧的引用捕获。
* 默认为窗口和控件分配 ID。需要显式标识时设置配置的 ``id`` 字段，例如 ``options.id = {42};``。
  非零 ID 在同一会话的所有活跃窗口和控件中必须唯一。``ui::exists({42})`` 可查询占用情况。

键盘、鼠标与交互状态
~~~~~~~~~~~~~~~~~~~~~~

按钮、标签、复选框和单选框可以监听点击。文本框、选择列表、滑块以及复选框和单选框
可以监听用户修改。键盘激活按钮也属于点击；需要处理选中状态时，优先使用修改事件。
进度条用于显示结果。每个回调通道只有一个绑定位置，需要执行多项操作时可在同一个函数中完成。

下面的完整程序将点击按钮和窗口收到的 Enter 键关联到同一个命令，Escape 键请求退出。
窗口收到鼠标主键按下时则显示坐标，控件仍保留自己的原生输入行为。

.. code-block:: cpp

    #include <NinaUI>
    #include <string>

    namespace ui = NinaUI;

    int main() {
        ui::Application app;
        auto window = ui::create_window("交互示例", {400, 240});
        auto button = ui::create_button(window, "加一");
        auto status = ui::create_label(window, "次数 0");
        int count = 0;
        ui::column(window, {button, status});
        auto increment = [&] {
            ui::set_text(status, "次数 " + std::to_string(++count));
        };
        ui::on_click(button, increment);
        ui::on_key(window, [&](ui::Key key) {
            if (key == ui::Key::Enter) increment();
            if (key == ui::Key::Escape) app.quit();
        });
        ui::on_mouse_down(window, [&](ui::Point point) {
            ui::set_text(status, std::to_string(point.x) + ", " +
                         std::to_string(point.y));
        });
        ui::show(window);
        return app.run();
    }

``on_key`` 接收跨平台的 ``Key`` 枚举，包含常用导航键、F1 到 F12、字母 A 到 Z 和
``Digit0`` 到 ``Digit9``。未映射的键为 ``Unknown``。原生控件可能优先消费按键，
输入框中的文字和输入法提交内容应通过 ``get_text`` 读取。
需要平台键值时可以注册 ``on_key_down(window, callback)``，其参数为 ``unsigned``。

``on_mouse_down`` 接收窗口客户区内的主键按下坐标，适合画布绘制的元素命中判断。
点击事件则由原生控件产生。Windows 在库内部运行 Win32 消息循环，Linux 运行 GTK
主上下文并监听信号，业务代码只调用 NinaUI API。

等待循环只为控件点击、修改、菜单和文件投放产生可查询通知。键盘、鼠标、绘制、关闭和
计时器仍通过回调执行。若要每隔一段时间更新界面，可把重复计时器与 ``app.run()`` 配合使用。

保持界面响应
~~~~~~~~~~~~~~~~

事件回调和计时器使用同一个 UI 线程。耗时的文件处理、网络请求和计算可交给工作线程；
工作线程只操作自己的数据，通过互斥锁等标准 C++ 同步机制交回结果。
UI 线程可用 ``start_timer`` 定期检查结果，在本线程更新控件。
窗口关闭或程序退出时，要安排停止计时器和后台任务，并保证它们引用的数据仍存活。

现有接口没有通用跨线程 UI 调度函数。异常可在事件循环外捕获；涉及多个窗口时，
用 ``valid()`` 检查关闭的窗口及控件，再决定是否更新。

控件与布局
-----------------

窗口尺寸指客户区大小。控件以父窗口客户区左上角为原点，位置、尺寸、字号和线宽使用逻辑像素。
系统会考虑缩放，应用无需自行乘以显示器 DPI 比例。窗口最小尺寸、控件高度和字体度量会受系统主题影响。

``ui::column(window, {name, greet, result})`` 保留控件高度，按窗口宽度重新排版。
默认外边距为 16，垂直间隔为 10。将第一个示例中的布局调用改成
``ui::column(window, {name, greet, result}, {24, 12})`` 即可调整间距。
每个控件需属于该窗口且只出现一次。使用 ``ui::clear_layout(window)`` 解除布局后，
可用 ``greet.position(24, 72).size(160, 40)`` 手动定位。

横排、网格和可伸缩的编辑区
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

把问候程序中的 ``ui::column`` 那一行换成下面的代码。输入框和按钮会排在同一行，
结果显示在第二行。拖宽窗口时，按钮保持 112 个逻辑像素宽，余下宽度分给输入框。

.. code-block:: cpp

    ui::column(window, {
        ui::row({name, ui::fixed(greet, 112)}),
        result
    });

只需要一行时，直接用 ``ui::row(window, {name, greet})``。两项默认平分可用宽度。
带窗口参数的调用会替换整套布局。省略窗口参数的调用只构造一个组，方便放进另一组中。
最外层默认留 16 的边距，内层组默认不留边距。每层的间隔默认都是 10。

下面是随手记示例的布局部分。在已有的窗口中创建标题、正文和两个按钮。
正文至少高 80，窗口增高时多出的空间都给正文。下方按两列排列按钮。

.. code-block:: cpp

    auto title = ui::create_text_box(window, "今天的计划");
    auto rename = ui::create_button(window, "更新标题");
    ui::WidgetOptions options;
    options.multiline = true;
    auto editor = ui::create_text_box(window, options);
    auto copy = ui::create_button(window, "复制正文");
    auto clear = ui::create_button(window, "清空正文");
    auto status = ui::create_label(window, "内容仅保留在当前窗口中");

    ui::column(window, {
        ui::row({title, ui::fixed(rename, 112)}),
        ui::stretch(editor, 1, 80),
        ui::grid(2, {copy, clear}),
        status
    });

* ``fixed`` 在横排中固定宽度，在纵排中固定高度。
  ``stretch(控件, 权重, 最小尺寸)`` 先保留最小尺寸，再按权重分配剩余空间。
  例如两项权重为 2 和 1，第一项分到的额外空间约为第二项的两倍。
* ``grid`` 从左往右填满一行再换行。每列等宽，行高取这一行最高的控件。
  网格的直接子项不接受 ``fixed`` 和 ``stretch``。需要不同列宽时可以改用多组横排。
* 隐藏的控件保留位置。销毁控件后，后面的项目会补上空位。移动 C++ 变量不会改变排版。
  ``ui::column(window, {})`` 也可以解除布局，现有控件保留最后的位置和大小。
* 窗口太小时，布局保留测量出的最小尺寸。超出可见区域的部分会被裁剪。
  纵向滚动窗口保留完整测量高度，可用滚动查看下方内容。
  GTK 主题可能为文字和边框保留更大的最小尺寸。

长表单可以像随手记示例一样，先写 ``ui::WindowOptions form{"随手记", {520, 340}};``，
再写 ``form.scrollable = true;`` 和 ``auto window = ui::create_window(form);``。
缩小窗口后可纵向滚动，焦点移到下方的输入框时，系统会将其滚入可见区域。
调用 ``ui::scroll_into_view(status)`` 可查看状态栏并保留焦点。
``ui::scroll_offset(window)`` 返回已滚过的逻辑像素数，``ui::scroll_to(window, 0)`` 回到顶部。
控件位置始终相对布局内容，菜单和窗口画布固定。解除布局会清除自动测量值。

需要固定左栏和底栏时，将它们放在主窗口上。用
``auto view = ui::create_scroll_view(window, {{144, 12}, {460, 290}}, 540);``
创建独立视口，再把右栏控件创建在 ``view`` 上。视口可以加入父窗口布局，
也可用 ``ui::set_viewport(view, bounds)`` 手动定位。``ui::set_content_height(view, 540)``
设置最小内容高度，与布局测量值取较大者。传零恢复自动测量，不必用隐藏控件撑高。

视口滚动时会请求画布重绘。绘制随内容移动的文字时，用 ``view.to_viewport({20, 310})``
把内容位置转换到画布；在 ``view.on_mouse_down`` 内用 ``view.to_content(point)`` 反向转换。
原生控件已由系统移动，不要再减一次偏移。视口与子控件随父窗口一起失效，标题和菜单只属于
顶层窗口。完整示例见 ``examples/scroll_view/main.cpp``，对应 VS 项目 ``ScrollView``。

选择控件
~~~~~~~~~~~~~~

.. list-table:: 根据任务选择控件
   :header-rows: 1
   :widths: 28 46 26

   * - 控件
     - 常见用法
     - 读取交互
   * - ``Button``、``Label``
     - 用 ``text()`` 读取文本，用 ``text(value)`` 设置。按钮适合执行命令。
     - ``clicked()``
   * - ``TextBox``
     - 用 ``text()`` 读取输入。多行模式在创建前设置 ``multiline = true``。
     - ``changed()``
   * - ``CheckBox``、``RadioButton``
     - 用 ``checked()`` 读取状态。父窗口和 ``group`` 相同的单选框互斥。
     - ``changed()``
   * - ``ComboBox``、``ListBox``
     - 用 ``value()`` 读取从零开始的索引。``text()`` 返回所选项的文本。
     - ``changed()``
   * - ``Slider``、``ProgressBar``
     - 整数范围默认 0 到 100。用 ``value(n)`` 写入，需满足配置的上下界。
     - 滑块用 ``changed()``，进度条只显示结果。

下面的完整程序把下拉选择和进度条关联起来。``items`` 提供候选项，``text`` 指定初始选项。
初始化时先刷新一次结果，之后只在用户选择变化时刷新。

.. code-block:: cpp

    #include <NinaUI>

    namespace ui = NinaUI;

    int main() {
        ui::Application app;
        ui::Window window("阅读进度", {360, 160});
        ui::WidgetOptions choices;
        choices.items = {"未开始", "读到一半", "已读完"};
        choices.text = "读到一半";
        ui::ComboBox phase(window, choices);
        ui::ProgressBar bar(window);
        ui::column(window, {phase, bar});

        auto refresh = [&] {
            int index = phase.value();
            bar.value(index < 0 ? 0 : index * 50);
        };
        refresh();
        phase.on_change(refresh);
        window.show();
        return app.run();
    }

列表调用 ``value(-1)`` 可清空选择，此时 ``text()`` 返回空字符串。
GTK 下拉框会额外显示一个空白占位行。设置 ``text(value)`` 会选中第一个精确匹配项，
找不到项目时报 ``invalid_argument``。在 C++20 中还可按字段声明顺序使用指定初始化，
例如 ``ui::ButtonOptions options{.text = "保存", .size = {120, 40}};``。
完整配置字段见源码或安装前缀下的 ``include/nina/core/types.h``。

切换语言时，可用 ``ui::set_items(phase, {"Ready", "Working", "Done"})`` 一次替换，
或用 ``ui::set_item_text(phase, 1, "处理中")`` 修改一项。下拉框和列表框都保留原生控件、
事件与仍有效的选中索引。索引超出新列表时清空选择。程序修改不发送 ``on_change``，
关联的进度条需主动刷新。``ui::get_items(phase)`` 返回独立副本。

在 Windows 上，创建下拉框之前设置 ``choices.drop_down_rows = 6`` 和
``choices.size.height = 32``，即可分别请求六行弹层和 32 逻辑像素的折叠高度。
字体过大时至少保留一行，屏幕空间不足时系统可缩短弹层。行数为零沿用默认尺寸策略。
``ui::get_message_font(window)`` 的 ``font`` 可传给画布，``height``、``ascent``、
``descent`` 以逻辑像素计。跨屏后重新查询，控件字体由库重设。

``ui::set_control_theme(window, ui::ControlTheme{{32, 34, 38}, {245, 245, 245}, {160, 160, 160}})``
设置原生底色、前景色和禁用色。末尾可选 ``font``，默认使用系统消息字体。
传入 ``std::nullopt`` 恢复系统外观。窗口背景仍由自己的画布负责。下拉框、滑块、复选框、
文本框的 ``on_paint`` 接收 ``Canvas&`` 和 ``const ControlPaint&``，用 GDI 在原生客户区上
叠加不透明装饰。不要遮挡文字、光标或焦点框。边框、选中行、禁用文字和弹层仍由系统绘制，
系统可能覆盖部分颜色。GTK 对主题、消息字体、输入控件叠加绘制和非零弹层行数报告 ``unsupported``。

在菜单和按钮之间共享命令
----------------------------------

在问候程序里，将 ``ui::show(window)`` 和等待循环换成以下代码。保留最后的
``ui::shutdown()``。现在可以点击按钮，也可以选择“操作 → 问候”。

.. code-block:: cpp

    auto actions = ui::add_menu(window, "操作");
    auto say_hello = ui::add_item(actions, "问候");
    auto reset = ui::add_item(ui::add_menu(actions, "重置"), "恢复默认名字");
    auto close = ui::add_item(actions, "关闭");

    ui::show(window);
    while (ui::wait_event()) {
        if (ui::clicked(close)) {
            break;
        }
        if (ui::clicked(reset)) {
            ui::set_text(name, "Nina");
        }
        if (ui::clicked(say_hello) || ui::clicked(greet)) {
            ui::set_text(result, "你好，" + ui::get_text(name) + "！");
        }
        const bool ready = !ui::get_text(name).empty();
        ui::set_enabled(greet, ready);
        ui::set_enabled(say_hello, ready);
    }

清空名字，观察按钮和菜单项同时变灰。选择“重置 → 恢复默认名字”后，二者恢复可用。
代码在每次交互后重新计算可用状态，因此重置时即使没有产生编辑通知也能更新界面。

窗口拥有整棵菜单。``MenuBar``、``Menu``、``MenuItem`` 都是可复制的引用，同一命令的
副本共享启用状态和回调，临时子菜单离开作用域也保留在界面上。父窗口关闭后，
``valid()`` 返回假。使用 ``app.run()`` 时也可以注册 ``say_hello.on_click(...)``。
原生菜单栏有专属区域，布局仍从客户区左上角开始。

窗口收到按键时，可以用同一组 ``ui::Key`` 值处理命令。例如下面的代码适用于
问候程序，放在 ``ui::show(window)`` 之前。

.. code-block:: cpp

    ui::on_key(window, [&](ui::Key key) {
        if (key == ui::Key::F1) {
            ui::set_text(result, "输入名字后按“打个招呼”");
        }
    });

焦点控件可能先处理按键，``on_key`` 只接收传到窗口的事件。未映射的按键为
``Key::Unknown``。读取输入法提交的文字时直接用 ``name.text()``。需要当前平台的
原生键值时才使用 ``on_key_down``。

画一张带圆角的状态卡
--------------------------

以下程序在 Windows 上选择 GDI+，在 Linux 上选择 Cairo。每次重绘时先填背景，
再画卡片、圆点和文字。数字依次表示矩形的左上角、尺寸、圆角半径和颜色。

.. code-block:: cpp

    #include <NinaUI>

    namespace ui = NinaUI;

    int main() {
        ui::Application app;
        using Backend = ui::GraphicsBackend;
        ui::WindowOptions options;
        options.title = "服务状态";
        options.size = {360, 144};
        options.resizable = false;
        options.backend = ui::supports(Backend::GDIPlus) ? Backend::GDIPlus : Backend::Cairo;
        ui::Window window(options);

        window.on_paint([](ui::Canvas& canvas) {
            canvas.fill_rect({{0, 0}, {360, 144}}, {244, 247, 251});
            const ui::Rect card{{20, 20}, {320, 104}};
            canvas.fill_rounded_rect(card, 12, ui::colors::white);
            canvas.draw_rounded_rect(card, 12, {204, 216, 230});
            canvas.fill_circle({56, 72}, 16, {4, 141, 99, 40});
            canvas.fill_circle({56, 72}, 7, {4, 141, 99});
            canvas.font({"Sans", 18, true});
            canvas.draw_text({{88, 58}, {224, 40}}, "已连接", {24, 51, 76});
        });
        window.show();
        return app.run();
    }

``Canvas&`` 只在本次绘制回调内有效。把数据保存在应用中，数据变化时调用
``window.redraw()`` 请求重绘。矩形宽高必须为正，圆角半径为零时画直角，
超过短边的一半时自动限制，负值会报错。颜色使用不预乘的 RGBA，每个通道从 0 到 255，
省略 alpha 表示不透明。``translate`` 和 ``scale`` 作用于本帧后续绘制。
``draw_image(rect, path)`` 接受 UTF-8 本地路径。跨平台示例建议使用 PNG。

* Windows 的 ``Auto`` 当前选择 GDI。GDI 矢量色和文字要求完全不透明。
  需要抗锯齿或半透明填充时可选择 GDI+ 或 Direct2D。Direct2D 使用 DirectWrite 排版。
* Linux 的 ``Auto`` 选择 Cairo，文本由 Pango 排版。当前 Linux 后端仅加载 PNG 图片。
* ``ui::supports(backend)`` 表示编译时包含这个后端。实际初始化仍可能因设备或资源失败。
  通过 ``window.backend()`` 查询实际引擎，用 ``window.backend(value)`` 切换。
  显式选择平台未提供的后端会收到 ``unsupported``。
* 窗口画布位于原生子控件下方，适合绘制背景和图表。要定制一个按钮，请直接在它上面绘制。

给状态卡加一条趋势曲线
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

在上例的 ``on_paint`` 里，把以下代码放在最后一行 ``draw_text`` 之前。曲线比图表宽，
左右两端会被裁掉。运行后可以看到卡片右侧的蓝绿曲线，左侧的“已连接”仍然完整。

.. code-block:: cpp

    ui::Path trend;
    ui::move_to(trend, {166, 94});
    ui::cubic_to(trend, {206, 28}, {232, 116}, {268, 66});
    ui::cubic_to(trend, {294, 30}, {310, 84}, {340, 40});
    ui::line_to(trend, {340, 110});
    ui::line_to(trend, {166, 110});
    ui::close(trend);

    ui::LinearGradient tint{{180, 0}, {320, 0}, {35, 95, 203}, {28, 184, 155}};
    ui::save(canvas);
    ui::clip_rect(canvas, {{180, 40}, {140, 62}});
    ui::fill_path(canvas, trend, tint);
    ui::set_stroke_width(canvas, 2);
    ui::draw_path(canvas, trend, {24, 51, 76});
    ui::restore(canvas);

``move_to`` 放下起点。``cubic_to`` 的前两点控制弯曲方向，第三点是终点。
``close`` 连回起点。继续画另一段轮廓时重新调用 ``move_to``。填充会临时闭合开放轮廓，
按奇偶规则保留内孔。描边只连接明确画出的线段。路径可复制，也可留到下次重绘使用。

``save`` 记下线宽、字体、变换和裁剪区。连续裁剪取交集，后续平移不会挪动已有的裁剪边界。
``restore`` 逐层恢复状态，画过的像素会保留。多恢复一次会报告 ``invalid_argument``。
同一段代码也可以写成 ``canvas.save()``、``canvas.fill_path(trend, tint)`` 等成员调用。

渐变的两个端点必须不同，超出两端的颜色镜像重复。矩形也可直接用 ``fill_rect(canvas, rect, tint)``。
需要适配多个后端时，先用 ``ui::supports_gradient(window.backend())`` 判断。
普通 GDI 仍支持路径和裁剪，使用渐变会收到 ``unsupported``。不同引擎对透明度变化的插值
可能不同。需要淡出时，让两端使用相同的 RGB，只改变 alpha。

创建时直接画按钮（1.2 开发版）
----------------------------------------

第一次自绘可以先用 ``ButtonFace``。只要指定底色和标签，就有圆角、悬停、按下、
禁用和焦点状态。下面的示例再加一个渐变终点。点击处理和绘制彼此独立。

.. code-block:: cpp

    #include <NinaUI>
    namespace ui = NinaUI;

    int main() {
        ui::init();
        auto window = ui::create_window("设置", {320, 144});
        ui::set_backend(window, ui::drawing_backend());
        ui::ButtonFace face{{67, 108, 233}};
        face.gradient_end = ui::Color{41, 73, 195};
        auto save = ui::create_button(window, "保存", face);
        ui::set_position(save, {82, 48});
        ui::set_size(save, {156, 48});
        ui::on_click(save, [&] { ui::set_text(save, "已保存"); });
        ui::show(window);
        const auto result = ui::run();
        ui::shutdown();
        return result;
    }

``face.radius`` 默认为 8，设为 0 可用直角。``face.surface`` 取按钮周围的纯色背景，
``face.icon`` 可以放左侧图形。修改配置后用 ``ui::set_drawing(save, face)`` 重新应用。
窗口用 ``drawing_backend()`` 选择 Windows GDI+ 或 Linux Cairo，按钮单独选择画笔。
绘制圆角渐变和排版文字时，在画布上调用 ``fill_gradient`` 和 ``draw_text_center``。
可以直接运行 VS 的 ButtonFace 项目或 ``examples/tutorials/09_button_face.cpp``。

绘图回调只负责当前帧。把业务动作放在点击回调中，窗口恢复或焦点改变时就不会重复执行。

.. code-block:: cpp

    #include <NinaUI>
    namespace ui = NinaUI;

    int main() {
        ui::init();
        auto window = ui::create_window("直接绘图", {160, 32});
        auto button = ui::create_button(window, "启动", [](auto& g) {
            auto ink = ui::pressed(g) ? ui::Color{0, 65, 125} : ui::Color{0, 95, 184};
            if (!ui::enabled(g)) ink = {110, 110, 110};
            ui::fill_round_rect(g, 8, ink);
            ui::draw_text_center(g, ui::colors::white);
            if (ui::focused(g)) {
                ui::draw_rect(g.canvas(), {{3, 3}, {154, 26}}, ui::colors::white);
            }
        });
        ui::on_click(button, [&] { ui::set_text(button, "已启动"); });
        ui::show(window);
        const int code = ui::run();
        ui::shutdown();
        return code;
    }

``g.pressed()`` 与 ``ui::pressed(g)`` 等价。用 ``g.bounds()`` 读取本地范围，
``g.text()`` 获取标签，``g.canvas()`` 调用完整画布接口。这些引用只在本帧有效。
需要自定尺寸时，将第二个参数改为带文字和尺寸的 ``WidgetOptions``。
第三个参数也可直接传入 ``Drawing``，以初始尺寸（默认 160 × 32）为设计范围，
调整大小后等比居中并裁剪到客户区。透明区域仍可点击。请给图形按钮提供有意义的文字作为无障碍名称。

引入 ``<NinaModern>`` 并链接 Modern 后，还可以使用下面两种预设。

.. code-block:: cpp

    auto start = ui::create_button(window, "启动", ui::modern::primary);
    auto star = ui::create_button(window, "收藏", ui::hexagram(60));
    ui::set_position(star, {0, 40});

六芒星默认边长 60，使用静态图形。需要焦点提示、按压或禁用反馈时请在绘图回调中按状态绘制。
``modern::apply``、``modern::set_style(button, style)`` 和 ``button.on_paint(...)``
以后一次安装的绘制为准，替换时取消原动画请求。``modern::clear_style(button)`` 只清除局部规则，
``button.on_paint({})`` 恢复系统外观。两者都保留点击回调。

在已有按钮上切换绘图
----------------------------------------

只需安装一次点击事件。下面的函数可从不同事件中调用，传入同一个按钮或多个按钮，
都不会改变控件的位置、大小或文字。回调捕获的数据须在绘制时仍然有效。

.. code-block:: cpp

    void show_status(ui::Button& button, bool busy) {
        if (!busy) {
            ui::clear_drawing(button);
            return;
        }
        ui::set_drawing(button, [](ui::ButtonCanvas& g) {
            auto face = g.pressed() ? ui::Color{12, 68, 96} : ui::Color{18, 95, 134};
            g.fill_round_rect(6, face);
            g.draw_text_center(ui::colors::white);
        });
    }

也可以写成 ``button.set_drawing(face)`` 和 ``button.clear_drawing()``。
用 ``ui::set_drawing(button, drawing)`` 安装普通 ``Drawing`` 时，当前按钮大小就是设计尺寸。
希望同一图形在不同宽高的按钮中保持比例时，用核心库提供的 ``ButtonGraphic`` 指定尺寸。

.. code-block:: cpp

    ui::ButtonGraphic mark{{24, 24}, ui::Drawing([](ui::Canvas& canvas) {
        ui::set_stroke_width(canvas, 2);
        ui::draw_line(canvas, {3, 12}, {10, 19}, ui::colors::black);
        ui::draw_line(canvas, {10, 19}, {21, 5}, ui::colors::black);
    })};
    ui::WidgetOptions options;
    options.text = "确认";
    options.size = {96, 40};
    auto confirm = ui::create_button(window, options, mark);

这里按钮实际大小为 96 × 40，图形按 24 × 24 的设计范围等比缩放到 40 × 40 并居中。
只传文字和图形时，按钮初始大小取图形设计尺寸。设计宽高必须为正。
链接 Modern 后，同一份配置也可以传给 ``ui::create_button(window, options, ui::modern::primary)``。
对已有按钮调用 ``ui::modern::apply(button)`` 可重新启用主题和保留的局部规则。
绘制回调中切换外观后，旧回调的下一帧请求会被忽略。绘制抛出异常会取消该次绘制所属的动画，
异常仍由原有事件循环处理。

让绘图跟随可点击、可拖动的按钮
----------------------------------------

运行下面的完整程序。先单击按钮，再把它拖到别处。拖动松手时计数应保持不变，
在新位置单击或让按钮获得焦点后按空格，计数才会增加。

.. code-block:: cpp

    #include <NinaUI>
    #include <string>

    namespace ui = NinaUI;

    int main() {
        ui::Application app;
        ui::Window window("移动按钮", {420, 220});
        ui::Button count(window, "点击 0 次");
        count.position(32, 48).size(160, 48).draggable(true);
        count.on_paint([](ui::Canvas& canvas, const ui::ButtonPaint& state) {
            auto face = ui::Color{0, 95, 184};
            if (!state.enabled) {
                face = {100, 108, 120};
            } else if (state.pressed) {
                face = {0, 55, 110};
            } else if (state.hovered) {
                face = {0, 111, 199};
            }
            canvas.fill_rect(state.bounds, ui::colors::white);
            canvas.fill_rounded_rect(state.bounds, 8, face);
            if (state.focused) {
                canvas.stroke_width(3).draw_rounded_rect(state.bounds, 8, ui::colors::black);
            }
            canvas.font({"Sans", 16, true, ui::TextAlign::Center});
            canvas.draw_text(state.bounds, state.text, ui::colors::white);
        });
        window.show();
        unsigned clicks = 0;
        while (app.wait_event()) {
            if (count.clicked()) {
                count.text("点击 " + std::to_string(++clicks) + " 次");
            }
        }
    }

``position(32, 48)`` 只写一次，表示按钮在父窗口中的位置。按钮画布的原点始终为
``(0, 0)``，``state.bounds`` 来自这一帧原生按钮的实际绘制区域。绘图时直接使用它，
无需加上控件位置。圆角只改变外观，按钮保留完整的矩形点击区域。移动和调整尺寸后，
系统会更新这个区域。输入、焦点和点击仍由原生按钮处理。

* 按钮的默认画笔在 Windows 上为 GDI+，在 GTK 上为 Cairo。按钮和窗口可分别选用画笔。
  若要显式选择，可在检查支持后用 ``count.on_paint(draw, ui::GraphicsBackend::Direct2D)``，
  其中 ``draw`` 为上例中的绘制函数。``state.backend`` 给出实际引擎。
* 应用数据变化时调用 ``count.redraw()``。做动画时在绘制函数里按时间计算进度，
  只有尚未结束时才调用 ``canvas.request_frame()``。同一控件的重复请求会合并，
  实际帧间隔取决于系统负载。不要把画布或 ``state`` 的引用存到下一帧。
  ``canvas.frame_time()`` 返回本次绘制开始的 ``std::chrono::steady_clock`` 时间点。
  默认使用 16 毫秒计时器。选用 ``canvas.request_frame(ui::FrameClock::Display)`` 时，
  GTK 使用帧时钟，Win32 在 NinaUI 消息循环中按当前显示器标称刷新率唤醒，
  不保证垂直同步或实际呈现间隔。Modern 按钮可设置 ``theme.frame_clock``。
  ``canvas.cancel_frame()`` 撤回本次请求，``ui::cancel_frame(count)`` 取消待调度的帧，
  已提交的系统重绘仍可能执行。结束过渡时停止请求即可。
* 用 ``count.on_paint({})`` 恢复原生外观，已注册的点击事件仍然有效。
  若只需要现代按钮和过渡动画，可以直接使用下文的 Modern 组件。
* ``draggable(true)`` 当前支持 ``Button`` 和 ``Label`` 在父窗口内移动。
  用 ``position()`` 读取位置，用 ``draggable(false)`` 停止拖动。自动布局重新排版时会覆盖
  手动拖到的位置。接收文件用下面的窗口接口。

从文件管理器拖入文件
------------------------------

打开解决方案的 ``Drop`` 项目，把文件拖到窗口的空白处。示例会列出最近一次投放的路径，
可以检查中文、空格和多文件的顺序。“清空清单”仅清空显示内容。下面的精简程序把
这批文件中的第一条路径显示在标签上。

.. code-block:: cpp

    #include <NinaUI>

    namespace ui = NinaUI;

    int main() {
        ui::init();
        auto window = ui::create_window("接收文件", {540, 160});
        auto result = ui::create_label(window, "请拖入文件");
        ui::column(window, {result});
        ui::set_file_drop(window, true);
        ui::show(window);
        while (ui::wait_event()) {
            auto paths = ui::dropped_files(window);
            if (!paths.empty()) {
                ui::set_text(result, paths.front());
            }
        }
        ui::shutdown();
    }

每次投放对应一个事件，返回值是 ``std::vector<std::string>``。其他窗口的投放、
按钮点击等事件返回空列表。路径使用 UTF-8。保留返回值即可在下一次等待后继续使用。
NinaUI 只转交系统提供的路径，不会读取、执行或移动文件。应用打开文件前应自行检查用途和权限。
Windows 传回系统外壳提供的路径，可能包含网络共享。GTK 只接受整批可表示为 UTF-8 的
本地路径，遇到远程 URI 会拒绝整批。

使用 ``app.run()`` 时，可调用 ``window.on_drop_files(...)`` 注册回调。
参数为 ``const std::vector<std::string>&``，仅在回调期间有效。注册时自动开启接收。
``window.file_drop(false)`` 暂停新的投放并保留回调，``window.on_drop_files({})``
会解除回调并关闭接收。避免在回调和等待循环里对同一批文件重复处理。

文件对话框、剪贴板和计时器
-------------------------------

先创建 ``ui::Button browse(window, "选择文件");`` 和 ``ui::Label path(window);``，
加入窗口布局。若使用 ``app.run()``，可以在显示窗口前注册以下操作。

.. code-block:: cpp

    browse.on_click([&] {
        auto file = ui::open_file(window);
        if (!file.empty() && path.valid()) {
            path.text(file);
        }
    });

取消选择返回空字符串。GTK 选择的资源若不能表示为本地路径，会报告 ``unsupported``。
消息框 ``ui::message(window, title, text)`` 和文件对话框在等待期间可能处理其他事件，
因此返回后先检查需要继续访问的对象。``ui::set_clipboard(text)`` 会替换系统剪贴板，
``ui::get_clipboard()`` 读取文本，失败会报告错误。

``ui::start_timer(500, callback)`` 创建一个以毫秒计的重复计时器并返回标识。
计时器在 UI 线程执行，间隔应大于零。关闭单个窗口后其他窗口可能仍在运行，
请在被捕获的局部变量离开作用域前调用 ``ui::stop_timer(id)``。
计时器也可以在自己的回调中取消。

错误处理与调试
---------------------

常规操作失败时抛出 ``ui::UIError``，它派生自 ``std::system_error``。
用 ``error.code()`` 分类，用 ``error.what()`` 记录操作和错误信息。
原生回调中的异常会在事件循环返回 C++ 时重新抛出，请将异常处理放在循环外。
如果希望检查窗口创建是否成功，可以使用错误码重载。

.. code-block:: cpp

    #include <NinaUI>
    #include <iostream>
    #include <system_error>

    namespace ui = NinaUI;

    int main() {
        try {
            ui::Application app;
            std::error_code ec;
            auto window = ui::create_window("示例", ec);
            if (ec) {
                std::cerr << ec.message() << '\n';
                return 1;
            }
            window.show();
            return app.run();
        } catch (const ui::UIError& error) {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }

``create_window(title, ec)`` 和 ``create_window(options, ec)`` 成功时清空错误码，
遇到 ``UIError`` 时设置错误码并返回无效窗口。分配失败等其他异常仍可传播。
比较错误时使用 ``ec == ui::make_error_code(ui::Error::unsupported)``。

如果同一个程序还需在无图形环境下运行，可先调用 ``ui::init(ec)``。初始化成功才创建
窗口和控件，结束时调用 ``ui::shutdown()``。收到 ``ui::Error::backend_unavailable``
时可以继续执行命令行任务，其他错误仍需单独处理。详见 `跨平台入口示例 <../examples/portable/main.cpp>`_。

在已有完整 C++ 标准库和异常支持的工具链上，可用 ``-DNINA_API_ONLY=ON`` 测试编译、
链接和初始化失败分支。当前 Windows、Linux 以外的系统默认使用此模式。该模式没有
原生窗口或事件循环，Android 原生界面尚待实现。真实设备的编译和运行需要另外验证。

.. list-table:: 常见问题
   :header-rows: 1

   * - 现象
     - 检查方法
   * - 找不到头文件或链接失败
     - 检查目标是否链接 ``NinaUI::NinaUI``。核对库和应用的架构、运行库及 Debug 或 Release 配置。
   * - 只看到空窗口
     - 确认控件变量活到事件循环结束。多个控件默认放在同一位置，需使用布局或分别设置位置。
   * - ``invalid_object`` 或 ``destroyed``
     - 检查变量是否已移走、父窗口是否已关闭，以及调用对话框后对象是否仍然有效。
   * - ``wrong_thread`` 或 ``already_running``
     - 检查是否在工作线程操作界面或在事件回调里再次调用 ``run()``。
   * - ``invalid_argument`` 或 ``unsupported``
     - 检查尺寸、索引、文本编码、当前控件支持的属性和绘图后端。
   * - GTK 初始化失败
     - 确认当前终端能连接图形桌面。仅在无桌面的终端编译成功无法验证窗口交互。

使用已安装的库
---------------------

在 NinaUI 源码根目录执行对应平台的命令。这里将 C++17 Release 安装到源码下的
``build/stage``，无需修改系统目录。

.. code-block:: powershell

    cmake --preset windows-cpp17-release
    cmake --build --preset windows-cpp17-release
    cmake --install build/windows-cpp17-release --config Release --prefix build/stage

.. code-block:: sh

    cmake --preset ubuntu-cpp17-release
    cmake --build --preset ubuntu-cpp17-release
    cmake --install build/ubuntu-cpp17-release --prefix build/stage

在应用的 ``CMakeLists.txt`` 中用 ``find_package(NinaUI CONFIG REQUIRED)``
替换 ``add_subdirectory(NinaUI)``，保留原有链接目标。使用新构建目录，
将 ``CMAKE_PREFIX_PATH`` 指向安装前缀。例如在本指南的应用目录执行以下命令。

.. code-block:: powershell

    cmake -S . -B build-installed -A x64 "-DCMAKE_PREFIX_PATH=$PWD/NinaUI/build/stage"
    cmake --build build-installed --config Release

.. code-block:: sh

    cmake -S . -B build-installed -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/NinaUI/build/stage"
    cmake --build build-installed --parallel

静态后端会链接进应用。部署时无需单独分发 NinaUI 动态库。Windows 默认动态运行库配置需要匹配的
MSVC 运行库，Linux 目标机器需能加载系统 GTK、Cairo 和 Pango 等共享库。

给现有按钮应用 Modern 外观
----------------------------------

Windows 原生构建默认请求 Common Controls v6 主题。需要由宿主自行管理清单时，
在配置 NinaUI 时使用 ``-DNINA_WINDOWS_VISUAL_STYLES=OFF``。可选的 Modern 组件
通过上面的按钮绘制接口提供圆角、强调色和状态过渡，在两个桌面后端都能使用。
给按钮调用 ``apply`` 只改变该按钮。给窗口调用 ``apply`` 可让输入框与下拉框跟随主题。
窗口标题栏继续由系统绘制。

CMake 默认关闭 Modern，原生 VS 方案包含独立的 Modern 项目。在 NinaUI 源码根目录重新配置、构建并安装到单独的前缀。
Windows 使用以下 PowerShell 命令。

.. code-block:: powershell

    cmake --preset windows-cpp17-release -DNINA_BUILD_MODERN=ON -DNINA_BUILD_EXAMPLES=ON
    cmake --build --preset windows-cpp17-release
    cmake --install build/windows-cpp17-release --config Release --prefix build/stage-modern
    .\build\windows-cpp17-release\Release\modern_demo.exe

Ubuntu 使用以下命令。

.. code-block:: sh

    cmake --preset ubuntu-cpp17-release -DNINA_BUILD_MODERN=ON -DNINA_BUILD_EXAMPLES=ON
    cmake --build --preset ubuntu-cpp17-release
    cmake --install build/ubuntu-cpp17-release --prefix build/stage-modern
    ./build/ubuntu-cpp17-release/modern_demo

在问候应用的 ``CMakeLists.txt`` 中保留开头的项目和语言标准设置，后面的三行改为以下内容。
按上一节的方式在新目录配置应用，记得将 ``CMAKE_PREFIX_PATH`` 指向 ``build/stage-modern``
的绝对路径。若 CMake 提示缺少 Modern 组件，检查是否选中了只安装核心库的旧前缀。

.. code-block:: cmake

    find_package(NinaUI CONFIG REQUIRED COMPONENTS Modern)
    add_executable(greeting main.cpp)
    target_link_libraries(greeting PRIVATE NinaUI::Modern)

直接使用源码时，保留 ``add_subdirectory(NinaUI)``，配置应用时传入
``-DNINA_BUILD_MODERN=ON``，同样链接 ``NinaUI::Modern``。此目标会传递核心依赖。

将问候程序的头文件换成 ``#include <NinaModern>``，在显示窗口之前加一行
``ui::modern::apply(greet);``。要调整配色、圆角或关闭过渡动画，用下面的代码替换这一行。

.. code-block:: cpp

    ui::modern::Theme theme;
    theme.accent = {0, 108, 88};
    theme.radius = 8;
    theme.motion = false;
    ui::modern::apply(greet, ui::modern::Style::Accent, theme);

``Style::Standard`` 适合次要命令。按钮四角使用 ``theme.surface`` 填充，建议设为周围的
纯色背景。``apply`` 保存主题副本，再次调用会替换之前的画笔。完整示例在开启 Modern 后
安装到 ``share/NinaUI/examples/modern/main.cpp``。

日常开发接口速查
~~~~~~~~~~~~~~~~~~~~

.. list-table:: 自由函数与成员接口的对应关系
   :header-rows: 1

   * - 操作
     - 自由函数
     - 成员式
   * - 读写控件文字
     - ``get_text`` / ``set_text``
     - ``text()`` / ``text(value)``
   * - 是否选中
     - ``get_checked`` / ``set_checked``
     - ``checked()`` / ``checked(bool)``
   * - 读写索引或数值
     - ``get_value`` / ``set_value``
     - ``value()`` / ``value(int)``
   * - 显示或隐藏
     - ``show`` / ``hide``
     - ``show()`` / ``hide()``
   * - 启用或禁用
     - ``get_enabled`` / ``set_enabled``
     - ``enabled()`` / ``enabled(bool)``
   * - 位置、大小
     - ``get_position`` / ``set_position``、``get_size`` / ``set_size``
     - ``position()`` / ``position(Point)``、``size()`` / ``size(Size)``
   * - 窗口标题、透明度
     - ``set_title`` / ``set_opacity``
     - ``title(text)`` / ``opacity(double)``
   * - 注册或解除回调
     - ``on_click(widget, fn)`` / ``on_click(widget, {})``
     - ``on_click(fn)`` / ``on_click({})``
   * - 生命周期
     - ``valid`` / ``destroy``
     - ``valid()`` / ``destroy()``

透明度范围为 0 到 1。位置操作针对控件，窗口尺寸为客户区尺寸。
普通控件文字、背景与字体主要由系统主题决定。需要自定义按钮外观时用按钮绘制回调或 Modern。
``dark_theme()`` 可查询主题偏好。程序设置控件文字、数值或选中状态后，应显式刷新相关业务状态。

需要接入平台独有能力时，可在独立的适配源文件包含 ``<nina/native.h>``。
``ui::native::handle(window)`` 或 ``ui::native::handle(widget)`` 返回借用的 ``void*``，
按平台转换为 Win32 或 GTK 原生类型。只能在 UI 线程且对象有效时使用，释放由 NinaUI 负责。
1.0 的公共控件集合、窗口、布局、菜单、绘图和系统服务可从公开头文件查阅；
例如 ``include/nina/widgets/controls.h`` 包含所有控件及其自由函数。
开发分支新增的树形控件、表格、标签页和扩展输入见下文。系统托盘、任意原生消息拦截等功能
仍须由平台适配实现。平台验证情况见
`覆盖矩阵 <coverage.zh-CN.rst>`_。

从示例继续学习
----------------------

在 NinaUI 源码根目录构建上面的 Release 预设后，Visual Studio 生成器将程序放在
``build/windows-cpp17-release/Release``，Ubuntu 默认放在 ``build/ubuntu-cpp17-release``。
例如在 PowerShell 执行 ``.\build\windows-cpp17-release\Release\native_controls.exe``，
或在 Ubuntu 执行 ``./build/ubuntu-cpp17-release/native_controls``。

* `八个分步教程 <../examples/tutorials/>`_ 从窗口和按钮开始，依次介绍属性、事件、
  配置、绘图、后端选择和自绘评分。构建目标从 ``tutorial_01_window`` 到 ``tutorial_08_custom``。
* `三个计数器 <../examples/styles/>`_ 用对象、自由函数和配置三种方式实现相同操作。
  运行 ``style_object``、``style_procedural`` 或 ``style_configured``，试试加一和重置。
* `阅读记录 <../examples/native_controls/main.cpp>`_ 对应 ``native_controls``。
  点击预览后拖动滑块，进度条、百分比和已打开的预览会一起更新。
* `随手记 <../examples/layout/main.cpp>`_ 对应 ``layout_demo``。改变窗口大小，观察标题行、
  多行编辑区和底部按钮。复制会写入系统剪贴板，清空正文前请先保留需要的文字。
* `便笺菜单 <../examples/menu/main.cpp>`_ 对应 ``menu_demo``。插入模板、编辑文本并清空，观察菜单状态。
* `拖动和复位 <../examples/drag/main.cpp>`_ 对应 ``drag_demo``。把按钮移到新位置，再点击标签复位。
* `文件清单 <../examples/drop/main.cpp>`_ 对应 ``drop_demo``。将多个文件拖入窗口，检查路径与顺序。
* `后端对比 <../examples/backend_comparison/main.cpp>`_ 对应 ``backend_comparison``。
  切换可用引擎，观察文字、透明叠加及裁剪过的曲线。普通 GDI 示例会主动选用纯色。
* 源码包中的 ``tests/consumer/CMakeLists.txt`` 演示如何通过安装后的 CMake 包链接静态库。

只做静默验证时，在下面命令末尾添加 ``-L quiet``，不会显示窗口或模拟键盘输入。
在桌面会话执行 ``ctest --preset windows-cpp17-release`` 或
``ctest --preset ubuntu-cpp17-release`` 运行测试。将预设名中的 ``17`` 换为 ``20``
可使用 C++20，将 ``release`` 换为 ``debug`` 可调试。配置、构建和测试时使用同一预设。
图形测试会短暂打开窗口。验证输入法、跨屏缩放和键盘焦点时，还应在目标桌面上手动操作示例。

绘图组合与工作台控件
--------------------------------

本节介绍 1.1.0 新增的接口。升级时须同时重建静态库和应用。示例 ``Workbench``（CMake 目标 ``workbench_demo``）把配置、树、表格、
编辑区和文件索引组合在同一窗口；示例数据仅保存在本次会话中。

复杂绘图可拆成普通函数，再用 ``Drawing`` 保存组合逻辑。``draw`` 使用本次画布的
实际后端；``with_state`` 在正常返回和异常退出时恢复变换、裁剪、字体和线宽。
构造 Drawing 不创建 GDI+ 对象，应用无需手动启动 GDI+ 或管理画笔。
引用捕获的数据必须活到最后一次绘制；需要跨帧复用时优先按值捕获。

.. code-block:: cpp

    const ui::Drawing badge([](ui::Canvas& canvas) {
        ui::fill_rounded_rect(canvas, {{0, 0}, {120, 36}}, 8, ui::Color{0, 95, 184});
        ui::draw_text(canvas, {{8, 4}, {104, 28}}, "Ready", ui::colors::white);
    });
    ui::on_paint(window, [badge](ui::Canvas& canvas) {
        ui::with_state(canvas, [&](ui::Canvas& local) {
            ui::translate(local, 24, 24);
            ui::draw(local, badge);
        });
    });

``create_panel(window, bounds)`` 创建无滚动条的原生子容器。通过 ``get_content(panel)``
为子控件提供父窗口，坐标和裁剪均独立。``create_splitter`` 创建左右或上下两个分区，
``get_first(splitter)`` 和 ``get_second(splitter)`` 返回对应父窗口，``position`` 调整分隔位置。
分栏支持鼠标拖动与方向键；分区中的内容仍使用现有布局系统。

``create_tab_view`` 创建原生标签，``set_page(tabs, index, get_content(panel))`` 绑定业务页面。
页面须为标签所属父窗口的子视口；页面对象由调用者持有，位置和尺寸也由调用者安排。
选择、删除或解除绑定会同步页面显隐。程序设置选择不产生 ``on_change``。

``create_table_view`` 接收 ``TableColumn`` 和 ``TableRows``；每行单元格数须匹配列数。
``create_tree_view`` 接收 ``TreeItem{text, parent}``，根的 parent 为 -1，子节点引用较早
节点的索引。两种控件都用 ``get_selection``、``set_selection`` 和 ``on_change``。
GTK 首版表格和树使用仍可用但已弃用的 TreeView API，迁移 ColumnView/TreeListModel 留待后续。

扩展控件与原生服务如下：

* ``Switch`` 使用 ``get_checked/set_checked``；Windows 为原生二态按钮，GTK 为 GtkSwitch。
* ``NumberBox`` 是带步进按钮的整数输入。范围来自 WidgetOptions；Windows 读取未完成
  输入会报告参数错误，GTK 返回最近已提交值。
* ``set_tooltip(widget, text)`` 设置悬停提示，空字符串清除提示。
* ``ContextMenu`` 绑定窗口或控件的右键操作；``add_item`` 的回调在选择命令后执行。
* ``Toolbar`` 从 WidgetOptions.items 创建命令，``on_item_click(toolbar, callback)`` 接收零基命令索引。
  ``StatusBar`` 用 ``set_text`` 更新状态。布局位置由应用安排。
* ``RichText`` 保留原生编辑、选择与撤销，通过 ``apply_style`` 和 ``TextSpan`` 为 UTF-8
  字节范围设置文字色、粗体、斜体和下划线；范围端点必须在字符边界。
* ``VirtualList`` 只为可见行创建绘图或视图对象，字符串数据仍保存在内存。
* ``DatePicker`` 使用 YYYYMMDD 整数。Windows 是下拉日历，GTK 是内嵌日历。
* ``choose_color`` 打开系统 RGB 颜色对话框，取消返回空值，透明度保留初始值。

Native 和 Modern 共用同一套原生资源、事件和输入行为。只有需要现代外观时才链接
``NinaUI::Modern`` 并包含 ``<NinaModern>``。``ThemeOptions`` 保存可复用的明暗配色，
``set_theme`` 切换 Light、Dark 或 System；可配置主题色、字体、圆角、边框、阴影及动画。
``modern::apply(window)`` 注册窗口，``modern::apply(button)`` 为按钮应用全局主题。
System 模式需要应用定期调用 ``refresh_system_theme``；Modern 示例使用 500 毫秒 UI 定时器。
窗口的自定义绘制回调可读取 ``modern::theme()`` 填充背景。

按钮保留悬停、按下、禁用和焦点状态。Windows 保留原生输入、选区和下拉行为，
并绘制圆角边框。GTK 只给注册窗口内的输入控件设置样式。滚动条沿用系统外观。

让滑块控制进度动画
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

在已有的窗口中加入以下代码。滑块连续变化时，进度从当前位置转向新目标。
示例里的 ``slider`` 和 ``bar`` 要一直保留到 ``ui::run()`` 返回。

.. code-block:: cpp

    auto slider = ui::create_slider(window);
    auto bar = ui::create_progress_bar(window);
    ui::modern::apply(slider).position(24, 24).size(240, 32);
    ui::modern::apply(bar).position(28, 72).size(232, 12);
    ui::on_change(slider, [&] {
        ui::modern::animate(bar, slider.value());
    });

进度默认用 220 毫秒缓出。第三个参数可传 ``std::chrono::milliseconds{150}``，
第四个参数可选 ``ui::modern::Easing`` 的 ``Linear``、``EaseOut`` 或 ``Smooth``。
``ui::modern::stop_animation(bar)`` 保留当前值。传入零时长可以立即到达目标。
目标值要在进度条的范围内。动画关闭时也会直接到达目标。

开关、复选框、单选按钮、滑块、进度条都可以单独调用 ``ui::modern::apply``，
调用 ``ui::modern::clear_style`` 可恢复这五类控件的原生外观。
完整示例见 VS 的 ModernControls 项目或 ``examples/modern/controls.cpp``。

自绘按钮也可以让数值跟随状态过渡。例如在按钮绘制回调外保存一个
``ui::modern::Motion radius{8.0f};``，在回调内调用
``ui::modern::animate(radius, canvas, hovered ? 14.0f : 8.0f)``，
用返回的数值绘制圆角。每个属性单独保存一份 Motion，默认过渡 160 毫秒。
只要目标还没到达，它就会请求下一帧。

样式与语法的混合设计
----------------------------------------

NinaUI 以自由函数提供日常操作，以轻量资源对象封装原生所有权、移动语义和析构。
控件构造、对象成员及自由函数共享同一注册表与平台实现。应用可以直接写
``create_button``、``set_text``、``on_click``，也可自然使用对象成员；无需另建管理器或 Builder。
配置和样式是普通 C++ 值，可以复制、保存并在不同窗口复用。原生句柄留在适配层。

Modern 参考 CSS 的主题变量、继承、局部覆盖和状态样式思想，以结构化 C++ 配置表达规则。
``ThemeOptions`` 是全局主题；``ButtonStyle`` 保存按钮规则，``StyleProperties`` 通过可选成员
表达局部覆盖，未设置的属性继续使用继承值。容器规则沿父链从远到近合并，最后覆盖按钮
自身规则；各层先分别合并状态，再按 normal、hovered、focused、pressed、disabled 的顺序
解析当前样式。``get_style`` 只返回目标本地的显式规则副本；``clear_style`` 清除本地规则，
恢复继承。容器规则作用于已应用 Modern 外观的后代按钮，后创建按钮应用 Modern 时自动继承。

.. code-block:: cpp

    namespace modern = NinaUI::modern;
    modern::ButtonStyle defaults;
    defaults.normal.radius = 8;
    defaults.normal.font = ui::FontOptions{"Sans", 15};
    modern::set_style(window, defaults);

    auto save = ui::create_button(window, "Save");
    modern::ButtonStyle local;
    local.hovered.background = ui::Color{0, 110, 210};
    modern::set_style(save, local);
    ui::on_click(save, [&] { modern::clear_style(save); });

``set_style(button, rule)`` 会直接启用按钮的 Modern 绘制。普通配置语句适用于 C++17，
C++20 还可使用指定成员初始化。现阶段这些规则用于按钮；原生输入配色仍由全局主题管理。
按钮背景有平滑过渡，字体、圆角和边框在状态变化时即时更新。采用显式固定 Theme 的按钮
保持独立配色。样式配置本身不持有窗口或控件所有权，控件销毁后弱记录自动失效。