# SDL2 / SDL2_ttf for Windows UI

本目录内置 Windows（MinGW-w64 x86_64）构建 `src/ui` 所需的 SDL2 依赖，
避免构建机额外安装 SDL2 开发包。

## 版本与来源

| 组件 | 版本 | 来源 |
|---|---|---|
| SDL2 | 2.30.9 | `SDL2-devel-2.30.9-mingw.tar.gz` |
| SDL2_ttf | 2.22.0 | `SDL2_ttf-2.22.0-win32-x64.zip` + 2.22.0 的 `SDL_ttf.h` |

- `x86_64-w64-mingw32/include/SDL2/`：SDL2 头文件与 `SDL_ttf.h`
- `x86_64-w64-mingw32/lib/libSDL2.dll.a`、`libSDL2main.a`：来自 SDL2 MinGW 包
- `x86_64-w64-mingw32/lib/libSDL2_ttf.dll.a`：由 `SDL2_ttf.dll` 经
  `gendef` + `dlltool` 生成的导入库
- `x86_64-w64-mingw32/bin/SDL2.dll`、`SDL2_ttf.dll`：运行时 DLL
- `licenses/`：SDL2 与 SDL2_ttf 的许可证文件

## 使用

Windows 构建默认启用 UI（`MODULE_UI=on`）：

```bash
python devops.py build --platform=windows
```

构建产物：

- `sysroot/windows/x86_64/lib/libobject-ui.a`
- `sysroot/windows/x86_64/bin/SDL2.dll`、`SDL2_ttf.dll`

链接 UI 静态库的应用需要额外链接：

```text
-lSDL2_ttf -lSDL2
```

如需关闭 UI：

```bash
cmake ... -DPLATFORM=windows -DMODULE_UI=off
```
