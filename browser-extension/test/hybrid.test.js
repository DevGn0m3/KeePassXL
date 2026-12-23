// The vector was recorded from the app's own code (tests/xl/TestHybridChannel.cpp), so this
// checks that both sides of the protocol agree. The keys in it are only for this test.
import assert from 'node:assert';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const built = new URL('../build/extension/background/', import.meta.url);
const vector = JSON.parse(readFileSync(new URL('vector.json', import.meta.url)));
const bytes = (name) => new Uint8Array(Buffer.from(vector[name], 'base64'));

// The built files, the way the browser loads them
const context = vm.createContext({ crypto, TextEncoder, Uint8Array, Float64Array });
context.self = context;
for (const file of ['nacl.min.js', 'hybrid.js']) {
    vm.runInContext(readFileSync(new URL(file, built), 'utf8'), context);
}
const nacl = context.nacl;
const { newKeys, sessionKey } = vm.runInContext('hybridChannel', context);

const exchange = () => ({
    box: nacl.box.before(bytes('serverPublicKey'), bytes('secretKey')),
    clientPublicKey: bytes('publicKey'),
    serverPublicKey: bytes('serverPublicKey'),
    kemKeys: { publicKey: bytes('pqPublicKey'), secretKey: bytes('pqSecretKey') },
    ciphertext: bytes('pqCiphertext'),
});

test('derives the same key as the app', () => {
    assert.deepEqual(Buffer.from(sessionKey(exchange())).toString('base64'), vector.sessionKey);
});

test('reads a message from the app', () => {
    const text = nacl.secretbox.open(bytes('message'), bytes('nonce'), sessionKey(exchange()));
    assert.equal(Buffer.from(text).toString(), 'hello from KeePassXL');
});

test('any change to the exchange gives another key', () => {
    for (const part of ['box', 'clientPublicKey', 'serverPublicKey', 'ciphertext']) {
        const altered = exchange();
        altered[part][0] ^= 1;
        assert.notEqual(Buffer.from(sessionKey(altered)).toString('base64'), vector.sessionKey, part);
    }
});

test('refuses an app without the post-quantum part', () => {
    assert.throws(() => sessionKey({ ...exchange(), ciphertext: undefined }));
    assert.throws(() => sessionKey({ ...exchange(), ciphertext: new Uint8Array(10) }));
});

test('makes new keys every time', () => {
    const a = newKeys();
    assert.equal(a.publicKey.length, 1568);
    assert.notDeepEqual(a.publicKey, newKeys().publicKey);
});
