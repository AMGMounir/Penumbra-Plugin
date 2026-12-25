# Penumbra

An After Effects relighting plug-in for Windows. It generates depth and normal maps from your footage, then lights it with a point, spot or parallel light.

|                      Before                      |                     After                      |
| :----------------------------------------------: | :--------------------------------------------: |
| ![Scene 1, original](docs/images/image1_before.png) | ![Scene 1, relit](docs/images/image1_after.png) |
| ![Scene 2, original](docs/images/base_test2.jpg) | ![Scene 2, relit](docs/images/image_test2.jpg) |

## Features

- Depth and Normal maps from an ONNX model Depth-Anything-V2.
- Temporal smoothing to reduce flicker.
- Light and Surface tweaks.
- Scene shadows + four extra shadow slots (your own layer and some presets I made)
- GPU acceleration with CPU fallback

## Model

Penumbra uses an ONNX depth estimation model, [Depth-Anything-V2]([MODEL_REPO_URL](https://github.com/DepthAnything/Depth-Anything-V2)), by [Lihe Yang et al.]. The normal maps are calculated from its depth output. The model is their work and is covered by its own license ([Apache 2.0]), not by Penumbra's.

## Requirements

64-bit Windows and After Effects.

To build it:

- Visual Studio 2022 with **Desktop development with C++**
- Adobe After Effects SDK 26.5 [(download from Adobe; not included here)](https://developer.adobe.com/console/servicesandapis/ae)
- Python 3.12, with the `py` launcher
- [Inno Setup 6](https://jrsoftware.org/isinfo.php)
- `model.onnx`, from this repository's **Releases** page

## Folder layout

The Visual Studio project uses relative paths, so it must sit inside the SDK's `Examples` folder:

1. Unzip the SDK to a short path : C:\AEDev\SDK
2. Copy the `Penumbra` folder into the SDK's `Examples\Template` folder.
3. Create the folder `C:\AEDev\build`. The installer expects `Penumbra.aex` there.
4. In Windows, search for "environment variables" and add a user variable named `AE_PLUGIN_BUILD_DIR` with the value `C:\AEDev\build`.
5. Close and reopen Visual Studio so it picks up the variable.

```
<AE SDK>\Examples\
└── Template\
    └── Penumbra\
        ├── Penumbra.cpp
        ├── penumbra_core.h
        ├── PenumbraScript.h
        ├── PenumbraPiPL.r
        ├── Win\
        │   ├── Penumbra.sln
        │   └── Penumbra.vcxproj
        └── release\
            ├── build.ps1
            ├── installer.iss
            ├── depth_worker.py
            └── model.onnx          (downloaded from Releases)
```

## Step 1: Build the plug-in

1. Open `Win\Penumbra.sln`.
2. Select **Release** and **x64**.
   ![Visual Studio toolbar set to Release and x64](docs/Util/ReleaseGen.png)
3. CTRL + SHIFT + B
4. Check that `C:\AEDev\build\Penumbra.aex` exists.

## Step 2: Create the installer

1. Download `model.onnx` from **Releases** and put it in the `release` folder.
2. Open PowerShell and go to that folder. You can copy the path from Windows File Explorer.

   ```powershell
   cd "C:\path\to\Penumbra\release"
   ```

3. Run the build script:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\build.ps1
   ```

The script packages the Python worker with PyInstaller, copies the model next to it, and compiles the installer. It does **not** build the `.aex` file.

## Step 3: Install

Run `Output\PenumbraSetup.exe` as administrator. It installs:

| Penumbra Plug-in | `C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore` |

## Using Penumbra

1. In After Effects, open **Edit > Preferences > Scripting & Expressions** and enable **Allow Scripts to Write Files and Access Network**.
2. Save your project.
3. Apply **Effect > Penumbra > Penumbra** to a video, image or precomp layer.
4. Keep that layer selected and click **Generate Maps**.
5. The maps get automatically imported into AE and picked up by the effect as Source layers for the corresponding map types.
6. Adjust the **Light**, **Surface** and **Shadows** settings.

Maps are saved in a `_relight_maps` folder next to your footage, or next to the project for rendered layers. Precomps, time-remapped layers and unsupported formats are rendered first (into `_relight_renders`), so your default Output Module must produce AVI, MOV or MP4.


## License

Penumbra is released under the [MIT License](LICENSE). You can use, modify and redistribute it, provided you keep the copyright and license notice.

Created by [YOUR NAME]. If you share or build on this project, please credit me and link to this repository.

The Adobe After Effects SDK is not covered by this license and remains subject to Adobe's terms.
