BUILD (Windows)
1. Install Visual Studio Community (tick "Desktop development with C++"), CMake and Git.
2. Unzip this folder, open a terminal inside it, and run:
     cmake -B build
     cmake --build build --config Release
3. Copy the whole KeyBpm.vst3 folder from
     build\KeyBpm_artefacts\Release\VST3
   to
     C:\Program Files\Common Files\VST3
4. In FL Studio: Options > Manage plugins > Find installed plugins.
5. Add KeyBpm to a mixer effect slot, keep its window open, and play the song.

NOTES
- Analysis runs only while the window is open.
- Tempo is searched between 70 and 180 BPM.
- JUCE has its own license terms; check them before distributing the plugin.

MAKE AN INSTALLER
Install Inno Setup 6 as well, then double-click make_installer.bat.
It builds the plugin and creates installer\KeyBpm-Setup.exe.
