project(
  'wlc',
  'c',
  meson_version : '>= 1.8.0',
  version : '0.1',
  default_options : ['warning_level=3'],
)

wl_dep = dependency('wayland-client')
wl_mod = import('wayland')

xdgshell_xml = wl_mod.find_protocol('xdg-shell')
xdg_shell = wl_mod.scan_xml(xdgshell_xml)

dependencies = [
  wl_dep,
]

sources = [
  'wlc.c', xdg_shell
]

exe = executable(
  'wlc',
  sources,
  dependencies : dependencies,
  install : true,
)

test('basic', exe)
