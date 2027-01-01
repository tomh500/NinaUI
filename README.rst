NinaUI
======

`中文使用指南 <docs/guide.zh-CN.rst>`_ · `Examples <examples/>`_ · `Coverage <docs/coverage.zh-CN.rst>`_ · `MIT <LICENSE>`_

C++17 / C++20 native desktop UI for Windows and Linux
-----------------------------------------------------

NinaUI lets a desktop application use native controls without including
Windows or GTK headers. Strings are UTF-8. Layout uses logical pixels.
NinaUI 1.1.0 targets MSVC x64 and Linux with GTK 4.10+. Licensed under MIT.
See the `release notes <CHANGELOG.rst>`_ and `Chinese PDF guide <output/pdf/NinaUI-Guide-zh-CN.pdf>`_.

Within ``1.X.Y``, X marks a major development iteration. Y covers fixes and
incremental improvements within that iteration.

Get the `latest stable release <https://github.com/tomh500/NinaUI/releases/latest>`_.
Download the MSVC x64 SDK for existing Visual Studio projects, the source
archive for ``NinaUI.sln`` and all examples, or the Ubuntu 26.04 x64 archive
for the GTK build. Use matching headers and libraries from one release.
The 1.2 development SDK uses versioned initialization and Modern symbols to
catch incompatible header/library combinations at link time. Rebuild the
application and all NinaUI-dependent static libraries together.

String conversion and legacy SDK selection
------------------------------------------

Text uses UTF-8. Use ``to_utf8`` for UTF-16, native wide strings, and
C++20 u8 literals, ``to_utf16`` for UTF-16 output, and ``is_valid_utf8``
for validation. Use ``local_to_utf8`` only when input is known to be in the
Windows ANSI code page or Linux locale encoding. UI strings reject embedded
NUL bytes and malformed Unicode.

CMake source consumers can opt into a complete old SDK via
``NINA_LEGACY=ON``, ``NINA_LEGACY_VERSION=1.0.3`` (set the exact installed
version), and ``NINA_LEGACY_SDK_DIR`` pointing to the matching directory
containing ``NinaUIConfig.cmake``. Set these before ``add_subdirectory``.
The standard targets refer to that SDK. Rebuild in a fresh build directory
when switching ABI. With Visual Studio global vcpkg integration, disable it
for the consuming target via ``VS_GLOBAL_VcpkgEnabled`` (or explicitly
isolate its header and library paths). Other native VS consumers can select
the matching legacy SDK through their include and library directories.


Open NinaUI.sln in Visual Studio
--------------------------------

Use the C++ desktop workload, MSVC x64 and a Windows SDK. Open
``NinaUI.sln`` in the source tree. Select ``Debug | x64`` and press
Ctrl+Shift+B. Set ``Greeting`` as the startup project and press F5.
The native projects choose the installed MSVC toolset and enable
``/utf-8``. This workflow does not need CMake or vcpkg.

* ``Greeting`` and ``Procedural`` use free functions throughout.
  ``Object`` and ``Configured`` implement the same counter as ``Procedural``.
* ``Layout``, ``ModernDemo``, ``Controls``, ``Drawing``, ``Menus``, ``Drop`` and ``Drag`` are runnable
  desktop examples. ``NinaUI`` and ``NinaModern`` build static libraries.
* ``ScrollView`` shows a fixed sidebar and footer, a scrolling canvas
  with native inputs, and in-place language changes. Build it with the matching library sources.
* ``Workbench`` combines native tabs, tree and table views, split panes,
  settings inputs, rich text and a virtual list. Data stays in the session.
* Outputs live under ``build/vs/<toolset>/x64/stdcpp20/`` in
  ``include``, ``bin/<configuration>`` and ``lib/<configuration>``. Use
  ``/p:NinaLanguageStandard=stdcpp17`` with MSBuild to build all projects as C++17.

