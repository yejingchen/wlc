builddir := "build"

build:
	meson compile -C {{ builddir }}

setup:
	meson setup {{ builddir }}
