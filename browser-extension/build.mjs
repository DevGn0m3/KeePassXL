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
import { iconSet } from './icons.mjs';

const UPSTREAM = 'https://github.com/keepassxreboot/keepassxc-browser';
const COMMIT = '5edba08b02333664b4282f2230d01b7a5316f23b'; // 1.10.5.1

// Fixes the extension's id in Chromium: oikgnipjfcgdhnglkkhgmdecaioiobmp
const CHROMIUM_KEY = 'MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAvWqumKNdnO/Ba73I968i3N+G7cWwWOxPU0r5FRf02lZbKwTl3pmaPvR7vZMdIiLmOQkDes8Nmiw6kaidYF0Nv1pkE+jxiTSnL8CDf6WOTBl8ABObFjCbZR2JtZYKflVcnmfLGZz7d/AowOPf1Y3amOoJhI4sK7+W0okkj2jSh5dRdTKvMsyxwqaHcNkNS8Z1km99JuhQb6VFrcoFr6LyeH4X9sGnZxI3Y4DvmafHpMFrNXifUt6aouY8lIaSis56Qs5Jx/hpT4D0DTY2Y/hPJv/fl40RLp0KC2ByheOu+N/67YbTGshyk1+aUbC45NDBEvVM+6bOYnK+zym5Dif62QIDAQAB';
const FIREFOX_ID = 'keepassxl-browser@keepassxl';

const here = dirname(fileURLToPath(import.meta.url));
const iconFolder = resolve(here, '../share/icons/application/scalable/apps');
const work = join(here, 'build');
const source = join(work, 'upstream');
const version = JSON.parse(readFileSync(join(here, 'package.json'))).version;

const run = (command, args, cwd = here) => execFileSync(command, args, { cwd, stdio: ['ignore', 'ignore', 'inherit'] });