For an existing VS application, build the library first. Add the checkout's
``include`` and the matching library folder to VC++ Directories. With a
prebuilt x64 SDK use its ``include`` and
``lib/x64/<toolset>/<standard>/<configuration>`` directories.
For example, choose ``lib/x64/v143/stdcpp20/Release`` for MSVC v143,
C++20 and the release DLL runtime. Save your sources
as UTF-8 and use ``/utf-8`` for text literals. MSVC automatically links
``NinaUI.lib`` when you include ``<NinaUI>``. Define ``NINA_NO_AUTOLINK``
before the first include to list the library yourself. The optional
``<NinaModern>`` also selects ``NinaModern.lib``. When using source directories,
add ``addons/modern/include`` for this extension.

Alternatively import ``NinaUI.props`` or ``NinaModern.props`` from the SDK or checkout
in Property Manager. Each sheet supplies the include paths, UTF-8 options
and matching library paths. Select the same runtime and configuration in
your project as in the library. The sheets default to C++20. For C++17,
set ``NinaLanguageStandard`` to ``stdcpp17`` before the import.
For a Release project using ``/MT``, also set ``NinaLibraryConfiguration``
to ``ReleaseMT`` before the import.

* ``Debug`` uses ``/MDd`` for local debugging.
* ``Release`` uses ``/MD`` and requires a compatible MSVC runtime.
* ``ReleaseMT`` uses ``/MT`` to include the runtime in the executable.

Both release modes link the native translation code into the executable.
End users need no NinaUI DLL, static library or headers. Windows provides
the native controls and graphics libraries. Your own assets and third-party
dependencies may have separate deployment requirements.

Create a greeting app
---------------------

Save this as ``main.cpp`` in a new directory. Enter a name, click the
button and read the result. Closing the window ends the loop.

.. code-block:: cpp

    #include <NinaUI>

    namespace ui = NinaUI;

    int main() {
        ui::init();
        auto window = ui::create_window("Hello", {360, 180});
        auto name = ui::create_text_box(window, "Nina");
        auto greet = ui::create_button(window, "Say hello");
        auto result = ui::create_label(window, "Enter a name");
        ui::column(window, {name, greet, result});
        ui::show(window);

        while (ui::wait_event()) {
            if (ui::clicked(greet)) {
                ui::set_text(result, "Hello, " + ui::get_text(name) + "!");
            }
        }
        ui::shutdown();
    }

Resize the greeting app
~~~~~~~~~~~~~~~~~~~~~~~~

Replace the call to ``column`` with this block to put the name and button
on the same line. The button stays 112 logical pixels wide. The text box
uses the rest of that row and the greeting appears below it.

.. code-block:: cpp

    ui::column(window, {
        ui::row({name, ui::fixed(greet, 112)}),
        result
    });

Use ``ui::grid(window, 2, {a, b, c, d})`` for two equal columns.
In a column, ``ui::stretch(editor, 1, 80)`` gives the editor at least
80 logical pixels of height and a share of the remaining height.
Hiding a control reserves its slot. Destroying it closes the gap.
Call ``ui::clear_layout(window)`` to resume manual positioning.
For a long form, create the window with ``ui::WindowOptions form{"Hello", {360, 180}};``,
set ``form.scrollable = true;`` and call ``auto window = ui::create_window(form);``.
The layout can then scroll vertically as the window shrinks. Fields scroll
into view on focus. Use ``ui::scroll_into_view(name)`` to reveal a field
without moving focus. See ``examples/layout/main.cpp``.

Using CMake
~~~~~~~~~~~

Place a checkout of NinaUI in the ``NinaUI`` subdirectory. Save this next
to ``main.cpp`` as ``CMakeLists.txt``.

.. code-block:: cmake

    cmake_minimum_required(VERSION 3.21)
    project(Greeting LANGUAGES CXX)
    add_subdirectory(NinaUI)
    add_executable(greeting main.cpp)
    target_link_libraries(greeting PRIVATE NinaUI::NinaUI)

If NinaUI is already installed, replace ``add_subdirectory(NinaUI)`` with
``find_package(NinaUI CONFIG REQUIRED)``. Set ``CMAKE_PREFIX_PATH`` to
the installation prefix when configuring the app. The imported target
handles the static library and platform link dependencies.

