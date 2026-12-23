// Hybrid post-quantum key exchange. The other side is src/xl/HybridChannel.cpp,
// which documents how the session key is made.
import { ml_kem1024 } from '@noble/post-quantum/ml-kem.js';
import { hkdf } from '@noble/hashes/hkdf.js';
import { sha256 } from '@noble/hashes/sha2.js';
import { concatBytes, utf8ToBytes } from '@noble/hashes/utils.js';

const INFO = utf8ToBytes('KeePassXL hybrid channel v1');

export function newKeys() {
    return ml_kem1024.keygen();
}

// box: X25519 shared key, as computed by nacl.box.before()
export function sessionKey({ box, clientPublicKey, serverPublicKey, kemKeys, ciphertext }) {
    if (ciphertext?.length !== 1568 || box?.length !== 32) {
        throw new Error('Invalid post-quantum key exchange');
    }
    const kemSecret = ml_kem1024.decapsulate(ciphertext, kemKeys.secretKey);
    const salt = sha256(concatBytes(clientPublicKey, serverPublicKey, kemKeys.publicKey, ciphertext));
    return hkdf(sha256, concatBytes(box, kemSecret), salt, INFO, 32);
}
