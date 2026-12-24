#!/usr/bin/env node
// Has the extension for Firefox signed by Mozilla, without listing it in their store:
//
//   AMO_ISSUER=... AMO_SECRET=... node sign.mjs <extension.zip> <source.zip> <signed.xpi>
//
// It does what "web-ext sign" does, but only with what Node.js includes: web-ext brings
// hundreds of packages, and any of them could read the keys.
// See https://mozilla.github.io/addons-server/topics/api/addons.html
import { createHmac, randomUUID } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { basename } from 'node:path';

const ADDON = 'keepassxl-browser@keepassxl';
const SERVER = process.env.AMO_SERVER ?? 'https://addons.mozilla.org'; // another one only in the test
const PAUSE = Number(process.env.AMO_PAUSE ?? 10000);
const API = `${SERVER}/api/v5/addons/`;

const [ extension, source, output ] = process.argv.slice(2);
const { AMO_ISSUER, AMO_SECRET } = process.env;
if (!output || !AMO_ISSUER || !AMO_SECRET) {
    console.error('Usage: AMO_ISSUER=... AMO_SECRET=... node sign.mjs <extension.zip> <source.zip> <signed.xpi>');
    process.exit(2);
}

function token() {
    const encode = (value) => Buffer.from(JSON.stringify(value)).toString('base64url');
    const now = Math.floor(Date.now() / 1000);
    const content = `${encode({ alg: 'HS256', typ: 'JWT' })}.${encode({ iss: AMO_ISSUER, jti: randomUUID(), iat: now, exp: now + 120 })}`;
    return `${content}.${createHmac('sha256', AMO_SECRET).update(content).digest('base64url')}`;
}

async function request(url, options = {}) {
    if (new URL(url).origin !== SERVER) {
        throw new Error(`The keys are not for ${url}`);
    }
    const response = await fetch(url, {
        ...options,
        headers: { ...options.headers, Authorization: `JWT ${token()}` },
    });
    if (!response.ok) {
        throw new Error(`${options.method ?? 'GET'} ${url}: ${response.status} ${(await response.text()).slice(0, 2000)}`);
    }
    return response;
}

const json = async (...args) => (await request(...args)).json();
const file = (path) => new File([readFileSync(path)], basename(path));

async function waitFor(url, minutes, find) {
    const end = Date.now() + minutes * 60000;
    while (Date.now() < end) {
        const found = find(await json(url));
        if (found) {
            return found;
        }
        await new Promise((resolve) => setTimeout(resolve, PAUSE));
    }
    throw new Error(`Mozilla didn't finish in ${minutes} minutes: ${url}`);
}

const form = new FormData();
form.set('channel', 'unlisted');
form.set('upload', file(extension));
const { uuid } = await json(`${API}upload/`, { method: 'POST', body: form });
await waitFor(`${API}upload/${uuid}/`, 10, (upload) => {
    if (upload.processed && !upload.valid) {
        throw new Error(`Mozilla rejects it: ${JSON.stringify(upload.validation, null, 2)}`);
    }
    return upload.processed;
});

const { version } = await json(`${API}addon/${ADDON}/`, {
    method: 'PUT',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ version: { upload: uuid } }),
});
const versionUrl = `${API}addon/${ADDON}/versions/${version.id}/`;
// They ask for the source because part of it is bundled
const sources = new FormData();
sources.set('source', file(source));
await request(versionUrl, { method: 'PATCH', body: sources });

const signed = await waitFor(versionUrl, 25, (details) => details.file?.status === 'public' && details.file.url);
writeFileSync(output, Buffer.from(await (await request(signed)).arrayBuffer()));
console.log(output);