Windows
~~~~~~~

Use MSVC targeting x64 with the Windows SDK. Open the application directory
in Visual Studio or use PowerShell. CMake chooses the installed generator.
The Visual Studio 2026 generator requires CMake 4.2 or later.

.. code-block:: powershell

    cmake -S . -B build -A x64
    cmake --build build --config Release
    .\build\Release\greeting.exe

To select a particular Visual Studio installation, use a fresh build
directory and add ``-G "Visual Studio 17 2022"`` or
``-G "Visual Studio 18 2026"`` at configuration time. For Ninja, use an
x64 MSVC developer shell, omit ``-A x64`` and pass ``-DCMAKE_BUILD_TYPE=Release``.

The default CMake Windows build links NinaUI statically and uses the MSVC
runtime. Deploy the matching runtime with your app when needed. Do not
ship a separate NinaUI DLL. Match the application's Debug or Release
configuration and runtime to the library.
The default build requests Common Controls v6 in the executable manifest.
An embedding host that supplies its own manifest can configure the library
with ``-DNINA_WINDOWS_VISUAL_STYLES=OFF``.

Ubuntu
~~~~~~

Build in a graphical session with the GTK 4 development files installed.

.. code-block:: sh

    sudo apt install build-essential cmake pkg-config libgtk-4-dev
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ./build/greeting

Linux uses the system GTK 4, Cairo and Pango runtime libraries. WSLg
testing does not establish full GNOME desktop compatibility.

Learn the API
-------------

* ``examples/hello_world`` creates one native window.
* ``examples/greeting`` shows the callback-free interaction loop in Chinese.
* ``examples/layout`` combines nested rows, a grid and a multiline editor.
* ``examples/drop`` lists UTF-8 file paths dropped on a window.
* ``examples/tutorials`` covers properties, callbacks, configuration, painting,
  backend selection and a custom rating control in eight short programs.
* ``examples/native_controls`` combines text, selections and a progress bar.
* ``examples/backend_comparison`` demonstrates the available renderers.
* ``examples/menu`` and ``examples/drag`` show menus and moving native controls.
* ``examples/styles`` implements the same counter with three API styles.
* ``examples/portable`` handles initialization failure without platform macros.

Keep one UI session per process. Create, use and destroy UI objects on
the UI thread. Keep named objects alive for as long as you need them.
A window owns the native lifetime of its children. Moving a wrapper
transfers its right to destroy the resource. Closing its parent makes
``valid()`` false. Destroying a wrapper also destroys the corresponding
native object. Never retain the canvas passed to a paint callback.

Choose one way to own a session. Pair ``ui::init()`` with ``ui::wait_event()``
and ``ui::shutdown()``. With ``ui::Application app``, call ``app.wait_event()``
instead. Both forms can operate on the same controls through free functions
or member functions. ``ui::set_text(button, value)`` and ``button.text(value)``
update the same button.

For callbacks use ``ui::run()`` or ``app.run()`` to match the session.
Register ``button.on_click(...)`` and use ``button.on_click({})``
to disconnect it. With ``wait_event()``, check ``clicked()`` or ``changed()``
after each successful wait. Programmatic property updates do not trigger
edit notifications. UI errors throw ``ui::UIError``. For recoverable creation
errors use ``auto window = ui::create_window("Title", ec)`` with a
``std::error_code ec``, and check ``ec`` before using the window.

Windows selects GDI by default. Choose GDI+ or Direct2D for translucent
vector shapes. Linux uses Cairo with Pango. Unsupported explicit backend
choices fail. GTK uses an empty first row for an unselected drop-down,
which maps to index -1. Absolute controls can be constrained by native
theme sizes. The optional ``<nina/native.h>`` extension only borrows handles.

