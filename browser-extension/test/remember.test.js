// When the extension offers to save a login, with the built code of the page's part
import assert from 'node:assert';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../build/extension/content/keepassxc-browser.js', import.meta.url), 'utf8');
const start = source.indexOf('kpxc.rememberCredentials = ');
const code = source.slice(start, source.indexOf('\n};\n', start) + 4);

async function remember(stored, [username, password], answer = { status: 'none' }) {
    let banner;
    const asked = [];
    const context = vm.createContext({
        kpxc: { credentials: stored, settings: {}, showGroupNameInAutocomplete: () => false },
        kpxcBanner: { create: (credentials) => (banner = credentials) },
        document: { location: { origin: 'https://login.site.com', href: 'https://login.site.com/in' } },
        trimURL: (url) => url,
        logDebug: () => {},
        sendMessage: async (action, args) => {
            asked.push([action, ...(args ?? [])]);
            return action === 'kpxl_check_login' ? answer : undefined;
        },
    });
    vm.runInContext(code, context);
    const result = await context.kpxc.rememberCredentials(username, password);
    return { result, banner, asked };
}
const entry = (login, password, uuid = login + password) => ({ login, password, uuid, name: 'Site' });

test('stays quiet if any entry matches, not only the first one', async () => {
    const { result, banner } = await remember([entry('fede', 'old'), entry('fede', 'new')], ['fede', 'new']);
    assert.equal(result, false);
    assert.equal(banner, undefined);
});

test('ignores case and spaces in the username', async () => {
    assert.equal((await remember([entry('Fede@mail.com', 'x')], [' fede@mail.com', 'x'])).result, false);
});

test('recognizes the password if the username is unknown', async () => {
    assert.equal((await remember([entry('fede', 'x')], ['', 'x'])).result, false);
});

test('asks the app, which knows the entries that were not sent', async () => {
    const { result, asked } = await remember([], ['fede', 'x'], { status: 'saved' });
    assert.equal(result, false);
    assert.deepEqual(asked[0], ['kpxl_check_login', 'fede', 'x', 'https://login.site.com/in']);
});

test('offers to add the site if it is stored for another one', async () => {
    const { banner } = await remember([], ['fede', 'x'], { status: 'elsewhere', site: 'mail.site.com' });
    assert.equal(banner.elsewhere, 'mail.site.com');
});

test('still offers what is new', async () => {
    const changed = await remember([entry('fede', 'old')], ['fede', 'new']);
    assert.equal(changed.banner.usernameExists, true);
    assert.equal(changed.banner.elsewhere, undefined);
    const other = await remember([entry('fede', 'x')], ['ana', 'x']);
    assert.equal(other.banner.usernameExists, false);
    // For example, with an app that can't answer
    assert.ok((await remember([], ['fede', 'x'], undefined)).banner);
});