function replace(file, changes) {
    let text = readFileSync(file, 'utf8');
    for (const [from, to] of changes) {
        const found = from instanceof RegExp ? text.match(new RegExp(from, 'g'))?.length : text.split(from).length - 1;
        if (found !== 1) {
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
    // Asks the app whether a login is already stored
    [
        'keepass.retrieveCredentials = async function(tab, args = []) {\n',
        `keepass.savedLogin = async function(action, tab, args = []) {
    try {
        const [ username, password, url ] = args;
        if (!await keepass.testAssociation(tab)) {
            return { status: 'none' };
        }

        const [ dbid ] = keepass.getCryptoKey();
        const nonce = keepassClient.getNonce();
        const response = await keepassClient.sendMessage(action, tab, {
            action: action,
            id: dbid,
            url: url,
            login: username ?? '',
            password: password,
            keys: keepass.getCryptoKeys()
        }, nonce);
        return { status: response?.status ?? 'none', site: response?.site };
    } catch (err) {
        logError(\`savedLogin failed: \${err}\`);
        return { status: 'none' };
    }
};

keepass.checkLogin = async function(tab, args = []) {
    return await keepass.savedLogin('kpxl-check-login', tab, args);
};

keepass.addSite = async function(tab, args = []) {
    return await keepass.savedLogin('kpxl-add-site', tab, args);
};

keepass.retrieveCredentials = async function(tab, args = []) {
`,
    ],
]);

replace(join(target, 'background/event.js'), [
    ["    'add_credentials': ", "    'kpxl_check_login': keepass.checkLogin,\n    'kpxl_add_site': keepass.addSite,\n    'add_credentials': "],
]);

// What was sent in a form was never forgotten, because this got the tab instead of its id. And then
// it replaced the username of the next form, even in another site: that saved the wrong one.
replace(join(target, 'background/credentials.js'), [
    ['credentials.clearSubmittedCredentials = async function(tabId) {\n    await browser.storage.session.remove(String(tabId));',
        'credentials.clearSubmittedCredentials = async function(tab) {\n    await browser.storage.session.remove(String(tab?.id ?? tab));'],
]);
replace(join(target, 'content/form.js'), [
    ['if (creds?.username && creds.username !== usernameValue) {', 'if (creds?.username && !usernameValue) {'],
]);

// Only offers to save what isn't stored yet
replace(join(target, 'content/keepassxc-browser.js'), [
    [
        `    let usernameExists = false;
    for (const c of credentials) {
        if (c.login === usernameValue && c.password === passwordValue) {
            return false;
        }

        if (c.login === usernameValue) {
            usernameExists = true;
            break;
        }
    }
`,
        `    // All the entries are checked, not only the first one of the user. Without a
    // username, as when it was typed in a previous page, the password is enough.
    const normalized = (login) => (login ?? '').trim().toLowerCase();
    const isSameUser = (c) => normalized(c.login) === normalized(usernameValue);
    if (credentials.some(c => c.password === passwordValue && (!normalized(usernameValue) || isSameUser(c)))) {
        return false;
    }
    const usernameExists = credentials.some(isSameUser);

    // The app also knows the entries that weren't sent here, such as those of other addresses of the site
    const saved = await sendMessage('kpxl_check_login', [
        usernameValue, passwordValue, urlValue || document.location.href
    ]);
    if (saved?.status === 'saved') {
        return false;
    }
`,
    ],
    [
        '        usernameExists: usernameExists,\n',
        "        usernameExists: usernameExists,\n        elsewhere: saved?.status === 'elsewhere' ? saved.site : undefined,\n",
    ],
]);
replace(join(target, 'content/banner.js'), [
    ["tr('rememberInfoText')", "credentials.elsewhere ? tr('kpxlSavedElsewhere', credentials.elsewhere) : tr('rememberInfoText')"],
    ["tr('popupButtonNew')", "tr(credentials.elsewhere ? 'kpxlAddSite' : 'popupButtonNew')"],
    ['    if (credentials.list.length === 0) {', '    if (credentials.list.length === 0 || credentials.elsewhere) {'],
    [
        `    newButton.addEventListener('click', function(e) {
        if (!e.isTrusted) {
            return;
        }
`,
        `    newButton.addEventListener('click', async function(e) {
        if (!e.isTrusted) {
            return;
        }
        if (credentials.elsewhere) {
            const added = await sendMessage('kpxl_add_site', [
                credentials.username, credentials.password, credentials.url
            ]);
            kpxcBanner.verifyResult(added?.status === 'saved' ? CreationError.UPDATED : CreationError.GENERAL);
            return;
        }
`,
    ],
]);
const texts = {
    en: ['Already saved for $1. Use it here too?', 'Add this site'],
    es: ['Ya está guardado para $1. ¿Usarlo también acá?', 'Agregar este sitio'],
};
for (const [locale, [savedElsewhere, addSite]] of Object.entries(texts)) {
    const file = join(target, '_locales', locale, 'messages.json');
    const messages = JSON.parse(readFileSync(file, 'utf8'));
    messages.kpxlSavedElsewhere = { message: savedElsewhere, description: 'The login exists for another address.' };
    messages.kpxlAddSite = { message: addSite, description: 'Button that adds the address to the entry.' };
    writeFileSync(file, JSON.stringify(messages, null, 4));
}

// It looked for new versions of KeePassXC, and sent people to its site to download them.
// KeePassXL already looks for its own.
const REPOSITORY = 'https://github.com/DevGn0m3/KeePassXL';
replace(join(target, 'background/keepass.js'), [
    ['keepass.keePassXCUpdateAvailable = async function() {\n', 'keepass.keePassXCUpdateAvailable = async function() {\n    return false;\n'],
    ["'https://api.github.com/repos/keepassxreboot/keepassxc/releases/latest'", "''"],
]);
replace(join(target, 'options/options.html'), [
    ['<!-- Updates -->\n              <div class="card my-4 shadow">', '<!-- Updates -->\n              <div class="card my-4 shadow" hidden>'],
    // The stores only have the official extension
    [/<a target="_blank" href="https:\/\/chromewebstore[^]*?(?=<a target="_blank" href="https:\/\/github\.com\/keepassxreboot\/keepassxc-browser" )/, ''],
    ['href="https://github.com/keepassxreboot/keepassxc-browser" ', `href="${REPOSITORY}/tree/master/browser-extension" `],
    ['https://github.com/keepassxreboot/keepassxc-browser/issues/new', `${REPOSITORY}/issues/new`],
    ['">KeePassXC - <span class="kpxcVersion">', '">KeePassXL, based on KeePassXC <span class="kpxcVersion">'],
    ['<br>KeePassXC-Browser - <span', '<br>KeePassXL-Browser - <span'],
]);
for (const popup of ['popup', 'popup_login', 'popup_httpauth']) {
    replace(join(target, 'popups', `${popup}.html`), [['https://keepassxc.org/download', `${REPOSITORY}/releases`]]);
}

// Name and icons
replace(join(target, 'common/global.js'), [["const EXTENSION_NAME = 'KeePassXC-Browser'", "const EXTENSION_NAME = 'KeePassXL-Browser'"]]);
for (const locale of readdirSync(join(target, '_locales'))) {
    const file = join(target, '_locales', locale, 'messages.json');
    writeFileSync(file, readFileSync(file, 'utf8').replaceAll('KeePassXC', 'KeePassXL'));
}
const drawIcons = (folder, name, svg, sizes = {}) => {
    const file = join(target, folder, `${name}.svg`);
    writeFileSync(file, svg);
    for (const [png, size] of Object.entries(sizes)) {
        run('rsvg-convert', ['-w', size, '-h', size, file, '-o', join(target, folder, png)]);
    }
};
const icons = iconSet(iconFolder);
const sizes = {};
for (const file of readdirSync(join(target, 'icons'))) {
    const size = file.match(/^keepassxc(?:-dark)?_(\d+)x\1\.png$/)?.[1];
    if (size) {
        sizes[file] = size;
    }
}
drawIcons('icons', 'keepassxc', icons.colored.normal, sizes); // the svg is for Firefox, and the banner in both
drawIcons('icons', 'locked', icons.colored.locked);
drawIcons('icons', 'disconnected', icons.colored.cross);
for (const style of ['colored', 'dark', 'light']) {
    for (const file of readdirSync(join(target, 'icons/toolbar', style)).filter((name) => name.endsWith('.svg'))) {
        const name = file.slice(0, -4);
        const state = name.replace(/^icon_(new_)?/, '');
        drawIcons(`icons/toolbar/${style}`, name, icons[style][state === 'dark' ? 'normal' : state], { [`${name}.png`]: 64 });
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
        delete manifest.applications;
        manifest.browser_specific_settings = {
            gecko: {
                id: FIREFOX_ID,
                strict_min_version: '140.0', // the first one that shows the next part when installing
                // Only to KeePassXL, in the same computer, but Mozilla counts other programs too
                data_collection_permissions: { required: ['authenticationInfo', 'browsingActivity'] },
            },
        };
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
