// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The NobuOS Authors
// Put in front of the emulator by build.sh.  The page has the ROM and the disks in nobuFiles.
Module['arguments'] = ['--machine', 'ste', '--memsize', '4', '--monitor', window.nobuMonitor, '--tos', '/nobuos.img',
  '--disk-a', '/disk-a.st', '--patch-tos', 'off', '--fast-boot', 'off', '--confirm-quit', 'off', '--statusbar', 'off',
  '--drive-led', 'off', '--borders', 'off', '--desktop', 'false', '--window'];
if (window.nobuFiles.hard) Module['arguments'].push('--acsi', '0=/hard.img');
Module['preRun'] = [].concat(Module['preRun'] || [], function () {
  ENV['SDL_EMSCRIPTEN_KEYBOARD_ELEMENT'] = '#canvas';     // the rest of the page keeps its keys
  FS.writeFile('/nobuos.img', window.nobuFiles.rom);
  FS.writeFile('/disk-a.st', window.nobuFiles.disk);
  if (window.nobuFiles.hard) FS.writeFile('/hard.img', window.nobuFiles.hard);
});
