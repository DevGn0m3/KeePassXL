// sign.mjs against a server that answers like Mozilla's
import assert from 'node:assert';
import { execFile } from 'node:child_process';
import { createHmac } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';

const script = fileURLToPath(new URL('../sign.mjs', import.meta.url));

async function sign(upload) {
    const seen = [];
    let polls = 0;
    const server = createServer((request, response) => {
        const chunks = [];
        request.on('data', (chunk) => chunks.push(chunk));
        request.on('end', () => {
            const [ header, payload, signature ] = request.headers.authorization.replace('JWT ', '').split('.');
            const claims = JSON.parse(Buffer.from(payload, 'base64url'));
            assert.equal(signature, createHmac('sha256', 'secret').update(`${header}.${payload}`).digest('base64url'));
            assert.equal(claims.iss, 'issuer');
            assert.ok(claims.exp - claims.iat <= 300);
            const base = `http://localhost:${server.address().port}`;
            const route = `${request.method} ${request.url.replace('/api/v5/addons/', '')}`;
            seen.push([ route, Buffer.concat(chunks).toString('latin1') ]);
            const answers = {
                'POST upload/': { uuid: 'u1' },
                'GET upload/u1/': ++polls < 3 ? { processed: false } : { processed: true, ...upload },
                'PUT addon/keepassxl-browser@keepassxl/': { version: { id: 7 } },
                'PATCH addon/keepassxl-browser@keepassxl/versions/7/': {},
                'GET addon/keepassxl-browser@keepassxl/versions/7/': { file: { status: 'public', url: `${base}/file.xpi` } },
            };
            if (route === 'GET /file.xpi') {
                response.end('signed!');
            } else {
                response.writeHead(answers[route] ? 200 : 404).end(JSON.stringify(answers[route] ?? {}));
            }
        });
    });
    await new Promise((resolve) => server.listen(0, 'localhost', resolve));
    const folder = mkdtempSync(join(tmpdir(), 'sign-'));
    try {
        const path = (name) => join(folder, name);
        writeFileSync(path('a.zip'), 'extension');
        writeFileSync(path('b.zip'), 'sources');
        const error = await new Promise((resolve) => execFile(process.execPath, [ script, path('a.zip'), path('b.zip'), path('c.xpi') ], {
            env: { ...process.env, AMO_ISSUER: 'issuer', AMO_SECRET: 'secret', AMO_PAUSE: '1', AMO_SERVER: `http://localhost:${server.address().port}` },
        }, (e, out, err) => resolve(e && err)));
        return { error, seen, result: error ? undefined : readFileSync(path('c.xpi'), 'utf8') };
    } finally {
        server.close();
        rmSync(folder, { recursive: true });
    }
}

test('signs, sending the source', async () => {
    const { error, seen, result } = await sign({ valid: true });
    assert.equal(error, null);
    assert.equal(result, 'signed!');
    const body = (route) => seen.find((item) => item[0].startsWith(route))[1];
    assert.match(body('POST'), /unlisted[^]*filename="a.zip"[^]*extension/);
    assert.deepEqual(JSON.parse(body('PUT')), { version: { upload: 'u1' } });
    assert.match(body('PATCH'), /name="source"; filename="b.zip"[^]*sources/);
});

test('says why it was rejected', async () => {
    const { error, seen } = await sign({ valid: false, validation: { reason: 'because' } });
    assert.match(error, /because/);
    assert.ok(!seen.some((item) => item[0].startsWith('PUT')));
});
