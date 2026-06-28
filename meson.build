project(
  'wlc',
  'c',
  meson_version : '>= 1.8.0',
  version : '0.1',
  default_options : ['warning_level=3', 'c_std=gnu23'],
)

wayland = import('wayland')
wl_xdg_shell = wayland.scan_xml(wayland.find_protocol('xdg-shell'))
xdg_decoration = wayland.scan_xml(wayland.find_protocol('xdg-decoration', state: 'unstable', version: 1))

dependencies = [
  dependency('wayland-client'),
]

sources = [
  'wlc.c', 'shm.c', wl_xdg_shell, xdg_decoration
]

exe = executable(
  'wlc',
  sources,
  dependencies : dependencies,
  install : true,
)

test('basic', exe)
