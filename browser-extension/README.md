# KeePassXL-Browser

KeePassXC-Browser with a post-quantum channel to KeePassXL, built from a fixed version of its source.

## Building

Needs Linux, Node.js 22, git, zip and `rsvg-convert` (package `librsvg2-bin` in Debian and Ubuntu):

```
npm ci
npm run build
npm test
```

`build.mjs` downloads KeePassXC-Browser at the commit in `COMMIT`, applies the changes written in that same file, and bundles `hybrid.js` with [esbuild](https://esbuild.github.io), without minifying it. The result is in `dist`.

The minified files that remain (nacl, bootstrap, browser-polyfill) are the ones in [KeePassXC-Browser](https://github.com/keepassxreboot/keepassxc-browser), unchanged.

To use it in a real Chromium with a KeePassXL built on Linux with Botan 3 (needs `xdotool` and a window manager):

```
xvfb-run -a -s "-screen 0 1280x900x24" sh -c 'openbox & sleep 1; node e2e/run.mjs <build folder>'
```
