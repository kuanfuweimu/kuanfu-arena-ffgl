# Kuanfu FFGL Effects for Resolume Arena

基于 **Resolume 官方 FFGL 2.2 SDK** 编写的原生 OpenGL 4.1 实时视频特效插件包，同时支持 **macOS（Apple Silicon M1/M2/M3/M4 & Intel 通用包 `.bundle`）** 与 **Windows x64（独立 `.dll`，免装 VC++ 运行库）**。

所有滑块均原生接入 Resolume Arena / Avenue，可直接绑定 **Audio FFT / BPM / MIDI / OSC**，并支持自由串联叠加。

---

## 包含特效（Effects 栏搜索 `KF`）

| 插件名称 | 文件名 | 核心特性 |
| :--- | :--- | :--- |
| **KF ASCII Matrix** | `KuanfuASCII` | 5 套字符集（含真东方中文字符 `一丨十匕八口回器`）、5 套配色（含 `MiniMax`）、波浪位移、闪烁微光、扫描脉冲、原画混合与 RGB 取色器 |
| **KF Halftone** | `KuanfuHalftone` | 6 种网点形态（圆/方/菱/线/十字/环）、5 种配色（含 `MiniMax` 与 `CMYK` 四色分色）、波纹扭曲、网角旋转漂移、呼吸脉冲、印刷噪点 |
| **KF Blob Track** | `KuanfuBlobTrack` | OpenGL 4.1 异步双 PBO 实时连通域追踪（零阻塞 60fps）+ 纯 GPU 矢量叠加：4 种追踪源、4 种框体、独立 `Link Distance` & `Link Opacity` 星图连线、轨迹尾迹、脉冲信号、坐标编号与 **`Backdrop: Alpha Only`** 透明通道直出 |
| **KF Gradient Map** | `KuanfuGradientMap` | 4 色标渐变映射（`Custom 4-Stop` + 8 套舞台预设：`Thermal` / `Cyber Acid` / `MiniMax` / `Chrome` / `Vaporwave` / `Infrared` / `Toxic` / `Cobalt Gold`）、5 种采样通道、平滑/线性/阶梯分色/硬边曲线、相位流动、镜像循环、LED 防色带微抖动、6 种混合模式与 Alpha 预乘透明通道保留 |

---

## 安装教程（给使用者 / VJ）

请前往右侧 **[Releases](../../releases)** 页面下载对应系统的压缩包并解压：

### macOS 安装（支持 M 系列 & Intel Mac）
1. 下载 **`Kuanfu-FFGL-macOS-Universal.zip`** 并双击解压。
2. 进入解压后的文件夹，**右键点击 `Install_macOS.command` → 选择“打开”**（如系统提示来自未识别开发者，再点一次“打开”即可）。
   - 脚本会自动把 4 个 `.bundle` 复制到 `~/Documents/Resolume Arena/Extra Effects/`（如安装了 Avenue 也会一并安装），并自动解除 macOS 下载隔离属性（`xattr`）。
3. **重启 Resolume Arena**，在右侧 **Effects** 面板搜索 **`KF`** 即可使用。

> **手动安装备选**：如果不想运行脚本，可以直接把 4 个 `.bundle` 拖进 `~/Documents/Resolume Arena/Extra Effects/`，并在终端执行：
> ```bash
> xattr -dr com.apple.quarantine ~/Documents/Resolume\ Arena/Extra\ Effects/Kuanfu*.bundle
> ```

### Windows 安装（Windows 10/11 x64）
1. 下载 **`Kuanfu-FFGL-Windows-x64.zip`** 并解压。
2. 先关闭正在运行的 Resolume Arena，双击 **`Install_Windows.bat`**（若 Windows SmartScreen 弹出蓝色提示，点“更多信息 → 仍要运行”）。
3. 重新打开 Resolume Arena，在右侧 **Effects** 面板搜索 **`KF`** 即可使用。

> **卸载**：直接运行包内的 `Uninstall_macOS.command` 或 `Uninstall_Windows.bat` 即可清除插件。

---

## 发版与本地开发说明（给维护者）

### 自动双平台云编译（GitHub Actions）
本仓库已配置 `.github/workflows/build-and-release.yml`：
- **每次 Push 到 `main`**：自动云端编译 **macOS Universal (`.bundle`)** 和 **Windows x64 (`.dll`)**，在 GitHub **Actions** 页面即可直接下载两个平台的测试安装包。
- **推送版本标签发正式版**：
  ```bash
  git tag v1.0.0
  git push origin v1.0.0
  ```
  GitHub Actions 会自动编译、验证 `plugMain` 导出与双架构完整性，并自动创建 **GitHub Release** 附上两个平台的 ZIP 安装包。

### 本地编译（Windows / macOS 通用）
CMake 会在找不到本地 `sdk/` 时自动拉取锁定版本的官方 Resolume FFGL SDK：
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
编译产物位于 `build/plugins/`。
