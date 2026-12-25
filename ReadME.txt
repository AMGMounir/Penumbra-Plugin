Open a powershell prompt

cd "C:\Users\your-user\...\release" 
(you an copy the folder path directly from the windows file explorer)

Run this command :
powershell -ExecutionPolicy Bypass -File .\build.ps1

Once its done, go to the Output folder and run the PenumbraSetup