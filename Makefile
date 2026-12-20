CXX := clang++
FLAGS := -std=c++17 -O3 -mmacosx-version-min=14.2 -ISources
APPFLAGS := $(FLAGS) -fobjc-arc -framework Cocoa -framework AVFoundation -framework CoreAudio -framework AudioToolbox -framework Accelerate
TESTS := eqtest testfft mictest roomtest checkecho layerstest clubtest clubcompat routetest

.PHONY: all app install test preview
all: app
app: build/FormaEQ build/AppIcon.icns Info.plist
	mkdir -p "build/Forma EQ.app/Contents/MacOS" "build/Forma EQ.app/Contents/Resources"
	cp Info.plist "build/Forma EQ.app/Contents/"
	cp build/AppIcon.icns "build/Forma EQ.app/Contents/Resources/"
	cp -R Resources/*.lproj "build/Forma EQ.app/Contents/Resources/"
	cp build/FormaEQ "build/Forma EQ.app/Contents/MacOS/"
	codesign -f -s - "build/Forma EQ.app"
	codesign --verify --strict "build/Forma EQ.app"

build/FormaEQ: $(wildcard Sources/*)
	mkdir -p build
	$(CXX) $(APPFLAGS) Sources/Forma.mm -o $@

build/AppIcon.icns: Artwork/Icon.m
	mkdir -p build/AppIcon.iconset
	clang -fobjc-arc -framework Cocoa Artwork/Icon.m -o build/icon
	build/icon
	iconutil -c icns build/AppIcon.iconset -o $@

install: app
	mkdir -p "$(HOME)/Applications"
	ditto "build/Forma EQ.app" "$(HOME)/Applications/Forma EQ.app"
	codesign --verify --strict "$(HOME)/Applications/Forma EQ.app"

test: $(addprefix build/,$(TESTS))
	plutil -lint Info.plist Resources/*.lproj/*.strings
	@set -e; for t in $(TESTS); do echo "=== $$t ==="; build/$$t; done

build/%: Tests/%.cpp $(wildcard Sources/*.hpp) Tests/Fixture.hpp
	mkdir -p build
	$(CXX) $(FLAGS) $< -framework Accelerate -o $@

preview: $(wildcard Sources/*) $(wildcard Tests/*.hpp Tests/*.inc)
	mkdir -p build/en build/ru
	$(CXX) $(APPFLAGS) -DTESTRENDER -ITests Sources/Forma.mm -o build/preview
	cd build/en && FORMA_LANGUAGE=en ../preview
	cd build/ru && FORMA_LANGUAGE=ru ../preview
