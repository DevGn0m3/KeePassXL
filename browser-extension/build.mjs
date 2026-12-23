#!/usr/bin/env node
// Builds KeePassXL-Browser from a fixed version of KeePassXC-Browser:
//
//   npm ci && npm run build
//
// Each change replaces a piece of upstream's code that must be there exactly once,
// so a new upstream version either works or stops the build.
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { build } from 'esbuild';

const UPSTREAM = 'https://github.com/keepassxreboot/keepassxc-browser';
const COMMIT = '5edba08b02333664b4282f2230d01b7a5316f23b'; // 1.10.5.1

// Fixes the extension's id in Chromium: oikgnipjfcgdhnglkkhgmdecaioiobmp
const CHROMIUM_KEY = 'MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAvWqumKNdnO/Ba73I968i3N+G7cWwWOxPU0r5FRf02lZbKwTl3pmaPvR7vZMdIiLmOQkDes8Nmiw6kaidYF0Nv1pkE+jxiTSnL8CDf6WOTBl8ABObFjCbZR2JtZYKflVcnmfLGZz7d/AowOPf1Y3amOoJhI4sK7+W0okkj2jSh5dRdTKvMsyxwqaHcNkNS8Z1km99JuhQb6VFrcoFr6LyeH4X9sGnZxI3Y4DvmafHpMFrNXifUt6aouY8lIaSis56Qs5Jx/hpT4D0DTY2Y/hPJv/fl40RLp0KC2ByheOu+N/67YbTGshyk1+aUbC45NDBEvVM+6bOYnK+zym5Dif62QIDAQAB';
const FIREFOX_ID = 'keepassxl-browser@keepassxl';

const here = dirname(fileURLToPath(import.meta.url));
const icon = resolve(here, '../share/icons/application/scalable/apps/keepassxc.svg');
const work = join(here, 'build');
const source = join(work, 'upstream');
const version = JSON.parse(readFileSync(join(here, 'package.json'))).version;

const run = (command, args, cwd = here) => execFileSync(command, args, { cwd, stdio: ['ignore', 'ignore', 'inherit'] });

function replace(file, changes) {
    let text = readFileSync(file, 'utf8');
    for (const [from, to] of changes) {
        if (text.split(from).length !== 2) {
            throw new Error(`Expected exactly once in ${file}:\n${from}`);
        }
        text = text.replace(from, () => to);
    }
    writeFileSync(file, text);
}

if (!existsSync(join(source, '.git')) || execFileSync('git', ['rev-parse', 'HEAD'], { cwd: source }).toString().trim() !== COMMIT) {
    rmSync(work, { recursive: true, force: true });
    mkdirSync(source, { recursive: true });
    run('git', ['init', '-q'], source);
    run('git', ['fetch', '-q', '--depth', '1', UPSTREAM, COMMIT], source);
    run('git', ['checkout', '-q', 'FETCH_HEAD'], source);
}

const target = join(work, 'extension');
rmSync(target, { recursive: true, force: true });
cpSync(join(source, 'keepassxc-browser'), target, { recursive: true });

await build({
    entryPoints: [join(here, 'hybrid.js')],
    bundle: true,
    format: 'iife',
    globalName: 'hybridChannel',
    outfile: join(target, 'background/hybrid.js'),
    legalComments: 'inline',
    target: ['chrome124', 'firefox115'],
});

replace(join(target, 'background/background_service.js'), [["        'nacl-util.min.js',\n", "        'nacl-util.min.js',\n        'hybrid.js',\n"]]);

