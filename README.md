# Score Conductor 4.0
Sounds: GeneralUser GS by S. Christian Collins (downloaded during the build). On Windows copy the whole "Score Conductor.vst3" folder, and keep GeneralUser.sf2 beside the .exe. (VST3 / Standalone / AU)
## Get the Windows and macOS builds (no tools needed on your PC)
1. Create a free account on github.com and a new repository.
2. Upload ALL files from this folder, keeping the structure (including .github/workflows/build.yml).
   If the web upload skips the .github folder: Add file > Create new file, type .github/workflows/build.yml, paste its content.
3. Open the Actions tab, wait for "build" to finish, download Muwazzi-Windows or Muwazzi-macOS.
4. Windows: copy "Score Conductor.vst3" to C:\Program Files\Common Files\VST3 ; the .exe is in Standalone.
   macOS: ~/Library/Audio/Plug-Ins/VST3 (unsigned build: macOS may require you to allow it).
## Build locally
cmake -B build && cmake --build build --config Release
