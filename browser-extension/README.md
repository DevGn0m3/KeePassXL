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
