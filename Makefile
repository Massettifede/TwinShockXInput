# TwinShockXInput - build on Linux (or macOS/WSL) with a MinGW-w64 cross compiler.
#   Ubuntu/Debian:  sudo apt-get install g++-mingw-w64-x86-64-posix zip
#   make test       build and run the unit test of the mapping logic (host compiler)
#   make            Windows exes of the normal variant (automatic HidHide)  -> build/hidhide/
#   make exclusive  Windows exes of the experimental variant (no HidHide)   -> build/exclusive/
#   make dist       release zip (programs only) + SHA256SUMS.txt            -> dist/
#   make dist-full  also a zip that bundles the ViGEmBus and HidHide installers (downloaded
#                   from their official GitHub releases and checked against pinned SHA-256)
WINCXX ?= x86_64-w64-mingw32-g++-posix

VERSION := $(shell grep -m1 'define TS_VERSION' src/TwinShockXInput.cpp | sed 's/.*"\(.*\)".*/\1/')
VIGEM   := third_party/ViGEmClient
SHIM    := build/shim
SRC     := src/TwinShockXInput.cpp src/map.h
WINFLAGS := -O2 -Wall -std=c++17 -static -static-libgcc -static-libstdc++ \
            -I$(SHIM) -I$(VIGEM)/include -I$(VIGEM)/src
LIBS    := -lsetupapi -lhid -lwinpthread -lshell32
SHIMS   := $(SHIM)/Windows.h $(SHIM)/SetupAPI.h $(SHIM)/Xinput.h

.PHONY: all exclusive test dist dist-full drivers clean
all: build/hidhide/TwinShockXInput.exe build/hidhide/TwinShockXInputBG.exe
exclusive: build/exclusive/TwinShockXInput.exe build/exclusive/TwinShockXInputBG.exe

# MinGW headers are lower case; the ViGEmClient sources include them with upper case names
$(SHIM)/Windows.h:  ; @mkdir -p $(SHIM) && echo '#include <windows.h>' > $@
$(SHIM)/SetupAPI.h: ; @mkdir -p $(SHIM) && echo '#include <setupapi.h>' > $@
$(SHIM)/Xinput.h:   ; @mkdir -p $(SHIM) && echo '#include <xinput.h>' > $@

build/hidhide/TwinShockXInput.exe: $(SRC) $(SHIMS)
	@mkdir -p $(@D)
	$(WINCXX) $(WINFLAGS) -DTS_VARIANT_HIDHIDE -o $@ src/TwinShockXInput.cpp $(VIGEM)/src/ViGEmClient.cpp $(LIBS)
build/hidhide/TwinShockXInputBG.exe: $(SRC) $(SHIMS)
	@mkdir -p $(@D)
	$(WINCXX) $(WINFLAGS) -DTS_VARIANT_HIDHIDE -DTS_BACKGROUND -mwindows -o $@ src/TwinShockXInput.cpp $(VIGEM)/src/ViGEmClient.cpp $(LIBS)
build/exclusive/TwinShockXInput.exe: $(SRC) $(SHIMS)
	@mkdir -p $(@D)
	$(WINCXX) $(WINFLAGS) -DTS_VARIANT_EXCLUSIVE -o $@ src/TwinShockXInput.cpp $(VIGEM)/src/ViGEmClient.cpp $(LIBS)
build/exclusive/TwinShockXInputBG.exe: $(SRC) $(SHIMS)
	@mkdir -p $(@D)
	$(WINCXX) $(WINFLAGS) -DTS_VARIANT_EXCLUSIVE -DTS_BACKGROUND -mwindows -o $@ src/TwinShockXInput.cpp $(VIGEM)/src/ViGEmClient.cpp $(LIBS)

test: build/test_map
	./build/test_map
build/test_map: tests/test_map.cpp src/map.h
	@mkdir -p build
	$(CXX) -O1 -Isrc -o $@ tests/test_map.cpp

dist: all
	rm -rf dist && mkdir -p dist/TwinShockXInput
	cp package/* dist/TwinShockXInput/
	cp build/hidhide/*.exe dist/TwinShockXInput/
	cp LICENSE THIRD_PARTY_NOTICES.md dist/TwinShockXInput/
	cp $(VIGEM)/LICENSE dist/TwinShockXInput/ViGEmClient_LICENSE.txt
	cd dist && zip -qr TwinShockXInput_$(VERSION)_windows.zip TwinShockXInput && sha256sum *.zip > SHA256SUMS.txt
	@echo "built dist/TwinShockXInput_$(VERSION)_windows.zip"

# Download the pinned driver installers (third_party/drivers.lock: name sha256 url) and verify them
drivers:
	@mkdir -p build/drivers
	@while read -r name sha url; do \
	  [ -n "$$name" ] || continue; \
	  if [ ! -f build/drivers/$$name ]; then echo "downloading $$name"; curl -fsSL -o build/drivers/$$name "$$url" || exit 1; fi; \
	  echo "$$sha  build/drivers/$$name" | sha256sum -c - || { rm -f build/drivers/$$name; echo "HASH MISMATCH for $$name"; exit 1; }; \
	done < third_party/drivers.lock

dist-full: dist drivers
	rm -rf dist/full && mkdir -p dist/full
	cp -r dist/TwinShockXInput dist/full/TwinShockXInput
	mkdir -p dist/full/TwinShockXInput/drivers
	cp build/drivers/*.exe licenses/*.txt third_party/drivers/SOURCES.txt dist/full/TwinShockXInput/drivers/
	cd dist/full && zip -qr ../TwinShockXInput_$(VERSION)_windows_with_drivers.zip TwinShockXInput
	cd dist && sha256sum *.zip > SHA256SUMS.txt
	@echo "built dist/TwinShockXInput_$(VERSION)_windows_with_drivers.zip"

clean:
	rm -rf build dist