replace(join(target, 'background/client.js'), [
    ["'org.keepassxc.keepassxc_browser'", "'org.keepassxl.keepassxl_browser'"],
    // Refuses to go on without the post-quantum part instead of quietly falling back
    [
        '        keepass.serverPublicKey = nacl.util.decodeBase64(response.publicKey);\n',
        `        const serverPublicKey = nacl.util.decodeBase64(response.publicKey);
        try {
            keepass.sessionKey = hybridChannel.sessionKey({
                box: nacl.box.before(serverPublicKey, keepass.keyPair.secretKey),
                clientPublicKey: keepass.keyPair.publicKey,
                serverPublicKey: serverPublicKey,
                kemKeys: keepass.kemKeys,
                ciphertext: response.pqCiphertext ? nacl.util.decodeBase64(response.pqCiphertext) : undefined,
            });
        } catch (e) {
            keepass.associated.hash = null;
            logError(\`This KeePassXL has no post-quantum key exchange: \${e}\`);
            return false;
        }
        keepass.serverPublicKey = serverPublicKey;
`,
    ],
    [
        'nacl.box(messageData, messageNonce, keepass.serverPublicKey, keepass.keyPair.secretKey)',
        'nacl.secretbox(messageData, messageNonce, keepass.sessionKey)',
    ],
    [
        'nacl.box.open(m, n, keepass.serverPublicKey, keepass.keyPair.secretKey)',
        'nacl.secretbox.open(m, n, keepass.sessionKey)',
    ],
]);

replace(join(target, 'background/keepass.js'), [
    [
        `    const request = {
        action: kpAction,
        publicKey: key,
        nonce: nonce,
        clientID: keepass.clientID
    };
`,
        `    keepass.kemKeys = hybridChannel.newKeys();
    const request = {
        action: kpAction,
        publicKey: key,
        pqPublicKey: nacl.util.encodeBase64(keepass.kemKeys.publicKey),
        nonce: nonce,
        clientID: keepass.clientID
    };
`,
    ],
]);

// Name and icons
replace(join(target, 'common/global.js'), [["const EXTENSION_NAME = 'KeePassXC-Browser'", "const EXTENSION_NAME = 'KeePassXL-Browser'"]]);
for (const locale of readdirSync(join(target, '_locales'))) {
    const file = join(target, '_locales', locale, 'messages.json');
    writeFileSync(file, readFileSync(file, 'utf8').replaceAll('KeePassXC', 'KeePassXL'));
}
for (const file of readdirSync(join(target, 'icons'))) {
    const size = file.match(/^keepassxc_(\d+)x\1\.png$/)?.[1];
    if (size) {
        run('rsvg-convert', ['-w', size, '-h', size, icon, '-o', join(target, 'icons', file)]);
    }
}
copyFileSync(join(source, 'LICENSE'), join(target, 'LICENSE'));
writeFileSync(join(target, 'SOURCE.txt'), `KeePassXL-Browser ${version}
Based on KeePassXC-Browser by the KeePassXC Team, GPL-3.0
${UPSTREAM}/tree/${COMMIT}
Changes: https://github.com/DevGn0m3/KeePassXL/tree/master/browser-extension
`);

const out = join(here, 'dist');
rmSync(out, { recursive: true, force: true });
mkdirSync(out);
for (const browser of ['chromium', 'firefox']) {
    const manifest = JSON.parse(readFileSync(join(source, 'dist', `manifest_${browser}.json`), 'utf8'));
    manifest.name = 'KeePassXL-Browser';
    manifest.author = 'KeePassXL';
    manifest.version = version;
    delete manifest.version_name;
    (manifest.action ?? manifest.browser_action).default_title = 'KeePassXL-Browser';
    if (browser === 'firefox') {
        (manifest.browser_specific_settings ?? manifest.applications).gecko.id = FIREFOX_ID;
        const scripts = manifest.background.scripts;
        scripts.splice(scripts.indexOf('background/nacl-util.min.js') + 1, 0, 'background/hybrid.js');
    } else {
        manifest.key = CHROMIUM_KEY;
    }
    writeFileSync(join(target, 'manifest.json'), JSON.stringify(manifest, null, 4));
    const folder = join(out, `KeePassXL-Browser-${version}-${browser}`);
    cpSync(target, folder, { recursive: true });
    run('zip', ['-qr', `${folder}.zip`, '.'], folder);
    console.log(`${folder}.zip`);
}
