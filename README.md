# 奇点引擎 · SINGULARITY ENGINE

面向太空题材的 Windows x64 三维引擎，使用 C++20、Direct3D 11 和 HLSL。

构建需要 MSVC、Windows SDK 和 CMake。

```powershell
.\tools\build.ps1
.\out\build\Release\sandbox.exe
```

默认展示陀螺仪。用 `--model 文件.glb` 加载静态模型，`--cube` 查看立方体，`--help` 查看操作。

用 `.\tools\build.ps1 -Config Both -Graphics Both` 运行完整测试，追加 `-Package` 打包 Release 样例。
