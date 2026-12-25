#!/usr/bin/env node
// Uses the extension in a real Chromium, with a real KeePassXL. On Linux, with a screen (xvfb-run):
//
//   npm run build && node e2e/run.mjs <build folder> [browser]
//
// Needs xdotool, only to answer the window that asks for a name for the connection.
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { chmodSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const build = resolve(process.argv[2]);
const browser = process.argv[3] ?? 'google-chrome';
const dist = join(here, '../dist');
const extension = join(dist, readdirSync(dist).find((name) => name.endsWith('-chromium')));
const cli = join(build, 'src/cli/keepassxl-cli');
const MASTER = 'only for this test';
const EXTENSION_ID = 'oikgnipjfcgdhnglkkhgmdecaioiobmp';

const home = mkdtempSync(join(tmpdir(), 'kpxl-e2e-'));
const profile = join(home, 'profile');
const database = join(home, 'test.kdbx');
const env = {
    ...process.env, HOME: home, XDG_RUNTIME_DIR: join(home, 'run'), XDG_CONFIG_HOME: join(home, '.config'),
    XDG_CACHE_HOME: join(home, '.cache'), XDG_DATA_HOME: join(home, '.data'), LANG: 'en_US.UTF-8', QT_QPA_PLATFORM: 'xcb',
};
const children = [];
const sleep = (ms) => new Promise((done) => setTimeout(done, ms));

async function until(what, check, seconds = 20) {
    const end = Date.now() + seconds * 1000;
    let last;
    while (Date.now() < end) {
        try {
            const value = await check();
            if (value) {
                return value;
            }
        } catch (error) {
            last = error;
        }
        await sleep(200);
    }
    throw new Error(`Timed out: ${what}${last ? ` (${last.message})` : ''}`);
}

const xdotool = (...args) => execFileSync('xdotool', args, { env, stdio: ['ignore', 'pipe', 'ignore'] }).toString().trim().split('\n');
// One key at a time and only if the window has the focus: some computers are slow
async function press(window, ...keys) {
    await until('focus', async () => {
        xdotool('windowfocus', window);
        await sleep(300);
        return xdotool('getwindowfocus')[0] === window;
    });
    for (const key of keys) {
        await sleep(300);
        xdotool('key', key);
    }
}
const windows = (name) => xdotool('search', '--name', name).flatMap((id) => {
    try {
        return xdotool('getwindowname', id);
    } catch {
        return []; // gone meanwhile
    }
});

const keepass = (args, input = `${MASTER}\n`) => execFileSync(cli, args, { env, input, stdio: ['pipe', 'pipe', 'pipe'] }).toString();
const entries = () => keepass(['ls', '-R', '-f', '-q', database]).split('\n').filter((line) => line && !line.endsWith('/'));
const show = (entry) => keepass(['show', '-q', '-s', '-a', 'UserName', '-a', 'Password', '-a', 'URL', database, entry]).trim().split('\n');

// Chromium's protocol, over a pipe because loading extensions isn't possible in other ways in every version
class Browser {
    #next = 1;
    #waiting = new Map();
    #buffer = '';

    constructor(process) {
        this.input = process.stdio[3];
        process.stdio[4].on('data', (data) => {
            this.#buffer += data;
            const messages = this.#buffer.split('\0');
            this.#buffer = messages.pop();
            for (const message of messages.map((text) => JSON.parse(text))) {
                const waiting = this.#waiting.get(message.id);
                this.#waiting.delete(message.id);
                if (message.error) {
                    waiting?.reject(new Error(message.error.message));
                } else {
                    waiting?.resolve(message.result);
                }
            }
        });
    }

    send(method, params = {}, sessionId = undefined) {
        const id = this.#next++;
        return new Promise((resolve, reject) => {
            this.#waiting.set(id, { resolve, reject });
            this.input.write(JSON.stringify({ id, method, params, sessionId }) + '\0');
        });
    }

    async attach(targetId) {
        const { sessionId } = await this.send('Target.attachToTarget', { targetId, flatten: true });
        const send = (method, params) => this.send(method, params, sessionId);
        return {
            send,
            evaluate: async (expression) => {
                const { result, exceptionDetails } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
                if (exceptionDetails) {
                    throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
                }
                return result.value;
            },
        };
    }

    async worker() {
        const { targetInfos } = await this.send('Target.getTargets');
        const target = targetInfos.find((info) => info.type === 'service_worker' && info.url.includes(EXTENSION_ID));
        return target && this.attach(target.targetId);
    }
}

// The banner is in a closed shadow root, which only the browser's own tools can see
async function findInBanner(page, id) {
    const { root } = await page.send('DOM.getDocument', { depth: -1, pierce: true });
    const search = (node) => {
        const attributes = node.attributes ?? [];
        if (attributes.some((value, i) => i % 2 && attributes[i - 1] === 'id' && value === id)) {
            return node;
        }
        for (const child of [...(node.children ?? []), ...(node.shadowRoots ?? [])]) {
            const found = search(child);
            if (found) {
                return found;
            }
        }
        return undefined;
    };
    const node = search(root);
    if (!node) {
        return undefined;
    }
    const { model } = await page.send('DOM.getBoxModel', { nodeId: node.nodeId });
    const [ x1, y1, , , x2, y2 ] = model.content;
    const text = (current) => (current.nodeValue ?? '') + (current.children ?? []).map(text).join('');
    return { x: (x1 + x2) / 2, y: (y1 + y2) / 2, text: text(node) };
}

async function click(page, { x, y }) {
    for (const type of ['mousePressed', 'mouseReleased']) {
        await page.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
    }
}

const step = async (name, action) => {
    const start = Date.now();
    await action();
    console.log(`ok - ${name} (${Date.now() - start} ms)`);
};

const LOGIN = `<!doctype html><title>Login</title><h1>Login</h1><form method="post" action="/welcome">
<input id="user" name="username" type="text" autocomplete="username">
<input id="pass" name="password" type="password" autocomplete="current-password">
<button id="send" type="submit">Log in</button></form>`;
const site = createServer(async (request, response) => {
    response.setHeader('Content-Type', 'text/html');
    if (request.url.startsWith('/login')) {
        response.end(LOGIN);
        return;
    }
    // The extension keeps what was sent while the next page loads, and no real site answers at once
    await sleep(300);
    response.end('<!doctype html><title>Welcome</title><h1>Welcome</h1>');
});

let failed = false;
let page;
let worker;
try {
    await new Promise((done) => site.listen(0, '127.0.0.1', done));
    const address = (host) => `http://${host}:${site.address().port}/login`;

    mkdirSync(env.XDG_RUNTIME_DIR);
    chmodSync(env.XDG_RUNTIME_DIR, 0o700);
    const config = join(home, 'keepassxl.ini');
    writeFileSync(config, `[General]
ConfigVersion=2
UpdateCheckMessageShown=true

[GUI]
CheckForUpdates=false

[Browser]
Enabled=true
AlwaysAllowAccess=true
AlwaysAllowUpdate=true
`);
    keepass(['db-create', '-q', '-p', '-t', '100', database], `${MASTER}\n${MASTER}\n`);
    keepass(['add', '-q', '-u', 'ada', '--url', address('one.test'), '-p', database, 'One'], `${MASTER}\nfirst secret\n`);
    keepass(['add', '-q', '-u', 'alan', '--url', address('login.three.test'), '-p', database, 'Three'], `${MASTER}\nthird secret\n`);

    const app = spawn(join(build, 'src/keepassxl'), ['--config', config, '--localconfig', join(home, 'local.ini'), '--pw-stdin', database], { env, stdio: ['pipe', 'inherit', 'inherit'] });
    app.on('exit', (code, signal) => console.error(`KeePassXL ended: ${code ?? signal}`));
    children.push(app);
    app.stdin.end(`${MASTER}\n`);
    await until('the database open', () => windows('KeePassXL').some((title) => /^\*?test\S* - KeePassXL/.test(title)));

    mkdirSync(join(profile, 'NativeMessagingHosts'), { recursive: true });
    writeFileSync(join(profile, 'NativeMessagingHosts/org.keepassxl.keepassxl_browser.json'), JSON.stringify({
        name: 'org.keepassxl.keepassxl_browser',
        description: 'test',
        path: join(build, 'src/proxy/keepassxl-proxy'),
        type: 'stdio',
        allowed_origins: [`chrome-extension://${EXTENSION_ID}/`],
    }));
    const chromium = spawn(browser, [
        `--user-data-dir=${profile}`, '--remote-debugging-pipe', '--enable-unsafe-extension-debugging', '--no-first-run',
        '--no-default-browser-check', '--no-proxy-server', '--host-resolver-rules=MAP *.test 127.0.0.1',
        '--disable-features=PasswordManagerOnboarding,HttpsUpgrades', '--password-store=basic', 'about:blank',
    ], { env, stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
    children.push(chromium);
    const chrome = new Browser(chromium);

    await step('the extension loads', async () => {
        const { id } = await chrome.send('Extensions.loadUnpacked', { path: extension });
        assert.equal(id, EXTENSION_ID);
        worker = await until('service worker', () => chrome.worker());
        await worker.evaluate(`globalThis.testLog = [];
            for (const name of ['log', 'error']) {
                const original = console[name];
                console[name] = (...args) => { testLog.push(args.join(' ')); original(...args); };
            }`);
        const { targetInfos } = await chrome.send('Target.getTargets');
        page = await chrome.attach(targetInfos.find((info) => info.type === 'page' && info.url === 'about:blank').targetId);
        await page.send('Page.enable');
    });
    const inTab = (action) => worker.evaluate(`(async () => {
        const [ tab ] = await browser.tabs.query({ active: true });
        ${action}
    })()`);
    const open = async (url) => {
        await page.send('Page.navigate', { url });
        await until(url, () => page.evaluate(`location.href === ${JSON.stringify(url)} && document.readyState === 'complete'`));
    };
    const fields = () => page.evaluate('[ document.querySelector("#user").value, document.querySelector("#pass").value ]');
    const logIn = async (user, password) => {
        // Typed, so the extension sees the same events as with a person
        for (const [ id, text ] of [['user', user], ['pass', password]]) {
            await page.evaluate(`document.querySelector('#${id}').focus(); document.querySelector('#${id}').select()`);
            await page.send('Input.insertText', { text });
        }
        assert.deepEqual(await fields(), [user, password]);
        const box = await page.evaluate('(({ x, y }) => ({ x: x + 5, y: y + 5 }))(document.querySelector("#send").getBoundingClientRect())');
        await click(page, box);
        await until('page after the login', () => page.evaluate('document.title === "Welcome"'));
    };
    const noBanner = async () => {
        await sleep(3000);
        assert.equal(await findInBanner(page, 'kpxc-banner-btn-new'), undefined);
    };

    await step('an unknown program needs permission', async () => {
        // This proxy isn't next to KeePassXL, as an installed one would be
        await open(address('one.test'));
        const connecting = inTab('await keepass.reconnect(tab, 1000)');
        const window = await until('question', () => xdotool('search', '--name', '^KeePassXL - Browser connection$')[0]);
        await connecting;
        assert.equal(await worker.evaluate('keepass.isKeePassXCAvailable && !keepass.isDatabaseClosed'), false);
        // "Always allow" is the second button from the right
        const [ , width, height ] = xdotool('getwindowgeometry', window).join(' ').match(/Geometry: (\d+)x(\d+)/).map(Number);
        await until('answer', async () => {
            xdotool('mousemove', '--window', window, String(width - 132), String(height - 27), 'click', '1');
            await sleep(500);
            return !windows('.').includes('KeePassXL - Browser connection');
        });
    });

    await step('the channel is post-quantum', async () => {
        await until('connection', () => inTab('await keepass.reconnect(tab, 3000); return keepass.isKeePassXCAvailable && !keepass.isDatabaseClosed'));
        assert.equal(await worker.evaluate('keepass.sessionKey?.length'), 32);
    });

    await step('the connection is accepted by the user', async () => {
        const answer = inTab('return await keepass.associate(tab)');
        const window = await until('window that asks for a name', () =>
            xdotool('search', '--onlyvisible', '--name', 'New key association request')[0]);
        await press(window, 'e', '2', 'e', 'Return');
        await answer;
        assert.ok(await worker.evaluate('keepass.isAssociated()'));
        await inTab('page.settings.autoFillSingleEntry = true; await browser.storage.local.set({ settings: page.settings })');
    });

    await step('a saved login is filled in', async () => {
        await open(`${address('one.test')}?again`);
        await until('fields filled in', async () => (await fields())[1]);
        assert.deepEqual(await fields(), ['ada', 'first secret']);
    });

    await step("a saved login isn't offered again", async () => {
        await logIn('ada', 'first secret');
        await noBanner();
    });

    await step('a new login is saved', async () => {
        await open(address('two.test'));
        // Something sent before in another site, which must not get mixed with this one
        await inTab("await credentials.setSubmittedCredentials(tab, [ false, 'ada', 'first secret', 'http://one.test', [] ])");
        await sleep(1000);
        assert.deepEqual(await fields(), ['', '']);
        await logIn('grace', 'second secret');
        const button = await until('banner', () => findInBanner(page, 'kpxc-banner-btn-new'));
        await sleep(500);
        await click(page, await findInBanner(page, 'kpxc-banner-btn-new') ?? button);
        const added = await until('entry in the file', () => entries().find((name) => name.includes('two.test')));
        const [ user, password, url ] = show(added);
        assert.deepEqual([user, password], ['grace', 'second secret']);
        assert.ok(url.includes('two.test'));
        await inTab("await kpxcEvent.messageHandlers['page_clear_submitted'](tab)");
        assert.equal(await inTab('return !!await credentials.getSubmittedCredentials(tab)'), false);
    });

    await step('a login of another address of the site is added to its entry', async () => {
        const before = entries().length;
        await open(address('shop.three.test'));
        await sleep(1000);
        assert.deepEqual(await fields(), ['', '']);
        await logIn('alan', 'third secret');
        const button = await until('banner', () => findInBanner(page, 'kpxc-banner-btn-new'));
        assert.equal(button.text, 'Add this site');
        await sleep(500);
        await click(page, await findInBanner(page, 'kpxc-banner-btn-new'));
        await until('address in the entry', () =>
            keepass(['show', '-q', '--all', database, 'Three']).includes('shop.three.test'));
        assert.equal(entries().length, before);
    });

    await step('nothing is filled in with the database locked', async () => {
        inTab('await keepass.lockDatabase(tab)').catch(() => {}); // the answer doesn't always arrive
        await until('the database locked', () => windows('KeePassXL').some((title) => title.includes('[Locked]')));
        await open(`${address('one.test')}?locked`);
        await sleep(2000);
        assert.deepEqual(await fields(), ['', '']);
    });
} catch (error) {
    failed = true;
    console.error(`not ok - ${error.stack}`);
    try {
        console.error('Windows:', windows('.'));
        console.error('Extension:', await worker?.evaluate('JSON.stringify(globalThis.testLog)'));
        execFileSync('import', ['-window', 'root', 'e2e-screen.png']);
        const { data } = await Promise.race([page.send('Page.captureScreenshot'), sleep(3000)]);
        writeFileSync('e2e-page.png', Buffer.from(data, 'base64'));
    } catch {
        // Only to help
    }
} finally {
    for (const child of children) {
        child.kill();
    }
    site.close();
    await sleep(1000);
    rmSync(home, { recursive: true, force: true, maxRetries: 5 });
}
process.exit(failed ? 1 : 0);