The Drawing project also plots a clipped curve. Use ``ui::Path`` to keep the
geometry across frames. Within a paint callback, call ``ui::save(canvas)``,
intersect the current clip with ``ui::clip_rect(canvas, bounds)``, then use
``ui::fill_path`` and ``ui::draw_path``. Call ``ui::restore(canvas)`` before
drawing the labels. Check ``ui::supports_gradient(window.backend())`` before
using a two-color ``ui::LinearGradient``. GDI accepts solid fills and reports
``unsupported`` for gradients. The Chinese guide includes a complete example.

Menus, drawing and animation
-----------------------------

The window owns its menu. Keep the command returned by ``add_item`` and
check ``ui::clicked(save)`` in the same loop as ``ui::clicked(button)``.
The button draws in local coordinates. Move or resize it once and the
system updates its hit area and drawing surface together.

.. code-block:: cpp

    auto file = ui::add_menu(window, "File");
    auto save = ui::add_item(file, "Save");
    auto button = ui::create_button(window, "Save");
    ui::set_position(button, {24, 24});
    ui::set_size(button, {140, 42});
    ui::set_draggable(button, true);
    ui::on_paint(button, [](ui::Canvas& canvas, const ui::ButtonPaint& state) {
        const ui::Color ink = state.pressed ? ui::Color{0, 65, 125} : ui::Color{0, 95, 184};
        ui::fill_rounded_rect(canvas, state.bounds, 6, ink);
        ui::set_font(canvas, {"Sans", 14, false, ui::TextAlign::Center});
        ui::draw_text(canvas, state.bounds, state.text, ui::colors::white);
    });

For custom animation, call ``ui::request_frame(canvas)`` while a transition
is in progress. Repeated requests in one paint callback are merged.
Pass ``ui::on_paint(button, {})`` to restore the native appearance. Dragging
currently supports buttons and labels inside a window.

To receive files, call ``ui::set_file_drop(window, true)`` before showing
the window. Inside the event loop, ``auto paths = ui::dropped_files(window);``
returns one batch of UTF-8 paths or an empty vector for other events.
With callbacks, register ``window.on_drop_files(...)`` to enable delivery.
NinaUI leaves the files untouched. GTK rejects a batch containing a remote
URI or a path that cannot be represented as UTF-8.

The optional Modern component styles the same native buttons. It uses
GDI+ by default on Windows and Cairo on Linux. Configure NinaUI with
``-DNINA_BUILD_MODERN=ON`` and build ``modern_demo`` to try it. For an
installed package, use the following in your own project.

.. code-block:: cmake

    find_package(NinaUI CONFIG REQUIRED COMPONENTS Modern)
    target_link_libraries(my_app PRIVATE NinaUI::Modern)

Include ``<NinaModern>`` and call ``ui::modern::apply(button)`` to enable
hover and press transitions, disabled styling and keyboard focus feedback.
For a secondary button, use ``ui::modern::apply(button, ui::modern::Style::Standard)``.

One source tree, different systems
-----------------------------------

Use ``window.on_key([](ui::Key key) { /* ... */ })`` for common commands
such as ``ui::Key::Escape``. Focused controls may consume keys first.
Read committed text from ``TextBox``. The raw values from ``on_key_down``
are platform specific.

On systems without a native provider, the default CMake build selects
``NINA_API_ONLY``. You can also enable it on a desktop to compile and link
the same app without UI dependencies. This requires a hosted C++17
implementation with exceptions and thread-local storage. No windows are
created. Use ``std::error_code ec;`` and ``ui::init(ec)`` to handle
``ui::Error::backend_unavailable``. A GTK session without a display can
also return this error. See `the portable example <examples/portable/main.cpp>`_.
Android has no native provider yet. Android NDK builds and devices remain untested.

Build the library and its tests
-------------------------------

Run these commands inside the NinaUI checkout. Use ``ubuntu-cpp20-debug``
on Linux. Replace ``20`` with ``17`` or ``debug`` with ``release`` for the
other configurations. UI tests need a desktop and open short-lived windows.

.. code-block:: sh

    cmake --preset windows-cpp20-debug
    cmake --build --preset windows-cpp20-debug
    ctest --preset windows-cpp20-debug -L quiet

