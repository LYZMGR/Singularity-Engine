# 奇点引擎 · SINGULARITY ENGINE

Windows x64 三维引擎。M1 样例在原生窗口中用 Direct3D 11 绘制旋转的彩色立方体。拖动窗口边缘可以改变画幅，最小化时暂停绘制，恢复后继续旋转，关闭样例窗口即退出。

## 启动

在项目根目录打开 PowerShell。已有构建时可直接运行第二行。

```powershell
.\tools\build.ps1
.\out\build\Release\sandbox.exe
```

脚本默认配置 x64、构建 Release 并运行非图形测试。图形验收会自动打开和关闭多个样例窗口，需使用可交互桌面。运行期间请让测试控制这些窗口。

```powershell
.\tools\build.ps1 -Config Both -Graphics Both
```

`-Config` 支持 `Debug`、`Release`、`Both`。`-Graphics` 支持 `None`（默认）、`Hardware`、`Warp`、`Both`。没有可用硬件适配器时可选 `-Graphics Warp` 单独验证软件设备。

## 依赖

- Windows 10 1703 或更新版本的 x64 桌面环境。硬件模式需要 D3D 功能级别 11.0。
- Visual Studio 的 C++ 桌面工作负载，含支持 C++20 和 `std::format` 的 MSVC x64、Windows SDK 和 CMake 工具。CMake 至少 3.24，需支持所装的 Visual Studio 生成器。脚本先用 `vswhere` 查找随 VS 安装的 CMake，再查 PATH。
- 使用 Windows / SDK 提供的 Win32、DirectXMath、WRL、D3D11、DXGI、D3DCompiler 和 WIC。图形测试用系统 Windows PowerShell、.NET 和 System.Drawing。没有需要下载的第三方库或模型。

## 定帧截图

以硬件模式绘制 81 帧，分别保存动画时间 0 秒和 4 秒的原生分辨率图像。

```powershell
.\out\build\Release\sandbox.exe --driver hardware --size 2560 1440 --fixed-dt 0.05 --frames 81 --capture 1 out/demo/first.png --capture 81 out/demo/last.png --log out/demo/run.log
```

| 参数 | 行为 |
|---|---|
| `--driver hardware` 或 `--driver warp` | 默认优先高性能硬件，软件设备需显式选择。实际设备看日志中的 `adapter=` |
| `--size 宽 高` | 初始客户区像素，默认 960×600，每轴允许 64 至 16384，实际尺寸受系统和显存约束 |
| `--frames N` | 完成 N 帧后自动退出。省略时一直运行到窗口关闭 |
| `--fixed-dt 秒` | 范围为 (0, 1]。第 N 帧的动画时间为 (N−1) × 步长，显示使用垂直同步。省略时按实时推进 |
| `--capture 帧号 路径.png` | 帧号从 1 开始。可多次指定，帧号和路径各自唯一。保存当前客户区大小的 PNG |
| `--log 路径.log` | UTF-8 日志，默认在当前工作目录写入 `sandbox.log` |
| `--help` | 打印参数说明并退出 |

路径可含中文和空格，带空格时请加引号。程序会创建所需目录并覆盖同名输出。退出码 `0` 表示成功，`1` 表示运行失败或提前关闭导致任务未完成，`2` 表示参数错误。参数校验发生在打开日志之前，错误会显示在终端。

## 验证与排错

查看 `out/build/evidence/<配置>/results-<Graphics>.xml`。各设备的 `hardware/`、`warp/` 子目录保留 `frames.log`、`first.png`、`last.png`、`pixels.log` 与 `lifecycle.log`。`failure.log` 专门记录预期的无效截图路径错误。重复运行会更新对应结果。

- `core` 和 `cli` 检查时间推进、暂停、参数校验、中文路径、错误信息与进程退出码。
- `graphics_hardware` 和 `graphics_warp` 分别检查截图尺寸、前景占比、面的颜色、旋转差异、固定时间复现和截图写入失败。随后操控实际窗口，检查横竖屏缩放、最小化期间帧号不变、恢复绘制与正常关闭。
- 若设备初始化失败，查看 `driver`、`adapter` 和 HRESULT。Debug 会尝试启用 D3D11 调试层，缺少系统“图形工具”时日志标记 `debug_layer=off`，此时没有资源残留检查。WARP 结果只用于功能验证。
- 若截图写入失败，检查路径权限、扩展名和父目录冲突。启动目录需允许写日志，也可以用 `--log` 指向其它可写目录。

## 直接使用 CMake

在可调用 CMake 和 CTest 的 VS 开发者 PowerShell 中执行。使用新的 `out/clean` 目录即可验证干净构建。无图形环境时给两条 CTest 命令添加 `-L core`。

```powershell
cmake -S . -B out/clean -A x64 -DBUILD_TESTING=ON
cmake --build out/clean --config Debug --parallel
ctest --test-dir out/clean -C Debug --output-on-failure --no-tests=error --output-junit results-Debug.xml
cmake --build out/clean --config Release --parallel
ctest --test-dir out/clean -C Release --output-on-failure --no-tests=error --output-junit results-Release.xml
```

单独构建引擎可指定 `--target singularity`。`engine/` 持有时间、日志、窗口、D3D11 设备与截图功能。`apps/sandbox/` 持有命令行、网格、相机和 [HLSL](apps/sandbox/cube.hlsl)。修改着色器后重新构建。
