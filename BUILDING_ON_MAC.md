# Building on macOS

The quick way, which also puts the app in Applications:

```shell
scripts/build-mac.sh --install
```

It needs the Xcode 26 command line tools (`xcode-select --install`) and [Homebrew](https://brew.sh), and gets everything else itself. Settings are kept in `~/Library/Application Support/BadgeHQChatterino`. The rest of this page is the way to do it by hand.

Moltorino is built in CI as a universal macOS 13+ app.
Local dev machines for testing are available on Apple Silicon on macOS 13.

## Installing dependencies

1. Install Xcode and Xcode Command Line Utilities
1. Start Xcode, go into Settings -> Locations, and activate your Command Line Tools
1. Install [Homebrew](https://brew.sh/#install)  
   We use this for dependency management on macOS
1. Install all dependencies:  
   `brew install boost openssl@3 rapidjson cmake qt@6 libavif`

## Building

### Building from terminal

1. Open a terminal
1. Go to the project directory where you cloned Chatterino2 & its submodules
1. Create a build directory and go into it:  
   `mkdir build && cd build`
1. Run CMake. To enable Lua plugins in your build add `-DCHATTERINO_PLUGINS=ON` to this command.  
   `cmake -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt@6 ..`
1. Build:  
   `make`

Your binary can now be found under `bin/BadgeHQChatterino.app/Contents/MacOS/BadgeHQChatterino`.

### Other building methods

You can achieve similar results by using an IDE like Qt Creator, although this is undocumented but if you know the IDE you should have no problems applying the terminal instructions to your IDE.