The ``quiet`` label selects checks that do not display windows or simulate
keyboard input. Omit ``-L quiet`` for the full interactive suite.

To install a Release build, configure and build the Release preset first,
then run ``cmake --install build/windows-cpp20-release --config Release --prefix <prefix>``.
The standalone consumer in ``tests/consumer`` is an example of downstream use.

Local vcpkg overlay
-------------------

The development checkout contains a local port. From its root, with vcpkg
on PATH, use a fresh installation directory after changing the source.
The editable build uses the current checkout. Omit ``[modern]`` for the core.

.. code-block:: powershell

    vcpkg install 'ninaui[modern]:x64-windows' --classic --editable --overlay-ports=ports --x-install-root=build/my-installed
    cmake -S tests/consumer -B build/my-consumer -A x64 -DUSE_MODERN=ON `
        "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
        "-DVCPKG_INSTALLED_DIR=$PWD/build/my-installed"
    cmake --build build/my-consumer --config Release
    .\build\my-consumer\Release\consumer.exe

Set ``VCPKG_ROOT`` to your vcpkg checkout. These commands use the local overlay independently of official registry availability.

Nightly builds
--------------

The `Nightly workflow <https://github.com/tomh500/NinaUI/actions/workflows/nightly.yml>`_
builds on C++ or build configuration changes on ``main`` and on manual dispatch.
The `rolling prerelease <https://github.com/tomh500/NinaUI/releases/tag/nightly>`_
contains MSVC and Ubuntu packages, sources and SHA256SUMS. No tests run.
The ``nightly-builds`` branch tracks the published commit.

While the registry submission is pending, use the bundled overlay from this
checkout in a fresh install root. This overlay requires ``--head``.

.. code-block:: powershell

    vcpkg install 'tomh500-ninaui[modern]:x64-windows' --classic --head --overlay-ports=ports --x-install-root=build/nightly-installed

Native workbench
----------------

NinaUI 1.1.0 adds native TabView, TableView, TreeView, Panel,
Splitter, Switch, NumberBox, tooltips, context menus, toolbars, status bars,
rich text, virtual lists, and date/color pickers. Build ``workbench_demo`` with
CMake or select ``Workbench`` in NinaUI.sln. Rebuild the library and application together when upgrading.

``Drawing`` holds reusable drawing logic and ``with_state`` isolates transforms,
clipping, stroke width and fonts. The same canvas selects GDI+, Direct2D, GDI or
Cairo according to the window backend.

For a first custom button, try the ButtonFace project in ``NinaUI.sln``
or ``examples/tutorials/09_button_face.cpp``. The core library handles
rounded corners, focus, hover, pressed and disabled states. Use
``ui::drawing_backend()`` for GDI+ on Windows or Cairo on Linux.

.. code-block:: cpp

    ui::ButtonFace face{{67, 108, 233}};
    face.gradient_end = ui::Color{41, 73, 195};
    auto save = ui::create_button(window, "Save", face);
    ui::set_size(save, {156, 48});

Optional Modern themes provide Light/Dark/System palettes, configurable fonts,
borders, shadows and animated button states. Call ``refresh_system_theme`` from
an application timer to follow system changes. ``ui::modern::apply(window)``
styles native inputs on Windows and scopes GTK input styles to the window.
Use ``apply`` on individual switches, check boxes, radio buttons, sliders
and progress bars. ``ui::modern::animate(bar, 80)`` retargets a running
transition. See ``examples/modern/controls.cpp`` or run ModernControls.
Scrollbars retain system styling. GTK tables and trees currently use deprecated
but available GTK 4 APIs.

The structured Modern style API follows the same free-function approach:
``set_style(window, defaults)``, ``set_style(button, local)``, ``get_style`` and
``clear_style``. Rules are C++ value configurations with optional properties,
ancestor defaults, local overrides and state properties. Resource objects keep
RAII and move ownership, and existing member operations remain available.
Button styles currently consume these rules; native input palettes use the theme.