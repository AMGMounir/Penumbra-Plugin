# Run from this folder. Needs model.onnx here and Inno Setup 6 installed.
$ErrorActionPreference = "Stop"
py -3.12 -m pip install pyinstaller numpy opencv-python-headless onnxruntime-directml
py -3.12 -m PyInstaller --noconfirm --onedir --name penumbra_worker --collect-binaries onnxruntime depth_worker.py
Copy-Item model.onnx dist\penumbra_worker\
& "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" installer.iss
